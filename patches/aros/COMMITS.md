# AROS branch commit messages (base 4bdb4827f9 .. f2a63386b7, then gate C2 .. 2c3ff69fe6)

Copied from the fork branch so that the rationale stays in this project. Oldest first.

## 31f27d7fdb linux-hosted: add opt-in parked secondary worker

Author: Jaime Dias, 2026-12-18


## d7cfa7f226 linux-hosted: wire shared IPI queue and guarded CPU signal stacks

Author: Jaime Dias, 2026-12-18


## c003e53ffa linux-hosted: verify context accounting and discover host CPU affinity

Author: Jaime Dias, 2026-12-18


## 795266207c linux-hosted: exercise shared x86 scheduler and secondary Exec state

Author: Jaime Dias, 2026-12-19


## f72cad3745 Size hosted IPI queues from Linux CPU affinity

Author: Jaime Dias, 2026-12-19


## 6890739e59 Share x86 secondary bootstrap task lifetime

Author: Jaime Dias, 2026-12-19


## 83c537dc53 Enter the hosted secondary bootstrap task on its Exec stack

Author: Jaime Dias, 2026-12-19


## 04608203bb Hand the hosted secondary its bootstrap task outside the IPI handler

Author: Jaime Dias, 2026-12-19


## 5abea2860b Keep hosted IPIs live across secondary Exec bootstrap entry

Author: Jaime Dias, 2026-12-19


## 394477bd30 Preserve boot-time IPI progress with the private signal masked

Author: Jaime Dias, 2026-12-19


## 4ac88e77e4 Restore the worker IPI mask after the hosted task returns

Author: Jaime Dias, 2026-12-19


## a268de8335 Pin the hosted secondary to its eligible Linux CPU

Author: Jaime Dias, 2026-12-19


## 37c265efca Use shared CPU mask operations for secondary bootstrap admission

Author: Jaime Dias, 2026-12-19


## 6a382de62c Use kernel CPU affinity operations for hosted bootstrap admission

Author: Jaime Dias, 2026-12-19


## 54e9dcb216 Give the hosted bootstrap ETask ownership of its CPU mask

Author: Jaime Dias, 2026-12-19


## da1ffad608 Use the shared kernel spinlock API during hosted bootstrap

Author: Jaime Dias, 2026-12-19


## 0a0b476593 Route hosted Exec IPI calls to a dense CPU number

Author: Jaime Dias, 2026-12-19


## 48cdb5eaa9 Boot opt-in Linux hosted Exec SMP with the shared x86 scheduler

Author: Jaime Dias, 2026-12-19


## 85966b0f5f Enable persistent Exec scheduler affinity on the hosted boot CPU

Author: Jaime Dias, 2026-12-19


## a35ed1fc31 Route hosted remote rescheduling through the shared IPI queue

Author: Jaime Dias, 2026-12-19


## 5a6cc6171e Keep hosted SMP context switches off guest task stacks

Author: Jaime Dias, 2026-12-19


## 52fd804a7b Pass the interrupted context to hosted IPI return

Author: Jaime Dias, 2026-12-19


## 3936eeae0b Release hosted SMP CPU ownership before publishing the task

Author: Jaime Dias, 2026-12-19


## 2b689b886c Allow Exec SMP Signal to wake a task from hosted idle

Author: Jaime Dias, 2026-12-19


## 4e383de1df Route hosted directed IPI return through the reschedule decision

Author: Jaime Dias, 2026-12-19


## 4aa777e265 Publish the hosted secondary bootstrap on the Exec running list

Author: Jaime Dias, 2026-12-19


## 24753a94f4 Use the secondary transport ID during bootstrap publication

Author: Jaime Dias, 2026-12-19


## 5a492eb938 Report hosted CPU identity and count from scheduler admission

Author: Jaime Dias, 2026-12-19


## b803a718b0 Keep process-directed hosted device signals on CPU zero

Author: Jaime Dias, 2026-12-19


## 9d0247598c Expire the hosted secondary quantum with a thread CPU timer

Author: Jaime Dias, 2026-12-19


## 4c3fe96c33 Preempt two hosted bootstrap tasks on the secondary scheduler

Author: Jaime Dias, 2026-12-19


## 68d57bf5cf Verify concurrent hosted bootstrap work on two Linux CPUs

Author: Jaime Dias, 2026-12-19


## 10b2006e21 Give the boot CPU a prepared Exec task for the overlap probe

