# C4: the upstream-bound series (Roadmap Express)

Unlike `0001`-`0071` (the experimental history, on `4bdb4827f9`), these
are the consolidated commits prepared for upstream. Each file is
`git show` of one commit: its message, then the diff. Apply them in name
order with `git apply`.

- **Upstream base.** `aros-development-team/AROS` `d02e9b6ff6`.
- **`x1/0001`.** The stack-call thunk keeps `%xmm0-7`. Submitted as
  upstream PR #2871 (owner-authorised, 2026-12-22). Fork branch
  `claude/x86_64-stackcall-fp` at `0a4d195b82`.
- **`x2/0001`-`0011`.** Linux x86_64 hosted SMP, as bisectable commits on
  top of X-1. Upstream branch `linux-hosted-smp` at `bb0bf10fe7`, published
  in the fork and submitted as upstream PR #2873
  (https://github.com/aros-development-team/AROS/pull/2873, 2026-12-22).
  It includes the owner-approved revision of the boot messages and
  `AROS_HOSTED_SMP`.
- **PR description:** [`x2-pr-description.md`](x2-pr-description.md),
  as submitted.
- **Result.** x1 followed by x2 applied to the base gives git tree
  `23c2f5dfcefc47dd8311986fc5559cae16bc46f6`, the tree of
  `linux-hosted-smp`, checked with a detached worktree. It is the
  qualified tree (`762e764c4b`, tree `d4bdd968fd`) plus the message
  revision, which was validated separately.
- **Structure and per-commit checks.** See
  `AI_context/evidence/C4/x2-series.md`.
- **Qualification.** See
  `AI_context/evidence/C4/x2-final-qualification.md`.
- **Footprint.** Outside `arch/all-unix` and `arch/all-linux`, x2 touches
  only `configure.in` and `configure`.
