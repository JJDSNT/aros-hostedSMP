#!/usr/bin/env bash
# Milestone 4, M4-2: C-Ray on the whole host, frozen M4 artifacts.
#
#   run-m4-cray.sh ARTIFACT_DIR LAYER_DIR LOG_DIR
#
# In one boot of the full configuration (every eligible CPU):
# - 128x128, 16 samples, -j 8, started with RunOn ANY: H6's image hash;
# - 256x256, 128 samples, -j 1, 2, 4 and 8, three series, each started
#   with "RunOn ANY" (the plain C-Ray build: the cores patch only, no
#   affinity request in the program);
# - one more -j 8 render (512 samples) with guest-cpuload sampling the
#   per-CPU load meanwhile;
# - the same -j 8 render started without RunOn: the default placement.
# Then the same source built for Linux renders the same series on the host.
# Criteria (plan M4-2): identical image data for every thread count of a
# size; H6's hash; 6 or more CPUs at 50 % or more in one sample of the
# -j 8 render; -j 8 at least 2.0 times faster than -j 1 (median of three;
# revised from 3x after the placement findings, see the M4 report).
set -euo pipefail
A=$(realpath -e -- "$1") L=$(realpath -e -- "$2") O=$3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
R=${AROS_HOSTEDSMP_RUN_ROOT:?set the run root}
mkdir -p "$O"
O=$(realpath -e -- "$O")
app=$(mktemp -d "$R/m4-cray-app.XXXXXX")
mkdir -p "$app/files/C" "$app/files/out/cray"
cp "$A/guest-tools/RunOn" "$A/guest-tools/c-ray" "$A/guest-tools/cpuload" "$app/files/C/"
cp "$A/guest-tools/scene.json" "$app/files/out/cray/scene.json"
opts="-t 32x32 -c 0"
{
    echo "MakeDir SYS:out/cray/h6"
    echo "C:RunOn ANY C:c-ray SYS:out/cray/scene.json -j 8 -s 16 -d 128x128 $opts -o SYS:out/cray/h6/sphere.png >SYS:out/cray/h6.log"
    for r in 1 2 3; do
        for j in 1 2 4 8; do
            echo "MakeDir SYS:out/cray/j$j-$r"
            echo "C:RunOn ANY C:c-ray SYS:out/cray/scene.json -j $j -s 128 -d 256x256 $opts -o SYS:out/cray/j$j-$r/sphere.png >SYS:out/cray/j$j-$r.log"
        done
    done
    echo "MakeDir SYS:out/cray/load8 SYS:out/cray/plain8"
    echo "Run >NIL: C:cpuload sample >SYS:out/cray/sample.log"
    echo "Wait 2"
    echo "C:RunOn ANY C:c-ray SYS:out/cray/scene.json -j 8 -s 512 -d 256x256 $opts -o SYS:out/cray/load8/sphere.png >SYS:out/cray/load8.log"
    echo "C:c-ray SYS:out/cray/scene.json -j 8 -s 128 -d 256x256 $opts -o SYS:out/cray/plain8/sphere.png >SYS:out/cray/plain8.log"
    echo "Wait 30"
} > "$app/startup"

AROS_HOSTEDSMP_APP=$app AROS_HOSTEDSMP_TIMEOUT=300s \
    bash "$here/run-guest-up.sh" --kernel "$A/kernel-smp" --bootstrap "$A/AROSBootstrap" \
    --guest-layer "$L" --h2 online-signal --exec-smp-one > "$O/guest.out" 2>&1 || {
        echo "guest run failed"; tail -5 "$O/guest.out"; exit 1; }
run=$(grep -oE 'Run directory: \S+' "$O/guest.out" | awk '{print $3}')
cp -r "$run/upper/out/cray" "$O/guest"
printf 'run %s\n' "$run" > "$O/run"

# The host baseline: the same source and options, gcc for Linux
src=$(mktemp -d "$R/m4-cray-src.XXXXXX")
bash "$here/build-c-ray.sh" "$HOME/aros-contrib-claude" "$src/b" > /dev/null
(cd "$src/b/src/gfx/c-ray" &&
 mapfile -t s < <(awk '/^FILES *:=/{f=1;next} f&&/\$\(GENDIR\)/{exit} f&&$1~/^src\//{print $1 ".c"}' mmakefile.src) &&
 gcc -std=gnu99 -O2 -ftree-vectorize -DCRAY_TESTING -D_GNU_SOURCE -I src "${s[@]}" "$src/b/gitsha1.c" \
     -lpthread -lm -o "$src/c-ray-linux" 2> /dev/null)
