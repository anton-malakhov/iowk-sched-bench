#!/usr/bin/env python3
"""Aggregate iowq-sched-bench results and generate the Markdown report + figures."""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path
from typing import Any, Iterable

import numpy as np
import pandas as pd

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
sys.path.insert(0, str(SCRIPT_DIR))

import plot  # noqa: E402
from iowq_common import KERNELS_OF_INTEREST, kernel_minor, load_trials, write_json  # noqa: E402

REQUIRED_FIELDS = [
    "timestamp", "machine_id", "kernel_version", "benchmark_git_commit",
    "benchmark_binary_sha256", "compiler_version", "liburing_version",
    "suite", "run_id", "seed", "workload", "io_mode", "queue_depth",
    "block_size", "file_count", "fsync_frequency", "producer_cpu", "io_cpu",
    "competitor_cpu", "competitor_mode", "competitor_policy", "competitor_nice",
    "requested_affinity", "effective_affinity", "bounded_worker_limit",
    "unbounded_worker_limit", "warmup_seconds", "measurement_seconds",
    "repetition", "completed_operations", "failed_operations", "iops",
    "bandwidth_mib_s", "latency_mean_us", "latency_p50_us", "latency_p95_us",
    "latency_p99_us", "latency_p999_us", "latency_max_us",
    "competitor_compute_rate", "worker_creations", "worker_exits",
    "peak_workers", "worker_sched_delay_p50_us", "worker_sched_delay_p99_us",
    "worker_sched_delay_max_us", "cpu_time_seconds", "context_switches",
    "cpu_migrations", "trace_enabled", "trace_events_lost", "valid",
    "invalid_reason",
]

T_CRITICAL = {
    1: 12.706, 2: 4.303, 3: 3.182, 4: 2.776, 5: 2.571, 6: 2.447,
    7: 2.365, 8: 2.306, 9: 2.262, 10: 2.228, 11: 2.201, 12: 2.179,
    13: 2.160, 14: 2.145, 15: 2.131, 16: 2.120, 17: 2.110, 18: 2.101,
    19: 2.093, 20: 2.086, 21: 2.080, 22: 2.074, 23: 2.069, 24: 2.064,
    25: 2.060, 26: 2.056, 27: 2.052, 28: 2.048, 29: 2.045, 30: 2.042,
}


def t_crit(df: int) -> float:
    if df <= 0:
        return float("nan")
    return T_CRITICAL.get(df, 1.96)


def mean_ci95(values: Iterable[float]) -> tuple[float | None, float | None]:
    vals = [float(v) for v in values if v is not None and not pd.isna(v)]
    n = len(vals)
    if n < 2:
        return None, None
    mean = float(np.mean(vals))
    sd = float(np.std(vals, ddof=1))
    half = t_crit(n - 1) * sd / math.sqrt(n)
    return mean - half, mean + half


def cv(values: Iterable[float]) -> float | None:
    vals = [float(v) for v in values if v is not None and not pd.isna(v)]
    if len(vals) < 2:
        return None
    mean = float(np.mean(vals))
    if mean == 0:
        return None
    return float(np.std(vals, ddof=1) / abs(mean))


