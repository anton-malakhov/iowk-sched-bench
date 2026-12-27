#include "iowqbench/topology.hpp"

#include <filesystem>
#include <map>
#include <tuple>

namespace fs = std::filesystem;

namespace iowq {

namespace {

std::vector<int> parse_cpu_list_file(const std::string& path) {
    std::vector<int> out;
    std::string text = read_first_line(path);
    if (text.empty()) return out;
    CpuSet set;
    if (!CpuSet::parse(text, set)) return out;
    return set.vector();
}

long parse_size_kb(const std::string& text) {
    std::string s = trim(text);
    if (s.empty()) return 0;
    long mult = 1;
    char suffix = static_cast<char>(std::tolower(static_cast<unsigned char>(s.back())));
    if (suffix == 'k') { mult = 1; s.pop_back(); }
    else if (suffix == 'm') { mult = 1024; s.pop_back(); }
    else if (suffix == 'g') { mult = 1024 * 1024; s.pop_back(); }
    int64_t v = 0;
    if (!parse_i64(trim(s), v)) return 0;
    return static_cast<long>(v * mult);
}

std::string cpu_sysfs_path(int cpu, const std::string& leaf) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/" + leaf;
}

}  // namespace

const PhysicalCore* Topology::find_core_for_cpu(int cpu) const {
    if (cpu < 0) return nullptr;
    for (const auto& core : cores) {
        for (int c : core.cpus) {
            if (c == cpu) return &core;
        }
    }
    return nullptr;
}

