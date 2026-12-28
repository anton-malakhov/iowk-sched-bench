#!/usr/bin/env python3
"""Plotting helpers for iowq-sched-bench analysis reports."""

from __future__ import annotations

import math
from pathlib import Path
from typing import Any

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import pandas as pd  # noqa: E402

# Consistent red palette; kernels get distinct shades/hatches.
REDS = ["#7f0000", "#b71c1c", "#e53935", "#ff6f60", "#ff9e80", "#c62828"]
PALETTE = ["#b71c1c", "#e53935", "#8e0000", "#ff6f60", "#6d0000", "#ff8a80"]
HATCHES = ["", "//", "..", "xx", "\\\\", "++"]
BG = "#fffaf8"
GRID = "#e6cfca"


def _style(ax: plt.Axes) -> None:
    ax.set_facecolor(BG)
    ax.grid(True, color=GRID, linewidth=0.7, alpha=0.8)
    ax.set_axisbelow(True)
    for spine in ("top", "right"):
        ax.spines[spine].set_visible(False)


def _save(fig: plt.Figure, out_dir: Path, stem: str) -> dict[str, str]:
    fig.tight_layout()
    png = out_dir / f"{stem}.png"
    svg = out_dir / f"{stem}.svg"
    fig.savefig(png, dpi=160, facecolor="white")
    fig.savefig(svg, facecolor="white")
    plt.close(fig)
    return {"png": png.name, "svg": svg.name}


def _kernel_order(values: list[str]) -> list[str]:
    uniq = sorted({str(v) for v in values if v is not None})
    return sorted(uniq, key=lambda x: [int(p) if p.isdigit() else 0 for p in x.replace("-", ".").split(".")])


def _bar_labels(agg: pd.DataFrame) -> list[str]:
    labels = []
    for _, row in agg.iterrows():
        cid = str(row.get("config_id", ""))
        cm = str(row.get("competitor_mode", ""))
        if cm and cm != "none" and cm not in cid:
            labels.append(f"{cid}\n{cm}")
        else:
            labels.append(cid)
    return labels


