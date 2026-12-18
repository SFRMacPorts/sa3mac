#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"
#include "game/sa3/stage/stage.h"
#include "game/sa3/bosses/eggman_escape.h"

TaskNode *CreateEggmanEscape(u8 *param0, s32 worldX, s32 worldY)
{
    return ModBosses_Spawn("eggman_escape", worldX, worldY, param0);
}

void BossCommon_DispatchCoopEvent(u8 *param0, s16 param1)
{
    ModBosses_OnMpSync(param0, param1);
}

bool32 BossCommon_IsCheeseColliding(SpriteInstance *s)
{
    CheeseFollower *cheese = TASK_PAYLOAD(gStageData.cheeseTask);
    SpriteInstance *sprCheese = (SpriteInstance *)&cheese->s;

    if ((s->hitboxSlots[0].index != -1) && (sprCheese->hitboxSlots[1].index != -1)) {
        if (DBOX_OVERLAP(s->x, s->y, s->hitboxSlots[0].bounds, sprCheese->x, sprCheese->y, sprCheese->hitboxSlots[1].bounds)) {
            return 1;
        }
    }

    return 0;
}

void BossCommon_SeedCoopRandom(void)
{
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        u32 zone = gStageData.zone;
        u32 fixedRng = (zone * 1000) + zone;
        gRngState = fixedRng;
    }
}
