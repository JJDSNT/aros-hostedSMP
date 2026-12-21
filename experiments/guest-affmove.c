/*
 * D4: a live affinity change against the wake-up, dispatch and exclusion of
 * the task it moves.
 *
 *   guest-affmove expect-cpus N
 *
 * SetTaskAffinity() changes the mask of a task that other CPUs may be
 * waking, dispatching or running. Contract checked: the task runs on a CPU
 * of its new mask soon after the change and its wake-up are both done,
 * without waiting for a scheduling tick that happens to look again.
 *
 * Phase A. W waits. S, on one CPU, signals it while M, on the other, moves
 * it from the one CPU to the other; the offset between the two is swept.
 * Time from the later of the two calls to W running on its new CPU.
 * Phase B. W runs on CPU 1 and spends its time in AllocSignal() and
 * FreeSignal(), which hold its task lock. M, on CPU 0, moves it to CPU 0.
 * Time from SetTaskAffinity()'s return to the last moment W ran on CPU 1.
 *
 * A time over LATE_US is a move that only a tick completed. Needs two CPUs
 * and a UNIX-hosted guest (the TSC is calibrated against the host clock).
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/hostlib.h>
#include <proto/kernel.h>
#include <proto/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR HostLibBase;
APTR TaskResBase;

enum { ROUNDS = 12000, MOVES = 80, LATE_US = 5000 };

struct host_timespec { long tv_sec, tv_nsec; };
static int (*host_clock_gettime)(int, struct host_timespec *);

static volatile unsigned int early;
static unsigned int counted;
static unsigned int cpus;
static struct Task *parent;
static ULONG done_signal;
static volatile unsigned int stop, done, go, moved, signalled, recorded, target, failed_moves;
static struct Task *volatile waiter;
static ULONG wake_sig;
static volatile UQUAD t_signal, t_move, t_run;
static volatile UQUAD last_on[2];
static void *mask_of[2];
/* The two CPUs of the test: CPU 0 and the highest online CPU */
static unsigned int cpu_of[2];
static double tsc_per_us;
static unsigned int hist[6], worst;     /* <100us <1ms <5ms <20ms <80ms more */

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

static void account(UQUAD from, UQUAD to)
{
    static const unsigned int limit[5] = { 100, 1000, LATE_US, 20000, 80000 };
    unsigned int us = to > from ? (unsigned int)((to - from) / tsc_per_us) : 0, i = 0;
    while (i < 5 && us >= limit[i])
        i++;
    hist[i]++;
    if (us > worst)
        worst = us;
}

/* W, phase A: after each wake-up, wait to be on the CPU it was moved to. */
static void waiter_task(unsigned int unused, unsigned int unused2)
{
    (void)unused;
    (void)unused2;
    BYTE bit = AllocSignal(-1);
    wake_sig = 1UL << bit;
    waiter = FindTask(NULL);
    while (!stop) {
        Wait(wake_sig);
        /* Awake before the move: not this test's case, and W must not keep
         * M from its CPU. After it, W has to get to its new CPU. */
        for (;;) {
            Disable();
            BOOL after = __atomic_load_n(&moved, __ATOMIC_ACQUIRE) == go;
            BOOL there = KrnGetCPUNumber() == cpu_of[target];
            Enable();
            early = !after && !there;
            if (stop || there || early)
                break;
            asm volatile("pause" ::: "memory");
        }
        t_run = rdtsc();
        __atomic_add_fetch(&recorded, 1, __ATOMIC_RELEASE);
    }
    finish();
}

static void mover_task(unsigned int unused, unsigned int unused2)
{
    (void)unused;
    (void)unused2;
    for (unsigned int n = 1; n <= ROUNDS; n++) {
        while (__atomic_load_n(&go, __ATOMIC_ACQUIRE) != n && !stop)
            asm volatile("pause" ::: "memory");
        if (stop)
            break;
        for (unsigned int i = 0; i < n * 7 % 61; i++)
            asm volatile("pause" ::: "memory");
        if (!SetTaskAffinity(waiter, mask_of[target]))
            failed_moves++;
        t_move = rdtsc();
        __atomic_store_n(&moved, n, __ATOMIC_RELEASE);
    }
    finish();
}

static void signaller_task(unsigned int unused, unsigned int unused2)
{
    (void)unused;
    (void)unused2;
    UQUAD deadline = rdtsc() + (UQUAD)(tsc_per_us * 15e6);
    while (!waiter)
        asm volatile("pause" ::: "memory");
    for (unsigned int n = 1; n <= ROUNDS && rdtsc() < deadline; n++) {
        while (waiter->tc_State != TS_WAIT && rdtsc() < deadline)
            asm volatile("pause" ::: "memory");
        target = !target;
        __atomic_store_n(&go, n, __ATOMIC_RELEASE);
        for (unsigned int i = 0; i < n * 11 % 67; i++)
            asm volatile("pause" ::: "memory");
        Signal(waiter, wake_sig);
        t_signal = rdtsc();
        while ((__atomic_load_n(&moved, __ATOMIC_ACQUIRE) != n ||
                __atomic_load_n(&recorded, __ATOMIC_ACQUIRE) != n) && rdtsc() < deadline)
            asm volatile("pause" ::: "memory");
        if (recorded != n || moved != n)
            break;
        if (!early) {
            account(t_signal > t_move ? t_signal : t_move, t_run);
            counted++;
        }
        signalled = n;
    }
    stop = 1;
    finish();
}

