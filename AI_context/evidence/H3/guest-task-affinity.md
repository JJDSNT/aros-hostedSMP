# Guest affinity for the hosted bootstrap handoff

[Patch 0023](../../../patches/aros/0023-share-x86-mask-bits-for-bootstrap-affinity.patch)
shares x86 PC and IPI bitmap operations over 32-bit words. It uses an
unsigned shift for bit 31 and keeps each caller's sentinel and bounds
policy at its entry point. The hosted handoff allocates a zeroed mask
from the diagnostic CPU capacity, releasing it along with the bootstrap
task after the worker acknowledges completion.

The guest first asks CPU 1 to enter the bootstrap with a CPU 0-only
mask. The handoff rejects it before installing the current task. CPU 0
then selects CPU 1 and tries the same bootstrap again. The worker checks
its dense CPU number against the mask before it installs the task and
enters the stack. The direct handoff and live IPI checks run as before.

The hosted diagnostic attaches this mask to the handoff descriptor.
The ordinary hosted build continues to expose one CPU. Native runtime
was outside the validation matrix, and the hosted SMP ETask and scheduler
still need to own the task and its affinity.

`bash experiments/run-ipi-queue.sh ~/AROS-base-linux-x86_64-codex` checks
bits 31 and 32, mask size rounding, and the last valid CPU in the queue.
It ran 100 steady, 100 close-in-flight, and 100 queue-full scenarios against
CPU 32 in `/tmp/aros-hostedsmp-h2-queue.ZX8WA0`. Fixed-capacity and upstream
controls passed as well.

## Reproduction

Apply patches 0001–0023 and rebuild `kernel-link-unix` using the
[shared scheduler build commands](guest-shared-scheduler.md).
Use the bootstrap from the [secondary placement checkpoint](guest-secondary-affinity.md).
The local AROS kernel checkpoint is
`37c265efca7b32cb97b728c990f87d91f3050ab7` on
`codex/hosted-smp-guest-affinity`. The 23 patches reapplied with
whitespace checking and reconstructed the 30 affected source files
byte-for-byte.

## Results

| Mode | Run | Result |
|---|---|---|
| Directed IPI | `up.Ce8wTo` | CPU 0-only mask rejected and CPU 1-only mask accepted. |
| Pipe IPI | `up.tNRU6d` | Same affinity and handoff checks passed. |
| Directed IPI with sparse Linux affinity 0,7 | `up.2uSVaw` | Dense guest CPU 1 selected on Linux CPU 7. |
| Pipe IPI with one eligible Linux CPU | `up.VkX74P` | The same guest affinity controls passed. |
| Ordinary boot | `up.FOML3x` | CPU and context checks passed. |
| Ordinary boot with reference bootstrap | `up.aWVjf4` | Same ordinary boot checks passed. |
| H1 injected startup failure | `up.qxjVh4` | Expected exit 1 after the worker joined. |
| Directed IPI and C-Ray | `up.vBBki0` | One and two workers produced matching 128×128 pixel data. |

Successful boots reported one Exec CPU and passed the Exec preemption,
XMM15 and errno checks.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
a52fe9ee3098e2101288680f5f13a15e34f31671485a08a68f395b26e33efa3e  kernel
```