def plot_iops_by_mode(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[agg["suite"] == "contention"].copy()
    if df.empty:
        df = agg[agg["workload"] == "cached-read"].copy()
    if df.empty or df["iops_median"].notna().sum() == 0:
        return None, "No cached-read IOPS data for figure 1."
    kernels = _kernel_order(df["kernel_version"].tolist())
    configs = list(dict.fromkeys(df["config_id"].astype(str)))
    x = np.arange(len(configs))
    width = 0.8 / max(1, len(kernels))
    fig, ax = plt.subplots(figsize=(max(8, 0.75 * len(configs) + 2), 4.8))
    _style(ax)
    for ki, kernel in enumerate(kernels):
        vals, lowers, uppers = [], [], []
        for cid in configs:
            row = df[(df["kernel_version"].astype(str) == kernel) & (df["config_id"].astype(str) == cid)]
            if row.empty:
                vals.append(np.nan); lowers.append(0); uppers.append(0)
            else:
                r = row.iloc[0]
                vals.append(r["iops_median"])
                lowers.append(max(0.0, r["iops_median"] - r["iops_min"]) if pd.notna(r["iops_median"]) and pd.notna(r["iops_min"]) else 0)
                uppers.append(max(0.0, r["iops_max"] - r["iops_median"]) if pd.notna(r["iops_median"]) and pd.notna(r["iops_max"]) else 0)
        ax.bar(x + (ki - (len(kernels) - 1) / 2) * width, vals, width,
               yerr=[lowers, uppers], capsize=3, label=f"kernel {kernel}",
               color=PALETTE[ki % len(PALETTE)], hatch=HATCHES[ki % len(HATCHES)],
               edgecolor="#4a0000", linewidth=0.6)
    ax.set_xticks(x)
    ax.set_xticklabels(configs)
    ax.set_ylabel("Throughput (IOPS, median; whiskers = min..max)")
    ax.set_xlabel("Configuration ID (competitor mode in configs/contention.yaml)")
    ax.set_title("Cached-read IOPS by competitor configuration and kernel")
    ax.legend(title="Kernel series")
    info = _save(fig, out_dir, "fig1_iops_by_competitor_mode")
    return info, ""


def plot_throughput_retention(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[agg["throughput_retention_median"].notna()].copy()
    if df.empty:
        return None, "No paired dedicated-baseline data for throughput retention."
    df = df[df["suite"].isin(["contention", "queue-depth", "cpu-pressure", "multi-ring"])]
    if df.empty:
        df = agg[agg["throughput_retention_median"].notna()].copy()
    labels = [f"{r['config_id']}" for _, r in df.iterrows()]
    kernels = _kernel_order(df["kernel_version"].tolist())
    x = np.arange(len(df))
    width = 0.8 / max(1, len(kernels))
    fig, ax = plt.subplots(figsize=(max(9, 0.55 * len(df) + 2), 4.6))
    _style(ax)
    for ki, kernel in enumerate(kernels):
        sub = df[df["kernel_version"].astype(str) == kernel]
        pos = [list(df.index).index(i) for i in sub.index]
        vals = (sub["throughput_retention_median"] * 100.0).tolist()
        err_low, err_high = [], []
        for _, r in sub.iterrows():
            if pd.notna(r.get("throughput_retention_min")) and pd.notna(r.get("throughput_retention_max")):
                err_low.append(max(0.0, r["throughput_retention_median"] * 100.0 - r["throughput_retention_min"] * 100.0))
                err_high.append(max(0.0, r["throughput_retention_max"] * 100.0 - r["throughput_retention_median"] * 100.0))
            else:
                err_low.append(0.0); err_high.append(0.0)
        ax.bar([p + (ki - (len(kernels) - 1) / 2) * width for p in pos], vals, width,
               yerr=[err_low, err_high], capsize=3, label=f"kernel {kernel}",
               color=PALETTE[ki % len(PALETTE)], hatch=HATCHES[ki % len(HATCHES)],
               edgecolor="#4a0000", linewidth=0.6)
    ax.axhline(100.0, color="#222222", linestyle="--", linewidth=1.0, label="Dedicated-core reference (100%)")
    ax.set_xticks(x)
    ax.set_xticklabels(labels, rotation=45, ha="right")
    ax.set_ylabel("Throughput retention (shared / dedicated, %, median)")
    ax.set_title("Throughput retention relative to the dedicated baseline")
    ax.legend()
    info = _save(fig, out_dir, "fig2_throughput_retention")
    return info, ""


def plot_p99_latency(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[agg["latency_p99_us_median"].notna()].copy()
    if df.empty:
        return None, "No P99 latency data."
    if (df["suite"] == "contention").any():
        df = df[df["suite"] == "contention"]
    configs = list(dict.fromkeys(df["config_id"].astype(str)))
    kernels = _kernel_order(df["kernel_version"].tolist())
    x = np.arange(len(configs))
    width = 0.8 / max(1, len(kernels))
    fig, ax = plt.subplots(figsize=(max(8, 0.75 * len(configs) + 2), 4.8))
    _style(ax)
    for ki, kernel in enumerate(kernels):
        vals, lo, hi = [], [], []
        for cid in configs:
            row = df[(df["kernel_version"].astype(str) == kernel) & (df["config_id"].astype(str) == cid)]
            if row.empty:
                vals.append(np.nan); lo.append(0); hi.append(0)
            else:
                r = row.iloc[0]
                vals.append(r["latency_p99_us_median"])
                lo.append(max(0.0, r["latency_p99_us_median"] - r["latency_p99_us_min"]) if pd.notna(r["latency_p99_us_min"]) else 0)
                hi.append(max(0.0, r["latency_p99_us_max"] - r["latency_p99_us_median"]) if pd.notna(r["latency_p99_us_max"]) else 0)
        ax.bar(x + (ki - (len(kernels) - 1) / 2) * width, vals, width, yerr=[lo, hi], capsize=3,
               label=f"kernel {kernel}", color=PALETTE[ki % len(PALETTE)],
               hatch=HATCHES[ki % len(HATCHES)], edgecolor="#4a0000", linewidth=0.6)
    ax.set_yscale("log")
    ax.set_xticks(x)
    ax.set_xticklabels(configs)
    ax.set_ylabel("Request latency P99 (µs, log scale; median, whiskers min..max)")
    ax.set_title("P99 request latency by configuration and kernel")
    ax.legend()
    info = _save(fig, out_dir, "fig3_p99_latency")
    return info, ""


def load_worker_sched_histograms(trials: pd.DataFrame) -> list[tuple[str, pd.DataFrame]]:
    out: list[tuple[str, pd.DataFrame]] = []
    for _, row in trials.iterrows():
        hf = row.get("worker_sched_delay_histogram_file")
        if not isinstance(hf, str) or not hf:
            continue
        path = Path(str(row.get("_dir", ""))) / hf
        if not path.exists():
            continue
        try:
            df = pd.read_csv(path)
            if {"lower_ns", "upper_ns", "count"}.issubset(df.columns):
                out.append((str(row.get("config_id", "")), df))
        except Exception:
            continue
    return out


def plot_worker_sched_ccdf(trials: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    histograms = load_worker_sched_histograms(trials)
    if not histograms:
        return None, "No worker scheduling-delay trace histograms (tracing unavailable or not collected)."
    fig, ax = plt.subplots(figsize=(8, 4.8))
    _style(ax)
    merged: dict[str, np.ndarray] = {}
    for label, df in histograms:
        margins = df["upper_ns"].to_numpy(dtype=float) / 1000.0
        counts = df["count"].to_numpy(dtype=float)
        order = np.argsort(margins)
        margins = margins[order]
        counts = counts[order]
        total = counts.sum()
        if total <= 0:
            continue
        ccdf = 1.0 - (np.cumsum(counts) - counts) / total
        merged[label] = (margins, ccdf)
    for i, (label, (m, c)) in enumerate(merged.items()):
        ax.step(m, c, where="post", label=label, color=PALETTE[i % len(PALETTE)])
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("Worker runnable delay (µs, histogram bucket upper bound, log scale)")
    ax.set_ylabel("P(delay > x) (CCDF, log scale)")
    ax.set_title("I/O worker scheduling-delay complementary CDF (trace-derived)")
    ax.legend()
    info = _save(fig, out_dir, "fig4_worker_sched_delay_ccdf")
    return info, ""


def plot_queue_depth(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[(agg["suite"] == "queue-depth") & agg["iops_median"].notna()].copy()
    if df.empty:
        return None, "No queue-depth suite data."
    fig, ax = plt.subplots(figsize=(8.5, 5.0))
    _style(ax)
    modes = list(dict.fromkeys(df["config_id"].astype(str).str.replace(r"-d\d+$", "", regex=True)))
    kernels = _kernel_order(df["kernel_version"].tolist())
    for mi, mode in enumerate(modes):
        for ki, kernel in enumerate(kernels):
            sub = df[df["config_id"].str.startswith(mode + "-d") & (df["kernel_version"].astype(str) == kernel)].copy()
            if sub.empty:
                continue
            sub["depth"] = sub["queue_depth"].astype(int)
            sub = sub.sort_values("depth")
            ax.errorbar(sub["depth"], sub["iops_median"],
                        yerr=[sub["iops_median"] - sub["iops_min"], sub["iops_max"] - sub["iops_median"]],
                        marker="o", capsize=3, color=PALETTE[mi % len(PALETTE)],
                        linestyle=["-", "--", ":", "-."][ki % 4],
                        label=f"{mode} (kernel {kernel})")
    ax.set_xscale("log", base=2)
    ax.set_yscale("log")
    ax.set_xlabel("Queue depth (outstanding requests)")
    ax.set_ylabel("IOPS (median, whiskers min..max, log scale)")
    ax.set_title("Queue depth versus cached-read IOPS by scheduling mode")
    ax.legend(fontsize=8)
    info = _save(fig, out_dir, "fig5_queue_depth_iops")
    return info, ""


def plot_worker_creations(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[agg["suite"].isin(["worker-churn", "worker-limits"]) &
             agg["worker_creations_per_million_ops_median"].notna()].copy()
    if df.empty:
        return None, "No worker-churn/worker-limits creation-rate data."
    if (df["suite"] == "worker-churn").any():
        df = df[df["suite"] == "worker-churn"]
    kernels = _kernel_order(df["kernel_version"].tolist())
    configs = list(dict.fromkeys(df["config_id"].astype(str)))
    # If there are many configs, show the median by workload/io_mode group.
    if len(configs) > 12:
        df["group"] = df["workload"].astype(str) + "/" + df["io_mode"].astype(str)
        group_col = "group"
    else:
        group_col = "config_id"
    groups = list(dict.fromkeys(df[group_col].astype(str)))
    x = np.arange(len(groups))
    width = 0.8 / max(1, len(kernels))
    fig, ax = plt.subplots(figsize=(max(8, 0.7 * len(groups) + 2), 4.8))
    _style(ax)
    for ki, kernel in enumerate(kernels):
        vals = []
        for g in groups:
            sub = df[(df["kernel_version"].astype(str) == kernel) & (df[group_col].astype(str) == g)]
            vals.append(sub["worker_creations_per_million_ops_median"].median() if not sub.empty else np.nan)
        ax.bar(x + (ki - (len(kernels) - 1) / 2) * width, vals, width, label=f"kernel {kernel}",
               color=PALETTE[ki % len(PALETTE)], hatch=HATCHES[ki % len(HATCHES)],
               edgecolor="#4a0000", linewidth=0.6)
    ax.set_xticks(x)
    ax.set_xticklabels(groups, rotation=35, ha="right")
    ax.set_ylabel("Worker creations per million completed operations (median)")
    ax.set_title("io-wq worker creation rate under write/fsync churn")
    ax.legend()
    info = _save(fig, out_dir, "fig6_worker_creations_per_million")
    return info, ""


def plot_worker_lifetimes(trials: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    lifetimes: list[float] = []
    for _, row in trials.iterrows():
        if row.get("suite") not in ("worker-churn", "worker-limits"):
            continue
        f = row.get("worker_lifetimes_file")
        if not isinstance(f, str) or not f:
            continue
        path = Path(str(row.get("_dir", ""))) / f
        if not path.exists():
            continue
        try:
            w = pd.read_csv(path)
            if "lifetime_seconds" in w.columns:
                lifetimes.extend(w["lifetime_seconds"].dropna().astype(float).tolist())
        except Exception:
            continue
    if not lifetimes:
        return None, "No procfs worker lifetime samples from churn suites."
    fig, ax = plt.subplots(figsize=(8, 4.6))
    _style(ax)
    ax.hist(lifetimes, bins=40, color=REDS[1], edgecolor="#4a0000", alpha=0.85)
    ax.axvline(5.0, color="#111111", linestyle="--", linewidth=1.2, label="5 s reference")
    ax.set_xlabel("Observed worker lifetime (s, procfs snapshot estimate)")
    ax.set_ylabel("Workers (observed samples)")
    ax.set_title("io-wq worker lifetime distribution (procfs snapshot estimates)")
    ax.legend()
    info = _save(fig, out_dir, "fig7_worker_lifetime_histogram")
    return info, ""


def _pareto_front(df: pd.DataFrame, xcol: str, ycol: str) -> pd.DataFrame:
    pts = df[[xcol, ycol]].dropna().copy()
    if pts.empty:
        return pts
    order = pts.sort_values([xcol, ycol], ascending=[False, False])
    best_y = -math.inf
    keep = []
    for idx, row in order.iterrows():
        if row[ycol] > best_y:
            keep.append(idx)
            best_y = row[ycol]
    return order.loc[keep]


def plot_pareto(trials: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = trials[trials["valid"] == True].copy()  # noqa: E712
    df = df[df["suite"].isin(["contention", "cpu-pressure"]) &
            df["iops"].notna() & df["useful_compute_rate"].notna()]
    if df.empty:
        return None, "No trials with both useful computation and I/O throughput."
    # Use one point per config/kernel (median across repeats).
    g = df.groupby(["kernel_version", "suite", "config_id"], as_index=False).agg(
        iops=("iops", "median"), compute=("useful_compute_rate", "median"))
    fig, ax = plt.subplots(figsize=(8.5, 5.2))
    _style(ax)
    kernels = _kernel_order(g["kernel_version"].tolist())
    for ki, kernel in enumerate(kernels):
        sub = g[g["kernel_version"].astype(str) == kernel]
        ax.scatter(sub["iops"], sub["compute"], s=55, color=PALETTE[ki % len(PALETTE)],
                   edgecolor="#330000", label=f"kernel {kernel}", zorder=3)
        for _, r in sub.iterrows():
            ax.annotate(str(r["config_id"]), (r["iops"], r["compute"]), xytext=(4, 4),
                        textcoords="offset points", fontsize=7)
        front = _pareto_front(sub, "iops", "compute").sort_values("iops")
        if len(front) > 1:
            ax.plot(front["iops"], front["compute"], color=PALETTE[ki % len(PALETTE)],
                    linestyle="--", linewidth=1.2, label=f"Pareto front (kernel {kernel})")
    ax.set_xlabel("I/O throughput (IOPS, median)")
    ax.set_ylabel("Useful application computation (work units/s, median)")
    ax.set_title("Useful computation versus I/O throughput (Pareto-efficient points)")
    ax.legend(fontsize=8)
    info = _save(fig, out_dir, "fig8_pareto_compute_vs_iops")
    return info, ""


def plot_worker_limits(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[(agg["suite"] == "worker-limits") & agg["iops_median"].notna()].copy()
    if df.empty:
        return None, "No worker-limits suite data."
    df["limit"] = pd.to_numeric(df["bounded_worker_limit"], errors="coerce").fillna(0).astype(int)
    templates = list(dict.fromkeys(df["config_id"].astype(str).str.replace(r"-lim.*$", "", regex=True)))
    kernels = _kernel_order(df["kernel_version"].tolist())
    fig, axes = plt.subplots(1, 3, figsize=(14, 4.4))
    for ax, (col, ylabel, logy) in zip(axes, [
        ("iops_median", "IOPS (median)", True),
        ("latency_p99_us_median", "P99 latency (µs, median)", True),
        ("worker_creations_per_million_ops_median", "Worker creations / 1M ops", False),
    ]):
        _style(ax)
        di = 0
        for template in templates:
            for ki, kernel in enumerate(kernels):
                sub = df[df["config_id"].str.startswith(template + "-lim") &
                         (df["kernel_version"].astype(str) == kernel)].sort_values("limit")
                if sub.empty:
                    continue
                ax.plot(sub["limit"], sub[col], marker="o",
                        color=PALETTE[(di + ki) % len(PALETTE)],
                        linestyle=["-", "--", ":", "-."][ki % 4], label=f"{template} / {kernel}")
            di += 1
        ax.set_xlabel("Bounded io-wq worker limit (0 = kernel default)")
        ax.set_ylabel(ylabel)
        if logy:
            ax.set_yscale("log")
    fig.suptitle("Bounded worker-limit effects on throughput, P99 and worker creation")
    axes[0].legend(fontsize=7)
    info = _save(fig, out_dir, "fig9_worker_limits")
    return info, ""


def plot_cpu_duty(agg: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    df = agg[(agg["suite"] == "cpu-pressure") & agg["iops_median"].notna()].copy()
    if df.empty:
        return None, "No cpu-pressure suite data."
    df["duty"] = pd.to_numeric(df["competitor_duty_cycle"], errors="coerce")
    kernels = _kernel_order(df["kernel_version"].tolist())
    fig, axes = plt.subplots(1, 2, figsize=(11, 4.5))
    for ax, col, ylabel in [
        (axes[0], "iops_median", "IOPS (median, whiskers min..max)"),
        (axes[1], "useful_compute_rate_median", "Useful compute (work units/s, median)"),
    ]:
        _style(ax)
        for ki, kernel in enumerate(kernels):
            sub = df[(df["kernel_version"].astype(str) == kernel) & (df["placement"] == "shared") &
                     (df["competitor_mode"] == "compute-yield")].dropna(subset=["duty"]).sort_values("duty")
            if sub.empty:
                continue
            yerr = None
            if col == "iops_median":
                yerr = [sub[col] - sub["iops_min"], sub["iops_max"] - sub[col]]
            elif "useful_compute_rate_min" in sub.columns:
                yerr = [sub[col] - sub["useful_compute_rate_min"], sub["useful_compute_rate_max"] - sub[col]]
            ax.errorbar(sub["duty"], sub[col], yerr=yerr, marker="o", capsize=3,
                        color=PALETTE[ki % len(PALETTE)], label=f"kernel {kernel}")
        ax.set_xlabel("Competitor target CPU duty cycle (%)")
        ax.set_ylabel(ylabel)
        ax.set_title("Throughput" if col == "iops_median" else "Useful computation")
    fig.suptitle("Shared-core CPU pressure: duty cycle sweep (100 µs compute-yield bursts)")
    axes[0].legend()
    info = _save(fig, out_dir, "fig10_cpu_duty_cycle")
    return info, ""


def plot_trace_timeline(trials: pd.DataFrame, out_dir: Path) -> tuple[dict[str, str] | None, str]:
    candidates = []
    for _, row in trials.iterrows():
        if row.get("trace_enabled") and isinstance(row.get("trace_summary_file"), str):
            p = Path(str(row.get("_dir", ""))) / "trace_timeline.csv"
            if p.exists():
                candidates.append((str(row.get("config_id", "")), p))
    if not candidates:
        return None, "No correlated trace timeline available (tracing not collected)."
    label, path = candidates[0]
    try:
        df = pd.read_csv(path)
    except Exception as exc:
        return None, f"Could not read trace timeline: {exc}"
    if df.empty or not {"time_start_us", "time_end_us", "task", "state"}.issubset(df.columns):
        return None, "Trace timeline CSV lacks required columns."
    tasks = list(dict.fromkeys(df["task"].astype(str)))
    task_y = {t: i for i, t in enumerate(tasks)}
    fig, ax = plt.subplots(figsize=(10, max(3.0, 0.7 * len(tasks) + 1.8)))
    _style(ax)
    plotted_events = 0
    for _, r in df.iterrows():
        y = task_y[str(r["task"])]
        state = str(r["state"])
        if state == "event":
            ax.plot([r["time_start_us"]], [y], marker="|", markersize=12, color="#333333")
            plotted_events += 1
            if isinstance(r.get("label"), str) and r["label"] and plotted_events <= 12:
                ax.text(r["time_start_us"], y + 0.25, r["label"], fontsize=6, rotation=20)
            continue
        color = {"running": REDS[1], "runnable": REDS[3], "blocked": "#999999"}.get(state, "#555555")
        ax.plot([r["time_start_us"], r["time_end_us"]], [y, y], linewidth=5, color=color,
                solid_capstyle="butt")
        if isinstance(r.get("label"), str) and r["label"]:
            ax.text(r["time_start_us"], y + 0.25, r["label"], fontsize=6)
    ax.set_yticks([task_y[t] for t in tasks])
    ax.set_yticklabels(tasks)
    ax.set_xlabel("Monotonic time (µs, relative to the selected trace window)")
    ax.set_title(f"Representative trace timeline ({label}; red=running, pink=runnable, ticks=io_uring)")
    info = _save(fig, out_dir, "fig11_trace_timeline")
    return info, ""


def generate_all_plots(trials: pd.DataFrame, agg: pd.DataFrame, out_dir: Path) -> tuple[list[dict[str, Any]], list[str]]:
    out_dir.mkdir(parents=True, exist_ok=True)
    results: list[dict[str, Any]] = []
    skipped: list[str] = []
    # Scheduling figures need traced trials. Throughput figures exclude them.
    traces = trials
    if "trace_provenance" in trials:
        trials = trials[trials.trace_provenance == "untraced"]
    if "trace_provenance" in agg:
        agg = agg[agg.trace_provenance == "untraced"]
    specs = [
        ("fig1", "IOPS by competitor mode and kernel", lambda: plot_iops_by_mode(agg, out_dir)),
        ("fig2", "Throughput retention", lambda: plot_throughput_retention(agg, out_dir)),
        ("fig3", "P99 request latency", lambda: plot_p99_latency(agg, out_dir)),
        ("fig4", "Worker scheduling-delay CCDF", lambda: plot_worker_sched_ccdf(traces, out_dir)),
        ("fig5", "Queue depth versus IOPS", lambda: plot_queue_depth(agg, out_dir)),
        ("fig6", "Worker creations per million operations", lambda: plot_worker_creations(agg, out_dir)),
        ("fig7", "Worker lifetime histogram", lambda: plot_worker_lifetimes(trials, out_dir)),
        ("fig8", "Useful computation versus IOPS Pareto", lambda: plot_pareto(trials, out_dir)),
        ("fig9", "Worker-limit effects", lambda: plot_worker_limits(agg, out_dir)),
        ("fig10", "CPU duty cycle", lambda: plot_cpu_duty(agg, out_dir)),
        ("fig11", "Representative trace timeline", lambda: plot_trace_timeline(traces, out_dir)),
    ]
    for fid, title, fn in specs:
        try:
            info, note = fn()
        except Exception as exc:
            info, note = None, f"plot failed: {exc}"
        if info:
            results.append({"id": fid, "title": title, **info})
        else:
            skipped.append(f"{fid} ({title}): {note}")
    return results, skipped


if __name__ == "__main__":
    import argparse
    import sys

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import analyze  # noqa: E402

    ap = argparse.ArgumentParser(description="Regenerate plots from result trials")
    ap.add_argument("--input", default=str(Path(__file__).resolve().parent.parent / "results"))
    ap.add_argument("--output", default=str(Path(__file__).resolve().parent.parent / "report"))
    args = ap.parse_args()
    sys.exit(analyze.main(["--input", args.input, "--output", args.output]))
