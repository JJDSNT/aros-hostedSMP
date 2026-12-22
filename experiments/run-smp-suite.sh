#!/usr/bin/env bash
# Run upstream developer/debug/test/smp programs on the hosted guest, one
# boot per test so that a hang or crash cannot hide the following tests.
#
#   run-smp-suite.sh --bootstrap PATH --kernel PATH --tests DIR
#                    [--mode online|smp-one|up] [--cpus LIST] [--log FILE]
#                    [--timeout SECS] [--guest-layer DIR] [NAME[:ARGS] ...]
#
# Each line of the log gives the test, the guest return class (ok, warn,
# error, fail, missing when the guest never got to report), the boot exit
# status (124 = host timeout), the duration and the run directory.
set -uo pipefail

bootstrap="" kernel="" tests="" mode=online cpus="" log="" limit=240 layer=""
while [[ $# -gt 0 && $1 == --* ]]; do
    case "$1" in
        --bootstrap) bootstrap=$2 ;;
        --kernel) kernel=$2 ;;
        --tests) tests=$2 ;;
        --mode) mode=$2 ;;
        --cpus) cpus=$2 ;;
        --log) log=$2 ;;
        --timeout) limit=$2 ;;
        --guest-layer) layer=$2 ;;
        *) echo "unknown argument $1" >&2; exit 2 ;;
    esac
    shift 2
done
[[ -n $bootstrap && -n $kernel && -d $tests ]] || { echo "missing arguments" >&2; exit 2; }
log=${log:-/dev/stdout}
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cpus=${cpus:-$(python3 -c 'import os; print(",".join(map(str, sorted(os.sched_getaffinity(0)))))')}
case $mode in
    online) args=(--exec-smp-one --h2 online-signal) ;;
    smp-one) args=(--exec-smp-one) ;;
    up) args=() ;;
    *) exit 2 ;;
esac
list=("$@")
if [[ ${#list[@]} -eq 0 ]]; then
    mapfile -t list < <(ls "$tests")
fi

{
    printf '# smp-suite %s mode=%s cpus=%s timeout=%ss layer=%s\n' "$(date -Is)" "$mode" "$cpus" "$limit" "${layer:-none}"
    sha256sum "$bootstrap" "$kernel"
} >> "$log"
for entry in "${list[@]}"; do
    name=${entry%%:*}
    targs=""
    [[ $entry == *:* ]] && targs=${entry#*:}
    start=$(date +%s.%N)
    out=$(AROS_HOSTEDSMP_TIMEOUT=${limit}s taskset -c "$cpus" bash "$here/run-guest-up.sh" \
        --bootstrap "$bootstrap" --kernel "$kernel" "${args[@]}" ${layer:+--guest-layer "$layer"} \
        --smp-test "$tests/$name${targs:+ $targs}" 2>&1)
    end=$(date +%s.%N)
    run=$(printf '%s\n' "$out" | sed -n 's/^Run directory: //p' | head -1)
    status=$(cat "$run/upper/out/smp-test-status.log" 2>/dev/null || echo missing)
    boot=$(cat "$run/exit-status" 2>/dev/null || echo none)
    # Alerts the test did not ask for (run-guest-up.sh) fail it
    unexpected=$(sed -n 's/^alerts=.* unexpected=//p' "$run/manifest" 2>/dev/null | tail -1)
    [[ ${unexpected:-0} == 0 ]] || status="alert$unexpected"
    printf '%-18s %-7s boot=%-4s %6.1fs %s %s\n' "$name" "$status" "$boot" \
        "$(echo "$end - $start" | bc)" "$run" "${targs:+args=$targs}" >> "$log"
done
