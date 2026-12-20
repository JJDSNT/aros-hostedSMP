# Hosted secondary thread CPU timer

[Patch 0038](../../../patches/aros/0038-expire-hosted-secondary-quantum-with-thread-timer.patch)
adds a one-shot CPU-time timer for the secondary's Linux thread.
It uses `CLOCK_THREAD_CPUTIME_ID` and `SIGEV_THREAD_ID` so execution time
on that vCPU drives the deadline and delivery targets that thread.
The existing private alternate-stack signal handler distinguishes timer
expiration from directed IPI delivery and accepts only the armed timer's
cookie. Cleanup clears the callback and deletes the timer.
[Linux timer API](https://man7.org/linux/man-pages/man2/timer_create.2.html)

During the opt-in signal H2 diagnostic, CPU 1 arms a 5 ms CPU timer
from its Exec bootstrap stack. The expiration clears the remaining
slice and sets its private quantum and reschedule flags. The diagnostic
verifies both flags and clears them before releasing its task. CPU 0
checks that its original scheduler flags and counters are intact.
Pipe delivery is the negative control for the signal timer.

Startup still excludes the secondary from routine scheduling after
the diagnostic. The timer is armed only during the bounded test.
Automatic arming for each dispatched task and preemption on a
persistent CPU 1 remain open.

## Reproduction

Apply patches 0001–0038 to `4bdb4827f9`. Strict sequential reapplication
reconstructed all 54 modified source files. The local AROS checkpoint
is `9d0247598c748ca7fd8d6c4e790ef49307d56fb3` on
`codex/hosted-exec-smp-quantum`. Build `kernel-bootstrap-hosted` and
`kernel-link-unix` in the ordinary build and `kernel-link-unix` in the
opt-in build. Use the rebuilt bootstrap for
`experiments/run-guest-up.sh --exec-smp-one --h2 signal`, then repeat
with pipe mode and Linux affinity `0,7` where available.

The existing [host timer probe](host-primitives.md) passed ten
thread-clock runs and rejected ten wall-clock controls in
`/tmp/aros-hostedsmp-h0-codex/quantum-host.X4syUu`.

## Guest results

The pinned reference image was `2026-12-12-37ec9a91d0-image`.
Successful boots reported one scheduler-visible CPU after startup and
passed CPU 0 preemption, XMM15 and errno checks.

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in SMP, signal IPI | `up.iPihvH` | Exit 0. The CPU 1 timer expired the private Exec slice. |
| Opt-in SMP, pipe IPI | `up.Ywodoe` | Exit 0. No signal quantum expiration was observed. |
| Opt-in SMP, signal IPI, Linux affinity `0,7` | `up.NtLQeB` | Exit 0. The timer expired on guest CPU 1 pinned to Linux CPU 7. |
| Opt-in SMP without H2 | `up.VHJXsW` | Exit 0 |
| Opt-in SMP with C-Ray | `up.TkZEce` | Exit 0. One and two workers produced identical decoded pixels. |
| Opt-in SMP with reference bootstrap | `up.IM7P2u` | Expected exit 1 from the existing scheduler stack version check. |
| Ordinary with rebuilt bootstrap | `up.omamdw` | Exit 0 |
| Ordinary with directed signal IPI | `up.6gulA4` | Exit 0 |
| Ordinary with pipe IPI | `up.0TRoPw` | Exit 0 |
| Ordinary with reference bootstrap | `up.OdFV7E` | Exit 0 |

Artifact SHA-256 values:

- Bootstrap: `9c0d1d8b9a166e46ab718374668e29f9f5329d7147b213a884d8ffc4b6624211`
- Ordinary kernel: `3f43d53a9c332c2e069f090aae1fe83ace78dd40ce0a5ad7b846dbae5de0ee5b`
- Opt-in kernel: `91f045248b37894d0897061351205383f5ef5c2ba860da5b46d5b6e772d8a1d8`
