/*
 * timer.device qualification for the hosted Exec SMP guest.
 *
 *   guest-timer expect-cpus N [strict]
 *
 * It uses only the public timer.device, Exec and kernel APIs, so it runs
 * unchanged on the uniprocessor control and, without the host clock, on a
 * native port. On a hosted guest it takes the host's CLOCK_MONOTONIC
 * through hostlib.resource as an independent reference; where that is not
 * available the reference checks report SKIP.
 *
 * Checks (one PASS, SKIP or FAIL line each):
 *   - every request on every CPU comes back exactly once (none lost, none
 *     duplicated), never before its time by the device's own clock;
 *   - requests from several tasks on both CPUs at once, the same;
 *   - AbortIO() from another CPU against requests in flight: each request
 *     still comes back exactly once;
 *   - GetUpTime() never goes back, within a task or between CPUs;
 *   - the device clock keeps the host's rate (drift);
 *   - the VBlank interrupt rate;
 *   - lateness per CPU, reported, and bounded when 'strict' is given
 *     (meant for runs without host load).
 */
#include <aros/types/spinlock_s.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <exec/errors.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <hardware/intbits.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/hostlib.h>
#include <proto/kernel.h>
#include <proto/timer.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR HostLibBase;
struct Device *TimerBase;

static unsigned int cpus;
static unsigned int failures;
static BOOL strict;

static void report(BOOL passed, const char *what)
{
    printf("%s: %s\n", passed ? "PASS" : "FAIL", what);
    if (!passed)
        failures++;
}

/* ---- host reference clock (hosted only) -------------------------------- */

/* Linux x86_64 struct timespec; the reference is only used on that host. */
struct host_timespec { long long sec, nsec; };
static int (*host_clock_gettime)(int, struct host_timespec *);

static void host_clock_open(void)
{
    HostLibBase = OpenResource((CONST_STRPTR)"hostlib.resource");
    if (!HostLibBase)
        return;
    void *libc = HostLib_Open("libc.so.6", NULL);
    if (libc)
        host_clock_gettime = HostLib_GetPointer(libc, "clock_gettime", NULL);
}

/* Host monotonic time in microseconds, 0 when there is no host clock. */
static UQUAD host_us(void)
{
    struct host_timespec ts;
    if (!host_clock_gettime || host_clock_gettime(1 /* CLOCK_MONOTONIC */, &ts))
        return 0;
    return (UQUAD)ts.sec * 1000000 + (UQUAD)ts.nsec / 1000;
}

