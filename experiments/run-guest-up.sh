#!/usr/bin/env bash
set -euo pipefail

kernel=""
bootstrap=""
h1=""
h2=""
while [[ $# -gt 0 ]]; do
    case "$1:${2-}" in
        --kernel:?*) kernel=$(realpath -e -- "$2") ;;
        --bootstrap:?*) bootstrap=$(realpath -e -- "$2") ;;
        --h1:park|--h1:fail-startup) h1=$2 ;;
        --h2:queue|--h2:signal) h2=$2 ;;
        *)
            echo "Usage: $0 [--kernel PATH] [--bootstrap PATH] [--h1 park|fail-startup | --h2 queue|signal]" >&2
            exit 2
            ;;
    esac
    shift 2
done
if [[ -n $h1 && -n $h2 ]]; then
    exit 2
fi

project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
sdk="$HOME/aros-sdk"
root=/tmp/aros-hostedsmp-h0-codex
grep -Fq "| codex | $root |" "$sdk/WORKSPACES.md"
pair=$(realpath "$sdk/hosted-x86_64/current")
"$sdk/tools/disk-check.sh" "$root"
mkdir -p "$root"
run=$(mktemp -d "$root/up.XXXXXX")
printf 'Run directory: %s\n' "$run"

printf 'pair=%s\nguest_lower=%s/guest\n' "$pair" "$pair" > "$run/manifest"
printf 'h1=%s\n' "${h1:-off}" >> "$run/manifest"
printf 'h2=%s\n' "${h2:-off}" >> "$run/manifest"
uname -srmo >> "$run/manifest"
getconf GNU_LIBC_VERSION >> "$run/manifest"
"$pair/bin/x86_64-aros-gcc" -dumpfullversion >> "$run/manifest"
sha256sum "$pair/guest/boot/linux/"{AROSBootstrap,kernel} \
    "$project/experiments/"{guest-up,guest-context}.c >> "$run/manifest"
if [[ -n $kernel ]]; then
    printf 'kernel_override=%s\n' "$kernel" >> "$run/manifest"
    sha256sum "$kernel" >> "$run/manifest"
fi
if [[ -n $bootstrap ]]; then
    printf 'bootstrap_override=%s\n' "$bootstrap" >> "$run/manifest"
    sha256sum "$bootstrap" >> "$run/manifest"
fi

"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-up.c" -o "$run/h0-up"
"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-context.c" -o "$run/h3-context"
mkdir "$run/"{upper,work,guest}
# Overlayfs creates a private work subdirectory with mode 000.
trap 'chmod u+rwx "$run/work/work" 2>/dev/null || true' EXIT

unshare -rm --propagation private bash -e -s -- "$pair" "$run" "$kernel" "$bootstrap" "$h1" "$h2" <<'NAMESPACE'
pair=$1
run=$2
kernel=$3
bootstrap=$4
h1=$5
h2=$6
mount -t overlay overlay \
    -o "lowerdir=$pair/guest,upperdir=$run/upper,workdir=$run/work" "$run/guest"
printf 'storage=overlayfs\n' >> "$run/manifest"
cd "$run/guest"
if [[ -n $kernel ]]; then
    cp "$kernel" boot/linux/kernel
fi
if [[ -n $bootstrap ]]; then
    cp "$bootstrap" boot/linux/AROSBootstrap
fi
cp "$run/"{h0-up,h3-context} C/
mkdir out
cat > S/User-Startup <<'STARTUP'
Run >NIL: Execute S:h0-up
STARTUP
cat > S/h0-up <<'STARTUP'
FailAt 21
Version >SYS:out/version.log
C:h0-up >SYS:out/positive.log
If NOT WARN
    Echo >SYS:out/positive-status.log accepted
EndIf
C:h0-up expect-two >SYS:out/negative.log
If FAIL
    Echo >SYS:out/negative-status.log rejected
EndIf
C:h3-context >SYS:out/context.log
If NOT WARN
    Echo >SYS:out/context-status.log accepted
EndIf
Shutdown
STARTUP
status=0
AROS_HOSTED_H1="$h1" AROS_HOSTED_H2="$h2" timeout 60s xvfb-run -a boot/linux/AROSBootstrap \
    > "$run/serial.log" 2>&1 || status=$?
printf '%s\n' "$status" > "$run/exit-status"
NAMESPACE

out="$run/upper/out"
if [[ $h1 == fail-startup ]]; then
    grep -Fx 1 "$run/exit-status"
    grep -Fx '[H1] injected startup failure; cpu=1 joined without publishing readiness' "$run/serial.log"
    grep -Fx '[H1] experimental startup failed' "$run/serial.log"
    if [[ -e "$out/positive.log" ]] || grep -Fq 'cpu=1 parked' "$run/serial.log"; then
        exit 1
    fi
    exit 0
fi

grep -Fx 0 "$run/exit-status"
if [[ -n $h2 ]]; then
    grep -E '^\[SMP\] available host logical CPUs=[1-9][0-9]*$' "$run/serial.log"
    grep -Fx '[H2] shared IPI queue: synchronous round trip cpu=0 -> cpu=1 -> cpu=0' "$run/serial.log"
    grep -Fx '[H2] shared IPI queue: synchronous call rejected after close' "$run/serial.log"
    grep -Fx '[H3] kernel supervisor depth verified on both CPUs' "$run/serial.log"
    grep -Fx '[H3] Exec syscall uses the boot CPU alternate stack' "$run/serial.log"
    grep -Fx '[H3] Exec dispatch uses the host thread CPU clock' "$run/serial.log"
    grep -Fx '[H3] x86 spinlock atomics verified across both CPUs' "$run/serial.log"
    if [[ $h2 == signal ]]; then
        grep -Fx '[H2] directed IPIs ran on both alternate stacks' "$run/serial.log"
    fi
    grep -Fx '[H1] cpu=1 joined; alternate stack released' "$run/serial.log"
elif [[ $h1 == park ]]; then
    grep -Fx '[H1] local cpu=1 supervisor=0' "$run/serial.log"
    grep -Fx '[H1] cpu=1 parked; host errno and signal mask checked' "$run/serial.log"
    grep -Fx '[H1] cpu=1 joined; alternate stack released' "$run/serial.log"
elif grep -Eq '\[H[12]\]' "$run/serial.log"; then
    exit 1
fi
grep -Fx 'count=1 cpu=0 expected=1' "$out/positive.log"
grep -Fx 'PASS: guest CPU query and DOS Delay' "$out/positive.log"
grep -Fx accepted "$out/positive-status.log"
grep -Fx 'count=1 cpu=0 expected=2' "$out/negative.log"
grep -Fx rejected "$out/negative-status.log"
grep -Fx 'Exec preemption, XMM15 and errno: worker A=1 worker B=1' "$out/context.log"
grep -Fx accepted "$out/context-status.log"
