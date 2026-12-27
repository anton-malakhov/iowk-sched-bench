# iowq-sched-bench report

Generated: 2026-12-27T16:38:12Z  
Input root: `results`  
Raw trials loaded: 52; valid: 52; invalid: 0  
Kernels present: 7.0.0-56-generic  
Target kernel families missing or unmeasured: 6.8, 6.17  
Suites present: contention, cpu-pressure, multi-ring, queue-depth, smoke, worker-churn, worker-limits
Measurement duration across loaded trials: 0.4–2 s (median 0.8 s); max repetition index: 1. Check per-suite tables for the number of independent repetitions; short validation runs are not a substitute for the configured 30 s × 5 protocol.

> **Partial report.** Not all target kernels (6.8, 6.17, 7.0) are present. Missing kernels and unavailable suites are labelled explicitly; no simulated measurements are substituted.

## Summary: IOPS and worker scheduling delay by kernel and competitor mode

| Kernel | Suite | Config | Competitor | Placement | n | IOPS median (min–max) | P99 latency µs (median) | Worker sched-delay P99 µs | Provenance |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | contention | A | none | none | 1 | 325278.1 (325278.1–325278.1) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | B | compute / OTHER nice 0 | dedicated | 1 | 327592.4 (327592.4–327592.4) | 4.09 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | C | compute / OTHER nice 0 | shared | 1 | 1000.6 (1000.6–1000.6) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | D | spin / OTHER nice 0 | shared | 1 | 1003.0 (1003.0–1003.0) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | E | pause / OTHER nice 0 | shared | 1 | 1001.0 (1001.0–1001.0) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | F | yield / OTHER nice 0 | shared | 1 | 285822.6 (285822.6–285822.6) | 3.84 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | G | park / OTHER nice 0 | shared | 1 | 331582.9 (331582.9–331582.9) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | H | compute / OTHER nice +5 | shared | 1 | 1001.0 (1001.0–1001.0) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | I | compute / OTHER nice +10 | shared | 1 | 1001.5 (1001.5–1001.5) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | J | compute / OTHER nice +15 | shared | 1 | 1001.5 (1001.5–1001.5) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | K | compute / OTHER nice +19 | shared | 1 | 1005.5 (1005.5–1005.5) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | L | compute / BATCH nice 0 | shared | 1 | 1003.0 (1003.0–1003.0) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | M | compute / IDLE | shared | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | contention | N | adaptive / OTHER nice 0 | shared | 1 | 238061.1 (238061.1–238061.1) | 6.66 | n/a (untraced) | untraced |
| 7.0.0-56-generic | cpu-pressure | dedicated-cy-b100-d100 | compute-yield / OTHER nice 0 | dedicated | 1 | 326188.0 (326188.0–326188.0) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d0 | compute-yield / OTHER nice 0 | shared | 1 | 333920.4 (333920.4–333920.4) | 3.20 | n/a (untraced) | untraced |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d100 | compute-yield / OTHER nice 0 | shared | 1 | 243675.0 (243675.0–243675.0) | 24.57 | n/a (untraced) | untraced |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d50 | compute-yield / OTHER nice 0 | shared | 1 | 202311.4 (202311.4–202311.4) | 106.50 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d1 | compute / OTHER nice 0 | dedicated | 1 | 327907.8 (327907.8–327907.8) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d64 | compute / OTHER nice 0 | dedicated | 1 | 1803983.6 (1803983.6–1803983.6) | 34.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d8 | compute / OTHER nice 0 | dedicated | 1 | 1275828.8 (1275828.8–1275828.8) | 6.66 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-d1 | compute / OTHER nice 0 | shared | 1 | 1001.8 (1001.8–1001.8) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-d64 | compute / OTHER nice 0 | shared | 1 | 64008.0 (64008.0–64008.0) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-d8 | compute / OTHER nice 0 | shared | 1 | 8014.6 (8014.6–8014.6) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d1 | compute / OTHER nice +19 | shared | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d64 | compute / OTHER nice +19 | shared | 1 | 64006.7 (64006.7–64006.7) | 1048.58 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d8 | compute / OTHER nice +19 | shared | 1 | 8040.5 (8040.5–8040.5) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-park-d1 | park / OTHER nice 0 | shared | 1 | 327430.9 (327430.9–327430.9) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-park-d64 | park / OTHER nice 0 | shared | 1 | 1909113.5 (1909113.5–1909113.5) | 34.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-park-d8 | park / OTHER nice 0 | shared | 1 | 1308018.0 (1308018.0–1308018.0) | 6.66 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-yield-d1 | yield / OTHER nice 0 | shared | 1 | 283315.2 (283315.2–283315.2) | 3.84 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-yield-d64 | yield / OTHER nice 0 | shared | 1 | 1861922.4 (1861922.4–1861922.4) | 34.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | queue-depth | shared-yield-d8 | yield / OTHER nice 0 | shared | 1 | 1351226.5 (1351226.5–1351226.5) | 7.17 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | forced-async-dedicated | compute / OTHER nice 0 | dedicated | 1 | 327191.1 (327191.1–327191.1) | 3.33 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | forced-async-shared | compute / OTHER nice 0 | shared | 1 | 1002.5 (1002.5–1002.5) | 1015.81 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | forced-async-shared-park | park / OTHER nice 0 | shared | 1 | 325732.6 (325732.6–325732.6) | 3.71 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | forced-async-shared-yield | yield / OTHER nice 0 | shared | 1 | 287696.4 (287696.4–287696.4) | 3.71 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | sync-pread | none | none | 1 | 2818506.7 (2818506.7–2818506.7) | 0.45 | n/a (untraced) | untraced |
| 7.0.0-56-generic | smoke | uring-ordinary | none | none | 1 | 1825192.9 (1825192.9–1825192.9) | 0.57 | n/a (untraced) | untraced |

