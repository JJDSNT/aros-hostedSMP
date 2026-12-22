# Contrib PR candidate: C-Ray counts the CPUs on AROS

**Status:** ready, awaiting the owner's approval to submit. Nothing has
been sent.

**Target:**
[aros-development-team/contrib](https://github.com/aros-development-team/contrib),
`gfx/c-ray/src/utils/platform/capabilities.c`. The patch
[0001-c-ray-count-cpus-on-aros.patch](0001-c-ray-count-cpus-on-aros.patch)
applies with `git apply` to the local Contrib clone at `3ad0e5cb1`.
`gfx/c-ray` has not changed there since `918b13c748`, the revision the
M4 tests built.

## Proposed commit message

    c-ray: count the CPUs on AROS

    getSysCores() asked sysconf(_SC_NPROCESSORS_ONLN) only on Linux and
    returned 1 elsewhere, so on AROS C-Ray rendered with one worker
    thread (plus its two helpers) whatever the machine had. AROS posixc
    answers _SC_NPROCESSORS_ONLN from processor.resource, so use it on
    AROS as on Linux.

## Proposed PR description

> **What.** C-Ray's `getSysCores()` falls back to 1 on AROS, so the
> renderer uses one worker thread by default on any SMP AROS. This makes
> AROS take the `sysconf(_SC_NPROCESSORS_ONLN)` branch that Linux uses;
> AROS posixc answers it from processor.resource.
>
> **Tested** on Linux hosted x86_64 AROS, built with the hosted toolchain
> and started without `-j`:
>
> | Kernel | Unpatched | Patched | Image |
> |---|---|---|---|
> | uniprocessor | — | 1 worker thread | identical |
> | SMP, 8 CPUs (experimental hosted SMP) | 1 worker thread | 8 worker threads | identical |
>
> Native SMP AROS (pc-x86_64) was not tested. The change only selects a
> branch that already exists, and `sysconf()` is the same posixc code
> there.

The table describes runs on an experimental hosted SMP build that is not
upstream yet. The owner decides whether to mention it, or to test on
native pc SMP (QEMU) first and cite only that.

## Evidence

All on the frozen M4 binaries. The scene is `scene.json`, 128×128,
16 samples, `-t 32x32 -c 0`, with no `-j`, started through RunOn ANY.

| Run | C-Ray | Kernel | Threads | Pixel data (sha256 of the decoded image) | Alerts |
|---|---|---|---|---|---|
| `up.ijFHgt` | patched (`85da4d97`) | UP | 1+2 | `81c4cf879c5fd399` | 0 |
| `up.ldXNHT` | patched | SMP, 8 CPUs | 8+2 | `81c4cf879c5fd399` | 0 |
| `up.2acYzd` | **unpatched** (`602f3915`, same build, no patch): negative control | SMP, 8 CPUs | **1+2** | — | 0 |

- `81c4cf87…` is the H6 reference image of milestones 2-4.
- Logs are in [evidence/](evidence/).
- The full scaling measurements, with the patched C-Ray and RunOn, are
  in the [M4 report](../../AI_context/evidence/M4/m4-report.md), M4-2.

## Pending before submission

- The owner's approval of the text above.
- Optional: a native pc-x86_64 SMP run under QEMU, once that environment
  exists (C4-7).
- Check against contrib master at submission time. The local clone has
  not been fetched since it was made.
- The PR is opened from a fork branch with the owner's GitHub account, by
  the owner or on the owner's explicit instruction.
