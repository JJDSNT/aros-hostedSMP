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
        --h2:online-signal) h2=$2 ;;
        --c-ray:?*) renderer=$(realpath -e -- "$2") ;;
        --scene:?*) scene=$(realpath -e -- "$2") ;;
        --smp-test:?*) smptest=$2 ;;
        --guest-layer:?*) layer=$(realpath -e -- "$2") ;;
        --timer:normal|--timer:strict) timer=$2 ;;
        --program:?*) program=$2 ;;
        *)
            echo "Usage: $0 [--kernel PATH] [--bootstrap PATH] [--exec-smp-one] [--m2] [--smp-test "PATH [ARGS]"] [--guest-layer DIR] [--timer normal|strict] [--program "NAME [ARGS]"] [--h2 online-signal] [--c-ray PATH --scene PATH]" >&2
            exit 2
            ;;
    esac
    shift 2
done
# Hosted SMP from gate C2: the SMP kernel goes online by itself (--h2
# online-signal, kept as the name of that mode); without it the run sets
# AROS_HOSTED_SMP=0 for the one-CPU SMP configuration. The staged H1/H2
# diagnostic modes are gone; harness-m2 keeps them for the M2 binaries.
if [[ -n $h2 && -z $smp ]]; then
    exit 2
fi
if [[ -n $renderer && -z $scene || -z $renderer && -n $scene ]]; then
    exit 2
fi
# Online mode with fewer than two eligible Linux CPUs must fall back to one
# online guest CPU and keep booting (milestone 2 UP fallback criterion).
# Milestone 3: one guest CPU per Linux CPU of the run's affinity mask.
online=""
fallback=""
ncpus=$(python3 -c 'import os; print(len(os.sched_getaffinity(0)))')
if [[ $h2 == online-signal ]]; then
    if (( ncpus < 2 )); then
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
# Milestone 4 applications. AROS_HOSTEDSMP_APP=DIR: DIR/files is copied
# over the guest's root and DIR/startup (AmigaDOS) runs after the checks,
# before the shutdown; results are left in SYS:out for the caller to check.
# AROS_HOSTEDSMP_XSCHED=FILE: x-session.sh drives the X display by FILE's
# schedule (screen captures into the run directory, pointer and keys).
if [[ -n ${AROS_HOSTEDSMP_APP:-} ]]; then
    AROS_HOSTEDSMP_APP=$(realpath -e -- "$AROS_HOSTEDSMP_APP")
    export AROS_HOSTEDSMP_APP
    printf 'app=%s\n' "$AROS_HOSTEDSMP_APP" >> "$run/manifest"
    (cd "$AROS_HOSTEDSMP_APP" && find . -type f -print0 | sort -z | xargs -0 sha256sum) >> "$run/manifest"
fi
if [[ -n ${AROS_HOSTEDSMP_XSCHED:-} ]]; then
    AROS_HOSTEDSMP_XSCHED=$(realpath -e -- "$AROS_HOSTEDSMP_XSCHED")
    AROS_HOSTEDSMP_XSESSION=$project/experiments/x-session.sh
    export AROS_HOSTEDSMP_XSCHED AROS_HOSTEDSMP_XSESSION
    sha256sum "$AROS_HOSTEDSMP_XSCHED" "$AROS_HOSTEDSMP_XSESSION" >> "$run/manifest"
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

unshare -rm$unshare_net --propagation private bash -e -s -- "$pair" "$run" "$kernel" "$bootstrap" "$h1" "$h2" "$renderer" "$scene" "$smp" "$m2" "$online" "$smptest" "$layer" "$timer" "$program" "$ncpus" <<'NAMESPACE'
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
ncpus=${16}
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
negative="expect 2"
if [[ -n $online ]]; then
    printf 'C:h0-up expect-online %s >SYS:out/positive.log\n' "$ncpus" >> S/h0-up
    negative="expect $((ncpus + 1))"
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
        m2_cpus=${AROS_HOSTEDSMP_M2_CPUS:-$ncpus}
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
        timer_cpus=${AROS_HOSTEDSMP_M2_CPUS:-$ncpus}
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
        prog_cpus=${AROS_HOSTEDSMP_M2_CPUS:-$ncpus}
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
if [[ -n ${AROS_HOSTEDSMP_APP:-} ]]; then
    [[ -d $AROS_HOSTEDSMP_APP/files ]] && cp -a "$AROS_HOSTEDSMP_APP/files/." .
    cat "$AROS_HOSTEDSMP_APP/startup" >> S/h0-up
fi
cat >> S/h0-up <<'STARTUP'
Shutdown
STARTUP
status=0
if [[ -n ${AROS_HOSTEDSMP_NETSCRIPT:-} ]]; then
    bash "$AROS_HOSTEDSMP_NETSCRIPT" start "$run" > "$run/net.log" 2>&1
