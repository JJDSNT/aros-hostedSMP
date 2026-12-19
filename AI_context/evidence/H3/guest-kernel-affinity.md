# Kernel affinity operations for hosted bootstrap admission

[Patch 0024](../../../patches/aros/0024-use-kernel-affinity-api-in-hosted-bootstrap.patch)
uses the kernel mask API in the hosted bootstrap path. Mask storage has a
fixed width for the diagnostic CPU domain. The kernel allocates, clears,
sets, tests and frees it through the same API that Exec SMP calls. The
membership operation checks the CPU range before applying the selector and
handles NULL, `TASKAFFINITY_ANY` and `TASKAFFINITY_ALL_BUT_SELF`.
Mutation and disposal ignore the sentinel values.

The Linux x86_64 startup path activates the capacity after IPI queue
initialization. CPU 0 creates and updates the bootstrap mask. CPU 1
checks its membership before installing the current task. CPU 0 frees
the mask after the worker returns, and resets the capacity before the
ordinary guest starts. The normal guest probe checks that mask allocation
returns NULL after startup in both ordinary and experimental boots.

The boot diagnostic checks rejected CPU 0-only admission on CPU 1,
successful CPU 1-only entry, selector semantics and an out-of-range
CPU number. The public online count remains one. The mask still
belongs to the handoff, pending the hosted SMP ETask and scheduler
integration.

## Reproduction

Apply patches 0001–0024 and rebuild `kernel-link-unix` as in the
[shared scheduler build commands](guest-shared-scheduler.md). Use the
bootstrap from the [secondary placement checkpoint](guest-secondary-affinity.md).
Run the guest with `--h2 signal`, `--h2 queue` and ordinary mode.

The local AROS checkpoint is `6a382de62cf724dced381e31b81ad93762f4c1ba`
on `codex/hosted-smp-kernel-affinity`. All 24 patches reapplied with
whitespace checking and reconstructed the 35 affected source files
byte-for-byte.

| Guest mode | Run | Result |
|---|---|---|
| Directed IPI | `up.al6ruh` | Mask API, selector checks and handoff passed. |
| Pipe IPI | `up.gFLmGF` | Same checks passed. |
| Directed IPI with sparse Linux affinity 0,7 | `up.T3KNGR` | Dense CPU 1 selected on Linux CPU 7. |
| Pipe IPI with only Linux CPU 7 | `up.39dTq4` | Same guest mask checks passed. |
| Ordinary boot | `up.GdAc4Q` | Affinity allocation stayed disabled. |
| Ordinary boot with reference bootstrap | `up.tO3e9j` | Same ordinary guest checks passed. |
| Unmodified reference guest | `up.qYEmVm` | Same ordinary guest checks passed. |
| H1 injected failure | `up.hSef6S` | Expected exit 1 after joining the worker. |
| Directed IPI and C-Ray | `up.G6xvnT` | One and two workers produced matching 128×128 pixel data. |

All successful boots passed the one-CPU guest query, post-startup
mask allocation control, and Exec preemption, XMM15 and errno checks.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
81bb44b79a87e231fd016ca1c081e4b553e7ffd6e10aaa568e52d9e0ba36c623  kernel
```
