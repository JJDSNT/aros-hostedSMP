# M2 part F: 0058, D4 and D11

Claude, 2026-12-21. Continues [part E](m2e-d10-network-drivers.md).

## 0058: a unixio handler may remove interrupts

0054 made `RemInterrupt()` from the node's own handler wait for itself,
which the original one-CPU code allowed. The walk now records its CPU and
its next node. `guest-unixio` phase 3: about 180000 rounds per SMP boot, a
handler removing itself and the next node in both orders, 2/2 PASS;
negative control (0054's module): the guest stops at the first round.
UP module bit-identical (`01e31b08...`). Log: `logs/m2e-0058-handler-removal.txt`.

On one CPU the original walk still calls a node that a handler removes
*after* removing itself. That is old behaviour, kept, and not tested on UP.

## D4: affinity change against wake-up and dispatch (patch 0060)

Analysis, rejected alternative and argument:
[d4-affinity-mask-paths.md](../../research/d4-affinity-mask-paths.md).

`experiments/guest-affmove.c`, time until the moved task runs:

| Kernel | Signaller CPU 0 | Signaller CPU 1 |
|---|---|---|
| before | 182 and 183 of 521 and 430 over 5 ms, worst 88 and 90 ms | about 1070 of 3500 over 5 ms, worst 22 ms |
| 0059+0060, 3 boots | worst 144, 342, 449 us | worst 345, 500, 368 us; none late |

**Shared or hosted?** G1 is in shared code (`rom/exec/signal.c`,
`rom/task/SetTaskAffinity.c`, the reschedule path) and by reading exists
on every native SMP port. On pc a heartbeat on each CPU should bound it; on
the others that was not established. Hosted makes it long, as an idle secondary looks again only once a
slice. G2 was ours: a check only hosted enables. Reproduced on hosted only.

## D11: a task could use another CPU's Exec state (patch 0059, hosted only)

Found through an unexplained result of `guest-affmove`: a task that never
calls `Wait()` was in TS_WAIT.

`HOSTED_EXEC_FIELD()` computed the address of its CPU's state and then
accessed it. A task moved in between used the *other* CPU's: `FindTask(NULL)`
returned the task running there, and `Forbid()` could count on the wrong
CPU. The macro's own comment said a migratable path must use single GS
accesses; that was right, and migration was enabled later without it.
`KrnIsSuper()` had the same defect.

Every access is now one GS-relative instruction, for both CPUs, and there
is no lvalue macro to take an address of. The bootstrap's per-thread
signal-mask stack is only touched with signals blocked.

`experiments/guest-thistask.c`, 1000 moves per boot: before, 104 and 70
wrong answers; after, 0. UP kernel bit-identical (`168dfe4b...`).

**Consequence:** every earlier M2 result was taken with this defect
present. They stay as history; only a run on the frozen artifacts counts
for acceptance.

Limit of the claim: the TS_WAIT observation is explained by D11 and has
not come back, but the exact interleaving was not traced.

## Checkpoint

`logs/m2f-checkpoint-variant-A.txt` was taken with 0059 and the withdrawn
D4 variant: 5/5 SMP, 5/5 UP, fallback, one CPU and 4/4 D5 cases pass; the
upstream suite passes but for SMP-MMap (known: no MMU control on hosted).
With the final 0060 (`f2a63386b7`, SMP kernel `93e2828e`, bootstrap
`2f79f206`; `logs/m2f-checkpoint-0060.txt`): 5/5 SMP, 5/5 UP, fallback, one
CPU, 4/4 D5 cases; upstream suite 22 of 23, SMP-MMap as below. Three more
boots each: `guest-affmove` none late, worst 809 us; `guest-thistask` 0
wrong. `guest-tap` on tap and eth, 3/3 each, no request doubled or lost
(`logs/m2f-network-0060.txt`). This is a checkpoint, not the acceptance.

## SMP-MMap: not a regression

`KrnMapGlobal()` on hosted is still the generic stub
(`rom/kernel/mapglobal.c`: `return 0`), and no commit of this series
touches it or the test. The failure is the same, message for message, as
in the two runs at 0049: phase 1 "returned failure", phase 2 0 maps and
3200 errors per worker. The memory management is outside M2. Reporting
INVALID on such ports remains an upstream suggestion for the test.
