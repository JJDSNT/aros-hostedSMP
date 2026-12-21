/*
 * D10: tap.device and eth.device request lists against tasks on two CPUs.
 *
 *   guest-tap expect-cpus N [dev tap.device|eth.device]
 *
 * Needs a guest run with a private network (net-flood.sh): frames of type
 * 0x88B5 keep arriving on unit 0. The drivers keep their lists (pending
 * reads, openers, type trackers) under Disable() only, and their I/O task
 * walks them with no lock at all, which on one CPU is safe because it runs
 * at priority 50. On two CPUs neither keeps the other CPU out.
 *
 * Phase 1: one reader task per CPU shares one opener. Each posts a CMD_READ
 * of type 0x88B5 (one request in four is a broadcast write instead) and,
 * every other time, aborts it at once. Every request
 * must come back exactly once: an extra reply on the reader's port is a
 * double reply, and one that does not come back within 2 s is lost.
 * Phase 2: as phase 1, while a task on the last CPU opens a second opener,
 * posts and aborts a read on it and closes it again, over and over (the I/O
 * task walks the openers), and also tracks and untracks the packet type
 * (the I/O task counts into the tracker).
 * A crash or hang of the guest is a failure (harness timeout).
 */
#include <devices/sana2.h>
#include <dos/dos.h>
#include <exec/errors.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;

enum { TYPE = 0x88B5, BUF = 2048 };

static const char *devname = "DEVS:Networks/tap.device";
static unsigned int cpus;
static struct Task *parent;
static ULONG done_signal;
static volatile unsigned int stop, done;
static struct IOSana2Req *base_req;

struct stats {
    unsigned int posted, received, aborted, other_error, doubles, lost, bad_length, wrong_cpu, written;
};
static struct stats st[2];
static unsigned int churn_rounds, churn_open_fail, track_rounds;

static BOOL copy_to(APTR to, APTR from, ULONG n)
{
    if (n > BUF)
        return FALSE;
    CopyMem(from, to, n);
    return TRUE;
}

static BOOL copy_from(APTR to, APTR from, ULONG n)
{
    CopyMem(from, to, n);
    return TRUE;
}

static struct TagItem buffer_tags[] = {
    { S2_CopyToBuff, (IPTR)copy_to },
    { S2_CopyFromBuff, (IPTR)copy_from },
    { TAG_DONE, 0 },
};

static inline UQUAD rdtsc(void)
{
    unsigned int lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((UQUAD)hi << 32) | lo;
}

static void finish(void)
{
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    Signal(parent, done_signal);
    Wait(0);
}

/* Wait for a request to come back, for at most about 2 s */
static BOOL wait_back(struct IOSana2Req *req)
{
    for (unsigned int t = 0; t < 100; t++) {
        if (CheckIO((struct IORequest *)req)) {
            WaitIO((struct IORequest *)req);
            return TRUE;
        }
        if (t < 20) {
            for (unsigned int s = 0; s < 20000; s++)
                asm volatile("pause" ::: "memory");
        } else {
            Delay(1);
        }
    }
    return FALSE;
}

static struct IOSana2Req *clone_req(struct MsgPort *port)
{
    struct IOSana2Req *req = (struct IOSana2Req *)CreateIORequest(port, sizeof(struct IOSana2Req));
    if (req) {
        req->ios2_Req.io_Device = base_req->ios2_Req.io_Device;
        req->ios2_Req.io_Unit = base_req->ios2_Req.io_Unit;
        req->ios2_BufferManagement = base_req->ios2_BufferManagement;
    }
    return req;
}