Author: Jaime Dias, 2026-12-19


## 8ec41b4c80 Arm the hosted secondary quantum in scheduler dispatch

Author: Jaime Dias, 2026-12-20


## be3273a2e3 Cancel the outgoing timer on all hosted dispatch paths

Author: Jaime Dias, 2026-12-20


## 556c85d226 Keep the opt-in directed IPI transport active after bootstrap

Author: Jaime Dias, 2026-12-20


## 9d05c7f39d Keep the hosted secondary online with an Exec idle task

Author: Jaime Dias, 2026-12-20


## 741bb2a4e8 Share remote task eviction with hosted SMP

Author: Jaime Dias, 2026-12-20


## ae447c3295 Read hosted task eviction through kernel support

Author: Jaime Dias, 2026-12-20


## 24ae2bc768 Honor live affinity changes in hosted SMP

Author: Jaime Dias, 2026-12-20


## 36a76501ca Keep the Exec contract for hosted KrnScheduleCPU() on the calling CPU

Author: Jaime Dias, 2026-12-20

Exec SMP asks CPUs to reschedule through KrnScheduleCPU(), the calling
CPU included (SetTaskPri(), RemTask(), NewAddTask(), Cause(),
SetTaskAffinity()). Native x86 SMP sends every CPU in the mask a
reschedule IPI, which is an interrupt: it waits for Disable() to end and
does not switch tasks inside Forbid().

The hosted variant turned the request for the calling CPU into a
synchronous SC_SCHEDULE syscall. The hosted syscall handler does not
check the nest counts, because Exec only issues SC_SCHEDULE where a
switch is allowed, so a task could be switched inside Forbid() or
Disable(). A guest test that excludes its own CPU with SetTaskAffinity()
inside Forbid() or Disable() was moved to the other CPU before Permit()
or Enable() in every run.

Move the hosted implementation to arch/all-unix and restore the generic
file. The other CPUs still get a directed IPI. The calling CPU gets a
pending switch, and switches at once only where Exec's Reschedule() would
(not in supervisor mode, task switching and interrupts enabled);
otherwise Permit(), Enable() or the interrupt exit act on the flag.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 247c2ca0c6 Reschedule only the CPUs an affinity change concerns

Author: Jaime Dias, 2026-12-20

SetTaskAffinity() asked every CPU of the new mask to reschedule for every
accepted change on the hosted variant, the caller's CPU included, so a
caller whose CPU was in the mask rescheduled itself on each call. Ask
only when there is something to decide: the CPUs of the new mask when the
task is ready (one of them may now run it) or must leave its CPU, and in
the latter case also the source CPU, which has to switch it out. A
waiting task needs no request; Signal() wakes it under its new mask.
This replaces the hosted-only branch with one path for every SMP port;
on native SMP it only adds the source CPU's request.

The mask is rewritten in place and lock-free readers may see it partly
written. Add a full fence between the rewrite and the read of the task
state, so that a CPU that switches the task out after that read also
sees the whole mask when it looks for work.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 02d76ef170 Use scheduler port hooks for hosted affinity migration

Author: Jaime Dias, 2026-12-20

Patch 0045 added hosted-only branches to the shared x86 scheduler. Two
problems were found in review:

- core_Schedule() trusted the running task's mask without its lock.
  SetTaskAffinity() rewrites the mask in place, so a transiently empty
  mask could force a running task off a CPU that the new mask allows.
- core_Switch() called KrnScheduleCPU(), a library call that may issue a
  syscall, from kernel context while holding TaskRunningSpinLock, and
  its comment claimed that lock protected the mask (SetTaskAffinity()
  uses iet_TaskLock).

Replace the AROS_LINUX_HOSTED_IPI branches with two port hooks, as the
other scheduler parameters are supplied. KRN_SCHED_LEAVE_EXCLUDED_CPU
makes a running task leave a CPU its mask excludes; the mask is read
under a try-lock of iet_TaskLock, and a busy lock is not waited for (the
interrupted task may hold it) because SetTaskAffinity() reschedules the
CPU again when it finishes. KRN_SCHED_NOTIFY_MIGRATION() runs after
TaskRunningSpinLock is released, takes no mask (the published task may
already be running or freed elsewhere) and must not enter the scheduler
on the calling CPU; hosted posts a reschedule IPI to the other CPUs.
The decision to notify is taken while the lock still keeps the task.
Native ports define neither hook and keep their behavior.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## f3d4d75fe5 Fall back to one CPU when the hosted secondary cannot come online

