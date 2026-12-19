#define _POSIX_C_SOURCE 200809L

#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const int64_t work_ns = INT64_C(25000000);

static int64_t read_ns(clockid_t clock)
{
    struct timespec now;
    if (clock_gettime(clock, &now) != 0)
        return -1;
    return (int64_t)now.tv_sec * INT64_C(1000000000) + now.tv_nsec;
}

static void *consume_cpu(void *arg)
{
    int64_t *used = arg;
    int64_t start = read_ns(CLOCK_THREAD_CPUTIME_ID);
    if (start < 0)
        return NULL;
    for (;;) {
        int64_t now = read_ns(CLOCK_THREAD_CPUTIME_ID);
        if (now < 0)
            return NULL;
        if (now - start >= work_ns) {
            *used = now - start;
            return NULL;
        }
    }
}

int main(int argc, char **argv)
{
    int use_process = argc == 2 && strcmp(argv[1], "--process-clock") == 0;
    if (argc != 1 && !use_process)
        return 2;

    clockid_t clock = use_process ? CLOCK_PROCESS_CPUTIME_ID : CLOCK_THREAD_CPUTIME_ID;
    pthread_t worker;
    int64_t worker_ns = -1;
    int64_t process_start = read_ns(CLOCK_PROCESS_CPUTIME_ID);
    int64_t idle_start = read_ns(clock);
    if (process_start < 0 || idle_start < 0 ||
        pthread_create(&worker, NULL, consume_cpu, &worker_ns) != 0)
        return 2;
    if (pthread_join(worker, NULL) != 0)
        return 2;
    int64_t idle_end = read_ns(clock);
    int64_t process_end = read_ns(CLOCK_PROCESS_CPUTIME_ID);
    if (idle_end < idle_start || process_end < process_start || worker_ns < work_ns)
        return 2;

    int64_t idle_ns = idle_end - idle_start;
    int64_t process_ns = process_end - process_start;
    printf("worker=%" PRId64 " ns, observer=%" PRId64 " ns, process=%" PRId64 " ns\n",
           worker_ns, idle_ns, process_ns);
    return process_ns >= worker_ns && idle_ns < worker_ns ? 0 : 1;
}
