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
  top of X-1. Fork branch `claude/hosted-smp-x2` at `34c574988d` (local,
  not published). Not submitted: upstream submission needs the owner's
  approval.
- **Result.** x1 followed by x2 applied to the base gives git tree
  `d4bdd968fdc75b781d1e8c87a61907e7a8dcbc06`. That is the series tip, and
  the same tree as the qualified C4 WIP `762e764c4b`.
- **Structure and per-commit checks.** See
  `AI_context/evidence/C4/x2-series.md`.
- **Qualification.** See
  `AI_context/evidence/C4/x2-final-qualification.md`.
- **Footprint.** Outside `arch/all-unix` and `arch/all-linux`, x2 touches
  only `configure.in` and `configure`.
