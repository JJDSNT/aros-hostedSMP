/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: Run a command on a chosen set of CPUs.
*/

/**************************************************************************

    NAME
        RunOn

    FORMAT
        RunOn ANY <command line>
        RunOn CPUS=<n>[,<n>...] <command line>

    SYNOPSIS
        ANY/S,CPUS/K,COMMAND/F/A

    LOCATION
        C:

    FUNCTION
        Runs a command, and every task and thread it creates, on the
        CPUs given, on an SMP system.

        A new task normally runs on the same CPUs as the task that
        created it, and programs started from the Shell or the
        Workbench run on the boot CPU only. This keeps programs written
        for a single CPU working. A program known to be safe on several
        CPUs at once can be started with RunOn to let it use more of
        them, for example to render or compress with several threads.

        RunOn waits until the command ends, and its return code is the
        command's.

    INPUTS
        ANY     -- the command may run on every CPU, including CPUs
                   that come online later.

        CPUS    -- a comma-separated list of CPU numbers, from 0 to the
                   number of CPUs minus one, with no spaces. The command
                   runs on those CPUs only.

        COMMAND -- the command line to run, with its arguments. The
                   command reads and writes RunOn's input and output, so
                   a redirection such as >file given to RunOn applies to
                   the command too.

        Exactly one of ANY and CPUS must be given.

    RESULT
        The command's return code, or 20 (FAIL) if the arguments are
        wrong, a CPU number is not valid, the CPU set is refused or the
        command could not be started.

    NOTES
        Running on several CPUs is a choice, not a guarantee of
        compatibility. Programs that keep their own tasks apart with
        Forbid() or Disable(), or that otherwise assume that only one of
        their tasks runs at a time, can fail when their tasks run on
        different CPUs at once. Use RunOn for programs made for it, such
        as programs that use POSIX threads with proper locking.

        On a system with one CPU, or without SMP support, RunOn says so
        and runs the command normally.

        RunOn uses only public calls: task.resource SetTaskAffinity() and
        QueryTaskTagList(), kernel.resource CPU masks and
        dos.library SystemTagList(). While the command runs, the calling
        Shell's CPU set is the one given; it is put back when the
        command ends.

    EXAMPLE
        1.SYS:> RunOn ANY c-ray scene.json -j 8 -o sphere.png

            Renders with 8 threads, which may run on every CPU.

        1.SYS:> RunOn CPUS=2,3 MyProgram

            Runs MyProgram, and the tasks it creates, on CPUs 2 and 3
            only.

        1.SYS:> RunOn ANY Quit 7
        1.SYS:> Echo $RC
        7

    SEE ALSO
        Run, Execute, ChangeTaskPri, SysMon

    INTERNALS
        RunOn runs inside the calling Shell's process. It keeps a copy
        of that process's CPU set, sets the new one, starts the command
        line in a new Shell process with SystemTagList() - the new
        process takes its parent's set when it is created - and restores
        the copy afterwards, also when the command fails or cannot be
        started.

**************************************************************************/
#include <aros/kernel.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/tasks.h>
#include <resources/task.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/task.h>

#include <stdlib.h>

APTR KernelBase;
APTR TaskResBase;

#define TEMPLATE "ANY/S,CPUS/K,COMMAND/F/A"
enum { ARG_ANY, ARG_CPUS, ARG_COMMAND, ARG_COUNT };

/* "1,2,5" into mask; FALSE if a number is not an online CPU */
static BOOL parse_cpus(CONST_STRPTR list, APTR mask, ULONG count)
{
    CONST_STRPTR p = list;
    BOOL any = FALSE;

    KrnClearCPUMask(mask);
    while (*p) {
        char *end;
        unsigned long cpu = strtoul((const char *)p, &end, 10);
        if (end == (char *)p || cpu >= count)
            return FALSE;
        KrnGetCPUMask(cpu, mask);
        any = TRUE;
        p = (CONST_STRPTR)end;
        if (*p == ',')
            p++;
        else if (*p)
            return FALSE;
    }
    return any;
}

int main(void)
{
    SIPTR args[ARG_COUNT] = { 0 };
    struct RDArgs *rda = ReadArgs((CONST_STRPTR)TEMPLATE, args, NULL);
    LONG rc = RETURN_FAIL;
    APTR mask = NULL, saved = NULL;

    if (!rda) {
        PrintFault(IoErr(), (CONST_STRPTR)"RunOn");
        return RETURN_FAIL;
    }
    if (!args[ARG_ANY] == !args[ARG_CPUS]) {
        PutStr((CONST_STRPTR)"RunOn: give ANY or CPUS=n,n,... (not both)\n");
        goto out;
    }

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    ULONG count = KernelBase ? KrnGetCPUCount() : 1;

    if (count > 1 && TaskResBase) {
        APTR affinity = (APTR)TASKAFFINITY_ANY;

        if (args[ARG_CPUS]) {
            if (!(mask = KrnAllocCPUMask())) {
                PrintFault(ERROR_NO_FREE_STORE, (CONST_STRPTR)"RunOn");
                goto out;
            }
            if (!parse_cpus((CONST_STRPTR)args[ARG_CPUS], mask, count)) {
                Printf((CONST_STRPTR)"RunOn: CPUS must list CPUs 0 to %lu\n",
                       (unsigned long)(count - 1));
                goto out;
            }
            affinity = mask;
        }
        /* The caller's set, to put back; SetTaskAffinity() copies masks */
        if (!(saved = KrnAllocCPUMask())) {
            PrintFault(ERROR_NO_FREE_STORE, (CONST_STRPTR)"RunOn");
            goto out;
        }
        KrnClearCPUMask(saved);
        struct TagItem query[] = {
            { TaskTag_CPUAffinity, (IPTR)saved }, { TAG_DONE, 0 }
        };
        QueryTaskTagList(FindTask(NULL), query);
        if (!SetTaskAffinity(NULL, affinity)) {
            PutStr((CONST_STRPTR)"RunOn: the CPU set was refused\n");
            goto out;
        }
    } else
        PutStr((CONST_STRPTR)"RunOn: one CPU only; running the command as it is\n");

    /* The command shares RunOn's streams; one handle may not be given twice */
    rc = SystemTags((CONST_STRPTR)args[ARG_COMMAND],
                    SYS_Input, (IPTR)Input(),
                    SYS_Output, (IPTR)(Output() == Input() ? BNULL : Output()),
                    SYS_UserShell, TRUE, TAG_DONE);
    if (rc == -1) {
        PrintFault(IoErr(), (CONST_STRPTR)"RunOn");
        rc = RETURN_FAIL;
    }
    if (saved && !SetTaskAffinity(NULL, saved))
        PutStr((CONST_STRPTR)"RunOn: could not restore this Shell's CPU set\n");

out:
    if (mask)
        KrnFreeCPUMask(mask);
    if (saved)
        KrnFreeCPUMask(saved);
    FreeArgs(rda);
    return rc;
}
