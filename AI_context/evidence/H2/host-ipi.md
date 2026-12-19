# H2 Linux host directed wake and request bits — 2026-12-18

[host-ipi.c](../../../experiments/host-ipi.c) creates a parked target and
two producers (the main thread and a separate pthread). Each producer
publishes a different request bit before calling `pthread_kill`. The target
keeps SIGUSR1 blocked until both sends have completed, then receives it
with `sigwait`. It consumes both bits and checks that there is no second
pending signal. A mutex protects the test's destination lifetime in host
thread context. The main thread closes the endpoint before letting the
worker drain and verifies that new sends are refused both before and after
joining the worker.

The negative control suppresses the second request bit while still sending
the signal. The observer must detect the lost request. Host: Linux
6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, GCC 13.3.0.
Allowed CPUs 0–7, `cpu.max` of `max 100000`, no worker pinning.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h2-ipi.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-ipi.c -o "$dir/host-ipi"
for ((i=0; i<200; i++)); do
    rtk proxy timeout 5s "$dir/host-ipi"
    status=0
    rtk proxy timeout 5s "$dir/host-ipi" --drop-request || status=$?
    test "$status" -eq 1
done > "$dir/ipi.log"
rtk proxy sort "$dir/ipi.log" | rtk proxy uniq -c
```

```text
200 pending=1, coalesced=1, late rejected before/after join=1/1, main excluded=1
200 pending=3, coalesced=1, late rejected before/after join=1/1, main excluded=1
```

All 200 positive runs drained both bits in a single wake. All 200 controls
detected the missing bit. The test sequences the close after the initial
producers finish. It does not race close against an in-flight send or
implement asynchronous guest interrupt entry.

## AROS adapter boundary

At AROS base `4bdb4827f9d4103be334f62381a2b6b618a5a711`,
`rom/kernel/kernel_ipicall.c` already publishes requests with
`krnIPIPost` and clears them with `krnIPIAck`. Its raise hook can be
called from any context, so the prototype's host mutex is unsuitable
for that hook. The hosted adapter needs an interrupt-safe way to exclude
new senders, wait for in-flight wakeups and settle accepted call queues
before a thread can be joined. The directed signal should carry only
the wakeup. Keep the guest's synchronous trap signals and global timer
and I/O routes separate from it.

The guest acceptance still needs an actual hosted port using the shared
queue, with masked wake, acknowledgement, queue pressure, cancellation
and shutdown tests. This experiment exercised host signal primitives.
