# Per-task CPU usage: contribution plan

Claude, 2026-12-22, at the owner's request. **Plan only; nothing is
implemented.**
- **Owner's direction:** this is no longer only a future improvement. It
  should be built on shared infrastructure across architectures, use
  cumulative accounting, be correct when tasks migrate, and keep the
  public API.
- **Scope:** it proceeds independently of the hosted SMP core and does
  not block its delivery.
- **Background:** the survey in
  [task-cpu-usage](../AI_context/evidence/M4/task-cpu-usage/README.md).

## Goal

`QueryTaskTagList(TaskTag_CPUUsage)`, and so SysMon's "CPU %", gives each
task's share of one CPU over the last window:
- on every port that runs Exec;
- through one shared implementation;
- right when a task moves between CPUs.

**Not changed:**
- the tag;
- its range (0 to `0xffffffff` = one whole CPU);
- `struct IntETask`'s public view;
- SysMon.

## Today (AROS master, by reading)

| Port | Code | Model | Under migration |
|---|---|---|---|
| arm-native, aarch64-native | `kernel_scheduler.c`: `core_TaskUsageWindow()` + `core_TaskCPUUsage()`, two near-identical copies | cumulative `iet_private2`; per-task `iet_LastBusy` / `iet_LastUsageStamp`; one sweeper | right |
| pc (all-pc) | `apic_heartbeat.c`, each CPU once a second | resets `iet_private2` per window | wrong: busy time is charged to the CPU that sweeps, so a migrating task is counted twice or not at all |
| riscv64-sbi | `kernel_timer.c` | resetting, like pc | as pc |
| hosted (all-unix), UP and SMP | none | `cpu_Switch()` already adds each run segment to `iet_private2` | the field is never computed: SysMon shows 0 |

`iet_LastBusy` and `iet_LastUsageStamp` already exist in exec's private
`etask.h`, added for arm and aarch64.

## Design

### Shared core: `rom/kernel/kernel_taskusage.h` / `.inc`

It is derived from the arm/aarch64 code, kept in one place and included
by each port. It provides:
- `krnTaskUsageSample(task, now)`. It computes
  `usage = (busy - LastBusy) / (now - LastUsageStamp)`, scaled to
  `0..0xffffffff` and clamped, then stores `LastBusy = busy` and
  `LastUsageStamp = now`. **Cumulative:** `iet_private2` is never reset.
- `krnTaskUsageSweep(now)`. One sweeper walks `TaskRunning`,
  `TaskSpinning`, `TaskReady` and `TaskWait` under their read locks, in
  the scheduler's lock order. One owner of the sample fields means no
  per-task lock.

**What each port supplies:**
- `KRN_TASKUSAGE_NOW()`: a clock in the same unit as `iet_private1` and
  `iet_private2`, which that port's `cpu_Switch()` already keeps
  (ns, TSC ticks or timer counts).
- `KRN_TASKUSAGE_OPEN_SLICE(task, now)`: how a running task's open slice
  is counted. There are two kinds of port:
  - ports with one clock comparable across CPUs (arm, aarch64, pc with an
    invariant TSC) add `now - iet_private1` for a task in `TaskRunning`;
  - ports whose clocks are per CPU (hosted SMP: each vCPU thread's CPU
    clock) **commit** the running task's segment on that CPU's own tick
    (`iet_private2 += t - iet_private1; iet_private1 = t`). The sweep then
    reads committed time only, at most one tick old.
- **Where the sweep runs:** a once-a-window call from one place (the
  VBlank or heartbeat on CPU 0).

### Correct under migration

- **Busy time belongs to the task, not to a CPU.** A segment earned on
  CPU A is in `iet_private2` when the task leaves A, because `cpu_Switch()`
  adds it there, so wherever it runs next the growth is the same.
- **One sweeper** samples every task, whatever CPU it ran on.
- **Reading a running task's open slice from another CPU.** The two port
  kinds above handle it: a comparable clock, or a commit on the owner
  CPU.
