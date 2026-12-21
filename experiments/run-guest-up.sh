#!/usr/bin/env bash
set -euo pipefail

kernel=""
bootstrap=""
h1=""
h2=""
renderer=""
scene=""
smp=""
m2=""
smptest=""
layer=""
timer=""
program=""
while [[ $# -gt 0 ]]; do
    if [[ $1 == --m2 ]]; then
        m2=1
        shift
        continue
    fi
    if [[ $1 == --exec-smp-one ]]; then
        smp=1
        shift
        continue
    fi
    case "$1:${2-}" in
        --kernel:?*) kernel=$(realpath -e -- "$2") ;;
        --bootstrap:?*) bootstrap=$(realpath -e -- "$2") ;;
        --h1:park|--h1:fail-startup) h1=$2 ;;
        --h2:queue|--h2:signal|--h2:runtime-signal|--h2:online-signal) h2=$2 ;;
        --c-ray:?*) renderer=$(realpath -e -- "$2") ;;
        --scene:?*) scene=$(realpath -e -- "$2") ;;
        --smp-test:?*) smptest=$2 ;;
        --guest-layer:?*) layer=$(realpath -e -- "$2") ;;
        --timer:normal|--timer:strict) timer=$2 ;;
        --program:?*) program=$2 ;;
        *)
            echo "Usage: $0 [--kernel PATH] [--bootstrap PATH] [--exec-smp-one] [--m2] [--smp-test "PATH [ARGS]"] [--guest-layer DIR] [--timer normal|strict] [--program "NAME [ARGS]"] [--h1 park|fail-startup | --h2 queue|signal|runtime-signal|online-signal] [--c-ray PATH --scene PATH]" >&2
            exit 2
            ;;
    esac
    shift 2
done
if [[ -n $h1 && -n $h2$smp ]]; then
    exit 2
fi
if [[ ( $h2 == runtime-signal || $h2 == online-signal ) && -z $smp ]]; then
    exit 2
fi
if [[ -n $renderer && -z $scene || -z $renderer && -n $scene ]]; then
    exit 2
fi
# Online mode with fewer than two eligible Linux CPUs must fall back to one
# online guest CPU and keep booting (milestone 2 UP fallback criterion).
online=""
fallback=""
if [[ $h2 == online-signal ]]; then
    if (( $(python3 -c 'import os; print(len(os.sched_getaffinity(0)))') < 2 )); then
        fallback=1
    else
        online=1
    fi
fi