Author: Jaime Dias, 2026-12-20

The online mode aborted the boot when fewer than two Linux CPUs were
eligible or when CPU 1 did not report itself online in time, and in the
second case left the bootstrap task with the secondary host thread. The
roadmap requires the attempted SMP startup to be rolled back.

hosted_start_online_secondary() now distinguishes a start that left
nothing behind, after which the boot continues as the one-CPU SMP build
(no runtime IPIs, affinity capacity one), from a secondary that could
not be confirmed to have returned the task, which still aborts. On a
timeout the new stop_online host callback (host interface version 21)
asks the secondary's idle loop to return, waits a bounded time for the
worker to report the entry finished and restores the boot thread's
affinity; only then is the task disposed.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 380e1bfb7c Give the hosted timer.device its SMP list and clock locks

Author: Jaime Dias, 2026-12-20

rom/timer protects the request lists with tb_ListLock and the clock with
tb_ClockLock when tb_ExecLockBase is set, because Disable() keeps out
only the calling CPU. The native PC timer sets them up in hw_Init(); the
UNIX-hosted Timer_Init() replaces the generic initialisation and never
did, so on an SMP build a BeginIO() or AbortIO() on one CPU raced the
SIGALRM tick walking the same lists on the other, and readers of the
clock could see it half advanced.

Allocate both locks there, as the native port does, and advance the
clock in TimerTick() under TimerClockLock(), as rom/timer's contract
asks. Uniprocessor builds are unchanged.

The upstream SMP-Timer test hung after 10 or 20 seconds in 2 of 2 runs
without this, and passes 5 of 5 with it.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 4aa29fb166 Time the hosted secondary in wall-clock slices, also while idle

Author: Jaime Dias, 2026-12-20

The hosted secondary had no periodic interrupt. Its slice was a one-shot
timer on the thread's CPU clock, armed at dispatch, and nothing was armed
while it was idle. Two consequences:

- A task blocked in a host call (any driver or library waiting in the
  host) used no CPU time, so its slice never ran out: every other task of
  its priority on that CPU waited for the whole call. On the primary the
  periodic SIGALRM preempts it after a slice. Measured with a one-second
  host nanosleep: 1000 ms without a slice for a same-priority task on
  CPU 1, 20 ms on CPU 0.
- An idle secondary looked at the ready list only when an IPI came. A
  task made ready for it whose wake-up went elsewhere, as one can while
  its affinity mask is rewritten in place, waited for an unrelated IPI.

Arm the slice on CLOCK_MONOTONIC, as the primary's SIGALRM and a native
CPU's local timer measure time, and arm the same timer while the
secondary is idle with a callback that only ends the idle sigsuspend(),
so the idle loop looks at the ready list again at least once a slice.
Task CPU accounting still uses the thread CPU clock.

After the change a same-priority task on the blocked CPU 1 waits at most
80 ms (one slice of four VBlanks). The uniprocessor kernel is unchanged
(bit-identical).

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## be97b1f1d1 Withdraw an untaken hosted online start and release the secondary

Author: Jaime Dias, 2026-12-21

When the secondary did not report itself online in time, the boot thread
asked it to stop and waited for it to return. A secondary that had not
yet taken the request (its vCPU thread held up in the host) could not be
told apart from one that had: the boot stopped with "secondary CPU kept
its bootstrap task", and the process then hung at exit joining a thread
that never returned. A late secondary that took the request after the
fallback could also still run the online entry.

The worker now takes a request by moving it from SECONDARY_RUN to
SECONDARY_TAKEN atomically, and h2_stop_online() first tries to move it
from SECONDARY_RUN back to SECONDARY_IDLE. If that succeeds the request
was never taken and never will be: the boot continues on one CPU. Either
way, once the secondary is back the vCPU thread is stopped and joined,
releasing its alternate stack and request pipe, rather than staying
parked until exit. A thread still held in the host is marked abandoned:
it can no longer enter the scheduler, it leaves by itself when it sees
its pipe closed, and exit joins it only if it has left. Joining at exit
is bounded, so a thread that never returns can no longer hang it.

