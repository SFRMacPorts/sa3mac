#include "global.h"
#include "core.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_bosses.h"

// NOTE: There is also an enemy in the Sonic universe called "Egg Chaser",
//       so we call it Boss5Chaser, to differentiate it.
TaskNode *Boss5_Create(u8 *bossPhase, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_5")) {
        return ModBosses_Spawn("boss_5", worldX + 4, worldY, bossPhase);
    }
    return NULL;
}

bool8 Test_InspectEggChaser(s32 *outBossY, s32 *outMaceY, s32 outChainY[8], s32 *outPlatCount, s32 *outMinPlatY, s32 *outMaxPlatY,
                            u8 *outWrappedY, bool8 *outInCombat)
{
    if (gStageData.bossTask == NULL) {
        return FALSE;
    }
    if (ModBosses_IsLuaTask(gStageData.bossTask)) {
        return ModBosses_InspectEggChaser(outBossY, outMaceY, outChainY, outPlatCount, outMinPlatY, outMaxPlatY, outWrappedY,
                                          outInCombat)
            ? TRUE
            : FALSE;
    }
    return FALSE;
}
