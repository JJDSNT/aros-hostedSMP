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
   **Closed 2026-12-21** (owner), baseline tag `hostedsmp-m2`; see
   [the acceptance report](../AI_context/evidence/H3/m2-acceptance-report.md)
   and [patches/aros/README.md](../patches/aros/README.md).
3. **Match the host's eligible CPU count.** Start one scheduler-visible
   vCPU per logical CPU available to the Linux process at boot. Assign
   dense guest IDs even for sparse Linux affinity masks. Verify counts
   and active scheduling with one, two and more eligible CPUs where
   available, including the full allocation.
   **Closed 2026-12-21** (owner), baseline tag `hostedsmp-m3`: one guest CPU per
   eligible Linux CPU (8 on this host; sparse masks give dense IDs),
   patches 0064-0067; see the
   [M3 report](../AI_context/evidence/M3/m3-report.md).
4. **Qualify applications and regressions.** Show per-CPU load in SysMon
   or an equivalent monitor. Run C-Ray with multiple workers, verify the
   rendered output and confirm work runs across vCPUs. Repeat the normal
   hosted uniprocessor boot and its regression checks.
   **Accepted 2026-12-22** (owner), tag `hostedsmp-m4`. See the
   [M4 report](../AI_context/evidence/M4/m4-report.md): patches 0068-0071,
   RunOn, C-Ray at 2.5× with 8 threads, the simultaneous-use demo, and one
   boot crash under extreme host load recorded as a risk.
5. **C4: final consolidation and upstream contributions.** See the
   [plan](c4-plan.md), approved 2026-12-22 and in progress.

Completion requires the guest to expose and use the same number of
logical CPUs available to the Linux process at boot.

A consolidation gate (C2, below) separates milestones 2 and 3 and must be
approved by the owner before milestone 3 starts. Milestone 3 must also
replace every structure fixed at two CPUs (the single secondary worker,
`hosted_online_cpus = 2`, the `cpu > 1` admission refusal and the
two-entry diagnostics) with structures sized from the boot-time CPU set.
Two CPUs are a run and qualification configuration, not an architectural
limit.

## Working principles for every milestone

Adopted by the owner on 2026-12-20. They apply to milestone 2 and to every
later milestone and gate, not only to the current one.

1. **Acceptance criteria before qualification.** Each milestone gets
   objective, measurable and reproducible criteria (cases, configurations,
   repetitions, failure definition) written down before its qualification
   runs. A later change to the criteria is recorded with its reason.
2. **Repetition and host load.** Qualification repeats each configuration
   (see the per-milestone criteria) and also runs under host CPU
   contention and Linux scheduling variation (competing CPU-bound host
   processes, sparse and narrow affinity masks). Evidence records the run
   count, duration, configuration, load condition and every failure. A
   single passing run is never evidence of stability.
   Testing is tiered so that the cost stays proportional (owner feedback,
   2026-12-20: the first 200-boot matrix took about 50 minutes and was
   judged excessive for routine work):
   - *smoke*: one boot per configuration after each change (about 1 min);
   - *checkpoint*: five boots per configuration without load before a
     patch is recorded (about 5 min);
   - *acceptance*: incremental (owner, 2026-12-21). A result obtained on
     the same artifacts under the same conditions counts; the formal step
     only completes what is not yet covered, with repetitions where races
     and failure paths are, and is expected to take tens of minutes, not
     hours. No fixed boot count is a goal; the goal is enough confidence
     to close the milestone. Applies to every later milestone.
3. **Independent qualification programs.** Guest tests stay outside the
   production kernel and Exec, in `experiments/`, and form a permanent
   regression suite. They use only public Exec, kernel.resource,
   task.resource and DOS interfaces where possible, so the same binary
   runs on UP hosted, SMP hosted and, when applicable, native SMP. The
   upstream `developer/debug/test/smp` suite is used alongside them.
