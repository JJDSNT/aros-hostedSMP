# Qualification plan

All results must identify source commit, patch/branch, toolchain + SDK pair,
Linux kernel, libc, CPU topology/affinity/cgroup restrictions, target,
configuration, exact commands, repetitions, logs and known gaps. Host-only
checks are not guest results; successful compilation is not runtime evidence.
Obtain a single-CPU hosted baseline and available native SMP reference.

## Host primitive experiments (H0)

- Two registered pthreads with independent TLS/errno and signal masks.
  Directed signal goes only to the target, including masked/unmasked and
  idle wake; non-guest worker does not run guest callbacks.
- Register alternative signal stack on each worker; verify handler stack
  bounds, nested signals and frame/context integrity under stress.
- Test candidate CPU-local access (GS or alternatives) with host TLS intact.
- Distinguish process from thread CPU time and measure tick delivery under
  load. Include signal coalescing and missed/deferred tick cases.
- Failure injection for partial worker startup, teardown and late signal.
  Record unsupported host APIs or architectures, don't silently fall back.

## AROS tests

Use the upstream
[SMP suite](https://github.com/aros-development-team/AROS/tree/ac8f8469ba0c2a46f152dbffe4469bc22430d8a3/developer/debug/test/smp).
Relevant tests include SMP-Preempt, SMP-Affinity, SMP-SigRace, SMP-RemRun,
SMP-Sched, SMP-Sem, SMP-Lists, SMP-MultiWake, SMP-SoftInt, SMP-Timer,
SMP-DoIO, SMP-Proc, SMP-PThreads, SMP-PThreads-Net, SMP-Net and SMP-Stress.
Check exact target/program names against selected upstream revision; classify
hardware/MMU-specific tests rather than claiming blanket coverage.

| Category | Evidence / negative control |
|---|---|
| Real concurrency | Pin two CPU-bound guest workers to distinct vCPUs backed by two host CPUs, verify overlapping execution with per-thread CPU time and elapsed time; compare one-vCPU control, avoid claiming linear scaling. No same-task dual execution. |
| Preemption | Two equal-priority non-yielding tasks per core both make progress; disable/fail the quantum path in a test control. Test global clock rate separately. |
| Ownership | Affinity/migration, enqueue/park/wake, removing running and waiting tasks, stale generation, signal vs deletion, IPI queue saturation and deadlock probes. |
| Context | GPR/flags, FP/SIMD/XSAVE as supported, mask, exception path, stack guards, interrupted hostcall restrictions, errno/TLS across task switches; repeat across cores. |
| Hosted boundary | Device IRQ routing, callback ownership, direct hostcall audit, host worker exclusion, blocking I/O/lock contention, native vs host pthread distinctions, partial startup/stop. |
| Resources | All allocations, worker threads, signal stacks, queues, file descriptors released on supported normal shutdown and failed startup; bounded resource cost, stress and repeated cycles. |
| Regression | Normal hosted single-CPU build and SMP-enabled one-vCPU run; relevant native SMP tests when shared code changes; compiler/architecture variants and explicit remaining gaps. |
| Consumers | Optional AROSTCP network load, independent Inference contexts, concurrent Agents runs, Flow tasks on qualified target. Measure throughput/latency/CPU and effects; no assumed gain. |

Do not use host CPU count alone as evidence of guest parallelism. An
overlapping run must be observed without relying only on guest-reported core
IDs. Avoid extrapolating x86_64 LE success to m68k, other architectures or
big-endian behavior. Record failures and hang timeouts; tests need suitable
negative controls demonstrating they would fail in the absence of the
feature. Keep reference pairs read-only and use registered overlay guests
under shared SDK policy.

## Evidence format

Store reproducible compact logs and manifests under AI_context/evidence/
by gate and run. Large binaries/images stay in managed workspaces with
identities and regeneration instructions. Record acceptance separately from
execution; only owner-accepted scope may be marked accepted.

## Per-CPU monitor and rendering workload

- **SysMon.** Select the per-CPU processor graph in `SYS:System/SysMon`.
  Compare the graph count and `processor.resource`'s
  `GCIT_NumberOfProcessors` with the online Exec CPU count and the boot
  affinity snapshot. Move a pinned compute task among the online CPUs,
  then run one task on each. Each corresponding graph must show load
  rising during work and falling after it ends. Record the graphs, the
  raw `GetCoreInfo(..., GCIT_ProcessorLoad)` samples and host thread
  CPU time from the same interval.
- **C-Ray.** Build [the Contrib port](https://github.com/aros-development-team/contrib/tree/918b13c7488849e71a8d9a8abd5e0e46bb9d521d/gfx/c-ray)
  for AROS x86_64 and render the same scene with `-j 1` and `-j 2`.
  The port links AROS pthreads. Confirm the reported number of local
  workers and observe them as Exec tasks. Compare output pixels, elapsed
  time and per-CPU execution across the ordinary and SMP guests. Repeat
  a longer run with SysMon active. Run locally without network workers.
  This Contrib revision's CPU-detection fallback returns one on AROS
  and limits the explicit `-j` override to two. Use scheduler workloads
  for full-allocation scaling until the renderer can discover the
  larger guest CPU count.

The generic hosted processor load query currently returns zero. The
SysMon utilization check therefore depends on guest per-vCPU accounting.
Expose it through indexed `KrnGetCPUAttr(KATTR_CPULoad, cpu)`, following
the PC processor implementation. Indexed queries cover CPU IDs beyond
the 32 slots in the legacy system-attribute range.
The independent overlap measurement remains part of SMP acceptance.
