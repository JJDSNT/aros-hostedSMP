/*
 * D11: a task finds itself, whatever CPU it is moved to meanwhile.
 *
 *   guest-thistask expect-cpus N
 *
 * W calls FindTask(NULL) in a loop while M moves it from one CPU to the
 * other every few hundred microseconds. The current task and the nesting
 * counts are kept per CPU; an access that finds its CPU's slot first and
 * uses it later uses another CPU's if the task is moved in between. Then
 * FindTask(NULL) returns the task that runs there. Contract checked: it
 * returns the caller, always. W holds no lock and calls nothing else.
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR TaskResBase;

static volatile unsigned int stop, done;
static struct Task *volatile self;
static struct Task *volatile wrong_task;
static volatile UQUAD calls;
static volatile unsigned int wrong, moves, seen[2];
/* Moves go between CPU 0 and the highest online CPU */
static unsigned int last_cpu;
static void *mask_of[2];

static void walker(void)
{
    struct Task *me = self;
    while (!stop) {
        struct Task *found = FindTask(NULL);
        if (found != me) {
            wrong_task = found;
            wrong++;
        }
        calls++;
        seen[KrnGetCPUNumber() == last_cpu]++;
    }
    done = 1;
    for (;;)
        asm volatile("pause" ::: "memory");
}

static struct Task *start(const char *name, APTR pc, APTR mask)
{
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, -1 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

int main(int argc, char **argv)
{
    unsigned int expected = 0, cpus;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    cpus = KernelBase ? KrnGetCPUCount() : 0;
    unsigned int failures = expected && cpus != expected;
    printf("thistask: cpus=%u expected=%u\n", cpus, expected);
    void *first = NULL;
    last_cpu = cpus > 1 ? cpus - 1 : 0;
    for (unsigned int i = 0; cpus > 1 && i < 2; i++) {
        mask_of[i] = KrnAllocCPUMask();
        KrnClearCPUMask(mask_of[i]);
        KrnGetCPUMask(i ? last_cpu : 0, mask_of[i]);
    }
    if (cpus > 1) {
        first = KrnAllocCPUMask();
        KrnClearCPUMask(first);
        KrnGetCPUMask(last_cpu, first);
    }
    Forbid();
    struct Task *w = start("tt walker", walker, first);
    self = w;
    Permit();
    /* The mover is this process; it sleeps between moves, so W also runs
     * on this CPU. */
    for (unsigned int i = 0; w && i < 1000; i++) {
        if (cpus > 1 && SetTaskAffinity(w, mask_of[i & 1]))
            moves++;
        if (i % 2 == 0)     /* on this CPU: sleep, so that W runs here */
            Delay(1);
        else
            for (unsigned int s = 0; s < 2000 + i * 97 % 9000; s++)
                asm volatile("pause" ::: "memory");
    }
    stop = 1;
    for (unsigned int i = 0; i < 100 && !done; i++)
        Delay(1);
    if (w)
        RemTask(w);
    printf("thistask: calls=%lu moves=%u wrong=%u last_wrong=%p self=%p seen cpu0=%u cpu%u=%u\n",
           (unsigned long)calls, moves, wrong, (void *)wrong_task, (void *)w, seen[0], last_cpu, seen[1]);
    BOOL ok = w && done && calls && !wrong && (cpus < 2 || (moves == 1000 && seen[0] && seen[1]));
    printf("%s: FindTask(NULL) returns the caller while it is moved\n", ok ? "PASS" : "FAIL");
    failures += !ok;
    printf("thistask: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
