#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Boss4_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    (void)worldX;
    if (ModBosses_Has("boss_4")) {
        return ModBosses_Spawn("boss_4", 1488, worldY, bossPhase);
    }
    return NULL;
}
