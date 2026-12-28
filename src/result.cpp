#include "iowqbench/result.hpp"

#include "iowqbench/json.hpp"

#include <fstream>

namespace iowq {

namespace {

template <typename T>
void kv_opt(JsonBuilder& jb, std::string_view key, const std::optional<T>& v) {
    jb.key(key);
    if (v.has_value()) jb.value(*v);
    else jb.value(nullptr);
}

void kv_u64(JsonBuilder& jb, std::string_view key, uint64_t v) {
    jb.kv(key, static_cast<unsigned long long>(v));
}

}  // namespace

bool write_text_file(const std::string& path, const std::string& content) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << content;
    return static_cast<bool>(f);
}

void TrialResult::write_json(const std::string& path) const {
    JsonBuilder jb;
    jb.begin_object();
    // Required fields (in the order listed in the brief).
    jb.kv("timestamp", timestamp);
    jb.kv("machine_id", machine_id);
    jb.kv("kernel_version", kernel_version);
    jb.kv("benchmark_git_commit", benchmark_git_commit);
    jb.kv("benchmark_binary_sha256", benchmark_binary_sha256);
    jb.kv("compiler_version", compiler_version);
    jb.kv("liburing_version", liburing_version);
    jb.kv("suite", suite);
    jb.kv("run_id", run_id);
    kv_u64(jb, "seed", seed);
    jb.kv("workload", workload);
    jb.kv("io_mode", io_mode);
    jb.kv("submission_mode", submission_mode);
    jb.kv("measurement_start_ns", measurement_start_ns);
    jb.kv("measurement_end_ns", measurement_end_ns);
    jb.kv("queue_depth", queue_depth);
    jb.kv("block_size", block_size);
    jb.kv("file_count", file_count);
    jb.kv("fsync_frequency", fsync_frequency);
    kv_opt(jb, "producer_cpu", producer_cpu);
    kv_opt(jb, "io_cpu", io_cpu);
    kv_opt(jb, "competitor_cpu", competitor_cpu);
    jb.kv("competitor_mode", competitor_mode);
    kv_opt(jb, "competitor_policy", competitor_policy);
    kv_opt(jb, "competitor_nice", competitor_nice);
    jb.kv("requested_affinity", requested_affinity);
    jb.kv("effective_affinity", effective_affinity);
    jb.kv("bounded_worker_limit", bounded_worker_limit);
    jb.kv("unbounded_worker_limit", unbounded_worker_limit);
    jb.kv("warmup_seconds", warmup_seconds);
    jb.kv("measurement_seconds", measurement_seconds);
    jb.kv("repetition", repetition);
    kv_u64(jb, "completed_operations", completed_operations);
    kv_u64(jb, "failed_operations", failed_operations);
    kv_opt(jb, "iops", iops);
    kv_opt(jb, "bandwidth_mib_s", bandwidth_mib_s);
    kv_opt(jb, "latency_mean_us", latency_mean_us);
    kv_opt(jb, "latency_p50_us", latency_p50_us);
    kv_opt(jb, "latency_p95_us", latency_p95_us);
    kv_opt(jb, "latency_p99_us", latency_p99_us);
    kv_opt(jb, "latency_p999_us", latency_p999_us);
    kv_opt(jb, "latency_max_us", latency_max_us);
    kv_opt(jb, "competitor_compute_rate", competitor_compute_rate);
    jb.kv("worker_creations", worker_creations);
    jb.kv("worker_exits", worker_exits);
    jb.kv("peak_workers", peak_workers);
    kv_opt(jb, "worker_sched_delay_p50_us", worker_sched_delay_p50_us);
    kv_opt(jb, "worker_sched_delay_p99_us", worker_sched_delay_p99_us);
    kv_opt(jb, "worker_sched_delay_max_us", worker_sched_delay_max_us);
    jb.kv("cpu_time_seconds", cpu_time_seconds);
    kv_opt(jb, "context_switches", context_switches);
    kv_opt(jb, "cpu_migrations", cpu_migrations);
    jb.kv("trace_enabled", trace_enabled);
    jb.kv("trace_events_lost", trace_events_lost);
    jb.kv("valid", valid);
    kv_opt(jb, "invalid_reason", invalid_reason);

    // Additional fields.
    jb.kv("config_id", config_id);
    jb.kv("config_label", config_label);
    jb.kv("baseline_id", baseline_id);
    jb.kv("placement", placement);
    jb.kv("read_mode", read_mode);
    jb.kv("trace_mode", trace_mode);
    jb.kv("trace_summary_file", trace_summary_file);
    kv_opt(jb, "latency_p90_us", latency_p90_us);
    kv_opt(jb, "latency_p9999_us", latency_p9999_us);
    kv_opt(jb, "latency_stddev_us", latency_stddev_us);
    kv_opt(jb, "latency_min_us", latency_min_us);
    kv_u64(jb, "latency_samples", latency_samples);
    jb.kv("latency_histogram_file", latency_histogram_file);
    kv_opt(jb, "prep_mean_us", prep_mean_us);
    kv_opt(jb, "submit_syscall_mean_us", submit_syscall_mean_us);
    kv_opt(jb, "completion_processing_mean_us", completion_processing_mean_us);
    jb.kv("histogram_max_relative_error", histogram_max_relative_error);
    jb.kv("measurement_elapsed_seconds", measurement_elapsed_seconds);
    jb.kv("wall_time_seconds", wall_time_seconds);
    jb.kv("requested_bounded_limit", requested_bounded_limit);
    jb.kv("requested_unbounded_limit", requested_unbounded_limit);
    jb.kv("previous_bounded_limit", previous_bounded_limit);
    jb.kv("previous_unbounded_limit", previous_unbounded_limit);
    jb.kv("effective_bounded_limit", effective_bounded_limit);
    jb.kv("effective_unbounded_limit", effective_unbounded_limit);
    jb.kv("limits_modified", limits_modified);
    jb.kv("iowq_affinity_requested_mask", iowq_affinity_requested_mask);
    jb.kv("iowq_affinity_effective_mask", iowq_affinity_effective_mask);
    jb.kv("iowq_narrowed_by_user_mask", iowq_narrowed_by_user_mask);
    jb.kv("worker_affinity_mismatches", worker_affinity_mismatches);
    jb.kv("worker_affinity_narrowed", worker_affinity_narrowed);
    jb.kv("worker_policy_mismatches", worker_policy_mismatches);
    jb.kv("worker_creations_total", worker_creations_total);
    jb.kv("worker_exits_total", worker_exits_total);
    jb.kv("worker_exits_warmup", worker_exits_warmup);
    jb.kv("worker_exits_cooldown", worker_exits_cooldown);
    jb.kv("worker_exits_shutdown", worker_exits_shutdown);
    jb.kv("peak_workers_overall", peak_workers_overall);
    jb.kv("worker_alive_at_end", worker_alive_at_end);
    jb.kv("worker_source", worker_source);
    jb.kv("worker_poll_interval_ms", worker_poll_interval_ms);
    jb.kv("monitor_cpu", monitor_cpu);
    jb.kv("worker_lifetimes_file", worker_lifetimes_file);
    jb.key("worker_observed_policies");
    jb.value_array(worker_observed_policies);
    jb.key("worker_observed_nices");
    jb.value_array(worker_observed_nices);
    jb.key("worker_observed_masks");
    jb.value_array(worker_observed_masks);
    jb.kv("competitor_duty_cycle", competitor_duty_cycle);
    jb.kv("competitor_burst_us", competitor_burst_us);
    jb.kv("competitor_cpu_time_seconds", competitor_cpu_time_seconds);
    jb.kv("competitor_elapsed_seconds", competitor_elapsed_seconds);
    jb.kv("competitor_utilization", competitor_utilization);
    kv_u64(jb, "competitor_work_units_total", competitor_work_units_total);
    kv_u64(jb, "competitor_checksum", competitor_checksum);
    kv_u64(jb, "competitor_yield_calls", competitor_yield_calls);
    kv_u64(jb, "competitor_sleep_calls", competitor_sleep_calls);
    kv_u64(jb, "competitor_adaptive_parks", competitor_adaptive_parks);
    kv_u64(jb, "competitor_adaptive_wakeups", competitor_adaptive_wakeups);
    kv_u64(jb, "competitor_notifications", competitor_notifications);
    kv_u64(jb, "competitor_notification_cost_ns_total", competitor_notification_cost_ns_total);
    jb.kv("competitor_policy_requested", competitor_policy_requested);
    jb.kv("competitor_policy_effective", competitor_policy_effective);
    jb.kv("competitor_nice_requested", competitor_nice_requested);
    jb.kv("competitor_nice_effective", competitor_nice_effective);
    jb.kv("competitor_policy_ok", competitor_policy_ok);
    jb.kv("competitor_affinity_ok", competitor_affinity_ok);
    jb.kv("competitor_affinity_effective", competitor_affinity_effective);

    kv_u64(jb, "storage_read_bytes_delta", storage_read_bytes_delta);
    kv_u64(jb, "storage_write_bytes_delta", storage_write_bytes_delta);
    kv_u64(jb, "rchar_delta", rchar_delta);
    kv_u64(jb, "wchar_delta", wchar_delta);
    kv_u64(jb, "syscr_delta", syscr_delta);
    kv_u64(jb, "syscw_delta", syscw_delta);
    kv_u64(jb, "minor_faults_delta", minor_faults_delta);
    kv_u64(jb, "major_faults_delta", major_faults_delta);
    kv_u64(jb, "voluntary_ctx_switches", voluntary_ctx_switches);
    kv_u64(jb, "nonvoluntary_ctx_switches", nonvoluntary_ctx_switches);
    jb.kv("io_snapshot_ok", io_snapshot_ok);
    jb.kv("cpu_time_scope", cpu_time_scope);
    kv_u64(jb, "content_checks", content_checks);
    kv_u64(jb, "content_mismatches", content_mismatches);
    kv_u64(jb, "short_reads", short_reads);
    kv_u64(jb, "short_writes", short_writes);
    kv_u64(jb, "issued_operations", issued_operations);
    kv_u64(jb, "file_size_bytes", file_size_bytes);
    jb.kv("file_size_mib", file_size_mib);
    jb.kv("file_size_scope", file_size_scope);

    jb.kv("test_directory", test_directory);
    jb.kv("test_run_directory", test_run_directory);
    jb.kv("test_directory_created", test_directory_created);
    jb.kv("fs_cleaned", fs_cleaned);
    jb.kv("fs_type", fs_type);
    jb.kv("fs_mount_point", fs_mount_point);
    jb.kv("fs_device", fs_device);
    kv_u64(jb, "max_write_bytes", max_write_bytes);
    jb.kv("bytes_limit_reached", bytes_limit_reached);
    kv_u64(jb, "write_operations", write_operations);
    kv_u64(jb, "fsync_operations", fsync_operations);
    kv_u64(jb, "write_bytes", write_bytes);
    jb.kv("fsync_order", fsync_order);
    jb.kv("burst_seconds", burst_seconds);
    jb.kv("idle_seconds", idle_seconds);

    jb.kv("clock_resolution_ns", clock_resolution_ns);
    jb.kv("clock_overhead_ns", clock_overhead_ns);
    jb.kv("clock_name", clock_name);
    jb.kv("uses_ring", uses_ring);
    jb.kv("ring_entries", ring_entries);
    jb.kv("worker_offload_verification", worker_offload_verification);
    jb.key("selected_cpus");
    jb.value_array(selected_cpus);
    jb.key("selected_core_classes");
    jb.value_array(selected_core_classes);
    jb.key("selected_smt_siblings");
    jb.begin_array();
    for (const auto& s : selected_smt_siblings) jb.value_array(s);
    jb.end_array();
    jb.kv("topology_file", topology_file);
    if (!multi_ring_json.empty()) {
        jb.raw_kv("multi_ring", multi_ring_json);
    } else {
        jb.kv("multi_ring", nullptr);
    }
    jb.key("warnings");
    jb.value_array(warnings);
    jb.end_object();

    write_text_file(path, jb.str() + "\n");
}

