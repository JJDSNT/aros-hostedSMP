#!/usr/bin/env bash
# Rebuild the AROS side from the upstream base and this project's patches,
# and check it against the recorded digest (patches/aros/README.md).
#   verify-aros-series.sh AROS_GIT_DIR [SCRATCH_DIR]
# AROS_GIT_DIR: any AROS clone holding the base commit. Nothing in it is
# changed; the series is applied to an exported copy in SCRATCH_DIR.
set -euo pipefail
src=$1
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
base=4bdb4827f9d4103be334f62381a2b6b618a5a711
want=8503ef0117b95e378d87f0184bfcea43094031350201de4221f8dd9cf578f11d
work=${2:-$(mktemp -d)}
[[ -z $(ls -A "$work" 2>/dev/null) ]] || { echo "scratch dir not empty: $work" >&2; exit 2; }
mkdir -p "$work"; cd "$work"
git -C "$src" archive "$base" | tar -xf -
git init -q . && git add -Af . && git -c user.name=v -c user.email=v@v commit -qm base
for p in "$here"/patches/aros/[0-9][0-9][0-9][0-9]-*.patch; do
    git apply --index "$p" || { echo "FAIL: $(basename "$p") does not apply"; exit 1; }
done
got=$(git diff --cached --full-index | sha256sum | cut -d' ' -f1)
echo "patches: $(ls "$here"/patches/aros/[0-9][0-9][0-9][0-9]-*.patch | wc -l) applied; digest $got"
[[ $got == "$want" ]] && echo "PASS: series reproduces the M2 baseline" || { echo "FAIL: digest differs"; exit 1; }
