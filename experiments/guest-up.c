#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/kernel.h>

#include <stdio.h>
#include <string.h>

APTR KernelBase;

int main(int argc, char **argv)
{
    unsigned int expected = 1;
    if (argc == 2 && strcmp(argv[1], "expect-two") == 0)
        expected = 2;
    else if (argc != 1)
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

    Delay(1);
    puts("PASS: guest CPU query and DOS Delay");
    return RETURN_OK;
}
