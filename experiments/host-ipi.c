#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

struct endpoint {
    pthread_t target;
    pthread_mutex_t lock;
    sem_t drain;
    atomic_uint pending;
    int online;
    unsigned int drained;
    int coalesced;
};

struct sender {
    struct endpoint *endpoint;
    unsigned int bits;
    int result;
};

/* Called in ordinary thread context. No sender can acquire a target after close. */
static int send_request(struct endpoint *endpoint, unsigned int bits)
{
    pthread_mutex_lock(&endpoint->lock);
    int result = ECANCELED;
    if (endpoint->online) {
        atomic_fetch_or_explicit(&endpoint->pending, bits, memory_order_release);
        result = pthread_kill(endpoint->target, SIGUSR1);
    }
    pthread_mutex_unlock(&endpoint->lock);
    return result;
}

static void *send_second(void *arg)
{
    struct sender *sender = arg;
    sender->result = send_request(sender->endpoint, sender->bits);
    return NULL;
}

static void *receive_requests(void *arg)
{
    struct endpoint *endpoint = arg;
    sigset_t mask, remaining;
    int signal_received;
    int result;

    do {
        result = sem_wait(&endpoint->drain);
    } while (result < 0 && errno == EINTR);
    if (result != 0)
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

    struct endpoint endpoint = { .lock = PTHREAD_MUTEX_INITIALIZER };
    atomic_init(&endpoint.pending, 0);
    sigset_t mask, remaining;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (pthread_sigmask(SIG_BLOCK, &mask, NULL) != 0 ||
        sem_init(&endpoint.drain, 0, 0) != 0)
        return 2;
    if (pthread_create(&endpoint.target, NULL, receive_requests, &endpoint) != 0) {
        sem_destroy(&endpoint.drain);
        pthread_mutex_destroy(&endpoint.lock);
        return 2;
    }
    endpoint.online = 1;

    /* Queue both sends while the target still has the signal blocked. */
    struct sender sender = { .endpoint = &endpoint, .bits = drop_request ? 0 : 2 };
    pthread_t producer;
    int started = pthread_create(&producer, NULL, send_second, &sender) == 0;
    int sent = send_request(&endpoint, 1) == 0;
    if (started && pthread_join(producer, NULL) != 0)
        return 2;

    pthread_mutex_lock(&endpoint.lock);
    endpoint.online = 0;
    pthread_mutex_unlock(&endpoint.lock);
    int rejected_before_join = send_request(&endpoint, 4) == ECANCELED;
    sem_post(&endpoint.drain);
    if (pthread_join(endpoint.target, NULL) != 0)
        return 2;
    int rejected_after_join = send_request(&endpoint, 4) == ECANCELED;
    int main_excluded = sigpending(&remaining) == 0 && sigismember(&remaining, SIGUSR1) == 0;

    sem_destroy(&endpoint.drain);
    pthread_mutex_destroy(&endpoint.lock);
    printf("pending=%u, coalesced=%d, late rejected before/after join=%d/%d, main excluded=%d\n",
           endpoint.drained, endpoint.coalesced, rejected_before_join, rejected_after_join, main_excluded);
    if (!started || !sent || sender.result != 0)
        return 2;
    return endpoint.drained == 3 && endpoint.coalesced &&
        rejected_before_join && rejected_after_join && main_excluded ? 0 : 1;
}
