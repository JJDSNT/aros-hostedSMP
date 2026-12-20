# Incremental roadmap

Goal: real concurrent ordinary Exec task execution in Linux hosted without a
second kernel or breaking the conventional build. Initial target Linux
hosted x86_64. Demonstrate two guest vCPUs first, then match the Linux
process's available logical CPU count at each boot. H0 is partially
researched. H1's lifecycle checks and the H2 guest transport passed on
Linux hosted x86_64. H3 has booted an opt-in Exec SMP build on CPU 0 with
the shared x86 scheduler and checked the secondary's private Exec state
in a separate diagnostic. Its decisive check is concurrent task dispatch.
The owner controls gate acceptance.

## Remaining milestones

1. **Bring CPU 1 into the Exec scheduler.** Admit its bootstrap task,
   consume a remote reschedule request with the interrupted task context,
   and provide a CPU-local scheduling quantum. Confirm that two pinned
   Exec tasks overlap on distinct Linux CPUs and that each vCPU preempts.
2. **Qualify Exec and hosted services on two CPUs.** Exercise cross-CPU
   Wait/Signal, affinity, migration, task removal and lock contention.
   Check the global timer, hosted drivers and Linux call boundaries under
   concurrent guest execution.
3. **Match the host's eligible CPU count.** Start one scheduler-visible
   vCPU per logical CPU available to the Linux process at boot. Assign
   dense guest IDs even for sparse Linux affinity masks. Verify counts
   and active scheduling with one, two and more eligible CPUs where
   available, including the full allocation.
4. **Qualify applications and regressions.** Show per-CPU load in SysMon
   or an equivalent monitor. Run C-Ray with multiple workers, verify the
   rendered output and confirm work runs across vCPUs. Repeat the normal
   hosted uniprocessor boot and its regression checks.

Completion requires the guest to expose and use the same number of
logical CPUs available to the Linux process at boot.

## Review gates

| Gate | Deliverable | Acceptance evidence |
|---|---|---|
| H0 | Pinned single-CPU baseline, dependency/source audit, opt-in build proposal, host feasibility experiments | Reproducible normal hosted build/boot and existing tests; compare native SMP reference; demonstrate host primitive behavior (not AROS SMP); record host/kernel/glibc/compiler and blockers. |
| H1 | Secondary host thread lifecycle and CPU-local state | Logical IDs and local state verified, startup failure rollback and teardown pass. Keep scheduler-visible CPU count at one while the secondary only parks. Verify the ordinary mode. |
| H2 | Real atomics, CPU masks, affinity, IPI adapter and safe IRQ routes | Directed call/ack/drain, coalescing, masked pending IRQ, wake from idle, cancellation/exhaustion, host-only thread exclusion; memory ordering tests. |
| H3 | SMP scheduler integration and context handoff | Two CPU-bound guest tasks physically overlap on separate host CPUs; affinity, preemption on each vCPU, register/stack/exception integrity, no duplicate task execution, Wait/Signal/RemTask races. Restrict initial workload; migration separately qualified before enablement. |
| H4 | Hostcall/TLS/errno boundary and time/IRQ correctness | Guest task switching plus host operations, callback routing, errno independence, global time rates and per-vCPU accounting; no deadlock when host calls block or task is preempted. Audit direct bypasses; allow only qualified workload classes. |
| H5 | Hosted services and drivers | Audit/fix allocator, loader, CRT, host I/O, timer, disk/filesystem, graphics/input and network as relevant; boot/shutdown under normal hosted workload with controlled affinity expansion and regressions. |
| H6 | Integrated SMP qualification | Verify that the guest CPU count matches the Linux affinity mask, including sparse masks and the full host allocation. Run applicable upstream SMP tests, SysMon per-CPU graphs, C-Ray with one and two workers, repeated boots and single-CPU controls. |
| H7 | Independent consumer exercises and upstream delivery | Optional AROSTCP, inference, agents and Flow validation with pinned revisions; submit reviewed focused upstream-ready patches after each applicable accepted gate; H7 is not a mandatory dependency for their roadmaps. |

The boundaries are review gates, not calendar commitments. H2–H4 safety
prerequisites may be needed earlier for a minimal runnable path: never
defer correctness just to fit a stage. Prefer small reversible changes and
reuse existing contracts. No blanket assertion of SMP-safe services based
on success of H3.

Qualify scheduling and sizing independently. First prove that two
preemptible Exec tasks overlap on two distinct eligible host CPUs under
the same scheduler that will be used for larger guests. Then create the
worker set from the boot-time Linux affinity snapshot and verify the
actual online count with one CPU, a sparse two-CPU mask, intermediate
sizes where available, and the full allocation. Confirm that the single-CPU
mode remains available. If startup cannot bring the requested set online,
report the limitation and roll back the attempted SMP startup. Report CPUs
only after the scheduler can use them.

## H0 next actions

1. Coordinate with upstream maintainers and compare the pinned baseline to
   current master; inspect relevant in-flight SMP work.
2. Resolve shared aros-sdk active pair and workspace ownership; reproduce
   ordinary hosted single-CPU boot/test and native SMP reference when possible.
3. Map the scheduler/IRQ/CPU-local interfaces and all direct bypasses, produce
   a source-file responsibility map and review design alternatives.
4. Run host-only micro-probes for vCPU lifecycle, directed signals,
   per-thread signal stacks/context, TLS and timer/errno accounting. Record
   pass/fail, commands, negative controls and limitations.
5. Bring forward a minimal H1/H2 proposal for owner review. No upstream PR
   until it is complete and independently justified.

No implementation, performance estimate, compatibility guarantee or delivery
date is claimed. Gate updates belong in AI_context/current_state.md.
