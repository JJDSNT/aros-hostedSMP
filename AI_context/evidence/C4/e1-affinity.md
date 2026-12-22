# E-1: SetTaskAffinity on the C4 binary, upstream rom/task (2026-12-22)

**Binary.**
- AROS worktree `claude/hosted-smp-c4` at `c7247525de`: upstream
  `d02e9b6ff6` + X-1 + the hosted WIP.
- `rom/task/SetTaskAffinity.c` is upstream's: it kicks only the CPUs of the
  new mask.
- kernel-smp sha256 `2f8a42d92bafc857...`, layer `smp-c4a`, M4-style UP
  bootstrap `93c3fa391c3f6850...`.
- Run root `~/aros-hostedsmp-runs-claude/c4-e1/`.

**Criterion (owner, 2026-12-22).**
- X-0 is decided by conformance to the upstream contract: "A task running
  on an excluded CPU moves at that CPU's next scheduling point". There must
  be no races, no abandoned tasks and no affinity violations.
- Latency up to a quantum is acceptable. It is reported separately; reducing
  it is a complementary improvement.

**Test.**
- `guest-affmove` on `full` (8 CPUs), 3 runs.
- Its own PASS line encodes the stricter M4 target ("without waiting for a
  tick", `LATE_US` = 5 ms). That verdict is therefore a latency verdict, and
  is kept as an optimisation measure. The test was not changed.

| Run | Phase A rounds (signaller CPU 0 / 7) | Failed moves | Phase A worst (CPU 0 / 7) | Moves >5 ms (CPU 0 / 7) | Phase B worst (n=80) | Guru |
|---|---|---|---|---|---|---|
| 1 `up.EfLx1f` | 12000 / 12000 | 0 | 80.0 / 20.0 ms | 37 / 458 | 79.8 ms | 0 |
| 2 `up.0u3Cpy` | 12000 / 12000 | 0 | 80.1 / 20.4 ms | 31 / 478 | 79.5 ms | 0 |
| 3 `up.GrPRM3` | 12000 / 12000 | 0 | 80.0 / 19.9 ms | 32 / 378 | 79.6 ms | 0 |

**Contract conformance: holds in all three runs.**
- Every wake-up raced against a move completed: no lost or abandoned task,
  and every waiter reached its new CPU.
- The test's `reap()` saw every worker finish.
- Phase B: a running task leaves the excluded CPU within one quantum
  (80 ms), at that CPU's next scheduling point, as the contract says.
- The few phase A cases at 80.0-80.1 ms are the quantum boundary plus
  timer jitter, not a second quantum.
- No Guru, no failed `SetTaskAffinity()`.

**Not covered here.** A dispatch on an excluded CPU *after* a scheduling
point is covered by the upstream SMP suite (SMP-Affinity) in the C4
qualification, not by this test.

**Also on this binary:** `guest-remwait` PASS (the hosted
`krnSysCallSwitch`, `c4-e1/guest-remwait.txt`).

**Decision, by the owner's rule.**
- X-0 is **not on the critical path**. Upstream `SetTaskAffinity` is used
  unchanged, and the X-2 series does not depend on it.
- Moving within microseconds rather than a quantum (M4's kick of the source
  CPU) stays a complementary contribution. Measurements for it are the
  latency columns above.
- The pc `SC_SWITCH` self-removal concern stays recorded, unverified and off
  the critical path.

## Revision (2026-12-22, later the same day): the conclusion above was premature

- **What failed.** In the smoke of the renamed WIP (`c4b-smoke`, sparse),
  M2's D4 check failed: "no wake-up stranded by an in-place affinity
  rewrite", `stalls=1` in 3000 rewrites. It passed in `c4-smoke-3`.
- **The race (D4/G1).** It was reproduced on hosted in M2/M3 and fixed in
  M4 (0060, `rom/task/SetTaskAffinity.c`).
  - Upstream `SetTaskAffinity()` rewrites the mask in place (clear, then
    set), and the scheduler reads it without the lock.
  - A CPU that reads it mid-rewrite as empty skips the ready task and goes
    idle. Nothing asks it again, because upstream asks only for a *running*
    task outside the mask.
- **Why this test missed it.** `guest-affmove` moves tasks between
  different masks; it does not rewrite a mask while a wake-up reads it.
- **Consequence.**
  - With upstream `rom/task`, the hosted SMP variant does not meet the "no
    races" condition of the E-1 criterion.
  - Under the owner's rule (2026-12-22), a defect already reproduced on
    hosted must stay fixed in the hosted specialised implementation, even
    when the generic contribution is postponed.
  - The decision "X-0 off the critical path" is suspended until the hosted
    fix is in place and requalified.
- **Where the fix can go: an owner decision.** task.resource is built with
  `archspecific=no`, so it has no arch override. See the tracker.

### Measurement: 6 × sparse M2 on candidate c4b (`c4b-d4/sparse-m2.txt`)

The same binaries were used as in `c4b-smoke`. `guest-m2` now also waits
up to 50 ticks after a stall.

| Run | Result | Stalls in 3000 rewrites | Worst stall |
|---|---|---|---|
| #1 | PASS | 0 | – |
| #2 | FAIL | 1 | 1 tick |
| #3 | FAIL | 2 | 1 tick |
| #4 | PASS | 0 | – |
| #5 | FAIL | 5 | 1 tick |
| #6 | PASS | 0 | – |

- **Reading.** With upstream `rom/task`, the missed wake-up reproduces in
  half the runs. It is always recovered within one tick (about 20 ms), by
  the next tick on the idle CPU.
- **Not an abandoned task.** It is a lost IPI: the task does not run until
  the next tick, although its CPU was free.
- **The M2 D4 criterion** forbids it, and M4 (0060) eliminated it.

### Fix and requalification (owner decision 2026-12-22: option A)

- **Fix.** The hosted SMP copy is `arch/all-linux/smp/task/SetTaskAffinity.c`.
  Its body is identical to M4's 0060, and it is built only by the
  linux-smp variant. `archspecific=yes` was not needed and `rom/` is
  untouched (`docs/c4-architecture-patterns.md` §3.1). WIP `762e764c4b`;
  series commit 9.
- **Candidate c4c.** SMP kernel `fcc08fa927b033de`; bootstrap and UP kernel
  as in c4b; layer `smp-c4c`.
- **D4 (`c4c-qual/sparse-m2.txt`).** 12/12 PASS, 0 stalls in 36,000
  rewrites. worst_spin ranged from 13,771 to 236,771, well below the
  4,000,000 window. Before the fix, 3 of 6 runs had failed.
- **Smoke (`c4c-qual/smoke.txt`).** full, sparse, fallback, smp-one and up:
  5/5 PASS.
- **UP.** task.resource and every other UP object are unchanged
  (`series/up-wip-task.txt`).
- **Decision restored.** With the hosted fix in place and requalified, the
  contract holds without the race, and X-0 stays off the critical path.
  The generic fix remains a future independent contribution.
