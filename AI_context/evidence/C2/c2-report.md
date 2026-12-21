# Gate C2: report

Claude, 2026-12-21. Plan written before the changes: [c2-plan.md](c2-plan.md).
Design after C2: [docs/hosted-smp-design.md](../../../docs/hosted-smp-design.md).

## Changes

AROS branch `claude/hosted-smp-c2` (from `hostedsmp-m2`, `f2a63386b7`).
Project patches `0061`-`0063`; digest and tree in `patches/aros/README.md`.

| Patch | Commit | Change | Kind |
|---|---|---|---|
| 0061 | `3eb6a81663` | `AROS_LINUX_HOSTED_IPI` only in the SMP variant (`AROS_TARGET_PLATFORM`+`AROS_TARGET_SUFFIX` = `linux-x86_64-smp`); the ETask field kept for non-SMP hosted builds goes | platform adaptation (build) |
| 0062 | `510dd05976` | bring-up without staged modes or boot self-tests: one path, online with ≥ 2 eligible Linux CPUs, otherwise one CPU; `AROS_HOSTED_SMP=0` keeps one CPU; host interface `HOSTINTERFACE_SMP_VERSION` 23 with a trimmed `struct HostedIPI` (versions 7-22 refused); `kernel.c` 1919 → 864 lines, `h1_worker.c` → 898; the shared scheduler drops the hosted probes and calls the x86 bodies directly | platform adaptation (hosted) |
| 0063 | `2c3ff69fe6` | hosted bodies of `AllocCPUMask`, `ClearCPUMask`, `CPUInMask`, `FreeCPUMask`, `GetCPUMask`, `GetCPUCount`, `GetCPUNumber` move from `rom/kernel` to `arch/all-unix/kernel` overrides; the `rom/kernel` files are upstream's again | platform adaptation (placement) |

No shared contract changed, and no user-visible ABI changed. The `HostInterface`
between `AROSBootstrap` and the kernel is private to the hosted port: an M2
kernel and a C2 bootstrap do not mix, and the version check refuses
the pair.

Project: `experiments/run-guest-up.sh` loses the H1/H2 modes and their 28
serial checks, and fails any run that prints `[H1]`/`[H2]`/`[H3]`;
`run-d5-injection.sh` delays read 1 (the online request; it was read 3
behind two self-test round trips); `run-c2-requalification.sh`;
`check-up-equivalence.sh`; `verify-aros-series.sh` checks the `m2` or `c2`
baseline. `harness-m2/` keeps the M2 harness for the M2 binaries.

Not done, by decision (plan, "Not in C2"): the hosted IPI call path in
`signal.c` against the native `core_DoCallIPI`, the remaining scheduler
conditionals, and folding the series' own repairs (0053/0054/0058 and
others). None of them blocks M3; they belong to the final consolidation
after M4. Structures fixed at two CPUs stay for M3.

## The ordinary build

`experiments/check-up-equivalence.sh ~/AROS-hostedsmp-claude` (unifdef
without `AROS_LINUX_HOSTED_IPI` and `__AROSEXEC_SMP__`, against the base):

- `rom/`, shared with the native ports: what the UP kernel compiles equals
  upstream. The remaining textual differences compile to nothing in UP:
  - `kernel_ipicall.c` lies under `KRN_IPICALL`, which only the hosted
    IPI port header defines;
  - `spinlock.c`/`spinunlock.c` test `krnSpinEnabled`, which is defined
    only under the macro;
  - `kernel_intr.c` includes `kernel_evict.inc`, which defines
    `core_EvictTask` as FALSE, as upstream did inline;
  - `kernel_cpumask.h` holds unused inline helpers.

  `kernel_scheduler.c` and the seven CPU-mask files are byte-for-byte
  upstream after unifdef.
