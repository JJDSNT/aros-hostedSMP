# AROS patch series

This directory is the complete AROS side of the project: with the upstream
base below and these patches, the tree is rebuilt without any fork.

- **Upstream base**: `aros-development-team/AROS` commit
  `4bdb4827f9d4103be334f62381a2b6b618a5a711`
  ("m68kemu: Recognise a new process at the first task's address (#2779)").
- **Upstream-bound consolidation (C4)**: see [`c4/`](c4/README.md), on a
  newer base (`d02e9b6ff6`); X-1 and the bisectable X-2 series.
- **Series**: `0001`-`0071`, applied in name order with `git apply`. Most
  files are plain diffs; their rationale is in the commit text of the
  branch below and, durably, in `AI_context/` (each patch number is cited
  there). `drafts/` holds unapplied drafts.
- **Check**: `experiments/verify-aros-series.sh AROS_GIT_DIR` applies the
  series to the base in a scratch directory and compares the cumulative
  diff with the recorded digest (`m4`, the default; `m3` for
  `0001`-`0067`; `c2` for
  `0001`-`0063`; `m2` for `0001`-`0060`). It needs only a clone that has the base commit.

## Milestone 2 qualified baseline (owner approval 2026-12-21)

| Item | Reference |
|---|---|
| Patches | `0001`-`0060` of this directory, project tag `hostedsmp-m2` |
| Cumulative diff `git diff --full-index BASE RESULT` | sha256 `8503ef0117b95e378d87f0184bfcea43094031350201de4221f8dd9cf578f11d` (70 files) |
| Resulting tree | the same as the fork branch `claude/hosted-smp-m2` at `f2a63386b7` (tag `hostedsmp-m2` in JJDSNT/AROS), git tree `548d86820cac15cb22aa715c90adbffcdb3abf8e` |
| Binaries | bootstrap `2f79f206017d5dac`, SMP kernel `93e2828e44e3e260`, UP kernel `168dfe4b09c7720d`; full digests in `AI_context/evidence/H3/logs/m2-acceptance-final/artifacts-SHA256SUMS`, guest layer in `layer-MANIFEST` there |
| Acceptance | `AI_context/evidence/H3/m2-acceptance-report.md` |

## Gate C2 (consolidation before milestone 3)

| Item | Reference |
|---|---|
| Patches | `0061`-`0063` on top of the M2 baseline |
| Cumulative diff from the base | sha256 `13baa244dd85e90ee11e8d6e3fd52d89f0d6cf71c37e2e89b1f25c6f296f3a5c` (69 files) |
| Resulting tree | fork branch `claude/hosted-smp-c2` at `2c3ff69fe6`, git tree `0d48123c8249e67a63738318cd2d226d292d7df9` |
| Binaries | bootstrap `526605353026ca34`, SMP kernel `813e7de41c427879`, UP kernel `37a5e11fa67cb97b`; full digests in `AI_context/evidence/C2/logs/c2-requalification/artifacts-SHA256SUMS` |
| Report | `AI_context/evidence/C2/c2-report.md` |

## Milestone 3 (every eligible Linux CPU; owner approval 2026-12-21)

| Item | Reference |
|---|---|
| Patches | `0064`-`0067` on top of the C2 baseline, project tag `hostedsmp-m3` |
| Kinds | 0064 platform adaptation (N-CPU bring-up, partial fallback); 0065 contract fix in the hosted port (`krnIPIPortCanServe()`); 0066 platform adaptation (task state changes in supervisor mode, as the native system call); 0067 contract fix in shared code (`core_Switch()` completes the eviction of a task marked while it switched away; the eviction contract of upstream f70ea3aa5e; hosted-tested, native pc by reading only) |
| Cumulative diff from the base | sha256 `0fca4a6c875467be17c35f3a8ff66cae5151f53a41f059756806d655d09d31ce` (70 files) |
| Resulting tree | fork branch `claude/hosted-smp-m3` at `c927d5e812` (tag `hostedsmp-m3` in JJDSNT/AROS), git tree `ddbdadea95c85f61398db8635ca6d5879f61d437` |
| Binaries | bootstrap `38eebbbbccbda5bb`, SMP kernel `58745269782e9e8f`, UP kernel `37a5e11fa67cb97b` (rebuilt from the M3 tree: bit for bit the C2 one); full digests in `AI_context/evidence/M3/logs/m3-requalification/artifacts-SHA256SUMS` |
| Report | `AI_context/evidence/M3/m3-report.md` |

## Milestone 4 (practical use; awaiting the owner's acceptance)

| Item | Reference |
|---|---|
| Patches | `0068`-`0071` on top of the M3 baseline |
| Kinds | 0068 platform adaptation (hosted `KrnGetCPUAttr(KATTR_CPULoad)`, Linux SMP port only); 0069 contract (ABI) fix in shared x86_64 code (the stack-call thunk keeps `%xmm0-7`; upstream latent defect, independent candidate); 0070 platform adaptation (a secondary's slice timer repeats); 0071 platform adaptation (an idle secondary looks for ready work once a tick) |
| Cumulative diff from the base | sha256 `57a0d7cfb3860295d3604144790adf525b74b368efe659c15b399ec1ff2a0677` (72 files) |
| Resulting tree | branch `claude/hosted-smp-m4` at `0468d43a6d` (local, not published), git tree `22c125d5b667be5ac1f5465637bd2bfbe1a54e3d` |
| Binaries | bootstrap `3a65d01e2770e642`, SMP kernel `aa75f1a3193d913a`, UP kernel `37a5e11fa67cb97b` (bit for bit the M3 and C2 one); guest layer `smp-m4` (manifest `6385a4dcbda9f826`); full digests in `AI_context/evidence/M4/logs/artifacts-SHA256SUMS` |
| Report | `AI_context/evidence/M4/m4-report.md` |

The fork branch is a convenience copy; this directory is authoritative.

## Build

Pinned pair `hosted-x86_64/2026-12-12-37ec9a91d0` (see aros-sdk). Two build
directories configured from the patched tree:

    configure --target=linux-x86_64 [--enable-target-variant=smp] \
        --with-aros-toolchain=yes \
        --with-aros-toolchain-install=$PAIR/crosstools --disable-crosstools \
        --with-portssources=$SDK/ports-sources

The UP build (without the variant) gives the bootstrap and the UP kernel;
the SMP build gives the SMP kernel and, with
`experiments/make-smp-layer.sh`, the guest layer. Incremental targets used:
`kernel-link-unix`, `kernel-bootstrap-hosted`, `kernel-unixio`,
`workbench-devs-tap-unix`, `workbench-devs-eth-unix`,
`workbench-network-stacks-arostcp`. Binaries are not bit-reproducible
across hosts; the digests identify the qualified ones.