mkdir -p "$O/host"
for r in 1 2 3; do
    for j in 1 2 4 8; do
        "$src/c-ray-linux" "$A/guest-tools/scene.json" -j $j -s 128 -d 256x256 $opts \
            -o "$O/host/j$j-$r.png" > "$O/host/j$j-$r.log" 2>&1
    done
done

python3 - "$O" <<'PY'
import re, statistics, struct, sys, zlib, hashlib
from pathlib import Path
O = Path(sys.argv[1])
def secs(log):
    t = re.sub(r"\x1b\[[0-9;]*m", "", log.read_text(errors="replace"))
    m = re.findall(r"Finished render in ([0-9.]+)(m?s)", t)
    if not m:
        sys.exit(f"no render time in {log}")
    v, u = m[-1]
    return float(v) / (1000 if u == "ms" else 1)
def pixels(png):
    b = png.read_bytes(); i = 8; d = b""
    while i < len(b):
        n, k = struct.unpack(">I4s", b[i:i + 8])
        if k == b"IDAT": d += b[i + 8:i + 8 + n]
        i += 12 + n
    return hashlib.sha256(zlib.decompress(d)).hexdigest()
fail = 0
g, h = O / "guest", O / "host"
rows = []
for j in (1, 2, 4, 8):
    gt = [secs(g / f"j{j}-{r}.log") for r in (1, 2, 3)]
    ht = [secs(h / f"j{j}-{r}.log") for r in (1, 2, 3)]
    rows.append((j, gt, ht))
g1 = statistics.median(rows[0][1]); h1 = statistics.median(rows[0][2])
print("| -j | AROS hosted SMP (s) | speedup | efficiency | Linux host (s) | speedup | efficiency |")
print("|---|---|---|---|---|---|---|")
for j, gt, ht in rows:
    gm, hm = statistics.median(gt), statistics.median(ht)
    print(f"| {j} | {' / '.join(f'{x:.2f}' for x in gt)} | {g1/gm:.2f} | {g1/gm/j:.0%} | "
          f"{' / '.join(f'{x:.2f}' for x in ht)} | {h1/hm:.2f} | {h1/hm/j:.0%} |")
s8 = g1 / statistics.median(rows[3][1])
print(f"guest -j 8 speedup {s8:.2f} (criterion >= 2.0)")
if s8 < 2.0:
    print("FAIL: -j 8 speedup"); fail += 1
ref = {pixels(g / f"j{j}-{r}" / "sphere.png") for j in (1, 2, 4, 8) for r in (1, 2, 3)}
ref |= {pixels(g / "plain8" / "sphere.png")}
print(f"256x256 image data: {len(ref)} distinct over 13 renders")
if len(ref) != 1:
    print("FAIL: image data differ"); fail += 1
host = {pixels(h / f"j{j}-{r}.png") for j in (1, 2, 4, 8) for r in (1, 2, 3)}
print(f"host image data equal to the guest's: {host == ref}")
h6 = pixels(g / "h6" / "sphere.png")
print(f"H6 128x128 image data {h6[:16]}")
if not h6.startswith("81c4cf879c5fd399"):
    print("FAIL: H6 hash"); fail += 1
best = 0
for line in (g / "sample.log").read_text().splitlines():
    if line.startswith("cpuload: sample"):
        v = [int(x) for x in line.split()[2:]]
        best = max(best, sum(1 for x in v if x >= 50))
print(f"most CPUs at 50 % or more in one sample during -j 8: {best}")
if best < 6:
    print("FAIL: per-CPU load during -j 8"); fail += 1
print(f"-j 8 with RunOn (512 samples) {secs(g / 'load8.log'):.2f} s; "
      f"-j 8 without RunOn (128 samples, default placement) {secs(g / 'plain8.log'):.2f} s")
print(f"m4-cray: failures={fail}")
sys.exit(1 if fail else 0)
PY
