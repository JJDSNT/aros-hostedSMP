#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>

APTR KernelBase;
static struct Task *parent;
static BYTE done_signal[2];
static volatile uint32_t heartbeat[2];
static volatile int result[2];

static int check_preemption(unsigned int index, uint64_t pattern)
{
    uint64_t observed;
    unsigned int budget;

    /* No guest calls between these loads: the peer needs timer preemption. */
    __asm__ volatile ("movq %[pattern], %%xmm15\n\t"
                      "movl $1, %[mine]\n\t"
                      "movl $100000000, %[budget]\n"
                      "1:\n\t"
                      "cmpl $0, %[peer]\n\t"
                      "jne 2f\n\t"
                      "pause\n\t"
                      "decl %[budget]\n\t"
                      "jnz 1b\n"
                      "2:\n\t"
                      "movq %%xmm15, %[observed]"
                      : [observed] "=&r"(observed), [budget] "=&r"(budget),
                        [mine] "=m"(heartbeat[index])
                      : [pattern] "r"(pattern), [peer] "m"(heartbeat[1 - index])
                      : "xmm15", "cc", "memory");
    return budget != 0 && observed == pattern;
}

static void run_worker(unsigned int index, uint64_t pattern, int marker)
{
    unsigned int before = KrnGetCPUNumber();
    errno = marker;
    int resumed = check_preemption(index, pattern) && errno == marker;
    result[index] = resumed && before == 0 && KrnGetCPUNumber() == 0;
    Signal(parent, 1UL << done_signal[index]);
}

static void first(void)
{
    run_worker(0, UINT64_C(0xab19c7d60e52f343), EDOM);
}

static void second(void)
{
    run_worker(1, UINT64_C(0xce56a80d92417b33), ERANGE);
}

int main(void)
{
    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    if (!KernelBase)
        return RETURN_FAIL;
    parent = FindTask(NULL);
    done_signal[0] = AllocSignal(-1);
    done_signal[1] = AllocSignal(-1);
    if (done_signal[0] < 0 || done_signal[1] < 0) {
        for (unsigned int i = 0; i < 2; i++)
            if (done_signal[i] >= 0)
                FreeSignal(done_signal[i]);
        return RETURN_FAIL;
    }

    ULONG pending = 0;
    if (CreateNewProcTags(NP_Entry, (IPTR)first, NP_Name, (IPTR)"hosted context A",
                          NP_Priority, 0, NP_StackSize, 65536, TAG_DONE))
        pending |= 1UL << done_signal[0];
    if (CreateNewProcTags(NP_Entry, (IPTR)second, NP_Name, (IPTR)"hosted context B",
                          NP_Priority, 0, NP_StackSize, 65536, TAG_DONE))
        pending |= 1UL << done_signal[1];

    while (pending)
        pending &= ~Wait(pending);
    Delay(2);
    FreeSignal(done_signal[0]);
    FreeSignal(done_signal[1]);

    printf("Exec preemption, XMM15 and errno: worker A=%d worker B=%d\n", result[0], result[1]);
    return result[0] && result[1] ? RETURN_OK : RETURN_FAIL;
}
