# D4: read and write paths of a task's affinity mask

Status: **fix implemented (0060), closure submitted to the owner**. Analysis by Claude, 2026-12-20, at `f3d4d75fe5`
(patch 0049). The owner's rule: D4 stays open until every read and write
path is shown to preserve the required invariants. Fences and try-locks
alone are not proof.

## Required invariants

- **I1 (safety)**: once `SetTaskAffinity()` has returned, the task is not
  dispatched on a CPU outside its new mask, and a running task outside it
  is asked to leave.
- **I2 (liveness)**: a ready task whose mask names an online CPU is
  eventually dispatched, and the delay is bounded by a scheduling tick, as
  on a CPU with a periodic timer.
- **I3 (memory)**: no path reads a mask after it may have been freed.

## Writers

| Path | When | Protection |
|---|---|---|
| `PrepareContext()` (`TASKTAG_AFFINITY`), `exec_util.c` ETask init | Before the task is published | None needed: the task is unpublished |
| `Exec_AllocTaskCPUMask()`, `Exec_X86AssignBootMask()`, `smp_exec.c` | Boot and bootstrap tasks, before publication | Same |
| `SetTaskAffinity()` | Any time | `Disable()` + `iet_TaskLock` (write). The mask is rewritten **in place**: `KrnClearCPUMask()`, then one `KrnGetCPUMask()` per CPU. A first mask is published by a pointer store. |
| ETask cleanup (`exec_util.c:339`) | Task freed | After removal; I3 rests on the task's own lifetime |

The in-place rewrite is the only writer that races with readers. Between
the clear and the last set, a lock-free reader can see an empty or
partial mask.

## Readers

| Path | Lock | Effect of a partial mask | Covered by |
|---|---|---|---|
| `core_Dispatch()` ready scan | none on the mask | skips an eligible task | Writer reads the state after a fence and asks the new mask's CPUs to reschedule if the task is ready (0047) |
| `core_Schedule()` ready scan | none | may not preempt for an eligible task | Same as above |
| `core_Schedule()` exclusion check (`KRN_SCHED_LEAVE_EXCLUDED_CPU`) | try-lock `iet_TaskLock` | none when the lock is had; skipped when busy | The writer asks the source CPU again (0047). **Gap G2** below. |
| `core_Switch()` migration notification | none; TaskRunning lock held | spurious or missing notification | Notification is a broadcast; a missing one is the gap of the dispatch scan |
| `Signal()` local test (`signal.c:223`) and target choice (`signal_Forward()`, `signal.c:94`) | none | the wake-up is sent to CPU 0 (first CPU of an empty mask) or handled locally, then the task becomes ready on a CPU that cannot run it, with only a local reschedule | **Gap G1** below |
| `NewAddTask()` | none | as for the dispatch scan; it kicks the task's mask afterwards | Reads the mask after publication; same gap as G1 if the mask is empty at that instant |
| `SetTaskPri()` remote request | task list lock; pointer used after release | request to the wrong CPUs | Only priority; the scheduling tick covers it where one exists |
| `QueryTaskTagList()` | none | the caller sees a partial mask | Informational; not a scheduling invariant |
| hosted `kernel.c` diagnostics | bootstrap only | none | not concurrent |

## Gaps

**G1: a stranded wake-up after a Signal() during the rewrite.**
Task W is pinned to CPU 1 and waits. Task X on CPU 1 signals W while CPU
0 rewrites W's mask to the same value. X reads an empty mask, so
`signal_Forward()` sends the wake-up to CPU 0. X then waits and CPU 1
goes idle before CPU 0 handles the call. CPU 0 makes W ready and
reschedules only itself. The writer already read W as waiting and sent
no request. On native x86 the idle CPU's local APIC tick picks W up at
the next tick. On hosted, the idle secondary sleeps in `sigsuspend()`
with no timer (its quantum timer is one-shot, armed at dispatch and
measured in thread CPU time), so W can stay ready until something else
wakes CPU 1. This violates I2 on hosted.

