#include "iowqbench/engine.hpp"

#include "iowqbench/cached_read.hpp"
#include "iowqbench/competitor.hpp"
#include "iowqbench/json.hpp"
#include "iowqbench/multi_ring.hpp"
#include "iowqbench/result.hpp"
#include "iowqbench/system_info.hpp"
#include "iowqbench/topology.hpp"
#include "iowqbench/write_workload.hpp"

#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifndef IOWQ_BENCH_GIT_COMMIT
#define IOWQ_BENCH_GIT_COMMIT "unknown"
#endif

namespace iowq {

std::atomic<bool> g_stop_requested{false};

namespace {

namespace fs = std::filesystem;

struct ResolvedPlacement {
    int producer_cpu = -1;
    int io_cpu = -1;
    int control_cpu = -1;
    int competitor_cpu = -1;
    Placement placement = Placement::Shared;
    std::string placement_str = "none";
    std::vector<int> selected_cpus;
};

int physical_core_index(const Topology& topo, int cpu) {
    const PhysicalCore* pc = topo.find_core_for_cpu(cpu);
    return pc ? pc->index : -1;
}

std::vector<int> candidate_cpus_for_class(const Topology& topo, const std::string& class_name) {
    std::vector<const PhysicalCore*> group;
    for (const auto& pc : topo.cores) {
        if (pc.representative_cpu < 0) continue;
        if (!class_name.empty() && pc.core_class != class_name) continue;
        const CpuInfo* ci = topo.find_cpu(pc.representative_cpu);
        if (!ci || !ci->permitted) continue;
        group.push_back(&pc);
    }
    std::sort(group.begin(), group.end(), [](const PhysicalCore* a, const PhysicalCore* b) {
        bool a0 = a->representative_cpu == 0;
        bool b0 = b->representative_cpu == 0;
        if (a0 != b0) return !a0;
        return a->representative_cpu < b->representative_cpu;
    });
    std::vector<int> out;
    out.reserve(group.size());
    for (const auto* pc : group) out.push_back(pc->representative_cpu);
    return out;
}

std::vector<int> choose_candidate_group(const Topology& topo, const std::string& requested_class,
                                        int min_needed, const std::vector<int>& explicit_cpus) {
    std::vector<std::string> order;
    if (requested_class == "auto" || requested_class.empty()) {
        // If explicit CPUs were supplied, prefer their core class so that auto
        // completion does not mix core types.
        std::string explicit_class;
        for (int cpu : explicit_cpus) {
            const CpuInfo* ci = topo.find_cpu(cpu);
            if (ci) { explicit_class = ci->core_class; break; }
        }
        if (!explicit_class.empty()) {
            order.push_back(explicit_class);
        }
        order.push_back("smt");
        order.push_back("single");
    } else {
        order.push_back(requested_class);
    }
    for (const auto& cls : order) {
        auto cands = candidate_cpus_for_class(topo, cls);
        if (static_cast<int>(cands.size()) >= min_needed) return cands;
    }
    // Fallback: all permitted cores, only if the requested/auto group could not
    // satisfy the request.
    return candidate_cpus_for_class(topo, "");
}

bool resolve_single_ring_placement(const Config& cfg, const Topology& topo,
                                   ResolvedPlacement& out, std::string* error) {
    const CompetitorMode cmode = static_cast<CompetitorMode>(cfg.competitor_mode);
    int p = cfg.producer_cpu;
    int io = cfg.io_cpu;
    int ctrl = cfg.control_cpu;
    int comp = cfg.competitor_cpu;

    bool need_ctrl = (cmode != CompetitorMode::None &&
                      cfg.placement == Placement::Dedicated && comp < 0 && ctrl < 0);
    bool need_comp_auto = false;  // competitor either follows io or control
    (void)need_comp_auto;
    int missing = 0;
    if (p < 0) missing++;
    if (io < 0) missing++;
    if (need_ctrl) missing++;

    std::vector<int> explicit_cpus;
    if (p >= 0) explicit_cpus.push_back(p);
    if (io >= 0) explicit_cpus.push_back(io);
    if (ctrl >= 0) explicit_cpus.push_back(ctrl);
    if (comp >= 0) explicit_cpus.push_back(comp);

    if (missing > 0) {
        auto candidates = choose_candidate_group(topo, cfg.core_class, std::max(missing, 1),
                                                 explicit_cpus);
        std::set<int> used_cores;
        for (int cpu : explicit_cpus) {
            int ci = physical_core_index(topo, cpu);
            if (ci >= 0) used_cores.insert(ci);
        }
        auto pick = [&](int& dst) -> bool {
            for (int cpu : candidates) {
                int ci = physical_core_index(topo, cpu);
                if (ci < 0 || used_cores.count(ci)) continue;
                dst = cpu;
                used_cores.insert(ci);
                return true;
            }
            return false;
        };
        if (p < 0 && !pick(p)) {
            if (error) *error = "could not auto-select a producer CPU";
            return false;
        }
        if (io < 0 && !pick(io)) {
            if (error) *error = "could not auto-select an I/O CPU";
            return false;
        }
        if (need_ctrl && !pick(ctrl)) {
            if (error) *error = "could not auto-select a dedicated control CPU";
            return false;
        }
    }
    if (p < 0 || io < 0) {
        if (error) *error = "producer and I/O CPUs could not be resolved";
        return false;
    }

    if (cmode == CompetitorMode::None) {
        comp = -1;
        out.placement_str = "none";
    } else if (comp >= 0) {
        if (cfg.placement_set) {
            if (cfg.placement == Placement::Shared && comp != io) {
                if (error) *error = "--placement shared requires --competitor-cpu equal to --io-cpu";
                return false;
            }
            if (cfg.placement == Placement::Dedicated && comp == io) {
                if (error) *error = "--placement dedicated requires a competitor CPU distinct from --io-cpu";
                return false;
            }
        }
        out.placement = (comp == io) ? Placement::Shared : Placement::Dedicated;
        out.placement_str = to_string(out.placement);
    } else if (cfg.placement == Placement::Shared) {
        comp = io;
        out.placement = Placement::Shared;
        out.placement_str = "shared";
    } else {
        if (ctrl < 0) {
            if (error) *error = "no control CPU available for --placement dedicated";
            return false;
        }
        comp = ctrl;
        if (comp == io) {
            if (error) *error = "--placement dedicated resolved competitor to the I/O CPU";
            return false;
        }
        out.placement = Placement::Dedicated;
        out.placement_str = "dedicated";
    }

    out.producer_cpu = p;
    out.io_cpu = io;
    out.control_cpu = ctrl;
    out.competitor_cpu = comp;
    out.selected_cpus.clear();
    for (int cpu : {p, io, comp}) {
        if (cpu >= 0 && std::find(out.selected_cpus.begin(), out.selected_cpus.end(), cpu) ==
                           out.selected_cpus.end())
            out.selected_cpus.push_back(cpu);
    }
    return true;
}

int pick_monitor_cpu(const Topology& topo, const std::vector<int>& used_cpus) {
    std::set<int> used_cores;
    for (int cpu : used_cpus) {
        int ci = physical_core_index(topo, cpu);
        if (ci >= 0) used_cores.insert(ci);
    }
    std::vector<const PhysicalCore*> cands;
    for (const auto& pc : topo.cores) {
        if (pc.representative_cpu < 0) continue;
        if (used_cores.count(pc.index)) continue;
        const CpuInfo* ci = topo.find_cpu(pc.representative_cpu);
        if (!ci || !ci->permitted) continue;
        cands.push_back(&pc);
    }
    std::sort(cands.begin(), cands.end(), [](const PhysicalCore* a, const PhysicalCore* b) {
        bool a0 = a->representative_cpu == 0;
        bool b0 = b->representative_cpu == 0;
        if (a0 != b0) return !a0;
        return a->representative_cpu < b->representative_cpu;
    });
    if (cands.empty()) return -1;
    return cands.front()->representative_cpu;
}

bool resolve_iowq_mask(const Config& cfg, const CpuSet& original_permitted, int producer_cpu,
                       int io_cpu, CpuSet& out, std::string* error) {
    switch (cfg.iowq_affinity) {
        case IowqAffinity::Io:
            out = CpuSet{};
            out.insert(io_cpu);
            break;
        case IowqAffinity::Submitter:
            out = CpuSet{};
            out.insert(producer_cpu);
            break;
        case IowqAffinity::All:
            out = original_permitted;
            break;
        case IowqAffinity::Explicit:
            out = cfg.explicit_iowq_cpus;
            break;
    }
    if (out.empty()) {
        if (error) *error = "resolved io-wq affinity mask is empty";
        return false;
    }
    if (!out.is_subset_of(original_permitted)) {
        if (error) {
            *error = "resolved io-wq affinity mask " + out.to_string() +
                     " is not a subset of the original permitted set " +
                     original_permitted.to_string();
        }
        return false;
    }
    return true;
}

std::string build_workers_join(const CpuSet& mask) { return mask.to_string(); }

std::string join_strings(const std::vector<std::string>& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ';';
        out += v[i];
    }
    return out;
}

void append_common_identity(TrialResult& r, const Config& cfg, const std::string& timestamp) {
    r.timestamp = timestamp.empty() ? iso8601_utc_now() : timestamp;
    r.machine_id = cfg.machine_id.empty() ? default_machine_id() : cfg.machine_id;
    r.kernel_version = kernel_release();
    r.benchmark_git_commit = cfg.git_commit;
    if (r.benchmark_git_commit.empty() || r.benchmark_git_commit == "unknown") {
        r.benchmark_git_commit = IOWQ_BENCH_GIT_COMMIT;
    }
    r.benchmark_binary_sha256 = cfg.binary_sha256;
    if (r.benchmark_binary_sha256.empty() || r.benchmark_binary_sha256 == "unknown") {
        r.benchmark_binary_sha256 = sha256_file(self_executable_path());
    }
    r.compiler_version = cfg.compiler_version;
    r.liburing_version = cfg.liburing_version;
    r.suite = cfg.suite;
    r.run_id = cfg.run_id;
    r.seed = cfg.seed;
    r.workload = to_string(cfg.workload);
    r.io_mode = to_string(cfg.io_mode);
    r.read_mode = to_string(cfg.read_pattern);
    r.submission_mode = cfg.submission_mode;
    r.queue_depth = cfg.queue_depth;
    r.block_size = cfg.block_size;
    r.file_count = cfg.file_count;
    r.fsync_frequency = cfg.fsync_frequency;
    r.warmup_seconds = cfg.warmup_seconds;
    r.measurement_seconds = cfg.measurement_seconds;
    r.repetition = cfg.repetition;
    r.config_id = cfg.config_id;
    r.config_label = cfg.config_label;
    r.baseline_id = cfg.baseline_id;
    r.competitor_duty_cycle = cfg.duty_cycle;
    r.competitor_burst_us = cfg.burst_us;
    r.competitor_policy_requested = cfg.competitor_policy;
    r.competitor_nice_requested = cfg.competitor_nice;
    r.trace_mode = to_string(cfg.trace);
    r.file_size_mib = cfg.effective_file_size_mib();
    r.max_write_bytes = cfg.max_write_bytes;
    r.burst_seconds = cfg.burst_seconds;
    r.idle_seconds = cfg.idle_seconds;
    r.worker_poll_interval_ms = cfg.worker_poll_ms;
    r.fsync_order = "";
}

std::string timestamp_now() { return iso8601_utc_now(); }

bool prepare_run_directory(Config& cfg, const std::string& machine_id,
                           const std::string& kernel, fs::path& dir, std::string* error,
                           std::vector<std::string>& warnings) {
    fs::path base = fs::path(cfg.output_dir) / sanitize_id(machine_id) /
                    sanitize_id(kernel) / sanitize_id(cfg.suite);
    std::error_code ec;
    fs::create_directories(base, ec);
    if (ec) {
        if (error) *error = "cannot create results base directory " + base.string() + ": " + ec.message();
        return false;
    }
    std::string run_id = sanitize_id(cfg.run_id);
    dir = base / run_id;
    int suffix = 1;
    while (fs::exists(dir, ec)) {
        suffix++;
        run_id = sanitize_id(cfg.run_id) + "-" + std::to_string(suffix);
        dir = base / run_id;
        if (suffix > 10000) {
            if (error) *error = "could not allocate a unique run directory";
            return false;
        }
    }
    if (suffix > 1) {
        warnings.push_back("run id already existed; stored as " + run_id);
        cfg.run_id = run_id;
    }
    if (!fs::create_directories(dir, ec) && ec) {
        if (error) *error = "cannot create run directory " + dir.string() + ": " + ec.message();
        return false;
    }
    return true;
}

void write_system_snapshot(const fs::path& dir, const Topology& topo) {
    JsonBuilder jb;
    jb.begin_object();
    jb.kv("timestamp", iso8601_utc_now());
    jb.kv("hostname", hostname_string());
    jb.kv("machine_id", default_machine_id());
    jb.kv("kernel_release", kernel_release());
    jb.kv("os", read_os_pretty_name());
    jb.kv("io_uring_disabled", read_int_file("/proc/sys/kernel/io_uring_disabled", 0));
    jb.kv("perf_event_paranoid", read_int_file("/proc/sys/kernel/perf_event_paranoid", 999));
    jb.kv("unprivileged_bpf_disabled", read_int_file("/proc/sys/kernel/unprivileged_bpf_disabled", 999));
    jb.key("topology");
    topo.append_inspect_json(jb);
    jb.end_object();
    write_text_file((dir / "system.json").string(), jb.str() + "\n");
}

void write_topology_snapshot(const fs::path& dir, const Topology& topo) {
    JsonBuilder jb;
    topo.append_inspect_json(jb);
    write_text_file((dir / "topology.json").string(), jb.str() + "\n");
}

void fill_selected_core_info(TrialResult& r, const Topology& topo,
                             const std::vector<int>& cpus) {
    r.selected_cpus = cpus;
    for (int cpu : cpus) {
        const CpuInfo* ci = topo.find_cpu(cpu);
        r.selected_core_classes.push_back(ci ? ci->core_class : "unknown");
        const PhysicalCore* pc = topo.find_core_for_cpu(cpu);
        r.selected_smt_siblings.push_back(pc ? pc->siblings : std::vector<int>{});
    }
}

void fill_iowq_fields(TrialResult& r, const IowqState& st) {
    r.requested_bounded_limit = st.requested_bounded;
    r.requested_unbounded_limit = st.requested_unbounded;
    r.previous_bounded_limit = st.previous_bounded;
    r.previous_unbounded_limit = st.previous_unbounded;
    r.effective_bounded_limit = st.effective_bounded;
    r.effective_unbounded_limit = st.effective_unbounded;
    r.bounded_worker_limit = static_cast<int>(st.effective_bounded);
    r.unbounded_worker_limit = static_cast<int>(st.effective_unbounded);
    r.limits_modified = st.limits_modified;
    r.iowq_affinity_requested_mask = st.requested_mask.to_string();
    r.iowq_affinity_effective_mask = st.expected_effective_mask.to_string();
    r.iowq_narrowed_by_user_mask = st.narrowed_by_user_mask;
}

void fill_latency_fields(TrialResult& r, const Histogram& h) {
    auto s = summarize_ns(h);
    if (s.count == 0) return;
    r.latency_samples = s.count;
    r.latency_min_us = s.min_us;
    r.latency_mean_us = s.mean_us;
    r.latency_stddev_us = s.stddev_us;
    r.latency_p50_us = s.p50_us;
    r.latency_p90_us = s.p90_us;
    r.latency_p95_us = s.p95_us;
    r.latency_p99_us = s.p99_us;
    r.latency_p999_us = s.p999_us;
    r.latency_p9999_us = s.p9999_us;
    r.latency_max_us = s.max_us;
}

}  // namespace

