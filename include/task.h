#ifndef INC_TASK_H
#define INC_TASK_H

#include "global.h"

struct TaskNode;

typedef void (*TaskEntryFn)(void);
typedef void (*TaskCleanupFn)(struct TaskNode *);

// The task system uses the GBA's unique memory layout to halve the size of pointers.
// Other platforms need to have the same logical behavior, but done differently.
typedef struct TaskNode *TaskHandle;
typedef TaskHandle TaskHandle32;

#define TASK_REF_TO_ADDR(taskRef)  (taskRef)
#define TASK_REF_IS_EMPTY(task) ((task) == NULL)

typedef void *IwramDataRef;

#if !DEBUG
#define TASK_TRACE_SPAWNS !TRUE
#else
#define TASK_TRACE_SPAWNS TRUE
#endif // !DEBUG

#define TASK_WIPE_ON_DESTROY TRUE

#define TASK_REF_IS_SET(taskp) !TASK_REF_IS_EMPTY(taskp)

#define TASK_SLOT_LIMIT 128

#define TASK_FLAG_SUSPENDED    0x0001
#define TASK_FLAG_PROTECTED    0x0002
#define TASK_RUNS_WHILE_PAUSED 0x0004
#define TASK_FLAG_EWRAM_DATA   0x0010


typedef struct TaskNode {
    /* 0x00 */ TaskHandle parent;
    /* 0x02 */ TaskHandle prevSibling;
    /* 0x04 */ TaskHandle nextLink;
    /* 0x06 */ IwramDataRef data;
    u32 dataSize;
    /* 0x08 */ TaskEntryFn entryFn;
    /* 0x0C */ TaskCleanupFn cleanupFn;
    /* 0x10 */ u16 priority; // priority?
    /* 0x12 */ u16 flags; // 0x1  = active
                          // 0x2  = ???
                          // 0x10 = use ewram for struct

#if TASK_TRACE_SPAWNS
    const char *name;
#endif
} TaskNode;

struct IwramBlockHeader;

typedef struct IwramBlockHeader *IwramBlockRef;
typedef IwramBlockRef IwramBlockRef32;

#define IWRAM_REF_TO_ADDR(ptr) TASK_REF_TO_ADDR(ptr)

struct IwramBlockHeader {
    IwramBlockRef nextLink;
    s16 state;

    u8 ALIGNED(sizeof(void *)) payload[0];
};

#define TASK_PAYLOAD(taskp)   (void *)TASK_REF_TO_ADDR((taskp)->data)
#define TASK_OWNER(taskp) (struct TaskNode *)TASK_REF_TO_ADDR((taskp)->parent)
#define TASK_FOLLOWING(taskp)   (struct TaskNode *)TASK_REF_TO_ADDR((taskp)->nextLink)
#define TASKS_DESTROY_EVERY()  Tasks_KillByPriorityRange(0, 0xFFFF)

#define TASK_ARENA_BYTES ((0x881) * sizeof(uintptr_t))

// NOTE: DO NOT USE, unless ABSOLUTELY necessary for matching!!!
#define TASK_PAYLOAD_READ(_taskType, _task, _memberType, _memberName)                                                                        \
    *(_memberType *)((unsigned char *)TASK_PAYLOAD(_task) + offsetof(_taskType, _memberName))
#define TASK_PAYLOAD_WRITE(_taskType, _task, _memberType, _memberName, _value)                                                                \
    TASK_PAYLOAD_READ(_taskType, _task, _memberType, _memberName) = (_value);

extern struct TaskNode gTaskSlots[TASK_SLOT_LIMIT];
extern struct TaskNode gNullTask;
extern struct TaskNode *gTaskSlotOrder[TASK_SLOT_LIMIT];
extern s32 gTaskCount;
extern struct TaskNode *gTaskReapNext;
extern struct TaskNode *gTaskIterNext;
extern struct TaskNode *gRunningTask;
extern u8 gIwramHeapArena[TASK_ARENA_BYTES];

u32 Tasks_Reset(void);
void Tasks_RunAll(void);

#if TASK_TRACE_SPAWNS
#include <stdio.h>

struct TaskNode *Tasks_Spawn(TaskEntryFn taskMain, u16 structSize, u16 priority, u16 flags, TaskCleanupFn taskDestructor, const char *name);

// The printout is split so we can still read the input, even if Tasks_Spawn crashes.
#define Tasks_Spawn(taskMain, structSize, priority, flags, taskDestructor)                                                                  \
    ({                                                                                                                                     \
        printf("New '%s' (0x%X, %p) ", #taskMain, (u32)structSize, taskMain);                                                              \
        struct TaskNode *tt = Tasks_Spawn(taskMain, structSize, priority, flags, taskDestructor, #taskMain);                                    \
        printf("at %p\n", tt);                                                                                                             \
        tt;                                                                                                                                \
    })
#else
struct TaskNode *Tasks_Spawn(TaskEntryFn taskMain, u16 structSize, u16 priority, u16 flags, TaskCleanupFn taskDestructor);
#endif // TASK_TRACE_SPAWNS

void Tasks_Kill(struct TaskNode *);
void *IwramHeap_Reserve(u16);
void IwramHeap_Release(void *p);
void Tasks_KillByPriorityRange(u16, u16);

#endif // INC_TASK_H
