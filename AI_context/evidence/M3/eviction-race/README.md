# M3: RemTask() waited for ever for a task marked while it switched away

Date: 2026-12-21. AROS branch `claude/hosted-smp-m3`.
- Fix: `c927d5e812` "kernel: complete the eviction of a task marked while it
  switched away" (patch 0067).
- Kind: **contract fix in shared code** (`rom/kernel`, the x86 scheduler
  shared by hosted and native pc).

## Symptom

During the M3 qualification on the frozen `artifacts-m3`, 4 boots in about
45 timed out. Each was a different scenario: `pair` without load,
SMP-Proc, SMP-IrqChurn, and D11 run 2. All four stopped at the same point,
right after `PASS: Exec SMP affinity…`, inside the guest-up check
`check_every_cpu`, which:
1. starts a task pinned to each CPU;
2. lets every task reach `Wait(0)`;
3. removes the tasks with `RemTask()` from CPU 0.

That check runs before every other test of a boot, which is why the hang
showed up in unrelated tests. The check's own waits are bounded and print
a FAIL, and none was printed, so the system hung, not the test.

## Captured state

`experiments/catch-hang.sh`, a diagnostic that preloads `ptracer.so`, ran the
checks repeatedly. It caught the hang in boot 11 of `pair` (CPUs 0,1). The 25
boots in lane 4-7 did not hang. Files: `gdb-threads.txt`, `cpu0-stack.bin`,
`cpu1-stack.bin`, `serial.log`, `positive.log`, `catch-hang-summary.txt`.
The kernel `.text` was at 0x5041c000 (the "Entering kernel at" line).

| thread | where |
|---|---|
| CPU 0 (boot thread) | rip 0x5042edeb = `Exec_48_RemTask+0x3ab`: the loop `while (tc_State != TS_INVALID)`, `objdump -dr` lines 12de0-12df3, with `KrnScheduleCPU()` every 2^20 spins; r13 = the task |
| CPU 1 (worker) | in libc: rt_sigsuspend, `rsi` = 8 = the sigset size. The hosted idle loop: the CPU runs no task |

So CPU 1 had let go of the task, and nothing had made it TS_INVALID.

## Cause

