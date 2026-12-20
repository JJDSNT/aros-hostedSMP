# Shared reschedule decision at directed IPI return

[Patch 0034](../../../patches/aros/0034-route-hosted-ipi-return-to-rescheduler.patch)
shares the hosted interrupt reschedule decision with the Linux directed
IPI return. The caller enters supervisor context around that decision.
The ordinary IRQ exit still processes global soft interrupts before
the decision; directed IPIs skip that work. The SMP route requires a
CPU in the scheduler's online count, CPU-local Exec state, a current
task and a pending switch request. It excludes boot polling.

The startup diagnostic runs on the secondary's Exec bootstrap stack
with task switching disabled. It requests a remote switch from CPU 0
and passes the captured frame through the same decision. The check
requires the switch flag to remain set and the current task, PC and SP
to remain intact. The diagnostic then clears its request. The pipe
control exercises queue delivery without entering the signal return.

## Reproduction

Apply patches 0001–0034, rebuild `kernel-link-unix` in the ordinary and
opt-in SMP configurations, and reuse the
[IPI return bootstrap](guest-ipi-return-context.md). Run the ordinary
kernel with `experiments/run-guest-up.sh --h2 signal` and repeat with
`--h2 queue` and H2 disabled. Run the opt-in kernel with
`--exec-smp-one`. The local AROS checkpoint is
`4e383de1dfa61bc0f91f92906a7ad0c2dc98b34e` on
`codex/hosted-exec-smp-ipi-dispatch`. Strict sequential patch application
reconstructed the 51 changed files byte-for-byte from `4bdb4827f9`.

CPU 1 remains outside the scheduler. The test exercises the deferral
with a real signal frame and does not cover switching to another task
from an IPI. Ordinary IRQ-driven preemption remains a separate check.

## Guest results

Runs used isolated overlays of `2026-12-12-37ec9a91d0-image`. Every
successful boot reported one scheduler-visible CPU and passed the
two-task preemption, XMM15 and errno checks.

| Mode | Run | Result |
| --- | --- | --- |
| Ordinary with rebuilt kernel and transport bootstrap | `up.vMK1NM` | Exit 0 |
| Directed signal IPI | `up.O6G2XL` | Exit 0. The return deferred the switch and kept the interrupted PC and SP. |
| Pipe IPI | `up.0bUSGD` | Exit 0. No directed signal frame was observed. |
| Ordinary with reference bootstrap | `up.LKrgCR` | Exit 0 |
| Opt-in SMP | `up.ul2wE1` | Exit 0. Preemption and return from idle passed. |
| Opt-in SMP with C-Ray | `up.jdKSMO` | Exit 0. One and two workers produced identical decoded 128×128 pixels. |
| Opt-in SMP with reference bootstrap | `up.oK64j8` | Expected exit 1 from the existing scheduler stack version check. |

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `3f43d53a9c332c2e069f090aae1fe83ace78dd40ce0a5ad7b846dbae5de0ee5b`
- Opt-in kernel: `64e43055fdd1a6b1a2c13790e338c44010e446c192b494911a971cf8c79eb482`
