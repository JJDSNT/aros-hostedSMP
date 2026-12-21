/*
 * O1 follow-up: wake-up latency of Signal(), local and remote.
 *
 *   guest-wakelat expect-cpus N
 *
 * Equal throughput on both CPUs (SMP-Preempt) says nothing about how soon
 * a signalled task runs. Here a signaller S, pinned to one CPU, waits
 * until a waiter W, pinned to the same or the other CPU, is in TS_WAIT,
 * reads the TSC and signals it; W reads the TSC when Wait() returns. The
 * latency from Signal() to W running is reported per case (median, 90th
 * and 99th percentiles, maximum, in microseconds).
 *
 * Cases vary the CPUs of S and W, W's priority relative to what runs on
 * its CPU (higher: W should preempt at once; equal: W waits for its CPU to
 * rotate), and whether W's CPU is idle or busy with a priority-0 spinner.
 * Measurement only (INFO lines); the uniprocessor control runs the local
 * cases of CPU 0. The TSC is calibrated against the host's monotonic clock.
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/hostlib.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR HostLibBase;

enum { SAMPLES = 200 };

struct host_timespec { long tv_sec, tv_nsec; };
static int (*host_clock_gettime)(int, struct host_timespec *);

static unsigned int cpus;
static struct Task *parent;
static ULONG done_signal;
static volatile unsigned int stop, done, ready, recorded;
static struct Task *volatile waiter;
static ULONG wake_sig;
static volatile UQUAD t_signal;
static UQUAD lat[SAMPLES];
static unsigned int wrong_cpu;
static double tsc_per_us;

static inline UQUAD rdtsc(void)
{
    unsigned int lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((UQUAD)hi << 32) | lo;
}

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
    waiter = FindTask(NULL);
    while (!stop) {
        Wait(wake_sig);
        UQUAD now = rdtsc();
        if (stop)
            break;
        if (recorded < SAMPLES)
            lat[recorded] = now - t_signal;
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            wrong_cpu++;
        __atomic_add_fetch(&recorded, 1, __ATOMIC_RELEASE);
    }
    finish();
}

static void signaller_task(unsigned int cpu, unsigned int deadline_ms)
{
    (void)cpu;
    UQUAD deadline = rdtsc() + (UQUAD)(tsc_per_us * 1000.0 * deadline_ms);
    while (!waiter)
        asm volatile("pause" ::: "memory");
    for (unsigned int n = 0; n < SAMPLES && !stop; n++) {
        /* W has recorded the last sample and waits again */
        while ((__atomic_load_n(&recorded, __ATOMIC_ACQUIRE) != n || waiter->tc_State != TS_WAIT) &&
               rdtsc() < deadline)
            asm volatile("pause" ::: "memory");
        if (rdtsc() >= deadline)
            break;
        for (unsigned int i = 0; i < 200 + (n * 37) % 400; i++)
            asm volatile("pause" ::: "memory");
        t_signal = rdtsc();
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        Signal(waiter, wake_sig);
    }
    /* Let the last wake-up be recorded before stopping */
    UQUAD grace = rdtsc() + (UQUAD)(tsc_per_us * 200000.0);
    while (rdtsc() < grace && rdtsc() < deadline + (UQUAD)(tsc_per_us * 200000.0))
        asm volatile("pause" ::: "memory");
    finish();
}

