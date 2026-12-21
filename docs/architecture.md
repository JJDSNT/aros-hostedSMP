# Candidate architecture

The design as built after gate C2 is in [hosted-smp-design.md](hosted-smp-design.md).

Status: research, not adopted ABI. Target Linux hosted x86_64 first. The
native SMP model, not a private alternative Exec, is the semantic authority.

```mermaid
flowchart TB
    A[AROS apps and tasks] --> E[Exec SMP and kernel contracts]
    E --> B[Hosted SMP backend]
    B --> C0[vCPU 0: host pthread]
    B --> C1[vCPU 1: host pthread]
    C0 --> L[Linux scheduler]
    C1 --> L
    B --> H[Host I/O boundary and IRQ routing]
    T[Global guest clock and per-vCPU quantum] --> B
```

## Invariants

One Exec instance; one owner for each live task; no task runs simultaneously
on multiple vCPUs. CPU identities are logical guest identities, not Linux CPU
numbers or pthread IDs. Honor affinity, task generations, native priority
and Wait/Signal/RemTask semantics. Save all supported context before publishing
a runnable task and ensure no old CPU or signal frame can touch reclaimed
stack/state. Keep ordinary single-CPU hosted operation as the control.

### CPU lifecycle and local state

Investigate one host pthread per vCPU sharing the guest address space.
Allocate, register and initialize CPU-local state and signal stacks before
publishing online; boot failure, partial startup and shutdown must reclaim
resources, never send IPIs to dead workers. Keep early boot on vCPU 0.
CPU count reflects online AROS CPUs, not all CPUs reported by Linux.
The target online count is determined at each boot from the logical CPU IDs
in the Linux process affinity mask. Keep the host IDs separate from dense
guest IDs. A cgroup CPU-time quota limits throughput independently of
the mask. Resource failures or representational limits must be reported
explicitly. The first two-vCPU test is an intermediate milestone.
Keep SysBase/KernelBase shared where appropriate; current task, nesting,
scheduler flags, host errno pointer and accounting are local. Compare GS
access with protected TLS alternatives, avoid stale CPU-local pointers
across migration, never replace host FS. No CPU hotplug requirement initially.

### IRQ and IPI contracts

Distinguish synchronous task traps/syscalls, local quantum expiry, directed
IPIs and guest device IRQs. Preserve the common pending-bit/call queue
infrastructure with an adapter (thread-directed signals are a candidate).
Do not encode payloads in classic signal counts: coalescing is expected.
Block or route guest interrupts on host-only workers. Control signal mask
inheritance, nested delivery, IRQ entry/exit, and wake/idle races. Only one
designated owner advances global time/device interrupts unless the relevant
device proves concurrent handling safe. Use per-vCPU quantum scheduling
(e.g. a host timer dispatcher or directed timers) independently. Compare
signal choices with host runtime conflicts; do not assume arbitrary library
calls are async-signal-safe.

### Scheduler and context

Reuse the accepted SMP task/list ownership and lock ordering. Unify only
verified common code through a small reviewed port interface; preserve native
PC, Arm and RISC-V behavior. Existing Unix signal-frame switching is the
baseline; evaluate alternate signal stacks, register/XSAVE preservation,
red zone, trap/exception return, CPU-local mask and host TLS before permitting
migration. A signal handler must not still use outgoing task stack memory
when another CPU may resume or destroy that task.

Start with explicitly eligible, affinity-controlled compute-only guest
tasks on vCPU 1 and existing services on CPU 0. This is a testing restriction,
not guaranteed isolation: shared structures and entry points must still be
audited. Introduce migration and general workloads only after evidence.

### Host call boundary

Host TLS, errno, pthread-specific data, locks and callbacks have host-thread
identity. A guest task may not safely migrate inside arbitrary host libc or
foreign-library frames. Evaluate non-migratable host-call regions and/or
single-owner host I/O dispatch; distinguish preventing migration from
preventing preemption, and prevent lock-holder starvation or blocking the
same virtual CPU that must deliver a wakeup. Audit direct host calls and
callbacks (not only HostLib_Lock), async-signal-safe paths and syscall
interruption/restart. Pin/broker unsafe classes; fail closed for unsupported
paths. No assumption of hard memory isolation in one shared process.

## Alternatives and decisions

| Question | Leading hypothesis | Alternatives / closure evidence |
|---|---|---|
| Host mapping | One pthread per vCPU | One thread per guest task (changes ownership/scheduling); separate processes (shared pointer/IPC cost). Compare baseline, reject unnecessary changes. |
| CPU-local access | GS or guarded TLS | Measure host compatibility and migration-safe reads/writes; no FS mutation. |
| Scheduling | Existing native SMP task model | Extract common scheduler contracts vs small port adaptors; maintainability and other-port regression. |
| IRQ routing | Directed signal + common pending bits | Dedicated host event dispatcher, platform timer APIs; delivery, signal conflicts, missed wakeups, boundedness. |
| Host calls | Restricted/pinned regions first | Broker or owner dispatch for unsafe classes; prove no deadlock and valid host TLS. |
| Build | Separate optional SMP variant | Proposed target option only; confirm accepted syntax and build-system integration. |
| CPU topology | Discover the eligible Linux CPUs on every boot and bring one vCPU online per eligible CPU | Validate two vCPUs first, then varying host sizes and sparse affinity masks. Initial scope excludes CPU hotplug. |

Open until source audit and experiments approve specific implementations.
No broad changes to other targets, new public kernel interfaces or mandatory
consumer dependency are required by this proposal.
