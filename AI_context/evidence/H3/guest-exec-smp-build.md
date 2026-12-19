# Opt-in Linux x86_64 hosted Exec SMP build

The opt-in build configures Linux x86_64 with
`--enable-target-variant=smp`, which generates `__AROSEXEC_SMP__`.
The kernel selects the shared x86 scheduler and the Exec platform
supplies its running-list publication, park and evict operations.
The boot CPU keeps private scheduler state for the named fields that SMP
replaces in the generated ExecBase header. The regular configuration
still uses the ordinary hosted scheduler and diagnostic.

The opt-in build keeps one scheduler-owned CPU while secondary
admission, reschedule delivery and per-CPU preemption still need
integration. H2 requests are refused for this configuration, since
the H2 task deliberately stays outside the scheduler's lists.

The first compile diagnostics found private ETask and ExecBase type
dependencies and the SMP names of the reserved ExecBase fields. The
shared scheduler now includes the private declarations from the
AROS side, while the hosted callback continues to use only its private
slot. Early dependency scans in the clean build also preceded generated
kernel and hostlib headers.

The first linked kernel left `krnSysCallReschedTask` undefined, which
the bootstrap loader reported in `up.KmYcG9`. The revised Exec uses the
native x86 task-state transition routine with a hosted interrupt guard.
The first loadable build reached dispatch and idle, then timed out in
`up.X18obb` after task.resource reported invalid tasks on its lists.
The trace in `up.xToP9E` found tasks already linked on Wait with state
`TS_INVALID`, including tasks with pending signals. The hosted syscall
switch had fallen through to the retirement branch. The final patch
gives an ordinary switch its own dispatch and detaches self-removing
tasks from Running before their contexts are destroyed.

The public layout probe compares six structure sizes and ten selected
field offsets using the same pinned cross compiler and headers from
both builds. It treats the SMP reserved replacement for `ThisTask` as
the same slot. All 16 measurements matched.

## Reproduction

Apply patches 0001–0028 to the pinned source and configure a registered
variant build directory alongside the ordinary build. From that directory,
using the qualified hosted x86_64 pair:

```sh
src=$HOME/AROS-base-linux-x86_64-codex
pair=$HOME/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image
"$src/configure" --target=linux-x86_64 --enable-target-variant=smp \
    --with-aros-toolchain=yes --with-aros-toolchain-install="$pair/crosstools" \
    --disable-crosstools --with-portssources="$HOME/aros-sdk/ports-sources"
make -j4 kernel-link-unix
```

For the layout check, compile `experiments/exec-public-layout.c` with
the pinned `x86_64-aros-gcc`, selecting each build's `gen/include`
directory with `-isystem`. Compare the name and size columns from
`nm -S --defined-only` for the `layout_` symbols.

The kernel is produced under `bin/linux-x86_64-smp/AROS/boot/linux-smp`.
Run `experiments/run-guest-up.sh --kernel PATH --bootstrap PATH`
with that kernel and the bootstrapping artifact from the normal Linux
placement checkpoint. This overlay uses the reference guest's other
modules. It is a one-CPU qualification, with native PC and multiple
online hosted CPUs outside the matrix.

The local AROS checkpoint is `48cdb5eaa99c6d53aa3b75b55b5274566ec103a1`
on `codex/hosted-exec-smp-build`. All 28 patches reapplied with
whitespace checking and reconstructed the 48 affected files byte-for-byte.

| Mode | Run | Result |
|---|---|---|
| Opt-in SMP scheduler on CPU 0 | `up.gtnH9W` | Boot, guest query, Exec preemption, XMM15 and errno passed. |
| Opt-in SMP scheduler with C-Ray | `up.dG64hf` | Matching 128×128 pixel data with one and two workers. |
| H2 request in the SMP build | `up.7QmrOI` | Expected exit 1 with an explicit refusal before guest startup. |
| Normal uniprocessor build | `up.MxN7iB` | Boot, guest query and context tests passed. |
| H2 signal diagnostic in the uniprocessor build | `up.r8dEqF` | Existing handoff, IPI and context matrix passed. |

The SMP builds reported one online guest CPU. The kernel used the
secondary placement bootstrap with hash
`8a22d358d8f49268e0048b0b3e522237e4571c8f4e4afee151cfd000b47db922`.

```text
b47fe46ee8af00ad0a9521bebb4ad183f50899e4d06da1a28c9f3d1be8d22223  kernel (SMP)
c372c0d50f205daf3205e3152a23b99329675b1c22816fcec786ac4f61f81c20  kernel (UP)
```
