/*
 * RunOn - run a command on a chosen set of CPUs.
 *
 *   RunOn ANY <command line>
 *   RunOn CPUS=1,2,3 <command line>
 *
 * Template: ANY/S,CPUS/K,COMMAND/F/A
 *
 * On an SMP build a new task gets its parent's CPUs, and programs started
 * from the Shell or Workbench run on the boot CPU only: that keeps
 * software written for one CPU working. A program that is known to be
 * safe on several CPUs at once can be started with RunOn instead. The
 * command, and every task and thread it creates, may then run on the
 * CPUs named (ANY: every CPU, including ones that come online later).
 *
 * This is a conscious choice, not a guarantee. Programs that keep their
 * own tasks apart with Forbid() or Disable(), or that otherwise assume
 * one CPU, can fail when their tasks run at the same time on different
 * CPUs.
 *
 * Only public calls are used. RunOn runs inside the calling Shell's
 * process, so it keeps a copy of that process's CPU set
 * (QueryTaskTagList() TaskTag_CPUAffinity), sets the new one with
 * task.resource SetTaskAffinity(), runs the command line with
 * SystemTagList() - the new Shell process that runs the command inherits
 * the set when it is created - and puts the caller's set back when the
 * command ends. Without SMP (one CPU, or no task.resource), RunOn says so
 * and runs the command unchanged.
 * The command's return code is RunOn's.
 */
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
