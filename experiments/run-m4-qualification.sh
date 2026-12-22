#!/usr/bin/env bash
# Milestone 4 qualification (plan: AI_context/evidence/M4/m4-plan.md),
# frozen M4 artifacts. Everything runs on the whole host, one guest at a
# time: the load and time measurements must not share the machine.
#
# Reused, not repeated (same tests on M3 binaries, evidence/M3): D5
# start-up failure series, host-blocking call, network on tap. What M4
# changes (kernel: per-CPU load, idle tick; bootstrap: periodic slice;
# libraries: stack-call thunk) is covered by the smoke on every
# configuration, the upstream suite, the eviction and affinity tests, and
# the M4 tests below.
#   run-m4-qualification.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
step() { echo "$1" >> "$O/progress"; }

# M4-1: per-CPU load, and work for any CPU spreading, on every configuration
matrix --load none --program guest-cpuload --configs full,lane,sparse,pair,smp-one,up --log "$O/M1-cpuload.txt"; step cpuload
matrix --load none --program guest-anyspread --configs full,lane,sparse,pair,smp-one,up --log "$O/M1-anyspread.txt"; step anyspread
# Stack-call thunk: the first floating-point call of a new task
matrix --load none --program guest-fpmath --configs full,smp-one,up --log "$O/M1-fpmath.txt"; step fpmath
# M4-2: C-Ray
bash "$here/run-m4-cray.sh" "$A" "$L" "$O/M2-cray" > "$O/M2-cray.txt" 2>&1; step cray
# M4-4: no regression
matrix --repeat 1 --load none --m2 --timer normal --program guest-unixio \
    --configs full,lane,sparse,pair,fallback,smp-one,up --log "$O/A-none.txt"; step smoke
tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" \
    --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests; step suite
matrix --load none --configs full --repeat 1 --program guest-remwait --log "$O/R-remwait.txt"
matrix --load none --configs full --repeat 1 --program guest-affmove --log "$O/E-affmove.txt"; step done
echo done > "$O/finished"
