# Hosted SMP: production design and limits (gate C2)

Status: what the AROS branch `claude/hosted-smp-c2` builds and runs on Linux
hosted x86_64, after gate C2. Proven results and their evidence are in
`AI_context/evidence/` (M2: `H3/m2-acceptance-report.md`; C2:
`C2/c2-report.md`). The candidate architecture and the alternatives that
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
 ├─ boot thread  = guest CPU 0: Exec, devices, global timer (SIGALRM), host I/O signals
 └─ vCPU worker  = guest CPU 1: pinned to the second eligible Linux CPU
        both threads: %gs -> struct H1CPU (CPU number, supervisor depth,
        host errno, Exec slot); a real-time signal is the IPI; a guarded
        alternate signal stack per thread
```

- **Start-up.** `core_Start()` checks the bootstrap's
  `HOSTINTERFACE_SMP_VERSION`, installs the boot CPU's signal stack, and
  calls `start_with_return()`. The bootstrap then reads the Linux affinity
  mask, installs the IPI signal and `%gs`, and starts the worker. The kernel
  sets up the per-CPU Exec slots, the IPI call queue, local CPU accounting
  and the affinity capacity. Exec prepares affinity.
  `hosted_start_online_secondary()` hands CPU 1 its Exec bootstrap task:
  - `ONLINE_STARTED`: two online CPUs;
  - `ONLINE_UNAVAILABLE`: the request is withdrawn, the worker is joined or
    reported abandoned, and the boot continues on one online CPU;
  - `ONLINE_LOST`: the secondary kept its bootstrap task, and the boot stops.

  With fewer than two eligible Linux CPUs, the kernel stays on one online
  CPU. `AROS_HOSTED_SMP=0` makes the bootstrap answer 0: no IPI port, one
  CPU, the SMP Exec otherwise unchanged.
- **CPU-local state.** `SysBase` and `KernelBase` are shared. The current
  task, the nesting counts, the scheduler flags, the elapsed time and the
  host errno pointer of each CPU live in its Exec slot, reached through
  `%gs` in one instruction (`exec_platform.h`, 0059).
- **IPIs.** The shared `krnIPICall*` queue carries the payloads. The
  hosted IPI port (`kernel_ipiport.h`) sends a directed real-time signal
  to the target thread to wake it. Signals coalesce, and the drain
  empties the queue. On the way out of the signal, the hosted code runs a
  pending reschedule (`hosted_ipi_signal_return`).
- **Scheduling.** The shared scheduler (`kernel_scheduler.c`) calls the
  x86 bodies (`kernel_x86_scheduler.inc`). Task lists and locks are the
  maintainer's, under `TaskReadySpinLock` and `iet_TaskLock`. CPU 0's quantum
  comes from the global tick, as on UP. CPU 1's quantum is a timer on its
  own thread (`arm_quantum`), which also gives it an idle tick. The affinity
  mask follows the D4 protocol (0060), and CPU masks are sized from the
  affinity capacity.
- **Global time and devices.** SIGALRM and SIGIO are delivered to CPU 0
  only. CPU 1 keeps host device signals blocked, and its quantum timer is
  its only local interrupt.
- **Shutdown.** The secondary leaves the scheduler, and the bootstrap
  closes the IPI port, joins the worker and restores the signal and the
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
| Two guest CPUs | one worker, `capacity = 2`, two-entry readiness and stop state, masks with `secondary = 2` | M3: N CPUs from the affinity mask |
| Global timer on CPU 0 | `Disable()` on CPU 0 holds every CPU's tick (about 1 s observed, H4) | analysed; alternatives deferred |
| Host device signals on CPU 0 | drivers run their interrupt work on CPU 0 | by design for M2/M3 |
| `KrnMapGlobal()` stub | SMP-MMap fails (UP too) | outside the SMP scope |
| No CPU hotplug | CPUs are fixed at boot | out of scope |
| Diagnostics | none in the kernel. Properties are checked by guest tests (`experiments/guest-*.c`) and the upstream suite | |

Residual risks and their relevance to M3 are in `AI_context/evidence/C2/c2-report.md`.
