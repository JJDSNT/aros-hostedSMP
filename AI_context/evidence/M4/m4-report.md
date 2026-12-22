# Milestone 4: acceptance report

Claude, 2026-12-22. Plan, criteria and the revisions recorded before the
formal run: [m4-plan.md](m4-plan.md).

**Goal (owner).** Show that hosted SMP is usable by the end user:
- the user can work normally;
- the user sees the benefit of parallel processing;
- the user can trust the environment's stability.

Earlier milestones qualified the infrastructure; M4 qualifies practical
use with real applications.

**Accepted by the owner on 2026-12-22**, with the limitations and
residual risks recorded here. Reference: AROS tag `hostedsmp-m4` =
`0468d43a6d`; project commit `85a72a6` (tag `hostedsmp-m4`); frozen
`artifacts-m4`.

**Verdict proposed to the owner.** M4-1 to M4-5 pass on the frozen
binaries `artifacts-m4`. One boot crash under extreme host load remains a
recorded risk (see "Open item"). Synthetic keyboard input did not reach
the Shell in the harness, so keyboard use is not shown. Applications exposed four defects, fixed and approved by
the owner:
- the window crash (stack-call thunk);
- an idle secondary that never took work;
- coarse idle look-ups;
- no per-CPU load figure.

Default placement is the maintainer's design and is kept. `RunOn` lets the
user choose several CPUs. Native SMP is not claimed.

**Residual risk (stability under host load).** One boot crashed under
extreme host load. The cause was not found within the bounded
investigation the owner asked for; see "Open item". Proposed: accept M4
with this risk recorded, and watch for it in the C4 qualification.

## Changes

AROS branch `claude/hosted-smp-m4` (from `hostedsmp-m3`, `c927d5e812`),
at `0468d43a6d`, git tree `22c125d5…`, local. Project patches
`0068`-`0071`. `experiments/verify-aros-series.sh … m4` applies all 71 to
the upstream base and reproduces the tree: digest `57a0d7cf…`, PASS.

| Patch | Change | Kind | Evidence |
|---|---|---|---|
| 0068 `67499b2638` | hosted `KrnGetCPUAttr(KATTR_CPULoad)`. A CPU is idle while it waits in `cpu_Dispatch()` or runs its idle (bootstrap) task. The figure is a share of wall time over windows of at least 1 s, read through a seqlock. Linux SMP port only (mmakefile condition). | platform adaptation | [cpuload](cpuload/) |
| 0069 `8fc7da19bb` | the x86_64 stack-call thunk also keeps `%xmm0-%xmm7` across `__aros_setoffsettable()` | contract (ABI) fix in shared code; upstream latent defect since 2012 | [stackcall-fp](stackcall-fp/README.md) |
| 0070 `52af27ae36` | a secondary's slice timer repeats until disarmed (it was one-shot) | platform adaptation | [placement](placement/README.md) |
| 0071 `0468d43a6d` | an idle secondary looks at the ready list once a tick (20 ms), not once a slice (80 ms) | platform adaptation | [placement](placement/README.md) |

**Outside the AROS tree:**
- **`tools/RunOn.c`.** Starts a command on chosen CPUs, using public
  calls only. Its autodoc is for users; see [runon](runon/README.md).
- **C-Ray core detection** (`experiments/c-ray-aros-cores.patch`): a
  Contrib candidate.
- **Harness: alert check.** It fails any run with an alert or trap the
  test did not ask for. Before M4 nothing looked, which is why 0069's
  crash went unseen since M2.
- **New tests:** `guest-cpuload`, `guest-anyspread`, `guest-fpmath`,
  `guest-resp`.
- **Scripts:** `run-m4-cray.sh`, `run-m4-qualification.sh`.

## Frozen binaries (`artifacts-m4`)

