# Milestone 4: plan and acceptance criteria

Claude, 2026-12-21. Written before any M4 change or qualification run
(working principle 1). The owner reviews it before work starts. Starting
point: `hostedsmp-m3` (project `0ac48d3`, AROS `c927d5e812`, frozen
binaries `artifacts-m3r`).

**Roadmap item 4.**
- Show per-CPU load in SysMon or an equivalent monitor.
- Run C-Ray with multiple workers, verify the rendered output and
  confirm that work runs across vCPUs.
- Repeat the normal hosted uniprocessor boot and its regression checks.

**Owner, 2026-12-21.**
- Real applications first, especially SysMon and C-Ray.
- Show:
  - effective use of the CPUs;
  - integrity of the results;
  - performance scaling, where it is pertinent.
- Reuse the test infrastructure and the accumulated evidence; repeat no
  earlier qualification without a technical reason.
- Preserve the maintainer's architecture. Consolidation and upstream
  work come after M4.

## Objective (owner, 2026-12-21, on approving this plan)

The earlier milestones qualified the infrastructure. M4 qualifies its
practical use: an end user can use AROS hosted SMP normally, see the
benefit of parallel processing and trust the environment's stability.

- P1 and P2 are approved.
- A simple demonstration of applications used at the same time is added
  (M4-5).
- Scaling: keep the measurements. A limit that compromises practical use
  is investigated to its root cause, not accepted or worked around.
- M4 does not become an SMP optimisation project. Performance work that
  does not compromise use is recorded as future work.

## Findings before any change

1. **Hosted per-CPU load does not exist.**
   - SysMon's processor graphs read `GetCPUInfo(GCIT_ProcessorLoad)`.
     processor.resource answers that with `KrnGetCPUAttr(KATTR_CPULoad, cpu)`.
   - The hosted kernel uses the generic `rom/kernel/getcpuattr.c`, which
     returns -1, so every graph shows 0 %. The H6 baseline (2026-12-19)
     already recorded "the hosted load query returned 0".
   - The CPU count side works: `GCIT_NumberOfProcessors` comes from
     `KrnGetCPUCount()`.
   - What the ports do today:
     - pc: `cpu_Load` per core, closed each second in the APIC
       heartbeat, from time spent halted (`cpu_SleepTime`);
     - aarch64 and arm: the idle task's busy share over a 1 s window,
       per core (22ccef4644, Nick Andrews);
     - hosted: implements neither.
   - Without this, M4's SysMon criterion cannot pass.

2. **C-Ray uses at most two workers on AROS.**
   - The Contrib revision (`918b13c748`, unchanged up to Contrib master
     on 2026-12-20) gets the CPU count from `getSysCores()`. That
     function uses `sysconf(_SC_NPROCESSORS_ONLN)` only under
     `__linux__`, and returns 1 elsewhere.
   - `-j n` is capped at twice that count.
   - AROS posixc has answered `_SC_NPROCESSORS_ONLN` from
     processor.resource since 39486f585d (2026-10-09). The fix is one
     condition (`__linux__ || __AROS__`) in a consumer project.

## Proposed changes

| # | Change | Kind | Where |
|---|---|---|---|
| P1 | Hosted `KATTR_CPULoad`: per-vCPU load over a 1 s window, from the time each vCPU spends idle in `sigsuspend()` (`cpu_Dispatch()`'s idle loop). This is the same semantics as pc's halted time: guest view, wall time not idle. Each CPU writes only its own counters; readers take a consistent sample. SMP build only; the UP kernel stays bit-identical | platform adaptation (hosted), following the pc and aarch64 design. No new lock, scheduler untouched | `arch/all-unix/kernel` (new `getcpuattr.c` override, idle-loop accounting) |
| P2 | C-Ray: `getSysCores()` uses `sysconf` on AROS too | test-side build adaptation in `experiments/build-c-ray.sh`, recorded as a Contrib candidate; **not submitted** | project only |

Alternatives rejected for P1:
- **The vCPU thread's host CPU time (`CLOCK_THREAD_CPUTIME_ID`).** It
  would show host contention, not guest load, so it differs from what
  every other port reports.
- **A per-CPU idle task.** The hosted idle path is the dispatcher's
  `sigsuspend()`, and adding a task would change the scheduler.

## Acceptance criteria

**M4-1. Per-CPU load (processor.resource and SysMon).** A new guest test,
`guest-cpuload`:
- It uses only public APIs: processor.resource, plus kernel.resource for
  the affinity mask.
- It is independent of production code, and it runs on UP, hosted SMP
  and native SMP.
- `GCIT_NumberOfProcessors` equals the online CPU count.
- With every CPU idle, each CPU reads below 20 %.
- A compute task pinned in turn to each CPU k: CPU k reads at least 80 %
  and the other CPUs below 20 % (measured after 2 s, over the 1 s window).
- One compute task per CPU: every CPU reads at least 80 %.
- After the tasks end, every CPU falls back below 20 %.
- Runs on full 8, lane 4, sparse 4, pair, smp-one and up. On UP the
  expected answer is one processor: a load figure, or the UP's current
  -1/0, is recorded as observed.
- SysMon itself: in one run on full 8 under Xvfb, SysMon is opened on
  the per-CPU graph while the one-task-per-CPU phase runs, and a screen
  capture (`import`) records 8 graphs rising and falling. This is visual
  evidence. The numeric pass/fail is the test above, which reads the
  data SysMon reads.

**M4-2. C-Ray: integrity and CPU use.**
- The bundled scene (`simple.json`) is rendered at a size that takes
  several seconds with one worker, with `-j 1`, `2`, `4` and `8` on
  full 8.
- **Integrity:**
  - the decompressed image data (IDAT) of every render is identical;
  - it also matches the same render on the UP kernel (control);
  - it is checked at H6's 128×128 size against the recorded H6 hash
    `81c4cf87…`.
- **CPU use:** during the `-j 8` render, `guest-cpuload`'s sampler, run
  alongside, sees at least 6 CPUs at 50 % or more. The C-Ray worker
  tasks are listed with their CPU numbers.
- **Scaling** (measured; owner to confirm the thresholds):
  - elapsed time with N workers on full 8, without host load,
    3 renders each;
  - proposed pass: the speedup increases from `-j 1` to `-j 2` to
    `-j 4`, and `-j 8` is at least 3× `-j 1`;
  - the global timer on CPU 0 and the shared memory allocator are the
    expected limits, and they are recorded, not fixed.
- Under host CPU load: one `-j 8` render, integrity only.

**M4-3. Uniprocessor regression.**
- If the UP kernel stays bit-identical (`37a5e11f…`), the C2 and M3 UP
  results stand: `check-up-equivalence.sh` proves it.
- The UP-specific runs are only the C-Ray control (M4-2) and
  `guest-cpuload` on `up`.
- If the UP kernel changes, the A series on `up` and `fallback` is run
  again, with and without load.

**M4-4. No regression from P1.**
- P1 adds work on every CPU's idle path (two clock reads around
  `sigsuspend()`). After it:
  - smoke on the 7 configurations;
  - the upstream SMP suite once;
  - `guest-remwait` once;
  - D4 (`guest-affmove`) once.
