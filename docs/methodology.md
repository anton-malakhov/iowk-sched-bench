# Methodology

## 1. Question and scope

The benchmark isolates how a runnable application competitor on the same CPU as
kernel `io-wq` workers changes I/O latency, throughput and worker lifecycle,
independently of KioFibers, databases, fiber runtimes and proprietary code. It
also measures whether moving the competitor to another core, yielding, parking,
changing priority, bounding worker limits, increasing queue depth or changing
the multi-ring topology changes that trade-off.

The cached-read path uses a pre-populated 64 MiB regular file warmed into the
page cache; SQPOLL, IOPOLL, registered buffers and registered files are disabled.
Forced-async requests use:

```cpp
io_uring_prep_read(sqe, fd, buffer, length, offset);
sqe->flags |= IOSQE_ASYNC;
```

The benchmark is not a storage benchmark. Workload B deliberately writes to a
private directory only when the operator opts in; its goal is io-wq worker-pool
behaviour under buffered writes and fsync, not peak device throughput.

## 2. Placement and topology

`--inspect` discovers online and permitted CPUs, package/die/core IDs, SMT
siblings, NUMA nodes, capacity, governors and frequency limits from sysfs.
Automatic selection chooses three distinct physical cores of the same class
(SMT-capable cores first when at least three exist, otherwise single-thread
cores), on one package and NUMA node, avoids CPU 0, and leaves all SMT siblings
idle. On this host that selects CPUs 2, 4 and 6 (P-cores), leaving 3, 5 and 7
unused.

Single-ring runs place the producer/ring on A, io-wq workers on B and the
competitor either on C (dedicated) or on B (shared). The monitor thread is
pinned to a separate physical core when one is available; if none is available
it is left unpinned and that is recorded. Explicit `--producer-cpu`, `--io-cpu`,
`--control-cpu` and `--competitor-cpu` override auto-placement. Placement is
validated before measurement: CPUs must be online and permitted, producer and
I/O cores must differ, SMT-sibling collisions are rejected unless explicitly
overridden, and affinity is verified after pinning.

The benchmark never changes governors, boots kernels, offlines CPUs, alters SMT
or writes boot parameters. It records the environment instead.

## 3. Workload A: cached reads

- A regular file (default 64 MiB) is created with `mkstemp()` in `/tmp`, or in
  `--work-dir`, filled with a deterministic offset-dependent pattern, and
  immediately unlinked so normal or abnormal termination cannot leave it behind.
- The whole file is read back to warm the page cache and verify content. Buffers
  are 4096-byte aligned and prefaulted.
- Read paths: synchronous `pread()`, ordinary `io_uring`, and forced async
  `io_uring` (`IOSQE_ASYNC`). Sync requires queue depth 1.
- Sequential and seeded-random offsets are supported (depths 1..4096 in the
  engine; suites cover 1, 2, 4, 8, 16, 32, 64 and sizes 64 B–64 KiB).
- Every completion is checked for the full byte count; content is verified at
  the start of the run and periodically thereafter. Short reads and negative
  CQEs count as failures.
- `/proc/self/io` storage `read_bytes` and `getrusage()` page faults are sampled
  around the measurement window. Unexpected storage reads (>max(4 MiB, 5% of
  logical bytes)), significant major faults or large minor-fault counts are
  recorded as warnings; storage-read/major-fault violations invalidate the trial.

## 4. Workload B: buffered writes and fsync

Write tests are refused without `--allow-write-tests --test-directory PATH`.
The engine creates a private `mkdtemp()` subdirectory, checks free space, creates
files with `O_EXCL`, caps each file at 64 MiB (default 16 MiB) and caps total
submitted write bytes at `--max-write-bytes` (default 8 GiB per trial). It never
overwrites existing files, never accesses raw devices, and on normal exit closes
and removes only the files and directory it created. Abnormal termination can
leave the private directory; `README.md` documents manual recovery.

