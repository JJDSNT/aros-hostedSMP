# M3: SMP-SoftInt hang, a TaskReady/TaskRunning lock inversion

Date: 2026-12-21. AROS branch `claude/hosted-smp-m3`.
Fix: `5009a601f8` (0066; `48a4324c4b` before a message-only rebase) "hosted: change task states in supervisor mode, as the
native system call does".

## Symptom

The upstream test SMP-SoftInt hangs in part 4. In part 4, VBlank and soft
interrupts signal tasks, and two tasks on every CPU wake each other. The
serial log stops after "part 4: Ns" and the run times out.

| kernel | CPUs | result |
|---|---|---|
| candidate-m3 before the fix (with the CanServe fix 08b9c7e51b (0065; f125516b84 before a message-only rebase)) | 8 | 1 hung of 1 (suite-full8) |
| same | 4 (taskset 0-3) | 3 hung of 3 |
| measurement kernel without the CanServe fix | 4 (taskset 4-7) | 2 hung of 3 |
| candidate-m3 with 5009a601f8 (0066; 48a4324c4b before a message-only rebase) | 4 + 4 (two lanes) | 6 PASS of 6 (28 PASS, 0 FAIL each) |
| same | 8 | 2 PASS of 2, plus SigRace, MultiWake, Stress and RemRun ok |

The hang predates the CanServe fix: it also happens on the kernel that does
not have that fix. The C2 two-CPU runs never showed it.

## Captured state

A hung run was taken under gdb. Binaries: `binaries.sha256`, the candidate
before the fix. `ptracer.c` is a diagnostic-only LD_PRELOAD that lets a
debugger attach (Yama ptrace_scope=1). It is not part of the product.

There were four vCPU threads. The kernel `.text` was loaded at 0x40d9b000.
`SysBase` (IntExecBase) was at 0x41f818f0.

- `TaskRunningSpinLock` = SysBase+0x1700 = 0x41f82ff0
- `TaskReadySpinLock` = SysBase+0x1840 = 0x41f83130

The offsets come from `core_Dispatch()`, which takes +0x1700 and then +0x1840
(kernel_x86_scheduler.inc lines 394-396).

| lock | word | s_Owner |
|---|---|---|
| TaskRunningSpinLock | 0x08000000 (write held) | NULL (taken in supervisor mode) |
| TaskReadySpinLock | 0x08000000 (write held) | 0x4201f2c0 = task "input.device" |

| thread (CPU) | context | holds | waits for | where |
|---|---|---|---|---|
| LWP …785 (CPU 0, boot) | task input.device, Disable() | TaskReady (write) | TaskRunning (read) | `Signal` → `Exec_HostedRescheduleTask` → `Exec_X86RescheduleTask` → `KrnSpinLock(TaskReady, WRITE)` won → `SetTaskPri(me, old_pri)` → `ObtainLock(TaskRunning, READ)` |
| CPU 2 | signal frame, supervisor | TaskRunning (write) | TaskReady (write) | `cpu_Dispatch` → `core_Dispatch` (hosted_x86_dispatch+0x7f) |
| CPU 1 | signal frame, supervisor | — | TaskRunning | `core_Dispatch` (hosted_x86_dispatch+0x5e) |
| CPU 3 | syscall, supervisor | — | TaskRunning | `core_SysCall` → `cpu_Switch` → `core_Switch` (hosted_x86_switch+0xe9) |

Files: `gdb-threads.txt`, `gdb-registers-stacks.txt`, `gdb-spin-loop.txt`,
`cpu0-frames.txt`, `cpu0-stack-0x42037000.bin` and `serial.log`. The call
sites in `cpu0-frames.txt` were checked against `objdump -dr` of the
kernel's relocations:
- `call *-0x190(SysBase)` is LVO 50, SetTaskPri;
- `lea 0x1700(SysBase)` followed by `call *0x40(ExecLockBase)` is ObtainLock on TaskRunning.

## The cycle

1. CPU 0, task input.device (pri 20), calls `Signal()`, which calls
   `Exec_HostedRescheduleTask(task, TS_READY)`. This runs as a task inside
   `Disable()`.
2. `Exec_X86RescheduleTask()` takes the from and to locks in the scheduler's
   order. For TS_WAIT → TS_READY that is TaskReady, then TaskWait.
3. TaskReady was held by a lower-priority owner. `KrnSpinLock()` saw a task
   caller (`krnSpinIsSuper()` FALSE), so it lowered the caller's priority to
   the owner's while it waited (spinlock.c, "come down to its priority").
