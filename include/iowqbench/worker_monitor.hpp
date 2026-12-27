#pragma once

#include "iowqbench/affinity.hpp"
#include "iowqbench/common.hpp"

#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace iowq {

enum class RunPhase { Setup, Warmup, Measurement, Cooldown, Shutdown, Done };

struct WorkerRecord {
    int tid = 0;
    unsigned long long starttime_ticks = 0;
    uint64_t first_seen_ns = 0;
    uint64_t last_seen_ns = 0;
    uint64_t first_seen_wall_ns = 0;
    uint64_t last_seen_wall_ns = 0;
    std::string creation_phase;
    std::string exit_phase;
    bool exit_observed = false;
    bool alive_at_end = false;
    bool affinity_ok = true;
    bool affinity_narrowed = false;
    bool policy_ok = true;
    std::vector<std::string> affinity_masks;
    std::string final_affinity;
    std::string policy;
    int nice = 0;
    int last_cpu = -1;
    uint64_t cpu_time_ns = 0;
    uint64_t schedstat_runtime_ns_start = 0;
    uint64_t schedstat_wait_ns_start = 0;
    uint64_t schedstat_wait_ns_end = 0;
    uint64_t schedstat_pcount_start = 0;
    uint64_t voluntary_ctx_switches_start = 0;
    uint64_t nonvoluntary_ctx_switches_start = 0;
    uint64_t voluntary_ctx_switches_end = 0;
    uint64_t nonvoluntary_ctx_switches_end = 0;
    uint64_t observed_samples = 0;
    double lifetime_seconds() const {
        if (last_seen_ns <= first_seen_ns) return 0.0;
        return ns_to_s(last_seen_ns - first_seen_ns);
    }
};

struct WorkerStats {
    int worker_creations = 0;       // during measurement phase (procfs estimate)
    int worker_exits = 0;           // during measurement phase (procfs estimate)
    int worker_creations_total = 0;
    int worker_exits_total = 0;
    int worker_exits_warmup = 0;
    int worker_exits_cooldown = 0;
    int worker_exits_shutdown = 0;
    int peak_workers = 0;           // during measurement
    int peak_workers_overall = 0;
    int alive_at_end = 0;
    int affinity_mismatches = 0;
    int affinity_narrowed = 0;
    int policy_mismatches = 0;
    int observed_workers_total = 0;
    int scan_errors = 0;
    int scans = 0;
    std::vector<std::string> observed_policies;
    std::vector<int> observed_nices;
    std::vector<CpuSet> observed_masks;
    std::vector<WorkerRecord> records;
    std::string source = "procfs_snapshot";
    bool monitor_cpu_unpinned = false;
    int monitor_cpu = -1;
};

struct MonitorConfig {
    int poll_ms = 25;
    std::string worker_comm_prefix = "iou-wrk-";
    std::vector<CpuSet> expected_effective_masks;
    CpuSet requested_mask;
    bool expect_producer_other_nice0 = true;
    std::vector<int> expected_nices = {0};
    int monitor_cpu = -1;
    int target_pid = 0;
};

class WorkerMonitor {
public:
    explicit WorkerMonitor(MonitorConfig cfg);
    ~WorkerMonitor();

    void start();
    void stop();
    void set_phase(RunPhase phase);
    RunPhase phase() const { return phase_.load(std::memory_order_relaxed); }
    WorkerStats stats() const;  // call after stop() for complete data
    bool write_workers_csv(const std::string& path) const;

private:
    void run();
    void scan();
    void maybe_record_exit(WorkerRecord& rec, RunPhase p, uint64_t now, uint64_t wall_now);
    void observe_live(WorkerRecord& rec, int tid, unsigned long long starttime,
                      RunPhase phase, uint64_t now, uint64_t wall_now);
    MonitorConfig cfg_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<RunPhase> phase_{RunPhase::Setup};
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::map<int, WorkerRecord> live_;
    std::vector<WorkerRecord> exited_;
    int peak_overall_ = 0;
    int peak_measurement_ = 0;
    int creations_total_ = 0;
    int creations_measurement_ = 0;
    int exits_total_ = 0;
    int exits_measurement_ = 0;
    int exits_warmup_ = 0;
    int exits_cooldown_ = 0;
    int exits_shutdown_ = 0;
    int affinity_mismatches_ = 0;
    int affinity_narrowed_ = 0;
    int policy_mismatches_ = 0;
    int scan_errors_ = 0;
    int scans_ = 0;
    mutable std::set<std::string> observed_policies_;
    mutable std::set<int> observed_nices_;
    mutable std::set<std::string> observed_masks_;
    bool started_ = false;
    bool stopped_ = false;
};

std::string to_string(RunPhase p);
std::string format_affinity_masks(const std::set<std::string>& masks);

}  // namespace iowq