Ordering semantics are explicit:

| Mode | Behaviour | `fsync_order` label |
|---|---|---|
| `write-only` | Buffered writes, no explicit sync | `none` |
| `write-fsync` | Batches of `fsync_frequency` writes per file; fsync is submitted only after all writes in the batch complete (explicit completion tracking) | `durable_batch_explicit_tracking` |
| `multi-file-fsync` | Independent per-file batches across files, concurrently | `durable_batch_explicit_tracking` |
| `same-file-fsync` | Multiple outstanding linked write→fsync pairs (`IOSQE_IO_LINK`); each fsync is ordered after its write | `durable_linked_write_fsync_pairs` |
| `mixed-write-fsync` | Writes and fsyncs are issued independently across files with no dependency; deliberately stresses worker creation/pool expansion | `unordered_pool_stress_no_durability_ordering` |

`mixed-write-fsync` is not a durability test. `--burst-seconds` and
`--idle-seconds` enable alternating active/idle windows during measurement
(idle intervals >5 s allow idle workers to exit). Idle time is included in
elapsed time and therefore in average IOPS; the record exposes the window
parameters.

## 5. Synthetic application competitor

Modes: `none`, `compute`, `spin`, `pause`, `yield`, `compute-yield`, `sleep`,
`park`, `adaptive`. The useful work unit is a fixed 128-round xorshift/multiply
kernel over a small thread-private state with a checksum; there is no allocation
and no shared cache-line writes in the hot loop. Spin, pause, yield and park
iterations are never counted as useful computation.

- `compute`: continuous useful work (or CPU-time bursts with sleeping gaps when
  `--duty-cycle < 100`).
- `compute-yield`: compute for `--burst-us` of **thread CPU time**, call
  `sched_yield()`, and if duty < 100% sleep until the target cycle period ends.
- `sleep`: compute for `--burst-us` of CPU time then `clock_nanosleep()` for
  `--sleep-us` (short chunks keep shutdown responsive).
- `spin` / `pause`: tight loop / loop with `_mm_pause()`; no useful units.
- `yield`: repeated `sched_yield()`; yield count is recorded.
- `park`: blocking `read()` on an `eventfd`, woken by shutdown.
- `adaptive`: spins/computes up to `--spin-us` of CPU time, then parks on a
  futex generation word. The producer increments the generation (and issues
  `FUTEX_WAKE` only when the worker advertises parked) every
  `--adaptive-notify-every` completions. Protocol:
  worker sets `parked=1` (seq_cst), rechecks generation and stop, then
  `futex_wait(gen, seen)`; notifier does `gen++` (seq_cst), then checks
  `parked` and wakes. `futex_wait` rechecks the word atomically, closing the
  lost-wakeup window. Stop uses the same wake path. Notification count and
  producer-side call cost are recorded.

Policies are `SCHED_OTHER`, `SCHED_BATCH` and `SCHED_IDLE`, with nice 0..19 where
applicable. The competitor sets policy/nice on its own thread and verifies it.
The producer keeps its default priority, and observed `iou-wrk-*` policy/nice is
monitored so competitor priority is not silently propagated. In the
opportunistic multi-ring mode the low-priority app worker is nice +19 and its
own ring may create nice +19 io-wq workers; the monitor explicitly allows
nice 0 or 19 and records the observed values.

Bursts and duty cycle: measured CPU time (not elapsed time) defines the burst,
so preemption does not shorten the requested work quantum. Achieved utilization
is reported as competitor thread CPU time / measurement elapsed time from
`/proc/self/task/<tid>/schedstat`.

## 6. io-wq configuration and affinity

Affinity and limits are registered from the actual submitting thread of each
ring with `io_uring_register_iowq_aff()` and
`io_uring_register_iowq_max_workers()`. The original permitted CPU set is
captured before pinning. Masks: default single I/O CPU (`io`), `submitter`, the
original `all` set, or an explicit CPU list. Limits default to 0 (unchanged);
0/1/2/4/8/16 are supported as diagnostics.

