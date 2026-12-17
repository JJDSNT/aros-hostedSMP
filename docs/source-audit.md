# Static source audit — 2026-12-17

Baseline: [AROS upstream ac8f846](https://github.com/aros-development-team/AROS/commit/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3).
This is a desk audit, not a build or runtime result. Revalidate all observations
when selecting the implementation baseline.

| Area | Observed on baseline | Implication |
|---|---|---|
| [configure.in](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/configure.in) / [config.h.in](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/config/config.h.in) | Linux x86_64 sets the SMP platform flag; the Linux variant branch handles Android, not the Exec SMP selection used by PC x86_64. | Add an opt-in variant only after platform contracts exist; merely enabling the macro is insufficient. |
| [Unix Exec platform](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/exec/exec_platform.h) | Current task, nest counters and schedule flags use shared ExecBase fields. Atomic updates alone do not provide per-CPU state. | Implement local CPU state and SMP flags. |
| [Unix kernel base](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/kernel/kernel_unix.h) | SupervisorCount is a field in the shared UnixKernelBase. | Supervisor/interrupt nesting must be local to vCPU. |
| [Unix CPU switch](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/kernel/kernel_cpu.c) | Saves/restores task register context through signal frames, uses process CPU clock, and caches/restores host errno via PlatformData. Idle waits via sigsuspend. | Audit publication ordering, stack lifetime, per-thread errno, per-vCPU accounting, wakeup races. |
| [Unix signal setup](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/kernel/kernel.c) | Installs process-wide dispositions for SIGALRM, SIGIO, SIGUSR1/2 and traps. Darwin-only routing protects its single AROS thread against misdirected host IRQs. Current setup does not opt into per-thread alternate signal stacks. | Design explicit thread-directed dispatch/routing; ensure host-only workers cannot enter AROS scheduler; evaluate per-vCPU stacks. |
| [Unix interrupt exit](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/kernel/kernel_intr.c) | Uses shared switch/soft-interrupt flags and task state to dispatch. | Adapt interrupt return and migration-safe local flags. |
| [Unix timer](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/timer/timer_init.c) | ITIMER_REAL/SIGALRM, monotonic elapsed time accounting. | Separate guest global clock/IRQ ownership from per-vCPU quantum scheduling; avoid multiplying global ticks. |
| [UnixIO](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-unix/hidd/unixio/unixio_class.c) | HostLib_Lock around host operations, SIGIO with F_SETOWN and interrupt-list edits using Disable. | Audit IRQ routing, list ownership, errno caching and callback affinity. |
| [HostLib locking](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-hosted/hostlib/hostlib_intern.h) | Linux uses an Exec signal semaphore; Darwin/Windows use Forbid. | A global lock is not automatically sufficient for migration or host pthread-local state; avoid deadlocks and unsafe preemption in host calls. |
| [Generic scheduler](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/kernel/kernel_scheduler.c) | Single-CPU queue transitions, global dispatch/idle counters. | Cannot just run this concurrently. |
| [PC scheduler](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-pc/kernel/kernel_scheduler.c) | SMP task transitions under ordered list locks, affinity checks and CPU ownership. | Extract only justified platform-independent logic or adapt through agreed contracts; no divergent copy. |
| [PC per-CPU block](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/x86_64-pc/kernel/tls.h) and [Exec platform](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-pc/exec/exec_platform.h) | GS-relative CPU local state and single-instruction access to nesting and scheduler fields. | Evaluate analogous hosted access without touching Linux FS TLS; audit migration at access boundaries. |
| [PC startup](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-pc/kernel/smp_exec.c) | Boot CPU prepares affinity, secondary bootstrap tasks and online CPU bookkeeping. | Adapt bootstrap lifecycle, not the APIC/GDT/MMU mechanisms. |
| [Common IPI interface](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/kernel/kernel_ipicall.h) / [PC port](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-pc/kernel/kernel_ipiport.h) | Pending bits, calls, queue drain and platform interrupt hooks. | Implement hosted port hooks; validate coalescing, queue exhaustion and cancellation. |
| [Common spinlock](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/kernel/kernel_spinlock.h) / [PC atomics](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/arch/all-pc/kernel/kernel_spinlock.h) | Portable interface with target atomic hooks; generic non-atomic fallback is not an SMP lock. | Provide real atomics and memory ordering, compare PC implementations. |
| [Exec Wait](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/exec/wait.c), [Signal](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/exec/signal.c), [Forbid](https://github.com/aros-development-team/AROS/blob/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/rom/exec/forbid.c) | Existing SMP ownership, cross-CPU signal routing and local Forbid semantics. | Reuse and preserve invariants; audit callers that assume global exclusion. |
| [SMP tests](https://github.com/aros-development-team/AROS/tree/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/developer/debug/test/smp) | Preemption, migration, signals, removal, semaphores, lists, networking, native pthread, timer and more. | Reuse applicable scenarios; hardware-specific IRQ/MMU tests require hosted equivalents or explicit N/A justification. |

## Linux platform references

- [pthread_kill](https://man7.org/linux/man-pages/man3/pthread_kill.3.html),
  [signal semantics](https://man7.org/linux/man-pages/man7/signal.7.html) and
  [pthread_sigmask](https://man7.org/linux/man-pages/man3/pthread_sigmask.3.html):
  target signals, inherited masks, coalescing and async-signal safety.
- [sigaltstack](https://man7.org/linux/man-pages/man2/sigaltstack.2.html):
  alternative signal stacks; nested frames and lifetime must be verified.
- [arch_prctl](https://man7.org/linux/man-pages/man2/arch_prctl.2.html):
  GS candidate; do not overwrite host FS, and account for kernel restrictions.
- [timer_create](https://man7.org/linux/man-pages/man2/timer_create.2.html) and
  [clock_gettime](https://man7.org/linux/man-pages/man3/clock_gettime.3.html):
  thread-directed timer options and clock accounting.
- [AROS SMP documentation](https://developers.aros.org/fr/documentation/sys-dev/smp.html):
  overview of the common task model and platform responsibilities.

## Open audits

Resolve remaining use of direct ExecBase fields, IRQ handler registration,
soft interrupt dispatch, allocator/loader/CRT/host calls, POSIX runtime and
host library callbacks. Identify host-created worker threads and routes that
bypass HostLib_Lock. Review current scheduler hooks and failure semantics before
proposing code. Inspect 1/2-core baseline builds and upstream history at H0;
this audit does not establish that all native SMP facilities are correct on
hosted targets.
