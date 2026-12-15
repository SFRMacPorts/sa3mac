#include "global.h"
#include "core.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/sa3/bosses/boss_extra.h"
#include "game/sa3/bosses/eggman_escape.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/move_states.h"
#include "platform/shared/mod_bosses.h"

extern void sub_8010C58(Player *p);
extern void sub_805602C(void);

static PlayerUnk148 sLuaSonicUnk148;
static PlayerUnk148 sLuaEggmanUnk148;

typedef struct {
    s16 timer;
    u8 stage;
} LuaExtraEndingTask;

void CreateUltimateGemerlBoss(void)
{
    if (ModBosses_Has("boss_extra")) {
        Player *partner = &gPlayers[PLAYER_2];
        Sprite *s;
        memset(&sLuaSonicUnk148, 0, sizeof(sLuaSonicUnk148));
        memset(&sLuaEggmanUnk148, 0, sizeof(sLuaEggmanUnk148));
        gPlayers[PLAYER_1].unk148.ptr = &sLuaSonicUnk148;
        partner->unk148.ptr = &sLuaEggmanUnk148;
        sLuaEggmanUnk148.b.unk8 = 0;
        sLuaEggmanUnk148.d.someAnim0 = 300;
        s = &sLuaEggmanUnk148.d.s;
        s->anim = ANIM_EGGMAN_SIDE;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(17);
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;
        s->frameFlags = 0x1400;
        s->x = I(partner->qWorldX) - gCamera.x;
        s->y = I(partner->qWorldY) - gCamera.y;
        UpdateSpriteAnimation(s);

        gBgScrollRegs[0][0] = 104;
        gBgScrollRegs[0][1] = 48;
        gDispCnt &= ~DISPCNT_BG0_ON;
        gCamera.SA2_LABEL(unk50) |= 1;
        SetFixedRandomIfTimeAttackMode();
        ModBosses_Spawn("boss_extra", gCamera.x + (s32)DISPLAY_WIDTH - 40, gCamera.y + (s32)DISPLAY_CENTER_Y, NULL);
    }
}

void BossExtra_KillZeroRings(void)
{
    if (gStageData.unk4 != 7) {
        if (!(gPlayers[PLAYER_1].moveState & MOVESTATE_DEAD)) {
            SetPlayerCallback(&gPlayers[PLAYER_1], sub_80105F0);
        }
        if (!(gPlayers[PLAYER_2].moveState & MOVESTATE_DEAD)) {
            SetPlayerCallback(&gPlayers[PLAYER_2], sub_80105F0);
        }
    }
}

bool32 BossExtra_CheckEggmanShellHit(f32 coreX, f32 coreY, s16 x1, s16 y1, s16 x2, s16 y2)
{
    Player *partner = &gPlayers[PLAYER_2];
    Hitbox rec;

    if ((partner->moveState & MOVESTATE_DEAD) || sLuaEggmanUnk148.b.unk8 == 0) {
        return FALSE;
    }
    rec.b.left = x1;
    rec.b.top = y1;
    rec.b.right = x2;
    rec.b.bottom = y2;

    if (partner->spriteInfoBody != NULL && partner->spriteInfoBody->s.hitboxes[1].index != -1) {
        if (HB_COLLISION((s32)coreX, (s32)coreY, rec.b, I(partner->qWorldX) + gCamera.unk6A, I(partner->qWorldY),
                         partner->spriteInfoBody->s.hitboxes[1].b)) {
            sub_8010C58(partner);
            return TRUE;
        }
    } else {
        Rect16 bodyBox = { (s16)(-partner->spriteOffsetX), (s16)(-partner->spriteOffsetY), (s16)partner->spriteOffsetX,
                           (s16)partner->spriteOffsetY };
        if (HB_COLLISION((s32)coreX, (s32)coreY, rec.b, I(partner->qWorldX) + gCamera.unk6A, I(partner->qWorldY), bodyBox)) {
            sub_8010C58(partner);
            return TRUE;
        }
    }
    return FALSE;
}

static void Task_LuaExtraEndingFade(void)
{
    LuaExtraEndingTask *et = TASK_DATA(gCurTask);

    if (et->stage == 0) {
        if (--et->timer <= 0) {
            gBldRegs.bldY += 1;
            if (gBldRegs.bldY >= 0x10) {
                gBldRegs.bldY = 0x10;
                et->stage = 1;
            } else {
                et->timer = 8;
            }
        }
    } else {
        sub_805602C();
        TaskDestroy(gCurTask);
    }
}

void BossExtra_TriggerEnding(void)
{
    Task *t;
    LuaExtraEndingTask *et;

    ModBosses_ClearLoopRegion();
    if (gDispCnt & DISPCNT_WIN0_ON) {
        gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_BG0_ON);
        gWinRegs[WINREG_WININ] = 0;
        gWinRegs[WINREG_WINOUT] = 0;
        gFlags &= ~4;
    }
    gStageData.unk4 = 6;
    gPlayers[PLAYER_1].moveState |= MOVESTATE_IGNORE_INPUT;
    gPlayers[PLAYER_2].moveState |= MOVESTATE_IGNORE_INPUT;
    gBldRegs.bldCnt = 0x3FBF;
    gBldRegs.bldAlpha = 8;
    gBldRegs.bldY = 0;
    gMusicManagerState.fadeoutSpeed = 0x140;

    t = TaskCreate(Task_LuaExtraEndingFade, sizeof(LuaExtraEndingTask), 0x3100U, 0U, NULL);
    if (t != NULL) {
        et = TASK_DATA(t);
        et->timer = 8;
        et->stage = 0;
    } else {
        sub_805602C();
    }
}
