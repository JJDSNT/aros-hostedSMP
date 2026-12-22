/*
 * Milestone 2 qualification workload for the Linux hosted Exec SMP guest.
 *
 * The same program runs on the opt-in two-vCPU guest and on the ordinary
 * uniprocessor guest, which is the behavioural control. Tests that need
 * two CPUs report SKIP on the control instead of passing vacuously.
 *
 *   guest-m2 expect-cpus N
 *
 * Every check prints one PASS, SKIP or FAIL line. The exit code is
 * RETURN_OK only when no check failed.
 */
#include <aros/types/spinlock_s.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/semaphores.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR TaskResBase;

static unsigned int cpus;
static unsigned int failures;
static struct Task *parent;
static ULONG done_signal;

static void report(BOOL passed, const char *what)
{
    printf("%s: %s\n", passed ? "PASS" : "FAIL", what);
    if (!passed)
        failures++;
}

/* A fresh mask selecting one CPU, owned by the caller (or by the task
 * that receives it with TASKTAG_AFFINITY). NULL on the UP control. */
static void *cpu_mask(unsigned int cpu)
{
    void *mask = KrnAllocCPUMask();
    if (mask) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    return mask;
}

enum { MAX_WORKERS = 64 };

/*
 * Two contending workers per online CPU, so that a holder is also
 * preempted by a waiter on its own CPU, and every CPU contends; four on
 * one CPU. Two places stay free for the readers.
 */
static unsigned int workers_per_test(unsigned int one_cpu)
{
    unsigned int n = cpus > 1 ? 2 * cpus : one_cpu;
    return n > MAX_WORKERS - 2 ? MAX_WORKERS - 2 : n;
}

static void spin_delay(unsigned int n)
{
    for (unsigned int i = 0; i < n; i++)
        asm volatile("pause" ::: "memory");
}

/* ---- worker bookkeeping ------------------------------------------------ */

static struct Task *workers[MAX_WORKERS];
static unsigned int worker_count;
static unsigned int workers_done;
static unsigned int worker_bad_cpu;

static BOOL start_worker(const char *name, APTR pc, unsigned int cpu, LONG pri, IPTR arg)
{
    void *mask = cpus > 1 ? cpu_mask(cpu) : NULL;
    if (cpus > 1 && !mask)
        return FALSE;
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, pri },
        { TASKTAG_ARG1, arg }, { TASKTAG_ARG2, cpu },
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

