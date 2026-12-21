#!/usr/bin/env bash
# Milestone 2 formal acceptance, revised counts (owner, 2026-12-21; plan:
# AI_context/evidence/H3/m2-acceptance-plan.md, "Revision 2026-12-21").
# Continues a run of run-m2-acceptance.sh in the same LOG_DIR: series A
# without load keeps the full and sparse boots already done.
#   run-m2-acceptance-revised.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
# A: without load (full 10 and sparse 8 already in A-none.txt), then under load
matrix --repeat 2 --load none --m2 --timer strict --program guest-unixio --configs fallback,smp-one,up --log "$O/A-none.txt"
matrix --repeat 5 --load cpu --m2 --timer normal --program guest-unixio --configs full --log "$O/A-cpu.txt"
matrix --repeat 3 --load cpu --m2 --timer normal --program guest-unixio --configs sparse --log "$O/A-cpu.txt"
matrix --repeat 2 --load cpu --m2 --timer normal --program guest-unixio --configs fallback,smp-one,up --log "$O/A-cpu.txt"
# B: H4
matrix --repeat 3 --load none --program guest-hostblock --configs full --log "$O/B-none.txt"
matrix --repeat 3 --load cpu --program guest-hostblock --configs full --log "$O/B-cpu.txt"
# C: one complete pass of the upstream suite
tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests
# D: start-up failure, kept intensive
d5=(--bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --preload "$A/fault-online.so" --guest-layer "$L")
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "300 2500 8000 -1" --repeat 6 --load none --log "$O/D-none.txt"
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "2500" --repeat 6 --load cpu --log "$O/D-cpu.txt"
# E: D4 and D11, kept intensive
one=(--load none --configs full)
matrix "${one[@]}" --repeat 10 --program guest-affmove --log "$O/E-affmove.txt"
matrix "${one[@]}" --repeat 10 --program guest-thistask --log "$O/E-thistask.txt"
# F and G: network drivers and AROSTCP smoke
for d in tap eth; do
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-flood.sh AROS_NET_MODE=$d \
        matrix "${one[@]}" --repeat 5 --program "guest-tap dev DEVS:Networks/$d.device" --log "$O/F-$d.txt"
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-tcp.sh AROS_NET_MODE=$d AROS_HOSTEDSMP_TIMEOUT=150s \
        matrix "${one[@]}" --repeat 1 --program "guest-tcp dev DEVS:Networks/$d.device" --log "$O/G-$d.txt"
done
echo done > "$O/finished"
