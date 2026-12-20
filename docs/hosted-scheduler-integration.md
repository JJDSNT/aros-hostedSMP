# Hosted Exec scheduler integration

The target is two CPU-bound, non-yielding Exec tasks executing concurrently
in Linux hosted x86_64. They must be separately schedulable, preemptible,
and owned by exactly one CPU at a time. Establish overlap using host
thread CPU accounting, and keep the existing uniprocessor build as a control.
This is the first scheduling milestone. The final count follows the host
process's available logical CPUs at each boot, with dense guest IDs for
sparse Linux affinity masks.

The experimental kernel now uses the upstream IPI queue to call across
the two host threads. This path still runs restricted kernel hooks.
The shared queue table is sized from the Linux affinity count at
boot, with a minimum of two entries for the current transport diagnostic.
Transport admission is independent of storage capacity.
The boot thread retains guest scheduling until the Exec platform path
below is in place.

## Reuse x86 ownership transitions

The [scheduler extraction](../patches/aros/0014-exercise-shared-x86-scheduler-in-hosted.patch)
puts the shared x86 scheduling, switch and dispatch bodies behind the
PC and Linux hosted entry points. PC supplies its existing APIC affinity
predicate and initialization. The experimental hosted boot exercises the
shared uniprocessor branch with real Exec tasks on CPU 0. The ordinary
hosted boot still selects its existing scheduler. Hosted preserves its
signal-based idle entry when the ready queue is empty.

The [guest bootstrap task test](../AI_context/evidence/H3/guest-bootstrap-task.md)
uses CPU 1's task and nesting slots from a controlled IPI hook. CPU 0
prepares the task with the same allocator and ETask setup as native PC.
The hook checks `FindTask(NULL)`, `Disable`/`Enable` and `Forbid`/`Permit`.
CPU 1 clears its slot before CPU 0 frees the task. CPU 0's scheduler fields
are checked across the callback.

Keep the scheduler's ordered Running → Ready → Wait → Spinning locking.
The hosted bootstrap exercises the common spinlock body and existing x86
atomic steps through the kernel entry points. Implement
per-CPU current-task, nest-count, quantum and park/evict operations for
the hosted configuration. A CPU-local operation that is reachable from
a migratable context needs a single GS-relative read or update, as PC
uses. The tested hosted GS pointer suffices for initial pinned callbacks
and nonmigrating kernel entry, with host FS TLS left intact.

## Enter Exec with a valid task

The shared task constructor allocates the TCB and register frame and
initializes the ETask on the boot CPU. The hosted diagnostic attaches an
Exec-owned stack and initializes the frame through x86 `PrepareContext`.
CPU 1 enters this stack directly from its host thread with the IPI
transport active. Its entry checks supervisor depth zero, calls CPU 0
from the task stack, and returns through the x86 task exit stub. The
kernel verifies a second IPI round trip before closing the diagnostic.
The transfer checks a CPU 1-only guest affinity mask through the same
bitmap operations used by the PC target and by the shared IPI queue.
The same transfer rejects a CPU 0-only mask on CPU 1 before installing
a current task. Hosted uses `KrnAllocCPUMask`, `KrnClearCPUMask`,
`KrnGetCPUMask`, `KrnCPUInMask` and `KrnFreeCPUMask` for this transfer.
The boot diagnostic supplies a fixed mask capacity until all its masks
are released. The task's private ETask owns the mask and releases it
through the usual Exec cleanup. Scheduler startup still needs to retain
the capacity and keep the CPU online while the shared scheduler owns
Exec tasks.

The secondary host thread is pinned before readiness is published.
It maps guest index 1 to the second eligible Linux CPU, with the sole
eligible CPU used for the single-CPU diagnostic. Host thread placement
and Exec task affinity are separate contracts. CPU 0 retains the
launcher's original Linux affinity.
Publish the secondary CPU mask only when its bootstrap task and kernel
state are ready. A host pthread that has no current task can still run
the H2 callback, but cannot safely enter an allocator or semaphore that
may block on behalf of the current task.

The [opt-in build](../AI_context/evidence/H3/guest-exec-smp-build.md)
generates the Exec SMP layout and boots CPU 0 with the shared x86
scheduler. The host supplies the shared native task-state transition
and handles park and retire paths in its signal-based syscall.
The public layout probe compares selected sizes and offsets against
the normal build. The opt-in build keeps the CPU mask domain active and
enables the scheduler's ETask affinity checks on CPU 0. For two-CPU
qualification, overlay the boot modules
that compile different SMP paths, including task.resource, timer.device,
dos.library and intuition.library where used. Use this component
inventory to scope the build.

## Publish a task only after context is safe

