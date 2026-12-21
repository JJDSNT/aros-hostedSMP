/*
 * Host-side fault injection for the hosted secondary's online start (D5).
 * Built as a shared object and preloaded into AROSBootstrap only; nothing
 * in the kernel or the bootstrap knows about it.
 *
 *   cc -shared -fPIC -O2 -o fault-online.so fault-online.c -ldl
 *
 * It interposes read(), which the bootstrap's vCPU worker uses to receive
 * its requests from the boot thread. Reads on threads other than the
 * process's main thread that return data are numbered from 1.
 *
 *   AROS_FI_LOG=1          print each numbered read (thread, fd, time)
 *   AROS_FI_READ=K         delay the K-th such read before returning it
 *   AROS_FI_DELAY_MS=D     by D milliseconds; D < 0 never returns
 *   AROS_FI_CREATE=K       make the K-th thrd_create() fail (thrd_nomem):
 *                          the bootstrap creates one vCPU thread per guest
 *                          CPU in order, so K is guest CPU K
 *
 * The delay holds the worker after the request reached it and before it
 * acts on it: the boot thread sees a secondary that is slow to come
 * online (D finite) or never comes (D < 0).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdatomic.h>
#include <threads.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static ssize_t (*real_read)(int, void *, size_t);
static atomic_uint numbered;

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

ssize_t read(int fd, void *buf, size_t count)
{
    if (!real_read)
        real_read = (ssize_t (*)(int, void *, size_t))dlsym(RTLD_NEXT, "read");
    ssize_t result = real_read(fd, buf, count);
    pid_t tid = (pid_t)syscall(SYS_gettid);
    if (result <= 0 || tid == getpid())
        return result;

    unsigned int index = atomic_fetch_add(&numbered, 1) + 1;
    const char *log = getenv("AROS_FI_LOG");
    const char *target = getenv("AROS_FI_READ");
    if (log && *log == '1')
        fprintf(stderr, "[FI] read %u tid=%d fd=%d bytes=%zd t=%ld ms\n", index, (int)tid, fd, result, now_ms());
    if (target && (unsigned int)atoi(target) == index) {
        const char *delay = getenv("AROS_FI_DELAY_MS");
        long ms = delay ? atol(delay) : -1;
        fprintf(stderr, "[FI] holding read %u for %ld ms\n", index, ms);
        if (ms < 0)
            for (;;)
                pause();
        struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
        while (nanosleep(&ts, &ts) != 0)
            ;
        fprintf(stderr, "[FI] released read %u\n", index);
    }
    return result;
}

static int (*real_create)(thrd_t *, thrd_start_t, void *);
static atomic_uint created;

int thrd_create(thrd_t *thread, thrd_start_t func, void *arg)
{
    if (!real_create)
        real_create = (int (*)(thrd_t *, thrd_start_t, void *))dlsym(RTLD_NEXT, "thrd_create");
    unsigned int index = atomic_fetch_add(&created, 1) + 1;
    const char *target = getenv("AROS_FI_CREATE");
    if (target && (unsigned int)atoi(target) == index) {
        fprintf(stderr, "[FI] failing thrd_create %u\n", index);
        return thrd_nomem;
    }
    return real_create(thread, func, arg);
}
