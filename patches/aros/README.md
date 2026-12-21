# AROS patch series

This directory is the complete AROS side of the project: with the upstream
base below and these patches, the tree is rebuilt without any fork.

- **Upstream base**: `aros-development-team/AROS` commit
  `4bdb4827f9d4103be334f62381a2b6b618a5a711`
  ("m68kemu: Recognise a new process at the first task's address (#2779)").
- **Series**: `0001`-`0060`, applied in name order with `git apply`. Most
  files are plain diffs; their rationale is in the commit text of the
  branch below and, durably, in `AI_context/` (each patch number is cited
  there). `drafts/` holds unapplied drafts.
- **Check**: `experiments/verify-aros-series.sh AROS_GIT_DIR` applies the
  series to the base in a scratch directory and compares the cumulative
  diff with the recorded digest. It needs only a clone that has the base
  commit.

## Milestone 2 qualified baseline (owner approval 2026-12-21)

| Item | Reference |
|---|---|
| Patches | `0001`-`0060` of this directory, project tag `hostedsmp-m2` |
| Cumulative diff `git diff --full-index BASE RESULT` | sha256 `8503ef0117b95e378d87f0184bfcea43094031350201de4221f8dd9cf578f11d` (70 files) |
| Resulting tree | the same as the fork branch `claude/hosted-smp-m2` at `f2a63386b7` (tag `hostedsmp-m2` in JJDSNT/AROS), git tree `548d86820cac15cb22aa715c90adbffcdb3abf8e` |
| Binaries | bootstrap `2f79f206017d5dac`, SMP kernel `93e2828e44e3e260`, UP kernel `168dfe4b09c7720d`; full digests in `AI_context/evidence/H3/logs/m2-acceptance-final/artifacts-SHA256SUMS`, guest layer in `layer-MANIFEST` there |
| Acceptance | `AI_context/evidence/H3/m2-acceptance-report.md` |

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
