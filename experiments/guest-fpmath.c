/*
 * cos() and sin() through stdc.library, in the program's task and in a
 * task it creates (milestone 4 diagnosis of the decorator.library SIGFPE:
 * its gradient divides by a value made from cos() and sin() of the angle).
 *
 *   guest-fpmath expect-cpus N
 *
 * Criterion: every result is within 1e-9 of the value computed here from
 * constants, in both tasks (a NaN fails).
 */
#include <dos/dos.h>
#include <exec/tasks.h>
#include <proto/dos.h>
#include <proto/exec.h>

#include <math.h>
#include <stdio.h>

static volatile double child_cos, child_sin;
static volatile unsigned int child_done;

static volatile unsigned int child_mxcsr, child_fcw, child_fsw, child_ftw;
static volatile double child_cos2, child_local;
static volatile unsigned int child_mxcsr_after;

static void child(void)
{
    volatile double a = 45 * M_PI / 180;
    unsigned int mxcsr;
    unsigned short fcw, fsw;
    unsigned char env[28];

    /* The task's initial floating-point state, before any FP work */
    asm volatile("stmxcsr %0" : "=m"(mxcsr));
    asm volatile("fnstcw %0" : "=m"(fcw));
    asm volatile("fnstsw %0" : "=m"(fsw));
    asm volatile("fnstenv %0; fldenv %0" : "+m"(env));
    child_mxcsr = mxcsr;
    child_fcw = fcw;
    child_fsw = fsw;
    child_ftw = env[8] | (env[9] << 8);
    /* A first FP operation that is not a library call */
    child_local = a * a + 0.5;
    child_cos = cos(a);
    asm volatile("stmxcsr %0" : "=m"(mxcsr));
    child_mxcsr_after = mxcsr;
    child_sin = sin(a);
    child_cos2 = cos(a);
    __atomic_store_n(&child_done, 1, __ATOMIC_RELEASE);
}

int main(void)
{
    unsigned int failures = 0;
    volatile double a = 45 * M_PI / 180;
    double c = cos(a), s = sin(a);
    const double expect = 0.70710678118654752;

    printf("fpmath: main cos=%.12f sin=%.12f\n", c, s);
    if (!(fabs(c - expect) <= 1e-9 && fabs(s - expect) <= 1e-9))
        failures++;
    if (!NewCreateTask(TASKTAG_NAME, "fpmath child", TASKTAG_PC, child, TASKTAG_STACKSIZE, 32768, TAG_DONE))
        failures++;
    for (unsigned int t = 0; t < 250 && !__atomic_load_n(&child_done, __ATOMIC_ACQUIRE); t++)
        Delay(1);
    printf("fpmath: child cos=%.12f sin=%.12f cos again=%.12f done=%u\n", child_cos, child_sin, child_cos2, child_done);
    printf("fpmath: child initial mxcsr=%04x fcw=%04x fsw=%04x ftw=%04x\n", child_mxcsr, child_fcw, child_fsw, child_ftw);
    printf("fpmath: child local a*a+0.5=%.12f mxcsr after first cos=%04x\n", child_local, child_mxcsr_after);
    if (!child_done || !(fabs(child_cos - expect) <= 1e-9 && fabs(child_sin - expect) <= 1e-9))
        failures++;
    printf("fpmath: failures=%u\n", failures);
    return failures ? RETURN_WARN : RETURN_OK;
}
