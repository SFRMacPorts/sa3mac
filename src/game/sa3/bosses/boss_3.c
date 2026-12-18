#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Boss3_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_3")) {
        return ModBosses_Spawn("boss_3", worldX, worldY, bossPhase);
    }
    return NULL;
}
