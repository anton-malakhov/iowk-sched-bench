#!/usr/bin/env python3
"""Run iowq-sched-bench suites with randomized order, resume, and optional tracing."""

from __future__ import annotations

import argparse
import copy
import json
import os
import random
import shutil
import signal
import subprocess
import sys
import time
import uuid
from pathlib import Path
from typing import Any

import yaml

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
sys.path.insert(0, str(SCRIPT_DIR))

from iowq_common import (  # noqa: E402
    ensure_dir,
    git_commit,
    kernel_release,
    load_trials,
    machine_id,
    sanitize_id,
    sha256_file,
    write_json,
)
from collect_system_info import collect as collect_system_info  # noqa: E402

# Arguments passed straight to the benchmark, in deterministic order.
FLAG_ORDER = [
    "workload", "io_mode", "read_mode", "submission_mode", "queue_depth", "block_size",
    "file_size_mib", "file_count", "fsync_frequency", "seed",
    "producer_cpu", "io_cpu", "competitor_cpu", "control_cpu", "placement",
    "competitor_mode", "competitor_policy", "competitor_nice",
    "duty_cycle", "burst_us", "sleep_us", "spin_us", "adaptive_notify_every",
    "iowq_affinity", "bounded_worker_limit", "unbounded_worker_limit",
    "warmup", "duration", "cooldown", "watchdog_seconds", "worker_poll_ms",
    "sample_every", "burst_seconds", "idle_seconds", "core_class",
    "workers", "multi_ring_mode", "app_burst_units",
]
BENCH_ONLY_FLAGS = {"iowq_affinity"}


def load_yaml(path: Path) -> dict[str, Any]:
    with open(path) as f:
        data = yaml.safe_load(f) or {}
    if not isinstance(data, dict):
        raise ValueError(f"{path}: expected a YAML mapping")
    return data


def apply_quick_defaults(config: dict[str, Any], profile: str) -> dict[str, Any]:
    defaults = copy.deepcopy(config.get("defaults", {}))
    if profile == "quick":
        quick = config.get("quick", {})
        if isinstance(quick, dict):
            for key in ("warmup", "duration", "repetitions"):
                if key in quick:
                    defaults[key] = quick[key]
    return defaults


def case_repetitions(config: dict[str, Any], profile: str, cli_reps: int | None) -> int:
    if cli_reps is not None:
        return cli_reps
    if profile == "quick":
        quick = config.get("quick", {})
        if isinstance(quick, dict) and "repetitions" in quick:
            return int(quick["repetitions"])
    return int(config.get("defaults", {}).get("repetitions", 1))