Topology discover_topology(const CpuSet* permitted_override) {
    Topology t;
    t.permitted = permitted_override ? *permitted_override : current_affinity();

    std::vector<int> online_cpus = parse_cpu_list_file("/sys/devices/system/cpu/online");
    if (online_cpus.empty()) {
        for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
            std::string dir = "/sys/devices/system/cpu/cpu" + std::to_string(cpu);
            if (!fs::exists(dir)) continue;
            std::string online = read_first_line(dir + "/online");
            if (online.empty() || online == "1") online_cpus.push_back(cpu);
        }
    }
    for (int cpu : online_cpus) t.online.insert(cpu);
    t.max_cpu_id = online_cpus.empty() ? 0 : *std::max_element(online_cpus.begin(), online_cpus.end());
    t.cpus.resize(static_cast<size_t>(t.max_cpu_id) + 1);

    // NUMA map.
    std::map<int, int> cpu_to_node;
    int max_node = 0;
    for (int node = 0; node < 64; ++node) {
        std::string p = "/sys/devices/system/node/node" + std::to_string(node) + "/cpulist";
        if (!fs::exists(p)) continue;
        max_node = std::max(max_node, node);
        for (int cpu : parse_cpu_list_file(p)) cpu_to_node[cpu] = node;
    }
    t.numa_nodes = max_node + 1;

    for (int cpu : online_cpus) {
        CpuInfo info;
        info.cpu = cpu;
        info.online = true;
        info.permitted = t.permitted.contains(cpu);

        const std::string topo = cpu_sysfs_path(cpu, "topology");
        int v = 0;
        if (parse_int(read_first_line(topo + "/physical_package_id"), v)) info.package_id = v;
        if (parse_int(read_first_line(topo + "/die_id"), v)) info.die_id = v;
        if (parse_int(read_first_line(topo + "/core_id"), v)) info.core_id = v;
        if (info.core_id < 0) info.core_id = cpu;
        auto sib_path = topo + "/thread_siblings_list";
        info.siblings = parse_cpu_list_file(sib_path);
        if (info.siblings.empty()) info.siblings.push_back(cpu);
        if (!std::binary_search(info.siblings.begin(), info.siblings.end(), cpu)) {
            // thread_siblings_list is sorted; tolerate unsorted just in case.
            if (std::find(info.siblings.begin(), info.siblings.end(), cpu) == info.siblings.end())
                info.siblings.push_back(cpu);
            std::sort(info.siblings.begin(), info.siblings.end());
        }
        info.core_class = info.siblings.size() > 1 ? "smt" : "single";
        std::string ct = trim(read_first_line(topo + "/core_type"));
        if (!ct.empty()) info.core_type_sysfs = ct;

        auto it = cpu_to_node.find(cpu);
        info.numa_node = it != cpu_to_node.end() ? it->second : 0;

        int cap = 0;
        if (parse_int(read_first_line(cpu_sysfs_path(cpu, "cpu_capacity")), cap)) {
            info.capacity = cap;
        }
        std::string cpufreq = cpu_sysfs_path(cpu, "cpufreq");
        info.governor = trim(read_first_line(cpufreq + "/scaling_governor"));
        info.scaling_driver = trim(read_first_line(cpufreq + "/scaling_driver"));
        int64_t freq = 0;
        if (parse_i64(read_first_line(cpufreq + "/cpuinfo_min_freq"), freq)) info.freq_min_khz = static_cast<long>(freq);
        if (parse_i64(read_first_line(cpufreq + "/cpuinfo_max_freq"), freq)) info.freq_max_khz = static_cast<long>(freq);
        if (parse_i64(read_first_line(cpufreq + "/scaling_cur_freq"), freq)) info.scaling_cur_khz = static_cast<long>(freq);

        // Shared L3 cache size, when exposed by the cache hierarchy.
        const std::string cache_dir = cpu_sysfs_path(cpu, "cache");
        std::error_code ec;
        if (fs::is_directory(cache_dir, ec)) {
            for (const auto& entry : fs::directory_iterator(cache_dir, ec)) {
                const std::string name = entry.path().filename().string();
                if (name.rfind("index", 0) != 0) continue;
                const std::string base = entry.path().string();
                int level = 0;
                if (!parse_int(read_first_line(base + "/level"), level)) continue;
                if (level == 3) {
                    long kb = parse_size_kb(read_first_line(base + "/size"));
                    if (kb > t.l3_cache_kb) t.l3_cache_kb = kb;
                }
            }
        }
        t.cpus[static_cast<size_t>(cpu)] = info;
    }

    // Build physical cores from (package, die, core_id). When core_id is not
    // exposed, grouping by the first logical CPU is still safe.
    std::map<std::tuple<int, int, int>, size_t> core_map;
    for (int cpu : online_cpus) {
        const auto& info = t.cpus[static_cast<size_t>(cpu)];
        auto key = std::make_tuple(info.package_id, info.die_id, info.core_id);
        auto it = core_map.find(key);
        size_t idx;
        if (it == core_map.end()) {
            idx = t.cores.size();
            core_map[key] = idx;
            PhysicalCore pc;
            pc.index = static_cast<int>(idx);
            pc.package_id = info.package_id;
            pc.die_id = info.die_id;
            pc.numa_node = info.numa_node;
            pc.core_id = info.core_id;
            pc.core_class = info.core_class;
            pc.core_type = info.core_type_sysfs;
            t.cores.push_back(pc);
        } else {
            idx = it->second;
        }
        auto& pc = t.cores[idx];
        pc.cpus.push_back(cpu);
        pc.siblings = pc.cpus;
        if (info.core_class == "smt") pc.core_class = "smt";
    }
    bool has_smt = false, has_single = false;
    for (auto& pc : t.cores) {
        std::sort(pc.cpus.begin(), pc.cpus.end());
        pc.siblings = pc.cpus;
        for (int c : pc.cpus) {
            const auto& info = t.cpus[static_cast<size_t>(c)];
            if (info.permitted && (pc.representative_cpu < 0 || c < pc.representative_cpu))
                pc.representative_cpu = c;
        }
        if (pc.core_class == "smt") has_smt = true;
        else has_single = true;
    }
    t.hybrid_suspected = has_smt && has_single;
    return t;
}

std::vector<int> Topology::select_cores(int count, const std::string& prefer_class,
                                        std::string* error) const {
    if (count <= 0) return {};
    std::vector<std::string> class_order;
    if (prefer_class == "auto" || prefer_class.empty()) {
        // Prefer SMT-capable performance cores when enough are available; on
        // single-thread-only or E-core-only machines the fallback group wins.
        class_order = {"smt", "single"};
    } else {
        class_order = {prefer_class};
    }

    for (const auto& want_class : class_order) {
        // Group cores by (package, NUMA node, class) and choose the first group
        // with enough permitted cores.
        std::map<std::tuple<int, int, std::string>, std::vector<const PhysicalCore*>> groups;
        for (const auto& pc : cores) {
            if (pc.representative_cpu < 0) continue;
            if (pc.core_class != want_class) continue;
            groups[{pc.package_id, pc.numa_node, pc.core_class}].push_back(&pc);
        }
        for (auto& [key, group] : groups) {
            if (static_cast<int>(group.size()) < count) continue;
            std::sort(group.begin(), group.end(), [](const PhysicalCore* a, const PhysicalCore* b) {
                bool a0 = a->representative_cpu == 0;
                bool b0 = b->representative_cpu == 0;
                if (a0 != b0) return !a0;  // avoid CPU 0 when possible
                return a->representative_cpu < b->representative_cpu;
            });
            std::vector<int> chosen;
            for (const auto* pc : group) {
                if (static_cast<int>(chosen.size()) >= count) break;
                if (pc->representative_cpu >= 0) chosen.push_back(pc->representative_cpu);
            }
            if (static_cast<int>(chosen.size()) == count) return chosen;
        }
    }
    if (error) {
        *error = "could not find " + std::to_string(count) +
                 " permitted distinct physical cores of the same class";
    }
    return {};
}

