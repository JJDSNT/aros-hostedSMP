/*
 * AROSTCP smoke over a private network, one TCP echo server per CPU.
 *
 *   guest-tcp expect-cpus N [dev DEVICE]
 *
 * Needs net-tcp.sh as the run's network script: the host end of the link
 * is 10.77.0.1/24 and net-tcp.py connects to 10.77.0.2 ports 7000 and
 * 7001, checks that every byte comes back, and logs the result on the
 * host side (net-tcp.log). This program writes db/interfaces, starts
 * AROSTCP, and runs the servers for a fixed time, each task with its own
 * bsdsocket.library base and pinned to its CPU.
 * It checks the stack works on SMP at all, not its concurrency.
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/socket.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

APTR KernelBase;

static const char *devname = "DEVS:Networks/tap.device";
static unsigned int cpus;
static volatile unsigned int stop, done;

struct stats { unsigned int conns, bytes, errors, wrong_cpu, setup; };
static struct stats st[2];

static void server(IPTR index, IPTR cpu)
{
    struct stats *s = &st[index];
    struct Library *SocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 4);
    static char bufs[2][16384];
    char *buf = bufs[index];
    LONG ls = -1;
    if (SocketBase) {
        ls = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_len = sizeof(a);
        a.sin_family = AF_INET;
        a.sin_port = htons(7000 + index);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        LONG one = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        if (ls < 0 || bind(ls, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(ls, 4) < 0)
            s->setup++;
    } else
        s->setup++;
    while (!s->setup && !stop) {
        fd_set r;
        FD_ZERO(&r);
        FD_SET(ls, &r);
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        if (WaitSelect(ls + 1, &r, NULL, NULL, &tv, NULL) <= 0)
            continue;
        LONG c = accept(ls, NULL, NULL);
        if (c < 0) {
            s->errors++;
            continue;
        }
        s->conns++;
        for (;;) {
            LONG n = recv(c, buf, sizeof(bufs[0]), 0);
            if (n <= 0) {
                s->errors += n < 0;
                break;
            }
            for (LONG off = 0; off < n;) {
                LONG w = send(c, buf + off, n - off, 0);
                if (w <= 0) {
                    s->errors++;
                    n = 0;
                    break;
                }
                off += w;
            }
            s->bytes += n;
            if (cpus > 1 && KrnGetCPUNumber() != cpu)
                s->wrong_cpu++;
        }
        CloseSocket(c);
    }
    if (ls >= 0)
        CloseSocket(ls);
    if (SocketBase)
        CloseLibrary(SocketBase);
    Forbid();
    __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
}

static struct Task *start(const char *name, unsigned int index, unsigned int cpu)
{
    void *mask = NULL;
    if (cpus > 1 && (mask = KrnAllocCPUMask())) {
        KrnClearCPUMask(mask);
        KrnGetCPUMask(cpu, mask);
    }
    struct TagItem tags[] = {
        { TASKTAG_NAME, (IPTR)name }, { TASKTAG_PC, (IPTR)server },
        { TASKTAG_STACKSIZE, 65536 }, { TASKTAG_PRI, 0 },
        { TASKTAG_ARG1, index }, { TASKTAG_ARG2, cpu },
        { mask ? TASKTAG_AFFINITY : TAG_IGNORE, (IPTR)mask },
        { TAG_DONE, 0 },
    };
    return NewCreateTaskA(tags);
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
    printf("tcp: cpus=%u expected=%u dev=%s\n", cpus, expected, devname);
    if (expected && cpus != expected) {
        puts("FAIL: online CPU count is not the expected one");
        failures++;
    }
    BPTR dir = Lock((CONST_STRPTR)"SYS:System/Network/AROSTCP", SHARED_LOCK);
    BPTR f = dir ? Open((CONST_STRPTR)"SYS:System/Network/AROSTCP/db/interfaces", MODE_NEWFILE) : 0;
    if (!f) {
        puts("FAIL: AROSTCP not installed in this guest");
        return RETURN_FAIL;
    }
    char line[160];
    snprintf(line, sizeof(line), "eth0 DEV=%s UNIT=0 IP=10.77.0.2 NETMASK=255.255.255.0 UP\n", devname);
    FPuts(f, (CONST_STRPTR)line);
    Close(f);
    BPTR old = CurrentDir(dir);
    LONG rc = SystemTags((CONST_STRPTR)"Run >NIL: C/AROSTCP", TAG_DONE);
    CurrentDir(old);
    UnLock(dir);
    unsigned int t;
    struct MsgPort *port = NULL;
    for (t = 0; t < 300 && !port; t++) {
        Delay(10);
        Forbid();
        port = FindPort((CONST_STRPTR)"AROSTCP");
        Permit();
    }
    printf("tcp: AROSTCP run rc=%ld, port after %u ms\n", (long)rc, t * 200);
    if (!port) {
        puts("FAIL: AROSTCP did not start");
        return RETURN_FAIL;
    }
    unsigned int last = cpus > 1 ? 1 : 0;
    start("tcp server 0", 0, 0);
    start("tcp server 1", 1, last);
    Delay(50 * 50);
    stop = 1;
    for (t = 0; t < 250 && __atomic_load_n(&done, __ATOMIC_ACQUIRE) < 2; t++)
        Delay(2);
    BOOL finished = __atomic_load_n(&done, __ATOMIC_ACQUIRE) == 2;
    for (unsigned int i = 0; i < 2; i++) {
        printf("tcp: server %u cpu=%u conns=%u bytes=%u errors=%u wrong_cpu=%u setup=%u\n", i, i ? last : 0,
               st[i].conns, st[i].bytes, st[i].errors, st[i].wrong_cpu, st[i].setup);
        if (!st[i].conns || !st[i].bytes || st[i].errors || st[i].wrong_cpu || st[i].setup)
            failures++;
    }
    failures += !finished;
    printf("%s: AROSTCP echo on every CPU%s\n", failures ? "FAIL" : "PASS", finished ? "" : " (tasks did not finish)");
    printf("tcp: failures=%u\n", failures);
    return failures ? RETURN_FAIL : RETURN_OK;
}
