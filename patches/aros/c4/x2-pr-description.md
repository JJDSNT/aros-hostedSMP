# X-2 PR description (approved by the owner, 2026-12-22)

- **Branch:** `linux-hosted-smp` (fork JJDSNT/AROS), target `master`.
- **Title:** `Linux x86_64 hosted: an SMP variant (--enable-target-variant=smp)`
- **Status: closed by Kalamatee on 2026-12-22, about an hour after it
  was opened.** The reason was AROS `PULL_REQUESTS.md`: "Do not open a
  pull request that depends on another pull request which has not yet
  been reviewed and accepted". The owner's decision: X-2 resumes only
  after #2871 is merged, as a new PR on top of master.
- **Original submission:** upstream PR **#2873**,
  https://github.com/aros-development-team/AROS/pull/2873 (owner
  authorisation, 2026-12-22). It is open and mergeable, and lists 12
  commits (the X-1 commit of #2871, then the 11). The body is the text
  below, with no attribution.
- **Documentation adjustments made before submission (owner):**
  - the dependency on #2871 is stated in the body;
  - the `AROS_HOSTED_SMP=0` reading is softened (it suggests, does not
    prove);
  - the public ABI (no intentional change) is kept apart from the binary
    compatibility the tests showed;
  - 32-bit and big-endian are out of scope rather than untested.
- **Attribution:** none to Claude. The text below is the PR body.

---

## Depends on #2871

This branch is based on #2871 (x86_64: keep the floating-point argument
registers across a stack-call entry), and its first commit is that
change. Until #2871 is merged, this PR also lists that commit. The
hosted SMP variant needs it: a new task's first floating-point call
into a stack-call library (`cos()` in stdc.library) can otherwise
receive a corrupted argument. Please review or merge #2871 first; this
PR's own changes are the 11 commits that follow it.

## What

An SMP variant of the Linux x86_64 hosted port. Each guest CPU runs as
one Linux thread pinned to one host CPU, so Exec runs tasks in parallel
on as many CPUs as the process may use. The variant uses the Exec SMP
design of the native x86_64 port as it is (`__AROSEXEC_SMP__`, the run
lists and their locks, `KrnSpinLock()`, the IPI call queues, task
affinity). Where a hosted CPU needs something different, the port keeps
its own copy of a file in `arch/` rather than changing shared code.

```
./configure --target=linux-x86_64 --enable-target-variant=smp
make
cd bin/linux-x86_64-smp/AROS && boot/linux-smp/AROSBootstrap
```

The variant is built and installed apart, in `bin/linux-x86_64-smp`
with its own `boot/linux-smp`. The ordinary linux-x86_64 build stays
uniprocessor: it builds none of the new SMP code. The only changes it
does build are the separate driver and kernel fixes below.

## How a hosted CPU works

- **Threads.**
  - The bootstrap starts one thread per guest CPU above 0. Each is
    pinned to one Linux CPU of the process's affinity mask, in ascending
    order.
  - A CPU that does not come up is given up with every CPU above it.
  - If none comes up, the kernel continues on the boot CPU alone.
- **Inter-processor interrupt.** A real-time signal (SIGRTMIN+2) is sent
  to one thread. It is masked per thread wherever a native CPU would have
  interrupts off.
- **Per-CPU state.** Reached through `%gs`, in one instruction, so a task
  that moves never uses another CPU's copy. This covers the supervisor
  count, the host `errno`, and Exec's per-CPU fields (`ThisTask`,
  `IDNestCnt`, `TDNestCnt`, the attention flags…).
- **Idle.** An idle CPU waits in the host with no current task; a hosted
  CPU keeps no idle task. The scheduler copy releases the outgoing task
  before it publishes it.
- **Timers.** A per-thread timer gives each CPU its quantum and its idle
  tick.
- **Bootstrap interface.**
  - The bootstrap offers all this through a private interface
    (`HostIFace->smp`, `HOSTINTERFACE_SMP_VERSION`).
  - Ordinary kernels accept the bootstrap as before
    (`Version >= HOSTINTERFACE_VERSION`), and nothing is started for
    them.

**Diagnostic switch.** `AROS_HOSTED_SMP=0` in the host environment runs
the SMP build on its boot CPU only, with no IPI port and no secondary
thread. If a problem goes away with it, that suggests a relation to
what several CPUs do at once, but does not prove that this is the cause.
- It differs from `taskset -c 0`, which starts the IPI port and goes
  through the fallback to one CPU.
- It also differs from the ordinary build, which has no SMP code.

**Boot output.** One line, `[SMP] Exec scheduler active on N online
CPUs`. Failures and the fallback are always reported; per-CPU start-up
and shutdown reports are debug output (`D()`).

## Commits

Each commit builds, and the series is bisectable. Commits 1-5 are
fixes that stand on their own. The SMP code arrives in 6-10 and is
built only once commit 11 lets `configure` offer the variant.

| # | Commit | Effect on the ordinary build |
|---|---|---|
| 1 | unixio: keep the interrupt list consistent across CPUs on SMP | none (SMP-only code) |
| 2 | timer (unix): take rom/timer's list and clock locks on SMP | none (SMP-only code) |
| 3 | tap: guard a unit's state with a semaphore instead of Disable() | tap.device |
| 4 | eth: guard a unit's state with a semaphore instead of Disable() | eth.device |
| 5 | kernel (unix): save a task's errno before reading the CPU clock | kernel (`kernel_cpu.c`), bootstrap (`host_GetTime()`) |
| 6 | bootstrap (linux x86_64): offer hosted SMP to a kernel that asks for it | bootstrap |
| 7 | kernel (unix): CPU-local state, locks and CPU masks for a Linux SMP variant | none |
| 8 | kernel (linux smp): IPI call queues with target admission | none |
| 9 | kernel, exec, task (linux smp): scheduler, task eviction and affinity | none |
| 10 | kernel (unix): start and run the CPUs of the Linux SMP variant | none |
| 11 | configure: offer the Linux x86_64 hosted SMP variant | none |

