# Hosted SMP outgoing task ownership

[Patch 0033](../../../patches/aros/0033-release-hosted-smp-outgoing-task-before-publication.patch)
clears the hosted SMP current-task slot under the running-list lock
after the outgoing context is saved and before the task is published
to another list. The shared scheduler still updates task state and
list membership under the existing locks. The hosted dispatcher
already waits for a ready task instead of reusing the outgoing task.
Its finalizing-task check now uses the candidate rather than the
previous CPU-local pointer. A hosted stack-bounds failure logs the
offending bounds while the CPU still owns the task and uses a system
alert after release.

The hosted signal paths account for the empty slot. An interrupt can
dispatch from idle without saving a nonexistent task. A syscall
nested in the idle dispatch handles its IRQ callbacks and leaves the
outer frame in charge of dispatch. Exec `Signal()` skips its priority
comparison when there is no running task. The idle dispatcher checks
TaskReady after the wake interrupt.

The initial checkpoint `3936eeae0be474aba7020f9aa59d1e0350584ca9`
entered idle with an empty slot and then faulted in `Exec_54_Signal`
when it compared priorities through the null current-task pointer
(`up.3i7rdk`, exit 255).

Local AROS checkpoint `2b689b886c7270477e080cf7eec6dab48d7e076e`
is on `codex/hosted-exec-smp-task-release`. Strict sequential replay
of patches 0001–0033 from `4bdb4827f9` reconstructed the 50 changed
files byte-for-byte.

## Reproduction

Rebuild `kernel-link-unix` in the ordinary and opt-in builds. Use the
[IPI return bootstrap](guest-ipi-return-context.md). Run the guest test
with `--exec-smp-one`; it checks that idle has no current Exec task
and exercises preemption, XMM15, errno and both valid and offline
affinity. Run the ordinary kernel with H2 directed and pipe modes and
with H2 disabled. The native PC scheduler retains its outgoing-task
fallback and was outside the runtime matrix.

The opt-in guest still has one scheduler-owned CPU. Concurrent task
reuse and remote eviction remain unqualified.

## Guest results

The runs used isolated overlays of the pinned
`2026-12-12-37ec9a91d0-image` reference image. The fixed opt-in kernel
entered idle without a current task and completed DOS Delay, Exec
preemption, XMM15 and errno checks. Each successful boot reported one
scheduler-visible CPU.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP | `up.C0jeB0` | Exit 0. Idle was observed with an empty current-task slot. |
| Opt-in SMP with C-Ray | `up.u6ezB7` | Exit 0. One and two workers produced identical decoded 128×128 pixels. |
| Opt-in SMP with reference bootstrap | `up.hTksIE` | Expected exit 1 from the scheduler stack version check. |
| Ordinary with rebuilt bootstrap | `up.tUnSkc` | Exit 0 |
| Ordinary with directed signal IPI | `up.1bKb3x` | Exit 0 |
| Ordinary with pipe IPI | `up.ugTCLV` | Exit 0 |
| Ordinary with reference bootstrap | `up.rgw94g` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `532d10e08fe02037bd66557b674e767a778a99bcc03ddd2d6d8f67f7ff8d88b4`
- Opt-in kernel: `4725773acbd57de0aafc15e1f9a7e3fb3069f5e9ae65a3a40989c2a7a57e2ef5`
