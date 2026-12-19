# C-Ray and SysMon data-source baseline — 2026-12-19

[C-Ray](https://github.com/aros-development-team/contrib/tree/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/c-ray)
is an AROS Contrib CPU path tracer with local pthread workers. The AROS
[build recipe](https://github.com/aros-development-team/contrib/blob/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/c-ray/mmakefile.src)
links pthread. The [argument parser](https://github.com/aros-development-team/contrib/blob/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/c-ray/src/utils/args.c)
supports `-j` and limits it to twice
[the detected CPU count](https://github.com/aros-development-team/contrib/blob/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/c-ray/src/utils/platform/capabilities.c),
which falls back to one on AROS in this revision. Contrib also contains
[POV-Ray](https://github.com/aros-development-team/contrib/tree/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/povray).
C-Ray is the verified one-and-two-worker candidate.

Built C-Ray v0.6.3 for Linux hosted AROS x86_64, little-endian, from
Contrib `918b13c7488849e71a8d9a8abd5e0e46bb9d521d`. The build uses
the source list and pthread dependency from its AROS recipe with
GCC 10.5.0 and the `2026-12-12-37ec9a91d0-image` SDK pair. The test
uses the bundled `simple.json` sphere, 128×128 pixels, 16 samples and
32×32 tiles. Each render uses local workers only.

| Guest | Run | Result |
|---|---|---|
| Reference image, one Exec CPU | `up.Lvp4iG` | C-Ray reported one and two workers. Both renders completed and produced matching image data. |
| Experimental kernel and bootstrap, one Exec CPU | `up.w7Tfq3` | The directed IPI and context checks passed. Both C-Ray worker counts produced the same image data as the reference. |

Both boots queried the interfaces used by SysMon. The processor resource
reported one processor, accepted logical CPU 0 and refused the next ID.
The hosted load query returned 0. The reference image contains
`SYS:System/SysMon`. These checks exercised its data source; a later
SMP run must verify the graphs under controlled load.

The four PNGs differ in metadata. The decompressed image data from their
IDAT chunks has SHA-256
`81c4cf879c5fd399c0ceb5548446d42ce19c8cfb88d013bbc755a5aa2c40fdc9`
in every case. The scene SHA-256 is
`e578be9064b2c349f026af594b4badf95bfe4ca56fd062b7b2cd8ffcfe9e1e3d`.
The standard and experimental runs both exercise one-CPU Exec. Neither
run measures concurrent rendering across vCPUs.

## Reproduction

Use a registered Contrib checkout at the revision above:

```bash
src=/tmp/aros-hostedsmp-h0-codex/contrib-render-codex
build_output=$(rtk proxy bash experiments/build-c-ray.sh "$src")
c_ray_build_dir=${build_output#Build directory: }
rtk proxy bash experiments/run-guest-up.sh \
    --c-ray "$c_ray_build_dir/c-ray" --scene "$src/gfx/c-ray/simple.json"
```

For the experimental variant, add the bootstrap and kernel paths and
`--h2 signal`. The historical pair of artifacts uses the project
runner at `cdc56af`; newer artifacts can use the current runner.
See [the guest IPI run](../H2/guest-ipi.md) for the build.
Run manifests, logs and overlay output are under
`/tmp/aros-hostedsmp-h0-codex`.

The first trial supplied an output directory as an argument before the
scene. C-Ray selected it as the input, read zero bytes and trapped while
loading the scene. The runner now supplies the scene first and gives each
render a complete PNG filename.
