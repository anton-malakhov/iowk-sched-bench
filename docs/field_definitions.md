# Trial record fields and units

Every trial is stored as `trial.json` under
`results/<machine_id>/<kernel_release>/<suite>/<run_id>/`. Missing values are
JSON `null`; `n/a` in the report means the field was not measured (never a
simulated value). Required fields are listed first in the file.

## Identity and provenance

| Field | Unit | Definition |
|---|---|---|
| `timestamp` | ISO-8601 UTC | Trial start time |
| `machine_id` | string | Hostname + first 12 hex chars of `/etc/machine-id` |
| `kernel_version` | string | `uname -r` of the running kernel |
| `benchmark_git_commit` | string | Git commit the binary was built from (with `-dirty` if tracked files were modified at build time) |
| `benchmark_binary_sha256` | hex | SHA-256 of `/proc/self/exe` (or CLI override) |
| `compiler_version`, `liburing_version` | string | Compile-time compiler and liburing version |
| `suite`, `run_id`, `repetition` | string/int | Suite name, unique run directory name, repetition index (1-based) |
| `seed` | integer | Workload offset seed (separate from order-randomisation seed in `suite_manifest_*.json`) |
| `config_id`, `config_label`, `baseline_id` | string | Suite configuration identifier/label and declared paired baseline |
| `trace_enabled`, `trace_mode`, `trace_events_lost` | bool/string/int | Whether tracing was attached, collector mode (`off`/`perf`/`bpf`), lost-event placeholder (0, collector does not expose a reliable count; labelled `trace_events_lost_note`) |
| `valid`, `invalid_reason` | bool/string | Validity and first invalidating reason (`null` when valid) |
| `warnings` | array | Non-fatal placement/measurement warnings |

## Workload and placement

| Field | Unit | Definition |
|---|---|---|
| `workload` | string | `cached-read`, `multi-ring`, `write-only`, `write-fsync`, `multi-file-fsync`, `same-file-fsync`, `mixed-write-fsync` |
| `io_mode` | string | `sync` (pread), `uring`, `forced-async` (`IOSQE_ASYNC`), `natural` |
| `read_mode` | string | `sequential` or `random` offset pattern |
| `queue_depth` | count | Outstanding requests (pairs for `same-file-fsync`; 1 required for sync) |
| `block_size` | bytes | Request size |
| `file_count`, `fsync_frequency` | count | Write files and writes per fsync interval |
| `producer_cpu`, `io_cpu`, `competitor_cpu` | CPU id or null | Resolved placement; `null` for not applicable (multi-ring producer/competitor, sync where noted) |
| `placement` | string | `shared`, `dedicated`, `none`, or `multi-ring-<mode>` |
| `requested_affinity`, `effective_affinity` | CPU list | Registered io-wq mask and observed/expected effective worker mask (semicolon-separated if multiple masks); `none` for sync |
| `selected_cpus`, `selected_core_classes`, `selected_smt_siblings` | arrays | Physical-core placement and unused SMT siblings |
| `monitor_cpu`, `worker_poll_interval_ms`, `worker_source` | id/ms/string | Monitor affinity, procfs poll interval, source of lifecycle counts (`procfs_snapshot` or `trace_events`) |

## io-wq configuration and competitor

