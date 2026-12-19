#define _GNU_SOURCE

#include <stdio.h>

#include "host_cpu_affinity.h"

int main(void)
{
    const unsigned int bits = sizeof(unsigned long) * CHAR_BIT;
    unsigned long sparse[] = { 1UL << (bits - 1), 0, 2 };
    const struct HostCpuAffinity fixture = {
        .words = sparse, .word_count = sizeof(sparse) / sizeof(sparse[0]), .count = 2
    };
    unsigned int cpu;
    if (!host_cpu_at(&fixture, 0, &cpu) || cpu != bits - 1 ||
        !host_cpu_at(&fixture, 1, &cpu) || cpu != 2 * bits + 1 ||
        host_cpu_at(&fixture, 2, &cpu))
        return 1;

    struct HostCpuAffinity affinity;
    if (!host_cpu_affinity(&affinity))
        return 1;

    unsigned int guest = 0;
    printf("count=%u", affinity.count);
    for (size_t word = 0; word < affinity.word_count; word++) {
        for (unsigned int bit = 0; bit < bits; bit++) {
            if (!(affinity.words[word] & (1UL << bit)))
                continue;
            if (!host_cpu_at(&affinity, guest, &cpu) || cpu != word * bits + bit) {
                host_cpu_affinity_release(&affinity);
                return 1;
            }
            printf(" %u:%u", guest++, cpu);
        }
    }
    putchar('\n');
    host_cpu_affinity_release(&affinity);
    return guest == affinity.count ? 0 : 1;
}
