#define _GNU_SOURCE

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Thread_local unsigned int cpu_number;

enum startup_state {
    STARTUP_ERROR,
    STARTUP_ROLLBACK,
    STARTUP_ONLINE,
};

struct worker {
    sem_t ready;
    sem_t stop;
    int inject_failure;
    enum startup_state state;
    int stack_released;
};

static int wait_for(sem_t *event)
{
    int result;
    do {
        result = sem_wait(event);
    } while (result < 0 && errno == EINTR);
    return result;
}

static void *run_worker(void *arg)
{
    struct worker *worker = arg;
    stack_t stack = { .ss_size = SIGSTKSZ };
    stack.ss_sp = malloc(stack.ss_size);
    if (!stack.ss_sp || sigaltstack(&stack, NULL) != 0) {
        free(stack.ss_sp);
        sem_post(&worker->ready);
        return NULL;
    }

    cpu_number = 1;
    worker->state = worker->inject_failure ? STARTUP_ROLLBACK : STARTUP_ONLINE;
    sem_post(&worker->ready);

    int parked = worker->inject_failure || wait_for(&worker->stop) == 0;
    stack_t disabled = { .ss_flags = SS_DISABLE };
    stack_t current;
    if (sigaltstack(&disabled, NULL) == 0) {
        free(stack.ss_sp);
        worker->stack_released = parked && cpu_number == 1 &&
            sigaltstack(NULL, &current) == 0 && (current.ss_flags & SS_DISABLE);
    }
    return NULL;
}

int main(int argc, char **argv)
{
    struct worker worker = {
        .inject_failure = argc == 2 && strcmp(argv[1], "--fail-startup") == 0,
    };
    if (argc != 1 && !worker.inject_failure)
        return 2;

    if (sem_init(&worker.ready, 0, 0) != 0)
        return 2;
    if (sem_init(&worker.stop, 0, 0) != 0) {
        sem_destroy(&worker.ready);
        return 2;
    }

    pthread_t thread;
    int passed = 0;
    if (pthread_create(&thread, NULL, run_worker, &worker) == 0) {
        int ready = wait_for(&worker.ready) == 0;
        enum startup_state expected = worker.inject_failure ?
            STARTUP_ROLLBACK : STARTUP_ONLINE;
        int startup_ok = ready && worker.state == expected && cpu_number == 0;
        int stop_ok = sem_post(&worker.stop) == 0;
        if (pthread_join(thread, NULL) != 0)
            return 2;
        passed = startup_ok && stop_ok && worker.stack_released;
    }

    sem_destroy(&worker.stop);
    sem_destroy(&worker.ready);
    printf("%s: %s\n", worker.inject_failure ? "startup rollback" : "online and stop",
           passed ? "PASS" : "FAIL");
    return passed ? 0 : 1;
}
