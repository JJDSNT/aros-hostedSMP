# Synthetic keyboard input: UP control (2026-12-22)

The owner asked for a UP control, kept short. The same short session ran
on the frozen M4 binaries: UP (`kernel-up`, run `up.FAFWKB`) and SMP
(`kernel-smp`, run `up.tO2fsl`).

- **Session:** `NewShell` opens a CON window.
- **At 20 s:** `xdotool` clicks into it.
- **At 24 s:** it focuses the X window and types
  `Echo >SYS:out/typed.txt`, then Return.

| Kernel | Text in the Shell window | `SYS:out/typed.txt` created |
|---|---|---|
| UP | no | no |
| SMP | no | no |

Screenshots after typing: [up-and-smp-after-typing.png](up-and-smp-after-typing.png)
(UP on the left).

**Conclusion.**
- Synthetic keys from `xdotool` (XTEST, Xvfb, no window manager) do not
  reach the AROS Shell window with either kernel, so this is not an SMP
  defect.
- Mouse clicks work with both.
- Whether the cause is the XTEST path under Xvfb or the hosted X11 driver's
  keyboard handling was not investigated (owner: no prolonged
  investigation). Keyboard input stays outside the M4 qualification.
