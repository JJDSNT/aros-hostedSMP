# Upstream contribution strategy

This is an independent research and staging repository. The canonical AROS
kernel and Exec stay in [aros-development-team/AROS](https://github.com/aros-development-team/AROS).
No fork of the whole operating system, duplicated scheduler or private
Sapience-specific kernel ABI is intended.

Read [CONTRIBUTING.md](https://github.com/aros-development-team/AROS/blob/master/CONTRIBUTING.md)
and [PULL_REQUESTS.md](https://github.com/aros-development-team/AROS/blob/master/PULL_REQUESTS.md)
before implementation. Significant changes should be discussed with the
upstream team. No PR has been opened and no maintainer endorsement is claimed.

Candidate sequencing for independent, focused patches (subject to upstream
review and evidence): portable contract extraction where necessary; hosted
CPU-local lifecycle foundations; hosted IRQ/IPI and scheduler integration;
hosted boundary/driver fixes; opt-in target variant and qualification. A
dependency chain should wait for prerequisites to be accepted rather than
opening stacked dependent PRs. Inseparable changes belong together. Preserve
existing normal builds and other native ports. Do not publish draft PRs under
the current upstream guidance.

Use AROS Public License and standard upstream copyright notice for
upstream-bound contributions as required by its rules. Preserve original
notices and licenses for any externally derived code and document provenance
and compatibility. No external code has been imported; no independent license
has been chosen for this planning repository. Do not make licensing promises
on the owner's behalf beyond applicable upstream contribution terms.

Before submission: focused diff, independent build and tests, actual target
coverage, limitations, relevant version/documentation updates, configure.in
and regenerated configure together where applicable, explicit rationale and
reproduction. Shared-code changes must consider 32/64-bit and LE/BE targets.
No claim of complete SMP or isolation unless explicitly proven.

Follow [aros-sdk POLICY](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md)
and [WORKFLOW](https://github.com/JJDSNT/aros-sdk/blob/main/WORKFLOW.md).
Experimental guest images and toolchains must not replace the central active
pair without its prescribed qualification and explicit user approval.

## Candidate generic fixes

Owner rule (2026-12-20): document candidates here with evidence and an
independent proposal; the owner approves before any contact with the
AROS maintainers. Status values: *hosted-only*, *generic candidate*
(needs native investigation), *proposed* (owner-approved for discussion).

*Origin* says who made the defect: **upstream** (there before this
series), **exposed** (upstream hosted code, correct on one CPU, wrong once
hosted SMP runs it) or **ours**. *Kind*: **contract** fix, **platform**
adaptation, **architecture** change, or **finding** (no patch). Details
stay in the linked evidence; D numbers are in
[ISSUE-0002](../AI_context/issues/ISSUE-0002.md). Unless a row says
otherwise, runtime evidence is hosted x86_64 only.

| Topic | Patches | Origin | Kind | Depends on | Evidence, open points |
|---|---|---|---|---|---|
| D4/G1, G3: a task woken or started while its affinity changes | 0060, with 0047 | upstream, found by reading; reproduced on hosted | contract | none by design; to be split from the hosted hooks | [analysis](../AI_context/research/d4-affinity-mask-paths.md); **finding only** for arm, aarch64, riscv |
| D4/G2: exclusion request lost to a try-lock | 0045, 0048, 0060 | ours | fold into the hook patch | scheduler hooks | same |
| Port hooks `KRN_SCHED_LEAVE_EXCLUDED_CPU`, `KRN_SCHED_NOTIFY_MIGRATION()` | 0048, 0060 | ours; whether native needs them is not investigated | platform | shared x86 scheduler | same |
| D1: hosted `KrnScheduleCPU()` switched inside `Forbid()`/`Disable()` | 0046 | ours | fold | hosted series | native is correct |
| D5: secondary start, withdrawal, fallback | 0049, 0052, 0055 | ours | platform | hosted bootstrap | [m2d](../AI_context/evidence/H3/m2d-owner-checks.md) |
| D6: hosted `timer.device` had no SMP locks | 0050 | exposed | platform | none | native PC timer has them |
| D8: secondary slice and idle tick | 0051 | ours | platform | hosted bootstrap | [global timer](../AI_context/research/global-timer-cpu0.md) |
| D9: unixio interrupt list under `Disable()` only | 0053, 0054, 0058 (one change: 0054 and 0058 repair 0053) | exposed | platform | none | [m2d](../AI_context/evidence/H3/m2d-owner-checks.md), [m2f](../AI_context/evidence/H3/m2f-migration-races.md); native drivers with the pattern not reviewed |
| D10: tap.device and eth.device lists | 0056, 0057 | exposed | platform (hosted drivers) | none | [m2e](../AI_context/evidence/H3/m2e-d10-network-drivers.md) |
| D11: another CPU's Exec state used after a move | 0059 | ours | fold into the hosted CPU-state patches | hosted bootstrap | [m2f](../AI_context/evidence/H3/m2f-migration-races.md) |
| M3: one guest CPU per eligible Linux CPU, partial fallback | 0064 | ours | platform | hosted bootstrap | [M3 report](../AI_context/evidence/M3/m3-report.md), [fallback](../AI_context/evidence/M3/fallback/README.md) |
| M3: hosted `krnIPIPortCanServe()` answered FALSE; two Disable()d CPUs with full IPI pools deadlocked (SMP-SigRace phase 3) | 0065 | ours | contract | hosted IPI port | [ipi-pool](../AI_context/evidence/M3/ipi-pool/README.md) |
| M3: hosted task state changes ran in task mode; `KrnSpinLock()`'s priority restore took TaskRunning while holding TaskReady (SMP-SoftInt hang) | 0066 | ours | platform | hosted Exec | [softint-deadlock](../AI_context/evidence/M3/softint-deadlock/README.md), backtraces kept |
| M3: `RemTask()` of a task marked while it switched away (in `Wait()`, or preempted) waited for ever: `core_Switch()` tombstoned it and nothing published TS_INVALID | 0067 | upstream (f70ea3aa5e eviction contract), found on hosted | contract | shared x86 scheduler and `kernel_evict` | [eviction-race](../AI_context/evidence/M3/eviction-race/README.md): hosted reproduced (4/4 hang) and fixed (6/6, 18 000 removals); **native pc by reading only**, not built or tested; other ports not changed |
| `KrnSpinLock()` restores priority with `SetTaskPri()` while holding the won lock: `SetTaskPri()` of a ready task could take TaskRunning while holding TaskReady | none | upstream | finding (hypothesis) | - | [softint-deadlock](../AI_context/evidence/M3/softint-deadlock/README.md#a-related-shared-code-exposure-static-analysis-only-not-tested); static, not reproduced on any port; out of M3 scope (owner) |
| `krnIPICallAlloc()` waits without bound; a lock held across `Signal()` can deadlock | none | upstream | finding | - | [m2d](../AI_context/evidence/H3/m2d-owner-checks.md); not investigated on native |
| O2: Open/Close/Expunge vectors under a CPU-local `Forbid()` | none | upstream | finding | - | [m2e](../AI_context/evidence/H3/m2e-d10-network-drivers.md); static |
| `SetTaskPri()` asks CPUs by an unlocked mask | none | upstream | finding | - | [analysis](../AI_context/research/d4-affinity-mask-paths.md); static |
| eth.device passes on unfinished checksums from a local veth (`CHECKSUM_PARTIAL`) | none | upstream | finding | - | [m2e](../AI_context/evidence/H3/m2e-d10-network-drivers.md#arostcp-smoke-2026-12-21-final-0060); same on UP |
| SMP tests: MMap and IRQ 0 could report INVALID; SmallPT needs libatomic; `tasktest2` does not build for SMP | none | upstream | finding | - | [suite](../AI_context/evidence/H3/m2-upstream-suite-matrix.md) |

Patches 0001-0045 that touch shared code are not classified yet (after M4).

## Shared code: contract or architecture (owner's rule, 2026-12-21)

The aim is to enable and qualify hosted SMP, not to redesign Exec SMP. The
maintainer's SMP architecture stands (21200a1a87 and the SMP-Corrections
wiki page). Each patch that touches shared code states which it is:

- **Contract fix**: names the documented contract and how it was violated.
- **Architectural change**: is not consolidated before the owner has seen
  the justification, the alternatives, and the effect on native SMP and its
  scaling.

A solution that fits the existing design is preferred. 0060 is a contract
fix; its first version changed a locking decision and was rejected.

## Preparing the submissions (after milestone 4)

The proposed PRs, their order, evidence and pending validations are in
[c4-plan.md](c4-plan.md) (2026-12-22, awaiting the owner's approval).

Owner, 2026-12-21: the final consolidation, patch organisation and PR
preparation come after milestone 4; gate C2 is a lean intermediate
cleanup. Until then every new finding and fix keeps its rationale current
in its evidence document and gets a row in the table above. Nothing goes to upstream (PR, issue
or other contact) without the owner's approval.

**Record per contribution.** The table above holds origin, kind and
dependencies. The linked evidence must answer the rest: problem and
consequence; code and architectures affected; why this solution;
alternatives and why not; experiments, negative controls and limits. A gap
is filled in the evidence document, not copied here.

**Strength of evidence** is always named: *run* (port and configuration),
*model* (protocol only), *compiled* or *syntax check*, *reading*. Only the
first is experimental proof.

**Our own defects are not presented as upstream fixes.** What this series
broke and repaired is folded into the patch that introduced it; the history
stays in this repository.

**Series to evaluate** (preliminary, no fixed number of patches or PRs):
general Exec SMP fixes; hosted SMP infrastructure; timing and scheduling;
hosted driver concurrency; tests and qualification tools. The final split
follows independence, dependencies and ease of review. General fixes should
be reviewable, and useful, without hosted SMP.

**Tone.** Collaborative: the maintainer may know constraints and history we
have not found. Solutions are proposals, and questions beyond hosted may be
offered as findings without an implementation.

**D4** needs the fullest rationale. It is kept in one place,
[d4-affinity-mask-paths.md](../AI_context/research/d4-affinity-mask-paths.md):
the races, the protocol, the rejected `TaskReadySpinLock` variant, the RC11
model with its controls and limits, and the state of each port. The hosted
reproduction is in [m2f](../AI_context/evidence/H3/m2f-migration-races.md).

## AROS PULL_REQUESTS.md (read 2026-12-22, after #2873 was closed)

The AROS repository has `PULL_REQUESTS.md` and `CONTRIBUTING.md` at its
root. Read them before every submission. The rules that matter here:

- **No dependent PRs.** A PR may not depend on another one under
  review. Wait for the base to merge, or submit an inseparable set as one
  PR. X-2 (#2873, built on top of #2871) was closed for this reason.
- **No drafts.** One logical change, and one component, per PR.
- **Copyright.** The notice reads
  `Copyright (C) <years>, The AROS Development Team. All rights reserved.`,
  with `(C)` and the year bumped.
- **Before submitting,** build the affected components and run the
  relevant tests. State the 32/64-bit and LE/BE targets tested and those
  not tested.
- **After submitting,** answer review requests promptly, or the PR is
  closed.
