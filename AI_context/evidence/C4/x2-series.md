# X-2 series: structure and bisectability (2026-12-22)

- **Branch.** `claude/hosted-smp-x2` in `~/AROS-hostedsmp-claude`, on the
  X-1 commit `0a4d195b82` (upstream `d02e9b6ff6` + PR #2871).
- **Commit style.** Upstream-style commits, author Jaime, with no Claude
  attribution.
- **Tip tree.** It equals the qualified C4 WIP tip `762e764c4b` (candidate
  c4c: D4 12/12, smoke 5/5, `e1-affinity.md`).

| # | Commit | Subject | UP effect (object lists) |
|---|---|---|---|
| 1 | cf0e486023 | unixio: keep the interrupt list consistent across CPUs on SMP | identical |
| 2 | 250fb7cf05 | timer (unix): take rom/timer's list and clock locks on SMP | identical |
| 3 | c099d0e590 | tap: guard a unit's state with a semaphore instead of Disable() | tap.device |
| 4 | 4628662cce | eth: guard a unit's state with a semaphore instead of Disable() | eth.device |
| 5 | 8398f35dd2 | kernel (unix): save a task's errno before reading the CPU clock | kernel_cpu.o, kernel, AROSBootstrap (hostlib) |
| 6 | 2a3f3d7237 | bootstrap (linux x86_64): offer hosted SMP to a kernel that asks for it | AROSBootstrap |
| 7 | 1760244cf4 | kernel (unix): CPU-local state, locks and CPU masks for a Linux SMP variant | identical |
| 8 | df0260b54f | kernel (linux smp): IPI call queues with target admission | identical |
| 9 | 4e269fa837 | kernel, exec, task (linux smp): scheduler, task eviction and affinity | identical |
| 10 | 5fa5c4f1b7 | kernel (unix): start and run the CPUs of the Linux SMP variant | identical |
| 11 | 34c574988d | configure: offer the Linux x86_64 hosted SMP variant | identical |

## Checks (proportional, `experiments/series-bisect.sh`)

- **Every commit, UP.** The ordinary build of the kernel, the bootstrap
  and the tap and eth drivers succeeds (`kernel-link-unix`,
  `kernel-bootstrap-hosted`). The object lists
  (`series-up-objects.sh`) give the table's last column.
  - The tip's UP list equals the qualified WIP's.
  - The X-1 commit and commit 1 are identical on UP.
  - The bootstrap difference against the older `up-base` list came from
    that list's stale bootstrap: rebuilt on `0a4d195b82`, it matches.
- **Commits 7-10, SMP compile only.** The kernel, exec and task kobjs
  compile in the SMP build dir, configured with the final configure,
  because the variant is not offered before commit 11.
  - 9 and 10 were checked with identical trees before commit 7 was fixed.
- **Commit 11.** The SMP kernel and bootstrap link.
- **Each arch mmakefile.** Every file named in FUNCS or `files=` exists in
  every commit.

## Found and fixed by the check

- **The fault.** Commits 7 and 8 named `schedulecpu` in the kernel FUNCS
  while the file only arrived in commit 9, so the SMP kobjs did not
  build there.
- **The fix.** `schedulecpu.c` (`KrnScheduleCPU()`, a port primitive)
  moved into commit 7, and commits 7-11 were re-chained.
- **Effect on the tip.** None: the tip tree is unchanged.
- **Script bug.** The script missed the last-commit link because a
  trailing space emptied its last-commit variable. The lists are now
  trimmed.

## Run directories

`~/aros-hostedsmp-runs-claude/series/{bisect,bisect2,bisect3}`.