Exercised with a preloaded host-side injector that holds the worker's
request read (hosted SMP project, experiments/fault-online.c): 300 ms
late joins (two CPUs); 2.5 s late is withdrawn, the thread is joined
(two host threads become one) and the boot runs on one CPU; 8 s late is
withdrawn and abandoned, wakes during the guest workload without entering
the scheduler and leaves; never answering continues on one CPU and exits
with status 0. The uniprocessor kernel is unchanged.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 8888bd4f65 Lock unixio.hidd's interrupt list against the SIGIO walk on SMP

Author: Jaime Dias, 2026-12-21

unixio.hidd walks its interrupt list in the SIGIO handler and calls each
node's handler. AddInterrupt and RemInterrupt changed the list under
Disable(), which on an SMP build keeps out only the caller's CPU, while
the walk runs on the CPU that takes host device signals. A node removed
from another CPU could still have its handler called after
RemInterrupt() returned, when its owner may already have freed it.

On SMP, protect the list with a spinlock, taken under Disable() by
AddInterrupt and RemInterrupt and held by the walk while it calls the
handlers, so that once RemInterrupt() returns the handler is neither
running nor going to run, as on one CPU. Handlers must not add or remove
interrupts themselves. Uniprocessor builds are unchanged (the module is
bit-identical).

A guest test that adds and removes interrupts on a host pipe from CPU 1
while CPU 0 takes SIGIO for it saw 785, 979 and 1072 handler calls after
RemInterrupt() returned in three runs without this, and none in three
runs (6.5 million handler calls) with it; none on the uniprocessor
control.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## b5f74a41a0 Do not hold the unixio interrupt list lock across a handler

Author: Jaime Dias, 2026-12-21

0053 held the list's spinlock while the SIGIO walk called the handlers.
A handler may wait for another CPU: Signal() to a task there waits for a
free call entry when all of the calling CPU's entries are still queued
on that CPU. If that CPU is in AddInterrupt or RemInterrupt, it spins
for the lock with its interrupts disabled and never takes the calls, so
neither CPU goes on. A guest test whose handler signals 80 distinct
(task, bit) pairs on CPU 1 while a task there adds and removes a node
inside Disable() stops the guest with 0053, and finishes without the
lock (0051).

The walk now holds the lock only to step through the list. It records
the node it is in and releases the lock while it polls the descriptor
and calls the handler. RemInterrupt waits, with interrupts enabled
between attempts, until the walk has left the node it removes, so the
contract of 0053 is kept: once RemInterrupt() has returned the handler
is neither running nor going to run. Handlers may add interrupts; they
must not remove them. Uniprocessor builds are unchanged (bit-identical
module).

Same test, three SMP runs: no handler call after RemInterrupt() in 5.2
million calls, and the storm finishes every time. With the wait in
RemInterrupt taken out, 19830 and 21717 late calls in two runs.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 4591dbc2af Keep a released hosted secondary out of the kernel

Author: Jaime Dias, 2026-12-21

After a withdrawn online start (0052) the boot continues with one CPU
and the vCPU thread is either joined or, when it is held in the host,
abandoned. An abandoned thread that wakes later found no request to act
on, but on its way out it still drained IPIs as CPU 1, running kernel
code next to CPU 0 after the fallback. The queue it drains should be
empty, since IPI senders are closed before the thread is released, but
that was a property of timing, not of the code.

Mark the worker released before the senders are closed. A released
worker no longer drains IPIs on its way out, and its IPI signal handler
returns at once. Also stop reporting a held thread as joined at exit.

Fault injection at the online start request: 300 ms joins two CPUs;
2.5 s withdraws and joins at fallback; 4 s and 5 s abandon the thread at
fallback, it wakes during the guest workload, leaves without entering
the scheduler and is joined at exit; 8 s and never keep it held until
exit, which reports it as not joined and ends with status 0. guest-m2
passes with the expected CPU count in every case.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## f465e4a5c9 tap.device: guard the unit's state with a semaphore, not Disable()

Author: Jaime Dias, 2026-12-21

The unit's lists (openers and their pending reads, the write queue,
S2_ONEVENT requests, type trackers, multicast ranges), the held frame,
flags and statistics are shared by the tasks that send, abort, open and
close and by the unit's I/O task. Changes were made under Disable(), and
the I/O task walked the lists unguarded, replying requests from them:
on one CPU that is safe because the I/O task runs at priority 50 and the
senders cannot run while it walks. With more than one CPU neither holds.
An abort on one CPU and a reception on another can both take and reply
the same request; the requester's reply port then holds the request
twice and GetMsg() returns it for ever.

