# Roadmap Express: the critical path to submitting Linux hosted SMP

Claude, 2026-12-22. **This is the plan that governs C4.**
- **The owner's priority:** the main goal is SMP support for Linux
  hosted. The critical path to that delivery is the Roadmap Express.
- **The minimum set:** only the contributions without which a complete,
  working, qualified, compartmentalised and low-intrusion hosted SMP
  cannot be submitted.
- **Everything else** stays documented and planned
  ([c4-plan.md](c4-plan.md) §3) but neither conditions nor delays the
  delivery, unless it is an indispensable technical dependency.
- **C4 is not a general modernisation** of AROS SMP. Once the maintainer
  sees the complete hosted SMP, complementary proposals can be weighed in
  that light.

Architectural rule (owner, 2026-12-22):
[c4-architecture-patterns.md](c4-architecture-patterns.md).
- Port-owned copies in `arch/` are preferred to hooks or conditionals in
  `rom/`.
- pc and the other ports stay unchanged.

**Approved by the owner on 2026-12-22, with these rules:**
- **Hosted fixes stay in hosted's copies.** Defects already found and
  reproduced on hosted stay fixed in the hosted port's own copies even
  when the generic contribution is postponed. This covers:
  - the eviction race (0067);
  - `core_Dispatch()` `newtask`;
  - the wake-up comparison and migration notice of the affinity fix;
  - the bootstrap and CPU-mask robustness fixes.
- **E-1 checks correctness as well as latency.** The periodic tick does
  not necessarily close every affinity race.
- **Native validation of X-1 is desirable,** as long as it does not delay
  the Roadmap Express disproportionately.
- **Complementary contributions stay planned** and do not compete with the
  main delivery.

## 1. What hosted SMP needs from outside its own `arch/` directories

**Method.** For every shared change of the M4 series, the question is:
once the hosted port carries its own copies (C4 rule), does hosted SMP
still need it upstream to be complete and qualified?

| Shared change | Needed by hosted SMP upstream? | Why |
|---|---|---|
| **x86_64 stack-call thunk keeps `%xmm0-7` (0069)** | **yes, indispensable** | Without it, on an SMP build, a new task's first floating-point call through a stack-call library gets a wrong argument. In M4, decorator's gradient divided by zero and input.device stopped with SIGFPE whenever a window was drawn: hosted SMP is unusable. The thunk is shared x86_64 code that the hosted port cannot override for one target. It also fixes pc-x86_64 SMP, which the same build path exposes. |
| `configure.in` / `configure`: `smp` variant for linux-x86_64 | **yes**, inside the hosted SMP PR | It is the variant switch, in the same form as pc, riscv and ESP32-P4. |
| eviction race (0067) | **no** | Hosted's own `kernel_intr.c` and scheduler copy carry the corrected logic. The shared fix helps pc and the others: independent. |
| `core_Dispatch()` `task`/`newtask` (pc) | **no** | Hosted's copy is corrected. pc's fix: independent. |
| affinity contract (0047 + 0060, `rom/task/SetTaskAffinity.c`) | **probably not; checked in C4 (E-1 below)** | The hosted parts (the wake-up comparison and the migration notice) live in hosted's own copies. Without the shared part, the M2 measurement had late wake-ups of up to 88-90 ms after an affinity change; hosted's 20 ms idle tick (0071) now bounds such a delay, as pc's heartbeat does. If E-1 shows hosted within its criteria with `rom/task` unchanged, it leaves the critical path. |
| `rom/exec/signal.c`, `remtask.c`, `exec_util.*`, `rom/kernel/*` hosted blocks and hooks | **no** | They become hosted port headers and overrides (patterns §3). |
| spinlock and `kernel_ipicall.c` hooks | **no** | Hosted uses the shared file unchanged, or carries an override (patterns §7). |
| pc small fixes (`1 << 31`, bootstrap name buffer, CPU mask check) | **no** | They are pc's; the hosted copies are written correctly. |

**Inside the hosted SMP PR**, as hosted files of the port itself, without
separate PRs:
- the driver SMP safety of timer.device, unixio, tap.device and
  eth.device. It is hosted code needed for a complete hosted SMP,
  networking included; each is a separate commit so it can be reviewed
  alone;
