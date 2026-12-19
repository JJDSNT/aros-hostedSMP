# Linux hosted CPU count and logical ID mapping

The [affinity patch](../../../patches/aros/0012-discover-linux-host-cpu-count-at-boot.patch)
reads the Linux process's affinity at boot. It uses the raw
`sched_getaffinity` ABI, growing the buffer on `EINVAL`. It counts only
bits returned by the kernel. A sparse host affinity mask maps to dense
guest IDs in ascending Linux CPU order.

The current guest diagnostic reports the discovered host count. In the
final SMP configuration the scheduler-visible count must match it after
the virtual CPUs are online. The experimental guest still reports one
execution CPU while the secondary can only serve IPI hooks. The
proof-of-concept run count of two host threads is independent of the
discovered count.

## Reproduction

Compile the standalone enumerator against the header from the applied
patch series, then compare it with `os.sched_getaffinity(0)` and run the
same guest boot under process-local affinity restrictions. For this host:

```bash
src=~/AROS-base-linux-x86_64-codex
build=~/aros-build-base-linux-x86_64-codex
artifacts="$build/bin/linux-x86_64/AROS/boot/linux"
dir=$(mktemp -d /tmp/aros-hostedsmp-h0-codex/topology.XXXXXX)
rtk proxy ~/aros-sdk/tools/disk-check.sh "$dir"
rtk proxy cc -std=c11 -O2 -Wall -Wextra -Werror \
    -I "$src/arch/all-unix/bootstrap" experiments/host-affinity.c -o "$dir/affinity"
for mask in 0,1,2,3,4,5,6,7 0 0,7; do
    rtk proxy taskset -c "$mask" "$dir/affinity"
    rtk proxy taskset -c "$mask" bash experiments/run-guest-up.sh \
        --kernel "$artifacts/kernel" --bootstrap "$artifacts/AROSBootstrap" --h2 signal
done
```

On a different host, derive the masks from that host's current affinity.
Run one count with the full mask, one with the first CPU, and one with
the first and last CPUs to exercise sparse IDs when available. CPU time
quota and physical socket or core layout are separate from this count.

| Linux affinity | Host enumerator | Experimental guest log | Boot |
|---|---|---|---|
| 0–7 | `count=8 0:0 1:1 2:2 3:3 4:4 5:5 6:6 7:7` | 8 | `up.CBnIMI` |
| 0 | `count=1 0:0` | 1 | `up.WfyZ8c` |
| 0,7 | `count=2 0:0 1:7` | 2 | `up.KR3aC4` |

All three boots passed the directed IPI round trip and one-CPU Exec
context check. The ordinary boot with the reference bootstrap also
passed (`up.u7M5TW`). The sparse test verifies the dense mapping in the
host enumerator. The experimental guest reports the count and does not
yet allocate its Exec CPUs from the map.

SHA-256 of the final guest boot artifacts:

```text
a10d107294852ef4981c096ff9bf835459d52d022769853d7b7ed8e26b2b2dad  AROSBootstrap
eb4232af7ef0fa866fae6432cd680c0c365a1f1275f5813444d6d3a1d1be431f  kernel
```

The numbered patch series reconstructed the tested source byte-for-byte.
Expanding the PC spinlock include reconstructed its original source
byte-for-byte. Native PC runtime testing remains outstanding.