def build_cases(config: dict[str, Any], profile: str) -> list[dict[str, Any]]:
    defaults = apply_quick_defaults(config, profile)
    suite = config["suite"]
    cases: list[dict[str, Any]] = []

    def add(case_id: str, label: str, args: dict[str, Any], baseline: str | None) -> None:
        merged = copy.deepcopy(defaults)
        merged.update(copy.deepcopy(args))
        baseline_id = baseline if baseline is not None else config.get("baseline_id")
        cases.append({
            "id": case_id,
            "label": label,
            "args": merged,
            "baseline_id": baseline_id,
        })

    if "cases" in config:
        for c in config["cases"]:
            add(c["id"], c.get("label", ""), c.get("args", {}), c.get("baseline_id"))
        return cases

    if suite == "queue-depth":
        depths = config.get("quick_depths" if profile == "quick" else "depths", config.get("depths", []))
        modes = config.get("modes", [])
        baseline_mode = next((m["id"] for m in modes if m.get("baseline")), None)
        for mode in modes:
            for depth in depths:
                baseline = f"{baseline_mode}-d{depth}" if baseline_mode else None
                args = copy.deepcopy(mode.get("args", {}))
                args["queue_depth"] = depth
                add(f"{mode['id']}-d{depth}", f"{mode.get('label', mode['id'])}; depth {depth}",
                    args, baseline)
        return cases

    if suite == "worker-limits":
        limits = config.get("quick_limits" if profile == "quick" else "limits", [0])
        templates = config.get("templates", [])
        for template in templates:
            base_id = f"{template['id']}-limdefault"
            for limit in limits:
                suffix = "default" if int(limit) == 0 else f"lim{limit}"
                args = copy.deepcopy(template.get("args", {}))
                args["bounded_worker_limit"] = int(limit)
                label = f"{template['id']}; bounded worker limit " + ("default" if int(limit) == 0 else str(limit))
                add(f"{template['id']}-{suffix}", label, args, base_id)
        return cases

    if suite == "cpu-pressure":
        duties = config.get("quick_duties" if profile == "quick" else "duties", [0, 100])
        burst = int(config.get("burst_us", 100))
        baseline_id = f"dedicated-cy-b{burst}-d100"
        add(baseline_id, f"Dedicated control core, compute-yield OTHER nice 0, burst {burst} us, duty 100%",
            {
                "placement": "dedicated", "competitor_mode": "compute-yield",
                "competitor_policy": "OTHER", "competitor_nice": 0,
                "burst_us": burst, "duty_cycle": 100,
            }, baseline_id)
        for duty in duties:
            add(f"shared-cy-b{burst}-d{int(duty)}",
                f"Shared I/O core, compute-yield OTHER nice 0, burst {burst} us, duty {duty}%",
                {
                    "placement": "shared", "competitor_mode": "compute-yield",
                    "competitor_policy": "OTHER", "competitor_nice": 0,
                    "burst_us": burst, "duty_cycle": duty,
                }, baseline_id)
        return cases

    if suite == "multi-ring":
        workers = config.get("quick_workers" if profile == "quick" else "workers", [3])
        modes = config.get("modes", ["shared", "dedicated", "opportunistic"])
        for n in workers:
            baseline_id = f"mr-dedicated-n{n}"
            for mode in modes:
                add(f"mr-{mode}-n{n}",
                    f"Multi-ring {mode}; {n} cores; workload {n if mode != 'dedicated' else n - 1} app worker(s)",
                    {
                        "workload": "multi-ring", "io_mode": "forced-async",
                        "multi_ring_mode": mode, "workers": int(n),
                        "competitor_mode": "none",
                    }, baseline_id)
        return cases

    raise ValueError(f"no case builder for suite {suite!r}")


def normalize_args(args: dict[str, Any]) -> dict[str, Any]:
    """Keep only JSON-safe scalar values, dropping None/empty flags."""
    out: dict[str, Any] = {}
    for key, value in args.items():
        if key == "trace" or value is None:
            continue
        if isinstance(value, bool):
            out[key] = value
        elif isinstance(value, (int, float, str)):
            out[key] = value
        else:
            out[key] = str(value)
    return out


def apply_overrides(cases: list[dict[str, Any]], args: argparse.Namespace,
                    config: dict[str, Any]) -> list[dict[str, Any]]:
    selected = cases
    if args.filter:
        wanted = {x.strip() for x in args.filter.split(",") if x.strip()}
        selected = []
        for c in cases:
            if c["id"] in wanted or any(w in c["id"] for w in wanted):
                selected.append(c)
        if not selected:
            raise SystemExit(f"error: --filter matched no cases")
    for c in selected:
        if args.warmup is not None:
            c["args"]["warmup"] = args.warmup
        if args.duration is not None:
            c["args"]["duration"] = args.duration
    return selected


def benchmark_flag(key: str) -> str:
    return "--" + key.replace("_", "-")


