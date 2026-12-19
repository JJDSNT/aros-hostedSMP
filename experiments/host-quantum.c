#define _GNU_SOURCE

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct sample {
    int signal;
    int wall_clock;
    int idle_tick;
    int busy_tick;
    int complete;
};

static int64_t cpu_time(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) != 0)
        return -1;
    return (int64_t)time.tv_sec * INT64_C(1000000000) + time.tv_nsec;
}

static int wait_for_tick(const sigset_t *mask, const struct timespec *timeout,
                         const struct sample *sample)
{
    siginfo_t info;
    int signal = sigtimedwait(mask, &info, timeout);
    if (signal == sample->signal && info.si_code == SI_TIMER &&
        info.si_value.sival_ptr == sample)
        return 1;
    return signal < 0 && errno == EAGAIN ? 0 : -1;
}

static void *measure(void *arg)
{
    struct sample *sample = arg;
    struct sigevent event = {
        .sigev_notify = SIGEV_THREAD_ID,
        .sigev_signo = sample->signal,
        .sigev_value.sival_ptr = sample,
        ._sigev_un._tid = gettid(),
    };
    clockid_t clock = sample->wall_clock ? CLOCK_MONOTONIC : CLOCK_THREAD_CPUTIME_ID;
    const struct itimerspec quantum = { .it_value = { .tv_nsec = 5000000 } };
    const struct timespec idle = { .tv_nsec = 30000000 };
    const struct timespec poll = { 0 };
    sigset_t mask;
    timer_t timer;

    sigemptyset(&mask);
    sigaddset(&mask, sample->signal);
    if (timer_create(clock, &event, &timer) != 0)
        return NULL;

    if (timer_settime(timer, 0, &quantum, NULL) == 0)
        sample->idle_tick = wait_for_tick(&mask, &idle, sample);

    if (sample->idle_tick == 0) {
        int64_t start = cpu_time();
        int64_t now = start;
        while (start >= 0 && now >= 0 && now - start < 15000000)
            now = cpu_time();

        if (now >= 0)
            sample->busy_tick = wait_for_tick(&mask, &poll, sample);
    }

    sample->complete = timer_delete(timer) == 0 && sample->idle_tick >= 0;
    return NULL;
}

int main(int argc, char **argv)
{
    int wall_clock = argc == 2 && strcmp(argv[1], "--wall-clock") == 0;
    if (argc != 1 && !wall_clock)
        return 2;

    int signal = SIGRTMIN + 2;
    if (signal > SIGRTMAX)
        return 2;
    sigset_t mask, remaining;
    sigemptyset(&mask);
    sigaddset(&mask, signal);
    if (pthread_sigmask(SIG_BLOCK, &mask, NULL) != 0)
        return 2;

    pthread_t workers[2];
    struct sample samples[] = {
        { .signal = signal, .wall_clock = wall_clock, .idle_tick = -1 },
        { .signal = signal, .wall_clock = wall_clock, .idle_tick = -1 },
    };

    unsigned int started = 0;
    for (; started < 2; started++)
        if (pthread_create(&workers[started], NULL, measure, &samples[started]) != 0)
            break;
    int passed = 1;
    for (unsigned int i = 0; i < started; i++) {
        if (pthread_join(workers[i], NULL) != 0 || !samples[i].complete)
            return 2;
        printf("worker %u: idle=%d busy=%d\n", i, samples[i].idle_tick, samples[i].busy_tick);
        passed &= samples[i].idle_tick == 0 && samples[i].busy_tick == 1;
    }
    if (started != 2 || sigpending(&remaining) != 0)
        return 2;
    int main_excluded = sigismember(&remaining, signal) == 0;
    printf("main excluded=%d\n", main_excluded);
    return passed && main_excluded ? 0 : 1;
}
