# Secondary bootstrap ownership in Exec TaskRunning

[Patch 0035](../../../patches/aros/0035-admit-hosted-secondary-bootstrap-to-taskrunning.patch)
allows the bounded startup H2 diagnostic in the opt-in Exec SMP build.
CPU 1 sets the bootstrap ETask's CPU number from its dense transport
ID and installs the task in
its current-task slot and the shared TaskRunning list under the native
x86 running-list lock. From its prepared guest stack, CPU 1 asks CPU 0
to verify the task's list membership, ownership and running state.
CPU 1 removes the task and clears its slot before returning to the
host worker. CPU 0 verifies list absence before releasing the task.
The existing wrong-affinity control must still reject entry.

The first build (`4aa777e265`, run `up.1HEEOo`) used `KrnGetCPUNumber()`
to label the bootstrap. That entry returns zero in the current hosted
kernel, so the cross-CPU observation rejected publication with the
wrong owner. The diagnostic uses the private secondary ID until the
public CPU API can report scheduler admission.

The diagnostic closes IPI admission and leaves CPU 1 parked after
returning. The normal scheduler starts with one online CPU. CPU 1
still needs persistent admission, its own quantum and a test with
ordinary preemptible Exec tasks.

## Reproduction

Apply patches 0001–0035 from `4bdb4827f9`. The local AROS checkpoint is
`24753a94f4c371641b9887c8c21cbecdc2124f2f` on
`codex/hosted-exec-smp-task-running`. Strict sequential patch application
reconstructed the 51 changed files byte-for-byte.

Build `kernel-link-unix` in both configurations and use the
[IPI return bootstrap](guest-ipi-return-context.md).
With the opt-in kernel, run `experiments/run-guest-up.sh --exec-smp-one
--h2 signal` with the rebuilt kernel and transport bootstrap. Repeat
with `--h2 queue`, and with `taskset -c 0,7` where available. Run the
ordinary kernel with and without H2 and the opt-in kernel without H2
for regression coverage.

## Guest results

Runs used isolated overlays of `2026-12-12-37ec9a91d0-image`. All
successful runs reported one scheduler-visible CPU after startup and
passed the preemption, XMM15 and errno tests. In H2 runs, the test
checked the empty current-task slot whenever it observed an idle
transition. The plain opt-in runs required the idle check.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, directed signal IPI | `up.U5sqwa` | Exit 0. CPU 0 observed CPU 1 ownership and verified removal. |
| Opt-in SMP, pipe IPI | `up.kL48HC` | Exit 0. The same ownership and removal checks passed. |
| Opt-in SMP, signal IPI, Linux affinity `0,7` | `up.6ifx0N` | Exit 0. Linux CPU 7 ran guest CPU 1 and publication used guest ID 1. |
| Opt-in SMP without H2 | `up.qMTGbc` | Exit 0 |
| Opt-in SMP with C-Ray | `up.eV0eCr` | Exit 0. One and two workers produced identical decoded 128×128 pixels. |
| Opt-in SMP with reference bootstrap | `up.fQz39H` | Expected exit 1 from the stack-interface version check. |
| Ordinary kernel, rebuilt bootstrap | `up.3MWOsm` | Exit 0 |
| Ordinary kernel, directed signal IPI | `up.Yy38ES` | Exit 0 |
| Ordinary kernel, pipe IPI | `up.Ga3IQv` | Exit 0 |
| Ordinary kernel, reference bootstrap | `up.RyKJkk` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `3f43d53a9c332c2e069f090aae1fe83ace78dd40ce0a5ad7b846dbae5de0ee5b`
- Opt-in kernel: `ee2fd440cab1cb1a2a1d2e3d9a5f0b3526627c2c7c45b3c18df549f5fd92fe17`
