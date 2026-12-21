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
 *
 * Second phase, two CPUs only: liveness of a handler that waits for the
 * other CPU. Signal() from a handler queues a call to the CPU that owns
 * the task, and waits for a free call entry when all of its CPU's
 * entries are still queued there. A "storm" handler signals 80 distinct
 * (task, bit) pairs on tasks of CPU 1, more than one CPU's entries, while
 * a task on CPU 1 adds and removes a node inside Disable(), where CPU 1
 * takes no calls. The storm can only finish once CPU 1 leaves Disable();
 * if adding or removing a node waits for the storm, neither ever does and
 * the guest stops here (the harness timeout is the failure).
 *
 * Third phase, any CPU count: a handler that removes interrupts. On one
 * CPU the original walk allowed a handler to remove its own node and any
 * other (the next one before itself). A task on the last CPU adds nodes A, B, C in that order and arms
 * A, whose handler removes A and B. Neither may be called again, the walk
 * must go on to C, and a removal that waits for its own caller stops the
 * guest (again, the harness timeout is the failure).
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

enum { RECEIVERS = 5, STORM_BITS = 16 };
static struct Task *receivers[RECEIVERS];
static unsigned int storm_armed, storm_started, storm_signals, blocker_ready, blocker_rounds, blocker_saw_storm;
static struct node storm_node, blocker_node;

static void storm_handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    (void)data;
    if (!__atomic_exchange_n(&storm_armed, 0, __ATOMIC_ACQ_REL))
        return;
    __atomic_store_n(&storm_started, 1, __ATOMIC_RELEASE);
    for (unsigned int r = 0; r < RECEIVERS; r++)
        for (unsigned int b = 0; b < STORM_BITS; b++) {
            Signal(receivers[r], 1UL << (16 + b));
            __atomic_add_fetch(&storm_signals, 1, __ATOMIC_RELEASE);
        }
}

static void receiver(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    Wait(SIGBREAKF_CTRL_C);
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

/* On CPU 1: adds and removes a node inside one Disable() for the storm. */
static void blocker(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    unsigned long long guard = 0;
    Disable();
    __atomic_store_n(&blocker_ready, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&storm_started, __ATOMIC_ACQUIRE) && ++guard < 400000000ULL)
        asm volatile("pause" ::: "memory");
    blocker_saw_storm = __atomic_load_n(&storm_started, __ATOMIC_ACQUIRE);
    for (unsigned int i = 0; i < 20000; i++) {
        Hidd_UnixIO_AddInterrupt(unixio, &blocker_node.irq);
        Hidd_UnixIO_RemInterrupt(unixio, &blocker_node.irq);
        blocker_rounds++;
    }
    Enable();
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

static void storm_pump(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    char byte = 0;
    while (!__atomic_load_n(&blocker_ready, __ATOMIC_ACQUIRE))
        asm volatile("pause" ::: "memory");
    __atomic_store_n(&storm_armed, 1, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&storm_started, __ATOMIC_ACQUIRE) && !__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
        Disable();
        host_write(pipe_fd[1], &byte, 1);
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

static void handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    struct node *n = data;
    /* A handler that takes a while widens the window for a removal */
    for (unsigned int s = 0; s < 200; s++)
        asm volatile("pause" ::: "memory");
    if (n->magic == DEAD)
        __atomic_add_fetch(&late, 1, __ATOMIC_RELAXED);
    else
        __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
}

static struct node self_node[3];
static unsigned int self_armed, self_fired, self_rounds, self_after, self_timeouts;
static unsigned int self_pump, self_last_called, self_same_walk, self_phase_c;

/* A: removes itself and the node after it, once per arming. */
static void self_handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    (void)data;
    if (__atomic_load_n(&self_fired, __ATOMIC_ACQUIRE))
        self_after++;
    if (!__atomic_exchange_n(&self_armed, 0, __ATOMIC_ACQ_REL))
        return;
    /* The one-CPU walk reads the successor of the node it called after the
     * handler, so there a node removed after its caller is still called
     * (as it always was): the reverse order is checked on SMP only. */
    unsigned int first = cpus > 1 && (self_rounds & 1) ? 0 : 1;
    Hidd_UnixIO_RemInterrupt(unixio, &self_node[first].irq);
    Hidd_UnixIO_RemInterrupt(unixio, &self_node[!first].irq);
    self_pump = pumped;
    self_phase_c = 1;
    __atomic_store_n(&self_fired, 1, __ATOMIC_RELEASE);
}

/* B: must not be called once A has removed it. */
static void victim_handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    (void)data;
    if (__atomic_load_n(&self_fired, __ATOMIC_ACQUIRE))
        self_after++;
}

/* C: the walk that called A should reach it, before the next pumped byte. */
static void last_handler(int fd, int mode, void *data)
{
    (void)fd;
    (void)mode;
    (void)data;
    if (!self_phase_c)
        return;
    self_phase_c = 0;
    if (self_pump == pumped)
        self_same_walk++;
    __atomic_store_n(&self_last_called, 1, __ATOMIC_RELEASE);
}

