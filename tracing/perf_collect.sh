#!/usr/bin/env bash
# Perf fallback collector for iowq-sched-bench (best-effort; run as root or
# with perf_event_paranoid <= 1). Usage:
#   sudo tracing/perf_collect.sh <benchmark-pid> <output-perf.data>
# Then convert with:
#   sudo perf script -i <output-perf.data> -F comm,pid,tid,cpu,time,event,trace > trace_raw.log
# and pass --format perf to tracing/parse_trace.py.
set -euo pipefail
if [[ $# -lt 2 ]]; then
  echo "usage: $0 <pid> <output-perf.data>" >&2
  exit 2
fi
pid="$1"
out="$2"
exec perf record -p "$pid" -o "$out" \
  -e sched:sched_switch \
  -e sched:sched_wakeup \
  -e sched:sched_wakeup_new \
  -e sched:sched_process_fork \
  -e sched:sched_process_exit \
  -e task:task_rename \
  -e io_uring:io_uring_queue_async_work \
  -e io_uring:io_uring_submit_req \
  -e io_uring:io_uring_complete
