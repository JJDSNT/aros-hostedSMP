#include <dos/dos.h>
#include <aros/types/spinlock_s.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/processor.h>
#include <proto/task.h>
#include <resources/processor.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR ProcessorBase;
APTR TaskResBase;

static BOOL check_scheduler_affinity(BOOL keep_cpu_zero)
{
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    if (!TaskResBase)
        return FALSE;

    void *mask = KrnAllocCPUMask();
    if (!mask)
        return FALSE;

    BOOL rejected_empty = !SetTaskAffinity(NULL, mask);
    unsigned int offline = KrnGetCPUCount();
    KrnGetCPUMask(offline, mask);
    BOOL rejected_offline = !KrnCPUInMask(offline, mask) && !SetTaskAffinity(NULL, mask);
    KrnGetCPUMask(0, mask);
    BOOL accepted = KrnCPUInMask(0, mask) &&
        !KrnCPUInMask(0, (void *)TASKAFFINITY_ALL_BUT_SELF) &&
        SetTaskAffinity(NULL, mask);
    KrnFreeCPUMask(mask);
    if (!rejected_empty || !rejected_offline || !accepted)
        return FALSE;

    Delay(1); /* The task keeps its own mask across the wait and wakeup. */
    return keep_cpu_zero || SetTaskAffinity(NULL, (void *)TASKAFFINITY_ANY);
}

enum { FIRST_STARTED = 1, PEER_PROGRESS = 2, FIRST_RESUMED = 4, PEER_RESUMED = 8 };
static unsigned int worker_steps;
static unsigned int boot_progress;

static BOOL wait_for_step(unsigned int step)
{
    for (unsigned int spin = 0; spin < 50000000; spin++) {
        if (__atomic_load_n(&worker_steps, __ATOMIC_ACQUIRE) & step)
            return TRUE;
        asm volatile("pause" ::: "memory");
    }
    return FALSE;
}

static void secondary_task(unsigned int peer)
{
    if (KrnGetCPUNumber() == 1) {
        if (!peer) {
            __atomic_fetch_or(&worker_steps, FIRST_STARTED, __ATOMIC_RELEASE);
            if (wait_for_step(PEER_PROGRESS))
                __atomic_fetch_or(&worker_steps, FIRST_RESUMED, __ATOMIC_RELEASE);
        } else if (wait_for_step(FIRST_STARTED)) {
            unsigned int initial = __atomic_load_n(&boot_progress, __ATOMIC_ACQUIRE);
            for (unsigned int spin = 0; spin < 50000000; spin++) {
                if (__atomic_load_n(&boot_progress, __ATOMIC_ACQUIRE) != initial) {
                    __atomic_fetch_or(&worker_steps, PEER_PROGRESS, __ATOMIC_RELEASE);
                    if (wait_for_step(FIRST_RESUMED))
                        __atomic_fetch_or(&worker_steps, PEER_RESUMED, __ATOMIC_RELEASE);
                    break;
                }
                asm volatile("pause" ::: "memory");
            }
        }
    }
    Wait(0);
}

static BOOL check_secondary_dispatch(void)
{
    void *first_mask = KrnAllocCPUMask();
    void *peer_mask = KrnAllocCPUMask();
    if (!first_mask || !peer_mask) {
        KrnFreeCPUMask(first_mask);
        KrnFreeCPUMask(peer_mask);
        return FALSE;
    }
    /* TASKTAG_AFFINITY transfers the mask to the new task. */
    KrnGetCPUMask(1, first_mask);
    KrnGetCPUMask(1, peer_mask);
    struct Task *first = NewCreateTask(TASKTAG_NAME, "Hosted CPU 1 first task",
        TASKTAG_PC, secondary_task, TASKTAG_STACKSIZE, 65536,
        TASKTAG_AFFINITY, first_mask, TASKTAG_ARG1, 0, TAG_DONE);
    if (!first) {
        KrnFreeCPUMask(peer_mask);
        return FALSE;
    }
    struct Task *peer = NewCreateTask(TASKTAG_NAME, "Hosted CPU 1 peer task",
        TASKTAG_PC, secondary_task, TASKTAG_STACKSIZE, 65536,
        TASKTAG_AFFINITY, peer_mask, TASKTAG_ARG1, 1, TAG_DONE);
    if (!peer) {
        puts("FAIL: could not create both CPU 1 tasks");
        return FALSE;
    }

    for (unsigned int spin = 0; spin < 50000000; spin++) {
        if (__atomic_load_n(&worker_steps, __ATOMIC_ACQUIRE) & PEER_RESUMED)
            break;
        __atomic_add_fetch(&boot_progress, 1, __ATOMIC_RELAXED);
        asm volatile("pause" ::: "memory");
    }

    for (unsigned int tick = 0; tick < 100; tick++) {
        if (__atomic_load_n(&first->tc_State, __ATOMIC_ACQUIRE) == TS_WAIT &&
            __atomic_load_n(&peer->tc_State, __ATOMIC_ACQUIRE) == TS_WAIT) {
            unsigned int steps = __atomic_load_n(&worker_steps, __ATOMIC_ACQUIRE);
            BOOL ran = steps ==
                (FIRST_STARTED | PEER_PROGRESS | FIRST_RESUMED | PEER_RESUMED);
            if (!ran)
                printf("FAIL: CPU 1 overlap steps=%u\n", steps);
            RemTask(first);
            RemTask(peer);
            return ran;
        }
        Delay(1);
    }
    printf("FAIL: CPU 1 tasks did not park, steps=%u states=%u,%u\n",
           __atomic_load_n(&worker_steps, __ATOMIC_ACQUIRE),
           (unsigned int)__atomic_load_n(&first->tc_State, __ATOMIC_ACQUIRE),
           (unsigned int)__atomic_load_n(&peer->tc_State, __ATOMIC_ACQUIRE));
    return FALSE;
}