**G2: an exclusion decision lost to a busy lock.** The running task holds
its own `iet_TaskLock` (for example in `AllocSignal()`) when the
writer's request reaches its CPU. The try-lock fails and the task stays.
On CPU 0 the periodic tick retries. On the hosted secondary, a running
task with nothing else ready gets no further timer interrupt after its
one-shot quantum, so the retry depends on other events. This violates
I1's "asked to leave" on hosted until such an event.

Both gaps come from two facts: the in-place rewrite, which is generic,
and the hosted secondary having no periodic tick, which is
hosted-specific.

## Directions

1. **Hosted platform (0051, done):** a wall-clock slice and an idle tick on
   the secondary bound G1 and G2 by one slice (80 ms). A mitigation.
2. **An atomic mask update** (a kernel call that writes each word once, or
   a generation counter), as first proposed here. **Rejected 2026-12-21:
   it does not close G1.** A waker that reads the whole *old* mask strands
   the task just as well: it makes the task ready on a CPU the new mask
   excludes, after the writer saw it waiting. The defect is not that the
   mask is read half written, but that nobody compares it with the CPU
   again once the task is ready. It would also add kernel.resource API.
3. **The mask changes under TaskReady's lock.** Implemented and tested,
   then **withdrawn**: it works, but changes a decision of the original
   design. 21200a1a87 says "the affinity mask is under iet_TaskLock", and
   0a562d1363 that the scheduler reads it without its lock and it is
   rewritten in place. It would also add a user of a global lock, which
   costs more with more CPUs. Kept in
   `drafts/d4-rejected-readylock-variant.diff`.
4. **Order the accesses, keep the design (patch 0060, chosen).** The lock
   and the in-place rewrite stay. The writer writes the mask, then reads
   the state; whoever makes a task ready writes the state, then compares
   its CPU with the mask. A full fence on both sides.

## Classification

0060 corrects a violated contract; it changes no architectural decision.
The contract is in 21200a1a87: a `Signal()` for a task "that this CPU may
not run, is sent to a CPU that owns the task and carried out there". It
could be carried out on a CPU that no longer may run the task.

Effect on native SMP: one fence and one mask test per wake-up, inside the
section that holds the run list locks already; `SetTaskAffinity()` on a
ready task asks every CPU to reschedule instead of the new mask's. No new
lock, API or layout. The cost on native hardware is **not measured**.

## Argument for 0060

With a full fence between each side's write and read, at least one side
sees the other's write.

- **Becoming ready** (wake-up, unspin, new task, switched out). If the
  writer read the state too early to see TS_READY, that CPU sees the whole
  new mask, and asks the others if it is excluded. If it saw a partial or
  old mask, the writer sees TS_READY and asks every CPU.
- **Dispatch under the old mask** (gap G3). The writer reads either TS_RUN,
  and asks the CPU whose number was written before it, or still TS_READY,
  and asks every CPU, the one that started the task included.
- **Leaving an excluded CPU.** The request is sent after the mask is
  written, and its handler reads the new mask. No try-lock to lose (G2).
  A mask read half written costs a needless switch, and the task is ready
  then, which is the first case.
- **Signal()** reads the mask without a lock to choose a CPU. A wrong
  choice is found by the first case. A mask is freed only with its task.

Remaining: `SetTaskPri()` sends its request by the mask, unlocked; a change
at the same instant can cost a priority change one tick.

Scope: the shared x86 files cover hosted and native x86. arm, aarch64 and
riscv get the `SetTaskAffinity()` half; their own `core_ReschedTask()` lacks the comparison, which
their periodic ticks bound. Native x86: syntax check only; no native port was run.

## Tests

- `guest-m2` "no wake-up stranded by an in-place affinity rewrite": W/X
  ping-pong on CPU 1 while CPU 0 rewrites W's mask 3000 times. It counts
  ping-pongs that stop for a whole detection window after a rewrite.
- `experiments/guest-affmove.c`: `Signal()` on one CPU against a real
  move by the other, 12000 rounds each way, and a move of a task that
  spends its time in its own task lock. Time from the later call to the
  task running on its new CPU. Before 0060: 80 to 90 ms at worst, several
  hundred late per run. After: 0.5 ms at worst in three boots, none late.
