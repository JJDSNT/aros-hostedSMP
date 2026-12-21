# Milestone 3: plan and acceptance criteria (written before the changes)

Claude, 2026-12-21. The owner approved C2 and started M3 from the
`hostedsmp-c2` baseline (AROS `2c3ff69fe6`, patches 0001-0063).

Goal (roadmap): one scheduler-visible vCPU per logical CPU that the
Linux process may run on at boot, with dense guest IDs for sparse
masks. Respect the host's affinity limits. Keep the maintainer's SMP
architecture and the infrastructure qualified in M2/C2.

## What is fixed at two CPUs (read on the baseline)

| Place | Fixed at two | Already N-ready |
|---|---|---|
| `h1_worker.c` | one `struct H1Worker`; one request state (`secondary_request`, `worker_leaving`, `worker_released`, `worker_abandoned`, `secondary_stop`); `h2_acquire()` refuses `cpu > 1`; `h2_wake()` picks `worker.tid` for any CPU ≠ 0; `start_online`/`stop_online` imply CPU 1; the worker hard-codes `number = 1` | per-thread `struct H1CPU` (`%gs`, supervisor depth, errno, Exec slot, quantum timer); one IPI signal for all threads |
| `kernel.c` | `capacity = 2`; online when `eligible_cpus() > 1`; `hosted_online_cpus = 2` in the secondary's idle entry; `hosted_start_online_secondary()` for CPU 1 only; `core_HostedBootstrapRunning(task, 1, …)`; leaving resets the count to 1 | `core_HostedScheduleCPUs()` loops over the capacity; quantum and idle tick per CPU; `core_HostedOnlineCPUNumber()` is `cpu < count` |
| Kernel/Exec shared | none found | CPU masks sized from the capacity (`krnCPUMaskWords`); IPI call table dynamic (`KRN_IPICALL_DYNAMIC`, 64 entries per sending CPU); `SetTaskAffinity`, `signal.c` and `QueryTaskTagList` use `KrnGetCPUCount()` |
| Harness and guest tests | `run-guest-up.sh`: "two online CPUs", "guest CPU 1 pinned", "placement Linux CPUs a and b", expected count 2. Guest scenarios on CPUs 0 and 1 (guest-m2, guest-affmove, guest-thistask) | the guest tests take the expected CPU count as an argument |

## Design (within the existing structure)

1. **Bootstrap.** One worker per guest CPU 1..N-1, in an array sized at
   start-up from the Linux affinity mask. Guest CPU k runs on the k-th
   eligible Linux CPU in ascending order, which gives dense IDs for
   sparse masks. Every per-worker field moves into the worker entry. The
   host interface passes the CPU number to
   `start_online`/`stop_online`. `eligible_cpus()` reports the number
   of workers that reported ready, plus one. The interface version goes
   up (private to the port).
2. **Kernel.** The capacity is the number of guest CPUs the bootstrap
   gives. CPUs come online in order, 1, 2, … . CPU k's idle entry
   publishes `online = k + 1`, so the online CPUs stay dense,
   0..count-1. If CPU k does not come online, it is withdrawn as in D5,
   the workers above k are released, and the boot continues with k
   CPUs. The capacity then drops to the online count. At shutdown, the
   secondaries leave in descending order, each publishing
   `online = its number`, so a CPU still running never falls outside
   the count.
3. **Not changed unless there is evidence** (owner):
   - the global timer on CPU 0;
   - the size of the IPI pool;
   - IPI cancellation.

   They are measured with N CPUs, see below.
4. **No upper limit of our own.** The Linux mask is the limit. An
   allocation that fails at boot falls back to the CPUs already online,
   as for a withdrawn CPU.

## Tests (adapted, not duplicated)

- `run-guest-up.sh` and `run-matrix.sh` expect the eligible count of the
  run's Linux mask instead of 2. The serial checks name every guest CPU
  and its Linux CPU.
- guest-m2 runs its 2-CPU scenarios on CPUs 0 and 1 as now, and adds an
  overlap check: one CPU-bound task pinned to each CPU, all running at
  once. Its worker distributions use every CPU (`index % cpus`).
- guest-affmove and guest-thistask move between CPU 0 and the last CPU,
  so the highest ID takes part. guest-unixio already runs on each CPU.
- D5 injection is extended to delay CPU k's online request (k = 1 and
  k = last), which checks a partial bring-up.
- Configurations: full (8 Linux CPUs on this host), lane (4), sparse
  (0, 3, 5, 7), pair (2), fallback (1), smp-one, up.

## Acceptance criteria (incremental)

Pass conditions as in M2, plus:

1. The guest CPU count equals the run's Linux eligible count in every
   configuration. Guest CPU k sits on the k-th eligible Linux CPU. With
   all CPUs online, tasks pinned to each CPU run at the same time.
2. The checkpoint tier on the M3 binaries:
   - full, lane, sparse, pair, fallback, smp-one and up, once without
     and once under load;
   - the upstream suite once with full;
   - D4 and D11 three times each with full;
   - D5 at every delay for CPU 1 and for the last CPU, plus 2.5 s under
     load once;
   - guest-tap and guest-tcp once on tap with full;
   - H4 (guest-hostblock) once with full.
3. Risk measurements with full:
   - global timer: the H4 tick gap and the Delay(1) bound, compared
     with M2 (two CPUs);
   - IPI pool: the highest number of entries in use per sending CPU,
     read by a debug-only counter in a measurement build, not the
     production binaries, during the suite's stress tests;
   - cancellation: the D5 partial bring-up.

   An intervention is decided on these numbers.
4. The M2/C2 results on unchanged code paths stand. Only the
   complement is run, with repetitions where races or failure paths
   changed. Expected duration: about 30-40 minutes, announced before the
   run.
