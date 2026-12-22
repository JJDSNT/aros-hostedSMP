# C4-1: audit of the AROS patch series 0001-0071

Claude, 2026-12-22.
- **Base:** upstream `4bdb4827f9`.
- **End state:** tag `hostedsmp-m4` = `0468d43a6d`, series digest `57a0d7cf…`.
- **Method:**
  1. the per-patch file lists;
  2. the cumulative diff from the base to `hostedsmp-m4`, outside
     `arch/all-unix` and `arch/all-linux`, which is what reaches shared
     code once the series is folded;
  3. the moved blocks diffed against their origin, to separate code
     motion from behaviour changes.
- **Evidence strength:** reading, unless a row cites a run.

## 1. What the series changes, in its end state

| Area | Size (end state) | Nature |
|---|---|---|
| `arch/all-unix`, `arch/all-linux` | 41 files, +3225 −136 | the hosted SMP port proper |
| shared x86 code moved from `arch/all-pc` to `rom/kernel`, `rom/exec` | `kernel_scheduler.c` → `kernel_x86_scheduler.inc`, `platform_init.c` → `exec_x86_resched.inc` + `exec_x86_affinity.inc`, `smp_exec.c` → `kernel_x86_bootstrap.inc`, `kernel_spinlock.h` → `kernel_x86_spinlock.inc`, eviction → `kernel_evict.inc`/`.h` | **code motion** so that pc and hosted include one copy, plus the changes below |
| other shared code | `rom/kernel/kernel_ipicall.*`, `spin*.c`, `kernel_cpumask.h`, `kernel_scheduler.c`, `kernel_intr.*`, `rom/exec/signal.c`, `remtask.c`, `exec_util.*`, `rom/task/SetTaskAffinity.c`, `arch/x86_64-all/exec/preparecontext.c`, `genmodule.h`, `configure(.in)` | contract fixes, port hooks, and hosted-only blocks (see §3) |

**Net-zero patches.** These changed shared files that a later patch put
back, so nothing of them reaches the final series:
- `0024` (CPU mask functions in `rom/kernel`), undone by `0063`, which
  moves the hosted bodies to `arch/all-unix` overrides;
- `0030` (`rom/kernel/schedulecpu.c`), undone by `0046`, which keeps the
  hosted call in `arch/all-unix/kernel/schedulecpu.c`;
- `0036` (`getcpucount.c`, `getcpunumber.c`), undone by `0063`.

## 2. Per patch

**Kind:**
- **C**, contract fix;
- **P**, platform adaptation or port hook;
- **M**, code motion without behaviour change;
- **H**, hosted port;
- **R**, repair of an earlier patch of ours (folded, not presented
  upstream);
- **T**, test or diagnostic (removed or kept out of production);
- **0**, net zero.

**Target:** the C4 contribution it is folded into (see
[docs/c4-plan.md](../../docs/c4-plan.md)).

