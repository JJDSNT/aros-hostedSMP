# ISSUE-0002 — Defects inherited from patches 0043–0045

Status: D1–D3 fixed, D4 mitigated; D5 fixed for the no-eligible-CPU case, timeout path reviewed but not injected. Opened 2026-12-20 by Claude from a static review of the
series at `24ae2bc768`. Items are **pre-existing defects** of the inherited
series, not regressions of later patches. Each one moves to *reproduced*,
*fixed* (with patch number) or *rejected* only with evidence.

| # | Defect | Source | Evidence so far | State |
|---|---|---|---|---|
| D1 | Hosted `KrnScheduleCPU()` turns a request for the calling CPU into a synchronous `SC_SCHEDULE` syscall. The hosted `core_SysCall()` does not check `Forbid()`, so `SetTaskPri()`, `RemTask()`, `NewAddTask()`, `Cause()` and `SetTaskAffinity()` can switch the caller inside `Forbid()`. Native x86 SMP sends a self-IPI instead, which is an interrupt and honours `Forbid()`/`Disable()`. | `rom/kernel/schedulecpu.c` hosted branch (series) | Static: native `arch/all-pc/kernel/schedulecpu.c` → `core_RescheduleCPUs()` posts IPIs only; Exec issues `KrnSchedule()` only after checking the nest counts (`Reschedule()`, `Permit()`, `Enable()`). | **fixed** in 0046; reproduced 6/6 on 0045 by `guest-m2`, passes 80/80 at 0049 |
| D2 | Patch 0045 widened D1: hosted `SetTaskAffinity()` calls `KrnScheduleCPU(cur)` on every accepted change, so the caller reschedules itself whenever its CPU is in the new mask. | `rom/task/SetTaskAffinity.c` | Static | **fixed** in 0047 (and by 0046 for Forbid/Disable) |
| D3 | `core_Switch()` calls `KrnScheduleCPU()` (a library call that may issue a syscall) from kernel context while holding `TaskRunningSpinLock`. The comment claims that lock protects the affinity mask; `SetTaskAffinity()` rewrites the mask under `iet_TaskLock` and `Disable()` only. | `rom/kernel/kernel_x86_scheduler.inc` (0045) | Static. Local CPU is excluded by the preceding check, but the mask can change between the check and the call. | **fixed** in 0048 |
| D4 | `SetTaskAffinity()` rewrites a live mask in place (clear, then set bits). Lock-free readers (`core_Schedule()`, `core_Dispatch()`, `core_Switch()`) can observe it empty; with 0045 a running task can be forced off its CPU by that transient state. | `rom/task/SetTaskAffinity.c` (upstream design) + 0045 reader | Static | **mitigated** in 0047/0048: fence before the state read, try-locked reader in the eviction check; the in-place rewrite itself remains (upstream design) |
| D5 | Online mode aborts the boot instead of falling back to one CPU when fewer than two host CPUs are eligible, and on a secondary start timeout the host thread keeps the bootstrap task. The roadmap requires rollback to UP. | `arch/all-unix/kernel/kernel.c`, `h1_worker.c` (0043) | Static; a one-CPU mask run is in the baseline matrix as the reproduction. | **fixed** in 0049 for fewer than two CPUs (reproduced 3/3 on 0045, passes 40/40 at 0049); timeout withdrawal not runtime-exercised |

Not defects (checked): `kernel_evict.inc` is a pure move (0044); per-thread
host signal-mask stacks are `_Thread_local`; `KrnCPUInMask()` handles
`TASKAFFINITY_ANY` and `TASKAFFINITY_ALL_BUT_SELF`; hosted `KrnCause()` uses
SIGUSR2 and the IPI return and quantum paths go through
`core_RescheduleInterrupt()`, which honours `Forbid()`.

Evidence: [milestone 2 contracts and contention](../evidence/H3/guest-m2-contracts.md).
