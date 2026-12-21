#!/usr/bin/env python3
"""Host side of guest-tcp: echo clients against ports 7000 and 7001.

Waits up to 120 s for the guest, pings it, then for 25 s runs two clients
per port that send random payloads and check every byte comes back.
Prints one line per port and a PASS or FAIL line."""
import os, socket, subprocess, sys, threading, time

host = sys.argv[1]
ports = (7000, 7001)
t0 = time.time()
while time.time() - t0 < 120:
    try:
        socket.create_connection((host, ports[0]), timeout=1).close()
        break
    except OSError:
        time.sleep(0.5)
else:
    print("FAIL: guest never accepted a connection"); sys.exit(1)
print(f"net-tcp: guest reachable after {time.time() - t0:.1f} s", flush=True)
ping = subprocess.run(["ping", "-c", "20", "-i", "0.2", "-W", "1", host], capture_output=True, text=True)
print("net-tcp: " + (ping.stdout.strip().splitlines() or ["no ping output"])[-2], flush=True)
stats = {p: [0, 0, 0, 0] for p in ports}            # conns, bytes, mismatches, errors
lock = threading.Lock()
end = time.time() + 25

def client(port):
    while time.time() < end:
        data = os.urandom(1 + int.from_bytes(os.urandom(2), "little") % 32768)
        try:
            with socket.create_connection((host, port), timeout=10) as s:
                s.sendall(data)
                s.shutdown(socket.SHUT_WR)
                got = b""
                while True:
                    b = s.recv(65536)
                    if not b: break
                    got += b
            with lock:
                stats[port][0] += 1; stats[port][1] += len(got); stats[port][2] += got != data
        except OSError as e:
            with lock: stats[port][3] += 1
            print(f"net-tcp: port {port} error {e}", flush=True); time.sleep(0.2)

threads = [threading.Thread(target=client, args=(p,)) for p in ports for _ in range(2)]
for t in threads: t.start()
for t in threads: t.join()
ok = ping.returncode == 0
for p, (c, b, m, e) in stats.items():
    print(f"net-tcp: port {p} conns={c} bytes={b} mismatches={m} errors={e}")
    ok = ok and c > 0 and not m and not e
print(f"{'PASS' if ok else 'FAIL'}: host echo clients", flush=True)
