# Tracing collectors

Tracing is optional and separated from normal measurement. Untraced throughput
is always collected separately; traced repetitions estimate tracing overhead and
are not mixed with untraced trials in the report.

## Privileges

- The eBPF/bpftrace collector (`iowq_trace.bt`) requires root or equivalent
  eBPF/tracefs permissions.
- The perf fallback (`perf_collect.sh`) requires root or
  `perf_event_paranoid <= 1` plus tracepoint access.
- `scripts/run.py --suite ... --trace bpf` refuses to run when the collector
  cannot be started. Under `sudo`, the benchmark process itself is launched with
  `SUDO_UID`/`SUDO_GID`, so it runs with the invoking user's identity and
  resource limits; only the collector keeps root. The output suite directory is
  prepared writable by that user.
- On the current host `perf_event_paranoid=4`, `unprivileged_bpf_disabled=2` and
  `/sys/kernel/tracing/events` is root-only, so no traced trial was executed
  here. The collectors and parser are therefore **unverified on this host**;
  verify them on each kernel boot.

## Checking tracepoints on a boot

```bash
uname -r
sudo ls /sys/kernel/tracing/events/sched
sudo ls /sys/kernel/tracing/events/io_uring
sudo cat /sys/kernel/tracing/events/io_uring/io_uring_submit_req/format
sudo cat /sys/kernel/tracing/events/sched/sched_switch/format
bpftrace --version
perf --version
```

Field names differ between kernels (for example, the io_uring tracepoints gained
fields over time). Update `iowq_trace.bt` or the perf event list if a format
check fails. The parser relies on the canonical field names it documents below;
it reports missing correlation rather than inventing events.

## bpftrace collector

`iowq_trace.bt` takes the benchmark PID as positional argument and writes CSV to
stdout:

```bash
sudo bpftrace tracing/iowq_trace.bt <benchmark-pid> > trace_raw.log
```

`scripts/run.py` does this automatically after the benchmark process starts and
creates its run directory (the engine accepts `--startup-delay-ms` for attach).
Output columns:

```
ts_ns,event,pid,tid,cpu,arg1,arg2,arg3,arg4,arg5
```

Events and fields:

| Event | arg1..arg5 |
|---|---|
| `sched_switch` | prev_comm, prev_pid, next_comm, next_pid, prev_state |
| `sched_wakeup` / `sched_wakeup_new` | comm, target_pid, prio, target_cpu, 0 |
| `sched_process_fork` | parent_comm, parent_pid, child_comm, child_pid, 0 |
| `sched_process_exit` | comm, pid, prio, 0, 0 |
| `task_rename` | pid, oldcomm, newcomm, 0, 0 |
| `io_uring_queue_async_work` | user_data, opcode, hashed, 0, 0 |
| `io_uring_submit_req` | user_data, opcode, flags, 0, 0 |
| `io_uring_complete` | user_data, res, cflags, 0, 0 |

Attach before worker creation. The collector learns TIDs from benchmark
worker renames and accepts switches in both directions and remote wakeups.
First dispatch before rename may be absent. Use short trace runs because
the parser retains decoded events in memory.

## perf fallback

The fallback records scheduler and lifecycle events system-wide, including
forks of unrelated processes. Keep raw recordings private. The parser needs
the benchmark TGID in `trial.json` as `benchmark_pid` (set by the runner).
It uses worker renames, switch-outs and exits to establish ownership before
matching wakeups. Use BPF for request-level io_uring events. Stop the
standalone recorder with SIGINT after the trial.

```bash
sudo tracing/perf_collect.sh <benchmark-pid> perf.data
sudo perf script --ns -i perf.data -F comm,pid,tid,cpu,time,event,trace > trace_raw.log
python3 tracing/parse_trace.py --raw trace_raw.log --trial trial.json \
    --format perf --output trace_summary.json
```

`parse_trace.py` can also invoke `perf script -i perf.data` itself when given a
binary perf file. Perf tracepoint text formats vary by version and kernel; this
path is best-effort and must be validated on the target boot. It does not claim
per-request worker attribution.

## Correlation model and limitations

The intended timing model is T0 submit → T1 worker runnable → T2 scheduled →
T3 kernel completion → T4 userspace observes CQE. The kernel tracepoints expose
T0 (`io_uring_submit_req`), queueing to io-wq (`io_uring_queue_async_work`), T2
via `sched_switch` for `iou-wrk-*` TIDs, and T3 via `io_uring_complete`. They do
**not** expose which worker executes a given request, and T4 is a userspace
event not present in the trace stream. Therefore `parse_trace.py` reports:

- **Worker runnable delay:** per-worker `sched_wakeup`/`sched_wakeup_new` →
  next `sched_switch` running that worker TID, with wakeup and match counts.
  Requests queued in one wakeup share the worker wakeup; per-request attribution
  is not fabricated.
- **Request pipeline delays:** submit→queue and queue/submit→complete when user
  data correlate; already-running workers, inline completions, multiple requests
  per wakeup and simultaneous workers are handled by leaving unmatched events
  uncorrelated rather than guessing.
- **Worker lifecycle.** A fork establishes birth. A first observation or rename
  establishes existence only. If birth events are missing, the trial retains
  its monitor counters. The trace summary distinguishes whole-recording counts
  from counts in the half-open interval `[measurement_start_ns, measurement_end_ns)`.
  Wakeup and switch must both fall inside that interval. Legacy files without
  boundaries use the full recording. Unknown trace loss is JSON `null`.
- **Timeline:** a representative window around the first observed positive
  runnable interval is written to `trace_timeline.csv` for figure 11 when enough
  events correlate.

Clock domains: trace timestamps and userspace `CLOCK_MONOTONIC` are same-host
monotonic clocks; the summary records this. No clock-offset correction is
applied across machines.

## Parser output

`parse_trace.py` writes `trace_summary.json` and, when possible,
`worker_sched_delay_histogram.csv`, `workers_trace.csv` and `trace_timeline.csv`,
and updates the trial JSON with:

`worker_sched_delay_p50_us`, `worker_sched_delay_p99_us`,
`worker_sched_delay_max_us`, `worker_sched_delay_histogram_file`,
`worker_creations`, `worker_exits`, `peak_workers`, `worker_creations_total`,
`worker_exits_total`, `worker_alive_at_end`, `worker_source`,
`worker_lifetimes_file`, `trace_enabled`, `trace_summary_file`,
`trace_timeline_file`, correlation counts and `trace_correlation_note`.

The analysis report shows trace-derived figures only when these files exist;
otherwise the plot is omitted and listed under "Omitted plots / missing data".
