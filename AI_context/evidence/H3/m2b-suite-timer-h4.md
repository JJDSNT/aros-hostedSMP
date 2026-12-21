# M2 qualification, part B: upstream suite, timer, H4, D5 injection

Claude, 2026-12-20. AROS branch `claude/hosted-smp-m2` (patches 0046–0051).
Host: 8 CPUs, WSL2 Linux 6.18.58.1. Pair `2026-12-12-37ec9a91d0-image`.
These are development checkpoints (smoke and 5-boot checkpoints), not the
formal acceptance matrix.

## Harness additions

- `run-guest-up.sh --smp-test "PATH [ARGS]"`: one upstream test per boot.
- `run-smp-suite.sh`: runs a list of upstream tests, one boot each, and
  logs the guest return class, boot exit status, duration and run dir.
- `make-smp-layer.sh` and `run-guest-up.sh --guest-layer DIR`: an
  immutable layer from the full SMP-variant build (`kernel` and
  `workbench` metatargets) stacked over the pair's guest, so libraries,
  devices and handlers run as SMP builds (D7). Layers have a MANIFEST of
  SHA-256 sums: `smp-f3d4d75fe5` (0049), `smp-d6-timer` (0049 + 0050
  timer.device), `smp-0051`.
- `run-guest-up.sh --timer normal|strict`, `--program "NAME [ARGS]"`.
- `AROS_HOSTEDSMP_PRELOAD`: preloads a host-side fault injector into
  AROSBootstrap only (`experiments/fault-online.c`).

## Upstream suite (developer/debug/test/smp)

| Image | Result | Notes |
|---|---|---|
| Hybrid (SMP kernel, UP modules), 0049 | 19/24 | Proc and PThreads fail: UP `dos.library` and libraries ignore SMP features (D7). Timer hangs. MMap fails. SMP-Test times out. |
| SMP layer, 0049 | 21/23 | Proc and PThreads pass. Timer hangs (D6). MMap fails. |
| SMP layer, 0049 + 0050 | SMP-Timer 5/5 (60 s) | 0/2 before |
| SMP layer, 0051 smoke | 8/8 | Preempt, Sched, SigRace, MultiWake, Timer 30 s, Stress, SoftInt, Affinity |

- SMP-MMap: hosted `KrnMapGlobal()` is the generic stub returning
  failure: a platform limitation, not an SMP defect. The test should
  report INVALID there (upstream test applicability).
- SMP-Test: graphical demo waiting for its window to close
  (`SMPTEST_DIEWHENFINISHED` undefined); not a pass/fail test.
- SMP-SmallPT does not build: `-latomic` is missing in the SMP sysroot.
- `developer/debug/test/exec/tasktest2` does not build for SMP
  (`SysBase->ThisTask`): it stops the full `make` of the SMP variant.
- Observation O1 (open): SMP-Timer's workers on CPU 1 complete about 3.4x
  fewer iterations than those on CPU 0 (no stuck worker, no error).
  guest-timer's per-request lateness is the same on both CPUs, so the
  cause is likely scheduling against the test's busy wakers; to be
  investigated.

## Timer (guest-timer.c)

Same program on UP and SMP; host CLOCK_MONOTONIC via hostlib as the
reference. Results, UP control and SMP layer (0050 and 0049 timer):

- 200 sequential 10 ms requests per CPU, and six tasks with 1, 3 and
  20 ms requests on both CPUs: none lost, duplicated or early; average
  lateness 2–4 ms, maximum about 6 ms on CPU 0, CPU 1 and UP alike (one
  200 Hz tick).
- AbortIO() from CPU 0 against requests in flight on CPU 1: 2000 requests,
  each returned exactly once.
- GetUpTime() read in turn from both CPUs, 80000 reads: never backwards.
- Clock rate over 5 s: within 200 µs of the host clock; VBlank
  49.95–49.99 Hz for 50 nominal.
- guest-timer does not reproduce D6 (the SMP layer without 0050 passed);
  SMP-Timer is the D6 regression test.
- Two test bugs were found and fixed on the UP control before any SMP
  claim: busy workers starving the main task, and a spinlock (no-op on
  one CPU) used to serialize a read-and-store.

## H4: blocking host calls (guest-hostblock.c)

A blocker sleeps 1 s in host nanosleep() on CPU B; probes on the other
CPU and, at the same priority, on B. Criteria were written before the
run (see the program header).

| Case | Other CPU spin gap / Delay(1) | Same CPU, 0050 | Same CPU, 0051 |
|---|---|---|---|
| plain, CPU 0 | 0 ms / 25 ms (PASS) | 20 ms | 20 ms |
| Disable(), CPU 0 | 0 ms / **1000 ms** | 1000 ms | 1000 ms |
| HostLib_Lock(), CPU 0 | 0 ms / 25 ms | 20 ms | 20 ms |
| plain, CPU 1 | 1 ms / 25 ms (PASS) | **1000 ms** (D8) | 80 ms |
| Disable(), CPU 1 | 2 ms / 25 ms | 1000 ms | 1000 ms |
| HostLib_Lock(), CPU 1 | 1 ms / 25 ms | 1000 ms | 80 ms |

- A blocking host call never stops the other CPU.
- Limitation: inside Disable() on CPU 0, the whole guest loses time
  services (the global tick lives on CPU 0). Blocking inside Disable() is
  a driver contract violation.
- D8 fixed by 0051.

## D5 fault injection (fault-online.c)

The 3rd numbered worker read is the online start request.

| Delay | Result |
|---|---|
| 300 ms | joins; two CPUs (exit 0) |
| 2500 ms | primary times out, withdraws the secondary, continues on one CPU (exit 0) |
| never | detected ("secondary CPU kept its bootstrap task; cannot continue"), but the process hangs until the harness timeout (124) |

Open: exit cleanly in the last case, and add an atomic claim of the start
request so an unclaimed request is withdrawn and the boot continues on
one CPU.

## Logs

`logs/m2b-*`: suite logs, H4 outputs for 0050 and 0051, D5 serial
extracts with manifests.