def load_dataframe(input_dir: Path) -> tuple[pd.DataFrame, list[dict[str, Any]], list[str]]:
    raw = load_trials(input_dir)
    normalized: list[dict[str, Any]] = []
    schema_notes: list[str] = []
    for t in raw:
        row = dict(t)
        row.setdefault("submission_mode", "batch")
        row.setdefault("campaign_id", "legacy")
        row.setdefault("trace_mode", "unknown" if t.get("trace_enabled") else "off")
        mr = t.get("multi_ring")
        if isinstance(mr, dict):
            row["multi_ring_mode"] = mr.get("mode")
            row["multi_ring_workers"] = mr.get("workers_requested")
            row["useful_compute_rate"] = mr.get("useful_compute_rate")
            row["multi_ring_io_core_cpu"] = mr.get("io_core_cpu")
        else:
            row["multi_ring_mode"] = None
            row["multi_ring_workers"] = None
            row["useful_compute_rate"] = t.get("competitor_compute_rate")
        if row.get("workload") == "multi-ring":
            row["workers"] = row.get("multi_ring_workers")
        else:
            row["workers"] = None
        row["trace_provenance"] = (
            "traced" if t.get("trace_enabled") or row["trace_mode"] in ("perf", "bpf")
            else "untraced"
        )
        row["useful_computation_retention"] = np.nan
        row["throughput_retention"] = np.nan
        row["throughput_loss_pct"] = np.nan
        row["p99_amplification"] = np.nan
        row["worker_creations_per_million_ops"] = np.nan
        row["worker_exits_per_million_ops"] = np.nan
        row["cpu_efficiency_ops_per_cpu_s"] = np.nan
        row["baseline_iops"] = np.nan
        row["baseline_p99_us"] = np.nan
        row["baseline_compute_rate"] = np.nan
        row["paired_iops_diff"] = np.nan
        row["paired_p99_ratio"] = np.nan
        row["paired"] = False
        missing = [f for f in REQUIRED_FIELDS if f not in t]
        if missing:
            schema_notes.append(f"{t.get('run_id', '?')}: missing {', '.join(missing)}")
        normalized.append(row)
    df = pd.DataFrame(normalized)
    if df.empty:
        return df, raw, schema_notes
    for col in ("iops", "latency_p99_us", "useful_compute_rate", "cpu_time_seconds",
                "completed_operations", "worker_creations", "worker_exits",
                "competitor_duty_cycle", "queue_depth", "bounded_worker_limit",
                "worker_sched_delay_p99_us", "competitor_compute_rate"):
        if col in df.columns:
            df[col] = pd.to_numeric(df[col], errors="coerce")
    df["valid_bool"] = df["valid"].astype(bool)
    return df, raw, schema_notes


def compute_derived(df: pd.DataFrame) -> pd.DataFrame:
    if df.empty:
        return df
    valid = df[df["valid_bool"]].copy()
    # Standard per-trial derived metrics.
    df["worker_creations_per_million_ops"] = np.where(
        (pd.to_numeric(df["completed_operations"], errors="coerce") > 0),
        1e6 * pd.to_numeric(df["worker_creations"], errors="coerce") /
        pd.to_numeric(df["completed_operations"], errors="coerce"), np.nan)
    df["worker_exits_per_million_ops"] = np.where(
        (pd.to_numeric(df["completed_operations"], errors="coerce") > 0),
        1e6 * pd.to_numeric(df["worker_exits"], errors="coerce") /
        pd.to_numeric(df["completed_operations"], errors="coerce"), np.nan)
    df["cpu_efficiency_ops_per_cpu_s"] = np.where(
        (df["cpu_time_seconds"].fillna(0) > 0),
        pd.to_numeric(df["completed_operations"], errors="coerce") /
        df["cpu_time_seconds"], np.nan)

    shared_dims = ["machine_id", "kernel_version", "suite", "workload", "io_mode",
                   "trace_provenance", "trace_mode", "campaign_id", "benchmark_binary_sha256",
                   "measurement_seconds", "warmup_seconds", "producer_cpu", "io_cpu",
                   "submission_mode", "read_mode", "queue_depth", "block_size", "file_count",
                   "fsync_frequency", "seed", "multi_ring_workers"]
    shared_dims = [dim for dim in shared_dims if dim in valid.columns]

    # Build baseline group lookup per (suite, kernel, baseline config id, dims).
    def find_baselines(row: pd.Series, use_repetition: bool) -> pd.DataFrame:
        baseline_id = row.get("baseline_id")
        if not isinstance(baseline_id, str) or not baseline_id:
            return valid.iloc[0:0]
        mask = pd.Series(True, index=valid.index)
        for dim in shared_dims:
            a = row.get(dim)
            b = valid[dim]
            mask &= b.isna() if pd.isna(a) else b.eq(a)
        mask &= (valid["config_id"] == baseline_id)
        mask &= (valid["suite"] == row.get("suite"))
        mask &= (valid["kernel_version"] == row.get("kernel_version"))
        mask &= (valid["machine_id"] == row.get("machine_id"))
        if use_repetition:
            mask &= (valid["repetition"] == row.get("repetition"))
        return valid[mask]

    for idx, row in df.iterrows():
        if not bool(row.get("valid_bool")):
            continue
        baseline_id = row.get("baseline_id")
        if not isinstance(baseline_id, str) or not baseline_id:
            continue
        base_all = find_baselines(row, use_repetition=False)
        base_rep = find_baselines(row, use_repetition=True)
        is_self_baseline = str(row.get("config_id")) == baseline_id
        if len(base_rep) > 1:
            df.at[idx, "baseline_error"] = "ambiguous baseline for repetition"
            continue
        if is_self_baseline:
            biops = row.get("iops")
            bp99 = row.get("latency_p99_us")
            bcomp = row.get("useful_compute_rate")
        elif not base_rep.empty:
            # Prefer the matching-repetition baseline for paired metrics.
            br0 = base_rep.iloc[0]
            biops = br0.get("iops")
            bp99 = br0.get("latency_p99_us")
            bcomp = br0.get("useful_compute_rate")
        else:
            biops = pd.to_numeric(base_all["iops"], errors="coerce").median() if not base_all.empty else np.nan
            bp99 = pd.to_numeric(base_all["latency_p99_us"], errors="coerce").median() if not base_all.empty else np.nan
            bcomp = pd.to_numeric(base_all["useful_compute_rate"], errors="coerce").median() if not base_all.empty else np.nan
        df.at[idx, "baseline_iops"] = biops
        df.at[idx, "baseline_p99_us"] = bp99
        df.at[idx, "baseline_compute_rate"] = bcomp
        iops = row.get("iops")
        p99 = row.get("latency_p99_us")
        comp = row.get("useful_compute_rate")
        if pd.notna(iops) and pd.notna(biops) and biops > 0:
            # For a dedicated trial that is itself the baseline, retention is
            # exactly 100%; this makes the reference explicit in plots.
            ret = 1.0 if is_self_baseline else float(iops) / float(biops)
            df.at[idx, "throughput_retention"] = ret
            df.at[idx, "throughput_loss_pct"] = 100.0 * (1.0 - ret)
        if pd.notna(p99) and pd.notna(bp99) and bp99 > 0:
            df.at[idx, "p99_amplification"] = 1.0 if is_self_baseline else float(p99) / float(bp99)
        if pd.notna(comp) and pd.notna(bcomp) and bcomp > 0:
            df.at[idx, "useful_computation_retention"] = (
                1.0 if is_self_baseline else float(comp) / float(bcomp))
        elif pd.notna(comp) and comp == 0 and pd.notna(bcomp) and bcomp > 0:
            df.at[idx, "useful_computation_retention"] = 0.0
        if not base_rep.empty:
            br = base_rep.iloc[0]
            b_iops_rep = br.get("iops")
            b_p99_rep = br.get("latency_p99_us")
            if pd.notna(iops) and pd.notna(b_iops_rep):
                df.at[idx, "paired_iops_diff"] = float(iops) - float(b_iops_rep)
                df.at[idx, "paired"] = True
            if pd.notna(p99) and pd.notna(b_p99_rep) and float(b_p99_rep) > 0:
                df.at[idx, "paired_p99_ratio"] = float(p99) / float(b_p99_rep)
    return df


