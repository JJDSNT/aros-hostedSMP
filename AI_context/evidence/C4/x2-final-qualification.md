# X-2 final qualification (2026-12-22)

- **Binaries.** Artifacts `~/aros-hostedsmp-runs-claude/artifacts-c4c`
  (SHA256SUMS inside):
  - SMP kernel `fcc08fa927b033de`;
  - bootstrap `2d56af9b09e7e471`;
  - UP kernel `ba3acfc4eda76f79`.
- **Guest layer.** `layers/smp-c4c`.
- **Tree.** It equals the X-2 series tip `34c574988d` and the WIP
  `762e764c4b` (`x2-series.md`).
- **Script.** The M4 qualification script, unchanged, with one guest at a
  time on the whole host: `run-m4-qualification.sh artifacts-c4c
  layers/smp-c4c c4c-final`.

| Part | Result | M4, for comparison |
|---|---|---|
| Smoke (full, lane, sparse, pair, fallback, smp-one, up) with M2 checks, timer, unixio | 7/7 PASS | 7/7 |
| `guest-cpuload` (6 configurations) | 6/6 PASS | 6/6 |
| `guest-anyspread` (6 configurations) | 6/6 PASS | 6/6 |
| `guest-fpmath` (full, smp-one, up) | 3/3 PASS | 3/3 |
| C-Ray `-j 8` speedup (criterion 2.0×) | **2.63×** (-j 2: 1.73×, -j 4: 2.83×); 1 distinct image over 13 renders | 2.46× |
| Upstream SMP suite (23 tests) | 22 ok; SMP-MMap fails, the known hosted `KrnMapGlobal()` stub (fails on UP too) | 22 ok, the same |
| `guest-remwait` | PASS | PASS |
| `guest-affmove` | PASS | (E-1) |
| D4 in-place rewrite, sparse ×12 (`c4c-qual`) | 12/12, 0 stalls | M4 0060 |

## Notes

- **C-Ray host comparison.** The host image is not bit-equal to the
  guest's, as in M4: a different libm. All 13 guest renders are
  identical to each other.
- **C-Ray without RunOn** (default placement, 128 samples): 8.47 s
  (M4: 7.32 s). The work stays on the starting CPU as designed, and
  RunOn's ownership is outside X-2 (roadmap-express).
- **Run directories.** `c4c-final/` (progress, per-part logs) and
  `c4c-qual/`.

## Under host load, demo and packaging

- **30 boots under host load** (8 busy loops; `m4-hostload-boots.sh`,
  now parametrised, results in `c4c-hostload/boots.txt`). 30/30 entered
  the kernel once, with no out-of-stack and alerts=0. That covers the EMU
  Guru watch, against M4's 20.
- **M4-5 demo, M4 run 4's schedule** (`c4c-demo/`; schedule rebuilt from
  `evidence/M4/demo/run4/x-session.log`, app `m4-dev/app-demo`):

| Run | Alerts | Copies | Render | CPU 1-7, pri 1 (p99 / max) | CPU 0, pri 1 (p99 / max) |
|---|---|---|---|---|---|
| 1 | 0 | all rc 0 | 36.7 s | 5 / **62.1** ms (once, on all 7 CPUs together, at 13.9 s, during the Shell typing) | 15 / 140 ms |
| 2 | 0 | all rc 0 | 35.3 s | 5 / 7.8-10 ms | 15 / 107.8 ms |
| M4 runs 1-4 | 0 | identical | 35.8-39.1 s | 5-5.9 / 10-25 ms | 15-20 / 35-115 ms |

- **Reading the demo.**
  - CPU 0's lateness during GUI work is the known M4 limitation: input,
    Wanderer and the screen run on CPU 0, and the spikes line up with the
    clicks, typing and captures.
  - The median on CPUs 1-7 fell from 4.2 ms to 0.0-0.3 ms.
  - The single 62 ms stall in run 1 hit every CPU at once, which points to
    a host-side pause. It did not recur in run 2. It is recorded as an
    observation, not a regression.
- **Packaging** (`pkg-c4c/`). The installed SMP tree of the build dir was
  copied unchanged; the SMP kernel is `fcc08fa927b033de`. It was started
  with `boot/linux-smp/AROSBootstrap` under `xvfb-run`, without the
  harness:
  - 8 CPUs, "Exec scheduler active on 8 online CPUs";
  - no Guru or alert in 90 s;
  - the Wanderer desktop in `screen.png`.
  - The 558 MB copy of the tree was removed afterwards.
