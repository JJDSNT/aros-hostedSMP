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
