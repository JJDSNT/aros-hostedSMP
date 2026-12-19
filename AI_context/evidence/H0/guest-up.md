# H0 hosted single-CPU guest baseline — 2026-12-18

Linux hosted x86_64, little-endian. The guest lower layer is the qualified
`2026-12-12-37ec9a91d0-image` pair, AROS revision
`37ec9a91d0019d6b86d0e383377b3b87d8c6763e`. The guest application was
built with the pair's GCC 10.5.0. Host: Linux
6.18.58.1-microsoft-standard-WSL2 x86_64, glibc 2.39, allowed CPUs 0–7,
`cpu.max` of `max 100000`.

Run from the project directory with the Codex H0 workspace registered in
the SDK registry and with local Xvfb access:

```bash
rtk proxy bash experiments/run-guest-up.sh
```

The [runner](../../../experiments/run-guest-up.sh) checks disk space, resolves
the pair, compiles the [guest test](../../../experiments/guest-up.c) and runs
the original bootstrap and kernel via `xvfb-run -a` with a 60-second deadline.
Overlayfs keeps guest writes in a per-run upper layer. The standard startup
invokes the test via the overlay's User-Startup. The runner checks host
exit status, AmigaDOS return statuses and guest output.

Four reference boots completed (`up.L1Dm6w`, `up.XWKtQ1`, `up.HoYdiA`,
`up.JlDgVf`).
Each reported Kickstart 51.51 and Workbench 40.0, ran the guest test and
shut down with host exit 0. Every reference run produced:

```text
count=1 cpu=0 expected=1
PASS: guest CPU query and DOS Delay
accepted
count=1 cpu=0 expected=2
rejected
```

The first build attempt used ISO C11 and hit the SDK inline headers' GNU
`asm` requirement. The runner uses GNU C11 with warnings as errors.
The sandboxed startup entered the emergency shell after the display driver
failed to initialize. Runs with normal local Xvfb access succeeded. The
guest test checks that `Delay(1)` returns. Tick rate, scheduler preemption
and native SMP behavior require separate tests.

Run manifests and overlays are under `/tmp/aros-hostedsmp-h0-codex`.
SHA-256 identities recorded at run time:

```text
d0cc726d29c802e9dbd5fff597cd28e2be00d2d2a6d775794ab3d0e943507180  AROSBootstrap
8e76fe85608f499966496d43ce699b38c297526069135f8beea43871628c8596  kernel
e80e1d3e4bd75f06646fff86998b49f5d7f8cde6d4a3bb6cc2096e73471fd023  guest-up.c
```

## Incremental source build

The registered Codex source tree was clean and detached at
`4bdb4827f9d4103be334f62381a2b6b618a5a711`. The build was configured for
`linux-x86_64` using the active pair's versioned crosstools directory, with
`--with-aros-toolchain=yes --disable-crosstools`. The generated
`aros/config.h` defines the platform SMP capability macro and leaves
`__AROSEXEC_SMP__` undefined.

```bash
rtk proxy ~/aros-sdk/tools/disk-check.sh ~/aros-build-base-linux-x86_64-codex
rtk make -C ~/aros-build-base-linux-x86_64-codex -j4 kernel-kernel
rtk proxy ~/aros-sdk/tools/disk-check.sh ~/aros-build-base-linux-x86_64-codex
rtk make -C ~/aros-build-base-linux-x86_64-codex -j4 kernel-link-unix
```

Both targets exited 0. The latter produced `bin/linux-x86_64/AROS/boot/linux/kernel`
in the base build, SHA-256
`1735c227005373a33c14f98de1357fc4ef81ce1e75ccccc3e823e6527a1302aa`.
This was an incremental module build and link.

```bash
rtk proxy bash experiments/run-guest-up.sh --kernel \
    ~/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/AROS/boot/linux/kernel
rtk proxy bash experiments/run-guest-up.sh
```

The rebuilt kernel passed the same test and negative control in
`up.I21bGx`, and the subsequent reference boot `up.JlDgVf` also passed.
The rebuilt kernel was copied into the overlay and booted with the reference
bootstrap, modules and userland. The kernel copied into the upper layer
matched the build hash, and the reference kernel retained its original hash.
The native SMP reference remains untested. The kernel overlay is the
repeatable Linux hosted control for kernel-only changes.
