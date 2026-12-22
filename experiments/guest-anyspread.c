/*
 * Work that may run on any CPU uses the CPUs that are idle.
 *
 *   guest-anyspread [expect-cpus N]
 *
 * Starts one compute task, then one per CPU, each created with
 * TASKTAG_AFFINITY TASKAFFINITY_ANY and each doing the same fixed amount
 * of work, and compares the wall time of the two rounds. Each task also
 * records the CPUs it was seen on. Only public calls are used (exec,
 * kernel.resource), so the test runs unchanged on the uniprocessor,
 * hosted SMP and native SMP builds.
 *
 * Criteria (milestone 4), written before the measurement, for C CPUs:
 * - one task per CPU finishes in less than 1.5 times the time of one task
 *   alone (perfect spreading: 1.0; all on one CPU: C);
 * - together the tasks were seen on at least C - 1 different CPUs.
 * With one CPU there is nothing to spread: the times are reported and the
 * checks skipped.
 *
 * Also reported, not checked: the same round with tasks created without
 * TASKTAG_AFFINITY, which inherit this program's placement, as ordinary
 * programs and their threads do.
 */
#include <aros/kernel.h>
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

APTR KernelBase;

#define MAXCPUS     64
#define MAXTASKS    MAXCPUS

static volatile unsigned long long work_units;
static volatile unsigned int running, finished;
static unsigned long long seen[MAXTASKS];   /* CPU bit set, per task */
static volatile unsigned int next_slot;

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static unsigned long long burn(unsigned long long units, unsigned int slot)
{
    unsigned long long x = 0x9e3779b97f4a7c15ULL;
    for (unsigned long long i = 0; i < units; i++) {
        for (unsigned int j = 0; j < 4096; j++)
            x = x * 6364136223846793005ULL + 1442695040888963407ULL;
        if (slot < MAXTASKS) {
            unsigned int cpu = KrnGetCPUNumber();
            if (cpu < 64)
                seen[slot] |= 1ULL << cpu;
        }
    }
    return x;
}

static void worker(void)
{
    unsigned int slot = __atomic_fetch_add(&next_slot, 1, __ATOMIC_ACQ_REL);
    __atomic_add_fetch(&running, 1, __ATOMIC_ACQ_REL);
    volatile unsigned long long sink = burn(work_units, slot);
    (void)sink;
    __atomic_add_fetch(&finished, 1, __ATOMIC_ACQ_REL);
}

/* Wall time for count tasks to finish their work, or < 0 */
static double round_of(unsigned int count, int any)
{
    __atomic_store_n(&running, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&finished, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&next_slot, 0, __ATOMIC_RELEASE);
    memset(seen, 0, sizeof(seen));

    double start = now();
    for (unsigned int i = 0; i < count; i++)
        if (!NewCreateTask(TASKTAG_NAME, "anyspread worker", TASKTAG_PC, worker,
                TASKTAG_STACKSIZE, 16384, TASKTAG_PRI, -1,
                any ? TASKTAG_AFFINITY : TAG_IGNORE, TASKAFFINITY_ANY, TAG_DONE))
            return -1;
    /* Polled with Delay(): this task does not compete for a CPU */
    for (unsigned int t = 0; t < 50 * 120; t++) {
        if (__atomic_load_n(&finished, __ATOMIC_ACQUIRE) == count)
            return now() - start;
        Delay(1);
    }
    return -2;
}

static unsigned int cpus_seen(unsigned int count)
{
    unsigned long long all = 0;
    for (unsigned int i = 0; i < count && i < MAXTASKS; i++)
        all |= seen[i];
    return (unsigned int)__builtin_popcountll(all);
}

int main(int argc, char **argv)
{
    unsigned int expected = 0, failures = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);

    if (!(KernelBase = OpenResource((CONST_STRPTR)"kernel.resource"))) {
        puts("FAIL: no kernel.resource");
        return RETURN_FAIL;
    }
    unsigned int cpus = KrnGetCPUCount();
    printf("anyspread: cpus=%u expected=%u\n", cpus, expected);
    if (expected && cpus != expected) {
        printf("FAIL: %u CPUs, expected %u\n", cpus, expected);
        failures++;
    }
    if (cpus > MAXTASKS)
        cpus = MAXTASKS;

    /* About half a second of work for one task */
    work_units = 1;
    for (;;) {
        double t0 = now();
        volatile unsigned long long s = burn(work_units, MAXTASKS);
        (void)s;
        if (now() - t0 > 0.05 || work_units > (1ULL << 40))
            break;
        work_units *= 2;
    }
    work_units *= 10;

    double one = round_of(1, 1);
    unsigned int seen1 = cpus_seen(1);
    double all = round_of(cpus, 1);
    unsigned int seenall = cpus_seen(cpus);
    double inh = round_of(cpus, 0);
    unsigned int seeninh = cpus_seen(cpus);
    printf("anyspread: %u tasks with the inherited affinity %.3f s (on %u CPUs), not checked\n",
           cpus, inh, seeninh);
    printf("anyspread: one task %.3f s (on %u CPUs), %u tasks %.3f s (on %u CPUs), ratio %.2f\n",
           one, seen1, cpus, all, seenall, one > 0 ? all / one : 0.0);

    if (one < 0 || all < 0) {
        puts("FAIL: the tasks did not start or did not finish in 120 s");
        failures++;
    } else if (cpus < 2) {
        puts("SKIP: one CPU, nothing to spread");
    } else {
        if (all >= 1.5 * one) {
            printf("FAIL: %u tasks took %.2f times one task's time\n", cpus, all / one);
            failures++;
        }
        if (seenall + 1 < cpus) {
            printf("FAIL: the tasks ran on %u of %u CPUs\n", seenall, cpus);
            failures++;
        }
        if (!failures)
            puts("PASS: work that may run anywhere spreads over the idle CPUs");
    }
    printf("anyspread: failures=%u\n", failures);
    return failures ? RETURN_WARN : RETURN_OK;
}
