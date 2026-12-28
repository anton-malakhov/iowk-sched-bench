#!/usr/bin/env python3
"""Unit tests for analysis/aggregation and the trace parser using fixtures."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / "tracing"))

import analyze  # noqa: E402
import parse_trace  # noqa: E402
import pandas as pd  # noqa: E402


def make_trial(case_id: str, rep: int, iops: float, p99: float, compute: float | None,
               baseline_id: str | None = "B", suite: str = "contention") -> dict:
    return {
        "timestamp": "2026-01-01T00:00:00Z",
        "machine_id": "test-machine",
        "kernel_version": "7.0.0-test",
        "benchmark_git_commit": "fixture",
        "benchmark_binary_sha256": "1" * 64,
        "compiler_version": "g++ test",
        "liburing_version": "2.5",
        "suite": suite,
        "run_id": f"{case_id}-r{rep}",
        "seed": 1,
        "workload": "cached-read",
        "io_mode": "forced-async",
        "queue_depth": 1,
        "block_size": 4096,
        "file_count": 1,
        "fsync_frequency": 16,
        "producer_cpu": 2,
        "io_cpu": 4,
        "competitor_cpu": 4 if case_id != "B" else 6,
        "competitor_mode": "none" if case_id == "A" else "compute",
        "competitor_policy": None if case_id == "A" else "OTHER",
        "competitor_nice": None if case_id == "A" else 0,
        "requested_affinity": "4",
        "effective_affinity": "4",
        "bounded_worker_limit": 32,
        "unbounded_worker_limit": 1000,
        "warmup_seconds": 1,
        "measurement_seconds": 5,
        "repetition": rep,
        "completed_operations": 500000,
        "failed_operations": 0,
        "iops": iops,
        "bandwidth_mib_s": iops * 4096 / 1048576,
        "latency_mean_us": p99 / 3,
        "latency_p50_us": p99 / 2,
        "latency_p95_us": p99 * 0.9,
        "latency_p99_us": p99,
        "latency_p999_us": p99 * 1.5,
        "latency_max_us": p99 * 2,
        "competitor_compute_rate": compute,
        "worker_creations": 0,
        "worker_exits": 0,
        "peak_workers": 1,
        "worker_sched_delay_p50_us": None,
        "worker_sched_delay_p99_us": None,
        "worker_sched_delay_max_us": None,
        "cpu_time_seconds": 5.0,
        "context_switches": 1000,
        "cpu_migrations": 0,
        "trace_enabled": False,
        "trace_events_lost": 0,
        "valid": True,
        "invalid_reason": None,
        "config_id": case_id,
        "config_label": f"config {case_id}",
        "baseline_id": baseline_id,
        "placement": "dedicated" if case_id == "B" else "shared",
        "read_mode": "sequential",
        "competitor_duty_cycle": 100,
        "threshold_marker": False,
    }


class AnalysisTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="iowq-analysis-test-")
        self.root = Path(self.tmp.name)
        self.results = self.root / "results"
        self.report = self.root / "report"
        suite_dir = self.results / "test-machine" / "7.0.0-test" / "contention"
        cases = {
            "A": (1100.0, 10.0, None),
            "B": (1000.0, 10.0, 1000.0),
            "C": (500.0, 20.0, 200.0),
            "F": (800.0, 12.0, 0.0),
        }
        for cid, (iops, p99, comp) in cases.items():
            for rep in (1, 2):
                d = suite_dir / f"{cid}-r{rep}"
                d.mkdir(parents=True)
                t = make_trial(cid, rep, iops + (rep - 1) * 10, p99, comp)
                (d / "trial.json").write_text(json.dumps(t))

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_analysis_metrics_report_and_figures(self) -> None:
        rc = analyze.main(["--input", str(self.results), "--output", str(self.report)])
        self.assertEqual(rc, 0)
        self.assertTrue((self.report / "report.md").exists())
        self.assertTrue((self.report / "trials.csv").exists())
        self.assertTrue((self.report / "aggregated.csv").exists())
        trials = pd.read_csv(self.report / "trials.csv")
        agg = pd.read_csv(self.report / "aggregated.csv")
        c_rows = trials[trials["config_id"] == "C"]
        self.assertTrue(len(c_rows) >= 1)
        for _, row in c_rows.iterrows():
            self.assertAlmostEqual(row["throughput_retention"], row["iops"] / row["baseline_iops"], places=6)
            self.assertAlmostEqual(row["p99_amplification"], row["latency_p99_us"] / row["baseline_p99_us"], places=6)
            self.assertAlmostEqual(row["paired_iops_diff"], row["iops"] - row["baseline_iops"], places=6)
        b = agg[agg["config_id"] == "B"].iloc[0]
        self.assertAlmostEqual(b["throughput_retention_median"], 1.0, places=6)
        self.assertEqual(int(b["n"]), 2)
        f = agg[agg["config_id"] == "F"].iloc[0]
        self.assertAlmostEqual(f["useful_computation_retention_median"], 0.0, places=6)
        a = agg[agg["config_id"] == "A"].iloc[0]
        self.assertAlmostEqual(a["throughput_retention_median"], 1.0995, places=3)
        report = (self.report / "report.md").read_text()
        self.assertIn("Summary: IOPS and worker scheduling delay", report)
        self.assertIn("n/a (untraced)", report)
        self.assertIn("Partial report", report)
        for fig in ("fig1_iops_by_competitor_mode.png", "fig2_throughput_retention.png",
                    "fig3_p99_latency.png", "fig8_pareto_compute_vs_iops.png"):
            self.assertTrue((self.report / "figures" / fig).exists(), fig)
        self.assertIn("fig4", report)
        self.assertIn("No worker scheduling-delay trace histograms", report)

    def test_baseline_requires_unique_compatible_repetition(self):
        df, _, _ = analyze.load_dataframe(self.results)
        b = df[(df.config_id == "B") & (df.repetition == 1)].copy()
        c = df[(df.config_id == "C") & (df.repetition == 1)]
        for field, value in [("trace_provenance", "traced"), ("trace_mode", "perf"),
                             ("campaign_id", "other"), ("measurement_seconds", 1),
                             ("benchmark_binary_sha256", "other"), ("submission_mode", "continuous")]:
            with self.subTest(field=field):
                other = b.copy()
                other[field] = value
                other["iops"] = 42
                result = analyze.compute_derived(pd.concat([other, b, c], ignore_index=True))
                self.assertEqual(result.iloc[-1].baseline_iops, 1000)
        ambiguous = analyze.compute_derived(pd.concat([b, b, c], ignore_index=True))
        self.assertFalse(ambiguous.iloc[-1].paired)
        self.assertTrue(pd.isna(ambiguous.iloc[-1].baseline_iops))

    def test_perf_external_wakeup_idle_switch_and_foreign_worker(self):
        events, _ = parse_trace.parse_perf_text("""bench 100/101 [001] 3.000000000: task:task_rename: pid=101 oldcomm=bench newcomm=iou-wrk-100