| Patch | Subject (short) | Area | Kind | Target |
|---|---|---|---|---|
| 0001 | parked secondary worker | unix bootstrap | H | hosted SMP |
| 0002 | IPI target admission (`KRN_IPICALL_ADMISSION`) | rom/kernel ipicall | P | shared prerequisites: IPI |
| 0003 | secondary IPI transport | unix, linux | H | hosted SMP |
| 0004 | reciprocal IPI test | unix | T, then H (the transport stays) | hosted SMP |
| 0005, 0006 | CPU-local `%gs`, CPU-local supervisor count | unix | H | hosted SMP |
| 0007 | guarded boot signal stack | unix | H | hosted SMP |
| 0008, 0009 | directed IPI signal, round trip | unix | H (0009 partly T) | hosted SMP |
| 0010 | context clock and errno | unix | H | hosted SMP |
| 0011 | x86 spinlock atomics shared | `arch/all-pc` → `rom/kernel/kernel_x86_spinlock.inc` | M | shared prerequisites: x86 sharing |
| 0012 | host CPU count at boot | unix | H | hosted SMP |
| 0013 | secondary Exec state | unix, linux | H | hosted SMP |
| 0014 | shared x86 scheduler | `arch/all-pc/kernel/kernel_scheduler.c` → `rom/kernel/kernel_x86_scheduler.inc` | M + P (hooks) | shared prerequisites: x86 sharing |
| 0015 | idle hand-off in the shared scheduler | rom/kernel | P | x86 sharing |
| 0016 | IPI queues sized at boot (`KRN_IPICALL_DYNAMIC`) | rom/kernel ipicall | P | IPI |
| 0017 | IPI from the Linux affinity | unix | H | hosted SMP |
| 0018 | shared bootstrap task lifetime | `smp_exec.c` → `kernel_x86_bootstrap.inc` | M + C (see §4) | x86 sharing |
| 0019 | `PrepareContext()` reuses a CPU bootstrap's context | `arch/x86_64-all/exec` | P | x86 sharing |
| 0020-0022 | bootstrap entry outside the IPI, IPI retained, pinning | unix | H | hosted SMP |
| 0023 | shared CPU mask bit helpers (`kernel_cpumask.h`), pc `apic.c` | rom/kernel, all-pc | M + C (§4) | x86 sharing |
| 0024 | kernel affinity API in the hosted bootstrap | rom/kernel | 0 (undone by 0063) | — |
| 0025 | ETask owns the bootstrap mask | `rom/exec/exec_util.*` | P, hosted `#ifdef` in rom (§3) | hosted Exec hooks |
| 0026 | spinlock hooks (`krnSpinEnabled`, `krnSpinIsSuper`) | `rom/kernel/spin*.c` | P | IPI / spinlock hooks |
| 0027 | Exec IPIs by CPU number (`krnIPICallCPU`) | rom/kernel ipicall, `rom/exec/signal.c` | P (ipicall), hosted `#ifdef` in signal.c (§3) | IPI + hosted Exec hooks |
| 0028 | build hosted with shared Exec SMP | `configure`, `platform_init.c` → `exec_x86_resched.inc`, `remtask.c`, `exec_util.c` | M + P + hosted `#ifdef` | x86 sharing + hosted Exec hooks + hosted SMP (configure) |
| 0029 | Exec affinity on the boot CPU | `platform_init.c` → `exec_x86_affinity.inc` | M + C (§4) | x86 sharing |
| 0030 | remote reschedule IPI | rom/kernel | 0 (undone by 0046) | — |
| 0031, 0032 | context switches off guest stacks; IPI return context | unix | H | hosted SMP |
| 0033 | release the outgoing task before publishing it (`KRN_SCHED_RELEASE_OUTGOING`) | scheduler `.inc`, `signal.c` | P + C (`thisTask` NULL check, §4) | x86 sharing |
| 0034 | IPI return through the reschedule decision | `kernel_intr.h` | P, hosted `#ifdef` (§3) | hosted Exec hooks |
| 0035, 0039 | bootstrap on TaskRunning; preemption of bootstrap tasks | `rom/kernel/kernel_scheduler.c` | H inside rom (§3) | hosted SMP (moved to an override) |
| 0036 | CPU identity from admission | rom/kernel | 0 (undone by 0063) | — |
| 0037, 0038 | device signals on CPU 0; secondary quantum timer | unix | H | hosted SMP |
| 0040 | overlap verification on distinct CPUs | unix | T (check it is gone; §5) | — |
| 0041-0043 | quantum on dispatch, directed IPI kept, Exec idle task | unix | H | hosted SMP |
| 0044 | eviction shared with hosted | `kernel_intr.c` → `kernel_evict.inc` | M | x86 sharing |
| 0045 | migration of running tasks | scheduler `.inc`, `SetTaskAffinity.c` | P (hooks) + C | affinity contract + x86 sharing |
| 0046 | Exec contract in hosted `KrnScheduleCPU()` | unix | R (of 0030) | hosted SMP |
| 0047 | `SetTaskAffinity()` asks only the CPUs concerned | rom/task | C | affinity contract |
| 0048 | scheduler port hooks for migration | scheduler `.inc` | P | x86 sharing |
| 0049 | fall back to one CPU | unix | H | hosted SMP |
| 0050 | hosted timer.device SMP locks | `arch/all-unix/timer` | H (exposed) | driver PR: timer.device |
| 0051 | secondary wall-clock slices | unix | H | hosted SMP |
| 0052 | withdraw an untaken start | unix | H | hosted SMP |
| 0053, 0054, 0058 | unixio interrupt list | `arch/all-unix/hidd/unixio` | H (exposed); 0054 and 0058 are R of 0053 | driver PR: unixio |
| 0055 | released secondary kept out of the kernel | unix | H | hosted SMP |
| 0056 | tap.device unit state | `arch/all-unix/devs/networks/tap` | H (exposed) | driver PR: tap |
| 0057 | eth.device unit state | `arch/all-unix/devs/networks/eth` | H (exposed) | driver PR: eth |
| 0059 | another CPU's Exec state in one instruction | unix | H (R of the CPU-state patches) | hosted SMP |
| 0060 | a task woken or started while its affinity changes | `exec_x86_resched.inc`, scheduler `.inc`, `SetTaskAffinity.c` | C | affinity contract |
| 0061 | hosted SMP only in the SMP variant | `rom/exec`, linux | P | hosted SMP |
| 0062 | staged diagnostics out of production | unix, rom/kernel | R/T | folded |
| 0063 | CPU mask bodies to unix overrides | unix, rom/kernel | R | folded (hosted SMP) |
| 0064 | every eligible Linux CPU online | unix | H | hosted SMP |
| 0065 | queued IPI calls of a CPU that cannot take its IPI | unix | C (hosted IPI port contract) | hosted SMP |
| 0066 | task states in supervisor mode | unix, `rom/exec/exec_util.c` | P, hosted `#ifdef` in rom (§3) | hosted Exec hooks |
| 0067 | complete the eviction of a task marked while switching away | `kernel_evict.*`, scheduler `.inc` | C (upstream) | PR: eviction race |
| 0068 | hosted `KATTR_CPULoad` | unix | H | hosted SMP |
| 0069 | x86_64 stack-call thunk keeps `%xmm0-7` | `arch/x86_64-all` | C (upstream ABI) | PR: stack-call thunk |
| 0070, 0071 | periodic secondary slice timer; idle tick | unix | H | hosted SMP |

