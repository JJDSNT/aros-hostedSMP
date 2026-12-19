#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <kernel_ipicall.h>
#ifdef TEST_SHARED_CPU_MASK
#include <kernel_cpumask.h>
#endif
#include "host-ipi-admission.h"

enum test_mode { STEADY, CLOSE_INFLIGHT, CLOSE_FULL };

#ifdef KRN_IPICALL_DYNAMIC
#ifdef TEST_SINGLE_CPU_IPI
#define TARGET_CPU 256U
#else
#define TARGET_CPU 32U
#endif
static int fail_allocation;

void *AllocMem(IPTR bytes, ULONG flags)
{
    assert(flags == (MEMF_PUBLIC | MEMF_CLEAR));
    return fail_allocation ? NULL : calloc(1, bytes);
}
#else
#define TARGET_CPU 1U
#endif

#ifndef TEST_SINGLE_CPU_IPI
static const ULONG target_mask[TARGET_CPU / 32 + 1] = {
    [TARGET_CPU / 32] = 1U << (TARGET_CPU % 32)
};
#endif
static _Thread_local ULONG current_cpu, interrupt_depth;
static _Thread_local int test_sender;
static pthread_t target;
static sem_t drain, reached, resume;
static atomic_uint senders, hook_count, wakes;
static ULONG pending_bits, sent;
static enum test_mode mode;

static void wait_for(sem_t *event)
{
    int result;
    do {
        result = sem_wait(event);
    } while (result == -1 && errno == EINTR);
    assert(result == 0);
}

ULONG krnIPIPortThisCPU(void)
{
    return current_cpu;
}

void krnIPIPortRaise(ULONG cpu, ULONG bits)
{
    assert(cpu == TARGET_CPU && bits == KRN_IPIF_CALL);
    atomic_fetch_add_explicit(&wakes, 1, memory_order_relaxed);
    assert(pthread_kill(target, SIGUSR1) == 0);
}

ULONG krnIPIPortIntrDisable(void)
{
    return interrupt_depth++;
}

void krnIPIPortIntrRestore(ULONG flags)
{
    assert(flags + 1 == interrupt_depth);
    interrupt_depth = flags;
}

BOOL krnIPIPortCanServe(void)
{
    return FALSE;
}

void krnIPIPortServe(void)
{
    assert(0);
}

void krnTestPause(void)
{
    sched_yield();
}

#ifdef KRN_IPICALL_ADMISSION
BOOL krnIPIPortAcquireTarget(ULONG cpu)
{
    assert(cpu == TARGET_CPU);
    int admitted = ipi_admit(&senders);
    if (admitted && test_sender && mode == CLOSE_INFLIGHT) {
        assert(sem_post(&reached) == 0);
        wait_for(&resume);
    }
    return admitted;
}

void krnIPIPortReleaseTarget(ULONG cpu)
{
    assert(cpu == TARGET_CPU);
    ipi_release(&senders);
    if (mode == CLOSE_FULL && test_sender) {
        test_sender = 0;
        assert(sem_post(&reached) == 0);
    }
}
#endif

static void count_hook(struct Hook *hook)
{
    const struct IPIHook *call = (const struct IPIHook *)hook;
    assert(current_cpu == TARGET_CPU && interrupt_depth > 0 && call->ih_Args[0] == 42);
    atomic_fetch_add_explicit(&hook_count, 1, memory_order_relaxed);
}

static ULONG call_target(BOOL async)
{
    struct Hook hook = { .h_Entry = count_hook };
    IPTR arg = 42;
#ifdef TEST_SINGLE_CPU_IPI
    return krnIPICallCPU(&hook, TARGET_CPU, async, 1, &arg);
#else
    return krnIPICall(&hook, target_mask, TARGET_CPU / 32 + 1, async, 1, &arg);
#endif
}

static void *call_sync(void *arg)
{
    (void)arg;
    test_sender = 1;
    sent = call_target(FALSE);
    return NULL;
}

