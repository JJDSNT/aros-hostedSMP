# Interrupted context at directed IPI return

[Patch 0032](../../../patches/aros/0032-pass-hosted-ipi-signal-return-context.patch)
adds a versioned callback to the private bootstrap interface. The
Linux signal trampoline passes its live signal frame after draining
the IPI queue and restoring the interrupted thread's errno. It calls
the return hook only when supervisor depth has returned to zero.
The pipe and polling drains have no interrupted frame and keep their
original behavior.

During the live bootstrap diagnostic, CPU 1 asks CPU 0 to issue a
remote reschedule. The return hook checks CPU 1's pending switch flag,
current task, interrupted PC and the interrupted stack pointer against
the task's Exec stack bounds, then consumes the diagnostic flag. The
task remains outside the scheduler's lists. The hook leaves the frame
untouched. Actual secondary context switching, IRQ and quantum delivery
remain open.

## Reproduction

Apply patches 0001–0032, rebuild `kernel-bootstrap-hosted` and
`kernel-link-unix` in the ordinary build and `kernel-link-unix` in the
opt-in build. Run `experiments/run-guest-up.sh --h2 signal` with the
rebuilt ordinary kernel and bootstrap. Repeat with `taskset -c 0,7`
and `taskset -c 7` where those host CPUs are available. Run `--h2 queue`
as the negative control. Use `--exec-smp-one` with the opt-in kernel.

Checkpoint `52fd804a7b3388281be0eebdbcacc45adb097601` is on the local
AROS branch `codex/hosted-exec-smp-ipi-return`. Strict sequential
reapplication from `4bdb4827f9` reconstructed the 50 changed files
byte-for-byte. Tests used isolated overlays of the pinned
`2026-12-12-37ec9a91d0-image` reference image.

## Guest results

| Mode | Run | Result |
| --- | --- | --- |
| Ordinary with rebuilt bootstrap | `up.QkvpOU` | Exit 0 |
| Directed signal IPI | `up.uVJzBl` | Exit 0. CPU 1's interrupted SP was on its Exec bootstrap stack. |
| Directed signal IPI, affinity `0,7` | `up.QWQseo` | Exit 0. The frame check passed with CPU 1 placed on Linux CPU 7. |
| Directed signal IPI, affinity `7` | `up.jfZyoF` | Exit 0. The frame check passed when both hosted threads shared Linux CPU 7. |
| Pipe IPI | `up.q59YYc` | Exit 0. The reschedule flag was delivered without a signal return callback. |
| Ordinary with reference bootstrap | `up.sqnI8J` | Exit 0 |
| Opt-in SMP with rebuilt bootstrap | `up.yFqkG5` | Exit 0. CPU 0 used its guarded signal stack. |
| Opt-in SMP with C-Ray | `up.dPxpgl` | Exit 0. One and two workers produced identical decoded 128×128 pixels. |
| Opt-in SMP with reference bootstrap | `up.3EBNmY` | Expected exit 1 from the existing scheduler stack version check. |

All successful boots reported one scheduler-visible CPU and passed
the two-task preemption, XMM15 and errno checks on CPU 0.

Artifact SHA-256 values:

- Bootstrap: `2fcaa2c2d1e39199baec7e4b4f10dd33970abcad9d9939328a4183e8fd759982`
- Ordinary kernel: `d0cc7fcd4d704d66742ccaa81ba6e2aa443645987f1442c8641fc2de7f340bcc`
- Opt-in kernel: `288ddd72f20dcdf113a76fa38bb6d11808c987d51c5417a1f01ca1bc10b53009`