> **Superseded in part (owner, 2026-12-22).** Compartmentalisation comes
> before removing duplication. §3's "or replace it by a named port hook",
> and §6's shared prerequisites, are replaced by
> [c4-architecture-patterns.md](../../docs/c4-architecture-patterns.md):
> - the code motion from `arch/all-pc` is undone;
> - hosted SMP carries port-owned copies in `arch/`;
> - no new hooks are added to shared code.

## 3. Main finding: hosted-only blocks inside shared `rom/` files

The end state has `#if defined(AROS_LINUX_HOSTED_IPI)` blocks in shared
`rom/` sources:

| File | What the block does |
|---|---|
| `rom/exec/signal.c` | `signal_Forward()` uses `krnIPICallCPU()` and `krnIPICallCancel()` instead of the generic path |
| `rom/exec/exec_util.c`, `.h` | includes the x86 resched and affinity code; `Exec_HostedRescheduleTask()` (supervisor bracket); `Exec_GetTaskCPUMask()`, `Exec_AllocTaskCPUMask()` |
| `rom/exec/remtask.c` | unlinks through `krnSysCallReschedTask()` |
| `rom/kernel/kernel_scheduler.c` | a second implementation branch: the hosted wrappers around the shared x86 scheduler, `core_HostedBootstrapRunning()`, the port hook definitions |
| `rom/kernel/kernel_intr.h` | `core_RescheduleInterrupt()` |
| `rom/kernel/kernel_cpumask.h` | `core_HostedAffinityCapacity()`, `krnCPUMaskIsStorage()` |

**Why it matters.** AROS keeps port specifics in `arch/` overrides, and
the maintainer will expect the same. A port name in shared files is
neither a contract fix nor a hook; reviewers will read it as a
second-implementation branch.

**C4 action.** Move each block to an `arch/all-unix` (or `arch/all-linux`)
override, or replace it by a named port hook with a default:
- `rom/kernel/kernel_scheduler.c`: a port `kernel_scheduler.c` in
  `arch/all-unix/kernel` that includes the shared `.inc` with its hooks.
  pc already does this.
- `rom/exec/signal.c`: a port hook for "forward to one CPU", defaulting to
  the existing generic path, or an override of `signal.c`. Choose the
  smaller.
- `exec_util.c`, `remtask.c`: the hosted functions move to
  `arch/all-unix/exec`. `remtask.c`'s unlink becomes a hook if the same
  ordering is needed elsewhere, else an override.
- `kernel_cpumask.h`, `kernel_intr.h`: the declarations go to the hosted
  headers.

The relocation changes no behaviour: it is checked by building the same
hosted SMP binary, ideally bit-identical, and the `pc` build.

## 4. Contract fixes hidden inside code motion (upstream candidates)

| Where (end state) | Change | Origin | Proposed handling |
|---|---|---|---|
| `kernel_x86_scheduler.inc`, `core_Dispatch()`: the finalising check reads `task->tc_State` where the task being chosen is `newtask` (and the debug print names the wrong task) | `task` → `newtask` | upstream | small contract fix; can go alone before the x86 sharing PR, with a reading-only rationale and a pc SMP QEMU smoke |
| `rom/exec/signal.c`, `Exec_SignalSlow()`: `thisTask` may be NULL on an idle CPU | NULL check | upstream code; reached on hosted, whose idle CPU has no `ThisTask`; whether pc reaches it is not verified | fold into x86 sharing; mention it |
| `arch/all-pc/kernel/apic.c`: `1 << idbit` with `idbit` = 31 | `(ULONG)1 << n` (via `kernel_cpumask.h`) | upstream (signed shift UB for CPU 31, 63…) | small fix, can go with x86 sharing |
| `kernel_x86_bootstrap.inc`: bootstrap name buffer of 20 bytes for `"CPU #%03u Bootstrap"`; `%u` with an `IPTR` argument array | buffer sized for any `ULONG`; `%03lu` with a `ULONG` | upstream (overflow above CPU 999; argument size) | fold into x86 sharing |
| `exec_x86_affinity.inc`: the system CPU mask allocation is checked, and freed if a task mask cannot be allocated | allocation failure path | upstream (pc stored an unchecked, possibly NULL, `CPUMask` in ExecBase; affinity itself was already left off on failure) | fold into x86 sharing; reading only |
| `rom/task/SetTaskAffinity.c`, `exec_x86_resched.inc` (0047, 0060) | mask publication order; requests to the concerned CPUs; wake-up comparison | upstream | the affinity-contract PR (D4 rationale) |

