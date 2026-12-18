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
#include "platform/shared/tilemap_store.h"

extern void StageController_EnterResults(void);
extern void MusManager_StopAndSuspend(void);

void BossFinal_Create(u8 *initArg)
{
    if (ModBosses_Has("boss_final")) {
        ModBosses_Spawn("boss_final", 1656, 150, initArg);
    }
}

void BossFinalPlayer_CbTransformHold(PlayerActor *p) { (void)p; }

void BossFinalPlayer_EnterTransformPose(PlayerActor *p)
{
    p->identityBits.animState = PAS_SUPER_SONIC_TRANSFORMATION_0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    PlayerState_AssignHandler(p, BossFinalPlayer_CbTransformHold);
    BossFinalPlayer_CbTransformHold(p);
}

void BossFinalPlayer_CbPoseHold(PlayerActor *p) { (void)p; }

void BossFinalPlayer_EnterCaughtPose(PlayerActor *p)
{
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.animState = PAS_FINAL_BOSS_CAUGHT;
    PlayerState_AssignHandler(p, BossFinalPlayer_CbPoseHold);
    BossFinalPlayer_CbPoseHold(p);
}

void BossFinalPlayer_EnterIdlePose(PlayerActor *p)
{
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.animState = PAS_IDLE;
    PlayerState_AssignHandler(p, BossFinalPlayer_CbPoseHold);
    BossFinalPlayer_CbPoseHold(p);
}

void BossFinalPlayer_CbCaughtHold(PlayerActor *p) { (void)p; }

void BossFinal_InitBg0(void)
{
    static BgLayerState sBgBody;

    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgControlRegs[0] = BGCNT_SCREENBASE(27) | BGCNT_CHARBASE(3) | BGCNT_TXT256x512 | BGCNT_16COLOR | BGCNT_PRIORITY(2);
    gBgFillTiles[0] = 0;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = 0xFF;
    gBgFillRects[0][3] = 0x20;

    CpuFill16(0, (void *)BG_SCREEN_ADDR(27), 0x1000);
    CpuFill32(0, &sBgBody, sizeof(sBgBody));
    sBgBody.tileGfx.dstAddr = BG_CHAR_ADDR(3);
    sBgBody.tileGfx.animId = 0;
    sBgBody.vramMap = BG_SCREEN_ADDR(27);
    sBgBody.mapAssetId = TILEMAP_HYPER_EGGROBO;
    sBgBody.viewTilesX = 256 / TILE_WIDTH;
    sBgBody.viewTilesY = 256 / TILE_WIDTH;
    sBgBody.paletteOffset = 0;
    sBgBody.flags = 0;
    BgLayer_RenderTilemap(&sBgBody);
    gBgLayerRuntimeOpts[0].hasWrapX = TRUE;
    gBgLayerRuntimeOpts[0].wrapX = FALSE;
    gBgLayerRuntimeOpts[0].hasWrapY = TRUE;
    gBgLayerRuntimeOpts[0].wrapY = FALSE;
    gDisplayControl |= DISPCNT_BG0_ON;
}

void BossFinal_SetBg0Scroll(s32 worldX, s32 worldY, bool32 visible)
{
    if (visible) {
        s32 sx = 128 - (worldX - gCameraState.x);
        s32 sy = 128 - (worldY - gCameraState.y);
        gDisplayControl |= DISPCNT_BG0_ON;
        gBgScrollShadow[0][0] = sx;
        gBgScrollShadow[0][1] = sy;
        gBgLayerRuntimeOpts[0].hasWrapX = TRUE;
        gBgLayerRuntimeOpts[0].wrapX = FALSE;
        gBgLayerRuntimeOpts[0].hasWrapY = TRUE;
        gBgLayerRuntimeOpts[0].wrapY = FALSE;
        gBgLayerRuntimeOpts[0].hasScrollX = TRUE;
        gBgLayerRuntimeOpts[0].scrollX = sx;
        gBgLayerRuntimeOpts[0].hasScrollY = TRUE;
        gBgLayerRuntimeOpts[0].scrollY = sy;
    } else {
        gDisplayControl &= ~DISPCNT_BG0_ON;
        gBgScrollShadow[0][0] = 0;
        gBgScrollShadow[0][1] = 0;
        gBgLayerRuntimeOpts[0].hasScrollX = FALSE;
        gBgLayerRuntimeOpts[0].hasScrollY = FALSE;
    }
}

void BossFinal_TriggerEnding(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];

    p->hurtGraceFrames = 0;
    partner->hurtGraceFrames = 0;
    gDisplayControl &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_BG0_ON);
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    CpuFill16(0, &gBgLayerRuntimeOpts[0], sizeof(gBgLayerRuntimeOpts[0]));
    gWindowRegs[WINREG_WININ] = 0;
    gWindowRegs[WINREG_WINOUT] = 0;
    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;
    MusManager_StopAndSuspend();
    gStageData.zone = 7;
    StageController_EnterResults();
    partner->identityBits.character = CHARACTER_TAILS;
}
