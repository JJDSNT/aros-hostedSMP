# Concurrent hosted bootstrap work on two Linux CPUs

[Patch 0040](../../../patches/aros/0040-verify-hosted-bootstrap-overlap-on-distinct-cpus.patch)
runs a bounded CPU 0 workload while CPU 1 executes the
[timer-driven preemption probe](guest-secondary-preemption.md).
CPU 0 publishes a prepared Exec task under the running-list lock and
verifies that it is running on that task's guest stack outside
supervisor mode. It advances a shared progress counter after CPU 1
reaches the dispatch probe. CPU 1's second task must observe the
counter advance during its own execution window before arming the
timer that resumes the first task. The XMM15 and errno round-trip
checks remain in effect.

The bootstrap temporarily pins the boot thread to the first eligible
Linux CPU. The secondary is already pinned to the second eligible CPU.
The test verifies distinct placement, then restores and checks the
boot thread's original affinity mask. With only one eligible Linux
CPU the preemption probe still runs and the distinct-CPU overlap
marker must be absent.

Both CPU contexts belong to the bounded startup sequence. The guest
desktop still starts with one scheduler-visible CPU. Persistent
admission and overlap of ordinary post-boot tasks remain open.

## Reproduction

Apply patches 0001–0040 from `4bdb4827f9` and rebuild
`kernel-bootstrap-hosted` and `kernel-link-unix` in the ordinary
configuration and `kernel-link-unix` in the opt-in SMP configuration.
Checkpoint `10b2006e213cd49a537a4adbfb6f911fabac637a` is on the local
AROS branch `codex/hosted-exec-smp-overlap`. Strict sequential patch
application reconstructed all 54 changed files byte-for-byte.

Use the rebuilt bootstrap with the opt-in kernel and run
`experiments/run-guest-up.sh --exec-smp-one --h2 signal`. Repeat with
`taskset -c 0,7` and `taskset -c 7` where available. Run the pipe
transport as a control. The [archived logs](logs/README.md) and patches
are versioned independently of the temporary build and run directories.

The first probe assumed CPU 0 already had a current Exec task at that
startup boundary. The diagnostic reported an empty task slot and
zero boot progress. The final probe uses its own prepared CPU 0 task
and removes it before leaving startup. [Initial failure log](logs/bootstrap-overlap-initial-failure.txt)

## Guest results

The reference image was `2026-12-12-37ec9a91d0-image`. The boot mask
was restored after both distinct-CPU tests. Each successful boot
reported one online CPU after the diagnostic and passed ordinary
CPU 0 preemption, XMM15 and errno checks.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, signal IPI, full eligible mask | `up.GGXR4S` | Exit 0. Bootstrap tasks overlapped on Linux CPUs 0 and 1. |
| Opt-in SMP, pipe IPI | `up.z7GLuA` | Exit 0. Bootstrap ownership checks passed. |
| Opt-in SMP, signal IPI, affinity `0,7` | `up.LzcvDw` | Exit 0. Bootstrap tasks overlapped on Linux CPUs 0 and 7. |
| Opt-in SMP, signal IPI, affinity `7` | `up.R83lLO` | Exit 0. CPU 1 preempted its two tasks on the shared Linux CPU and the distinct-CPU marker was absent. |
| Opt-in SMP without H2 | `up.N7RnSz` | Exit 0 |
| Opt-in SMP with C-Ray | `up.Zr6nIH` | Exit 0. One and two workers produced identical decoded pixels. |
| Opt-in SMP, reference bootstrap | `up.BSHZ9I` | Expected exit 1 from the stack version check. |
| Ordinary kernel, rebuilt bootstrap | `up.itXmxE` | Exit 0 |
| Ordinary kernel, signal IPI | `up.xQDx6o` | Exit 0 |
| Ordinary kernel, pipe IPI | `up.enyLoz` | Exit 0 |
| Ordinary kernel, reference bootstrap | `up.KlbLiQ` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `c8e8ed23834b088695142f58a70087787fbeaf30c439726e9948b9ac27c5951f`
- Ordinary kernel: `b428cbc96f2713e2730bd3d83de88f038c8a0d6433ec57667860359e686d0802`
- Opt-in kernel: `469e11ae27f0d66407bd41d998261298aefbd57b7841e16bc6f1ef0e4cec2cc8`