enum { SIGNAL_ROUNDS = 256, MIGRATION_ROUNDS = 64 };
static struct Task *signal_parent;
static unsigned int signal_request;
static unsigned int signal_rounds;
static ULONG signal_reply;
static unsigned int signal_cpu;

static void secondary_signal_task(unsigned int rounds)
{
    BYTE bit = AllocSignal(-1);
    if (bit < 0 || KrnGetCPUNumber() != 1) {
        __atomic_store_n(&signal_request, ~0U, __ATOMIC_RELEASE);
        Wait(0);
        return;
    }

    ULONG request = 1UL << bit;
    __atomic_store_n(&signal_request, (unsigned int)request, __ATOMIC_RELEASE);
    for (unsigned int round = 1; round <= rounds; round++) {
        if (!(Wait(request) & request))
            break;
        __atomic_store_n(&signal_cpu, KrnGetCPUNumber(), __ATOMIC_RELAXED);
        __atomic_store_n(&signal_rounds, round, __ATOMIC_RELEASE);
        Signal(signal_parent, signal_reply);
    }
    FreeSignal(bit);
    Wait(0);
}

static BOOL wait_for_park(struct Task *task)
{
    for (unsigned int tick = 0; tick < 100; tick++) {
        if (__atomic_load_n(&task->tc_State, __ATOMIC_ACQUIRE) == TS_WAIT)
            return TRUE;
        Delay(1);
    }
    return FALSE;
}

static BOOL check_cross_cpu_signals(BOOL migrate)
{
    BYTE reply = AllocSignal(-1);
    if (reply < 0)
        return FALSE;
    void *mask = KrnAllocCPUMask();
    void *destination = migrate ? KrnAllocCPUMask() : NULL;
    if (!mask || (migrate && !destination)) {
        KrnFreeCPUMask(mask);
        KrnFreeCPUMask(destination);
        FreeSignal(reply);
        return FALSE;
    }

    signal_parent = FindTask(NULL);
    signal_reply = 1UL << reply;
    __atomic_store_n(&signal_request, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&signal_rounds, 0, __ATOMIC_RELAXED);
    unsigned int rounds = migrate ? MIGRATION_ROUNDS : SIGNAL_ROUNDS;
    KrnGetCPUMask(1, mask);
    struct Task *task = NewCreateTask(TASKTAG_NAME, "Hosted cross-CPU signals",
        TASKTAG_PC, secondary_signal_task, TASKTAG_STACKSIZE, 65536,
        TASKTAG_AFFINITY, mask, TASKTAG_ARG1, rounds, TAG_DONE);
    if (!task) {
        KrnFreeCPUMask(destination);
        FreeSignal(reply);
        return FALSE;
    }

    BOOL parked = wait_for_park(task);
    unsigned int request = __atomic_load_n(&signal_request, __ATOMIC_ACQUIRE);
    BOOL passed = parked && request && request != ~0U;
    for (unsigned int round = 1; passed && round <= rounds; round++) {
        unsigned int cpu = migrate ? (round + 1) % 2 : 1;
        if (migrate) {
            KrnClearCPUMask(destination);
            KrnGetCPUMask(cpu, destination);
            if (!wait_for_park(task) || !SetTaskAffinity(task, destination)) {
                passed = FALSE;
                break;
            }
        }
        Signal(task, request);
        passed = (Wait(signal_reply) & signal_reply) && KrnGetCPUNumber() == 0 &&
            __atomic_load_n(&signal_rounds, __ATOMIC_ACQUIRE) == round &&
            __atomic_load_n(&signal_cpu, __ATOMIC_RELAXED) == cpu;
    }
    KrnFreeCPUMask(destination);
    if (!wait_for_park(task))
        return FALSE;
    RemTask(task);
    FreeSignal(reply);
    return passed;
}

