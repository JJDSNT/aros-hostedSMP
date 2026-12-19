# Direct secondary Exec bootstrap entry

[Patch 0020](../../../patches/aros/0020-enter-hosted-bootstrap-outside-ipi.patch)
adds one private, versioned bootstrap operation. After the directed or
pipe IPI round trip, the kernel closes target admission and verifies send
rejection. The bootstrap publishes an entry and argument, then closes the
worker's event pipe. The worker consumes EOF, finishes its pending IPI
drain and enters the prepared Exec stack from its regular thread.

The entry verifies supervisor depth zero, CPU 1's private current task
and the live stack pointer. The bounded Exec nesting probe temporarily
enters supervisor mode to keep normal guest IRQs masked on the secondary.
The task returns through the x86 exit stub. The boot CPU joins the worker
before releasing the task and its stack. CPU 0 retains its own GS and IPI
signal state until normal shutdown. Earlier bootstraps use the IPI
callback through the already supported private interface.

EOF is a terminal transition for this transport diagnostic. The dormant
CPU does not become an online scheduler CPU. Full SMP needs to preserve
an IPI endpoint through the handoff, enable affinity and task ownership,
and admit the CPU to the shared scheduler.

## Reproduction

Apply patches 0001–0020 and build `kernel-bootstrap-hosted` and
`kernel-link-unix` in separate invocations as in the
[shared scheduler reproduction](guest-shared-scheduler.md). Run
`experiments/run-guest-up.sh` with the rebuilt artifacts and `--h2 signal`
or `--h2 queue`. The compatibility checks pair one rebuilt artifact with
its partner from the [context-entry checkpoint](guest-bootstrap-context.md)
and use the runner from that checkpoint, which expects stack entry through
the IPI handler.

The AROS source checkpoint is
`04608203bbaad399f8453bddaf25efdfbb55761e` on
`codex/hosted-smp-bootstrap-handoff`. All 20 patches reapplied with
whitespace checking and reconstructed the 27 affected source files
byte-for-byte.

## Results

| Guest mode | Run | Result |
|---|---|---|
| Directed IPI | `up.4xeI5E` | Direct stack entry and worker join passed. Both alternate IPI stacks were observed before handoff. |
| Pipe IPI | `up.pVh5zZ` | Direct stack entry and worker join passed. |
| Directed IPI with one eligible Linux CPU | `up.Sswp9K` | Same handoff checks passed. |
| Ordinary boot | `up.lePpSz` | CPU and context checks passed. |
| H1 park | `up.4YPOhY` | Worker parked and joined normally. |
| H1 injected failure | `up.GDsFfO` | Expected exit 1 after joining without publishing readiness. |
| Ordinary boot with reference bootstrap | `up.DCw2U8` | CPU and context checks passed. |
| New kernel with version 13 bootstrap | `up.ADObnN` | IPI callback path passed. |
| New bootstrap with previous kernel | `up.kTqNEw` | IPI callback path passed. |
| Directed IPI and C-Ray | `up.3peSIa` | One and two workers produced matching 128×128 pixel data. |

Successful boots reported one Exec CPU and passed the Exec preemption,
XMM15 and errno checks. The native PC runtime was outside the matrix.

```text
c3469115974ee772bcf708c1fe42a1a0e79e6dd1843282ebc3512514c2b9ae28  AROSBootstrap
0587612ed0b4db92884167daea69a7426599c891cf94b958f416b2936ca93d4a  kernel
```
