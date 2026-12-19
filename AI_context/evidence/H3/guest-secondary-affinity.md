# Place the secondary hosted vCPU on an eligible Linux CPU

[Patch 0022](../../../patches/aros/0022-pin-secondary-to-dense-linux-affinity.patch)
maps dense guest CPU indexes through the Linux affinity bitmap in
ascending order. During the H2/H3 diagnostic, CPU 1 applies a
single-CPU Linux affinity mask to its host thread before publishing
readiness. It checks its current Linux CPU before readiness and again
after returning from the Exec bootstrap stack. A placement failure
follows the worker startup rollback and leaves the experimental endpoint
unpublished. Under one eligible CPU the diagnostic shares that CPU.

The mapping helper uses native word sizes at the Linux syscall boundary.
The standalone enumerator checks a synthetic sparse bitmap across word
boundaries, including rejection of an index past its final member. It
also compares the helper to direct iteration of the real Linux mask.
The guest runner independently derives the expected Linux CPU from
Python's `os.sched_getaffinity(0)`.

The boot thread retains its original Linux affinity. This step establishes
the secondary's host placement. Adding the secondary to Exec's scheduler
still requires its guest affinity mask and scheduler ownership.

## Reproduction

Apply patches 0001–0022 and rebuild `kernel-bootstrap-hosted`. Use the
kernel from the [live handoff checkpoint](guest-live-handoff.md) and
the guest commands in the [topology reproduction](host-topology.md).
On this host the standalone enumerator reported
`count=8 0:0 1:1 2:2 3:3 4:4 5:5 6:6 7:7`,
`count=2 0:0 1:7` and `count=1 0:7`.

The local AROS checkpoint is `a268de833591c02771b1b2414dae9a31b9bd03a9`
on `codex/hosted-smp-secondary-affinity`. All 22 patches reapplied with
whitespace checking and reconstructed the 27 affected files byte-for-byte.

## Results

| Mode | Linux CPU mask | CPU 1 ran on | Run |
|---|---|---:|---|
| Directed IPI | 0–7 | 1 | `up.GBOWnj` |
| Pipe IPI | 0–7 | 1 | `up.gOPvNt` |
| Directed IPI | 0,7 | 7 | `up.b1bUQI` |
| Pipe IPI | 7 | 7 | `up.Np983W` |
| Ordinary boot | 0–7 | | `up.8fDGv5` |
| H1 park | 0–7 | | `up.rlANn0` |
| H1 injected startup failure | 0–7 | | `up.sZQpjN` |
| Directed IPI with C-Ray | 0–7 | 1 | `up.9CZsf9` |

All successful boots passed the one-CPU guest query and the Exec
preemption, XMM15 and errno checks. C-Ray produced matching pixel data
with one and two workers. The H1 failure control exited with status 1
after joining the worker. A placement-specific failure was not injected.

```text
8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922  AROSBootstrap
94bf76bfbd49cbdc985e783d9c8abd3bf6badffb39ae8af7d129d6fc46008b03  kernel
```