project=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
sdk="$HOME/aros-sdk"
# The run root must be a registered workspace of the agent running the test.
root=${AROS_HOSTEDSMP_RUN_ROOT:-/tmp/aros-hostedsmp-h0-codex}
registered=${root/#$HOME/\~}
grep -Fq "$root" "$sdk/WORKSPACES.md" || grep -Fq "$registered" "$sdk/WORKSPACES.md"
pair=$(realpath "$sdk/hosted-x86_64/current")
"$sdk/tools/disk-check.sh" "$root"
mkdir -p "$root"
run=$(mktemp -d "$root/up.XXXXXX")
printf 'Run directory: %s\n' "$run"

printf 'pair=%s\nguest_lower=%s/guest\n' "$pair" "$pair" > "$run/manifest"
printf 'h1=%s\n' "${h1:-off}" >> "$run/manifest"
printf 'h2=%s\n' "${h2:-off}" >> "$run/manifest"
printf 'exec_smp_one=%s\n' "${smp:-off}" >> "$run/manifest"
printf 'm2=%s\n' "${m2:-off}" >> "$run/manifest"
printf 'timer=%s\n' "${timer:-off}" >> "$run/manifest"
printf 'program=%s\n' "${program:-off}" >> "$run/manifest"
# Host-side fault injection (experiments/fault-online.c), never in production.
# AROS_HOSTEDSMP_NETSCRIPT: the guest runs in a private network namespace
# of its own user namespace (nothing of the host's network changes), and
# the script is run there as "SCRIPT start RUN" before the boot and
# "SCRIPT stop RUN" after it, to create interfaces and traffic.
unshare_net=""
if [[ -n ${AROS_HOSTEDSMP_NETSCRIPT:-} ]]; then
    AROS_HOSTEDSMP_NETSCRIPT=$(realpath -e -- "$AROS_HOSTEDSMP_NETSCRIPT")
    printf 'netscript=%s sha256=%s\n' "$AROS_HOSTEDSMP_NETSCRIPT" "$(sha256sum < "$AROS_HOSTEDSMP_NETSCRIPT" | cut -d' ' -f1)" >> "$run/manifest"
    export AROS_HOSTEDSMP_NETSCRIPT
    unshare_net=n
fi
if [[ -n ${AROS_HOSTEDSMP_PRELOAD:-} ]]; then
    AROS_HOSTEDSMP_PRELOAD=$(realpath -e -- "$AROS_HOSTEDSMP_PRELOAD")
    printf 'preload=%s fi_read=%s fi_delay_ms=%s\n' "$AROS_HOSTEDSMP_PRELOAD" "${AROS_FI_READ:-}" "${AROS_FI_DELAY_MS:-}" >> "$run/manifest"
    export AROS_HOSTEDSMP_PRELOAD
fi
if [[ -n $program ]]; then
    progsrc="$project/experiments/${program%% *}.c"
    sha256sum "$progsrc" >> "$run/manifest"
    "$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror "$progsrc" -o "$run/program"
fi
printf 'smp_test=%s\n' "${smptest:-off}" >> "$run/manifest"
if [[ -n $layer ]]; then
    printf 'guest_layer=%s manifest_sha256=%s\n' "$layer" "$(sha256sum < "$layer/MANIFEST" | cut -d' ' -f1)" >> "$run/manifest"
fi
if [[ -n $smptest ]]; then
    smpbin=$(realpath -e -- "${smptest%% *}")
    sha256sum "$smpbin" >> "$run/manifest"
    cp "$smpbin" "$run/smp-test"
fi
uname -srmo >> "$run/manifest"
getconf GNU_LIBC_VERSION >> "$run/manifest"
"$pair/bin/x86_64-aros-gcc" -dumpfullversion >> "$run/manifest"
sha256sum "$pair/guest/boot/linux/"{AROSBootstrap,kernel} \
    "$project/experiments/"{guest-up,guest-context,guest-m2,guest-timer}.c >> "$run/manifest"
if [[ -n $kernel ]]; then
    printf 'kernel_override=%s\n' "$kernel" >> "$run/manifest"
    sha256sum "$kernel" >> "$run/manifest"
fi
if [[ -n $bootstrap ]]; then
    printf 'bootstrap_override=%s\n' "$bootstrap" >> "$run/manifest"
    sha256sum "$bootstrap" >> "$run/manifest"
fi
if [[ -n $renderer ]]; then
    sha256sum "$renderer" "$scene" >> "$run/manifest"
fi

"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-up.c" -o "$run/h0-up"
"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-context.c" -o "$run/h3-context"
"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-m2.c" -o "$run/m2"
"$pair/bin/x86_64-aros-gcc" -std=gnu11 -O2 -Wall -Wextra -Werror \
    "$project/experiments/guest-timer.c" -o "$run/timer"
mkdir "$run/"{upper,work,guest}
# Overlayfs creates a private work subdirectory with mode 000.
trap 'chmod u+rwx "$run/work/work" 2>/dev/null || true' EXIT

unshare -rm$unshare_net --propagation private bash -e -s -- "$pair" "$run" "$kernel" "$bootstrap" "$h1" "$h2" "$renderer" "$scene" "$smp" "$m2" "$online" "$smptest" "$layer" "$timer" "$program" <<'NAMESPACE'
pair=$1
run=$2
kernel=$3
bootstrap=$4
h1=$5
h2=$6
renderer=$7
scene=$8
smp=$9
m2=${10}
online=${11}
smptest=${12}
layer=${13}
timer=${14}
program=${15}
mount -t overlay overlay \
    -o "lowerdir=${layer:+$layer:}$pair/guest,upperdir=$run/upper,workdir=$run/work" "$run/guest"
printf 'storage=overlayfs\n' >> "$run/manifest"
cd "$run/guest"
if [[ -n $kernel ]]; then
    cp "$kernel" boot/linux/kernel
fi
if [[ -n $bootstrap ]]; then
    cp "$bootstrap" boot/linux/AROSBootstrap
fi
cp "$run/"{h0-up,h3-context,m2,timer} C/
mkdir out
if [[ -n $renderer ]]; then
    cp "$renderer" C/c-ray
    cp "$scene" out/render-scene.json
    mkdir out/render-one out/render-two
fi
cat > S/User-Startup <<'STARTUP'
Run >NIL: Execute S:h0-up
STARTUP
cat > S/h0-up <<'STARTUP'
FailAt 21
Version >SYS:out/version.log
STARTUP
negative=expect-two
if [[ -n $online ]]; then
    printf 'C:h0-up expect-online-two >SYS:out/positive.log\n' >> S/h0-up
    negative=expect-three
elif [[ $h2 == runtime-signal ]]; then
    printf 'C:h0-up expect-runtime-ipi >SYS:out/positive.log\n' >> S/h0-up
else
    printf 'C:h0-up%s >SYS:out/positive.log\n' "${smp:+ expect-smp-one}" >> S/h0-up
fi
cat >> S/h0-up <<'STARTUP'
If NOT WARN
    Echo >SYS:out/positive-status.log accepted
EndIf
STARTUP
printf 'C:h0-up %s >SYS:out/negative.log\n' "$negative" >> S/h0-up
cat >> S/h0-up <<'STARTUP'
If FAIL
    Echo >SYS:out/negative-status.log rejected
EndIf
C:h3-context >SYS:out/context.log
If NOT WARN
    Echo >SYS:out/context-status.log accepted
EndIf
STARTUP
if [[ -n $m2 ]]; then
    m2_cpus=1
    if [[ -n $online ]]; then
        m2_cpus=${AROS_HOSTEDSMP_M2_CPUS:-2}
    fi
    printf 'C:m2 expect-cpus %s >SYS:out/m2.log\n' "$m2_cpus" >> S/h0-up
    cat >> S/h0-up <<'STARTUP'
If NOT WARN
    Echo >SYS:out/m2-status.log accepted
EndIf
STARTUP
fi
if [[ -n $timer ]]; then
    timer_cpus=1
    if [[ -n $online ]]; then
        timer_cpus=${AROS_HOSTEDSMP_M2_CPUS:-2}
    fi
    printf 'C:timer expect-cpus %s %s >SYS:out/timer.log\n' "$timer_cpus" "$([[ $timer == strict ]] && echo strict)" >> S/h0-up
    cat >> S/h0-up <<'STARTUP'
If NOT WARN
    Echo >SYS:out/timer-status.log accepted
EndIf
STARTUP
fi
if [[ -n $program ]]; then
    prog_cpus=1
    if [[ -n $online ]]; then
        prog_cpus=${AROS_HOSTEDSMP_M2_CPUS:-2}
    fi
    progargs=""
    [[ $program == *" "* ]] && progargs=${program#* }
    cp "$run/program" C/program
    printf 'C:program expect-cpus %s %s >SYS:out/program.log\n' "$prog_cpus" "$progargs" >> S/h0-up
    cat >> S/h0-up <<'STARTUP'
If NOT WARN
    Echo >SYS:out/program-status.log accepted
EndIf
STARTUP
fi
if [[ -n $smptest ]]; then
    smpname=$(basename -- "${smptest%% *}")
    smpargs=""
    [[ $smptest == *" "* ]] && smpargs=${smptest#* }
    cp "$run/smp-test" "C/$smpname"
    printf 'C:%s %s >SYS:out/smp-test.log\n' "$smpname" "$smpargs" >> S/h0-up
    cat >> S/h0-up <<'STARTUP'
If FAIL
    Echo >SYS:out/smp-test-status.log fail
Else
    If ERROR
        Echo >SYS:out/smp-test-status.log error
    Else
        If WARN
            Echo >SYS:out/smp-test-status.log warn
        Else
            Echo >SYS:out/smp-test-status.log ok
        EndIf
    EndIf
EndIf
STARTUP
fi
if [[ -n $renderer ]]; then
    cat >> S/h0-up <<'STARTUP'
C:c-ray SYS:out/render-scene.json -j 1 -s 16 -d 128x128 -t 32x32 -c 0 -o SYS:out/render-one/sphere.png >SYS:out/render-one.log
If NOT WARN
    Echo >SYS:out/render-one-status.log accepted
EndIf
C:c-ray SYS:out/render-scene.json -j 2 -s 16 -d 128x128 -t 32x32 -c 0 -o SYS:out/render-two/sphere.png >SYS:out/render-two.log
If NOT WARN
    Echo >SYS:out/render-two-status.log accepted
EndIf
STARTUP
fi
cat >> S/h0-up <<'STARTUP'
Shutdown
STARTUP
status=0
if [[ -n ${AROS_HOSTEDSMP_NETSCRIPT:-} ]]; then
    bash "$AROS_HOSTEDSMP_NETSCRIPT" start "$run" > "$run/net.log" 2>&1
fi
AROS_HOSTED_H1="$h1" AROS_HOSTED_H2="$h2" timeout "${AROS_HOSTEDSMP_TIMEOUT:-$([[ -n $m2 || -n $smptest || -n $timer || -n $program ]] && echo 240s || echo 60s)}" xvfb-run -a ${AROS_HOSTEDSMP_PRELOAD:+env LD_PRELOAD=$AROS_HOSTEDSMP_PRELOAD} boot/linux/AROSBootstrap \
    > "$run/serial.log" 2>&1 || status=$?
if [[ -n ${AROS_HOSTEDSMP_NETSCRIPT:-} ]]; then
    bash "$AROS_HOSTEDSMP_NETSCRIPT" stop "$run" >> "$run/net.log" 2>&1 || true
fi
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
    expected_host_cpu=$(python3 -c 'import os; cpus = sorted(os.sched_getaffinity(0)); print(cpus[min(1, len(cpus) - 1)])')
    grep -Fx "[SMP] secondary guest CPU 1 pinned to Linux CPU $expected_host_cpu" "$run/serial.log"
    topology=$(grep -E '^\[SMP\] available host logical CPUs=[1-9][0-9]*$' "$run/serial.log")
    printf '%s\n' "$topology"
    eligible=${topology##*=}
    capacity=$((eligible < 2 ? 2 : eligible))
    if [[ $h2 == online-signal ]]; then
        capacity=2
    fi
    grep -Fx "[H2] shared IPI queue capacity=$capacity" "$run/serial.log"
    grep -Fx '[H2] shared IPI queue: synchronous round trip cpu=0 -> cpu=1 -> cpu=0' "$run/serial.log"
    if [[ $h2 == runtime-signal ]]; then
        grep -Fx '[SMP] post-bootstrap directed IPI round trip completed' "$run/serial.log"
    elif [[ -n $online ]]; then
        grep -Fx '[SMP] secondary left the scheduler before shutdown' "$run/serial.log"
    elif [[ -n $fallback ]]; then
        if grep -Fxq '[SMP] secondary left the scheduler before shutdown' "$run/serial.log"; then
            exit 1
        fi
    else
        grep -Fx '[H2] shared IPI queue: synchronous call rejected after close' "$run/serial.log"
    fi
    grep -Fx '[H3] directed IPI cancellation dropped only the matching request' "$run/serial.log"
    grep -Fx '[H3] reschedule IPI marked only the selected secondary CPU' "$run/serial.log"
    grep -Fx '[H3] kernel supervisor depth verified on both CPUs' "$run/serial.log"
    if [[ -z $smp ]]; then
        grep -Fx '[H3] Exec syscall uses the boot CPU alternate stack' "$run/serial.log"
    fi
    grep -Fx '[H3] Exec dispatch uses the host thread CPU clock' "$run/serial.log"
    grep -Fx '[H3] x86 spinlock atomics verified across both CPUs' "$run/serial.log"
    grep -Fx '[H3] shared kernel spinlock APIs enforced cross-CPU exclusion' "$run/serial.log"
    grep -Fx '[H3] secondary entered its Exec bootstrap outside the IPI handler' "$run/serial.log"
    grep -Fx '[H3] bootstrap affinity selected guest CPU 1 and excluded CPU 0' "$run/serial.log"
    grep -Fx '[H3] kernel CPU-mask API passed bootstrap and selector checks' "$run/serial.log"
    grep -Fx '[H3] secondary bootstrap used its ETask-owned CPU mask' "$run/serial.log"
    grep -Fx '[H3] secondary called CPU 0 from its Exec bootstrap stack' "$run/serial.log"
    grep -Fx '[H3] secondary bootstrap owned its write spinlock' "$run/serial.log"
    grep -Fx '[H3] bootstrap handoff preserved the bidirectional IPI endpoint' "$run/serial.log"
    grep -Fx '[H3] secondary bootstrap ran on its Exec stack; boot CPU state preserved' "$run/serial.log"
    grep -Fx '[H3] shared x86 scheduler dispatched an Exec task on CPU 0' "$run/serial.log"
    if [[ $h2 == *signal ]]; then
        grep -Fx '[H2] directed IPIs ran on both alternate stacks' "$run/serial.log"
        grep -Fx '[H3] reschedule signal captured the secondary Exec task context' "$run/serial.log"
        grep -Fx '[H3] IPI return deferred a forbidden switch and preserved the frame' "$run/serial.log"
    elif grep -Fxq '[H3] reschedule signal captured the secondary Exec task context' "$run/serial.log"; then
        exit 1
    fi
    grep -Fx '[H1] cpu=1 joined; alternate stack released' "$run/serial.log"
elif [[ $h1 == park ]]; then
    grep -Fx '[H1] local cpu=1 supervisor=0' "$run/serial.log"
    grep -Fx '[H1] cpu=1 parked; host errno and signal mask checked' "$run/serial.log"
    grep -Fx '[H1] cpu=1 joined; alternate stack released' "$run/serial.log"
elif grep -Eq '\[H[12]\]' "$run/serial.log"; then
    exit 1
fi
expected=1
if [[ -n $online ]]; then
    expected=2
fi
if [[ -n $fallback ]]; then
    grep -Fx '[SMP] secondary CPU unavailable; continuing with one online CPU' "$run/serial.log"
fi
grep -Fx "count=$expected cpu=0 expected=$expected" "$out/positive.log"
if [[ -n $smp ]]; then
    if [[ -n $h2 ]]; then
        grep -Fx '[SMP] CPU 0 observed the CPU 1 bootstrap on TaskRunning and verified its removal' "$run/serial.log"
        grep -Fx '[SMP] kernel CPU queries tracked secondary admission and withdrawal' "$run/serial.log"
        grep -Fx '[SMP] enabling guest interrupts kept host device signals blocked on CPU 1' "$run/serial.log"
        if [[ $h2 == *signal ]]; then
            grep -Fx '[SMP] CPU 1 thread timer expired its Exec quantum' "$run/serial.log"
            grep -Fx '[SMP] CPU 1 preempted both bootstrap tasks and resumed the first context' "$run/serial.log"
            if (( eligible > 1 )); then
                grep -Fx '[SMP] CPU 0 and CPU 1 bootstrap tasks overlapped on distinct Linux CPUs' "$run/serial.log"
                expected_boot_cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
                grep -Fx "[SMP] overlap placement Linux CPUs $expected_boot_cpu and $expected_host_cpu; boot affinity restored" "$run/serial.log"
            elif grep -Fxq '[SMP] CPU 0 and CPU 1 bootstrap tasks overlapped on distinct Linux CPUs' "$run/serial.log"; then
                exit 1
            fi
        elif grep -Fxq '[SMP] CPU 1 thread timer expired its Exec quantum' "$run/serial.log"; then
            exit 1
        fi
    fi
    if [[ -n $online ]]; then
        grep -Fx '[SMP] Exec scheduler active on two online CPUs' "$run/serial.log"
        grep -Fx 'PASS: ordinary CPU 1 tasks preempted and overlapped CPU 0 after DOS startup' "$out/positive.log"
        grep -Fx 'PASS: cross-CPU Wait/Signal completed 256 round trips' "$out/positive.log"
        grep -Fx 'PASS: parked Exec task migrated 64 times between CPUs 0 and 1' "$out/positive.log"
        grep -Fx 'PASS: running Exec task migrated between CPUs 1 and 0' "$out/positive.log"
        grep -Fx 'PASS: CPU 0 removed a running CPU 1 task inside Forbid' "$out/positive.log"
        expected_boot_cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
        grep -Fx "[SMP] online placement Linux CPUs $expected_boot_cpu and $expected_host_cpu" "$run/serial.log"
    else
        grep -Fx '[SMP] Exec scheduler affinity active on one online CPU' "$run/serial.log"
    fi
    grep -Fx '[SMP] Exec context switch uses the boot CPU alternate stack' "$run/serial.log"
    if grep -Fxq '[H3] shared x86 scheduler returned to hosted idle' "$run/serial.log"; then
        grep -Fx '[SMP] hosted idle has no current Exec task' "$run/serial.log"
    fi
    grep -Fx 'PASS: Exec SMP affinity accepted CPU 0 and rejected offline CPUs' "$out/positive.log"
else
    grep -Fx 'PASS: CPU affinity allocation is disabled after startup' "$out/positive.log"
    grep -Fx 'PASS: spinlock operations remain inert after startup' "$out/positive.log"
fi
grep -E "^processor.resource count=$expected, cpu 0 load=[0-9]+$" "$out/positive.log"
grep -Fx 'PASS: guest CPU query and DOS Delay' "$out/positive.log"
grep -Fx accepted "$out/positive-status.log"
grep -Fx "count=$expected cpu=0 expected=$((expected + 1))" "$out/negative.log"
grep -Fx rejected "$out/negative-status.log"
grep -Fx 'Exec preemption, XMM15 and errno: worker A=1 worker B=1' "$out/context.log"
grep -Fx accepted "$out/context-status.log"
if [[ -n $smptest ]]; then
    printf 'smp-test status: %s\n' "$(cat "$out/smp-test-status.log" 2>/dev/null || echo missing)"
    grep -Fx ok "$out/smp-test-status.log"
fi
if [[ -n $program ]]; then
    cat "$out/program.log"
    grep -Eq '^[a-z0-9]+: failures=0$' "$out/program.log"
    grep -Fx accepted "$out/program-status.log"
    if grep -q '^FAIL' "$out/program.log"; then
        exit 1
    fi
fi
if [[ -n $timer ]]; then
    cat "$out/timer.log"
    grep -Fx 'timer: failures=0' "$out/timer.log"
    grep -Fx accepted "$out/timer-status.log"
    if grep -q '^FAIL' "$out/timer.log"; then
        exit 1
    fi
fi
if [[ -n $m2 ]]; then
    cat "$out/m2.log"
    grep -Fx 'm2: failures=0' "$out/m2.log"
    grep -Fx accepted "$out/m2-status.log"
    if grep -q '^FAIL' "$out/m2.log"; then
        exit 1
    fi
fi
if [[ -n $renderer ]]; then
    for variant in render-one render-two; do
        grep -Fx accepted "$out/$variant-status.log"
        sha256sum "$out/$variant/sphere.png"
    done
    python3 - "$out" <<'PY'
from pathlib import Path
import re
import struct
import sys
import zlib

out = Path(sys.argv[1])
frames = []
for count, variant in enumerate(("render-one", "render-two"), start=1):
    log = re.sub(rb"\x1b\[[0-9;]*m", b"", (out / f"{variant}.log").read_bytes())
    if not re.search(rb"Rendering with " + str(count).encode() + rb" local threads?\.", log):
        sys.exit(f"C-Ray did not report {count} local worker(s)")

    png = (out / variant / "sphere.png").read_bytes()
    if png[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit(f"{variant}: missing PNG signature")

    offset = 8
    idat = []
    dimensions = None
    ended = False
    while offset + 12 <= len(png):
        size, kind = struct.unpack_from(">I4s", png, offset)
        data = png[offset + 8 : offset + 8 + size]
        offset += size + 12
        if kind == b"IHDR":
            dimensions = struct.unpack_from(">II", data)
        elif kind == b"IDAT":
            idat.append(data)
        elif kind == b"IEND":
            ended = True
            break
    if dimensions != (128, 128) or not idat or not ended:
        sys.exit(f"{variant}: incomplete or unexpected image")
    frames.append(zlib.decompress(b"".join(idat)))

if frames[0] != frames[1]:
    sys.exit("C-Ray worker counts produced different PNG image data")
print("C-Ray: one and two local workers produced matching 128x128 PNG image data")
PY
fi