| Field | Unit | Definition |
|---|---|---|
| `requested_bounded_limit`, `requested_unbounded_limit` | workers | Requested limits (0 = unchanged) |
| `previous_bounded_limit`, `previous_unbounded_limit` | workers | Kernel-reported limits before the change |
| `bounded_worker_limit`, `unbounded_worker_limit` | workers | Effective limits after registration (required fields) |
| `effective_bounded_limit`, `effective_unbounded_limit`, `limits_modified` | workers/bool | Same query plus whether a limit was changed |
| `iowq_affinity_requested_mask`, `iowq_affinity_effective_mask`, `iowq_narrowed_by_user_mask` | CPU list/bool | Registered mask, expected effective mask after `user_cpus_ptr` interaction, and narrowing flag |
| `competitor_mode` | string | `none` or synthetic mode |
| `competitor_policy`, `competitor_nice` | string/int or null | Requested policy/nice; null for `none` or `SCHED_IDLE` |
| `competitor_policy_effective`, `competitor_nice_effective` | string/int | Verified effective values |
| `competitor_cpu_time_seconds`, `competitor_elapsed_seconds`, `competitor_utilization` | s/s/fraction | Competitor thread CPU time (schedstat delta) and wall elapsed during measurement; utilization = CPU/elapsed |
| `competitor_compute_rate` | work units/s | Useful competitor work units completed per measurement second (`null` if no competitor) |
| `competitor_work_units_total`, `competitor_checksum` | count/hash | Process-lifetime useful work units and checksum |
| `competitor_yield_calls`, `competitor_sleep_calls`, `competitor_adaptive_parks`, `competitor_adaptive_wakeups` | count | Mode-specific counters |
| `competitor_notifications`, `competitor_notification_cost_ns_total` | count/ns | Adaptive producer notifications and total producer-side cost |
| `competitor_duty_cycle`, `competitor_burst_us` | %/µs | Requested duty cycle and CPU-time burst |
| `competitor_policy_ok`, `competitor_affinity_ok` | bool | Verification results |

## Throughput, latency and resources

| Field | Unit | Definition |
|---|---|---|
| `warmup_seconds`, `measurement_seconds` | s | Configured phase lengths (warm-up excluded from throughput/latency) |
| `measurement_elapsed_seconds`, `wall_time_seconds` | s | Actual measurement window including short drain; wall is snapshot delta |
| `completed_operations`, `failed_operations`, `issued_operations` | count | Successful CQEs/reads, failed/short requests, SQEs issued |
| `write_operations`, `fsync_operations`, `write_bytes` | count/bytes | Successful writes, successful fsyncs, successful write bytes |
| `iops` | ops/s | `completed_operations / measurement_elapsed_seconds` (writes + fsyncs for write workloads) |
| `bandwidth_mib_s` | MiB/s | Successful logical read bytes (or write bytes) / elapsed / 2^20 |
| `latency_min_us`, `latency_mean_us`, `latency_stddev_us`, `latency_p50_us`, `latency_p90_us`, `latency_p95_us`, `latency_p99_us`, `latency_p999_us`, `latency_p9999_us`, `latency_max_us` | µs | Submission-to-observation latency distribution; min/max exact, mean/std exact moments, percentiles from the log-linear histogram (upper bucket bound, max 6.25% quantisation error) |
| `latency_samples`, `latency_histogram_file` | count/file | Number of latency samples recorded (`--sample-every`) and raw bucket CSV |
| `prep_mean_us`, `submit_syscall_mean_us`, `completion_processing_mean_us` | µs | Separate preparation, submit-syscall and completion-processing means |
| `histogram_max_relative_error` | fraction | 0.0625 |
| `content_checks`, `content_mismatches`, `short_reads`, `short_writes` | count | Periodic content validation and short I/O counts |
| `cpu_time_seconds`, `cpu_time_scope` | s/string | Process-wide `getrusage(RUSAGE_SELF)` CPU delta over measurement, including accounted io-wq workers |
| `context_switches`, `voluntary_ctx_switches`, `nonvoluntary_ctx_switches` | count | Process-wide context-switch deltas |
| `cpu_migrations` | count | Sum of `se.nr_migrations` over live tasks at measurement boundaries (short-lived worker migrations missed) |
| `storage_read_bytes_delta`, `storage_write_bytes_delta`, `rchar_delta`, `wchar_delta`, `syscr_delta`, `syscw_delta` | bytes/calls | `/proc/self/io` deltas over measurement |
| `minor_faults_delta`, `major_faults_delta`, `io_snapshot_ok` | count/bool | `getrusage()` page-fault deltas |
| `file_size_bytes`, `file_size_mib`, `file_size_scope` | bytes/MiB/string | Per-file test size; read file bytes or per-file write bytes |
| `clock_resolution_ns`, `clock_overhead_ns`, `clock_name` | ns/ns/string | Clock calibration and `clock_gettime()` loop overhead |
| `uses_ring`, `ring_entries` | bool/count | Whether a ring was created and its entry count |
| `worker_offload_verification` | string | What was actually observed (procfs workers or unverified without tracing) |

