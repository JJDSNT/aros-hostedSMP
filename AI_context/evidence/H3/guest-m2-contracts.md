# Milestone 2: inherited defects, Exec contracts and contention

Author: Claude, 2026-12-20, after the handoff from Codex at `24ae2bc768`
(patch 0045). Tested source: `f3d4d75fe5` on `claude/hosted-smp-m2`
(patches 0046–0049). Pair `2026-12-12-37ec9a91d0-image`; Linux
6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, 8 logical CPUs.

## Baseline (before any change)

Claude's builds of `24ae2bc768` reproduced the inherited validation. The
SMP kernel is byte-identical to Codex's (`8df8a75b…`); the UP bootstrap and
kernel differ only by build paths. The 0045 harness was run frozen, with
only its run directory changed.

| Matrix | Result |
|---|---|
| full, sparse (0,7), smp-one, UP × 20, no load | 80/80 pass ([log](logs/m2-baseline-0045-none.txt)) |
| same × 20, one busy host process per CPU of the run | 80/80 pass ([log](logs/m2-baseline-0045-cpu.txt)) |
| online mode with one Linux CPU | 0/3: boot exits 1 without a message (D5 reproduced, [log](logs/m2-baseline-0045-fallback.txt)) |
| new `guest-m2` program, full/sparse/UP × 3 | UP 3/3; SMP 0/6, failing only the two Forbid/Disable contract checks (D1/D2 reproduced, [log](logs/m2-baseline-0045-m2.txt)) |

A first baseline attempt was discarded: the harness file was edited while
the matrix was running and one run failed with a shell error in the
harness (`r-two.log: command not found`), with every guest check passing.
Its log is kept outside the repository under `logs/superseded`. Two
`guest-m2` rounds were also discarded for test defects (a timeout
expansion bug in the harness; the inversion check numbered the low task
after it released the semaphore, which the high task preempts).

## Defects and fixes

Tracked in [ISSUE-0002](../../issues/ISSUE-0002.md); all were present in
the inherited series. No regression from 0046–0049 was observed.

| Patch | Fix |
|---|---|
| [0046](../../../patches/aros/0046-keep-exec-contract-in-hosted-schedulecpu.patch) | Hosted `KrnScheduleCPU()` no longer issues `SC_SCHEDULE` for the calling CPU. It sets the pending switch and switches only where `Reschedule()` would; `Permit()`, `Enable()` and the interrupt exit act on the flag. This matches the native self-IPI. The hosted implementation moves to `arch/all-unix`, and the generic `rom/kernel/schedulecpu.c` is upstream's again. (D1) |
| [0047](../../../patches/aros/0047-reschedule-only-cpus-an-affinity-change-concerns.patch) | `SetTaskAffinity()` requests a reschedule only for a ready task or a running task that must leave its CPU, adds a fence between the in-place mask rewrite and the state read, and has one path for all SMP ports. (D2, D4) |
| [0048](../../../patches/aros/0048-use-scheduler-port-hooks-for-hosted-migration.patch) | The hosted branches in the shared x86 scheduler become the port hooks `KRN_SCHED_LEAVE_EXCLUDED_CPU` (mask read under a try-lock) and `KRN_SCHED_NOTIFY_MIGRATION()` (after the spinlock is released, no mask, no syscall). (D3, D4) |
| [0049](../../../patches/aros/0049-fall-back-to-one-cpu-when-secondary-unavailable.patch) | Online mode continues with one CPU when the secondary cannot start. On a start timeout it withdraws the secondary through the new `stop_online` host callback (interface 21) before freeing its task. (D5) |

The series 0001–0049 replays onto `4bdb4827f9` with
`git apply --whitespace=error-all` and gives the tested tree
(`bc681578a0`).

## Qualification program

`experiments/guest-m2.c` uses only Exec, kernel.resource, task.resource
and DOS interfaces. It runs unchanged on the UP control, where checks that
need two CPUs report SKIP. `run-guest-up.sh --m2` runs it after the
existing checks. `run-matrix.sh` repeats configurations, optionally under
host CPU load, and records the verdict, duration and run directory.

| Check | What a failure means |
|---|---|
| Higher-priority task created inside `Forbid()` | it ran before `Permit()` |
| Self-migration inside `Forbid()` / `Disable()` | CPU number changed before `Permit()`/`Enable()` (negative control: fails on 0045) |
| Kernel spinlock, 4 writers (2 per CPU) + 2 readers | lost update, torn read, or no contention observed |
| Exec semaphore, 4 writers + 2 shared readers, `AttemptSemaphore` | lost update, torn read, semaphore not free afterwards |
| Message ports, 4 producers on both CPUs | lost, duplicated or corrupted message |
| Priority inversion, low task pinned | high task got the semaphore before the medium task ended |
| Priority inversion, low task may use CPU 0 | the idle CPU did not resolve it before the medium task ended |
| Hosted services, 4 DOS processes self-pinned to each CPU | host file I/O, allocator or `timer.device` error, wrong CPU, process not exited |

## Acceptance matrix at 0049

Frozen harness, 20 runs per configuration, with and without one busy host
process per CPU of the run's mask. Every run also ran the existing
`guest-up` and `guest-context` checks.

| Configuration | No load | Host load | Mean duration (no load / load) |
|---|---|---|---|
| full mask | 20/20 | 20/20 | 12.0 s / 30.2 s |
| sparse 0,7 | 20/20 | 20/20 | 12.5 s / 17.9 s |
| fallback, one Linux CPU | 20/20 | 20/20 | 6.5 s / 10.6 s |
| smp-one | 20/20 | 20/20 | 6.6 s / 20.5 s |
| UP control | 20/20 | 20/20 | 6.6 s / 20.1 s |

Total 200/200, no timeouts ([no load](logs/m2a-matrix-none.txt), SHA-256
`655e2804bfab7e3f9e1979f84995be14b3f6574e8a3983f8e9c3137e6cf9d39b`;
[load](logs/m2a-matrix-cpu.txt), SHA-256
`bc3587dd459f877755663ae13244678036f951a2ffe88133d19880ac59147fa2`).
Per-check counts across the 200 runs: two-CPU checks passed 80/80 and
reported SKIP on the 120 one-CPU runs; the other checks passed 200/200.
Artifacts: bootstrap `2490221b…`, UP kernel `168dfe4b…`, SMP kernel
`04c8cd7f…` (full hashes in the matrix logs).

## Limits and open items

- **The D5 timeout path is not exercised at runtime.** The covered case is
  a host with fewer than two eligible CPUs. Withdrawing a secondary that
  took its task but missed the deadline was reviewed but not injected,
  because the project is moving fault injection out of the kernel (gate
  C2). It needs an external injection method.
- **Spinlock contention under host load can be weak.** The contended count
  went as low as 2 in a loaded run, because the two vCPU threads seldom
  overlapped. The check still requires more than zero. A
  time-bounded variant should be considered.
- **Native SMP is not built or run here.** 0047 changes a shared
  task.resource path. On native it only adds reschedule requests and a
  fence, but that is a static argument. It needs native compilation and
  the upstream `developer/debug/test/smp` suite.
- **The rest of milestone 2 is still open:** global timer rate, hosted
  drivers beyond DOS file I/O, Linux call boundaries under blocking host
  calls (H4), and the upstream SMP test suite on hosted.
- **`KRN_SCHED_NOTIFY_MIGRATION()` broadcasts to every other CPU** instead
  of the task's mask. This is correct for any count and is to be revisited
  with the N-CPU structures of milestone 3.
