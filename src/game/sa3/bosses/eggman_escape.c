#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"
#include "game/sa3/stage/stage.h"
#include "game/sa3/bosses/eggman_escape.h"

Task *CreateEggmanEscape(u8 *param0, s32 worldX, s32 worldY)
{
    return ModBosses_Spawn("eggman_escape", worldX, worldY, param0);
}

void sub_807A0E8(u8 *param0, s16 param1)
{
    ModBosses_OnMpSync(param0, param1);
}

bool32 IsCollidingWithCheese(Sprite *s)
{
    Cheese *cheese = TASK_DATA(gStageData.taskCheese);
    Sprite *sprCheese = (Sprite *)&cheese->s;

    if ((s->hitboxes[0].index != -1) && (sprCheese->hitboxes[1].index != -1)) {
        if (HB_COLLISION(s->x, s->y, s->hitboxes[0].b, sprCheese->x, sprCheese->y, sprCheese->hitboxes[1].b)) {
            return 1;
        }
    }

    return 0;
}

void SetFixedRandomIfTimeAttackMode(void)
{
    if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
        u32 zone = gStageData.zone;
        u32 fixedRng = (zone * 1000) + zone;
        gPseudoRandom = fixedRng;
    }
}
