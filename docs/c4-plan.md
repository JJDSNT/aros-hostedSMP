# C4: final consolidation and upstream strategy

Claude, 2026-12-22. Plan for the owner's evaluation. **No external
submission or contact starts before the owner approves this plan, and then
each PR separately.**

**Owner's direction (2026-12-22):**
- Close the hosted SMP project: conclude, consolidate and deliver.
- Start with the small, independent contributions, then move step by step
  to the core of hosted SMP.
- Completion is not conditioned on complementary improvements that can come
  later.

**Baseline.**
- The M4 series is `0001`-`0071` on upstream `4bdb4827f9`, digest
  `57a0d7cf…`, AROS branch `claude/hosted-smp-m4`.
- Upstream `master` has moved 61 commits since that base (at `d02e9b6ff6`,
  2026-12-22). Some of them touch files this series touches:
  - `configure.in`;
  - `rom/kernel/kernel_spinlock.h`;
  - `rom/task/*` (task list locking).

## 1. Principles carried from M2-M4

- **The maintainer's SMP architecture stays.** Every change to shared code is
  labelled:
  - a **contract fix**, naming the contract and how it was broken;
  - a **platform adaptation**, a hook or override used by the hosted port
    only;
  - an **architectural change**, which needs the owner's sight and
    justification first. None is planned.
- **Our own defects are folded into the patch that introduced them.** They
  are not presented as upstream fixes. Their history stays in this
  repository.
- **The uniprocessor build stays bit-identical** in its kernel, as it is
  today (`37a5e11f`).
- **Endianness and pointer-width independence** in shared code.
  - The 32-bit and BE targets are compile-checked where a toolchain exists.
  - Nothing is claimed beyond what was run.
- **Evidence strength is always named:** run (port, configuration), model,
  compiled, or reading.
- **PRs are not stacked.** A PR that depends on another waits for it
  (upstream `PULL_REQUESTS.md`). The final series is organised so that each
  PR applies on `master` as merged so far.

## 2. Work items

### C4-1 Audit of the series and its dependencies

- **Per patch** `0001`-`0071`, record:
  - files;
  - shared or hosted;
  - kind (contract, platform, architecture);
  - origin (upstream, exposed, ours);
  - which later patch repairs or supersedes it;
  - dependency.
- **Classification.** The 29 patches touching shared code (`rom/*`,
  `arch/all-pc`, `arch/x86_64-all`, `configure`) were listed on 2026-12-22
  (see §5). Those from `0001`-`0045` are not yet classified; that is the
  first task.
- **Output:** a table in `patches/aros/AUDIT.md`. Each row is folded into
  a target commit of the final series (§4).

### C4-2 Rebase onto current upstream

- Rebase the series onto the current `master` before the final build,
  because 61 upstream commits overlap three areas we touch.
- Resolve conflicts against the upstream intent. Re-run the series
  digest check on the new base.

### C4-3 Segregate the generic fixes

Each fix useful without hosted SMP becomes its own branch from `master`,
with its own build and tests (§3, PR-1 to PR-6). The hosted series then
assumes they are merged, or carries them first while they are in review.

### C4-4 Code quality, documentation, autodocs, AROS conventions

- **Style:** AROS layout (4 spaces, braces on their own line), headers
  `Copyright (C) 1995-2026, The AROS Development Team` with no personal
  copyright, no dead code, no `#if 0`.
- **Comments:**
  - comments say why, not the story of how it was found;
  - no milestone names (`M2`, `D4`, `H3`) in code or commit text.
- **Autodocs:**
  - `KrnGetCPUAttr(KATTR_CPULoad)` on hosted;
  - `KrnGetCPUNumber`/`Count` notes (already updated);
  - `RunOn` (done, in `workbench/c` form);
  - `SetTaskAffinity` notes if PR-4 changes ownership.
- **Commit messages:** upstream format (subject `area: summary`, body:
  problem, cause, fix, testing).
