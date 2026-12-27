#!/usr/bin/env python3
"""Collect a reproducible system snapshot (JSON) for iowq-sched-bench results."""

from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import socket
import subprocess
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
sys.path.insert(0, str(SCRIPT_DIR))

from iowq_common import git_commit, kernel_release, machine_id, sha256_file, write_json  # noqa: E402


def read_text(path: str | Path, default: str = "") -> str:
    try:
        return Path(path).read_text().strip()
    except OSError:
        return default


def read_int(path: str | Path, default: int | None = None) -> int | None:
    text = read_text(path)
    try:
        return int(text)
    except (ValueError, TypeError):
        return default


def first_line(cmd: list[str]) -> str | None:
    try:
        out = subprocess.check_output(cmd, stderr=subprocess.DEVNULL, text=True, timeout=5)
        return out.strip().splitlines()[0] if out.strip() else None
    except Exception:
        return None


def unescape_mount(s: str) -> str:
    out = []
    i = 0
    while i < len(s):
        if s[i] == "\\" and i + 3 < len(s) and s[i + 1:i + 4].isdigit():
            out.append(chr(int(s[i + 1:i + 4], 8)))
            i += 4
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


def mount_info(path: str | None) -> dict[str, str] | None:
    if not path:
        return None
    try:
        canon = os.path.realpath(path)
    except OSError:
        canon = path
    best: dict[str, str] | None = None
    best_len = -1
    try:
        lines = Path("/proc/self/mountinfo").read_text().splitlines()
    except OSError:
        return None
    for line in lines:
        fields = line.split(" ")
        if "-" not in fields:
            continue
        dash = fields.index("-")
        if dash < 6 or dash + 2 >= len(fields):
            continue
        mp = unescape_mount(fields[4])
        if canon == mp or (canon.startswith(mp.rstrip("/") + "/")) or mp == "/":
            if len(mp) > best_len:
                best_len = len(mp)
                best = {
                    "mount_point": mp,
                    "fs_type": fields[dash + 1],
                    "source": fields[dash + 2],
                    "major_minor": fields[2],
                }
    return best


def cgroup_info() -> dict[str, object]:
    info: dict[str, object] = {"self_cgroup": read_text("/proc/self/cgroup")}
    for key in ("cpu.max", "cpuset.cpus.effective", "memory.max"):
        for base in ("/sys/fs/cgroup",):
            p = Path(base) / key
            if p.exists():
                info[key] = read_text(p)
    # cgroup v1 fallbacks
    for key in ("cpu.cfs_quota_us", "cpu.cfs_period_us", "cpuset.cpus"):
        for base in ("/sys/fs/cgroup/cpu,cpuacct", "/sys/fs/cgroup/cpuset", "/sys/fs/cgroup/cpu"):
            p = Path(base) / key
            if p.exists():
                info[key] = read_text(p)
                break
    return info


def collect(binary: str | None = None, test_directory: str | None = None) -> dict[str, object]:
    topo = None
    if binary and Path(binary).exists():
        try:
            out = subprocess.check_output([binary, "--inspect", "--json"], text=True, timeout=10)
            topo = json.loads(out)
        except Exception as exc:
            topo = {"error": str(exc)}
    meminfo: dict[str, str] = {}
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            k, _, v = line.partition(":")
            meminfo[k.strip()] = v.strip()
    except OSError:
        pass
    governors: dict[str, str] = {}
    cpus_dir = Path("/sys/devices/system/cpu")
    if cpus_dir.exists():
        for cpu in sorted(cpus_dir.glob("cpu[0-9]*"), key=lambda p: int(p.name[3:])):
            gov = read_text(cpu / "cpufreq" / "scaling_governor")
            if gov:
                governors[cpu.name] = gov
    tools = {}
    for tool in ("g++", "clang++", "cmake", "ninja", "perf", "bpftrace", "bpftool", "python3"):
        path = shutil.which(tool)
        tools[tool] = {"path": path, "version": first_line([tool, "--version"]) if path else None}
    try:
        import numpy, pandas, matplotlib, yaml  # type: ignore
        python_libs = {
            "numpy": numpy.__version__, "pandas": pandas.__version__,
            "matplotlib": matplotlib.__version__, "PyYAML": yaml.__version__,
        }
    except Exception as exc:
        python_libs = {"error": str(exc)}
    test_mount = mount_info(test_directory) if test_directory else None
    tracefs_events = Path("/sys/kernel/tracing/events")
    warnings = []
    if not os.access(tracefs_events, os.R_OK):
        warnings.append("tracefs events are not readable by the current user; eBPF/perf tracing may require root")
    if os.geteuid() != 0:
        warnings.append("not running as root")
    return {
        "timestamp": __import__("time").strftime("%Y-%m-%dT%H:%M:%SZ", __import__("time").gmtime()),
        "hostname": socket.gethostname(),
        "machine_id": machine_id(),
        "kernel_release": kernel_release(),
        "kernel_version": read_text("/proc/version"),
        "os_release": read_text("/etc/os-release"),
        "uname": list(platform.uname()),
        "architecture": platform.machine(),
        "virtualization": first_line(["systemd-detect-virt"]),
        "kernel_cmdline": read_text("/proc/cmdline"),
        "git_commit": git_commit(ROOT),
        "binary": {
            "path": str(Path(binary).resolve()) if binary else None,
            "sha256": sha256_file(binary) if binary and Path(binary).exists() else None,
        },
        "sysctl": {
            "io_uring_disabled": read_int("/proc/sys/kernel/io_uring_disabled"),
            "perf_event_paranoid": read_int("/proc/sys/kernel/perf_event_paranoid"),
            "unprivileged_bpf_disabled": read_int("/proc/sys/kernel/unprivileged_bpf_disabled"),
            "kptr_restrict": read_int("/proc/sys/kernel/kptr_restrict"),
            "sched_autogroup_enabled": read_int("/proc/sys/kernel/sched_autogroup_enabled"),
        },
        "cpu": {
            "online": read_text("/sys/devices/system/cpu/online"),
            "permitted": next(
                (line.split(":", 1)[1].strip()
                 for line in read_text("/proc/self/status").splitlines()
                 if line.startswith("Cpus_allowed_list:")), None),
            "governors": governors,
            "topology": topo,
        },
        "memory_kib": meminfo,
        "cgroup": cgroup_info(),
        "test_directory": test_directory,
        "test_mount": test_mount,
        "tools": tools,
        "python_libraries": python_libs,
        "tracefs_readable": os.access(tracefs_events, os.R_OK),
        "warnings": warnings,
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", default=str(ROOT / "build" / "iowq-bench"))
    ap.add_argument("--test-directory")
    ap.add_argument("--output", help="Write JSON to this path instead of stdout")
    args = ap.parse_args(argv)
    data = collect(args.binary, args.test_directory)
    if args.output:
        write_json(args.output, data)
        print(f"wrote {args.output}")
    else:
        print(json.dumps(data, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
