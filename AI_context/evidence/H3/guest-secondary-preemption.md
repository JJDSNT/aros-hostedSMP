# Preemption and context round trip on hosted CPU 1

[Patch 0039](../../../patches/aros/0039-preempt-secondary-bootstrap-tasks-with-hosted-scheduler.patch)
uses two boot-prepared Exec tasks pinned to CPU 1. CPU 0 stays in
its startup IPI poll while the probe runs. The probe requires an empty
ready list before publishing its peer and removes just that peer from
the list before freeing it.

The first thread CPU timer interrupts the primary bootstrap task and
the shared x86 scheduler dispatches the peer. The peer changes XMM15
and the thread-local host errno, then arms a second CPU timer. The timer
preempts the peer. The shared scheduler resumes the first task from
its saved Linux signal context. That task checks that both XMM15 and
errno were restored and that its peer ran. Neither task yields to
produce the switch. CPU 0's own first-switch stack marker is kept
separate from the secondary switch.

The pipe test exercises bootstrap ownership without the signal-driven
switch. After the diagnostic CPU 1 leaves the scheduler and the desktop
boots with one online CPU. The probe exercises real preemption on
CPU 1 and does not cover simultaneous ordinary task execution on two
CPUs or persistent online scheduling.

## Reproduction

Reapply patches 0001–0039 to AROS `4bdb4827f9`. The local AROS checkpoint is
`4c3fe96c337afb0db9510c5a879c74b98b8306a1` on
`codex/hosted-exec-smp-secondary-dispatch`. Strict sequential patch
application reconstructed all 54 modified files byte-for-byte.

Build `kernel-link-unix` in both configurations. Use the
[secondary quantum bootstrap](guest-secondary-quantum.md).
Run the opt-in kernel with
`experiments/run-guest-up.sh --exec-smp-one --h2 signal` and explicit
`--kernel` and `--bootstrap` paths. Repeat with the prefix
`taskset -c 0,7` where available. Run `--h2 queue` as a control.
For the ordinary kernel repeat with both H2 transports and with
H2 disabled. The plain opt-in variant and C-Ray are covered as well.

## Guest results

The archived [diagnostics, serial output and regression logs](logs/README.md)
are retained in git. The first run `up.GAEpOF` successfully round-tripped
the tasks but consumed CPU 0's alternate-stack marker on CPU 1. The
final matrix verifies the corrected marker alongside the register and
errno checks. Tests used the pinned `2026-12-12-37ec9a91d0-image`.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, signal IPI | `up.xi2AxP` | Exit 0. Both CPU 1 tasks preempted, and the first recovered XMM15 and errno. |
| Opt-in SMP, pipe IPI | `up.nfOZLc` | Exit 0. Bootstrap ownership checks passed with no signal-timer dispatch. |
| Opt-in SMP, signal IPI with Linux mask `0,7` | `up.45qKbI` | Exit 0. Context round trip passed with guest CPU 1 on Linux CPU 7. |
| Opt-in SMP without H2 | `up.Q7W0sf` | Exit 0 |
| Opt-in SMP with C-Ray | `up.7tnEb3` | Exit 0. One and two workers produced identical decoded pixels. |
| Opt-in SMP, reference bootstrap | `up.IMqOnm` | Expected exit 1 from the scheduler stack version check. |
| Ordinary kernel, rebuilt bootstrap | `up.bEARiq` | Exit 0 |
| Ordinary kernel, signal IPI | `up.uYLTp2` | Exit 0 |
| Ordinary kernel, pipe IPI | `up.OdMrZm` | Exit 0 |
| Ordinary kernel, reference bootstrap | `up.xzpKRQ` | Exit 0 |

Each successful boot reported one online CPU after startup and passed
the ordinary CPU 0 preemption, XMM15 and errno checks.

Artifact SHA-256 values:

- Bootstrap: `9c0d1d8b9a166e46ab718374668e29f9f5329d7147b213a884d8ffc4b6624211`
- Ordinary kernel: `dc2802816a1fae1f26c488cc5218435dddce6fbffad91af47dd5bbadf943bef6`
- Opt-in kernel: `57bdf1b49c68a15691f409ce9bf38a5f7ff5acac41dd3731790c4406441e0baf`
