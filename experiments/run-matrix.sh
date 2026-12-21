#!/usr/bin/env bash
# Repeated qualification matrix for the hosted SMP guest.
#
#   run-matrix.sh --bootstrap PATH --smp-kernel PATH --up-kernel PATH
#                 [--repeat N] [--load none|cpu] [--m2] [--configs LIST]
#                 [--log FILE]
#
# Configurations (comma-separated in --configs, default all but fallback):
#   full      SMP kernel, online mode, the whole Linux affinity mask
#   sparse    SMP kernel, online mode, Linux CPUs 0 and the highest CPU
#   fallback  SMP kernel, online mode, Linux CPU 0 only (expects UP fallback)
#   smp-one   SMP kernel with one Exec CPU
#   up        ordinary UP kernel (control)
#
# --load cpu starts one busy host process per CPU of the run's mask for
# the whole run, so guest vCPU threads compete with Linux load.
# Each run's verdict, duration and run directory go to the log.
set -uo pipefail

bootstrap="" smp_kernel="" up_kernel="" repeat=1 load=none m2="" log=""
configs=full,sparse,smp-one,up
while [[ $# -gt 0 ]]; do
    case "$1" in
        --bootstrap) bootstrap=$2; shift 2 ;;
        --smp-kernel) smp_kernel=$2; shift 2 ;;
        --up-kernel) up_kernel=$2; shift 2 ;;
        --repeat) repeat=$2; shift 2 ;;
        --load) load=$2; shift 2 ;;
        --m2) m2=--m2; shift ;;
        --configs) configs=$2; shift 2 ;;
        --log) log=$2; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 2 ;;
    esac
done
[[ -n $bootstrap && -n $smp_kernel && -n $up_kernel ]] || { echo "missing artifacts" >&2; exit 2; }
[[ $load == none || $load == cpu ]] || exit 2
log=${log:-/dev/stdout}

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
all=$(python3 -c 'import os; print(",".join(map(str, sorted(os.sched_getaffinity(0)))))')
first=${all%%,*}
last=${all##*,}

{
    printf '# matrix %s repeat=%s load=%s m2=%s configs=%s\n' "$(date -Is)" "$repeat" "$load" "${m2:-off}" "$configs"
    printf '# host %s, %s, affinity %s\n' "$(uname -srm)" "$(getconf GNU_LIBC_VERSION)" "$all"
    sha256sum "$bootstrap" "$smp_kernel" "$up_kernel"
} >> "$log"

pass=0 fail=0
for config in ${configs//,/ }; do
    case $config in
        full) cpuset=$all; args=(--kernel "$smp_kernel" --exec-smp-one --h2 online-signal) ;;
        sparse) cpuset=$first,$last; args=(--kernel "$smp_kernel" --exec-smp-one --h2 online-signal) ;;
        fallback) cpuset=$first; args=(--kernel "$smp_kernel" --exec-smp-one --h2 online-signal) ;;
        smp-one) cpuset=$all; args=(--kernel "$smp_kernel" --exec-smp-one) ;;
        up) cpuset=$all; args=(--kernel "$up_kernel") ;;
        *) echo "unknown config $config" >&2; exit 2 ;;
    esac
    for ((i = 1; i <= repeat; i++)); do
        hogs=()
        if [[ $load == cpu ]]; then
            for cpu in ${cpuset//,/ }; do
                taskset -c "$cpu" sh -c 'while :; do :; done' &
                hogs+=($!)
            done
        fi
        start=$(date +%s.%N)
        out=$(taskset -c "$cpuset" bash "$here/run-guest-up.sh" --bootstrap "$bootstrap" "${args[@]}" $m2 2>&1)
        status=$?
        end=$(date +%s.%N)
        for pid in "${hogs[@]}"; do kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; done
        run=$(printf '%s\n' "$out" | sed -n 's/^Run directory: //p' | head -1)
        if [[ $status -eq 0 ]]; then verdict=PASS; pass=$((pass + 1)); else verdict=FAIL; fail=$((fail + 1)); fi
        printf '%s %s #%d cpus=%s load=%s %.1fs %s\n' "$verdict" "$config" "$i" "$cpuset" "$load" \
            "$(echo "$end - $start" | bc)" "$run" >> "$log"
        if [[ $verdict == FAIL ]]; then
            printf '%s\n' "$out" | tail -5 | sed 's/^/    /' >> "$log"
        fi
    done
done
printf '# total pass=%d fail=%d\n' "$pass" "$fail" >> "$log"
[[ $fail -eq 0 ]]