bool write_config_json(const std::string& path, const Config& cfg,
                       const Topology& topo, const TrialResult& resolved) {
    JsonBuilder jb;
    jb.begin_object();
    jb.kv("workload", to_string(cfg.workload));
    jb.kv("io_mode", to_string(cfg.io_mode));
    jb.kv("read_mode", to_string(cfg.read_pattern));
    jb.kv("seed", static_cast<unsigned long long>(cfg.seed));
    jb.kv("submission_mode", cfg.submission_mode);
    jb.kv("queue_depth", cfg.queue_depth);
    jb.kv("block_size", cfg.block_size);
    jb.kv("file_size_mib", cfg.effective_file_size_mib());
    jb.kv("file_count", cfg.file_count);
    jb.kv("fsync_frequency", cfg.fsync_frequency);
    jb.kv("allow_write_tests", cfg.allow_write_tests);
    jb.kv("test_directory", cfg.test_directory);
    jb.kv("max_write_bytes", static_cast<unsigned long long>(cfg.max_write_bytes));
    jb.kv("burst_seconds", cfg.burst_seconds);
    jb.kv("idle_seconds", cfg.idle_seconds);
    jb.kv("producer_cpu_requested", cfg.producer_cpu);
    jb.kv("io_cpu_requested", cfg.io_cpu);
    jb.kv("competitor_cpu_requested", cfg.competitor_cpu);
    jb.kv("control_cpu_requested", cfg.control_cpu);
    jb.kv("placement", to_string(cfg.placement));
    jb.kv("competitor_mode", to_string(static_cast<CompetitorMode>(cfg.competitor_mode)));
    jb.kv("competitor_policy", cfg.competitor_policy);
    jb.kv("competitor_nice", cfg.competitor_nice);
    jb.kv("duty_cycle", cfg.duty_cycle);
    jb.kv("burst_us", cfg.burst_us);
    jb.kv("sleep_us", cfg.sleep_us);
    jb.kv("spin_us", cfg.spin_us);
    jb.kv("adaptive_notify_every", cfg.adaptive_notify_every);
    jb.kv("iowq_affinity", cfg.iowq_affinity_text);
    jb.kv("bounded_worker_limit_requested", cfg.bounded_worker_limit);
    jb.kv("unbounded_worker_limit_requested", cfg.unbounded_worker_limit);
    jb.kv("warmup_seconds", cfg.warmup_seconds);
    jb.kv("measurement_seconds", cfg.measurement_seconds);
    jb.kv("cooldown_seconds", cfg.cooldown_seconds);
    jb.kv("repetition", cfg.repetition);
    jb.kv("watchdog_seconds", cfg.watchdog_seconds);
    jb.kv("worker_poll_ms", cfg.worker_poll_ms);
    jb.kv("sample_every", cfg.sample_every);
    jb.kv("suite", cfg.suite);
    jb.kv("run_id", cfg.run_id);
    jb.kv("config_id", cfg.config_id);
    jb.kv("config_label", cfg.config_label);
    jb.kv("baseline_id", cfg.baseline_id);
    jb.kv("trace_mode", to_string(cfg.trace));
    jb.kv("workers", cfg.workers);
    jb.kv("multi_ring_mode", to_string(cfg.multi_ring_mode));
    jb.kv("app_burst_units", cfg.app_burst_units);
    jb.kv("core_class", cfg.core_class);
    jb.kv("allow_smt_sharing", cfg.allow_smt_sharing);
    jb.key("resolved");
    jb.begin_object();
    kv_opt(jb, "producer_cpu", resolved.producer_cpu);
    kv_opt(jb, "io_cpu", resolved.io_cpu);
    kv_opt(jb, "competitor_cpu", resolved.competitor_cpu);
    jb.kv("requested_affinity", resolved.requested_affinity);
    jb.kv("effective_affinity", resolved.effective_affinity);
    jb.kv("bounded_worker_limit", resolved.bounded_worker_limit);
    jb.kv("unbounded_worker_limit", resolved.unbounded_worker_limit);
    jb.key("selected_cpus");
    jb.value_array(resolved.selected_cpus);
    jb.end_object();
    jb.key("topology");
    topo.append_inspect_json(jb);
    jb.end_object();
    return write_text_file(path, jb.str() + "\n");
}

}  // namespace iowq