`docs/kernel_internals.md` explains why the saved `user_cpus_ptr` can narrow an
overlapping io-wq mask. The tool records the registered requested mask, the
expected effective mask after that interaction, and the effective masks observed
from `/proc/self/task/<tid>` via `sched_getaffinity()`/status. Workers outside
the expected mask invalidate the trial; affinity is never silently repinned.

Workers are discovered by scanning `/proc/self/task/*/comm` for `iou-wrk-*`
(matching the prefix is necessary in multi-ring because the suffix is the
submitting thread TID). Each worker is keyed by TID plus `starttime` to handle
TID reuse. Snapshots record lifetime, CPU time, scheduling policy, nice,
affinity masks, context switches and `schedstat` wait-time delta. Because a
poll can miss short-lived workers, procfs counts/lifetimes are labelled
estimates; exact lifecycle accounting requires the tracing collector.

## 7. Primary contention matrix

Forced-async 4 KiB cached reads at depth 1, producer on A, io-wq workers on B:

| ID | Competitor CPU | Mode | Policy | Nice |
|---|---|---|---|---|
| A | none | none | N/A | N/A |
| B | C | compute | OTHER | 0 |
| C | B | compute | OTHER | 0 |
| D | B | spin | OTHER | 0 |
| E | B | pause | OTHER | 0 |
| F | B | yield | OTHER | 0 |
| G | B | park | OTHER | 0 |
| H | B | compute | OTHER | +5 |
| I | B | compute | OTHER | +10 |
| J | B | compute | OTHER | +15 |
| K | B | compute | OTHER | +19 |
| L | B | compute | BATCH | 0 |
| M | B | compute | IDLE | N/A |
| N | B | adaptive | OTHER | 0 |

B is the dedicated baseline for derived retention metrics. A is the
independent-core no-competitor reference used to detect indirect interference
(shared caches, package power/frequency, etc.).

## 8. Multi-ring

Each application thread owns its own ring and is pinned to one physical core.
The loop alternates a fixed burst of useful application work units with ring
service (submit forced-async cached reads and process completions). For N cores:

- `shared`: N app workers on N cores; each ring's io-wq affinity is that
  worker's own core.
- `dedicated`: N−1 app workers on N−1 cores and a dedicated I/O core; every
  ring's io-wq affinity is the dedicated core.
- `opportunistic`: N−1 ordinary app workers plus one nice +19 app worker on the
  dedicated I/O core; all rings' io-wq affinity is the dedicated core.

Results are reported separately because the producer topology differs from the
single-ring matrix. Aggregate IOPS/compute rates share the measured wall window;
latency histograms are merged across workers.

## 9. Latency, histograms and timing

`CLOCK_MONOTONIC` is used and calibrated (resolution and `clock_gettime()`
overhead recorded). Per-request timestamps are stored in per-slot state and
correlated through unique user data; buffers remain alive until completion.
Submission-to-observation latency is `t_observe − t_submit`; preparation,
submit-syscall and completion-processing times are recorded separately.
For writes, latency samples cover both write and fsync CQEs (fsync latency for
linked pairs includes its prerequisite write); this is stated in the record.

Latency uses a log-linear histogram with 16 sub-buckets per power-of-two octave
(976 buckets, values <16 ns exact, otherwise bucket upper bound; maximum relative
quantisation error 6.25%). Min, max, count, mean and standard deviation are
computed exactly from stored first/second moments; P50/P90/P95/P99/P99.9/P99.99
are histogram quantiles. Histograms are merged only at the bucket level;
percentiles are never summed. `--sample-every` allows latency subsampling while
all operations remain counted.

## 10. Worker scheduling instrumentation

