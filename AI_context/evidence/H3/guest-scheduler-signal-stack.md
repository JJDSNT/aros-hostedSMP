# Guarded signal stack for hosted scheduler context switches

[Patch 0031](../../../patches/aros/0031-protect-hosted-smp-task-stacks.patch)
makes the opt-in Linux x86_64 scheduler install the guarded bootstrap
signal stack before registering its signal handlers. The private
bootstrap interface appends an unconditional stack installer and retains
the H2-gated installer for ordinary builds. An opt-in kernel with an
older bootstrap stops before registering the guest handlers.

The hosted scheduler saves the outgoing context before publishing the
task to the ready queue. Once another CPU can dispatch the task, its
stack must be clear of the outgoing CPU's host signal frame. Keeping
that frame on a vCPU-owned stack removes that dependency. The check in
`cpu_Switch()` observes the stack of an actual context switch before
the task context is saved. The existing H2 syscall check remains in the
ordinary build.

The local AROS checkpoint is `5a6cc6171e83f237aa35100ea292b3e01644e0c4`
on `codex/hosted-exec-smp-signal-stack`. Reapplying the full series from
`4bdb4827f9` reconstructed all 50 changed files byte-for-byte with
whitespace checking enabled.

## Reproduction

Apply patches 0001–0031. Rebuild `kernel-bootstrap-hosted` and
`kernel-link-unix` in the ordinary build, then `kernel-link-unix` in
the opt-in SMP build. Run `experiments/run-guest-up.sh --exec-smp-one`
with the rebuilt bootstrap and opt-in kernel. Run the ordinary kernel
with the rebuilt bootstrap in ordinary, H2 signal and H2 pipe modes.
Boot the ordinary kernel with the reference bootstrap as a compatibility
control. Attempt the opt-in boot with the reference bootstrap to check
its early refusal.

The switch check runs with one scheduler-visible CPU. Secondary
scheduler admission, interrupt return on CPU 1 and cross-CPU task
publication remain to be tested.

## Guest results

The reference image was `2026-12-12-37ec9a91d0-image`. Runs used
isolated overlays under `/tmp/aros-hostedsmp-h0-codex`.

| Mode | Run | Result |
| --- | --- | --- |
| Ordinary with rebuilt bootstrap | `up.5ADSfk` | Exit 0 |
| Ordinary with directed signal IPI | `up.a2EyAv` | Exit 0. The H2 syscall stack and remote IPI checks passed. |
| Ordinary with pipe IPI | `up.6GtvlR` | Exit 0. The H2 syscall stack and remote IPI checks passed. |
| Ordinary with reference bootstrap | `up.y0eB5W` | Exit 0 |
| Opt-in SMP with rebuilt bootstrap | `up.F9dQLX` | Exit 0. A context switch used the boot CPU alternate stack, and the shared scheduler reached hosted idle. |
| Opt-in SMP with C-Ray | `up.al76st` | Exit 0. One and two workers produced the same decoded 128×128 pixels. |
| Opt-in SMP with reference bootstrap | `up.JdUxXq` | Expected exit 1. The kernel reported the missing scheduler signal stack before guest startup. |

Each successful boot reported one scheduler-visible CPU and passed the
two-task preemption, XMM15 and errno checks.

Artifact SHA-256 values:

- Rebuilt bootstrap: `97ba015bc35bb965f7a7b0013d7fee10a2d0b3357298a4fcd91cdef19060680e`
- Ordinary kernel: `b6af222e33d676c7452266c044f0b6bbd510ac4f59c7d66bbe55d7fb5c8fc655`
- Opt-in kernel: `9401935783252b73910d6a9ffc053c0280c8e5d83b7bf0f2777387b2206e9210`
