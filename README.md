# iowq-sched-bench

A standalone Linux microbenchmark for measuring how CPU contention affects the
scheduling, lifecycle and throughput of `io_uring` kernel I/O workers (`io-wq`,
tasks named `iou-wrk-*`).

The benchmark asks whether an application thread can share a CPU with kernel I/O
workers while preserving I/O responsiveness and useful application computation.
It measures cached reads through `pread()`, ordinary `io_uring` and forced-async
`io_uring` (`IOSQE_ASYNC`), buffered write/fsync churn, io-wq worker limits,
duty-cycle CPU pressure and multi-ring scaling.

## Current host status (this workspace)

- Host: x86-64 Linux Mint 22.3, Intel i9-13900K, 24 physical cores (8 SMT P-cores
  + 16 single-thread E-cores), one NUMA node, governor `powersave`.
- Installed kernel: `7.0.0-56-generic` (Ubuntu `#56~24.04.1-Ubuntu`, PREEMPT_DYNAMIC).
  Only the 7.0 family is installed; 6.8 and 6.17 remain to be booted manually.
- `io_uring` is enabled (`io_uring_disabled=0`), liburing 2.5, g++ 13.3, CMake 3.28.
- Kernel tracing is **not available to the non-root user** here:
  `perf_event_paranoid=4`, `unprivileged_bpf_disabled=2`, tracefs events are
  root-only. Collectors are implemented under `tracing/` but are unverified on
  this host; all untraced results explicitly report `n/a (untraced)` for worker
  scheduling delay.
- Seen in real smoke/contention runs on this host: forced-async cached reads at
  depth 1 reach ~3.3×10^5 IOPS with I/O workers alone on CPU 4; a continuous
  `SCHED_OTHER` compute competitor pinned to that same CPU reduces throughput to
  ~10^3 IOPS and raises P99 to ~1 ms; a parked competitor and repeated
  `sched_yield()` recover most throughput.
  See `report/report.md` for the generated analysis from raw trials.

### Validation performed on this host (2026-12-27)

- Release build + `ctest`: 3/3 tests passed (`unit`, `cli_tests`, `analysis_tests`).
- Separate ASan and UBSan builds: each passed 3/3 CTest tests; no performance is
  reported from sanitizer builds.
- Real trials: 52/52 valid across `smoke` (7), `contention` (14),
  `queue-depth` (15, quick depths), `cpu-pressure` (4, quick duties),
  `multi-ring` (3, quick N=3), a 3-case `worker-churn` subset and a 6-case
  `worker-limits` quick run (bounded limits 0/1/4 on two templates).
  **These sample runs use shortened measurement durations (0.4–2 s) and one
  repetition** to validate the pipeline and produce a real partial report; they
  are not the configured 30 s × 5 protocol and must not be over-interpreted.
  All 52 trials record git commit `0114650c9caf` and binary SHA-256
  `8e213b489124…`.
- `scripts/run.py --resume` was verified to skip a completed valid trial with a
  matching configuration and binary SHA-256.
- `--trace bpf` correctly refuses to run for an unprivileged user on this host.
  Tracing (`tracing/`) was not executed here; the report lists omitted figures
  explicitly (fig4 scheduling-delay CCDF and fig11 trace timeline).
- Hardware performance counters (cycles, instructions, cache/branch events) were
  not collected because `perf_event_paranoid=4`. The optional open-loop arrival
  mode from the brief is not implemented; the benchmark is closed-loop.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
python3 scripts/check_dependencies.py
```

Separate correctness builds (never use sanitizer builds for performance):

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DIOWQ_BENCH_SANITIZE=address
cmake --build build-asan -j"$(nproc)"
ctest --test-dir build-asan --output-on-failure

cmake -S . -B build-ubsan -DCMAKE_BUILD_TYPE=Debug -DIOWQ_BENCH_SANITIZE=undefined
cmake --build build-ubsan -j"$(nproc)"
ctest --test-dir build-ubsan --output-on-failure
```

## Quick start

```bash
./build/iowq-bench --inspect
./build/iowq-bench --inspect --json

./build/iowq-bench \
    --workload cached-read --io-mode forced-async \
    --producer-cpu 2 --io-cpu 4 --competitor-cpu 4 \
    --competitor-mode compute --competitor-nice 0 \
    --queue-depth 1 --block-size 4096 \
    --warmup 5 --duration 30 --output results/

./build/iowq-bench \
    --workload cached-read --io-mode forced-async \
    --competitor-mode yield --placement shared --duration 30

python3 scripts/run.py --suite smoke
python3 scripts/run.py --suite contention --repetitions 5
python3 scripts/run.py --suite contention --resume
python3 scripts/run.py --suite contention --trace bpf --repetitions 3   # with sudo
python3 scripts/analyze.py --input results/ --output report/
```