No interrupt touches this state (the unixio handler only signals the I/O
task), so a semaphore per unit now guards it, held by every task that
reads or changes it, also across the replies the I/O task makes and the
opener's buffer functions. A spinlock would not do: it cannot be held
across a reply, which may wait for another CPU. Opening and closing are
serialised by a semaphore in the base, since Exec calls them under
Forbid(), which keeps out only one CPU. A closing opener now leaves the
unit's list before the unit is torn down. The Disable() calls go: they
guarded nothing the semaphore does not. Commands must come from tasks,
as SANA-II has them; several already allocate memory.

A guest test with a private TAP interface (in its own network namespace)
and two reader tasks on two CPUs reading, writing and aborting saw about
seven million replies of one request in each SMP run without this, and
none in three runs with it (about 40000 requests each), nor on one CPU.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 3a1d26ecef eth.device (unix): guard the unit's state with a semaphore, not Disable()

Author: Jaime Dias, 2026-12-21

Same defect and same fix as tap.device. The unit's lists (openers and
their pending reads, the write queue, type trackers, multicast
addresses), flags and statistics were changed under Disable() and walked
unguarded by the I/O task at priority 50, which is safe on one CPU only.
abort_io took a request off its list if it was still NT_MESSAGE, but the
I/O task on another CPU could be between its Remove() and its ReplyMsg():
the request was removed twice and replied twice.

A semaphore per unit now guards the state, and the I/O task holds it
from taking a request off its list until it has replied it, so under the
lock a request is NT_MESSAGE exactly while it is on one of the unit's
lists and abort_io's test is exact. Opening and closing are serialised by
a semaphore in the base; a closing opener leaves the unit's list before
the unit is torn down. The Disable() calls go.

The tap.device guest test, run against a veth pair in a private network
namespace: about seven million replies of one request in each SMP run
without this, none in three runs with it, nor on one CPU.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## 53e9e03eb3 unixio: let an interrupt handler remove interrupts on SMP

Author: Jaime Dias, 2026-12-21

On one CPU a handler could always remove its own node: RemInterrupt()
only took Disable(), and the walk read the node's successor afterwards.
The SMP walk made RemInterrupt() wait until the walk had left the node,
so a handler removing its own waited for itself.

The walk now records the CPU it runs on and the node it goes to next. A
removal on that CPU, of the node the walk is in, comes from its handler
and does not wait; removing the next node moves the walk on. Removals
from another CPU still wait for a running handler. The one-CPU module is
unchanged, bit for bit.

Guest test: about 180000 rounds in each of two SMP runs of a handler
that removes itself and the next node, in both orders; no removed node
called, the walk goes on. Without this the guest stops at the first one.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## b0b414198f Reach the hosted CPU's Exec state in one instruction

Author: Jaime Dias, 2026-12-21

HOSTED_EXEC_FIELD() took the address of the CPU's state and then used it.
A task moved to the other CPU in between used the other CPU's: FindTask(NULL)
returned the task running there, and Forbid() could count on the wrong CPU.
KrnIsSuper() had the same defect.

In the SMP build each access is now one GS-relative instruction, for the
boot CPU too, whose state moves to its slot when the slots come into use.
There is no lvalue for a field any more. The bootstrap touches a thread's
signal mask stack only with signals blocked. The one-CPU kernel is
unchanged, bit for bit.

A guest test that moves a task 1000 times while it calls FindTask(NULL)
got 104 and 70 wrong answers in two boots before, and none now.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>

## f2a63386b7 Do not strand a task whose affinity changes as it is woken

Author: Jaime Dias, 2026-12-21

Signal() is carried out on a CPU that may run the task. The CPU is chosen
by the mask, and SetTaskAffinity() could change it before the task was made
ready: the task was then ready on a CPU that may not run it, and no other
CPU was asked to look until a tick did.

The mask stays as it was designed: written in place under iet_TaskLock and
read by the scheduler without it. SetTaskAffinity() writes the mask and
then reads the state; whoever makes a task ready now writes the state and
then compares its CPU with the mask, so one of the two sees the other, and
asks the other CPUs to look. A task seen ready may have been started under
the old mask, so every CPU is asked. The hosted check for a running task
outside its mask no longer needs, and can no longer lose, a try-lock.

Hosted guest test, Signal() against a move, 12000 rounds each way: hundreds
of wake-ups took up to 90 ms, now none takes over 1 ms. Not run on a
native port; arm, aarch64 and riscv lack the check when a task is made
ready. The one-CPU kernel is unchanged, bit for bit.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>