static unsigned int eviction_progress;

static void eviction_target(void)
{
    if (KrnGetCPUNumber() != 1) {
        Wait(0);
        return;
    }

    Forbid();
    for (;;)
        __atomic_add_fetch(&eviction_progress, 1, __ATOMIC_RELAXED);
}

static BOOL check_remote_removal(void)
{
    void *mask = KrnAllocCPUMask();
    if (!mask)
        return FALSE;
    KrnGetCPUMask(1, mask);
    struct Task *task = NewCreateTask(TASKTAG_NAME, "Hosted remote removal",
        TASKTAG_PC, eviction_target, TASKTAG_STACKSIZE, 65536,
        TASKTAG_AFFINITY, mask, TAG_DONE);
    if (!task)
        return FALSE;

    for (unsigned int tick = 0; tick < 100; tick++) {
        if (__atomic_load_n(&eviction_progress, __ATOMIC_RELAXED)) {
            RemTask(task);
            unsigned int stopped = __atomic_load_n(&eviction_progress, __ATOMIC_RELAXED);
            Delay(2);
            return __atomic_load_n(&eviction_progress, __ATOMIC_RELAXED) == stopped;
        }
        Delay(1);
    }
    return FALSE;
}

static unsigned int live_migration_stop;
static unsigned int live_migration_cpu;
static unsigned int live_migration_progress;

static void live_migration_target(void)
{
    for (;;) {
        unsigned int cpu = KrnGetCPUNumber();
        __atomic_store_n(&live_migration_cpu, cpu, __ATOMIC_RELEASE);
        __atomic_add_fetch(&live_migration_progress, 1, __ATOMIC_RELEASE);
        if (__atomic_load_n(&live_migration_stop, __ATOMIC_ACQUIRE))
            break;
    }
    Wait(0);
}

static BOOL wait_for_live_migration(unsigned int cpu, unsigned int previous)
{
    for (unsigned int tick = 0; tick < 100; tick++) {
        if (__atomic_load_n(&live_migration_progress, __ATOMIC_ACQUIRE) > previous &&
            __atomic_load_n(&live_migration_cpu, __ATOMIC_ACQUIRE) == cpu)
            return TRUE;
        Delay(1);
    }
    return FALSE;
}

static BOOL check_running_task_migration(void)
{
    void *initial = KrnAllocCPUMask();
    void *destination = KrnAllocCPUMask();
    if (!initial || !destination) {
        KrnFreeCPUMask(initial);
        KrnFreeCPUMask(destination);
        return FALSE;
    }
    KrnGetCPUMask(1, initial);
    __atomic_store_n(&live_migration_stop, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&live_migration_progress, 0, __ATOMIC_RELAXED);
    struct Task *task = NewCreateTask(TASKTAG_NAME, "Hosted running migration",
        TASKTAG_PC, live_migration_target, TASKTAG_STACKSIZE, 65536,
        TASKTAG_AFFINITY, initial, TAG_DONE);
    if (!task) {
        KrnFreeCPUMask(initial);
        KrnFreeCPUMask(destination);
        return FALSE;
    }

    BOOL passed = wait_for_live_migration(1, 0);
    unsigned int previous = __atomic_load_n(&live_migration_progress, __ATOMIC_ACQUIRE);
    KrnClearCPUMask(destination);
    KrnGetCPUMask(0, destination);
    passed = passed && SetTaskAffinity(task, destination) &&
        wait_for_live_migration(0, previous);
    previous = __atomic_load_n(&live_migration_progress, __ATOMIC_ACQUIRE);
    KrnClearCPUMask(destination);
    KrnGetCPUMask(1, destination);
    passed = passed && SetTaskAffinity(task, destination) &&
        wait_for_live_migration(1, previous);

    __atomic_store_n(&live_migration_stop, 1, __ATOMIC_RELEASE);
    if (!wait_for_park(task))
        passed = FALSE;
    RemTask(task);
    KrnFreeCPUMask(destination);
    return passed;
}

