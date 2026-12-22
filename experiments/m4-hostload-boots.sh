#!/usr/bin/env bash
# Short boots of SMP artifacts under host CPU load (8 busy loops), the EMU
# Guru watch: each boot must enter the kernel once, raise no alert and not
# run out of stack.
#   m4-hostload-boots.sh [ARTIFACT_DIR LAYER_DIR OUT_DIR [COUNT]]
# Defaults: the frozen M4 artifacts, 20 boots (the M4 run).
R=${AROS_HOSTEDSMP_RUN_ROOT:-$HOME/aros-hostedsmp-runs-claude}
A=${1:-$R/artifacts-m4} L=${2:-$R/layers/smp-m4} O=${3:-$R/m4-dev} N=${4:-20}
X=$R/m4-dev/app-min
P=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$O"
pids=(); for i in 0 1 2 3 4 5 6 7; do taskset -c $i timeout 3600 sh -c 'while :; do :; done' & pids+=($!); done
for k in $(seq 1 "$N"); do
  AROS_HOSTEDSMP_RUN_ROOT=$R AROS_HOSTEDSMP_APP=$X AROS_HOSTEDSMP_TIMEOUT=90s timeout 120 bash $P/experiments/run-guest-up.sh --kernel $A/kernel-smp --bootstrap $A/AROSBootstrap --guest-layer $L --h2 online-signal --exec-smp-one > $O/rep2-$k.out 2>&1
  d=$(grep -oE "Run directory: \S+" $O/rep2-$k.out | awk '{print $3}')
  echo "$k $d boots=$(grep -c 'Entering kernel' $d/serial.log) stack=$(grep -c 'out of stack' $d/serial.log) $(grep alerts= $d/manifest)"
done
kill ${pids[@]} 2>/dev/null; wait 2>/dev/null
