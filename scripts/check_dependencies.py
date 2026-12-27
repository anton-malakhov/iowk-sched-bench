#!/usr/bin/env python3
"""Check build, runtime, analysis and optional tracing dependencies."""

from __future__ import annotations

import importlib
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def cmd_version(cmd: list[str]) -> str | None:
    try:
        out = subprocess.check_output(cmd, stderr=subprocess.STDOUT, text=True, timeout=5)
        return out.strip().splitlines()[0] if out.strip() else ""
    except Exception:
        return None


def check_liburing() -> tuple[bool, str]:
    try:
        out = subprocess.check_output(["pkg-config", "--modversion", "liburing"], text=True, timeout=5).strip()
        return True, out
    except Exception:
        pass
    for header in ("/usr/include/liburing.h", "/usr/local/include/liburing.h"):
        if Path(header).exists():
            text = Path(header).read_text(errors="ignore")
            if "io_uring_prep_read" in text:
                return True, "header present (pkg-config version unavailable)"
    return False, "liburing development files not found (install liburing-dev)"


def main() -> int:
    rows: list[tuple[str, bool, str, bool]] = []  # name, ok, detail, mandatory
    rows.append(("Python >= 3.10", sys.version_info >= (3, 10), platform.python_version(), True))
    for tool, label in [("g++", "C++20 compiler"), ("cmake", "CMake >= 3.20"), ("pkg-config", "pkg-config")]:
        path = shutil.which(tool)
        ver = cmd_version([tool, "--version"]) if path else None
        rows.append((label, bool(path), f"{path or 'missing'} {ver or ''}".strip(), True))
    ok, detail = check_liburing()
    rows.append(("liburing", ok, detail, True))
    for mod in ("numpy", "pandas", "matplotlib", "yaml"):
        try:
            m = importlib.import_module(mod)
            rows.append((f"python:{mod}", True, getattr(m, "__version__", "installed"), True))
        except Exception as exc:
            rows.append((f"python:{mod}", False, str(exc), True))
    for mod in ("scipy",):
        try:
            m = importlib.import_module(mod)
            rows.append((f"python:{mod} (optional)", True, getattr(m, "__version__", "installed"), False))
        except Exception as exc:
            rows.append((f"python:{mod} (optional)", False, "not installed; built-in t-table will be used", False))

    io_uring_disabled = "unknown"
    try:
        io_uring_disabled = Path("/proc/sys/kernel/io_uring_disabled").read_text().strip()
    except OSError:
        pass
    rows.append(("io_uring enabled", io_uring_disabled in ("0", "unknown"),
                 f"io_uring_disabled={io_uring_disabled}", True))

    for tool in ("perf", "bpftrace"):
        path = shutil.which(tool)
        rows.append((f"optional: {tool}", bool(path), path or "not installed", False))
    trace_events = Path("/sys/kernel/tracing/events")
    readable = os.access(trace_events, os.R_OK)
    rows.append(("tracefs readable by current user", readable,
                 f"euid={os.geteuid()} path={trace_events}", False))
    try:
        paranoid = Path("/proc/sys/kernel/perf_event_paranoid").read_text().strip()
        rows.append(("perf_event_paranoid", True, paranoid, False))
    except OSError:
        pass
    try:
        ubpf = Path("/proc/sys/kernel/unprivileged_bpf_disabled").read_text().strip()
        rows.append(("unprivileged_bpf_disabled", True, ubpf, False))
    except OSError:
        pass

    print(f"iowq-sched-bench dependency check ({platform.release()})")
    missing_mandatory = []
    for name, ok, detail, mandatory in rows:
        status = "OK  " if ok else ("FAIL" if mandatory else "WARN")
        tag = "mandatory" if mandatory else "optional"
        print(f"  [{status}] {name:<34} {detail}  ({tag})")
        if mandatory and not ok:
            missing_mandatory.append(name)
    if missing_mandatory:
        print("\nMissing mandatory dependencies: " + ", ".join(missing_mandatory))
        print("Install the Python packages with: pip install -r requirements.txt")
        return 1
    print("\nAll mandatory dependencies are present.")
    if not readable and os.geteuid() != 0:
        print("Tracing collectors (perf/eBPF) require root or readable tracefs; "
              "see tracing/README.md. Untraced suites remain usable.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
