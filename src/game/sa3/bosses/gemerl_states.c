#include "global.h"
#include "core.h"
#include "constants/zones.h"
#include "game/sa3/bosses/eggman_escape.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_bosses.h"

TaskNode *Gemerl_Create(u8 *controlFlag, s32 worldX, s32 worldY)
{
    if (gStageData.zone == ZONE_INDEX_FINALE) {
        gStageData.act = 3;
    }
    BossCommon_SeedCoopRandom();
    return ModBosses_Spawn("gemerl", worldX, worldY, controlFlag);
}
