# Shared kernel spinlocks during hosted bootstrap

[Patch 0026](../../../patches/aros/0026-use-shared-spinlock-api-in-hosted.patch)
connects Linux hosted x86_64 to the shared kernel spinlock functions and
x86 atomic steps. Hosted supplies its own supervisor and current-task
queries. Real locking is enabled for the bounded bootstrap diagnostic,
using the same lifetime as its CPU mask domain. The one-CPU guest probe
checks the existing inert behavior after that domain closes.

The guest verifies that a writer on CPU 0 excludes both attempts on
CPU 1, that the two CPUs can share a read lock, and that CPU 1 can
acquire an uncontended write lock from its IPI handler with no task
owner. When the secondary executes on the bootstrap task's Exec stack
outside the handler, it checks that the write lock records that task as
owner and that releasing the lock clears the locked state.

These tests exercise the kernel APIs used by the shared SMP scheduler.
They leave the bootstrap task unpublished to the scheduler. A persistent
second Exec CPU, shared task-list ownership and per-CPU preemption remain
open.

## Reproduction

Apply patches 0001–0026 and rebuild `kernel-link-unix` as in the
[shared scheduler build commands](guest-shared-scheduler.md). Use the
bootstrap from the [secondary placement checkpoint](guest-secondary-affinity.md).
The local AROS checkpoint is `da1ffad608b927e21f3b26de924723baa45627f2` on
`codex/hosted-smp-spinlock-api`. The 26 patches reapplied with
whitespace checking and reconstructed the 42 affected source files
byte-for-byte.

| Mode | Run | Result |
|---|---|---|
| Directed IPI | `up.5KIiNL` | Cross-CPU contention and bootstrap write ownership passed. |
| Pipe IPI | `up.3GT4q2` | Same spinlock checks passed. |
| Directed IPI with sparse Linux affinity 0,7 | `up.I5xgPX` | Same checks passed with the secondary on Linux CPU 7. |
| Pipe IPI with only Linux CPU 7 | `up.jf7x22` | Same checks passed on one eligible Linux CPU. |
| Ordinary boot | `up.v8EG1T` | Spinlock calls remained inert. |
| Ordinary boot with reference bootstrap | `up.kXuskz` | Same ordinary behavior passed. |
| Unmodified reference guest | `up.UwehnH` | Same ordinary behavior passed. |
| H1 injected failure | `up.gSUFPQ` | Expected exit 1 after the worker joined. |
| Directed IPI and C-Ray | `up.7JI5QB` | One and two workers produced matching 128×128 pixel data. |

Each successful guest had one execution CPU and passed Exec preemption
and the XMM15 and errno checks. The first directed boot also logged
the shared scheduler returning to the hosted idle wait.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
9dd5e4d96dc4bdab77108654b3d24604a60a8e8211932fcc345238986dc4d131  kernel
```
