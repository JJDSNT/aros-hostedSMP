#!/usr/bin/env bash
# Boot the guest-up checks repeatedly and, when a boot stops making
# progress, take the stacks of every vCPU thread with gdb before the
# timeout ends it. Diagnostic only: it preloads ptracer.so (built from
# AI_context/evidence/M3/softint-deadlock/ptracer.c) so that gdb may attach
# under Yama ptrace_scope=1.
#
#   catch-hang.sh --bootstrap P --kernel P --guest-layer D --ptracer SO
#                 --out DIR [--boots N] [--stall S]
#
# Run it under taskset to choose the CPUs (one run per CPU set at a time).
# A boot counts as stalled when its serial log and positive.log have not
# grown for S seconds (default 25) before positive.log reached the
# every-CPU PASS line. It stops at the first stall.
set -uo pipefail
boots=20 stall=25
while [[ $# -gt 0 ]]; do
    case "$1" in
        --bootstrap) bootstrap=$2 ;; --kernel) kernel=$2 ;; --guest-layer) layer=$2 ;;
        --ptracer) ptracer=$2 ;; --out) out=$2 ;; --boots) boots=$2 ;; --stall) stall=$2 ;;
        *) echo "unknown argument $1" >&2; exit 2 ;;
    esac
    shift 2
done
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mine=$(python3 -c 'import os; print(",".join(map(str, sorted(os.sched_getaffinity(0)))))')
mkdir -p "$out"
for ((b = 1; b <= boots; b++)); do
    log=$(mktemp)
    AROS_HOSTEDSMP_PRELOAD=$ptracer bash "$here/run-guest-up.sh" --bootstrap "$bootstrap" --kernel "$kernel" \
        --exec-smp-one --h2 online-signal --guest-layer "$layer" > "$log" 2>&1 &
    job=$!
    run=""
    for t in $(seq 300); do run=$(sed -n 's/^Run directory: //p' "$log"); [[ -n $run ]] && break; sleep 0.1; done
    last="" same=0 verdict=done
    while kill -0 $job 2>/dev/null; do
        sleep 1
        pos=$run/upper/out/positive.log
        grep -q 'tasks pinned to each of' "$pos" 2>/dev/null && { verdict=passed-every; continue; }
        grep -q 'Exec scheduler active on' "$run/serial.log" 2>/dev/null || continue
        now="$(stat -c %s "$run/serial.log" "$pos" 2>/dev/null | tr '\n' ' ')"
        if [[ $now == "$last" ]]; then same=$((same + 1)); else same=0; last=$now; fi
        if (( same >= stall )); then
            # The AROSBootstrap of this CPU set: its boot thread is pinned
            # to the set's first CPU (or still has the whole set)
            pid=""
            for p in $(pgrep -x AROSBootstrap); do
                aff=$(taskset -cp "$p" 2>/dev/null | sed 's/.*: //')
                [[ $aff == "$mine" || $aff == "${mine%%,*}" ]] && pid=$p
            done
            echo "boot $b stalled: run=$run pid=$pid" | tee -a "$out/summary.txt"
            if [[ -n $pid ]]; then
                cmds=(-batch -ex "set pagination off" -ex "info threads")
                n=$(ls /proc/$pid/task | wc -l)
                for ((i = 1; i <= n; i++)); do
                    cmds+=(-ex "thread $i" -ex "info registers rip rsp rbp rdi rsi r12 r13 r14 r15 rbx" -ex "x/64gx \$rsp" -ex "dump binary memory $out/stack-boot$b-t$i.bin \$rsp \$rsp+16384")
                done
                timeout 60 gdb -p "$pid" "${cmds[@]}" > "$out/gdb-boot$b.txt" 2>&1
                cp "$run/serial.log" "$out/serial-boot$b.log"
                cp "$pos" "$out/positive-boot$b.log" 2>/dev/null
                echo "$run" > "$out/run-boot$b.txt"
            fi
            wait $job
            rm -f "$log"
            exit 1
        fi
    done
    wait $job
    echo "boot $b $verdict run=$run" >> "$out/summary.txt"
    rm -f "$log"
done
exit 0
