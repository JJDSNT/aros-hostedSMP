# Large-file read hang in M4 runs: BUG-0002 (overlayfs copy-up and SIGALRM)

Claude, 2026-12-22, at the owner's request. **Investigation only.** No new
fix is developed here. Earlier evidence on this M4 symptom:
- runs `up.2zJiEl`, `up.LL3bOA`, `up.KXczHf`, `up.lgiu2K`;
- `Copy` and `Sha256Sum` of `SYS:Libs/mesa3dgl26-3.library`
  (25,428,800 bytes) never return;
- seen on SMP, on our UP kernel and on the pinned pair's own kernel;
- 12 MB files pass.

## Previous investigation (recovered, not repeated)

BUG-0002 was found on 2026-12-15 in aros-modelhub / aros-inference work
(E7).
- **Record:** `~/aros-modelhub/AI_context/bugs.md`, BUG-0002.
- **Evidence:** `~/aros-modelhub/AI_context/evidence/express-ii/e7/bug-0002/`
  (`results.txt`, `host-copy-up.c`, `host-open-audit.c`).
- **Follow-up:** `AI_context/followup.md`, "E7 resume checkpoint".

**Its findings:**
- The Unix emul-handler opens an existing file with `O_RDWR` even for a DOS
  read.
- On a file in an overlayfs lower layer, that open copies the file up
  before it returns.
- The hosted timer.device's periodic `SIGALRM` (5 ms) interrupts the
  copy-up. With `SA_RESTART`, the open is restarted and starts again,
  indefinitely.
- **Controls:**
  - a read-only bind or a private upper copy of the file: passes;
  - `O_RDONLY` at that call: passes;
  - masking only `SIGALRM` across the open: passes;
  - masking `SIGVTALRM` or `SIGIO` instead: still hangs;
  - a 20 ms timer: completes.

**Candidate fix:**
- **Where:** JJDSNT/AROS branch `codex/hosted-overlay-open`, commit
  `509de0b3eb`, "Defer hosted Linux timer interrupts across writable
  open".
- **What it does:** in `arch/all-unix/filesys/emul_handler/emul_host.c`
  `DoOpen()`, on Linux, it brackets with `Disable()`/`Enable()` a host open
  that is `O_RDWR` without `O_TRUNC`. It also keeps the host errno across
  `Enable()`.
- **Status: not qualified.**
  - The module linked, but its overlay smoke reached the emergency Shell,
    where `Execute` and `EndCLI` returned "object not found". No probe ran.
  - The next control recorded there (an unmodified handler built from the
    same tree and configuration) was never run. It is needed to tell build
    compatibility from the change.

## Checks against this project (2026-12-22)

| Question | Answer | Where |
|---|---|---|
| Does the emul-handler open with `O_RDWR` when the consumer only reads? | **Yes.** `ACTION_FINDINPUT` (DOS `Open(MODE_OLDFILE)`, used by Copy, Sha256Sum, LoadSeg…) passes `ACCESS_WRITE`; `DoOpen()` makes every access but `ACCESS_READ` an `O_RDWR`. Unchanged by this project. | `arch/all-hosted/filesys/emul_handler/emul_handler.c:820-827`, `arch/all-unix/filesys/emul_handler/emul_host.c:468-471` |
| Does our layer infrastructure use overlayfs? | **Yes.** `run-guest-up.sh` mounts each guest as overlayfs: lower layers are `[smp layer:]pair/guest`, upper is `run/upper`, in a user and mount namespace; the manifest records `storage=overlayfs`. | `experiments/run-guest-up.sh:164-183` |
| Is the hosted timer still 5 ms with `SA_RESTART`? | **Yes.** timer.device arms `ITIMER_REAL` at `1/(VBlankFrequency × VBlankTicks)` = 5 ms, and the kernel installs `core_IRQ` for `SIGALRM` with `SA_RESTART`. Neither changes in M2-M4: 0070/0071 touch the per-CPU slice timers, not this one. | `arch/all-unix/timer/timer_init.c:206-222`, `arch/all-unix/kernel/kernel.c:747-805` |
| Do opened files get copied up? | **Yes.** After a boot, `upper/Libs` holds every library the boot opened (asl, icon, locale…), copied up from the lower layers, though nothing wrote them. | `up.eFycdK/upper/Libs` |

