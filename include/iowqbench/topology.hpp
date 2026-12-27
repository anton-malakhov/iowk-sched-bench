#pragma once

#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"
#include "iowqbench/json.hpp"

#include <optional>
#include <string>
#include <vector>

namespace iowq {

struct CpuInfo {
    int cpu = -1;
    bool online = false;
    bool permitted = false;
    int package_id = 0;
    int die_id = 0;
    int core_id = -1;
    int numa_node = 0;
    int capacity = -1;
    std::vector<int> siblings;
    std::string core_class = "single";  // "smt" or "single" (inferred)
    std::string core_type_sysfs;        // /topology/core_type when exposed
    std::string governor;
    std::string scaling_driver;
    long freq_min_khz = 0;
    long freq_max_khz = 0;
    long scaling_cur_khz = 0;
};

struct PhysicalCore {
    int index = -1;
    int package_id = 0;
    int die_id = 0;
    int numa_node = 0;
    int core_id = -1;
    std::string core_class = "single";
    std::string core_type;
    std::vector<int> cpus;       // all known logical CPUs in this physical core
    std::vector<int> siblings;   // alias kept explicit for clarity
    int representative_cpu = -1; // lowest permitted online CPU in the core
};

struct Topology {
    std::vector<CpuInfo> cpus;  // indexed by logical CPU id, holes have cpu == -1
    std::vector<PhysicalCore> cores;
    CpuSet online;
    CpuSet permitted;
    int max_cpu_id = -1;
    int numa_nodes = 1;
    long l3_cache_kb = 0;
    bool hybrid_suspected = false;
    std::vector<std::string> warnings;

    const CpuInfo* find_cpu(int cpu) const {
        if (cpu < 0 || static_cast<size_t>(cpu) >= cpus.size()) return nullptr;
        if (!cpus[static_cast<size_t>(cpu)].online) return nullptr;
        return &cpus[static_cast<size_t>(cpu)];
    }
    const PhysicalCore* find_core_for_cpu(int cpu) const;
    std::vector<int> select_cores(int count, const std::string& prefer_class = "auto",
                                  std::string* error = nullptr) const;
    std::vector<PhysicalCore> selected_core_info(const std::vector<int>& cpus) const;
    std::string inspect_text() const;
    void append_inspect_json(JsonBuilder& jb) const;
};

Topology discover_topology(const CpuSet* permitted_override = nullptr);

struct PlacementValidation {
    bool ok = true;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

PlacementValidation validate_single_ring_placement(
    const Topology& topo, int producer_cpu, int io_cpu,
    std::optional<int> competitor_cpu, bool allow_smt_sharing);

}  // namespace iowq
