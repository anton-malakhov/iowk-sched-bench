#!/usr/bin/env python3
"""Integration tests for the iowq-bench CLI (invoked by CTest)."""

from __future__ import annotations

import json
import os
import platform
import subprocess
import sys
import tempfile
import unittest
import uuid
from pathlib import Path


def sanitize(value: str) -> str:
    import re
    return re.sub(r"[^A-Za-z0-9._-]", "_", str(value)) or "unknown"


class CliTests(unittest.TestCase):
    binary: str

    @classmethod
    def setUpClass(cls) -> None:
        if not getattr(cls, "binary", ""):
            raise SystemExit("usage: test_cli.py /path/to/iowq-bench")
        cls.tmp = tempfile.TemporaryDirectory(prefix="iowq-cli-test-")
        cls.root = Path(cls.tmp.name)
        cls.out = cls.root / "results"
        cls.machine = "cli-test-machine"
        cls.kernel = platform.release()
        cls.suite = "cli"
        cls.counter = 0

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp.cleanup()

    def run_bench(self, extra: list[str], run_id: str | None = None, timeout: int = 60,
                  expect_rc: int | None = 0) -> tuple[subprocess.CompletedProcess, Path | None, dict | None]:
        type(self).counter += 1
        rid = run_id or f"t{self.counter}-{uuid.uuid4().hex[:6]}"
        cmd = [
            self.binary, "--suite", self.suite, "--run-id", rid,
            "--output", str(self.out), "--machine-id", self.machine,
            "--binary-sha256", "0" * 64, "--git-commit", "test",
        ] + extra
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        if expect_rc is not None:
            self.assertEqual(proc.returncode, expect_rc,
                             f"command failed: {' '.join(cmd)}\nstdout={proc.stdout}\nstderr={proc.stderr}")
        trial_path = self.out / sanitize(self.machine) / sanitize(self.kernel) / sanitize(self.suite) / rid / "trial.json"
        trial = json.loads(trial_path.read_text()) if trial_path.exists() else None
        return proc, trial_path, trial

    def test_inspect_json(self) -> None:
        proc = subprocess.run([self.binary, "--inspect", "--json"], capture_output=True, text=True, timeout=20)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        data = json.loads(proc.stdout)
        self.assertIn("topology", data)
        self.assertIn("cpus", data["topology"])
        self.assertGreater(data["topology"]["physical_core_count"], 0)
        self.assertIn("io_uring_disabled", data)

    def test_short_sync_read(self) -> None:
        proc, path, trial = self.run_bench([
            "--workload", "cached-read", "--io-mode", "sync",
            "--warmup", "0.05", "--duration", "0.2", "--output", str(self.out),
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertGreater(trial["completed_operations"], 0)
        self.assertGreater(trial["iops"], 0)
        self.assertIsNotNone(trial["latency_p99_us"])
        self.assertEqual(trial["io_mode"], "sync")
        self.assertFalse(trial["uses_ring"])
        self.assertTrue((path.parent / "config.json").exists())
        self.assertTrue((path.parent / "latency_histogram.csv").exists())

    def test_forced_async_placement_and_workers(self) -> None:
        proc, path, trial = self.run_bench([
            "--workload", "cached-read", "--io-mode", "forced-async",
            "--warmup", "0.15", "--duration", "0.35", "--queue-depth", "2",
            "--read-mode", "random", "--seed", "7",
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertEqual(trial["requested_affinity"], str(trial["io_cpu"]))
        self.assertEqual(trial["effective_affinity"], str(trial["io_cpu"]))
        self.assertEqual(trial["worker_affinity_mismatches"], 0)
        self.assertEqual(trial["worker_policy_mismatches"], 0)
        self.assertIn("OTHER", trial["worker_observed_policies"])
        self.assertIn(0, trial["worker_observed_nices"])
        self.assertGreaterEqual(trial["worker_creations_total"], 1)
        self.assertGreaterEqual(trial["peak_workers_overall"], 1)
        workers = path.parent / "workers.csv"
        self.assertTrue(workers.exists())
        self.assertIn("lifetime_seconds", workers.read_text())

    def test_continuous_cached_reads(self) -> None:
        _, _, trial = self.run_bench([
            "--workload", "cached-read", "--io-mode", "forced-async",
            "--warmup", "0.1", "--duration", "0.3", "--queue-depth", "8",
            "--submission-mode", "continuous",
        ])
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertEqual(trial["submission_mode"], "continuous")
        self.assertGreater(trial["measurement_end_ns"], trial["measurement_start_ns"])
        self.assertGreater(trial["completed_operations"], 0)
        self.assertEqual(trial["failed_operations"], 0)

    def test_competitor_shared_and_policy(self) -> None:
        proc, path, trial = self.run_bench([
            "--workload", "cached-read", "--io-mode", "forced-async",
            "--producer-cpu", "2", "--io-cpu", "4", "--competitor-cpu", "4",
            "--competitor-mode", "compute", "--competitor-policy", "IDLE",
            "--warmup", "0.1", "--duration", "0.3",
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertEqual(trial["competitor_mode"], "compute")
        self.assertEqual(trial["competitor_policy"], "IDLE")
        self.assertIsNone(trial["competitor_nice"])
        self.assertEqual(trial["competitor_policy_effective"], "IDLE")
        self.assertEqual(trial["competitor_cpu"], 4)
        self.assertTrue(trial["competitor_affinity_ok"])
        self.assertEqual(trial["placement"], "shared")

    def test_placement_validation_rejects_same_core(self) -> None:
        proc, path, trial = self.run_bench([
            "--workload", "cached-read", "--io-mode", "forced-async",
            "--producer-cpu", "2", "--io-cpu", "2",
            "--warmup", "0", "--duration", "0.1",
        ], expect_rc=1)
        self.assertIn("placement", (proc.stderr + proc.stdout).lower())
        self.assertIsNotNone(trial)
        self.assertFalse(trial["valid"])
        self.assertIn("placement", trial["invalid_reason"])

    def test_unknown_option(self) -> None:
        proc = subprocess.run([self.binary, "--definitely-unknown"], capture_output=True, text=True, timeout=10)
        self.assertEqual(proc.returncode, 2)
        self.assertIn("unknown option", proc.stderr)

    def test_write_requires_opt_in(self) -> None:
        proc = subprocess.run([
            self.binary, "--workload", "write-only", "--duration", "0.1",
        ], capture_output=True, text=True, timeout=10)
        self.assertEqual(proc.returncode, 2)
        self.assertIn("allow-write-tests", proc.stderr)

    def test_write_only_cleanup(self) -> None:
        write_dir = self.root / "write-storage"
        write_dir.mkdir()
        proc, path, trial = self.run_bench([
            "--workload", "write-only", "--io-mode", "forced-async",
            "--queue-depth", "4", "--file-count", "2", "--file-size-mib", "1",
            "--allow-write-tests", "--test-directory", str(write_dir),
            "--max-write-bytes", "500000000", "--warmup", "0.02", "--duration", "0.1",
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertGreater(trial["write_operations"], 0)
        self.assertGreater(trial["write_bytes"], 0)
        self.assertEqual(trial["fsync_order"], "none")
        self.assertTrue(trial["test_directory_created"])
        self.assertTrue(trial["fs_cleaned"])
        remaining = list(write_dir.iterdir())
        self.assertEqual(remaining, [], f"write test left files behind: {remaining}")
        self.assertEqual(trial["fs_type"] not in ("", None), True)

    def test_same_file_fsync_linked_pairs(self) -> None:
        write_dir = self.root / "write-fsync"
        write_dir.mkdir()
        proc, path, trial = self.run_bench([
            "--workload", "same-file-fsync", "--io-mode", "forced-async",
            "--queue-depth", "2", "--file-count", "1", "--file-size-mib", "1",
            "--fsync-frequency", "1", "--allow-write-tests", "--test-directory", str(write_dir),
            "--max-write-bytes", "500000000", "--warmup", "0.02", "--duration", "0.1",
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        self.assertGreater(trial["write_operations"], 0)
        self.assertGreater(trial["fsync_operations"], 0)
        self.assertEqual(trial["fsync_order"], "durable_linked_write_fsync_pairs")
        self.assertEqual(list(write_dir.iterdir()), [])

    def test_multiring_dedicated(self) -> None:
        proc, path, trial = self.run_bench([
            "--workload", "multi-ring", "--multi-ring-mode", "dedicated",
            "--workers", "3", "--queue-depth", "2", "--app-burst-units", "20",
            "--warmup", "0.1", "--duration", "0.3",
        ])
        self.assertIsNotNone(trial)
        self.assertTrue(trial["valid"], trial.get("invalid_reason"))
        mr = trial["multi_ring"]
        self.assertEqual(mr["mode"], "dedicated")
        self.assertEqual(mr["app_workers"], 2)
        self.assertEqual(len(mr["workers"]), 2)
        self.assertGreater(mr["useful_compute_units"], 0)
        self.assertGreater(trial["completed_operations"], 0)
        self.assertEqual(trial["worker_affinity_mismatches"], 0)
        self.assertGreaterEqual(trial["worker_creations_total"], 1)

    def test_multi_ring_shared_and_opportunistic(self) -> None:
        for mode, expected_workers in (("shared", 3), ("opportunistic", 3)):
            proc, path, trial = self.run_bench([
                "--workload", "multi-ring", "--multi-ring-mode", mode,
                "--workers", "3", "--queue-depth", "2", "--app-burst-units", "10",
                "--warmup", "0.05", "--duration", "0.2",
            ])
            self.assertIsNotNone(trial)
            self.assertTrue(trial["valid"], f"{mode}: {trial.get('invalid_reason')}")
            mr = trial["multi_ring"]
            self.assertEqual(mr["mode"], mode)
            self.assertEqual(len(mr["workers"]), expected_workers if mode == "shared" else 3)
            if mode == "opportunistic":
                opp = [w for w in mr["workers"] if w["role"] == "opportunistic"]
                self.assertEqual(len(opp), 1)
                self.assertEqual(opp[0]["nice"], 19)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("usage: test_cli.py /path/to/iowq-bench")
    CliTests.binary = sys.argv[1]
    del sys.argv[1:]
    unittest.main(verbosity=2)