| Artifact | sha256 (prefix) |
|---|---|
| AROSBootstrap | `3a65d01e2770e642` (built in the UP build; 0070 is in it) |
| kernel-smp | `aa75f1a3193d913a` |
| kernel-up | `37a5e11fa67cb97b`: **bit-identical to M3 and C2** (relinked with all M4 commits) |
| guest layer `smp-m4` | manifest `6385a4dcbda9f826`. It holds the SMP build's modules, with the rebuilt stack-call libraries (stdc, stdcio, posixc, z1, png, bz2). |
| guest tools | `cpuload`, `anyspread`, `fpmath`, `RunOn` (`4daeeabc`), `c-ray` (cores patch), `c-ray-anycpu` (development only), `scene.json` |

Full list: [logs/artifacts-SHA256SUMS](logs/artifacts-SHA256SUMS).

## Results

### M4-1 Per-CPU load and spreading (formal: [logs/m4-qualification](logs/m4-qualification))

| Test | full | lane | sparse | pair | smp-one | up |
|---|---|---|---|---|---|---|
| `guest-cpuload` | PASS | PASS | PASS | PASS | PASS | PASS (UP keeps no figure: reported, skipped) |
| `guest-anyspread` | PASS | PASS | PASS | PASS | PASS (1 CPU: skipped) | PASS (skipped) |
| `guest-fpmath` | PASS | — | — | — | PASS | PASS |

On 8 CPUs, `guest-cpuload` reads:
- idle: 0-2 %;
- one task pinned to CPU k: 100 % on k;
- one task per CPU: 100 % on all;
- afterwards: back to 0-2 %.

`guest-anyspread`: 8 tasks created with `TASKAFFINITY_ANY` take 1.3-1.4
times one task's time, on 8 CPUs. Created without a mask, they stay on
CPU 0 (the default placement). SysMon shows the same: [cpuload](cpuload/).

### M4-2 C-Ray (formal: `logs/m4-qualification/M2-cray*`)

The plain build (cores patch only) is started with `RunOn ANY`. Scene
256×256, 128 samples; three renders of each `-j`; median.

| `-j` | AROS hosted SMP (s) | speedup | efficiency | Linux host (s) | speedup | efficiency |
|---|---|---|---|---|---|---|
| 1 | 6.53 / 8.09 / 7.54 | 1.00 | 100 % | 5.64 / 4.12 / 4.33 | 1.00 | 100 % |
| 2 | 4.74 / 4.68 / 4.77 | 1.59 | 80 % | 3.41 / 3.12 / 3.49 | 1.27 | 63 % |
| 4 | 3.10 / 2.76 / 2.06 | 2.73 | 68 % | 1.70 / 1.63 / 1.75 | 2.55 | 64 % |
| 8 | 3.06 / 2.18 / 3.16 | 2.46 | 31 % | 0.95 / 1.01 / 0.97 | 4.46 | 56 % |

- **Speedup.** `-j 8` is 2.46× (revised criterion ≥ 2.0×: PASS). The host
  was noisy during this run (Linux `-j 1` 4.1-5.6 s). The validation
  run just before, on the same binaries, gave 2.52× against Linux's
  4.31× (`-j 1` 5.6-6.0 s; `-j 4` 2.1 s).
- **Integrity:**
  - the 13 renders of the 256×256 scene (all `-j`, plus one without
    RunOn) have identical image data;
  - H6's 128×128 render reproduces `81c4cf87…`;
  - Linux's own image data differ (another libm): reported, not a
    criterion.
- **CPU use** during `-j 8`: all 8 CPUs reached ≥ 50 % in one sample
  (criterion ≥ 6).
- **Default placement.** Without RunOn, `-j 8` took 7.3 s with every
  thread on CPU 0. The program gains nothing unless the user (or the
  program) asks.
- **Not run:**
  - the UP control render and the render under host load named in the
    plan's revision. UP integrity rests on `guest-fpmath` UP and M3's
    H6 control;
  - the 4 demo renders (2048 samples) on SMP, which are identical across
    runs (`c906ae1f…`).

### M4-3 Uniprocessor

- **The UP kernel is bit-identical** (`37a5e11f`), so C2 and M3 UP results
  stand.
