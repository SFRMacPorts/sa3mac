/* Task Module based on ./src/task.c from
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

static void TaskMainDummy1(void);
static void TaskMainDummy2(void);
static void TaskMainDummy3(void);
static struct Task *TaskGetNextSlot(void);

u32 TasksInit(void)
{
    struct Task *cur;
    struct IwramNode *heapRoot;
    s32 i;
    gCurTask = NULL;
    gNextTask = NULL;
    gNumTasks = 0;

    gNextTaskToCheckForDestruction = NULL;

    DmaFill32(3, 0, gTasks, sizeof(gTasks));

    for (i = 0; i < MAX_TASK_NUM; ++i)
        gTaskPtrs[i] = &gTasks[i];

    cur = TaskGetNextSlot();
    if (!cur) {
        return 0;
    }

    cur->main = TaskMainDummy1;
    cur->priority = 0;
    cur->flags = 0;
    cur->parent = (TaskPtr32)NULL;
    cur->prev = (TaskPtr32)NULL;
    cur->next = (TaskPtr32)TaskGetNextSlot();
#if ENABLE_TASK_LOGGING
    cur->name = "TaskMainDummy1";
#endif

    if (TASK_IS_NULL((void *)TASK_PTR(cur->next))) {
        return 0;
    }

    ((struct Task *)TASK_PTR(cur->next))->prev = (TaskPtr32)cur;
    cur = (struct Task *)TASK_PTR(cur->next);
    cur->main = TaskMainDummy2;
    cur->priority = 0xffff;
    cur->flags = 0;
    cur->parent = 0;
    cur->next = 0;
#if ENABLE_TASK_LOGGING
    cur->name = "TaskMainDummy2";
#endif
    gEmptyTask.parent = 0;
    gEmptyTask.prev = 0;
    gEmptyTask.next = 0;
    gEmptyTask.data = (IwramData)(uintptr_t)iwram_end;
#if ENABLE_TASK_LOGGING
    gEmptyTask.name = NULL;
#endif
    // initialize IWRAM heap -- a huge node
    heapRoot = (struct IwramNode *)&gIwramHeap[0];
    heapRoot->next = 0;
    heapRoot->state = sizeof(gIwramHeap);
    return 1;
}

#ifdef TaskCreate
#undef TaskCreate
#endif

#if ENABLE_TASK_LOGGING
struct Task *TaskCreate(TaskMain taskMain, u16 structSize, u16 priority, u16 flags, TaskDestructor taskDestructor, const char *name)
#else
struct Task *TaskCreate(TaskMain taskMain, u16 structSize, u16 priority, u16 flags, TaskDestructor taskDestructor)
#endif
{
    struct Task *slow;
    struct Task *task;
    TaskPtr fast;

    task = NULL;
    slow = NULL;

    if (gNumTasks < MAX_TASK_NUM) {
        struct Task *nextSlot = gTaskPtrs[gNumTasks++];
        task = nextSlot;
    }

    if (task == NULL) {
        return &gEmptyTask;
    }

    task->main = taskMain;
    task->dtor = taskDestructor;
    task->priority = priority;
    task->flags = flags;
    task->data = (IwramData)(uintptr_t)IwramMalloc(structSize);
#if CLEAR_TASK_MEMORY_ON_DESTROY
    task->dataSize = (task->data != (TaskPtr32)NULL) ? structSize : 0;
#endif
    task->parent = (TaskPtr32)gCurTask;
#if ENABLE_TASK_LOGGING
    task->name = name;
#endif

    // insert the task
    slow = gTaskPtrs[0];
    fast = slow->next;
    while (TASK_IS_NOT_NULL((void *)TASK_PTR(fast))) {
        if (((struct Task *)TASK_PTR(fast))->priority > priority) {
            ((struct Task *)TASK_PTR(fast))->prev = (TaskPtr32)task;
            task->next = slow->next;
            task->prev = (TaskPtr32)slow;
            slow->next = (TaskPtr32)task;
            break;
        }
        slow = (struct Task *)TASK_PTR(fast);
        fast = ((struct Task *)TASK_PTR(fast))->next;
    }
    return task;
}

void TaskDestroy(struct Task *task)
{
    TaskPtr32 next, prev;
    if (!(task->flags & TASK_DESTROY_DISABLED)) {
#if ENABLE_TASK_LOGGING
        printf("Destroying '%s'\n", task->name);
#endif
        prev = TASK_PTR(task->prev);
        next = TASK_PTR(task->next);

        if (TASK_IS_NOT_NULL((struct Task *)prev)) {
            if (TASK_IS_NOT_NULL((struct Task *)next)) {
                if (task->dtor != NULL) {
                    task->dtor(task);
                }

                if (task == gNextTask) {
                    gNextTask = TASK_NEXT(task);
                }

                // can only happen in (implicitly) recursive TaskDestroy calls (from
                // task->dtor) in TasksDestroyInPriorityRange
                if (task == gNextTaskToCheckForDestruction) {
                    gNextTaskToCheckForDestruction = (struct Task *)TASK_NEXT(task);
                }

                prev = TASK_PTR(task->prev);
                next = TASK_PTR(task->next);
                ((struct Task *)prev)->next = next;
                ((struct Task *)next)->prev = prev;

                if (task->data != (IwramData)NULL) {
#if CLEAR_TASK_MEMORY_ON_DESTROY
                    // Clear previous task data, to circumvent use-after-free bugs
                    memset(TASK_DATA(task), 0, task->dataSize);
#endif
                    IwramFree(TASK_DATA(task));
                }

                gTaskPtrs[--gNumTasks] = task;
                task->parent = (TaskPtr)NULL;
                task->prev = (TaskPtr)NULL;
                task->main = TaskMainDummy3;
                task->priority = 0;
                task->flags = 0;
                task->data = (IwramData)NULL;

            }
        }
    }
}

void TasksExec(void)
{
    gCurTask = gTaskPtrs[0];
    if (!(gFlags & FLAGS_800) && TASK_IS_NOT_NULL(gTaskPtrs[0])) {
        while (TASK_IS_NOT_NULL(gCurTask)) {
            gNextTask = (struct Task *)TASK_PTR(gCurTask->next);

            if (!(gCurTask->flags & TASK_INACTIVE)) {
                gCurTask->main();
            }

            gCurTask = gNextTask;
            if (gExecSoundMain) {
                m4aSoundMain();
                gExecSoundMain = FALSE;
            }
        }
    } else if (TASK_IS_NOT_NULL(gTaskPtrs[0])) {
        while (TASK_IS_NOT_NULL(gCurTask)) {
            gNextTask = (struct Task *)TASK_PTR(gCurTask->next);

            if ((gCurTask->flags & TASK_x0004) && !(gCurTask->flags & TASK_INACTIVE)) {
                gCurTask->main();
            }

            gCurTask = gNextTask;
            if (gExecSoundMain) {
                m4aSoundMain();
                gExecSoundMain = FALSE;
            }
        }
    }
    gCurTask = NULL;
    gNextTask = NULL;
}

// TEMP: IwramMalloc/Free crash currently.
//       (Might be because of missing DMAs?)
void *IwramMalloc(u16 req)
{
    if (req == 0) {
        return NULL;
    }

    void *result = calloc(req, 1);
    assert(result != NULL);
    return result;
}

void IwramFree(void *p)
{
    if (p) {
#if ENABLE_TASK_LOGGING
        printf("IwramFree: %p\n", p);
#endif
        free(p);
    }
}

/* The function is probably for cleaning up the IWRAM nodes, but it's not working. */
static void UNUSED SA2_LABEL(sub_80028DC)(void)
{
    struct IwramNode *cur = (struct IwramNode *)&gIwramHeap[0];
    s32 curStateBackup;
    s32 i;
    IwramNodePtr nextNodeOffset;
    void *nextNodeSpace;
    void *space;

    while (TASK_IS_NOT_NULL((struct Task *)IWRAM_PTR(cur->next))) {
        if (cur->state >= 0) {
            cur->next += 0; // load again pls
            nextNodeOffset = cur->next;
            if (((struct IwramNode *)IWRAM_PTR(cur->next))->state >= 0) {
                cur->state += ((struct IwramNode *)IWRAM_PTR(cur->next))->state;
                cur->next = ((struct IwramNode *)IWRAM_PTR(cur->next))->next;
            } else {
                nextNodeSpace = (void *)(cur->next + IWRAM_PTR(offsetof(struct IwramNode, space)));

                space = cur->space;
                curStateBackup = cur->state;
                cur->state = ((struct IwramNode *)IWRAM_PTR(cur->next))->state;

                cur->next = ((struct IwramNode *)IWRAM_PTR(nextNodeOffset))->next;
                for (i = 0; i < MAX_TASK_NUM; i++) {
                    if (gTasks[i].data == (IwramData)(IwramNodePtr32)nextNodeSpace) {
                        gTasks[i].data = (IwramData)(uintptr_t)space;
                        break;
                    }
                }

                DmaCopy32(3, nextNodeSpace, space, cur->state + sizeof(struct IwramNode));
                {
                    struct IwramNode *newLoc = (struct IwramNode *)((u8 *)cur + cur->state);
                    newLoc->next = cur->next;
                    newLoc->state = curStateBackup;
                    cur = newLoc;
                    cur->next = (IwramNodePtr32)cur; // will cause inf loop
                }
            }
        } else {
            cur = (struct IwramNode *)IWRAM_PTR(cur->next);
        }
    }
}