# Gate C2 (f2a63386b7 .. 2c3ff69fe6, branch claude/hosted-smp-c2)

## 3eb6a81663 linux-x86_64: build hosted SMP only into the SMP variant

Author: Jaime Dias, 2026-12-21

AROS_LINUX_HOSTED_IPI was set for every linux-x86_64 kernel and Exec build,
so the ordinary uniprocessor kernel carried the hosted IPI port, the CPU
slots and the affinity masks. Set it only when AROS_TARGET_SUFFIX is -smp.
The ordinary build is again the upstream uniprocessor kernel; unifdef of
the shared sources without the macro and without __AROSEXEC_SMP__ matches
the upstream base, apart from behaviour-preserving refactors listed in the
project's gate C2 report.

With the macro now implying __AROSEXEC_SMP__, the ETask field kept for
non-SMP hosted builds is dead and goes, and the comment on the ETask-owned
mask says why EXECF_CPUAffinity does not decide who owns it.

Kind: platform adaptation (build configuration).

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## 510dd05976 hosted: take the staged bring-up diagnostics out of the production path

Author: Jaime Dias, 2026-12-21

Hosted SMP came up through staged modes (AROS_HOSTED_H1/H2: park, queue,
signal, runtime-signal, online-signal) and a battery of boot self-tests
(IPI round trip, cancellation, spinlock exclusion, reschedule IPI, signal
return, quantum expiry, exec slots, stack checks, dispatch probes) whose
results the harness read from the serial log. They were the evidence of
milestones 1-2; they are not part of the kernel.

Bring-up now has one path: the kernel asks the bootstrap for the IPI
signal and the directed wake (start_with_return), sets the CPU slots and
the IPI call capacity, and starts CPU 1 when the host gives at least two
eligible CPUs, falling back to one online CPU otherwise.
AROS_HOSTED_SMP=0 keeps one CPU. Host interface versions 7-22 were the
staged steps and are no longer accepted; HOSTINTERFACE_SMP_VERSION 23
carries the trimmed struct HostedIPI. The shared scheduler drops the
hosted probes and calls the x86 scheduler bodies directly; without
AROS_LINUX_HOSTED_IPI it is the upstream file. The properties the
self-tests checked are covered by guest tests, listed in the project's
gate C2 report.

Kind: platform adaptation (hosted bring-up); no shared contract change.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## 2c3ff69fe6 hosted: move the CPU mask and CPU number bodies to unix overrides

Author: Jaime Dias, 2026-12-21

The hosted SMP bodies of AllocCPUMask, ClearCPUMask, CPUInMask,
FreeCPUMask, GetCPUMask, GetCPUCount and GetCPUNumber sat in rom/kernel
under AROS_LINUX_HOSTED_IPI. Move them to arch/all-unix/kernel overrides,
as arch/all-pc does for its own, and restore the generic rom/kernel files
to upstream. No code change.

Kind: platform adaptation (file placement).

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## ba006d99e4 hosted: bring every eligible Linux CPU online as a guest CPU

Author: Jaime Dias, 2026-12-21

The bootstrap ran one secondary vCPU thread and the kernel brought guest
CPU 1 online; milestone 3 asks for one guest CPU per logical CPU the Linux
process may run on at boot.

The bootstrap now starts one worker per further CPU of the process's
affinity mask, guest CPU k on the k-th Linux CPU in ascending order, so
sparse masks give dense guest numbers. The per-worker state (request,
leaving, released, stop, abandonment) moves into the worker entry, and
senders are admitted per target CPU, so that withdrawing one CPU no longer
closes the IPI port of the CPUs that stay online. A worker that cannot
start ends the list, and the bootstrap says how many of the available
Linux CPUs are in use.

The kernel sizes the CPU masks and the IPI call table from the guest CPUs
the bootstrap runs and brings them online in order; CPU n's idle entry
publishes n + 1 online CPUs, so the online CPUs stay 0..count-1. A CPU
that does not come online is withdrawn as before, the bootstrap gives up
every CPU above it, and the boot continues with the CPUs already online.
At exit the secondaries leave from the highest number down. The host
interface (private to the port) goes to version 24 and the SMP kernel
accepts only its own version.

Kind: platform adaptation (hosted); the Exec and kernel contracts are
unchanged.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## 08b9c7e51b hosted: run the queued IPI calls of a CPU that cannot take its IPI

