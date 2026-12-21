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

| Topic | Origin | Status |
|---|---|---|
| Running-task migration when the source CPU has no other ready task (`core_Schedule` keeps a task whose affinity excludes its CPU) | Static reading of the shared x86 scheduler; hosted fix in patch 0045 | generic candidate: native latency/liveness not yet investigated |
| Lost migration wakeup: destination kicked before the source publishes the task on TaskReady | Patch 0045 | generic candidate: native CPUs have a periodic local timer, so native impact may be latency only |
| In-place rewrite of a task's affinity mask can be observed empty by lock-free readers | Review of 0045 | generic candidate |
| Hosted `KrnScheduleCPU()` switched the caller inside `Forbid()`/`Disable()` | Inherited hosted series (D1) | hosted-only: native x86 SMP uses a self-IPI and is correct; fixed in 0046 |
| `SetTaskAffinity()`: reschedule only CPUs concerned, kick the source CPU, fence between mask rewrite and state read | 0047 | generic candidate: shared task.resource code; native not built or run here |
| Scheduler port hooks `KRN_SCHED_LEAVE_EXCLUDED_CPU` / `KRN_SCHED_NOTIFY_MIGRATION()` | 0048 | generic candidate for native after investigating its migration latency |
| UNIX-hosted `timer.device` never allocated its SMP list and clock locks | 0050 (D6) | hosted-only (`arch/all-unix/timer`); native PC timer already allocates them |
| Hosted secondary slice on the thread CPU clock, no idle tick | 0051 (D8) | hosted-only |
| Atomic claim and withdrawal of the hosted online start; bounded worker join; a released worker runs no kernel code | 0052, 0055 (D5) | hosted-only (bootstrap) |
| unixio.hidd interrupt list protected only by `Disable()` against the SIGIO walk | 0053 + 0054 (D9; 0054 fixes 0053's deadlock: never hold a spinlock across a call that may wait for another CPU, such as `Signal()` with an exhausted IPI pool) | hosted-only module; the pattern (driver lists under `Disable()` shared with an interrupt on another CPU) is worth a review of native drivers, not investigated |
| Upstream SMP tests: MMap and IRQ 0 tests could report INVALID on ports without `KrnMapGlobal()` or a PIT; SmallPT needs libatomic; `exec/tasktest2` does not build for SMP | Suite run (`AI_context/evidence/H3/m2-upstream-suite-matrix.md`) | test-suite notes for discussion |
| `krnIPICallAlloc()` waits without bound for a free entry, also from interrupt context; any lock held across `Signal()` in a handler can deadlock against a CPU spinning for it inside `Disable()` | Found while fixing D9 (0054) | generic candidate: shared `rom/kernel` code; the pattern applies to native drivers; not investigated on native |
| tap.device and eth keep lists under `Disable()` only (D10) | Static review | hosted drivers; open, owner decision; tap is under active upstream development |

## Shared code: contract or architecture (owner's rule, 2026-12-21)

The aim is to enable and qualify hosted SMP, not to redesign Exec SMP. The
maintainer's SMP architecture stands (21200a1a87 and the SMP-Corrections
wiki page). Each patch that touches shared code states which it is:

- **Contract fix**: names the documented contract and how it was violated.
- **Architectural change**: is not consolidated before the owner has seen
  the justification, the alternatives, and the effect on native SMP and its
  scaling.

A solution that fits the existing design is preferred. 0060 is a contract
fix; its first version changed a locking decision and was withdrawn.