def build_command(binary: Path, suite: str, case: dict[str, Any], repetition: int,
                  run_id: str, output: Path, args: argparse.Namespace,
                  machine: str, kernel: str, commit: str, binary_sha: str,
                  trace: str, test_dir: str | None, max_write_bytes: int | None,
                  startup_delay_ms: int) -> list[str]:
    cmd = [
        str(binary),
        "--suite", suite,
        "--run-id", run_id,
        "--output", str(output),
        "--repetition", str(repetition),
        "--machine-id", machine,
        "--git-commit", commit,
        "--binary-sha256", binary_sha,
        "--config-id", case["id"],
        "--config-label", case.get("label", ""),
        "--trace", trace,
    ]
    if case.get("baseline_id"):
        cmd += ["--baseline-id", str(case["baseline_id"])]
    if startup_delay_ms > 0:
        cmd += ["--startup-delay-ms", str(startup_delay_ms)]
    cargs = normalize_args(case["args"])
    for key in FLAG_ORDER:
        if key not in cargs:
            continue
        value = cargs[key]
        if key == "trace":
            continue
        if key in ("iowq_affinity",) and value == "io":
            # Still pass explicitly for provenance? The default is io; passing
            # it keeps the command self-describing.
            pass
        if isinstance(value, bool):
            if value:
                cmd.append(benchmark_flag(key))
            continue
        cmd += [benchmark_flag(key), str(value)]
    if cargs.get("workload") in ("write-only", "write-fsync", "multi-file-fsync",
                                  "same-file-fsync", "mixed-write-fsync"):
        if not args.allow_write_tests or not test_dir:
            raise SystemExit("error: write suite requires --allow-write-tests and --test-directory")
        cmd += ["--allow-write-tests", "--test-directory", test_dir]
        if max_write_bytes is not None:
            cmd += ["--max-write-bytes", str(max_write_bytes)]
    # Remove any accidental duplicate values caused by overrides.
    return cmd


def is_write_case(case: dict[str, Any]) -> bool:
    return str(case["args"].get("workload", "")) in (
        "write-only", "write-fsync", "multi-file-fsync", "same-file-fsync", "mixed-write-fsync"
    )


def canonical_signature(payload: dict[str, Any]) -> str:
    return json.dumps(payload, sort_keys=True, separators=(",", ":"))


def make_signature(suite: str, case: dict[str, Any], repetition: int, args: argparse.Namespace,
                   machine: str, kernel: str, binary_sha: str, trace: str,
                   test_dir: str | None, max_write_bytes: int | None) -> dict[str, Any]:
    return {
        "suite": suite,
        "case_id": case["id"],
        "repetition": repetition,
        "args": normalize_args(case["args"]),
        "machine_id": machine,
        "kernel_release": kernel,
        "binary_sha256": binary_sha,
        "trace": trace,
        "test_directory": test_dir if is_write_case(case) else None,
        "max_write_bytes": max_write_bytes if is_write_case(case) else None,
        "campaign_id": args.campaign_id,
        "profile": args.profile,
    }


def find_resumable(suite_dir: Path, signature: dict[str, Any], expected_sha: str) -> dict[str, Any] | None:
    want = canonical_signature(signature)
    if not suite_dir.exists():
        return None
    for trial_path in sorted(suite_dir.glob("*/trial.json")):
        try:
            trial = json.loads(trial_path.read_text())
        except Exception:
            continue
        if not trial.get("valid"):
            continue
        if trial.get("benchmark_binary_sha256") != expected_sha:
            continue
        meta_path = trial_path.parent / "suite_case.json"
        if not meta_path.exists():
            continue
        try:
            meta = json.loads(meta_path.read_text())
        except Exception:
            continue
        if canonical_signature(meta.get("signature", {})) != want:
            continue
        return trial
    return None


