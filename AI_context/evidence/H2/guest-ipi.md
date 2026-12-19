# Hosted guest IPI and CPU-local kernel paths

Linux hosted x86_64, little-endian. The source is AROS
`4bdb4827f9d4103be334f62381a2b6b618a5a711` plus the numbered
[project patches](../../../patches/aros/). Only the bootstrap and kernel
were rebuilt. The guest uses the `2026-12-12-37ec9a91d0-image` reference
pair with those binaries in a private overlay. Host: Linux
6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, host GCC 13.3.0,
pair GCC 10.5.0, eight allowed host CPUs, no worker pinning.
The complete tested source corresponds to local AROS checkpoint
`c003e53ffa02b500fafe30488335a0e81aa7b6b1` on `codex/hosted-smp-h2`.

The shared kernel queue supplies request bits, callback entries, and
synchronous completion. The hosted port admits a target before publishing
an entry. Closing admission waits for admitted producers and lets the
worker settle the queue before teardown.

The experimental boot calls CPU 1 and waits while CPU 1 makes a synchronous
call back to CPU 0. The signal transport delivers to each Linux thread's
TID using a dedicated real-time signal and checks the handler on both
guarded alternate stacks. The pipe control wakes CPU 1 through its
private pipe. CPU 0 serves its pending queue cooperatively while it waits
in that control. Both transports verify the observed CPU at each hop and
reject a synchronous call after closing the endpoint.

The guest runs normal Exec on CPU 0, with the experimental supervisor
counter and host errno slot backed by GS-local state. The actual Exec
syscall uses the boot CPU alternate stack and dispatch records CPU time
from the host thread clock. The [guest context test](../../../experiments/guest-context.c)
starts two ordinary Exec processes on that CPU. One non-yielding register
loop has to be preempted before the peer can run. The resumed code checks
XMM15 and errno. This establishes one-CPU task preemption and context
restoration under the experimental kernel.

## Reproduction

For these historical runs, use the project files at `e4fe132`. Apply
patches 0001–0012 in order on the recorded AROS base in an owned,
registered workspace. Build only the two changed boot artifacts:

```bash
build=~/aros-build-base-linux-x86_64-codex
rtk proxy ~/aros-sdk/tools/disk-check.sh "$build"
rtk proxy make -C "$build" -j4 kernel-bootstrap-hosted
rtk proxy ~/aros-sdk/tools/disk-check.sh "$build"
rtk proxy make -C "$build" -j4 kernel-link-unix

artifacts="$build/bin/linux-x86_64/AROS/boot/linux"
run() {
    rtk proxy bash experiments/run-guest-up.sh \
        --kernel "$artifacts/kernel" --bootstrap "$artifacts/AROSBootstrap" "$@"
}
for attempt in 1 2 3; do
    run --h2 signal
    run --h2 queue
done
run
run --h1 park
run --h1 fail-startup
rtk proxy bash experiments/run-guest-up.sh --kernel "$artifacts/kernel"
```

## Regression found and corrected

The first GS-local supervisor experiment reached clean secondary teardown
but its AROS child ultimately died from SIGSEGV. GDB followed the bootstrap
fork and stopped in `local_cpu()` called by `h2_supervisor()`, with GS
already restored to zero. A late X11 cleanup path was still reaching Exec.
The bootstrap now blocks guest signals, closes worker admission and
deactivates the kernel's local-state access before restoring GS. The
kernel uses its legacy boot-CPU supervisor field during the remaining
process cleanup.

## Guest matrix

The final kernel passed three signal-transport boots (`up.ZZ3lEc`,
`up.7kfu1S`, `up.OrX4cg`) and three pipe-transport boots
(`up.RErI0o`, `up.QCkzWg`, `up.RGfVTH`). Each run checked both
directions of the synchronous IPI, rejection after close, CPU-local
supervisor state and thread-clock accounting. Each also verified that
the same x86 spinlock operations used by PC exclude CPU 1 while CPU 0
holds a write lock, support both CPUs holding read locks, and allow
write acquisition after both readers release.

The ordinary boot with the new bootstrap (`up.nNnbrf`), H1 parked
boot (`up.0opzn9`), and ordinary boot with the reference bootstrap
(`up.VCPZoT`) passed. The H1 injected failure (`up.15dl42`) exited 1
before the guest smoke test. Every successful boot passed the
XMM15 and errno context test with two processes on CPU 0.

The [affinity tests](../H3/host-topology.md) use the same kernel and a
bootstrap with an additional CPU-discovery diagnostic.

## Limits

The IPI hooks are part of a boot-time diagnostic. The experiment does
not open secondary Exec scheduling. The missing validation is two
ordinary guest tasks running at once with ownership retained throughout
switching, wait/signal, and removal. See the
[scheduler integration boundary](../../../docs/hosted-scheduler-integration.md).