/*
 * Every online CPU at once: one CPU-bound task pinned to each secondary,
 * spinning and counting, while CPU 0 spins too. Passes when every task ran
 * on its own CPU and every counter advanced inside one window that CPU 0
 * spent running.
 */
static unsigned int every_arrived;
static unsigned int every_stop;
static unsigned int every_wrong;
static unsigned long *every_progress;

static void every_cpu_task(unsigned int cpu)
{
    if (KrnGetCPUNumber() != cpu)
        __atomic_add_fetch(&every_wrong, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&every_arrived, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&every_stop, __ATOMIC_ACQUIRE)) {
        __atomic_add_fetch(&every_progress[cpu], 1, __ATOMIC_RELAXED);
        asm volatile("pause" ::: "memory");
    }
    if (KrnGetCPUNumber() != cpu)
        __atomic_add_fetch(&every_wrong, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&every_arrived, 1, __ATOMIC_RELEASE);
    Wait(0);
}

static BOOL check_every_cpu(unsigned int cpus)
{
    struct Task **tasks = AllocVec(cpus * sizeof(*tasks), MEMF_CLEAR);
    unsigned long *before = AllocVec(cpus * sizeof(*before), MEMF_CLEAR);
    every_progress = AllocVec(cpus * sizeof(*every_progress), MEMF_CLEAR);
    BOOL passed = tasks && before && every_progress;
    unsigned int created = 0;

    for (unsigned int cpu = 1; passed && cpu < cpus; cpu++) {
        void *mask = KrnAllocCPUMask();
        if (!mask) {
            passed = FALSE;
            break;
        }
        KrnGetCPUMask(cpu, mask);
        /* TASKTAG_AFFINITY transfers the mask to the new task. */
        tasks[cpu] = NewCreateTask(TASKTAG_NAME, "Hosted every-CPU task",
            TASKTAG_PC, every_cpu_task, TASKTAG_STACKSIZE, 65536,
            TASKTAG_AFFINITY, mask, TASKTAG_ARG1, cpu, TAG_DONE);
        if (!tasks[cpu]) {
            passed = FALSE;
            break;
        }
        created++;
    }

    unsigned int spin;
    for (spin = 0; passed && spin < 500000000 &&
         __atomic_load_n(&every_arrived, __ATOMIC_ACQUIRE) < created; spin++)
        asm volatile("pause" ::: "memory");
    if (passed && __atomic_load_n(&every_arrived, __ATOMIC_ACQUIRE) < created) {
        printf("FAIL: %u of %u pinned tasks started\n",
               __atomic_load_n(&every_arrived, __ATOMIC_ACQUIRE), created);
        passed = FALSE;
    }

    unsigned int stalled = 0;
    if (passed) {
        for (unsigned int cpu = 1; cpu < cpus; cpu++)
            before[cpu] = __atomic_load_n(&every_progress[cpu], __ATOMIC_RELAXED);
        for (spin = 0; spin < 20000000; spin++)
            asm volatile("pause" ::: "memory");
        for (unsigned int cpu = 1; cpu < cpus; cpu++)
            if (__atomic_load_n(&every_progress[cpu], __ATOMIC_RELAXED) == before[cpu])
                stalled++;
    }

    __atomic_store_n(&every_stop, 1, __ATOMIC_RELEASE);
    for (spin = 0; spin < 500000000 &&
         __atomic_load_n(&every_arrived, __ATOMIC_ACQUIRE) < 2 * created; spin++)
        asm volatile("pause" ::: "memory");
    BOOL finished = __atomic_load_n(&every_arrived, __ATOMIC_ACQUIRE) == 2 * created;
    if (finished)
        for (unsigned int cpu = 1; cpu < cpus; cpu++)
            if (tasks[cpu])
                RemTask(tasks[cpu]);
    unsigned int wrong = __atomic_load_n(&every_wrong, __ATOMIC_RELAXED);
    if (passed && (stalled || wrong || !finished))
        printf("FAIL: every-CPU tasks stalled=%u wrong_cpu=%u finished=%d\n",
               stalled, wrong, finished);
    passed = passed && !stalled && !wrong && finished;
    /* Tasks still running keep their memory */
    if (finished) {
        FreeVec(every_progress);
        FreeVec(tasks);
    }
    FreeVec(before);
    return passed;
}

