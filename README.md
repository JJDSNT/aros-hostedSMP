# AROS Hosted SMP

Research and staged development toward native symmetric multiprocessing (SMP)
in the AROS Linux hosted port.

The objective is to let ordinary AROS Exec tasks run concurrently on multiple
virtual CPUs backed by Linux threads, while retaining AROS scheduling, task
semantics, affinity, native APIs and the existing single-CPU hosted mode.
This is an independent upstream contribution initiative, not a Sapience
runtime or a second Exec implementation.

## Status

**Research / planning (2026-12-17).** Initial static comparison is recorded
against upstream AROS master
[`ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`](https://github.com/aros-development-team/AROS/commit/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3).
No SMP hosted code, build, runtime test, performance result or upstream
acceptance has been demonstrated yet.

Initial target: Linux hosted x86_64; experimental two-vCPU operation.
Preserve ordinary single-CPU builds. Expand only after evidence.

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

This repository currently contains original project documentation only. No
standalone software license is selected yet; upstream-bound code must follow
AROS licensing and contribution rules, and any external code must retain its
applicable terms. See [upstream strategy](docs/upstream.md).
