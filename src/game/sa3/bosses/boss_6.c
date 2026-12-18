#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Boss6_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_6")) {
        return ModBosses_Spawn("boss_6", worldX + 4, worldY, bossPhase);
    }
    return NULL;
}
