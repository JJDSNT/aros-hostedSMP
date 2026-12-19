#define _GNU_SOURCE

#include <stdio.h>

#include "host_cpu_affinity.h"

int main(void)
{
    struct HostCpuAffinity affinity;
    if (!host_cpu_affinity(&affinity))
        return 1;

    unsigned int guest = 0;
    const unsigned int bits = sizeof(unsigned long) * CHAR_BIT;
    printf("count=%u", affinity.count);
    for (size_t word = 0; word < affinity.word_count; word++) {
        for (unsigned int bit = 0; bit < bits; bit++) {
            if (affinity.words[word] & (1UL << bit))
                printf(" %u:%zu", guest++, word * bits + bit);
        }
    }
    putchar('\n');
    host_cpu_affinity_release(&affinity);
    return guest == affinity.count ? 0 : 1;
}
