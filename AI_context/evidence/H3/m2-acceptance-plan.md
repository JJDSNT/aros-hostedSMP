# M2 formal acceptance: plan (written before the run)

## Final run (2026-12-21, written before it starts)

Artifacts frozen in `~/aros-hostedsmp-runs-claude/artifacts-m2`: bootstrap
`2f79f206` (0059), SMP kernel `93e2828e` (0060, AROS `f2a63386b7`), UP
kernel `168dfe4b` (bit-identical since 0045), `fault-online.so`, upstream
SMP tests. SMP guest layer `layers/smp-0060-tcp` (modules of the SMP build
with 0050, 0053/0054/0058, 0056, 0057, plus AROSTCP). Harness frozen in
`harness-m2`. Series A-D unchanged. Added, for the fixes made since the
interrupted run, without load, `full` configuration:

| Series | Program | Boots | Pass condition |
|---|---|---|---|
| E. D4 and D11 | guest-affmove, guest-thistask | 10 each | no wake-up later than 5 ms; a task holding its lock still moves; `FindTask(NULL)` never wrong |
| F. Network drivers | guest-tap on tap.device and on eth.device (net-flood.sh) | 10 each | every request back exactly once in both phases |
| G. AROSTCP smoke | guest-tcp on tap and eth (net-tcp.sh) | 3 each | every echoed byte matches, every server served; works on SMP, does not qualify the stack's concurrency |

Zero failures and zero timeouts, as for A-D. About 3.5 hours in all.

First start at 18:24 aborted after 20 boots, all FAIL in 1.5 s: the frozen
harness copy was not under an `experiments/` directory, so the scripts
did not find the guest sources (no guest ran). Harness moved to
`harness-m2/experiments`, unchanged; log kept in
`logs/m2-acceptance-aborted-harness-path`. Restarted from the beginning.

## Incremental acceptance (owner, 2026-12-21; supersedes the revision below)

The owner judged even 129 boots excessive. Qualification is incremental:
a result counts when it was obtained on the same binaries under the same
conditions; only what is not yet covered runs now. Pass conditions are
unchanged. The revised run was stopped after one more boot (fallback,
PASS); the boot in progress then was interrupted on purpose and does not
count. Driver: `run-m2-acceptance-complement.sh` (about 30 minutes).

**Equivalence.** Bootstrap `2f79f206`, SMP kernel `93e2828e`, UP kernel
`168dfe4b` in every row. Layer `smp-0058` differs from `smp-0060-tcp`
only by `System/Network` (AROSTCP), which no test outside series G loads.

| Category | Already on these binaries | Complement now |
|---|---|---|
| A full, sparse, no load, strict timer | 10 + 8 (acceptance) | none |
| A fallback, smp-one, up, no load | fallback 2 (1 acceptance, 1 checkpoint), smp-one 1, up 5 (checkpoint, normal timer) | smp-one, up once each with the strict timer |
| A under host CPU load | none | full 2, sparse, fallback, smp-one, up once each |
| B. H4 | none | 1 without and 1 under load |
| C. Upstream suite | 1 complete pass (checkpoint): 22 ok, SMP-MMap the known limit | none |
| D. Start-up failure | 300, 2500, 4000 ms and never, once each (checkpoint) | 300, 2500, 8000 ms and never, 3 each; 2500 ms under load twice |
| E. D4 | guest-affmove 3 (checkpoint) | 5 more |
| E. D11 | guest-thistask 3 (checkpoint) | 4 more |
| F. tap, eth | guest-tap 3 + 3 | none |
| G. AROSTCP | 1 each on SMP and UP, tap and eth | none |

Races and failure paths get the repetitions; a path already passed on
these binaries is not repeated for the formal step. Limit: one or two
boots of a configuration only show it works; rare failures there rest on
the earlier checkpoints of nearby artifacts, not on this run.

## Revision 2026-12-21 (owner): proportional counts

Asked by the owner at 18:38, after 18 boots of series A without load (full
10/10, sparse 8/8, all PASS; a ninth sparse boot was interrupted on
purpose and is not counted). Not prompted by any result. **Pass conditions,
configurations, programs and artifacts are unchanged**; only the number of
boots changes. Driver: `run-m2-acceptance-revised.sh`, which calls the
same frozen scripts and continues in the same log directory.