### Port-owned copies

Each copy is built in a block named `arch=linux-smp`, which only the smp
variant builds: `gen_archspecificrules` chains `kernel-<mod>-linux` to
`kernel-<mod>-linux-<variant>`. Each copy's header lists how it differs
from the file it copies.

| Copy | Copied from | Why the hosted CPU needs it |
|---|---|---|
| `arch/all-linux/smp/kernel/kernel_scheduler.c` | `arch/all-pc` (as arm, aarch64 and riscv keep theirs) | no idle task; affinity moves; bring-up |
| `arch/all-linux/smp/kernel/kernel_ipicall.c` | `rom/kernel` | a sender is admitted to its target, because a hosted CPU can be withdrawn (fallback, shutdown) |
| `arch/all-linux/smp/exec/signal.c` | `rom/exec` | a CPU with nothing to run has no current task to compare with |
| `arch/all-linux/smp/exec/exec_smp.c` | new | run list changes in supervisor mode, as the native system call |
| `arch/all-linux/smp/task/SetTaskAffinity.c` | `rom/task` | publishes an in-place mask rewrite before reading the task state, and asks the CPUs that must look again (below) |

### Footprint

- **Outside `arch/all-unix` and `arch/all-linux`,** the series changes
  only `configure.in` and `configure`.
- **Nothing in `rom/`,** `arch/all-pc` or the shared headers changes.
  task.resource needs no `archspecific` flag for its copy, because
  `build_module` takes arch objects for every module.
- **Public ABI.** No intentional change: no library vector, public
  structure or public header changes. The new bootstrap interface is
  private between the hosted bootstrap and kernel.
- **Binary compatibility shown by the tests.**
  - One bootstrap, the one the ordinary build makes, starts both the
    ordinary and the SMP kernel.
  - Programs built with the ordinary toolchain run unchanged on the SMP
    variant and on the ordinary kernel: the test programs, C-Ray, and the
    tools of an ordinary system image.
  - The SMP variant was run with its own build's modules over an
    ordinary system image.
  - Not shown: running the SMP build's modules with the ordinary kernel,
    or a general guarantee for every third-party binary.

## Testing

Linux hosted x86_64, 64-bit little-endian, 8 logical CPUs (WSL2,
Linux 6.18). The tests below were run on the binaries of this series'
tip.

**Per commit**
- The ordinary build of kernel, bootstrap, tap and eth succeeds at
  every commit.
- Each commit changes the ordinary build's objects only as the table
  above says. The ordinary kernel differs from master only by commit 5.
- The SMP kernel, exec and task objects compile at commits 7-10.
- The SMP kernel and bootstrap link at commit 11.

**Runtime**
| Test | Result |
|---|---|
| Boot and checks (pinned tasks on every CPU, cross-CPU Wait/Signal, task migration, RemTask() of a running task on another CPU, timer, host I/O) on 8 CPUs, smaller and sparse CPU masks (for example 0,3,5,7), one CPU by fallback, `AROS_HOSTED_SMP=0`, and the ordinary kernel | all pass |
| `developer/debug/test/smp` suite, 23 tests | 22 pass; SMP-MMap fails, because hosted `KrnMapGlobal()` is a stub and it fails on the ordinary kernel too |
| In-place `SetTaskAffinity()` rewrite against `Signal()`, 3000 rewrites a run | 12/12 runs, no stranded wake-up (with rom/task's version: 3 of 6 runs strand one) |
| Moving running tasks off excluded CPUs (`SetTaskAffinity()` contract) | every move done; worst delay 80 ms (20 ms when the caller is not on CPU 0) |
| C-Ray `-j 8` (from Contrib) | 2.63× faster than `-j 1` (2 threads: 1.73×, 4: 2.83×); identical images |
| 30 boots under full host CPU load | 30/30, no alert |
| Interactive use on 8 CPUs (render, SysMon, Workbench, Shell, file copies at once) | no alert, copies correct |
| The installed tree started with `boot/linux-smp/AROSBootstrap`, no harness | boots to Wanderer on 8 CPUs |

## Known limitations

- **CPU 0 latency.** Input, Wanderer and the display run on CPU 0, as
  on native SMP, so a busy CPU 0 is slower to answer: 100-140 ms at worst
  during a full render (CPUs 1-7: p99 5 ms).
- **Only Linux x86_64.** `configure` refuses the variant on other CPUs:
  it relies on `%gs` CPU slots and the x86 spinlock atomics.

## Out of scope

32-bit and big-endian hosts. The variant is defined for Linux x86_64
only, so these are not pending qualification. The ordinary hosted builds
for other CPUs are unaffected.

## Kept out of this PR

These were seen in shared code while doing this work. The port carries
the copies above; the shared fixes are separate proposals.
- **`rom/task` `SetTaskAffinity()`.** A wake-up can be stranded while
  the mask is rewritten in place, and a ready task asks no CPU to look
  again. Reproduced on hosted; on native x86_64 seen by reading the code
  only.
- **`kernel_ipicall.c` target admission.** It matters only where CPUs
  can go away.
