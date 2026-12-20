# Secondary dispatch owns its quantum timer

[Patch 0041](../../../patches/aros/0041-arm-hosted-secondary-quantum-on-dispatch.patch)
cancels the outgoing CPU 1 timer on entry to dispatch and
arms the next timer when restoring a dispatched task. CPU 0 keeps its
existing global timer. The dispatch probe uses a fixed 5 ms slice. The
persistent path converts the configured Exec quantum and guest VBlank
frequency to nanoseconds.

The first bootstrap task still arms the timer explicitly because the
bootstrap enters it directly. The peer has no timer setup. For the
round trip to pass, dispatch must arm the peer's timer, the peer must be
preempted and the first task must recover XMM15 and errno. The first
task then cancels the timer for its resumed dispatch before teardown.
The proof still runs during bounded startup.

## Reproduction after a host restart

The old opt-in build and scratch run directories under `/tmp` were
absent after a restart. The source checkpoint, patches and prior
[results](logs/README.md) remained in Git. The replacement build is
registered as `~/aros-build-hostedsmp-linux-x86_64-codex` in the SDK
workspace registry.

Apply patches 0001–0041 to `4bdb4827f9` in the registered source tree.
The local checkpoint is `be3273a2e3b1cfcf2e68ef6c85ce0d327bf67b55`.
Strict reapplication reconstructed all 54 changed source files.
Configure the registered durable build directory with the pinned hosted
pair and build the kernel.

```sh
sdk=$HOME/aros-sdk
src=$HOME/AROS-base-linux-x86_64-codex
pair=$sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image
build=$HOME/aros-build-hostedsmp-linux-x86_64-codex
"$sdk/tools/disk-check.sh" "$build"
cd "$build"
"$src/configure" --target=linux-x86_64 --enable-target-variant=smp \
    --with-aros-toolchain=yes --with-aros-toolchain-install="$pair/crosstools" \
    --disable-crosstools --with-portssources="$sdk/ports-sources"
make -j8 kernel-link-unix
```

Use the prior [overlap bootstrap](guest-bootstrap-overlap.md) from the
ordinary build. The new kernel is
`$build/bin/linux-x86_64-smp/AROS/boot/linux-smp/kernel`.
Run `experiments/run-guest-up.sh --exec-smp-one --h2 signal` with those
artifacts. Repeat with `taskset -c 0,7` and use the pipe transport as
a control. Persistent CPU admission remains open.

## Guest results

All eight runs passed. The secondary peer was preempted with its
dispatch-owned timer in the full, sparse and single eligible CPU
masks. The ordinary boot still reported one CPU and passed the
preemption, XMM15 and errno controls. C-Ray was outside this matrix.
[Retained matrix output](logs/dispatch-quantum-matrix.txt)

| Configuration | Run | Result |
| --- | --- | --- |
| Opt-in with signal IPI | `up.spr1uf` | Both switches and restored context |
| Opt-in with signal IPI and mask `0,7` | `up.GGhMxw` | Both switches and overlap on Linux CPUs 0 and 7 |
| Opt-in with signal IPI and mask `7` | `up.pPz3vM` | Both switches with no distinct-CPU overlap |
| Opt-in with pipe IPI | `up.sMUFoR` | Bootstrap ownership control |
| Opt-in without H2 | `up.qBTHcP` | Single-CPU preemption control |
| Ordinary without H2 | `up.iwNy9g` | Exit 0 |
| Ordinary with signal IPI | `up.AUW8dB` | Exit 0 |
| Ordinary with pipe IPI | `up.J9YGnp` | Exit 0 |

The rebuilt opt-in kernel SHA-256 was
`dbbb305fc816cb51ef082eda2ed4241a89143369cc6375acd71e3e4822e3fcaf`.
The ordinary kernel and bootstrap hashes matched the
[previous checkpoint](guest-bootstrap-overlap.md#guest-results).
