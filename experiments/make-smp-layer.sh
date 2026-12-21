#!/usr/bin/env bash
# Build an immutable guest layer from an SMP-variant build, to be stacked
# over the pinned pair's guest by run-guest-up.sh --guest-layer.
#
#   make-smp-layer.sh BUILD_AROS_DIR LAYER_DIR
#
# BUILD_AROS_DIR is bin/linux-x86_64-smp/AROS of a build made with
# --enable-target-variant=smp. Every module it holds replaces the pair's,
# so libraries, devices, handlers and classes run as SMP builds next to the
# SMP kernel. Developer/ and Prefs/Env-Archive are left out (the pair's
# settings stay), and boot/linux-smp becomes boot/linux so the pair's boot
# path is kept. Modules the build does not make stay the pair's: the
# manifest lists the layer's files so a run can tell which is which.
set -euo pipefail
src=$(realpath -e -- "$1")
layer=$2
[[ -d $src/boot/linux-smp && ! -e $layer ]] || { echo "bad source or layer exists" >&2; exit 2; }
mkdir -p "$layer"
tar -C "$src" --exclude=./Developer --exclude=./Prefs/Env-Archive \
    --exclude='./.gdb*' --exclude=./boot -cf - . | tar -C "$layer" -xf -
mkdir -p "$layer/boot"
cp -a "$src/boot/linux-smp" "$layer/boot/linux"
sed -i 's|boot/linux-smp/|boot/linux/|' "$layer/boot/linux/AROSBootstrap.conf"
(cd "$layer" && find . -type f ! -name MANIFEST -print0 | sort -z | xargs -0 sha256sum) > "$layer/MANIFEST"
chmod -R a-w "$layer"
printf 'layer %s: %s files, manifest sha256 %s\n' "$layer" "$(wc -l < "$layer/MANIFEST")" \
    "$(sha256sum < "$layer/MANIFEST" | cut -c1-16)"
