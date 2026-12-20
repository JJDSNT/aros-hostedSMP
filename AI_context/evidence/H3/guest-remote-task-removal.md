# Remote removal of a running hosted Exec task

## Result

The opt-in Linux x86_64 hosted SMP guest passed remote removal of an ordinary
Exec task while that task was running continuously on guest CPU 1 inside
`Forbid()`. Guest CPU 0 called `RemTask()` and returned only after the target
CPU had stopped using the task. The test then verified that the target's
heartbeat did not advance after removal returned.

The result passed with the full host affinity mask and with sparse Linux CPUs
0 and 7 mapped to dense guest CPUs 0 and 1. The ordinary one-vCPU kernel
regression also passed. The retained matrix is
[remote-task-removal-matrix.txt](logs/remote-task-removal-matrix.txt), SHA-256
`77813ad7c57439c6037f7403b125a7309d7e087b2acaf496c6a164c19daacb49`.

## Implementation

Tested source checkpoint: `ae447c3295` on the owned AROS worktree branch
`codex/hosted-exec-smp-eviction`.

Patch [0044](../../../patches/aros/0044-share-remote-task-eviction-with-hosted.patch)
shares the existing Exec remote-removal handoff with the hosted interrupt
path. A remote remover marks the running task `TS_REMOVED` and sets
`iet_Evict` under the shared scheduler protocol, then requests its owner CPU
to reschedule. On its guarded per-CPU signal stack, that CPU calls
`cpu_Switch()` to detach the task from `TaskRunning` and clear its current
task slot. It then sets the CPU's eviction scheduler flag and release-stores
`TS_INVALID` as its last access to the task. The waiting remover acquire-loads
that state before freeing task storage. Self-removal does not set `iet_Evict`
and continues through its existing path.

The shared helper reads the eviction flag through the hosted kernel support
module, which already owns ETask accessors. The interrupt translation unit
does not include `etask.h` or rename system types. Both SMP and UP
`kernel-link-unix` targets compiled successfully, and the SMP kernel exports
the internal `kernel_TaskEvictionPending` symbol. The complete numbered AROS
patch series replayed with `git apply --whitespace=error-all` from base
`4bdb4827f9d4103be334f62381a2b6b618a5a711`; all reconstructed files matched
the tested source tree.

The retained build logs are [SMP](logs/remote-task-removal-smp-build.txt.gz)
(uncompressed SHA-256 `ceb20760cca7005d4acc7e7424184df81d14d5e60b027e0e6abcf619336eaf69`)
and [UP](logs/remote-task-removal-up-build.txt.gz)
(uncompressed SHA-256 `39e1b8ad26506c539e75b8ed4497c7260892d6ad9e832027d55bc0273ec7113f`).

## Guest matrix

Both SMP boots passed the following checks:

- CPU 1 preempted ordinary non-yielding Exec tasks after DOS startup.
- CPU 0 and CPU 1 tasks overlapped on distinct Linux CPUs.
- Cross-CPU Wait/Signal completed 256 round trips.
- A parked task migrated 64 times between guest CPUs 0 and 1.
- CPU 0 removed a continuously running CPU 1 task inside `Forbid()`.
- Guest affinity accepted online CPU 0 and rejected offline CPU 2.
- Guest CPU query and DOS `Delay()` completed.

The full-mask run placed guest CPUs on Linux CPUs 0 and 1. The sparse run
used only Linux CPUs 0 and 7 and reported two eligible host CPUs. The UP
control reported one guest CPU and passed affinity-allocation, spinlock,
CPU-query and `Delay()` checks. All three runner invocations exited zero.

Artifacts used by the matrix:

- Bootstrap SHA-256 `d94df5465eaed5cbee28493a4059290e0649b60ac507c75523a9ce8b2952c04e`
- UP kernel SHA-256 `48010f99487cbf37be74b4942bac69e6d489c4c5ac69490a2c7416568f39b63c`
- SMP kernel SHA-256 `4acd91b177fad54537a91db83c547f6e9da4bb312b120d9596b47f999fb19fe2`

## Scope and remaining work

This validates remote removal of a running task under `Forbid()` with the
target otherwise able to take its reschedule signal. It does not establish
safe eviction while the target has interrupts disabled, while it owns an
unrelated shared lock, or during concurrent hosted service activity. Running
task migration, broader lock contention and hosted service stress remain
open parts of the two-CPU qualification milestone. This is not acceptance of
the complete SMP project or of native AROS ports.