static struct Task *TaskGetNextSlot(void)
{
    if (gNumTasks >= MAX_TASK_NUM) {
        return NULL;
    } else {
        return gTaskPtrs[gNumTasks++];
    }
}

void TasksDestroyInPriorityRange(u16 lbound, u16 rbound)
{
    struct Task *cur = gTaskPtrs[0];
    TaskPtr curOffset = (TaskPtr)(TaskPtr32)cur;
    while (curOffset != 0) {
        if (cur->priority >= lbound) {
            lbound = 0;
            while (cur->priority < rbound) {
                gNextTaskToCheckForDestruction = (struct Task *)TASK_NEXT(cur);
                if (cur != gTaskPtrs[0] && cur != gTaskPtrs[1]) {
                    TaskDestroy(cur);
                }
                cur = gNextTaskToCheckForDestruction;

                if (TASK_IS_NULL(cur)) {
                    break;
                }
                ++cur;
                --cur;
                gNextTaskToCheckForDestruction += 0;
            }
            gNextTaskToCheckForDestruction = NULL;
            return;
        }
        curOffset = cur->next;
        cur = (struct Task *)TASK_PTR(curOffset);
    }
    gNextTaskToCheckForDestruction = NULL;
}

static s32 IwramActiveNodeTotalSize(void)
{
    s32 activeSize = 0;
    struct IwramNode *cur = (void *)gIwramHeap;
    struct IwramNode *next;
    while (1) {
        if (cur->state < 0) {
            activeSize -= cur->state;
        }
        next = (void *)TASK_NEXT(cur);
        if (next == (void *)IWRAM_START) {
            break;
        }
        cur = next;
    }
    return activeSize;
}

static void TaskMainDummy1(void) { }

static void TaskMainDummy2(void) { }

static void TaskMainDummy3(void) { }
