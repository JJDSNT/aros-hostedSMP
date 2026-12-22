# M3: partial fallback and the M3 criteria

Requested by the owner before the freeze (2026-12-21). Code:
- AROS `c927d5e812` (bring-up `ba006d99e4`, patch 0064);
- bootstrap `arch/all-unix/bootstrap/h1_worker.c`;
- kernel `arch/all-unix/kernel/kernel.c` (`hosted_start_online_secondary()`,
  the `core_Start()` loop).

## The criterion and the policy

- **Roadmap, milestone 3.** "Completion requires the guest to expose and use
  the same number of logical CPUs available to the Linux process at boot."
- **M3 plan, design item 2.** "If CPU k does not come online, it is
  withdrawn as in D5, the workers above k are released, and the boot
  continues with k CPUs."

These two do not conflict:
- **Acceptance (the requested set).** A qualifying run must have every
  eligible CPU online. Every normal configuration of the harness checks
  this: `run-guest-up.sh` expects `Exec scheduler active on N online CPUs`,
  a pin line for each k, `joined: N-1` and a task on each CPU running at
  the same time, with N being the Linux count of the run. A boot that falls
  back fails those checks. A fallback therefore can never count as an M3
  pass.
- **Availability (a host failure).** If the host cannot provide a CPU
  (thread creation, placement, the readiness report, or the online
  handshake within the bound), AROS still boots on the CPUs already online.
  It says so explicitly, never silently. This is the M2 one-CPU fallback
  (D5, approved in M2) generalised to CPU k.

## What a partial start leaves behind (the rollback)

| failure point | who sees it | what is undone | message |
|---|---|---|---|
| CPU k's thread or pipes cannot be made, or placement fails (bootstrap, before the kernel runs) | bootstrap | the pipes of CPU k are closed; a thread that started but failed its report is joined; workers above k are never made; `guest_cpus = k`, so `h2_acquire()` refuses every CPU ≥ k | `guest CPU k not started; k of N available host logical CPUs in use` (new; this path was silent before) |
| CPU k's online handshake does not complete in the bound (kernel) | kernel, then `stop_online(k)` | the request is withdrawn (or the worker is woken to leave), CPU k's thread is joined, or abandoned and reported if held in the host; every worker above k is released, its senders closed and its thread joined | `CPU k unavailable; CPUs from k on are not used`; `guest CPU k … vCPU thread joined/abandoned`; `guest CPU j released …` |
| CPU k cannot give its bootstrap task back | kernel | — | `CPU k kept its bootstrap task; cannot continue`: the boot stops (fail-stop), it does not continue on a CPU in an unknown state |
| a kernel allocation for CPU k fails | kernel | `stop_online(k)` as above, the task disposed | as the handshake case |

After any fallback the kernel lowers the affinity capacity to the online
count. No CPU mask or IPI is then aimed at a CPU that did not come online,
and `KrnGetCPUCount()` is dense, 0..k-1. With k = 1 the kernel runs as the
one-CPU SMP build, with the IPI off.

## Evidence

| path | test | result |
|---|---|---|
| handshake withheld, CPU 1 | D5 every delay (M2/C2 and M3 smoke), and in the M3 qualification | see the report |
| handshake withheld, CPU 3 of 4 | M3 smoke `--cpu 3`, 2.5 s | PASS: 3 online CPUs, CPU 3 withdrawn and joined |
| handshake withheld, last CPU of 8 | M3 qualification, every delay | see the report |
| thread creation fails, CPUs 1, 2 and 3 (4-CPU lanes) | `run-d5-injection.sh --fault create`, `create-a.txt`, `create-b.txt`, on the frozen M3 binaries | 3 PASS: k CPUs online, the bootstrap message, `joined: k-1`, no kernel fallback message |
| thread creation fails, last CPU of 8 | M3 qualification | see the report |

The sampled thread counts in `create-*.txt` are reliable only when one boot
runs at a time: `pgrep -n` may pick the other lane's process.

## Not covered

- A change of the Linux affinity mask after boot is not followed. The
  criterion says "at boot".
- The kernel allocation failure has no injector. It takes the same
  `stop_online` path as the withheld handshake.