/* W, phase B: always in its own task lock, and says where it runs. */
static void locker_task(unsigned int unused, unsigned int unused2)
{
    (void)unused;
    (void)unused2;
    while (!stop) {
        Disable();
        last_on[KrnGetCPUNumber() == cpu_of[1]] = rdtsc();
        Enable();
        for (unsigned int i = 0; i < 8; i++)
            FreeSignal(AllocSignal(-1));
    }
    finish();
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu, BYTE pri)
{
    void *mask = KrnAllocCPUMask();
    KrnClearCPUMask(mask);
    KrnGetCPUMask(cpu_of[cpu], mask);
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, pri },
        { TASKTAG_AFFINITY, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

static BOOL reap(unsigned int expect, struct Task **t, unsigned int n)
{
    for (unsigned int i = 0; i < 150 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < expect; i++) {
        if (waiter)
            Signal(waiter, wake_sig);
        Delay(1);
    }
    BOOL ok = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == expect;
    Delay(2);
    for (unsigned int i = 0; i < n; i++)
        if (t[i])
            RemTask(t[i]);
    return ok;
}

static unsigned int show(const char *what, unsigned int n)
{
    unsigned int late = hist[3] + hist[4] + hist[5];
    printf("affmove: %s n=%u <100us=%u <1ms=%u <5ms=%u <20ms=%u <80ms=%u more=%u worst=%u us\n",
           what, n, hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], worst);
    memset(hist, 0, sizeof(hist));
    worst = 0;
    return late;
}

static unsigned int phase_a(unsigned int scpu)
{
    char what[48];
    struct Task *t[3];
    stop = done = go = moved = signalled = recorded = failed_moves = counted = 0;
    waiter = NULL;
    target = 0;
    t[0] = start("aff waiter", waiter_task, 0, 1);
    t[1] = start("aff mover", mover_task, !scpu, 0);
    t[2] = start("aff signaller", signaller_task, scpu, 0);
    for (unsigned int i = 0; i < 900 && !stop; i++)
        Delay(1);
    stop = 1;
    BOOL ok = reap(3, t, 3) && !failed_moves && signalled == ROUNDS && counted > ROUNDS / 20;
    sprintf(what, "wake against move, signaller on CPU %u", cpu_of[scpu]);
    unsigned int late = show(what, counted);
    printf("affmove: rounds=%u of %u, woken before the move=%u\n", signalled, ROUNDS, signalled - counted);
    ok = ok && !late;
    printf("%s: %s: no wake-up left for a tick\n", ok ? "PASS" : "FAIL", what);
    return !ok;
}

static unsigned int phase_b(void)
{
    struct Task *t;
    unsigned int n = 0;
    stop = done = 0;
    waiter = NULL;
    t = start("aff locker", locker_task, 1, 0);
    BOOL ok = TRUE;
    for (unsigned int i = 0; ok && i < MOVES; i++) {
        UQUAD from = rdtsc();
        for (unsigned int k = 0; k < 50 && last_on[1] < from; k++)
            Delay(1);
        ok = last_on[1] >= from;
        if (!ok) {
            UQUAD now = rdtsc();
            printf("affmove: move %u: W not seen on CPU 1 for %u us; on CPU 0 %u us ago, on CPU 1 %u us ago, state=%u waited=%08x\n",
                   i, (unsigned int)((now - from) / tsc_per_us), (unsigned int)((now - last_on[0]) / tsc_per_us),
                   (unsigned int)((now - last_on[1]) / tsc_per_us), t->tc_State, (unsigned int)t->tc_SigWait);
        }
        ok = ok && SetTaskAffinity(t, mask_of[0]);
        UQUAD at = rdtsc();
        Delay(6);
        if (ok)
            account(at, last_on[1]);
        ok = ok && SetTaskAffinity(t, mask_of[1]);
        n += ok;
    }
    stop = 1;
    ok = reap(1, &t, 1) && ok;
    unsigned int late = show("moving a task that holds its task lock", n);
    ok = ok && !late;
    printf("%s: a running task leaves an excluded CPU without waiting for a tick\n", ok ? "PASS" : "FAIL");
    return !ok;
}

int main(int argc, char **argv)
{
    unsigned int expected = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    HostLibBase = OpenResource((CONST_STRPTR)"hostlib.resource");
    void *libc = HostLibBase ? HostLib_Open("libc.so.6", NULL) : NULL;
    if (libc)
        host_clock_gettime = HostLib_GetPointer(libc, "clock_gettime", NULL);
    cpus = KernelBase ? KrnGetCPUCount() : 0;
    unsigned int failures = expected && cpus != expected;
    if (!TaskResBase || !host_clock_gettime || cpus < 2) {
        puts("SKIP: needs two CPUs and a UNIX-hosted guest");
        printf("affmove: failures=%u\n", failures);
        return RETURN_OK;
    }
    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    cpu_of[0] = 0;
    cpu_of[1] = cpus - 1;
    for (unsigned int i = 0; i < 2; i++) {
        mask_of[i] = KrnAllocCPUMask();
        KrnClearCPUMask(mask_of[i]);
        KrnGetCPUMask(cpu_of[i], mask_of[i]);
    }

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
    tsc_per_us = (double)(t1 - t0) * 1000.0 / ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec));
    printf("affmove: cpus=%u expected=%u\n", cpus, expected);
    failures += phase_a(0);
    failures += phase_a(1);
    failures += phase_b();
    FreeSignal(bit);
    printf("affmove: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
