# Upstream SMP suite on hosted: consolidated matrix

Source: `developer/debug/test/smp` at the AROS base of the series, built
in the SMP-variant build. One boot per test (`run-smp-suite.sh`), online
two-CPU mode. Columns: H = hybrid guest (SMP kernel, UP modules) at 0049;
L49 = full SMP module layer at 0049; L51 = SMP layer at 0051 (smoke);
the formal passes at 0053 are in `m2-acceptance-results.md`.

Classes: **pass**; **fail** (an SMP defect, fixed or open); **n/a**
(the test cannot apply to hosted and says so: INVALID or SKIP); **limit**
(fails because of a documented hosted limitation); **interactive**;
**not built**.

| Test | H | L49 | L51 | Class at 0053 | Notes |
|---|---|---|---|---|---|
| SMP-Affinity | ok | ok | ok | pass | 18 PASS |
| SMP-Crash | ok | ok | — | pass | 3 PASS; run last |
| SMP-DoIO | ok | ok | — | pass | |
| SMP-IntCtx | ok | ok | — | pass | |
| SMP-IrqAffinity | ok | ok | — | n/a | INVALID: IRQ 0 does not fire (no PIT on hosted) |
| SMP-IrqChurn | ok | ok | — | pass (partly n/a) | 5 PASS; parts needing IRQ 0 and MSI are INVALID/SKIP |
| SMP-Lists | ok | ok | — | pass | |
| SMP-MMap | fail | fail | — | limit | `KrnMapGlobal()` is the generic stub on hosted (no MMU control); the test should report INVALID there |
| SMP-MsiAffinity | ok | ok | — | n/a | SKIP: no PCI |
| SMP-MultiWake | ok | ok | ok | pass | |
| SMP-Net | ok | ok | — | n/a | INVALID: no bsdsocket.library (no stack in the pair) |
| SMP-PThreads | **fail** | ok | — | pass | failed on the hybrid guest only (UP libraries, D7) |
| SMP-PThreads-Net | ok | ok | — | n/a | INVALID: no network stack |
| SMP-Preempt | ok | ok | ok | pass | equal throughput on both CPUs |
| SMP-Proc | **fail** | ok | — | pass | failed on the hybrid guest only (UP dos.library ignores `NP_Affinity`, D7) |
| SMP-RemRun | ok | ok | — | pass | |
| SMP-Sched | ok | ok | ok | pass | |
| SMP-Sem | ok | ok | — | pass | |
| SMP-SigRace | ok | ok | ok | pass | 137 PASS |
| SMP-SoftInt | ok | ok | ok | pass | |
| SMP-Stress | ok | ok | ok | pass | |
| SMP-Test | timeout | — | — | interactive | graphical demo; waits for its window to close |
| SMP-Timer | **hang** | **hang** | ok | pass | D6, fixed by 0050 (0/2 → 5/5 at 60 s); observation O1 explained |
| SMP-Trace | ok | ok | — | pass | |
| SMP-SmallPT | — | — | — | not built | `-latomic` missing in the SMP sysroot |

Summary at 0049 on the SMP layer: 21 run to completion with OK, of which
16 pass outright, 1 passes partly (IrqChurn) and 4 are n/a; 1 fail
(Timer, D6); 1 limit (MMap). Plus 1 interactive and 1 not built.

Also outside the suite: `developer/debug/test/exec/tasktest2` does not
compile for SMP (`SysBase->ThisTask`) and stops the full SMP-variant
`make`; the qualification layer uses the `kernel` and `workbench`
metatargets.

## Divergences and upstream test notes (for the owner, no external contact)

- SMP-MMap and the IRQ 0 tests could report INVALID on ports without
  `KrnMapGlobal()` or a PIT, as SMP-Net does without a stack.
- SMP-Timer's busy wakers share their workers' priority, so its per-CPU
  iteration counts measure round-robin opportunities, not timer service
  (O1).
- SMP-SmallPT's dependency on libatomic and tasktest2's use of
  `SysBase->ThisTask` break SMP-variant builds.