external 22/22 [002] 3.000001000: sched:sched_wakeup: iou-wrk-100:101 [120] CPU:001
swapper 0/0 [001] 3.000001123: sched:sched_switch: swapper:0 [120] R ==> iou-wrk-100:101 [120]
external 22/22 [002] 3.000002000: sched:sched_wakeup: comm=iou-wrk-22 pid=23 prio=120 target_cpu=001
swapper 0/0 [001] 3.000004000: sched:sched_switch: prev_comm=idle prev_pid=0 prev_state=R ==> next_comm=iou-wrk-22 next_pid=23
""")
        own = parse_trace.scope_perf(events, 100)
        self.assertEqual(len(own), 3)
        analysis = parse_trace.analyze_events(own)
        self.assertEqual(analysis["runnable_delays_ns"], [123])
        self.assertEqual(analysis["summary"]["worker_creations"], 0)
        self.assertEqual(analysis["summary"]["workers_without_birth_event"], 1)

    def test_binary_perf_with_embedded_event_name(self):
        from unittest.mock import patch
        raw = self.root / "perf.data"
        raw.write_bytes(b"PERFILE2\\0sched_switch")
        with patch.object(parse_trace.subprocess, "Popen") as popen:
            proc = popen.return_value.__enter__.return_value
            proc.stdout = iter(["x 1/2 [001] 1.000000001: sched:sched_wakeup: comm=iou-wrk-1 pid=5"])
            proc.wait.return_value = 0
            events, _ = parse_trace.load_perf(raw)
            self.assertEqual(events[0]["fields"]["target_pid"], 5)
            self.assertIn("--ns", popen.call_args.args[0])

    def test_worker_lifetime_window(self):
        events, _ = parse_trace.parse_perf_text("""bench 100/100 [001] 1.0: sched:sched_process_fork: child_pid=101 child_comm=bench
