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

**G3: a start under the old mask.** Another CPU takes the ready task under
the old mask while the writer still reads it as ready. The writer asked
only the new mask's CPUs, so the CPU that started it was not told. Found
2026-12-21 by reading; `guest-affmove` covers it but does not count it
apart from G1.

**Origin.** G1 and G3 were there before this series: the original
`SetTaskAffinity()` (0a562d1363) asked for a reschedule only when it saw
the task running on an excluded CPU. On native, whose contract is that a
running task moves at the CPU's next scheduling point, G3 is a delay. G2 is
ours: the exclusion check came with 0045 and its try-lock with 0048.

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
3. **The mask changes under TaskReady's lock.** Implemented, tested and
   **rejected**; see "The rejected TaskReady variant" below.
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

## The rejected TaskReady variant

`drafts/d4-rejected-readylock-variant.diff`. `SetTaskAffinity()` took
`TaskReadySpinLock` inside `iet_TaskLock`, around the rewrite and the read
of the state; the schedulers' checks and the wake-up's comparison ran
under the same lock.

- **Advantages.** The argument is plain mutual exclusion: a scheduler
  decides wholly before or wholly after the change. No reader under that
  lock sees a partial mask. No fence to reason about, on any port. All
  four schedulers scan under that lock already.
- **Results.** One boot of `guest-affmove`: worst 92 and 382 us, none
  late. Checkpoint 5/5 SMP, 5/5 UP, fallback, one CPU, 4/4 D5, upstream
  suite as before (`logs/m2f-checkpoint-variant-A.txt`). It was not
  rejected for a failure.
- **Why not.** The original design says the mask is under `iet_TaskLock`
  (21200a1a87) and that the scheduler reads it without that lock
  (0a562d1363). The variant gives the mask a second, global owner and
  makes a task.resource call hold a lock that every dispatch on every CPU
  needs, which costs more with more CPUs. It also leaves `Signal()`'s
  unlocked read, so the wake-up comparison is needed anyway. The defect
  can be fixed inside the original design, so that is not justified.

## Argument for 0060

### Protocol

    SetTaskAffinity()               a CPU that makes the task ready
    lock iet_TaskLock               (holds the run list lock)
      write mask                    write state = TS_READY
      full fence                    full fence
      read state                    read mask, compare with own CPU
    unlock                          excluded: ask the other CPUs
    ask CPUs by the state read

`iet_TaskLock` protects the mask against other writers and the child that
inherits it, as before. Lock-free readers rely on the order, not on luck:
with both fences, C11 forbids that the writer misses TS_READY *and* the
other CPU misses the new mask. This is a property of the language's fence,
not of x86. On x86 the same code would fail without the fences too, as
x86 lets a load pass an earlier store.

### Each invariant

- **G1, a stranded wake-up.** State read as waiting: the CPU that makes
  the task ready later reads the new mask and asks the others if it is
  excluded. State read as ready: every CPU is asked, after the mask is
  written. No third case.
- **G3, a start under the old mask.** State read as TS_RUN: the CPU number
  was written before it (release, acquire), and that CPU is asked. Read as
  ready: every CPU is asked, that one included.
- **G2, a lost exclusion.** The request is a sequentially consistent
  update of the target's pending word, after the mask is written; the
  target takes it with another one before it reads the mask, so it reads
  the new mask. A request cannot be dropped: a bit already pending is
  taken later, and the update then happened before that. The check has no
  try-lock. If the one-CPU mask for the source cannot be allocated, every
  CPU is asked (the request was silently lost before).

### Concurrent readers without `iet_TaskLock`

| Reader | A cleared or old mask leads to | Caught by |
|---|---|---|
| `Signal()` choosing a CPU | the wake-up on a wrong CPU | comparison after TS_READY |
| ready scan in `core_Dispatch()` | task skipped, or started on an excluded CPU | request to every CPU |
| ready scan in `core_Schedule()` | no preemption now | same request |
| exclusion check | a needless switch | the task is ready then: first case |
| migration check in `core_Switch()` | needless or no notification | read after TS_READY and the fence |
| `NewAddTask()` | as `Signal()` | same comparison |
| `SetTaskPri()` | request to a wrong CPU | **not caught**: a priority change can take effect a tick late; not an affinity invariant |

A mask pointer is published with a release store after its contents, and
is freed only with its task.

### Checked, not only argued

`experiments/affinity-ordering-model.py` enumerates every execution of
these races under RC11, the repaired C11 model. It is weaker than x86-TSO
and has published compilation schemes for ARMv7, ARMv8, RISC-V and
PowerPC. In all 5 cases the bad outcome is unreachable; all 6 controls,
each with one ordering step dropped, reach it
(`logs/m2f-d4-ordering-model.txt`). Limits: it checks the protocol, not
the compiled kernel; it assumes that an aligned mask word, pointer or
`tc_State` is read and written whole, as the existing Exec code does.

### By architecture

| Port | Writer | Comparison when made ready | Status |
|---|---|---|---|
| hosted x86_64 | 0060 | yes | tested |
| native x86 (pc) | 0060 | yes for wake-ups; it has no exclusion or migration hook, as before | syntax check only |
| aarch64, arm, riscv | 0060 | **no**: own `core_ReschedTask()` | **G1 stays open there**, as before this series |
| UP and m68k | not compiled | not compiled | unchanged |

On arm, aarch64 and riscv nothing gets worse: they get at least the
requests they got. Their G1 is an upstream defect found by reading. The
fix is the same fence and comparison in each `core_ReschedTask()` and
`core_Switch()`; it is proposed for upstream discussion and not applied,
as it cannot be tested here. Whether a periodic tick bounds it on every
CPU of those ports was **not** established (pc has a LAPIC heartbeat).

## Tests

- `guest-m2` "no wake-up stranded by an in-place affinity rewrite": W/X
  ping-pong on CPU 1 while CPU 0 rewrites W's mask 3000 times. It counts
  ping-pongs that stop for a whole detection window after a rewrite.
- `experiments/guest-affmove.c`: `Signal()` on one CPU against a real
  move by the other, 12000 rounds each way, and a move of a task that
  spends its time in its own task lock. Time from the later call to the
  task running on its new CPU. Before 0060: 80 to 90 ms at worst, several
  hundred late per run. After: 0.81 ms at worst in the boots on record, none late.
