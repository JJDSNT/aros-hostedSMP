# M3: IPI call pool with eight CPUs

Date: 2026-12-21. AROS branch `claude/hosted-smp-m3`.
Fix: `08b9c7e51b` (0065; `f125516b84` before a message-only rebase) "hosted: run the queued IPI calls of a CPU that cannot
take its IPI".

## Measurement

The measurement kernel was a separate build and is not a product. It used
`experiments/measure-ipi-pool.patch`, which adds a `KRN_IPICALL_STATS`
counter in `rom/kernel/kernel_ipicall.c`. For each sending CPU it records:
- entries in use, and the peak;
- the allocations that found the pool empty.

The kernel prints these at CPU stop. The production kernel was rebuilt
without the patch.

All runs used eight CPUs and the full host. The pool holds 64 entries per
sender.

| test | result | peak in use per sender | waits for an empty pool |
|---|---|---|---|
| SMP-SigRace | fail (phase 3) | CPUs 1 and 2: 64 of 64; others 0-5 | 1 each on CPUs 1 and 2 |
| SMP-MultiWake | ok | CPUs 1-7: 64 of 64; CPU 0: 4 | 21-23 per CPU |
| SMP-Sem | ok | at most 3 | 0 |
| SMP-Stress | timed out under the measurement kernel; ok on production | — | — |

The raw counters are in `ipistats-*.txt` and the runs in `suite-measure.txt`.

**Finding.** With eight CPUs the pool fills up in ordinary signal-heavy work
(MultiWake). It is not an edge case. A full pool is harmless only if a
waiting sender can make progress.

## The defect

The contract is set out in `rom/kernel/kernel_ipicall.h`:
`krnIPIPortCanServe()` must say whether the calling CPU cannot take its IPI.
A sender that waits for a free entry, or for a synchronous call, then runs
its own queued calls. Native ports answer from the interrupt flag.

The hosted port answered FALSE. In M2 it answered TRUE only during the
boot self-tests. So two CPUs inside `Disable()` that each fill the other's
pool waited for each other for ever.

SMP-SigRace phase 3 tests exactly this: two Disable()d CPUs send each other
200 Signal()s. It runs only with three CPUs or more, which is why the C2
two-CPU runs never exercised it.

| kernel | SMP-SigRace on 8 CPUs |
|---|---|
| production, before the fix | 2 FAIL of 2 ("IPI pool exhaustion deadlock"), `sigrace-GgqpsS.txt` |
| measurement kernel, before the fix | 1 FAIL of 1 |
| with 08b9c7e51b (0065; f125516b84 before a message-only rebase) | 3 PASS of 3 (194 PASS, 0 FAIL), `suite-fix.txt`, `sigrace-iXD3FA.txt` |

## Fix

The bootstrap reports whether the calling thread has the IPI signal blocked:
`hostinterface ipi_masked`, using `pthread_sigmask` with a NULL set. That is
the hosted counterpart of interrupts off. `krnIPIPortCanServe()` returns it.

The fix changes neither the pool size nor the queue.

Kind: **contract fix in the hosted port**.

## After the fix: suite on eight CPUs

`suite-full8.txt` is the 23-test suite. All tests passed except two:
- SMP-MMap failed. This is the known limit.
- SMP-SoftInt timed out. The cause was a separate defect, in
  `../softint-deadlock/`, which has since been fixed.