| Series | Was | Now | Reason |
|---|---|---|---|
| A without load | 50 | 24: full 10, sparse 8 (done), fallback 2, smp-one 2, up 2 | full and sparse are where SMP races; the other three are paths qualified in every earlier checkpoint |
| A under load | 50 | 14: full 5, sparse 3, fallback 2, smp-one 2, up 2 | load is kept for every configuration |
| B. H4 | 20 | 6: 3 + 3 | a timing bound, stable in every run so far |
| C. Upstream suite | 69 (3 passes) | 23 (1 pass) | each test has its own repetitions inside; the suite also ran on these binaries at the checkpoint |
| D. Start-up failure | 50 | 30: 6 per delay + 6 under load | kept intensive (owner) |
| E. D4, D11 | 20 | 20 | kept intensive (owner) |
| F. tap, eth | 20 | 10: 5 each | 3+3 on these binaries already |
| G. AROSTCP | 6 | 2: 1 each | a smoke by the owner's decision |
| Total | 285 | 129, of which 111 still to run | |

Weakest point of the reduction: a failure rarer than about one boot in
ten in the less-tested configurations can pass unseen. Races are covered
most in full, sparse, D4, D11 and start-up failure, where it matters most.
The earlier text below describes the interrupted run at 0053.

**Run at 0053 interrupted on 2026-12-21 after 19 boots (19/19 PASS) of
series A without load**: the owner's review found a deadlock in 0053 and a
late kernel entry in D5, fixed by 0054 and 0055. The plan below is to be
run again unchanged on the final artifacts, with guest-unixio's storm
phase and guest-wakelat (measurement only) added to series A.

Claude, 2026-12-21. Artifacts frozen at patch 0053 in
`~/aros-hostedsmp-runs-claude/artifacts-0053` (bootstrap 0052, SMP kernel
0051, UP kernel unchanged since 0045 plus inert hosted changes, SMP guest
layer `smp-0053` with 0050 and 0053 modules). Harness frozen in
`~/aros-hostedsmp-runs-claude/harness-0053`.

## Changes to the criteria since 2026-12-20, with reasons

- SMP configurations boot the full SMP module layer instead of the pair's
  UP modules (D7: the hybrid guest did not test SMP libraries). The UP
  control keeps the pair's modules.
- Each boot also runs guest-timer (strict without load, normal under
  load: lateness bounds are only meaningful on an idle host) and
  guest-unixio (D9), next to guest-up and guest-m2.
- Spinlock criterion: at least 1000 cross-CPU contentions (complement 7).
- D4: guest-m2's rewrite-against-Signal race runs in every two-CPU boot.
  Passing it does not close D4 (owner's rule).

## Series

| Series | Configurations | Boots | Pass condition |
|---|---|---|---|
| A. Main matrix | full, sparse, fallback, smp-one, up | 10 each without load + 10 each under host CPU load = 100 | every boot exits 0; guest-up, guest-context, guest-m2, guest-timer, guest-unixio report no FAIL; expected CPU count |
| B. H4 | full | 10 without load + 10 under load | plain blocking call on either CPU leaves the other CPU's gap and `Delay(1)` under 100 ms |
| C. Upstream suite | full, SMP layer | 3 complete passes without load (23 tests each) | per-test classes as in the consolidated matrix: no new failure, no hang |
| D. D5 recovery | full with fault injection at the online request | 10 each for 300 ms, 2.5 s, 8 s, never; 10 for 2.5 s under load = 50 | 300 ms: two CPUs; others: one CPU, m2 passes with one CPU, no late scheduler entry, boot exit 0; thread count 1 after withdrawal where the thread could be joined |

Zero failures and zero timeouts are required in every series. A failure
is investigated and recorded, never retried away.

## Estimated duration

About 90 minutes estimated; revised to 2.5–3 hours after the dry run (35–40 s a boot with all programs), run as one background job with frozen
artifacts.
