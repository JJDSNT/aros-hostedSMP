# Persistent scheduler affinity on hosted CPU 0

[Patch 0029](../../../patches/aros/0029-enable-hosted-exec-affinity-on-boot-cpu.patch)
uses the shared x86 bootstrap-affinity routine in the Linux hosted SMP
variant. It allocates the boot CPU mask, assigns masks to existing tasks,
and enables the existing Exec scheduler affinity policy. The CPU mask
domain remains active after startup, so new tasks can inherit an affinity
and existing tasks can change it through `task.resource`.

The variant advertises CPU 0 in its online mask. The boot thread's CPU
identity remains valid with the experimental IPI endpoint idle. There is
still no second scheduler-owned CPU, so the port keeps spinlock operations
inert in this one-CPU configuration. The normal build keeps its prior
startup and its scoped H2 diagnosis.

The guest probe in `--exec-smp-one` mode rejects empty and offline
affinity, accepts a CPU 0-only mask and `TASKAFFINITY_ANY`, and frees its
own copy. The scheduler continues to use the ETask-owned masks for task
selection and task cleanup. The two-CPU startup path still needs a
persistent endpoint, remote reschedule delivery and secondary preemption.

## Reproduction and results

Apply patches 0001–0029 and rebuild `kernel-link-unix` in the
[opt-in Exec SMP build](guest-exec-smp-build.md). Pass the resulting
kernel and the regular placement bootstrap to `experiments/run-guest-up.sh`
with `--exec-smp-one`. The probe releases its mask, then waits for a DOS
timer tick before switching to `TASKAFFINITY_ANY`. Existing context tests
exercise task creation, switching and cleanup with the affinity policy
still active.

| Mode | Run | Result |
|---|---|---|
| Opt-in SMP with scheduler affinity | `up.TBEHf4` | Accepted CPU 0 and ANY, rejected empty and offline masks, and passed context checks. |
| Opt-in SMP with C-Ray | `up.ycZUOj` | Matching 128×128 pixel data with one and two workers. |
| Ordinary boot | `up.ZJoTkp` | One-CPU startup and context checks passed. |
| Ordinary build with H2 signal | `up.kpuXUY` | Scoped affinity, IPI and context checks passed. |

All guest runs reported one online CPU. The local AROS checkpoint is
`85966b0f5f27487d71aec66beddd24811d57d373` on
`codex/hosted-exec-smp-affinity`. All 29 patches reapplied with
whitespace checking and reconstructed 49 affected files byte-for-byte.
The initial compile exposed the Exec `KernelBase` macro substitution.
The final shared routine uses each translation unit's existing access.
Native PC runtime was outside this matrix.

```text
69cf2306beec32e7c9e66016d1687ba878c6e7d6e4850f24d4e80b2827b9230e  kernel (SMP)
ff56196e0c809c81b3c7b5dc4041800831be1b86f6add427480157ac358fe1cd  kernel (UP)
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
```
