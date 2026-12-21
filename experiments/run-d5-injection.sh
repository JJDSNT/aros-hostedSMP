#!/usr/bin/env bash
# D5 recovery series: delay the secondary's online request with the
# host-side injector (fault-online.c) and check the outcome of each boot.
#
#   run-d5-injection.sh --bootstrap PATH --kernel PATH --preload SO
#                       --guest-layer DIR --delays "300 2500 8000 -1"
#                       [--repeat N] [--load none|cpu] [--log FILE]
#
# Per boot: the guest runs guest-m2 expecting 2 CPUs for 300 ms and 1 CPU
# otherwise; the host thread count of AROSBootstrap is sampled every
# 0.5 s. Verdict PASS needs boot exit 0, m2 passing with the expected CPU
# count, no "Exec scheduler active on two online CPUs" line after a
# fallback, and for a withdrawn request either a joined thread or a
# thread abandoned and reported.
#
# The online request is the worker's first read from gate C2 on
# (AROS_D5_READ, default 1); the milestone 2 binaries ran two self-test
# round trips first and need AROS_D5_READ=3 (harness-m2 keeps that).
set -uo pipefail
bootstrap="" kernel="" preload="" layer="" delays="300 2500 8000 -1" repeat=1 load=none log=/dev/stdout
while [[ $# -gt 0 ]]; do
    case "$1" in
        --bootstrap) bootstrap=$2 ;; --kernel) kernel=$2 ;; --preload) preload=$2 ;;
        --guest-layer) layer=$2 ;; --delays) delays=$2 ;; --repeat) repeat=$2 ;;
        --load) load=$2 ;; --log) log=$2 ;;
        *) echo "unknown argument $1" >&2; exit 2 ;;
    esac
    shift 2
done
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
printf '# d5 %s delays=%s repeat=%s load=%s\n' "$(date -Is)" "$delays" "$repeat" "$load" >> "$log"
sha256sum "$bootstrap" "$kernel" "$preload" >> "$log"
pass=0 fail=0
for d in $delays; do
    for ((i = 1; i <= repeat; i++)); do
        hogs=()
        if [[ $load == cpu ]]; then
            for cpu in $(python3 -c 'import os; print(" ".join(map(str, sorted(os.sched_getaffinity(0)))))'); do
                taskset -c "$cpu" sh -c 'while :; do :; done' & hogs+=($!)
            done
        fi
        expect=1; [[ $d == 300 ]] && expect=2
        out=$(mktemp)
        AROS_HOSTEDSMP_PRELOAD=$preload AROS_FI_READ=${AROS_D5_READ:-1} AROS_FI_DELAY_MS=$d AROS_HOSTEDSMP_M2_CPUS=$expect \
            timeout 400 bash "$here/run-guest-up.sh" --bootstrap "$bootstrap" --kernel "$kernel" \
            --exec-smp-one --h2 online-signal --guest-layer "$layer" --m2 > "$out" 2>&1 &
        job=$!
        run=""
        for t in $(seq 200); do run=$(sed -n 's/^Run directory: //p' "$out"); [[ -n $run ]] && break; sleep 0.1; done
        pid=""
        while kill -0 $job 2>/dev/null && [[ ! -s $run/exit-status ]]; do
            [[ -z $pid ]] && pid=$(pgrep -n -x AROSBootstrap)
            [[ -n $pid && -d /proc/$pid ]] && printf '%s\n' "$(ls /proc/$pid/task | wc -l)" >> "$run/threads.log"
            sleep 0.5
        done
        wait $job; status=$?
        for p in "${hogs[@]}"; do kill "$p" 2>/dev/null; wait "$p" 2>/dev/null; done
        serial=$run/serial.log
        threads=$(uniq "$run/threads.log" 2>/dev/null | tr '\n' '>' | sed 's/>$//')
        ok=1
        [[ $(cat "$run/exit-status" 2>/dev/null) == 0 ]] || ok=0
        grep -q "^m2: cpus=$expect " "$run/upper/out/m2.log" 2>/dev/null || ok=0
        grep -Fxq 'm2: failures=0' "$run/upper/out/m2.log" 2>/dev/null || ok=0
        if [[ $expect == 1 ]]; then
            grep -q 'Exec scheduler active on two online CPUs' "$serial" && ok=0
            grep -q 'secondary CPU unavailable; continuing with one online CPU' "$serial" || ok=0
            grep -Eq 'vCPU thread joined|abandoned' "$serial" || ok=0
        fi
        how=$(grep -oE 'withdrawn before it was taken; vCPU thread joined|returned; vCPU thread joined|abandoned|Exec scheduler active on two online CPUs' "$serial" | head -1)
        if [[ $ok == 1 ]]; then v=PASS; pass=$((pass + 1)); else v=FAIL; fail=$((fail + 1)); fi
        printf '%s delay=%s #%d load=%s threads=%s [%s] %s\n' "$v" "$d" "$i" "$load" "$threads" "$how" "$run" >> "$log"
        rm -f "$out"
    done
done
printf '# total pass=%d fail=%d\n' "$pass" "$fail" >> "$log"
[[ $fail -eq 0 ]]
