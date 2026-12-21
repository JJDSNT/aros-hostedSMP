/*
 * H4: does a host call that blocks on one CPU stop the other CPU, the
 * scheduler or the timer? Hosted only: the blocking call is the host's
 * nanosleep(), taken through hostlib.resource as a driver would.
 *
 *   guest-hostblock expect-cpus N
 *
 * For each case a blocker task, pinned to CPU B, sleeps one second in the
 * host. Meanwhile, on the other CPU P, a spinning probe records the
 * longest gap between its iterations (host clock), and a timer probe
 * records the longest Delay(1). A third probe on B itself, at the
 * blocker's priority, shows whether the blocked CPU's other tasks still
 * get their time slices (reported, not judged).
 *
 * Criteria, written before the measurement:
 *   - plain blocking call: the other CPU's longest gap and Delay(1) stay
 *     under 100 ms (PASS/FAIL);
 *   - inside Disable(), and while holding HostLib_Lock(): measured and
 *     reported (INFO), since a driver that blocks there stops its own CPU
 *     by contract; what the other CPU sees is recorded as the limitation.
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

static unsigned int cpus, failures;

struct host_timespec { long long sec, nsec; };
static int (*host_clock_gettime)(int, struct host_timespec *);
static int (*host_nanosleep)(const struct host_timespec *, struct host_timespec *);
static int *(*host_errno_location)(void);

static UQUAD host_us(void)
{
    struct host_timespec ts;
    host_clock_gettime(1 /* CLOCK_MONOTONIC */, &ts);
    return (UQUAD)ts.sec * 1000000 + (UQUAD)ts.nsec / 1000;
}

/* Sleep in the host until 'us' have passed, whatever signals come. */
static void host_block(UQUAD us)
{
    UQUAD end = host_us() + us;
    for (UQUAD now = host_us(); now < end; now = host_us()) {
        struct host_timespec ts = { (long long)((end - now) / 1000000), (long long)((end - now) % 1000000) * 1000 };
        host_nanosleep(&ts, NULL);
    }
}

static void *cpu_mask(unsigned int cpu)
{
    void *mask = KrnAllocCPUMask();
    if (mask) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    return mask;
}

enum { MODE_PLAIN, MODE_DISABLE, MODE_HOSTLIB };
static const char *const mode_name[] = { "plain", "Disable()", "HostLib_Lock()" };

struct probe {
    unsigned int cpu;
    UQUAD max_gap, iterations;
    unsigned int wrong_cpu;
};

static struct Task *parent;
static ULONG done_signal;
static unsigned int stop, done, blocked_mode;
static UQUAD block_start, block_end;
static struct probe spin_other, timer_other, spin_same;

static void finish(void)
{
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static void spin_probe(struct probe *p, unsigned int unused)
{
    (void)unused;
    UQUAD last = host_us();
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        for (unsigned int i = 0; i < 2000; i++)
            asm volatile("pause" ::: "memory");
        UQUAD now = host_us();
        if (now - last > p->max_gap)
            p->max_gap = now - last;
        last = now;
        p->iterations++;
        if (cpus > 1 && KrnGetCPUNumber() != p->cpu)
            p->wrong_cpu++;
    }
    finish();
}

static void timer_probe(struct probe *p, unsigned int unused)
{
    (void)unused;
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        UQUAD before = host_us();
        Delay(1);
        UQUAD took = host_us() - before;
        if (took > p->max_gap)
            p->max_gap = took;
        p->iterations++;
        if (cpus > 1 && KrnGetCPUNumber() != p->cpu)
            p->wrong_cpu++;
    }
    finish();
}

static void blocker(struct probe *p, unsigned int unused)
{
    (void)p;
    (void)unused;
    Delay(10); /* let the probes settle */
    block_start = host_us();
    switch (blocked_mode) {
    case MODE_DISABLE:
        Disable();
        host_block(1000000);
        Enable();
        break;
    case MODE_HOSTLIB:
        HostLib_Lock();
        host_block(1000000);
        HostLib_Unlock();
        break;
    default:
        host_block(1000000);
    }
    block_end = host_us();
    finish();
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu, struct probe *p, LONG pri)
{
    void *mask = cpus > 1 ? cpu_mask(cpu) : NULL;
    if (p)
        p->cpu = cpu;
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, pri },
        { TASKTAG_ARG1, (IPTR)p }, { TASKTAG_ARG2, 0 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    struct Task *t = NewCreateTaskA(tags);
    if (!t)
        KrnFreeCPUMask(mask);
    return t;
}