- **Atomicity.** `iet_private2` is a 64-bit field, written by the owning
  CPU and read by the sweeper.
  - On 64-bit ports a naturally aligned 64-bit access is atomic in
    practice. This is made explicit with `__atomic` relaxed load and
    store, not by relying on the x86 memory model (owner's rule).
  - On 32-bit ports (arm, i386 hosted) the read can tear. They take a
    per-task sequence counter, or accept one torn sample that the next
    window corrects. To be decided with the maintainer, and documented.

### Public API

- **Unchanged:** `TaskTag_CPUUsage`, `TaskTag_CPUTime` and SysMon.
- **Private and port-supplied:** the window length (1 s) and the precision
  (one tick for tasks that never switch on per-CPU-clock ports). Both are
  documented in the autodoc of `QueryTaskTagList`'s `TaskTag_CPUUsage`
  entry, which today says nothing of the window.
- **Hosted measures host CPU time:** a task blocked in a host call is not
  busy. The design note documents this.

## Steps and contributions

Each step is its own PR, in this order. None depends on the hosted SMP
core except TCU-5.

| Step | Content | Ports touched | Checks | Depends on |
|---|---|---|---|---|
| TCU-1 | shared `kernel_taskusage` core; arm and aarch64 switch to it with no change in behaviour | arm-native, aarch64-native, rom/kernel | build both. Runtime on QEMU aarch64 `virt` (qemu-system-aarch64 is installed) if the port boots there, else Raspberry Pi emulation, else compile plus disassembly comparison of the sweep | nothing |
| TCU-2 | hosted UP: commit on the boot CPU's tick, sweep once a second | all-unix | new guest test `guest-taskusage`: a 100 % task, a ~50 % duty-cycle task, an idle task; values within a tolerance; UP smoke | TCU-1 |
| TCU-3 | pc-x86_64 onto the shared core: cumulative, one sweeper, migration fixed | all-pc | QEMU pc-x86_64 `-smp 4`: `guest-taskusage`, plus a task migrated every 100 ms with `SetTaskAffinity()`, whose usage must stay near its duty cycle (wrong today) | TCU-1; a pc-x86_64 build and QEMU x86_64 (see c4-plan §C4-7) |
| TCU-4 | riscv64-sbi onto the shared core | riscv64-sbi | compile; QEMU riscv64 `virt` if a toolchain and image exist, else compile only, stated | TCU-1 |
| TCU-5 | hosted SMP: secondaries commit on their slice and idle ticks; the sweep under the SMP list locks | all-unix | `guest-taskusage` pinned on CPU 3, and migrating between CPUs 1-7 | TCU-2 and the hosted SMP core |

## Tests (independent of production code, reusable on UP, hosted SMP and native)

`guest-taskusage` (new, in `experiments/`, later offered with the tests
PR):
1. Start a busy task, a 50 % duty-cycle task (busy 10 ms, `Delay`
   10 ms) and an idle task.
2. Read `TaskTag_CPUUsage` every second for 5 s.
3. Pass if:
   - the busy task reads ≥ 90 %;
   - the duty-cycle task reads 35-65 %;
   - the idle task reads ≤ 2 %.
4. On SMP, repeat with the duty-cycle task moved between CPUs every
   100 ms. The same bounds hold. Today's pc model fails that bound, which
   gives a negative control.

## Effort (estimate)

| Step | Size |
|---|---|
| TCU-1 | about 150 lines moved and shared; 1-2 days with arm and aarch64 checks |
| TCU-2 | about 60 lines plus the test; 1 day |
| TCU-3 | about 80 lines; 1-2 days, mostly the QEMU set-up shared with C4 |
| TCU-4 | half a day, compile-only unless a riscv64 environment exists |
| TCU-5 | about 40 lines; half a day after the core |

## Open points for the maintainer

- Is one shared core acceptable for arm, aarch64, pc and riscv64, or does
  each port keep its own and only hosted joins?
- pc's TSC: is it comparable across CPUs on all supported hardware? If
  not, pc commits per CPU like hosted.
- 32-bit atomicity of `iet_private2`.
