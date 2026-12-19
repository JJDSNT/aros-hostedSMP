#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 CONTRIB_SOURCE" >&2
    exit 2
fi

root=/tmp/aros-hostedsmp-h0-codex
sdk="$HOME/aros-sdk"
source_tree=$(realpath -e -- "$1")
revision=918b13c7488849e71a8d9a8abd5e0e46bb9d521d
grep -Fq "| codex | $root |" "$sdk/WORKSPACES.md"
test "$(git -C "$source_tree" rev-parse HEAD)" = "$revision"
"$sdk/tools/disk-check.sh" "$root"
pair=$(realpath "$sdk/hosted-x86_64/current")
build=$(mktemp -d "$root/c-ray-build.XXXXXX")
printf 'Build directory: %s\n' "$build"
printf 'contrib=%s\npair=%s\n' "$revision" "$pair" > "$build/manifest"

cd "$source_tree/gfx/c-ray"
mapfile -t sources < <(awk '
    /^FILES *:=/ { files = 1; next }
    files && /\$\(GENDIR\)/ { exit }
    files && $1 ~ /^src\// { print $1 ".c" }
' mmakefile.src)
test "${#sources[@]}" -gt 0
sed 's/@GIT_SHA1@/93210e5b5a1634c812a52fb43908e0e0a34f19b0/' \
    src/utils/gitsha1.c.in > "$build/gitsha1.c"
"$pair/bin/x86_64-aros-gcc" -std=gnu99 -O2 -ftree-vectorize -DCRAY_TESTING \
    -D_GNU_SOURCE -I src "${sources[@]}" "$build/gitsha1.c" -lpthread -o "$build/c-ray"
sha256sum "$build/c-ray" simple.json >> "$build/manifest"
