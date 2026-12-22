/*
 * Responsiveness under load: how late a periodic task wakes on each CPU.
 *
 *   guest-resp [seconds S] [pri P] [check]
 *
 * One probe task per CPU, pinned to it, at priority P (default 1), asks
 * timer.device for 20 ms again and again for S seconds (default 20) and
 * records how much later than 20 ms each wake-up came (timer.device's
 * GetSysTime()). Run it while other work loads the CPUs (milestone 4
 * runs it beside a C-Ray render, file copies and the GUI) to see whether
 * a task that should run soon - one above the load's priority, like the
 * input and GUI tasks - still does.
 *
 * Reported per CPU: samples, median, 99th percentile and maximum lateness
 * in milliseconds, and when (seconds from the start) up to eight delays
 * over 50 ms happened. With "check", criteria written before the measurement
 * (milestone 4 plan, M4-5): every CPU's 99th percentile at most 25 ms and
 * maximum at most 100 ms. At a priority equal to the load's, a probe
 * waits for its turn (a slice is four ticks, 80 ms), which is ordinary
 * round-robin behaviour: report it without "check".
 * Public calls only; runs on the uniprocessor and SMP builds.
 */
#include <devices/timer.h>
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/timer.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
struct Device *TimerBase;

#define MAXCPUS     64
#define PERIOD_US   20000
#define MAXSAMPLES  4096

struct probe {
    unsigned int cpu, count, ok;
    unsigned int late_us[MAXSAMPLES];
    unsigned int spikes, spike_at_ms[8], spike_us[8];
};

static struct probe *probes;
static unsigned int seconds = 20;
static volatile unsigned int finished;

static long long us_of(const struct timeval *tv)
{
    return (long long)tv->tv_secs * 1000000 + tv->tv_micro;
}

static void prober(void)
{
    struct Task *me = FindTask(NULL);
    struct probe *p = me->tc_UserData;
    struct MsgPort *port = CreateMsgPort();
    struct timerequest *tr = port ? (struct timerequest *)CreateIORequest(port, sizeof(*tr)) : NULL;

    if (tr && OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, &tr->tr_node, 0) == 0) {
        struct timeval start, before, after;
        GetSysTime(&start);
        p->ok = 1;
        for (;;) {
            GetSysTime(&before);
            if (us_of(&before) - us_of(&start) >= (long long)seconds * 1000000)
                break;
            tr->tr_node.io_Command = TR_ADDREQUEST;
            tr->tr_time.tv_secs = 0;
            tr->tr_time.tv_micro = PERIOD_US;
            DoIO(&tr->tr_node);
            GetSysTime(&after);
            long long late = us_of(&after) - us_of(&before) - PERIOD_US;
            if (p->count < MAXSAMPLES)
                p->late_us[p->count++] = late < 0 ? 0 : (unsigned int)late;
            /* When the long delays happened, to match them with other work */
            if (late > 50000 && p->spikes < 8) {
                p->spike_at_ms[p->spikes] = (unsigned int)((us_of(&before) - us_of(&start)) / 1000);
                p->spike_us[p->spikes++] = (unsigned int)late;
            }
        }
        CloseDevice(&tr->tr_node);
    }
    if (tr)
        DeleteIORequest(&tr->tr_node);
    if (port)
        DeleteMsgPort(port);
    __atomic_add_fetch(&finished, 1, __ATOMIC_ACQ_REL);
}

static int cmp(const void *a, const void *b)
{
    unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
    return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
    int pri = 1, check = 0;
    unsigned int failures = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "seconds") && i + 1 < argc)
            seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "pri") && i + 1 < argc)
            pri = atoi(argv[++i]);
        else if (!strcmp(argv[i], "check"))
            check = 1;
    }
    if (!(KernelBase = OpenResource((CONST_STRPTR)"kernel.resource"))) {
        puts("FAIL: no kernel.resource");
        return RETURN_FAIL;
    }
    struct timerequest treq;
    memset(&treq, 0, sizeof(treq));
    if (OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, &treq.tr_node, 0) != 0) {
        puts("FAIL: no timer.device");
        return RETURN_FAIL;
    }
    TimerBase = treq.tr_node.io_Device;

    unsigned int cpus = KrnGetCPUCount();
    if (cpus > MAXCPUS)
        cpus = MAXCPUS;
    probes = calloc(cpus, sizeof(*probes));
    if (!probes) {
        puts("FAIL: no memory");
        return RETURN_FAIL;
    }
    printf("resp: cpus=%u pri=%d seconds=%u period=%u ms\n", cpus, pri, seconds, PERIOD_US / 1000);

    unsigned int started = 0;
    for (unsigned int c = 0; c < cpus; c++) {
        /* Without SMP there are no masks: the one probe needs none */
        void *mask = cpus > 1 ? KrnAllocCPUMask() : NULL;
        probes[c].cpu = c;
        if (cpus > 1 && !mask)
            break;
        if (mask) {
            KrnClearCPUMask(mask);
            KrnGetCPUMask(c, mask);
        }
        /* TASKTAG_AFFINITY transfers the mask to the new task */
        if (!NewCreateTask(TASKTAG_NAME, "resp probe", TASKTAG_PC, prober,
                TASKTAG_STACKSIZE, 16384, TASKTAG_PRI, pri,
                TASKTAG_USERDATA, &probes[c],
                mask ? TASKTAG_AFFINITY : TAG_IGNORE, mask, TAG_DONE))
            break;
        started++;
    }
    while (__atomic_load_n(&finished, __ATOMIC_ACQUIRE) < started)
        Delay(10);
    if (started < cpus) {
        printf("FAIL: %u of %u probes started\n", started, cpus);
        failures++;
    }

    for (unsigned int c = 0; c < started; c++) {
        struct probe *p = &probes[c];
        if (!p->ok || !p->count) {
            printf("FAIL: CPU %u probe got no timer\n", c);
            failures++;
            continue;
        }
        qsort(p->late_us, p->count, sizeof(p->late_us[0]), cmp);
        unsigned int med = p->late_us[p->count / 2];
        unsigned int p99 = p->late_us[(p->count * 99) / 100];
        unsigned int max = p->late_us[p->count - 1];
        printf("resp: CPU %u samples %u late median %.1f p99 %.1f max %.1f ms\n",
               c, p->count, med / 1000.0, p99 / 1000.0, max / 1000.0);
        for (unsigned int k = 0; k < p->spikes; k++)
            printf("resp: CPU %u late %.1f ms at %.2f s\n", c, p->spike_us[k] / 1000.0, p->spike_at_ms[k] / 1000.0);
        if (check && (p99 > 25000 || max > 100000)) {
            printf("FAIL: CPU %u lateness p99 %.1f max %.1f ms\n", c, p99 / 1000.0, max / 1000.0);
            failures++;
        }
    }
    CloseDevice(&treq.tr_node);
    free(probes);
    printf("resp: failures=%u\n", failures);
    return failures ? RETURN_WARN : RETURN_OK;
}
