#!/usr/bin/env bash
# Build C-Ray (AROS Contrib gfx/c-ray) for Linux hosted AROS x86_64 with
# the pinned pair, from a Contrib git repository at the fixed revision.
#
#   build-c-ray.sh CONTRIB_GIT OUT_DIR [--any-cpu]
#
# The source is exported with git archive (the repository's checkout is
# not touched). Milestone 4 (P2) applies c-ray-aros-cores.patch: this
# revision's getSysCores() returns 1 outside Linux, macOS and Windows,
# and -j is capped at twice that; with the patch it asks sysconf(), which
# AROS posixc answers with the processor count. The patch is a test-side
# build adaptation, recorded as a Contrib candidate, not submitted.
#
# --any-cpu also applies c-ray-aros-anycpu.patch: a new AROS task inherits
# its parent's CPUs and programs start on the boot CPU, so the render
# threads stay there unless the program asks for others. The patch makes
# the program ask (task.resource SetTaskAffinity(TASKAFFINITY_ANY) before
# the threads are created). Milestone 4 measures both builds.
set -euo pipefail
[[ $# -eq 2 || ( $# -eq 3 && $3 == --any-cpu ) ]] ||
    { echo "Usage: $0 CONTRIB_GIT OUT_DIR [--any-cpu]" >&2; exit 2; }
patches=(c-ray-aros-cores.patch)
[[ $# -eq 2 ]] || patches+=(c-ray-aros-anycpu.patch)
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
contrib=$(realpath -e -- "$1")
out=$2
revision=918b13c7488849e71a8d9a8abd5e0e46bb9d521d
sdk="$HOME/aros-sdk"
pair=$(realpath "$sdk/hosted-x86_64/current")
[[ ! -e $out ]] || { echo "$out exists" >&2; exit 2; }
mkdir -p "$out/src"
git -C "$contrib" archive "$revision" gfx/c-ray | tar -x -C "$out/src"
cd "$out/src/gfx/c-ray"
for p in "${patches[@]}"; do
    patch -p1 < "$here/$p"
done
mapfile -t sources < <(awk '
    /^FILES *:=/ { files = 1; next }
    files && /\$\(GENDIR\)/ { exit }
    files && $1 ~ /^src\// { print $1 ".c" }
' mmakefile.src)
test "${#sources[@]}" -gt 0
sed 's/@GIT_SHA1@/93210e5b5a1634c812a52fb43908e0e0a34f19b0/' \
    src/utils/gitsha1.c.in > "$out/gitsha1.c"
"$pair/bin/x86_64-aros-gcc" -std=gnu99 -O2 -ftree-vectorize -DCRAY_TESTING \
    -D_GNU_SOURCE -I src "${sources[@]}" "$out/gitsha1.c" -lpthread -o "$out/c-ray"
cp simple.json "$out/simple.json"
{
    printf 'contrib=%s\npair=%s\n' "$revision" "$pair"
    for p in "${patches[@]}"; do
        printf 'patch %s ' "$p"
        sha256sum < "$here/$p"
    done
    (cd "$out" && sha256sum c-ray simple.json)
} > "$out/manifest"
printf 'C-Ray: %s\n' "$out/c-ray"
