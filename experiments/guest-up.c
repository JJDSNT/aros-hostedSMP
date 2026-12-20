#include <dos/dos.h>
#include <aros/types/spinlock_s.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>
#include <proto/processor.h>
#include <proto/task.h>
#include <resources/processor.h>

#include <stdio.h>
#include <string.h>

APTR KernelBase;
APTR ProcessorBase;
APTR TaskResBase;

static BOOL check_scheduler_affinity(void)
{
    TaskResBase = OpenResource((CONST_STRPTR)"task.resource");
    if (!TaskResBase)
        return FALSE;

    void *mask = KrnAllocCPUMask();
    if (!mask)
        return FALSE;

    BOOL rejected_empty = !SetTaskAffinity(NULL, mask);
    KrnGetCPUMask(1, mask);
    BOOL rejected_offline = !KrnCPUInMask(1, mask) && !SetTaskAffinity(NULL, mask);
    KrnGetCPUMask(0, mask);
    BOOL accepted = KrnCPUInMask(0, mask) &&
        !KrnCPUInMask(0, (void *)TASKAFFINITY_ALL_BUT_SELF) &&
        SetTaskAffinity(NULL, mask);
    KrnFreeCPUMask(mask);
    if (!rejected_empty || !rejected_offline || !accepted)
        return FALSE;

    Delay(1); /* The task keeps its own mask across the wait and wakeup. */
    return SetTaskAffinity(NULL, (void *)TASKAFFINITY_ANY);
}

int main(int argc, char **argv)
{
    unsigned int expected = 1;
    BOOL runtime_ipi = argc == 2 && strcmp(argv[1], "expect-runtime-ipi") == 0;
    BOOL smp = runtime_ipi || (argc == 2 && strcmp(argv[1], "expect-smp-one") == 0);
    if (argc == 2 && strcmp(argv[1], "expect-two") == 0)
        expected = 2;
    else if (argc != 1 && !smp)
        return RETURN_FAIL;

    KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    if (!KernelBase) {
        puts("FAIL: kernel.resource unavailable");
        return RETURN_FAIL;
    }

    unsigned int count = KrnGetCPUCount();
    unsigned int cpu = KrnGetCPUNumber();
    printf("count=%u cpu=%u expected=%u\n", count, cpu, expected);
    if (count != expected || cpu != 0)
        return RETURN_FAIL;
    if (smp) {
        if (!check_scheduler_affinity())
            return RETURN_FAIL;
        puts("PASS: Exec SMP affinity accepted CPU 0 and rejected offline CPUs");
        if (runtime_ipi) {
            KrnScheduleCPU((void *)TASKAFFINITY_ALL_BUT_SELF);
            Delay(10);
        }
    } else if (expected == 1) {
        void *mask = KrnAllocCPUMask();
        if (mask) {
            KrnFreeCPUMask(mask);
            puts("FAIL: CPU affinity allocation is active after startup");
            return RETURN_FAIL;
        }
        puts("PASS: CPU affinity allocation is disabled after startup");
        spinlock_t lock;
        KrnSpinInit(&lock);
        BOOL inert = KrnSpinTryLock(&lock, SPINLOCK_MODE_WRITE) == &lock &&
            !KrnSpinIsLocked(&lock);
        KrnSpinUnLock(&lock);
        if (!inert) {
            puts("FAIL: spinlocks are active in the one-CPU guest");
            return RETURN_FAIL;
        }
        puts("PASS: spinlock operations remain inert after startup");
    }

    ProcessorBase = OpenResource((CONST_STRPTR)"processor.resource");
    if (!ProcessorBase)
        return RETURN_FAIL;
    ULONG processor_count = 0;
    ULONG load = 0;
    struct TagItem count_tags[] = {
        { GCIT_NumberOfProcessors, (IPTR)&processor_count }, { TAG_DONE, 0 },
    };
    struct TagItem load_tags[] = {
        { GCIT_ProcessorLoad, (IPTR)&load }, { TAG_DONE, 0 },
    };
    GetCPUInfo(count_tags);
    if (processor_count != count || !GetCoreInfo(0, load_tags) ||
        GetCoreInfo(processor_count, load_tags))
        return RETURN_FAIL;
    printf("processor.resource count=%lu, cpu 0 load=%lu\n",
           (unsigned long)processor_count, (unsigned long)load);

    Delay(1);
    puts("PASS: guest CPU query and DOS Delay");
    return RETURN_OK;
}