- **Build system:**
  - `mmakefile.src` conditions;
  - the `--enable-target-variant=smp` path;
  - `configure.in` together with the regenerated `configure`.

### C4-5 Preserve the maintainer's architecture

The audit marks each shared hunk. Each hook added to the shared scheduler
is shown as unused (or a no-op) on `pc`:
- `KRN_SCHED_LEAVE_EXCLUDED_CPU`;
- `KRN_SCHED_NOTIFY_MIGRATION()`;
- the idle hand-off.

`pc` is built before and after, and the disassembly of the changed
functions is compared where the claim is "no change". The owner sees any
hunk that cannot be shown as contract or platform.

### C4-6 Remove development residue

- **Out of the production tree:**
  - stage diagnostics (`0004`, `0009`, `0040`, H2/H3 probes; partly
    removed by `0062`);
  - environment switches used by the harness only;
  - extra `nbug` output;
  - `coretest` hooks used only by our experiments.
- **Kept in this repository, never upstream:**
  - fault injection (`fault-online.so`) works through bootstrap symbols.
    The audit checks that no hook remains in the bootstrap only for it.
  - Test programs (`experiments/guest-*.c`) stay here. Those useful
    upstream are offered separately as tests (PR-11).

### C4-7 Native validation, QEMU where pertinent

The x86_64 toolchain pair builds `pc-x86_64`. QEMU with KVM, if WSL2
offers nested virtualisation, else TCG.

| Change | Native check | Why |
|---|---|---|
| PR-1 stack-call thunk | `pc-x86_64` UP and SMP: `guest-fpmath` before and after, under QEMU | The defect is in shared x86_64 code; native has the same thunk |
| PR-2 eviction race | `pc-x86_64` SMP `-smp 4`: `guest-remwait` before (expect hang) and after; upstream SMP suite | Shared scheduler; hosted run only so far, native by reading |
| PR-5 affinity contract | `pc-x86_64` SMP `-smp 4`: `guest-affmove` before and after | Shared Exec/task.resource; hosted run only |
| PR-7 shared prerequisites | `pc-x86_64` UP and SMP: boot, upstream SMP suite, kernel disassembly diff of untouched paths | Shows native is unchanged |
| PR-8 hosted SMP | none native (hosted only); `pc` build unchanged | — |

The other ports are compile-only where a pair exists: i386 hosted, darwin
cannot be built here, arm/aarch64 native. A finding about them is reported
as a finding.

### C4-8 Final integration series

The final series is about 10-14 focused commits instead of 71: our own
repairs are folded, the diagnostics are gone, and the order matches §3. It
is rebuilt from scratch on the new base and gets one final compact
qualification on frozen binaries (`artifacts-c4`):
- **SMP:**
  - smoke on the 7 configurations;
  - the upstream suite;
  - `guest-cpuload`, `anyspread`, `fpmath`, `remwait`, `affmove`;
  - C-Ray `-j 8` with RunOn;
  - 30 boots under host load as a watch on the M4 open item.
- **UP:** kernel bit-identity against the same base without the series;
  smoke.
- **Native:** the §C4-7 rows.

Existing results are reused when the binary is the same, as in M2-M4.

**Deliverables:**
- the series in `patches/aros/` with its digest;
- a branch per PR;
- `AUDIT.md`;
- the C4 report.

## 3. Upstream strategy (proposed PRs, smallest and most independent first)

Status of every row: **not submitted**. "Pending" lists what C4 must still
run.

### PR-1 x86_64: keep `%xmm0-7` across a stack-call entry

- **Scope:** `arch/x86_64-all/include/aros/genmodule.h`, one hunk (`0069`).
- **Justification:**
  - A latent ABI defect since 2012. The thunk calls
    `__aros_setoffsettable()` before the real function and loses
    floating-point arguments.
  - Seen as `cos()` returning NaN in a new task, and as decorator
    dividing by zero, which stopped input.device.
  - It affects every x86_64 target.
