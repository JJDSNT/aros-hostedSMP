# Direct CPU-number IPI calls for hosted Exec

[Patch 0027](../../../patches/aros/0027-route-hosted-exec-ipis-by-cpu-number.patch)
accepts a dense target CPU number in the common IPI queue. Direct calls
use the same admission, call pool, queue publication and completion as
mask calls. The hosted SMP `Signal()` forwarding branch uses this entry
instead of allocating a mask or using a fixed 256-CPU stack bitmap.
Cancellation reaches the common queue directly.

In the boot diagnostic, CPU 1 queues two asynchronous calls to itself
from an IPI handler, then cancels the call matching the designated
second argument. A later synchronous IPI waits behind the earlier
entries and checks that only the other call ran. The test exercises
the queue and its cancellation, while the compiled hosted kernel
still has one scheduler-visible CPU. The real cross-CPU `Signal()`
branch requires the future SMP Exec build and task ownership.

The host harness runs both the existing mask route to CPU 32 and the
direct route to CPU 256. Its fault and closure controls cover failed
allocation, out-of-range targets, closure with an admitted request,
and full pools. These runs exercise CPU indexes and queue behavior;
they use a simulated two-thread transport.

## Reproduction

Apply patches 0001–0027 and rebuild `kernel-link-unix` with the
[shared scheduler build commands](guest-shared-scheduler.md). Use
the bootstrap from the [secondary placement checkpoint](guest-secondary-affinity.md).
The local AROS checkpoint is `0a0b476593030c52276dbf9b62869bb30a01d6ac`
on `codex/hosted-smp-directed-exec-ipi`. All 27 patches reapplied with
whitespace checking and reconstructed the 43 affected source files
byte-for-byte.

`bash experiments/run-ipi-queue.sh ~/AROS-base-linux-x86_64-codex`
passed 100 repetitions each of steady, close-in-flight and full-pool
scenarios for both the CPU 32 bitmap and CPU 256 direct-call modes
(`/tmp/aros-hostedsmp-h2-queue.eoAiuP`). The original upstream and
fixed-capacity controls passed.

| Mode | Run | Result |
|---|---|---|
| Directed IPI | `up.G2PgyE` | Only the selected request was cancelled. |
| Pipe IPI | `up.1i4zmT` | Same selective cancellation and completion checks passed. |
| Directed IPI with Linux affinity 0,7 | `up.iWbsPt` | Queue and handoff checks passed. |
| Pipe IPI with only Linux CPU 7 | `up.izBexY` | Same queue checks passed. |
| Ordinary boot | `up.7Kqlue` | One-CPU and context regression checks passed. |
| Ordinary boot with reference bootstrap | `up.Eig0I9` | Same ordinary guest checks passed. |
| H1 injected failure | `up.e6cEVz` | Expected exit 1 after the worker joined. |
| Directed IPI and C-Ray | `up.LVi2Kw` | One and two workers produced matching 128×128 pixel data. |

Each successful guest passed the Exec preemption, XMM15 and errno checks
with one scheduler-visible CPU.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
f4c2c5932a538c331239005723097ed5a59d0b24a46c2d7e4cfa0f8e91d2cb32  kernel
```