- **UP runs in M4:**
  - the smoke on `up` and `fallback`: PASS;
  - `guest-cpuload` on `up`: skipped by design;
  - `guest-fpmath` and `guest-anyspread` on `up`: PASS.
- **Libraries.** 0069 changes the six stack-call libraries in a UP build
  too. UP runs use the pinned pair's modules, so those libraries were
  not run on UP. The change is the same 128-byte save around one call.

### M4-4 No regression

- **Smoke on 7 configurations** (`--m2 --timer normal --program
  guest-unixio`): **7/7 PASS**.
- **Upstream suite:** 22 ok. SMP-MMap fails, as known since M2: a test
  defect, documented. SMP-Crash ok, with only its 6 deliberate victims'
  alerts.
- **`guest-remwait`** 1/1 and **`guest-affmove` (D4)** 1/1: PASS.
- **Alert check.** Across the 48 runs of the qualification and its
  validation, no alert or trap that a test did not ask for.

### M4-5 Applications at the same time ([demo](demo/))

All on full 8, at the same time, with a 30 s probe:
- C-Ray `-j 8` (2048 samples, about 37 s) started by `RunOn ANY`;
- SysMon on the Processors tab;
- Workbench: the System drawer opened by a double click;
- a Shell window, clicked and typed into;
- file work: copy `SYS:C` and `SYS:Locale` (about 2000 files) three times
  under load, plus a `List`, compared on the host (`diff -r`) with a copy
  made before the load;
- `guest-resp`: one probe per CPU waking every 20 ms.

| Run | Alerts | Copies | Render | CPU 1-7 lateness, pri 1 (worst p99 / max) | CPU 0 lateness, pri 1 (p99 / max) |
|---|---|---|---|---|---|
| 1 | 0 | identical | 39.1 s | 5.3 / 20 ms | 15.0 / **115** ms |
| 2 | 0 | identical | 36.8 s | 5.3 / 15 ms | 18.1 / **100** ms |
| 3 (spike times recorded) | 0 | identical | 37.9 s | 5.5 / 25 ms | 15.0 / 75 ms |
| no screen captures | 0 | identical | 35.8 s | 5.9 / 22.5 ms | 15.0 / **35** ms |
| 4 (keyboard focus given) | 0 | identical | 38.1 s | 5 / 10 ms | 20.0 / **105** ms |
| UP control (one CPU) | 0 | not finished in time | not finished | — | 5.0 / 55 ms |

Screen captures of run 3 ([demo-run3.png](demo/demo-run3.png)):
- the System drawer opened during the render;
- SysMon graphs at 60-84 % on every CPU;
- the Shell window open.

**Lateness on CPU 0.**
- **The cause: the harness's own screen captures.** In run 3 every delay
  over 50 ms on CPU 0 coincides, within 0.1 s, with a screen capture
  (`import` of the 1280×1024 root window) or with typed input. The
  hosted X11 display driver runs on CPU 0 and waits for the X server
  meanwhile.
- **Negative control.** The same run without captures: max 35 ms, no
  delay over 50 ms.
- **CPUs 1-7 are unaffected:** p99 about 5 ms, max ≤ 25 ms.
- **At priority 0**, equal to the render's, delays of 60-85 ms occur on
  CPUs 1-7. That is the expected round-robin slice (four ticks, 80 ms),
  not a defect.

- **Render integrity.** All five SMP renders (runs 1-4 and the no-capture
  run) have the same image data (`c906ae1f…`).
- **Exit and alerts.** Every SMP run exits 0, and the harness's alert
  check passes.
- **Typed Shell input: not shown.**
  - Synthetic keys from `xdotool` do not reach the AROS Shell window under
    Xvfb, even after `xdotool windowfocus` (run 4).
  - Clicks and the double click work.
  - Shell use under load is shown instead by the startup's Shell commands
    running during the render: `Copy`, `List`, `resp`, `Date`.
  - Whether the cause is the synthetic input (XTEST under Xvfb without a
    window manager) or the hosted X11 keyboard path was not determined.
    It was not tried on UP. Keyboard input is not qualified by M4.
