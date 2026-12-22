# Hosted SMP: production design and limits (milestone 3)

Status: what the AROS branch `claude/hosted-smp-m3` builds and runs on Linux
hosted x86_64, after milestone 3 (patches 0064-0067 on gate C2). Proven
results and their evidence are in `AI_context/evidence/` (M2:
`H3/m2-acceptance-report.md`; C2: `C2/c2-report.md`; M3:
`M3/m3-report.md`). The candidate architecture and the alternatives that
led here are in [architecture.md](architecture.md). The design follows the
maintainer's Exec SMP model (`__AROSEXEC_SMP__`, `rom/exec` and
`rom/kernel`). This document describes the hosted backend under that
model; it does not define a second scheduler. Native SMP is not
claimed.

## Builds

| Build | Configure | `AROS_LINUX_HOSTED_IPI` | Kernel |
|---|---|---|---|
| ordinary (UP) | `--target=linux-x86_64` | not defined | the upstream uniprocessor kernel. The shared sources without the macro equal the upstream base, apart from the behaviour-preserving refactors listed in the C2 report |
| SMP variant | `--target=linux-x86_64 --enable-target-variant=smp` | defined (with `__AROSEXEC_SMP__`) | hosted SMP, below |

The macro comes from `arch/all-linux/{kernel,exec}/make.opts` when
`AROS_TARGET_PLATFORM` and `AROS_TARGET_SUFFIX` are `linux-x86_64-smp`. One
bootstrap (`AROSBootstrap`) serves both kernels. An ordinary kernel never
asks it for SMP.

## Run-time structure

```
AROSBootstrap process
 ├─ boot thread  = guest CPU 0: Exec, devices, global timer (SIGALRM), host I/O signals,
 │                pinned to the first eligible Linux CPU
 └─ vCPU worker k = guest CPU k (1..N-1): pinned to the (k+1)-th eligible Linux CPU,
                    ascending, so sparse Linux masks give dense guest numbers
        every thread: %gs -> struct H1CPU (CPU number, supervisor depth,
        host errno, Exec slot); a real-time signal is the IPI; a guarded
        alternate signal stack per thread
```

- **Start-up.** `core_Start()` checks the bootstrap's
  `HOSTINTERFACE_SMP_VERSION`, installs the boot CPU's signal stack, and
  calls `start_with_return()`. The bootstrap then reads the Linux affinity
  mask, installs the IPI signal and `%gs`, and starts one worker per
  further eligible CPU, in order; a worker that cannot start ends the list
  (`guest CPU k not started; k of N available host logical CPUs in use`).
  `cpu_count()` gives the kernel the number started (host interface
  version 24). The kernel sets up the per-CPU Exec slots, the IPI call
  queue, local CPU accounting and the affinity capacity. Exec prepares
  affinity. `hosted_start_online_secondary()` then hands CPUs 1, 2, … their
  Exec bootstrap tasks one at a time; CPU k's idle entry publishes k + 1
  online CPUs, so the online CPUs stay 0..count-1:
  - `ONLINE_STARTED`: CPU k is online, go on with k + 1;
  - `ONLINE_UNAVAILABLE`: CPU k's request is withdrawn, its worker is joined
    or reported abandoned, every worker above k is released and joined, and
    the boot continues on CPUs 0..k-1; the affinity capacity drops to that
    count, so no mask or IPI aims at a CPU that is not online;
  - `ONLINE_LOST`: CPU k kept its bootstrap task, and the boot stops.

  A fallback is availability, not acceptance: it is reported, and every
  qualifying run checks that all eligible CPUs are online
  (`AI_context/evidence/M3/fallback/README.md`). With one eligible Linux
  CPU, or one left, the kernel stays on one online CPU with the IPI off. `AROS_HOSTED_SMP=0` makes the bootstrap answer 0: no IPI port, one
  CPU, the SMP Exec otherwise unchanged.
- **CPU-local state.** `SysBase` and `KernelBase` are shared. The current
  task, the nesting counts, the scheduler flags, the elapsed time and the
  host errno pointer of each CPU live in its Exec slot, reached through
  `%gs` in one instruction (`exec_platform.h`, 0059).
