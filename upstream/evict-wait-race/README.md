# Upstream candidate: RemTask() of a task that is entering Wait() on another CPU

**Status:** prepared, **not submitted**. The definitive preparation and any
submission come after the hosted SMP work, when the owner decides, with
the whole series, which fixes go upstream independently (2026-12-21). No
PR and no contact with the maintainer without the owner's authorisation.

This change does not depend on the hosted SMP series. The project carries the
same fix, in hosted form, as patch `0067` in `patches/aros/`.

## Files

| File | What |
|---|---|
| `0001-kernel-complete-the-eviction-of-a-task-marked-while-.patch` | The change, against upstream `aros-development-team/AROS` (made on 4bdb4827f9; the three files it touches are unchanged up to master `96c1c64e2e`, 2026-12-21) |
| `guest-remwait.c` | Reproduction. It uses public Exec and kernel.resource calls only (`NewCreateTask` with `TASKTAG_AFFINITY`, `KrnAllocCPUMask`, `KrnGetCPUMask`, `KrnGetCPUCount`, `Wait`, `RemTask`), so it runs on any SMP port |

## The defect

The eviction contract comes from f70ea3aa5e (Nick Andrews, 2026-11-25,
"close the SMP gaps"): "RemTask() of a task running on another CPU: the
task is marked and its CPU evicts it at interrupt exit or syscall entry;
the caller waits for that."

`core_EvictTask()` (rom/kernel/kernel_intr.c) is what publishes TS_INVALID,
and it runs only on the way into the kernel (`core_SysCall()`) and on the
way back to the task (`core_ExitInterrupt()`). The race:

1. **CPU B.** The task calls `Wait()`. `core_SysCall()` → `core_EvictTask()`:
   the task is TS_RUN and not marked, so nothing happens.
2. **CPU A.** `RemTask()` marks it: `iet_Evict`, TS_REMOVED, left on
   TaskRunning, under the TaskRunning lock. It then spins until TS_INVALID.
3. **CPU B.** `SC_SWITCH` → `cpu_Switch()` → `core_Switch()` (pc:
   arch/all-pc/kernel/kernel_scheduler.c). Under the TaskRunning lock it
   takes the task off TaskRunning and turns TS_REMOVED into TS_TOMBSTONED.
   CPU B dispatches another task. It never returns to this one, so
   `core_EvictTask()` never sees it.
4. **CPU A** waits for ever, in `remtask.c`
   `while (tc_State != TS_INVALID)`.

The same window is open on the interrupt path: `core_ExitInterrupt()`
calls `core_EvictTask()` first, then `core_Schedule()` and
`cpu_Switch()`.

## The fix

`core_Switch()` decides under the TaskRunning lock whether the task it
tombstones is marked, and in that case completes the eviction as its last
statement. The completion steps are the ones `core_EvictTask()` already
took, moved unchanged into `core_EvictComplete()` in the new
`rom/kernel/kernel_evict.h`:
1. the Forbid() count is dropped;
2. `FLAG_SCHEDEVICT` is set;
3. TS_INVALID is stored with release order, last.

`core_EvictTask()` calls the helper only if `FLAG_SCHEDEVICT` is still
clear after its `cpu_Switch()`.

What the fix guarantees:
- **TS_INVALID only once the task is safe to free.** It is published after:
  - the unlink, done under the lock;
  - the context save in `cpu_Switch()`;
  - every later read of the task in `core_Switch()`.

  `core_Switch()` is the last call of `cpu_Switch()`.
- **No access after the store.** `cpu_Dispatch()` does not reuse the
  outgoing task (`FLAG_SCHEDEVICT`). After its `cpu_Switch()`,
  `core_EvictTask()` reads only the CPU-local flag; the old code wrote
  `tc_State` at that point.
- **Memory order.** Release on TS_INVALID, acquire in `RemTask()`: the same
  pairing as before.
- **Done once.** The flag is clear when `core_EvictTask()` starts and is set
  by the helper. The flag stays set until `core_Dispatch()` takes a new task.
- **Nothing else changes.** Only a task in TS_REMOVED that carries
  `iet_Evict` takes the new path. A self-removing task is never marked
  (`reschTask != GET_THIS_TASK`). No lock is added and no critical section
  changes.

Kind: a contract fix that restores the f70ea3aa5e contract. The
architecture is unchanged.

## Evidence: what was tested and what was only read

| Where | Status |
|---|---|
| Linux hosted x86_64 SMP (this project) | **Reproduced and fixed.** Hung in 4 of about 45 qualification boots. One hang was captured under gdb: the boot CPU in `RemTask()`'s wait for TS_INVALID, the other CPU idle. `guest-remwait` (3000 removals per boot, removal moment swept): **4 of 4 boots hung** without the fix, **6 of 6 passed** with it (2 and 4 CPUs), plus the project's M3 requalification. Evidence: `AI_context/evidence/M3/eviction-race/`. |
| Native pc x86_64 SMP | **By reading only.** The same `core_SysCall()`, `core_ExitInterrupt()` and `core_Switch()` logic. Not compiled with the patch yet and **not run on hardware or in an emulator** (deferred, below). |
| arm, aarch64, riscv | They have their own `core_Switch()`. Not changed and not analysed. With the patch, their `core_EvictTask()` behaves as before. |

The hosted fix (project patch 0067) has the same logic. It lives in the
x86 scheduler file the hosted series shares with pc
(`rom/kernel/kernel_x86_scheduler.inc`) and in `kernel_evict.inc`. This
upstream form touches the pc scheduler and `kernel_intr.c` directly.

## Native pc-x86_64 SMP: compile and run (deferred by the owner)

Deferred to the upstream preparation after the hosted SMP work (owner,
2026-12-21). A first compile attempt was stopped before the kernel was
built, and its temporary tree and build were removed; nothing was
concluded from it. When resumed:

- configure a clean upstream export plus this patch with
  `--target=pc-x86_64 --enable-target-variant=smp` and the hosted x86_64
  pair's toolchain (the configure step succeeded), build
  `kernel-kernel-pc-x86_64` (and the rest of the boot image for a run);
- run `guest-remwait` (and the upstream SMP-RemRun) on the native SMP
  build under QEMU, with KVM or TCG, several CPUs, without and then with
  the patch, as the negative and positive controls.

Until then the native case stays **identified by reading only**.

## Before submitting (owner)

- Owner's approval; no contact with the maintainer before that.
- Whether to propose `guest-remwait` as an upstream test
  (`developer/debug/test/smp/`, in the SMP-* style) along with the fix.
