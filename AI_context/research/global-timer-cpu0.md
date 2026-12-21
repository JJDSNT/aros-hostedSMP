# Does the global timer's dependency on CPU 0 belong to Exec semantics?

Status: **option A recorded** (owner direction, 2026-12-21: record the
equivalence with native SMP and its limitations, without an alternative
architecture). Nothing is implemented. Claude, 2026-12-21, analysis at
patch 0051, limitations measured at 0055. Native facts here come from **source reading
only** (`arch/all-pc`, `rom/kernel`); no native SMP build or run backs
them.

## Observation (H4)

When a task blocks in the host inside `Disable()` on CPU 0, tasks on CPU 1
keep running but get no timer service: `Delay(1)` took 1000 ms for a 1 s
block (`AI_context/evidence/H3/m2b-suite-timer-h4.md`). Inside
`Disable()` on CPU 1, nothing changes for CPU 0.

## How hosted works

- `timer.device` is driven by the process-directed `SIGALRM` of
  `setitimer(ITIMER_REAL)`. Every CPU except CPU 0 blocks `SIGALRM`,
  `SIGVTALRM` and `SIGIO` (`core_HostedDeviceSignals()`), so the tick,
  `timer.device` request completion, the VBlank servers and soft
  interrupts run on CPU 0.
- Since 0051, a secondary's scheduling slice comes from its own per-thread
  wall-clock timer, as a native CPU's local timer, and no longer depends
  on CPU 0.

## How native x86 SMP works (source)

- The PC timer installs its handler on IRQ 0 (`arch/all-pc/timer/timer_init.c`).
- Device interrupts are delivered to one CPU, the **boot CPU** unless
  something asks for another (`rom/kernel/kernel_irqaffinity.h`:
  "TASKAFFINITY_BOOT — the boot CPU. This is where every device interrupt
  goes unless something asks for another CPU"; the boot CPU "takes every
  interrupt nobody asked about and runs the soft interrupts").
- Each CPU has its own local APIC timer for scheduling.
- `Disable()` masks interrupts on the calling CPU only. On the boot CPU it
  therefore holds back the timer interrupt, and with it `timer.device`
  completions for every CPU, until `Enable()`.

## Assessment

The hosted dependency reproduces the native model: one CPU owns the timer
interrupt, and `Disable()` on that CPU delays time services system-wide.
`Disable()` has always meant "no interrupts on this CPU", and AmigaOS-style
code must keep such sections short. A section that blocks inside
`Disable()` breaks that contract on any port. So this is **an accepted
limitation of the Exec SMP model, not a hosted-SMP architectural defect**.
What was hosted-specific, the secondary's scheduling slice, is fixed
by 0051.

## Equivalence with native SMP (recorded)

| Aspect | Hosted SMP | Native x86 SMP (source reading) |
|---|---|---|
| Who takes the timer interrupt | CPU 0 only (`SIGALRM` blocked on secondaries) | boot CPU (IRQ 0, `TASKAFFINITY_BOOT`) |
| `timer.device` completions, VBlank servers, soft interrupts | CPU 0 | boot CPU |
| Per-CPU scheduling slice | per-thread wall-clock timer (0051) | local APIC timer |
| Effect of `Disable()` on the timer CPU | time services stop for every CPU | same |

## Resulting limitations (accepted, documented)

1. **`Disable()` on CPU 0 delays time for every CPU.** Measured: a 1 s
   block inside `Disable()` on CPU 0 makes `Delay(1)` on CPU 1 take
   1000 ms (H4). Driver contract: never block, and stay short, inside
   `Disable()`, as on any port.
2. **A stalled CPU 0 stops time services system-wide.** CPU 1 keeps
   running its tasks and slicing them (0051), but no `timer.device`
   request completes and no VBlank server runs until CPU 0 resumes.
3. **Timer completions for tasks on CPU 1 cross CPUs.** The reply is a
   `Signal()` from CPU 0, so it adds a remote wake-up: 11–15 µs median
   when the task has a higher priority than CPU 1's current one
   (`guest-wakelat`); for an equal-priority task, up to one slice
   (item 4).
4. **Equal-priority rotation is not symmetric** (O1, measured by
   `guest-wakelat`): a signalled task of the same priority as the running
   one waits about one VBlank (20 ms) on CPU 0 and on the uniprocessor
   control, because the interrupts and system tasks that run there
   rotate the ready queue, and a full slice (80 ms) on CPU 1, where only
   the slice timer does. Exec promises no more than the slice for equal
   priorities; the CPU 0 figure is a side effect of interrupt routing.
5. **Timer precision is unchanged by SMP**: no lost, duplicated or early
   events, about 3 ms mean lateness on every CPU, VBlank 49.95 Hz
   (`guest-timer`).

## Alternatives (analysed, not adopted)

| Option | What changes | Pros | Cons |
|---|---|---|---|
| A. Keep, document (recommended) | Documentation only: the timer has boot-CPU affinity, as native. Driver contract: never block inside `Disable()`. | Same as native; no new hosted code; the shared timer code is unchanged | A misbehaving driver on CPU 0 delays time for all CPUs (as native) |
| B. Timer service on any CPU | Unblock `SIGALRM` on every CPU, or forward it to a CPU that is not disabled | Survives a disabled CPU 0 | Departs from native IRQ affinity semantics; VBlank servers and soft interrupts would move between CPUs (new ordering cases); hosted-only behaviour, the opposite of the shared-scheduler principle |
| C. Dedicated timer thread that redirects ticks | Host thread produces ticks and picks a target CPU | Decouples time from any guest CPU | A new kernel component, more hosted conditionals, and C2 asks for fewer; outside M2 |
| D. Configurable affinity of the timer interrupt (as `KERNELTAG_IRQ_AFFINITY`) | The timer IRQ honours the existing IRQ affinity API on hosted | Matches an existing native API | Only useful with N CPUs; M3 topic |

Adopted: A. Recommended earlier for milestone 2. D is the generic route when N CPUs
are qualified in M3, if wanted. B and C are not recommended.

## To confirm on native (pending, not claimed)

A native SMP run of `guest-hostblock`'s `Disable()` case (with a busy
loop in place of the host sleep) would show the same behaviour on the
boot CPU. It is part of the pending native validation.