- **SysMon's Tasks tab** (run 4, [screenshot](demo/run4/shot-shell.png))
  lists the C-Ray threads and probes spread over CPUs 2-7, with the
  per-task CPU % column at 0 (a known gap, below).

## Open item: a crash at boot under host CPU load

**What happened.** In the M4-5 run under host load (8 busy loops pinned
one per Linux CPU), the first boot stopped with a Guru (run
`up.tMG9Fn`, [demo/host-load/serial.log](demo/host-load/serial.log)):
- **Sequence:**
  1. `[Kernel:000] ERROR! Task (EMU) went out of stack limits`, with
     `SP = 0x00007763b14e0990`, outside the task's stack and in the
     range of a host thread or signal stack;
  2. then "ObtainSemaphore/ReleaseSemaphore called in supervisor mode"
     from the Exec Guru Task;
  3. then a bus fault in `Alert_AskSuspend`.
- **When:** right after the X display came up, before the startup
  script.
- **Afterwards:** the guest rebooted, and the second boot ran the demo
  (its copies and render did not finish before the script's end under
  load; 3 delays on CPU 0, max 289 ms).

**History.**
- No other run among 1188 kept on disk ever printed this.
- That includes every M2/M3 run under host load, which however had no
  alert check: a Guru followed by a reboot could have passed unseen
  before M4.

**Reproduction.** 26 short boots of the same binaries under the same host
load (8 busy loops pinned one per Linux CPU): 0 failures, 0 alerts.
Script: `m4-dev/rep-loop.sh`; list: [demo/host-load/repro.txt](demo/host-load/repro.txt).
Not reproduced so far: a rare event (1 in at least 27 boots under load).

**Analysis (bounded, 2026-12-22).**
- **What the check means.** The check fires when CPU 0 switches a task
  out with a saved SP outside the task's stack. CPU 0 saves the SP it
  finds in the interrupted signal context.
- **Where that SP points.**
  - `0x00007763b14e0990` lies in the host's mmap region, where libraries,
    thread stacks and signal stacks are, not in the main host stack
    (`0x7ffc…` in that boot).
  - So the context CPU 0 saved was not a guest task's. It was a host
    thread's stack, or a nested signal frame on a signal stack.
- **Hypotheses and checks:**

