# AROS Hosted SMP

Research and staged development toward native symmetric multiprocessing (SMP)
in the AROS Linux hosted port.

The objective is to let ordinary AROS Exec tasks run concurrently on multiple
virtual CPUs backed by Linux threads, while retaining AROS scheduling, task
semantics, affinity, native APIs and the existing single-CPU hosted mode.
This is an independent upstream contribution initiative, not a Sapience
runtime or a second Exec implementation.

## Status

**Shared scheduler tested on one Exec CPU (2026-12-19).** Initial static comparison is recorded
against upstream AROS master
[`ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`](https://github.com/aros-development-team/AROS/commit/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3).
Concurrent Exec scheduling, performance results and upstream acceptance
remain pending.

The first [H0 Linux host probe](AI_context/evidence/H0/host-signal.md)
verified directed signals and per-thread alternate signal stacks.
The [single-CPU guest baseline](AI_context/evidence/H0/guest-up.md)
passed four boots of the qualified SDK image and one boot with an
incrementally rebuilt kernel.
The [H1 guest lifecycle test](AI_context/evidence/H1/guest-lifecycle.md)
started, parked and joined a secondary Linux thread inside the hosted
guest while Exec remained single-CPU.
The [H1 AROS patch](patches/aros/0001-linux-hosted-parked-secondary.patch)
is kept in this repository. The [H2 host probe](AI_context/evidence/H2/host-ipi.md)
verified that one coalesced wake can preserve two independently posted requests.
The [guest tests](AI_context/evidence/H2/guest-ipi.md) use the shared AROS
IPI queue in both directions. They also verify guarded alternate signal
stacks and register preservation across one-CPU Exec preemption.
The [H3 guest tests](AI_context/evidence/H3/guest-shared-scheduler.md)
exercise the shared x86 scheduler with real tasks on CPU 0 and check
private Exec state on the parked secondary through the IPI path.

Initial target: Linux hosted x86_64. The first scheduling test uses two
vCPUs. The final experimental SMP configuration discovers the host
allocation at every boot and exposes one online AROS vCPU per logical CPU
available to the Linux process. Preserve ordinary single-CPU builds.

## Architectural direction

- Reuse upstream Exec SMP semantics and existing common IPI and spinlock
  infrastructure; adapt the scheduler without maintaining a divergent copy.
- Investigate one Linux thread per virtual CPU; keep individual AROS tasks
  under Exec scheduling rather than mapping every task to a host thread.
- Make the hosted backend explicit: per-vCPU state, context switching,
  thread-directed interrupts, scheduling ticks, CPU lifecycle and safe
  host-call boundaries.
- Keep unqualified drivers and services on a controlled compatibility path
  until audited. Affinity alone is not a proof of safety.
- Keep the initiative independent of Sapience, with optional later consumer
  qualification of AROSTCP, Inference, Agents and Flow.

## Documentation

- [Research baselines and source audit](docs/source-audit.md)
- [Candidate architecture and open decisions](docs/architecture.md)
- [Incremental roadmap H0–H7](docs/roadmap.md)
- [H1 parked-secondary proposal](docs/h1-proposal.md)
- [Validation and acceptance plan](docs/validation.md)
- [Upstream contribution strategy](docs/upstream.md)
- [Operational tracker and current state](AI_context/current_state.md)
- [Contributor/agent guidance](AGENTS.md)

## Upstream and development

The canonical OS sources remain in [aros-development-team/AROS](https://github.com/aros-development-team/AROS).
Use the shared [aros-sdk](https://github.com/JJDSNT/aros-sdk) environment policy.
Do not vendor or fork the entire operating system into this planning repository.
Future patches should be proposed in focused upstream-compatible changes after
technical review and reproducible qualification.

This repository contains original project documentation and experiments. No
standalone software license is selected yet; upstream-bound code must follow
AROS licensing and contribution rules, and any external code must retain its
applicable terms. See [upstream strategy](docs/upstream.md).