std::vector<PhysicalCore> Topology::selected_core_info(const std::vector<int>& cpus) const {
    std::vector<PhysicalCore> out;
    for (int cpu : cpus) {
        const PhysicalCore* pc = find_core_for_cpu(cpu);
        if (pc) out.push_back(*pc);
    }
    return out;
}

std::string Topology::inspect_text() const {
    std::ostringstream ss;
    ss << "CPU topology\n";
    ss << "  online CPUs:    " << online.to_string() << "\n";
    ss << "  permitted CPUs: " << permitted.to_string() << "\n";
    ss << "  NUMA nodes:     " << numa_nodes << "\n";
    ss << "  physical cores: " << cores.size();
    if (hybrid_suspected) ss << " (hybrid-like: both SMT and single-thread cores)";
    ss << "\n";
    if (l3_cache_kb > 0) ss << "  L3 cache:       " << l3_cache_kb << " KiB\n";
    ss << "  cpus:\n";
    for (const auto& info : cpus) {
        if (!info.online || !info.permitted) continue;
        ss << "    cpu" << std::setw(3) << info.cpu
           << " pkg=" << info.package_id << " die=" << info.die_id
           << " core=" << info.core_id << " numa=" << info.numa_node
           << " class=" << info.core_class << " siblings=";
        for (size_t i = 0; i < info.siblings.size(); ++i) {
            if (i) ss << ',';
            ss << info.siblings[i];
        }
        if (info.capacity >= 0) ss << " capacity=" << info.capacity;
        if (!info.governor.empty()) ss << " governor=" << info.governor;
        if (info.freq_max_khz > 0) ss << " freq_max_khz=" << info.freq_max_khz;
        ss << "\n";
    }
    std::string err;
    auto cores = select_cores(3, "auto", &err);
    if (cores.size() == 3) {
        ss << "  auto-selected default placement: producer=" << cores[0]
           << " io=" << cores[1] << " control=" << cores[2] << "\n";
    } else {
        ss << "  auto-selected default placement: unavailable (" << err << ")\n";
    }
    for (const auto& w : warnings) ss << "  warning: " << w << "\n";
    return ss.str();
}

void Topology::append_inspect_json(JsonBuilder& jb) const {
    jb.begin_object();
    jb.kv("online_cpus", online.to_string());
    jb.kv("permitted_cpus", permitted.to_string());
    jb.kv("numa_nodes", numa_nodes);
    jb.kv("physical_core_count", static_cast<unsigned long long>(cores.size()));
    jb.kv("l3_cache_kb", l3_cache_kb);
    jb.kv("hybrid_suspected", hybrid_suspected);
    jb.key("cpus");
    jb.begin_array();
    for (const auto& info : cpus) {
        if (!info.online) continue;
        jb.begin_object();
        jb.kv("cpu", info.cpu);
        jb.kv("permitted", info.permitted);
        jb.kv("package_id", info.package_id);
        jb.kv("die_id", info.die_id);
        jb.kv("core_id", info.core_id);
        jb.kv("numa_node", info.numa_node);
        jb.kv("core_class", info.core_class);
        if (!info.core_type_sysfs.empty()) jb.kv("core_type_sysfs", info.core_type_sysfs);
        jb.kv("capacity", info.capacity);
        jb.kv("governor", info.governor);
        jb.kv("scaling_driver", info.scaling_driver);
        jb.kv("freq_min_khz", info.freq_min_khz);
        jb.kv("freq_max_khz", info.freq_max_khz);
        jb.kv("scaling_cur_khz", info.scaling_cur_khz);
        jb.key("siblings");
        jb.begin_array();
        for (int c : info.siblings) jb.value(c);
        jb.end_array();
        jb.end_object();
    }
    jb.end_array();
    jb.key("physical_cores");
    jb.begin_array();
    for (const auto& pc : cores) {
        jb.begin_object();
        jb.kv("index", pc.index);
        jb.kv("package_id", pc.package_id);
        jb.kv("die_id", pc.die_id);
        jb.kv("numa_node", pc.numa_node);
        jb.kv("core_id", pc.core_id);
        jb.kv("core_class", pc.core_class);
        jb.kv("representative_cpu", pc.representative_cpu);
        jb.key("cpus");
        jb.begin_array();
        for (int c : pc.cpus) jb.value(c);
        jb.end_array();
        jb.end_object();
    }
    jb.end_array();
    auto chosen = select_cores(3, "auto");
    if (chosen.size() == 3) {
        jb.key("selected_default");
        jb.begin_object();
        jb.kv("producer_cpu", chosen[0]);
        jb.kv("io_cpu", chosen[1]);
        jb.kv("control_cpu", chosen[2]);
        jb.end_object();
    } else {
        jb.kv("selected_default", nullptr);
    }
    jb.end_object();
}