| Hypothesis | Check | Result |
|---|---|---|
| A process-directed `SIGALRM` (timer.device's `ITIMER_REAL`) delivered to a thread other than CPU 0. Linux moves it to another thread that does not block it when the main thread already has one pending and is not running, which is likely under host load. Such a thread would take `core_IRQ` as CPU 0 and save its own SP into the EMU task. The darwin port documents this hazard (`kernel.c:132-143`). | In a live SMP guest with X and SysMon, list `/proc/PID/task` and every thread's `SigBlk`. | Only the CPU 0 thread accepts `SIGALRM`; the 7 vCPU threads block it, and no other thread exists in steady state. A short-lived thread from a host library cannot be excluded. |
| A nested signal on CPU 0's alternate stack while the EMU task is still current. | Read the handlers' masks. | Asynchronous signals are blocked inside the handlers. The traps and `SIGUSR1`/`SIGUSR2` are not, but every raise of `SIGUSR1`/`SIGUSR2` is guarded by the supervisor count. No path found. |
| A vCPU thread wrongly taken for CPU 0 (`core_HostedOnlineCPUNumber()` answers 0 for an unknown thread). | Read the code. | Possible only for a thread without a CPU identity, which is the first row again. |
| Specific to M4's changes. | Compare. | Unknown. M2 and M3 runs under host load had no alert check, so a crash followed by a reboot could have gone unseen. |

- **Reproduction:** 26 further boots under the same host load, plus six
  M4-5 runs and 48 qualification runs: none failed.

**Residual risk.**
- **Frequency:** seen once in at least 27 boots with every Linux CPU
  saturated by other processes; never under normal host load.
- **Consequence:** a Guru during boot, and the guest restarts.
- **Data:** no data loss was observed. The second boot of the same run
  worked normally.
- **Most plausible mechanism, not proven:** the first row above. It
  would be fixed by making `core_IRQ` forward a signal received on a
  thread that is not an AROS CPU, as darwin does. That is a platform
  adaptation, to be decided in C4 with evidence. It is not attempted now.
- **Status:** recorded as a known risk. C4's final qualification includes
  boots under host load as a watch. If it recurs, the run's state is
  kept and the investigation resumes.

## Findings that are not defects of this series

- **Reading a 25 MB file hangs the reader: BUG-0002.** `Copy` and
  `Sha256Sum` of `SYS:Libs/mesa3dgl26-3.library` never return, on SMP, our
  UP kernel and the pinned pair's kernel. This is BUG-0002, found on
  2026-12-15 in aros-modelhub/aros-inference work. See
  [bug-0002-overlay](bug-0002-overlay/README.md).
  - **Cause.** The hosted emul-handler opens files with `O_RDWR` even for
    reads. Our harness mounts guests on overlayfs, so that open copies
    the file up, and the 5 ms `SIGALRM` with `SA_RESTART` restarts the
    copy-up indefinitely.
  - **Confirmed here.** The December host reproducer hangs on this very
    file (25 MB) and not on the 12 MB one. In the guest, the same file
    placed in the run's upper layer (no copy-up) copies at once, with
    the right sha256, on SMP and UP.
  - **Status.** Not SMP and not this series. The candidate fix
    (JJDSNT/AROS `509de0b`) is unqualified. Resuming it is the owner's
    decision.
- **SysMon's per-task "CPU %"** reads 0 on hosted, UP and SMP: a gap of
  the hosted port.
  - It does not compromise use: per-CPU graphs and per-task CPU time
    work.
  - A survey for an independent contribution is in
    [task-cpu-usage](task-cpu-usage/README.md).

## Remaining limitations

1. **Default placement.** Programs, and their threads, run on CPU 0
   unless they or the user ask (`RunOn`). This is the maintainer's
   design, kept by decision.
2. **Wake-up placement and idle look-up.**
   - A woken task is handed to the first CPU of its mask.
   - Idle CPUs find work on a 20 ms tick.
   - C-Ray `-j 8` reaches about 2.5× against Linux's 4.3-4.5×.
   - The event-driven offer of ready work to idle CPUs is future work in
     the shared scheduler (owner's decision).
   - 1 ms vs 20 ms vs 80 ms are compared in [placement](placement/README.md).
3. **CPU 0 carries the global timer, host devices, X11 graphics and the
   GUI.**
   - `Disable()` and X waits on CPU 0 delay CPU 0's tasks.
   - Other CPUs are unaffected (see M4-5).
   - This is the M3 limit, documented.
4. **Running a program on several CPUs is a choice.** Programs that keep
   their tasks apart with `Forbid()` can fail (RunOn's autodoc says so).
5. **SMP-MMap** fails (test defect, known since M2).

## Candidate independent contributions (decision after M4; none prepared)

- 0069 x86_64 stack-call thunk (`arch/x86_64-all`): upstream latent ABI
  defect, with a reproducer (`guest-fpmath`).
- `RunOn` (`workbench/c`), consolidated with `NP_Affinity` for ANY and
  `CPUS=`.
- dos.library: ownership of the `NP_Affinity` mask on every failure path
  (prerequisite of the above).
- Per-task CPU usage: a shared cumulative model (arm/aarch64), hosted
  UP/SMP and possibly pc/riscv64.
- C-Ray `getSysCores()` on AROS (Contrib).
- Later, with grounding: offering ready tasks to idle CPUs (scheduler).
- Still pending from M3: 0067 eviction race (`upstream/evict-wait-race/`).
- BUG-0002 (hosted emul-handler `O_RDWR` open, overlayfs copy-up, 5 ms
  `SA_RESTART` timer): candidate `509de0b`, unqualified; tracked in
  aros-modelhub.
