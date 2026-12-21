# D4: read and write paths of a task's affinity mask

Status: **open**. Analysis by Claude, 2026-12-20, at `f3d4d75fe5`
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

1. **Hosted platform (no shared code):** give each hosted secondary a
   periodic scheduling tick, like the native local APIC timer, which also
   runs while the CPU is idle. G1 and G2 then become latency bounded by
   one tick, as on native. This belongs to the global timer item of
   milestone 2.
   **Done in 0051** with a wall-clock slice and an idle tick on the
   secondary: G1 and G2 are now bounded by one slice (80 ms).
2. **Generic (upstream proposal):** make the mask update atomic for
   readers. Options: a kernel call that writes each mask word once
   (readers test one CPU bit, so each sees the old or the new value), or
   a writer generation counter that readers check. Both change
   kernel.resource or IntETask and need upstream review.
3. Until (2) exists, D4 stays open. Item (1) bounds the consequence but
   does not remove the transient.

## Tests

- `guest-m2` "no wake-up stranded by an in-place affinity rewrite": W/X
  ping-pong on CPU 1 while CPU 0 rewrites W's mask 3000 times. It counts
  ping-pongs that stop for a whole detection window after a rewrite.
