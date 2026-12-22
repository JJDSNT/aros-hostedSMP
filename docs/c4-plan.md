# C4: final consolidation and upstream strategy

Claude, 2026-12-22. **M4 accepted and C4 approved by the owner on
2026-12-22.** Each contribution is shown to the owner when it is ready and
qualified, and is submitted only with the owner's approval.

**Priority (owner, 2026-12-22).** The critical path to submitting Linux
hosted SMP is the [Roadmap Express](roadmap-express.md), and it governs
C4.
- It consists of the x86_64 stack-call fix (X-1) and the hosted SMP PR
  itself (X-2). The shared affinity fix becomes X-0 only if a check
  shows it is needed.
- Every other contribution below stays planned but does not block or
  delay the delivery. Where this document and the Roadmap Express
  differ, the Roadmap Express wins.

**Owner's adjustments (2026-12-22):**
- The M4 reference is kept before the rebase. Done:
  - AROS tag `hostedsmp-m4` = `0468d43a6d` (local);
  - `artifacts-m4` and layer `smp-m4` are read-only and verified against
    their SHA256SUMS.
- The audit of the 71 patches, the first 45 especially, comes before the
  PR composition is fixed. Done: [AUDIT.md](../patches/aros/AUDIT.md).
- The number of commits is not forced to 10-14 where that hurts
  coherence, traceability or independence.
- The timer.device and other driver fixes are assessed as independent
  PRs (AUDIT §7).
- The maintainer's SMP architecture is kept.
- The keyboard gets a short UP control. Done: the same behaviour on UP,
  so not SMP; see [keyboard](../AI_context/evidence/M4/keyboard/README.md).
- The EMU Guru stays a residual risk. Its investigation resumes if it
  recurs in the final qualification.
- Per-task CPU usage becomes a concrete contribution
  ([plan](task-cpu-usage-plan.md)), independent of the core.
- The C-Ray fix is submitted to Contrib (PR-9 below).
- BUG-0002, event-driven placement and the global timer stay separate
  initiatives.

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

### C4-1 Audit of the series and its dependencies (done, see AUDIT.md)

The audit's main results, which revise the PRs below:
- **Hosted-only `#ifdef AROS_LINUX_HOSTED_IPI` blocks in shared `rom/`
  files.** They are in `signal.c`, `exec_util.*`, `remtask.c`,
  `kernel_scheduler.c`, `kernel_intr.h` and `kernel_cpumask.h`. They move
  to `arch/all-unix` overrides or to named port hooks before any PR,
  checked by rebuilding the same hosted binary and the `pc` build
  (AUDIT §3).
- **Five small upstream fixes inside the code motion.** The most
  important is `core_Dispatch()` testing `task` where it means `newtask`.
  It becomes its own PR (AUDIT §4).
- **Three patches are net zero** (0024, 0030, 0036).
- **The four driver fixes can be independent PRs.** Each is checked by
  building UP with and without it (AUDIT §7).

**Architectural priority (owner, 2026-12-22): compartmentalisation over
deduplication.** The comparison with the other targets is in
[c4-architecture-patterns.md](c4-architecture-patterns.md).
- Every SMP port owns its scheduler, spinlocks and IPI glue in `arch/`;
  `rom/` has no port-name conditionals.
- So C4 undoes the M4 code motion out of `arch/all-pc` and keeps pc
  unchanged.
- Hosted SMP gets port-owned copies in `arch/all-unix` / `arch/all-linux`,
  using the existing port headers.
- PR-7 is dropped: outside the hosted arch directories, only
  `configure.in`/`configure` change.
- Generic fixes stay shared and separate.

The original plan follows; PR-7 below is superseded.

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

- **Prerequisite.** The local AROS clone is shared, and its
  `upstream/master` is `f487f4c934` (2026-12-20). The current master is
  `d02e9b6ff6` (2026-12-22). Updating it needs a `git fetch upstream` in
  the shared repository, which until now was not done without the owner.
- **Bases.** The rebase uses a new branch `claude/hosted-smp-c4` in
  Claude's worktree. Each independent PR gets its own branch from the same
  master.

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

The final series has one commit per reviewable reason. Our own repairs
are folded and the diagnostics are gone. The count is not forced: the
audit suggests about 15-20 commits across the PRs, but coherence,
traceability and independence decide (AUDIT §6). It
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

### PR-1b kernel: `core_Dispatch()` checks the task it is dispatching

- **Scope:** one line in the shared x86 scheduler. It is in
  `arch/all-pc/kernel/kernel_scheduler.c` on master, where the finalising
  check reads `task->tc_State` and should read `newtask->tc_State`.
- **Evidence:** reading only (AUDIT §4).
- **Pending:**
  - a `pc` SMP QEMU smoke;
  - a short rationale.
- **Order:** with PR-1 and PR-2.

### PR-6 hosted drivers: SMP-safe lists in unixio, tap, eth and timer.device

**Revised:** four PRs, PR-6a timer.device, PR-6b unixio, PR-6c tap.device
and PR-6d eth.device, each with a UP build comparison and a UP smoke
(AUDIT §7):
- **6a and 6b:** if UP stays bit-identical, they are submitted as
  "prepares hosted SMP", next to PR-8.
- **6c and 6d:** they change UP and carry their own UP rationale; they can
  go early.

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

