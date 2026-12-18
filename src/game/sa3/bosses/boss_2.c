#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

// Officially called: "Egg Ball No. 2"
TaskNode *Boss2_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_2")) {
        return ModBosses_Spawn("boss_2", worldX, worldY, bossPhase);
    }
    return NULL;
}
