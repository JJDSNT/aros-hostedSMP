# M2 formal acceptance: plan (written before the run)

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
