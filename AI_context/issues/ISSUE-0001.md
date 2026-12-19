---
id: ISSUE-0001
title: "H0: hosted SMP feasibility and baseline"
status: in_progress
priority: high
type: research
milestone: H0
created_at: 2026-12-17
updated_at: 2026-12-18
blockers: []
depends_on: []
---

## Why

Establish whether Linux hosted can reuse AROS native SMP semantics with a
bounded host adapter. The static audit identifies global state and the
host-call boundary as major risks, not evidence of runtime implementation.

## Scope and validation

- [x] Preliminary static audit against upstream ac8f846.
- [ ] Refresh upstream source and maintainer/in-flight change context.
- [x] Pin active SDK pair and register an isolated guest workspace.
- [x] Boot the unchanged single-CPU reference image and run the guest smoke test.
- [x] Build and link the single-CPU hosted kernel and boot it over the
  reference image.
- [ ] Compare the native SMP reference.
- [ ] Review scheduler interfaces and architecture-specific hooks; map exact
  file changes, IRQ/hostcall and CPU-local access paths.
- [ ] Run isolated host-only experiments on two worker threads using the tests
  in docs/validation.md. Evaluate alternatives and negative controls.
- [ ] Summarize limitations and proposed incremental patch boundary for review.

## Closure

Success: repeatable baseline plus recorded host-only evidence and explicit
design decisions/blockers sufficient to review H1. Rejected hypotheses are
valid research results. Failure: unresolved context/host TLS/interrupt safety
presented as working guest SMP. No code change to AROS upstream is authorized
by closing this research issue alone.

2026-12-17: initialized; no runs executed.

2026-12-18: [Host signal probe](../evidence/H0/host-signal.md) passed 100
runs and rejected the wrong-target control. The active pair was identified.
Compared the original audit to the locally recorded upstream ref in selected
Exec, kernel, Unix, PC and SMP test paths. Live upstream, source map and the
remaining host primitive experiments are open.

2026-12-18: [Single-CPU guest baseline](../evidence/H0/guest-up.md) passed
four reference boots and one boot with the incrementally rebuilt kernel.
The reference image plus a kernel overlay is the baseline for kernel-only
work. Rebuild and test additional components when a patch touches their
contracts.

2026-12-18: [Hosted scheduler boundary map](../../docs/source-audit.md#hosted-scheduler-boundaries)
records the CPU-local access paths, signal routes and context handoff.
Driver and host-call bypass inventory remains open.

2026-12-18: [Host CPU accounting probe](../evidence/H0/host-cpu-clock.md)
distinguished observer and worker time in 30/30 runs. Using the process
clock for the observer charged it the worker's CPU time in every control.

2026-12-18: [Host worker lifecycle](../evidence/H0/host-worker-lifecycle.md)
passed 100 normal parked-worker cycles and 100 injected startup failures.
Late delivery and guest integration are still open.

2026-12-18: [Nested signal delivery](../evidence/H0/host-signal.md#nested-alternate-stack-delivery)
passed 100 runs and rejected both negative controls 100 times each.
[H1 proposal](../../docs/h1-proposal.md) records the integration boundary
and guest acceptance checks for review. Full register preservation and
guest integration remain open.
