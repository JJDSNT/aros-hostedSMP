# Hosted drivers and services: SMP coverage matrix

Claude, 2026-12-21, at patch 0052. Static review of the hosted modules
plus the runtime coverage the M2 programs give them. It answers which
modules need SMP-specific qualification, not whether they are correct.

## What protection means under SMP Exec

- `Forbid()` and `Disable()` are **local to the calling CPU**
  (`rom/exec/forbid.c`, `disable.c`: a nest count and `KrnCli()`). They
  keep out the caller's CPU only, as on native SMP.
- `ObtainSemaphore()`, Exec spinlocks/`ObtainLock()` and `HostLib_Lock()`
  (a semaphore in `arch/all-hosted/hostlib/lock.c`) exclude across CPUs.
- Host device signals (`SIGALRM`, `SIGIO`, `SIGVTALRM`) are handled on
  CPU 0 only (`core_HostedDeviceSignals()`). Their handlers run in
  interrupt context on CPU 0 while tasks of the same driver may run on
  CPU 1.

So a driver is at risk when state is shared between its tasks (or
between a task and its CPU 0 interrupt handler) and protected only by
`Forbid()`/`Disable()`.

## Matrix

| Module | Loaded by the pair | Protection seen | Shares state with a CPU 0 interrupt | Runtime coverage | Status |
|---|---|---|---|---|---|
| kernel, exec, task.resource | yes (SMP build) | spinlocks, scheduler locks | yes | guest-m2, upstream suite, guest-up | **qualified by M2 programs** (D4 open) |
| timer.device | yes | `tb_ListLock`, `tb_ClockLock` since 0050 | yes (SIGALRM) | guest-timer, SMP-Timer, m2 | **qualified** (D6 fixed) |
| hostlib.resource | yes | `HostLib_Lock()` semaphore | no | every host call in the tests | covered indirectly; global lock is cross-CPU |
| emul-handler (host file system) | yes | `HostLib_Lock()` around host calls; handler is one process | no | m2 hosted services (file write/read from both CPUs), guest-up | **covered** |
| unixio.hidd | yes | `HostLib_Lock()` for host calls; **`Disable()` for `intList`** (`unixio_class.c` AddInterrupt/RemInterrupt) | **yes**: the SIGIO handler on CPU 0 walks `intList` | guest-unixio (CPU 1 churn against CPU 0 SIGIO walks) | **D9 reproduced and fixed by 0053** |
| tap network (`arch/all-unix/devs/networks/tap`) | not in the pair's boot list (needs a TAP interface) | `Disable()` for its request lists (`command.c`) | yes (SIGIO through unixio) | none (SMP-Net INVALID: no stack) | **D10 (static, open)**: same pattern as D9 among tasks; see `m2d-owner-checks.md` |
| hostdisk.device | not in the boot list | `Forbid()` (`hostdisk_device.c`) | no | none | **needs qualification** if used: `Forbid()` does not exclude the other CPU |
| X11 gfx/kbd/mouse hidds | display driver of the pair | `HostLib_Lock()`, semaphores; one `Disable()` | yes (X input via SIGIO) | boot under Xvfb, c-ray renders (earlier milestones) | covered at boot; **input path under SMP not exercised** |
| linuxinput / linuxfb hidds | present, not loaded under X11 | semaphores | via unixio | none | not applicable to the test setup |
| SDL hidd | not built for the pair | `HostLib_Lock()`, semaphores | — | none | not applicable |
| battclock.resource | yes | none (reads host time) | no | boot | low risk; not specific |
| processor.resource | yes | — | no | `KrnGetCPUCount`-based checks | covered |
| dos.library, lddemon, layers, graphics, intuition (SMP build) | yes (SMP layer) | upstream SMP code | — | upstream suite (Proc, PThreads, DoIO, Lists…), guest-up | covered by the upstream suite on the SMP layer |
| console.device, con-handler, ram-handler, input/keyboard/gameport | yes | upstream code (some `Forbid()`) | input.device: VBlank on CPU 0 | boot, shell scripts of every run | covered only by boot and scripts; not stressed |
| camd (MIDI), audio | not in the boot list | — | — | none | not applicable to the test setup |

## Needs SMP-specific qualification

1. **unixio.hidd interrupt list (D9).** Reproduced by `guest-unixio`
   (handler calls after `RemInterrupt()` returned, 3/3 runs) and fixed by
   0053 (0/3). Every UNIX-hosted driver that uses unixio interrupts (X11
   input, tap, serial) inherits the fix.
2. **tap network.** Same pattern; needs a TAP interface (shared host
   resource, registry entry needed) and a network stack in the guest.
3. **hostdisk.device.** `Forbid()`-only protection; qualify only if
   hostdisk is part of the supported configuration.
4. **X11 input path.** Keyboard and mouse events arrive by SIGIO on CPU 0
   into input.device; not exercised with consumers on CPU 1.

Items 2–4 are outside the pair's default boot. Whether they belong to M2
or to a later milestone is for the owner to decide. Item 1 is in every
boot.
