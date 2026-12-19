# Hosted IPI queue capacity

[Patch 0016](../../../patches/aros/0016-size-hosted-ipi-queues-at-boot.patch)
allows the shared IPI queue to allocate one table at boot. It checks the
allocation size before requesting memory, initializes all pools before
publishing the table, and keeps its capacity fixed for the lifetime of the
kernel. The existing fixed-capacity code remains available to native ports.

[Patch 0017](../../../patches/aros/0017-provision-hosted-ipi-from-linux-affinity.patch)
passes the Linux affinity count through the versioned private bootstrap
interface. The H2 diagnostic reserves at least two entries so it still runs
under single-host-CPU affinity. The worker transport admits only CPU 0 and
CPU 1, and the guest test checks that it rejects CPU 2 even when a queue exists
for that CPU. The ordinary boot never allocates this table.

`bash experiments/run-ipi-queue.sh ~/AROS-base-linux-x86_64-codex` runs the
upstream and patched fixed-capacity controls, then runs the dynamic queue
with CPU 32 as the target. All 100 steady, 100 close-in-flight and 100
queue-full runs passed in `/tmp/aros-hostedsmp-h2-queue.5a0ceP`. Each dynamic
run verifies recovery from allocation failure, rejection of an out-of-range
bit, and the second word of the IPI destination mask. These are host tests
of queue mechanics. The guest still needs a real secondary Exec bootstrap
task and shared SMP scheduler ownership before another CPU can run tasks.

All 17 numbered patches reapplied with whitespace checking and reconstructed
the 24 affected source files byte-for-byte. Native runtime qualification was
outside this matrix.

## Guest validation

The incremental bootstrap and kernel builds used local AROS checkpoint
`f72cad374521ac0ff9a4ce0ca169d6346ee88b41` on
`codex/hosted-smp-ipi-capacity`. The
[topology reproduction](host-topology.md) uses the same reference guest
overlay and process-local Linux affinity settings.

| Mode | Eligible Linux CPUs | IPI capacity | Run |
|---|---:|---:|---|
| Directed IPI, full affinity | 8 | 8 | `up.1nNClD` |
| Pipe IPI, full affinity | 8 | 8 | `up.4BvQ30` |
| Directed IPI, CPU 0 only | 1 | 2 | `up.W46pUG` |
| Directed IPI, sparse CPUs 0 and 7 | 2 | 2 | `up.nFnpEg` |
| Ordinary boot, rebuilt bootstrap | | | `up.U7HLLw` |
| Ordinary boot, reference bootstrap | | | `up.9LDYEX` |
| H1 injected failure, expected exit 1 | | | `up.rui9Sy` |
| Directed IPI with C-Ray | 8 | 8 | `up.wYOXjk` |

Every successful guest run reported one Exec CPU and passed the preemption,
XMM15 and errno tests. C-Ray produced identical 128×128 pixel data with one
and two pthread workers. The H1 failure control joined the secondary before
guest startup.

```text
4b5fdd3d38408416bd37a3d30d3fdd4886020da1d3bacab225d3934be2a3d153  AROSBootstrap
a4117faaaa17be39aba779da1639f159eb3db715fc16793c4fc8ccb89737f717  kernel
```