static void reader(unsigned int cpu, unsigned int slot)
{
    struct stats *s = &st[slot];
    struct MsgPort *port = CreateMsgPort();
    UBYTE *buf = AllocMem(BUF, MEMF_PUBLIC | MEMF_CLEAR);
    struct IOSana2Req *req = port ? clone_req(port) : NULL;
    for (unsigned int i = 0; req && buf && !stop; i++) {
        /* one request in four is a broadcast write of the same type */
        BOOL write = (i & 3) == 3;
        req->ios2_Req.io_Command = write ? S2_BROADCAST : CMD_READ;
        req->ios2_Req.io_Flags = 0;
        req->ios2_PacketType = TYPE;
        req->ios2_Data = buf;
        req->ios2_DataLength = write ? 64 : 0;
        SendIO((struct IORequest *)req);
        s->posted++;
        if (i & 1) {
            for (unsigned int p = 0; p < (i * 13) % 300; p++)
                asm volatile("pause" ::: "memory");
            AbortIO((struct IORequest *)req);
        }
        if (!wait_back(req)) {
            /* Leave it to the driver; a later reply goes to this port */
            s->lost++;
            req = clone_req(port);
            continue;
        }
        if (req->ios2_Req.io_Error == 0 && write) {
            s->written++;
        } else if (req->ios2_Req.io_Error == 0) {
            s->received++;
            if (req->ios2_DataLength != 64)
                s->bad_length++;
        } else if (req->ios2_Req.io_Error == IOERR_ABORTED) {
            s->aborted++;
        } else {
            s->other_error++;
        }
        /* Nothing else may be on the port: a second reply is a double one */
        struct Message *extra;
        while ((extra = GetMsg(port)) != NULL)
            s->doubles++;
        if (cpus > 1 && KrnGetCPUNumber() != cpu)
            s->wrong_cpu++;
    }
    finish();
}

static void churn(unsigned int cpu, unsigned int unused)
{
    (void)cpu;
    (void)unused;
    struct MsgPort *port = CreateMsgPort();
    UBYTE *buf = AllocMem(BUF, MEMF_PUBLIC | MEMF_CLEAR);
    struct IOSana2Req *req = port ? (struct IOSana2Req *)CreateIORequest(port, sizeof(struct IOSana2Req)) : NULL;
    struct IOSana2Req *track = port ? clone_req(port) : NULL;
    while (req && buf && track && !stop) {
        req->ios2_BufferManagement = buffer_tags;
        if (OpenDevice((CONST_STRPTR)devname, 0, (struct IORequest *)req, 0) != 0) {
            churn_open_fail++;
            Delay(1);
            continue;
        }
        req->ios2_Req.io_Command = CMD_READ;
        req->ios2_PacketType = TYPE;
        req->ios2_Data = buf;
        SendIO((struct IORequest *)req);
        AbortIO((struct IORequest *)req);
        if (!wait_back(req)) {
            st[1].lost++;
            break;
        }
        CloseDevice((struct IORequest *)req);
        track->ios2_Req.io_Command = (churn_rounds & 1) ? S2_UNTRACKTYPE : S2_TRACKTYPE;
        track->ios2_PacketType = TYPE;
        DoIO((struct IORequest *)track);
        track_rounds++;
        churn_rounds++;
    }
    if (track && (churn_rounds & 1)) {
        track->ios2_Req.io_Command = S2_UNTRACKTYPE;
        DoIO((struct IORequest *)track);
    }
    finish();
}

static struct Task *start(const char *name, APTR pc, unsigned int cpu, unsigned int arg2)
{
    void *mask = NULL;
    if (cpus > 1 && (mask = KrnAllocCPUMask())) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)pc },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, 0 },
        { TASKTAG_ARG1, cpu }, { TASKTAG_ARG2, arg2 },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
}