GROUP_KEYS = [
    "machine_id", "kernel_version", "suite", "config_id", "config_label",
    "baseline_id", "workload", "io_mode", "placement", "competitor_mode",
    "competitor_policy", "competitor_nice", "read_mode", "queue_depth",
    "block_size", "file_count", "fsync_frequency", "bounded_worker_limit",
    "workers", "multi_ring_mode", "competitor_duty_cycle", "burst_us",
    "trace_provenance", "trace_mode", "campaign_id", "benchmark_binary_sha256",
    "measurement_seconds", "warmup_seconds", "submission_mode", "producer_cpu", "io_cpu",
]


def _agg_stats(df: pd.DataFrame, col: str) -> dict[str, Any]:
    vals = pd.to_numeric(df[col], errors="coerce").dropna() if col in df.columns else pd.Series(dtype=float)
    out: dict[str, Any] = {}
    if vals.empty:
        return {"median": np.nan, "min": np.nan, "max": np.nan, "cv": np.nan,
                "ci95_low": np.nan, "ci95_high": np.nan}
    lo, hi = mean_ci95(vals.tolist())
    out["median"] = float(vals.median())
    out["min"] = float(vals.min())
    out["max"] = float(vals.max())
    out["cv"] = cv(vals.tolist())
    out["ci95_low"] = lo if lo is not None else np.nan
    out["ci95_high"] = hi if hi is not None else np.nan
    return out


