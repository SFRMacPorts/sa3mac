#include "task.h"

void BossFinal_TaskWatcher(void);
void BossFinal_Create(void *initArg);

// Seems to be a watcher task used for debugging?
// The function creates the real BossFinal_Create and return a TaskNode that does nothing.
struct TaskNode *BossFinal_StartWithWatcher(void *bossInitArg)
{
    BossFinal_Create(bossInitArg);

    return Tasks_Spawn(BossFinal_TaskWatcher, 0, 0xF000, 0, NULL);
}

void BossFinal_StubReturn(void) { }
void BossFinal_TaskWatcher(void) { }
