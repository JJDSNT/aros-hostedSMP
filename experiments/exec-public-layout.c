#include <stddef.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <exec/ports.h>
#include <exec/semaphores.h>
#include <exec/tasks.h>

/* Compare symbol sizes in the two object files, without booting either guest. */
#define SIZE(type) unsigned char layout_size_##type[sizeof(struct type)]
#define OFFSET(type, field) \
    unsigned char layout_offset_##type##_##field[offsetof(struct type, field) + 1]

SIZE(Task);
SIZE(ETask);
SIZE(ExecBase);
SIZE(MsgPort);
SIZE(SignalSemaphore);
SIZE(Process);
OFFSET(Task, tc_SPReg);
OFFSET(Task, tc_UnionETask);
OFFSET(ETask, et_RegFrame);
#ifdef __AROSEXEC_SMP__
unsigned char layout_offset_ExecBase_ThisTask[offsetof(struct ExecBase, SMPPrivate1) + 1];
#else
OFFSET(ExecBase, ThisTask);
#endif
OFFSET(ExecBase, TaskReady);
OFFSET(ExecBase, TaskWait);
OFFSET(MsgPort, mp_SigTask);
OFFSET(MsgPort, mp_MsgList);
OFFSET(SignalSemaphore, ss_Owner);
OFFSET(Process, pr_MsgPort);
