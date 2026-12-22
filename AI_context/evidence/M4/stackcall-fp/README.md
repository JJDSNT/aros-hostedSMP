# M4: a window drawn on the SMP build stops input.device (stack-call thunk)

Found 2026-12-21, at the start of M4, the first time SysMon was opened on
the SMP build. AROS fix: `91b1601d7a` "x86_64: keep the floating-point
argument registers across a stack-call entry", branch
`claude/hosted-smp-m4`.

## Symptom

Opening any window on the SMP build stops `input.device` with a software
failure:

```
Error: 0x8000000B - Line 1111 (F) Emulator/Coprocessor error
Module decorator.library ... Function FillMemoryBufferRGBGradient Offset 0x20A
```

Trap 11 is SIGFPE (`[KRN] Trap signal 8`). The screen captures and the
serial log are in this directory (`sysmon-*-before.png`,
`serial-full8-before.txt`).

It is not new:
- every SMP-Crash run since the M2 work (2026-12-20) has the same failure
  just after the deliberate crash, when the crash requester draws its
  window;
- the harness did not look for alerts outside the test, so no earlier
  milestone noticed it.

It is not related to concurrency.

| Configuration | SysMon opens | `guest-fpmath` (first `cos()` of a new task) |
|---|---|---|
| reference image, UP kernel of the pair | yes | correct |
| UP kernel of this series (`37a5e11f`), pair modules | — | correct |
| SMP kernel and SMP layer, **one** CPU | **no**, the failure | **NaN** |
| SMP kernel and SMP layer, 8 CPUs | **no**, the failure | **NaN** |
| SMP, one CPU, the pair's `stdc.library` swapped in | **no** | — |
| SMP, with the stack-call libraries rebuilt with the fix | **yes** (8 CPUs) | correct |

## Causal chain

1. **Where the divide by zero is.** `FillMemoryBufferRGBGradient()`
   (workbench/libs/decorator/drawfuncs.c) computes
   `vx = (int)(-cos(rad)*0xff)` and `vy = (int)(sin(rad)*0xff)`, then
   divides by `t = -yw*vx + xw*vy`. The fault is `idiv %r9d` with
   `r9 = 0`. That needs `vx = vy = 0`, which correct `cos()` and `sin()`
   values cannot give.
2. **The first call returns garbage.** `guest-fpmath` shows that in a
   newly created task the first `cos()` returns NaN; `sin()` and a
   second `cos()` are correct. The task's initial floating-point state is
   the same on UP and SMP: MXCSR 1f80, FCW 037f, empty x87 stack. After
   the bad call, MXCSR has only the precision flag, so the NaN was
   passed in, not computed.
3. **The thunk.** `decorator.library` calls `cos()` through
   `stdc.library`. Its entry is the stack-call thunk
   (`__AROS_GM_STACKCALL`, arch/x86_64-all/include/aros/genmodule.h,
   d3815c2f64, 2012):
   - it pushes `%rax` and the six integer argument registers;
   - it calls `__aros_setoffsettable(base)`;
   - it restores them and jumps to `cos`.

   The floating-point argument registers `%xmm0`-`%xmm7` are not kept,
   although the SysV ABI makes them caller-saved.
4. **Why only the first call, and only on SMP.**
   - On a task's first call, `__aros_setoffsettable()` sets up the
     task's storage. That is `SetTaskStorageSlot()` in task.resource,
     which allocates the slots and takes the task's slot lock.
   - On the SMP build that path uses a vector register; on the UP build
     it does not.
   - Later calls take a shorter path that leaves `%xmm0` alone.

Classification:
- **contract fix in shared code**: the x86_64 thunk breaks the calling
  convention;
- an **upstream defect**, latent since 2012, that the SMP build exposes.

Not hosted-specific: any x86_64 build whose task-storage path touches a
vector register is affected, native pc SMP included (by reading; not
run).

## Fix

The thunk also saves `%xmm0`-`%xmm7` (128 bytes, `movdqu`) around the
call and restores them. The stack is 16-byte aligned after the seven
pushes, and stays aligned for the call. Nothing else changes.
- **Rebuilt modules.** Only the libraries with a stack-call interface
  carry the thunk: stdc, stdcio, posixc, z1, png, bz2, and tiff (not
  part of this SMP build).
- **Other modules.** Their code does not change; the macro is used only
  in those libraries' start code.
- **UP build.** The same libraries change, and nothing else does; the UP
  kernel does not change.

## Controls

- **Negative** (the layer as of M3): SysMon fails on 1 and 8 CPUs, and
  `guest-fpmath` returns NaN. `guest-fpmath` deliberately counts a NaN as
  a failure (an earlier version of the test let it pass, which is
  recorded in `fpmath-full8-before-first.txt`).
- **Positive** (the same layer with the six rebuilt libraries):
  `guest-fpmath` is correct, and SysMon opens on 8 CPUs with no alert
  (`sysmon-full8-fixed.png`).

## Remaining

- **The harness.** It must fail a run that raises an alert it did not
  ask for. M4 adds this check: SMP-Crash expects only its own victim's
  alert.
- **Not explained.** Which instruction on the SMP task-storage path uses
  the vector register (the ABI allows it; the fix does not depend on it).
