/* Diagnostic only: let a debugger outside the process tree attach. */
#include <sys/prctl.h>
__attribute__((constructor)) static void allow(void) { prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0); }