The eviction contract of f70ea3aa5e (Nick Andrews, "exec, kernel, task:
close the SMP gaps…") is: "RemTask() of a task running on another CPU: the
task is marked and its CPU evicts it at interrupt exit or syscall entry;
the caller waits for that."

1. **CPU 1.** The task calls `Wait(0)`. The hosted `core_SysCall()` (and the
   native one) first calls `core_EvictTask()`. The task is still TS_RUN and
   not marked, so nothing happens.
2. **CPU 0.** `RemTask()` → `Exec_X86RescheduleTask(task, TS_REMOVED)`
   takes the TaskRunning lock, sees TS_RUN on another CPU, sets
   `iet_Evict` and TS_REMOVED, and leaves the task on TaskRunning
   (exec_x86_resched.inc). `RemTask()` then spins until TS_INVALID
   (remtask.c).
3. **CPU 1.** The syscall goes on: `switch (tc_State)` reads TS_REMOVED,
   then `cpu_Switch()` → `core_Switch()`. That function takes the
   TaskRunning lock, takes the task off the list, turns TS_REMOVED into
   TS_TOMBSTONED ("the task is on no list any more") and returns. CPU 1
   dispatches something else or goes idle.
4. Only `core_EvictTask()` published TS_INVALID for a marked task, and only
   when the CPU was about to return to it. The CPU never returns, so
   `RemTask()` waits for ever.

The same window exists through the interrupt exit:
`core_ExitInterrupt()` → `core_Schedule()` → `cpu_Switch()` after
`core_EvictTask()` has checked.

**Origin.** Upstream (f70ea3aa5e), in the shared x86 scheduler and
`rom/kernel/kernel_intr.c`. Our 741bb2a4e8 only moved `core_EvictTask()`
into `kernel_evict.inc` for hosted. The window is about the order of
events across two CPUs, not something specific to hosted.

## Fix

`core_Switch()` (`kernel_x86_scheduler.inc`) decides under the TaskRunning
lock whether the task it tombstones carries the mark:
`evicted = CORE_TASK_EVICTION_PENDING(task)` when the state is TS_REMOVED.
If so, its last step, after every other read of the task, completes the
eviction.

The completion steps are the ones `core_EvictTask()` already took. They
move unchanged into one helper, `core_EvictComplete()` in the new
`kernel_evict.h`, which both paths call:
1. `TDNESTCOUNT_SET(-1)`: the CPU's Forbid() count was the task's;
2. `FLAG_SCHEDEVICT_SET`: the scheduler does not look at the task again;
3. `tc_State = TS_INVALID` with release order, last.

`core_EvictTask()` now calls the helper only if `FLAG_SCHEDEVICT` is still
clear after its `cpu_Switch()`.

## The owner's checklist

- **TS_INVALID only when the task can be removed safely.**
  - It is published after `core_Switch()` has taken the task off
    TaskRunning, under the lock, and after `cpu_Switch()` has saved the
    context (hosted: `SAVEREGS` and the CPU time; pc: the FPU and AVX
    state).
  - It is the last statement of `core_Switch()`. `core_Switch()` is the
    last call of `cpu_Switch()` on both x86 ports.
  - The CPU then runs on its own stack, in its own frame (`regs`); it is in
    kernel context as `core_EvictTask()` requires.
- **No access after the possible free.**
  - After the store, `core_Switch()` returns. Nothing in it reads the task
    after the store: the migration notice and `showAlert` come before it
    and do not apply to a tombstoned task.
  - `cpu_Dispatch()` then does not reuse the outgoing task:
    `FLAG_SCHEDEVICT`, and hosted `KRN_SCHED_NO_REUSE_OUTGOING`.
  - In `core_EvictTask()`, the test after `cpu_Switch()` reads only the
    CPU-local flag, not the task. Before the change it wrote `tc_State`
    there. Now, when `core_Switch()` has already published, it writes
    nothing, so there is no write into a task that may be freed.
- **Memory order.**
  - TS_INVALID is a release store. `RemTask()` reads it with an acquire
    load.
  - Every write this CPU made to the task (list unlink, TS_TOMBSTONED, the
    saved context) comes before it in program order, so the remover sees
    them before it frees.
  - The same order as `core_EvictTask()` before the change; no x86-only
    assumption.
- **Done once.**
  - `core_EvictTask()` returns at once if `FLAG_SCHEDEVICT` is set, so the
    flag is clear when it calls `cpu_Switch()`.
  - If `core_Switch()` completes the eviction, it sets the flag and
    `core_EvictTask()` does nothing more. Otherwise (the other ports'
    `core_Switch()`) `core_EvictTask()` does it as before.
  - In `core_Switch()` the decision is taken once per switch, under the
    lock. The flag stays set until `core_Dispatch()` dispatches a new
    task.
- **Normal Wait, Signal, reschedule and remote removal paths are
  preserved.**
  - `evicted` can be true only for a task in TS_REMOVED that carries
    `iet_Evict`.
  - A self-removing task is never marked: `Exec_X86RescheduleTask()` sets
    the mark only for `reschTask != GET_THIS_TASK`, and that task goes
    straight to TS_TOMBSTONED.
  - A task removed from TaskReady or TaskWait is never TS_RUN on a CPU,
    so it is never marked.
  - Every other state takes the unchanged code. No lock is added, and no
    critical section changes.
- **One copy of the logic.** `core_EvictComplete()` holds it. The halted-CPU
  path (`core_HaltCPU()`) keeps its own version: it is a different case
  (no switch, try-lock only) and was not changed.

## Results

| kernel | test | result |
|---|---|---|
| `artifacts-m3` (before) | M3 qualification, `check_every_cpu` on each boot | 4 hangs in about 45 boots |
| `artifacts-m3` (before) | `catch-hang.sh`, guest-up repeatedly | pair: hung in boot 11 (captured); 4 CPUs: 25 boots without a hang |
| `artifacts-m3` (before) | `guest-remwait` (3000 removals per boot, delay swept), 2 and 4 CPUs | **4 hung of 4** (`neg-pair.txt`, `neg-lane4.txt`): three inside remwait, one already in the guest-up check |
| `artifacts-m3r` (with `c927d5e812`) | same | **6 PASS of 6**, 18 000 `RemTask()` calls returned (`fix-pair.txt`, `fix-lane4.txt`) |
| `artifacts-m3r` | M3 complement | see the M3 report |

UP kernel built from the M3 tree with the fix: `37a5e11fa67cb97b`, bit for bit
the C2 UP kernel.

## Validation and analysis

- **Hosted x86_64.** Reproduced, captured, fixed, and tested with the
  negative control.
- **Native pc (x86_64-pc).** Same shared `core_Switch()`, `core_SysCall()`
  and `core_ExitInterrupt()`; by reading, the window exists there too
  (SC_SWITCH entered just before the mark).
  - Not reproduced and not built: there is no pc build here.
  - The fix changes the shared file the pc port compiles; that compilation
    still has to be checked.
- **arm, aarch64, riscv.** They have their own `core_Switch()`. They are
  not changed and not analysed further (owner: no scope widening). The
  `core_EvictTask()` change leaves their behaviour unchanged: the flag is
  clear after their `cpu_Switch()`, so the helper runs as the old code did.
