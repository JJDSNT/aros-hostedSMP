# H1 Linux hosted secondary lifecycle — 2026-12-18

Scope: Linux hosted x86_64, little-endian, a single parked secondary. The
implementation is AROS commit `31f27d7fdbcd4e7fd3bf705848e33c49a9db5456`
on branch `codex/hosted-smp-h1`, based on
`4bdb4827f9d4103be334f62381a2b6b618a5a711`. The registered Codex build
uses the `2026-12-12-37ec9a91d0-image` pair. Tests use that pair's
reference image with the rebuilt bootstrap and kernel in the overlay.
Host: Linux 6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39,
host GCC 13.3.0, pair GCC 10.5.0, allowed CPUs 0–7, cgroup
`cpu.max` of `max 100000`. Workers have no CPU pinning.

The [H1 source patch](../../../patches/aros/0001-linux-hosted-parked-secondary.patch)
is stored here for independent reproduction. Apply it with `git am` on
a task branch from the recorded AROS base revision, using a registered,
owned worktree. The patch applies cleanly to that base.

The bootstrap owns thread creation and teardown using its native Linux C
runtime. The kernel calls an optional, versioned bootstrap hook after
`LinuxProbeFPState`. The original bootstrap interface remains a valid
minimum for the kernel. The runtime selection is private to the bootstrap
process and defaults to off. The experimental hook resolves the C runtime
thread functions and thread signal masking only when requested.

The worker inherits blocked guest signals and checks its local errno
address against the boot thread's address before reporting its readiness.
It maps its alternate stack directly with `mmap` to avoid the bootstrap's
AROS allocator bookkeeping. It waits for EOF on a private pipe, then
disables and releases the stack. The host exit callback closes the pipe's
write end and joins the secondary. On injected failure the boot thread
joins the worker before rejecting experimental startup.

## Reproduction

With the branch checked out in the registered base tree:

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
run
for attempt in 1 2 3; do
    run --h1 park
    run --h1 fail-startup
done
rtk proxy bash experiments/run-guest-up.sh --kernel "$artifacts/kernel"
```

Use separate make invocations. The first attempt to run both top-level
targets in parallel collided while regenerating the bootstrap makefile.

## Results

| Mode | Runs | Observed |
|---|---|---|
| Rebuilt bootstrap and kernel, H1 off | `up.Ui5gF8` | Guest smoke test passed, no H1 diagnostics, exit 0. |
| H1 parked worker | `up.8GIY1v`, `up.BR6PVZ`, `up.u59WPN` | CPU 1 reported supervisor depth 0, independent host errno and masked guest signals. The guest smoke test continued to report CPU count 1 and CPU number 0. Shutdown released the stack and joined the worker. Exit 0 in all three. |
| H1 injected startup failure | `up.raDU9E`, `up.ydCZhY`, `up.2V80td` | The secondary was joined without publishing readiness. Startup exited 1 before reaching the guest smoke test in all three. |
| Reference bootstrap with rebuilt kernel | `up.53YAto` | The older bootstrap interface booted, passed the guest smoke test and exited 0. |

The normal and parked boots also rejected the smoke test's deliberate
two-CPU expectation. Run logs, statuses, manifests and overlays are under
`/tmp/aros-hostedsmp-h0-codex`. The final bootstrap's dynamic symbol table
has no direct import of `thrd_create`, `thrd_join`, or `pthread_sigmask`.

```text
e6a0b589a5d18537287f59e70824bc32de5f8f0772645328ae1017415ae5bd18  AROSBootstrap
5341e0a98872c0f217e1588b4e3f867943e6b8cef1ece72b72ccfb10e96be13b  kernel
```

## Coverage

This exercise covers normal guest startup and the DOS smoke test, worker
readiness and teardown, and rejection of an injected worker startup
failure. The worker never enters the guest scheduler. IPI delivery, task
execution on the worker, guest context handoff, other hosts and big-endian
targets are outside this H1 experiment.
