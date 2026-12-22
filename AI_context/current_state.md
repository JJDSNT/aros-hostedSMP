# Current state — aros-hostedSMP

## Completion tracker

| Milestone | Status | Evidence still required |
| --- | --- | --- |
| Admit CPU 1 to the Exec scheduler | Validated on Linux hosted x86_64 | Two CPUs remained online after DOS startup. Ordinary tasks preempted on both CPUs and overlapped on distinct Linux CPUs. [Evidence](evidence/H3/guest-online-secondary.md) |
| Qualify two-CPU Exec and hosted services | Closed by the owner (2026-12-21) | [Cross-CPU Wait/Signal, parked and running-task migration, and remote removal](evidence/H3/guest-running-task-migration.md) passed on full and sparse Linux affinity masks. [Exec Forbid/Disable contracts, spinlock and semaphore contention, message ports, priority inversion, DOS host I/O and UP fallback](evidence/H3/guest-m2-contracts.md) passed 200/200 with and without host load after fixing five inherited defects (0046–0049). Open: global timer rate, other hosted drivers, blocking host calls, upstream SMP suite, owner approval of the criteria. |
| Match the Linux process's eligible CPU count | Closed by the owner (2026-12-21), tag `hostedsmp-m3` | One guest CPU per eligible Linux CPU (8 here; sparse masks dense), patches 0064-0067, qualified on frozen binaries: [M3 report](evidence/M3/m3-report.md). |
| Qualify applications and regressions | Pending | Per-CPU load, a distributed C-Ray render and the ordinary UP regression suite pass. |