PlacementValidation validate_single_ring_placement(
    const Topology& topo, int producer_cpu, int io_cpu,
    std::optional<int> competitor_cpu, bool allow_smt_sharing) {
    PlacementValidation v;
    auto check_cpu = [&](const char* name, int cpu) {
        const CpuInfo* info = topo.find_cpu(cpu);
        if (!info) {
            v.ok = false;
            v.errors.push_back(std::string(name) + " CPU " + std::to_string(cpu) +
                               " is not online");
            return false;
        }
        if (!info->permitted) {
            v.ok = false;
            v.errors.push_back(std::string(name) + " CPU " + std::to_string(cpu) +
                               " is not in the permitted CPU set " + topo.permitted.to_string());
            return false;
        }
        return true;
    };
    bool p_ok = check_cpu("producer", producer_cpu);
    bool i_ok = check_cpu("io", io_cpu);
    if (competitor_cpu) check_cpu("competitor", *competitor_cpu);
    if (!p_ok || !i_ok) return v;

    const PhysicalCore* pcore = topo.find_core_for_cpu(producer_cpu);
    const PhysicalCore* icore = topo.find_core_for_cpu(io_cpu);
    if (pcore && icore && pcore->index == icore->index) {
        v.ok = false;
        v.errors.push_back("producer CPU " + std::to_string(producer_cpu) +
                           " and I/O CPU " + std::to_string(io_cpu) +
                           " belong to the same physical core (" +
                           std::to_string(pcore->index) + ")");
    }
    if (competitor_cpu) {
        const PhysicalCore* ccore = topo.find_core_for_cpu(*competitor_cpu);
        if (ccore) {
            if (*competitor_cpu == io_cpu) {
                // Shared placement: the competitor shares the I/O CPU.
            } else if (icore && ccore->index == icore->index) {
                v.ok = false;
                v.errors.push_back("competitor CPU " + std::to_string(*competitor_cpu) +
                                   " is an SMT sibling of the I/O CPU " +
                                   std::to_string(io_cpu) + " on physical core " +
                                   std::to_string(ccore->index) +
                                   "; use the same logical CPU for shared placement");
            } else if (pcore && ccore->index == pcore->index) {
                v.ok = false;
                v.errors.push_back("competitor CPU " + std::to_string(*competitor_cpu) +
                                   " shares physical core " + std::to_string(ccore->index) +
                                   " with the producer");
            } else if (*competitor_cpu == producer_cpu) {
                v.warnings.push_back("competitor shares the producer CPU " +
                                     std::to_string(producer_cpu));
            }
        }
    }
    // Ensure no benchmark logical CPU is an SMT sibling of another unless the
    // shared placement intentionally puts both on the same logical CPU.
    if (pcore && icore) {
        auto has = [](const std::vector<int>& vec, int val) {
            return std::find(vec.begin(), vec.end(), val) != vec.end();
        };
        if (has(pcore->cpus, io_cpu) && producer_cpu != io_cpu && !allow_smt_sharing) {
            // already handled above
        }
    }
    if (!v.errors.empty()) v.ok = false;
    return v;
}

}  // namespace iowq