`--trace off|perf|bpf` selects provenance; collectors are launched by
`scripts/run.py`. The eBPF/bpftrace collector targets:

`sched:sched_switch`, `sched:sched_wakeup`, `sched:sched_wakeup_new`,
`sched:sched_process_fork`, `sched:sched_process_exit`, `task:task_rename`,
`io_uring:io_uring_queue_async_work`, `io_uring:io_uring_submit_req`,
`io_uring:io_uring_complete`.

Timing model (where correlation is reliable): T0 submit, T1 worker becomes
runnable, T2 worker scheduled, T3 kernel completion, T4 producer observes CQE.
T4−T0 is end-to-end latency; T2−T1 is runnable delay; T3−T2 includes intervening
waits. The tracepoints do not expose which worker handles a given request, so
the parser reports per-worker runnable delay from `sched_wakeup`→`sched_switch`
for `iou-wrk-*` TIDs, with coverage counts, plus per-request submit→queue→complete
delays where user data correlate. It does not invent per-request worker
attribution or missing events. Clock domains are same-host monotonic domains;
userspace T4 is not in the kernel trace stream and end-to-end T4−T0 comes from
the untraced userspace histogram.

Primary throughput results are untraced. Traced and untraced trials are kept
separate in analysis; `--resume` signatures include trace mode. `trace_events_lost`
is 0 as a placeholder for bpftrace/perf collectors because neither exposes a
reliable lost-event counter; this is labelled in each traced trial.

## 11. Derived metrics and statistics

| Metric | Calculation |
|---|---|
| Throughput retention | shared IOPS / matched dedicated baseline IOPS |
| Throughput loss (%) | 100 × (1 − retention) |
| P99 amplification | shared P99 / baseline P99 |
| Useful computation retention | shared useful units/s / independent baseline units/s |
| Worker creations per million ops | 1e6 × creations / completed operations |
| Worker exits per million ops | 1e6 × exits / completed operations |
| CPU efficiency | completed operations / process-wide measured CPU seconds |

Baseline matching prefers the same machine, kernel, suite, configuration ID
(`baseline_id`), workload, I/O mode, queue depth, block size, file parameters,
seed and repetition. For the contention suite B is the designated baseline.
Counters use the measurement window only; warm-up and cooldown are excluded from
throughput/latency and from required worker creation/exit counts. Process CPU
time is `getrusage(RUSAGE_SELF)` over the measurement window and includes all
threads in the process, including accounted io-wq workers; the scope is recorded
in every trial (`cpu_time_scope`).

Warm-up is 5 s, measurement 30 s, repetitions 5 by default; churn is 120 s × 3.
Each repetition is a fresh process. Order is randomized within repetition blocks
with recorded seeds. The analyzer reports medians, ranges, coefficient of
variation, 95% confidence intervals for the mean (t critical, n≥2) and paired
differences against the matching baseline repetition. Correlated operations
inside one trial are never treated as independent repetitions. The workloads are
closed-loop; depth 1 has no request queueing, while higher depths include
queueing latency. Coordinated omission is documented as a limitation; an
open-loop arrival mode is optional and not implemented.

## 12. Validation and failure handling

- Return values are checked for syscalls, liburing, affinity, scheduler and
  registration calls; short reads/writes and negative CQE results are counted.
- A watchdog aborts trials with in-flight requests and no progress for
  `--watchdog-seconds` (default 30; 0 disables).
- SIGINT/SIGTERM/SIGHUP set a stop flag, produce an invalid interrupted record
  where possible, and allow cleanup.
- Invalid trials are retained with `valid=false` and a reason and excluded from
  aggregates. Invalid reasons include placement failures, watchdog timeouts,
  content mismatch, zero completions, affinity/policy mismatch, unexpected
  storage reads, significant major faults and write byte-cap truncation.
- AddressSanitizer and UndefinedBehaviorSanitizer builds exist as separate CMake
  configurations; performance must never be reported from those builds.
