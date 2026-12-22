# Per-task CPU usage (SysMon "CPU %") on hosted: technical survey

Requested by the owner 2026-12-21: survey only. Can it be a contribution
independent of hosted SMP? Can the pc accounting be reused or generalised
instead of duplicated? What are the contract, migration, precision and
cost aspects, and the effort? **Nothing is implemented.** If it is
implemented later, it is a candidate for a segregated PR; the decision
comes after our work ends.

## What the user sees

SysMon's Tasks tab shows "CPU %" from task.resource
`QueryTaskTagList(TaskTag_CPUUsage)`. That returns
`IntETask->iet_CpuUsage` (0..0xffffffff = one CPU's whole time over the
last window). On hosted the column reads 0 for every task:
- on UP and on SMP;
- before and after our series.

Nothing on hosted writes the field. It is a hosted-port gap, not an SMP
regression. **Impact:** informational. Per-CPU graphs (M4 P1), per-task
CPU time (`TaskTag_CPUTime`, which hosted keeps) and the task list work.
It does not compromise using the system.

## Who computes it today (AROS tree at hostedsmp-m3)

There are three models. All of them use `iet_private1` (the start stamp
of the running slice) and `iet_private2` (busy time), which `cpu_Switch()`
of each port keeps:

| Port | Where | Model | Migration |
|---|---|---|---|
| pc (`apic_heartbeat.c`) | every CPU's 1 ms heartbeat, once a second | Per CPU: tasks whose `iet_CpuNumber` is this CPU; usage = `iet_private2 / window`, then **resets** `iet_private2`; running tasks add their open slice | Weak. Busy time a task piled up on CPU A is counted by whichever CPU it last ran on, against that CPU's window; a task that moved between sweeps can be counted twice or not at all. Each CPU walks all lists every second |
| riscv64 (`kernel_timer.c`) | timer, once a window | like pc: usage = `iet_private2 / window`, resets it | as pc |
| arm, aarch64 (`kernel_scheduler.c`, `core_TaskUsageWindow` + `core_TaskCPUUsage`) | one sweeper (the VBlank IRQ), once a window | `iet_private2` is **cumulative** and never reset. Per task, `iet_LastBusy` / `iet_LastUsageStamp` (already in `rom/exec/etask.h`, da12ddd7b0); usage = growth of busy / growth of time; running tasks add their open slice | Sound. Busy time is the task's own whatever CPU earned it, and one sweeper owns the per-task sample fields |

arm and aarch64 carry two near-identical copies, about 70 lines each.
pc and riscv each have their own.

## Hosted today

- **Busy time.** `cpu_Switch()` (arch/all-unix/kernel/kernel_cpu.c)
  already adds each finished run segment to `iet_private2` (cumulative,
  in ns) and to `iet_CpuTime`.
- **Which clock.**
  - UP: process CPU time (`CLOCK_PROCESS_CPUTIME_ID`, upstream).
  - SMP: the vCPU thread's CPU clock (`CLOCK_THREAD_CPUTIME_ID`, our
    series), so each CPU's stamps are in its own clock.
- **What is missing:**
  1. the sweep that turns busy growth into `iet_CpuUsage`;
  2. a way to count a task that runs without switching, a compute task
     alone on its CPU. Its segment is added only at the next switch,
     maybe never.

## How it could be done (not chosen; for the decision after our work)

1. **Reuse the arm/aarch64 model.** It is cumulative, has one sweeper,
   and is safe under migration. On hosted:
   - CPU 0 sweeps once a second from its timer tick (SIGALRM path),
     under the list locks as the arm code takes them, with `now` on the
     monotonic clock for the window.
   - A task's open slice cannot be read from CPU 0: on SMP its stamp is
     in another vCPU thread's clock. Each CPU therefore **commits its
     running task's segment on its own tick**
     (`iet_private2 += now - iet_private1; iet_private1 = now`), in its
     own clock. The boot CPU does this in its SIGALRM tick; a secondary
     does it in its slice and idle timers, which are now periodic
     (52af27ae36). The sweep then reads committed busy time only, at
     most one tick old.
2. **Generalise instead of a third copy.** Move `core_TaskUsageWindow()`
   and the list sweep into a shared kernel include (for example
   `rom/kernel/kernel_taskusage.inc`). Each port supplies only:
   - `now()` and its unit;
   - whether the sweep adds the open slice (arm, aarch64: yes) or the
     port commits it per CPU (hosted).

   arm and aarch64 would drop their copies. Moving pc and riscv64 to the
   cumulative model would also fix their migration weakness, but changes
   their behaviour (`iet_private2` no longer reset): a separate,
   later step with the maintainer.

## Contracts

- **Public contract unchanged.** `TaskTag_CPUUsage` keeps its meaning
  and range. No public structure or LVO changes, and SysMon is unchanged.
- **Private fields.** `iet_LastBusy` and `iet_LastUsageStamp` already
  exist in exec's private ETask.
- **What "usage" measures on hosted.** Host CPU time (thread or process
  clock), not wall time on the CPU. A task blocked in a host call counts
  as not busy, which is closer to real consumption than pc's
  TSC-while-dispatched. Document it.
- **Precision.**
  - Window: 1 s.
  - Resolution: one tick of the committing CPU (20 ms) for a task that
    never switches; exact at every switch otherwise.
  - Per-CPU load (P1) and per-task usage stay independent figures.

## Cost

- **Per tick, per CPU running a task:** one `clock_gettime` (the thread
  CPU clock is a syscall, under 1 µs). Ticks are 50 Hz on the boot CPU
  and every 20–80 ms on secondaries: negligible.
- **Per second, on CPU 0:** one walk of the task lists under read locks.
  This is O(tasks), as on arm and aarch64; pc does it on every CPU.
- **Scheduler path:** nothing added to `cpu_Switch()`, which already
  accounts.

## Independence

- **The UP part** (sweep, commit on the boot CPU's tick) needs nothing
  from the hosted SMP series. It fills a gap that the upstream UP hosted
  port has: it can be a separate PR against upstream directly.
- **The SMP part** (commit on secondaries' timers, sweep under the SMP
  list locks) needs the hosted SMP series. It would be a small follow-up
  patch on top of it.
- **The shared helper refactor (option 2)** is independent of both. It
  touches arm and aarch64 (and possibly pc and riscv64), so it needs
  native compile checks of those ports and the maintainer's view.

## Effort (estimate)

| Part | Work | Checks |
|---|---|---|
| Hosted UP + SMP, own code following arm/aarch64 | about 120-150 lines; 1-2 days | new guest test (`QueryTaskTagList(TaskTag_CPUUsage)` for a 100 % and a ~50 % duty-cycle task, pinned and migrating), UP kernel no longer bit-identical (expected, a feature), SMP suite smoke |
| Shared helper (option 2), arm + aarch64 + hosted | +1-2 days | compile arm, aarch64, riscv64, pc; arm/aarch64 runtime unchanged by construction, ideally checked on QEMU |
| pc / riscv64 onto the cumulative model | +2-3 days | QEMU pc-x86_64 (KVM/TCG) and riscv64; maintainer review |

Recommendation for the decision after our work:
1. Implement option 1 for hosted as a segregated PR (UP part independent;
   SMP part follows the series).
2. Propose option 2 to the maintainer as the way to avoid a third copy.
