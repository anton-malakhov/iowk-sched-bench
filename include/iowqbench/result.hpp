#pragma once

#include "iowqbench/common.hpp"
#include "iowqbench/iowq.hpp"
#include "iowqbench/options.hpp"
#include "iowqbench/topology.hpp"
#include "iowqbench/worker_monitor.hpp"
#include "iowqbench/workload.hpp"

#include <optional>
#include <string>
#include <vector>

namespace iowq {

struct TrialResult {
    // Required fields from the implementation brief.
    std::string timestamp;
    std::string machine_id;
    std::string kernel_version;
    std::string benchmark_git_commit;
    std::string benchmark_binary_sha256;
    std::string compiler_version;
    std::string liburing_version;
    std::string suite;
    std::string run_id;
    uint64_t seed = 0;
    std::string workload;
    std::string io_mode;
    std::string submission_mode = "batch";
    uint64_t measurement_start_ns = 0;
    uint64_t measurement_end_ns = 0;
    int queue_depth = 0;
    int block_size = 0;
    int file_count = 0;
    int fsync_frequency = 0;
    std::optional<int> producer_cpu;
    std::optional<int> io_cpu;
    std::optional<int> competitor_cpu;
    std::string competitor_mode;
    std::optional<std::string> competitor_policy;
    std::optional<int> competitor_nice;
    std::string requested_affinity;
    std::string effective_affinity;
    int bounded_worker_limit = 0;
    int unbounded_worker_limit = 0;
    double warmup_seconds = 0.0;
    double measurement_seconds = 0.0;
    int repetition = 1;
    uint64_t completed_operations = 0;
    uint64_t failed_operations = 0;
    std::optional<double> iops;
    std::optional<double> bandwidth_mib_s;
    std::optional<double> latency_mean_us;
    std::optional<double> latency_p50_us;
    std::optional<double> latency_p95_us;
    std::optional<double> latency_p99_us;
    std::optional<double> latency_p999_us;
    std::optional<double> latency_max_us;
    std::optional<double> competitor_compute_rate;
    int worker_creations = 0;
    int worker_exits = 0;
    int peak_workers = 0;
    std::optional<double> worker_sched_delay_p50_us;
    std::optional<double> worker_sched_delay_p99_us;
    std::optional<double> worker_sched_delay_max_us;
    double cpu_time_seconds = 0.0;
    std::optional<uint64_t> context_switches;
    std::optional<uint64_t> cpu_migrations;
    bool trace_enabled = false;
    int trace_events_lost = 0;
    bool valid = false;
    std::optional<std::string> invalid_reason;

    // Additional fields / provenance.
    std::string config_id;
    std::string config_label;
    std::string baseline_id;
    std::string placement;
    std::string read_mode;
    std::string trace_mode = "off";
    std::string trace_summary_file;
    std::optional<double> latency_p90_us;
    std::optional<double> latency_p9999_us;
    std::optional<double> latency_stddev_us;
    std::optional<double> latency_min_us;
    uint64_t latency_samples = 0;
    std::string latency_histogram_file;
    std::optional<double> prep_mean_us;
    std::optional<double> submit_syscall_mean_us;
    std::optional<double> completion_processing_mean_us;
    double histogram_max_relative_error = Histogram::max_relative_quantization_error();
    double measurement_elapsed_seconds = 0.0;
    double wall_time_seconds = 0.0;

    unsigned requested_bounded_limit = 0;
    unsigned requested_unbounded_limit = 0;
    unsigned previous_bounded_limit = 0;
    unsigned previous_unbounded_limit = 0;
    unsigned effective_bounded_limit = 0;
    unsigned effective_unbounded_limit = 0;
    bool limits_modified = false;
    std::string iowq_affinity_requested_mask;
    std::string iowq_affinity_effective_mask;
    bool iowq_narrowed_by_user_mask = false;
    int worker_affinity_mismatches = 0;
    int worker_affinity_narrowed = 0;
    int worker_policy_mismatches = 0;
    int worker_creations_total = 0;
    int worker_exits_total = 0;
    int worker_exits_warmup = 0;
    int worker_exits_cooldown = 0;
    int worker_exits_shutdown = 0;
    int peak_workers_overall = 0;
    int worker_alive_at_end = 0;
    std::string worker_source = "procfs_snapshot";
    int worker_poll_interval_ms = 0;
    int monitor_cpu = -1;
    std::string worker_lifetimes_file;
    std::vector<std::string> worker_observed_policies;
    std::vector<int> worker_observed_nices;
    std::vector<std::string> worker_observed_masks;

    double competitor_duty_cycle = 100.0;
    int competitor_burst_us = 0;
    double competitor_cpu_time_seconds = 0.0;
    double competitor_elapsed_seconds = 0.0;
    double competitor_utilization = 0.0;
    uint64_t competitor_work_units_total = 0;
    uint64_t competitor_checksum = 0;
    uint64_t competitor_yield_calls = 0;
    uint64_t competitor_sleep_calls = 0;
    uint64_t competitor_adaptive_parks = 0;
    uint64_t competitor_adaptive_wakeups = 0;
    uint64_t competitor_notifications = 0;
    uint64_t competitor_notification_cost_ns_total = 0;
    std::string competitor_policy_requested;
    std::string competitor_policy_effective;
    int competitor_nice_requested = 0;
    int competitor_nice_effective = 0;
    bool competitor_policy_ok = true;
    bool competitor_affinity_ok = true;
    std::string competitor_affinity_effective;

    uint64_t storage_read_bytes_delta = 0;
    uint64_t storage_write_bytes_delta = 0;
    uint64_t rchar_delta = 0;
    uint64_t wchar_delta = 0;
    uint64_t syscr_delta = 0;
    uint64_t syscw_delta = 0;
    uint64_t minor_faults_delta = 0;
    uint64_t major_faults_delta = 0;
    uint64_t voluntary_ctx_switches = 0;
    uint64_t nonvoluntary_ctx_switches = 0;
    bool io_snapshot_ok = false;
    std::string cpu_time_scope = "process-wide getrusage(RUSAGE_SELF)";

    uint64_t content_checks = 0;
    uint64_t content_mismatches = 0;
    uint64_t short_reads = 0;
    uint64_t short_writes = 0;
    uint64_t issued_operations = 0;
    uint64_t file_size_bytes = 0;
    int file_size_mib = 0;
    std::string file_size_scope = "read file bytes";

    std::string test_directory;
    std::string test_run_directory;
    bool test_directory_created = false;
    bool fs_cleaned = false;
    std::string fs_type;
    std::string fs_mount_point;
    std::string fs_device;
    uint64_t max_write_bytes = 0;
    bool bytes_limit_reached = false;
    uint64_t write_operations = 0;
    uint64_t fsync_operations = 0;
    uint64_t write_bytes = 0;
    std::string fsync_order;
    double burst_seconds = 0.0;
    double idle_seconds = 0.0;

    double clock_resolution_ns = 0.0;
    double clock_overhead_ns = 0.0;
    std::string clock_name;
    bool uses_ring = false;
    unsigned ring_entries = 0;
    std::string worker_offload_verification = "unverified (no tracing available)";

    std::vector<int> selected_cpus;
    std::vector<std::string> selected_core_classes;
    std::vector<std::vector<int>> selected_smt_siblings;
    std::string topology_file;
    std::string multi_ring_json;
    std::vector<std::string> warnings;

    void write_json(const std::string& path) const;
};

bool write_text_file(const std::string& path, const std::string& content);
bool write_config_json(const std::string& path, const Config& cfg,
                       const Topology& topo, const TrialResult& resolved);

}  // namespace iowq
