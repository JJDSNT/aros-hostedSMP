#!/usr/bin/env bash
# Network for guest-tcp, inside the run's private network namespace
# (AROS_HOSTEDSMP_NETSCRIPT of run-guest-up.sh). Nothing outside the
# namespace is created or changed; everything goes with it.
#
#   net-tcp.sh start|stop RUN
#   AROS_NET_MODE=tap  tap interface aros0 (tap.device unit 0), host 10.77.0.1
#   AROS_NET_MODE=eth  veth eth0 (eth.device unit 0), host end peer0 10.77.0.1,
#                      checksums computed on peer0
set -eu
action=$1 run=$2
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mode=${AROS_NET_MODE:-tap}
case $action in
start)
    ip link set lo up
    if [[ $mode == tap ]]; then
        ip tuntap add dev aros0 mode tap
        host=aros0
    else
        ip link add eth0 type veth peer name peer0
        ip link set eth0 up
        host=peer0
        # veth leaves the TCP checksum to the peer (offload); a raw socket,
        # as eth.device uses, would hand the guest an unfinished checksum
        ethtool -K peer0 tx off > /dev/null
    fi
    ip addr add 10.77.0.1/24 dev $host
    ip link set $host up
    ip -br addr
    if [[ -n ${AROS_NET_PCAP:-} ]]; then          # optional capture for a diagnosis
        tcpdump -i "$host" -l -n -e -Z root > "$run/net-dump.txt" 2>&1 &
        echo $! > "$run/tcpdump.pid"
    fi
    python3 "$here/net-tcp.py" 10.77.0.2 > "$run/net-tcp.log" 2>&1 &
    echo $! > "$run/net-tcp.pid"
    ;;
stop)
    if [[ -f $run/net-tcp.pid ]]; then
        kill "$(cat "$run/net-tcp.pid")" 2>/dev/null || true
        sleep 0.2
    fi
    [[ -f $run/tcpdump.pid ]] && kill "$(cat "$run/tcpdump.pid")" 2>/dev/null || true
    cat "$run/net-tcp.log" 2>/dev/null || true
    ;;
esac