int run_inspect(const Config& cfg) {
    CpuSet original = current_affinity();
    Topology topo = discover_topology(&original);
    if (!cfg.inspect_json) {
        std::cout << "iowq-bench inspect\n";
        std::cout << "  hostname:        " << hostname_string() << "\n";
        std::cout << "  machine_id:      " << default_machine_id() << "\n";
        std::cout << "  kernel_release:  " << kernel_release() << "\n";
        std::cout << "  os:              " << read_os_pretty_name() << "\n";
        std::cout << "  clock:           CLOCK_MONOTONIC\n";
        std::cout << "  io_uring_disabled: " << read_int_file("/proc/sys/kernel/io_uring_disabled", 0) << "\n";
        std::cout << "  perf_event_paranoid: " << read_int_file("/proc/sys/kernel/perf_event_paranoid", 999) << "\n";
        std::cout << "  unprivileged_bpf_disabled: " << read_int_file("/proc/sys/kernel/unprivileged_bpf_disabled", 999) << "\n";
        std::cout << topo.inspect_text();
        return 0;
    }
    JsonBuilder jb;
    jb.begin_object();
    jb.kv("timestamp", iso8601_utc_now());
    jb.kv("hostname", hostname_string());
    jb.kv("machine_id", default_machine_id());
    jb.kv("kernel_release", kernel_release());
    jb.kv("os", read_os_pretty_name());
    jb.kv("compiler_version",
          std::string(
#ifdef __clang__
              "clang " __clang_version__
#else
              "g++ " __VERSION__
#endif
              ));
    jb.kv("liburing_version", std::to_string(IO_URING_VERSION_MAJOR) + "." +
                                  std::to_string(IO_URING_VERSION_MINOR));
    jb.kv("io_uring_disabled", read_int_file("/proc/sys/kernel/io_uring_disabled", 0));
    jb.kv("perf_event_paranoid", read_int_file("/proc/sys/kernel/perf_event_paranoid", 999));
    jb.kv("unprivileged_bpf_disabled", read_int_file("/proc/sys/kernel/unprivileged_bpf_disabled", 999));
    jb.key("topology");
    topo.append_inspect_json(jb);
    jb.end_object();
    std::cout << jb.str() << "\n";
    return 0;
}

