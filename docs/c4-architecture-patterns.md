# C4: how AROS targets specialise, and what it means for hosted SMP

Claude, 2026-12-22, at the owner's request.

**The owner's priority for C4.**
- Compartmentalisation and low intrusiveness come before removing
  duplicated code.
- Where duplicating a function or an implementation in `arch/` keeps the
  shared `rom/` code free of conditionals, hooks or other adaptations,
  duplication is preferred.
- No abstraction is added to shared code only to avoid duplication.
- Genuinely generic defect fixes stay in shared code, as independent
  contributions.

**Evidence.** By reading the upstream base `4bdb4827f9`: file lists,
sizes, `git grep`, and diffs between ports.

## 1. How the existing targets do it

### 1.1 Every SMP port carries its own scheduler, spinlocks and IPI glue in `arch/`

| Port | `kernel_scheduler.c` | `kernel_spinlock.h` | `kernel_ipi.c` | Exec glue (`exec_platform.h`, `platform_init.c`) |
|---|---|---|---|---|
| pc (`arch/all-pc`) | 555 lines | 80 | yes | yes |
| arm-native | 924 | 122 | yes | yes |
| aarch64-native | 906 | 117 | yes | yes |
| riscv-native | 644 | 151 | yes | yes |
| shared `rom/kernel` | 174 (the generic, uniprocessor one) | 45 | — | — |

- **arm and aarch64 are near copies.** Their `kernel_scheduler.c` differ
  in 94 lines out of about 910. The maintainer keeps the duplication
  rather than sharing a file.
- **The x86 scheduler exists once**, in `arch/all-pc`, and is not shared
  with anything.

### 1.2 Same-name override is the specialisation mechanism

- `%build_archspecific` / `%set_archincludes` build a module from
  `rom/<module>`, with any same-named file in the port's `arch/`
  directories replacing it, in priority order:
  - for hosted Linux: `arch/all-linux` (pri 7), `arch/all-unix` (pri 9),
    then the CPU directory `arch/x86_64-all`;
  - for pc: `arch/all-pc`, `arch/x86_64-pc`, `arch/x86_64-all`.
- **Exec overrides by port today:**
  - all-pc: 5;
  - arm-native: 8;
  - aarch64-native: 12;
  - riscv-native: 3;
  - all-unix: 7 (including its own `platform_init.c` and
    `exec_platform.h`).
- Kernel directories hold 26-73 files per port.

### 1.3 Shared code talks to ports through port headers, with no port names

- **`rom/exec/signal.c`** forwards a `Signal()` to another CPU with
  `core_DoCallIPI()` / `core_CancelCallIPIs()` from the port's
  `kernel_ipi.h`. Each SMP port provides that header.
- **`rom/exec/remtask.c`** asks the port by `EXEC_REMTASK_NEEDSSWITCH`
  and `krnSysCallReschedTask()` from the port's `exec_platform.h`.
  pc, arm, aarch64 and riscv define both.
- **`rom/kernel/kernel_ipicall.c`** is the one shared SMP mechanism. A
  port supplies `kernel_ipiport.h`.
- **The eviction path** (`core_EvictTask()` in `rom/kernel/kernel_intr.c`)
  is switched on by `FLAG_SCHEDEVICT_SET` from each port's
  `exec_platform.h`. pc, arm, aarch64 and riscv define it.
- **Conditionals in `rom/exec`, `rom/kernel` and `rom/task`:**
  - 225 lines in 66 files test the feature `__AROSEXEC_SMP__`;
  - CPU names appear about 15 times, mostly `__mc68000`;
  - **no line tests a host or port name** (`HOST_OS_*`, `*HOSTED*`).
- **The SMP variant** is a `configure` case per target that sets
  `__AROSEXEC_SMP__` (pc x86_64, riscv, ESP32-P4). The port's own files
  then compile their SMP parts under that feature test.

### 1.4 What the M4 series did differently

| M4 change | AROS pattern it departs from |
|---|---|
| moved pc's scheduler, spinlock atomics, bootstrap task code and Exec resched/affinity code from `arch/all-pc` into shared `rom/kernel/*.inc` and `rom/exec/*.inc`, so that pc and hosted include them | §1.1: each port owns its copy. pc's files change although pc's behaviour does not |
| added port hooks to that shared code (`KRN_SCHED_*`, `krnSpinEnabled`, `KRN_IPICALL_DYNAMIC`, `KRN_IPICALL_ADMISSION`) | abstractions in shared code, added for one port |
| `#if defined(AROS_LINUX_HOSTED_IPI)` blocks in `rom/exec/signal.c`, `exec_util.*`, `remtask.c`, `rom/kernel/kernel_scheduler.c`, `kernel_intr.h`, `kernel_cpumask.h` | §1.3: the first port-name tests in `rom/` |

