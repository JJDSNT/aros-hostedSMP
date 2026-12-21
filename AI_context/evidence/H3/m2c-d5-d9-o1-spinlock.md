# M2 qualification, part C: D5 recovery, D9, O1, spinlock contention

Claude, 2026-12-21. Patches 0052 (D5) and 0053 (D9). Development
checkpoints. **Superseded in part by `m2d-owner-checks.md`**: 0053 introduced
a deadlock (fixed by 0054), 0055 hardens D5, and O1 is refined with
wake-up latency measurements.

## D5: online start fault injection (0052)

Injector: `experiments/fault-online.c`, preloaded into AROSBootstrap only,
holds the vCPU worker's 3rd numbered read (the online start request).
Host threads of AROSBootstrap sampled from `/proc/PID/task`.

| Delay | Before 0052 | After 0052 |
|---|---|---|
| 300 ms | joins, two CPUs | joins, two CPUs; 2 host threads |
| 2.5 s | withdrawn after the secondary returned; one CPU; worker stayed parked until exit | request withdrawn before it was taken; **thread joined at fallback (2 → 1 threads)**; one CPU; guest-m2 passes with 1 CPU |
| 8 s | — | withdrawn; thread held in the host, abandoned; it wakes during the guest workload, finds no request, **does not enter the scheduler** (no online line, CPU count 1, guest-m2 with no misplaced task), leaves by itself (2 → 1) and is joined at exit |
| never | ONLINE_LOST, boot stopped, process hung at exit (124) | one CPU; guest-m2 passes; exit status 0 (the held thread is not joined) |

Owner's checks: UP continuity (all cases), release of the secondary's
resources (thread, alternate stack, request pipe joined/closed at
fallback when the thread can be joined; otherwise at its own exit), no
orphan thread left running after its pipe closes (8 s case), no late
scheduler entry (the request is withdrawn by compare-and-swap before the
worker can take it, so the worker has nothing to run). Logs:
`logs/m2c-d5-0052-injection.txt`. Smoke of the five configurations with
0052: 5/5 (`full`, `sparse`, `fallback`, `smp-one`, `up`).

## D9: unixio.hidd interrupt list (0053)

`experiments/guest-unixio.c`: a churn task on the last CPU adds and
removes nodes on the read end of a host pipe while a pump task on CPU 0
makes the host raise SIGIO; a handler call after `RemInterrupt()`
returned is a violation. Two development versions of the test that never
triggered the handler (on Linux the list is walked only on SIGIO, and the
pipe must stay readable) are kept in the log with `handler_calls=0` and
were not counted.

| Layer | Runs | Late handler calls |
|---|---|---|
| UP control | 1 | 0 of 1.12 M |
| SMP, 0051 (no fix) | 3 | 785, 979, 1072 (FAIL 3/3) |
| SMP, 0053 | 3 | 0 of 6.5 M (PASS 3/3) |

Logs: `logs/m2c-d9-unixio.txt` (all guest-unixio runs on this host).

## O1: SMP-Timer per-CPU asymmetry

`experiments/guest-yield.c`: busy signaller and waiter, both priority 0,
pinned to one CPU.

| CPU | wake-ups per second |
|---|---|
| SMP CPU 0 | 66 |
| SMP CPU 1 | 12 |
| UP | 66 |

`Signal()` never hands the CPU over to an equal-priority task (classic
Exec semantics) on any CPU. The waiter runs when the equal-priority queue
rotates: at slice ends on CPU 1 (80 ms, 12.5/s), and also whenever an
interrupt or a higher-priority system task preempts on CPU 0 and on UP.
Capacity is equal (SMP-Preempt). Classification: **scheduling, amplified
by the test's methodology** (busy wakers at the workers' priority); not a
capacity difference, not a defect. Logs: `logs/m2c-o1-yield-*.txt`.

## Spinlock contention (complement 7)

guest-m2 now counts only contention with the holder on the other CPU and
runs until 1000 such contentions (cap 20 s):

| Load | Cross-CPU contentions | Writes | Torn |
|---|---|---|---|
| none | 5403 | 554084 | 0 |
| host CPU load | 20252 | 400000 | 0 |

Logs: `logs/m2c-spin-*.txt`.