- Every other M3 result stands: P1 does not touch the scheduler, IPIs,
  bring-up or eviction.

**M4-5. Applications at the same time: stability and responsiveness.**
- On full 8, while C-Ray renders with `-j 8`, the following run at the
  same time:
  - SysMon, open on the per-CPU graph;
  - an interactive-style workload: a task that wakes every 20 ms
    (`Delay(1)` and a timer request) and records its wake-up lateness;
  - a shell that does file work: copy, list and compare a directory
    tree on the hosted filesystem;
  - (if the image has it) a second GUI application opened and closed.
- Pass:
  - everything completes;
  - the render matches the reference;
  - no guest or host error;
  - the file work produces identical copies;
  - the periodic task's wake-up lateness stays within the M3 bounds on
    CPUs other than 0 (at most 25 ms). The same figure is recorded on
    CPU 0 against the known global-timer limit.
- Three runs, plus one under host load.
- Screen captures at the start, middle and end record that the GUI
  stays live.
- A lateness that would be noticeable to a user (over about 100 ms
  outside the documented `Disable()` case) is investigated to its cause.

## Revisions during M4 (recorded before the formal run, 2026-12-21)

- **Findings and fixes, all approved by the owner (2026-12-21):**
  - stack-call thunk (`evidence/M4/stackcall-fp`);
  - one-shot secondary timer and the 20 ms idle tick
    (`evidence/M4/placement`);
  - C-Ray core detection.
- **Placement.** The maintainer's placement policy is kept. Programs use
  several CPUs only when they ask, or when the user starts them with
  `RunOn` (`evidence/M4/runon`, public calls only). C-Ray is measured
  with the plain build (cores patch only) started by `RunOn ANY`, and
  once without it (default placement).
- **M4-2 scaling threshold: 3× becomes 2.0×** at `-j 8` (median of
  three).
  - Why: the host has 4 cores and 8 threads, and Linux itself reaches
    4.2×.
  - The guest's remaining gap is known: a woken task goes to the first
    CPU of its mask, and idle CPUs find work on a 20 ms tick. Offering
    ready work to idle CPUs directly is future work by the owner's
    decision.
  - The figures, efficiency and the Linux baseline are reported whatever
    the threshold.
- **M4-2 UP control.** Running C-Ray on the UP kernel with the pair's
  modules shows integrity against UP. It is run once, as is one `-j 8`
  render under host load (integrity only).
- **M4-4.** The changes are now P1, the periodic slice timer, the idle
  tick and the libraries. The smoke on 7 configurations, the suite,
  `guest-remwait` and `guest-affmove` cover them, together with the new
  `guest-anyspread` and `guest-fpmath`.
- **M4-5 probe: `guest-resp`.**
  - One probe per CPU, pinned, wakes every 20 ms on timer.device.
  - At priority 1, above the render's 0, which is where interactive
    tasks sit: pass is p99 ≤ 25 ms and max ≤ 100 ms on every CPU.
  - At priority 0 it is recorded only: equal priority waits for the
    80 ms round-robin slice by design.
- **M4-5 file work.** A reference copy of `SYS:Libs` is made before the
  load, then three copies under load. The host compares them (`diff -r`).
- **M4-5 GUI.** Workbench's System drawer is opened, and a Shell types
  commands, while C-Ray, SysMon and the probes run.
- **The harness** fails any run with an alert or trap the test did not
  ask for (SMP-Crash: only its own victims).

## Cost

- Development smoke runs as usual.
- Formal qualification is about 30-40 min (M4-5 added), on frozen `artifacts-m4`:
  - M4-1: 6 boots;
  - M4-2: about 14 renders;
  - M4-4: about 10 boots.
- Runs over about 10 min are announced first.

## Out of scope

- Any change to the global timer or to the allocator found to limit
  scaling (recorded only).
- Contrib submission of P2.
- Consolidation and upstream work, which come after M4 (owner).
