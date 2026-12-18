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

extern void PlayerExtraBoss_EnterBounceBack(PlayerActor *p);
extern void ExtraClear_Create(void);

static PlayerExtraBossState sLuaSonicUnk148;
static PlayerExtraBossState sLuaEggmanUnk148;

typedef struct {
    s16 timer;
    u8 stage;
} LuaExtraEndingTask;

void BossExtra_Create(void)
{
    if (ModBosses_Has("boss_extra")) {
        PlayerActor *partner = &gPlayers[PLAYER_SLOT_B];
        SpriteInstance *s;
        memset(&sLuaSonicUnk148, 0, sizeof(sLuaSonicUnk148));
        memset(&sLuaEggmanUnk148, 0, sizeof(sLuaEggmanUnk148));
        gPlayers[PLAYER_SLOT_A].moveScratch.bossData = &sLuaSonicUnk148;
        partner->moveScratch.bossData = &sLuaEggmanUnk148;
        sLuaEggmanUnk148.eggmobile.isAttacking = 0;
        sLuaEggmanUnk148.eggmobileSprite.lastAnimState = 300;
        s = &sLuaEggmanUnk148.eggmobileSprite.s;
        s->animId = ANIMATION_EGGMAN_SIDE;
        s->variant = 0;
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS(17);
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;
        s->frameFlags = 0x1400;
        s->x = I(partner->qWorldX) - gCameraState.x;
        s->y = I(partner->qWorldY) - gCameraState.y;
        SpriteAnim_Step(s);

        gBgScrollShadow[0][0] = 104;
        gBgScrollShadow[0][1] = 48;
        gDisplayControl &= ~DISPCNT_BG0_ON;
        gCameraState.targetLockFlags |= 1;
        BossCommon_SeedCoopRandom();
        ModBosses_Spawn("boss_extra", gCameraState.x + (s32)DISPLAY_WIDTH - 40, gCameraState.y + (s32)DISPLAY_CENTER_Y, NULL);
    }
}

void BossExtra_KillZeroRings(void)
{
    if (gStageData.stageState != STAGE_STATE_GAME_OVER) {
        if (!(gPlayers[PLAYER_SLOT_A].moveState & MOVE_FLAG_DEAD)) {
            PlayerState_AssignHandler(&gPlayers[PLAYER_SLOT_A], PlayerExtraBoss_StartDeath);
        }
        if (!(gPlayers[PLAYER_SLOT_B].moveState & MOVE_FLAG_DEAD)) {
            PlayerState_AssignHandler(&gPlayers[PLAYER_SLOT_B], PlayerExtraBoss_StartDeath);
        }
    }
}

bool32 BossExtra_CheckEggmanShellHit(f32 coreX, f32 coreY, s16 x1, s16 y1, s16 x2, s16 y2)
{
    PlayerActor *partner = &gPlayers[PLAYER_SLOT_B];
    HitboxSlot rec;

    if ((partner->moveState & MOVE_FLAG_DEAD) || sLuaEggmanUnk148.eggmobile.isAttacking == 0) {
        return FALSE;
    }
    rec.bounds.xMin = x1;
    rec.bounds.yMin = y1;
    rec.bounds.xMax = x2;
    rec.bounds.yMax = y2;

    if (partner->bodyDraw != NULL && partner->bodyDraw->s.hitboxSlots[1].index != -1) {
        if (DBOX_OVERLAP((s32)coreX, (s32)coreY, rec.bounds, I(partner->qWorldX) + gCameraState.wrapDeltaX, I(partner->qWorldY),
                         partner->bodyDraw->s.hitboxSlots[1].bounds)) {
            PlayerExtraBoss_EnterBounceBack(partner);
            return TRUE;
        }
    } else {
        Rect16 bodyBox = { (s16)(-partner->spriteOffsetX), (s16)(-partner->spriteOffsetY), (s16)partner->spriteOffsetX,
                           (s16)partner->spriteOffsetY };
        if (DBOX_OVERLAP((s32)coreX, (s32)coreY, rec.bounds, I(partner->qWorldX) + gCameraState.wrapDeltaX, I(partner->qWorldY), bodyBox)) {
            PlayerExtraBoss_EnterBounceBack(partner);
            return TRUE;
        }
    }
    return FALSE;
}

static void Task_LuaExtraEndingFade(void)
{
    LuaExtraEndingTask *et = TASK_PAYLOAD(gRunningTask);

    if (et->stage == 0) {
        if (--et->timer <= 0) {
            gBlendRegs.fadeAmount += 1;
            if (gBlendRegs.fadeAmount >= 0x10) {
                gBlendRegs.fadeAmount = 0x10;
                et->stage = 1;
            } else {
                et->timer = 8;
            }
        }
    } else {
        ExtraClear_Create();
        Tasks_Kill(gRunningTask);
    }
}

void BossExtra_TriggerEnding(void)
{
    TaskNode *t;
    LuaExtraEndingTask *et;

    ModBosses_ClearLoopRegion();
    if (gDisplayControl & DISPCNT_WIN0_ON) {
        gDisplayControl &= ~(DISPCNT_WIN0_ON | DISPCNT_BG0_ON);
        gWindowRegs[WINREG_WININ] = 0;
        gWindowRegs[WINREG_WINOUT] = 0;
        gCoreFlags &= ~4;
    }
    gStageData.stageState = STAGE_STATE_RESULTS;
    gPlayers[PLAYER_SLOT_A].moveState |= MOVE_FLAG_IGNORE_INPUT;
    gPlayers[PLAYER_SLOT_B].moveState |= MOVE_FLAG_IGNORE_INPUT;
    gBlendRegs.ctrlBits = 0x3FBF;
    gBlendRegs.alphaWeights = 8;
    gBlendRegs.fadeAmount = 0;
    gMusManagerRequests.fadeRequestSpeed = 0x140;

    t = Tasks_Spawn(Task_LuaExtraEndingFade, sizeof(LuaExtraEndingTask), 0x3100U, 0U, NULL);
    if (t != NULL) {
        et = TASK_PAYLOAD(t);
        et->timer = 8;
        et->stage = 0;
    } else {
        ExtraClear_Create();
    }
}