int main(int argc, char **argv)
{
    /*
     *   h0-up                     ordinary kernel, one CPU
     *   h0-up expect-smp-one      SMP kernel on one CPU
     *   h0-up expect-online N     SMP kernel with N >= 2 online CPUs
     *   h0-up expect N            a count check only (negative control)
     */
    unsigned int expected = 1;
    BOOL online = argc == 3 && strcmp(argv[1], "expect-online") == 0;
    BOOL smp = online || (argc == 2 && strcmp(argv[1], "expect-smp-one") == 0);
    if (argc == 3 && (online || strcmp(argv[1], "expect") == 0))
        expected = strtoul(argv[2], NULL, 10);
    else if (argc != 1 && !smp)
        return RETURN_FAIL;
    if (!expected || (online && expected < 2))
        return RETURN_FAIL;

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    if (!KernelBase) {
        puts("FAIL: kernel.resource unavailable");
        return RETURN_FAIL;
    }

    unsigned int count = KrnGetCPUCount();
    unsigned int cpu = KrnGetCPUNumber();
    printf("count=%u cpu=%u expected=%u\n", count, cpu, expected);
    if (count != expected || cpu != 0)
        return RETURN_FAIL;
    if (smp) {
        if (!check_scheduler_affinity(online))
            return RETURN_FAIL;
        puts("PASS: Exec SMP affinity accepted CPU 0 and rejected offline CPUs");
        if (online) {
            if (!check_every_cpu(expected))
                return RETURN_FAIL;
            printf("PASS: tasks pinned to each of the %u CPUs ran at the same time\n", expected);
            if (!check_secondary_dispatch())
                return RETURN_FAIL;
            puts("PASS: ordinary CPU 1 tasks preempted and overlapped CPU 0 after DOS startup");
            if (!check_cross_cpu_signals(FALSE)) {
                printf("FAIL: cross-CPU Wait/Signal stopped after %u round trips\n",
                       __atomic_load_n(&signal_rounds, __ATOMIC_ACQUIRE));
                return RETURN_FAIL;
            }
            printf("PASS: cross-CPU Wait/Signal completed %u round trips\n", SIGNAL_ROUNDS);
            if (!check_cross_cpu_signals(TRUE)) {
                printf("FAIL: parked-task migration stopped at round %u on CPU %u\n",
                       __atomic_load_n(&signal_rounds, __ATOMIC_ACQUIRE),
                       __atomic_load_n(&signal_cpu, __ATOMIC_RELAXED));
                return RETURN_FAIL;
            }
            printf("PASS: parked Exec task migrated %u times between CPUs 0 and 1\n",
                   MIGRATION_ROUNDS);
            if (!check_running_task_migration()) {
                printf("FAIL: running-task migration stopped at CPU %u after %u observations\n",
                       __atomic_load_n(&live_migration_cpu, __ATOMIC_ACQUIRE),
                       __atomic_load_n(&live_migration_progress, __ATOMIC_ACQUIRE));
                return RETURN_FAIL;
            }
            puts("PASS: running Exec task migrated between CPUs 1 and 0");
            if (!check_remote_removal())
                return RETURN_FAIL;
            puts("PASS: CPU 0 removed a running CPU 1 task inside Forbid");
        }
    } else if (expected == 1) {
        void *mask = KrnAllocCPUMask();
        if (mask) {
            KrnFreeCPUMask(mask);
            puts("FAIL: CPU affinity allocation is active after startup");
            return RETURN_FAIL;
        }
        puts("PASS: CPU affinity allocation is disabled after startup");
        spinlock_t lock;
        KrnSpinInit(&lock);
        BOOL inert = KrnSpinTryLock(&lock, SPINLOCK_MODE_WRITE) == &lock &&
            !KrnSpinIsLocked(&lock);
        KrnSpinUnLock(&lock);
        if (!inert) {
            puts("FAIL: spinlocks are active in the one-CPU guest");
            return RETURN_FAIL;
        }
        puts("PASS: spinlock operations remain inert after startup");
    }

    ProcessorBase = OpenResource((CONST_STRPTR)"processor.resource");
    if (!ProcessorBase)
        return RETURN_FAIL;
    ULONG processor_count = 0;
    ULONG load = 0;
    struct TagItem count_tags[] = {
        { GCIT_NumberOfProcessors, (IPTR)&processor_count }, { TAG_DONE, 0 },
    };
    struct TagItem load_tags[] = {
        { GCIT_ProcessorLoad, (IPTR)&load }, { TAG_DONE, 0 },
    };
    GetCPUInfo(count_tags);
    if (processor_count != count || !GetCoreInfo(0, load_tags) ||
        GetCoreInfo(processor_count, load_tags))
        return RETURN_FAIL;
    printf("processor.resource count=%lu, cpu 0 load=%lu\n",
           (unsigned long)processor_count, (unsigned long)load);

    Delay(1);
    puts("PASS: guest CPU query and DOS Delay");
    return RETURN_OK;
}
