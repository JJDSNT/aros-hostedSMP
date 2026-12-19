# H3 Linux host CPU-local access and quantum probes

Host: Linux 6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, GCC
13.3.0. Allowed CPUs 0–7, cgroup `cpu.max` of `max 100000`. No CPU pinning.
The probes run as Linux processes.

## CPU-local access through GS

[host-gs.c](../../../experiments/host-gs.c) installs a different Linux
GS base per worker using `ARCH_SET_GS`. A load from GS succeeds both in
worker code and during a self-directed signal. The signal handler also
checks the worker's normal host TLS. Each worker restores its previous
GS value and the main thread retains its GS and TLS values. The control
points both workers at a valid shared slot with the wrong CPU number.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h3-gs.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-gs.c -o "$dir/host-gs"
for ((i=0; i<100; i++)); do
    rtk proxy timeout 5s "$dir/host-gs"
    status=0
    rtk proxy timeout 5s "$dir/host-gs" --shared-slot || status=$?
    test "$status" -eq 1
done > "$dir/gs.log"
rtk proxy sort "$dir/gs.log" | rtk proxy uniq -c
```

```text
100 worker 1=0, worker 2=0, boot GS and TLS=1
100 worker 1=1, worker 2=1, boot GS and TLS=1
```

## Directed execution quantum

[host-quantum.c](../../../experiments/host-quantum.c) arms a one-shot
Linux `SIGEV_THREAD_ID` timer on each of two workers. The worker's timer
uses `CLOCK_THREAD_CPUTIME_ID` with a 5 ms budget. Each worker sleeps
in a signal wait for 30 ms, then consumes 15 ms of its own CPU time.
The main thread checks for stray pending delivery. In the wall-clock
control, a `CLOCK_MONOTONIC` timer expires while the worker is idle.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h3-quantum.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-quantum.c -o "$dir/host-quantum"
for ((i=0; i<30; i++)); do
    rtk proxy timeout 5s "$dir/host-quantum"
    status=0
    rtk proxy timeout 5s "$dir/host-quantum" --wall-clock || status=$?
    test "$status" -eq 1
done > "$dir/quantum.log"
rtk proxy sort "$dir/quantum.log" | rtk proxy uniq -c
```

In 30/30 thread-clock runs, both workers observed no tick during the idle
window and each consumed its own timer signal after spending CPU time.
Both timers expired during the idle window in every wall-clock control.
The main thread had no pending timer signal in all 60 runs. Interrupt
return, timer overruns and the rate of the guest's global clock remain
separate checks.

## Alternate-stack signal context handoff

[host-context.c](../../../experiments/host-context.c) sets up two user
contexts on separate guard-paged stacks in one Linux pthread. The
thread's signal handler runs on a third stack and replaces general
registers in the signal frame. On return, the other context runs with its
own stack, errno and legacy FP payload. The test uses a direct tgkill
syscall with a known value in XMM15. The control skips the legacy FP
restore and verifies that a resumed context detects the other value.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h3-context.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror experiments/host-context.c -o "$dir/host-context"
for ((i=0; i<100; i++)); do
    rtk proxy timeout 5s "$dir/host-context"
    status=0
    rtk proxy timeout 5s "$dir/host-context" --omit-fp || status=$?
    test "$status" -eq 1
done > "$dir/context.log"
rtk proxy sort "$dir/context.log" | rtk proxy uniq -c
```

```text
100 signal handoffs=2, resumed register and errno checks=0, mismatch=1
100 signal handoffs=3, resumed register and errno checks=2, mismatch=0
```

The handoff demonstrates the legacy XMM path on this host. It does not
test upper YMM/ZMM state, task destruction, cross-thread migration or
ownership under concurrent dispatch.