- per-CPU load (`KATTR_CPULoad`);
- the periodic secondary timer and the idle tick.

## 2. Critical path

### Contributions (two PRs, one conditional)

| # | PR | Scope | Depends on | Evidence in hand | Still to run |
|---|---|---|---|---|---|
| X-1 | x86_64: keep the floating-point argument registers across a stack-call entry | `arch/x86_64-all/include/aros/genmodule.h`, one hunk | nothing | hosted SMP reproducer `guest-fpmath` fails before and passes after; decorator/input.device crash and its fix ([stackcall-fp](../AI_context/evidence/M4/stackcall-fp/README.md)); hosted UP unaffected by construction (shown) | rebased onto `d02e9b6ff6` (branch `claude/x86_64-stackcall-fp`, clean); build and re-run on hosted; PR text. Native pc-x86_64 SMP under QEMU is desirable: attempted alongside the re-organisation, and dropped if setting it up costs more than about a day |
| X-2 | Linux hosted x86_64: SMP | `arch/all-unix`, `arch/all-linux`, `configure.in`/`configure`. Commits by subsystem: hosted driver SMP safety (4 commits); vCPU threads and IPI transport; CPU-local state; Exec integration with the port's own scheduler copy; N-CPU bring-up and fallback; timers, idle tick and per-CPU load; the build variant | X-1 (merged, or the PR states it needs X-1) | M2, C2, M3 and M4 reports; frozen binaries; negative controls | the C4 re-organisation and its qualification (§2 work items) |
| X-0 (conditional) | task.resource: affinity contract | `rom/task/SetTaskAffinity.c` (+ pc's wake-up comparison, kept in pc's layout) | nothing | [d4](../AI_context/research/d4-affinity-mask-paths.md), [m2f](../AI_context/evidence/H3/m2f-migration-races.md) | only if E-1 shows hosted SMP needs it |

**Submission order.**
1. **X-1 as soon as it is rebased.** It is small, independent and a
   precondition.
2. **X-2 when its qualification passes.** If X-1 is still under review, X-2
   states the dependency and does not carry X-1's change (no stacked
   PRs).
3. **X-0** only if needed, before X-2.

### C4 work items on the critical path

1. **Fetch upstream and rebase.** Needs the owner's authorisation for
   `git fetch upstream` in `~/AROS`.
2. **Re-organise the series into `arch/`** (patterns §3):
   - undo the motion out of `arch/all-pc`;
   - hosted carries its own scheduler, spinlock atomics, bootstrap,
     eviction, resched and affinity code;
   - port headers replace the `rom/` blocks;
   - one commit per subsystem; our own repairs folded.
3. **Remove the residue** (AUDIT §5): milestone names, discovery stories,
   `nbug` review; `AROS_HOSTED_SMP=0` kept and documented, or dropped by
   the owner's choice.
4. **Code quality and documentation.**
   - AROS style and headers.
   - The autodocs touched: `KrnGetCPUAttr` on hosted, and
     `KrnGetCPUNumber`/`Count`.
   - A short design note for the PR, covering:
     - the model: one thread per vCPU, directed IPIs;
     - the limits: global time and devices on CPU 0; the CPU set fixed
       at boot;
     - how to build and run.
5. **E-1: is the shared affinity fix needed?** Run on the re-organised
   hosted SMP with `rom/task` at upstream. Both conditions must hold:
   - **correctness:**
     - every affinity change is honoured: a task never runs on a CPU
       outside its new mask once `SetTaskAffinity()` has returned;
     - no task is lost or left unrunnable;
     - the affinity tests of the upstream SMP suite pass;
     - this is checked by reading the M2 race analysis
       ([d4](../AI_context/research/d4-affinity-mask-paths.md)) against
       the code paths that stay in shared code, as well as by test;
   - **latency:** in `guest-affmove`, no moved task waits more than about
     two idle ticks (40 ms).

   If either fails, X-0 joins the critical path.

   **Revised by the owner (2026-12-22).** The upstream contract
   (`SetTaskAffinity()` autodoc) is: *"A task running on an excluded CPU
   moves at that CPU's next scheduling point."* E-1 therefore reports two
   things separately:
   - **contract conformance, which decides X-0:**
     - the move happens at the CPU's next scheduling point, which can be up
       to a quantum later;
     - no race, no abandoned or unrunnable task;
     - no task dispatched outside its mask after the call returns;
   - **latency, which is measured but does not decide X-0:**
     - `guest-affmove` phases A and B;
     - delays up to a quantum are accepted if the contract holds;
     - reducing them is a complementary improvement (the affinity
       contract PR), not a prerequisite.

   The 40 ms bound above no longer decides X-0 on its own.
   - Possible pc defect, recorded off the critical path: a self-removing
     task uses `SC_SWITCH`, which also dispatches another task (arm uses
     `SC_REMSWITCH`). Unverified.
