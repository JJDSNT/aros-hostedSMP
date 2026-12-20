# Hosted CPU queries follow scheduler admission

[Patch 0036](../../../patches/aros/0036-report-hosted-scheduler-cpu-admission.patch)
uses the existing `KrnGetCPUCount()` and `KrnGetCPUNumber()` entries in
the opt-in Linux x86_64 SMP build. CPU 1 publishes the count with a
release store after placing its bootstrap task under scheduler ownership.
It withdraws the count before releasing the task. Readers use an
acquire load. CPU discovery and IPI capacity stay separate from online
scheduler ownership.

The diagnostic checks the count and the calling CPU number from both
CPUs while the task is on TaskRunning. CPU 0 verifies the count is one
again before disposing of the bootstrap. Ordinary guest commands still
see one CPU after startup. This exercises a bounded admission and
withdrawal. CPU 1 still needs a persistent execution context, safe
interrupt-mask restoration and a scheduling quantum.

## Reproduction

Apply patches 0001–0036 from `4bdb4827f9`. The local AROS checkpoint is
`5a492eb9382b2c15bfdcb4b35bdb47b371ed28b6` on
`codex/hosted-exec-smp-online-count`. Strict sequential patch application
reconstructed all 53 changed files byte-for-byte.

Build `kernel-link-unix` in the ordinary and opt-in SMP configurations.
Use the [IPI return bootstrap](guest-ipi-return-context.md). Follow
the [TaskRunning diagnostic](guest-secondary-task-running.md#reproduction)
with `--exec-smp-one --h2 signal`, repeat with `--h2 queue`, and use the
sparse Linux affinity mask `0,7` where available. The runner requires
the CPU-query confirmation alongside the TaskRunning checks.

## Guest results

All successful boots used isolated overlays of the pinned
`2026-12-12-37ec9a91d0-image` and passed the CPU 0 preemption, XMM15 and
errno checks. The desktop workload does not guarantee that idle will
be reached, so the runner checks the current-task slot whenever the
idle marker is present. The separate
[task-release evidence](guest-scheduler-task-release.md) observed idle.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, signal IPI | `up.9oZOaB` | Exit 0. Both CPUs observed count 2 with the bootstrap running, then CPU 0 observed count 1. |
| Opt-in SMP, pipe IPI | `up.29moQF` | Exit 0. The same CPU API and ownership checks passed. |
| Opt-in SMP, signal IPI, Linux affinity `0,7` | `up.JWbmRP` | Exit 0. Linux CPU 7 reported guest CPU number 1. |
| Opt-in SMP without H2 | `up.5WbZWL` | Exit 0 |
| Opt-in SMP with C-Ray | `up.XcO2xV` | Exit 0. One and two workers produced identical decoded pixels. |
| Opt-in SMP, reference bootstrap | `up.UISweT` | Expected exit 1 from the scheduler stack version check. |
| Ordinary kernel, rebuilt bootstrap | `up.KARMYU` | Exit 0 |
| Ordinary kernel, signal IPI | `up.AyCnUH` | Exit 0 |
| Ordinary kernel, pipe IPI | `up.NjISBS` | Exit 0 |
| Ordinary kernel, reference bootstrap | `up.A05un6` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `3f43d53a9c332c2e069f090aae1fe83ace78dd40ce0a5ad7b846dbae5de0ee5b`
- Opt-in kernel: `399ce43790af8ca3539f1a870c64a2cc217d26d3610789b02495ca77f291582f`