## 2. Decision rule for C4

1. **Port code goes into `arch/`.**
   - Whatever hosted SMP needs goes into `arch/all-unix`, or
     `arch/all-linux` where it is Linux-only.
   - A rom file whose behaviour must differ is replaced by a same-named
     override, even if that duplicates code.
   - Where the difference is a whole subsystem (the scheduler), the port
     carries its own copy, as arm, aarch64, riscv and pc do.
   - The UP hosted build and darwin hosted, which share `arch/all-unix`,
     must stay unchanged. SMP-only files are listed under the existing
     `__AROSEXEC_SMP__`-style build conditions (`FUNCS`/`FILES` by
     variant, as `getcpuattr` already is).
2. **The interfaces that exist are used, and no new ones are added.**
   - The port headers `kernel_ipi.h`, `kernel_ipiport.h`,
     `exec_platform.h` and `kernel_spinlock.h`;
   - the feature macros `EXEC_REMTASK_NEEDSSWITCH` and
     `FLAG_SCHEDEVICT_SET`.
   - A new hook in shared code is acceptable only when no override can do
     the job without copying a large shared mechanism that other ports
     use. Each such case is listed for the owner.
3. **Shared code changes only for genuine, generic defects,** each as its
   own contribution with its own evidence, and applied in the layout
   upstream has: pc's files stay pc's.
4. **pc and the other native ports see no change** from hosted SMP. This
   is checked by building pc before and after, with identical kernel
   objects, apart from the separate generic fixes.

## 3. Consequences, change by change

| Shared change in M4 | C4 decision | Where it goes | Cost (duplication) |
|---|---|---|---|
| pc scheduler moved to `rom/kernel/kernel_x86_scheduler.inc` + `KRN_SCHED_*` hooks (0014, 0015, 0033, 0045, 0048, 0060 part, 0062) | **undo the move.** pc's `arch/all-pc/kernel/kernel_scheduler.c` stays as upstream has it | hosted gets its own `arch/all-unix/kernel/kernel_scheduler.c`: pc's x86 scheduler with the hosted behaviour written in (release outgoing, no reuse of outgoing, leave an excluded CPU, notify migration, bootstrap running) and no hooks | about 600 lines, a port-owned copy as on arm/aarch64 |
| `rom/kernel/kernel_scheduler.c` hosted branch (0035, 0039) | **remove from rom** | into the hosted `kernel_scheduler.c` above | none extra |
| spinlock atomics moved to `rom/kernel/kernel_x86_spinlock.inc` (0011) | **undo** | hosted `arch/all-linux/kernel/kernel_spinlock.h` (exists) holds its own copy of the x86 atomics | about 60 lines |
| `krnSpinEnabled`/`krnSpinIsSuper` hooks in `rom/kernel/spin*.c` (0026) | **remove from rom** | if hosted needs locks to be no-ops before SMP starts, it overrides `spinlock.c`, `spintrylock.c` and `spinunlock.c` in `arch/all-unix/kernel`; first check whether the need remains (the original reason was boot order) | about 150 lines, or none |
| bootstrap task code moved to `rom/kernel/kernel_x86_bootstrap.inc` (0018) | **undo** | hosted creates its bootstrap tasks in its own code | about 120 lines |
| Exec resched/affinity moved to `rom/exec/exec_x86_*.inc` (0028, 0029, 0060 part) | **undo** | hosted's own `arch/all-unix/exec/platform_init.c` (already a hosted override) gets the reschedule system call and the affinity set-up | about 300 lines |
| `rom/exec/exec_util.*` hosted functions (0025, 0066) | **remove from rom** | `arch/all-unix/exec` (`platform_init.c` or a new hosted file) | small |
| `rom/exec/remtask.c` hosted block (0028) | **remove from rom** | hosted `exec_platform.h` defines `EXEC_REMTASK_NEEDSSWITCH` and `krnSysCallReschedTask()`, as the native SMP ports do | none |
| `rom/exec/signal.c` hosted block (0027) | **remove from rom** | hosted `kernel_ipi.h` supplies `core_DoCallIPI()` / `core_CancelCallIPIs()`, as the native ports do. The 256-CPU stack mask limit applies as on every port | none |
| `rom/exec/signal.c` `thisTask` NULL check (0033) | **not a shared change unless shown generic.** No `SET_THIS_TASK(NULL)` was found under `arch/all-pc`, arm, aarch64 or riscv (to be confirmed by reading their idle paths); hosted CPU 0 idles with it NULL | C4 chooses between a hosted idle that keeps a task current, or a hosted override of `signal.c`. The shared NULL check is not proposed | none, or about 400 lines for an override |
| `rom/kernel/kernel_intr.c` eviction moved to `kernel_evict.inc` (0044) | **undo the move** | hosted's own `arch/all-unix/kernel/kernel_intr.c` (exists) carries its copy of `core_EvictTask()` | about 50 lines |
| `rom/kernel/kernel_ipicall.c` dynamic table and target admission (0002, 0016, 0027 part) | **avoid the hooks.** First choice: hosted uses the shared file unchanged, with a fixed `KRN_IPICALL_MAXCPUS` and admission inside its own `kernel_ipiport.h` / IPI glue. If target admission cannot live outside the queue, hosted overrides `kernel_ipicall.c` with a copy | `arch/all-linux/kernel/kernel_ipiport.h` or an override | none, or about 450 lines |
| `rom/kernel/kernel_cpumask.h`, `kernel_intr.h` hosted declarations (0023, 0034) | **remove from rom** | hosted headers | none |
| `arch/all-pc/kernel/apic.c`, `alloccpumask.c` rewritten on shared bit helpers (0023) | **undo** (pc unchanged). The `1 << 31` signed shift stays a separate generic pc fix | — | none |
| `arch/x86_64-all/exec/preparecontext.c` reuses a bootstrap context (0019) | **avoid.** The hosted bootstrap creates the context through the normal `PrepareContext()` path, or keeps its own; `x86_64-all` is shared with pc | hosted bootstrap | small |
| `configure.in` / `configure`: the `smp` variant for linux-x86_64 (0028) | **keep.** It is the same pattern as pc, riscv and ESP32-P4 | shared build configuration | none |