int run_trial(Config cfg) {
    const std::string timestamp = timestamp_now();
    if (cfg.git_commit.empty() || cfg.git_commit == "unknown") {
        cfg.git_commit = IOWQ_BENCH_GIT_COMMIT;
    }
    const CpuSet original_permitted = current_affinity();
    Topology topo = discover_topology(&original_permitted);
    std::vector<std::string> warnings;

    fs::path run_dir;
    std::string dir_err;
    if (!prepare_run_directory(cfg, cfg.machine_id.empty() ? default_machine_id() : cfg.machine_id,
                               kernel_release(), run_dir, &dir_err, warnings)) {
        std::cerr << "error: " << dir_err << "\n";
        return 1;
    }
    write_topology_snapshot(run_dir, topo);
    write_system_snapshot(run_dir, topo);

    TrialResult r;
    append_common_identity(r, cfg, timestamp);
    r.topology_file = "topology.json";
    r.warnings = warnings;
    r.producer_cpu = cfg.producer_cpu >= 0 ? std::optional<int>(cfg.producer_cpu) : std::nullopt;
    r.io_cpu = cfg.io_cpu >= 0 ? std::optional<int>(cfg.io_cpu) : std::nullopt;
    r.competitor_cpu = cfg.competitor_cpu >= 0 ? std::optional<int>(cfg.competitor_cpu) : std::nullopt;
    r.competitor_mode = to_string(static_cast<CompetitorMode>(cfg.competitor_mode));
    r.valid = false;
    r.invalid_reason = "trial did not reach completion";

    auto write_result_and_config = [&]() {
        for (const auto& w : warnings) {
            if (std::find(r.warnings.begin(), r.warnings.end(), w) == r.warnings.end())
                r.warnings.push_back(w);
        }
        write_config_json((run_dir / "config.json").string(), cfg, topo, r);
        r.write_json((run_dir / "trial.json").string());
    };
    auto early_fail = [&](const std::string& reason) -> int {
        r.valid = false;
        r.invalid_reason = reason;
        write_result_and_config();
        std::cerr << "error: " << reason << "\n";
        return 1;
    };

    // Trace attach window (collector is started externally by scripts/run.py).
    if (cfg.startup_delay_ms > 0) {
        int remaining_ms = cfg.startup_delay_ms;
        while (remaining_ms > 0 && !g_stop_requested.load()) {
            int chunk = std::min(remaining_ms, 50);
            struct timespec ts {0, static_cast<long>(chunk) * 1000000L};
            nanosleep(&ts, nullptr);
            remaining_ms -= chunk;
        }
    }

    const CompetitorMode cmode = static_cast<CompetitorMode>(cfg.competitor_mode);
    const bool is_multi = cfg.workload == Workload::MultiRing;
    const bool is_read = cfg.workload == Workload::CachedRead;
    const bool is_write = is_write_workload(cfg.workload);

    ResolvedPlacement placement;
    std::vector<int> multi_cores;
    int multi_io_core = -1;
    if (is_multi) {
        std::string err;
        multi_cores = topo.select_cores(cfg.workers, cfg.core_class, &err);
        if (multi_cores.size() < static_cast<size_t>(cfg.workers)) {
            return early_fail("multi-ring placement: " + (err.empty() ? "not enough physical cores" : err));
        }
        if (cfg.multi_ring_mode == MultiRingMode::Dedicated ||
            cfg.multi_ring_mode == MultiRingMode::Opportunistic) {
            multi_io_core = multi_cores.back();
        }
        placement.selected_cpus = multi_cores;
        placement.placement_str = "multi-ring-" + to_string(cfg.multi_ring_mode);
        fill_selected_core_info(r, topo, multi_cores);
        r.placement = placement.placement_str;
    } else {
        std::string err;
        if (!resolve_single_ring_placement(cfg, topo, placement, &err)) {
            return early_fail("placement: " + err);
        }
        PlacementValidation v = validate_single_ring_placement(
            topo, placement.producer_cpu, placement.io_cpu,
            placement.competitor_cpu >= 0 ? std::optional<int>(placement.competitor_cpu)
                                          : std::nullopt,
            cfg.allow_smt_sharing);
        if (!v.ok && cfg.allow_smt_sharing) {
            std::vector<std::string> remaining;
            for (const auto& e : v.errors) {
                if (e.find("SMT sibling") != std::string::npos ||
                    e.find("same physical core") != std::string::npos ||
                    e.find("shares physical core") != std::string::npos) {
                    warnings.push_back("allowed by --allow-smt-sharing: " + e);
                } else {
                    remaining.push_back(e);
                }
            }
            v.errors = remaining;
            v.ok = v.errors.empty();
        }
        for (const auto& w : v.warnings) warnings.push_back(w);
        for (const auto& e : v.errors) warnings.push_back("placement error: " + e);
        if (!v.ok) {
            std::string msg = "invalid placement";
            if (!v.errors.empty()) msg += ": " + v.errors.front();
            return early_fail(msg);
        }
        fill_selected_core_info(r, topo, placement.selected_cpus);
        r.placement = placement.placement_str;
        r.producer_cpu = placement.producer_cpu;
        r.io_cpu = placement.io_cpu;
        r.competitor_cpu = placement.competitor_cpu >= 0
                               ? std::optional<int>(placement.competitor_cpu)
                               : std::nullopt;
    }

    const std::vector<int>& used_cpus = is_multi ? multi_cores : placement.selected_cpus;
    const int monitor_cpu = pick_monitor_cpu(topo, used_cpus);
    if (monitor_cpu < 0) warnings.push_back("no spare physical core for monitor thread; monitor unpinned");
    r.monitor_cpu = monitor_cpu;

    const ClockCalibration clock = calibrate_clock();
    r.clock_name = clock.clock_name;
    r.clock_resolution_ns = static_cast<double>(clock.resolution_ns);
    r.clock_overhead_ns = clock.overhead_ns;

    std::unique_ptr<CachedReadWorkload> read_wl;
    std::unique_ptr<WriteWorkload> write_wl;
    std::unique_ptr<MultiRingWorkload> multi_wl;
    std::unique_ptr<Competitor> competitor;
    std::unique_ptr<WorkerMonitor> monitor;
    CpuSet iowq_mask;
    IowqState single_iowq_state;
    IowqState* iowq_state_ptr = &single_iowq_state;
    std::vector<CpuSet> monitor_expected_masks;
    bool workload_setup_done = false;
    bool monitor_started = false;
    bool workers_started = false;
    bool uses_ring = false;
    uint64_t file_size_bytes = 0;
    std::string file_size_scope = "read file bytes";

    if (is_multi) {
        if (cfg.iowq_affinity != IowqAffinity::Io || cfg.iowq_affinity_text != "io") {
            warnings.push_back("multi-ring uses its per-mode ring affinity policy; --iowq-affinity is ignored");
        }
        multi_wl = std::make_unique<MultiRingWorkload>();
        std::string err;
        if (!multi_wl->setup(cfg, multi_cores, multi_io_core, &err)) {
            return early_fail("multi-ring setup: " + err);
        }
        if (!multi_wl->start_workers(&err)) {
            multi_wl->finish();
            return early_fail("multi-ring worker init: " + err);
        }
        workers_started = true;
        workload_setup_done = true;
        uses_ring = true;
        file_size_bytes = multi_wl->file_size_bytes();
        file_size_scope = "read file bytes";
        monitor_expected_masks = multi_wl->expected_worker_masks();
        iowq_state_ptr = const_cast<IowqState*>(&multi_wl->first_iowq_state());
        r.io_cpu = (cfg.multi_ring_mode == MultiRingMode::Shared)
                       ? std::nullopt
                       : std::optional<int>(multi_wl->io_core_cpu());
        r.producer_cpu = std::nullopt;
        r.competitor_cpu = std::nullopt;
        r.competitor_mode = "none";
        r.competitor_policy = std::nullopt;
        r.competitor_nice = std::nullopt;
    } else {
        if (!resolve_iowq_mask(cfg, original_permitted, placement.producer_cpu,
                               placement.io_cpu, iowq_mask, &dir_err)) {
            return early_fail("io-wq affinity: " + dir_err);
        }
        // Pin the producer before creating rings so the saved userspace mask
        // and the kernel-requested io-wq mask interact exactly as in the app.
        if (!pin_current_thread(placement.producer_cpu, &dir_err)) {
            return early_fail("producer pinning: " + dir_err);
        }
        if (is_read) {
            read_wl = std::make_unique<CachedReadWorkload>();
            if (!read_wl->setup(cfg, placement.producer_cpu, original_permitted, iowq_mask, &dir_err)) {
                return early_fail("cached-read setup: " + dir_err);
            }
            single_iowq_state = read_wl->iowq_state();
            uses_ring = read_wl->uses_ring();
            file_size_bytes = read_wl->file_size_bytes();
            r.ring_entries = read_wl->ring_entries();
            file_size_scope = "read file bytes";
        } else if (is_write) {
            write_wl = std::make_unique<WriteWorkload>();
            if (!write_wl->setup(cfg, placement.producer_cpu, iowq_mask, &dir_err)) {
                return early_fail("write setup: " + dir_err);
            }
            single_iowq_state = write_wl->iowq_state();
            uses_ring = write_wl->uses_ring();
            file_size_bytes = write_wl->file_size_bytes();
            file_size_scope = "per-file bytes";
            r.fsync_order = write_wl->fsync_order();
            r.test_directory = cfg.test_directory;
            r.test_run_directory = write_wl->test_run_directory();
            r.test_directory_created = write_wl->test_directory_created();
            r.fs_type = write_wl->fs_type();
            r.fs_mount_point = write_wl->fs_mount_point();
            r.fs_device = write_wl->fs_device();
            unsigned per_slot = cfg.workload == Workload::SameFileFsync ? 4u : 2u;
            r.ring_entries = static_cast<unsigned>(std::max(32, cfg.queue_depth * static_cast<int>(per_slot) + 16));
        } else {
            return early_fail("unsupported workload");
        }
        workload_setup_done = true;
        if (uses_ring) monitor_expected_masks.push_back(single_iowq_state.expected_effective_mask);
        iowq_state_ptr = &single_iowq_state;
    }

    r.uses_ring = uses_ring;
    r.file_size_bytes = file_size_bytes;
    r.file_size_scope = file_size_scope;
    fill_iowq_fields(r, *iowq_state_ptr);
    if (!uses_ring) {
        r.requested_affinity = "none";
        r.effective_affinity = "none";
        r.iowq_affinity_requested_mask = "none";
        r.iowq_affinity_effective_mask = "none";
        r.bounded_worker_limit = 0;
        r.unbounded_worker_limit = 0;
        r.effective_bounded_limit = 0;
        r.effective_unbounded_limit = 0;
        r.requested_bounded_limit = static_cast<unsigned>(cfg.bounded_worker_limit);
        r.requested_unbounded_limit = static_cast<unsigned>(cfg.unbounded_worker_limit);
    } else {
        r.requested_affinity = iowq_state_ptr->requested_mask.to_string();
        r.effective_affinity = iowq_state_ptr->expected_effective_mask.to_string();
        if (iowq_state_ptr->narrowed_by_user_mask) {
            warnings.push_back("io-wq requested mask " + r.requested_affinity +
                               " overlaps the producer userspace mask and is narrowed to " +
                               r.effective_affinity);
        }
    }

    // Competitor configuration (single-ring workloads only).
    CompetitorStats comp_stats;
    if (!is_multi && cmode != CompetitorMode::None) {
        CompetitorConfig cc;
        cc.mode = cmode;
        cc.cpu = placement.competitor_cpu;
        cc.policy = cfg.competitor_policy;
        cc.nice = cfg.competitor_nice;
        cc.duty_cycle = cfg.duty_cycle;
        cc.burst_us = cfg.burst_us;
        cc.sleep_us = cfg.sleep_us;
        cc.spin_us = cfg.spin_us;
        cc.adaptive_notify_every = cfg.adaptive_notify_every;
        competitor = std::make_unique<Competitor>(cc);
    } else {
        CompetitorConfig cc;
        cc.mode = CompetitorMode::None;
        competitor = std::make_unique<Competitor>(cc);
    }

    // Worker monitor.
    MonitorConfig mc;
    mc.poll_ms = cfg.worker_poll_ms;
    mc.expected_effective_masks = monitor_expected_masks;
    mc.expect_producer_other_nice0 = true;
    // In opportunistic multi-ring, the nice+19 application worker owns a ring;
    // io-wq workers cloned from that submitting thread legitimately inherit
    // nice +19. Single-ring runs still require OTHER/nice 0 so competitor
    // priority is never leaked to I/O workers.
    if (is_multi && cfg.multi_ring_mode == MultiRingMode::Opportunistic)
        mc.expected_nices = {0, 19};
    mc.monitor_cpu = monitor_cpu;
    mc.target_pid = static_cast<int>(getpid());
    monitor = std::make_unique<WorkerMonitor>(mc);

    (void)workload_setup_done;

    if (!competitor->start()) {
        std::string err = "competitor init: " + competitor->init_error();
        if (multi_wl) multi_wl->finish();
        if (read_wl) read_wl->cleanup();
        if (write_wl) write_wl->cleanup();
        r.test_directory_created = write_wl ? write_wl->test_directory_created() : false;
        r.fs_cleaned = write_wl ? write_wl->fs_cleaned() : false;
        return early_fail(err);
    }
    monitor->start();
    monitor_started = true;

    bool measurement_ran = false;
    WorkloadStats warmup_stats, stats;
    MultiRingOutcome multi_warmup, multi_outcome;
    std::string phase_error;
    bool warmup_ok = true;

    auto run_phase_dispatch = [&](double seconds, bool measurement, WorkloadStats& wstats,
                                  MultiRingOutcome& mout, std::string* err) -> bool {
        if (is_multi) {
            return multi_wl->run_phase(seconds, g_stop_requested, cfg.watchdog_seconds, mout, err);
        }
        if (is_read) {
            return read_wl->run_phase(seconds, competitor.get(), g_stop_requested,
                                      cfg.watchdog_seconds, wstats, err);
        }
        return write_wl->run_phase(seconds, competitor.get(), g_stop_requested,
                                   cfg.watchdog_seconds, wstats, err);
    };

    if (cfg.warmup_seconds > 0 && !g_stop_requested.load()) {
        monitor->set_phase(RunPhase::Warmup);
        std::string err;
        if (!run_phase_dispatch(cfg.warmup_seconds, false, warmup_stats, multi_warmup, &err)) {
            warmup_ok = false;
            phase_error = "warmup: " + err;
        } else if (is_write && warmup_stats.bytes_limit_reached) {
            warmup_ok = false;
            phase_error = "warmup: write byte cap reached before measurement";
        }
        if (g_stop_requested.load()) {
            warmup_ok = false;
            if (phase_error.empty()) phase_error = "interrupted by signal during warmup";
        }
    }
    if (is_write && write_wl && write_wl->bytes_limit_reached() && warmup_ok) {
        warmup_ok = false;
        phase_error = "write byte cap reached before measurement";
    }

    struct Snapshot {
        IoSnapshot io;
        uint64_t cpu_ns = 0;
        std::optional<uint64_t> migrations;
        uint64_t comp_work_units = 0;
        std::optional<uint64_t> comp_runtime_ns;
        uint64_t time_ns = 0;
    };
    auto capture = [&]() -> Snapshot {
        Snapshot s;
        s.io = read_io_snapshot();
        s.cpu_ns = process_cpu_time_ns();
        s.migrations = process_cpu_migrations();
        s.comp_work_units = competitor->active() ? competitor->work_units() : 0;
        int tid = competitor->tid();
        if (tid > 0) s.comp_runtime_ns = read_task_schedstat_runtime_ns(tid);
        s.time_ns = now_monotonic_ns();
        return s;
    };

    Snapshot snap0, snap1;
    if (warmup_ok && !g_stop_requested.load()) {
        monitor->set_phase(RunPhase::Measurement);
        snap0 = capture();
        std::string err;
        measurement_ran = run_phase_dispatch(cfg.measurement_seconds, true, stats, multi_outcome, &err);
        snap1 = capture();
        r.measurement_start_ns = snap0.time_ns;
        r.measurement_end_ns = snap1.time_ns;
        if (!measurement_ran) {
            phase_error = "measurement: " + err;
        }
    }

    if (cfg.cooldown_seconds > 0 || phase_error.empty()) {
        monitor->set_phase(RunPhase::Cooldown);
        double remaining = cfg.cooldown_seconds;
        while (remaining > 0.0 && !g_stop_requested.load()) {
            double chunk = std::min(remaining, 0.05);
            struct timespec ts {0, static_cast<long>(chunk * 1e9)};
            nanosleep(&ts, nullptr);
            remaining -= chunk;
        }
    }

    // Shutdown sequence: stop competitor, let workers exit, observe exits.
    monitor->set_phase(RunPhase::Shutdown);
    competitor->stop();
    comp_stats = competitor->stats();
    if (is_multi) {
        multi_wl->finish();
    } else if (read_wl) {
        read_wl->cleanup();
    } else if (write_wl) {
        write_wl->cleanup();
    }
    {
        int wait_ms = std::max(100, cfg.worker_poll_ms * 4);
        struct timespec ts {0, static_cast<long>(wait_ms) * 1000000L};
        nanosleep(&ts, nullptr);
    }
    monitor->set_phase(RunPhase::Done);
    monitor->stop();
    WorkerStats wstats = monitor->stats();

    // Persist worker lifecycle and histograms.
    if (monitor->write_workers_csv((run_dir / "workers.csv").string())) {
        r.worker_lifetimes_file = "workers.csv";
    }
    const Histogram& lat_hist = is_multi ? multi_outcome.merged_latency_ns : stats.latency_ns;
    if (lat_hist.count() > 0 && lat_hist.write_csv((run_dir / "latency_histogram.csv").string())) {
        r.latency_histogram_file = "latency_histogram.csv";
    }

    if (write_wl) {
        r.test_directory = cfg.test_directory;
        r.test_run_directory = write_wl->test_run_directory();
        r.test_directory_created = write_wl->test_directory_created();
        r.fs_cleaned = write_wl->fs_cleaned();
        r.fs_type = write_wl->fs_type();
        r.fs_mount_point = write_wl->fs_mount_point();
        r.fs_device = write_wl->fs_device();
        r.fsync_order = write_wl->fsync_order();
        r.file_size_bytes = write_wl->file_size_bytes();
        r.bytes_limit_reached = write_wl->bytes_limit_reached() || stats.bytes_limit_reached ||
                                warmup_stats.bytes_limit_reached;
        r.max_write_bytes = cfg.max_write_bytes;
    }

    // Fill measurement metrics.
    double elapsed = 0.0;
    uint64_t completed = 0, failed = 0;
    uint64_t logical_bytes = 0, write_bytes = 0, write_ops = 0, fsync_ops = 0;
    uint64_t content_checks = 0, content_mismatches = 0, short_reads = 0, short_writes = 0;
    uint64_t latency_samples = 0;
    if (is_multi) {
        elapsed = multi_outcome.elapsed_seconds;
        completed = multi_outcome.completed_operations;
        failed = multi_outcome.failed_operations;
        logical_bytes = multi_outcome.logical_read_bytes;
        content_checks = multi_outcome.content_checks;
        content_mismatches = multi_outcome.content_mismatches;
        latency_samples = multi_outcome.latency_samples;
    } else {
        elapsed = stats.elapsed_seconds;
        completed = stats.completed_operations;
        failed = stats.failed_operations;
        logical_bytes = stats.logical_read_bytes;
        write_bytes = stats.write_bytes;
        write_ops = stats.write_operations;
        fsync_ops = stats.fsync_operations;
        content_checks = stats.content_checks;
        content_mismatches = stats.content_mismatches;
        short_reads = stats.short_reads;
        short_writes = stats.short_writes;
        latency_samples = stats.latency_samples;
    }
    r.measurement_elapsed_seconds = elapsed;
    r.completed_operations = completed;
    r.failed_operations = failed;
    r.content_checks = content_checks;
    r.content_mismatches = content_mismatches;
    r.short_reads = short_reads;
    r.short_writes = short_writes;
    r.latency_samples = latency_samples;
    r.write_operations = write_ops;
    r.fsync_operations = fsync_ops;
    r.write_bytes = write_bytes;
    if (measurement_ran && elapsed > 0.0) {
        r.iops = static_cast<double>(completed) / elapsed;
        uint64_t bytes = is_write ? write_bytes : logical_bytes;
        r.bandwidth_mib_s = static_cast<double>(bytes) / elapsed / (1024.0 * 1024.0);
    }
    fill_latency_fields(r, lat_hist);
    if (!is_multi) {
        if (stats.prep_ns.count() > 0) r.prep_mean_us = stats.prep_ns.mean() / 1000.0;
        if (stats.submit_syscall_ns.count() > 0)
            r.submit_syscall_mean_us = stats.submit_syscall_ns.mean() / 1000.0;
        if (stats.completion_processing_ns.count() > 0)
            r.completion_processing_mean_us = stats.completion_processing_ns.mean() / 1000.0;
    }

    // Process-wide snapshots and derived counters.
    if (measurement_ran && snap1.time_ns >= snap0.time_ns) {
        double wall = ns_to_s(snap1.time_ns - snap0.time_ns);
        r.wall_time_seconds = wall;
        r.cpu_time_seconds = snap1.cpu_ns >= snap0.cpu_ns
                                 ? ns_to_s(snap1.cpu_ns - snap0.cpu_ns)
                                 : 0.0;
        r.io_snapshot_ok = snap0.io.proc_io_ok && snap1.io.proc_io_ok;
        auto delta = [](uint64_t a, uint64_t b) { return b >= a ? b - a : 0; };
        r.rchar_delta = delta(snap0.io.rchar, snap1.io.rchar);
        r.wchar_delta = delta(snap0.io.wchar, snap1.io.wchar);
        r.syscr_delta = delta(snap0.io.syscr, snap1.io.syscr);
        r.syscw_delta = delta(snap0.io.syscw, snap1.io.syscw);
        r.storage_read_bytes_delta = delta(snap0.io.read_bytes, snap1.io.read_bytes);
        r.storage_write_bytes_delta = delta(snap0.io.write_bytes, snap1.io.write_bytes);
        r.minor_faults_delta = delta(snap0.io.minor_faults, snap1.io.minor_faults);
        r.major_faults_delta = delta(snap0.io.major_faults, snap1.io.major_faults);
        r.voluntary_ctx_switches = delta(snap0.io.voluntary_ctx_switches, snap1.io.voluntary_ctx_switches);
        r.nonvoluntary_ctx_switches = delta(snap0.io.nonvoluntary_ctx_switches, snap1.io.nonvoluntary_ctx_switches);
        if (r.io_snapshot_ok)
            r.context_switches = r.voluntary_ctx_switches + r.nonvoluntary_ctx_switches;
        if (snap0.migrations && snap1.migrations && *snap1.migrations >= *snap0.migrations) {
            r.cpu_migrations = *snap1.migrations - *snap0.migrations;
        }
        if (competitor->active() && elapsed > 0.0) {
            uint64_t wd = snap1.comp_work_units >= snap0.comp_work_units
                              ? snap1.comp_work_units - snap0.comp_work_units
                              : 0;
            r.competitor_compute_rate = static_cast<double>(wd) / elapsed;
            if (snap0.comp_runtime_ns && snap1.comp_runtime_ns &&
                *snap1.comp_runtime_ns >= *snap0.comp_runtime_ns) {
                r.competitor_cpu_time_seconds = ns_to_s(*snap1.comp_runtime_ns - *snap0.comp_runtime_ns);
                r.competitor_utilization = elapsed > 0.0
                                               ? r.competitor_cpu_time_seconds / elapsed
                                               : 0.0;
            }
        }
    }
    r.competitor_work_units_total = comp_stats.work_units_total;
    r.competitor_checksum = comp_stats.checksum;
    r.competitor_yield_calls = comp_stats.yield_calls_total;
    r.competitor_sleep_calls = comp_stats.sleep_calls_total;
    r.competitor_adaptive_parks = comp_stats.adaptive_parks_total;
    r.competitor_adaptive_wakeups = comp_stats.adaptive_wakeups_total;
    r.competitor_notifications = comp_stats.notification_count;
    r.competitor_notification_cost_ns_total = comp_stats.notification_cost_ns_total;
    r.competitor_policy_effective = comp_stats.policy_effective;
    r.competitor_nice_effective = comp_stats.nice_effective;
    r.competitor_policy_ok = comp_stats.policy_ok;
    r.competitor_affinity_ok = comp_stats.affinity_ok;
    r.competitor_affinity_effective = comp_stats.affinity_effective;
    if (cmode != CompetitorMode::None && !is_multi) {
        r.competitor_policy = cfg.competitor_policy;
        int pol_value = SCHED_OTHER;
        parse_policy(cfg.competitor_policy, pol_value);
        if (pol_value != SCHED_IDLE) r.competitor_nice = cfg.competitor_nice;
    } else {
        r.competitor_policy = std::nullopt;
        r.competitor_nice = std::nullopt;
    }

    // Worker monitor summary.
    r.worker_creations = wstats.worker_creations;
    r.worker_exits = wstats.worker_exits;
    r.peak_workers = wstats.peak_workers;
    r.worker_creations_total = wstats.worker_creations_total;
    r.worker_exits_total = wstats.worker_exits_total;
    r.worker_exits_warmup = wstats.worker_exits_warmup;
    r.worker_exits_cooldown = wstats.worker_exits_cooldown;
    r.worker_exits_shutdown = wstats.worker_exits_shutdown;
    r.peak_workers_overall = wstats.peak_workers_overall;
    r.worker_alive_at_end = wstats.alive_at_end;
    r.worker_source = wstats.source;
    r.worker_poll_interval_ms = cfg.worker_poll_ms;
    r.worker_affinity_mismatches = wstats.affinity_mismatches;
    r.worker_affinity_narrowed = wstats.affinity_narrowed;
    r.worker_policy_mismatches = wstats.policy_mismatches;
    r.worker_observed_policies = wstats.observed_policies;
    r.worker_observed_nices = wstats.observed_nices;
    for (const auto& m : wstats.observed_masks) r.worker_observed_masks.push_back(m.to_string());
    if (!wstats.observed_masks.empty()) {
        std::string eff;
        for (const auto& m : wstats.observed_masks) {
            if (!eff.empty()) eff += ';';
            eff += m.to_string();
        }
        r.effective_affinity = eff;
        if (is_multi) r.iowq_affinity_effective_mask = eff;
    }
    if (uses_ring && !r.worker_lifetimes_file.empty()) {
        // workers file written above
    }

    if (is_multi) {
        r.multi_ring_json = multi_wl->multi_ring_json(multi_outcome, elapsed);
        r.requested_affinity = multi_wl->requested_mask_union().to_string();
        r.effective_affinity = wstats.observed_masks.empty()
                                   ? multi_wl->effective_mask_union().to_string()
                                   : r.effective_affinity;
        r.iowq_affinity_requested_mask = multi_wl->requested_mask_union().to_string();
        if (wstats.observed_masks.empty())
            r.iowq_affinity_effective_mask = multi_wl->effective_mask_union().to_string();
        r.competitor_mode = "none";
        r.competitor_policy = std::nullopt;
        r.competitor_nice = std::nullopt;
        r.competitor_compute_rate = std::nullopt;
        r.fsync_order = "none";
    }

    // Validity assessment.
    r.valid = true;
    r.invalid_reason = std::nullopt;
    auto invalidate = [&](const std::string& reason) {
        if (r.valid) {
            r.valid = false;
            r.invalid_reason = reason;
        }
    };
    auto warn = [&](const std::string& msg) {
        if (std::find(warnings.begin(), warnings.end(), msg) == warnings.end())
            warnings.push_back(msg);
    };

    if (!phase_error.empty()) invalidate(phase_error);
    if (is_write && (stats.bytes_limit_reached || warmup_stats.bytes_limit_reached ||
                     r.bytes_limit_reached)) {
        invalidate("write_byte_limit_reached");
    }
    if (r.completed_operations == 0) invalidate("no_completed_operations");
    if (content_mismatches > 0) invalidate("content_mismatch");
    if (wstats.affinity_mismatches > 0) {
        invalidate("worker_affinity_mismatch");
        warn("worker affinity mismatch observed on " + std::to_string(wstats.affinity_mismatches) +
             " worker(s); expected " + r.iowq_affinity_effective_mask);
    }
    if (wstats.policy_mismatches > 0) {
        invalidate("worker_policy_mismatch");
        warn("worker scheduling policy/nice mismatch observed on " +
             std::to_string(wstats.policy_mismatches) + " worker(s)");
    }
    if (!is_multi) {
        if (cmode != CompetitorMode::None) {
            if (!comp_stats.init_ok) invalidate("competitor_init_failed: " + comp_stats.error);
            if (!comp_stats.policy_ok) invalidate("competitor_policy_mismatch: " + comp_stats.error);
            if (!comp_stats.affinity_ok) invalidate("competitor_affinity_mismatch");
        }
    }
    if (is_read || is_multi) {
        const uint64_t logical = is_multi ? multi_outcome.logical_read_bytes : stats.logical_read_bytes;
        if (r.storage_read_bytes_delta > 0) {
            if (r.storage_read_bytes_delta > std::max<uint64_t>(4ULL * 1024 * 1024, logical / 20)) {
                invalidate("unexpected_storage_reads");
                warn("unexpected storage reads during cached-read measurement: " +
                     std::to_string(r.storage_read_bytes_delta) + " bytes");
            } else {
                warn("minor storage reads during cached-read measurement: " +
                     std::to_string(r.storage_read_bytes_delta) + " bytes");
            }
        }
        if (r.major_faults_delta > 100) {
            invalidate("major_page_faults");
            warn("significant major page faults during measurement: " +
                 std::to_string(r.major_faults_delta));
        } else if (r.major_faults_delta > 0) {
            warn("major page faults during measurement: " + std::to_string(r.major_faults_delta));
        }
        if (r.minor_faults_delta > 10000) {
            warn("significant minor page faults during measurement: " +
                 std::to_string(r.minor_faults_delta));
        }
    }
    if (is_write && r.bytes_limit_reached) {
        warn("write byte cap reached; measurement may have been truncated");
    }
    if (uses_ring && (cfg.workload == Workload::CachedRead || is_multi) &&
        cfg.io_mode == IoMode::ForcedAsync) {
        if (wstats.observed_workers_total == 0) {
            r.worker_offload_verification =
                "unverified: no tracing; procfs snapshots observed 0 workers";
        } else {
            r.worker_offload_verification =
                "procfs observed " + std::to_string(wstats.observed_workers_total) +
                " iou-wrk thread(s); per-request offload requires tracing";
        }
    } else if (uses_ring) {
        r.worker_offload_verification =
            "natural execution; offload is kernel-selected (requires tracing to attribute)";
    } else {
        r.worker_offload_verification = "not applicable (sync mode)";
    }
    if (r.iowq_narrowed_by_user_mask) {
        warn("io-wq affinity " + r.iowq_affinity_requested_mask +
             " was narrowed by the producer's saved userspace mask to " +
             r.iowq_affinity_effective_mask);
    }
    if (cfg.bounded_worker_limit > 0 &&
        r.effective_bounded_limit != static_cast<unsigned>(cfg.bounded_worker_limit)) {
        warn("bounded worker limit requested " + std::to_string(cfg.bounded_worker_limit) +
             ", effective " + std::to_string(r.effective_bounded_limit));
    }
    if (cfg.unbounded_worker_limit > 0 &&
        r.effective_unbounded_limit != static_cast<unsigned>(cfg.unbounded_worker_limit)) {
        warn("unbounded worker limit requested " + std::to_string(cfg.unbounded_worker_limit) +
             ", effective " + std::to_string(r.effective_unbounded_limit));
    }
    if (cfg.trace != TraceMode::Off && r.trace_summary_file.empty()) {
        warn("tracing was requested (" + to_string(cfg.trace) +
             ") but no trace summary was attached by the collector; untraced metrics only");
    }
    if (!is_multi && (is_read || is_write) && r.competitor_policy.has_value()) {
        // If policy is IDLE, record nice as null in the required field.
        if (lower(r.competitor_policy.value()) == "idle") r.competitor_nice = std::nullopt;
    }

    r.warnings = warnings;
    r.clock_resolution_ns = static_cast<double>(clock.resolution_ns);
    r.clock_overhead_ns = clock.overhead_ns;
    r.trace_enabled = cfg.trace != TraceMode::Off;
    r.trace_mode = to_string(cfg.trace);
    if (write_wl) {
        r.fs_cleaned = write_wl->fs_cleaned();
        r.test_directory_created = write_wl->test_directory_created();
    }

    write_result_and_config();
    // Print a concise summary.
    std::cout << "run_id=" << cfg.run_id << " valid=" << (r.valid ? "true" : "false");
    if (!r.valid && r.invalid_reason) std::cout << " reason=" << *r.invalid_reason;
    if (r.iops) std::cout << " iops=" << std::fixed << std::setprecision(1) << *r.iops;
    if (r.latency_p99_us) std::cout << " p99_us=" << std::fixed << std::setprecision(2) << *r.latency_p99_us;
    std::cout << " output=" << run_dir.string() << "\n";
    return r.valid ? 0 : 1;
}

}  // namespace iowq