def aggregate(df: pd.DataFrame) -> pd.DataFrame:
    if df.empty:
        return pd.DataFrame()
    valid = df[df["valid_bool"]].copy()
    if valid.empty:
        return pd.DataFrame()
    group_keys = [k for k in GROUP_KEYS if k in valid.columns]
    rows: list[dict[str, Any]] = []
    for keys, sub in valid.groupby(group_keys, dropna=False, sort=True):
        if not isinstance(keys, tuple):
            keys = (keys,)
        row = dict(zip(group_keys, keys))
        row["n"] = int(len(sub))
        row["n_traced"] = int((sub["trace_provenance"] == "traced").sum())
        row["trace_modes"] = ";".join(sorted({str(x) for x in sub.get("trace_mode", []) if x}))
        row["git_commits"] = ";".join(sorted({str(x) for x in sub.get("benchmark_git_commit", []) if x}))
        for base, col in [
            ("iops", "iops"),
            ("latency_p99_us", "latency_p99_us"),
            ("useful_compute_rate", "useful_compute_rate"),
            ("competitor_compute_rate", "competitor_compute_rate"),
            ("throughput_retention", "throughput_retention"),
            ("p99_amplification", "p99_amplification"),
            ("useful_computation_retention", "useful_computation_retention"),
            ("worker_creations_per_million_ops", "worker_creations_per_million_ops"),
            ("worker_exits_per_million_ops", "worker_exits_per_million_ops"),
            ("cpu_efficiency_ops_per_cpu_s", "cpu_efficiency_ops_per_cpu_s"),
            ("worker_creations", "worker_creations"),
            ("worker_exits", "worker_exits"),
            ("peak_workers", "peak_workers"),
            ("worker_sched_delay_p99_us", "worker_sched_delay_p99_us"),
        ]:
            st = _agg_stats(sub, col)
            for k, v in st.items():
                row[f"{base}_{k}"] = v
        loss = pd.to_numeric(sub.get("throughput_loss_pct"), errors="coerce").dropna()
        row["throughput_loss_pct_median"] = float(loss.median()) if not loss.empty else np.nan
        paired = sub[sub["paired"] == True]  # noqa: E712
        row["paired_n"] = int(len(paired))
        if not paired.empty:
            diffs = pd.to_numeric(paired["paired_iops_diff"], errors="coerce").dropna()
            ratios = pd.to_numeric(paired["paired_p99_ratio"], errors="coerce").dropna()
            lo, hi = mean_ci95(diffs.tolist())
            row["paired_iops_diff_median"] = float(diffs.median()) if not diffs.empty else np.nan
            row["paired_iops_diff_ci95_low"] = lo if lo is not None else np.nan
            row["paired_iops_diff_ci95_high"] = hi if hi is not None else np.nan
            row["paired_p99_ratio_median"] = float(ratios.median()) if not ratios.empty else np.nan
        else:
            row["paired_iops_diff_median"] = np.nan
            row["paired_iops_diff_ci95_low"] = np.nan
            row["paired_iops_diff_ci95_high"] = np.nan
            row["paired_p99_ratio_median"] = np.nan
        rows.append(row)
    return pd.DataFrame(rows)


def fmt(v: Any, spec: str = ".1f", dash: str = "n/a") -> str:
    if v is None:
        return dash
    try:
        if pd.isna(v):
            return dash
    except Exception:
        pass
    try:
        return format(float(v), spec)
    except Exception:
        return str(v)


def fmt_range(median: Any, lo: Any, hi: Any, spec: str = ".1f") -> str:
    if median is None or pd.isna(median):
        return "n/a"
    if lo is None or hi is None or pd.isna(lo) or pd.isna(hi):
        return fmt(median, spec)
    return f"{fmt(median, spec)} ({fmt(lo, spec)}–{fmt(hi, spec)})"


def md_table(headers: list[str], rows: list[list[str]]) -> str:
    out = ["| " + " | ".join(headers) + " |",
           "| " + " | ".join("---" for _ in headers) + " |"]
    for r in rows:
        out.append("| " + " | ".join(str(x).replace("|", "\\|") for x in r) + " |")
    return "\n".join(out)


