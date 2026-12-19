#ifndef HOST_IPI_ADMISSION_H
#define HOST_IPI_ADMISSION_H

#include <limits.h>
#include <stdatomic.h>

#define IPI_CLOSED (UINT_MAX ^ (UINT_MAX >> 1))

static inline int ipi_admit(atomic_uint *senders)
{
    unsigned int state = atomic_load_explicit(senders, memory_order_relaxed);
    while (!(state & IPI_CLOSED) && state < IPI_CLOSED - 1) {
        if (atomic_compare_exchange_weak_explicit(senders, &state, state + 1,
                                                 memory_order_acquire, memory_order_relaxed))
            return 1;
    }
    return 0;
}

static inline void ipi_release(atomic_uint *senders)
{
    atomic_fetch_sub_explicit(senders, 1, memory_order_release);
}

static inline unsigned int ipi_close(atomic_uint *senders)
{
    return atomic_fetch_or_explicit(senders, IPI_CLOSED, memory_order_acq_rel);
}

static inline int ipi_quiescent(atomic_uint *senders)
{
    return atomic_load_explicit(senders, memory_order_acquire) == IPI_CLOSED;
}

#endif
