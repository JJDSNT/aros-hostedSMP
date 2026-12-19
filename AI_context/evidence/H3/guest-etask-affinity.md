# Exec ownership of the hosted bootstrap affinity mask

[Patch 0025](../../../patches/aros/0025-own-hosted-bootstrap-mask-in-etask.patch)
stores the bootstrap affinity mask in `IntETask.iet_CpuAffinity`. The
experimental Linux x86_64 uniprocessor build appends this field to its
private ETask to preserve prior field offsets. SMP builds already have
the field. The public task structures and library interface are outside
the change.

The initial integration tried to include the private ETask definition
in the hosted kernel translation unit. Its AROS time types collided
with the Linux host headers. The final patch keeps ETask accessors within
Exec and links the hosted kernel directly to those private functions.

CPU 0 configures the ETask mask before submitting the bootstrap. CPU 1
uses that field for the CPU 0-only negative control and CPU 1-only
admission. The task also checks the field after it becomes the current
task and enters its Exec stack. After synchronized return, CPU 0 calls
the shared bootstrap disposal path. Exec cleanup frees the ETask's
mask while the diagnostic mask domain remains active.

The handoff still runs the bootstrap task as a bounded diagnostic. The
guest still reports one execution CPU. Persistent CPU admission, sharing
the SMP scheduler ownership and a runnable workload on CPU 1 remain open.

## Reproduction

Apply patches 0001–0025 and rebuild `kernel-link-unix` as in the
[shared scheduler build commands](guest-shared-scheduler.md). Use the
bootstrap from the [secondary placement checkpoint](guest-secondary-affinity.md).
The local AROS checkpoint is `54e9dcb216ebb9ac22177c34611d3f7482c5fb29`
on `codex/hosted-smp-etask-affinity`. The 25 patches reapplied with
whitespace checking and reconstructed the 38 affected source files
byte-for-byte.

| Mode | Run | Result |
|---|---|---|
| Directed IPI | `up.8pKi9t` | Mask checked before entry and from the task stack. |
| Pipe IPI | `up.pAK6KN` | Same ETask and handoff checks passed. |
| Directed IPI with Linux affinity 0,7 | `up.AtUtx9` | Dense guest CPU 1 selected on Linux CPU 7. |
| Pipe IPI with only Linux CPU 7 | `up.NSENbX` | ETask admission and reciprocal IPI passed. |
| Ordinary boot | `up.I2vtit` | One CPU and context tests passed. |
| Ordinary boot with reference bootstrap | `up.lRo0kn` | Same ordinary boot checks passed. |
| H1 injected failure | `up.39s1cx` | Expected exit 1 after the worker joined. |
| Directed IPI and C-Ray | `up.Xmjwnf` | One and two workers produced matching 128×128 pixel data. |

All successful guest runs passed the post-startup allocation check and
the Exec preemption, XMM15 and errno checks.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
97f271d27991b71b823ffb15d3c759fd4f277f7dbb84af4938d6037d7c926deb  kernel
```
