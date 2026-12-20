# Directed IPI transport after hosted bootstrap

[Patch 0042](../../../patches/aros/0042-retain-directed-ipi-endpoint-after-bootstrap.patch)
adds the opt-in `runtime-signal` transport mode. The directed endpoint
and both guarded signal stacks stay alive after the bootstrap tests
finish. The boot CPU can receive directed replies without startup
polling. Shutdown closes admission before joining the secondary and
releasing its alternate stack.

A DOS test command calls `KrnScheduleCPU(TASKAFFINITY_ALL_BUT_SELF)`
after its CPU and affinity checks. In this transport test the parked
secondary consumes that request and sends a queued, asynchronous
acknowledgment back to CPU 0. The harness requires the acknowledgment
and the successful worker join. The ordinary H2 modes still exercise
rejection after closing IPI admission.

CPU 1 is still parked in this mode. The guest reports one online CPU
and rejects user tasks pinned to CPU 1. These results establish the
runtime transport and shutdown path needed for persistent admission.

## Reproduction

Apply patches 0001–0042 to `4bdb4827f9`. Strict sequential application
reconstructed all 54 changed files. The local source checkpoint is
`556c85d226af5b14284ed212c391b9a49ee6a60c` on
`codex/hosted-exec-smp-runtime-ipi`.

Build `kernel-bootstrap-hosted` and `kernel-link-unix` in the ordinary
build and `kernel-link-unix` in the
[durable opt-in build](guest-dispatch-quantum.md#reproduction-after-a-host-restart).
Run `experiments/run-guest-up.sh --exec-smp-one --h2 runtime-signal`
with the rebuilt bootstrap and opt-in kernel. Repeat with
`taskset -c 0,7` where available. Run `--h2 signal`, `--h2 queue` and
plain boots as controls.

## Guest results

The round trip passed under the full eligible mask and with Linux mask
`0,7`. All eight configurations completed with exit 0 and one online
CPU in DOS. The matrix checks the affinity and context-switch tests on
CPU 0, including XMM15 and errno. C-Ray was outside this matrix.
[Opt-in logs](logs/runtime-ipi-smp.txt), [ordinary controls](logs/runtime-ipi-up.txt)

| Configuration | Run |
| --- | --- |
| Opt-in runtime signal | `up.ZNykQ1` |
| Opt-in runtime signal, mask `0,7` | `up.F6SgMt` |
| Opt-in, bounded signal | `up.dzdwLK` |
| Opt-in, bounded pipe | `up.khrYYU` |
| Opt-in without H2 | `up.sOsHml` |
| Ordinary without H2 | `up.M33HdE` |
| Ordinary with signal H2 | `up.gmzDwJ` |
| Ordinary with pipe H2 | `up.XXfgNJ` |

Tested artifact SHA-256 values:

- Bootstrap `b56ef3502098705100f442256e1edaba8bfaff6e2e1e16c527cc75af27329630`
- Opt-in kernel `9b98ba75cd6ee68d285c5652065b6e46778386b68691f9013e51a65b48e74cd6`
- Rebuilt ordinary kernel `d42b8127f66602bc9a44a727b8e0ccc6540320b461f2d9c22f82ad98d2d226f2`