**Expected result.**
- Outside `arch/all-unix` and `arch/all-linux`, hosted SMP touches only
  `configure.in` and `configure`.
- `arch/all-pc` and the native ports are unchanged.
- The hosted port gains about 1,300-1,700 lines of port-owned copies,
  more if `kernel_ipicall.c` or `signal.c` must be overridden.

### 3.1 Decisions taken while building C4 (2026-12-22)

- **Variant build blocks.** Hosted SMP's copies of rom/ files are built in
  `arch/all-linux/smp/exec` and `arch/all-linux/smp/kernel`, as
  `%build_archspecific` blocks named `arch=linux-smp`.
  - `gen_archspecificrules` (config/make.tmpl) already chains
    `kernel-<module>-linux` to `kernel-<module>-linux-<variant>`, so only
    the smp variant builds them. There is no conditional and no flag save
    and restore.
  - Each block reproduces its rom/ module's compile context: includes, the
    ROM optimisation, `-mgeneral-regs-only` on x86_64, and
    `-D__AROS_EXEC_LIBRARY__` for the kernel only, as in
    `rom/kernel/mmakefile.src`.
  - Checked from the compiler command lines: neither block gets the host
    includes. The normal `kernel-link-unix` chain builds both blocks.
  - Exec and kernel go into the kickstart as `-kobj` objects; the hosted
    build never links a standalone `exec.library`.
- **`signal.c`: hosted copy** (`arch/all-linux/smp/exec/signal.c`).
  - Upstream's file, plus a `thisTask` NULL check on the SMP path.
  - The hosted SMP idle releases the outgoing task so that other CPUs can
    run it, and keeps no idle task. pc keeps a "CPU Idle" task.
    Uniprocessor dispatch leaves the last task current. So `ThisTask` is
    NULL only on hosted SMP.
  - Reproduced: without the check, smp-one boots and then Gurus in
    `Exec_54_Signal` (NULL `thisTask`). A hosted idle task would be an
    architectural change, so it is not taken.
- **`krnSpinEnabled`: not needed.** Its reason was boot order.
  `KrnSpinLock()` runs from the first memory allocation, before
  `KernelBase` exists. The hosted `KrnIsSuper()` now answers supervisor
  while there is no `KernelBase`, as native boot code runs in supervisor
  mode: the lock then records no owner and changes no priority.
  - Reproduced: without it, the kernel takes SIGSEGV in `KrnIsSuper` called
    from `KrnSpinLock` in `nommu_AllocMem`.
- **`rom/` and `arch/all-pc` stay at upstream.**
  - Used unchanged: the shared `spin*.c`, `remtask.c` (through the port's
    `krnSysCallSwitch`) and `preparecontext.c`.
  - Hosted copies:
    - `kernel_ipicall.c`: target admission, because hosted CPUs can be
      withdrawn, by partial fallback and at shutdown;
    - `signal.c`;
    - the scheduler;
    - `SetTaskAffinity.c` (added the same day, see below).
