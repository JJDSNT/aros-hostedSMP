# M4: starting an application on several CPUs (RunOn)

Owner request 2026-12-21: keep the maintainer's placement policy (a new
task inherits its parent's CPUs; programs start on the boot CPU), but
let the user choose, consciously, to run an application on several CPUs
without changing its source, using the existing affinity mechanisms
only.

## What exists (AROS tree at hostedsmp-m3, read 2026-12-21)

- **No command or launch option.** No command in `workbench/c`,
  `workbench/system` or `workbench/tools`, nor the Shell, Run, Execute or
  Workbench, sets a CPU set.
- **Public API that does:**
  - `TASKTAG_AFFINITY` on `NewCreateTask()`.
  - `NP_Affinity` on `CreateNewProc()`. `SystemTagList()` passes `NP_*`
    tags through. The mask then belongs to the system, and the source
    does not say who frees it when `CreateNewProc()` fails before the
    task takes it.
  - `pthread_attr_setaffinity_np()` and `pthread_setaffinity_np()`.
  - task.resource `SetTaskAffinity()`, which copies the mask, and
    `QueryTaskTagList(TaskTag_CPUAffinity)`, which copies the set out.
- **Inheritance.** `Exec_InitETask()` gives a new task its parent's set
  (b46e7c4c9d). This covers processes made by `CreateNewProc()` without
  `NP_Affinity`, and pthreads without an affinity attribute.

## The tool

`tools/RunOn.c`: `RunOn ANY <command line>` or
`RunOn CPUS=n,n,... <command line>`.

How it works:
1. It keeps a copy of the calling process's set.
2. It sets the new set with `SetTaskAffinity()`.
3. It runs the command line with `SystemTags()`. The new Shell process
   inherits the set when it is created, and the command and its tasks and
   threads inherit it in turn.
4. It puts the caller's set back.

Further behaviour:
- It uses public calls only and changes nothing in exec.
- The command's return code is RunOn's.
- With one CPU it says so and runs the command unchanged.
- Its header documents the risk: programs that keep their own tasks
  apart with `Forbid()` or `Disable()`, or that assume one CPU, can fail.
  Running on several CPUs is a choice, not a compatibility promise.

**First design, rejected by its own test.** It only set the set and did
not restore it. A command runs inside the calling Shell's process, so
the Startup Shell kept ANY, and a later plain C-Ray ran on every CPU
(`first-design.txt`).

## Test (run `up.RzkOCf`, 8 CPUs; `startup.txt`)

`guest-anyspread`'s round of 8 tasks created **without**
`TASKTAG_AFFINITY` shows what the program's tasks inherit:

| Started as | 8 inherited tasks | CPUs used |
|---|---|---|
| `RunOn ANY anyspread` | 1.005 s | 8 |
| `anyspread`, plain, after it (caller's set restored) | 5.950 s | 1 |
| `RunOn CPUS=2,3 anyspread` | 3.180 s | 2 |

C-Ray with the cores patch only, **no** affinity patch, `-j 8`, 256×256,
`-s 128`:
- `RunOn ANY c-ray`: 2.37 s.
- Plain `c-ray` afterwards: 5.75 s (all on CPU 0, as before).

The pthreads inherit the set.

Errors and return codes:
- `RunOn ANY Quit 7` gives `RC=7`.
- `RunOn CPUS=9 …` and `RunOn <command>` without ANY or CPUS fail with
  a message and `RC=20`.

No alert.

## Status

- **A user-visible addition, not an ABI change.** A candidate AROS C:
  command (`workbench/c`), not submitted.
- **Not covered:** starting from Workbench (icon tool types). The plan
  uses the Shell.
- **The uniprocessor answer** ("one CPU only") is checked in M4's UP run.
