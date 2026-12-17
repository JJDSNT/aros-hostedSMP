---
id: ISSUE-0001
title: "H0: hosted SMP feasibility and baseline"
status: backlog
priority: high
type: research
milestone: H0
created_at: 2026-12-17
updated_at: 2026-12-17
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
- [ ] Pin active SDK pair and registered workspace; build and boot unchanged
  single-core hosted target, run baseline tests.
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
