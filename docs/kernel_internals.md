# Kernel internals review: io-wq, affinity and worker lifecycle

This note records what was verified in the upstream Linux sources for the three
target releases. Line numbers refer to the tag snapshots fetched on
2026-12-27 from `https://raw.githubusercontent.com/torvalds/linux/v<tag>/...`.
They are orientation aids; function names and commit hashes are the stable
references. Vendor kernels may carry backports that cannot be inferred from the
release string alone.

## 1. Release review of `io_uring/io-wq.c` (v6.8, v6.17, v7.0)

### 1.1 Upstream changes in scope

| Commit | Date (author date) | Subject | 6.8 | 6.17 | 7.0 |
|---|---|---|---|---|---|
| `0b2b066f8a854ff485319f697d16c5f565c32112` | 2025-05-23 | io_uring/io-wq: only create a new worker if it can make progress | absent | present | present |
| `9d83e1f05c98bab5de350bef89177e2be8b34db0` | 2025-08-13 | io_uring/io-wq: add check free worker before create new | absent | present (corrected form) | present (corrected form) |
| `cd4ea81be3eb94047ad023c631afd9bd6c295400` | 2025-09-12 | io_uring/io-wq: fix `max_workers` breakage and `nr_workers` create new | absent | present | present |

The v6.8 tag predates both worker-creation optimizations. Inspecting the v6.17
and v7.0 files confirms that both contain the corrected `create_worker_cb()`
logic described below. The `cd4ea81be3eb` patch has a `Fixes:` trailer naming
`88e6c42e40de ("io_uring/io-wq: add check free worker before create new worker")`;
that subject matches `9d83e1f05c98`, so the trailer appears to refer to a
rebased/backport hash. The code fix, not the trailer hash, is what v6.17/v7.0
carry.

### 1.2 Deferring worker creation for hashed work (`0b2b066f8a85`)

In v7.0, `io_wq_hash_defer()` (io-wq.c:433-452) is called from
`io_wq_dec_running()` (io-wq.c:463-477). When the last running worker is about
to sleep, `io_wq_dec_running()` checks whether the queue still has work. It now
refuses to create another worker if:

1. the current work item is hashed (`__io_wq_is_hashed(work_flags)`), and
2. the next queued work item is also hashed to the same hash value
   (`__io_get_work_hash()` equality).

The rationale from the commit message is that creating a second worker cannot
make progress on work hashed to the same chain; the work would serialize on the
hash chain anyway, while the extra worker adds creation/exit and scheduling
overhead. Buffered writes and `fsync` operations are hashed work in io-wq, so a
mix of writes and fsyncs is a natural trigger for this path. v6.8 has no
`io_wq_hash_defer()` in `io_wq_dec_running()`.

### 1.3 Activating a free worker before creating a new one (`9d83e1f05c98`)

The later patch adds a free-worker check in `create_worker_cb()`. In v6.17/v7.0
(io-wq.c:351-388 in v7.0) the callback first calls
`io_acct_activate_free_worker(acct)` under RCU. If a free worker was activated,
it jumps to `no_need_create`, drops the running/reference accounting and does
not call `create_io_worker()`. The reason is a race between `io_wq_enqueue()`
waking a free worker and `io_wq_dec_running()` deciding to create a new worker
after a worker blocks; previously both could happen, producing an unnecessary
worker.

### 1.4 `max_workers` and `nr_workers` accounting fix (`cd4ea81be3eb`)

The initial form of the free-worker check reused `do_create` and could skip the
increment of `acct->nr_workers` while a worker was still created, or bypass the
`max_workers` check. The corrected v6.17/v7.0 callback distinguishes
`activated_free_worker` from `do_create`:

```
activated_free_worker = io_acct_activate_free_worker(acct);
if (activated_free_worker)
    goto no_need_create;
...
if (acct->nr_workers < acct->max_workers) {
    acct->nr_workers++;
    do_create = true;
}
if (do_create)
    create_io_worker(wq, acct);
else {
no_need_create:
    atomic_dec(&acct->nr_running);
    io_worker_ref_put(wq);
}
```

This is the "corrected logic" present in the v6.17 and v7.0 tags (and absent
from v6.8, which predates all three commits).

