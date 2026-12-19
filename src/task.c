/* TaskNode Module based on ./src/task.c from
   https://github.com/jiangzhengwenjz/katam/ */
// TEMP
#include <assert.h>
#include <stdlib.h>
#include <string.h> // memset
#include "global.h"
#include "core.h"
#include "task.h"
#include "flags.h"
#include "lib/m4a/m4a.h"

static void Tasks_IdleMainA(void);
static void Tasks_IdleMainB(void);
static void Tasks_IdleMainC(void);
static struct TaskNode *Tasks_ClaimSlot(void);

u32 Tasks_Reset(void)
{
    struct TaskNode *cur;
    struct IwramBlockHeader *heapRoot;
    s32 i;
    gRunningTask = NULL;
    gTaskIterNext = NULL;
    gTaskCount = 0;

    gTaskReapNext = NULL;

    DmaFill32(3, 0, gTaskSlots, sizeof(gTaskSlots));

    for (i = 0; i < TASK_SLOT_LIMIT; ++i)
        gTaskSlotOrder[i] = &gTaskSlots[i];

    cur = Tasks_ClaimSlot();
    if (!cur) {
        return 0;
    }

    cur->entryFn = Tasks_IdleMainA;
    cur->priority = 0;
    cur->flags = 0;
    cur->parent = (TaskHandle32)NULL;
    cur->prevSibling = (TaskHandle32)NULL;
    cur->nextLink = (TaskHandle32)Tasks_ClaimSlot();
#if TASK_TRACE_SPAWNS
    cur->name = "Tasks_IdleMainA";
#endif

    if (TASK_REF_IS_EMPTY((void *)TASK_REF_TO_ADDR(cur->nextLink))) {
        return 0;
    }

    ((struct TaskNode *)TASK_REF_TO_ADDR(cur->nextLink))->prevSibling = (TaskHandle32)cur;
    cur = (struct TaskNode *)TASK_REF_TO_ADDR(cur->nextLink);
    cur->entryFn = Tasks_IdleMainB;
    cur->priority = 0xffff;
    cur->flags = 0;
    cur->parent = 0;
    cur->nextLink = 0;
#if TASK_TRACE_SPAWNS
    cur->name = "Tasks_IdleMainB";
#endif
    gNullTask.parent = 0;
    gNullTask.prevSibling = 0;
    gNullTask.nextLink = 0;
    gNullTask.data = (IwramDataRef)(uintptr_t)iwram_end;
#if TASK_TRACE_SPAWNS
    gNullTask.name = NULL;
#endif
    // initialize IWRAM heap -- a huge node
    heapRoot = (struct IwramBlockHeader *)&gIwramHeapArena[0];
    heapRoot->nextLink = 0;
    heapRoot->state = sizeof(gIwramHeapArena);
    return 1;
}

#ifdef Tasks_Spawn
#undef Tasks_Spawn
#endif

#if TASK_TRACE_SPAWNS
struct TaskNode *Tasks_Spawn(TaskEntryFn taskMain, u16 structSize, u16 priority, u16 flags, TaskCleanupFn taskDestructor, const char *name)
#else
struct TaskNode *Tasks_Spawn(TaskEntryFn taskMain, u16 structSize, u16 priority, u16 flags, TaskCleanupFn taskDestructor)
#endif
{
    struct TaskNode *slow;
    struct TaskNode *task;
    TaskHandle fast;

    task = NULL;
    slow = NULL;

    if (gTaskCount < TASK_SLOT_LIMIT) {
        struct TaskNode *nextSlot = gTaskSlotOrder[gTaskCount++];
        task = nextSlot;
    }

    if (task == NULL) {
        return &gNullTask;
    }

    task->entryFn = taskMain;
    task->cleanupFn = taskDestructor;
    task->priority = priority;
    task->flags = flags;
    task->data = (IwramDataRef)(uintptr_t)IwramHeap_Reserve(structSize);
#if TASK_WIPE_ON_DESTROY
    task->dataSize = (task->data != (TaskHandle32)NULL) ? structSize : 0;
#endif
    task->parent = (TaskHandle32)gRunningTask;
#if TASK_TRACE_SPAWNS
    task->name = name;
#endif

    // insert the task
    slow = gTaskSlotOrder[0];
    fast = slow->nextLink;
    while (TASK_REF_IS_SET((void *)TASK_REF_TO_ADDR(fast))) {
        if (((struct TaskNode *)TASK_REF_TO_ADDR(fast))->priority > priority) {
            ((struct TaskNode *)TASK_REF_TO_ADDR(fast))->prevSibling = (TaskHandle32)task;
            task->nextLink = slow->nextLink;
            task->prevSibling = (TaskHandle32)slow;
            slow->nextLink = (TaskHandle32)task;
            break;
        }
        slow = (struct TaskNode *)TASK_REF_TO_ADDR(fast);
        fast = ((struct TaskNode *)TASK_REF_TO_ADDR(fast))->nextLink;
    }
    return task;
}

