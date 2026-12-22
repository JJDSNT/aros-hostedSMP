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

## Revision: boot messages and `AROS_HOSTED_SMP` (owner, 2026-12-22)

The owner authorised both changes and asked that they go into their
existing commits, keeping the 11 commits.

- **Boot messages.**
  - `[SMP]` reports that run once per CPU now go through `D(...)`:
    - in the bootstrap (`host_smp.c`): the pinning of each CPU, the
      available host CPUs, and the number of threads joined at shutdown;
    - in the kernel: "CPU n left the scheduler".
  - The bootstrap uses its own `#define D(x)`, like the other hosted
    bootstrap files, and the kernel uses `kernel.c`'s existing `D()`.
  - Still always printed: the summary "Exec scheduler active on N online
    CPUs" (or "… on one online CPU") and every failure and fallback
    report.
- **`AROS_HOSTED_SMP=0`** is kept, documented in `host_smp.c` (and pointed
  to from `kernel.c`) as a diagnostic switch. The comment states how it
  differs from `taskset -c 0` (IPI port started, fallback path) and from
  the UP variant (no SMP code at all).
- **Where the changes went.** `host_smp.c` is introduced in commit 6 and
  `kernel.c` changes in commit 10, and only there.
  - Commits 6-11 were re-chained with the new blobs. Commits 6 and 10
    each got a paragraph about the change in their message.
  - Upstream branch name (owner): **`linux-hosted-smp`**, tip `bb0bf10fe7`.
    - Its tree equals the WIP `223deca869`.
    - The old `claude/hosted-smp-x2` stays as history.
  - New hashes: 6 `a6069984ca`, 7 `a4e6fe4099`, 8 `83cc58d74c`, 9
    `0e1f634a71`, 10 `8eea38e003`, 11 `bb0bf10fe7`. Commits 1-5 are
    unchanged.
- **Stale object found while checking.** The SMP build dir still held
  `h1_worker.o`, a leftover from before the rename to `host_smp.c`.
  - `build_archspecific` links every `*.o` in its `arch/` directory, so
    that dead code had been linked into the SMP build's own bootstrap,
    with no symbol clash because the names differ.
  - It was removed and the bootstrap relinked; no other stale arch object
    was found in either build.
  - A clean build is not affected. The harness runs used the UP build's
    bootstrap, which was clean. The packaging boot was repeated with the
    clean bootstrap (below).
- **The harness no longer depends on debug output.**
  - `run-guest-up.sh` checked CPU pinning, the shutdown order and the
    thread joins by grepping the bootstrap's messages. These are debug
    output now.
  - Instead, it reads each bootstrap thread's `Cpus_allowed_list` from
    `/proc` once a second during the run. It identifies its own run by
    the process's working directory, so other agents' AROS instances are
    never sampled.
  - It requires one thread pinned to each Linux CPU of the mask, and
    fails on any failure report (not joined, abandoned, did not stop,
    shutdown failed).
  - The order in which secondaries leave at shutdown is no longer
    observable. A clean exit (status 0) and the absence of failure
    reports cover the shutdown.
  - `run-d5-injection.sh`: the join-count check was removed; its "not
    joined" negative check remains.

### Targeted validation (owner: only the final changes)

Candidate c4d: bootstrap `2457533d56928138` (UP build), SMP kernel
`858589fd30c97b14`, UP kernel `ba3acfc4eda76f79` (unchanged), layer
`smp-c4c`.

| Check | Result |
|---|---|
| full (normal boot, 8 CPUs), smoke with M2, timer, unixio | PASS; serial shows only "[SMP] Exec scheduler active on 8 online CPUs"; host sampling saw threads pinned to 0-7 |
| smp-one (`AROS_HOSTED_SMP=0`) | PASS; "affinity active on one online CPU" |
| fallback (`taskset` to CPU 0) | PASS; the fallback report and the summary |
| up (ordinary kernel, same bootstrap) | PASS; no `[SMP]` line |
| sparse 0,3,5,7, M2 | PASS; sampled 0, 3, 5, 7 |
| Negative control of the new check | the same list without CPU 5 is rejected |
| UP objects against the qualified tree | only `AROSBootstrap` differs (the strings); kernel and all objects identical |
| Bootstrap strings | UP and SMP bootstraps carry the same 9 `[SMP]` failure and fallback strings |
| Packaging boot (installed SMP tree, no harness, `pkg-c4d/`) | Wanderer, 8 CPUs, one `[SMP]` line |

Run directories: `c4d-val/`, `pkg-c4d/`, `series/up-wip-msg.txt`.

**Per-commit check of the revision** (`series/bisect4/`): commit 6
(`a6069984ca`) UP build PASS; commit 10 (`8eea38e003`) UP build PASS and
SMP kernel and bootstrap link PASS. Commits 7-9 differ from the verified
ones only by the bootstrap file, which the UP build of 6 and 10 compiles.
The `patches/aros/c4/` export applied to `d02e9b6ff6` gives the branch
tree `23c2f5dfce`.
