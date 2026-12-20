# Persistent hosted secondary with an Exec idle task

[Patch 0043](../../../patches/aros/0043-keep-hosted-secondary-online-with-exec-idle-task.patch)
adds an opt-in two-vCPU startup mode `online-signal`. CPU 1 joins the
shared scheduler with a prepared, CPU 1-only idle task and publishes
count two from that task's guest stack. The bootstrap pins both
threads to distinct eligible Linux CPUs and saves the original boot
thread affinity for shutdown. The idle task waits for the
directed wake signal. When a CPU 1 task becomes ready, the normal
Exec ready-list and reschedule paths select it over idle. Shutdown
closes IPI admission, wakes the secondary and joins the host worker
after it has removed the idle task and withdrawn its online count.

The DOS test checks the CPU count through the public kernel and
processor resources. It creates two ordinary compute tasks with the
same priority pinned to CPU 1. The first spins until the peer runs.
The peer observes progress from the CPU 0 test thread and spins until
the first task resumes. The CPU numbers and the two-way progress
requirements verify preemption on CPU 1. The test removes both tasks
after they park. CPU 0 uses the existing preemption, XMM15 and errno
test. The bootstrap also runs the existing secondary context round trip.

This opt-in mode fixes the scheduler count at two and requires at
least two eligible Linux CPUs. Cross-CPU lifecycle and service stress
coverage and sizing from the full eligible mask are separate work.

## Reproduction

Apply patches 0001–0043 to AROS `4bdb4827f9`. The local checkpoint is
`9d05c7f39d4bdc6ebd6a37fefe11d59519bd44b7`. Strict sequential patch
application reconstructed all 54 changed files. Rebuild the ordinary
`kernel-bootstrap-hosted` and both `kernel-link-unix` configurations.
Run `experiments/run-guest-up.sh --exec-smp-one --h2 online-signal`
with the rebuilt bootstrap and opt-in kernel. Repeat with `taskset -c 0,7`
where available. Keep `runtime-signal`, bounded H2 and ordinary boots
as controls.

## Guest results

Eight configurations passed in the main matrix. A verification repeat
added explicit CPU 0 checks to both context-test workers before and
after preemption. Both full-mask and sparse-mask runs reported two
CPUs through the public kernel and processor resources, preempted
ordinary tasks on both guest CPUs and observed CPU 0 progress from
CPU 1 while the bootstrap bound them to distinct Linux CPUs. Shutdown
recorded secondary withdrawal followed by worker join. C-Ray and load
accounting were outside this matrix.
[Regression matrix](logs/online-secondary-matrix.txt), [CPU identity checks](logs/online-secondary-cpu-identity.txt), [sparse serial log](logs/online-secondary-sparse-serial.txt)

The first two-task guest probe reused and freed the affinity mask after
passing it to `NewCreateTask`. That tag transfers ownership to Exec.
The failure reproduced as a free-list double-free in `up.LwLiDV`.
Using distinct task-owned masks corrected the probe.

| Configuration | Run | Result |
| --- | --- | --- |
| Persistent two-vCPU, full mask | `up.z1kmZT`, `up.7ieYTV` | Linux CPUs 0 and 1, post-boot preemption and overlap |
| Persistent two-vCPU, Linux mask `0,7` | `up.3jj2X8`, `up.NNgnk1` | Linux CPUs 0 and 7, post-boot preemption and overlap |
| Opt-in runtime IPI only | `up.hPy4Vy` | One online CPU and post-boot IPI round trip |
| Opt-in bounded signal H2 | `up.w4SmOg` | One online CPU after the diagnostic |
| Opt-in bounded pipe H2 | `up.0GQ1lI` | One online CPU after the diagnostic |
| Opt-in without H2 | `up.T1Aqyw` | One online CPU |
| Ordinary without H2 | `up.MGH5Y3`, `up.phmKWI` | One online CPU |
| Ordinary signal H2 | `up.mt7fcM` | One online CPU with directed IPI controls |

Tested SHA-256 values:

- Bootstrap `d94df5465eaed5cbee28493a4059290e0649b60ac507c75523a9ce8b2952c04e`
- Ordinary kernel `8297e4d253547a9ed9808930befbd4879a98e37f6eeca2e70b398602df0ec0d9`
- Opt-in kernel `abd46244d39862ac1440434fa3ff28ba35fbe14e408fbe357ba01774cf14a8de`
