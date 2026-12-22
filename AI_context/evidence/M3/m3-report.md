# Milestone 3: acceptance report

Claude, 2026-12-21. Plan and criteria, written before the work:
[m3-plan.md](m3-plan.md). Design after M3:
[docs/hosted-smp-design.md](../../../docs/hosted-smp-design.md).

**Goal (roadmap).** Start one scheduler-visible vCPU per logical CPU
available to the Linux process at boot, with dense guest IDs for sparse
masks, respecting the host affinity. "Completion requires the guest to
expose and use the same number of logical CPUs available to the Linux
process at boot."

**Accepted by the owner on 2026-12-21** (baseline tag `hostedsmp-m3`).

**Verdict proposed to the owner.** Every M3 criterion passes on the frozen
binaries `artifacts-m3r`, with full 8, lane 4, sparse 4, pair 2, fallback 1,
smp-one and up. Three defects that only more than two CPUs expose were
found and fixed:
- an IPI pool contract fix, 0065;
- a hosted task-state context, 0066;
- an upstream eviction race, 0067.

The known limits are listed below. Native SMP is not claimed.

## Changes

AROS branch `claude/hosted-smp-m3` (from `hostedsmp-c2`, `2c3ff69fe6`), at
`c927d5e812`, git tree `ddbdadea95c8…`. Project patches `0064`-`0067`.
`experiments/verify-aros-series.sh … m3` applies all 67 patches to the
upstream base and reproduces the tree: digest
`0fca4a6c875467be17c35f3a8ff66cae5151f53a41f059756806d655d09d31ce`, PASS. The
`c2` baseline also still reproduces.

| Patch | Commit | Change | Kind | Evidence |
|---|---|---|---|---|
| 0064 | `ba006d99e4` | one vCPU worker per eligible Linux CPU, guest CPU k on the k-th in ascending order; per-worker state and per-target IPI admission; CPUs brought online in order with dense counts; partial fallback with rollback; descending shutdown; host interface 24 | platform adaptation (hosted) | [fallback](fallback/README.md) |
| 0065 | `08b9c7e51b` | hosted `krnIPIPortCanServe()` says whether the thread has the IPI signal blocked, as `kernel_ipicall.h` asks of every port | **contract fix** (hosted port) | [ipi-pool](ipi-pool/README.md) |
| 0066 | `5009a601f8` | hosted task state changes run in supervisor mode, as the native `SC_X86RESCHEDTASK` system call does | platform adaptation | [softint-deadlock](softint-deadlock/README.md) |
| 0067 | `c927d5e812` | `core_Switch()` completes the eviction of a task that another CPU's `RemTask()` marked while it was already switching away; one helper (`core_EvictComplete()`) for both paths | **contract fix in shared code** (upstream f70ea3aa5e) | [eviction-race](eviction-race/README.md) |

No user-visible ABI changed. The host interface between `AROSBootstrap` and
the kernel is private to the hosted port: version 24, and the SMP kernel
accepts only its own version.

The ordinary build:
- the UP kernel built from the M3 tree is bit for bit the C2 UP kernel
  (`37a5e11fa67cb97b`);
- `check-up-equivalence.sh` output is in `up-equivalence.txt`;
- the M3 changes in `rom/` are under `__AROSEXEC_SMP__`, or in
  `exec_util.c` under `AROS_LINUX_HOSTED_IPI`.

## Defects found and how

| Defect | How it showed | Negative control | With the fix |
|---|---|---|---|
| IPI pool deadlock between two Disable()d CPUs (0065) | upstream SMP-SigRace phase 3, which needs 3 or more CPUs, so C2 never ran it | 3 of 3 FAIL "IPI pool exhaustion deadlock" (2 production, 1 measurement kernel) | 3 of 3 PASS; suite on 8 CPUs |
| TaskReady/TaskRunning ABBA (0066) | SMP-SoftInt part 4 hang with 4 or more CPUs | 5 hung of 6, captured under gdb: owners, waiters, frames | 8 of 8 PASS, then the suite twice |
| RemTask/Wait eviction race (0067) | 4 hangs in about 45 boots of the first qualification, all in the guest-up every-CPU check | captured under gdb; `guest-remwait`: 4 hung of 4 | 6 of 6 PASS (2 and 4 CPUs), 3 of 3 on 8 CPUs; 27 000 removals in all |