static void *receive(void *arg)
{
    const sigset_t *mask = arg;
    int sig;
    current_cpu = TARGET_CPU;
    wait_for(&drain);
    assert(sigwait(mask, &sig) == 0 && sig == SIGUSR1);
    ULONG flags = krnIPIPortIntrDisable();
    pending_bits = krnIPIAck(UINT32_MAX);
    krnIPICallDrain();
    krnIPIPortIntrRestore(flags);
    return NULL;
}

int main(int argc, char **argv)
{
#ifdef TEST_SHARED_CPU_MASK
    ULONG boundary[2] = { 0 };
    assert(krnCPUMaskWords(0) == 0 && krnCPUMaskWords(32) == 1 &&
           krnCPUMaskWords(33) == 2);
    krnCPUMaskSetBit(boundary, 31);
    krnCPUMaskSetBit(boundary, 32);
    assert(krnCPUMaskTestBit(boundary, 31) && krnCPUMaskTestBit(boundary, 32));
    assert(!krnCPUMaskTestBit(boundary, 0) && !krnCPUMaskTestBit(boundary, 33));
#endif
    if (argc == 2 && strcmp(argv[1], "--inflight") == 0)
        mode = CLOSE_INFLIGHT;
    else if (argc == 2 && strcmp(argv[1], "--full") == 0)
        mode = CLOSE_FULL;
    else if (argc != 1)
        return 2;

#ifndef KRN_IPICALL_ADMISSION
    assert(mode == STEADY);
#endif

    assert(atomic_is_lock_free(&senders));
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    assert(pthread_sigmask(SIG_BLOCK, &mask, NULL) == 0);
    assert(sem_init(&drain, 0, 0) == 0);
    assert(sem_init(&reached, 0, 0) == 0);
    assert(sem_init(&resume, 0, 0) == 0);
#ifdef KRN_IPICALL_DYNAMIC
    assert(!krnIPICallInit(0));
    fail_allocation = 1;
    assert(!krnIPICallInit(TARGET_CPU + 1));
    assert(call_target(TRUE) == 0);
    fail_allocation = 0;
    assert(krnIPICallInit(TARGET_CPU + 1));
    assert(krnIPICallInit(TARGET_CPU + 1));
    assert(!krnIPICallInit(TARGET_CPU));
    struct Hook hook = { .h_Entry = count_hook };
    IPTR arg = 42;
#ifdef TEST_SINGLE_CPU_IPI
    assert(krnIPICallCPU(&hook, TARGET_CPU + 1, TRUE, 1, &arg) == 0);
#else
    const ULONG out_of_range[] = { 0, 2 };
    assert(krnIPICall(&hook, out_of_range, 2, TRUE, 1, &arg) == 0);
#endif
#else
    krnIPICallInit(TARGET_CPU + 1);
#endif
    assert(pthread_create(&target, NULL, receive, &mask) == 0);

    unsigned int expected_hooks = 1;
    if (mode == CLOSE_FULL) {
        expected_hooks = 64;
        for (unsigned int i = 0; i < expected_hooks; i++)
            assert(call_target(TRUE) == 1);
    }

    pthread_t sender;
    assert(pthread_create(&sender, NULL, call_sync, NULL) == 0);
    if (mode != STEADY) {
        wait_for(&reached);
        unsigned int outstanding = ipi_close(&senders);
        if (mode == CLOSE_INFLIGHT) {
            assert(outstanding == 1);
            assert(sem_post(&resume) == 0);
        }
        while (!ipi_quiescent(&senders))
            sched_yield();
        krnIPIPost(TARGET_CPU, 2U);
    }

    assert(sem_post(&drain) == 0);
    assert(pthread_join(target, NULL) == 0);
    assert(pthread_join(sender, NULL) == 0);
    assert(sent == (mode == CLOSE_FULL ? 0U : 1U));
    assert(pending_bits == KRN_IPIF_CALL);
    assert(atomic_load(&wakes) == 1);
    assert(atomic_load(&hook_count) == expected_hooks);
    if (mode != STEADY)
        assert(call_target(FALSE) == 0);

    assert(sem_destroy(&drain) == 0);
    assert(sem_destroy(&reached) == 0);
    assert(sem_destroy(&resume) == 0);
    printf("mode=%d hooks=%u wakes=%u sync=%u\n",
           mode, expected_hooks, atomic_load(&wakes), sent);
    return 0;
}
