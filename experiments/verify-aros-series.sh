#!/usr/bin/env bash
# Rebuild the AROS side from the upstream base and this project's patches,
# and check it against the recorded digest (patches/aros/README.md).
#   verify-aros-series.sh AROS_GIT_DIR [SCRATCH_DIR] [m2|c2|m3|m4]
# The last argument names the baseline (default: m4, the whole series);
# m2 applies 0001-0060 only, c2 0001-0063, m3 0001-0067.
# AROS_GIT_DIR: any AROS clone holding the base commit. Nothing in it is
# changed; the series is applied to an exported copy in SCRATCH_DIR.
set -euo pipefail
src=$1
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
base=4bdb4827f9d4103be334f62381a2b6b618a5a711
case ${3:-m4} in
    m2) last=0060 want=8503ef0117b95e378d87f0184bfcea43094031350201de4221f8dd9cf578f11d ;;
    c2) last=0063 want=13baa244dd85e90ee11e8d6e3fd52d89f0d6cf71c37e2e89b1f25c6f296f3a5c ;;
    m3) last=0067 want=0fca4a6c875467be17c35f3a8ff66cae5151f53a41f059756806d655d09d31ce ;;
    m4) last=0071 want=57a0d7cfb3860295d3604144790adf525b74b368efe659c15b399ec1ff2a0677 ;;
    *) echo "unknown baseline: $3" >&2; exit 2 ;;
esac
work=${2:-$(mktemp -d)}
[[ -z $(ls -A "$work" 2>/dev/null) ]] || { echo "scratch dir not empty: $work" >&2; exit 2; }
mkdir -p "$work"; cd "$work"
git -C "$src" archive "$base" | tar -xf -
git init -q . && git add -Af . && git -c user.name=v -c user.email=v@v commit -qm base
n=0
for p in "$here"/patches/aros/[0-9][0-9][0-9][0-9]-*.patch; do
    [[ $(basename "$p") > "$last-~" ]] && break
    n=$((n + 1))
    git apply --index "$p" || { echo "FAIL: $(basename "$p") does not apply"; exit 1; }
done
got=$(git diff --cached --full-index | sha256sum | cut -d' ' -f1)
echo "patches: $n applied; digest $got"
[[ $got == "$want" ]] && echo "PASS: series reproduces the ${3:-m4} baseline" || { echo "FAIL: digest differs"; exit 1; }
