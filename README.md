# AROS Hosted SMP

Research and staged development toward native symmetric multiprocessing (SMP)
in the AROS Linux hosted port.

The objective is to let ordinary AROS Exec tasks run concurrently on multiple
virtual CPUs backed by Linux threads, while retaining AROS scheduling, task
semantics, affinity, native APIs and the existing single-CPU hosted mode.
This is an independent upstream contribution initiative, not a Sapience
runtime or a second Exec implementation.

## Status

**Milestone 3 closed by the owner (2026-12-21), tag `hostedsmp-m3`.** On
Linux hosted x86_64 the SMP build brings one AROS CPU online per logical
CPU the Linux process may run on at boot (8 on the development host;
sparse affinity masks give dense guest IDs), and ordinary Exec tasks run
on all of them at once under the upstream Exec SMP scheduler. The
ordinary uniprocessor build is unchanged.

| Stage | State | Evidence |
|---|---|---|
| H0-H2: host probes, guest lifecycle, IPI transport | done | [H0](AI_context/evidence/H0/), [H1](AI_context/evidence/H1/), [H2](AI_context/evidence/H2/) |
| M1: CPU 1 in the Exec scheduler | done | [H3](AI_context/evidence/H3/guest-online-secondary.md) |
| M2: Exec and hosted services on two CPUs | closed by the owner, tag `hostedsmp-m2` | [M2 report](AI_context/evidence/H3/m2-acceptance-report.md) |
| C2: consolidation before M3 | closed by the owner, tag `hostedsmp-c2` | [C2 report](AI_context/evidence/C2/c2-report.md) |
| M3: every eligible Linux CPU | closed by the owner, tag `hostedsmp-m3` | [M3 report](AI_context/evidence/M3/m3-report.md) |
| M4: applications and regressions | in planning | [roadmap](docs/roadmap.md) |

- **AROS side.** 67 patches against upstream `4bdb4827f9` in
  [patches/aros/](patches/aros/README.md); `experiments/verify-aros-series.sh`
  rebuilds the tree from them and checks its digest. The fork branches
  (`claude/hosted-smp-m2`, `-c2`, `-m3` in JJDSNT/AROS) are copies.
- **Qualification.** Incremental, on frozen binaries, with negative controls
  for every defect fixed: guest tests in [experiments/](experiments/),
  the upstream SMP test suite, host-side fault injection for CPU start-up
  failures, and the uniprocessor build as control.
- **Design and limits.** [docs/hosted-smp-design.md](docs/hosted-smp-design.md).
  Global time and host device signals stay on CPU 0 (`Disable()` there
  delays other CPUs' timers); the CPU set is fixed at boot; SMP-MMap fails
  (a stub outside the SMP scope). Native SMP is not claimed.
- **Upstream.** Nothing has been submitted. Candidate fixes are classified
  in [docs/upstream.md](docs/upstream.md); the RemTask/Wait eviction race
  fix (generic, found here) is prepared as an independent candidate in
  [upstream/evict-wait-race/](upstream/evict-wait-race/README.md), pending
  the owner's approval. The consolidation of the series comes after M4.

Initial static comparison was recorded against upstream AROS master
[`ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`](https://github.com/aros-development-team/AROS/commit/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3);
the series is based on `4bdb4827f9d4103be334f62381a2b6b618a5a711`.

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
- [Roadmap and milestones](docs/roadmap.md)
- [Hosted SMP production design and limits](docs/hosted-smp-design.md)
- [AROS patch series](patches/aros/README.md)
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
