#include "global.h"
#include "core.h"
#include "constants/zones.h"
#include "game/sa3/bosses/eggman_escape.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_bosses.h"

Task *CreateGemerl(u8 *param0, s32 worldX, s32 worldY)
{
    if (gStageData.zone == ZONE_FINAL) {
        gStageData.act = 3;
    }
    SetFixedRandomIfTimeAttackMode();
    return ModBosses_Spawn("gemerl", worldX, worldY, param0);
}