def summary_rows(df: pd.DataFrame) -> list[list[str]]:
    if df.empty or "valid_bool" not in df.columns:
        return []
    valid = df[df["valid_bool"] & (df["workload"] == "cached-read")].copy()
    if valid.empty:
        valid = df[df["valid_bool"]].copy()
    if valid.empty:
        return []
    rows: list[list[str]] = []
    group_cols = GROUP_KEYS
    for keys, sub in valid.groupby([c for c in group_cols if c in valid.columns], dropna=False, sort=True):
        if not isinstance(keys, tuple):
            keys = (keys,)
        kdict = dict(zip([c for c in group_cols if c in valid.columns], keys))
        iops = pd.to_numeric(sub["iops"], errors="coerce").dropna()
        p99 = pd.to_numeric(sub["latency_p99_us"], errors="coerce").dropna()
        sched = pd.to_numeric(sub["worker_sched_delay_p99_us"], errors="coerce").dropna()
        n = len(sub)
        iops_str = fmt_range(iops.median() if not iops.empty else np.nan,
                             iops.min() if not iops.empty else np.nan,
                             iops.max() if not iops.empty else np.nan, ".1f")
        p99_str = fmt(p99.median() if not p99.empty else np.nan, ".2f")
        sched_str = fmt(sched.median(), ".2f") if not sched.empty else "n/a (untraced)"
        mode = str(kdict.get("competitor_mode"))
        if str(kdict.get("competitor_policy")) not in ("None", "nan"):
            mode += f" / {kdict.get('competitor_policy')}"
        nice_val = kdict.get("competitor_nice")
        if nice_val is not None and str(nice_val) not in ("None", "nan"):
            try:
                nice_val = int(float(nice_val))
            except Exception:
                pass
            mode += f" nice +{nice_val}" if isinstance(nice_val, int) and nice_val > 0 else f" nice {nice_val}"
        prov = "traced" if kdict.get("trace_provenance") == "traced" else "untraced"
        if prov == "traced" and sched.empty:
            sched_str = "n/a (no pairs)"
        prov += f" / {kdict.get('trace_mode')} / {kdict.get('submission_mode')} / {str(kdict.get('campaign_id'))[:10]}"
        rows.append([
            str(kdict.get("kernel_version")), str(kdict.get("suite")), str(kdict.get("config_id")),
            mode, str(kdict.get("placement")), str(n), iops_str, p99_str, sched_str, prov,
        ])
    return rows


def observations(df: pd.DataFrame) -> list[str]:
    obs: list[str] = []
    if df.empty or "valid_bool" not in df.columns:
        return ["No valid trials were available; no empirical observations can be made."]
    valid = df[df["valid_bool"]]
    if valid.empty:
        return ["No valid trials were available; no empirical observations can be made."]
    have_delay = valid["worker_sched_delay_p99_us"].notna().any()
    valid = valid[valid.trace_provenance == "untraced"]
    dimensions = ["kernel_version", "machine_id", "campaign_id", "benchmark_binary_sha256",
                  "measurement_seconds", "warmup_seconds", "submission_mode", "queue_depth",
                  "block_size", "io_mode", "read_mode", "producer_cpu", "io_cpu", "seed"]
    for key, kdf in valid.groupby([c for c in dimensions if c in valid], dropna=False):
        kernel = f"{key[0]} ({kdf.iloc[0].campaign_id}, {kdf.iloc[0].submission_mode})"
        cdf = kdf[kdf["suite"] == "contention"]
        if cdf.empty:
            continue
        def med(cid: str, col: str) -> float | None:
            s = pd.to_numeric(cdf[cdf["config_id"] == cid][col], errors="coerce").dropna()
            return float(s.median()) if not s.empty else None
        b_iops = med("B", "iops")
        b_p99 = med("B", "latency_p99_us")
        b_comp = med("B", "useful_compute_rate")
        for cid, name in [("C", "shared compute OTHER nice 0"), ("D", "shared spin"),
                          ("F", "shared yield"), ("G", "shared park"),
                          ("K", "shared compute nice +19"), ("N", "shared adaptive")]:
            iops = med(cid, "iops")
            p99 = med(cid, "latency_p99_us")
            comp = med(cid, "useful_compute_rate")
            if iops is None or b_iops is None or b_iops <= 0:
                continue
            change = 100.0 * (iops / b_iops - 1.0)
            p99_amp = (p99 / b_p99) if p99 is not None and b_p99 and b_p99 > 0 else None
            comp_ret = (100.0 * comp / b_comp) if comp is not None and b_comp and b_comp > 0 else None
            text = (f"Kernel {kernel}, {cid} ({name}): IOPS {iops:.1f} vs dedicated baseline B "
                    f"{b_iops:.1f} ({change:+.1f}% vs B)")
            if p99_amp is not None:
                text += f"; P99 amplification {p99_amp:.2f}×"
            if comp_ret is not None:
                text += f"; useful computation retention {comp_ret:.1f}% of B"
            obs.append(text + ".")
        a_iops = med("A", "iops")
        if a_iops is not None and b_iops is not None and b_iops > 0:
            obs.append(f"Kernel {kernel}: independent-core no-competitor reference A IOPS {a_iops:.1f} "
                       f"vs dedicated-control B {b_iops:.1f} ({100.0 * a_iops / b_iops:.1f}% of B).")
        shared_c = med("C", "iops")
        for cid, label in [("F", "yield"), ("G", "park"), ("K", "nice +19")]:
            v = med(cid, "iops")
            if v is not None and shared_c and shared_c > 0:
                obs.append(f"Kernel {kernel}: {label} ({cid}) IOPS is {v / shared_c:.1f}× "
                           f"shared compute C IOPS.")
    # Worker turnover comparisons across kernels.
    churn = valid[valid["suite"].isin(["worker-churn", "worker-limits"])]
    if not churn.empty:
        kernels = sorted(churn["kernel_version"].dropna().unique())
        if len(kernels) >= 2:
            for kernel in kernels:
                sub = pd.to_numeric(churn[churn["kernel_version"] == kernel]
                                    ["worker_creations_per_million_ops"], errors="coerce").dropna()
                if not sub.empty:
                    obs.append(f"Kernel {kernel}: median worker creations per million operations "
                               f"in churn suites = {sub.median():.2f} (n={len(sub)}).")
        else:
            obs.append("Worker turnover was measured on only one kernel (" + str(kernels[0]) +
                       "); a cross-kernel turnover comparison is not available yet.")
    if not have_delay:
        obs.append("No trace-derived worker scheduling-delay samples are present; worker scheduling "
                   "delay cannot be separated from other latency components in this report.")
    return obs


