# M2 part E: D10 (tap.device and eth.device), and the 0054 contract

Claude, 2026-12-21. The owner asked to treat D10 inside M2 before the
formal acceptance, after an upstream assessment, for both drivers, with a
generic UP/SMP solution, experimental reproduction and negative controls,
and without changing the host's network. Also: whether 0054's restriction
was in the original API contract, and handler self-removal. **Paused at
patch 0057 at the owner's request (end of session); see "Next".**

## Upstream state (read-only, `gh`, no fetch of the shared repository)

- `aros-development-team/AROS` master (2026-12-21): last changes to
  `arch/all-unix/devs/networks/tap` are #2258, #2206, #2178 (2026-11) and
  to `eth` the multicast series of 2026-10-11 and abort/close fixes of
  2026-10-06. All are in this branch's base.
- No open pull request touches either driver. The fork's
  `review/tap-*` branches are the pre-squash versions of merged PRs.
- No concurrency or SMP change exists or is in progress for them.
- Precedent in the tree: native drivers whose lists interrupts touch
  (`workbench/devs/networks/e1000`, `dwmac`) take `Disable()` plus a
  spinlock (the MsgPort's own via `execlock.resource`, and a per-unit
  list lock).

## Analysis (both drivers)

Same structure in both: per-unit lists (openers with their pending-read
ports, write queue, trackers, multicast list; tap also S2_ONEVENT
requests and the held-frame state) changed under `Disable()` by the
tasks that send, abort, open and close; walked **without any lock** by
the unit's I/O task, which replies requests from them. On one CPU this
is safe only because the I/O task runs at priority 50, so senders cannot
run during its walk. On SMP: list corruption, opener use after free, and
a request replied twice (abort on one CPU, reception on the other). eth's
abort also trusted `ln_Type == NT_MESSAGE`, which is true between the I/O
task's `Remove()` and `ReplyMsg()`.

No interrupt touches the state (the unixio handler only signals). So the
generic fix is an Exec `SignalSemaphore` per unit (and one in the base
for open/close, which Exec calls under a CPU-local `Forbid()`): same
code on UP and SMP, nothing hosted-specific, and it can be held across
`ReplyMsg()` and the opener's buffer functions, which a spinlock cannot
(the D9 lesson). Requirement made explicit: commands come from tasks, as
SANA-II has them (several commands already call `AllocVec`).

## Reproduction (isolated, reversible)

`run-guest-up.sh` gained `AROS_HOSTEDSMP_NETSCRIPT`: the guest runs in a
private network namespace of its own user namespace; `net-flood.sh`
creates a TAP `aros0` (tap) or a veth pair `eth0`/`peer0` (eth) there and
`net-flood.py` sends frames of type 0x88B5. Nothing on the host changes;
everything disappears with the namespace (checked: no `aros0` on the host
afterwards). `experiments/guest-tap.c`: two reader tasks on two CPUs
read, write and abort; phase 2 adds open/close of a second opener and
track/untrack churn. Every request must come back exactly once.

`logs/m2e-d10-checkpoint.txt`:

| Driver | Old drivers, SMP | 0056/0057, SMP | UP control |
|---|---|---|---|
| tap | FAIL: ~7 M replies of one request (port list loops) | 3/3 PASS, 0 double, 0 lost | PASS (old and fixed) |
| eth | FAIL: same; process exit 1 | 3/3 PASS, 0 double, 0 lost | PASS (old and fixed) |

## Patches

- **0056** tap.device, **0057** eth.device: unit semaphore, base
  semaphore for open/close, closing opener leaves the list before the
  unit is torn down, `Disable()` removed; eth's I/O task replies under
  the lock so abort's `NT_MESSAGE` test is exact.

## 0054 contract

- `AddInterrupt` always took `HostLib_Lock()` (a semaphore): it was never
  callable inside `Disable()` or from a handler. No change.
