# Hosted reschedule IPI routing

[Patch 0030](../../../patches/aros/0030-route-hosted-remote-reschedule-ipi.patch)
routes `KrnScheduleCPU()` through the hosted IPI request bits when the
selected CPU is remote. A call selecting the local CPU keeps the usual
hosted scheduler syscall. The mask policy uses the same bounded
membership operation as Exec, with target admission enforced by the
existing endpoint. The local IPI drain records the switch request on
the receiving CPU. The diagnostic keeps CPU 1 out of the scheduler.

The H2 boot control checks three paths. It sends to all other CPUs and
waits for CPU 1's pending flag, checks that an empty mask leaves the
flag clear, and sends twice with a concrete CPU 1 mask. CPU 1 reports
and consumes the flag through a synchronous call. CPU 0 checks that its
own switch flag stayed unchanged. The sender allows the bit to arrive
after an in-progress call drain, as the transports may deliver those
notifications separately.

The opt-in SMP variant continues to boot with one scheduler-owned CPU
and persistent affinity. Turning the CPU 1 request into preemption
still needs a persistent online CPU and entry into the scheduler with
that CPU's interrupted context.

## Reproduction

Apply patches 0001–0030, then rebuild `kernel-link-unix` in both
configurations. Use the [secondary placement bootstrap](guest-secondary-affinity.md).
Run `experiments/run-guest-up.sh` with the ordinary kernel and either H2
transport. Use `--exec-smp-one` with the opt-in kernel.

The local AROS checkpoint is `a35ed1fc315a8d63a64b48ef296606208e3a4b6b`
on `codex/hosted-exec-smp-reschedule`. All 30 patches reapplied with
whitespace checking and reconstructed the 50 changed source files
byte-for-byte. The host IPI harness passed its fixed-capacity controls
and 100 repetitions of each scenario for CPU 32 via a mask and CPU
256 by number (`/tmp/aros-hostedsmp-h2-queue.gZV9Bz`).

## Guest results

All seven runs in `/tmp/aros-hostedsmp-h0-codex/reschedule-matrix.log`
exited successfully. Both builds reported one scheduler-visible CPU and
passed Exec preemption, XMM15 preservation, and errno preservation.

| Configuration | Run directory suffix | Result |
| --- | --- | --- |
| Ordinary kernel, H2 signal | `up.vJSJKG` | Selected CPU 1 switch flag observed |
| Ordinary kernel, H2 pipe | `up.v5dlRc` | Selected CPU 1 switch flag observed |
| Ordinary kernel, H2 signal, Linux affinity `0,7` | `up.LBGv2B` | Sparse placement and selected CPU 1 switch flag observed |
| Ordinary kernel, H2 pipe, Linux affinity `7` | `up.36s6m1` | Single-host-CPU control and selected diagnostic CPU 1 switch flag observed |
| Ordinary kernel, H2 disabled | `up.bXJxVt` | Ordinary UP boot |
| Opt-in SMP kernel | `up.iwozrI` | CPU 0 affinity accepted and offline CPU affinity rejected |
| Opt-in SMP kernel with C-Ray | `up.QshPAA` | One and two workers produced identical decoded 128×128 pixels on the single online guest CPU |

Artifact SHA-256 values:

- Bootstrap: `8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922`
- Ordinary kernel: `19305a2e7cfc7d93603fb72be1d2bc972787dde9c380cbec5632eba435c8c5c8`
- Opt-in SMP kernel: `d7fa9399fbc16c6ea160691d7bb73f9d37bb28a773b734ee7d518bcf5deff043`