def trace_preflight(trace: str, suite: str) -> tuple[bool, str]:
    if trace == "off":
        return True, ""
    if trace == "bpf":
        if not shutil.which("bpftrace"):
            return False, "bpftrace executable not found"
        tracefs = Path("/sys/kernel/tracing/events/io_uring")
        privileged = os.geteuid() == 0 or os.access(tracefs, os.R_OK)
        if not privileged:
            return False, ("trace bpf needs root/eBPF privileges; run: "
                           "sudo python3 scripts/run.py --suite " + suite + " --trace bpf ...")
        return True, ""
    if trace == "perf":
        if not shutil.which("perf"):
            return False, "perf executable not found"
        paranoid_path = Path("/proc/sys/kernel/perf_event_paranoid")
        paranoid = 999
        try:
            paranoid = int(paranoid_path.read_text().strip())
        except Exception:
            pass
        if os.geteuid() != 0 and paranoid > 1:
            return False, ("perf trace needs root or perf_event_paranoid <= 1 "
                           "(currently " + str(paranoid) + "); run under sudo")
        return True, ""
    return False, f"unknown trace mode {trace!r}"


def drop_privs_fn(uid: int, gid: int):
    def _drop():
        os.setgroups([])
        os.setgid(gid)
        os.setuid(uid)
    return _drop


def prepare_suite_dir(suite_dir: Path) -> None:
    """Create suite dir; when run under sudo, make it writable by SUDO_USER."""
    suite_dir.mkdir(parents=True, exist_ok=True)
    sudo_uid = os.environ.get("SUDO_UID")
    sudo_gid = os.environ.get("SUDO_GID")
    if os.geteuid() == 0 and sudo_uid and sudo_gid:
        uid, gid = int(sudo_uid), int(sudo_gid)
        # Ensure the suite directory itself is owned by the invoking user so the
        # benchmark (which drops privileges) can create run directories inside.
        try:
            os.chown(suite_dir, uid, gid)
        except OSError:
            pass


def start_trace_collector(trace: str, pid: int, run_dir: Path) -> tuple[subprocess.Popen | None, Any, Any, str]:
    if trace == "off":
        return None, None, None, ""
    if trace == "bpf":
        raw_path = run_dir / "trace_raw.log"
        err_path = run_dir / "trace_collector.stderr"
        out_f = open(raw_path, "wb")
        err_f = open(err_path, "wb")
        script = ROOT / "tracing" / "iowq_trace.bt"
        cmd = ["bpftrace", str(script), str(pid)]
        proc = subprocess.Popen(cmd, stdout=out_f, stderr=err_f)
        return proc, out_f, err_f, raw_path.name
    if trace == "perf":
        raw_path = run_dir / "perf.data"
        err_path = run_dir / "trace_collector.stderr"
        out_f = open(run_dir / "trace_collector.stdout", "wb")
        err_f = open(err_path, "wb")
        cmd = ["bash", str(ROOT / "tracing" / "perf_collect.sh"), str(pid), str(raw_path)]
        proc = subprocess.Popen(cmd, stdout=out_f, stderr=err_f)
        return proc, out_f, err_f, raw_path.name
    raise ValueError(f"unknown trace mode {trace}")


def stop_collector(proc: subprocess.Popen | None, out_f: Any, err_f: Any) -> int:
    if proc is not None:
        if proc.poll() is None:
            try:
                proc.send_signal(signal.SIGINT)
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.terminate()
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=3)
            except ProcessLookupError:
                pass
    for f in (out_f, err_f):
        if f is not None:
            try:
                f.close()
            except Exception:
                pass
    return proc.returncode if proc is not None else 0