Save the entire outgoing guest context and CPU-local errno before
publishing it as ready. The outgoing Linux signal frame stays on its
own guarded per-CPU stack. When a task becomes eligible for another
CPU, the first CPU must also be done reading its TCB and old stack.
Hosted SMP clears its CPU-local current-task slot under the running-list
lock before publishing the outgoing task. The hosted dispatcher does
not reuse the outgoing task when the ready queue has no eligible entry.
The idle loop waits for work with no current task. Remote `RemTask()` now
marks a running task for eviction and requests its owner CPU to leave it.
That CPU switches from its guarded signal stack, removes the task from
`TaskRunning`, clears its current-task slot, and publishes `TS_INVALID` only
after it has stopped using the task. The remover waits for that publication
before releasing task storage. A two-vCPU guest verifies removal while the
target is busy inside `Forbid()`, which prevents it from voluntarily yielding.
See the [remote removal evidence](../AI_context/evidence/H3/guest-remote-task-removal.md).

The Linux hosted SMP path also handles a live task whose new affinity excludes
its current CPU. The source CPU switches it to `TaskReady` and notifies the
eligible destinations after publication, so an earlier destination IPI cannot
be lost while the task still belongs to `TaskRunning`. These additions are
guarded by `AROS_LINUX_HOSTED_IPI`; the common x86 scheduler and Exec SMP
contract remain selected by `__AROSEXEC_SMP__`. The guest checks both migration
directions with a non-yielding task. See the
[running-task migration evidence](../AI_context/evidence/H3/guest-running-task-migration.md).

Initial dispatch should keep guest tasks pinned to their assigned CPU.
The startup diagnostic uses one-shot Linux thread CPU timers to switch
between two non-yielding bootstrap tasks on CPU 1 and verify a restored
XMM15 and errno value. Dispatch arms the timer for the selected
secondary task and switching out cancels it. The global guest timer stays
on the boot CPU. During
the diagnostic, a prepared CPU 0 task makes progress concurrently with
the preempting CPU 1 tasks on distinct Linux CPUs. The boot thread's
original Linux affinity is restored before startup continues.

Once both CPUs are online, place one ordinary compute task on each CPU
and verify overlap and preemption on both.
Keep native services and calls into the host on their current owner
until their locking and thread-local behavior have been audited.

When a task belongs to another CPU, hosted SMP Exec sends the forwarded
signal to that dense CPU number through the shared IPI queue. The direct
queue entry avoids allocation and a fixed-size stack mask. Task cleanup
uses the common cancellation path for queued calls referencing the task.
The startup diagnostic checks this queue contract before admitting
ordinary tasks to a secondary CPU.
The hosted `KrnScheduleCPU()` entry likewise posts a remote request
through the shared IPI bits. The receiver records it in its private
switch flag. Scheduler admission must consume that flag using the
interrupted guest context.

The opt-in build uses a guarded CPU-local signal stack for the boot CPU
even when the H2 transport is disabled. This keeps the Linux signal frame
off the task stack during scheduler publication. The updated bootstrap is
required for this variant. The ordinary path still uses the optional H2
stack setup. See the [guest switch check](../AI_context/evidence/H3/guest-scheduler-signal-stack.md).

The Linux directed IPI trampoline supplies the interrupted `ucontext_t`
at the outermost signal return, after the queue drain has restored the
interrupted task's errno. The directed path shares the normal interrupt
reschedule decision without dispatching global soft interrupts. It
requires a scheduler-owned CPU and a current task. During startup the
diagnostic checks that a forbidden switch leaves the request pending and
preserves the interrupted frame. Startup polling and pipe drains have
no interrupted task frame. CPU 1 still requires persistent scheduler
admission before it can dispatch ordinary tasks.

The opt-in startup diagnostic places its bootstrap task on TaskRunning
under the shared running-list lock. CPU 0 checks membership and ETask
ownership while CPU 1 runs on the prepared guest stack. CPU 1 clears
its slot and removes the task before returning to the host worker.
This bounded lifetime exercises the ownership transition before exposing
CPU 1 through the public CPU API. [Guest evidence](../AI_context/evidence/H3/guest-secondary-task-running.md)

The public kernel queries follow the bounded startup admission. The
diagnostic publishes the online count after installing the bootstrap on
TaskRunning and withdraws it before release. Persistent admission must
also let CPU 1 receive a directed scheduler interrupt with a live Exec
frame. Dispatch, idle and `KrnSti()` preserve the block on secondary
delivery of the hosted timer and UnixIO signals. The startup diagnostic
checks the live mask after `KrnSti()`. Persistent dispatch and idle still
need the same check on CPU 1. [Guest evidence](../AI_context/evidence/H3/guest-secondary-device-signals.md)

The opt-in `runtime-signal` mode keeps the directed IPI endpoint active
after DOS starts. It verifies a reschedule request and acknowledgment
between the boot CPU and the parked secondary, then closes admission
before joining the worker at shutdown. The persistent scheduler
uses that transport in the separate `online-signal` mode. An Exec idle
task holds CPU 1 online and the shared dispatcher preempts it for
ordinary tasks. Shutdown closes endpoint admission, wakes the idle
task and withdraws CPU 1 before joining the worker. The two-vCPU mode
pins both threads to distinct eligible Linux CPUs. [Guest evidence](../AI_context/evidence/H3/guest-online-secondary.md)
