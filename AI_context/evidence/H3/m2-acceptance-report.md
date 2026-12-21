# Milestone 2: formal acceptance report

Claude, 2026-12-21. Plan and its revisions, written before each run:
[m2-acceptance-plan.md](m2-acceptance-plan.md). Logs:
`logs/m2-acceptance-final/` (this run) and `logs/m2-checkpoint-0060b/`,
`logs/m2f-network-0060.txt`, `logs/m2f-arostcp-smoke.txt` (earlier results
on the same binaries, counted by the incremental rule). **Result: every
boot passed; no failure, no timeout.** Acceptance of the milestone is the
owner's decision.

## Qualified artifacts

| Artifact | sha256 (prefix) | Source |
|---|---|---|
| AROSBootstrap | `2f79f206017d5dac` | AROS `claude/hosted-smp-m2` at `f2a63386b7` (bootstrap last changed by 0059) |
| SMP kernel | `93e2828e44e3e260` | same tree, SMP variant, patches up to 0060 |
| UP kernel | `168dfe4b09c7720d` | same tree, ordinary build: bit-identical to the UP kernel before the series' later patches |
| SMP guest layer | MANIFEST `8e34041fcaf86572` | `layers/smp-0060-tcp`: SMP-variant modules with 0050, 0053/0054/0058, 0056, 0057 and AROSTCP |
| Upstream SMP tests, `fault-online.so` | `artifacts-SHA256SUMS` | frozen in `~/aros-hostedsmp-runs-claude/artifacts-m2` |
| Harness | identical to `experiments/` at project `edb854e` | `harness-m2/experiments` |

Pinned pair: `hosted-x86_64/2026-12-12-37ec9a91d0`. Host: Linux 6.18.58
(WSL2), x86_64, 8 CPUs, glibc 2.39. Patches: `patches/aros/0001`-`0060`.

## Results by configuration

Boots in this run, plus earlier ones on the same binaries in brackets.

| Series | Configuration | Without load | Under host CPU load |
|---|---|---|---|
| A. Main (guest-up, context, m2, timer, unixio) | full, 2 vCPUs on 8 Linux CPUs | 10 PASS [+5] | 2 PASS |
| | sparse, Linux CPUs 0 and 7 | 8 PASS | 1 PASS |
| | fallback (SMP kernel, 1 CPU) | 1 PASS [+1] | 1 PASS |
| | smp-one (SMP kernel, H2 off) | 1 PASS [+1] | 1 PASS |
| | up (UP kernel, control) | 1 PASS [+5] | 1 PASS |
| B. H4, host call blocking one CPU | full | 1 PASS | 1 PASS |
| C. Upstream SMP suite, 23 tests | full | [1 pass: 22 ok, SMP-MMap known limit] | - |
| D. Secondary start-up failure | 300 ms: two CPUs | 3 PASS [+1] | - |
| | 2.5 s: withdrawn, thread joined, one CPU | 3 PASS [+1] | 2 PASS |
| | 8 s / never: abandoned, one CPU | 3 + 3 PASS [+1 + 1, 4 s instead of 8 s] | - |
| E. D4 (guest-affmove) | full | 5 PASS [+3] | - |
| E. D11 (guest-thistask) | full | 4 PASS [+3] | - |
| F. D10 (guest-tap) | tap / eth | [3 + 3 PASS] | - |
| G. AROSTCP smoke (guest-tcp) | tap, eth; SMP and UP | [4 PASS] | - |

52 boots in this run (18 + 1 of the stopped runs, 33 of the complement)
and 55 earlier on the same binaries (23 of them the upstream suite).

Figures worth keeping:
- **D4**: no wake-up late beyond 5 ms in 8 boots; worst 1.3 ms with the
  signaller on CPU 0, 0.96 ms on CPU 1 (before 0060: up to 90 ms, a third
  of wake-ups late).
- **D11**: `FindTask(NULL)` wrong 0 times in 7 boots of about 1.2 billion
  calls and 1000 moves each (before 0059: 70-104 per boot).
- **H4**: a plain blocking host call or `HostLib_Lock()` on CPU 0 leaves
  CPU 1 a worst spin gap of 28 ms and `Delay(1)` of 49 ms (bound 100 ms).
  Under `Disable()` on CPU 0, `Delay(1)` on CPU 1 waits about 1 s: the
  known global-timer limit, not a criterion
  ([global-timer-cpu0.md](../../research/global-timer-cpu0.md)).
- **D5**: every injected delay ends as planned: two CPUs, or one CPU with
  the thread joined or abandoned; m2 passes with the CPUs it has.

## What this does not cover

- **Native SMP**: not built or run. The shared changes (0060 among them)
  were checked on pc by syntax only.
- **G1 on arm, aarch64, riscv**: open, as before the series; an upstream
  finding (owner's decision). D4 is closed for hosted x86_64.
- **Two vCPUs only.** Structures fixed at two CPUs are milestone 3 work.
- **One host**: WSL2 kernel 6.18, one machine. Other Linux kernels and
  hosts are not qualified.
- **Rare failures** in configurations run once or twice here rest on the
  earlier checkpoints of nearby artifacts, not on repetition now.
- **Big-endian and other targets**: not qualified; shared code was written
  for endianness independence, not run on BE.

## Known limits and residual risks

| Item | Effect | Status |
|---|---|---|
| Global timer on CPU 0 | `Disable()` on CPU 0 holds every CPU's tick | known design limit, analysed; alternatives deferred |
| `KrnMapGlobal()` stub on hosted | SMP-MMap fails | outside M2; memory management not implemented |
| O2: Open/Close/Expunge under CPU-local `Forbid()` | driver open paths not serialised across CPUs | upstream finding, static; not observed |
| `krnIPICallAlloc()` waits without bound | a lock held across `Signal()` from a handler can deadlock | upstream finding; 0054 avoids it in unixio |
| `SetTaskPri()` reads the mask unlocked | a priority change can act a tick late | finding |
| AROSTCP | works on SMP; its own concurrency safety is not qualified | for M3/M4 |
| eth.device and veth checksums | TCP fails over a local veth unless offload is off (UP too) | upstream finding |
| Diagnostics and `AROS_LINUX_HOSTED_IPI` conditionals in the production path | upstream reviewability | gate C2: done, see `../C2/c2-report.md` |
| AROS commits 0058-0060 and project commits since `93d981f` | not pushed | waiting for the owner |