- **Depends on:** nothing.
- **Evidence:**
  - run on hosted UP and SMP;
  - reproducer `guest-fpmath`, with a negative control (fails before);
  - [stackcall-fp](../AI_context/evidence/M4/stackcall-fp/README.md).
- **Pending:**
  - `pc-x86_64` under QEMU, before and after;
  - check whether i386 and arm thunks have the same gap (finding only).

### PR-2 kernel: complete the eviction of a task marked while it switched away

- **Scope:** `rom/kernel/kernel_evict.*`, `kernel_x86_scheduler.inc`
  (`0067`). Prepared in [upstream/evict-wait-race](../upstream/evict-wait-race/README.md).
- **Justification:** `RemTask()` of a task on another CPU could wait for
  ever: a contract fix to the eviction contract of upstream `f70ea3aa5e`.
- **Depends on:** nothing (shared code only).
- **Evidence:** hosted, 4/4 hangs before and 6/6 passes after (18,000
  removals); native by reading.
- **Pending:**
  - `pc-x86_64` SMP under QEMU with `guest-remwait`;
  - rebase onto current `master`.

### PR-3 dos.library: ownership of the `NP_Affinity` mask on every path

- **Scope:** `CreateNewProc()` and `SystemTagList()` handling of
  `NP_Affinity`:
  - the caller → `SystemTagList` → `CreateNewProc` contract;
  - success and every failure path;
  - no leak, no double free;
  - existing consumers unchanged.
- **Justification:** needed by any launcher that sets a child's CPU set.
  The ownership is unclear today ([runon](../AI_context/evidence/M4/runon/README.md)).
- **Depends on:** nothing.
- **Evidence:** analysis only.
- **Pending:**
  - implementation;
  - a test of every path, on hosted UP/SMP and `pc` SMP.
- **Note:** the first item of C4 that is new work. The owner approved it
  as a separate candidate.

### PR-4 workbench/c: `RunOn` command

- **Scope:**
  - new `workbench/c/RunOn.c` with autodoc;
  - mmakefile entry;
  - consolidated to pass `NP_Affinity` for both `ANY` and `CPUS=`, never
    touching the Shell's own set.
