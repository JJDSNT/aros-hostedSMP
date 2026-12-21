#!/usr/bin/env bash
# Gate C2 incremental requalification (plan: AI_context/evidence/C2/c2-plan.md,
# "Requalification"). Checkpoint tier on the C2 binaries, in two lanes of
# four host CPUs each (lane A: CPUs 0-3, lane B: CPUs 4-7).
#   run-c2-requalification.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
lane_a() {
    # The upstream suite, once
    tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
    bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests
}
lane_b() {
    # Every configuration once without and once under load
    matrix --repeat 1 --load none --m2 --timer normal --program guest-unixio --configs full,sparse,fallback,smp-one,up --log "$O/A-none.txt"
    matrix --repeat 1 --load cpu --m2 --timer normal --program guest-unixio --configs full,sparse,fallback,smp-one,up --log "$O/A-cpu.txt"
    # Start-up failure (D5): every delay once, 2.5 s under load once
    d5=(--bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --preload "$A/fault-online.so" --guest-layer "$L")
    bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "300 2500 8000 -1" --repeat 1 --load none --log "$O/D-none.txt"
    bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "2500" --repeat 1 --load cpu --log "$O/D-cpu.txt"
    # D4 and D11
    matrix --load none --configs full --repeat 3 --program guest-affmove --log "$O/E-affmove.txt"
    matrix --load none --configs full --repeat 3 --program guest-thistask --log "$O/E-thistask.txt"
    # Network on tap: guest-tap and guest-tcp
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-flood.sh AROS_NET_MODE=tap \
        matrix --load none --configs full --repeat 1 --program "guest-tap dev DEVS:Networks/tap.device" --log "$O/F-tap.txt"
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-tcp.sh AROS_NET_MODE=tap AROS_HOSTEDSMP_TIMEOUT=150s \
        matrix --load none --configs full --repeat 1 --program "guest-tcp dev DEVS:Networks/tap.device" --log "$O/G-tap.txt"
}
case ${4:-} in
    a) lane_a; exit ;;
    b) lane_b; exit ;;
esac
taskset -c 0-3 bash "$0" "$A" "$L" "$O" a > "$O/lane-a.out" 2>&1 &
pa=$!
taskset -c 4-7 bash "$0" "$A" "$L" "$O" b > "$O/lane-b.out" 2>&1 &
pb=$!
wait $pa $pb
echo done > "$O/finished"
