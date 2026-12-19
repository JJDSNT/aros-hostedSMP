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
The boot thread retains guest scheduling until the Exec platform path
below is in place.

## Reuse x86 ownership transitions

The [draft scheduler extraction](../patches/aros/drafts/share-x86-scheduler-ownership.patch)
moves the x86 scheduling, switch and dispatch function bodies to a shared
include. PC supplies the existing APIC affinity predicate and its own
initialization. Hosted can supply a two-CPU affinity predicate, its own
idle wake and the same Exec ownership operations. No native port is
enabled by the draft. Expanding the PC include and substituting its
predicate reconstructed the original PC source byte-for-byte.
The native PC target still needs its build and runtime checks before
adopting the extraction.

Keep the scheduler's ordered Running → Ready → Wait → Spinning locking.
Use the common spinlock body and the existing x86 atomic steps. Implement
per-CPU current-task, nest-count, quantum and park/evict operations for
the hosted configuration. A CPU-local operation that is reachable from
a migratable context needs a single GS-relative read or update, as PC
uses. The tested hosted GS pointer suffices for initial pinned callbacks
and nonmigrating kernel entry, with host FS TLS left intact.

## Enter Exec with a valid task

Build each secondary bootstrap task on the boot CPU, following
`arch/all-pc/kernel/smp_exec.c`: reserve its stack and context, initialize
the ETask and restrict its affinity before allowing it to call Exec.
Publish the secondary CPU mask only when its bootstrap task and kernel
state are ready. A host pthread that has no current task can still run
the H2 callback, but cannot safely enter an allocator or semaphore that
may block on behalf of the current task.

Use a separate, opt-in hosted SMP build configuration for the Exec SMP
layout and API contracts. In addition to kernel and Exec, the first
guest image must overlay the modules it actually boots that compile
different SMP call paths, including task.resource, timer.device,
dos.library and intuition.library where used. Public structures with
existing platform SMP padding still need a size and offset check against
the normal hosted SDK. Favor this component inventory over a blanket
rebuild of unrelated modules.

## Publish a task only after context is safe

Save the entire outgoing guest context and CPU-local errno before
publishing it as ready. The outgoing Linux signal frame stays on its
own guarded per-CPU stack. When a task becomes eligible for another
CPU, the first CPU must also be done reading its TCB and old stack.
Review the fallback in `core_Dispatch`, which still references the
previous task after `core_Switch` has published its state. A retiring
task needs either an explicit retained reference through that interval
or a handoff contract that ends all such reads before publication.

Initial dispatch should keep guest tasks pinned to their assigned CPU.
Exercise the per-thread quantum with two non-yielding compute tasks on
one CPU and keep the existing global guest timer on the boot CPU. Only
then place one eligible compute task on each CPU and verify overlap.
Keep native services and calls into the host on their current owner
until their locking and thread-local behavior have been audited.