6. **Qualification of the re-organised binary.** Done 2026-12-22
   (`AI_context/evidence/C4/x2-final-qualification.md`); the details follow.
   - **Configurations:**
     - smoke on full, lane, sparse, pair, fallback, smp-one and up;
     - the upstream SMP suite;
     - `guest-cpuload`, `anyspread`, `fpmath`, `remwait`, `affmove`;
     - C-Ray `-j 8` (2.0× or better);
     - the M4-5 simultaneous-use demo, once;
     - 30 boots under host load as the EMU Guru watch.
   - **Bit-identity and intrusion checks:**
     - the UP hosted kernel is bit-identical to upstream at the same base,
       without the series;
     - `git diff --stat` outside `arch/all-unix` and `arch/all-linux`
       shows only `configure.in`/`configure`. The pc build is therefore
       unchanged by construction, and no pc build is needed on the
       critical path.
   - Same-binary reuse where possible.
7. **Owner review, then submission of X-1 and X-2.**
   X-1 is upstream PR #2871, under review. X-2 was opened as #2873 and
   closed the same day under AROS `PULL_REQUESTS.md`, which allows no PR
   that depends on an unmerged one. It will be resubmitted after #2871
   merges. Earlier record: X-2 was upstream PR #2873
   (https://github.com/aros-development-team/AROS/pull/2873), branch
   `linux-hosted-smp`, with X-2 stating that it depends on #2871.

### X-2 series structure: bisectability is a quality criterion (owner, 2026-12-22)

**Rules.**
- The 71 experimental patches are not reproduced. The final series is
  rebuilt as logically self-contained, incremental commits; fixes found
  during development are folded into the commit that introduces the
  feature they fix.
- Order and granularity follow the real code dependencies; there is no
  set number of commits.
- Every commit:
  - builds;
  - keeps everything that worked before working;
  - is one coherent technical change.

**The SMP variant stays unavailable until its minimum infrastructure is
complete.**
- The `configure` hunk that offers `--enable-target-variant=smp` for
  linux-x86_64 is the last commit.
- Before it, the hosted SMP code is present but built by no configuration.
  No intermediate state of the tree can produce a functionally invalid SMP
  kernel.

**Proposed order, by dependency (adjusted as the split is made):**
1. Hosted driver SMP safety: timer.device, unixio, tap.device,
   eth.device. Each is its own commit, behaviour-preserving on UP.
2. UP-visible hosted kernel preparations:
   - errno, the clock read and the `SUPERVISOR_COUNT` / `HOSTED_EXEC_*`
     macros, with upstream's expansion on UP;
   - the bootstrap host interface.
3. Bootstrap vCPU threads, IPI signal and host CPU affinity
   (`AROSBootstrap`, host side).
4. Kernel CPU-local state: GS slots, per-CPU supervisor count, Exec
   slots (`hosted_exec_state.h`).
5. IPI transport and call queues (`kernel_ipiport.h`, `kernel_ipi.h`,
   `kernel_ipicall.c` with target admission), spinlock atomics,
   `KrnIsSuper()` without its base.
6. CPU masks and CPU count, number and attributes
   (`KrnAllocCPUMask()`... `KrnGetCPUAttr()`).
7. Scheduler, run-list moves, eviction and affinity set-up
   (`kernel_scheduler.c`, `exec_smp.c`, `kernel_evict.h`,
   `exec_platform.h`).
8. N-CPU bring-up, fallback and shutdown; idle, slice timer and idle
   tick; per-CPU load.
9. The build variant: `configure.in` and `configure` (and the `make.opts`
   that turns the port on, if it cannot go earlier without effect).

**Verification per commit, in proportion.**
- **Every commit**, automated in one script:
  - the UP build compiles the affected targets;
  - the UP kernel and modules stay bit-identical to upstream at the same
    base wherever the commit claims to preserve UP. Drivers are checked by
    their own UP smoke instead.
- **Commits 3-8:** in addition, an SMP compile-only check of the kernel
  and exec targets. It uses a scratch copy of the final `configure` hunk,
  never committed, so that each step's SMP code is known to build where it
  stands.
- **The last commit:** the full qualification (§2 step 6).
- **The bisect property is shown** by running the script over the whole
  series and recording the result. The M4 qualification is not repeated
  per commit.

### X-2 packaging: the installed SMP tree runs on its own (2026-12-22)

- **The build installs a self-contained tree.** The smp variant installs
  `bin/linux-x86_64-smp/AROS` with `boot/linux-smp/{AROSBootstrap,
  AROSBootstrap.conf, kernel}` and its boot modules. The bootstrap reads
  `boot/linux-smp/AROSBootstrap.conf`, and every path there is relative to
  the tree.
- **Started as a user starts it, it works.** The test copied the installed
  tree unchanged and ran `boot/linux-smp/AROSBootstrap` under `xvfb-run`,
  with no harness, layer or startup change:
  - 8 CPUs online, "Exec scheduler active on 8 online CPUs";
  - the Wanderer desktop after 60 s (screenshot), no Guru in 90 s.
  - Evidence: `~/aros-hostedsmp-runs-claude/pkg-c4a/` (`serial-1.log`,
    `serial-2.log`, `screen.png`).
- **The UP bootstrap is a harness convention, not a platform
  requirement.** The harness (`run-guest-up.sh`) stacks the SMP kernel and
  module layer on the frozen UP reference image, whose layout is
  `boot/linux`, so it takes a bootstrap that reads `boot/linux`.
  - The SMP build's own bootstrap reads `boot/linux-smp` and fails there
    ("Failed to load configuration file"), as expected.
  - The bootstrap source is the same in both builds; only the variant
    suffix in its configuration path differs.

## 3. Not on the critical path (documented, planned, not blocking)

Kept in [c4-plan.md](c4-plan.md) and its linked documents. Submitted when
the owner chooses, preferably after X-2 is submitted, so as not to take
review attention from it:

| Contribution | Note |
|---|---|
| C-Ray core count (Contrib) | ready ([contrib-c-ray-cores](../upstream/contrib-c-ray-cores/README.md)); a different repository, so it can go at any time without competing with X-2 |
| eviction race (pc + `rom/kernel`) | prepared ([evict-wait-race](../upstream/evict-wait-race/README.md)) |
| `core_Dispatch()` `task`/`newtask` (pc) | one line, confirmed by comparison with arm, aarch64 and riscv |
| affinity contract | unless E-1 makes it X-0 |
| pc small fixes | `1 << 31`, bootstrap name buffer, CPU mask allocation |
| dos.library `NP_Affinity` ownership, then RunOn (`workbench/c`) | user opt-in for spreading programs; the native pc SMP has no such command either, so hosted SMP is complete without it |
| per-task CPU usage (TCU-1 to TCU-5) | [plan](task-cpu-usage-plan.md) |
| tests for the upstream SMP suite | `guest-remwait`, `affmove`, `fpmath`, `taskusage` |
| BUG-0002, event-driven placement, global timer off CPU 0 | separate initiatives |
| findings without a patch | issue text |
| EMU Guru | watched in qualification; resumed only if it recurs |

The QEMU pc-x86_64 environment serves the independent contributions and
the optional X-1 check. Setting it up runs in parallel and does not block
X-2.

## 4. Owner decisions on the critical path

- Authorise `git fetch upstream` in `~/AROS` (blocks step 1).
- Approve X-1 and X-2 when they are shown, qualified.
- `AROS_HOSTED_SMP=0`: keep it (documented) or drop it.
