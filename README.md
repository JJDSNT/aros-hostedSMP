# AROS Hosted SMP

Research and staged development toward native symmetric multiprocessing (SMP)
in the AROS Linux hosted port.

The objective is to let ordinary AROS Exec tasks run concurrently on multiple
virtual CPUs backed by Linux threads, while retaining AROS scheduling, task
semantics, affinity, native APIs and the existing single-CPU hosted mode.
This is an independent upstream contribution initiative, not a Sapience
runtime or a second Exec implementation.

## Status

**Milestone 4 accepted by the owner (2026-12-22), tag `hostedsmp-m4`.
C4, the final consolidation and the upstream contributions, is under way.**
- **What runs.** On Linux hosted x86_64 the SMP build brings one AROS CPU
  online per logical CPU the Linux process may run on at boot: 8 on the
  development host, and sparse masks give dense guest IDs. Ordinary Exec
  tasks run on all of them at once under the upstream Exec SMP
  scheduler.
- **Applications are usable at the same time on 8 CPUs:**
  - C-Ray renders 2.5 times faster with 8 threads than with one, with
    identical images;
  - SysMon shows each CPU's load;
  - Workbench and file work stay responsive during the render.
- **The ordinary uniprocessor build is unchanged:** its kernel is bit for
  bit the M3 one.
- **Next.** C4 follows the [Roadmap Express](docs/roadmap-express.md),
  the critical path to submitting hosted SMP: the x86_64 stack-call fix,
  then the compartmentalised hosted SMP port.
  - The other contributions stay planned in [docs/c4-plan.md](docs/c4-plan.md)
    and do not block it.
  - Each submission needs the owner's approval. The first one ready is the Contrib C-Ray fix
  ([upstream/contrib-c-ray-cores](upstream/contrib-c-ray-cores/README.md)).
  Per-task CPU usage is planned as its own contribution
  ([plan](docs/task-cpu-usage-plan.md)).

| Stage | State | Evidence |
|---|---|---|
| H0-H2: host probes, guest lifecycle, IPI transport | done | [H0](AI_context/evidence/H0/), [H1](AI_context/evidence/H1/), [H2](AI_context/evidence/H2/) |
| M1: CPU 1 in the Exec scheduler | done | [H3](AI_context/evidence/H3/guest-online-secondary.md) |
| M2: Exec and hosted services on two CPUs | closed by the owner, tag `hostedsmp-m2` | [M2 report](AI_context/evidence/H3/m2-acceptance-report.md) |
| C2: consolidation before M3 | closed by the owner, tag `hostedsmp-c2` | [C2 report](AI_context/evidence/C2/c2-report.md) |
| M3: every eligible Linux CPU | closed by the owner, tag `hostedsmp-m3` | [M3 report](AI_context/evidence/M3/m3-report.md) |
| M4: applications and regressions | accepted by the owner, tag `hostedsmp-m4` | [M4 report](AI_context/evidence/M4/m4-report.md) |
| C4: final consolidation and upstream | approved, in progress: [audit](patches/aros/AUDIT.md) done | [C4 plan](docs/c4-plan.md) |

- **AROS side.** 71 patches against upstream `4bdb4827f9` in
  [patches/aros/](patches/aros/README.md); `experiments/verify-aros-series.sh`
  rebuilds the tree from them and checks its digest. The fork branches
  (`claude/hosted-smp-m2`, `-c2`, `-m3` in JJDSNT/AROS) are copies; the M4
  branch is local, and this repository is authoritative.
- **Using several CPUs.** By the maintainer's design, a program and its
  threads stay on CPU 0 unless asked. The new `RunOn` command (see
  [tools/RunOn.c](tools/RunOn.c)) starts a program on any CPU or on a
  chosen set: `RunOn ANY c-ray -j 8`.
- **Qualification.** Incremental, on frozen binaries, with negative controls
  for every defect fixed: guest tests in [experiments/](experiments/),
  the upstream SMP test suite, host-side fault injection for CPU start-up
  failures, and the uniprocessor build as control.
- **Design and limits.** [docs/hosted-smp-design.md](docs/hosted-smp-design.md).
  Global time, host devices and the X11 display stay on CPU 0. The CPU set
  is fixed at boot. SMP-MMap fails (a stub outside the SMP scope).
  - SysMon's per-task CPU % is not computed on hosted.
  - One boot crash under extreme host load is a recorded risk
    ([M4 report](AI_context/evidence/M4/m4-report.md)).
  - Large-file reads hang under overlayfs (BUG-0002, not SMP).
  - Native SMP is not claimed.
- **Upstream.** Nothing has been submitted.
  - The [C4 plan](docs/c4-plan.md) proposes the PRs in order: the
    smallest independent fixes first (x86_64 stack-call thunk, eviction
    race, hosted driver locks, affinity contract, RunOn), then the shared
    prerequisites, then hosted SMP itself.
  - Candidates are classified in [docs/upstream.md](docs/upstream.md).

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
- [Roadmap Express: critical path to the hosted SMP submission](docs/roadmap-express.md)
- [C4: final consolidation and PR plan](docs/c4-plan.md)
- [C4: AROS target patterns and compartmentalisation](docs/c4-architecture-patterns.md)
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