### PR-7 shared kernel/exec prerequisites for a hosted SMP port (superseded: dropped, see c4-architecture-patterns.md §5)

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
- **Revised by the audit:** PR-7a IPI generalisation, PR-7b x86 SMP code
  shared between pc and hosted, PR-7c Exec port hooks that replace the
  hosted `#ifdef` blocks in `rom/` (AUDIT §3, §6).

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

### PR-9 Contrib: C-Ray finds the CPU count on AROS

- **Scope:** `gfx/c-ray/src/utils/platform/capabilities.c` in
  [aros-development-team/contrib](https://github.com/aros-development-team/contrib).
  `getSysCores()` uses `sysconf(_SC_NPROCESSORS_ONLN)` on `__AROS__` as on
  Linux ([patch](../experiments/c-ray-aros-cores.patch), two hunks).
- **Justification:** without it C-Ray falls back to 1 core (2 workers) on
  AROS, whatever the CPU count. `sysconf()` answers from
  processor.resource since AROS `39486f585d` (2026-10-09, in the base).
- **Depends on:** nothing in AROS. It helps on native SMP too.
- **Evidence:** hosted SMP, where C-Ray chooses 8 threads by itself; M4-2
  renders.
- **Pending:**
  - refresh against contrib master (local clone at `3ad0e5cb1`; the patch
    was made on `918b13c7`, and `gfx/c-ray` has not changed since);
  - a UP run (C-Ray must choose 1 core and render the same image).
- **Upstream of C-Ray itself** (vkoskiv/c-ray): offer the same hunk after
  the Contrib PR, if the owner wishes.
- **Order:** any time; a good first submission (small, no AROS core
  dependency).

### PR-10 to PR-14 Per-task CPU usage (TCU-1 to TCU-5)

See [task-cpu-usage-plan.md](task-cpu-usage-plan.md):
- the shared cumulative core for arm and aarch64 first;
- then hosted UP;
- then pc and riscv64;
- the hosted SMP part after PR-8.

This stream is independent of the core and does not block it.

### Outside C4 (separate initiatives, by the owner's decision)

| Item | State |
|---|---|
| BUG-0002, emul-handler `O_RDWR` open, overlayfs copy-up, 5 ms timer | candidate `509de0b` unqualified ([analysis](../AI_context/evidence/M4/bug-0002-overlay/README.md)) |
| event-driven offer of ready tasks to idle CPUs | future, needs grounding and the maintainer's view |
| global timer off CPU 0 | future ([research](../AI_context/research/global-timer-cpu0.md)) |
| tests for the upstream SMP suite (`guest-remwait`, `guest-affmove`, `guest-fpmath`, `guest-taskusage`) | offered with the PRs they test, or as one tests PR |
| findings without a patch | issue text: `KrnSpinLock()` priority restore, unbounded `krnIPICallAlloc()`, `SetTaskPri()` unlocked mask, O2 vectors, eth.device `CHECKSUM_PARTIAL` (see [upstream.md](upstream.md)) |

## 4. Recommended order (superseded by the [Roadmap Express](roadmap-express.md))

The independent contributions follow the critical path. The list below
only orders them among themselves.

1. **First wave, small and independent:**
   - PR-9 C-Ray (Contrib);
   - PR-1 stack-call thunk;
   - PR-1b `core_Dispatch()`;
   - PR-2 eviction race.
2. **Second wave:**
   - PR-6c and PR-6d tap and eth (UP rationale);
   - PR-5 affinity contract;
   - PR-10 (TCU-1) shared task-usage core.
3. **Third wave:**
   - PR-3 then PR-4: dos.library `NP_Affinity` ownership, then RunOn;
   - PR-11 (TCU-2) hosted UP task usage;
   - PR-12 (TCU-3) pc task usage.
4. **Core (after the discussion with the maintainer):**
   - PR-7a, then PR-7b, then PR-7c;
   - PR-6a and PR-6b;
   - PR-8 hosted SMP;
   - then PR-14 (TCU-5).

Each PR is shown to the owner when its pending checks have run, and is
submitted only on approval. A PR waits for the ones it depends on to be
merged (no stacked PRs).

## 5. Shared-code patches (classified in AUDIT.md)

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

## 7. Prerequisites that need the owner

- **Fetching upstream.** A `git fetch upstream` in the shared AROS clone
  (`~/AROS`) brings master to `d02e9b6ff6` for the rebase and the PR
  branches. It only updates remote-tracking refs.
- **QEMU for x86_64.** `qemu-system-x86_64` is not installed. The
  `qemu-system-x86` package needs `sudo`; `/dev/kvm` exists.
- **A `pc-x86_64` build.** The aros-sdk has no pc pair. Following
  WORKFLOW ("Quando algo ainda não existe"), Claude creates a registered
  `pc-x86_64` build from the same base with the hosted pair's crosstools,
  UP and SMP variants, for the native checks.
- **Publishing the M4 references.** The project tag `hostedsmp-m4`, and
  the AROS branch `claude/hosted-smp-m4` with its tag on the fork, as was
  done for M3.

## 8. Effort and sequence (estimate)

| Step | Size |
|---|---|
| C4-1 audit and C4-2 rebase | the largest step: 71 patches, conflicts in 3 areas |
| PR-1, PR-2, PR-6 branches with native checks | small each; QEMU set-up once (`pc-x86_64` build, SMP and UP images) |
| PR-5 split and native check | medium |
| PR-3 + PR-4 | medium; new code and tests |
| C4-4, C4-6 folding into the final series | medium |
| final qualification | about 1 hour of runs, in parallel lanes |

The owner approves this plan; then each PR is shown before it is sent.
