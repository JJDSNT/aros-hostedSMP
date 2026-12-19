# Shared x86 scheduler on Linux hosted CPU 0

The numbered AROS patches through
[0015](../../../patches/aros/0015-keep-hosted-idle-handoff-in-shared-scheduler.patch)
build the bootstrap and kickstart kernel on the registered Codex
Linux x86_64 base. Only those two artifacts overlay the
`2026-12-12-37ec9a91d0-image` reference guest. The ordinary boot
keeps the generic hosted scheduler. Experimental H2 signal and pipe
boots exercise the x86 scheduler body shared with the native PC port.
The tested source is local AROS checkpoint
`795266207c72adf7740fea488313388769d33b22` on `codex/hosted-smp-h3`.

The isolated CPU 1 check runs in the existing IPI callback with its
interrupt mask in effect. It uses the normal Exec library entry points
`FindTask(NULL)`, `Disable`/`Enable` and `Forbid`/`Permit`.
The test holds a temporary task pointer only while checking the private
slot, and checks nest counts, quantum, remaining slice and switch flags.
CPU 0 compares its task pointer and scheduler fields before and after.
Its public ExecBase fields remain the compatibility source for CPU 0.

The shared scheduled path keeps the hosted task launch hook and enters
the ordinary signal wait when no task is ready. The guest context test
exercises preemption and preservation of XMM15 and errno across real
Exec tasks on CPU 0. C-Ray is a guest pthread regression. The private
CPU 1 test does not place its temporary task on any Exec list.

## Reproduction

Apply the numbered patch series to the recorded AROS base, then:

```bash
build=~/aros-build-base-linux-x86_64-codex
rtk proxy ~/aros-sdk/tools/disk-check.sh "$build"
rtk proxy make -C "$build" -j4 kernel-bootstrap-hosted
rtk proxy ~/aros-sdk/tools/disk-check.sh "$build"
rtk proxy make -C "$build" -j4 kernel-link-unix
artifacts="$build/bin/linux-x86_64/AROS/boot/linux"
run() {
    rtk proxy bash experiments/run-guest-up.sh \
        --kernel "$artifacts/kernel" --bootstrap "$artifacts/AROSBootstrap" "$@"
}
run --h2 signal
run --h2 queue
run
run --h1 park
run --h1 fail-startup
rtk proxy bash experiments/run-guest-up.sh --kernel "$artifacts/kernel"
```

The [C-Ray baseline](../H6/c-ray-sysmon-baseline.md) gives the additional
renderer arguments.

## Results

| Mode | Run | Result |
|---|---|---|
| Directed IPI | `up.M1j0eW`, `up.vCGGjl` | Exit 0. Both native IPI directions passed; private Exec state and shared scheduler dispatch were observed. |
| Pipe IPI | `up.M4lVKa` | Exit 0. The same private state and shared scheduler checks passed. |
| H3 with C-Ray | `up.yAssZD` | Exit 0. C-Ray reported one and two local pthread workers and produced matching 128×128 PNG image data. |
| Regular boot, rebuilt artifacts | `up.7R8oXF` | Exit 0. The ordinary scheduler passed the preemption and context checks. |
| H1 parked mode | `up.7Tmo0R` | Exit 0. The secondary started and joined; the ordinary scheduler remained active. |
| H1 injected failure | `up.p3ZvNm` | Expected exit 1. The secondary joined before guest startup. |
| Reference bootstrap | `up.Bck9u7` | Exit 0. The rebuilt kernel passed the ordinary boot with the older private bootstrap interface. |

Every successful boot reported one scheduler-visible CPU and passed the
two-task preemption test. This matrix did not observe an empty ready
queue. Patch 0015 leaves that case on the hosted signal-wait path,
which still needs a test that reliably produces an empty queue.
The PC wrapper reconstructs the original scheduler body exactly with
its original affinity predicate and idle policy. Native PC execution
was outside the test matrix.

Reapplying patches 0001–0015 to the pinned AROS base produced exactly
the tested source files. The boot artifacts have these SHA-256 hashes:

```text
2b548d8459d86cab2243b505aa1a6bf132d10461125d6b6c44eb8bb94d6b2788  AROSBootstrap
96f942b297887bd0ba190cec0a71d8db94600bbdbc0b7e460cff2d1820376266  kernel
```
