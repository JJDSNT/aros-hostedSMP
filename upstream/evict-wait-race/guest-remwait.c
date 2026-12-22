/*
 * RemTask() of a task that is entering Wait() on another CPU.
 *
 *   guest-remwait expect-cpus N [iterations K]
 *
 * RemTask() of a task running on another CPU marks it (TS_REMOVED,
 * iet_Evict) and waits until that CPU has let go of it (TS_INVALID). The
 * CPU checks the mark when it enters the kernel and when it returns to the
 * task. A task that enters Wait() just as the mark is made has passed the
 * entry check and is switched away instead; this test aims RemTask() at
 * that moment, many times, with the delay swept across it.
 *
 * Each iteration starts a task pinned to CPU 1 + i % (N - 1); the task
 * says it is about to wait and calls Wait(0); this task, on CPU 0, spins
 * a delay that changes with i and removes it. A RemTask() that never
 * returns hangs the test, and the harness timeout fails the run.
 *
 * Criterion, written before the measurement: every RemTask() returns
 * (PASS); the count of iterations is printed.
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;

static volatile unsigned int about_to_wait;

static void waiter(void)
{
    __atomic_store_n(&about_to_wait, 1, __ATOMIC_RELEASE);
    Wait(0);
}

int main(int argc, char **argv)
{
    unsigned int expected = 0, iterations = 3000;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
        else if (!strcmp(argv[i], "iterations") && i + 1 < argc)
            iterations = atoi(argv[++i]);
    }

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    unsigned int cpus = KernelBase ? KrnGetCPUCount() : 1;
    printf("remwait: cpus=%u expected=%u\n", cpus, expected);
    if (expected && cpus != expected) {
        puts("FAIL: CPU count differs from the expected one");
        puts("remwait: failures=1");
        return RETURN_WARN;
    }
    if (cpus < 2) {
        puts("SKIP: one CPU");
        puts("remwait: failures=0");
        return RETURN_OK;
    }

    unsigned int failures = 0, done = 0;
    for (unsigned int i = 0; i < iterations; i++) {
        unsigned int cpu = 1 + i % (cpus - 1);
        void *mask = KrnAllocCPUMask();
        if (!mask) {
            failures++;
            break;
        }
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
        __atomic_store_n(&about_to_wait, 0, __ATOMIC_RELEASE);
        /* TASKTAG_AFFINITY transfers the mask to the new task. */
        struct Task *task = NewCreateTask(TASKTAG_NAME, "remwait target",
            TASKTAG_PC, waiter, TASKTAG_STACKSIZE, 16384,
            TASKTAG_AFFINITY, mask, TAG_DONE);
        if (!task) {
            failures++;
            break;
        }
        unsigned long spin;
        for (spin = 0; spin < 500000000UL && !__atomic_load_n(&about_to_wait, __ATOMIC_ACQUIRE); spin++)
            asm volatile("pause" ::: "memory");
        if (!__atomic_load_n(&about_to_wait, __ATOMIC_ACQUIRE)) {
            printf("FAIL: target task %u did not start\n", i);
            failures++;
            break;
        }
        /* Sweep the moment of the removal across the target's Wait() */
        unsigned int delay = (i * 37) % 2048;
        for (unsigned int d = 0; d < delay; d++)
            asm volatile("pause" ::: "memory");
        RemTask(task);
        done++;
    }

    printf("remwait: %u RemTask() calls returned\n", done);
    if (!failures)
        puts("PASS: RemTask() of a task entering Wait() on another CPU returned every time");
    printf("remwait: failures=%u\n", failures);
    return failures ? RETURN_WARN : RETURN_OK;
}