/* A worker announces completion and parks; the parent removes it. */
static void worker_finish(unsigned int cpu)
{
    if (cpus > 1 && KrnGetCPUNumber() != cpu)
        __atomic_add_fetch(&worker_bad_cpu, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&workers_done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static BOOL reap_workers(unsigned int ticks)
{
    BOOL finished = FALSE;
    for (unsigned int tick = 0; tick < ticks; tick++) {
        if (__atomic_load_n(&workers_done, __ATOMIC_ACQUIRE) == worker_count) {
            finished = TRUE;
            break;
        }
        Delay(1);
    }
    /* Remove only parked workers; a running one would be evicted. */
    for (unsigned int i = 0; i < worker_count; i++) {
        for (unsigned int tick = 0; finished && tick < 100; tick++) {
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

/* ---- spinlock contention ----------------------------------------------- */

/*
 * Contention only counts when the holder is on the other CPU: two tasks
 * of one CPU contend whenever one is preempted inside the lock, which says
 * nothing about exclusion between CPUs. Under host load the two vCPUs may
 * seldom run at the same time, so the writers run past their iterations
 * until SPIN_MIN_CROSS cross-CPU contentions have been seen, or the time
 * cap passes, which fails the check.
 */
enum { SPIN_ITERATIONS = 100000, SPIN_WRITERS = 4, SPIN_MIN_CROSS = 1000, SPIN_CAP_TICKS = 1000 };
static spinlock_t spin_lock;
static volatile unsigned int spin_a, spin_b, spin_holder;
static unsigned int spin_contended, spin_cross, spin_torn, spin_reads, spin_total;
static unsigned int spin_go, spin_stop;

static void spin_writer(unsigned int iterations, unsigned int cpu)
{
    unsigned int written = 0;
    while (!__atomic_load_n(&spin_go, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    while (written < iterations || !__atomic_load_n(&spin_stop, __ATOMIC_ACQUIRE)) {
        if (!KrnSpinTryLock(&spin_lock, SPINLOCK_MODE_WRITE)) {
            unsigned int holder = spin_holder;
            __atomic_add_fetch(&spin_contended, 1, __ATOMIC_RELAXED);
            if (holder && holder - 1 != KrnGetCPUNumber())
                __atomic_add_fetch(&spin_cross, 1, __ATOMIC_RELAXED);
            KrnSpinLock(&spin_lock, NULL, SPINLOCK_MODE_WRITE);
        }
        spin_holder = KrnGetCPUNumber() + 1;
        unsigned int a = spin_a;
        spin_delay(4);
        spin_a = a + 1;
        spin_b = spin_b + 1;
        spin_holder = 0;
        KrnSpinUnLock(&spin_lock);
        written++;
    }
    __atomic_add_fetch(&spin_total, written, __ATOMIC_RELAXED);
    worker_finish(cpu);
}

static void spin_reader(unsigned int iterations, unsigned int cpu)
{
    while (!__atomic_load_n(&spin_go, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    for (unsigned int i = 0; i < iterations; i++) {
        KrnSpinLock(&spin_lock, NULL, SPINLOCK_MODE_READ);
        if (spin_a != spin_b)
            __atomic_add_fetch(&spin_torn, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&spin_reads, 1, __ATOMIC_RELAXED);
        KrnSpinUnLock(&spin_lock);
    }
    worker_finish(cpu);
}

static void check_spinlocks(void)
{
    if (cpus < 2) {
        puts("SKIP: kernel spinlock contention needs two CPUs (UP spinlocks are inert)");
        return;
    }
    KrnSpinInit(&spin_lock);
    spin_a = spin_b = spin_holder = 0;
    spin_contended = spin_cross = spin_torn = spin_reads = spin_total = 0;
    spin_stop = 0;
    /* The writers never wait: stay above them to stop and reap them. */
    BYTE old_pri = SetTaskPri(parent, 1);
    BOOL started = TRUE;
    /* Two writers per CPU, so a holder is also preempted by a waiter. */
    unsigned int writers = workers_per_test(SPIN_WRITERS);
    for (unsigned int i = 0; i < writers; i++)
        started = started && start_worker("M2 spin writer", spin_writer, cpus > 1 ? i % cpus : 0, 0, SPIN_ITERATIONS);
    for (unsigned int i = 0; i < 2; i++)
        started = started && start_worker("M2 spin reader", spin_reader, i, 0, SPIN_ITERATIONS / 4);
    __atomic_store_n(&spin_go, 1, __ATOMIC_RELEASE);
    unsigned int ticks = 0;
    while (started && ticks < SPIN_CAP_TICKS &&
           __atomic_load_n(&spin_cross, __ATOMIC_RELAXED) < SPIN_MIN_CROSS) {
        Delay(5);
        ticks += 5;
    }
    __atomic_store_n(&spin_stop, 1, __ATOMIC_RELEASE);
    BOOL finished = started && reap_workers(3000);
    SetTaskPri(parent, old_pri);
    __atomic_store_n(&spin_go, 0, __ATOMIC_RELAXED);
    unsigned int minimum = writers * SPIN_ITERATIONS;
    printf("spinlock: writes=%u (min %u) a=%u b=%u reads=%u torn=%u contended=%u cross_cpu=%u (min %u) ticks=%u misplaced=%u\n",
           spin_total, minimum, spin_a, spin_b, spin_reads, spin_torn, spin_contended, spin_cross,
           SPIN_MIN_CROSS, ticks, worker_bad_cpu);
    report(finished && spin_total >= minimum && spin_a == spin_total && spin_b == spin_total &&
           !spin_torn && spin_cross >= SPIN_MIN_CROSS && !worker_bad_cpu,
           "kernel spinlock write/read exclusion under measured cross-CPU contention");
}

/* ---- Exec semaphore contention ----------------------------------------- */

enum { SEM_ITERATIONS = 20000, SEM_WRITERS = 4 };
static struct SignalSemaphore sem;
static volatile unsigned int sem_a, sem_b;
static unsigned int sem_torn, sem_reads, sem_attempted;

static void sem_writer(unsigned int iterations, unsigned int cpu)
{
    for (unsigned int i = 0; i < iterations; i++) {
        if (i % 8 == 0 && AttemptSemaphore(&sem))
            __atomic_add_fetch(&sem_attempted, 1, __ATOMIC_RELAXED);
        else
            ObtainSemaphore(&sem);
        unsigned int a = sem_a;
        spin_delay(8);
        sem_a = a + 1;
        sem_b = sem_b + 1;
        ReleaseSemaphore(&sem);
    }
    worker_finish(cpu);
}

static void sem_reader(unsigned int iterations, unsigned int cpu)
{
    for (unsigned int i = 0; i < iterations; i++) {
        ObtainSemaphoreShared(&sem);
        if (sem_a != sem_b)
            __atomic_add_fetch(&sem_torn, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&sem_reads, 1, __ATOMIC_RELAXED);
        ReleaseSemaphore(&sem);
    }
    worker_finish(cpu);
}

static void check_semaphores(void)
{
    InitSemaphore(&sem);
    sem_a = sem_b = 0;
    BOOL started = TRUE;
    unsigned int writers = workers_per_test(SEM_WRITERS);
    for (unsigned int i = 0; i < writers; i++)
        started = started && start_worker("M2 sem writer", sem_writer, cpus > 1 ? i % cpus : 0, 0, SEM_ITERATIONS);
    for (unsigned int i = 0; i < 2; i++)
        started = started && start_worker("M2 sem reader", sem_reader, i, 0, SEM_ITERATIONS / 2);
    BOOL finished = started && reap_workers(3000);
    unsigned int expected = writers * SEM_ITERATIONS;
    printf("semaphore: writes=%u/%u reads=%u torn=%u attempted=%u misplaced=%u\n",
           sem_a, expected, sem_reads, sem_torn, sem_attempted, worker_bad_cpu);
    /* Every holder released it: a shared attempt must succeed now. */
    BOOL free_after = AttemptSemaphoreShared(&sem);
    if (free_after)
        ReleaseSemaphore(&sem);
    report(finished && sem_a == expected && sem_b == expected && !sem_torn &&
           !worker_bad_cpu && free_after,
           "Exec SignalSemaphore exclusive/shared exclusion across tasks");
}

/* ---- message ports across CPUs ----------------------------------------- */

enum { MSG_PRODUCERS = 4, MSG_ROUNDS = 2000 };
static struct MsgPort *server_port;
static unsigned int msg_received, msg_sum, msg_reply_errors;

struct M2Message {
    struct Message msg;
    unsigned int value;
};

static void msg_producer(unsigned int base, unsigned int cpu)
{
    struct MsgPort *reply = CreateMsgPort();
    if (!reply) {
        __atomic_add_fetch(&msg_reply_errors, 1, __ATOMIC_RELAXED);
        worker_finish(cpu);
        return;
    }
    struct M2Message m;
    memset(&m, 0, sizeof(m));
    m.msg.mn_ReplyPort = reply;
    m.msg.mn_Length = sizeof(m);
    for (unsigned int i = 0; i < MSG_ROUNDS; i++) {
        m.value = base + i;
        PutMsg(server_port, &m.msg);
        WaitPort(reply);
        if (GetMsg(reply) != &m.msg || m.value != ~(base + i))
            __atomic_add_fetch(&msg_reply_errors, 1, __ATOMIC_RELAXED);
    }
    DeleteMsgPort(reply);
    worker_finish(cpu);
}

static void check_message_ports(void)
{
    server_port = CreateMsgPort();
    if (!server_port) {
        report(FALSE, "message port creation");
        return;
    }
    msg_received = msg_sum = msg_reply_errors = 0;
    BOOL started = TRUE;
    unsigned int expected_sum = 0;
    for (unsigned int p = 0; p < MSG_PRODUCERS; p++) {
        started = started && start_worker("M2 producer", msg_producer, cpus > 1 ? p % cpus : 0, 0, p * 100000);
        for (unsigned int i = 0; i < MSG_ROUNDS; i++)
            expected_sum += p * 100000 + i;
    }
    unsigned int expected = started ? MSG_PRODUCERS * MSG_ROUNDS : 0;
    /* Producers finish only after their last reply, so stop when all are done. */
    while (msg_received < expected &&
           __atomic_load_n(&workers_done, __ATOMIC_ACQUIRE) < worker_count) {
        Wait((1UL << server_port->mp_SigBit) | done_signal);
        struct M2Message *m;
        while ((m = (struct M2Message *)GetMsg(server_port))) {
            msg_received++;
            msg_sum += m->value;
            m->value = ~m->value;
            ReplyMsg(&m->msg);
        }
    }
    BOOL finished = started && reap_workers(1000);
    printf("messages: received=%u/%u sum_ok=%d reply_errors=%u misplaced=%u\n",
           msg_received, expected, msg_sum == expected_sum, msg_reply_errors, worker_bad_cpu);
    report(finished && msg_received == expected && msg_sum == expected_sum &&
           !msg_reply_errors && !worker_bad_cpu,
           "PutMsg/ReplyMsg round trips between tasks on both CPUs");
    DeleteMsgPort(server_port);
}

/* ---- priority inversion ------------------------------------------------ */

static struct SignalSemaphore inv_sem;
static unsigned int inv_seq, inv_low_holding, inv_low_go, inv_medium_running, inv_medium_stop;
static unsigned int inv_high_seq, inv_medium_done_seq, inv_low_done_seq;

static void inv_low(unsigned int work, unsigned int cpu)
{
    (void)cpu;
    ObtainSemaphore(&inv_sem);
    __atomic_store_n(&inv_low_holding, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&inv_low_go, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    spin_delay(work);
    /* Numbered before the release: H may preempt L as soon as it gets it. */
    __atomic_store_n(&inv_low_done_seq, __atomic_add_fetch(&inv_seq, 1, __ATOMIC_ACQ_REL),
                     __ATOMIC_RELEASE);
    ReleaseSemaphore(&inv_sem);
    __atomic_add_fetch(&workers_done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static void inv_medium(unsigned int unused, unsigned int cpu)
{
    (void)unused;
    __atomic_store_n(&inv_medium_running, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&inv_medium_stop, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    __atomic_store_n(&inv_medium_done_seq, __atomic_add_fetch(&inv_seq, 1, __ATOMIC_ACQ_REL),
                     __ATOMIC_RELEASE);
    worker_finish(cpu);
}

static void inv_high(unsigned int unused, unsigned int cpu)
{
    (void)unused;
    ObtainSemaphore(&inv_sem);
    __atomic_store_n(&inv_high_seq, __atomic_add_fetch(&inv_seq, 1, __ATOMIC_ACQ_REL),
                     __ATOMIC_RELEASE);
    ReleaseSemaphore(&inv_sem);
    worker_finish(cpu);
}

static BOOL wait_flag(unsigned int *flag)
{
    for (unsigned int tick = 0; tick < 200; tick++) {
        if (__atomic_load_n(flag, __ATOMIC_ACQUIRE))
            return TRUE;
        Delay(1);
    }
    return FALSE;
}

/*
 * L (pri -1) holds a semaphore on CPU 1, M (pri 0) monopolises CPU 1 and
 * H (pri 1) blocks on the semaphore from CPU 0. Exec semaphores have no
 * priority inheritance, so with L pinned H must wait for M, as on one
 * CPU. With release_low, L may also run on CPU 0, which is idle while H
 * waits, so the second CPU must resolve the inversion before M ends.
 */
static void check_priority_inversion(BOOL release_low)
{
    InitSemaphore(&inv_sem);
    inv_seq = inv_low_holding = inv_low_go = inv_medium_running = inv_medium_stop = 0;
    inv_high_seq = inv_medium_done_seq = inv_low_done_seq = 0;
    unsigned int low_cpu = cpus > 1 ? 1 : 0;

    BOOL ok = start_worker("M2 inversion low", inv_low, low_cpu, -1, 2000000) &&
        wait_flag(&inv_low_holding) &&
        start_worker("M2 inversion medium", inv_medium, low_cpu, 0, 0) &&
        wait_flag(&inv_medium_running);
    if (ok && release_low)
        ok = SetTaskAffinity(workers[0], (void *)TASKAFFINITY_ANY);
    __atomic_store_n(&inv_low_go, 1, __ATOMIC_RELEASE);
    ok = ok && start_worker("M2 inversion high", inv_high, 0, 1, 0);
    /* Long enough for L's work on an idle CPU, short of a hang. */
    Delay(50);
    __atomic_store_n(&inv_medium_stop, 1, __ATOMIC_RELEASE);
    /* L is counted by its own exit; M and H use worker_finish(). */
    BOOL finished = ok && reap_workers(1000);
    unsigned int high = inv_high_seq, medium = inv_medium_done_seq, low = inv_low_done_seq;
    printf("inversion(%s): low=%u high=%u medium=%u\n",
           release_low ? "low may use CPU 0" : "low pinned", low, high, medium);
    /* L always releases before H acquires; the question is where M ends. */
    BOOL order = high && medium && low && low < high &&
        (release_low ? high < medium : medium < high);
    report(finished && order,
           release_low ? "an idle second CPU resolved priority inversion"
                       : "pinned priority inversion bounded by the medium task, as on one CPU");
}

/* ---- Exec Forbid()/Disable() contracts ----------------------------------- */

static unsigned int contract_ran;

static void contract_task(unsigned int unused, unsigned int cpu)
{
    (void)unused;
    __atomic_store_n(&contract_ran, 1, __ATOMIC_RELEASE);
    worker_finish(cpu);
}

/*
 * A new higher-priority task on this CPU must not run before Permit().
 * Runs on every configuration; on SMP both tasks are held on CPU 0.
 */
static void check_forbid_new_task(void)
{
    __atomic_store_n(&contract_ran, 0, __ATOMIC_RELAXED);
    Forbid();
    BOOL started = start_worker("M2 forbid contract", contract_task, 0, 10, 0);
    spin_delay(2000000);
    unsigned int inside = __atomic_load_n(&contract_ran, __ATOMIC_ACQUIRE);
    Permit();
    BOOL finished = started && reap_workers(200);
    printf("forbid/new task: ran_inside=%u ran_after=%u\n", inside, contract_ran);
    report(finished && !inside && contract_ran,
           "a higher-priority task created inside Forbid() waits for Permit()");
}

/*
 * A task that excludes its own CPU must stay on it until switching is
 * allowed again, and then move. With exclusion Forbid() is the deciding
 * case: the CPU number cannot change while the task forbids switches.
 */
static void check_self_migration_contract(BOOL disable)
{
    if (cpus < 2) {
        printf("SKIP: self-migration inside %s needs two CPUs\n", disable ? "Disable()" : "Forbid()");
        return;
    }
    void *away = cpu_mask(1);
    void *home = cpu_mask(0);
    if (!away || !home) {
        KrnFreeCPUMask(away);
        KrnFreeCPUMask(home);
        report(FALSE, "mask allocation for the self-migration contract");
        return;
    }
    unsigned int before = KrnGetCPUNumber();
    if (disable)
        Disable();
    else
        Forbid();
    BOOL accepted = SetTaskAffinity(NULL, away);
    spin_delay(2000000);
    unsigned int inside = KrnGetCPUNumber();
    if (disable)
        Enable();
    else
        Permit();
    unsigned int after = KrnGetCPUNumber();
    for (unsigned int tick = 0; after != 1 && tick < 50; tick++) {
        Delay(1);
        after = KrnGetCPUNumber();
    }
    BOOL back = SetTaskAffinity(NULL, home);
    for (unsigned int tick = 0; KrnGetCPUNumber() != 0 && tick < 50; tick++)
        Delay(1);
    KrnFreeCPUMask(away);
    KrnFreeCPUMask(home);
    printf("self-migration in %s: before=%u inside=%u after=%u\n",
           disable ? "Disable()" : "Forbid()", before, inside, after);
    report(accepted && back && before == 0 && inside == 0 && after == 1 && KrnGetCPUNumber() == 0,
           disable ? "a task leaving its CPU inside Disable() moves only after Enable()"
                   : "a task leaving its CPU inside Forbid() moves only after Permit()");
}

/* ---- affinity rewrite against Signal() (D4) ----------------------------- */

/*
 * SetTaskAffinity() rewrites a mask in place (clear, then set). A Signal()
 * that reads the mask in that window may route the wake-up to a CPU the
 * task cannot use, which makes it ready without waking the CPU that can.
 * W and X ping-pong on CPU 1 while CPU 0 rewrites W's mask to the same
 * value; a ping-pong that stops after a rewrite is a stranded wake-up.
 */
enum { RACE_REWRITES = 3000, RACE_WINDOW = 4000000 };
static unsigned int race_rounds, race_stop;
static struct Task *race_w, *race_x;
static ULONG race_sig_w, race_sig_x;

static void race_w_task(unsigned int unused, unsigned int cpu)
{
    (void)unused;
    BYTE bit = AllocSignal(-1);
    race_sig_w = bit >= 0 ? 1UL << bit : 0;
    while (!__atomic_load_n(&race_stop, __ATOMIC_ACQUIRE)) {
        Wait(race_sig_w);
        if (race_x)
            Signal(race_x, race_sig_x);
    }
    worker_finish(cpu);
}

static void race_x_task(unsigned int unused, unsigned int cpu)
{
    (void)unused;
    BYTE bit = AllocSignal(-1);
    race_sig_x = bit >= 0 ? 1UL << bit : 0;
    __atomic_store_n(&race_x, FindTask(NULL), __ATOMIC_RELEASE);
    while (!__atomic_load_n(&race_stop, __ATOMIC_ACQUIRE)) {
        Signal(race_w, race_sig_w);
        Wait(race_sig_x);
        __atomic_add_fetch(&race_rounds, 1, __ATOMIC_RELEASE);
    }
    worker_finish(cpu);
}

static void check_affinity_signal_race(void)
{
    if (cpus < 2) {
        puts("SKIP: affinity rewrite against Signal() needs two CPUs");
        return;
    }
    race_rounds = race_stop = 0;
    race_x = NULL;
    void *one = cpu_mask(1);
    BOOL ok = one && start_worker("M2 race W", race_w_task, 1, 0, 0);
    race_w = ok ? workers[0] : NULL;
    for (unsigned int tick = 0; ok && !race_sig_w && tick < 100; tick++)
        Delay(1);
    ok = ok && race_sig_w && start_worker("M2 race X", race_x_task, 1, 0, 0);
    for (unsigned int tick = 0; ok && !__atomic_load_n(&race_rounds, __ATOMIC_ACQUIRE) && tick < 100; tick++)
        Delay(1);
    ok = ok && __atomic_load_n(&race_rounds, __ATOMIC_ACQUIRE);

    unsigned int stalls = 0, rewrites = 0, worst = 0, stall_ticks = 0;
    for (unsigned int i = 0; ok && i < RACE_REWRITES; i++) {
        unsigned int before = __atomic_load_n(&race_rounds, __ATOMIC_ACQUIRE);
        if (!SetTaskAffinity(race_w, one)) {
            ok = FALSE;
            break;
        }
        rewrites++;
        unsigned int spin = 0;
        while (__atomic_load_n(&race_rounds, __ATOMIC_ACQUIRE) == before && spin < RACE_WINDOW) {
            asm volatile("pause" ::: "memory");
            spin++;
        }
        if (spin > worst)
            worst = spin;
        if (spin == RACE_WINDOW) {
            /* How long the wake-up stays stranded with nothing else to
             * wake CPU 1: up to 50 ticks, before the next rewrite would */
            unsigned int t = 0;
            while (__atomic_load_n(&race_rounds, __ATOMIC_ACQUIRE) == before && t < 50) {
                Delay(1);
                t++;
            }
            if (t > stall_ticks)
                stall_ticks = t;
            stalls++;
        }
        spin_delay(i % 97 * 31);
    }
    __atomic_store_n(&race_stop, 1, __ATOMIC_RELEASE);
    /* Release both from their waits; the masks no longer change. */
    for (unsigned int tick = 0; tick < 20 && __atomic_load_n(&workers_done, __ATOMIC_ACQUIRE) < worker_count; tick++) {
        if (race_w)
            Signal(race_w, race_sig_w);
        if (race_x)
            Signal(race_x, race_sig_x);
        Delay(1);
    }
    BOOL finished = reap_workers(200);
    KrnFreeCPUMask(one);
    printf("affinity/signal race: rewrites=%u rounds=%u stalls=%u worst_spin=%u"
           " worst_stall_ticks=%u (50: not woken within 1 s)\n",
           rewrites, race_rounds, stalls, worst, stall_ticks);
    report(ok && finished && rewrites == RACE_REWRITES && !stalls,
           "no wake-up stranded by an in-place affinity rewrite");
}

/* ---- hosted services from both CPUs ------------------------------------ */

enum { DOS_WORKERS = 4, DOS_ROUNDS = 24, DOS_BYTES = 4096 };
static unsigned int dos_done, dos_errors, dos_misplaced, dos_rounds;
static ULONG dos_signal;

static void dos_worker(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    unsigned int index = (unsigned int)(IPTR)me->pr_Task.tc_UserData;
    unsigned int cpu = cpus > 1 ? index % cpus : 0;
    BOOL ok = TRUE;

    if (cpus > 1) {
        void *mask = cpu_mask(cpu);
        /* A running process migrates itself here when cpu is not 0. */
        ok = mask && SetTaskAffinity(NULL, mask);
        KrnFreeCPUMask(mask);
    }

    char name[64];
    snprintf(name, sizeof(name), "SYS:out/m2-dos-%u", index);
    UBYTE *out = AllocVec(DOS_BYTES, MEMF_ANY);
    UBYTE *in = AllocVec(DOS_BYTES, MEMF_ANY);
    ok = ok && out && in;
    for (unsigned int round = 0; ok && round < DOS_ROUNDS; round++) {
        for (unsigned int i = 0; i < DOS_BYTES; i++)
            out[i] = (UBYTE)(index * 31 + round * 7 + i);
        BPTR fh = Open((CONST_STRPTR)name, MODE_NEWFILE);
        ok = fh && Write(fh, out, DOS_BYTES) == DOS_BYTES;
        if (fh)
            ok = Close(fh) && ok;
        fh = ok ? Open((CONST_STRPTR)name, MODE_OLDFILE) : BNULL;
        ok = ok && fh && Read(fh, in, DOS_BYTES) == DOS_BYTES &&
            memcmp(in, out, DOS_BYTES) == 0;
        if (fh)
            Close(fh);
        /* Allocator churn and timer.device waits on each CPU. */
        for (unsigned int i = 0; ok && i < 64; i++) {
            APTR block = AllocVec(64 + i * 16, MEMF_CLEAR);
            ok = block != NULL;
            FreeVec(block);
        }
        if (round % 4 == 0)
            Delay(1);
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            __atomic_add_fetch(&dos_misplaced, 1, __ATOMIC_RELAXED);
        if (ok)
            __atomic_add_fetch(&dos_rounds, 1, __ATOMIC_RELAXED);
    }
    DeleteFile((CONST_STRPTR)name);
    FreeVec(in);
    FreeVec(out);
    if (!ok)
        __atomic_add_fetch(&dos_errors, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&dos_done, 1, __ATOMIC_RELEASE);
    Signal(parent, dos_signal);
}

static void check_hosted_services(void)
{
    BYTE bit = AllocSignal(-1);
    if (bit < 0) {
        report(FALSE, "signal allocation for DOS workers");
        return;
    }
    dos_signal = 1UL << bit;
    dos_done = dos_errors = dos_misplaced = dos_rounds = 0;
    unsigned int started = 0;
    for (unsigned int i = 0; i < DOS_WORKERS; i++) {
        struct Process *proc = CreateNewProcTags(NP_Entry, (IPTR)dos_worker,
            NP_Name, (IPTR)"M2 DOS worker", NP_StackSize, 65536,
            NP_UserData, (IPTR)i, TAG_DONE);
        if (proc)
            started++;
    }
    unsigned int ticks = 0;
    while (__atomic_load_n(&dos_done, __ATOMIC_ACQUIRE) < started && ticks++ < 3000)
        Delay(1);
    /* Let the processes leave this program's code before it is unloaded. */
    for (unsigned int tick = 0; tick < 100 && FindTask((STRPTR)"M2 DOS worker"); tick++)
        Delay(1);
    BOOL gone = !FindTask((STRPTR)"M2 DOS worker");
    FreeSignal(bit);
    printf("hosted services: workers=%u/%u rounds=%u/%u errors=%u misplaced=%u exited=%d\n",
           dos_done, DOS_WORKERS, dos_rounds, DOS_WORKERS * DOS_ROUNDS, dos_errors,
           dos_misplaced, gone);
    report(started == DOS_WORKERS && dos_done == DOS_WORKERS && !dos_errors &&
           !dos_misplaced && dos_rounds == DOS_WORKERS * DOS_ROUNDS && gone,
           "host file I/O, allocator and timer.device from processes on each CPU");
}

int main(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "expect-cpus") != 0)
        return RETURN_FAIL;
    unsigned int expected = (unsigned int)atoi(argv[2]);

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    if (!KernelBase || !TaskResBase)
        return RETURN_FAIL;
    cpus = KrnGetCPUCount();
    printf("m2: cpus=%u expected=%u cpu=%u\n", cpus, expected, KrnGetCPUNumber());
    if (cpus != expected)
        return RETURN_FAIL;

    parent = FindTask(NULL);
    BYTE bit = AllocSignal(-1);
    if (bit < 0)
        return RETURN_FAIL;
    done_signal = 1UL << bit;
    if (cpus > 1) {
        void *mask = cpu_mask(0);
        BOOL pinned = mask && SetTaskAffinity(NULL, mask);
        KrnFreeCPUMask(mask);
        if (!pinned || KrnGetCPUNumber() != 0)
            return RETURN_FAIL;
    }

    check_forbid_new_task();
    check_self_migration_contract(FALSE);
    check_self_migration_contract(TRUE);
    check_spinlocks();
    check_semaphores();
    check_message_ports();
    check_priority_inversion(FALSE);
    if (cpus > 1)
        check_priority_inversion(TRUE);
    else
        puts("SKIP: inversion relief by an idle CPU needs two CPUs");
    check_hosted_services();
    check_affinity_signal_race();

    FreeSignal(bit);
    printf("m2: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
