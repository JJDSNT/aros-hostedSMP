#define _GNU_SOURCE

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct worker {
    pthread_t thread;
    sem_t ready;
    sem_t release;
    int expected_errno;
    int result;
};

static _Thread_local uintptr_t stack_low, stack_high;
static _Thread_local volatile sig_atomic_t delivered, on_altstack, handler_errno;
static _Thread_local volatile sig_atomic_t outer_active, nested_on_altstack;

static void handle_nested(int signo)
{
    int saved_errno = errno;
    char marker;
    uintptr_t address = (uintptr_t)&marker;

    nested_on_altstack = signo == SIGUSR2 && outer_active &&
        address >= stack_low && address < stack_high;
    errno = saved_errno;
}

static void handle_signal(int signo)
{
    int saved_errno = errno;
    char marker;
    uintptr_t address = (uintptr_t)&marker;

    delivered = signo;
    on_altstack = address >= stack_low && address < stack_high;
    handler_errno = saved_errno;
    outer_active = 1;
    if (raise(SIGUSR2) != 0)
        nested_on_altstack = 0;
    outer_active = 0;
    errno = saved_errno;
}

static void *run_worker(void *arg)
{
    struct worker *worker = arg;
    stack_t stack = { .ss_size = SIGSTKSZ };
    sigset_t pending, wait_mask;
    int ready;

    stack.ss_sp = malloc(stack.ss_size);
    ready = stack.ss_sp && sigaltstack(&stack, NULL) == 0;
    stack_low = (uintptr_t)stack.ss_sp;
    stack_high = stack_low + stack.ss_size;
    sem_post(&worker->ready);
    while (sem_wait(&worker->release) == -1 && errno == EINTR) {
    }

    /* A pending signal can be unblocked atomically with the wait. */
    if (ready && sigpending(&pending) == 0 &&
        sigismember(&pending, SIGUSR1) == 1 && delivered == 0 &&
        pthread_sigmask(SIG_SETMASK, NULL, &wait_mask) == 0 &&
        sigdelset(&wait_mask, SIGUSR1) == 0) {
        errno = worker->expected_errno;
        int interrupted = sigsuspend(&wait_mask);

        worker->result = interrupted == -1 && errno == EINTR &&
            delivered == SIGUSR1 && on_altstack && nested_on_altstack &&
            handler_errno == worker->expected_errno;
    }

    stack.ss_flags = SS_DISABLE;
    if (ready && sigaltstack(&stack, NULL) != 0) {
        worker->result = 0;
        return NULL;
    }
    free(stack.ss_sp);
    return NULL;
}

int main(int argc, char **argv)
{
    int wrong_target = argc == 2 && strcmp(argv[1], "--wrong-target") == 0;
    int block_nested = argc == 2 && strcmp(argv[1], "--block-nested") == 0;
    struct worker workers[] = {
        { .expected_errno = EDOM },
        { .expected_errno = ERANGE },
    };
    struct sigaction action = { .sa_handler = handle_signal, .sa_flags = SA_ONSTACK };
    struct sigaction nested = { .sa_handler = handle_nested, .sa_flags = SA_ONSTACK };
    sigset_t mask, pending;
    unsigned int started = 0;
    int ok = 1;

    if (argc != 1 && !wrong_target && !block_nested)
        return 2;

    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigemptyset(&action.sa_mask);
    sigemptyset(&nested.sa_mask);
    if (pthread_sigmask(SIG_BLOCK, &mask, NULL) != 0 ||
        sigaction(SIGUSR1, &action, NULL) != 0 ||
        sigaction(SIGUSR2, &nested, NULL) != 0)
        return 2;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR2);
    if (pthread_sigmask(block_nested ? SIG_BLOCK : SIG_UNBLOCK, &mask, NULL) != 0)
        return 2;

    for (unsigned int i = 0; i < 2; i++) {
        struct worker *worker = &workers[i];
        if (sem_init(&worker->ready, 0, 0) != 0)
            break;
        if (sem_init(&worker->release, 0, 0) != 0) {
            sem_destroy(&worker->ready);
            break;
        }
        if (pthread_create(&worker->thread, NULL, run_worker, worker) != 0) {
            sem_destroy(&worker->release);
            sem_destroy(&worker->ready);
            break;
        }
        started++;
        while (sem_wait(&worker->ready) == -1 && errno == EINTR) {
        }
    }

    if (started == 2) {
        /* Queue both sends while every worker still has SIGUSR1 blocked. */
        ok = pthread_kill(workers[wrong_target].thread, SIGUSR1) == 0;
        ok &= pthread_kill(workers[1].thread, SIGUSR1) == 0;
    } else {
        ok = 0;
    }

    for (unsigned int i = 0; i < started; i++)
        sem_post(&workers[i].release);

    for (unsigned int i = 0; i < started; i++) {
        struct worker *worker = &workers[i];
        pthread_join(worker->thread, NULL);
        printf("worker %u: %s\n", i, worker->result ? "PASS" : "FAIL");
        ok &= worker->result;
        sem_destroy(&worker->release);
        sem_destroy(&worker->ready);
    }

    int main_excluded = sigpending(&pending) == 0 &&
        sigismember(&pending, SIGUSR1) == 0 && delivered == 0;
    printf("main thread excluded: %s\n", main_excluded ? "PASS" : "FAIL");
    return ok && main_excluded ? 0 : 1;
}
