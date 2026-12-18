#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Boss1_Create(u8 *phasePtr, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_1")) {
        return ModBosses_Spawn("boss_1", worldX, worldY, phasePtr);
    }
    return NULL;
}
