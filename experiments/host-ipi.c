#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define ENDPOINT_CLOSED (UINT_MAX ^ (UINT_MAX >> 1))

struct endpoint {
    pthread_t target;
    sem_t drain;
    atomic_uint senders;
    atomic_uint pending;
    unsigned int drained;
    int coalesced;
};

struct sender {
    struct endpoint *endpoint;
    sem_t leased;
    sem_t release;
    unsigned int bits;
    int result;
};

static int wait_for(sem_t *event)
{
    int result;
    do {
        result = sem_wait(event);
    } while (result < 0 && errno == EINTR);
    return result;
}

/* The close bit and the in-flight count share one atomic word. */
static int acquire_sender(struct endpoint *endpoint)
{
    unsigned int state = atomic_load_explicit(&endpoint->senders, memory_order_relaxed);
    while (!(state & ENDPOINT_CLOSED) && state < ENDPOINT_CLOSED - 1) {
        if (atomic_compare_exchange_weak_explicit(&endpoint->senders, &state, state + 1,
                                                   memory_order_acquire, memory_order_relaxed))
            return 1;
    }
    return 0;
}

static int send_acquired(struct endpoint *endpoint, unsigned int bits)
{
    atomic_fetch_or_explicit(&endpoint->pending, bits, memory_order_release);
    int result = pthread_kill(endpoint->target, SIGUSR1);
    atomic_fetch_sub_explicit(&endpoint->senders, 1, memory_order_release);
    return result;
}

static int send_request(struct endpoint *endpoint, unsigned int bits)
{
    return acquire_sender(endpoint) ? send_acquired(endpoint, bits) : ECANCELED;
}

static void *send_second(void *arg)
{
    struct sender *sender = arg;
    int acquired = acquire_sender(sender->endpoint);
    sem_post(&sender->leased);
    if (acquired && wait_for(&sender->release) == 0)
        sender->result = send_acquired(sender->endpoint, sender->bits);
    else if (acquired)
        atomic_fetch_sub_explicit(&sender->endpoint->senders, 1, memory_order_release);
    return NULL;
}

static void *receive_requests(void *arg)
{
    struct endpoint *endpoint = arg;
    sigset_t mask, remaining;
    int signal_received;
    if (wait_for(&endpoint->drain) != 0)
        return NULL;

    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (sigwait(&mask, &signal_received) != 0 || signal_received != SIGUSR1)
        return NULL;

    endpoint->drained = atomic_exchange_explicit(&endpoint->pending, 0, memory_order_acq_rel);
    endpoint->coalesced = sigpending(&remaining) == 0 &&
        sigismember(&remaining, SIGUSR1) == 0;
    return NULL;
}

int main(int argc, char **argv)
{
    int drop_request = argc == 2 && strcmp(argv[1], "--drop-request") == 0;
    if (argc != 1 && !drop_request)
        return 2;

    struct endpoint endpoint = { 0 };
    struct sender sender = {
        .endpoint = &endpoint, .bits = drop_request ? 0 : 2, .result = ECANCELED
    };
    atomic_init(&endpoint.senders, 0);
    atomic_init(&endpoint.pending, 0);
    if (!atomic_is_lock_free(&endpoint.senders) || !atomic_is_lock_free(&endpoint.pending))
        return 2;
    sigset_t mask, remaining;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (pthread_sigmask(SIG_BLOCK, &mask, NULL) != 0 ||
        sem_init(&endpoint.drain, 0, 0) != 0)
        return 2;
    if (sem_init(&sender.leased, 0, 0) != 0) {
        sem_destroy(&endpoint.drain);
        return 2;
    }
    if (sem_init(&sender.release, 0, 0) != 0) {
        sem_destroy(&sender.leased);
        sem_destroy(&endpoint.drain);
        return 2;
    }
    if (pthread_create(&endpoint.target, NULL, receive_requests, &endpoint) != 0) {
        sem_destroy(&sender.release);
        sem_destroy(&sender.leased);
        sem_destroy(&endpoint.drain);
        return 2;
    }

    /* Hold the second sender after acquiring the endpoint, across close. */
    pthread_t producer;
    int started = pthread_create(&producer, NULL, send_second, &sender) == 0;
    int sent = send_request(&endpoint, 1) == 0;
    if (started && wait_for(&sender.leased) != 0)
        return 2;

    unsigned int outstanding = atomic_fetch_or_explicit(&endpoint.senders, ENDPOINT_CLOSED,
                                                         memory_order_acq_rel);
    int rejected_before_join = send_request(&endpoint, 4) == ECANCELED;
    sem_post(&sender.release);
    while (atomic_load_explicit(&endpoint.senders, memory_order_acquire) != ENDPOINT_CLOSED)
        sched_yield();

    /* Drain already accepted work before allowing the target to exit. */
    sem_post(&endpoint.drain);
    if (pthread_join(endpoint.target, NULL) != 0)
        return 2;
    if (started && pthread_join(producer, NULL) != 0)
        return 2;
    int rejected_after_join = send_request(&endpoint, 4) == ECANCELED;
    int main_excluded = sigpending(&remaining) == 0 && sigismember(&remaining, SIGUSR1) == 0;

    sem_destroy(&endpoint.drain);
    sem_destroy(&sender.leased);
    sem_destroy(&sender.release);
    printf("in-flight at close=%u, pending=%u, coalesced=%d, late rejected before/after join=%d/%d, main excluded=%d\n",
           outstanding, endpoint.drained, endpoint.coalesced,
           rejected_before_join, rejected_after_join, main_excluded);
    if (!started || !sent || sender.result != 0)
        return 2;
    return outstanding == 1 && endpoint.drained == 3 && endpoint.coalesced &&
        rejected_before_join && rejected_after_join && main_excluded ? 0 : 1;
}