## Reproduction on this file

**Host, outside AROS.** The December reproducer
([host-copy-up.c](host-copy-up.c), unchanged) ran on a fresh overlay of the
pinned pair's guest per attempt, mounted as the harness mounts it, with an
8 s timeout.

| File | none (no timer) | restart (5 ms, `SA_RESTART`) | no-restart (5 ms) |
|---|---|---|---|
| `mesa3dgl26-3.library` 25.4 MB | opened, 0 ticks, 0.27 s | **no return in 8 s** | `EINTR` after 1 tick |
| `m68kemu.library` 12.3 MB | opened, 0.08 s | opened after 2 ticks | `EINTR` after 1 tick |

The 12 MB file passes and the 25 MB one hangs, as in the guest.

**Guest** (frozen `artifacts-m4`, same startup:
`Copy SYS:Libs/mesa3dgl26-3.library RAM:mesa`, then `Sha256Sum`):

| Run | File in | Result |
|---|---|---|
| `up.eFycdK`, SMP | lower layer (normal) | **hangs**: "copy start", then nothing until the harness timeout |
| `up.Vt3POn`, SMP | run's upper (placed before boot: no copy-up) | copied within the same second, rc 0, sha256 `6b8f4013…` = the host file |
| `up.gpQSsY`, UP | run's upper | the same: rc 0, same sha256 |

Logs: [smp-lower.log](smp-lower.log), [smp-upper.log](smp-upper.log),
[up-upper.log](up-upper.log); startups `startup-*.txt`.

## Conclusion

**The M4 large-file hang is BUG-0002.**
- All three conditions of the earlier root cause hold here.
- The host reproducer hangs on this very file, and only on the large one.
- In the guest, removing only the copy-up (same file, same binaries, same
  timer) removes the hang, on SMP and UP.
- It is not an SMP defect, and not a defect of this series.
- It is a platform defect: the hosted Unix emul-handler opens with
  `O_RDWR` for reads, which interacts with overlayfs copy-up and the 5 ms
  `SA_RESTART` timer.

**Scope.**
- It affects any hosted AROS whose files sit in an overlayfs lower layer:
  - our test harness;
  - containers;
  - possibly WSL setups.
- It does not affect a plain host directory: no copy-up happens there.
- In our runs it also means every boot copies up every file the guest
  opens. Harmless for small files, but it is wasted I/O and upper-layer
  space.

**Not established.** No link is known to the open M4 item (the EMU task
out of stack limits under host load). The EMU task is the emul-handler, so
it deserves a check later, but nothing here shows a link.

## Decisions left to the owner

- Whether to resume the candidate fix `509de0b`:
  1. first the control recorded in December (unmodified handler from the
     same build);
  2. then its acceptance plan (Open/Read, Version, LoadSeg, OpenLibrary on
     a lower-layer file, writes, protected files, creation and truncation).
- Alternatives to weigh at that point, none developed:
  - open `O_RDONLY` and reopen `O_RDWR` only at the first write: a
    semantic change of `MODE_OLDFILE` handles;
  - `Disable()` across the open, which is the candidate: on SMP it does
    not mask `SIGALRM` delivery in the host. Only CPU 0 takes `SIGALRM`,
    and the open runs there because the EMU task is placed on CPU 0. That
    needs checking before it is relied on.
- Where the contribution belongs: BUG-0002 is tracked in aros-modelhub.
  It is an independent upstream candidate, outside the hosted SMP series.