def build_report(df: pd.DataFrame, agg: pd.DataFrame, input_dir: Path, output_dir: Path,
                 figures: list[dict[str, Any]], skipped: list[str], schema_notes: list[str]) -> str:
    valid = df[df["valid_bool"]] if not df.empty else df
    invalid = df[~df["valid_bool"]] if not df.empty else df
    kernels_present = sorted({str(x) for x in valid["kernel_version"].dropna().unique()}) if not valid.empty else []
    minors_present = {kernel_minor(k) for k in kernels_present}
    missing_targets = [k for k in KERNELS_OF_INTEREST if k not in minors_present]
    suites_present = sorted({str(x) for x in df["suite"].dropna().unique()}) if not df.empty else []
    lines: list[str] = []
    lines.append("# iowq-sched-bench report")
    lines.append("")
    lines.append(f"Generated: {pd.Timestamp.utcnow().strftime('%Y-%m-%dT%H:%M:%SZ')}  ")
    lines.append(f"Input root: `{input_dir}`  ")
    lines.append(f"Raw trials loaded: {len(df)}; valid: {len(valid) if not df.empty else 0}; invalid: {len(invalid) if not df.empty else 0}  ")
    lines.append(f"Kernels present: {', '.join(kernels_present) if kernels_present else 'none'}  ")
    lines.append(f"Target kernel families missing or unmeasured: {', '.join(missing_targets) if missing_targets else 'none'}  ")
    lines.append(f"Suites present: {', '.join(suites_present) if suites_present else 'none'}")
    if not df.empty and "measurement_seconds" in df.columns:
        dur = pd.to_numeric(df["measurement_seconds"], errors="coerce").dropna()
        reps = pd.to_numeric(df["repetition"], errors="coerce").dropna()
        if not dur.empty:
            lines.append(f"Measurement duration across loaded trials: {dur.min():g}–{dur.max():g} s "
                         f"(median {dur.median():g} s); max repetition index: "
                         f"{int(reps.max()) if not reps.empty else 'n/a'}. "
                         "Check per-suite tables for the number of independent repetitions; "
                         "short validation runs are not a substitute for the configured 30 s × 5 protocol.")
    lines.append("")
    if len(kernels_present) < 3 or missing_targets:
        lines.append("> **Partial report.** Not all target kernels (6.8, 6.17, 7.0) are present. "
                     "Missing kernels and unavailable suites are labelled explicitly; no simulated "
                     "measurements are substituted.")
        lines.append("")
    lines.append("## Summary: IOPS and worker scheduling delay by kernel and competitor mode")
    lines.append("")
    rows = summary_rows(df)
    if rows:
        lines.append(md_table(
            ["Kernel", "Suite", "Config", "Competitor", "Placement", "n",
             "IOPS median (min–max)", "P99 latency µs (median)",
             "Worker sched-delay P99 µs", "Provenance"], rows))
    else:
        lines.append("No valid cached-read trials are available for the summary table.")
    lines.append("")
    lines.append("Notes: IOPS and latency are closed-loop request measurements excluding warm-up. "
                 "Worker scheduling delay is populated only from correlated trace events; `n/a (untraced)` "
                 "means no trace data were available and is not an estimate. Traced and untraced trials "
                 "are kept separate because tracing adds overhead.")
    lines.append("")

    lines.append("## Observations (measured)")
    lines.append("")
    for o in observations(df):
        lines.append(f"- {o}")
    lines.append("")

    lines.append("## Competing explanations and next controlled tests")
    lines.append("")
    lines.append(md_table(
        ["Observation", "Interpretation to investigate"],
        [
            ["Throughput falls as worker runnable delay rises", "CPU scheduling contention"],
            ["Throughput falls while runnable delay stays low", "Submission, execution or completion overhead"],
            ["Yielding helps little", "Yield-based stealing may leave CPU contention unresolved"],
            ["Parking restores performance", "Event-driven suspension merits a runtime prototype"],
            ["Lower priority preserves I/O and useful computation", "An opportunistic eighth worker may be viable"],
            ["Worker turnover falls on 6.17 relative to 6.8", "Consistent with upstream worker-management improvements"],
            ["Turnover falls while IOPS stay flat", "Worker turnover may be secondary"],
            ["Lower worker limits improve performance", "Excessive pool expansion may contribute"],
            ["Higher depth restores throughput but increases P99", "More outstanding requests may hide scheduling delays"],
            ["Only the multi-ring suite reproduces the problem", "Investigate scaling and cross-worker effects"],
        ]))
    lines.append("")
    lines.append("These are hypotheses, not causal conclusions. Attributing an effect to one upstream commit "
                 "requires matched kernel builds with and without that change.")
    lines.append("")

    lines.append("## Figures")
    lines.append("")
    if figures:
        for f in figures:
            lines.append(f"### {f['id']}: {f['title']}")
            lines.append("")
            lines.append(f"![{f['title']}](figures/{f['png']})")
            lines.append("")
            lines.append(f"Files: [`{f['png']}`](figures/{f['png']}), [`{f['svg']}`](figures/{f['svg']})")
            lines.append("")
    else:
        lines.append("No figures could be generated from the available data.")
        lines.append("")
    if skipped:
        lines.append("### Omitted plots / missing data")
        lines.append("")
        for s in skipped:
            lines.append(f"- {s}")
        lines.append("")

    # Suite-specific tables.
    if not agg.empty:
        lines.append("## Aggregated measurements by suite")
        lines.append("")
        for suite in sorted(agg["suite"].dropna().unique()):
            sub = agg[agg["suite"] == suite].copy()
            lines.append(f"### Suite: {suite}")
            lines.append("")
            headers = ["Kernel", "Config", "n", "IOPS median (min–max)", "P99 µs median",
                       "Retention %", "Compute/s median", "Creates/1M ops", "Prov."]
            trows = []
            for _, r in sub.iterrows():
                trows.append([
                    str(r.get("kernel_version")), str(r.get("config_id")), str(int(r.get("n", 0))),
                    fmt_range(r.get("iops_median"), r.get("iops_min"), r.get("iops_max"), ".1f"),
                    fmt(r.get("latency_p99_us_median"), ".2f"),
                    fmt(100.0 * r.get("throughput_retention_median"), ".1f")
                    if pd.notna(r.get("throughput_retention_median")) else "n/a",
                    fmt(r.get("useful_compute_rate_median"), ".0f"),
                    fmt(r.get("worker_creations_per_million_ops_median"), ".2f"),
                    str(r.get("trace_provenance")),
                ])
            lines.append(md_table(headers, trows))
            lines.append("")
    if not invalid.empty:
        lines.append("## Invalid trials")
        lines.append("")
        irows = []
        for _, r in invalid.iterrows():
            irows.append([str(r.get("kernel_version")), str(r.get("suite")), str(r.get("config_id")),
                          str(r.get("invalid_reason"))])
        lines.append(md_table(["Kernel", "Suite", "Config", "Reason"], irows))
        lines.append("")

    lines.append("## Method, metrics and limitations")
    lines.append("")
    lines.append("- **Metrics.** Throughput retention is shared IOPS divided by the matched dedicated "
                 "baseline (configuration B in the contention matrix, or the suite's declared baseline). "
                 "Throughput loss = 100 × (1 − retention). P99 amplification = shared P99 / baseline P99. "
                 "Useful computation retention = shared useful work units/s / independent baseline. "
                 "Worker creations/exits per million operations use measured completed operations. "
                 "CPU efficiency = completed operations / process-wide measured CPU seconds. "
                 "Percentiles are not summed across threads; multi-ring latency histograms are merged.")
    lines.append("- **Statistics.** Tables show medians and min–max across independent process-per-trial "
                 "repetitions. The CSV adds coefficient of variation and a 95% confidence interval for the "
                 "mean when at least two independent repetitions exist. Paired differences use the "
                 "matching baseline repetition where present. Correlated operations inside one trial are "
                 "not treated as independent repetitions.")
    lines.append("- **Worker lifecycle.** Counts and lifetimes come from `/proc/self/task` snapshots "
                 "(`workers.csv`) and may miss workers shorter than the poll interval; they are labelled "
                 "estimates. Kernel tracing is required for exact counts and scheduling-delay distributions.")
    lines.append("- **Workload.** The cached-read workload is closed-loop and excludes warm-up. At depth 1 "
                 "it has no request queueing beyond the measured operation, so coordinated omission is "
                 "bounded by producer-side delay; higher depths introduce queueing that belongs in the "
                 "reported latency. Write/fsync cases distinguish durable batch ordering, linked "
                 "write+fsync pairs and intentionally unordered pool stress.")
    lines.append("- **Scope.** These results do not isolate the CFS→EEVDF transition (no pre-EEVDF baseline "
                 "kernel is included). Only the listed kernel(s), host, filesystem and storage were measured.")
    if schema_notes:
        lines.append("- **Schema notes.** " + "; ".join(schema_notes[:10]))
    lines.append("")
    lines.append("## Provenance")
    lines.append("")
    if not df.empty:
        commits = sorted({str(x) for x in df.get("benchmark_git_commit", []) if x})
        binaries = sorted({str(x) for x in df.get("benchmark_binary_sha256", []) if x})
        lines.append(f"- Benchmark git commit(s): {', '.join(commits) if commits else 'n/a'}")
        lines.append(f"- Benchmark binary SHA-256: {', '.join(b[:16] + '…' for b in binaries) if binaries else 'n/a'}")
        lines.append(f"- Compiler: {', '.join(sorted({str(x) for x in df.get('compiler_version', []) if x}))}")
        lines.append(f"- liburing: {', '.join(sorted({str(x) for x in df.get('liburing_version', []) if x}))}")
    lines.append(f"- Raw trial records: `{input_dir}`; aggregate CSV: `aggregated.csv`; per-trial CSV: `trials.csv`.")
    lines.append("")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--input", default=str(ROOT / "results"))
    ap.add_argument("--output", default=str(ROOT / "report"))
    args = ap.parse_args(argv)
    input_dir = Path(args.input)
    output_dir = Path(args.output)
    output_dir.mkdir(parents=True, exist_ok=True)
    fig_dir = output_dir / "figures"
    fig_dir.mkdir(parents=True, exist_ok=True)

    df, raw, schema_notes = load_dataframe(input_dir)
    if df.empty:
        print(f"warning: no trial.json files found under {input_dir}", file=sys.stderr)
        report = build_report(df, pd.DataFrame(), input_dir, output_dir, [], ["No input trials."], schema_notes)
        (output_dir / "report.md").write_text(report + "\n")
        return 1
    df = compute_derived(df)
    agg = aggregate(df)
    df.to_csv(output_dir / "trials.csv", index=False)
    agg.to_csv(output_dir / "aggregated.csv", index=False)
    write_json(output_dir / "aggregated.json", agg.where(pd.notna(agg), None).to_dict(orient="records"))

    figures, skipped = plot.generate_all_plots(df, agg, fig_dir)
    # Relativize figure directory in report.
    for f in figures:
        f["png"] = Path(f["png"]).name
        f["svg"] = Path(f["svg"]).name
    report = build_report(df, agg, input_dir, output_dir, figures, skipped, schema_notes)
    (output_dir / "report.md").write_text(report + "\n")
    write_json(output_dir / "report_summary.json", {
        "trials": int(len(df)),
        "valid_trials": int(df["valid_bool"].sum()),
        "kernels": sorted({str(x) for x in df["kernel_version"].dropna().unique()}),
        "suites": sorted({str(x) for x in df["suite"].dropna().unique()}),
        "figures": figures,
        "skipped_plots": skipped,
    })
    print(f"loaded {len(df)} trials ({int(df['valid_bool'].sum())} valid); "
          f"wrote {output_dir / 'report.md'} with {len(figures)} figures, {len(skipped)} omitted")
    return 0


if __name__ == "__main__":
    sys.exit(main())
