# H0 Linux host signal probe — 2026-12-18

Source: [host-signal.c](../../../experiments/host-signal.c), first H0
probe on project base `2cfd3e8`. Built as a Linux process with GCC 13.3.0,
glibc 2.39 and Linux 6.18.58.1-microsoft-standard-WSL2 x86_64.
Allowed CPUs 0–7, cgroup `cpu.max` was `max 100000`, no worker pinning.
SDK disk check passed. The active hosted pair resolved to
`2026-12-12-37ec9a91d0-image`; the probe uses the host compiler and libc.

```bash
set -e
build_dir=$(mktemp -d /tmp/aros-hosted-smp-h0.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$build_dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror -pthread \
    experiments/host-signal.c -o "$build_dir/host-signal"
for ((i=0; i<100; i++)); do
    rtk timeout 5s "$build_dir/host-signal" >"$build_dir/positive.log"
done
rtk cat "$build_dir/positive.log"
status=0
rtk timeout 5s "$build_dir/host-signal" --wrong-target || status=$?
test "$status" -eq 1
```

Positive result (100/100, exit 0):

```text
worker 0: PASS
worker 1: PASS
main thread excluded: PASS
```

Wrong-target control (exit 1; both sends go to worker 1):

```text
worker 0: FAIL
worker 1: PASS
main thread excluded: PASS
```

Workers inherit a blocked SIGUSR1. The sender queues the signals before
releasing the workers. Each worker checks its pending set, then uses
`sigsuspend` to atomically unblock and handle the pending signal. The
handler checks its stack address against the worker's alternate stack and
records the worker's distinct errno value. The main thread checks for a
stray pending signal or handler invocation. A real-time signal and an FD-based
wake mechanism remain alternatives if the guest needs queued delivery or
different integration with its idle path.

This run covers a signal already pending at idle entry. Delivery after
blocking, register preservation, coalescing counts, timer
accounting, GS compatibility, partial startup failure and late delivery
need separate tests. AROS boot and scheduling evidence remain outstanding.

## Local upstream comparison

Compared the audit revision `ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`
with local `refs/remotes/upstream/master`
`4bdb4827f9d4103be334f62381a2b6b618a5a711` in the registered Codex base.

```bash
rtk git -C ~/AROS-base-linux-x86_64-codex diff ac8f8469ba 4bdb4827f9 -- \
    configure.in config/config.h.in arch/all-unix arch/all-pc/kernel \
    arch/all-pc/exec rom/kernel rom/exec developer/debug/test/smp
```

In these paths, configure adds the RP2350 case and Exec changes alert
formatting and its version. This comparison uses the local ref and selected
paths. Current remote HEAD and in-flight upstream work remain unverified.

## Nested alternate-stack delivery

The probe now raises SIGUSR2 from inside its outer SIGUSR1 handler.
The inner handler requires the outer handler to be active and confirms
that its stack address is within the same worker's alternate stack.
With `--block-nested`, the workers inherit SIGUSR2 blocked, so both
workers must fail the nested delivery check.

On the same host and with the build command above, 100 normal runs
exited 0, 100 `--wrong-target` runs exited 1 with just worker 0 failing,
and 100 `--block-nested` runs exited 1 with both workers failing. Each run
had a five-second timeout. The observer stayed outside the handlers in
all three cases. This observes nested handler return and stack placement.
Register and FP/SIMD preservation across AROS task switches remain open.
