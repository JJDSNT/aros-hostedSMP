# H0 Linux CPU accounting probe — 2026-12-18

[host-cpu-clock.c](../../../experiments/host-cpu-clock.c) measures CPU time
on a thread while it creates and joins a worker that consumes at least
25 ms of its own CPU time. The process clock must include the worker's CPU
time, while the observer's thread clock must account for less than that.
The negative control substitutes the process clock for the observer's
thread clock and must exit with status 1. Setup or clock failures exit 2.

Host: Linux 6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39,
GCC 13.3.0, allowed CPUs 0–7, `cpu.max` of `max 100000`, no worker
pinning. This is a Linux executable built with the host compiler.

```bash
set -e
dir=$(mktemp -d /tmp/aros-hostedsmp-h0-clock.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-cpu-clock.c -o "$dir/host-cpu-clock"
for ((i=0; i<30; i++)); do
    rtk proxy timeout 5s "$dir/host-cpu-clock"
    status=0
    rtk proxy timeout 5s "$dir/host-cpu-clock" --process-clock || status=$?
    test "$status" -eq 1
done > "$dir/clock.log"
```

30/30 thread-clock runs passed and 30/30 process-clock controls were
rejected. The final pair of observations was:

```text
worker=25000600 ns, observer=546500 ns, process=25693800 ns
worker=25000300 ns, observer=25237700 ns, process=25242100 ns
```

Use a per-thread CPU clock as the candidate for hosted vCPU accounting.
Keep the global guest time source separate. This probe does not exercise
quantum delivery, clock accuracy in signal context, guest task switching,
or concurrent execution on distinct physical CPUs.
