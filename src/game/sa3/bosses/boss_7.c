#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Boss7_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    (void)worldX;
    (void)worldY;
    if (ModBosses_Has("boss_7")) {
        return ModBosses_Spawn("boss_7", 0x408, 0x249, bossPhase);
    }
    return NULL;
}
