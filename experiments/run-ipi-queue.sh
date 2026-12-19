#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 AROS_SOURCE" >&2
    exit 2
fi

project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source_tree=$(realpath -e -- "$1")
revision=4bdb4827f9d4103be334f62381a2b6b618a5a711
run=$(mktemp -d /tmp/aros-hostedsmp-h2-queue.XXXXXX)
"$HOME/aros-sdk/tools/disk-check.sh" "$run"
printf 'Run directory: %s\n' "$run"
mkdir -p "$run/rom/kernel" "$run/include/"{aros,exec,proto,utility}

for file in kernel_ipicall.c kernel_ipicall.h; do
    git -C "$source_tree" show "$revision:rom/kernel/$file" > "$run/rom/kernel/$file"
done
for header in aros/config.h exec/execbase.h exec/memory.h exec/types.h proto/exec.h \
    utility/hooks.h kernel_base.h kernel_debug.h kernel_ipiport.h; do
    touch "$run/include/$header"
done

build() {
    cc -D_POSIX_C_SOURCE=200809L -std=c11 -O2 -Wall -Wextra -Werror -pthread "$@" \
        -include "$project/experiments/aros-ipi-test-port.h" \
        -I"$run/include" -I"$run/rom/kernel" \
        "$run/rom/kernel/kernel_ipicall.c" "$project/experiments/aros-ipi-queue.c" \
        -o "$run/ipi-queue"
}

build
timeout 5s "$run/ipi-queue"
(cd "$run" && git apply --whitespace=error "$project/patches/aros/0002-kernel-ipi-target-admission.patch")
build
timeout 5s "$run/ipi-queue"
build -DKRN_IPICALL_ADMISSION
for ((i=0; i<100; i++)); do
    timeout 5s "$run/ipi-queue" --inflight
    timeout 5s "$run/ipi-queue" --full
done > "$run/scenarios.log"
sort "$run/scenarios.log" | uniq -c

# Apply the shared queue hunks without requiring hosted kernel sources in this harness.
(cd "$run" && git apply --whitespace=error --include='rom/kernel/*' \
    "$project/patches/aros/0016-size-hosted-ipi-queues-at-boot.patch")
(cd "$run" && git apply --whitespace=error --include='rom/kernel/*' \
    "$project/patches/aros/0023-share-x86-mask-bits-for-bootstrap-affinity.patch")
(cd "$run" && git apply --whitespace=error --include='rom/kernel/kernel_ipicall.*' \
    "$project/patches/aros/0027-route-hosted-exec-ipis-by-cpu-number.patch")
build -DKRN_IPICALL_ADMISSION
timeout 5s "$run/ipi-queue"
build -DKRN_IPICALL_DYNAMIC -DKRN_IPICALL_ADMISSION -DTEST_SHARED_CPU_MASK
for ((i=0; i<100; i++)); do
    timeout 5s "$run/ipi-queue"
    timeout 5s "$run/ipi-queue" --inflight
    timeout 5s "$run/ipi-queue" --full
done > "$run/dynamic-scenarios.log"
printf 'Dynamic capacity (target CPU 32):\n'
sort "$run/dynamic-scenarios.log" | uniq -c

build -DKRN_IPICALL_DYNAMIC -DKRN_IPICALL_ADMISSION -DTEST_SINGLE_CPU_IPI
for ((i=0; i<100; i++)); do
    timeout 5s "$run/ipi-queue"
    timeout 5s "$run/ipi-queue" --inflight
    timeout 5s "$run/ipi-queue" --full
done > "$run/directed-scenarios.log"
printf 'Direct CPU number (target CPU 256):\n'
sort "$run/directed-scenarios.log" | uniq -c
