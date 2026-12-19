#define _GNU_SOURCE

#include <asm/prctl.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

struct cpu_slot {
    uintptr_t number;
};

struct probe {
    struct cpu_slot slot;
    int shared_slot;
    int passed;
};

static const struct cpu_slot boot_slot;
static _Thread_local volatile sig_atomic_t host_marker, seen_cpu, seen_marker;

static uintptr_t read_cpu(void)
{
    uintptr_t number;
    __asm__ volatile ("movq %%gs:0, %0" : "=r" (number) :: "memory");
    return number;
}

static void check_signal(int signo)
{
    if (signo == SIGUSR1) {
        seen_cpu = (sig_atomic_t)read_cpu();
        seen_marker = host_marker;
    }
}

static void *check_worker(void *arg)
{
    struct probe *probe = arg;
    unsigned long original_gs, restored_gs;
    int *host_errno = &errno;
    host_marker = (sig_atomic_t)probe->slot.number + 10;
    const struct cpu_slot *slot = probe->shared_slot ? &boot_slot : &probe->slot;

    if (syscall(SYS_arch_prctl, ARCH_GET_GS, &original_gs) != 0 ||
        syscall(SYS_arch_prctl, ARCH_SET_GS, (uintptr_t)slot) != 0)
        return NULL;

    int local = read_cpu() == probe->slot.number;
    int handled = raise(SIGUSR1) == 0 &&
        seen_cpu == (sig_atomic_t)probe->slot.number &&
        seen_marker == host_marker && &errno == host_errno;
    int restored = syscall(SYS_arch_prctl, ARCH_SET_GS, original_gs) == 0 &&
        syscall(SYS_arch_prctl, ARCH_GET_GS, &restored_gs) == 0 &&
        restored_gs == original_gs;

    probe->passed = local && handled && restored;
    return NULL;
}

int main(int argc, char **argv)
{
    int shared_slot = argc == 2 && strcmp(argv[1], "--shared-slot") == 0;
    if (argc != 1 && !shared_slot)
        return 2;

    struct sigaction action = { .sa_handler = check_signal };
    sigset_t mask;
    unsigned long original_gs, final_gs;
    sigemptyset(&action.sa_mask);
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (sigaction(SIGUSR1, &action, NULL) != 0 ||
        pthread_sigmask(SIG_UNBLOCK, &mask, NULL) != 0 ||
        syscall(SYS_arch_prctl, ARCH_GET_GS, &original_gs) != 0)
        return 2;

    struct probe probes[] = {
        { .slot.number = 1, .shared_slot = shared_slot },
        { .slot.number = 2, .shared_slot = shared_slot },
    };
    pthread_t workers[2];
    unsigned int started = 0;
    for (; started < 2; started++)
        if (pthread_create(&workers[started], NULL, check_worker, &probes[started]) != 0)
            break;

    int passed = started == 2;
    for (unsigned int i = 0; i < started; i++) {
        if (pthread_join(workers[i], NULL) != 0)
            return 2;
        passed &= probes[i].passed;
    }
    int boot_unchanged = syscall(SYS_arch_prctl, ARCH_GET_GS, &final_gs) == 0 &&
        final_gs == original_gs && host_marker == 0;
    printf("worker 1=%d, worker 2=%d, boot GS and TLS=%d\n",
           probes[0].passed, probes[1].passed, boot_unchanged);
    return passed && boot_unchanged ? 0 : 1;
}