void Tasks_Kill(struct TaskNode *task)
{
    TaskHandle32 next, prev;
    if (TASK_REF_IS_EMPTY(task)) {
        return;
    }
    if (!(task->flags & TASK_FLAG_PROTECTED)) {
#if TASK_TRACE_SPAWNS
        printf("Destroying '%s'\n", task->name);
#endif
        prev = TASK_REF_TO_ADDR(task->prevSibling);
        next = TASK_REF_TO_ADDR(task->nextLink);

        if (TASK_REF_IS_SET((struct TaskNode *)prev)) {
            if (TASK_REF_IS_SET((struct TaskNode *)next)) {
                if (task->cleanupFn != NULL) {
                    task->cleanupFn(task);
                }

                if (task == gTaskIterNext) {
                    gTaskIterNext = TASK_FOLLOWING(task);
                }

                // can only happen in (implicitly) recursive Tasks_Kill calls (from
                // task->dtor) in Tasks_KillByPriorityRange
                if (task == gTaskReapNext) {
                    gTaskReapNext = (struct TaskNode *)TASK_FOLLOWING(task);
                }

                prev = TASK_REF_TO_ADDR(task->prevSibling);
                next = TASK_REF_TO_ADDR(task->nextLink);
                ((struct TaskNode *)prev)->nextLink = next;
                ((struct TaskNode *)next)->prevSibling = prev;

                if (task->data != (IwramDataRef)NULL) {
#if TASK_WIPE_ON_DESTROY
                    // Clear previous task data, to circumvent use-after-free bugs
                    memset(TASK_PAYLOAD(task), 0, task->dataSize);
#endif
                    IwramHeap_Release(TASK_PAYLOAD(task));
                }

                gTaskSlotOrder[--gTaskCount] = task;
                task->parent = (TaskHandle)NULL;
                task->prevSibling = (TaskHandle)NULL;
                task->entryFn = Tasks_IdleMainC;
                task->priority = 0;
                task->flags = 0;
                task->data = (IwramDataRef)NULL;

            }
        }
    }
}

void Tasks_RunAll(void)
{
    gRunningTask = gTaskSlotOrder[0];
    if (!(gCoreFlags & FLAGS_PAUSE_LATCHED) && TASK_REF_IS_SET(gTaskSlotOrder[0])) {
        while (TASK_REF_IS_SET(gRunningTask)) {
            gTaskIterNext = (struct TaskNode *)TASK_REF_TO_ADDR(gRunningTask->nextLink);

            if (!(gRunningTask->flags & TASK_FLAG_SUSPENDED)) {
                gRunningTask->entryFn();
            }

            gRunningTask = gTaskIterNext;
            if (gSoundTickPending) {
                m4aSoundMain();
                gSoundTickPending = FALSE;
            }
        }
    } else if (TASK_REF_IS_SET(gTaskSlotOrder[0])) {
        while (TASK_REF_IS_SET(gRunningTask)) {
            gTaskIterNext = (struct TaskNode *)TASK_REF_TO_ADDR(gRunningTask->nextLink);

            if ((gRunningTask->flags & TASK_RUNS_WHILE_PAUSED) && !(gRunningTask->flags & TASK_FLAG_SUSPENDED)) {
                gRunningTask->entryFn();
            }

            gRunningTask = gTaskIterNext;
            if (gSoundTickPending) {
                m4aSoundMain();
                gSoundTickPending = FALSE;
            }
        }
    }
    gRunningTask = NULL;
    gTaskIterNext = NULL;
}

// TEMP: IwramHeap_Reserve/Free crash currently.
//       (Might be because of missing DMAs?)
void *IwramHeap_Reserve(u16 req)
{
    if (req == 0) {
        return NULL;
    }

    void *result = calloc(req, 1);
    assert(result != NULL);
    return result;
}

