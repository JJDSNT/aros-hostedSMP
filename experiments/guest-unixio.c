/*
 * D9: unixio.hidd interrupt list against its CPU 0 walker.
 *
 *   guest-unixio expect-cpus N
 *
 * unixio.hidd walks its interrupt list in the SIGIO and SIGALRM handlers,
 * on CPU 0, and calls each node's handler when its descriptor is ready.
 * AddInterrupt and RemInterrupt change the list under Disable(), which on
 * an SMP build keeps out only the caller's CPU.
 *
 * Contract checked: once RemInterrupt() has returned, the node's handler
 * is not called any more (the caller may free the node). On one CPU,
 * Disable() guarantees it. A churn task, pinned to the last CPU, adds and
 * removes nodes on the read end of a host pipe, and marks each node dead
 * right after RemInterrupt() returns. A pump task on CPU 0 writes and
 * reads back one byte at a time, so the host raises SIGIO (on Linux the
 * list is walked only on SIGIO) while the pipe is readable. A handler
 * call on a dead node is a violation. Four permanent nodes make each
 * walk longer. The pipe is made through hostlib, so the program needs a
 * UNIX-hosted guest.
 */
#include <dos/dos.h>
#include <exec/memory.h>
#include <hidd/unixio.h>
#include <oop/oop.h>
#include <proto/dos.h>
#include <proto/hostlib.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/oop.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;
APTR HostLibBase;
static int (*host_pipe)(int *);
static long (*host_write)(int, const void *, unsigned long);
static long (*host_read)(int, void *, unsigned long);
static int (*host_fcntl)(int, int, ...);
static int pipe_fd[2];
static unsigned int pumped;
struct Library *OOPBase;

enum { RING = 32, PERMANENT = 4, LIVE = 0x4c495645, DEAD = 0x44454144 };

struct node {
    struct uioInterrupt irq;
    volatile ULONG magic;
};

static OOP_Object *unixio;
static unsigned int cpus;
static unsigned int calls, late, rounds, stop, done, wrong_cpu;
static struct Task *parent;
static ULONG done_signal;
static int devnull_fd;
static struct node *ring;

static void handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    struct node *n = data;
    if (n->magic == DEAD)
        __atomic_add_fetch(&late, 1, __ATOMIC_RELAXED);
    else
        __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
}

static void churn(unsigned int cpu, unsigned int unused)
{
    (void)unused;
    for (unsigned int i = 0; !__atomic_load_n(&stop, __ATOMIC_ACQUIRE); i++) {
        struct node *n = &ring[i % RING];
        n->magic = LIVE;
        n->irq.fd = devnull_fd;
        n->irq.mode = vHidd_UnixIO_Read;
        n->irq.handler = handler;
        n->irq.handlerData = n;
        Hidd_UnixIO_AddInterrupt(unixio, &n->irq);
        for (unsigned int s = 0; s < (i % 64) * 50; s++)
            asm volatile("pause" ::: "memory");
        Hidd_UnixIO_RemInterrupt(unixio, &n->irq);
        n->magic = DEAD;
        rounds++;
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            wrong_cpu++;
    }
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

/* Each write to the pipe makes the host raise SIGIO for its read end. */
static void pump(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    char byte = 0;
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        /* The byte stays readable for a while, so the walk finds it. */
        Disable();
        if (host_write(pipe_fd[1], &byte, 1) == 1)
            pumped++;
        Enable();
        for (unsigned int s = 0; s < 2000; s++)
            asm volatile("pause" ::: "memory");
        Disable();
        host_read(pipe_fd[0], &byte, 1);
        Enable();
    }
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu)
{
    void *mask = NULL;
    if (cpus > 1 && (mask = KrnAllocCPUMask())) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, 0 },
        { TASKTAG_ARG1, cpu }, { TASKTAG_ARG2, 0 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

int main(int argc, char **argv)
{
    unsigned int expected = 0, failures = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    OOPBase = OpenLibrary((CONST_STRPTR)"oop.library", 0);
    unixio = OOPBase ? OOP_NewObject(NULL, (CONST_STRPTR)CLID_Hidd_UnixIO, NULL) : NULL;
    if (!KernelBase || !unixio) {
        puts("SKIP: unixio.hidd not available (not a UNIX-hosted guest)");
        puts("unixio: failures=0");
        return RETURN_OK;
    }
    cpus = KrnGetCPUCount();
    printf("unixio: cpus=%u expected=%u\n", cpus, expected);
    if (expected && cpus != expected) {
        puts("FAIL: online CPU count is not the expected one");
        failures++;
    }
    HostLibBase = OpenResource((CONST_STRPTR)"hostlib.resource");
    void *libc = HostLibBase ? HostLib_Open("libc.so.6", NULL) : NULL;
    if (libc) {
        host_pipe = HostLib_GetPointer(libc, "pipe", NULL);
        host_write = HostLib_GetPointer(libc, "write", NULL);
        host_read = HostLib_GetPointer(libc, "read", NULL);
        host_fcntl = HostLib_GetPointer(libc, "fcntl", NULL);
    }
    ring = AllocMem(sizeof(struct node) * (RING + PERMANENT), MEMF_PUBLIC | MEMF_CLEAR);
    if (!host_pipe || !host_write || !host_read || !host_fcntl || !ring || host_pipe(pipe_fd)) {
        puts("FAIL: setup (host pipe)");
        return RETURN_FAIL;
    }
    /* Non-blocking both ends: the pump never waits in the host. */
    for (int e = 0; e < 2; e++)
        host_fcntl(pipe_fd[e], 4 /* F_SETFL */, 04000 /* O_NONBLOCK */);
    devnull_fd = pipe_fd[0];
    struct node *perm = ring + RING;
    for (unsigned int i = 0; i < PERMANENT; i++) {
        perm[i].magic = LIVE;
        perm[i].irq.fd = devnull_fd;
        perm[i].irq.mode = vHidd_UnixIO_Read;
        perm[i].irq.handler = handler;
        perm[i].irq.handlerData = &perm[i];
        Hidd_UnixIO_AddInterrupt(unixio, &perm[i].irq);
    }

    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    unsigned int cpu = cpus > 1 ? 1 : 0;
    struct Task *t = start("unixio churn", churn, cpu);
    struct Task *pt = start("unixio pump", pump, 0);
    Delay(500);
    __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
    for (unsigned int tick = 0; t && pt && tick < 500 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; tick++)
        Delay(1);
    BOOL finished = t && pt && __atomic_load_n(&done, __ATOMIC_ACQUIRE) == 2;
    for (unsigned int tick = 0; finished && tick < 100 && (t->tc_State != TS_WAIT || pt->tc_State != TS_WAIT); tick++)
        Delay(1);
    if (t)
        RemTask(t);
    if (pt)
        RemTask(pt);
    for (unsigned int i = 0; i < PERMANENT; i++)
        Hidd_UnixIO_RemInterrupt(unixio, &perm[i].irq);

    printf("unixio: churn cpu=%u rounds=%u pumped=%u handler_calls=%u calls_after_remove=%u wrong_cpu=%u\n",
           cpu, rounds, pumped, calls, late, wrong_cpu);
    BOOL ok = finished && rounds > 0 && calls > 0 && !late && !wrong_cpu;
    printf("%s: no unixio handler call after RemInterrupt() returned\n", ok ? "PASS" : "FAIL");
    failures += !ok;
    FreeSignal(bit);
    printf("unixio: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
