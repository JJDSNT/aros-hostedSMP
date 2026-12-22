#!/usr/bin/env bash
# Milestone 3 complement after the eviction fix (0067): run again only what
# the changed path (core_Switch() of a task removed by another CPU) can
# affect; results on paths it does not touch stand from the first run
# (run-m3-qualification.sh; AI_context/evidence/M3/m3-report.md).
#   run-m3-requalification.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
{
    # Every configuration once without load (each boot runs the every-CPU
    # check, which removes tasks entering Wait()); full once under load
    matrix --repeat 1 --load none --m2 --timer normal --program guest-unixio --configs full,lane,sparse,pair,fallback,smp-one,up --log "$O/A-none.txt"
    matrix --repeat 1 --load cpu --m2 --timer normal --program guest-unixio --configs full --log "$O/A-cpu.txt"
    # The removal race itself, on every CPU
    matrix --repeat 3 --load none --configs full --program guest-remwait --log "$O/R-remwait.txt"
    # D4 and D11
    matrix --load none --configs full --repeat 3 --program guest-affmove --log "$O/E-affmove.txt"
    matrix --load none --configs full --repeat 3 --program guest-thistask --log "$O/E-thistask.txt"
    # The upstream suite, once (RemRun, Crash, Proc and the tests that hung)
    tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
    bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests
} > "$O/run.out" 2>&1
echo done > "$O/finished"