See the [roadmap](../docs/roadmap.md#remaining-milestones) for the four
milestones and the acceptance criteria.

2026-12-17: project initialized at the owner's request as an independent
research and development staging repository for Linux hosted SMP.

- H0 static source audit performed against upstream
  `ac8f8469ba0c2a46f152dbffe4469bc22430d8a3`; see [audit](../docs/source-audit.md).
- Leading hypothesis: host pthread per AROS virtual CPU, upstream SMP task
  semantics, opt-in experimental Linux x86_64 variant. Architecture and
  host primitive selection remain provisional.
- No guest SMP scheduling test, benchmark or upstream
  discussion/acceptance has occurred in this project.
- H0 research items remain open. H1's guest lifecycle tests passed on Linux
  hosted x86_64. H2 guest transport passed and H3 kernel integration is in
  progress. H4–H7 are pending. Normal hosted mode and native upstream
  ports must remain unaffected.
- [ISSUE-0001](issues/ISSUE-0001.md) tracks the remaining H0 audits and
  host experiments. H2 needs directed delivery and shutdown ownership
  before the secondary can handle guest interrupts.
- [Risk register and architecture](../docs/architecture.md) /
  [roadmap](../docs/roadmap.md) / [validation](../docs/validation.md).
- 2026-12-18: [Host signal probe](evidence/H0/host-signal.md) passed 100/100
  runs and rejected deliberate misrouting. The probe covers directed delivery
  of a pending signal, sigsuspend, alternate stacks and thread-local errno
  on this Linux host. Context, timing and lifecycle probes remain open.
  Active hosted pair:
  `2026-12-12-37ec9a91d0-image`.
- 2026-12-18: [Single-CPU guest baseline](evidence/H0/guest-up.md) booted
  and shut down four times from the active pair. An SDK-built guest
  application verified CPU count 1, CPU number 0 and return from DOS
  Delay. The two-CPU expectation was rejected in each run. The unchanged
  hosted kernel was also built and linked incrementally at `4bdb4827f9`
  and passed the same checks with the reference modules and userland.
- [Hosted scheduler boundary map](../docs/source-audit.md#hosted-scheduler-boundaries)
  records the routes to audit before secondary scheduling. Kernel-only work
  uses the reference guest with a kernel overlay.
- [Host CPU accounting](evidence/H0/host-cpu-clock.md) passed 30/30
  thread-clock tests and rejected 30/30 process-clock controls. Per-thread
  accounting is the candidate for vCPU execution time. Quantum delivery
  and global tick rate remain open.
- [Host worker lifecycle](evidence/H0/host-worker-lifecycle.md) passed
  100 normal cycles and 100 injected failures before online publication.
  The parked worker disabled and freed its alternate stack in both cases.
  Late-signal safety and AROS integration are pending.
- The host signal probe verifies nested handler placement in 100 runs and
  rejects 100 wrong-target and 100 blocked-nested controls.
- [H1 guest lifecycle](evidence/H1/guest-lifecycle.md) passed on AROS
  `codex/hosted-smp-h1` at `31f27d7fdbcd4e7fd3bf705848e33c49a9db5456`.
  Three parked boots shut down cleanly and three injected failures exited
  before guest startup. The regular path passed with both bootstrap
  revisions. Owner acceptance and upstream review remain separate.
- The [H1 source patch](../patches/aros/0001-linux-hosted-parked-secondary.patch)
  is stored in this project. [H2 host IPI probe](evidence/H2/host-ipi.md)
  drained both request bits in 200/200 coalesced wakes, rejected 200/200
  dropped-bit controls, and verified rejection of sends after endpoint
  closure while an admitted send was still in flight. The shared AROS queue
  needs admission before publication, rather than just at the raise hook.
- [H2/H3 guest validation](evidence/H2/guest-ipi.md) exercises the upstream
  IPI queue in both directions, guarded signal stacks, per-CPU supervisor
  state, x86 lock atomics, and actual Exec preemption with XMM15 and errno
  preservation on CPU 0. The tested patch series is tracked in this
  project. Secondary Exec dispatch remains open.
- The final target count follows the Linux process's eligible logical CPU
  count at every boot, including sparse host CPU IDs. The two-vCPU
  scheduling milestone remains an initial check. [Host CPU discovery](evidence/H3/host-topology.md)
  reported 8, 1 and 2 in the guest with the corresponding Linux masks.
  The one-per-CPU Exec startup policy remains to be connected to the
  discovered mask.
- [Hosted IPI capacity](evidence/H3/ipi-capacity.md) takes its queue
  capacity from the discovered count. The shared queue harness also
  exercises CPU 32, allocation failure, and out-of-range destinations.
- 2026-12-19: [C-Ray and SysMon data-source baseline](evidence/H6/c-ray-sysmon-baseline.md)
  passed on the reference and experimental guests with one Exec CPU.
  C-Ray rendered with one and two local pthread workers. The processor
  resource reported the correct count; hosted per-CPU load is pending.
- [Shared scheduler integration](evidence/H3/guest-shared-scheduler.md)
  exercises the common x86 scheduler with real Exec tasks on CPU 0.
  The secondary IPI check uses the standard Exec task and nesting calls
  with private state, while CPU 0 retains its legacy fields.
- [Secondary bootstrap task](evidence/H3/guest-bootstrap-task.md) uses
  the native x86 constructor to prepare an Exec task and ETask before
  installing it in CPU 1's private current-task slot for an IPI callback.
  [Bootstrap context entry](evidence/H3/guest-bootstrap-context.md)
  runs the diagnostic on the task's Exec stack using the normal x86
  initial frame and exit stub. The [direct handoff](evidence/H3/guest-bootstrap-handoff.md)
  enters the same frame on the secondary host thread outside the IPI
  handler. The [live handoff](evidence/H3/guest-live-handoff.md) keeps IPI
  admission open, calls CPU 0 from the bootstrap stack, and verifies a
  reciprocal call after the task returns. Hosted still needs affinity
  and the shared SMP scheduler ownership path.
- [Secondary Linux placement](evidence/H3/guest-secondary-affinity.md)
  binds the experimental CPU 1 host thread to the second eligible Linux
  CPU in ascending order, or the sole eligible CPU in the one-CPU
  diagnostic. This is host placement. Exec task affinity and online
  scheduler ownership remain pending.
- [Bootstrap guest CPU mask](evidence/H3/guest-task-affinity.md) applies
  the same bitmap operations as native x86 and the shared IPI queue.
  The hosted handoff rejects a CPU 0-only bootstrap on CPU 1, then enters
  the bootstrap with a CPU 1-only mask. The mask currently belongs to the
  handoff descriptor. Publishing it in the Exec SMP ETask and admitting
  the CPU to the scheduler remain pending.
- [Kernel mask API](evidence/H3/guest-kernel-affinity.md) supplies the
  hosted bootstrap mask through the same kernel calls used by Exec SMP.
  The numbered CPU domain exists only during bootstrap validation and
  closes before the uniprocessor guest starts ordinary tasks.
- [ETask affinity ownership](evidence/H3/guest-etask-affinity.md)
  stores the bootstrap mask in its private ETask and releases it
  through Exec cleanup. The handoff checks the mask before installing
  the task and again from its Exec stack. The CPU still needs admission
  to the shared SMP scheduler and a persistent online lifetime.
- [Hosted spinlock API](evidence/H3/guest-spinlock-api.md) runs the
  standard kernel spinlock functions with x86 atomics during bootstrap.
  The guest exercises cross-CPU contention and confirms that a write
  lock taken from the secondary Exec stack records the bootstrap task.
- [Direct Exec IPIs](evidence/H3/guest-directed-exec-ipi.md) add a
  single-CPU entry to the common call queue. Hosted SMP forwarding can
  use a dense CPU number without a 256-entry stack mask. The startup
  guest checks queued cancellation while retaining a second request.
- [Opt-in Exec SMP build](evidence/H3/guest-exec-smp-build.md) boots
  Linux x86_64 with `__AROSEXEC_SMP__`, the shared x86 scheduler and
  native x86 task-state transitions. The build runs on CPU 0 and
  explicitly refuses H2 activation until secondary admission is ready.
- [Persistent scheduler affinity](evidence/H3/guest-exec-smp-affinity.md)
  enables the real Exec affinity policy on the opt-in build's CPU 0
  using the native x86 boot-mask initialization. Mask allocation and
  `task.resource` affinity remain usable after startup.
- [Remote reschedule IPI](evidence/H3/guest-remote-reschedule.md) routes
  `KrnScheduleCPU()` to the selected secondary and sets its private
  switch flag. H2 checks routing and CPU 0 isolation. Actual secondary
  preemption still needs to consume the flag with a scheduler context.
- [Scheduler signal stack](evidence/H3/guest-scheduler-signal-stack.md)
  gives the opt-in boot CPU a guarded private stack for signal-driven
  context switches before tasks can be published to another CPU. The
  checkpoint still admits only CPU 0 to the scheduler.
- [Directed IPI return context](evidence/H3/guest-ipi-return-context.md)
  delivers the interrupted frame after the outermost signal drain. The
  H2 guest verifies it while CPU 1 uses its Exec bootstrap stack. The
  four remaining milestones are recorded in the [roadmap](../docs/roadmap.md#remaining-milestones).
- [Outgoing task ownership](evidence/H3/guest-scheduler-task-release.md)
  clears the hosted SMP current-task reference before publishing the
  task to a shared list. Idle dispatch works without that reference.
  Cross-CPU task reuse and remote eviction still need validation.
- [IPI scheduler return](evidence/H3/guest-ipi-scheduler-return.md)
  shares the interrupt reschedule decision with the directed IPI path.
  Startup diagnostics remain outside the scheduler and exercise the
  deferral while task switching is disabled.
- [Secondary TaskRunning ownership](evidence/H3/guest-secondary-task-running.md)
  publishes the bootstrap task in the opt-in SMP build's running list
  during the bounded startup diagnostic. CPU 0 observes CPU 1 ownership
  and verifies removal before freeing the task. CPU 1 still needs a
  persistent online lifetime and an independent quantum.
- [Scheduler CPU identity and count](evidence/H3/guest-scheduler-cpu-count.md)
  connects the public kernel queries to bounded scheduler admission.
  Both CPUs observed count 2 during the startup diagnostic and CPU 0
  observed count 1 after withdrawal. The runtime milestone still needs
  preemptible tasks on two CPUs and persistent admission.
- [Secondary device signal mask](evidence/H3/guest-secondary-device-signals.md)
  keeps the hosted timer and UnixIO signals blocked on CPU 1 when
  guest interrupts are enabled. Context restore and idle use the same
  policy, with secondary runtime validation still pending.
- [Secondary quantum timer](evidence/H3/guest-secondary-quantum.md)
  uses the Linux thread CPU clock to expire CPU 1's private Exec slice
  during bounded startup. Periodic scheduling of ordinary tasks and
  a persistent online CPU remain pending.
- [Secondary preemption](evidence/H3/guest-secondary-preemption.md)
  exercises two timer-driven task switches on CPU 1 and checks that
  the first task resumes with its XMM15 and errno restored. The
  [retained logs](evidence/H3/logs/README.md) are stored in git.
- [Bootstrap overlap](evidence/H3/guest-bootstrap-overlap.md) checks
  CPU 0's progress from an executing CPU 1 task while the two threads
  are pinned to distinct Linux CPUs. The single-host-CPU control keeps
  the task switches and excludes distinct-CPU overlap.
- [Dispatch-owned quantum](evidence/H3/guest-dispatch-quantum.md) moves
  timer setup from the peer task into secondary dispatch. The opt-in
  build has a durable directory so a restart only discards temporary
  overlays and unarchived logs.
- [Runtime directed IPI](evidence/H3/guest-runtime-ipi.md) retains the
  directed transport through DOS startup and verifies a round trip
  from an ordinary guest command to the parked secondary. CPU 1 stays
  parked in that transport-only mode.
- [Persistent two-vCPU scheduler](evidence/H3/guest-online-secondary.md)
  keeps CPU 1 online after DOS startup in the opt-in `online-signal`
  mode. Contention, migration, task lifecycle and hosted service stress
  coverage remain open, along with sizing beyond two CPUs.
- 2026-12-20: **Handoff to Claude.** The owner moved the implementation
  line from Codex to Claude at `24ae2bc768` (patch 0045). Codex's
  worktree, builds and run directories stay intact. Claude works in
  `~/AROS-hostedsmp-claude` (branch `claude/hosted-smp-m2`) with builds
  `~/aros-build-hostedsmp-up-claude` and `~/aros-build-hostedsmp-smp-claude`
  and runs in `~/aros-hostedsmp-runs-claude`, all registered in
  `~/aros-sdk/WORKSPACES.md`. The 45 numbered patches replayed onto
  `4bdb4827f9` reproduce the `24ae2bc768` tree exactly (same git tree
  `e1fddd947b`). The owner adopted the working principles, milestone 2
  acceptance criteria draft and consolidation gate C2 recorded in the
  [roadmap](../docs/roadmap.md#working-principles-for-every-milestone).
- [ISSUE-0002](issues/ISSUE-0002.md) tracks the defects found by review
  of patches 0043–0045, separately from regressions of new patches.
- [Milestone 2 contracts](evidence/H3/guest-m2-contracts.md): Claude
  reproduced the 0045 baseline (160/160, SMP kernel byte-identical), then
  reproduced and fixed five inherited defects (ISSUE-0002). The hosted
  `KrnScheduleCPU()` broke `Forbid()` and `Disable()` on the calling CPU.
  The new `experiments/guest-m2.c` suite and `run-matrix.sh` passed 200/200
  at patch 0049. Testing is now tiered (smoke, checkpoint, acceptance).
- [M2 part B](evidence/H3/m2b-suite-timer-h4.md), checkpoints only:
  the upstream SMP suite runs 21/23 on a full SMP guest layer (MMap is a
  hosted limitation); the qualification guest was a hybrid (D7). Fixed
  D6 (hosted timer.device without SMP locks, patch 0050) and D8 (CPU 1
  slice on the thread CPU clock, no idle tick; patch 0051). guest-timer
  and guest-hostblock (H4) pass on UP and SMP. D5 fault injection: late
  secondary falls back to one CPU; a secondary that never answers still
  hangs the process (open). D4 open; observation O1 open. Next: D5
  claim/exit fix, spinlock contention, driver coverage matrix, formal
  acceptance matrix, then gate C2. Native SMP not built or claimed.
- [M2 part C](evidence/H3/m2c-d5-d9-o1-spinlock.md): 0052 qualifies D5
  by fault injection (withdrawal, thread release, no late entry); 0053
  fixes D9 (unixio.hidd interrupt list, found by the
  [driver coverage matrix](evidence/H3/m2-driver-coverage.md)); O1
  explained; spinlock test measures cross-CPU contention. Consolidated
  [upstream suite matrix](evidence/H3/m2-upstream-suite-matrix.md).
  [Global timer on CPU 0](research/global-timer-cpu0.md): option A
  recorded (equivalent to native; five limitations documented).
- [M2 part D, owner's checks](evidence/H3/m2d-owner-checks.md): 0053 had
  introduced a deadlock (handler `Signal()` waiting on an exhausted IPI
  pool while the other CPU spins for the list lock in `Disable()`),
  reproduced and fixed by 0054; D5 hardened by 0055 (a released vCPU
  thread runs no kernel code); fallback versus error exits tabulated; O1
  refined with wake-up latency (preemptive wake-ups equivalent; equal
  priority 20 ms on CPU 0, 80 ms on CPU 1). New D10 (tap/eth lists under
  `Disable()` only; static; owner decision). The acceptance run at 0053
  was stopped after 19/19 boots and must be rerun on the final code.
  **D4 stays open.**
- [M2 part E](evidence/H3/m2e-d10-network-drivers.md) (2026-12-21, paused
  here at the owner's request): D10 reproduced in a private network
  namespace and fixed for tap (0056) and eth (0057) with a per-unit
  semaphore; 0054's restrictions shown to be new relative to the original
  unixio contract; draft 0058 (handler self-removal) saved, not built.
  O2 recorded (Exec Open/Close under CPU-local Forbid).
- [M2 part F](evidence/H3/m2f-migration-races.md) (2026-12-21): 0058
  (handler removal), 0059 (D11, hosted per-CPU state, severe), 0060 (D4,
  original design kept, RC11 model of its ordering). Final 0060
  (f2a63386b7) passed the checkpoint; guest-tap 3/3 on tap and eth;
  AROSTCP smoke PASS on tap and eth, SMP and UP (eth needed checksum
  offload off on the veth: an eth.device finding, same on UP). Upstream
  candidates classified by origin and kind in docs/upstream.md (0046-0060;
  0001-0045 left for after M4). D4 technically closed (owner).
- [M2 formal acceptance](evidence/H3/m2-acceptance-report.md)
  (2026-12-21, incremental): every boot passed on frozen artifacts
  (bootstrap 2f79f206, SMP kernel 93e2828e, UP kernel 168dfe4b). Awaiting
  the owner's acceptance; C2 (lean) and M3 not started.
- **M2 closed by the owner (2026-12-21)** on that report and its limits.
  Baseline: project tag `hostedsmp-m2`, patches `0001`-`0060` with the
  digest in `patches/aros/README.md` (the project alone rebuilds the AROS
  side: `experiments/verify-aros-series.sh`). C2 (lean) approved and
  started; no upstream contact.
- **Gate C2 done (2026-12-21)**, awaiting the owner's review:
  [report](evidence/C2/c2-report.md).
  - The ordinary build no longer compiles the hosted SMP code.
  - Bring-up has one production path, with no self-tests or staged modes.
  - The CPU-mask bodies are in unix overrides.
  - The design is in docs/hosted-smp-design.md.
  - AROS branch `claude/hosted-smp-c2` `2c3ff69fe6`; patches 0061-0063,
    with the digest in patches/aros/README.md.
  - Requalification: 46 boots on frozen artifacts (bootstrap 52660535,
    SMP kernel 813e7de4, UP kernel 37a5e11f), all PASS, except SMP-MMap
    (known limit).
  - M3 not started. Nothing pushed since the M2 push.
- **C2 closed by the owner and published (2026-12-21)**: project main and
  tag `hostedsmp-c2` at 7fee1a8; AROS `claude/hosted-smp-c2` with tag
  `hostedsmp-c2`. M3 authorized and in progress.
- **M3 closed by the owner (2026-12-21)**, tag `hostedsmp-m3` (project and AROS), AROS branch `claude/hosted-smp-m3`
  (local only), [plan](evidence/M3/m3-plan.md):
  - `ba006d99e4` (0064) brings every eligible Linux CPU online (guest CPU k on
    the k-th eligible Linux CPU). Smoke PASS on full 8, lane, sparse,
    pair, fallback, smp-one, up and D5 for CPU 1 and CPU 3.
  - `08b9c7e51b` (0065) IPI pool: with 8 CPUs the 64-entry pool fills in ordinary
    signal-heavy work; SMP-SigRace phase 3 deadlocked 3/3 because the
    hosted `krnIPIPortCanServe()` answered FALSE. Contract fix; 3/3 PASS.
    [Evidence](evidence/M3/ipi-pool/README.md).
  - `5009a601f8` (0066) SMP-SoftInt hang (5/6 with 4+ CPUs): ABBA between
    TaskReadySpinLock and TaskRunningSpinLock, because the hosted
    reschedule ran in task mode where native ports use a supervisor
    system call; `KrnSpinLock()`'s priority restore then took TaskRunning
    while holding TaskReady. Platform adaptation; 8/8 PASS.
    [Evidence, backtraces and causal chain](evidence/M3/softint-deadlock/README.md).
    A related shared-code exposure (SetTaskPri's own priority restore) is
    recorded by static analysis only.
  - Global timer, H4 on 8 CPUs (kernel 0a0984a4), once without load: Delay(1) on the other CPU at most 25 ms and spin gap at most 1 ms (M2: 49 ms and 28 ms); Disable() on CPU 0 still delays CPU 1 timers about 1 s (known M2 limit). No intervention. [Results](evidence/M3/timer/h4-full8-results.txt).
  - `c927d5e812` (0067) RemTask/Wait eviction race, upstream origin
    (f70ea3aa5e): `core_Switch()` completes the eviction of a task marked
    while it switched away; contract fix in shared code; guest-remwait
    4/4 hang before, all PASS after. [Evidence](evidence/M3/eviction-race/README.md).
    Prepared as an independent upstream PR candidate in
    `upstream/evict-wait-race/` (not submitted). Definitive preparation,
    native pc compile and QEMU (KVM/TCG) validation deferred by the owner
    until after the hosted SMP work.
  - Qualification: `artifacts-m3` (43 min) and the complement on
    `artifacts-m3r` (20 min), all PASS except SMP-MMap (known limit).
    Series 0001-0067 reproduces the tree (digest 0fca4a6c...).
    [M3 report](evidence/M3/m3-report.md). Published with the tag;
    M4 authorized and in planning.
    qualification (~30-40 min), patches 0064+, docs. Nothing pushed.
- **Owner's sequence (2026-12-21):** formal M3 acceptance; M4; definitive
  consolidation of the patch series; technical independence and
  dependencies between contributions; further qualification for upstream;
  definitive PRs. Which fixes go upstream independently is decided after
  M4. No PR or maintainer contact without the owner.
- **M4 in progress (2026-12-21)**, AROS branch `claude/hosted-smp-m4` (from
  `hostedsmp-m3`), [plan](evidence/M4/m4-plan.md) approved by the owner
  (goal: the end user can use hosted SMP normally):
  - `67499b2638` P1 hosted `KATTR_CPULoad`: idle = waiting in
    `cpu_Dispatch()` or running the CPU's idle (bootstrap) task. The
    `guest-cpuload` development run on 8 CPUs passes: 0-2 % idle, 100 %
    with work pinned to one CPU, all fall back after. SysMon shows the
    8 graphs. The UP kernel is still `37a5e11f`.
  - `8fc7da19bb` stack-call thunk keeps `%xmm0-7`: an upstream x86_64 ABI
    defect. On the SMP build any drawn window stopped input.device
    (decorator gradient, SIGFPE), and had since M2. Negative and positive
    controls recorded:
    [evidence](evidence/M4/stackcall-fp/README.md).
  - `52af27ae36` and `0468d43a6d`: an idle secondary never took work made
    ready for any CPU: its one-shot slice timer left it with no interrupt.
    The timer now repeats, and the idle task looks once a tick. Default
    placement (a new task inherits its parent's CPUs, which are CPU 0 for
    programs) is the maintainer's design, also on pc: an owner decision,
    not changed. C-Ray asks for any CPU through an app-side patch.
    [evidence](evidence/M4/placement/README.md).
  - Candidate independent contributions recorded during M4, all for after
    M4, none prepared:
    - x86_64 stack-call thunk (`8fc7da19bb`);
    - `RunOn` command (`workbench/c`, [runon](evidence/M4/runon/README.md));
    - dos.library `NP_Affinity` mask-ownership contract on failure paths
      (prerequisite of RunOn's `NP_Affinity` form);
    - per-task CPU usage via a shared cumulative model, hosted UP/SMP and
      other ports ([survey](evidence/M4/task-cpu-usage/README.md));
    - C-Ray `getSysCores()` on AROS (Contrib);
    - event-driven offer of ready tasks to idle CPUs (scheduler; needs
      technical grounding and the maintainer's view).
  - **State on 2026-12-22.**
    - Done:
      - the frozen `artifacts-m4` and layer `smp-m4`;
      - formal qualification: ALL PASS;
      - the C-Ray scaling run: 2.46× at `-j 8`;
      - the M4-5 demo (no unexpected alert; CPU 0 delays come from the
        harness's screen captures);
      - patches 0068-0071 (`verify-aros-series.sh m4` PASS).
    - Draft report: [m4-report](evidence/M4/m4-report.md).
    - **Residual risk, recorded:** one Guru at boot under host load
      ("EMU went out of stack limits", host SP).
      - Seen once in at least 27 boots under load.
      - Bounded investigation done; most plausible mechanism (a
        process-directed `SIGALRM` taken by a non-CPU thread) not proven.
    - M4-5 completed with run 4: renders identical across five runs.
      Synthetic keyboard input does not reach the Shell (not qualified).
- **M4 accepted by the owner, 2026-12-22**, with its limitations and
  residual risks. References:
  - AROS tag `hostedsmp-m4` = `0468d43a6d` (local);
  - project commit `85a72a6`;
  - `artifacts-m4` and `layers/smp-m4`, read-only and verified.
- **C4 approved and in progress (2026-12-22)**, [plan](../docs/c4-plan.md):
  - **Done:**
    - the audit of 0001-0071 ([AUDIT.md](../patches/aros/AUDIT.md)).
      Hosted `#ifdef` blocks in `rom/` must move to arch overrides or
      hooks; there are five small upstream fixes inside the code motion;
      the four driver fixes can be independent PRs;
    - the keyboard UP control: same on UP, not SMP
      ([keyboard](evidence/M4/keyboard/README.md));
    - the per-task CPU usage plan
      ([task-cpu-usage-plan](../docs/task-cpu-usage-plan.md));
    - the C-Ray Contrib PR ready, with UP, SMP and a negative control
      ([contrib-c-ray-cores](../upstream/contrib-c-ray-cores/README.md)).
  - **Waiting on the owner:**
    - `git fetch upstream` in the shared `~/AROS` (for the rebase);
    - installing `qemu-system-x86` (sudo) for the native checks;
    - publishing the M4 tags;
    - approving the C-Ray submission.
  - **Owner's rule (2026-12-22): compartmentalisation over
    deduplication.**
    - The AROS pattern analysis is in
      [c4-architecture-patterns](../docs/c4-architecture-patterns.md).
    - The M4 code motion out of `arch/all-pc` is undone and pc stays
      unchanged.
    - Hosted SMP keeps port-owned copies in `arch/`; no new hooks in
      `rom/`.
    - PR-7 is dropped.
  - **Roadmap Express (owner, 2026-12-22)** governs C4: the critical path
    is X-1 (x86_64 stack-call thunk), then X-2 (hosted SMP, port-owned,
    with its driver commits). X-0 (shared affinity fix) only if E-1
    shows hosted needs it. All other contributions are non-blocking
    ([roadmap-express](../docs/roadmap-express.md)).
  - **Progress (2026-12-22/23):**
    - **Upstream:** fetched; master is `d02e9b6ff6`.
    - **X-1** on `claude/x86_64-stackcall-fp` (`a65d3354bd`, patch-id
      identical to M4's).
    - **C4 re-organisation:** WIP `eae40b8ecd` on `claude/hosted-smp-c4`.
      - Outside `arch/all-unix` and `arch/all-linux`, only `configure.in`
        and `configure` change.
      - Hosted's own scheduler, IPI queue (upstream plus target admission),
        `exec_smp.c` and eviction; `signal.c`, `remtask.c` and pc are at
        upstream.
      - The scheduler, the queue and `exec_smp` are built in the kernel's
        AROS-only support list, with rom/kernel's flags
        (`-D__AROS_EXEC_LIBRARY__`, `-mgeneral-regs-only`). Checked from
        the gcc command lines; the ordinary arch files keep theirs.
    - **Full SMP build passes:**
      - the stale `Edit` catalogs submodule was updated in the worktree;
      - `tasktest2`, broken since M4, compiles with `GET_THIS_TASK` set to
        `FindTask(NULL)` outside kernel/exec/task. Checked from the objects:
        task.resource and `FindTask()` itself read the CPU slot.
    - **Two defects in the first boot, both from returning `rom/` to
      upstream; fixed in hosted copies:**
      - SIGSEGV in `KrnIsSuper` from `KrnSpinLock` before `KernelBase`
        exists. This was the reason for M4's `krnSpinEnabled`.
      - A Guru in `Signal()` with a NULL `thisTask`: a hosted idle CPU has
        no current task. Fixed by a hosted copy of `signal.c`.
    - **Build:** hosted copies of `rom/` files are built by variant blocks
      `arch/all-linux/smp/{exec,kernel}` (`arch=linux-smp`, the template's
      variant chain), each in its rom/ module's context. Checked from the
      gcc command lines.
    - **Smoke `c4-smoke-3`:** full, sparse, fallback, smp-one and up all
      PASS (unixio, M2).
    - **Packaging:** the installed SMP tree boots on its own to the
      Wanderer desktop, without the harness (roadmap-express).
    - **E-1 done** (`evidence/C4/e1-affinity.md`):
      - the upstream contract holds in 3 runs (no lost task, no failed
        move); latency is within one quantum (worst 80 ms);
      - X-0 off the critical path by the owner's rule, **suspended the same
        day**: M2's D4 check (in-place affinity rewrite against
        `Signal()`) fails intermittently with upstream `rom/task`. Fixed
        by a hosted SMP copy of `SetTaskAffinity.c` (M4 0060; owner option
        A, without `archspecific=yes`, `rom/` untouched). D4 passes 12/12
        and the smoke 5/5, so X-0 is off the critical path again; the
        generic fix is a future independent contribution;
      - `guest-remwait` PASS.
    - **X-1 submitted** ahead of X-2 (owner): upstream PR #2871
      (`evidence/C4/x1-stackcall-fp-pr.md`). Native pc-x86_64 is not
      validated, and the PR says so.
    - **X-2 ready for the owner's review (2026-12-22).**
      - **Series.** 11 bisectable commits on `0a4d195b82`, upstream branch
        **`linux-hosted-smp`** at `bb0bf10fe7` (local, owner's name),
        exported as `patches/aros/c4/`.
        - It carries the owner-approved revision: per-CPU `[SMP]`
          reports under `D()`, and `AROS_HOSTED_SMP=0` documented.
        - That revision had a targeted validation: full, smp-one,
          fallback, up and sparse, plus the packaging boot
          (`x2-series.md`, revision).
        - **#2873 was closed by the maintainer (Kalamatee) the same day.**
          AROS `PULL_REQUESTS.md` forbids PRs that depend on an unmerged
          PR. Owner: X-2 waits for #2871 to be merged and then goes as a
          new PR on master. The branch `linux-hosted-smp` stays as it is.
        - It had been submitted as upstream PR #2873
          (https://github.com/aros-development-team/AROS/pull/2873),
          2026-12-22, with the owner's authorisation. It depends on #2871
          (X-1), as the body states. Body:
          `patches/aros/c4/x2-pr-description.md`.
      - **Per-commit checks** (`evidence/C4/x2-series.md`):
        - UP builds at every commit, and each commit changes on UP only
          what it states;
        - the SMP kobjs compile at commits 7-10;
        - the SMP kernel and bootstrap link at the tip;
        - outside `arch/all-unix` and `arch/all-linux`, only `configure`.
      - **Final qualification of the tip**
        (`evidence/C4/x2-final-qualification.md`):
        - the M4 suite, all green: smoke 7/7, cpuload, anyspread, fpmath,
          remwait, affmove;
        - C-Ray -j 8 at 2.63×;
        - upstream suite 22 ok (MMap is the known stub);
        - 30/30 boots under host load;
        - demo run twice with 0 alerts;
        - the installed tree boots by itself.
  - **Next:**
    1. #2871: the review (rellib stub) is answered. The fix is squashed
       into `8567a56d18`, the full UP build is clean and all 2043 rellib
       stubs were checked; it was force-pushed and the reply posted
       (2026-12-22). Waiting for the maintainer;
    2. X-2 after #2871 is merged: rebase onto master, new PR;
    2. the generic fixes (X-0 `SetTaskAffinity`, IPI target admission)
       are future independent contributions;
    3. the open owner questions: `AROS_HOSTED_SMP=0`, the tone of the
       `nbug("[SMP] …")` boot messages, qemu, pushes and tags, C-Ray
       Contrib.
    - **Large-file read hang identified as BUG-0002** (see
      [bug-0002-overlay](evidence/M4/bug-0002-overlay/README.md)). Not SMP.
      - Cause: the emul-handler's `O_RDWR` open, overlayfs copy-up and
        the 5 ms `SA_RESTART` timer.
      - Candidate fix `509de0b` (from 2026-12-15) unqualified; owner to
        decide.
  - Planning findings: hosted `KATTR_CPULoad` was not implemented
    (SysMon read 0 % on every CPU; fixed by P1). The Contrib C-Ray
    revision caps workers at 2 on AROS (`getSysCores()` falls back to 1
    outside Linux, macOS and Windows; P2, pending).
  - SysMon's per-task "CPU %" column reads 0 on hosted. pc computes it
    in its heartbeat (`iet_CpuUsage`); hosted does not. To be assessed
    against the M4 goal.