- **Justification:** on SMP, the default placement keeps programs and
  their threads on CPU 0 (the maintainer's design). `RunOn` is the user's
  opt-in, with public calls only.
- **Depends on:** PR-3.
- **Evidence:**
  - the M4 RunOn tests;
  - C-Ray at 2.37 s against 5.75 s;
  - the save/restore design, to be replaced.
- **Pending:**
  - re-implementation over PR-3;
  - tests on UP (the "one CPU only" path) and SMP;
  - a `pc` SMP check.

### PR-5 exec/task: a task woken or started while its affinity changes

- **Scope:** `0060` with `0047` (`rom/exec/exec_x86_resched.inc`,
  `rom/task/SetTaskAffinity.c`), split from the hosted scheduler hooks.
- **Justification:**
  - A contract fix: such a task could be stranded on a CPU no longer in
    its mask.
  - The fullest rationale is in
    [d4-affinity-mask-paths](../AI_context/research/d4-affinity-mask-paths.md)
    (RC11 model, rejected variant, controls).
- **Depends on:** nothing, once split. The hooks go to PR-7.
- **Evidence:** hosted reproduction and fix ([m2f](../AI_context/evidence/H3/m2f-migration-races.md)).
- **Pending:**
  - the split itself;
  - `pc-x86_64` SMP under QEMU with `guest-affmove`;
  - check against `master`'s new task-list locking.

### PR-6 hosted drivers: SMP-safe lists in unixio, tap, eth and timer.device

- **Scope:**
  - `0050` timer.device locks;
  - `0053`+`0054`+`0058` folded into one unixio change;
  - `0056` tap.device;
  - `0057` eth.device.
- **Justification:** they are hosted code that is correct on one CPU and
  wrong as soon as two CPUs run it ("exposed"). On UP they keep their
  current behaviour.
- **Depends on:** nothing. May be split per driver if the maintainer
  prefers.
- **Evidence:** [m2d](../AI_context/evidence/H3/m2d-owner-checks.md),
  [m2e](../AI_context/evidence/H3/m2e-d10-network-drivers.md), AROSTCP
  smoke.
- **Pending:**
  - UP regression on the final binaries;
  - confirm the UP code path is unchanged, or argue that it is harmless.

### PR-7 shared kernel/exec prerequisites for a hosted SMP port

- **Scope:** the shared hunks of `0002`-`0048`, `0061`-`0063`, `0066`,
  after folding:
  - IPI target admission and queue sizing at boot;
  - spinlock and CPU mask operations made common;
  - shared secondary bootstrap task lifetime;
  - scheduler port hooks;
  - ETask ownership of the bootstrap mask;
  - `configure` for `--enable-target-variant=smp` on linux-x86_64.
- **Justification:** hosted reuses the maintainer's x86 scheduler and Exec
  SMP instead of a copy. These are the points it needs.
- **Depends on:** PR-2 and PR-5 accepted, or included in it if they are
  still in review.
- **Evidence:** M2-M4 on hosted; `pc` build only.
- **Pending:**
  - the classification of every hunk (C4-1);
  - `pc-x86_64` UP and SMP boot plus the SMP suite under QEMU;
  - a disassembly comparison where "no change" is claimed;
  - possibly a split into 2-3 PRs by subsystem, following the
    maintainer's preference.
- **Discussion first** (upstream guidance for significant changes): an
  issue or a message to the maintainer, with the owner's approval.

### PR-8 Linux hosted x86_64 SMP

- **Scope:** `arch/all-unix` bootstrap and kernel, `arch/all-linux`:
  - one pthread per vCPU;
  - the directed IPI signal and guarded CPU signal stacks;
  - per-CPU Exec state;
  - the secondary quantum and idle tick;
  - CPU discovery from the Linux affinity;
  - partial-start fallback;
  - per-CPU load.
  - Our own repairs are folded in: `0049`, `0051`, `0052`, `0055`, `0059`,
    `0064`, `0065`, `0068`, `0070`, `0071`.
- **Justification:** M2-M4: ordinary Exec tasks run on every eligible
  Linux CPU, and applications are usable.
- **Depends on:** PR-6 and PR-7.
- **Evidence:** the M2, C2, M3 and M4 reports; frozen binaries; negative
  controls.
- **Pending:**
  - rebase;
  - residue removal (C4-6);
  - the final qualification;
  - a design document for upstream (a short form of
    [hosted-smp-design](hosted-smp-design.md));
  - its build is opt-in (`--enable-target-variant=smp`), so the normal
    build is not affected.

### Outside the core and not conditioning completion

| Item | Where | State |
|---|---|---|
| PR-9 C-Ray `getSysCores()` on AROS | Contrib repository | patch ready (`experiments/c-ray-aros-cores.patch`); C-Ray upstream may be the better target |
| PR-10 BUG-0002 emul-handler `O_RDWR` open, overlayfs copy-up, 5 ms timer | `arch/all-unix/filesys/emul_handler` | candidate `509de0b` unqualified ([analysis](../AI_context/evidence/M4/bug-0002-overlay/README.md)); not SMP; owner to decide |
| PR-11 tests | upstream SMP test suite | `guest-remwait`, `guest-affmove`, `guest-fpmath` as test programs, with the suite's own SMP-MMap/IRQ findings |
| Findings without a patch | issue text | `KrnSpinLock()` priority restore, unbounded `krnIPICallAlloc()`, `SetTaskPri()` unlocked mask, O2 vectors, eth.device `CHECKSUM_PARTIAL` (see [upstream.md](upstream.md)) |
| Later improvements | — | per-task CPU usage for hosted (shared cumulative model); event-driven offer of ready tasks to idle CPUs; global timer off CPU 0 |

## 4. Recommended order

1. **PR-1 stack-call thunk:** small, independent, affects every x86_64
   target.
2. **PR-2 eviction race:** small, independent, already prepared.
3. **PR-6 hosted drivers:** independent and harmless on UP.
4. **PR-5 affinity contract:** independent after the split, with a
   fuller rationale.
5. **PR-3 then PR-4:** dos.library ownership, then RunOn.
6. **PR-7 shared prerequisites:** after the discussion with the
   maintainer.
7. **PR-8 hosted SMP**, after PR-7.

PR-9 to PR-11 at any time, by the owner's choice.

**Batching.** PR-1, PR-2 and PR-6 need no new code beyond their split,
plus their native checks. They can be submitted as soon as C4-7 has run
them. The core (PR-7, PR-8) waits for the audit, the rebase and the
maintainer's view.

## 5. Shared-code patches to classify (C4-1)

Patches of the current series that touch code outside
`arch/all-unix`/`arch/all-linux`:

| Patch | Shared files | Target PR |
|---|---|---|
| 0002, 0016, 0027 | `rom/kernel/kernel_ipicall.*`, `rom/exec/signal.c` | PR-7 |
| 0011, 0026 | `rom/kernel/kernel_x86_spinlock.inc`, `spinlock*.c`, `arch/all-pc/kernel/kernel_spinlock.h` | PR-7 |
| 0014, 0015, 0033, 0034, 0035, 0039, 0048, 0062 | `rom/kernel/kernel_scheduler.c`, `kernel_x86_scheduler.inc`, `kernel_intr.h` | PR-7 |
| 0018 | `rom/kernel/kernel_x86_bootstrap.inc`, `arch/all-pc/kernel/smp_exec.c` | PR-7 |
| 0019 | `arch/x86_64-all/exec/preparecontext.c` | PR-7 |
| 0023, 0024, 0063 | `rom/kernel/kernel_cpumask.h`, CPU mask functions, `arch/all-pc/kernel/apic.c` | PR-7 |
| 0025, 0061, 0066 | `rom/exec/etask.h`, `exec_util.*` | PR-7 |
| 0028, 0029 | `configure(.in)`, `rom/exec/exec_x86_*`, `arch/all-pc/exec/platform_init.c`, `rom/exec/remtask.c` | PR-7 |
| 0030, 0046 | `rom/kernel/schedulecpu.c` | PR-7 (0046 repairs 0030) |
| 0036 | `rom/kernel/getcpucount.c`, `getcpunumber.c` | PR-7 |
| 0044 | `rom/kernel/kernel_evict.inc`, `kernel_intr.c` | PR-7 |
| 0045, 0047, 0060 | `rom/kernel/kernel_x86_scheduler.inc`, `rom/task/SetTaskAffinity.c`, `rom/exec/exec_x86_resched.inc` | PR-5 (contract) / PR-7 (hooks) |
| 0067 | `rom/kernel/kernel_evict.*`, `kernel_x86_scheduler.inc` | PR-2 |
| 0069 | `arch/x86_64-all/include/aros/genmodule.h` | PR-1 |

## 6. M4 open item carried as residual risk

The boot crash under host load (EMU out of stack limits, host SP) is
described in the [M4 report](../AI_context/evidence/M4/m4-report.md):
- once in at least 27 boots under load;
- root cause not found.

C4 keeps it as a **watch**: the final qualification includes boots under
host load. If it recurs, the run's state is kept and the investigation
resumes with its data. It does not block C4 unless it recurs.

## 7. Effort and sequence (estimate)

| Step | Size |
|---|---|
| C4-1 audit and C4-2 rebase | the largest step: 71 patches, conflicts in 3 areas |
| PR-1, PR-2, PR-6 branches with native checks | small each; QEMU set-up once (`pc-x86_64` build, SMP and UP images) |
| PR-5 split and native check | medium |
| PR-3 + PR-4 | medium; new code and tests |
| C4-4, C4-6 folding into the final series | medium |
| final qualification | about 1 hour of runs, in parallel lanes |

The owner approves this plan; then each PR is shown before it is sent.
