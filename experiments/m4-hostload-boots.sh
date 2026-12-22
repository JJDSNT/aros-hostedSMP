#!/usr/bin/env bash
# 20 short boots of the M4 SMP artifacts under host CPU load (8 busy loops)
R=${AROS_HOSTEDSMP_RUN_ROOT:-$HOME/aros-hostedsmp-runs-claude}; A=$R/artifacts-m4; X=$R/m4-dev/app-min
P=$(cd "$(dirname "$0")/.." && pwd)
pids=(); for i in 0 1 2 3 4 5 6 7; do taskset -c $i timeout 900 sh -c 'while :; do :; done' & pids+=($!); done
for k in $(seq 1 20); do
  AROS_HOSTEDSMP_RUN_ROOT=$R AROS_HOSTEDSMP_APP=$X AROS_HOSTEDSMP_TIMEOUT=90s timeout 120 bash $P/experiments/run-guest-up.sh --kernel $A/kernel-smp --bootstrap $A/AROSBootstrap --guest-layer $R/layers/smp-m4 --h2 online-signal --exec-smp-one > $R/m4-dev/rep2-$k.out 2>&1
  d=$(grep -oE "Run directory: \S+" $R/m4-dev/rep2-$k.out | awk '{print $3}')
  echo "$k $d boots=$(grep -c 'Entering kernel' $d/serial.log) stack=$(grep -c 'out of stack' $d/serial.log) $(grep alerts= $d/manifest)"
done
kill ${pids[@]} 2>/dev/null; wait 2>/dev/null