Author: Jaime Dias, 2026-12-21

kernel_ipicall.h asks the port's krnIPIPortCanServe() to say whether the
calling CPU cannot take its IPI, so that a sender waiting for a free call
entry, or for a synchronous call, runs its own queued calls meanwhile; the
native ports answer from the interrupt flag. The hosted port answered
FALSE (in milestone 2 TRUE only while the boot self-tests polled), so two
CPUs that sent each other more calls than a pool holds while both were in
Disable() waited for each other for ever.

Two CPUs never met it in our runs. With eight, the upstream SMP-SigRace
phase 3 (two Disable()d CPUs storming 200 Signal()s at each other, which
runs only with three CPUs or more) failed every time, IPI pool exhaustion
deadlock, 3 of 3; with this change it passes 3 of 3.

The bootstrap tells whether the calling thread has the IPI signal blocked
(Disable(), supervisor mode), the hosted counterpart of interrupts off.

Kind: contract fix in the hosted port (krnIPIPortCanServe as specified).

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## 5009a601f8 hosted: change task states in supervisor mode, as the native system call does

Author: Jaime Dias, 2026-12-21

A native x86 port changes a task's state in the SC_X86RESCHEDTASK system
call, in supervisor mode, where KrnSpinLock() records no owner of the
task list locks and never changes a priority. The hosted Exec runs the
same Exec_X86RescheduleTask() as a task inside Disable(). There
KrnSpinLock() treats the caller as a task: a task that waited for
TaskReadySpinLock and lowered its priority to the owner's gets it back
with SetTaskPri() once it has the lock, and SetTaskPri() of a running
task takes TaskRunningSpinLock. That is TaskReady before TaskRunning,
against the scheduler's order (core_Dispatch(): TaskRunning, then
TaskReady). With four CPUs or more SMP-SoftInt part 4 hung so 5 times in
6: CPU 0 in Signal() held TaskReady and waited for TaskRunning, CPU 2 in
core_Dispatch() held TaskRunning and waited for TaskReady, the other
CPUs waited for TaskRunning. With this change it passes 8 times in 8.

The kernel lets the hosted Exec mark its CPU as in supervisor mode for
the time of the change.

Kind: platform adaptation (the hosted counterpart of the native system
call); the shared lock order and KrnSpinLock() are unchanged.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## c927d5e812 kernel: complete the eviction of a task marked while it switched away

Author: Jaime Dias, 2026-12-21

RemTask() of a task running on another CPU marks it (TS_REMOVED and
iet_Evict, under the TaskRunning lock) and waits until that CPU makes it
TS_INVALID (f70ea3aa5e). The CPU does that in core_EvictTask(), when it
enters the kernel and when it is about to return to the task. A task can
be marked after the entry check, while it is already switching away by
itself - in Wait(), or preempted. core_Switch() then takes it off
TaskRunning as TS_TOMBSTONED, the CPU never returns to it, nothing makes
it TS_INVALID, and RemTask() waits for ever.

Seen on hosted SMP: the boot CPU spinning in RemTask()'s wait for
TS_INVALID while the target's CPU sat idle, 4 times in about 45 boots of
the milestone 3 qualification. A guest test that removes a task as it
enters Wait() on another CPU (3000 times per boot) hung 4 boots of 4
before this change and passes 6 of 6 after it (2 and 4 CPUs).

core_Switch() now completes the eviction of a task it tombstones that
carries the mark, as its last step, after everything it reads of the
task. The steps are the ones core_EvictTask() took, moved to one helper
(core_EvictComplete(), kernel_evict.h): the CPU's Forbid() count is
dropped, FLAG_SCHEDEVICT is set and TS_INVALID is published last with
release order. core_EvictTask() does them only if cpu_Switch() has not,
which it tells from FLAG_SCHEDEVICT (clear on entry, set by the helper),
so they are done once. A task that removes itself is never marked, and
other tasks take the same path as before.

The x86 scheduler is shared with the native pc port, where by reading
the same window exists (an SC_SWITCH entered just before the mark); that
is not tested. Ports with their own core_Switch() are unchanged.

Kind: contract fix in shared code (the eviction contract of f70ea3aa5e).

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw


## 67499b2638 hosted: report each CPU's load through KrnGetCPUAttr(KATTR_CPULoad)

Author: Jaime Dias, 2026-12-21

hosted: report each CPU's load through KrnGetCPUAttr(KATTR_CPULoad)

