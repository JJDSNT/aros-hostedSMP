#!/usr/bin/env python3
"""Send Ethernet frames of an experimental type into one interface.

   net-flood.py IFACE [ETHERTYPE]

Used inside the private network namespace of a guest run (net-flood.sh).
Frames are broadcast, type 0x88B5 (IEEE local experimental) by default,
with a 64-byte payload that starts with a big-endian sequence number.
Errors (no reader yet, queue full) are counted and the frame is dropped.
Runs until killed; prints its counts on SIGTERM.
"""
import os, signal, socket, struct, sys, time

iface = sys.argv[1]
etype = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x88B5
sent = errors = 0

def report(*_):
    print(f"net-flood: iface={iface} type=0x{etype:04x} sent={sent} errors={errors}", flush=True)
    sys.exit(0)

signal.signal(signal.SIGTERM, report)
s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
s.bind((iface, 0))
header = b"\xff" * 6 + bytes.fromhex("020000000001") + struct.pack(">H", etype)
seq = 0
while True:
    frame = header + struct.pack(">I", seq) + bytes(60)
    try:
        s.send(frame)
        sent += 1
    except OSError:
        errors += 1
        time.sleep(0.001)
    seq += 1
    if seq % 16 == 0:
        time.sleep(0.0002)