### 1.5 Worker pool and limits

- Bounded workers handle bounded work (regular file reads/writes, filesystem
  operations); unbounded workers handle work that may block indefinitely
  (sockets, pipes, etc.). `io_wq_max_workers()` (v7.0 io-wq.c:1476-1512) updates
  both limits and returns the previous values in the input array; a new value of
  zero leaves that pool's limit unchanged. Values above `RLIMIT_NPROC` are
  clamped to the limit. The benchmark queries with `(0, 0)`, records the
  previous values, and re-queries after setting a requested limit.
- Default bounded limit is `min(ring SQ entries, 4 × online CPUs)` per the
  liburing manual; on the test host a 32-entry ring reported bounded = 32 and
  unbounded = 113695 (RLIMIT_NPROC).
- Idle workers use `WORKER_IDLE_TIMEOUT` = `5 * HZ` (v6.8 io-wq.c:25, v7.0
  io-wq.c:27) and sleep in `schedule_timeout()` (v6.8:667, v7.0:728). That
  five-second idle timeout is the reference line in the worker-lifetime plot.
  Workers are created as `iou-wrk-<pid>` via `snprintf(..., wq->task->pid)`
  (v7.0 io-wq.c:693); `<pid>` is the task that owns the io-wq (the process TGID
  for a single submitting thread, or the submitting thread's TID when each
  thread owns a ring). This naming detail matters for discovery in multi-ring
  mode.

## 2. Affinity: `sched_setaffinity`, `io_uring_register_iowq_aff`,
`set_cpus_allowed_ptr` and `task_struct::user_cpus_ptr`

### 2.1 Upstream code path (v7.0)

1. **Userspace pinning saves a user mask.**
   `sched_setaffinity()` (kernel/sched/syscalls.c:1191 onward) allocates a user
   mask copy and calls `__sched_setaffinity()` with `SCA_USER`
   (syscalls.c:1218-1231). `__set_cpus_allowed_ptr_locked()` installs the new
   mask and the user mask (`do_set_cpus_allowed()`, sched/core.c:3014-3089).
   From then on `task_struct::user_cpus_ptr` remembers what userspace requested.
2. **Registering io-wq affinity is per submitting task.**
   `io_uring_register_iowq_aff()` (io_uring/register.c:315-345) copies the
   userspace bitmap and calls `__io_register_iowq_aff()`
   (register.c:299-313), which invokes `io_wq_cpu_affinity(current->io_uring,
   new_mask)`. For non-SQPOLL rings it applies to the calling task's io-wq. In
   v7.0 `io_wq_cpu_affinity()` (io-wq.c:1445-1472) checks that the requested
   mask is a subset of the cpuset-allowed mask of the io-wq task and stores it
   in `tctx->io_wq->cpu_mask`; otherwise it returns `-EINVAL`. Unregistering
   restores the cpuset-allowed mask. (v6.8 io-wq.c:1317-1331 copied the mask
   without that allowed-mask subset check and restored `cpu_possible_mask` when
   unregistering.)
3. **Workers inherit the submitter's `user_cpus_ptr`.**
   `create_io_thread()` (kernel/fork.c:2589-2603) uses `copy_process()` with
   `io_thread=1` (sets `PF_IO_WORKER`, fork.c:2065). `dup_task_struct()` calls
   `dup_user_cpus_ptr(tsk, orig, node)` (fork.c:958), which copies
   `orig->user_cpus_ptr` when present (sched/core.c:2728-2768). Thus an io-wq
   worker can start with the submitter's saved user mask.
