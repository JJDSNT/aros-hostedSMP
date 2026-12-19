# IPI transport during and after the hosted Exec bootstrap

[Patch 0021](../../../patches/aros/0021-retain-ipi-across-hosted-bootstrap.patch)
uses the secondary worker's event pipe for a bounded bootstrap request.
The boot thread holds a transport admission reference while the request is
outstanding. It publishes the entry and argument before notifying the pipe.
The worker acknowledges completion after returning from the task stack,
then goes back to serving IPIs. The v14 terminal handoff remains available
through the private bootstrap interface for the previous kernel.

The diagnostic checks transport progress while the bootstrap task is on
its own stack. CPU 1 sends a synchronous IPI to CPU 0 while its task is
installed. In signal mode the CPU 0 signal handler services the IPI. In
pipe mode the boot thread drains while waiting for completion. The kernel
repeats the bidirectional round trip after CPU 1 returns to the worker wait.
It then closes admission and checks rejection of a further call.

The request is bounded and sent by the boot thread during startup.
CPU 1 still has no scheduler-visible ownership of ordinary Exec tasks.
The test covers initialization and transport liveness, with affinity,
scheduler ownership and ongoing preemption still required.

The first directed boot of the live handoff timed out in `up.T20ylQ`.
The Linux thread status showed the private realtime signal pending and
blocked on CPU 0 after startup allocation. The final patch temporarily
unmasks only the private IPI signal while CPU 0 waits for the live
handoff, then restores its saved mask. The initial and final
reciprocal calls can also drain cooperatively on CPU 0 during the bounded
boot diagnostic. This covers a masked signal when the normal boot
interrupt state has already been restored.

With the first mask fix, CPU 0 received the call from the task stack
in `up.YcTsvK`. The reciprocal call after the task returned timed out
because the task's nesting probe left the worker's private IPI signal
blocked. The final patch restores the worker's host mask before it
acknowledges the handoff.

## Reproduction

Apply patches 0001–0021 to the pinned AROS base and use the
[shared scheduler build and guest commands](guest-shared-scheduler.md).
Run with `--h2 signal` and `--h2 queue`. The runner checks the direct task
entry, the IPI from the task stack and the second reciprocal exchange.
For version 14 compatibility, use the runner stored at the
[terminal handoff checkpoint](guest-bootstrap-handoff.md) and pair
one artifact from that build with one artifact from this build.

The AROS checkpoint is `4ac88e77e4d194a66b32856296f29c9844d1f139`
on `codex/hosted-smp-live-handoff`. All 21 patches reapplied with
whitespace checking and reconstructed the 27 affected source files
byte-for-byte. Patch 0021 includes both mask fixes so it can be applied
as a standalone change to the terminal handoff checkpoint.

## Results

| Guest mode | Run | Result |
|---|---|---|
| Directed IPI | `up.OdyYxY` | Call from task stack and post-return round trip passed. |
| Pipe IPI | `up.PK9aUI` | Same checks passed with cooperative draining. |
| Pipe IPI with a single eligible Linux CPU | `up.E7jABX` | Same checks passed under shared host CPU affinity. |
| Ordinary boot | `up.MWDYFY` | CPU and context checks passed. |
| H1 injected failure | `up.frM00q` | Expected exit 1 after joining without publishing readiness. |
| New kernel with v14 bootstrap | `up.Uez08s` | Terminal handoff passed. |
| New bootstrap with previous kernel | `up.FjUsci` | Terminal handoff passed. |
| Directed IPI and C-Ray | `up.AotBv5` | One and two workers produced matching 128×128 pixel data. |

All successful boots reported one scheduler-visible CPU and passed the
Exec preemption, XMM15 and errno checks.

```text
d0b455bda539677d74d94bdeb476bdbe9a1031ee6e3caa2ad94dcb343a98f1fa  AROSBootstrap
94bf76bfbd49cbdc985e783d9c8abd3bf6badffb39ae8af7d129d6fc46008b03  kernel
```
