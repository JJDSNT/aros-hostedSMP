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

## Evaluation before consolidation (owner request, 2026-12-21; by reading)

The owner registered RunOn as a candidate independent contribution to
`workbench/c`, to be consolidated after M4. Two questions before that.

### Is the Shell's set put back in exceptional cases? (current design)

- **Launch failure.** `SystemTags()` returns -1 when no Shell process
  could be made. The restore runs on that path, which goes on to
  `SetTaskAffinity(NULL, saved)`. A command that is not found or fails
  returns its code, and the restore runs too.
- **Ctrl+C.** RunOn waits inside the synchronous `SystemTags()`. A break
  only sets a signal bit in RunOn's process, which RunOn does not test.
  The command, in the child Shell process on the same console, receives
  the break as usual. When it ends, `SystemTags()` returns and the
  restore runs. The pending break bit stays with the Shell, as after any
  command.
- **A command that never ends** keeps the Shell blocked, exactly as when
  run directly. The Shell's set is the chosen one meanwhile, but the
  Shell creates nothing while blocked.
- **Residual risks:**
  - the restore itself can fail (`SetTaskAffinity()` may need memory):
    RunOn reports it and the Shell keeps the chosen set;
  - RunOn crashing between setting and restoring.

  Both are rare, but they exist only because the Shell's set is touched
  at all.

### Can NP_Affinity set the child's set directly?

**Yes.** `SystemTagList()` passes `NP_*` tags through to
`CreateNewProc()`. `NP_Affinity` reaches `NewAddTask()` /
`PrepareContext()` of the new Shell process (`rom/dos/createnewproc.c`),
and the command and its threads inherit it from there. The calling
Shell's set is never touched, so none of the cases above can arise.

**The catch is mask ownership on failure.**
- `NP_Affinity` hands the mask to the system ("becomes the system's to
  free").
- But `CreateNewProc()`'s error paths (`enomem:`, `error:`) do not free
  it, and `SystemTagList()` can fail before calling `CreateNewProc()` at
  all.
- So after a failed launch the caller cannot tell whether the mask was
  taken. Freeing it risks a double free; not freeing it risks a leak.
- `TASKAFFINITY_ANY` is a sentinel with nothing to free, so `RunOn ANY`
  has no such issue.

### Recommendation for the consolidated RunOn

1. `RunOn ANY`: use `NP_Affinity` with `TASKAFFINITY_ANY` through
   `SystemTags()`. The Shell's set is never changed.
2. `RunOn CPUS=…`: use `NP_Affinity` with a mask once `CreateNewProc()`
   (and `SystemTagList()`) define ownership on failure. Until then, keep
   the current save-and-restore. The needed dos change is small: free a
   mask that was handed over on every failure path, so ownership always
   passes. That would be a contract fix in dos.library, a separate
   upstream candidate with its own test.
3. Until consolidation, M4 uses the frozen RunOn (save-and-restore), as
   tested above.

Not run in a guest: the Ctrl+C and launch-failure behaviour above is read
from the code. A test of both (Break to the command and to RunOn; a
failing launch) belongs to the consolidation.

### Owner decision (2026-12-21)

- **M4.** The frozen RunOn (save and restore) stays for M4's
  qualification.
- **Consolidation, after M4.** RunOn uses `NP_Affinity` for both `ANY`
  and `CPUS=`, and never changes the Shell's set.
- **Prerequisite, a separate candidate.** The mask-ownership contract
  must first be made explicit along the whole path, caller →
  `SystemTagList()` → `CreateNewProc()` → `NewAddTask()` /
  `PrepareContext()` → ETask:
  - on success and on every failure path;
  - with no leak and no double free;
  - compatible with existing callers (pthread's `NP_Affinity`, any
    `TASKTAG_AFFINITY` user).

  It is a dos.library (and possibly exec) **contract fix**, a candidate
  independent upstream contribution, **distinct from the new RunOn
  command** (a `workbench/c` candidate).
- Implementation and validation of both are left to the consolidation
  after M4.

### Autodoc (2026-12-21)

`tools/RunOn.c` carries an AROS-style autodoc for users:
- NAME, FORMAT, SYNOPSIS, LOCATION, FUNCTION, INPUTS, RESULT, NOTES
  (the Forbid()/single-CPU risk), EXAMPLE, SEE ALSO, INTERNALS;
- the frozen M4 binary is unchanged (`4daeeabc`, comment only).

The `$VER` string and the template help (`exthelp`) that `workbench/c`
commands carry change the binary. They are added at consolidation, with
the `NP_Affinity` form, after which INTERNALS is rewritten.
