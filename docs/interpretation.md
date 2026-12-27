# Interpreting the report

## 1. Read the provenance first

The first table of `report/report.md` is the summary of cached-read IOPS and
worker P99 scheduling delay for each kernel, suite, configuration and
provenance. Check:

- Which kernels are present. A partial report lists missing target kernels
  (6.8, 6.17, 7.0) explicitly. One kernel's data cannot answer how a penalty
  changes across kernels.
- Whether the row is `traced` or `untraced`. `n/a (untraced)` for worker
  scheduling delay means no trace samples exist; it is not zero and not an
  estimate. Traced and untraced trials are never mixed in the same row.
- Whether the independent-core reference A and dedicated-control baseline B are
  present. A vs B checks for indirect interference (shared caches, package
  power/frequency, background load); C vs B is the primary shared-vs-dedicated
  comparison.
- Whether the trial was valid. Invalid trials are listed separately with
  reasons; do not interpret their metrics.

## 2. Observations versus explanations

The report auto-summarises measured comparisons (retention, P99 amplification,
useful-computation retention, worker turnover) and prints the hypothesis table
from the brief. Treat those as competing hypotheses, not causal conclusions:

| Observation | Hypotheses to distinguish | Next controlled test |
|---|---|---|
| Throughput falls as worker runnable delay rises | CPU scheduling contention | Match trace-derived runnable delay with IOPS; compare B and C; increase depth |
| Throughput falls while runnable delay stays low | Submission, execution or completion overhead | Inspect T3−T2 and submit/completion histograms; compare forced-async vs ordinary |
| Yielding helps little | Yield-based stealing may leave CPU contention unresolved | Compare F vs C and check competitor yield count / utilization |
| Parking restores performance | Event-driven suspension merits a runtime prototype | Compare G vs C; verify competitor CPU time is near zero |
| Lower priority preserves I/O and useful computation | Opportunistic eighth worker may be viable | Compare H–M vs C; inspect Pareto plot (fig8) and cpu-pressure sweep |
| Worker turnover falls on 6.17 relative to 6.8 | Consistent with upstream worker-management improvements | Same binary/suite on 6.8 and 6.17; look at fig6/fig7 and worker-limits |
| Turnover falls while IOPS stay flat | Worker turnover may be secondary | Compare C vs B on each kernel; check P99 and runnable delay |
| Lower worker limits improve performance | Excessive pool expansion may contribute | fig9 and worker-limits suite; watch throughput, P99 and creations/1M |
| Higher depth restores throughput but increases P99 | More outstanding requests hide scheduling delays | fig5; compare per-depth latency distributions and runnable delay |
| Only multi-ring reproduces the problem | Investigate scaling and cross-worker effects | Compare multi-ring shared/dedicated/opportunistic at equal N; note topology change |

## 3. Evidence needed for causal claims

- **One upstream commit:** a comparison of 6.8/6.17/7.0 cannot attribute an
  effect to a single commit. Build matched kernels with and without the commit
  under test (same config, compiler, userspace binary) and run an A/B pair.
- **Scheduler mechanism:** the three target kernels do not provide a pre-EEVDF
  baseline. Do not claim the comparison isolates CFS→EEVDF or proves the cause of
  the original AArch64 regression.
- **Worker turnover:** procfs-based counts and lifetimes are estimates and may
  miss short-lived workers. Use trace-derived counts when available; compare
  creation/exit rates normalised by completed operations, and separate warm-up,
  steady-state, cooldown and shutdown.

## 4. Practical decision guidance

- If **park (G)** recovers most of B's throughput and P99 while preserving
  application computation when notified sparsely, an event-driven suspension
  design is supported by this microbenchmark.
- If **nice +19 (K)** preserves I/O and still completes useful application work,
  the Pareto plot (fig8) and duty-cycle sweep (fig10) quantify the opportunity.
- If **yield (F)** behaves very differently from **park (G)**, inspect the
  competitor's actual CPU utilization and yield count: a yield loop may be
  consuming otherwise idle CPU or may cede the core to the I/O worker depending
  on the scheduler and queue state. On the test host (kernel 7.0), repeated
  `sched_yield()` recovered most throughput while continuous compute nearly
  stopped I/O — an observation to reproduce across kernels, not a general law.
- If **queue depth** raises IOPS but not tail latency, throughput was limited by
  per-request scheduling delay; if it raises P99, the deeper queue adds queueing
  that must be accounted for in any capacity decision.
- If **worker limits** reduce creations per million operations without hurting
  IOPS/P99, excessive pool expansion is a plausible contributor for that
  workload; if throughput collapses or a kernel stalls, treat the limit as a
  diagnostic, not a recommendation.
- If **multi-ring shared** degrades much more than single-ring C at the same
  per-core load, cross-worker/cross-ring effects are a priority; note that
  multi-ring changes the producer topology and is reported separately.

## 5. Known limitations of every report

- Closed-loop workload with coordinated omission; latency is measured from
  request submission, not from a scheduled arrival time.
- One machine, one userspace binary, one compiler/liburing combination unless
  multiple are explicitly listed in provenance.
- Kernel release strings do not prove the presence/absence of vendor backports;
  patch status is marked unknown when the installed build cannot be verified.
- Tracing requires privileges and tracepoint formats can vary by kernel; verify
  the collector on each boot. Worker runnable delay is per-worker
  wakeup→sched_switch because io_uring tracepoints do not identify which worker
  handles a given request.
- Write/fsync results depend on filesystem, mount options and device behaviour
  recorded in each trial; they are not portable storage benchmarks.
- Process-wide CPU time includes the producer, competitor, monitor and accounted
  io-wq workers; it is not a per-thread measurement (per-thread/worker stats are
  stored separately where available).