- `arch/all-unix` (hosted only). UP-visible, behaviour-preserving, from
  M1-M2:
  - `kernel_cpu.c`: errno saved before the clock read; a failed
    `host_GetTime` no longer accounts garbage time; `task_clock` and
    `context_errno` indirections;
  - `SUPERVISOR_COUNT` and `HOSTED_EXEC_FIELD` macros with upstream's
    expansion;
  - `schedulecpu.c`;
  - `preparecontext.c` reuses a context that already exists (UP never
    creates one in advance);
  - `hostlib.c` leaves the outputs untouched when `clock_gettime` fails;
  - `timer_init.c` takes upstream's `TimerClockLock`, a no-op without
    `__AROSEXEC_SMP__`.

  Intentional fixes for every build: the tap, eth and unixio concurrency
  fixes (D10, 0054, 0058), which are correct on one CPU too. The single
  `AROSBootstrap` contains `h1_worker.c`. An ordinary kernel never calls
  it: the UP kernel has no reference to `h2`. The `up` runs below use
  this bootstrap.
- UP kernel: `37a5e11fa67cb97b` (M2: `168dfe4b09c7720d`, which carried the
  dormant hosted SMP code).

## Removed self-tests and what covers each property now

| Boot self-test (M1-M2) | Covered by (run in this requalification) |
|---|---|
| IPI round trip cpu0→cpu1→cpu0; directed IPIs on both alternate stacks | every online boot: cross-CPU Signal/Wait (guest-m2: 256 round trips), SMP-SigRace, SMP-MultiWake |
| reschedule IPI marks only the selected CPU | guest-affmove (D4), SMP-Affinity, guest-m2 migration |
| directed IPI cancellation drops only the matching request | indirect: D5 withdrawal (request withdrawn before it was taken), guest-m2 RemTask of a running CPU 1 task. The primitive's own unit check is gone (see residual risks) |
| x86 spinlock atomics and kernel spinlock exclusion across CPUs | SMP-Lists, SMP-Sem, SMP-Stress, every online boot |
| supervisor depth on both CPUs; IPI return defers a forbidden switch | SMP-IntCtx, SMP-Preempt, guest-m2 RemTask inside Forbid |
| Exec syscall and switch on the boot CPU alternate stack; secondary bootstrap on its Exec stack | context test (preemption, XMM15, errno), guest-m2 migration of running and parked tasks |
| dispatch accounting with the host thread CPU clock | guest-m2 `processor.resource` load line on each boot |
| CPU 1 thread timer expires its quantum; both bootstrap tasks preempted | guest-m2 "ordinary CPU 1 tasks preempted and overlapped CPU 0", SMP-Preempt |
| host device signals stay blocked on CPU 1 | guest-unixio on each CPU, guest-tap and guest-tcp |
| CPU queries track the secondary's admission and withdrawal; bootstrap observed on TaskRunning and removed | guest-m2 CPU count (2 online, 1 after fallback), D5 series |
| H1 park / fail-startup modes | D5 injection (`fault-online.so`) on the production path |

## Requalification

Frozen artifacts in `~/aros-hostedsmp-runs-claude/artifacts-c2` (read-only):
bootstrap `526605353026ca34`, SMP kernel `813e7de41c427879`, UP kernel
`37a5e11fa67cb97b`; guest layer `smp-0060-tcp`, the same as in the M2
acceptance (guest test binaries unchanged). Script
`experiments/run-c2-requalification.sh`, two lanes of four host CPUs, run
2026-12-21 19:29-19:43 (14 min, 46 boots). Logs:
[logs/c2-requalification/](logs/c2-requalification/).

| Series | Configurations | Result |
|---|---|---|
| A. guest-m2 + guest-unixio, normal timer, without load | full, sparse, fallback, smp-one, up | 5/5 PASS |
| A. the same under host CPU load | full, sparse, fallback, smp-one, up | 5/5 PASS |
| C. upstream SMP suite, 23 tests | full | 22 ok; SMP-MMap fails (`KrnMapGlobal()` stub, the known limit, as in M2) |
| D5. online request delayed (`fault-online.so`, read 1) | 300 ms, 2.5 s, 8 s, never; 2.5 s under load | 5/5 PASS: two CPUs at 300 ms; withdrawn and joined at 2.5 s (with and without load); abandoned and reported at 8 s and never |
| D4. guest-affmove | full ×3 | 3/3 PASS; worst wake-up against a move 0.51 ms (M2: 1.3 ms), none above 1 ms |
| D11. guest-thistask | full ×3 | 3/3 PASS; 0 wrong in about 3.8 × 10⁹ calls |
| Network on tap: guest-tap, guest-tcp (AROSTCP) | full | PASS; TCP: servers on CPUs 0 and 1, 6613 connections, 108 MB, 0 errors |