- **`SetTaskAffinity()`: hosted copy with M4's fix 0060**
  (`arch/all-linux/smp/task/`, owner decision, 2026-12-22).
  - **Why.** With upstream `rom/task`, M2's D4 check strands a wake-up
    during an in-place mask rewrite in 3 of 6 sparse runs
    (`evidence/C4/e1-affinity.md`, revision). A defect already reproduced
    on hosted stays fixed in the hosted implementation. The generic fix
    remains a separate future contribution (X-0).
  - **No `archspecific=yes`.** The owner authorised the flag in
    `rom/task/mmakefile.src`, but it turned out not to be needed:
    `build_module` generates the arch chains and takes `arch/*.o` for
    every module (`config/make.tmpl`). The flag only moves a standalone
    module's install directory to `boot/<arch>/`, which would have changed
    task.resource on the ports that build it as a module (sam440, efika).
  - **Result.** `rom/` is untouched, and the block `arch=linux-smp` is
    built only by the linux smp variant (`kernel-task-linux-smp`).
    - On UP, task.resource and all other objects are unchanged
      (`series/up-wip-task.txt` equals `up-wip-ren.txt`).
    - The UP kernel keeps the 3-byte stub; the SMP kernel has the 0x435-byte
      copy.

## 4. Generic fixes stay shared, each its own contribution

They are applied in the layout upstream has, with no motion:

| Fix | Files (upstream layout) | Also relevant to |
|---|---|---|
| x86_64 stack-call thunk keeps `%xmm0-7` (0069) | `arch/x86_64-all/include/aros/genmodule.h` | every x86_64 target |
| eviction of a task marked while switching away (0067; prepared in `upstream/evict-wait-race`) | `rom/kernel/kernel_intr.c`, `arch/all-pc/kernel/kernel_scheduler.c`, new `rom/kernel/kernel_evict.h` | arm, aarch64 and riscv also define `FLAG_SCHEDEVICT_SET`; whether their own schedulers have the same window is not checked yet: reading them is part of PR-2's preparation, reported as a finding, not changed without testing |
| `core_Dispatch()` reads `task` for `newtask` | `arch/all-pc/kernel/kernel_scheduler.c` | arm, aarch64 and riscv already read `newtask` at the same place, which confirms pc's line is a slip |
| affinity contract (0047 + 0060) | `rom/task/SetTaskAffinity.c`, `arch/all-pc/exec/platform_init.c` (wake-up comparison) | the native ports' resched code: finding |
| pc small fixes: `1 << 31`; bootstrap name buffer and format; unchecked system CPU mask | `arch/all-pc/kernel/apic.c`, `smp_exec.c` | pc only; can go as one "pc SMP: small robustness fixes" PR, or be dropped if judged too small |
| hosted drivers (0050, 0053/54/58, 0056, 0057) | `arch/all-unix/...` | hosted only, but independent of the core (AUDIT §7) |

The hosted copy of the scheduler carries the same fixes, so hosted and pc
behave alike.

## 5. Effect on the PR plan

- **PR-7, the shared prerequisites, disappears.** Its contents become
  port-owned copies in PR-8, apart from `configure`.
- **PR-8 (hosted SMP) grows,** but touches no shared file except
  `configure`. Reviewing it is about the hosted port alone, and it needs
  no maintainer agreement on shared abstractions. A short note in the PR
  names the copies and their origin (pc's scheduler at the upstream
  commit), so that fixes to pc can be mirrored.
- **The generic fixes (§4) keep their own PRs and order,** first wave as
  before.
- **Maintenance cost, stated openly.**
  - A future fix to pc's scheduler must be mirrored to the hosted copy,
    as is already the case between arm and aarch64.
  - The upstream note lists the copied functions.

## 6. What is checked in C4 for this

1. The pc build at the base and with the final series: identical
   `kernel` objects (excluding the separate generic fixes, built
   separately).
2. `git diff --stat` of the final series outside `arch/all-unix` and
   `arch/all-linux`: only `configure.in` and `configure`.
3. Hosted UP and darwin-relevant files: the UP hosted kernel stays
   bit-identical. darwin cannot be built here, so its build is checked by
   reading that every SMP-only file is excluded for darwin.
4. The hosted SMP qualification (M4 set) on the re-organised binary: same
   results.

## 7. Points for the owner

- **`signal.c`'s NULL `ThisTask` on hosted.** The proposal is a hosted
  idle that keeps a current task, if that fits the shared scheduler copy.
  Otherwise, a hosted override of `signal.c`. Not a shared change.
- **`kernel_ipicall.c`.** Keeping the shared file unchanged is the first
  choice. An override (a copy of about 450 lines) is the fallback. The
  owner is told which was needed and why.
- **The eviction race on arm, aarch64 and riscv.** It is reported as a
  finding in PR-2's text, not fixed, unless the owner wants those ports
  covered and they can be tested.