Auto-placement selects three distinct physical cores of the same class on one
socket/NUMA node, leaves their SMT siblings unused, and avoids CPU 0. Explicit
`--producer-cpu`, `--io-cpu`, `--control-cpu` and `--competitor-cpu` override
selection; invalid placements are rejected before measurement.

## CLI overview

- Workloads: `cached-read`, `multi-ring`, `write-only`, `write-fsync`,
  `multi-file-fsync`, `same-file-fsync`, `mixed-write-fsync`.
- Read modes: `sync` (`pread`), `uring` (ordinary), `forced-async`
  (`IOSQE_ASYNC`). Sync requires depth 1. SQPOLL, IOPOLL, registered buffers and
  registered files are intentionally not used.
- Writers: `natural` and `forced-async`; write suites require
  `--allow-write-tests` and `--test-directory PATH`.
- Competitor modes: `none`, `compute`, `spin`, `pause`, `yield`, `compute-yield`,
  `sleep`, `park`, `adaptive`. Policies: `OTHER`, `BATCH`, `IDLE`; nice
  `0..19` (not applicable to `IDLE`). Real-time policies are out of scope.
- Competitor controls: `--duty-cycle` (0–100), `--burst-us` (CPU-time burst),
  `--sleep-us`, `--spin-us`, `--adaptive-notify-every`.
- io-wq: `--iowq-affinity io|submitter|all|CPU_LIST`,
  `--bounded-worker-limit N`, `--unbounded-worker-limit N` (0 = leave unchanged).
- Timing/output: `--warmup`, `--duration`, `--cooldown`, `--repetition`,
  `--watchdog-seconds`, `--worker-poll-ms`, `--sample-every`, `--suite`,
  `--run-id`, `--output`, `--config-id`, `--config-label`, `--baseline-id`,
  `--trace off|perf|bpf`.
- Write safety: `--allow-write-tests`, `--test-directory`, `--max-write-bytes`,
  `--file-size-mib` (capped at 64 MiB per file), `--file-count` (1–64),
  `--fsync-frequency`, `--burst-seconds`/`--idle-seconds` for alternation.
- Multi-ring: `--workers N`, `--multi-ring-mode shared|dedicated|opportunistic`,
  `--app-burst-units N`.

## Suites and profiles

Configurations live in `configs/*.yaml`:

| Suite | Coverage |
|---|---|
| `smoke` | all three read paths, dedicated/shared execution, competitor modes, multi-ring, output checks |
| `contention` | full A–N primary matrix |
| `queue-depth` | depths 1..64 with dedicated compute, shared compute, yield, park, nice +19 |
| `worker-churn` | buffered write/fsync modes, file counts 1/16/64, depths up to 128, alternating bursts/idle >5 s |
| `worker-limits` | selected churn cases across bounded worker limits 0/1/2/4/8/16 |
| `cpu-pressure` | compute-yield duty cycles 0..100% with useful-computation and I/O measurement |
| `multi-ring` | N cores × shared / dedicated / opportunistic for N = 3,4,6,8 |

`scripts/run.py` prints an estimated runtime before starting, randomizes trial
order within each repetition block using recorded seeds, isolates every trial in
a fresh process, supports `--resume` (only valid trials with matching
configuration, binary SHA-256 and trace mode are skipped), and writes a suite
manifest with the order. Use `--profile quick` for short validation runs,
`--filter` for a subset and `--dry-run` to print commands. `--resume` requires
`suite_case.json` written by `run.py`.

## Results and report

Raw trials are stored at
`results/<machine_id>/<kernel_release>/<suite>/<run_id>/` with:

- `trial.json` — all required fields (null for missing) plus provenance and extras
- `config.json`, `system.json`, `system_snapshot.json`, `topology.json`
- `latency_histogram.csv` — log-linear histogram (16 sub-buckets/octave; upper
  bucket bound, max relative quantisation error 6.25%; exact min/max)
- `workers.csv` — procfs snapshot estimate of worker lifetimes/affinity/policy
- `benchmark.log`, `suite_case.json`; with tracing: `trace_raw.log`,
  `trace_summary.json`, `worker_sched_delay_histogram.csv`, `workers_trace.csv`,
  `trace_timeline.csv`

Run directories are never overwritten (a suffix is added if a run ID exists).
`python3 scripts/analyze.py --input results/ --output report/` rebuilds
`report/report.md`, `trials.csv`, `aggregated.csv`, `aggregated.json`,
`report_summary.json` and PNG/SVG figures from raw trials. Figures that require
missing data (for example trace-derived CDFs or worker lifetimes) are omitted and
listed explicitly; no measurements are simulated.