The CanServe fix (0065) is not the cause of the SoftInt hang (0066): that
hang also happens on a kernel without it.

## Qualification on frozen binaries

Two runs, incremental.

**1. `artifacts-m3`** (bootstrap `38eebbbbccbda5bb`, SMP `0a0984a43e640a37`,
UP `37a5e11fa67cb97b`), `experiments/run-m3-qualification.sh`,
20:51-21:34 (43 min). Logs: [logs/m3-qualification/](logs/m3-qualification/).

**2. `artifacts-m3r`** (the same with SMP `58745269782e9e8f`, the 0067
kernel), `experiments/run-m3-requalification.sh`, 21:52-22:12 (20 min),
only the complement. Logs: [logs/m3-requalification/](logs/m3-requalification/).

| Series | Configurations | Run 1 (`m3`) | Run 2 (`m3r`) | Counted |
|---|---|---|---|---|
| A. guest-m2 + guest-unixio, every configuration, without load | full 8, lane 4, sparse 4 (0,3,5,7), pair 2, fallback 1, smp-one, up | 6/7 (pair hung: 0067) | **7/7 PASS** | run 2 |
| A. the same under host CPU load | as above | **7/7 PASS** | full: PASS | run 1, full also run 2 |
| C. upstream SMP suite, 23 tests | full 8 | SigRace, SoftInt ok; Proc and IrqChurn hung (0067); MMap fails | **22 ok**; SMP-MMap fails (known limit) | run 2 |
| R. guest-remwait (3000 removals each) | full 8 ×3 | — | **3/3 PASS** | run 2 |
| D4. guest-affmove | full ×3 | 3/3 PASS, worst 562 µs | **3/3 PASS** | both |
| D11. guest-thistask | full ×3 | 2/3 (run 2 hung: 0067) | **3/3 PASS** | run 2 |
| D5. online request delayed, CPU 1 | 300 ms, 2.5 s, 8 s, never; 2.5 s under load (4-CPU lanes) | **5/5 PASS** | — | run 1 |
| D5. online request delayed, last CPU (7 of 8) | 300 ms, 2.5 s, 8 s, never | **4/4 PASS** | — | run 1 |
| D5. vCPU thread creation fails | CPU 7 of 8 (and CPUs 1, 2, 3 in 4-CPU lanes, before the freeze, same binaries) | **PASS** (4/4) | — | run 1 |
| H4. guest-hostblock | full 8 | **PASS** | — | run 1 |
| Network on tap: guest-tap, guest-tcp (AROSTCP) | full 8 | **PASS**: AROSTCP echo on every CPU | — | run 1 |

Every run also passed the harness's own checks:
- the guest CPU count equals the run's Linux count;
- `[SMP] guest CPU k pinned to Linux CPU <k-th eligible>` for each k, and
  the boot CPU pinned;
- `PASS: tasks pinned to each of the N CPUs ran at the same time`;
- `[SMP] Exec scheduler active on N online CPUs`;
- secondaries leave from N-1 down to 1, and `joined: N-1`;
- the context, positive and negative guest checks;
- the expected fallback lines and counts in D5.

### Why the run-1 results not repeated still stand

0067 changes what runs only when `core_Switch()` takes off a task in
TS_REMOVED that carries `iet_Evict`. For every other state:
- the code executed is the same as before;
- the only addition is an unused `BOOL`, and the UP kernel is
  byte-identical.

The series not rerun:
- D5;
- H4;
- tap/tcp;
- under load: lane, sparse, pair, fallback, smp-one, up.

None of them was affected by the eviction race. All passed on `m3`,
including the guest-up every-CPU check that each of these boots runs.
Their results are therefore those of the same code paths. The series that
did hang, and those on the changed path (remote removal, migration, the
suite), were run again on `m3r`.

## Acceptance criteria (plan) and their status

1. **Guest CPU count = Linux eligible count; CPU k on the k-th eligible
   CPU; all CPUs online run tasks together.** PASS in every configuration,
   in both runs. A sparse mask gives dense IDs: 0,3,5,7 became guest 0-3.