Notes: IOPS and latency are closed-loop request measurements excluding warm-up. Worker scheduling delay is populated only from correlated trace events; `n/a (untraced)` means no trace data were available and is not an estimate. Traced and untraced trials are kept separate because tracing adds overhead.

## Observations (measured)

- Kernel 7.0.0-56-generic, C (shared compute OTHER nice 0): IOPS 1000.6 vs dedicated baseline B 327592.4 (-99.7% vs B); P99 amplification 248.06×; useful computation retention 99.7% of B.
- Kernel 7.0.0-56-generic, D (shared spin): IOPS 1003.0 vs dedicated baseline B 327592.4 (-99.7% vs B); P99 amplification 248.06×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic, F (shared yield): IOPS 285822.6 vs dedicated baseline B 327592.4 (-12.8% vs B); P99 amplification 0.94×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic, G (shared park): IOPS 331582.9 vs dedicated baseline B 327592.4 (+1.2% vs B); P99 amplification 0.81×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic, K (shared compute nice +19): IOPS 1005.5 vs dedicated baseline B 327592.4 (-99.7% vs B); P99 amplification 248.06×; useful computation retention 99.7% of B.
- Kernel 7.0.0-56-generic, N (shared adaptive): IOPS 238061.1 vs dedicated baseline B 327592.4 (-27.3% vs B); P99 amplification 1.63×; useful computation retention 27.0% of B.
- Kernel 7.0.0-56-generic: independent-core no-competitor reference A IOPS 325278.1 vs dedicated-control B 327592.4 (99.3% of B).
- Kernel 7.0.0-56-generic: yield (F) IOPS is 285.7× shared compute C IOPS.
- Kernel 7.0.0-56-generic: park (G) IOPS is 331.4× shared compute C IOPS.
- Kernel 7.0.0-56-generic: nice +19 (K) IOPS is 1.0× shared compute C IOPS.
- Worker turnover was measured on only one kernel (7.0.0-56-generic); a cross-kernel turnover comparison is not available yet.
- No trace-derived worker scheduling-delay samples are present; worker scheduling delay cannot be separated from other latency components in this report.

## Competing explanations and next controlled tests

| Observation | Interpretation to investigate |
| --- | --- |
| Throughput falls as worker runnable delay rises | CPU scheduling contention |
| Throughput falls while runnable delay stays low | Submission, execution or completion overhead |
| Yielding helps little | Yield-based stealing may leave CPU contention unresolved |
| Parking restores performance | Event-driven suspension merits a runtime prototype |
| Lower priority preserves I/O and useful computation | An opportunistic eighth worker may be viable |
| Worker turnover falls on 6.17 relative to 6.8 | Consistent with upstream worker-management improvements |
| Turnover falls while IOPS stay flat | Worker turnover may be secondary |
| Lower worker limits improve performance | Excessive pool expansion may contribute |
| Higher depth restores throughput but increases P99 | More outstanding requests may hide scheduling delays |
| Only the multi-ring suite reproduces the problem | Investigate scaling and cross-worker effects |

