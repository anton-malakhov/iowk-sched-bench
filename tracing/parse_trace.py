#!/usr/bin/env python3
"""Parse bpftrace/perf iowq trace output, update trial.json and derive delay stats.

The collector format is documented in tracing/README.md. Attribution is
deliberately conservative: per-request fields are only populated when explicit
events correlate; worker runnable delay is computed from wakeup->sched_switch
pairs per worker TID and reported with coverage counts. Missing events are
never synthesised.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import re
import subprocess
import sys
from collections import Counter
from collections.abc import Iterable
from decimal import Decimal
from pathlib import Path
from typing import Any

import numpy as np


def percentile(values: list[float], q: float) -> float | None:
    if not values:
        return None
    return float(np.percentile(np.asarray(values, dtype=float), q))


def parse_bpf(path: Path) -> tuple[list[dict[str, Any]], list[str]]:
    events: list[dict[str, Any]] = []
    notes: list[str] = []
    with open(path, newline="", errors="replace") as f:
        reader = csv.reader(f)
        header = next(reader, None)
        if not header or header[0] != "ts_ns":
            raise ValueError("bpftrace raw file does not start with expected CSV header")
        for row in reader:
            if len(row) < 10:
                continue
            try:
                ts = int(row[0])
            except ValueError:
                continue
            ev = row[1]
            if ev == "END":
                break
            try:
                pid, tid, cpu = int(row[2]), int(row[3]), int(row[4])
            except ValueError:
                pid = tid = cpu = -1
            a = row[5:10]
            f: dict[str, Any] = {}
            if ev == "sched_switch":
                f = {"prev_comm": a[0], "prev_pid": int(a[1] or -1), "next_comm": a[2],
                     "next_pid": int(a[3] or -1), "prev_state": a[4]}
            elif ev in ("sched_wakeup", "sched_wakeup_new"):
                f = {"comm": a[0], "target_pid": int(a[1] or -1), "prio": int(a[2] or 0),
                     "target_cpu": int(a[3] or -1)}
            elif ev == "sched_process_fork":
                f = {"parent_comm": a[0], "parent_pid": int(a[1] or -1),
                     "child_comm": a[2], "child_pid": int(a[3] or -1)}
            elif ev == "sched_process_exit":
                f = {"comm": a[0], "pid": int(a[1] or -1), "prio": int(a[2] or 0)}
            elif ev == "task_rename":
                f = {"pid": int(a[0] or -1), "oldcomm": a[1], "newcomm": a[2]}
            elif ev in ("io_uring_queue_async_work", "io_uring_submit_req"):
                f = {"user_data": int(a[0] or 0, 0), "op_str": a[1], "flags": a[2]}
            elif ev == "io_uring_complete":
                f = {"user_data": int(a[0] or 0, 0), "res": int(a[1] or 0), "cflags": a[2]}
            events.append({"ts": ts, "event": ev, "pid": pid, "tid": tid, "cpu": cpu, "fields": f})
    return events, notes


_PERF_RE = re.compile(r"^\s*(?P<comm>.+?)\s+(?P<pid>\d+)(?:\s*/\s*(?P<tid>\d+))?\s+\[(?P<cpu>\d+)\]\s+(?P<ts>\d+\.\d+):\s+(?:[^:]+:)?(?P<event>[\w_]+):\s*(?P<rest>.*)$")
_KV_RE = re.compile(r"(\w+)=(\"[^\"]*\"|\S+)")


def parse_perf_text(text: str | Iterable[str]) -> tuple[list[dict[str, Any]], list[str]]:
    events: list[dict[str, Any]] = []
    notes = ["perf fallback parsing is best-effort; verify tracepoint field names on the running kernel"]
    for line in (text.splitlines() if isinstance(text, str) else text):
        m = _PERF_RE.match(line)
        if not m:
            continue
        ev = m.group("event")
        ts = int(Decimal(m.group("ts")) * 1_000_000_000)
        pid = int(m.group("pid"))
        tid = int(m.group("tid") or m.group("pid"))
        cpu = int(m.group("cpu"))
        comm = m.group("comm").strip()
        f: dict[str, Any] = {}
        for k, v in _KV_RE.findall(m.group("rest")):
            v = v.strip('"')
            if k in ("prev_pid", "next_pid", "pid", "target_pid", "child_pid", "parent_pid"):
                try:
                    f[k] = int(v, 0)
                except ValueError:
                    pass
            elif k == "user_data":
                try:
                    f[k] = int(v, 0)
                except ValueError:
                    pass
            elif k in ("res", "flags", "hashed", "cflags", "prio", "target_cpu"):
                try:
                    f[k] = int(v, 0)
                except ValueError:
                    f[k] = v
            else:
                f[k] = v
        # perf may pretty-print scheduler payloads instead of key=value.
        rest = m.group("rest")
        if ev == "sched_switch" and "next_pid" not in f:
            sw = re.search(r"(.+?):(\d+)\s+\[\d+\]\s+(\S+)\s+==>\s+(.+?):(\d+)\s+\[", rest)
            if not sw:
                continue
            f.update(prev_comm=sw[1], prev_pid=int(sw[2]), prev_state=sw[3],
                     next_comm=sw[4], next_pid=int(sw[5]))
        elif ev in ("sched_wakeup", "sched_wakeup_new"):
            if "pid" in f:
                f["target_pid"] = f["pid"]
            elif "target_pid" not in f:
                wake = re.match(r"(.+?):(\d+)\s+\[", rest)
                if not wake:
                    continue
                f.update(comm=wake[1], target_pid=int(wake[2]))
        elif ev == "sched_process_exit":
            f.setdefault("pid", tid)
        f.setdefault("comm", comm)
        events.append({"ts": ts, "event": ev, "pid": pid, "tid": tid, "cpu": cpu, "fields": f})
    events.sort(key=lambda e: e["ts"])
    return events, notes


def load_perf(path: Path) -> tuple[list[dict[str, Any]], list[str]]:
    with path.open("rb") as stream:
        magic = stream.read(8)
    if magic.startswith(b"ts_ns,"):
        return parse_bpf(path)
    if magic not in (b"PERFILE2", b"2ELIFREP"):
        with path.open(errors="replace") as stream:
            return parse_perf_text(stream)
    cmd = ["perf", "script", "--ns", "-F", "comm,pid,tid,cpu,time,event,trace", "-i", str(path)]
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, errors="replace") as proc:
        assert proc.stdout is not None
        parsed = parse_perf_text(proc.stdout)
        if proc.wait():
            raise ValueError("perf script conversion failed")
        return parsed


def is_worker_comm(comm: str | None) -> bool:
    return bool(comm) and str(comm).startswith("iou-wrk-")


def log_histogram_csv(samples_ns: list[float], path: Path) -> None:
    arr = np.asarray(samples_ns, dtype=float)
    arr = arr[arr > 0]
    if arr.size == 0:
        return
    lo = max(1.0, float(arr.min()))
    hi = max(lo * 1.01, float(arr.max()))
    edges = np.geomspace(lo, hi, num=65)
    counts, _ = np.histogram(arr, bins=edges)
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["bucket", "lower_ns", "upper_ns", "count"])
        for i, c in enumerate(counts):
            if c:
                w.writerow([i, int(edges[i]), int(math.ceil(edges[i + 1])), int(c)])


def scope_perf(events: list[dict[str, Any]], pid: int) -> list[dict[str, Any]]:
    """Identify members by TGID before accepting events from other contexts."""
    workers = set()
    for e in events:
        if e["pid"] != pid:
            continue
        f = e["fields"]
        if e["event"] == "task_rename" and is_worker_comm(f.get("newcomm")):
            workers.add(f.get("pid", e["tid"]))
        elif e["event"] == "sched_switch" and is_worker_comm(f.get("prev_comm")):
            workers.add(f["prev_pid"])
        elif e["event"] == "sched_process_exit" and is_worker_comm(f.get("comm")):
            workers.add(e["tid"])
    scoped = []
    for e in events:
        f = e["fields"]
        if e["event"] == "sched_switch":
            if f.get("prev_pid") not in workers and f.get("next_pid") not in workers:
                continue
            for side in ("prev", "next"):
                if f.get(side + "_pid") not in workers and is_worker_comm(f.get(side + "_comm")):
                    f[side + "_comm"] = "other"
        elif e["event"] in ("sched_wakeup", "sched_wakeup_new"):
            if f.get("target_pid") not in workers:
                continue
        elif e["pid"] != pid:
            continue
        scoped.append(e)
    return scoped


def analyze_events(events: list[dict[str, Any]], start: int = 0,
                   end: int = 2**64) -> dict[str, Any]:
    events.sort(key=lambda e: e["ts"])
    event_counts = Counter(e["event"] for e in events if start <= e["ts"] < end)
    births: dict[int, int] = {}
    worker_tids: set[int] = set()
    worker_comm: dict[int, str] = {}
    first_seen: dict[int, int] = {}
    last_seen: dict[int, int] = {}
    exited: dict[int, int] = {}
    pending_wakeups: dict[int, int] = {}
    runnable_delays_ns: list[float] = []
    runnable_intervals: list[tuple[int, int, int]] = []
    wakeups_total = 0
    wakeups_matched = 0
    max_live = 0
    live: set[int] = set()

    def touch_worker(tid: int, comm: str, ts: int) -> None:
        if tid <= 0:
            return
        if tid not in worker_tids:
            worker_tids.add(tid)
            first_seen[tid] = ts
            live.add(tid)
            nonlocal_peak[0] = max(nonlocal_peak[0], len(live))
        worker_comm[tid] = comm or worker_comm.get(tid, "")
        last_seen[tid] = max(last_seen.get(tid, ts), ts)

    nonlocal_peak = [0]
    submit_ts: dict[int, int] = {}
    queue_ts: dict[int, int] = {}
    submit_to_queue: list[float] = []
    queue_to_complete: list[float] = []
    submit_to_complete: list[float] = []
    submit_count = queue_count = complete_count = 0
    completes_in_window: list[tuple[int, int, int]] = []

    for e in events:
        ts = e["ts"]
        ev = e["event"]
        f = e["fields"]
        measured = start <= ts < end
        if ev.startswith("io_uring_") and not measured:
            continue
        if ev == "sched_switch":
            pc, pp = f.get("prev_comm", ""), f.get("prev_pid", -1)
            nc, np_ = f.get("next_comm", ""), f.get("next_pid", -1)
            if is_worker_comm(pc) and pp > 0:
                touch_worker(pp, pc, ts)
                pending_wakeups.pop(pp, None)
            if is_worker_comm(nc) and np_ > 0:
                touch_worker(np_, nc, ts)
                wake_ts = pending_wakeups.pop(np_, None)
                if measured and wake_ts is not None:
                    delay = ts - wake_ts
                    if delay >= 0:
                        runnable_delays_ns.append(float(delay))
                        runnable_intervals.append((np_, wake_ts, ts))
                        wakeups_matched += 1
        elif ev in ("sched_wakeup", "sched_wakeup_new"):
            comm = f.get("comm", "")
            tpid = f.get("target_pid", -1)
            if is_worker_comm(comm) or tpid in worker_tids:
                if is_worker_comm(comm) and tpid > 0:
                    touch_worker(tpid, comm, ts)
                if measured and tpid > 0:
                    wakeups_total += 1
                    pending_wakeups[tpid] = ts
        elif ev == "sched_process_fork":
            if f.get("child_pid", -1) > 0:
                births[f["child_pid"]] = ts
            if is_worker_comm(f.get("child_comm", "")) and f.get("child_pid", -1) > 0:
                touch_worker(f["child_pid"], f["child_comm"], ts)
        elif ev == "task_rename":
            newc = f.get("newcomm", "")
            tpid = f.get("pid", -1)
            if is_worker_comm(newc) and tpid > 0:
                touch_worker(tpid, newc, ts)
        elif ev == "sched_process_exit":
            comm = f.get("comm", "")
            tpid = f.get("pid", -1)
            if tpid in worker_tids or is_worker_comm(comm):
                if tpid > 0:
                    if tpid not in worker_tids:
                        touch_worker(tpid, comm, ts)
                    last_seen[tpid] = max(last_seen.get(tpid, ts), ts)
                    if tpid not in exited:
                        exited[tpid] = ts
                        live.discard(tpid)
                        pending_wakeups.pop(tpid, None)
        elif ev == "io_uring_submit_req":
            ud = f.get("user_data")
            if ud is not None:
                submit_ts[ud] = ts
                submit_count += 1
        elif ev == "io_uring_queue_async_work":
            ud = f.get("user_data")
            if ud is not None:
                queue_ts[ud] = ts
                queue_count += 1
                if ud in submit_ts and ts >= submit_ts[ud]:
                    submit_to_queue.append(float(ts - submit_ts[ud]))
        elif ev == "io_uring_complete":
            ud = f.get("user_data")
            res = f.get("res", 0)
            if ud is not None:
                complete_count += 1
                completes_in_window.append((ts, int(ud), int(res) if str(res).lstrip("-").isdigit() else 0))
                if ud in queue_ts and ts >= queue_ts[ud]:
                    queue_to_complete.append(float(ts - queue_ts[ud]))
                if ud in submit_ts and ts >= submit_ts[ud]:
                    submit_to_complete.append(float(ts - submit_ts[ud]))
                queue_ts.pop(ud, None)
                submit_ts.pop(ud, None)

    max_live = max(nonlocal_peak[0], len(live))
    end_ts = events[-1]["ts"] if events else 0
    worker_rows = []
    for tid in sorted(worker_tids):
        fs = first_seen.get(tid, 0)
        ex = exited.get(tid)
        ls = last_seen.get(tid, ex if ex is not None else end_ts)
        lifetime = max(0.0, (ex if ex is not None else ls) - fs) / 1e9
        worker_rows.append({
            "tid": tid, "first_seen_ns": fs, "last_seen_ns": ls,
            "lifetime_seconds": lifetime, "exit_observed": ex is not None,
            "alive_at_end": ex is None, "comm": worker_comm.get(tid, ""),
        })
    # A rename/first switch proves existence, not birth. Some io-wq
    # creation paths bypass sched_process_fork. Preserve monitor counts then.
    created = {t: births[t] for t in worker_tids if t in births and births[t] <= first_seen[t]}
    changes = Counter()
    for t in worker_tids:
        changes[created.get(t, first_seen[t])] += 1
        if t in exited:
            changes[exited[t]] -= 1
    population = sum(delta for ts, delta in changes.items() if ts < start)
    initial = peak = population
    for ts in sorted(changes):
        if start <= ts < end:
            population += changes[ts]
            peak = max(peak, population)
    summary: dict[str, Any] = {
        "events_total": len(events),
        "event_counts": dict(event_counts),
        "worker_creations": sum(start <= ts < end for ts in created.values()),
        "worker_exits": sum(start <= ts < end for ts in exited.values()),
        "worker_creations_total": len(created),
        "worker_exits_total": len(exited),
        "workers_without_birth_event": len(worker_tids) - len(created),
        "peak_workers_overall": max_live,
        "peak_workers": peak,
        "workers_alive_at_start": initial,
        "workers_alive_at_end": population,
        "worker_wakeups_total": wakeups_total,
        "worker_wakeups_matched": wakeups_matched,
        "runnable_delay_samples": len(runnable_delays_ns),
        "worker_sched_delay_p50_us": (percentile(runnable_delays_ns, 50) or 0.0) / 1000.0 if runnable_delays_ns else None,
        "worker_sched_delay_p99_us": (percentile(runnable_delays_ns, 99) or 0.0) / 1000.0 if runnable_delays_ns else None,
        "worker_sched_delay_p999_us": (percentile(runnable_delays_ns, 99.9) or 0.0) / 1000.0 if runnable_delays_ns else None,
        "worker_sched_delay_max_us": (max(runnable_delays_ns) / 1000.0) if runnable_delays_ns else None,
        "worker_sched_delay_mean_us": (sum(runnable_delays_ns) / len(runnable_delays_ns) / 1000.0) if runnable_delays_ns else None,
        "request_submit_events": submit_count,
        "request_queue_async_events": queue_count,
        "request_complete_events": complete_count,
        "request_submit_to_queue_samples": len(submit_to_queue),
        "request_queue_to_complete_samples": len(queue_to_complete),
        "request_submit_to_complete_samples": len(submit_to_complete),
        "request_submit_to_queue_p50_us": (percentile(submit_to_queue, 50) or 0.0) / 1000.0 if submit_to_queue else None,
        "request_queue_to_complete_p50_us": (percentile(queue_to_complete, 50) or 0.0) / 1000.0 if queue_to_complete else None,
        "request_submit_to_complete_p50_us": (percentile(submit_to_complete, 50) or 0.0) / 1000.0 if submit_to_complete else None,
        "request_submit_to_complete_p99_us": (percentile(submit_to_complete, 99) or 0.0) / 1000.0 if submit_to_complete else None,
        "correlation_note": "worker runnable delay is per-worker wakeup->sched_switch; per-request worker attribution is not exposed by the tracepoints and is not invented",
    }
    return {
        "summary": summary,
        "runnable_delays_ns": runnable_delays_ns,
        "runnable_intervals": runnable_intervals,
        "worker_rows": worker_rows,
        "completes": completes_in_window,
        "events": events,
    }


def build_timeline(analysis: dict[str, Any], path: Path) -> bool:
    intervals = analysis["runnable_intervals"]
    events = analysis["events"]
    if not intervals or not events:
        return False
    # Choose the first observed positive runnable interval as the representative
    # window and include nearby scheduler and completion events.
    chosen = None
    for tid, wake_ts, run_ts in intervals:
        if run_ts >= wake_ts:
            chosen = (tid, wake_ts, run_ts)
            break
    if chosen is None:
        return False
    tid_sel, wake_ts, run_ts = chosen
    win_start = wake_ts - 200_000
    win_end = run_ts + 1_500_000
    tid_comm: dict[int, str] = {}
    running_start: dict[int, int] = {}
    rows: list[dict[str, Any]] = []
    for e in events:
        ts = e["ts"]
        ev = e["event"]
        f = e["fields"]
        if ev == "sched_switch":
            pp, pc = f.get("prev_pid", -1), f.get("prev_comm", "")
            np_, nc = f.get("next_pid", -1), f.get("next_comm", "")
            if pp > 0 and pc:
                tid_comm[pp] = pc
            if np_ > 0 and nc:
                tid_comm[np_] = nc
            if pp in running_start:
                start = running_start.pop(pp)
                if ts >= win_start and start <= win_end and pp in tid_comm:
                    rows.append({"time_start_us": max(start, win_start) / 1000.0,
                                 "time_end_us": min(ts, win_end) / 1000.0,
                                 "task": tid_comm[pp], "state": "running", "label": ""})
            if np_ > 0:
                if np_ in running_start and win_start <= ts <= win_end:
                    pass
                running_start[np_] = ts
    for e in events:
        ts = e["ts"]
        if not (win_start <= ts <= win_end):
            continue
        if e["event"] == "io_uring_complete":
            f = e["fields"]
            rows.append({"time_start_us": ts / 1000.0, "time_end_us": ts / 1000.0,
                         "task": "io_uring", "state": "event",
                         "label": f"complete ud={f.get('user_data')} res={f.get('res')}"})
        elif e["event"] in ("io_uring_submit_req", "io_uring_queue_async_work"):
            f = e["fields"]
            rows.append({"time_start_us": ts / 1000.0, "time_end_us": ts / 1000.0,
                         "task": "io_uring", "state": "event",
                         "label": f"{e['event'].replace('io_uring_', '')} ud={f.get('user_data')}"})
    for tid, w_ts, r_ts in intervals:
        if win_start <= w_ts <= win_end:
            rows.append({"time_start_us": max(w_ts, win_start) / 1000.0,
                         "time_end_us": min(r_ts, win_end) / 1000.0,
                         "task": tid_comm.get(tid, f"iou-wrk-{tid}"), "state": "runnable",
                         "label": f"runnable delay {(r_ts - w_ts) / 1000.0:.1f} us"})
    if not rows:
        return False
    rows.sort(key=lambda r: (r["time_start_us"], r["state"]))
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["time_start_us", "time_end_us", "task", "state", "label"])
        w.writeheader()
        for r in rows:
            if r["time_end_us"] >= r["time_start_us"]:
                w.writerow(r)
    return True


def update_trial(trial_path: Path, fmt: str, summary: dict[str, Any], runnable_written: bool,
                 workers_file_written: bool, timeline_written: bool) -> None:
    trial = json.loads(trial_path.read_text())
    sample_count = int(summary.get("runnable_delay_samples") or 0)
    if sample_count > 0:
        trial["worker_sched_delay_p50_us"] = summary.get("worker_sched_delay_p50_us")
        trial["worker_sched_delay_p99_us"] = summary.get("worker_sched_delay_p99_us")
        trial["worker_sched_delay_max_us"] = summary.get("worker_sched_delay_max_us")
    if runnable_written:
        trial["worker_sched_delay_histogram_file"] = "worker_sched_delay_histogram.csv"
    if summary["worker_creations_total"] and not summary["workers_without_birth_event"]:
        trial["worker_creations"] = summary["worker_creations"]
        trial["worker_exits"] = summary["worker_exits"]
        trial["peak_workers"] = summary["peak_workers"]
        trial["worker_creations_total"] = summary["worker_creations_total"]
        trial["worker_exits_total"] = summary["worker_exits_total"]
        trial["peak_workers_overall"] = summary["peak_workers_overall"]
        trial["worker_alive_at_end"] = summary["workers_alive_at_end"]
        trial["worker_source"] = "trace_events"
        if workers_file_written:
            trial["worker_lifetimes_file"] = "workers_trace.csv"
    trial["trace_enabled"] = True
    trial["trace_mode"] = fmt
    trial["trace_summary_file"] = "trace_summary.json"
    trial["trace_events_lost"] = None
    trial["trace_events_lost_note"] = "bpftrace/perf collector does not expose a reliable lost-event counter"
    if timeline_written:
        trial["trace_timeline_file"] = "trace_timeline.csv"
    trial["trace_runnable_delay_samples"] = summary.get("runnable_delay_samples", 0)
    trial["trace_request_submit_events"] = summary.get("request_submit_events", 0)
    trial["trace_request_complete_events"] = summary.get("request_complete_events", 0)
    trial["trace_request_submit_to_complete_p50_us"] = summary.get("request_submit_to_complete_p50_us")
    trial["trace_request_submit_to_complete_p99_us"] = summary.get("request_submit_to_complete_p99_us")
    trial["trace_worker_wakeups_total"] = summary.get("worker_wakeups_total", 0)
    trial["trace_worker_wakeups_matched"] = summary.get("worker_wakeups_matched", 0)
    trial["trace_correlation_note"] = summary.get("correlation_note", "")
    trial_path.write_text(json.dumps(trial, indent=2) + "\n")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--raw", required=True)
    ap.add_argument("--trial", required=True)
    ap.add_argument("--format", choices=["bpf", "perf"], required=True)
    ap.add_argument("--output", default="trace_summary.json")
    args = ap.parse_args(argv)
    raw = Path(args.raw)
    trial_path = Path(args.trial)
    out = Path(args.output)
    if not raw.exists() or raw.stat().st_size == 0:
        print(f"error: raw trace file missing or empty: {raw}", file=sys.stderr)
        return 1
    try:
        if args.format == "bpf":
            events, notes = parse_bpf(raw)
        else:
            events, notes = load_perf(raw)
    except Exception as exc:
        print(f"error: parsing {raw}: {exc}", file=sys.stderr)
        return 1
    trial = json.loads(trial_path.read_text()) if trial_path.exists() else {}
    if args.format == "perf":
        if not trial.get("benchmark_pid"):
            print("error: system-wide perf input requires benchmark_pid", file=sys.stderr)
            return 1
        events = scope_perf(events, int(trial["benchmark_pid"]))
    start = trial.get("measurement_start_ns", 0)
    end = trial.get("measurement_end_ns", 2**64)
    analysis = analyze_events(events, start, end)
    if not analysis["summary"]["event_counts"].get("sched_switch"):
        print("error: no benchmark worker switches in measurement window", file=sys.stderr)
        return 1
    summary = analysis["summary"]
    summary["source_format"] = args.format
    summary["notes"] = notes
    summary["clock_domain"] = ("trace nsecs/perf monotonic timestamps; userspace trial timestamps use CLOCK_MONOTONIC on the same host")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(summary, indent=2) + "\n")
    runnable_written = False
    if analysis["runnable_delays_ns"]:
        log_histogram_csv(analysis["runnable_delays_ns"], out.parent / "worker_sched_delay_histogram.csv")
        runnable_written = True
    workers_file_written = False
    if analysis["worker_rows"]:
        import csv as _csv
        with open(out.parent / "workers_trace.csv", "w", newline="") as f:
            w = _csv.DictWriter(f, fieldnames=["tid", "first_seen_ns", "last_seen_ns",
                                               "lifetime_seconds", "exit_observed",
                                               "alive_at_end", "comm"])
            w.writeheader()
            for row in analysis["worker_rows"]:
                w.writerow(row)
        workers_file_written = True
    timeline_written = build_timeline(analysis, out.parent / "trace_timeline.csv")
    if trial_path.exists():
        update_trial(trial_path, args.format, summary, runnable_written, workers_file_written, timeline_written)
    print(f"parsed {len(events)} events: workers={summary['worker_creations']} "
          f"runnable_samples={summary['runnable_delay_samples']} "
          f"submits={summary['request_submit_events']} completes={summary['request_complete_events']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