2. **Checkpoint tier on the M3 binaries.** PASS: table above.
3. **Risk measurements.**
   - Global timer, H4 on 8 CPUs, the other CPU while one blocks in the
     host: `Delay(1)` at most 25 ms and the spin gap at most 1 ms (M2 on
     2 CPUs: 49 ms and 28 ms). `Disable()` on CPU 0 still holds the
     other CPUs' timers about 1 s: the known limit, unchanged. **No
     intervention**; the owner keeps the global timer on CPU 0.
     [timer](timer/h4-full8-results.txt).
   - IPI pool: debug counter in a measurement build only. On 8 CPUs the 64
     entries per sender fill up in ordinary signal-heavy work (MultiWake:
     64/64, 21-23 waits per CPU). **Intervention: 0065**, a contract fix.
     The pool size is unchanged.
   - IPI cancellation: the D5 partial bring-up, with the request withdrawn
     before it was taken, at CPU 1 and at CPU 7. `RemTask()` scans every
     CPU's pool (N × 64 entries). Remote removal ran 27 000 times in
     guest-remwait, plus SMP-RemRun and SMP-Crash. **No defect in
     cancellation.** The hang found in remote removal was the eviction
     race (0067), not cancellation.
4. **Incremental.** Two runs of 43 and 20 minutes. The plan estimated
   30-40 minutes; the extra came from the complement after 0067.
- **Partial fallback** (owner's question before the freeze): conforms; see
  [fallback](fallback/README.md).
  - A fallback never counts as an M3 pass: every normal configuration
    checks that all eligible CPUs are online.
  - Rollback releases and joins every CPU from k up and lowers the
    affinity capacity. A CPU that keeps its bootstrap task stops the boot.
  - A silent path, a failed thread creation in the bootstrap, now
    reports itself and is tested.

## Limits and points for later

| Item | Status |
|---|---|
| Global timer and host device signals on CPU 0; `Disable()` on CPU 0 delays other CPUs' timers (about 1 s, H4) | kept by the owner's decision; documented |
| IPI pool of 64 per sender | sufficient with 0065; size unchanged |
| CPU set fixed at boot; Linux affinity changes later are not followed | by the criterion ("at boot") |
| `KrnMapGlobal()` stub: SMP-MMap fails (UP too) | outside SMP scope |
| `SetTaskPri()`'s priority restore inside `KrnSpinLock()` could take TaskRunning while holding TaskReady on any port | **hypothesis**, static only, not reproduced; out of M3 scope (owner) ([softint-deadlock](softint-deadlock/README.md#a-related-shared-code-exposure-static-analysis-only-not-tested)) |
| 0067 on native pc | same window by reading only; not compiled or run natively. Compile and QEMU (KVM or TCG) validation deferred by the owner to the upstream preparation ([upstream/evict-wait-race](../../../upstream/evict-wait-race/README.md)) |
| `krnIPICallAlloc()` waits without bound (M2 finding) | unchanged; with 0065 a waiting sender serves its own queue |
| Earlier findings (O2 vectors, eth checksum, AROSTCP concurrency) | unchanged; AROSTCP smoke passes on 8 CPUs |
| More than 8 CPUs | not available on this host; nothing is sized at 8: workers, senders and masks come from the Linux mask |
| Native SMP | not claimed |

## Upstream

- 0067 is prepared as an independent PR candidate in
  `upstream/evict-wait-race/`:
  - the patch against current upstream, with no dependency on this series;
  - `guest-remwait`, which uses public APIs only;
  - the description, which separates what was reproduced on hosted from
    what was only read on native.
- It is **not submitted**, and there is no contact with the maintainer
  without the owner's approval. The definitive preparation and the
  decision on independent submission come after M4, with the whole
  series (owner).
- Until upstream takes it, it stays in the hosted series as 0067.
- 0064-0066 are hosted-specific. They wait for the consolidation after
  M4, with the rest of the series ([docs/upstream.md](../../../docs/upstream.md)).

## M4 readiness

M4 (applications and regressions: per-CPU load in a monitor, C-Ray with
several workers, the UP regression suite) can start from `hostedsmp-m3`
once the owner accepts this report. Nothing in M3 blocks it.
