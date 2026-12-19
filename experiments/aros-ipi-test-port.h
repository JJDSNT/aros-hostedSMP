#ifndef AROS_IPI_TEST_PORT_H
#define AROS_IPI_TEST_PORT_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t ULONG;
typedef uintptr_t IPTR;
typedef int BOOL;
typedef void *APTR;

#define TRUE 1
#define FALSE 0

struct Hook {
    void (*h_Entry)(struct Hook *);
    void *h_SubEntry;
    void *h_Data;
};

#define CALLHOOKPKT(hook, object, message) ((hook)->h_Entry(hook))
#define KRN_IPICALL
#ifdef KRN_IPICALL_DYNAMIC
#define MEMF_PUBLIC 1
#define MEMF_CLEAR 2
void *AllocMem(IPTR bytes, ULONG flags);
#else
#define KRN_IPICALL_STATIC
#define KRN_IPICALL_MAXCPUS 2
#endif
#define KRN_IPIF_CALL 1U
#define krnIPIPortPause() krnTestPause()

ULONG krnIPIPortThisCPU(void);
void krnIPIPortRaise(ULONG cpu, ULONG bits);
ULONG krnIPIPortIntrDisable(void);
void krnIPIPortIntrRestore(ULONG flags);
BOOL krnIPIPortCanServe(void);
void krnIPIPortServe(void);
void krnTestPause(void);

#ifdef KRN_IPICALL_ADMISSION
BOOL krnIPIPortAcquireTarget(ULONG cpu);
void krnIPIPortReleaseTarget(ULONG cpu);
#endif

#endif