fi
# CPU placement is read from the host, not from the guest's messages: once a
# second while this run's bootstrap is alive (found by its working
# directory, so other runs on the host are never sampled), the CPU list
# each of its threads may run on.
sampler=""
if [[ -n $online ]]; then
    (
        seen=0
        for i in $(seq 1 300); do
            sleep 1
            alive=0
            for p in $(pgrep -x AROSBootstrap || true); do
                [[ $(readlink "/proc/$p/cwd" 2>/dev/null) == "$PWD" ]] || continue
                alive=1
                for t in /proc/$p/task/*; do
                    awk '/^Cpus_allowed_list:/ {print $2}' "$t/status" 2>/dev/null || true
                done
            done
            [[ $alive == 1 ]] && seen=1
            [[ $seen == 1 && $alive == 0 ]] && break
        done | sort -u > "$run/thread-affinity.txt"
    ) &
    sampler=$!
fi
AROS_HOSTED_SMP="$([[ -n $smp && -z $h2 ]] && echo 0)" timeout "${AROS_HOSTEDSMP_TIMEOUT:-$([[ -n $m2 || -n $smptest || -n $timer || -n $program ]] && echo 240s || echo 60s)}" xvfb-run -a ${AROS_HOSTEDSMP_XSCHED:+-s "-screen 0 1280x1024x24"} ${AROS_HOSTEDSMP_XSCHED:+bash "$AROS_HOSTEDSMP_XSESSION" "$run" "$AROS_HOSTEDSMP_XSCHED"} ${AROS_HOSTEDSMP_PRELOAD:+env LD_PRELOAD=$AROS_HOSTEDSMP_PRELOAD} boot/linux/AROSBootstrap \
    > "$run/serial.log" 2>&1 || status=$?
if [[ -n $sampler ]]; then
    wait "$sampler" || true
fi
if [[ -n ${AROS_HOSTEDSMP_NETSCRIPT:-} ]]; then
    bash "$AROS_HOSTEDSMP_NETSCRIPT" stop "$run" >> "$run/net.log" 2>&1 || true
fi
printf '%s\n' "$status" > "$run/exit-status"
NAMESPACE

out="$run/upper/out"
grep -Fx 0 "$run/exit-status"
linux_cpus=($(python3 -c 'import os; print(" ".join(map(str, sorted(os.sched_getaffinity(0)))))'))
if [[ -n $online ]]; then
    # One thread pinned to each Linux CPU of the mask (the boot CPU and one
    # per secondary), as seen from the host
    for ((k = 0; k < ncpus; k++)); do
        grep -Fx "${linux_cpus[k]}" "$run/thread-affinity.txt"
    done
    # Every secondary stopped and was joined at shutdown: no failure report
    if grep -Eq '^\[SMP\] .*(not joined|abandoned|did not stop|shutdown failed)' "$run/serial.log"; then
        exit 1
    fi
elif grep -Eq '^\[SMP\] (guest CPU|CPU [0-9]+ left|boot CPU|secondary vCPU)' "$run/serial.log"; then
    exit 1
fi
# No staged diagnostic is left in the production path
if grep -Eq '\[H[123]\]' "$run/serial.log"; then
    exit 1
fi
expected=1
if [[ -n $online ]]; then
    expected=$ncpus
fi
if [[ -n $fallback ]]; then
    grep -Fx '[SMP] secondary CPU unavailable; continuing with one online CPU' "$run/serial.log"
fi
grep -Fx "count=$expected cpu=0 expected=$expected" "$out/positive.log"
if [[ -n $smp ]]; then
    if [[ -n $online ]]; then
        grep -Fx "[SMP] Exec scheduler active on $expected online CPUs" "$run/serial.log"
        grep -Fx "PASS: tasks pinned to each of the $expected CPUs ran at the same time" "$out/positive.log"
        grep -Fx 'PASS: ordinary CPU 1 tasks preempted and overlapped CPU 0 after DOS startup' "$out/positive.log"
        grep -Fx 'PASS: cross-CPU Wait/Signal completed 256 round trips' "$out/positive.log"
        grep -Fx 'PASS: parked Exec task migrated 64 times between CPUs 0 and 1' "$out/positive.log"
        grep -Fx 'PASS: running Exec task migrated between CPUs 1 and 0' "$out/positive.log"
        grep -Fx 'PASS: CPU 0 removed a running CPU 1 task inside Forbid' "$out/positive.log"
    else
        grep -Fx '[SMP] Exec scheduler affinity active on one online CPU' "$run/serial.log"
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
# No alert or trap the run did not ask for. Before M4 nothing looked:
# every window drawn on the SMP build stopped input.device (stack-call
# defect, AI_context/evidence/M4/stackcall-fp) and the runs still passed.
# SMP-Crash crashes tasks of its own, all named smpcrash.victim, on
# purpose; any other task's alert, or a trap without an alert, counts.
expected_task='$^'
if [[ $smptest == *SMP-Crash* ]]; then
    expected_task='smpcrash[.]victim$'
fi
read -r alerts traps unexpected < <(awk -v ok="$expected_task" '
    /^\[KRN\] Trap signal/ { traps++ }
    /^\[UserAlert\]/ { alerts++; want = 1; next }
    want && /^Task *:/ { if ($0 !~ ok) bad++; want = 0 }
    END { print alerts + 0, traps + 0, bad + (traps > alerts ? traps - alerts : 0) }' "$run/serial.log")
printf 'alerts=%s traps=%s unexpected=%s\n' "$alerts" "$traps" "$unexpected" | tee -a "$run/manifest"
[[ $unexpected == 0 ]]
