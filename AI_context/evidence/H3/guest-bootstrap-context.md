# Secondary bootstrap context entry on Linux x86_64

[Patch 0019](../../../patches/aros/0019-enter-hosted-secondary-bootstrap-context.patch)
attaches an Exec stack to the secondary bootstrap task's memory list.
The boot CPU uses x86 `PrepareContext` to fill the task's preallocated
frame with its entry point, first argument and stack pointer. The task
stack also contains the ordinary x86 `TaskExitStub` and a continuation
that restores the interrupted stack.

CPU 1 enters the prepared frame with its experimental IPI masked. The
entry verifies the live stack pointer is inside the task's Exec stack
before checking its current task and nesting slots. The callback returns
through the exit stub, restores the interrupted stack and clears the
current-task slot. CPU 0 waits for the synchronous IPI to complete
before freeing the task and checking the boot regression.

The trampoline loads the three values required by this initial C entry.
Actual scheduler dispatch still requires SMP task affinity, CPU
ownership and the full hosted context-switch path. The IPI callback runs
in supervisor context and the task is unpublished to the scheduler.
The guest still has one execution CPU.

## Validation

The incremental Exec and kernel build used local AROS checkpoint
`83c537dc53abdd4abc1623b7a7d1c8f314f52d6f` on
`codex/hosted-smp-bootstrap-context`. The
[shared scheduler reproduction](guest-shared-scheduler.md) applies with
patches 0001–0019 and the corresponding guest runner. All 19 patches
reapplied with whitespace checking and reconstructed the 27 affected
source files byte-for-byte.

| Guest mode | Run | Result |
|---|---|---|
| Directed IPI | `up.fGZ1jp` | Bootstrap stack entry and return passed. |
| Pipe IPI | `up.2KI6Iu` | Same bootstrap context checks passed. |
| Directed IPI, Linux affinity CPU 0 only | `up.EQK3Wb` | Same checks passed with both diagnostic threads sharing one host CPU. |
| Ordinary boot | `up.sFJkZe` | Guest CPU and preemption checks passed. |
| Ordinary boot, reference bootstrap | `up.WGyt3n` | Same ordinary boot checks passed. |
| H1 injected failure | `up.AR4nRu` | Expected exit 1 after joining the worker. |
| Directed IPI and C-Ray | `up.IHstcd` | One and two workers produced matching 128×128 pixel data. |

Each successful guest run passed the preemption, XMM15 and errno checks
with one scheduler-visible Exec CPU. Native x86 runtime remains unqualified.

```text
4b5fdd3d38408416bd37a3d30d3fdd4886020da1d3bacab225d3934be2a3d153  AROSBootstrap
30b27ea97545cbf7388e60f27c661aa98dac5b845e7b8cfad7d32a010ea7e9b6  kernel
```
