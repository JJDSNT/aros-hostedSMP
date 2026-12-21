#!/usr/bin/env bash
# Milestone 3 incremental qualification (plan: AI_context/evidence/M3/m3-plan.md,
# "Acceptance criteria"). Checkpoint tier on the frozen M3 binaries.
#
# Phase 1 uses the whole host (the full configuration is every eligible
# CPU, so it cannot share the machine). Phase 2 runs the CPU 1 start-up
# failure series in two lanes of four host CPUs (lane A: CPUs 0-3, lane B:
# CPUs 4-7), started a few seconds apart.
#
# Already on the same binaries and not repeated here: SMP-SoftInt 8/8 and
# the D5 thread-creation failure for CPUs 1, 2 and 3 (evidence/M3).
#   run-m3-qualification.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
d5=(--bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --preload "$A/fault-online.so" --guest-layer "$L")
configs=full,lane,sparse,pair,fallback,smp-one,up
last=$(( $(python3 -c 'import os; print(len(os.sched_getaffinity(0)))') - 1 ))

phase1() {
    # Every configuration once without and once under load
    matrix --repeat 1 --load none --m2 --timer normal --program guest-unixio --configs $configs --log "$O/A-none.txt"
    matrix --repeat 1 --load cpu --m2 --timer normal --program guest-unixio --configs $configs --log "$O/A-cpu.txt"
    # The upstream suite, once
    tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
    bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests
    # D4 and D11
    matrix --load none --configs full --repeat 3 --program guest-affmove --log "$O/E-affmove.txt"
    matrix --load none --configs full --repeat 3 --program guest-thistask --log "$O/E-thistask.txt"
    # Start-up failure of the last CPU: every delay, and its thread creation
    bash "$here/run-d5-injection.sh" "${d5[@]}" --cpu $last --delays "300 2500 8000 -1" --repeat 1 --load none --log "$O/D-last.txt"
    bash "$here/run-d5-injection.sh" "${d5[@]}" --cpu $last --fault create --log "$O/D-create.txt"
    # H4: a blocking host call and the global timer
    matrix --repeat 1 --load none --program guest-hostblock --configs full --log "$O/B-hostblock.txt"
    # Network on tap: guest-tap and guest-tcp
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-flood.sh AROS_NET_MODE=tap \
        matrix --load none --configs full --repeat 1 --program "guest-tap dev DEVS:Networks/tap.device" --log "$O/F-tap.txt"
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-tcp.sh AROS_NET_MODE=tap AROS_HOSTEDSMP_TIMEOUT=150s \
        matrix --load none --configs full --repeat 1 --program "guest-tcp dev DEVS:Networks/tap.device" --log "$O/G-tap.txt"
}
lane_a() {
    bash "$here/run-d5-injection.sh" "${d5[@]}" --cpu 1 --delays "300 2500 8000 -1" --repeat 1 --load none --log "$O/D-cpu1.txt"
}
lane_b() {
    bash "$here/run-d5-injection.sh" "${d5[@]}" --cpu 1 --delays "2500" --repeat 1 --load cpu --log "$O/D-cpu1-load.txt"
}
case ${4:-} in
    a) lane_a; exit ;;
    b) lane_b; exit ;;
esac
phase1 > "$O/phase1.out" 2>&1
echo phase1 > "$O/progress"
taskset -c 0-3 bash "$0" "$A" "$L" "$O" a > "$O/lane-a.out" 2>&1 &
pa=$!
sleep 5
taskset -c 4-7 bash "$0" "$A" "$L" "$O" b > "$O/lane-b.out" 2>&1 &
pb=$!
wait $pa $pb
echo done > "$O/finished"
