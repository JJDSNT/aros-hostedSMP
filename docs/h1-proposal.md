# H1 proposal: parked secondary CPU thread

The [H1 guest evidence](../AI_context/evidence/H1/guest-lifecycle.md)
records the implementation and test results for this boundary.

Implement an opt-in Linux hosted x86_64 startup path that creates one
secondary pthread, initializes its CPU-local state and alternate stack,
parks it, and joins it during shutdown. Passing H1 requires an AROS guest
boot and shutdown with that path active, a rejected startup under injected
failure, and the same single-CPU smoke test in the ordinary build. The
secondary executes only lifecycle code in H1. Its creation does not change
the public count of CPUs available to run Exec tasks.

## Patch boundary

1. Keep the option private to Linux hosted x86_64 and off by default.
   Use `AROS_HOSTED_H1=park` on the Linux bootstrap process to request
   the secondary, and `AROS_HOSTED_H1=fail-startup` for failure injection.
   Set up the secondary only after `core_Start` finishes
   installing process-wide signal dispositions and the x86_64 FP-frame
   probe has restored the SIGUSR1 disposition.
2. Allocate the worker record and coordinate startup with the boot thread.
   Initialize the worker's logical ID, supervisor depth, interrupt mask,
   host errno pointer and alternate stack in the worker. Preserve the
   worker's host TLS. Bootstrap host code owns the worker and the kernel
   invokes it through an optional, internal HostInterface extension.
   This lets an older bootstrap continue to boot the regular path.
3. Block guest timer and I/O signals when creating the worker so it inherits
   a blocked mask. Restore the boot thread's mask on the boot thread.
   Publish internal readiness only after stack registration, mask checks
   and CPU-local initialization. Co-locate publication and rollback so
   failed workers can never be mistaken for dispatch targets.
4. Park the worker on a host synchronization primitive. Shut it down through
   that primitive and join it before freeing the worker record. Leave
   interrupts on their existing path and avoid registering an IPI
   destination in H1.

Keep the worker lifecycle changes apart from selecting a new scheduler,
changing the timer, and changing Exec's public CPU queries. Use
[the boundary map](source-audit.md#hosted-scheduler-boundaries) when
reviewing entry points and any existing shared state this patch touches.

## Acceptance

| Run | Expected result |
|---|---|
| Ordinary hosted boot, option off | Existing one-CPU smoke test passes and the secondary is never started. |
| Experimental boot, option on | Exactly one secondary initializes and parks. Internal diagnostics report logical IDs 0 and 1 and independent local state. The ordinary smoke test still reports one scheduler-visible CPU. |
| Failure before readiness | Inject failure after alternate-stack registration. No secondary readiness is published, the thread is joined, and the boot reports experimental initialization failure explicitly. |
| Repeated clean shutdown | Secondary acknowledges stop, leaves the parked state, disables and releases the stack, and is joined before host resources are released. |

Use the [single-CPU baseline runner](../experiments/run-guest-up.sh) with
the reference guest and overlay the changed modules. Keep each run's image
identity, boot logs, diagnostics and exit status. Verify the ordinary path
alongside the experimental one.

The host evidence covers [signal routing and nesting](../AI_context/evidence/H0/host-signal.md),
[worker lifecycle](../AI_context/evidence/H0/host-worker-lifecycle.md), and
[per-thread CPU accounting](../AI_context/evidence/H0/host-cpu-clock.md).
The guest still needs the checks above. IPI delivery during shutdown belongs
to H2. Full register preservation, alternative-stack frame lifetime during
task handoff, and guest preemption require separate evidence before the
secondary can dispatch Exec tasks.