These are hypotheses, not causal conclusions. Attributing an effect to one upstream commit requires matched kernel builds with and without that change.

## Figures

### fig1: IOPS by competitor mode and kernel

![IOPS by competitor mode and kernel](figures/fig1_iops_by_competitor_mode.png)

Files: [`fig1_iops_by_competitor_mode.png`](figures/fig1_iops_by_competitor_mode.png), [`fig1_iops_by_competitor_mode.svg`](figures/fig1_iops_by_competitor_mode.svg)

### fig2: Throughput retention

![Throughput retention](figures/fig2_throughput_retention.png)

Files: [`fig2_throughput_retention.png`](figures/fig2_throughput_retention.png), [`fig2_throughput_retention.svg`](figures/fig2_throughput_retention.svg)

### fig3: P99 request latency

![P99 request latency](figures/fig3_p99_latency.png)

Files: [`fig3_p99_latency.png`](figures/fig3_p99_latency.png), [`fig3_p99_latency.svg`](figures/fig3_p99_latency.svg)

### fig5: Queue depth versus IOPS

![Queue depth versus IOPS](figures/fig5_queue_depth_iops.png)

Files: [`fig5_queue_depth_iops.png`](figures/fig5_queue_depth_iops.png), [`fig5_queue_depth_iops.svg`](figures/fig5_queue_depth_iops.svg)

### fig6: Worker creations per million operations

![Worker creations per million operations](figures/fig6_worker_creations_per_million.png)

Files: [`fig6_worker_creations_per_million.png`](figures/fig6_worker_creations_per_million.png), [`fig6_worker_creations_per_million.svg`](figures/fig6_worker_creations_per_million.svg)

### fig7: Worker lifetime histogram

![Worker lifetime histogram](figures/fig7_worker_lifetime_histogram.png)

Files: [`fig7_worker_lifetime_histogram.png`](figures/fig7_worker_lifetime_histogram.png), [`fig7_worker_lifetime_histogram.svg`](figures/fig7_worker_lifetime_histogram.svg)

### fig8: Useful computation versus IOPS Pareto

![Useful computation versus IOPS Pareto](figures/fig8_pareto_compute_vs_iops.png)

Files: [`fig8_pareto_compute_vs_iops.png`](figures/fig8_pareto_compute_vs_iops.png), [`fig8_pareto_compute_vs_iops.svg`](figures/fig8_pareto_compute_vs_iops.svg)

### fig9: Worker-limit effects

![Worker-limit effects](figures/fig9_worker_limits.png)

Files: [`fig9_worker_limits.png`](figures/fig9_worker_limits.png), [`fig9_worker_limits.svg`](figures/fig9_worker_limits.svg)

### fig10: CPU duty cycle

![CPU duty cycle](figures/fig10_cpu_duty_cycle.png)

Files: [`fig10_cpu_duty_cycle.png`](figures/fig10_cpu_duty_cycle.png), [`fig10_cpu_duty_cycle.svg`](figures/fig10_cpu_duty_cycle.svg)

### Omitted plots / missing data

- fig4 (Worker scheduling-delay CCDF): No worker scheduling-delay trace histograms (tracing unavailable or not collected).
- fig11 (Representative trace timeline): No correlated trace timeline available (tracing not collected).

## Aggregated measurements by suite