void IwramHeap_Release(void *p)
{
    if (p) {
#if TASK_TRACE_SPAWNS
        printf("IwramHeap_Release: %p\n", p);
#endif
        free(p);
    }
}

/* The function is probably for cleaning up the IWRAM nodes, but it's not working. */
static void UNUSED Tasks_CompactHeap(void)
{
    struct IwramBlockHeader *cur = (struct IwramBlockHeader *)&gIwramHeapArena[0];
    s32 curStateBackup;
    s32 i;
    IwramBlockRef nextNodeOffset;
    void *nextNodeSpace;
    void *space;

    while (TASK_REF_IS_SET((struct TaskNode *)IWRAM_REF_TO_ADDR(cur->nextLink))) {
        if (cur->state >= 0) {
            cur->nextLink += 0; // load again pls
            nextNodeOffset = cur->nextLink;
            if (((struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(cur->nextLink))->state >= 0) {
                cur->state += ((struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(cur->nextLink))->state;
                cur->nextLink = ((struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(cur->nextLink))->nextLink;
            } else {
                nextNodeSpace = (void *)(cur->nextLink + IWRAM_REF_TO_ADDR(offsetof(struct IwramBlockHeader, payload)));

                space = cur->payload;
                curStateBackup = cur->state;
                cur->state = ((struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(cur->nextLink))->state;

                cur->nextLink = ((struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(nextNodeOffset))->nextLink;
                for (i = 0; i < TASK_SLOT_LIMIT; i++) {
                    if (gTaskSlots[i].data == (IwramDataRef)(IwramBlockRef32)nextNodeSpace) {
                        gTaskSlots[i].data = (IwramDataRef)(uintptr_t)space;
                        break;
                    }
                }

                DmaCopy32(3, nextNodeSpace, space, cur->state + sizeof(struct IwramBlockHeader));
                {
                    struct IwramBlockHeader *newLoc = (struct IwramBlockHeader *)((u8 *)cur + cur->state);
                    newLoc->nextLink = cur->nextLink;
                    newLoc->state = curStateBackup;
                    cur = newLoc;
                    cur->nextLink = (IwramBlockRef32)cur; // will cause inf loop
                }
            }
        } else {
            cur = (struct IwramBlockHeader *)IWRAM_REF_TO_ADDR(cur->nextLink);
        }
    }
}

static struct TaskNode *Tasks_ClaimSlot(void)
{
    if (gTaskCount >= TASK_SLOT_LIMIT) {
        return NULL;
    } else {
        return gTaskSlotOrder[gTaskCount++];
    }
}

void Tasks_KillByPriorityRange(u16 lbound, u16 rbound)
{
    struct TaskNode *cur = gTaskSlotOrder[0];
    TaskHandle curOffset = (TaskHandle)(TaskHandle32)cur;
    while (curOffset != 0) {
        if (cur->priority >= lbound) {
            lbound = 0;
            while (cur->priority < rbound) {
                gTaskReapNext = (struct TaskNode *)TASK_FOLLOWING(cur);
                if (cur != gTaskSlotOrder[0] && cur != gTaskSlotOrder[1]) {
                    Tasks_Kill(cur);
                }
                cur = gTaskReapNext;

                if (TASK_REF_IS_EMPTY(cur)) {
                    break;
                }
                ++cur;
                --cur;
                gTaskReapNext += 0;
            }
            gTaskReapNext = NULL;
            return;
        }
        curOffset = cur->nextLink;
        cur = (struct TaskNode *)TASK_REF_TO_ADDR(curOffset);
    }
    gTaskReapNext = NULL;
}

static s32 IwramHeap_SumUsedBytes(void)
{
    s32 activeSize = 0;
    struct IwramBlockHeader *cur = (void *)gIwramHeapArena;
    struct IwramBlockHeader *next;
    while (1) {
        if (cur->state < 0) {
            activeSize -= cur->state;
        }
        next = (void *)TASK_FOLLOWING(cur);
        if (next == (void *)IWRAM_START) {
            break;
        }
        cur = next;
    }
    return activeSize;
}

static void Tasks_IdleMainA(void) { }

static void Tasks_IdleMainB(void) { }

static void Tasks_IdleMainC(void) { }