def run_trial(binary: Path, suite: str, case: dict[str, Any], repetition: int,
              args: argparse.Namespace, ctx: dict[str, Any], suite_dir: Path) -> dict[str, Any]:
    run_id = f"{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}-{sanitize_id(case['id'])}-r{repetition}-{uuid.uuid4().hex[:6]}"
    run_dir = suite_dir / run_id
    trace = ctx["trace"]
    startup_delay_ms = 1500 if trace != "off" else 0
    cmd = build_command(
        binary, suite, case, repetition, run_id, ctx["output"], args,
        ctx["machine_id"], ctx["kernel"], ctx["git_commit"], ctx["binary_sha"],
        trace, ctx["test_dir"], ctx["max_write_bytes"], startup_delay_ms,
    )
    signature = make_signature(
        suite, case, repetition, args, ctx["machine_id"], ctx["kernel"],
        ctx["binary_sha"], trace, ctx["test_dir"], ctx["max_write_bytes"],
    )
    if args.dry_run:
        return {"case_id": case["id"], "repetition": repetition, "dry_run": True,
                "command": cmd, "run_id": run_id, "signature": signature}

    preexec = None
    if os.geteuid() == 0 and os.environ.get("SUDO_UID") and os.environ.get("SUDO_GID"):
        preexec = drop_privs_fn(int(os.environ["SUDO_UID"]), int(os.environ["SUDO_GID"]))

    timeout_s = float(case["args"].get("warmup", 5)) + float(case["args"].get("duration", 30)) + \
                float(case["args"].get("cooldown", 0)) + startup_delay_ms / 1000.0 + \
                max(30.0, float(case["args"].get("watchdog_seconds", 30))) + 40.0
    started = time.time()
    proc = subprocess.Popen(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        start_new_session=True, preexec_fn=preexec,
    )
    collector = None
    out_f = err_f = None
    trace_error = ""
    raw_trace_name = ""
    try:
        if trace != "off":
            # The engine creates the run directory before its startup delay.
            deadline = time.time() + 6.0
            while time.time() < deadline and proc.poll() is None:
                if (run_dir / "topology.json").exists():
                    break
                time.sleep(0.02)
            collector, out_f, err_f, raw_trace_name = start_trace_collector(trace, proc.pid, run_dir)
            time.sleep(0.4)
            if collector.poll() is not None:
                trace_error = f"trace collector exited early with code {collector.returncode}"
                try:
                    proc.kill()
                except ProcessLookupError:
                    pass
        out, _ = proc.communicate(timeout=timeout_s)
        rc = proc.returncode
    except subprocess.TimeoutExpired:
        try:
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        out, _ = proc.communicate()
        rc = 124
        trace_error = trace_error or f"trial timed out after {timeout_s:.0f}s"
    finally:
        if collector is not None:
            stop_collector(collector, out_f, err_f)

    run_dir.mkdir(parents=True, exist_ok=True)
    (run_dir / "benchmark.log").write_text(out or "")
    snap = ctx.get("system_snapshot_path")
    if snap and Path(snap).exists():
        try:
            shutil.copyfile(snap, run_dir / "system_snapshot.json")
        except OSError:
            pass
    write_json(run_dir / "suite_case.json", {
        "signature": signature,
        "case": {"id": case["id"], "label": case.get("label", ""),
                 "baseline_id": case.get("baseline_id")},
        "command": cmd,
        "returncode": rc,
        "trace_mode": trace,
        "trace_error": trace_error,
    })
    trial: dict[str, Any] = {}
    trial_path = run_dir / "trial.json"
    if trial_path.exists():
        try:
            trial = json.loads(trial_path.read_text())
        except Exception:
            trial = {}
    if trial:
        trial["campaign_id"] = args.campaign_id
        trial["benchmark_pid"] = proc.pid
        trial["trace_mode"] = trace
        write_json(trial_path, trial)
    trace_summary = ""
    if trace != "off" and not trace_error and rc == 0 and trial_path.exists():
        parser = ROOT / "tracing" / "parse_trace.py"
        parsed = subprocess.run(
            [sys.executable, str(parser), "--raw", str(run_dir / raw_trace_name),
             "--trial", str(trial_path), "--format", trace,
             "--output", str(run_dir / "trace_summary.json")],
            capture_output=True, text=True,
        )
        if parsed.returncode != 0:
            trace_error = "trace parse failed: " + (parsed.stderr.strip() or parsed.stdout.strip())
        else:
            trace_summary = "trace_summary.json"
            trial = json.loads(trial_path.read_text())
    if trace_error and trial:
        trial["valid"] = False
        trial["invalid_reason"] = trace_error
        write_json(trial_path, trial)
    duration_s = time.time() - started
    result = {
        "case_id": case["id"],
        "label": case.get("label", ""),
        "repetition": repetition,
        "run_id": run_id,
        "run_dir": str(run_dir),
        "returncode": rc,
        "elapsed_seconds": duration_s,
        "valid": bool(trial.get("valid", False)) and not trace_error,
        "trial_valid": bool(trial.get("valid", False)),
        "invalid_reason": trial.get("invalid_reason") or (trace_error if trace_error else None),
        "iops": trial.get("iops"),
        "latency_p99_us": trial.get("latency_p99_us"),
        "trace_error": trace_error,
        "trace_summary": trace_summary,
    }
    return result


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--suite", help="Suite name (configs/<suite>.yaml)")
    ap.add_argument("--config-dir", default=str(ROOT / "configs"))
    ap.add_argument("--binary", default=str(ROOT / "build" / "iowq-bench"))
    ap.add_argument("--output", default=str(ROOT / "results"))
    ap.add_argument("--profile", choices=["quick", "default", "comprehensive"], default="default")
    ap.add_argument("--repetitions", type=int)
    ap.add_argument("--duration", type=float, help="Override measurement seconds for every case")
    ap.add_argument("--warmup", type=float, help="Override warm-up seconds for every case")
    ap.add_argument("--submission-mode", choices=["batch", "continuous"],
                    help="Override cached-read queue refill behavior")
    ap.add_argument("--campaign-id", help="Explicit pairing group for split suite runs")
    ap.add_argument("--resume", action="store_true",
                    help="Skip completed valid trials whose configuration and binary match")
    ap.add_argument("--trace", choices=["off", "perf", "bpf"], default=None)
    ap.add_argument("--allow-write-tests", action="store_true")
    ap.add_argument("--test-directory")
    ap.add_argument("--max-write-bytes", type=int)
    ap.add_argument("--seed", type=int, help="Override order-randomization seed")
    ap.add_argument("--filter", help="Comma-separated case id filters (exact or substring)")
    ap.add_argument("--no-randomize", action="store_true")
    ap.add_argument("--list-cases", action="store_true")
    ap.add_argument("--dry-run", action="store_true", help="Print commands without running")
    args = ap.parse_args(argv)

    if not args.suite:
        ap.error("--suite is required")
    config_path = Path(args.config_dir) / f"{args.suite}.yaml"
    if not config_path.exists():
        print(f"error: config not found: {config_path}", file=sys.stderr)
        return 2
    config = load_yaml(config_path)
    suite = str(config.get("suite", args.suite))
    if suite != args.suite:
        print(f"error: config suite {suite!r} does not match --suite {args.suite!r}", file=sys.stderr)
        return 2

    cases = build_cases(config, args.profile)
    cases = apply_overrides(cases, args, config)
    if args.submission_mode:
        for case in cases:
            case["args"]["submission_mode"] = args.submission_mode
    repetitions = case_repetitions(config, args.profile, args.repetitions)
    if repetitions < 1:
        print("error: repetitions must be >= 1", file=sys.stderr)
        return 2

    if args.list_cases:
        for c in cases:
            print(f"{c['id']}: {c.get('label','')} baseline={c.get('baseline_id')} args={c['args']}")
        return 0

    binary = Path(args.binary)
    if not binary.exists():
        print(f"error: benchmark binary not found: {binary}\n"
              f"build it first: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j\"$(nproc)\"",
              file=sys.stderr)
        return 2
    if not os.access(binary, os.X_OK):
        print(f"error: benchmark binary is not executable: {binary}", file=sys.stderr)
        return 2

    raw_trace = args.trace if args.trace is not None else config.get("defaults", {}).get("trace", "off")
    if raw_trace is False or raw_trace is None:
        trace = "off"
    elif isinstance(raw_trace, str):
        trace = raw_trace.lower()
    else:
        trace = str(raw_trace)
    ok, msg = trace_preflight(trace, suite)
    if not ok:
        print("error: " + msg, file=sys.stderr)
        return 2

    write_suite = bool(config.get("write_suite", False)) or any(is_write_case(c) for c in cases)
    test_dir = None
    max_write_bytes = args.max_write_bytes
    if write_suite:
        if not args.allow_write_tests:
            print("error: this suite writes to persistent storage and requires --allow-write-tests",
                  file=sys.stderr)
            return 2
        if not args.test_directory:
            print("error: this suite requires --test-directory PATH (an existing directory)",
                  file=sys.stderr)
            return 2
        test_dir = os.path.abspath(args.test_directory)
        if not os.path.isdir(test_dir):
            print(f"error: test directory does not exist: {test_dir}", file=sys.stderr)
            return 2
        if max_write_bytes is None:
            max_write_bytes = int(config.get("defaults", {}).get("max_write_bytes", 0)) or None
        if max_write_bytes is not None and max_write_bytes <= 0:
            print("error: --max-write-bytes must be > 0", file=sys.stderr)
            return 2

    machine = machine_id()
    kernel = kernel_release()
    commit = git_commit(ROOT)
    binary_sha = sha256_file(binary)
    output = Path(args.output).resolve()
    suite_dir = output / sanitize_id(machine) / sanitize_id(kernel) / sanitize_id(suite)
    ensure_dir(suite_dir)
    prepare_suite_dir(suite_dir)
    campaign_file = suite_dir / ".last-campaign"
    if not args.campaign_id and args.resume and campaign_file.exists():
        args.campaign_id = campaign_file.read_text().strip()
    args.campaign_id = args.campaign_id or uuid.uuid4().hex
    if not args.dry_run:
        campaign_file.write_text(args.campaign_id + "\n")

    order_seed = args.seed if args.seed is not None else int(config.get("order_seed", 20261227))
    randomize = bool(config.get("randomize", True)) and not args.no_randomize

    snapshot_path = suite_dir / "system_snapshot.json"
    try:
        write_json(snapshot_path, collect_system_info(str(binary), test_dir))
    except Exception as exc:
        print(f"warning: system snapshot collection failed: {exc}", file=sys.stderr)

    ctx = {
        "machine_id": machine,
        "kernel": kernel,
        "git_commit": commit,
        "binary_sha": binary_sha,
        "output": output,
        "trace": trace,
        "test_dir": test_dir,
        "max_write_bytes": max_write_bytes,
        "system_snapshot_path": str(snapshot_path),
    }

    # Build the randomized order for each repetition block.
    order_blocks: list[list[dict[str, Any]]] = []
    order_seeds: list[int] = []
    for rep in range(1, repetitions + 1):
        block = list(cases)
        if randomize:
            rep_seed = order_seed + rep * 1009
            random.Random(rep_seed).shuffle(block)
            order_seeds.append(rep_seed)
        else:
            order_seeds.append(order_seed)
        order_blocks.append(block)

    # Resume check + runtime estimate.
    planned: list[tuple[int, dict[str, Any], bool, dict[str, Any] | None]] = []
    resumed_any = 0
    for rep, block in zip(range(1, repetitions + 1), order_blocks):
        for case in block:
            sig = make_signature(suite, case, rep, args, machine, kernel, binary_sha,
                                 trace, test_dir, max_write_bytes)
            existing = find_resumable(suite_dir, sig, binary_sha) if args.resume else None
            if existing is not None:
                resumed_any += 1
            planned.append((rep, case, existing is not None, existing))

    per_trial = sum(
        float(c["args"].get("warmup", 5)) + float(c["args"].get("duration", 30)) +
        float(c["args"].get("cooldown", 0)) + 1.5 + (2.0 if trace != "off" else 0.0)
        for c in cases
    ) * repetitions
    remaining = sum(
        float(c["args"].get("warmup", 5)) + float(c["args"].get("duration", 30)) +
        float(c["args"].get("cooldown", 0)) + 1.5 + (2.0 if trace != "off" else 0.0)
        for _, c, skipped, _ in planned if not skipped
    )
    print(f"suite={suite} profile={args.profile} cases={len(cases)} repetitions={repetitions} "
          f"trials={len(planned)} resumed={resumed_any} trace={trace}")
    print(f"binary={binary} sha256={binary_sha[:12]} commit={commit} kernel={kernel} machine={machine}")
    print(f"output={suite_dir}")
    print(f"estimated runtime: total {per_trial:.1f}s, remaining {remaining:.1f}s "
          f"(order_seed={order_seed}, randomized={randomize})")
    if args.dry_run:
        for rep, case, skipped, _ in planned:
            if skipped:
                print(f"[resume] rep={rep} case={case['id']}")
                continue
            res = run_trial(binary, suite, case, rep, args, ctx, suite_dir)
            print(f"[dry-run] rep={rep} case={case['id']}: {' '.join(res['command'])}")
        return 0

    manifest_path = suite_dir / f"suite_manifest_{time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())}_{uuid.uuid4().hex[:6]}.json"
    manifest: dict[str, Any] = {
        "suite": suite, "profile": args.profile, "machine_id": machine,
        "kernel_release": kernel, "binary": str(binary), "binary_sha256": binary_sha,
        "git_commit": commit, "trace": trace, "test_directory": test_dir,
        "max_write_bytes": max_write_bytes, "order_seed": order_seed,
        "randomize": randomize, "repetitions": repetitions,
        "orders": [
            {"repetition": rep, "seed": order_seeds[rep - 1],
             "cases": [c["id"] for c in block]}
            for rep, block in zip(range(1, repetitions + 1), order_blocks)
        ],
        "results": [], "resumed": [], "started_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }

    failures = 0
    executed = 0
    start_time = time.time()
    try:
        for rep, case, skipped, existing in planned:
            if skipped:
                manifest["resumed"].append({
                    "case_id": case["id"], "repetition": rep,
                    "run_id": existing.get("run_id"), "iops": existing.get("iops"),
                })
                print(f"[resume] rep={rep} case={case['id']} run={existing.get('run_id')}")
                continue
            executed += 1
            res = run_trial(binary, suite, case, rep, args, ctx, suite_dir)
            manifest["results"].append(res)
            status = "ok" if res["valid"] else "INVALID"
            if not res["valid"]:
                failures += 1
            extra = f" iops={res['iops']:.1f}" if isinstance(res.get("iops"), (int, float)) else ""
            print(f"[{executed}/{len(planned) - resumed_any}] rep={rep} case={case['id']} "
                  f"{status}{extra} ({res['elapsed_seconds']:.1f}s) run={res['run_id']}")
            if not res["valid"]:
                print(f"    reason: {res.get('invalid_reason')}  dir={res['run_dir']}", file=sys.stderr)
            if res.get("trace_error"):
                print(f"    trace error: {res['trace_error']}", file=sys.stderr)
                failures += 1
    except KeyboardInterrupt:
        print("\ninterrupted; completed trials remain on disk and can be resumed", file=sys.stderr)
        manifest["interrupted"] = True
        manifest["finished_at"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
        manifest["elapsed_seconds"] = time.time() - start_time
        write_json(manifest_path, manifest)
        return 130
    manifest["finished_at"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    manifest["elapsed_seconds"] = time.time() - start_time
    manifest["failures"] = failures
    manifest["manifest_file"] = str(manifest_path)
    write_json(manifest_path, manifest)
    total_valid = len(manifest["resumed"]) + sum(1 for r in manifest["results"] if r["valid"])
    print(f"done: valid={total_valid}/{len(planned)} resumed={len(manifest['resumed'])} "
          f"failures={failures} elapsed={manifest['elapsed_seconds']:.1f}s manifest={manifest_path}")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
