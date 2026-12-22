# M4: work for any CPU stayed on CPU 0 (task placement)

Found 2026-12-21, during the first C-Ray runs of M4 (P2). With the
`getSysCores()` adaptation, C-Ray started 8 render threads and produced
identical images, but the render times did not change with `-j`.

## Two separate causes

### 1. Placement policy (the maintainer's design; the same on pc)

A new task inherits its parent's affinity mask: `Exec_InitETask()` in
rom/exec/exec_util.c, b46e7c4c9d (2026-09-25). Tasks that predate
affinity are pinned to the boot CPU (`Exec_X86AssignBootMask`). The
Shell, Workbench and every program they start therefore run on CPU 0,
and so do their threads: `pthread_create()` passes a mask only when the
attributes carry one. Other CPUs are used only by work that asks:
- `TASKTAG_AFFINITY` or `NP_Affinity`;
- `pthread_setaffinity_np()`;
- task.resource `SetTaskAffinity()`.

This is not hosted-specific. It is the shared exec design that the
upstream SMP reset (21200a1a87) kept, and upstream has made no later
change to it (read-only check, 2026-12-21). Changing the default is not
a hosted adaptation: it is a decision for the owner and upstream, with
compatibility consequences. Programs that rely on running alone on one
CPU (`Forbid()` between their own tasks) would change behaviour.

**Not changed in M4.** For the measurements, C-Ray asks for any CPU in
`main()`, before its threads exist (`experiments/c-ray-aros-anycpu.patch`,
built with `build-c-ray.sh --any-cpu`). That is an application-side opt-in
through public API, recorded as a Contrib candidate, not submitted. The
plain build (cores patch only) is measured too, as what a user gets today.

### 2. Hosted defect: an idle secondary never took such work (fixed)

Even with the opt-in (`SetTaskAffinity(TASKAFFINITY_ANY)` returned TRUE),
all threads stayed on CPU 0.
- **Cause.** The secondary's slice timer was **one-shot**. Once it ran
  out with nothing ready, the vCPU had no interrupt left and slept in
  the host until an IPI. A task readied on CPU 0 that CPU 0 can also
  run sends no IPI (`Exec_X86RescheduleTask` signals other CPUs only
  when the task cannot run here). The boot CPU's SIGALRM and a native
  local APIC timer are periodic.
- **Fix `b0541e07e9`** (bootstrap `h1_worker.c`): the slice timer
  repeats until disarmed. This is a platform adaptation.
- **Fix `2cee493ad8`** (kernel): the idle task looks at the ready list
  once a tick (1/VBlankFrequency = 20 ms) instead of once a slice
  (80 ms). A woken task is handed to the first CPU of its mask (CPU 0),
  so idle CPUs find work only by looking. This is a platform adaptation.

## Measurements (development runs, 8 vCPUs on a 4-core/8-thread host)

`guest-anyspread`: 8 compute tasks created with `TASKAFFINITY_ANY`,
against one. The criterion is a ratio below 1.5 and at least 7 CPUs used.

| Binaries | One task | 8 tasks | Ratio | CPUs used | Inherited mask (8 tasks) |
|---|---|---|---|---|---|
| M3 bootstrap | 0.735 s | 5.805 s | 7.89 | 1 | 5.84 s, 1 CPU |
| periodic slice | 0.746 s | 1.010 s | 1.35 | 8 | 5.89 s, 1 CPU |
| periodic slice + idle tick (final) | 0.745 s | 1.020 s | 1.37 | 8 | 6.00 s, 1 CPU |

C-Ray 256×256, `-s 128`, with the opt-in; render time in seconds
(`c-ray-times.txt`):

| Binaries | `-j 1` | `-j 2` | `-j 4` | `-j 8` |
|---|---|---|---|---|
| M3 bootstrap | 5.49 | 5.50 | 5.47 | 5.51 |
| periodic slice (idle looks every 80 ms) | 5.6-6.1 | 3.1-3.3 | 2.1-2.3 | 2.9-3.1 |
| idle tick 1 ms (experiment) | 6.9-7.1 | 3.7-4.0 | 2.4-2.5 | 1.8-1.9 |
| idle tick 20 ms (final) | 6.0-6.1 | — | — | 2.3-2.4 |
| Linux host, same source | 4.26 | 2.39 | 1.45 | 1.01 |

Integrity: `-j 8` and `-j 1` give identical decoded pixels, and the
128×128 `-s 16` render reproduces H6's hash `81c4cf87…` (run
`up.sDbNNX`).

## Trade-off and future work

- **The 1 ms tick** (a native heartbeat's rate) is close to the host's
  scaling at `-j 8` (3.9×). But it costs `-j 1` about 20 %: seven idle
  vCPUs scheduling 1000 times a second contend with the busy one.
- **The 20 ms tick** (the boot CPU's) costs nothing measurable at
  `-j 1` and gives 2.6× at `-j 8`.
- **The real limit.** A newly ready task is not offered to an idle CPU;
  it waits until one looks. Offering it is a scheduler decision in shared
  exec (`exec_x86_resched.inc`, `signal.c`'s first-CPU choice). It is
  outside M4's scope, recorded as future work: performance, not
  correctness.

`guest-cpuload` with the final binaries reads 0-2 % on idle CPUs and
100 % under work (`cpuload-idle-tick.txt`).