Every run also passed the harness's own checks: no `[H1]`/`[H2]`/`[H3]`
line, `[SMP]` lines consistent with the configuration, a joined worker,
CPU counts 2 and 1 as expected, and the context, positive and negative
guest checks.

Not run, by plan: the M2 categories that C2 does not touch (H4
host-blocking, strict-timer runs, the eth network driver, repetitions
beyond the checkpoint tier). Their M2 results stand for the unchanged
code paths. C-Ray timing (roadmap, C2 item 5) has no M2 baseline: C-Ray
belongs to the M4 application qualification, so no timing comparison
exists to make.

Earlier smoke on intermediate builds (not counted) found two harness or
kernel issues, fixed before freezing:

- the bootstrap still required the removed self-test's IPI on both
  stacks at shutdown, which failed the fallback;
- the fallback message did not appear when the host gave one CPU.

## Residual risks and their relevance to M3

| Risk (M2 report) | M3 relevance | Proposed handling |
|---|---|---|
| Fixed two-CPU structures (one worker, `capacity = 2`, `secondary = 2`, `readiness[2]`/`stop[2]`) | **core of M3** | M3 work: sized from the eligible Linux CPUs |
| Global timer on CPU 0: `Disable()` on CPU 0 holds every CPU's tick | grows with N: more CPUs wait on one owner | assess in M3; a per-CPU tick for the quantum already exists (CPU 1). Global time stays on one owner unless evidence says otherwise |
| `krnIPICallAlloc()` waits without bound | more senders and targets in M3 | upstream finding; keep 0054's avoidance; consider a bounded wait with a diagnostic in M3 if N > 2 shows contention |
| IPI cancellation lost its unit self-test | the cancel path is used by D5 and RemTask; N targets widens it | a guest-level or host-side test in M3 if the cancel path changes |
| O2: Open/Close/Expunge under CPU-local `Forbid()` | more CPUs, same race window | upstream finding; not observed; not a C2/M3 blocker |
| `SetTaskPri()` reads the mask unlocked | none new | finding; tick-late effect only |
| `KrnMapGlobal()` stub (SMP-MMap) | none | outside SMP scope |
| AROSTCP concurrency not qualified | M3 runs it on more CPUs | keep the smoke (guest-tcp) in M3; qualification of the stack for M4 |
| eth.device / veth checksum | none (UP too) | upstream finding |
| G1 on arm, aarch64, riscv (D4) | none (hosted x86_64) | upstream finding |
| Host interface is private and versioned | none | a later bootstrap must accept the M3 interface version |

## M3 readiness

Ready to start M3 on approval, in our assessment:

- The production path is one bring-up with no self-tests, so M3 can
  rewrite it for N CPUs. The two-CPU structures are listed (design
  document, limits), and they are the M3 work itself.
- The ordinary build no longer compiles the hosted SMP code, so M3 cannot
  regress it by construction. The UP control stays in every run.
- The patch series and the qualified binaries are reproducible from this
  repository alone (`verify-aros-series.sh ... c2`).
- The qualification method is incremental: guest tests and the upstream
  suite are independent of the production code and run unchanged on N
  CPUs, except where they assume two. guest-m2, guest-affmove and
  guest-thistask name CPUs 0 and 1 and will need parameters in M3.

Risks to watch in M3, from the table above: the global timer owner as N
grows, `krnIPICallAlloc()` waits with more senders, and the IPI
cancellation path without its unit check. None of them blocks the start.
M3 not started.
