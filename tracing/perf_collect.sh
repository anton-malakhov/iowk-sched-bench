#!/usr/bin/env bash
# Stop with SIGINT after the trial. The parser needs benchmark_pid in trial.json.
set -euo pipefail
if [[ $# != 2 || ! $1 =~ ^[1-9][0-9]*$ ]]; then
  echo "usage: $0 <benchmark-pid> <output-perf.data>" >&2
  exit 2
fi
# Scope by target comm here and by TGID offline. A per-process recording
# drops idle -> worker switches and wakeups from other tasks.
exec perf record -a --clockid mono -o "$2" \
  -e sched:sched_switch --filter 'prev_comm ~ "iou-wrk-*" || next_comm ~ "iou-wrk-*"' \
  -e sched:sched_wakeup --filter 'comm ~ "iou-wrk-*"' \
  -e sched:sched_wakeup_new --filter 'comm ~ "iou-wrk-*"' \
  -e sched:sched_process_fork \
  -e sched:sched_process_exit --filter 'comm ~ "iou-wrk-*"' \
  -e task:task_rename --filter 'newcomm ~ "iou-wrk-*"'
