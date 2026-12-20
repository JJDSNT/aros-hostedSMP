# Keep process-directed device signals masked on secondary vCPUs

[Patch 0037](../../../patches/aros/0037-keep-host-device-signals-on-boot-cpu.patch)
keeps `SIGALRM`, `SIGVTALRM` and `SIGIO` blocked on an admitted
secondary vCPU. The hosted timer and UnixIO use process-directed
signals. The secondary applies the mask on context restore and idle
wait, and excludes those signals from the set unblocked by
`KrnSti()`. Secondary idle also leaves the global soft-interrupt
queue to CPU 0.

The bounded startup diagnostic calls `KrnSti()` on CPU 1 and reads
back the actual host thread mask. It requires all three device
signals to remain blocked. Existing IPI and bootstrap checks still
run over the same endpoint. The context-restore and idle mask paths
on CPU 1 still need runtime coverage with a persistent scheduler
context.

## Reproduction

Apply patches 0001–0037 and rebuild `kernel-link-unix` in both
configurations. Use the [IPI return bootstrap](guest-ipi-return-context.md).
Run the [TaskRunning diagnostic](guest-secondary-task-running.md#reproduction)
with the opt-in kernel over signal and pipe H2. The runner requires
the device-mask confirmation. The local AROS checkpoint is
`b803a718b03573ad426837885576d8459bc08392` on
`codex/hosted-exec-smp-device-mask`. All 54 changed files were
reconstructed byte-for-byte from `4bdb4827f9` using strict sequential
patch application.

## Guest results

The diagnostic used isolated overlays of
`2026-12-12-37ec9a91d0-image`. CPU 1's live mask kept all three device
signals blocked after `KrnSti()` in each H2 opt-in run. Successful
boots passed CPU 0 preemption, XMM15 and errno and reported one
scheduler-visible CPU after startup.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, signal IPI | `up.b3Wdha` | Exit 0. Device mask verified. |
| Opt-in SMP, pipe IPI | `up.nqU9Jz` | Exit 0. Device mask verified. |
| Opt-in SMP, signal IPI, Linux affinity `0,7` | `up.2xS0xZ` | Exit 0. Device mask verified on the secondary pinned to Linux CPU 7. |
| Opt-in SMP without H2 | `up.kU4L8r` | Exit 0 |
| Opt-in SMP with C-Ray | `up.kuy5sg` | Exit 0. One and two workers produced identical decoded pixels. |
| Opt-in SMP, reference bootstrap | `up.8KsksJ` | Expected exit 1 from the scheduler stack version check. |
| Ordinary kernel, rebuilt bootstrap | `up.Bi6JKM` | Exit 0 |
| Ordinary kernel, signal IPI | `up.c1luCq` | Exit 0 |
| Ordinary kernel, pipe IPI | `up.42vMWY` | Exit 0 |
| Ordinary kernel, reference bootstrap | `up.f6SP59` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `3f43d53a9c332c2e069f090aae1fe83ace78dd40ce0a5ad7b846dbae5de0ee5b`
- Opt-in kernel: `ce471b68a8c84b258ef3ef77d7646ae364084d68ff7170a2b94a7cce0031c15e`
