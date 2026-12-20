# Cross-CPU Exec Wait and Signal

The two-vCPU guest test now creates an ordinary Exec task pinned to CPU 1
with its own affinity mask. The DOS test remains pinned to CPU 0. CPU 0
waits for the secondary's initial `TS_WAIT` state and sends one request
at a time using `Signal()`. The CPU 1 task consumes the request with
`Wait()` and signals CPU 0 in return. Both tasks verify their CPU number
and CPU 0 verifies the sequence after each acknowledgment. The test
removes the secondary task after its final park.

The main matrix used the [two-vCPU checkpoint](guest-online-secondary.md)
`9d05c7f39d4bdc6ebd6a37fefe11d59519bd44b7` with no kernel or bootstrap
changes. The runner applies its normal 60-second guest limit, so a lost
signal fails the run without an indefinite wait on the host.

| Configuration | Run | Outcome |
| --- | --- | --- |
| Persistent two-vCPU, full eligible mask | `up.K0TX8l` | 256 round trips, clean shutdown |
| Persistent two-vCPU, mask `0,7` | `up.MTwyxO` | 256 round trips, clean shutdown |
| Ordinary uniprocessor | `up.tyxUCi` | Context and preemption regression passed |

Both online runs also passed the independent preemption and overlap
checks and observed secondary withdrawal at shutdown. Cross-CPU
migration, remote removal of running tasks and broader lock and hosted
service stress remain open. [Retained matrix output](logs/cross-cpu-signals.txt)

## Reproduction

Use the bootstrap and kernels from patch 0043, then run
`experiments/run-guest-up.sh --exec-smp-one --h2 online-signal` with the
opt-in kernel and rebuilt bootstrap paths. Repeat under `taskset -c 0,7`
and run the ordinary kernel without H2 as the UP control.
