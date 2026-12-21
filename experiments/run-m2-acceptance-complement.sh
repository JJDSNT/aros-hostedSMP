#!/usr/bin/env bash
# Milestone 2 complementary acceptance (owner, 2026-12-21: incremental
# qualification; plan: AI_context/evidence/H3/m2-acceptance-plan.md,
# "Incremental acceptance"). Runs only what the evidence already gathered
# on the same binaries does not cover. Continues in the same LOG_DIR.
#   run-m2-acceptance-complement.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
set -uo pipefail
A=$1 L=$2 O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$O"
common=(--bootstrap "$A/AROSBootstrap" --smp-kernel "$A/kernel-smp" --up-kernel "$A/kernel-up" --guest-layer "$L")
matrix() { bash "$here/run-matrix.sh" "${common[@]}" "$@"; }
# Start-up failure: every delay, and under load
d5=(--bootstrap "$A/AROSBootstrap" --kernel "$A/kernel-smp" --preload "$A/fault-online.so" --guest-layer "$L")
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "300 2500 8000 -1" --repeat 3 --load none --log "$O/D-none.txt"
bash "$here/run-d5-injection.sh" "${d5[@]}" --delays "2500" --repeat 2 --load cpu --log "$O/D-cpu.txt"
# Races: D4 and D11
matrix --load none --configs full --repeat 5 --program guest-affmove --log "$O/E-affmove.txt"
matrix --load none --configs full --repeat 4 --program guest-thistask --log "$O/E-thistask.txt"
# Host CPU load, every configuration once (full twice)
matrix --repeat 2 --load cpu --m2 --timer normal --program guest-unixio --configs full --log "$O/A-cpu.txt"
matrix --repeat 1 --load cpu --m2 --timer normal --program guest-unixio --configs sparse,fallback,smp-one,up --log "$O/A-cpu.txt"
# Strict timer without load where only the normal one ran
matrix --repeat 1 --load none --m2 --timer strict --program guest-unixio --configs smp-one,up --log "$O/A-none.txt"
# H4
matrix --repeat 1 --load none --program guest-hostblock --configs full --log "$O/B-none.txt"
matrix --repeat 1 --load cpu --program guest-hostblock --configs full --log "$O/B-cpu.txt"
echo done > "$O/finished"
