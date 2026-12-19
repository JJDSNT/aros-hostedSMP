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

## Hosted scheduler boundaries

Read-only trace at local AROS revision `4bdb4827f9d4103be334f62381a2b6b618a5a711`
for Linux hosted x86_64. Paths below are relative to the upstream tree.

| Path | Current behavior and implementation boundary |
|---|---|
| `arch/all-unix/exec/exec_platform.h` | `GET_THIS_TASK`, nesting accessors and dispatch flags address the shared ExecBase. Route these through a hosted CPU-local block before a second thread can enter Exec. The PC contract also has local park and eviction flags, used by the SMP task ownership path. |
| `arch/all-unix/kernel/kernel_unix.h`, `issuper.c`, `sti.c`, `kernel.c` | Supervisor nesting is shared. Besides the increment/decrement macros, `KrnIsSuper`, interrupt enable and the outermost IRQ return read the field directly. Convert those readers together. |
| `arch/all-unix/kernel/kernel.c`, `cause.c`, `kernel_intr.c` | `unix_SysCall` raises SIGUSR1 on the current host thread and `KrnCause` raises SIGUSR2. Keep these synchronous paths distinct from directed IPIs. `core_SysCall` infers the operation from task state. Review it with the SMP park and eviction paths before changing scheduler ownership. `core_ExitInterrupt` directly reads shared `SFF_AttnSwitch` and `SFF_SoftInt`. |
| `arch/all-unix/kernel/kernel_cpu.c` and `kernel_intern.h` | `cpu_Switch` saves registers, errno and guest SP before calling `core_Switch`; `cpu_DispatchContext` restores registers, errno and signal mask. Idle uses `sigsuspend`. The errno pointer cached by `core_Start` belongs to the boot host thread. Both accounting calls use the process CPU clock. The backend needs per-thread errno and accounting, and an explicit stack lifetime boundary before publishing the outgoing task. |
| `arch/all-unix/kernel/cpu_x86_64.c` | `LinuxProbeFPState` temporarily replaces the process-wide SIGUSR1 disposition. Perform that probe before secondary threads can enter the guest. Verify floating-point and SIMD context round trips through the actual signal-frame path before concurrent dispatch. |
| `rom/kernel/kernel_scheduler.c`, `arch/all-pc/kernel/kernel_scheduler.c`, `rom/exec/wait.c` | The generic hosted scheduler is the UP path. The PC SMP scheduler acquires list locks in Running, Ready, Wait, Spinning order for state/list transitions. SMP Wait posts a per-CPU park request. Share the ownership and lock rules before routing hosted `core_Switch` and `core_Dispatch` to any SMP implementation. |
| `arch/all-unix/timer/timer_init.c`, `arch/all-unix/hidd/unixio/unixio_class.c` | Timer uses process-directed ITIMER_REAL; UnixIO uses PID-based F_SETOWN. Treat these as device/global delivery paths with one designated owner. A secondary quantum source needs separate routing and must leave the global tick rate intact. |

For H1, propose a secondary pthread that initializes its local block and
alternate signal stack, then parks without dispatching guest tasks. Keep
guest signal handling on the boot thread for this step. Test startup
rollback, local state, and teardown before installing directed IPI delivery
in H2. Before H3, check the signal-frame lifetime across task publication
and trace direct host-call bypasses beyond the timer and UnixIO paths
listed above.