static UQUAD uptime_us(void)
{
    struct timeval tv;
    GetUpTime(&tv);
    return (UQUAD)tv.tv_secs * 1000000 + tv.tv_micro;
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

/* ---- workers ----------------------------------------------------------- */

enum { MAX_WORKERS = 8 };

struct timer_stats {
    unsigned int cpu;           /* CPU the worker is pinned to           */
    unsigned int period;        /* request length in microseconds        */
    unsigned int count;         /* requests to make                      */
    unsigned int sent, returned, lost, duplicated, early, errors, aborted;
    unsigned int wrong_cpu, backwards;
    UQUAD late_sum, late_max;   /* host-measured lateness, microseconds  */
    unsigned int late_n;
    BOOL setup_failed;
};

static struct Task *parent;
static ULONG done_signal;
static struct Task *workers[MAX_WORKERS];
static struct timer_stats stats[MAX_WORKERS];
static unsigned int worker_count, workers_done;

/* The request under way of the abort target, for the aborter. */
static struct timerequest *volatile abort_target;
static unsigned int abort_stop;
static spinlock_t abort_lock;

static void worker_finish(void)
{
    __atomic_add_fetch(&workers_done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

/*
 * Make st->count requests of st->period microseconds, one at a time. A
 * one-second guard request runs alongside each: if the guard comes back
 * first the request is counted lost and aborted. A message left on the
 * port after the request came back is a duplicate.
 */
static void timer_worker(struct timer_stats *st, unsigned int unused)
{
    (void)unused;
    struct MsgPort *port = CreateMsgPort();
    struct MsgPort *guard_port = CreateMsgPort();
    struct timerequest *tr = port ? (struct timerequest *)CreateIORequest(port, sizeof(*tr)) : NULL;
    struct timerequest *guard = guard_port ? (struct timerequest *)CreateIORequest(guard_port, sizeof(*guard)) : NULL;
    BOOL abortable = st->aborted == (unsigned int)-1;

    st->aborted = 0;
    if (!tr || !guard || OpenDevice((CONST_STRPTR)"timer.device", UNIT_MICROHZ, &tr->tr_node, 0)) {
        st->setup_failed = TRUE;
        goto out;
    }
    *guard = *tr;
    guard->tr_node.io_Message.mn_ReplyPort = guard_port;

    UQUAD last_up = 0;
    for (unsigned int i = 0; i < st->count; i++) {
        if (cpus > 1 && KrnGetCPUNumber() != st->cpu)
            st->wrong_cpu++;

        guard->tr_node.io_Command = TR_ADDREQUEST;
        guard->tr_time.tv_secs = 1;
        guard->tr_time.tv_micro = 0;
        SendIO(&guard->tr_node);

        tr->tr_node.io_Command = TR_ADDREQUEST;
        tr->tr_time.tv_secs = st->period / 1000000;
        tr->tr_time.tv_micro = st->period % 1000000;
        UQUAD up0 = uptime_us(), host0 = host_us();
        if (abortable) {
            KrnSpinLock(&abort_lock, NULL, SPINLOCK_MODE_WRITE);
            SendIO(&tr->tr_node);
            abort_target = tr;
            KrnSpinUnLock(&abort_lock);
        } else {
            SendIO(&tr->tr_node);
        }
        st->sent++;

        ULONG sig = 1UL << port->mp_SigBit, gsig = 1UL << guard_port->mp_SigBit;
        BOOL back = FALSE;
        while (!back) {
            ULONG got = Wait(sig | gsig);
            if ((got & sig) && CheckIO(&tr->tr_node))
                back = TRUE;
            else if ((got & gsig) && CheckIO(&guard->tr_node)) {
                st->lost++;
                AbortIO(&tr->tr_node);
                back = TRUE;
            }
        }
        if (abortable) {
            KrnSpinLock(&abort_lock, NULL, SPINLOCK_MODE_WRITE);
            abort_target = NULL;
            KrnSpinUnLock(&abort_lock);
        }
        WaitIO(&tr->tr_node);
        UQUAD up1 = uptime_us(), host1 = host_us();
        st->returned++;

        if (tr->tr_node.io_Error == IOERR_ABORTED)
            st->aborted++;
        else if (tr->tr_node.io_Error)
            st->errors++;
        else {
            if (up1 - up0 < st->period)
                st->early++;
            if (host0 && host1) {
                UQUAD late = host1 - host0 > st->period ? host1 - host0 - st->period : 0;
                st->late_sum += late;
                st->late_n++;
                if (late > st->late_max)
                    st->late_max = late;
            }
        }
        if (up0 < last_up || up1 < up0)
            st->backwards++;
        last_up = up1;

        if (!CheckIO(&guard->tr_node))
            AbortIO(&guard->tr_node);
        WaitIO(&guard->tr_node);
        SetSignal(0, gsig);

        /* Anything else on the port came back twice. */
        while (GetMsg(port))
            st->duplicated++;
    }
    CloseDevice(&tr->tr_node);
out:
    DeleteIORequest((struct IORequest *)guard);
    DeleteIORequest((struct IORequest *)tr);
    DeleteMsgPort(guard_port);
    DeleteMsgPort(port);
    worker_finish();
}

/* Abort whatever request the target has in flight, at irregular times. */
static void abort_worker(struct timer_stats *st, unsigned int unused)
{
    (void)unused;
    unsigned int seed = 12345;
    while (!__atomic_load_n(&abort_stop, __ATOMIC_ACQUIRE)) {
        seed = seed * 1103515245 + 12345;
        for (unsigned int i = (seed >> 16) % 20000; i; i--)
            asm volatile("pause" ::: "memory");
        KrnSpinLock(&abort_lock, NULL, SPINLOCK_MODE_WRITE);
        if (abort_target) {
            AbortIO(&abort_target->tr_node);
            st->sent++;
        }
        KrnSpinUnLock(&abort_lock);
    }
    if (cpus > 1 && KrnGetCPUNumber() != st->cpu)
        st->wrong_cpu++;
    worker_finish();
}

static BOOL start(const char *name, APTR pc, unsigned int cpu, struct timer_stats *st, LONG pri)
{
    void *mask = cpus > 1 ? cpu_mask(cpu) : NULL;
    if (cpus > 1 && !mask)
        return FALSE;
    st->cpu = cpu;
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, pri },
        { TASKTAG_ARG1, (IPTR)st }, { TASKTAG_ARG2, 0 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    struct Task *task = NewCreateTaskA(tags);
    if (!task) {
        KrnFreeCPUMask(mask);
        return FALSE;
    }
    workers[worker_count++] = task;
    return TRUE;
}

static BOOL reap(unsigned int ticks)
{
    BOOL finished = FALSE;
    for (unsigned int t = 0; t < ticks; t++) {
        if (__atomic_load_n(&workers_done, __ATOMIC_ACQUIRE) == worker_count) {
            finished = TRUE;
            break;
        }
        Delay(1);
    }
    for (unsigned int i = 0; i < worker_count; i++) {
        for (unsigned int t = 0; finished && t < 100; t++) {
            if (__atomic_load_n(&workers[i]->tc_State, __ATOMIC_ACQUIRE) == TS_WAIT)
                break;
            Delay(1);
        }
        RemTask(workers[i]);
    }
    SetSignal(0, done_signal);
    worker_count = 0;
    __atomic_store_n(&workers_done, 0, __ATOMIC_RELAXED);
    return finished;
}

static BOOL run_workers(const char *label, unsigned int n, const unsigned int *periods,
                        const unsigned int *counts, BOOL check_late)
{
    memset(stats, 0, sizeof(stats));
    BOOL ok = TRUE;
    for (unsigned int i = 0; i < n && ok; i++) {
        stats[i].period = periods[i];
        stats[i].count = counts[i];
        ok = start("timer worker", timer_worker, i % (cpus > 1 ? 2 : 1), &stats[i], 1);
    }
    BOOL finished = reap(ok ? 6000 : 1);
    BOOL clean = ok && finished;
    for (unsigned int i = 0; i < n; i++) {
        struct timer_stats *st = &stats[i];
        printf("%s: cpu=%u period=%uus sent=%u returned=%u lost=%u dup=%u early=%u err=%u wrong_cpu=%u backwards=%u",
               label, st->cpu, st->period, st->sent, st->returned, st->lost, st->duplicated,
               st->early, st->errors, st->wrong_cpu, st->backwards);
        if (st->late_n)
            printf(" late_avg=%lluus late_max=%lluus", (unsigned long long)(st->late_sum / st->late_n), (unsigned long long)st->late_max);
        printf("\n");
        clean = clean && !st->setup_failed && st->sent == st->count && st->returned == st->sent &&
                !st->lost && !st->duplicated && !st->early && !st->errors &&
                !st->wrong_cpu && !st->backwards;
        if (check_late && strict && st->late_n &&
            (st->late_sum / st->late_n > 10000 || st->late_max > 100000))
            clean = FALSE;
    }
    return clean;
}

/* ---- VBlank rate and clock drift --------------------------------------- */

static unsigned int vblank_count;

AROS_INTH1(vblank_server, unsigned int *, counter)
{
    AROS_INTFUNC_INIT
    __atomic_add_fetch(counter, 1, __ATOMIC_RELAXED);
    return FALSE;
    AROS_INTFUNC_EXIT
}

static void check_rate_and_drift(void)
{
    struct Interrupt is;
    memset(&is, 0, sizeof(is));
    is.is_Node.ln_Type = NT_INTERRUPT;
    is.is_Node.ln_Name = (char *)"guest-timer vblank";
    is.is_Code = (VOID_FUNC)(APTR)vblank_server;
    is.is_Data = &vblank_count;

    UQUAD host0 = host_us(), up0 = uptime_us();
    AddIntServer(INTB_VERTB, &is);
    Delay(250);
    RemIntServer(INTB_VERTB, &is);
    UQUAD host1 = host_us(), up1 = uptime_us();

    UQUAD up = up1 - up0;
    unsigned int hz100 = up ? (unsigned int)((UQUAD)vblank_count * 100000000ULL / up) : 0;
    printf("vblank: count=%u over %llu us of uptime = %u.%02u Hz (nominal %u)\n",
           vblank_count, (unsigned long long)up, hz100 / 100, hz100 % 100, SysBase->VBlankFrequency);
    unsigned int nominal = SysBase->VBlankFrequency * 100;
    BOOL rate_ok = hz100 * 10 >= nominal * 9 && hz100 * 10 <= nominal * 11;
    if (strict)
        report(rate_ok, "VBlank interrupt rate within 10% of nominal");
    else
        printf("%s: VBlank interrupt rate within 10%% of nominal (reported only under load)\n",
               rate_ok ? "PASS" : "INFO");

    if (!host0 || !host1) {
        puts("SKIP: device clock drift against the host clock (no host clock)");
        return;
    }
    UQUAD host = host1 - host0;
    long long diff = (long long)up - (long long)host;
    printf("drift: uptime %llu us, host %llu us, difference %lld us\n",
           (unsigned long long)up, (unsigned long long)host, diff);
    /* The hosted tick catches up whole periods: allow 1% plus two ticks. */
    long long allowed = (long long)host / 100 + 2 * 1000000LL / (SysBase->ex_EClockFrequency ? SysBase->ex_EClockFrequency : 50);
    report(diff <= allowed && -diff <= allowed, "device clock keeps the host clock's rate");
}

/* ---- uptime monotonic between CPUs ------------------------------------- */

static spinlock_t mono_lock;
static UQUAD mono_last;
static unsigned int mono_backwards, mono_reads, mono_go;

static void mono_worker(struct timer_stats *st, unsigned int unused)
{
    (void)unused;
    while (!__atomic_load_n(&mono_go, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    for (unsigned int i = 0; i < 20000; i++) {
        /*
         * A spinlock excludes only other CPUs, and on one CPU it does
         * nothing: Forbid() keeps the read and the store together here.
         */
        Forbid();
        KrnSpinLock(&mono_lock, NULL, SPINLOCK_MODE_WRITE);
        UQUAD now = uptime_us();
        if (now < mono_last)
            mono_backwards++;
        mono_last = now;
        mono_reads++;
        KrnSpinUnLock(&mono_lock);
        Permit();
        if (cpus > 1 && KrnGetCPUNumber() != st->cpu)
            st->wrong_cpu++;
    }
    worker_finish();
}

static void check_monotonic(void)
{
    memset(stats, 0, sizeof(stats));
    mono_last = 0;
    mono_backwards = mono_reads = mono_go = 0;
    BOOL ok = TRUE;
    for (unsigned int i = 0; i < 4 && ok; i++)
        ok = start("timer mono", mono_worker, i % (cpus > 1 ? 2 : 1), &stats[i], 1);
    __atomic_store_n(&mono_go, 1, __ATOMIC_RELEASE);
    BOOL finished = reap(ok ? 3000 : 1);
    unsigned int wrong = 0;
    for (unsigned int i = 0; i < 4; i++)
        wrong += stats[i].wrong_cpu;
    printf("monotonic: reads=%u backwards=%u wrong_cpu=%u\n", mono_reads, mono_backwards, wrong);
    report(ok && finished && mono_reads == 80000 && !mono_backwards && !wrong,
           "GetUpTime() never goes back, read in turn from both CPUs");
}

/* ---- AbortIO from the other CPU ---------------------------------------- */

static void check_abort_race(void)
{
    memset(stats, 0, sizeof(stats));
    abort_target = NULL;
    abort_stop = 0;
    stats[0].period = 2000;
    stats[0].count = 2000;
    stats[0].aborted = (unsigned int)-1;       /* marks the abortable worker */
    /*
     * The aborter never waits: below the main task and the abortee it
     * cannot starve them, which on one CPU would stop the test itself.
     */
    BOOL ok = start("timer abortee", timer_worker, cpus > 1 ? 1 : 0, &stats[0], 1) &&
              start("timer aborter", abort_worker, 0, &stats[1], -1);
    for (unsigned int t = 0; ok && t < 6000 && !__atomic_load_n(&workers_done, __ATOMIC_ACQUIRE); t++)
        Delay(1);
    __atomic_store_n(&abort_stop, 1, __ATOMIC_RELEASE);
    BOOL finished = reap(ok ? 3000 : 1);
    struct timer_stats *st = &stats[0];
    printf("abort race: sent=%u returned=%u aborted=%u completed=%u lost=%u dup=%u early=%u err=%u aborts_issued=%u\n",
           st->sent, st->returned, st->aborted, st->returned - st->aborted, st->lost,
           st->duplicated, st->early, st->errors, stats[1].sent);
    report(ok && finished && !st->setup_failed && st->sent == st->count && st->returned == st->sent &&
           !st->lost && !st->duplicated && !st->early && !st->errors && !st->wrong_cpu &&
           !stats[1].wrong_cpu && st->aborted > 0,
           "AbortIO() from the other CPU: every request returns exactly once");
}

int main(int argc, char **argv)
{
    unsigned int expected = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
        else if (!strcmp(argv[i], "strict"))
            strict = TRUE;
    }

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    struct timerequest probe;
    memset(&probe, 0, sizeof(probe));
    if (!KernelBase || OpenDevice((CONST_STRPTR)"timer.device", UNIT_MICROHZ, &probe.tr_node, 0)) {
        puts("FAIL: kernel.resource or timer.device unavailable");
        return RETURN_FAIL;
    }
    TimerBase = probe.tr_node.io_Device;
    host_clock_open();

    cpus = KrnGetCPUCount();
    parent = FindTask(NULL);
    /*
     * Workers busy-wait at priority 1 and below. The main task only waits:
     * above them it always gets to start, stop and reap them, also on one
     * CPU.
     */
    LONG old_pri = SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    printf("timer: cpus=%u expected=%u strict=%d host_clock=%s eclock=%lu\n", cpus, expected,
           strict, host_clock_gettime ? "yes" : "no", (unsigned long)SysBase->ex_EClockFrequency);
    report(expected == 0 || cpus == expected, "online CPU count is the expected one");

    {
        static const unsigned int periods[2] = { 10000, 10000 }, counts[2] = { 200, 200 };
        report(run_workers("sequential", cpus > 1 ? 2 : 1, periods, counts, TRUE),
               "10 ms requests on each CPU: none lost, duplicated or early");
    }
    {
        static const unsigned int periods[6] = { 1000, 1000, 3000, 3000, 20000, 20000 };
        static const unsigned int counts[6] = { 1500, 1500, 500, 500, 100, 100 };
        report(run_workers("concurrent", 6, periods, counts, FALSE),
               "requests from six tasks on both CPUs at once: none lost, duplicated or early");
    }
    check_abort_race();
    check_monotonic();
    check_rate_and_drift();

    FreeSignal(bit);
    SetTaskPri(parent, old_pri);
    CloseDevice(&probe.tr_node);
    printf("timer: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