bench 100/101 [001] 1.1: task:task_rename: pid=101 newcomm=iou-wrk-100
external 22/22 [002] 1.2: sched:sched_wakeup: comm=iou-wrk-100 pid=101
idle 0/0 [001] 1.3: sched:sched_switch: prev_pid=0 next_pid=101 next_comm=iou-wrk-100
iou-wrk-100 100/101 [001] 1.4: sched:sched_process_exit: comm=iou-wrk-100 pid=101
""")
        s = parse_trace.analyze_events(events, 1_250_000_000, 1_350_000_000)["summary"]
        self.assertEqual((s["worker_creations_total"], s["worker_exits_total"]), (1, 1))
        self.assertEqual((s["worker_creations"], s["worker_exits"]), (0, 0))
        self.assertEqual((s["workers_alive_at_start"], s["workers_alive_at_end"]), (1, 1))
        self.assertEqual(s["runnable_delay_samples"], 0)

    def test_trace_parser_updates_trial(self) -> None:
        raw = self.root / "trace_raw.log"
        rows = [
            "ts_ns,event,pid,tid,cpu,arg1,arg2,arg3,arg4,arg5",
            "900,sched_process_fork,100,1,2,bench,1,bench,5,0",
            "1000,task_rename,100,1,2,5,iowq-bench,iou-wrk-123,0,0",
            "1000,io_uring_submit_req,100,1,2,1,read,0,0,0",
            "1200,io_uring_queue_async_work,100,1,2,1,read,0,0,0",
            "2000,sched_wakeup,100,1,2,iou-wrk-123,5,120,2,0",
            "2500,sched_switch,100,1,2,iowq-bench,1,iou-wrk-123,5,120",
            "3000,io_uring_complete,5,5,4,1,4096,0,0,0",
            "4000,sched_process_exit,5,5,4,iou-wrk-123,5,120,0,0",
            "5000,END,0,0,-1,0,0,0,0,0",
        ]
        raw.write_text("\n".join(rows) + "\n")
        trial_path = self.root / "trial.json"
        trial_path.write_text(json.dumps({"run_id": "trace-test", "valid": True}))
        out = self.root / "trace_summary.json"
        rc = parse_trace.main(["--raw", str(raw), "--trial", str(trial_path),
                               "--format", "bpf", "--output", str(out)])
        self.assertEqual(rc, 0)
        summary = json.loads(out.read_text())
        self.assertEqual(summary["worker_creations"], 1)
        self.assertEqual(summary["worker_exits"], 1)
        self.assertEqual(summary["runnable_delay_samples"], 1)
        self.assertAlmostEqual(summary["worker_sched_delay_p50_us"], 0.5, places=6)
        self.assertAlmostEqual(summary["request_submit_to_complete_p50_us"], 2.0, places=6)
        updated = json.loads(trial_path.read_text())
        self.assertTrue(updated["trace_enabled"])
        self.assertIsNone(updated["trace_events_lost"])
        self.assertEqual(updated["worker_source"], "trace_events")
        self.assertEqual(updated["worker_creations"], 1)
        self.assertAlmostEqual(updated["worker_sched_delay_p99_us"], 0.5, places=6)
        self.assertTrue((self.root / "worker_sched_delay_histogram.csv").exists())
        self.assertTrue((self.root / "workers_trace.csv").exists())
        self.assertTrue((self.root / "trace_timeline.csv").exists())
        hist = pd.read_csv(self.root / "worker_sched_delay_histogram.csv")
        self.assertGreaterEqual(hist["count"].sum(), 1)

    def test_empty_input(self) -> None:
        rc = analyze.main(["--input", str(self.root / "none"), "--output", str(self.report)])
        self.assertEqual(rc, 1)
        self.assertTrue((self.report / "report.md").exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