static void spinner_task(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    while (!stop)
        asm volatile("pause" ::: "memory");
    finish();
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu, BYTE pri, unsigned int arg2)
{
    void *mask = NULL;
    if (cpus > 1 && (mask = KrnAllocCPUMask())) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, pri },
        { TASKTAG_ARG1, cpu }, { TASKTAG_ARG2, arg2 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

static int cmp(const void *a, const void *b)
{
    UQUAD x = *(const UQUAD *)a, y = *(const UQUAD *)b;
    return x < y ? -1 : x > y;
}

static unsigned int us(UQUAD ticks)
{
    return (unsigned int)(ticks / tsc_per_us);
}

static void run_case(const char *label, unsigned int scpu, unsigned int wcpu, BYTE wpri, BOOL busy)
{
    stop = done = recorded = wrong_cpu = 0;
    waiter = NULL;
    unsigned int expect = 2 + (busy ? 1 : 0);
    unsigned int deadline_ms = 4000;
    struct Task *sp = busy ? start("wl spinner", spinner_task, wcpu, 0, 0) : NULL;
    struct Task *w = start("wl waiter", waiter_task, wcpu, wpri, 0);
    struct Task *s = start("wl signaller", signaller_task, scpu, 0, deadline_ms);
    while (__atomic_load_n(&done, __ATOMIC_ACQUIRE) < 1)
        Delay(5);
    stop = 1;
    if (w && waiter)
        Signal(w, wake_sig);
    for (unsigned int t = 0; t < 200 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < expect; t++)
        Delay(1);
    BOOL finished = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == expect;
    Delay(2);
    if (s) RemTask(s);
    if (w) RemTask(w);
    if (sp) RemTask(sp);
    SetSignal(0, done_signal);
    unsigned int n = recorded < SAMPLES ? recorded : SAMPLES;
    if (n == 0) {
        printf("INFO: %-28s s=%u w=%u pri=%d busy=%d: no wake-up%s\n", label, scpu, wcpu, wpri, busy,
               finished ? "" : " (did not finish)");
        return;
    }
    qsort(lat, n, sizeof(lat[0]), cmp);
    printf("INFO: %-28s s=%u w=%u pri=%d busy=%d n=%3u median=%6u us p90=%6u us p99=%6u us max=%6u us wrong_cpu=%u%s\n",
           label, scpu, wcpu, wpri, busy, n, us(lat[n / 2]), us(lat[n * 9 / 10]),
           us(lat[(n * 99) / 100 < n ? (n * 99) / 100 : n - 1]), us(lat[n - 1]), wrong_cpu,
           finished ? "" : " (did not finish)");
}

int main(int argc, char **argv)
{
    unsigned int expected = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    HostLibBase = OpenResource((CONST_STRPTR)"hostlib.resource");
    void *libc = HostLibBase ? HostLib_Open("libc.so.6", NULL) : NULL;
    if (libc)
        host_clock_gettime = HostLib_GetPointer(libc, "clock_gettime", NULL);
    if (!KernelBase || !host_clock_gettime) {
        puts("SKIP: needs kernel.resource and a UNIX-hosted guest");
        puts("wakelat: failures=0");
        return RETURN_OK;
    }
    cpus = KrnGetCPUCount();
    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;

    struct host_timespec a, b;
    Disable();
    host_clock_gettime(1, &a);
    UQUAD t0 = rdtsc();
    Enable();
    Delay(25);
    Disable();
    host_clock_gettime(1, &b);
    UQUAD t1 = rdtsc();
    Enable();
    double ns = (b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec);
    tsc_per_us = (double)(t1 - t0) * 1000.0 / ns;
    printf("wakelat: cpus=%u expected=%u tsc=%u MHz\n", cpus, expected, (unsigned int)tsc_per_us);
    unsigned int failures = expected && cpus != expected;

    run_case("local, higher pri", 0, 0, 1, FALSE);
    run_case("local, equal pri", 0, 0, 0, FALSE);
    if (cpus > 1) {
        run_case("local, higher pri", 1, 1, 1, FALSE);
        run_case("local, equal pri", 1, 1, 0, FALSE);
        run_case("remote, idle target", 0, 1, 0, FALSE);
        run_case("remote, idle target", 1, 0, 0, FALSE);
        run_case("remote, busy, higher pri", 0, 1, 1, TRUE);
        run_case("remote, busy, higher pri", 1, 0, 1, TRUE);
        run_case("remote, busy, equal pri", 0, 1, 0, TRUE);
        run_case("remote, busy, equal pri", 1, 0, 0, TRUE);
    } else {
        run_case("local, busy, higher pri", 0, 0, 1, TRUE);
    }
    FreeSignal(bit);
    printf("wakelat: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
