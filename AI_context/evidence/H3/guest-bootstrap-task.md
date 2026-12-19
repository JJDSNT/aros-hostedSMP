# Secondary Exec bootstrap task in the hosted IPI callback

[Patch 0018](../../../patches/aros/0018-share-x86-bootstrap-task-lifetime.patch)
shares allocation and disposal of the secondary bootstrap task with native
x86 PC. CPU 0 builds the TCB, ETask, task memory list and register storage
using `Exec_InitETask` and `KrnCreateContext`. The PC wrapper still sets the
target affinity and initial context flags. Hosted first uses the shared
lifetime in a synchronous IPI diagnostic.

The hosted callback checks its CPU number, the initialized ETask fields and
register storage, and the bootstrap task's initial state. It installs the
task as current for its Exec nesting checks, then clears the slot before
returning. CPU 0 checks its own current task, nesting counts, quantum, slice
and scheduling flags before disposing of the bootstrap task. The earlier
stack-allocated marker could check the slot routing alone.

The IPI handler remains the execution context. The task has no hosted guest
stack or runnable context and is never published to a scheduler list. The
guest therefore still reports one execution CPU. Native PC runtime
qualification remains open.

## Validation

The incremental hosted kernel build used AROS checkpoint
`6890739e5904fae9fe4a981c52d6007ef33dd2dc` on
`codex/hosted-smp-bootstrap-task`. The
[shared scheduler reproduction](guest-shared-scheduler.md) applies
with patches 0001–0018. All 18 patches reapplied with whitespace
checking and reconstructed the 26 affected source files byte-for-byte.

| Guest mode | Run | Result |
|---|---|---|
| Directed IPI | `up.iCxrEE` | Bootstrap task and boot CPU field checks passed. |
| Pipe IPI | `up.wt6wRK` | Same bootstrap task checks passed. |
| Ordinary boot | `up.9VxLJI` | One CPU and context regression checks passed. |
| Ordinary boot with reference bootstrap | `up.leVFKb` | Same ordinary boot checks passed. |
| H1 injected failure | `up.7Y1eNg` | Expected exit 1 after the worker joined. |
| Directed IPI with C-Ray | `up.rPZsGQ` | One and two workers produced matching 128×128 pixel data. |

The successful boots passed the Exec preemption, XMM15 and errno checks.

```text
4b5fdd3d38408416bd37a3d30d3fdd4886020da1d3bacab225d3934be2a3d153  AROSBootstrap
51065a8fa5efca0bff36e72acf7044ac677cd5abbb969892f0ebc40f901e852e  kernel
```