SysMon and processor.resource read a CPU's load from
KrnGetCPUAttr(KATTR_CPULoad, cpu), which the hosted kernel did not
implement: every CPU read 0 %. Each CPU now counts the time it is idle,
waiting in cpu_Dispatch() for a task (the boot CPU) or running its idle
task (a secondary's bootstrap task, which waits for work in the host),
and the load is the share of wall time it was not idle, over a window of
at least a second, as pc (time not halted) and aarch64 (time not in the
idle task) report it.

Each CPU writes only its own counters, with interrupts off; readers copy
them through a sequence count and close the window, one at a time, with
an atomic flag. Nothing in the scheduler changes. The new
KrnGetCPUAttr() is built only with the Linux SMP port; the ordinary build
keeps the generic one and its kernel is unchanged.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw

## 8fc7da19bb x86_64: keep the floating-point argument registers across a stack-call entry

Author: Jaime Dias, 2026-12-21

x86_64: keep the floating-point argument registers across a stack-call entry

A library function with a stack-call interface (stdc, stdcio, posixc,
z1, png, bz2, tiff) is entered through a thunk that calls
__aros_setoffsettable() before it jumps to the function. The thunk kept
the integer argument registers and %rax, but not %xmm0-%xmm7, which
carry floating-point arguments and which the callee may change: they are
caller-saved. The first call a task makes sets up its task storage
(SetTaskStorageSlot()), and where that path uses a vector register the
argument is lost: cos(x) then computes cos() of what was left in %xmm0.

Seen on Linux hosted x86_64 with the SMP build, where the first cos() of
a new task returned NaN, and decorator.library's gradient, which divides
by a value made from cos() and sin() of the angle, stopped input.device
with a division by zero whenever a window was drawn. The thunk now saves
%xmm0-%xmm7 too; the stack stays 16-byte aligned for the call.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw

## 52af27ae36 hosted: repeat a secondary's slice timer until it is disarmed

Author: Jaime Dias, 2026-12-21

hosted: repeat a secondary's slice timer until it is disarmed

The slice of a hosted secondary CPU was a one-shot timer. Once it had
run out while nothing else was ready for that CPU, the CPU had no
interrupt left: it slept in the host until an IPI came. A task made
ready on another CPU that this one could also run (TASKAFFINITY_ANY)
does not send it one, so an idle secondary never took such work, and
a busy one never gave its task's turn to it. Every such task ran on
the CPU that made it ready.

The boot CPU's SIGALRM and a native CPU's local timer are periodic, and
that is what the scheduler relies on to look at the ready list again.
The secondary's timer now fires once a slice until it is disarmed.

Measured with guest-anyspread (8 compute tasks created with
TASKAFFINITY_ANY, 8 CPUs): before, all ran on CPU 0 and took 7.9 times
one task's time; after, they ran on all 8 CPUs and took 1.35 times.
The uniprocessor kernel does not use the timer.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw

## 0468d43a6d hosted: an idle secondary looks for ready work once a tick

Author: Jaime Dias, 2026-12-21

hosted: an idle secondary looks for ready work once a tick

A secondary CPU idles in its bootstrap task, waiting in the host for an
IPI. A task made ready on another CPU that this one may also run
(TASKAFFINITY_ANY) sends none, and a woken task is handed to the first
CPU of its mask: the idle CPU finds such work only when its timer next
makes it look at the ready list. With the slice timer that was every
80 ms (four ticks), and a render with 8 threads, which wake each other
often, ran slower than with 4.

The boot CPU looks at the ready list on each timer tick, and a native
CPU on each local timer interrupt. The idle task now arms a timer of one
tick (1/VBlankFrequency, 20 ms) before it waits; each expiry is a
scheduling point. While a task runs the slice timer is as before.

C-Ray 256x256, 128 samples, on 8 CPUs (Linux host: 4 cores, 8 threads):
-j 1 about 6.0 s; -j 8 2.9 s with the slice timer, 2.3 s with the tick.
A 1 ms tick, a native heartbeat's rate, gave 1.8 s but made -j 1 20 %
slower: the idle CPUs' looks contend with the busy ones. Offering a
newly ready task to an idle CPU directly would need a decision in the
shared scheduler; that is left to later work. guest-cpuload still reads
0-2 % on idle CPUs.

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
Claude-Session: https://claude.ai/code/session_017akNWuDLMHkkmU2UbZQGWw