## 5. Development residue to check while folding

- **`AROS_HOSTED_SMP=0`** (environment, bootstrap). It keeps an SMP kernel
  on one CPU without the IPI port. It is a user-visible switch; keep it
  documented in the design note, or drop it. Owner to decide.
- **Diagnostics.**
  - `0004`, `0009` and `0040` added test paths;
  - `0062` removed the staged diagnostics;
  - the end state has no `getenv` other than the switch above, and no
    probe or self-test entry points;
  - 13 `nbug("[SMP] …")` lines remain in `arch/all-unix/kernel/kernel.c`.
    They are start-up and failure reports, and should be reviewed for
    upstream tone; the start-up summary could stay.
- **Fault injection.** It is entirely outside the tree (`LD_PRELOAD`
  `fault-online.so`). The `dlsym(RTLD_DEFAULT, "thrd_create")` and
  `"pthread_sigmask"` look-ups exist so that the ordinary bootstrap needs
  no thread symbols, not for the injection.
- **Comments.** Comments that tell how something was found, and milestone
  names: grep `D[0-9]`, `M[2-4]`, `H[0-3]`, `C2` in the end-state diff
  before folding.

## 6. Proposed composition, revised by the audit

The number of commits is not forced. One commit per reviewable reason;
our own repairs (R) are folded into what they repair.

1. **Independent upstream fixes, each its own PR:**
   - stack-call thunk (0069);
   - eviction race (0067);
   - `core_Dispatch()` `task`/`newtask` (from 0014's motion);
   - affinity contract (0047 + 0060, split from the hooks).
2. **Hosted drivers, one PR each (independence checked, §7):**
   - timer.device (0050);
   - unixio (0053 + 0054 + 0058);
   - tap.device (0056);
   - eth.device (0057).
3. **Shared prerequisites (discussion first), probably three commits or
   PRs:**
   - **IPI generalisation:** admission, dynamic sizing, per-CPU call,
     spinlock hooks (0002, 0016, 0026, 0027 ipicall part);
   - **x86 SMP code shared between pc and hosted:** motion plus port hooks
     (0011, 0014, 0015, 0018, 0019, 0023, 0028 motion, 0029, 0033, 0044,
     0045 hooks, 0048), with the §4 fixes noted;
   - **Exec port hooks** replacing the §3 blocks.
4. **Hosted SMP port:** every H and R row, folded by subsystem, probably
   4-6 commits:
   - bootstrap vCPU threads and the IPI transport;
   - CPU-local state;
   - Exec integration (bootstrap, idle, quantum);
   - N-CPU bring-up and fallback;
   - timers and load;
   - the build variant.

## 7. Can the timer.device and driver fixes be independent PRs?

| Fix | Depends on the hosted SMP series? | Behaviour on today's UP hosted | Independent PR? |
|---|---|---|---|
| timer.device locks (0050) | uses `KrnSpinLock()`, which exists on UP (no-op) | to verify: the locks compile to nothing without `__AROSEXEC_SMP__`, or the UP kernel stays bit-identical | yes, if UP is unchanged or provably equivalent; the rationale is "hosted SMP needs it", so it is best submitted just before or with the core |
| unixio interrupt list (0053/54/58 folded) | uses a lock and a handler re-entry rule; not the IPI | to verify as above | yes, same caveat |
| tap.device semaphore (0056) | no | changes UP behaviour (a semaphore instead of `Forbid()`), and is justified on UP too (the I/O task and the callers race only under preemption, which `Forbid()` covered) | yes; reviewable alone; needs a UP network smoke |
| eth.device semaphore (0057) | no | as tap | yes; as tap |

Each is checked in C4 by building UP with and without it and comparing
the kernel and module binaries, then by a UP smoke. A change that leaves
UP bit-identical is submitted as "prepares hosted SMP". One that changes
UP carries its own UP rationale and test.
