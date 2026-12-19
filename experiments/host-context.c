#define _GNU_SOURCE

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

enum { STACK_SIZE = 128 * 1024, FP_PAYLOAD = 464 };

struct stack_range {
    void *mapping;
    void *base;
};

struct task_context {
    struct stack_range stack;
    gregset_t registers;
    unsigned char fp[FP_PAYLOAD];
    int saved_errno;
    int saved;
};

static struct task_context tasks[2];
static struct stack_range alternate;
static ucontext_t control;
static volatile sig_atomic_t current, switches, passed, omit_fp, register_mismatch;
static size_t page;
static pid_t pid, tid;

static int in_stack(const struct stack_range *stack, uintptr_t address)
{
    uintptr_t base = (uintptr_t)stack->base;
    return address >= base && address - base < STACK_SIZE;
}

static int allocate_stack(struct stack_range *stack)
{
    stack->mapping = mmap(NULL, STACK_SIZE + 2 * page, PROT_NONE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (stack->mapping == MAP_FAILED)
        return 0;
    stack->base = (char *)stack->mapping + page;
    if (mprotect(stack->base, STACK_SIZE, PROT_READ | PROT_WRITE) != 0) {
        munmap(stack->mapping, STACK_SIZE + 2 * page);
        return 0;
    }
    return 1;
}

static void handoff(int signo, siginfo_t *info, void *arg)
{
    int host_errno = errno;
    char marker;
    ucontext_t *frame = arg;
    greg_t *registers = frame->uc_mcontext.gregs;
    struct task_context *outgoing = &tasks[current];
    struct task_context *incoming = &tasks[1 - current];
    void *fp = frame->uc_mcontext.fpregs;
    const size_t general = (REG_RIP + 1) * sizeof(greg_t);

    if (signo != SIGUSR1 || info->si_code != SI_TKILL || !fp ||
        !in_stack(&alternate, (uintptr_t)&marker) ||
        !in_stack(&outgoing->stack, (uintptr_t)registers[REG_RSP]))
        _exit(2);

    memcpy(outgoing->registers, registers, general);
    outgoing->registers[REG_EFL] = registers[REG_EFL];
    memcpy(outgoing->fp, fp, sizeof(outgoing->fp));
    outgoing->saved_errno = host_errno;
    outgoing->saved = 1;

    memcpy(registers, incoming->registers, general);
    if (incoming->saved) {
        registers[REG_EFL] = incoming->registers[REG_EFL];
        if (!omit_fp)
            memcpy(fp, incoming->fp, sizeof(incoming->fp));
    }
    current = 1 - current;
    switches++;
    errno = incoming->saved_errno;
}

static int check_register(uint64_t pattern)
{
    uint64_t restored;
    long result;
    int saved_errno = errno;

    /* tgkill without a libc call that could clobber the test register. */
    __asm__ volatile ("movq %[pattern], %%xmm15\n\t"
                      "syscall\n\t"
                      "movq %%xmm15, %[restored]"
                      : "=a"(result), [restored] "=m"(restored)
                      : "0"((long)SYS_tgkill), "D"((long)pid), "S"((long)tid),
                        "d"((long)SIGUSR1), [pattern] "r"(pattern)
                      : "rcx", "r11", "xmm15", "memory");
    if (result != 0 || errno != saved_errno)
        _exit(2);
    if (restored != pattern)
        register_mismatch = 1;
    return restored == pattern;
}

static void first(void)
{
    errno = EDOM;
    if (!check_register(UINT64_C(0xab19c7d60e52f343)))
        setcontext(&control);
    if (register_mismatch || current != 0)
        _exit(2);
    passed++;
    if (!check_register(UINT64_C(0x7f662be30411d592)))
        _exit(2);
    _exit(2);
}

static void second(void)
{
    /* The first stack can be inaccessible after leaving its signal frame. */
    if (current != 1 || mprotect(tasks[0].stack.base, STACK_SIZE, PROT_NONE) != 0)
        _exit(2);
    if (mprotect(tasks[0].stack.base, STACK_SIZE, PROT_READ | PROT_WRITE) != 0)
        _exit(2);

    errno = ERANGE;
    if (!check_register(UINT64_C(0xce56a80d92417b33)) || current != 1)
        _exit(2);
    passed++;
    setcontext(&control);
    _exit(2);
}

int main(int argc, char **argv)
{
    omit_fp = argc == 2 && strcmp(argv[1], "--omit-fp") == 0;
    if (argc != 1 && !omit_fp)
        return 2;

    long size = sysconf(_SC_PAGESIZE);
    if (size <= 0 || STACK_SIZE % size != 0)
        return 2;
    page = (size_t)size;
    pid = getpid();
    tid = gettid();
    if (!allocate_stack(&alternate) || !allocate_stack(&tasks[0].stack) ||
        !allocate_stack(&tasks[1].stack))
        return 2;

    stack_t stack = { .ss_sp = alternate.base, .ss_size = STACK_SIZE };
    struct sigaction action = { .sa_sigaction = handoff, .sa_flags = SA_ONSTACK | SA_SIGINFO };
    sigset_t mask;
    sigemptyset(&action.sa_mask);
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (sigaltstack(&stack, NULL) != 0 || sigaction(SIGUSR1, &action, NULL) != 0 ||
        sigprocmask(SIG_UNBLOCK, &mask, NULL) != 0)
        return 2;

    ucontext_t a, b;
    if (getcontext(&a) != 0 || getcontext(&b) != 0)
        return 2;
    a.uc_stack = (stack_t){ .ss_sp = tasks[0].stack.base, .ss_size = STACK_SIZE };
    b.uc_stack = (stack_t){ .ss_sp = tasks[1].stack.base, .ss_size = STACK_SIZE };
    makecontext(&a, first, 0);
    makecontext(&b, second, 0);
    memcpy(tasks[1].registers, b.uc_mcontext.gregs, sizeof(tasks[1].registers));
    if (swapcontext(&control, &a) != 0)
        return 2;

    stack_t disabled = { .ss_flags = SS_DISABLE };
    if (sigaltstack(&disabled, NULL) != 0)
        return 2;
    munmap(alternate.mapping, STACK_SIZE + 2 * page);
    munmap(tasks[0].stack.mapping, STACK_SIZE + 2 * page);
    munmap(tasks[1].stack.mapping, STACK_SIZE + 2 * page);
    printf("signal handoffs=%d, resumed register and errno checks=%d, mismatch=%d\n",
           switches, passed, register_mismatch);
    return switches == 3 && passed == 2 && !register_mismatch ? 0 : 1;
}