### Suite: contention

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | A | 1 | 325278.1 (325278.1–325278.1) | 3.33 | 99.3 | n/a | 1.54 | untraced |
| 7.0.0-56-generic | B | 1 | 327592.4 (327592.4–327592.4) | 4.09 | 100.0 | 4756399 | 0.00 | untraced |
| 7.0.0-56-generic | C | 1 | 1000.6 (1000.6–1000.6) | 1015.81 | 0.3 | 4742018 | 0.00 | untraced |
| 7.0.0-56-generic | D | 1 | 1003.0 (1003.0–1003.0) | 1015.81 | 0.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | E | 1 | 1001.0 (1001.0–1001.0) | 1015.81 | 0.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | F | 1 | 285822.6 (285822.6–285822.6) | 3.84 | 87.2 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | G | 1 | 331582.9 (331582.9–331582.9) | 3.33 | 101.2 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | H | 1 | 1001.0 (1001.0–1001.0) | 1015.81 | 0.3 | 4741753 | 0.00 | untraced |
| 7.0.0-56-generic | I | 1 | 1001.5 (1001.5–1001.5) | 1015.81 | 0.3 | 4760211 | 0.00 | untraced |
| 7.0.0-56-generic | J | 1 | 1001.5 (1001.5–1001.5) | 1015.81 | 0.3 | 4739758 | 0.00 | untraced |
| 7.0.0-56-generic | K | 1 | 1005.5 (1005.5–1005.5) | 1015.81 | 0.3 | 4740099 | 0.00 | untraced |
| 7.0.0-56-generic | L | 1 | 1003.0 (1003.0–1003.0) | 1015.81 | 0.3 | 4740890 | 0.00 | untraced |
| 7.0.0-56-generic | M | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | 0.3 | 4739374 | 0.00 | untraced |
| 7.0.0-56-generic | N | 1 | 238061.1 (238061.1–238061.1) | 6.66 | 72.7 | 1285880 | 0.00 | untraced |

### Suite: cpu-pressure

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | dedicated-cy-b100-d100 | 1 | 326188.0 (326188.0–326188.0) | 3.33 | 100.0 | 4200231 | 3.83 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d0 | 1 | 333920.4 (333920.4–333920.4) | 3.20 | 102.4 | 0 | 3.74 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d100 | 1 | 243675.0 (243675.0–243675.0) | 24.57 | 74.7 | 1630233 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d50 | 1 | 202311.4 (202311.4–202311.4) | 106.50 | 62.0 | 1711330 | 6.18 | untraced |

### Suite: multi-ring

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | mr-dedicated-n3 | 1 | 321049.1 (321049.1–321049.1) | 14.85 | 100.0 | 8028304 | 3.11 | untraced |
| 7.0.0-56-generic | mr-opportunistic-n3 | 1 | 494832.9 (494832.9–494832.9) | 29.70 | 154.1 | 10088266 | 0.00 | untraced |
| 7.0.0-56-generic | mr-shared-n3 | 1 | 783459.6 (783459.6–783459.6) | 17.41 | 244.0 | 10534077 | 1.28 | untraced |

### Suite: queue-depth

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | dedicated-compute-d1 | 1 | 327907.8 (327907.8–327907.8) | 3.33 | 100.0 | 4755326 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d64 | 1 | 1803983.6 (1803983.6–1803983.6) | 34.81 | 100.0 | 4755363 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d8 | 1 | 1275828.8 (1275828.8–1275828.8) | 6.66 | 100.0 | 4756812 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d1 | 1 | 1001.8 (1001.8–1001.8) | 1015.81 | 0.3 | 4733993 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d64 | 1 | 64008.0 (64008.0–64008.0) | 1015.81 | 3.5 | 4499780 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d8 | 1 | 8014.6 (8014.6–8014.6) | 1015.81 | 0.6 | 4723736 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d1 | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | 0.3 | 4743719 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d64 | 1 | 64006.7 (64006.7–64006.7) | 1048.58 | 3.5 | 4494498 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d8 | 1 | 8040.5 (8040.5–8040.5) | 1015.81 | 0.6 | 4725644 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d1 | 1 | 327430.9 (327430.9–327430.9) | 3.33 | 99.9 | 0 | 5.09 | untraced |
| 7.0.0-56-generic | shared-park-d64 | 1 | 1909113.5 (1909113.5–1909113.5) | 34.81 | 105.8 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d8 | 1 | 1308018.0 (1308018.0–1308018.0) | 6.66 | 102.5 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d1 | 1 | 283315.2 (283315.2–283315.2) | 3.84 | 86.4 | 0 | 5.88 | untraced |
| 7.0.0-56-generic | shared-yield-d64 | 1 | 1861922.4 (1861922.4–1861922.4) | 34.81 | 103.2 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d8 | 1 | 1351226.5 (1351226.5–1351226.5) | 7.17 | 105.9 | 0 | 0.00 | untraced |

