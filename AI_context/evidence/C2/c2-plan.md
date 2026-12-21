# Gate C2: plan (written before the changes)

Claude, 2026-12-21. Owner's scope: a lean, intermediate consolidation to
enter milestone 3 safely; final consolidation and PRs after milestone 4.
Baseline: tag `hostedsmp-m2` (patches 0001-0060). Work on AROS branch
`claude/hosted-smp-c2` from `f2a63386b7`, new patches from 0061.

## Inventory (read on the baseline)

1. **The ordinary build carries the hosted SMP code.** `arch/all-linux/
   {kernel,exec}/make.opts` define `AROS_LINUX_HOSTED_IPI` for every
   `linux-x86_64` build, so the UP kernel (`168dfe4b`) compiles the H1/H2
   machinery, the hosted CPU masks and a spare `iet_CpuAffinity` field;
   all of it is dormant unless an environment variable selects a mode.
2. **Boot self-tests are the bring-up path.** In the SMP kernel,
   `core_Start()` reaches two online CPUs through `hosted_ipi_test()`:
   IPI round trips, spinlock, cancellation and reschedule tests, the
   Exec-slot tests and the live hand-off, with about 40 `[H2]`/`[H3]`
   serial messages that the harness greps (28 checks in run-guest-up.sh).
   About 900 of `kernel.c`'s 1919 lines are such tests or probes.
3. **Staged modes.** `AROS_HOSTED_H1=park|fail-startup` and
   `AROS_HOSTED_H2=queue|signal|runtime-signal|online-signal` replay the
   H1-H3 stages; only `online-signal` is the SMP configuration, and it
   must be asked for.
4. **Fixed at two CPUs** (milestone 3 work, listed in the roadmap): one
   secondary worker and its state in `h1_worker.c`, `readiness[2]`,
   `stop[2]`, the `cpu > 1` refusal, masks such as `secondary = 2`,
   `capacity = 2` and probes that name CPU 1.
5. **`AROS_LINUX_HOSTED_IPI` in shared code**: 33 blocks. The generic
   CPU-mask and CPU-number stubs in `rom/kernel` (7 files), the hosted IPI
   call path in `signal.c`, the hosted wrappers in `exec_util.c`,
   `remtask.c`, `kernel_scheduler.c`, `kernel_intr.h`.

## Changes

| Step | Change | Why for M3 | Shared code |
|---|---|---|---|
| C2.1 | Define `AROS_LINUX_HOSTED_IPI` only in the SMP variant | the ordinary build becomes upstream's again, so M3 work cannot touch it; removes the dormant-code risk | build files only |
| C2.2 | SMP bring-up without boot self-tests or staged modes: start the IPI port, go online when the host gives at least two eligible CPUs, fall back to one CPU otherwise; `AROS_HOSTED_SMP=0` forces one CPU. The tests leave the kernel; what they checked is covered by guest tests and the upstream suite, or moves to a separate diagnostic build if not | M3 rewrites the bring-up for N CPUs; doing it over a test battery fixed at two CPUs would multiply the work | hosted only |
| C2.3 | Hosted bodies of the generic `rom/kernel` CPU-mask and CPU-number stubs move to `arch/all-unix/kernel` overrides, the usual AROS port mechanism | M3 sizes masks from the CPU set; the code then lives in the port | removes conditionals |
| C2.4 | Architecture document of the production design and its limits; residual risks assessed for M3 | | docs |
| C2.5 | Requalification (incremental) | | |

Not in C2: the hosted IPI call path versus the native `core_DoCallIPI`
(`signal.c`), the scheduler conditionals, and folding the series' own
repairs (0053/0054/0058 and others): they do not block M3 and belong to
the final consolidation after M4, unless a step above touches them anyway.
Structures fixed at two CPUs stay for M3, except where C2.2 removes them
with the tests.

## Requalification (criteria before the changes)

- **C2.1**: the shared sources preprocessed for the ordinary build equal
  upstream's at the base (proof that the UP kernel is upstream's code);
  UP control boots.
- **C2.2**: checkpoint tier on the new binaries: full, sparse, fallback,
  smp-one, up, each once without and once under load; start-up failure
  (D5) at every delay once and 2.5 s under load once; D4 and D11 3 boots
  each; the upstream suite once; guest-tap and guest-tcp once on tap.
  The bring-up changes, so D5 and the start-up races get the repetitions.
- Every earlier pass condition holds; serial checks that only verified
  a removed self-test are replaced by the guest test that covers the same
  property, listed in the report.