static void self_churn(unsigned int cpu, unsigned int unused)
{
    static void (*const handlers[3])(int, int, void *) = { self_handler, victim_handler, last_handler };
    (void)cpu;
    (void)unused;
    while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE) && !self_timeouts) {
        __atomic_store_n(&self_fired, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&self_last_called, 0, __ATOMIC_RELEASE);
        for (unsigned int i = 0; i < 3; i++) {
            self_node[i].irq.fd = devnull_fd;
            self_node[i].irq.mode = vHidd_UnixIO_Read;
            self_node[i].irq.handler = (APTR)handlers[i];
            self_node[i].irq.handlerData = &self_node[i];
            Hidd_UnixIO_AddInterrupt(unixio, &self_node[i].irq);
        }
        __atomic_store_n(&self_armed, 1, __ATOMIC_RELEASE);
        unsigned long long guard = 0;
        while (!__atomic_load_n(&self_last_called, __ATOMIC_ACQUIRE) &&
               !__atomic_load_n(&stop, __ATOMIC_ACQUIRE) && ++guard < 200000000ULL)
            asm volatile("pause" ::: "memory");
        if (__atomic_load_n(&self_last_called, __ATOMIC_ACQUIRE))
            self_rounds++;
        else if (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
            self_timeouts++;    /* not the round that the end cut short */
        Hidd_UnixIO_RemInterrupt(unixio, &self_node[2].irq);
        /* Not fired: A and B are still listed */
        if (__atomic_exchange_n(&self_armed, 0, __ATOMIC_ACQ_REL)) {
            Hidd_UnixIO_RemInterrupt(unixio, &self_node[0].irq);
            Hidd_UnixIO_RemInterrupt(unixio, &self_node[1].irq);
        }
    }
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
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

    if (cpus > 1) {
        Disable();
        host_read(pipe_fd[0], &(char){0}, 1);
        Enable();
        __atomic_store_n(&stop, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&done, 0, __ATOMIC_RELEASE);
        storm_node.magic = LIVE;
        storm_node.irq.fd = devnull_fd;
        storm_node.irq.mode = vHidd_UnixIO_Read;
        storm_node.irq.handler = storm_handler;
        storm_node.irq.handlerData = &storm_node;
        blocker_node.irq = storm_node.irq;
        blocker_node.irq.handler = handler;
        blocker_node.irq.handlerData = &blocker_node;
        blocker_node.magic = LIVE;
        for (unsigned int r = 0; r < RECEIVERS; r++)
            receivers[r] = start("unixio receiver", receiver, 1);
        Delay(5);
        Hidd_UnixIO_AddInterrupt(unixio, &storm_node.irq);
        struct Task *bt = start("unixio blocker", blocker, 1);
        struct Task *sp = start("unixio storm pump", storm_pump, 0);
        for (unsigned int tick = 0; bt && sp && tick < 500 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; tick++)
            Delay(1);
        __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
        BOOL storm_done = bt && sp && __atomic_load_n(&done, __ATOMIC_ACQUIRE) >= 2;
        for (unsigned int tick = 0; tick < 100 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; tick++)
            Delay(1);
        Hidd_UnixIO_RemInterrupt(unixio, &storm_node.irq);
        for (unsigned int r = 0; r < RECEIVERS; r++)
            if (receivers[r])
                Signal(receivers[r], SIGBREAKF_CTRL_C);
        for (unsigned int tick = 0; tick < 100 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2 + RECEIVERS; tick++)
            Delay(1);
        Delay(2);
        if (bt)
            RemTask(bt);
        if (sp)
            RemTask(sp);
        for (unsigned int r = 0; r < RECEIVERS; r++)
            if (receivers[r])
                RemTask(receivers[r]);
        printf("unixio: storm signals=%u/%u blocker_rounds=%u blocker_saw_storm=%u\n",
               storm_signals, RECEIVERS * STORM_BITS, blocker_rounds, blocker_saw_storm);
        ok = storm_done && storm_signals == RECEIVERS * STORM_BITS && blocker_rounds == 20000 && blocker_saw_storm;
        printf("%s: a handler that waits for CPU 1 and a CPU 1 caller inside Disable() both finish\n", ok ? "PASS" : "FAIL");
        failures += !ok;
    }

    Disable();
    host_read(pipe_fd[0], &(char){0}, 1);
    Enable();
    __atomic_store_n(&stop, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&done, 0, __ATOMIC_RELEASE);
    puts("unixio: handler removal phase starts");
    fflush(stdout);
    struct Task *st = start("unixio self churn", self_churn, cpu);
    struct Task *sp3 = start("unixio pump", pump, 0);
    Delay(250);
    __atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
    for (unsigned int tick = 0; st && sp3 && tick < 500 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; tick++)
        Delay(1);
    finished = st && sp3 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) == 2;
    Delay(2);
    if (st)
        RemTask(st);
    if (sp3)
        RemTask(sp3);
    printf("unixio: handler removal rounds=%u same_walk=%u calls_after_remove=%u timeouts=%u\n",
           self_rounds, self_same_walk, self_after, self_timeouts);
    /* The pump may take the byte back while a walk is on: not every round
     * reaches C in A's walk, but a walk cut short at A never does. */
    ok = finished && self_rounds > 0 && self_same_walk > self_rounds / 2 && !self_after && !self_timeouts;
    printf("%s: a handler removes itself and the next node, and the walk goes on\n", ok ? "PASS" : "FAIL");
    failures += !ok;
    FreeSignal(bit);
    printf("unixio: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
