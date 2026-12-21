#!/usr/bin/env bash
# Network for a guest run, inside its private network namespace
# (AROS_HOSTEDSMP_NETSCRIPT of run-guest-up.sh). Nothing outside the
# namespace is created or changed; everything goes with it.
#
#   net-flood.sh start|stop RUN
#   AROS_NET_MODE=tap  tap interface aros0 for tap.device unit 0; frames
#                      are sent into it from the namespace
#   AROS_NET_MODE=eth  veth pair eth0/peer0 for eth.device unit 0; frames
#                      are sent on peer0 and arrive on eth0
set -eu
action=$1 run=$2
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mode=${AROS_NET_MODE:-tap}
case $action in
start)
    ip link set lo up
    if [[ $mode == tap ]]; then
        ip tuntap add dev aros0 mode tap
        ip link set aros0 up
        out=aros0
    else
        ip link add eth0 type veth peer name peer0
        ip link set eth0 up
        ip link set peer0 up
        out=peer0
    fi
    ip -br link
    python3 "$here/net-flood.py" "$out" > "$run/net-flood.log" 2>&1 &
    echo $! > "$run/net-flood.pid"
    ;;
stop)
    if [[ -f $run/net-flood.pid ]]; then
        kill "$(cat "$run/net-flood.pid")" 2>/dev/null || true
        sleep 0.2
    fi
    cat "$run/net-flood.log" 2>/dev/null || true
    ;;
esac
