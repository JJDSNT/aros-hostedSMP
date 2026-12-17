# Current state — aros-hostedSMP

2026-12-17: project initialized at the owner's request as an independent
research and development staging repository for Linux hosted SMP.

- H0 static source audit performed against upstream
  `ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`; see [audit](../docs/source-audit.md).
- Leading hypothesis: host pthread per AROS virtual CPU, upstream SMP task
  semantics, opt-in experimental Linux x86_64 variant. Architecture and
  host primitive selection remain provisional.
- No AROS build, host PoC, code patch, guest SMP test, benchmark or upstream
  discussion/acceptance has occurred in this project.
- H0 remains open; H1–H7 are pending. Normal hosted mode and native upstream
  ports must remain unaffected.
- Next: [ISSUE-0001](issues/ISSUE-0001.md), compare current upstream, pin
  environment, build existing single-CPU baseline, source map and host-only
  experiments before proposing H1/H2 changes.
- [Risk register and architecture](../docs/architecture.md) /
  [roadmap](../docs/roadmap.md) / [validation](../docs/validation.md).
- Shared SDK environment policy applies; no workspaces, images or current
  toolchain pairs changed by this documentation-only initialization.
