/*
 * O1: does Signal() to a waiting task of the same priority on the same
 * CPU hand that CPU over at once, or only at the end of the slice?
 *
 *   guest-yield expect-cpus N
 *
 * On each CPU, a busy signaller S (never waits) and a waiter W, both at
 * priority 0 and pinned there, run for about two seconds. S signals W
 * every ~50 µs of spinning. Classic Exec semantics: a signal makes W
 * ready; W preempts S only if its priority is higher, so W runs about
 * once per slice. Reported: W's wake-ups per second, S's signals, and
 * the ratio. Measurement only (INFO lines); the comparison between CPU 0,
 * CPU 1 and the uniprocessor control is the result.
 */
#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
static unsigned int cpus;
static struct Task *parent;
static ULONG done_signal;
static unsigned int stop, done;
static unsigned int wakeups, signals, wrong_cpu;
static struct Task *waiter;
static ULONG wake_sig;

static void finish(void)
{
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static void waiter_task(unsigned int cpu, unsigned int unused)
{
    (void)unused;
    BYTE bit = AllocSignal(-1);
    wake_sig = 1UL << bit;
    __atomic_store_n(&waiter, FindTask(NULL), __ATOMIC_RELEASE);
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        Wait(wake_sig);
        wakeups++;
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            wrong_cpu++;
    }
    finish();
}

static void signaller_task(unsigned int cpu, unsigned int unused)
{
    (void)unused;
    while (!__atomic_load_n(&waiter, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        for (unsigned int i = 0; i < 5000; i++)
            asm volatile("pause" ::: "memory");
        Signal(waiter, wake_sig);
        signals++;
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            wrong_cpu++;
    }
    finish();
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu)
{
    void *mask = NULL;
    if (cpus > 1 && (mask = KrnAllocCPUMask())) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, 0 },
        { TASKTAG_ARG1, cpu }, { TASKTAG_ARG2, 0 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

static void measure(unsigned int cpu)
{
    stop = done = wakeups = signals = wrong_cpu = 0;
    waiter = NULL;
    struct Task *w = start("o1 waiter", waiter_task, cpu);
    struct Task *s = w ? start("o1 signaller", signaller_task, cpu) : NULL;
    Delay(100);
    __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
    for (unsigned int t = 0; t < 100 && w && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; t++) {
        Signal(w, wake_sig);
        Delay(1);
    }
    BOOL finished = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == 2;
    for (unsigned int t = 0; finished && t < 100; t++) {
        if (w->tc_State == TS_WAIT && s->tc_State == TS_WAIT)
            break;
        Delay(1);
    }
    if (w)
        RemTask(w);
    if (s)
        RemTask(s);
    SetSignal(0, done_signal);
    printf("INFO: cpu %u: signals=%u wakeups=%u (%u per second) ratio=%u.%02u wrong_cpu=%u%s\n", cpu,
           signals, wakeups, wakeups / 2, signals ? wakeups / signals : 0,
           signals ? (unsigned int)((UQUAD)wakeups * 100 / signals % 100) : 0, wrong_cpu,
           finished ? "" : " (did not finish)");
}

int main(int argc, char **argv)
{
    unsigned int expected = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    cpus = KrnGetCPUCount();
    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    printf("yield: cpus=%u expected=%u\n", cpus, expected);
    unsigned int failures = expected && cpus != expected;
    for (unsigned int cpu = 0; cpu < cpus && cpu < 2; cpu++)
        measure(cpu);
    FreeSignal(bit);
    printf("yield: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