4. Once it had the lock, `KrnSpinLock()` restored the priority with
   `SetTaskPri(me, old_pri)` **while holding TaskReady**.
5. `SetTaskPri()` of a running task takes TaskRunningSpinLock in read mode
   (settaskpri.c).
6. CPU 2's `core_Dispatch()` holds TaskRunning and waits for TaskReady.

The order is TaskRunning → TaskReady in the scheduler, and TaskReady →
TaskRunning on CPU 0. This is an ABBA deadlock. Every other CPU then waits
for TaskRunning.

## Answers to the review questions

- **Did a signal handler interrupt a CPU that held a lock its handler
  needs?** No.
  - CPU 0 holds TaskReady as a task inside `Disable()`, with the hosted
    signals blocked, so no handler runs on it.
  - CPUs 1-3 are in supervisor frames (dispatch, syscall). CPU 2 took
    TaskRunning in its own frame and is waiting for TaskReady, not for a
    lock held by its own interrupted context.
- **SetTaskPri() and the M2 finding.**
  - M2 and C2 recorded that `SetTaskPri()` reads the affinity mask without
    a lock (a tick-late priority effect). That finding plays no part here.
  - Here `SetTaskPri()` only takes part as the priority restore that
    `KrnSpinLock()` calls, and through the lock it takes.
- **Upstream or hosted adaptation.** The hosted adaptation causes it.
  - The lock order and `KrnSpinLock()`'s priority handling are the
    maintainer's (21200a1a87, 92da7164c6).
  - On the native x86 port the state change is the `SC_X86RESCHEDTASK`
    system call (arch/all-pc/kernel/x86_syscalls.h). It runs in supervisor
    mode, so `KrnSpinLock()` records no owner and never calls
    `SetTaskPri()` there. aarch64, arm and riscv use `core_SysCallReschedTask`
    in the same way.
  - Our hosted port (48cdb5eaa9, M2) runs the same code as a task inside
    `Disable()`. That is the path that broke the contract.
- **Shared Exec code or hosted interrupt delivery.** Neither.
  - Delivery is not at fault: no handler interrupted a lock holder.
  - The cause is the execution context of the hosted state change: task
    mode where native code runs in supervisor mode.

## Fix and its classification

`Exec_HostedRescheduleTask()` stays inside `Disable()` and marks the CPU as
in supervisor mode around `Exec_X86RescheduleTask()`. It uses two kernel
helpers that only do `SUPERVISOR_ENTER`/`SUPERVISOR_LEAVE`, the same count
that `krnSpinIsSuper()` reads. The locks are then taken exactly as the native
system call takes them.

The fix adds:
- no new lock;
- no larger critical section, since the code already ran inside `Disable()`;
- no change to the shared lock order or to `KrnSpinLock()`.

Kind: **platform adaptation**, the hosted counterpart of the native system
call.

The CanServe fix (08b9c7e51b (0065; f125516b84 before a message-only rebase)) is kept. It is unrelated: the hang also
happens without it.

## A related shared-code exposure (static analysis only, not tested)

`KrnSpinLock()` calls `SetTaskPri()` while it holds the lock it has just
won. `SetTaskPri()` itself takes a task-list lock (TaskRunning, TaskWait or
TaskReady). If a task-mode write lock that the scheduler orders after
TaskRunning is won after a priority drop, the restore takes TaskRunning
second. That inverts the order on any port.

One such path exists in shared code. `SetTaskPri()` of a ready task:
1. takes TaskReady with `EXEC_LOCK_WRITE` (ExecLock, task mode, inside
   `Disable()`);
2. if it had to wait and lower its priority, the nested `SetTaskPri()` of
   itself (TS_RUN) takes TaskRunning while it holds TaskReady.

This is by reading only. No test has shown it on hosted or native, and the
M3 fix does not change it. It is recorded for the upstream discussion and
left out of M3 scope.

## Reproduction

```sh
# negative control (expected to hang in part 4) and test of the fix
AROS_HOSTEDSMP_RUN_ROOT=~/aros-hostedsmp-runs-claude taskset -c 0-3 \
  bash experiments/run-smp-suite.sh --bootstrap <AROSBootstrap> --kernel <kernel-smp> \
  --tests <artifacts-c2/smp-tests> --guest-layer <layers/smp-0060-tcp> \
  --timeout 120 --log <log> SMP-SoftInt SMP-SoftInt SMP-SoftInt
```
