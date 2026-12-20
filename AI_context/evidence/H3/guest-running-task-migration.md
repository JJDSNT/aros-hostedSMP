# Live task migration on hosted Exec SMP

## Result

The opt-in Linux x86_64 hosted SMP guest migrated a continuously executing
Exec task from guest CPU 1 to CPU 0 and back to CPU 1. The target did not call
`Wait()` or otherwise yield during either migration. The test passed with the
full Linux affinity mask and with sparse Linux CPUs 0 and 7 mapped to guest
CPUs 0 and 1. The complete matrix also passed cross-CPU signaling, parked-task
migration, remote running-task removal, guest affinity checks and the UP
control.

The retained matrix is
[running-task-migration-matrix.txt](logs/running-task-migration-matrix.txt),
SHA-256 `7230c2b09db89d8f26c4e6e0175460dc02f2a4e609122c03de867dc43720876a`.
The tested source checkpoint is `24ae2bc768` on
`codex/hosted-exec-smp-eviction`.

## Changes

Patch [0045](../../../patches/aros/0045-migrate-running-hosted-exec-tasks.patch)
keeps the added behavior behind `AROS_LINUX_HOSTED_IPI`. When a running task's
new affinity excludes its current hosted CPU, the source scheduler forces a
switch even if no peer task is ready. `SetTaskAffinity()` wakes eligible
destinations and the source CPU. After the source queues the outgoing task,
the hosted path notifies eligible CPUs again while the source still holds
`TaskRunning`, so the affinity mask remains protected during the fresh
wakeup. A destination cannot lose its only request by handling the first
kick before the task is ready.

The guest masks are cleared between CPU updates before `KrnGetCPUMask()` adds
the selected bit. The initial draft of this test retained CPU 0 in the return
mask, so it did not require migration back; that test defect was fixed before
the retained passing matrix.

The numbered patch series through 0045 replayed from base
`4bdb4827f9d4103be334f62381a2b6b618a5a711` with
`git apply --whitespace=error-all`; all 58 reconstructed source files matched
the tested tree.

The SMP and UP `kernel-link-unix` builds passed. The retained build logs are
[SMP](logs/running-task-migration-smp-build.txt.gz) with uncompressed SHA-256
`a9e94819b594282bb06894b88ce70368be8a0f190175c0ee0960b6e5063daa11` and
[UP](logs/running-task-migration-up-build.txt.gz) with uncompressed SHA-256
`50aa0684effaa542539bbe9c3cb3b0e9299bace92e2e7de2c55c908df9cd1aa4`.

## Limits

This validates Linux hosted x86_64 with two vCPUs. The new behavior is gated
to `AROS_LINUX_HOSTED_IPI`; other Exec SMP ports retain their existing
`SetTaskAffinity()` and scheduler paths. No native runtime qualification is
claimed. Lock contention and hosted service stress remain open in milestone 2.