4. **Kernel-requested worker mask may be narrowed.**
   `io_init_new_worker()` calls `set_cpus_allowed_ptr(tsk, wq->cpu_mask)`
   (v7.0 io-wq.c:791; v6.8:730) and ignores its return value. In
   `__set_cpus_allowed_ptr()` (sched/core.c:3109-3113):

   ```
   if (p->user_cpus_ptr &&
       !(ctx->flags & (SCA_USER | SCA_MIGRATE_ENABLE | SCA_MIGRATE_DISABLE)) &&
       cpumask_and(scratch_mask, ctx->new_mask, p->user_cpus_ptr))
       ctx->new_mask = scratch_mask;
   ```

   `cpumask_and()` returns true only when the intersection is **non-empty**.
   Therefore:
   - If the saved user mask and the registered io-wq mask are **disjoint**, the
     kernel-requested wq mask is used in full.
   - If they **overlap**, the worker receives their **intersection**, silently
     narrowing the registered mask.
   - If the registered mask includes the submitter CPU and the submitter was
     pinned to that CPU, workers can be narrowed to that single CPU.

   The benchmark models this in `expected_effective_iowq_mask()` and validates
   the actual `sched_getaffinity()` of every observed `iou-wrk-*` thread rather
   than assuming registration succeeded as written.

### 2.2 Empirical check on the test host

A small liburing test (same pattern as the engine) pinned the main thread and
registered io-wq affinity:

| Submitter user mask | Registered io-wq mask | Observed worker mask |
|---|---|---|
| `{2}` | `{4}` | `{4}` (disjoint: full request applied) |
| `{4}` | `{2}` | `{2}` |
| `{2,4}` | `{4,6}` | `{4}` (overlap narrowed the request) |

This matches the source path above. It is why:

- the default placement uses a single I/O CPU B distinct from the submitter A,
  so the masks are disjoint and workers land on B;
- `--iowq-affinity all` on a pinned submitter is expected to narrow to the
  submitter CPU (recorded as a warning and as `effective_affinity`); use a
  disjoint explicit list or a dedicated core if that is not intended;
- worker monitor snapshots are compared against the **expected effective** mask,
  and a worker outside the requested mask is flagged and invalidates the trial.

## 3. Implications for the benchmark

- Forced-async requests (`IOSQE_ASYNC`) are required to move cached regular-file
  reads onto io-wq; ordinary buffered reads may complete inline. The benchmark
  records whether `iou-wrk-*` threads were observed via procfs, but per-request
  offload attribution is only claimed when tracing data are present.
- Worker creation and destruction under mixed buffered writes/fsyncs are the
  target of the three upstream commits. The `worker-churn` and `worker-limits`
  suites measure worker creations/exits, lifetimes and throughput, while
  `worker-limits` deliberately runs restrictive bounded limits as diagnostics.
- Worker lifecycle counts from periodic `/proc/self/task` snapshots can miss
  workers shorter than the poll interval; they are labelled estimates. The
  tracing collector uses `sched_process_fork`, `task_rename`, `sched_switch`
  and `sched_process_exit` for exact accounting when available.
- Comparing Linux 6.8, 6.17 and 7.0 spans many scheduler, VFS, block and io_uring
  changes. It cannot isolate the CFS→EEVDF transition (no pre-EEVDF baseline is
  provided) and does not prove the cause of the original AArch64/KioFibers
  observation. To attribute an effect to one commit, build matched kernels with
  and without that commit and run the same executable and suite on each.

## 4. Installed-kernel provenance on the test host

- `uname -r`: `7.0.0-56-generic`
- `/proc/version`: Ubuntu build (`#56~24.04.1-Ubuntu SMP PREEMPT_DYNAMIC`,
  built 2026-12-10, gcc 13.3.0). `/boot/config-7.0.0-56-generic` is readable;
  `CONFIG_IO_URING`, `CONFIG_PREEMPT_DYNAMIC=y`, `CONFIG_PREEMPT_LAZY=y`.
- Packaged Ubuntu kernels often carry vendor patches and may differ from the
  upstream v7.0 tag. Without the source package or ABI/patch list for this exact
  build, the presence of the specific upstream commits above is recorded as
  **unknown**. The release review above is based on the upstream tags, not on
  the binary package.

## Source verification

Checked 2026-12-27:

- `io_uring/io-wq.c` at tags `v6.8`, `v6.17`, `v7.0`
- `io_uring/register.c`, `include/trace/events/io_uring.h` at `v7.0`
- `kernel/sched/core.c`, `kernel/sched/syscalls.c`, `kernel/fork.c` at `v7.0`
- Commit patches `0b2b066f8a85`, `9d83e1f05c98`, `cd4ea81be3eb`
- Host: `/proc/version`, `/boot/config-7.0.0-56-generic`, live liburing affinity
  probe