static BOOL run_phase(unsigned int phase, unsigned int seconds)
{
    stop = done = 0;
    memset(st, 0, sizeof(st));
    churn_rounds = churn_open_fail = track_rounds = 0;
    unsigned int last = cpus > 1 ? 1 : 0;
    struct Task *tasks[3] = { NULL, NULL, NULL };
    unsigned int n = 0;
    tasks[n++] = start("tap reader 0", reader, 0, 0);
    tasks[n++] = start("tap reader 1", reader, last, 1);
    if (phase == 2)
        tasks[n++] = start("tap churn", churn, last, 0);
    Delay(50 * seconds);
    stop = 1;
    for (unsigned int t = 0; t < 600 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < n; t++)
        Delay(1);
    BOOL finished = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == n;
    Delay(5);
    for (unsigned int i = 0; i < n; i++)
        if (tasks[i] && finished)
            RemTask(tasks[i]);
    SetSignal(0, done_signal);
    struct stats sum = { 0 };
    for (unsigned int i = 0; i < 2; i++) {
        printf("tap: phase %u reader cpu=%u posted=%u received=%u written=%u aborted=%u other_error=%u doubles=%u lost=%u bad_length=%u wrong_cpu=%u\n",
               phase, i ? last : 0, st[i].posted, st[i].received, st[i].written, st[i].aborted, st[i].other_error,
               st[i].doubles, st[i].lost, st[i].bad_length, st[i].wrong_cpu);
        sum.received += st[i].received;
        sum.doubles += st[i].doubles;
        sum.lost += st[i].lost;
        sum.bad_length += st[i].bad_length;
        sum.other_error += st[i].other_error;
        sum.wrong_cpu += st[i].wrong_cpu;
    }
    if (phase == 2)
        printf("tap: phase 2 churn opens=%u open_failures=%u track_rounds=%u\n", churn_rounds, churn_open_fail, track_rounds);
    BOOL ok = finished && sum.received > 0 && !sum.doubles && !sum.lost && !sum.bad_length &&
        !sum.other_error && !sum.wrong_cpu && (phase != 2 || churn_rounds > 0);
    printf("%s: %s phase %u: every request back exactly once%s\n", ok ? "PASS" : "FAIL", devname, phase,
           finished ? "" : " (tasks did not finish)");
    return ok;
}

int main(int argc, char **argv)
{
    unsigned int expected = 0, failures = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "expect-cpus") && i + 1 < argc)
            expected = atoi(argv[++i]);
        else if (!strcmp(argv[i], "dev") && i + 1 < argc)
            devname = argv[++i];
    }
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    cpus = KrnGetCPUCount();
    parent = FindTask(NULL);
    SetTaskPri(parent, 2);
    BYTE bit = AllocSignal(-1);
    done_signal = 1UL << bit;
    printf("tap: cpus=%u expected=%u dev=%s\n", cpus, expected, devname);
    if (expected && cpus != expected) {
        puts("FAIL: online CPU count is not the expected one");
        failures++;
    }

    struct MsgPort *port = CreateMsgPort();
    base_req = port ? (struct IOSana2Req *)CreateIORequest(port, sizeof(struct IOSana2Req)) : NULL;
    if (!base_req) {
        puts("FAIL: setup");
        return RETURN_FAIL;
    }
    base_req->ios2_BufferManagement = buffer_tags;
    if (OpenDevice((CONST_STRPTR)devname, 0, (struct IORequest *)base_req, 0) != 0) {
        printf("FAIL: OpenDevice(%s) error %d (no network namespace?)\n", devname, base_req->ios2_Req.io_Error);
        printf("tap: failures=%u\n", failures + 1);
        return RETURN_FAIL;
    }
    struct IOSana2Req *cfg = (struct IOSana2Req *)CreateIORequest(port, sizeof(struct IOSana2Req));
    cfg->ios2_Req.io_Device = base_req->ios2_Req.io_Device;
    cfg->ios2_Req.io_Unit = base_req->ios2_Req.io_Unit;
    cfg->ios2_BufferManagement = base_req->ios2_BufferManagement;
    cfg->ios2_Req.io_Command = S2_GETSTATIONADDRESS;
    DoIO((struct IORequest *)cfg);
    CopyMem(cfg->ios2_DstAddr, cfg->ios2_SrcAddr, SANA2_MAX_ADDR_BYTES);
    cfg->ios2_Req.io_Command = S2_CONFIGINTERFACE;
    DoIO((struct IORequest *)cfg);
    printf("tap: config error=%d wire=%lu\n", cfg->ios2_Req.io_Error, (unsigned long)cfg->ios2_WireError);
    cfg->ios2_Req.io_Command = S2_ONLINE;
    DoIO((struct IORequest *)cfg);

    failures += !run_phase(1, 4);
    failures += !run_phase(2, 4);

    CloseDevice((struct IORequest *)base_req);
    FreeSignal(bit);
    printf("tap: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
