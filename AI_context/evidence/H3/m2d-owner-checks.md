# M2 part D: the owner's checks before closing M2

Claude, 2026-12-21. Requested by the owner before M2 can be closed:
D9 node and callback lifecycle (re-entry, locks inside handlers, lock
order) and the same pattern in tap; D5 functional fallback versus error
exit, and no access to released resources by an abandoned thread; O1
local versus remote wake-up latency; the global timer's equivalence with
native SMP and its limitations; D4 kept open.

Outcome: the D9 review found a **deadlock introduced by 0053**, fixed by
**0054**; the D5 review found a **late kernel entry by an abandoned
thread** (timing-dependent, not observed), made impossible by **0055**;
tap has the D9 pattern among tasks (**D10**, open, owner decision). The
formal acceptance run at 0053 was stopped after 19 boots (19/19 PASS,
kept in `logs/m2d-acceptance-0053-interrupted.txt`) because the code it
qualified was going to change; it is to be rerun on the final code.

## D9: lifecycle of nodes and callbacks

### What 0053 did and why it could deadlock

0053 held the list's spinlock across the whole SIGIO walk, handlers
included. Facts that combine into a cycle:

- `Disable()` on hosted blocks every interrupt signal, the IPI signal
  included (`sig_int_mask`: all but the trap signals, SIGUSR1/2, SIGINT).
- `KrnSpinLock()` spins without serving IPIs.
- A handler may call `Signal()` (all in-tree handlers do). For a task of
  another CPU, `Signal()` queues an asynchronous call there, but
  `krnIPICallAlloc()` waits for a free entry when all 64 of the calling
  CPU's entries are still queued, and they come back only when the target
  CPU drains its queue.

So: CPU 0 in the walk holds the lock, a handler signals CPU 1 with the
pool exhausted and waits for CPU 1; CPU 1 is in AddInterrupt or
RemInterrupt, inside `Disable()`, spinning for the lock; it never drains.
Neither CPU goes on.

Reproduction (`guest-unixio`, second phase): a handler signals 80
distinct (task, bit) pairs on tasks pinned to CPU 1 while a CPU 1 task
adds and removes a node inside one `Disable()`:

| Layer | List race (phase 1) | Storm (phase 2) |
|---|---|---|
| 0051 (no lock) | FAIL, 1149 late calls | PASS, 80/80 |
| 0053 | PASS | **guest stopped, harness timeout (124)** |
| 0054, 3 runs | PASS, 0 late in 5.2 M calls | PASS, 80/80 each |
| 0054 with the wait in RemInterrupt removed (negative control), 2 runs | FAIL, 21717 and 19830 late calls | PASS |
| UP control | PASS | not applicable (one CPU) |

### 0054 design and its lifecycle argument

- The walk holds the lock only to step through the list, and records the
  node it is in (`intCurrent`) before releasing it to poll the descriptor
  and call the handler. Nothing that can wait runs under the lock.
- RemInterrupt, under `Disable()` and the lock, waits while the walk is in
  the node it removes, dropping the lock and re-enabling interrupts
  between attempts, so its CPU keeps draining IPIs.
- Contract kept: once RemInterrupt() returns, the node is off the list,
  the walk is not in it and cannot reach it again (the walk only reaches
  nodes through the list under the lock), so the owner may free it.

Lock order and re-entry:

| Question | Answer |
|---|---|
| Lock order | `Disable()` → `intLock`. `intLock` is a leaf: under it only list operations and the `intCurrent` update. No other lock is taken inside it, and it is never taken under another spinlock. |
| Handlers and locks | Handlers run without `intLock`. They may take what interrupt code may take (Exec's own spinlocks via `Signal()`); no order with `intLock` arises. |
| Re-entry of the walk | No nested walk: interrupt signals are blocked while a handler runs, and only the CPU that takes host device signals walks (`core_HostedDeviceSignals()`), so one `intCurrent` slot suffices. That assumption is stated in the code comment. |
| Handler adds an interrupt | Allowed: AddInterrupt takes the lock, which the walk does not hold then. |
| Handler removes an interrupt | Its own node: not allowed (RemInterrupt would wait for itself). Another node: works. No in-tree handler removes interrupts (`WaitIntHandler`, tap and eth `IOHandler`, parallel `parallelunit_io` only signal or read). |
| Caller inside its own `Disable()` | RemInterrupt's re-enable is then nested and has no effect. It waits only if the walk is in that very node, so a deadlock needs all three: removal of the node whose handler is running, that handler waiting on the caller's CPU (IPI pool exhausted), and an outer `Disable()`. No in-tree caller does this (tap, eth, parallel and `Hidd_UnixIO_Wait` call it outside `Disable()`). Recorded as a residual contract: do not remove an interrupt inside `Disable()` on SMP. |
| UP build | Bit-identical module (`01e31b083f43f4eb`). |

### tap: the same pattern among tasks (D10, open)

`arch/all-unix/devs/networks/tap` keeps its per-unit and per-opener lists
(`events`, `read_pending`, `trackers`, `mcast_ranges`, `openers`) under
`Disable()` only. They are changed by the tasks that call the device (any
CPU) and by the unit's I/O task (any CPU); its unixio handler only
signals. On SMP, `Disable()` does not exclude the other CPU, so list
corruption between, for example, `abort_io` on CPU 1 and the I/O task on
CPU 0 is possible. eth (`arch/all-unix/devs/networks/eth`) has the same
structure. Confirmed by reading only: tap is not in the pair's boot list,
and a reproduction needs a TAP interface, a shared host resource to be
registered. A fix must not hold a spinlock across `PutMsg()`/`ReplyMsg()`
(they can signal another CPU, the D9 cycle). tap is under active
development upstream (commits of 2026-11), so the fix needs coordination.
**Owner decision**: qualify and fix in M2, or record as a known
limitation of the network drivers on hosted SMP for C2/M3.

## D5: functional fallback versus error exit

| Outcome | When | Boot | Process exit | Log |
|---|---|---|---|---|
| Two CPUs | the secondary answers in time | continues on 2 CPUs | 0 | `Exec scheduler active on two online CPUs` |
| **Functional fallback, thread joined** | request withdrawn before taken, or secondary returned when asked | continues on 1 CPU | 0 | `secondary CPU unavailable; continuing with one online CPU`, `vCPU thread joined, its stack released` |
| **Functional fallback, thread abandoned** | thread held in the host past the 2 s bound | continues on 1 CPU | 0 | `vCPU thread held in the host, abandoned`; at exit either `cpu=1 joined` (it left meanwhile) or `cpu=1 not joined; the process exits with its thread held in the host` |
| Error: no safe continuation | the secondary took the bootstrap task and was not confirmed to give it back (`ONLINE_LOST`) | stops | failure | `secondary CPU kept its bootstrap task; cannot continue` |
| Error: shutdown | a non-abandoned worker does not leave within 10 s at exit, or the signal stacks cannot be restored | — | failure (`_exit`) | `vCPU worker did not stop; exiting without joining it` / `secondary shutdown failed` |

0055 corrects the exit message: before it, an abandoned thread still held
at exit was reported as `cpu=1 joined`.

### What an abandoned thread can still touch

| Resource | Released by the boot thread | Reachable by the abandoned thread? |
|---|---|---|
| Online bootstrap task and stack (kernel) | freed by `krn_DisposeBootstrapTask()` on `ONLINE_UNAVAILABLE` | no: only through `secondary_entry`, which needs the request taken; it was withdrawn by compare-and-swap (`RUN` → `IDLE`) |
| Request pipe write end | closed at release | no: the worker never writes it; it reads `stop[0]`, which stays open while the thread is abandoned |
| IPI senders | closed (`h2_close`) before release | no new IPI or call can be addressed to CPU 1 |
| Kernel IPI data of CPU 1 | **not freed** (allocated for the whole run) | **before 0055: yes**, the worker drained IPIs as CPU 1 on its way out, running kernel code next to CPU 0; the queue should be empty, but by timing, not by construction. **0055**: a released worker never drains and its IPI handler returns at once |
| Its own alternate stack, GS, `errno` | its own | yes, released by itself |

Evidence after 0055 (`logs/m2d-d5-0055-injection.txt`): 300 ms → two
CPUs; 2.5 s → withdrawn and joined (2 → 1 threads); 4 s and 5 s →
abandoned at fallback, the thread wakes during the guest workload
(`[FI] released read 3`), leaves without any scheduler entry (CPU count
1, guest-m2 with no misplaced task) and is joined at exit (2 → 1);
8 s and never → held until exit, reported not joined, exit 0.

## O1: local versus remote scheduling

Equal throughput (SMP-Preempt) does not imply equal wake-up latency, so
it was measured (`experiments/guest-wakelat.c`, 200 samples per case, TSC
calibrated to the host clock; `logs/m2d-o1-wakelat-*.txt`). Median (p99):

| Case | SMP CPU 0 | SMP CPU 1 | UP |
|---|---|---|---|
| Local, waiter of higher priority | 8 µs (27) | 13 µs (73) | 7 µs (11) |
| Local, equal priority | 19.8 ms (20.2) | **80.0 ms** (80.1) | 19.8 ms (20.2) |
| Remote to an idle CPU | 54 µs (173) (from CPU 1) | 14 µs (67) (from CPU 0) | — |
| Remote, busy target, higher priority | 11 µs (34) | 15 µs (39) | busy local: 9 µs (24) |
| Remote, busy target, equal priority | 15.2 ms (20.3) | **80.0 ms** (80.1) | — |

Findings:

- **Preemptive wake-ups are equivalent** locally and remotely (tens of
  µs): a higher-priority task signalled from the other CPU preempts at
  once through the IPI. Waking an idle CPU 0 costs more (54 µs) than an
  idle CPU 1 (14 µs).
- **Equal-priority wake-ups differ by CPU**: about one VBlank (20 ms) on
  CPU 0, as on UP, but a full slice (80 ms) on CPU 1. Interrupts and
  system tasks run on CPU 0, and each one that preempts re-queues the
  running task behind the woken one; CPU 1 rotates only at slice end.
  This is within Exec semantics (no promise beyond the slice for equal
  priorities) and follows from the interrupt routing shared with native
  (`AI_context/research/global-timer-cpu0.md`, limitation 4). Not a
  defect; a documented behavioural difference.
- Earlier O1 classification refined: the SMP-Timer asymmetry is this
  equal-priority difference, amplified by the test's busy wakers at the
  workers' priority. Capacity is not involved.

## Global timer

Recorded as option A with the equivalence table and five limitations in
`AI_context/research/global-timer-cpu0.md`. No alternative architecture.

## D4

Unchanged: **open**. Bounding the exposure to one slice (0051) and the
passing race test do not close it. Closing needs a fix or a formally
argued technical decision submitted to the owner.

## Smoke after 0054 and 0055

full, sparse, fallback, smp-one and up with guest-m2 and guest-unixio,
one boot each, SMP layer `smp-0054`: 5/5 (`logs/m2d-smoke-0055.txt`).
