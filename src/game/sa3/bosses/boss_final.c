#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "constants/move_states.h"
#include "constants/tilemaps.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_player_states.h"

extern void sub_8002508(void);
extern void sub_80299FC(void);

typedef struct {
    s16 timer;
} LuaFinalEndingTask;

void CreateHyperEggRobo(u8 *arg0)
{
    if (ModBosses_Has("boss_final")) {
        ModBosses_Spawn("boss_final", 1656, 150, arg0);
    }
}

void PlayerCB_808183C(Player *p) { (void)p; }

void PlayerCB_8081810(Player *p)
{
    p->charFlags.anim0 = 0x125;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    SetPlayerCallback(p, PlayerCB_808183C);
    PlayerCB_808183C(p);
}

void PlayerCB_8081894(Player *p) { (void)p; }

void PlayerCB_8081840(Player *p)
{
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.anim0 = 0x96;
    SetPlayerCallback(p, PlayerCB_8081894);
    PlayerCB_8081894(p);
}

void PlayerCB_808186C(Player *p)
{
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.anim0 = 0;
    SetPlayerCallback(p, PlayerCB_8081894);
    PlayerCB_8081894(p);
}

void PlayerCB_80819BC(Player *p) { (void)p; }

void BossFinal_InitBg0(void)
{
    static Background sBgBody;

    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBgCntRegs[0] = BGCNT_SCREENBASE(27) | BGCNT_CHARBASE(3) | BGCNT_TXT256x512 | BGCNT_16COLOR | BGCNT_PRIORITY(2);
    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x20;

    CpuFill32(0, &sBgBody, sizeof(sBgBody));
    sBgBody.graphics.dest = BG_CHAR_ADDR(3);
    sBgBody.graphics.anim = 0;
    sBgBody.layoutVram = BG_SCREEN_ADDR(27);
    sBgBody.tilemapId = TM_HYPER_EGGROBO;
    sBgBody.targetTilesX = 256 / TILE_WIDTH;
    sBgBody.targetTilesY = 256 / TILE_WIDTH;
    sBgBody.paletteOffset = 0;
    sBgBody.flags = 0;
    DrawBackground(&sBgBody);
    gDispCnt |= DISPCNT_BG0_ON;
}

void BossFinal_SetBg0Scroll(s32 worldX, s32 worldY, bool32 visible)
{
    if (visible) {
        gDispCnt |= DISPCNT_BG0_ON;
        gBgScrollRegs[0][0] = 128 - (worldX - gCamera.x);
        gBgScrollRegs[0][1] = 128 - (worldY - gCamera.y);
    } else {
        gDispCnt &= ~DISPCNT_BG0_ON;
        gBgScrollRegs[0][0] = 0;
        gBgScrollRegs[0][1] = 0;
    }
}

static void Task_LuaFinalEndingFade(void)
{
    LuaFinalEndingTask *et = TASK_DATA(gCurTask);
    u8 i;

    for (i = 0; i < 4; i++) {
        gPlayers[i].idleAndCamCounter = 0x168;
    }

    if ((et->timer & 1) && gBldRegs.bldY < 0x10) {
        gBldRegs.bldY += 1;
    }
    if (--et->timer <= 0) {
        Player *p = &gPlayers[gStageData.playerIndex];
        p->framesInvulnerable = 0;
        gPlayers[p->charFlags.partnerIndex].framesInvulnerable = 0;
        gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_BG0_ON);
        gBgScrollRegs[0][0] = 0;
        gBgScrollRegs[0][1] = 0;
        gBldRegs.bldCnt = 0x3FBF;
        gBldRegs.bldAlpha = 8;
        gBldRegs.bldY = 0x10;
        if (CURRENT_GAME_MODE == GAME_MODE_SINGLE_PLAYER) {
            gPlayers[1].moveState &= ~MOVESTATE_DEAD;
            ModPlayerState_Enter(&gPlayers[PLAYER_2], "shared.ground");
            gPlayers[1].qWorldX = gPlayers[PLAYER_1].qWorldX;
            gPlayers[1].qWorldY = gPlayers[PLAYER_1].qWorldY;
            gPlayers[1].layer = gPlayers[PLAYER_1].layer;
        }
        sub_80299FC();
        gStageData.zone = 7;
        sub_8002508();
        TaskDestroy(gCurTask);
    }
}

void BossFinal_TriggerEnding(void)
{
    struct Task *t = TaskCreate(Task_LuaFinalEndingFade, sizeof(LuaFinalEndingTask), 0x2100U, 0U, NULL);
    LuaFinalEndingTask *et;

    gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_BG0_ON);
    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBldRegs.bldCnt = 0x3FBF;
    gBldRegs.bldAlpha = 8;
    gBldRegs.bldY = 0;
    gMusicManagerState.fadeoutSpeed = Q(1.25);

    if (t != NULL) {
        et = TASK_DATA(t);
        et->timer = 32;
    } else {
        sub_80299FC();
        gStageData.zone = 7;
        sub_8002508();
    }
}