- `RemInterrupt` was `Disable(); Remove(); Enable();`: callable inside
  `Disable()` and from a handler, including self-removal (the walk read
  the removed node's successor, still valid on one CPU). The autodoc says
  nothing about context. **So 0054's two restrictions are new.**
- Exec's own SMP contract for the equivalent, `RemIntServer()`, already
  says: "must not be called from an interrupt server", and keeps the
  chain locked while servers run (the 0053 pattern).
- Draft to remove the self-removal restriction:
  `AI_context/drafts/0058-unixio-handler-self-removal.draft.diff` (walk
  records its next node and CPU; removal from the walk's CPU while it is
  in that node comes from the handler and does not wait). **Not built,
  not tested.**
- Removal inside the caller's `Disable()`: allowed; it waits only if the
  node's handler is running on another CPU, and deadlocks only if that
  handler waits for the caller's CPU (IPI pool exhausted). Same exposure
  as Exec's `RemIntServer()` on SMP; the root is `krnIPICallAlloc()`
  waiting without bound (upstream candidate already recorded).

## O2 (observation, not fixed)

Exec calls library and device Open/Close/Expunge vectors under
`Forbid()`, which on SMP is CPU-local: two opens on two CPUs run a
driver's Open concurrently. Generic Exec SMP property; drivers that rely
on `Forbid()` for open serialisation are exposed. Candidate for C2 and
upstream discussion; tap and eth now serialise their own.

## Next

1. Build and test the 0058 draft (self-removal test in guest-unixio, D9
   storm and negative controls), commit as 0058 if it passes.
2. Evaluate the D4 generic fix proposal (owner: before the formal
   matrix).
3. More repetitions of guest-tap (checkpoint level) and an end-to-end
   AROSTCP smoke over the private TAP.
4. Freeze artifacts and run the formal acceptance.

## AROSTCP smoke (2026-12-21, final 0060)

`guest-tcp` with `net-tcp.sh`: the guest writes `db/interfaces`, starts
AROSTCP (an SMP build, in layer `smp-0060-tcp` = `smp-0058` plus
`System/Network` of the SMP build) and runs one TCP echo server per CPU,
each with its own `bsdsocket.library` base. From the run's private network
namespace the host pings it 20 times and for 25 s runs two echo clients
per port, checking every byte. One boot each (smoke tier;
`logs/m2f-arostcp-smoke.txt`):

| Driver | Kernel | Connections | Bytes echoed | Ping | Result |
|---|---|---|---|---|---|
| tap | SMP | 2628 + 2780 | 90.0 MB | 20/20 | PASS |
| tap | UP | 4745 + 4641 | 153.3 MB | 20/20 | PASS |
| eth | SMP | 2508 + 2144 | 77.1 MB | 20/20 | PASS |
| eth | UP | 2781 + 2587 | 87.4 MB | 20/20 | PASS |

No mismatch, error or task off its CPU. This checks that the stack works
on two CPUs, not its concurrency; the load on SMP was lower than on UP in
this one run (not investigated, it is not a criterion).

**eth.device and veth checksums (finding, not SMP).** At first no TCP
connection reached the guest over eth, on SMP *and* UP: ARP worked, SYNs
were ignored. A capture on the host end showed the cause: veth leaves the
TCP checksum to the receiver (`CHECKSUM_PARTIAL`), and eth.device's raw
`PF_PACKET` socket hands the guest the unfinished checksum. The test turns
off transmit checksum offload on the host end (`ethtool -K peer0 tx off`,
inside the namespace). eth.device could read `PACKET_AUXDATA` and
complete such checksums; with a real NIC frames arrive complete. Recorded
as a driver finding for upstream, not fixed.

Owner, 2026-12-21: the smoke is enough for M2; eth.device's checksum
handling is a potential upstream contribution independent of SMP, not to
be fixed now. `guest-tcp` stays for M3 and M4. A pass shows that AROSTCP
*works* with several CPUs; it does not qualify the stack's own concurrency
safety (its internal locking under SMP), which would need its own tests.
