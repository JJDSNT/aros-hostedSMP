#!/usr/bin/env bash
# D5 recovery series: delay the secondary's online request with the
# host-side injector (fault-online.c) and check the outcome of each boot.
#
#   run-d5-injection.sh --bootstrap PATH --kernel PATH --preload SO
#                       --guest-layer DIR --delays "300 2500 8000 -1"
#                       [--repeat N] [--load none|cpu] [--log FILE]
#                       [--cpu K] [--fault read|create]
#
# Per boot: the guest runs guest-m2 expecting 2 CPUs for 300 ms and 1 CPU
# otherwise; the host thread count of AROSBootstrap is sampled every
# 0.5 s. Verdict PASS needs boot exit 0, m2 passing with the expected CPU
# count, no "Exec scheduler active on two online CPUs" line after a
# fallback, and for a withdrawn request either a joined thread or a
# thread abandoned and reported.
#
# The online request of guest CPU K is the K-th worker read from
# milestone 3 on (CPUs come online in order; --cpu K, default 1): a delay
# past the kernel's bound leaves CPUs 0..K-1 online, and the CPUs from K
# are given up. AROS_D5_READ overrides the read number (the milestone 2
# binaries ran two self-test round trips first and need 3; harness-m2
# keeps that).
#
# --fault create (milestone 3) makes guest CPU K's vCPU thread creation
# fail in the bootstrap instead (AROS_FI_CREATE=K; --delays is ignored):
# CPUs 0..K-1 come online, the bootstrap reports the CPUs not started,
# and the kernel is never asked for CPU K.
set -uo pipefail
bootstrap="" kernel="" preload="" layer="" delays="300 2500 8000 -1" repeat=1 load=none log=/dev/stdout target=1 fault=read
while [[ $# -gt 0 ]]; do
    case "$1" in
        --bootstrap) bootstrap=$2 ;; --kernel) kernel=$2 ;; --preload) preload=$2 ;;
        --guest-layer) layer=$2 ;; --delays) delays=$2 ;; --repeat) repeat=$2 ;;
        --load) load=$2 ;; --log) log=$2 ;; --cpu) target=$2 ;; --fault) fault=$2 ;;
        *) echo "unknown argument $1" >&2; exit 2 ;;
    esac
    shift 2
done
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
ncpus=$(python3 -c 'import os; print(len(os.sched_getaffinity(0)))')
[[ $fault == create ]] && delays=create
printf '# d5 %s fault=%s delays=%s repeat=%s load=%s cpu=%s of %s\n' "$(date -Is)" "$fault" "$delays" "$repeat" "$load" "$target" "$ncpus" >> "$log"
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
        expect=$target; [[ $d == 300 ]] && expect=$ncpus
        out=$(mktemp)
        if [[ $fault == create ]]; then fi_env=(AROS_FI_CREATE=$target)
        else fi_env=(AROS_FI_READ=${AROS_D5_READ:-$target} AROS_FI_DELAY_MS=$d); fi
        env "${fi_env[@]}" AROS_HOSTEDSMP_PRELOAD=$preload AROS_HOSTEDSMP_M2_CPUS=$expect \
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
        if [[ $fault == create ]]; then
            # The bootstrap stops at CPU target and says so; the kernel sees fewer CPUs
            grep -Fq "[SMP] guest CPU $target not started; $target of $ncpus available host logical CPUs in use" "$serial" || ok=0
            grep -q 'unavailable; CPUs from' "$serial" && ok=0
            if [[ $target == 1 ]]; then
                grep -q 'Exec scheduler active on' "$serial" && ok=0
                grep -q 'secondary CPU unavailable; continuing with one online CPU' "$serial" || ok=0
            else
                grep -Fq "Exec scheduler active on $target online CPUs" "$serial" || ok=0
                # A clean join of the started secondaries is reported only
                # in a debug bootstrap; a failed one is caught just below.
            fi
            grep -q 'not joined' "$serial" && ok=0
        elif [[ $expect == "$ncpus" ]]; then
            grep -Fq "Exec scheduler active on $ncpus online CPUs" "$serial" || ok=0
        else
            # CPU target given up with every CPU above it, the rest online
            grep -Fq "[SMP] CPU $target unavailable; CPUs from $target on are not used" "$serial" || ok=0
            if [[ $expect == 1 ]]; then
                grep -q 'Exec scheduler active on' "$serial" && ok=0
                grep -q 'secondary CPU unavailable; continuing with one online CPU' "$serial" || ok=0
            else
                grep -Fq "Exec scheduler active on $expect online CPUs" "$serial" || ok=0
            fi
            grep -Eq "guest CPU $target .*(vCPU thread joined|abandoned)" "$serial" || ok=0
            for ((k = target + 1; k < ncpus; k++)); do
                grep -Eq "guest CPU $k released; vCPU thread (joined|held)" "$serial" || ok=0
            done
        fi
        how=$(grep -oE 'guest CPU [0-9]+ not started|withdrawn before it was taken; vCPU thread joined|returned; vCPU thread joined|abandoned|Exec scheduler active on [0-9]+ online CPUs' "$serial" | head -1)
        if [[ $ok == 1 ]]; then v=PASS; pass=$((pass + 1)); else v=FAIL; fail=$((fail + 1)); fi
        printf '%s delay=%s #%d load=%s threads=%s [%s] %s\n' "$v" "$d" "$i" "$load" "$threads" "$how" "$run" >> "$log"
        rm -f "$out"
    done
done
printf '# total pass=%d fail=%d\n' "$pass" "$fail" >> "$log"
[[ $fail -eq 0 ]]