- **IPIs.** The shared `krnIPICall*` queue carries the payloads. The
  hosted IPI port (`kernel_ipiport.h`) sends a directed real-time signal
  to the target thread to wake it. Signals coalesce, and the drain
  empties the queue. On the way out of the signal, the hosted code runs a
  pending reschedule (`hosted_ipi_signal_return`). Each sending CPU has a
  pool of 64 call entries; a sender that waits for one while its own IPI
  signal is blocked (inside `Disable()` or in supervisor mode) runs its own
  queued calls meanwhile, as `kernel_ipicall.h` asks of every port
  (`krnIPIPortCanServe()`, 0065). With eight CPUs the pools do fill in
  ordinary signal-heavy work.
- **Scheduling.** The shared scheduler (`kernel_scheduler.c`) calls the
  x86 bodies (`kernel_x86_scheduler.inc`). Task lists and locks are the
  maintainer's, under `TaskRunningSpinLock`, `TaskReadySpinLock` and
  `iet_TaskLock`. A task's state changes (`krnSysCallReschedTask`), a
  system call in supervisor mode on native ports, run in hosted inside
  `Disable()` with the CPU marked as in supervisor mode (0066), so
  `KrnSpinLock()` takes the task list locks as natively: no owner, no
  priority change. A task that another CPU's `RemTask()` marks while it
  is already switching away is evicted by `core_Switch()` itself (0067),
  with the same completion steps as `core_EvictTask()`.
  CPU 0's quantum comes from the global tick, as on UP.
  Each other CPU's quantum is a timer on its own thread (`arm_quantum`), which also gives it an idle tick. The affinity
  mask follows the D4 protocol (0060), and CPU masks are sized from the
  affinity capacity.
- **Global time and devices.** SIGALRM and SIGIO are delivered to CPU 0
  only. The other CPUs keep host device signals blocked, and its quantum timer is
  its only local interrupt.
- **Shutdown.** The secondaries leave the scheduler from the highest
  number down, each publishing the count below it, and the bootstrap
  closes the IPI port, joins the workers and restores the signal and the
  affinity. A worker that cannot be joined is reported, and the process
  ends with a failure status.

Hosted bodies of the CPU mask and CPU number functions are
`arch/all-unix/kernel` overrides (C2.3). In `rom/`, the hosted code is under
`AROS_LINUX_HOSTED_IPI` only where the shared scheduler and Exec call into
the hosted backend (`kernel_scheduler.c`, `kernel_intr.h`,
`kernel_evict.inc`, `exec_util.c`, `signal.c`, `remtask.c`, the x86
`.inc` files).

## Limits

| Limit | Effect | Planned |
|---|---|---|
| CPU set fixed at boot | the Linux affinity mask at start-up gives the guest CPUs; later changes to it are not followed | by the M3 criterion ("at boot") |
| Global timer on CPU 0 | `Disable()` on CPU 0 holds every CPU's tick (about 1 s observed, H4, with 2 and with 8 CPUs); without it the other CPUs' `Delay(1)` stays within 25 ms on 8 CPUs | kept on CPU 0 by the owner's decision on the M3 evidence; alternatives deferred |
| IPI call pool | 64 entries per sender; a full pool makes the sender wait (and serve its own queue) | measured on 8 CPUs; size unchanged |
| IPI cancellation | `RemTask()` scans every CPU's pool (N x 64 entries) | cost only; no defect seen (D5 partial bring-up) |
| Host device signals on CPU 0 | drivers run their interrupt work on CPU 0 | by design for M2/M3 |
| `KrnMapGlobal()` stub | SMP-MMap fails (UP too) | outside the SMP scope |
| No CPU hotplug | CPUs are fixed at boot | out of scope |
| Diagnostics | none in the kernel. Properties are checked by guest tests (`experiments/guest-*.c`) and the upstream suite | |

Residual risks: `AI_context/evidence/C2/c2-report.md` and
`AI_context/evidence/M3/m3-report.md`. One shared-code hypothesis, not
reproduced and not changed (owner, M3): `KrnSpinLock()` restores a waiting
task's priority with `SetTaskPri()` while it holds the lock it has just
won, so `SetTaskPri()` of a ready task could take `TaskRunningSpinLock`
while holding `TaskReadySpinLock` on any port
(`AI_context/evidence/M3/softint-deadlock/README.md`).