static void run_case(unsigned int mode, unsigned int bcpu)
{
    unsigned int pcpu = bcpu ? 0 : 1;
    memset(&spin_other, 0, sizeof(spin_other));
    memset(&timer_other, 0, sizeof(timer_other));
    memset(&spin_same, 0, sizeof(spin_same));
    stop = done = 0;
    blocked_mode = mode;
    block_start = block_end = 0;

    struct Task *t[4] = {
        start("h4 spin other", spin_probe, pcpu, &spin_other, -1),
        start("h4 timer other", timer_probe, pcpu, &timer_other, 0),
        start("h4 spin same", spin_probe, bcpu, &spin_same, 1),
        start("h4 blocker", blocker, bcpu, NULL, 1),
    };
    unsigned int started = 0;
    for (unsigned int i = 0; i < 4; i++)
        started += t[i] != NULL;
    /* Wait for the blocker, then stop the probes. */
    for (unsigned int tick = 0; tick < 500 && !block_end; tick++)
        Delay(1);
    Delay(10);
    __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
    for (unsigned int tick = 0; tick < 500 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < started; tick++)
        Delay(1);
    BOOL all = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == started && started == 4;
    for (unsigned int i = 0; i < 4; i++) {
        for (unsigned int tick = 0; t[i] && all && tick < 100; tick++) {
            if (__atomic_load_n(&t[i]->tc_State, __ATOMIC_ACQUIRE) == TS_WAIT)
                break;
            Delay(1);
        }
        if (t[i])
            RemTask(t[i]);
    }
    SetSignal(0, done_signal);

    printf("h4 %s on cpu %u: blocked %llu ms | other cpu %u: max spin gap %llu ms (%llu iter), max Delay(1) %llu ms (%llu) | same cpu: max spin gap %llu ms | wrong_cpu=%u\n",
           mode_name[mode], bcpu, (unsigned long long)((block_end - block_start) / 1000), pcpu,
           (unsigned long long)(spin_other.max_gap / 1000), (unsigned long long)spin_other.iterations,
           (unsigned long long)(timer_other.max_gap / 1000), (unsigned long long)timer_other.iterations,
           (unsigned long long)(spin_same.max_gap / 1000),
           spin_other.wrong_cpu + timer_other.wrong_cpu + spin_same.wrong_cpu);

    BOOL other_ok = all && spin_other.max_gap < 100000 && timer_other.max_gap < 100000 &&
                    !spin_other.wrong_cpu && !timer_other.wrong_cpu && !spin_same.wrong_cpu;
    char what[128];
    snprintf(what, sizeof(what), "%s host block on CPU %u leaves CPU %u running and timed",
             mode_name[mode], bcpu, pcpu);
    if (mode == MODE_PLAIN) {
        printf("%s: %s\n", other_ok ? "PASS" : "FAIL", what);
        failures += !other_ok;
    } else {
        printf("INFO: %s: %s\n", what, other_ok ? "yes" : "no");
        if (!all) {
            printf("FAIL: %s: probes did not finish\n", mode_name[mode]);
            failures++;
        }
    }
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
    if (libc) {
        host_clock_gettime = HostLib_GetPointer(libc, "clock_gettime", NULL);
        host_nanosleep = HostLib_GetPointer(libc, "nanosleep", NULL);
        host_errno_location = HostLib_GetPointer(libc, "__errno_location", NULL);
    }
    if (!KernelBase || !host_clock_gettime || !host_nanosleep) {
        puts("SKIP: no host clock or nanosleep (not a hosted guest)");
        puts("h4: failures=0");
        return RETURN_OK;
    }
    cpus = KrnGetCPUCount();
    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    printf("h4: cpus=%u expected=%u\n", cpus, expected);
    if (expected && cpus != expected) {
        puts("FAIL: online CPU count is not the expected one");
        failures++;
    }
    if (cpus < 2) {
        puts("SKIP: a blocked CPU and another CPU need two CPUs");
    } else {
        for (unsigned int bcpu = 0; bcpu < 2; bcpu++)
            for (unsigned int mode = MODE_PLAIN; mode <= MODE_HOSTLIB; mode++)
                run_case(mode, bcpu);
    }
    FreeSignal(bit);
    printf("h4: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
