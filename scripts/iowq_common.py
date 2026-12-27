"""Shared helpers for iowq-sched-bench scripts."""

from __future__ import annotations

import hashlib
import json
import os
import platform
import re
import socket
import subprocess
from pathlib import Path
from typing import Any, Iterable

KERNELS_OF_INTEREST = ["6.8", "6.17", "7.0"]


def sanitize_id(value: str) -> str:
    out = re.sub(r"[^A-Za-z0-9._-]", "_", str(value))
    return out or "unknown"


def machine_id() -> str:
    host = sanitize_id(socket.gethostname())
    mid = ""
    for path in ("/etc/machine-id", "/var/lib/dbus/machine-id"):
        try:
            mid = Path(path).read_text().strip()
            if mid:
                break
        except OSError:
            pass
    suffix = sanitize_id(mid[:12] if mid else "nomachineid")
    return f"{host}-{suffix}"


def kernel_release() -> str:
    return platform.release()


def sha256_file(path: str | Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def git_commit(repo: str | Path) -> str:
    try:
        commit = subprocess.check_output(
            ["git", "rev-parse", "--short=12", "HEAD"],
            cwd=str(repo),
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        dirty = subprocess.check_output(
            ["git", "status", "--porcelain", "--untracked-files=no"],
            cwd=str(repo),
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        if dirty:
            commit += "-dirty"
        return commit or "unknown"
    except Exception:
        return "unknown"


def load_trials(root: str | Path) -> list[dict[str, Any]]:
    """Load every trial.json beneath root, adding source path metadata."""
    root = Path(root)
    trials: list[dict[str, Any]] = []
    if not root.exists():
        return trials
    for path in sorted(root.rglob("trial.json")):
        try:
            data = json.loads(path.read_text())
        except Exception:
            continue
        data["_path"] = str(path)
        data["_dir"] = str(path.parent)
        trials.append(data)
    return trials


def write_json(path: str | Path, data: Any) -> None:
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(data, indent=2, sort_keys=False) + "\n")


def ensure_dir(path: str | Path) -> Path:
    p = Path(path)
    p.mkdir(parents=True, exist_ok=True)
    return p


def kernel_minor(release: str) -> str | None:
    """Return the matching tracked kernel family ('6.8', '6.17', '7.0') if any."""
    for k in KERNELS_OF_INTEREST:
        if release == k or release.startswith(k + ".") or release.startswith(k + "-"):
            return k
    m = re.match(r"^(\d+\.\d+)", release)
    return m.group(1) if m else None


def unique_sorted(values: Iterable[Any]) -> list[Any]:
    return sorted(set(values))


def median(values: Iterable[float]) -> float | None:
    vals = sorted(float(v) for v in values if v is not None)
    if not vals:
        return None
    n = len(vals)
    if n % 2:
        return vals[n // 2]
    return 0.5 * (vals[n // 2 - 1] + vals[n // 2])


def env_flag(name: str, default: bool = False) -> bool:
    val = os.environ.get(name)
    if val is None:
        return default
    return val.lower() in ("1", "true", "yes", "on")