4. **Early upstream discussion.** Fixes that may be generic are recorded in
   [upstream.md](upstream.md#candidate-generic-fixes), separate from hosted
   particularities, with evidence and an independent proposal each. The
   owner reviews every proposal before any external contact.
5. **Consolidation gates.** Before each new milestone that widens scope,
   a gate reviews the architecture, removes or isolates diagnostics,
   reduces hosted-only conditionals in shared code, updates documentation
   and requalifies function and performance against the previous
   baseline.

### Architectural principles

- **Diagnostics are not production code.** Removing the kernel self-tests
  and the diagnostic-only modes (`AROS_HOSTED_H1`/`AROS_HOSTED_H2`
  selections, bootstrap probes) from the kernel is a requirement for
  upstream submission. They survive as external qualification tools.
- **One shared scheduler.** Native and hosted SMP keep a common scheduler
  and Exec implementation. When a defect may be common, investigate its
  origin and prefer a generic fix that is compatible with both. Hosted
  particularities stay in platform mechanisms (signals, host threads,
  host timers) behind the existing port hooks. A defect found in hosted is
  not assumed to exist on native SMP without investigation.
- **No provisional fixes that block later evolution.** A fix that only
  works for two CPUs or only for one diagnostic mode is not accepted into
  the production path.

## Milestone 2 acceptance criteria

Direction approved by the owner on 2026-12-20, with the complements below.
Earlier wording kept for traceability; the complements take precedence. Configurations: SMP kernel with the
full Linux mask, SMP kernel with a sparse two-CPU mask, SMP kernel in
online mode with a one-CPU mask (UP fallback), SMP kernel in one-CPU mode
and the ordinary UP kernel as control.

| Area | Criterion |
|---|---|
| Baseline | The Codex matrix at patch 0045 reproduces on Claude's builds before any change. |
| Existing checks | `guest-up` and `guest-context` pass in every configuration. |
| Spinlocks | No lost update or torn read with two writers per CPU; contention observed. |
| Exec semaphores | Exclusive and shared semaphores keep their invariant across CPUs; the UP control passes the same program. |
| Message ports | PutMsg/ReplyMsg round trips between tasks on both CPUs lose or duplicate nothing. |
| Priority inversion | Pinned inversion behaves as on one CPU (bounded by the medium task); an idle second CPU resolves it when the low task may migrate. |
| Exec contracts | `Forbid()` and `Disable()` are never broken by scheduler requests from another CPU or from task.resource; checked by a negative-control test. |
| Affinity | No transiently empty mask is acted on; migration wakeups are not lost; no syscall is issued while a scheduler spinlock is held. |
| Hosted services | DOS file I/O on the host filesystem, the allocator and timer.device run from processes on each CPU without errors or misplacement. |
| UP fallback | Online mode with fewer than two eligible host CPUs, or a secondary that does not come online, continues with one CPU and reports it. |
| Repetition | At a formal close, at least 10 boots per configuration without load and 10 under host CPU contention (more for race and recovery tests), plus UP control boots: zero failures and zero timeouts. |

Defects found in the inherited series are recorded separately from
regressions introduced by new patches.

Owner complements (2026-12-20):

1. **Upstream SMP suite.** Run `developer/debug/test/smp` on hosted and
   record each incompatibility, limitation and behavioural divergence.
2. **Global timer.** Qualify rate, precision and stability, and show that
   no timer event is duplicated or lost with two CPUs.
3. **Blocking host calls (H4).** Show whether a blocking host operation
   stops the other CPU, the scheduler or system responsiveness.
4. **Hosted drivers.** Keep a coverage matrix of the hosted drivers and
   services and mark those that need SMP-specific qualification.
5. **D4 stays open** until every read and write path of a task's affinity
   mask is shown to preserve the required invariants. Fences and
   try-locks alone are not proof.
6. **D5 timeout path** is qualified with a controlled fault injection,
   preferably outside the production kernel.
7. **Spinlock contention** must reach an effective, measured level of
   contention; a low-contention run is not evidence.
8. **Native SMP** validation of shared changes remains a pending
   requirement. No compatibility is claimed without native build and
   run evidence.

Repetition: ten runs per configuration are the reference for a formal
close, not a ceiling. Concurrency, race and fault-recovery tests get a
load proportional to the identified risk. The 200-run matrix at 0049 is
kept as evidence; the comprehensive matrix is reserved for formal gates,
and development uses targeted tests.

## Consolidation gate C2 (between milestones 2 and 3)

Mandatory, approved by the owner before milestone 3 starts. Owner,
2026-12-21: a lean, intermediate consolidation, limited to the cleanup and
stabilisation needed to enter milestone 3 safely. The final consolidation
of the series, the patch organisation and the preparation of the PRs come
after milestone 4; the technical rationale is kept current meanwhile.

1. Separation of diagnostics: kernel self-tests and diagnostic modes move
   to external tools or are removed from the production path.
2. Reduction of `AROS_LINUX_HOSTED_IPI` conditionals in shared code to
   port hooks or generic fixes, where milestone 3 needs it.
3. Fold this series' own defects and their repairs where they would
   otherwise be carried into milestone 3 (for example 0053, 0054, 0058).
4. Documentation of the production design and of the remaining limits.
5. Functional and performance requalification against the milestone 2
   baseline (milestone 2 suite, C-Ray timing, UP control).

Done 2026-12-21 ([report](../AI_context/evidence/C2/c2-report.md), patches
0061-0063): items 1, 2 (the macro only in the SMP variant; CPU-mask bodies
moved to unix overrides), 4 ([hosted-smp-design.md](hosted-smp-design.md))
and 5 (incremental, 46 boots; no C-Ray baseline exists before M4). Item 3
was deferred by plan: no repair of ours blocks milestone 3.

Sequence after milestone 3 (owner, 2026-12-21): formal M3 acceptance;
M4; definitive consolidation of the series; technical independence and
dependencies between the contributions; further qualification needed for
upstream (for example the native pc-x86_64 SMP build under QEMU, KVM or
TCG, for the eviction-race fix); definitive PRs. Which fixes go upstream
independently and which stay with the hosted implementation is decided
after M4, on the whole set of changes.

Moved to after milestone 4: the architectural review of the whole series
for upstream, the classification of 0001-0045, and the organisation of the
contributions ([upstream.md](upstream.md#preparing-the-submissions-after-milestone-4)).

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