### Suite: smoke

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | forced-async-dedicated | 1 | 327191.1 (327191.1–327191.1) | 3.33 | n/a | 4756538 | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-shared | 1 | 1002.5 (1002.5–1002.5) | 1015.81 | n/a | 4739874 | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-shared-park | 1 | 325732.6 (325732.6–325732.6) | 3.71 | n/a | 0 | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-shared-yield | 1 | 287696.4 (287696.4–287696.4) | 3.71 | n/a | 0 | 0.00 | untraced |
| 7.0.0-56-generic | multiring-dedicated-n3 | 1 | 169253.4 (169253.4–169253.4) | 13.82 | n/a | 8461016 | 0.00 | untraced |
| 7.0.0-56-generic | sync-pread | 1 | 2818506.7 (2818506.7–2818506.7) | 0.45 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | uring-ordinary | 1 | 1825192.9 (1825192.9–1825192.9) | 0.57 | n/a | n/a | 0.00 | untraced |

### Suite: worker-churn

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | multi-file-fsync-forced-f16-d32-s4k-freq4 | 1 | 7666.5 (7666.5–7666.5) | 10485.76 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | write-fsync-forced-f1-d8-s4k-freq1 | 1 | 389.4 (389.4–389.4) | 5767.17 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | write-fsync-forced-f1-d8-s4k-freq16 | 1 | 3396.8 (3396.8–3396.8) | 5505.02 | n/a | n/a | 0.00 | untraced |

### Suite: worker-limits

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | mixed-write-fsync-default | 1 | 10764.3 (10764.3–10764.3) | 13107.20 | n/a | n/a | 2527.57 | untraced |
| 7.0.0-56-generic | mixed-write-fsync-lim1 | 1 | 1471.0 (1471.0–1471.0) | 92274.69 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | mixed-write-fsync-lim4 | 1 | 2492.3 (2492.3–2492.3) | 50331.65 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | multi-file-fsync-default | 1 | 7724.1 (7724.1–7724.1) | 9961.47 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | multi-file-fsync-lim1 | 1 | 979.7 (979.7–979.7) | 83886.08 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | multi-file-fsync-lim4 | 1 | 2033.2 (2033.2–2033.2) | 39845.89 | n/a | n/a | 0.00 | untraced |

## Method, metrics and limitations

- **Metrics.** Throughput retention is shared IOPS divided by the matched dedicated baseline (configuration B in the contention matrix, or the suite's declared baseline). Throughput loss = 100 × (1 − retention). P99 amplification = shared P99 / baseline P99. Useful computation retention = shared useful work units/s / independent baseline. Worker creations/exits per million operations use measured completed operations. CPU efficiency = completed operations / process-wide measured CPU seconds. Percentiles are not summed across threads; multi-ring latency histograms are merged.
- **Statistics.** Tables show medians and min–max across independent process-per-trial repetitions. The CSV adds coefficient of variation and a 95% confidence interval for the mean when at least two independent repetitions exist. Paired differences use the matching baseline repetition where present. Correlated operations inside one trial are not treated as independent repetitions.
- **Worker lifecycle.** Counts and lifetimes come from `/proc/self/task` snapshots (`workers.csv`) and may miss workers shorter than the poll interval; they are labelled estimates. Kernel tracing is required for exact counts and scheduling-delay distributions.
- **Workload.** The cached-read workload is closed-loop and excludes warm-up. At depth 1 it has no request queueing beyond the measured operation, so coordinated omission is bounded by producer-side delay; higher depths introduce queueing that belongs in the reported latency. Write/fsync cases distinguish durable batch ordering, linked write+fsync pairs and intentionally unordered pool stress.
- **Scope.** These results do not isolate the CFS→EEVDF transition (no pre-EEVDF baseline kernel is included). Only the listed kernel(s), host, filesystem and storage were measured.

## Provenance

- Benchmark git commit(s): 0114650c9caf
- Benchmark binary SHA-256: 8e213b489124c970…
- Compiler: g++ 13.3.0
- liburing: 2.5
- Raw trial records: `results`; aggregate CSV: `aggregated.csv`; per-trial CSV: `trials.csv`.

