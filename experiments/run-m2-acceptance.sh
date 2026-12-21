#!/usr/bin/env bash
# Milestone 2 formal acceptance (plan: AI_context/evidence/H3/m2-acceptance-plan.md)
#   run-m2-acceptance.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
cfg=full,sparse,fallback,smp-one,up
bash "$here/run-matrix.sh" "${common[@]}" --repeat 10 --load none --m2 --timer strict --program guest-unixio --configs $cfg --log "$O/A-none.txt"
bash "$here/run-matrix.sh" "${common[@]}" --repeat 10 --load cpu --m2 --timer normal --program guest-unixio --configs $cfg --log "$O/A-cpu.txt"
bash "$here/run-matrix.sh" "${common[@]}" --repeat 10 --load none --program guest-hostblock --configs full --log "$O/B-none.txt"
bash "$here/run-matrix.sh" "${common[@]}" --repeat 10 --load cpu --program guest-hostblock --configs full --log "$O/B-cpu.txt"
tests="SMP-Preempt SMP-Affinity SMP-Sched SMP-Sem SMP-SigRace SMP-RemRun SMP-MultiWake SMP-Lists SMP-Proc SMP-DoIO SMP-Timer SMP-SoftInt SMP-IntCtx SMP-MMap SMP-PThreads SMP-Stress SMP-Trace SMP-Net SMP-PThreads-Net SMP-IrqChurn SMP-IrqAffinity SMP-MsiAffinity SMP-Crash"
for pass in 1 2 3; do
    bash "$here/run-smp-suite.sh" --bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --tests "$A/smp-tests" --guest-layer "$L" --timeout 180 --log "$O/C-suite.txt" $tests
done
d5=(--bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --preload "$A/fault-online.so" --guest-layer "$L")
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "300 2500 8000 -1" --repeat 10 --load none --log "$O/D-none.txt"
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "2500" --repeat 10 --load cpu --log "$O/D-cpu.txt"
one=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L" --load none --configs full)
bash "$here/run-matrix.sh" "${one[@]}" --repeat 10 --program guest-affmove --log "$O/E-affmove.txt"
bash "$here/run-matrix.sh" "${one[@]}" --repeat 10 --program guest-thistask --log "$O/E-thistask.txt"
for d in tap eth; do
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-flood.sh AROS_NET_MODE=$d \
        bash "$here/run-matrix.sh" "${one[@]}" --repeat 10 --program "guest-tap dev DEVS:Networks/$d.device" --log "$O/F-$d.txt"
    AROS_HOSTEDSMP_NETSCRIPT=$here/net-tcp.sh AROS_NET_MODE=$d AROS_HOSTEDSMP_TIMEOUT=150s \
        bash "$here/run-matrix.sh" "${one[@]}" --repeat 3 --program "guest-tcp dev DEVS:Networks/$d.device" --log "$O/G-$d.txt"
done
echo done > "$O/finished"