## Storage safety (write suites)

Write tests are **disabled unless explicitly opted in** with
`--allow-write-tests`. `run.py` also requires `--test-directory`; the binary
creates a fresh private subdirectory (`iowq-bench-XXXXXX`, mode 0700), checks
free space (file bytes + 256 MiB headroom), creates files with `O_EXCL`, caps
each file at 64 MiB and total submitted bytes at `--max-write-bytes` (default
8 GiB per trial), never overwrites existing files, never opens raw devices, and
unlinks only files/directories it created on normal termination. If a trial is
killed abnormally, remove leftover private directories manually:
`find /path/to/testdir -maxdepth 1 -type d -name 'iowq-bench-*' -print` then
remove the ones created by your run. Mixed-write-fsync is intentionally
unordered pool stress; durable modes use explicit batch tracking or linked
write→fsync pairs.

## Tracing

See `tracing/README.md`. `scripts/run.py --suite ... --trace bpf` requires root
for the collector; when run under `sudo`, the benchmark itself is launched with
`SUDO_UID`/`SUDO_GID` so its user and resource limits match an untraced run.
`--trace perf` is a best-effort fallback. The collector must be verified on each
kernel boot; unavailable tracing is recorded, not fabricated.

## Documentation

- `docs/methodology.md` — placement, workloads, competitor protocol, metrics,
  statistics, closed-loop limitations, storage policy.
- `docs/kernel_internals.md` — review of `io-wq.c` in 6.8/6.17/7.0, upstream
  commits, affinity/`user_cpus_ptr` interaction, worker model, caveats.
- `docs/interpretation.md` — how to read the report, hypotheses vs evidence.
- `docs/field_definitions.md` — every trial field, unit and denominator.
- `report/report.md` — generated analysis from real trials in `results/`.

## Cross-kernel operator sequence

The same userspace binary and executable must be used across boots. Rebuild once,
record its SHA-256 (stored in every trial and checked by `--resume`), and do not
change machine-wide settings from the benchmark.

```bash
# On the host, build and verify once (any kernel):
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
python3 scripts/check_dependencies.py

# The repository ships a short validation dataset in results/ and report/.
# Before the real 30 s x 5 campaign, preserve it aside so the analyzer does not
# mix short and full-duration trials under the same config IDs:
mv results results-sample-short && mkdir results

# After manually booting Linux 6.8 (GRUB: Advanced options -> 6.8 entry):
uname -r                         # expect 6.8.x
./build/iowq-bench --inspect
python3 scripts/run.py --suite smoke
python3 scripts/run.py --suite contention --repetitions 5
python3 scripts/run.py --suite queue-depth --repetitions 5
python3 scripts/run.py --suite cpu-pressure --repetitions 5
python3 scripts/run.py --suite multi-ring --repetitions 3
# Optional privileged tracing (verify tracepoints on this boot first):
sudo python3 scripts/run.py --suite contention --trace bpf --repetitions 3
# Write suites (explicit opt-in; choose an expendable directory):
python3 scripts/run.py --suite worker-churn --allow-write-tests --test-directory /path/to/benchmark-storage
python3 scripts/run.py --suite worker-limits --allow-write-tests --test-directory /path/to/benchmark-storage

# Repeat the same block after manually booting Linux 6.17, then Linux 7.0.
# Results are stored under results/<machine>/<kernel>/<suite>/ and never overwritten.
# If a boot is interrupted, continue with --resume (same binary + config required).

# After all three kernels (one command):
python3 scripts/analyze.py --input results/ --output report/
```

`--resume` skips only valid trials whose configuration, binary SHA-256 and trace
mode match. `report/report.md` will then contain three kernel series or label any
missing kernel explicitly.

No license file is included; add one only if authorized by the project owner.

## Comparing batch and continuous submission

Asynchronous cached reads default to `--submission-mode batch`, which drains
a group before refilling. In `continuous` mode the producer refills freed
slots after each completion or group of available completions. Queue depth
is an upper bound in both modes. Keep the two experiments in separate output
directories for independent plots.

```bash
python3 scripts/run.py --suite queue-depth --submission-mode batch --output results/batch
python3 scripts/run.py --suite queue-depth --submission-mode continuous --output results/continuous
```

Each suite invocation creates a campaign ID. Use `--resume` to reuse the
last campaign for this machine, kernel and suite. Pass the same explicit
`--campaign-id` for split runs that should share controls. Matching also
requires compatible trace settings, executable hash, workload, producer and
I/O CPUs, warmup and duration. Duplicate controls for one repetition leave
the comparison unset with a `baseline_error` in the trial CSV.
