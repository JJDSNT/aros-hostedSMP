# X-1: stack-call thunk keeps %xmm0-%xmm7, submission evidence (2026-12-22)

**Submitted 2026-12-22:** aros-development-team/AROS PR #2871, from
`JJDSNT:claude/x86_64-stackcall-fp` (`1155207bc7`) into `master`.
On the owner's request the Claude attribution was removed: the description
footer, and the commit trailers (same tree, now `0a4d195b82`, force-pushed).

The owner authorised opening the X-1 pull request ahead of X-2 (2026-12-22),
once the targeted `guest-fpmath` check passed on the rebased version and
the patch's isolation was confirmed.

## The patch

- **Branch.** AROS branch `claude/x86_64-stackcall-fp` at `1155207bc7`, one
  commit on upstream master `d02e9b6ff6`, the master fetched on 2026-12-22.
- **Change.** Only `arch/x86_64-all/include/aros/genmodule.h` (+26 -1):
  - the thunk saves and restores `%xmm0`-`%xmm7` around
    `__aros_setoffsettable()`;
  - the comment explains why;
  - the copyright year becomes 1995-2026 (PULL_REQUESTS.md checklist
    item 2).
- **History.**
  - `8fc7da19bb` (M4) was cherry-picked as `a65d3354bd`; the patch-id is
    identical, `92a41881bb23`.
  - `1155207bc7` is `a65d3354bd` with only the copyright year changed.
    That is a comment line, so the objects and the test below are
    unchanged.
- **Isolation.**
  - Nothing else from the hosted SMP series is in the branch.
  - The branch builds the ordinary UP linux-x86_64 tree: the UP build of
    upstream plus `a65d3354bd`, with no SMP code.
  - The X-2 work is built on top of it (`claude/hosted-smp-c4`). It will
    be rebased onto the submitted commit, or onto upstream once the PR is
    merged.

## Root cause and earlier evidence

[M4 stack-call README](../M4/stackcall-fp/README.md):
- the causal chain;
- the SysMon / `decorator.library` SIGFPE;
- `guest-fpmath` before and after the fix, on 1 and 8 CPUs and on UP.

## Targeted check on the rebased version

- **Binary.** The C4 candidate, built on `a65d3354bd`:
  - SMP kernel `2f8a42d92bafc857`;
  - layer `smp-c4a`, every stack-call library rebuilt with the rebased
    thunk;
  - UP kernel from the UP build of upstream + X-1.
- **The layer has the new thunk.** In its `stdc.library`, 3454 stores of
  `%xmm0-7` to the stack, against 14 in the reference image's.
- **Why the check needs the SMP binary.** On UP, the first `cos()` is
  correct even without the fix: task storage set-up only uses a vector
  register on the SMP build (M4 table). So the discriminating case is the
  SMP build, and UP is the control.

| Configuration | Result | First `cos()` of a new task |
|---|---|---|
| full, 8 CPUs | PASS | 0.707106781187 |
| smp-one | PASS | 0.707106781187 |
| up | PASS | 0.707106781187 |

- **Logs:** `~/aros-hostedsmp-runs-claude/x1-fpmath/` (`fpmath.txt` and
  one `program-*.log` per run).
- **Negative control:** the M4 runs without the fix
  (`../M4/stackcall-fp/fpmath-*-before*.txt`), with the same patch-id. It
  was not repeated on the rebased tree: that would mean rebuilding every
  stack-call library without the fix, which the check does not need.

## Not done (stated in the PR)

- **No functional validation on native pc-x86_64.**
  - The file is shared by every x86_64 target, so the change applies there
    as well.
  - No pc-x86_64 image was built or booted with it, because QEMU is not
    installed on the host.
- **32-bit and big-endian targets are not affected.** The file is used only
  by x86_64, which is 64-bit little-endian.
- **On an unmodified upstream build the failure has not been observed.** It
  shows only when `__aros_setoffsettable()` clobbers a vector register, as
  in the hosted SMP build. The thunk still breaks the SysV x86_64 calling
  convention on every x86_64 target, because `%xmm0-%xmm7` are
  caller-saved argument registers.

## Review by Kalamatee (2026-12-22): rellib stub

- **Review.** "One change needed": `__AROS_GM_RELLIBFUNCSTUB()` in the
  same header saves the seven integer registers, calls
  `__aros_getoffsettable()` (an ordinary C function that reaches
  task.resource on a task's first call), restores them and jumps through
  the vector table. `%xmm0-7` are lost exactly as in the stack-call
  thunk. The stub is generated for the rellib modules (stdcio, bz2, png,
  tiff, graphics, partition).
- **Checked.** The header has exactly two `call` sites: the stack-call
  thunk (already fixed) and the rellib stub. `__AROS_GM_LIBFUNCSTUB` only
  jumps. The review is correct.
- **Prepared, not pushed.** Commit `e4838763a0` on
  `claude/x86_64-stackcall-fp`, after `0a4d195b82`, with no attribution.
  - The same 128-byte reservation and `movdqu` save and restore around
    the call, with a header comment as for the stack-call thunk.
  - Owner's suggestion: the copyright sign was a Latin-1 `©`, the file's
    only non-ASCII byte. It is now spelled `(C)`, as in most of the tree
    (4446 files against about 590), and the file is ASCII.
- **Check.** The pair's cross compiler expanded the macro into a stub.
  Its disassembly shows the eight saves, the call, the eight restores and
  `add $0x80,%rsp` before the pops. `%r11`, which holds the vector base,
  is untouched by the restores. The stack is 16-byte aligned at the call
  (8 + 56 + 128).
- **Squashed (owner).** The two commits became one, `8567a56d18`, on
  `d02e9b6ff6`, titled "x86_64: keep the floating-point argument registers
  across library entry stubs". It has the same tree as the two-commit
  version and no attribution.
- **Build check (`PULL_REQUESTS.md`: build the affected components).**
  - A full build of the ordinary linux-x86_64 tree at `8567a56d18`
    succeeded in 20 minutes with no errors (UP build dir,
    `build-x1s.log`).
  - Before it, the objects left from the SMP work (`host_smp`, the old
    `kernel`) were removed (`stale-x1s.log`).
  - All 2043 `*_relstub.o` contain the `%xmm0-7` save and restore,
    checked by disassembly (e.g. `png_write_chunk` in png.library).
- **Not covered.** No runtime test reaches a rellib function with a
  floating-point argument on a task's first call. The reply says so.
- **Published (owner's go, 2026-12-22).**
  - Force-push with lease, `0a4d195b82` to `8567a56d18`, on
    `claude/x86_64-stackcall-fp`. PR #2871 now has 1 commit.
  - Reply posted: https://github.com/aros-development-team/AROS/pull/2871#issuecomment-7950947748
  - The PR title and body still describe only the stack-call thunk.