## Worker lifecycle and scheduling

| Field | Unit | Definition |
|---|---|---|
| `worker_creations`, `worker_exits`, `peak_workers` | count | Observed during the measurement phase (procfs estimate unless `worker_source=trace_events`) |
| `worker_creations_total`, `worker_exits_total`, `peak_workers_overall` | count | Process-lifetime observations |
| `worker_exits_warmup`, `worker_exits_cooldown`, `worker_exits_shutdown`, `worker_alive_at_end` | count | Exits by phase and workers still alive when the monitor stopped |
| `worker_sched_delay_p50_us`, `worker_sched_delay_p99_us`, `worker_sched_delay_max_us` | µs | Trace-derived wakeup→sched_switch runnable delay; `null` if no trace samples |
| `worker_lifetimes_file` | file | `workers.csv` (procfs estimates) or `workers_trace.csv` (trace events) |
| `worker_affinity_mismatches`, `worker_affinity_narrowed`, `worker_policy_mismatches` | count | Workers outside expected mask, observed narrowing, policy/nice mismatch |
| `worker_observed_policies`, `worker_observed_nices`, `worker_observed_masks` | arrays | Observed `iou-wrk-*` scheduling and affinity properties |
| `trace_summary_file`, `trace_timeline_file`, `worker_sched_delay_histogram_file` | file | Trace outputs when present |
| `trace_runnable_delay_samples`, `trace_request_*_events`, `trace_worker_wakeups_total/matched` | count | Correlation coverage; missing events are not synthesised |
| `trace_request_submit_to_complete_p50_us`, `trace_request_submit_to_complete_p99_us` | µs | Trace-only per-request submit→complete where user data correlate |

## Write safety and multi-ring

| Field | Unit | Definition |
|---|---|---|
| `test_directory`, `test_run_directory`, `test_directory_created`, `fs_cleaned` | paths/bool | Operator directory, private created subdirectory, and cleanup result |
| `fs_type`, `fs_mount_point`, `fs_device` | string | Filesystem/mount/device recorded from `/proc/self/mountinfo` |
| `max_write_bytes`, `bytes_limit_reached` | bytes/bool | Hard submitted-byte cap and whether it truncated the trial |
| `fsync_order` | string | `none`, `durable_batch_explicit_tracking`, `durable_linked_write_fsync_pairs`, or `unordered_pool_stress_no_durability_ordering` |
| `burst_seconds`, `idle_seconds` | s | Alternating churn windows (idle time is included in elapsed time) |
| `multi_ring` | object | `mode`, `workers_requested`, `app_workers`, `io_core_cpu`, `cores`, `useful_compute_units`, `useful_compute_rate` (work units/s), aggregate latency, and per-worker `{index,cpu,role,tid,policy,nice,completed_operations,useful_compute_units,latency_p50_us,latency_p99_us,error}` |

## Derived metrics (computed by `scripts/analyze.py`, not stored in trial.json)

`throughput_retention`, `throughput_loss_pct`, `p99_amplification`,
`useful_computation_retention`, `worker_creations_per_million_ops`,
`worker_exits_per_million_ops`, `cpu_efficiency_ops_per_cpu_s`,
`paired_iops_diff`, `paired_p99_ratio`, plus aggregated medians/ranges/CV/CI95.
See `docs/methodology.md` for formulas, denominators and scopes.
