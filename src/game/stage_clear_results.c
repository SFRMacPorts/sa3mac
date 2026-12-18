#include <stdio.h>
#include <string.h>

#include "global.h"
#include "platform/shared/video_config.h"
#include "core.h"
#include "color.h"
#include "trig.h"
#include "flags.h"
#include "malloc_ewram.h"
#include "lib/m4a/m4a.h"
#include "stage_entry.h"
#include "game/stage_clear_results.h"
#include "game/game.h"
#include "game/game_over.h"
#include "game/main_menu.h"
#include "game/screen_fade.h"
#include "game/shared/stage/intro.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/tilemaps.h"
#include "lauxlib.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_endings.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "game/shared/stage/player.h"

/* TODO: Cleanup declarations and *possibly* split this module.
         (but not before documenting what all this is!) */

void BossClear_InitFloorBackground(BossClearScene *strc220);
void BossClear_UpdateFloor(void);
void BossClear_TaskHoldIntro(void);
void BossClear_TaskFloorBounce(void);
void BossClear_TaskFloorSpinUp(void);
void BossClear_TaskHover(void);
void BossClear_TaskCreateTally(void);
void BossClear_TaskPanFloor(void);
void BossClear_DrawCharactersTransformed(void);
void SpecialStageEntry_TaskEnter(void);
void BossClear_TaskLeapOut(void);
void BossClear_TaskCrouch(void);
void BossClear_TaskExitRun(void);
void BossClear_TaskAdvanceZone(void);
void BossClear_DrawCharacters(void);
void BossClearTally_Create(u16 paramA, u16 paramB);
void Code13_ResultsFinish(void);

extern s16 MpLobby_CheckLink(void);
extern void LinkError_Show(void);
extern void Game_RecordStageClear(u16 stageId);
extern ColorBits PaletteFilter_MapColor(ColorBits color);

typedef struct {
    /* 0x00 */ ScreenFadeState screenFader;
    /* 0x0C */ s16 levelId;
} RingWarpData;

typedef struct {
    /* 0x00 */ ScreenFadeState screenFader;
    /* 0x0C */ u8 pad0C[0x28];
    /* 0x34 */ u16 framesLeft;
} CharUnlockData;

typedef struct {
    /* 0x00 */ u8 pad00[0xC];
    /* 0x0C */ SpriteInstance s;
    /* 0x34 */ SpriteInstance sprMedal;
    /* 0x5C */ u16 reserved5C;
    /* 0x5E */ u8 medalIndex;
    /* 0x5F */ u8 textIndex;
    /* 0x60 */ u8 showMedal;
} VsOutcomeTextData;

// TODO: Function unused, so this is probably a different, bigger struct.
typedef struct {
    /* 0x00 */ u8 pad00[6];
    /* 0x06 */ int_vcount winMinX;
    /* 0x07 */ int_vcount winMinY;
    /* 0x08 */ int_vcount winMaxX;
    /* 0x09 */ int_vcount winMaxY;
} ActClearTallyWindow;

void StageResults_Create(s32 unused0, s32 unused1, s32 unused2, s32 unused3);
void BossClear_UpdateFloor(void);
void BossClear_TaskFloorSpinUp(void);
void BossClear_TaskHover(void);
void SpecialStageEntry_TaskEnter(void);
void CharUnlock_Create(void);
void CharUnlock_PlaceZone2(void);
void CharUnlock_TaskZone2Fade(void);
void CharUnlock_TaskExitFade(void);
void CharUnlock_PlaceZone4(void);
void CharUnlock_TaskZone4(void);
void CharUnlock_TaskZone4Idle(void);
void CharUnlock_PlaceZone6(void);
void CharUnlock_TaskZone6(void);
void CharUnlock_TaskZone6Idle(void);
void RingWarp_TaskFadeOut(void);
void RingWarp_TaskFactoryFadeOut(void);
void ExtraClear_TaskStartResults(void);
void RingWarp_TaskWarp(void);
void CharUnlock_TaskZone2Wait(void);
bool32 ExtraBoss_MeetsEnableConditions(void);
extern void SaveGame_UnlockCharacters(u8 characterMask);
extern void NewGameOpeningArrivalC_Create(void);
extern void NewGameOpeningArrivalB_Create(void);
extern void NewGameOpeningArrivalA_Create(void);
extern void SpecialStage_Create(s16 character, s16 zone, u8 collectedEmeralds);

extern void VsMatchup_Create(s32);
extern void Game_RecordStageClear(u16 stageId);
extern void Game_RecordTimeAttackResult(u16 stageId);
extern s16 MpLobby_CheckLink(void);
extern void LinkError_Show(void);
extern void CreditsPreCutscene_Create(u8);
extern void CreditsScrollBg_Create(u8);
extern ColorBits PaletteFilter_MapColor(ColorBits color);

/* CheeseFollower's pose in each of the boss-clear scene's four steps (shown when a character has an attack companion). */
static const u16 sCheeseBossClear[4][2] = {
    { ANIMATION_CHEESE_BOSS_DEFEAT, 0 },
    { ANIMATION_CHEESE_BOSS_DEFEAT, 1 },
    { ANIMATION_CHEESE_BOSS_DEFEAT, 2 },
    { ANIMATION_CHEESE_BOSS_DEFEAT, 3 },
};

/* A character's pose in step `step` (0..3) of the boss-clear scene: the animation its "boss_clear"
 * slot names, at that slot's variant + step (the game's five: their BOSS_CLEAR, variants 0..3). */
static void BossClear_SetPose(SpriteInstance *s, s16 character, u8 step)
{
    s16 anim;
    u16 variant;
    if (ModChar_SlotAnim(character, MOD_SLOT_BOSS_CLEAR, &anim, &variant)) {
        s->animId = anim;
        s->variant = (u8)(variant + step);
    }
}

/* ACT_LOOP_VAR/boss/MP results tables moved to data/lua/screens/results.lua + ui.results_name (Step 3F). */

static void BossClear_OnDestroy(struct TaskNode *t)
{
    BossClearScene *strc = TASK_PAYLOAD(t);
    if (strc->floorAffineRows != NULL) {
        EwramHeap_Release(strc->floorAffineRows);
        strc->floorAffineRows = NULL;
    }
    if (strc->rowScaleTable != NULL) {
        EwramHeap_Release(strc->rowScaleTable);
        strc->rowScaleTable = NULL;
    }
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    VideoConfig_SetForceNativeViewport(FALSE);
}

void BossClear_Create(s16 character1, s16 character2)
{
    BossClearScene *strc220;
    ScreenFadeState *fade;

    VideoConfig_SetForceNativeViewport(TRUE);
    strc220 = TASK_PAYLOAD(Tasks_Spawn(BossClear_TaskZoomIn, sizeof(BossClearScene), 0x100U, 0U, BossClear_OnDestroy));

    if (ModChar_HasAttackCompanionById(character1)) {
        strc220->cheeseKind = CHEESE_FOR_LEAD;
    } else if (ModChar_HasAttackCompanionById(character2)) {
        strc220->cheeseKind = CHEESE_FOR_PARTNER;
    } else {
        strc220->cheeseKind = CHEESE_ABSENT;
    }

    BossClear_InitFloorBackground(strc220);
    BossClear_InitCharacterSprites(strc220, character1, character2);
    BossClear_InitFloorBuffers(strc220);

    strc220->floorSkewX = 0;
    strc220->horizonY = 0x8C;
    strc220->floorOffsetX = 0;
    strc220->floorOffsetY = 0;
    strc220->phaseTimer = 0;
    strc220->floorOffsetVelX = 0;
    strc220->floorOffsetVelY = 0x30;
    strc220->bgScrollVelX = 0x10;
    strc220->bgScrollVelY = 0xFFF0;
    strc220->bgScrollX = 0;
    strc220->bgScrollY = 0;
    strc220->leadCharSlot = character1;
    strc220->partnerCharSlot = character2;

    strc220->screenFader.windowId = 0;
    strc220->screenFader.flags = 2;
    strc220->screenFader.level = 0;
    strc220->screenFader.speed = Q(0.5);
    strc220->screenFader.blendCtrlValue = 0xBF;
    strc220->screenFader.blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(&strc220->screenFader);

    if (gStageData.stageClock <= kGameMedalTimeThresholds[gStageData.mapId][0]) {
        m4aSongNumStart(BGM_BOSS_CLEAR_GOLD);
    } else {
        m4aSongNumStart(BGM_BOSS_CLEAR);
    }
}

void StageResults_Create(s32 unused0, s32 unused1, s32 unused2, s32 unused3)
{
    (void)unused0;
    (void)unused1;
    (void)unused2;
    (void)unused3;
    ModLuaScreens_OpenSimple("results", "act_clear", (int)ACTIVE_PLAY_MODE, 0x100U, NULL);
}

void SpecialStageEntry_Create(u16 character)
{
    SpecialStageEntryData *entry = TASK_PAYLOAD(Tasks_Spawn(SpecialStageEntry_TaskEnter, sizeof(SpecialStageEntryData), 0x100U, 0U, NULL));
    entry->character = character;
    entry->fadeDone = 0;
    entry->screenFader.windowId = 0;
    entry->screenFader.flags = 1;
    entry->screenFader.level = 0;
    entry->screenFader.speed = Q(4);
    entry->screenFader.blendCtrlValue = 0xBF;
    entry->screenFader.blendAlphaValue = 0;
}

void BossClear_InitFloorBackground(BossClearScene *strc220)
{
    BgLayerState *bg = &strc220->bgFloor;

    gDisplayControl = DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_2;
    gBgControlRegs[1] = BGCNT_SCREENBASE(15) | BGCNT_CHARBASE(1) | BGCNT_PRIORITY(2);
    gBgControlRegs[2] = BGCNT_SCREENBASE(3) | BGCNT_CHARBASE(0) | BGCNT_WRAP | BGCNT_AFF256x256 | BGCNT_256COLOR | BGCNT_PRIORITY(1);

    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[1][0] = 16;
    gBgScrollShadow[1][1] = 116;
    gBgScrollShadow[2][0] = 0;
    gBgScrollShadow[2][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;

    bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(3);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = TILEMAP_STAGE_INTRO_BG;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 32;
    bg->viewTilesY = 32;
    bg->paletteOffset = 0;
    bg->animFrameIdx = 0;
    bg->animTicksLeft = 0;
    bg->flags = BGLAYER_FLAGS_SLOT(2) | BGLAYER_FLAG_AFFINE_HINT;
    bg->scrollX = 0;
    bg->scrollY = 0;
    BgLayer_RenderTilemap(bg);
}

void BossClear_InitCharacterSprites(BossClearScene *strc220, s16 character1, s16 character2)
{
    s16 unused1;
    s32 unused2;
    u32 unused3;
    void *unused4;
    SpriteInstance *s = &strc220->sprLead;
    SpriteAffineParams *tf = &strc220->tf[0];

    s->frameFlags = 0x1000;
    s->frameFlags |= 0x20;
    BossClear_SetPose(s, character1, 0);
    s->x = 66;
    s->y = 140;
    s->oamOrderBits = 0x400;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    tf->rotation = 0;
    tf->qScaleX = -Q(0.25);
    tf->qScaleY = +Q(0.25);
    tf->x = s->x;
    tf->y = s->y;

    s = (SpriteInstance *)&strc220->sprPartner;
    tf = &strc220->tf[1];
    s->frameFlags = 0x1000;
    s->frameFlags |= 0x21;
    BossClear_SetPose(s, character2, 0);
    s->x = 48;
    s->y = 140;
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(17);
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    s->hitboxSlots[1].index = -1;
    tf->rotation = 0;
    tf->qScaleX = -Q(0.125);
    tf->qScaleY = +Q(0.125);
    tf->x = s->x;
    tf->y = s->y;

    if (strc220->cheeseKind != CHEESE_ABSENT) {
        s = &strc220->sprCheeseCompanion;
        s->frameFlags = 0x1000;
        s->frameFlags |= (strc220->cheeseKind - 1) | 0x20;
        s->animId = sCheeseBossClear[0][0];
        s->x = (strc220->cheeseKind != CHEESE_FOR_LEAD) ? 48 : 66;
        s->y = 140;
        s->oamOrderBits = 0x400;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->variant = sCheeseBossClear[0][1];
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
        s->hitboxSlots[1].index = -1;
    }
}

void BossClear_InitFloorBuffers(BossClearScene *strc220)
{
    s16 unused1;
    s16 line;
    u16 unused2;
    u32 unused3;
    void *unused4;
    void *dst;
    BossClearFloorAffine defaultEntry = { 0x100, 0, 0, 0x100, 0, 0, 0, 0 };
    const s32 countA = MAX_DISPLAY_HEIGHT;
    const s32 countB = 256;

    strc220->floorAffineRows = EwramHeap_Acquire(countA * sizeof(defaultEntry));

    dst = strc220->floorAffineRows;
    for (line = 0; line < countA; line++, dst += sizeof(BossClearFloorAffine)) {
        CpuCopy16(&defaultEntry, dst, sizeof(defaultEntry));
    }

    strc220->rowScaleTable = EwramHeap_Acquire(countB * sizeof(u32));
    for (line = 0; line < countB; line++) {
        strc220->rowScaleTable[line] = 0x100000 / (0x400 + (line * 0x10));
    }
}

void BossClear_InitDebugSprites(BossClearScene *strc220)
{
    SpriteInstance *sprite = &strc220->sprDebugOverlay[0];
    s16 i;

    for (i = 0; i < 4; i++, sprite++) {
        // NOTE(Jace): I know this is a debug graphic
        //             but not assigning it a VRAM pointer is weird...
        sprite->frameFlags |= 0x80000;
        sprite->animId = ANIMATION_DEBUG_CONV_TEXT;
        sprite->x = 0;
        sprite->y = 0;
        sprite->oamOrderBits = 0;
        sprite->qFrameTimer = 0;
        sprite->lastAnimId = -1;
        sprite->variant = i;
        sprite->lastVariantId = -1;
        sprite->playbackRate = 0x10;
        sprite->hitboxSlots[0].index = -1;
    }
}

// TODO: Fake-match
void BossClear_UpdateFloor(void)
{
    BossClearFloorAffine *ioData;
    s16 line;
    s16 diff;
    u16 bg2y;

    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    gHBlankDmaBytes = sizeof(BossClearFloorAffine);
    gHBlankDmaDest = (void *)&REG_BG2PA;

    gHBlankScrollFront = ioData = strc->floorAffineRows;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    strc->floorOffsetX += strc->floorOffsetVelX;
    strc->floorOffsetX &= 0xFFF;
    strc->floorOffsetY += strc->floorOffsetVelY;
    strc->floorOffsetY &= 0x7FF;
    strc->bgScrollX += strc->bgScrollVelX;
    strc->bgScrollY += strc->bgScrollVelY;
    gBgScrollShadow[0][0] = (strc->bgScrollX >> 4) & 0xFF;
    gBgScrollShadow[0][1] = (strc->bgScrollY >> 4) & 0xFF;

    for (line = 0; line < 160; line++, ioData++) {
        diff = ABS(line - strc->horizonY);

        bg2y = (strc->rowScaleTable[diff] * diff * 2) + ((u16)strc->floorOffsetY * 0x10);
        if (line < strc->horizonY) {
            if ((s16)bg2y < 0) {
                bg2y -= 0x8000;
            }
        } else {
            if ((s16)bg2y >= 0) {
                bg2y += 0x8000;
            }
        }

        ioData->affineA = (s16)((u32)strc->rowScaleTable[diff] / 4);
        ioData->originXLow = ((u32)(strc->rowScaleTable[diff] * strc->floorSkewX) / 4) + (strc->floorOffsetX * 0x10);
        ioData->originYLow = (s16)bg2y;
    }
}

void BossClear_TaskZoomIn(void)
{
    s16 *unused1;
    s16 unused2;
    s16 unused3;
    s16 unused4;
    s16 unused5;
    s16 unused6;
    s32 unused7;
    s32 riseStep;
    s32 unused8;
    void *unused9;
    SpriteAffineParams *tf;

    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    riseStep = (s32)(++strc->phaseTimer) >> 3;
    if (riseStep < 12) {
        strc->tf[0].y = strc->sprLead.y = strc->horizonY + riseStep;
        strc->tf[1].y = strc->sprPartner.y = ((strc->phaseTimer >> 3) + (u16)strc->horizonY) - (strc->phaseTimer >> 4);
    }

    strc->tf[0].x = strc->sprLead.x = ((130 - ((96 - strc->phaseTimer) >> 1)) - ((96 - strc->phaseTimer) >> 2)) + ((96 - strc->phaseTimer) >> 3);
    strc->tf[1].x = strc->sprPartner.x = 96 - ((96 - strc->phaseTimer) >> 2);
    strc->tf[0].qScaleX = -(((u16)strc->phaseTimer * 2) + Q(0.25));
    strc->tf[0].qScaleY = +(((u16)strc->phaseTimer * 2) + Q(0.25));
    strc->tf[1].qScaleX = -(((u16)strc->phaseTimer * 2) + Q(0.125));
    strc->tf[1].qScaleY = +(((u16)strc->phaseTimer * 2) + Q(0.125));
    BossClear_DrawCharactersTransformed();

    if ((ScreenFade_Advance(&strc->screenFader) != FADE_STATE_ACTIVE) && (strc->phaseTimer >= 96)) {
        strc->phaseTimer = 0;
        strc->floorOffsetVelX = 0;
        strc->floorSkewX = 0;
        strc->horizonY = 0x8C;
        BossClear_SetPose(&strc->sprLead, strc->leadCharSlot, 0);
        strc->sprLead.frameFlags |= FRAME_BIT_MASK_ROT_SCALE_ENABLE | FRAME_BIT_FIELD(ROT_SCALE, 0);
        strc->tf[0].qScaleX = -Q(1);
        strc->tf[0].qScaleY = +Q(1);
        strc->tf[0].x = 130;
        strc->tf[0].y = 150;
        BossClear_SetPose((SpriteInstance *)&strc->sprPartner, strc->partnerCharSlot, 0);
        strc->sprPartner.frameFlags |= FRAME_BIT_MASK_ROT_SCALE_ENABLE | FRAME_BIT_FIELD(ROT_SCALE, 1);
        strc->tf[1].qScaleX = -Q(0.875);
        strc->tf[1].qScaleY = +Q(0.875);
        strc->tf[1].x = 96;
        strc->tf[1].y = 150;

        if (strc->cheeseKind != CHEESE_ABSENT) {
            u32 flags;
            strc->sprCheeseCompanion.animId = sCheeseBossClear[0][0];
            strc->sprCheeseCompanion.variant = sCheeseBossClear[0][1];
            flags = strc->sprCheeseCompanion.frameFlags;
            flags |= FRAME_BIT_MASK_ROT_SCALE_ENABLE;
            strc->sprCheeseCompanion.frameFlags = flags | (strc->cheeseKind - 1);
        }

        gBlendRegs.ctrlBits = 0x244;
        gBlendRegs.alphaWeights = 0x10;
        gBlendRegs.fadeAmount = 0;
        gRunningTask->entryFn = BossClear_TaskHoldIntro;
    }
}

void BossClear_TaskHoldIntro(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    if ((PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();

    strc->tf[0].y = strc->sprLead.y = (u16)strc->horizonY + 10;
    strc->tf[1].y = strc->sprPartner.y = (u16)strc->horizonY + 5;
    BossClear_DrawCharactersTransformed();

    if (++strc->phaseTimer >= 180) {
        strc->phaseTimer = 0;
        gRunningTask->entryFn = BossClear_TaskFloorBounce;
    }
}

void BossClear_TaskFloorBounce(void)
{
    s16 unused1;
    s16 unused2;
    s16 unused3;
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = +0x10;
    strc->bgScrollVelY = -0x10 - (strc->phaseTimer >> 1);

    if (++strc->phaseTimer <= 32) {
        strc->horizonY = (SIN(strc->phaseTimer * 8) >> 8) + 140;
    }

    strc->tf[0].y = strc->sprLead.y = (u16)strc->horizonY + 10;
    strc->tf[1].y = strc->sprPartner.y = strc->horizonY + 5;
    BossClear_DrawCharactersTransformed();

    if (strc->phaseTimer >= 64) {
        gRunningTask->entryFn = BossClear_TaskFloorSpinUp;
    }
}

void BossClear_TaskFloorSpinUp(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();

    strc->bgScrollVelX = ((s32)(strc->phaseTimer - 64) >> 2) + 0x10;
    strc->bgScrollVelY = ((s32)(strc->phaseTimer - 64) >> 1) - 0x30;
    strc->phaseTimer++;
    strc->floorOffsetVelX = strc->phaseTimer - 64;
    strc->floorOffsetVelY = 48 - ((strc->phaseTimer - 64) >> 1);
    strc->tf[0].y = strc->sprLead.y = (u16)strc->horizonY + 10;
    strc->tf[1].y = strc->sprPartner.y = (u16)strc->horizonY + 5;
    BossClear_DrawCharactersTransformed();

    if (strc->phaseTimer >= 128) {
        BossClear_SetPose(&strc->sprLead, strc->leadCharSlot, 1);
        strc->sprLead.frameFlags &= ~0x20;
        strc->sprLead.frameFlags |= 0x400;
        strc->sprLead.x = 130;
        strc->sprLead.y = 150;
        BossClear_SetPose((SpriteInstance *)&strc->sprPartner, strc->partnerCharSlot, 1);
        strc->sprPartner.frameFlags = (strc->sprPartner.frameFlags & ~0x21) | 0x400;
        strc->sprPartner.x = 80;
        strc->sprPartner.y = 150;

        if (strc->cheeseKind != CHEESE_ABSENT) {
            strc->sprCheeseCompanion.animId = sCheeseBossClear[1][0];
            strc->sprCheeseCompanion.variant = sCheeseBossClear[1][1];
            strc->sprCheeseCompanion.frameFlags &= ~((strc->cheeseKind - 1) | 0x20);
            strc->sprCheeseCompanion.frameFlags |= 0x400;
        }

        strc->floorOffsetVelX = 0x40;
        strc->floorOffsetVelY = 0;
        gRunningTask->entryFn = BossClear_TaskHover;
    }
}

void BossClear_TaskHover(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 unused1;

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x20;
    if ((s32)strc->bgScrollVelY > 0) {
        strc->bgScrollVelY = (u16)strc->bgScrollVelY - 1;
    }
    strc->phaseTimer = (u16)strc->phaseTimer + 2;
    strc->horizonY = (SIN(strc->phaseTimer * 2) >> 8) + 0x8C;
    strc->sprLead.x = 0x82;
    strc->sprLead.y = (u16)strc->horizonY + 0xA;
    strc->sprPartner.x = 0x50;
    strc->sprPartner.y = strc->horizonY + 0xA;
    BossClear_DrawCharacters();
    if ((s32)strc->phaseTimer > 0xFF) {
        strc->phaseTimer = 0;
        gRunningTask->entryFn = (void (*)())BossClear_TaskCreateTally;
    }
}

void BossClear_TaskCreateTally(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 unused1;
    s16 unused2;

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x20;
    strc->bgScrollVelY = 0;
    strc->sprLead.y = (u16)strc->horizonY + 10;
    strc->sprPartner.y = strc->horizonY + 10;
    BossClear_DrawCharacters();
    if (strc->phaseTimer == 0x50) {
        BossClearTally_Create(strc->leadCharSlot, strc->partnerCharSlot);
    }

    if (++strc->phaseTimer >= 120) {
        BossClear_SetPose(&strc->sprLead, strc->leadCharSlot, 2);
        BossClear_SetPose((SpriteInstance *)&strc->sprPartner, strc->partnerCharSlot, 2);
        if (strc->cheeseKind != CHEESE_ABSENT) {
            strc->sprCheeseCompanion.animId = sCheeseBossClear[2][0];
            strc->sprCheeseCompanion.variant = sCheeseBossClear[2][1];
        }
        strc->phaseTimer = 0;
        gRunningTask->entryFn = BossClear_TaskPanFloor;
    }
}

void BossClear_TaskPanFloor(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x20;
    strc->bgScrollVelY = 0;
    strc->sprLead.y = strc->horizonY + 10;
    strc->sprPartner.y = strc->horizonY + 10;
    BossClear_DrawCharacters();
    if (strc->floorSkewX > -240) {
        strc->floorSkewX--;
    }

    if (++strc->phaseTimer > 0x01A3) {
        strc->phaseTimer = 0;
        BossClear_SetPose(&strc->sprLead, strc->leadCharSlot, 3);
        strc->sprLead.frameFlags |= 0x20;
        BossClear_SetPose((SpriteInstance *)&strc->sprPartner, strc->partnerCharSlot, 3);
        strc->sprPartner.frameFlags |= 0x21;

        if (strc->cheeseKind != CHEESE_ABSENT) {
            strc->sprCheeseCompanion.animId = sCheeseBossClear[3][0];
            strc->sprCheeseCompanion.variant = sCheeseBossClear[3][1];
            strc->sprCheeseCompanion.frameFlags |= 0x20 | (strc->cheeseKind - 1);
        }
        gRunningTask->entryFn = (void (*)())BossClear_TaskLeapOut;
    }
}

void BossClear_TaskLeapOut(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 *horizonYPtr;
    s32 liftDelta;

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    if (strc->bgScrollVelX > 0x10) {
        strc->bgScrollVelX--;
    }
    if (strc->bgScrollVelY < 16) {
        strc->bgScrollVelY++;
    }

    strc->tf[0].x = strc->sprLead.x = (strc->phaseTimer >> 2) + 0x82;
    horizonYPtr = &strc->horizonY;
    liftDelta = ((strc->phaseTimer >> 3) - 10);
    strc->sprLead.y = *horizonYPtr - liftDelta;
    strc->tf[0].y = strc->sprLead.y;
    strc->tf[1].x = strc->sprPartner.x = (strc->phaseTimer >> 1) + 0x50;
    strc->tf[1].y = strc->sprPartner.y = strc->horizonY + 10;
    strc->tf[0].qScaleX = strc->phaseTimer - Q(1);
    strc->tf[0].qScaleY = Q(1) - strc->phaseTimer;
    BossClear_DrawCharactersTransformed();
    strc->floorOffsetVelX = (0x23 - (u16)strc->phaseTimer) * 2;
    strc->floorOffsetVelY = 0 - ((u16)strc->phaseTimer * 2);

    if (++strc->phaseTimer > 0x1F) {
        strc->phaseTimer = 0;
        strc->floorOffsetVelX = 0x10;
        strc->floorOffsetVelY = -0x20;
        gRunningTask->entryFn = BossClear_TaskCrouch;
    }
}

void BossClear_TaskCrouch(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 unused1;
    s16 unused2;
    s16 unused3;

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x10;
    strc->bgScrollVelY = 0x10;
    strc->tf[0].y = strc->sprLead.y = strc->horizonY + 7;
    strc->tf[1].y = strc->sprPartner.y = strc->horizonY + 0xB;
    BossClear_DrawCharactersTransformed();

    if (++strc->phaseTimer > 0x1D) {
        strc->phaseTimer = 0;
        gRunningTask->entryFn = (void (*)())BossClear_TaskExitRun;
    }
}

void BossClear_TaskExitRun(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 unused1;
    s16 unused2;
    s16 unused3;
    s16 unused4;
    s16 unused5;
    s16 unused6;
    s16 unused7;
    s16 unused8;
    s32 liftStep;
    s32 unused9;
    s16 *horizonYPtr;

    if (((u32)PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (MpLobby_CheckLink() != 0)) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x10;
    strc->bgScrollVelY = 0x10;
    liftStep = (s32)((strc->phaseTimer + 0x20) >> 3);
    if (liftStep < 10) {
        s32 liftDelta;
        horizonYPtr = &strc->horizonY;
        liftDelta = (liftStep - 10);
        strc->tf[0].y = strc->sprLead.y = *horizonYPtr - liftDelta;
    }
    liftStep = strc->phaseTimer >> 3;
    if (liftStep < 10) {
        s32 liftDelta;
        horizonYPtr = &strc->horizonY;
        liftDelta = (liftStep - 10);
        strc->tf[1].y = strc->sprPartner.y = (u16)*horizonYPtr - liftDelta;
    }

    if (strc->phaseTimer < 0xC0) {
        strc->tf[0].x = strc->sprLead.x = ((s32)(strc->phaseTimer + 0x40) >> 3) + 0x82;
        strc->tf[0].qScaleX = (u16)strc->phaseTimer - 0xE0;
        strc->tf[0].qScaleY = 0xE0 - (u16)strc->phaseTimer;
    }

    strc->tf[1].x = strc->sprPartner.x = (strc->phaseTimer >> 2) + 0x60;
    strc->tf[1].qScaleX = (u16)strc->phaseTimer - 0xE0;
    strc->tf[1].qScaleY = 0xE0 - (u16)strc->phaseTimer;
    BossClear_DrawCharactersTransformed();
    if (++strc->phaseTimer == 0x9F) {
        strc->screenFader.windowId = 0;
        strc->screenFader.flags = 1;
        strc->screenFader.level = 0;
        strc->screenFader.speed = 0x80;
        strc->screenFader.blendCtrlValue = 0xBF;
        strc->screenFader.blendAlphaValue = 0;
    } else if (strc->phaseTimer > 0x9F) {
        ScreenFade_Advance(&strc->screenFader);
    }
    if (strc->phaseTimer > 0xDF) {
        m4aMPlayFadeOut(&gMPlayInfo_BGM, 1U);
        gRunningTask->entryFn = BossClear_TaskAdvanceZone;
    }
}

void BossClear_TaskAdvanceZone(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    s16 unused1;

    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) && MpLobby_CheckLink()) {
        LinkError_Show();
        return;
    }
    BossClear_UpdateFloor();
    strc->bgScrollVelX = 0x10;
    strc->bgScrollVelY = 0x10;

    if (++strc->phaseTimer >= 60) {
        Game_RecordStageClear(gStageData.mapId);
        if (gStageData.zone != 6) {
            StageIntro_PresentZoneBanner(gStageData.zone + 1, 0U, 0U);
            Tasks_Kill(gRunningTask);
            return;
        }
        StageEntry_WarpToLevel(0x47, 0);
    }
}

void BossClear_DrawCharacters(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s;
    u16 unused1;

    SpriteAnim_Step(&strc->sprLead);
    SpriteDraw_Emit(&strc->sprLead);
    s = (SpriteInstance *)&strc->sprPartner;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    if (strc->cheeseKind != CHEESE_ABSENT) {
        SpriteAnim_Step(&strc->sprCheeseCompanion);
        if (strc->cheeseKind == CHEESE_FOR_LEAD) {
            strc->sprCheeseCompanion.x = (s16)(u16)strc->sprLead.x;
            strc->sprCheeseCompanion.y = (u16)strc->sprLead.y;
        } else {
            strc->sprCheeseCompanion.x = (s16)(u16)strc->sprPartner.x;
            strc->sprCheeseCompanion.y = (u16)strc->sprPartner.y;
        }
        SpriteDraw_Emit(&strc->sprCheeseCompanion);
    }
}

void BossClear_DrawCharactersTransformed(void)
{
    BossClearScene *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s;
    SpriteInstance *s2;

    SpriteAnim_Step(&strc->sprLead);
    SpriteXform_Apply(&strc->sprLead, &strc->tf[0]);
    SpriteDraw_Emit(&strc->sprLead);

    s2 = (SpriteInstance *)&strc->sprPartner;
    SpriteAnim_Step(s2);
    SpriteXform_Apply(s2, &strc->tf[1]);
    SpriteDraw_Emit(s2);

    if (strc->cheeseKind != CHEESE_ABSENT) {
        s = &strc->sprCheeseCompanion;
        SpriteAnim_Step(s);
        if (strc->cheeseKind == CHEESE_FOR_LEAD) {
            strc->sprCheeseCompanion.x = (s16)(u16)strc->sprLead.x;
            strc->sprCheeseCompanion.y = (s16)(u16)strc->sprLead.y;
            SpriteXform_Apply(s, &strc->tf[0]);
        } else {
            strc->sprCheeseCompanion.x = (s16)(u16)strc->sprPartner.x;
            strc->sprCheeseCompanion.y = (s16)(u16)strc->sprPartner.y;
            SpriteXform_Apply(s, &strc->tf[1]);
        }
        SpriteDraw_Emit(&strc->sprCheeseCompanion);
    }
}

void BossClearTally_Create(u16 paramA, u16 paramB)
{
    BossClearScene *callingStrc = TASK_PAYLOAD(gRunningTask);
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;

    callingStrc->screenFader.windowId = 0;
    callingStrc->screenFader.flags = 1;
    callingStrc->screenFader.level = 0;
    callingStrc->screenFader.speed = 0x400;
    callingStrc->screenFader.blendCtrlValue = 0xBF;
    callingStrc->screenFader.blendAlphaValue = 0;

    if (L != NULL) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, "boss_banner");
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, paramA);
        lua_setfield(L, -2, "char1");
        lua_pushinteger(L, paramB);
        lua_setfield(L, -2, "char2");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    ModLuaScreens_Open("results", paramsRef, 0x101U, &callingStrc->screenFader);
}

void Code13_ResultsFinish(void)
{
    u32 var_r4;
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        VsMatchup_Create(1);
    } else if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL) {
        Game_RecordTimeAttackResult(gStageData.mapId);
        StageController_DestroyPlayersAndCamera();

        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        MainMenu_Create(0, 2U);
    } else if (ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
        Game_RecordTimeAttackResult(gStageData.mapId);
        StageController_DestroyPlayersAndCamera();

        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        MainMenu_Create(0, 3U);
    } else {
        Game_RecordStageClear(gStageData.mapId);

        if (gStageData.mapId == 72) {
            const char *campId = ModCampaign_GetActiveId();
            const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_SLOT_A].identityBits.character);
            const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_SLOT_B].identityBits.character);
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();

            if (!ModEndings_TriggerBestForEnding(campId ? campId : "vanilla_sa3",
                                                 p1Def ? p1Def->id : "sonic",
                                                 p2Def ? p2Def->id : "tails",
                                                 "true", 72)) {
                CreditsScrollBg_Create(0);
            }
        } else if (gStageData.mapId == 71) {
            var_r4 = ExtraBoss_MeetsEnableConditions() ? 1 : 0;
            if (var_r4 != 0) {
                StageController_DestroyPlayersAndCamera();

                TASKS_DESTROY_EVERY();
                BG_UPDATE_QUEUE_STALL();
                gBgSpriteListCount = 0;
                VRAM_COPY_QUEUE_STALL();

                gStageData.extraZoneIntroShown = 0;
                StageEntry_WarpToLevel(LEVEL_ID_EXTRA_STAGE, 0);
            } else {
                const char *campId = ModCampaign_GetActiveId();
                const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_SLOT_A].identityBits.character);
                const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_SLOT_B].identityBits.character);
                StageController_DestroyPlayersAndCamera();

                TASKS_DESTROY_EVERY();
                BG_UPDATE_QUEUE_STALL();
                gBgSpriteListCount = 0;
                VRAM_COPY_QUEUE_STALL();

                if (!ModEndings_TriggerBestForEnding(campId ? campId : "vanilla_sa3",
                                                     p1Def ? p1Def->id : "sonic",
                                                     p2Def ? p2Def->id : "tails",
                                                     "normal", 71)) {
                    CreditsPreCutscene_Create(0);
                }
            }
        } else {
            static const char *const kVanillaWorldIds[9] = {
                "route_99",     "sunset_hill", "ocean_base",   "toy_kingdom",   "twinkle_snow",
                "cyber_track",  "chaos_angel", "altar_emerald", "nonaggression",
            };
            ModStageCompleteCtx ctx;
            ModCampaignTransition tr;
            char stageIdBuf[64];
            const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
            const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_SLOT_A].identityBits.character);
            const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_SLOT_B].identityBits.character);
            int actNum = (gStageData.act >= ACT_SLOT_STAGE_1 && gStageData.act <= ACT_SLOT_STAGE_3) ? (gStageData.act - ACT_SLOT_STAGE_1 + 1) : 0;
            const char *worldId = (gStageData.zone < 9) ? kVanillaWorldIds[gStageData.zone] : "route_99";
            bool32 handled = FALSE;

            memset(&ctx, 0, sizeof(ctx));
            ctx.chapterId = (ch != NULL) ? ch->id : "sa3";
            ctx.worldId = worldId;
            if (actNum >= 1 && actNum <= 3) {
                snprintf(stageIdBuf, sizeof(stageIdBuf), "%s.act_%d", worldId, actNum);
                ctx.stageId = stageIdBuf;
            } else {
                ctx.stageId = worldId;
            }
            ctx.actIndex = actNum;
            ctx.isBoss = (gStageData.act == ACT_SLOT_BOSS) ? TRUE : FALSE;
            ctx.timeFrames = gStageData.stageClock;
            ctx.rings = gStageData.ringCount;
            ctx.leaderId = (p1Def != NULL) ? p1Def->id : "";
            ctx.partnerId = (p2Def != NULL) ? p2Def->id : "";
            ctx.outcome = "clear";

            if (ModCampaign_OnStageComplete(&ctx, &tr)) {
                if (tr.kind == MOD_TRANSITION_CUTSCENE && tr.targetId[0] != '\0') {
                    bool32 isVanillaRescue
                        = ((strcmp(tr.targetId, "unlock_knuckles") == 0 && gStageData.zone == ZONE_INDEX_1)
                           || (strcmp(tr.targetId, "unlock_amy") == 0 && gStageData.zone == ZONE_INDEX_3)
                           || (strcmp(tr.targetId, "unlock_cream") == 0 && gStageData.zone == ZONE_INDEX_5));
                    if (isVanillaRescue) {
                        CharUnlock_Create();
                        Tasks_Kill(gRunningTask);
                        handled = TRUE;
                    } else if (ModCutscenes_Has(tr.targetId) && ModCutscenes_PlayFullscreen(tr.targetId, LUA_NOREF)) {
                        handled = TRUE;
                    }
                } else if (tr.kind == MOD_TRANSITION_EVALUATE_ENDING) {
                    const char *campId = ModCampaign_GetActiveId();
                    StageController_DestroyPlayersAndCamera();
                    TASKS_DESTROY_EVERY();
                    BG_UPDATE_QUEUE_STALL();
                    gBgSpriteListCount = 0;
                    VRAM_COPY_QUEUE_STALL();
                    if (!ModEndings_TriggerBest(campId ? campId : "vanilla_sa3",
                                                p1Def ? p1Def->id : "sonic",
                                                p2Def ? p2Def->id : "tails")) {
                        CreditsPreCutscene_Create(0);
                    }
                    handled = TRUE;
                }
            } else if ((gPlayers[PLAYER_SLOT_A].identityBits.character == CHARACTER_SONIC)
                       && (((gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_3))
                            && !(ACTIVE_SAVE_PTR->characterUnlockMask & PLAYABLE_BIT(CHARACTER_KNUCKLES)))
                           || ((gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_3))
                               && !(ACTIVE_SAVE_PTR->characterUnlockMask & PLAYABLE_BIT(CHARACTER_AMY)))
                           || ((gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_3))
                               && !(ACTIVE_SAVE_PTR->characterUnlockMask & PLAYABLE_BIT(CHARACTER_CREAM))))) {
                CharUnlock_Create();
                Tasks_Kill(gRunningTask);
                handled = TRUE;
            }

            if (!handled) {
                StageController_DestroyPlayersAndCamera();

                TASKS_DESTROY_EVERY();
                BG_UPDATE_QUEUE_STALL();
                gBgSpriteListCount = 0;
                VRAM_COPY_QUEUE_STALL();

                StageEntry_WarpToLevel(LEVEL_ID_OF(gStageData.zone, ACT_SLOT_HUB_AREA), gStageData.act - 2);
            }
        }
    }
}

void SpecialStageEntry_TaskEnter(void)
{
    SpecialStageEntryData *strc = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strc->screenFader;

    if (strc->fadeDone == 0) {
        if (ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) {
            strc->fadeDone = 1;
        }
    } else {
        SaveGame_WriteIfChanged();
        StageController_DestroyPlayersAndCamera();

        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        gStageData.specialStageFromMenu = 0;
        {
            PlayerActor *players = gPlayers;
            PlayerActor *p = &players[gStageData.playerIndex];
            SpecialStage_Create(p->identityBits.character, gStageData.zone, (u8)(ModCampaign_CollectibleMask(NULL) & 0xFFu));
        }
    }
}

void CharUnlock_Create(void)
{
    struct TaskNode *t;
    CharUnlockData *strc;
    PlayerActor *p;

    if (gStageData.zone == ZONE_INDEX_1) {
        t = Tasks_Spawn(CharUnlock_TaskZone2Fade, sizeof(CharUnlockData), 0x100, 0, NULL);
        CharUnlock_PlaceZone2();
        SaveGame_UnlockCharacters(8);
    } else if (gStageData.zone == ZONE_INDEX_3) {
        t = Tasks_Spawn(CharUnlock_TaskZone4, sizeof(CharUnlockData), 0x100, 0, NULL);
        CharUnlock_PlaceZone4();
        SaveGame_UnlockCharacters(16);
    } else if (gStageData.zone == ZONE_INDEX_5) {
        t = Tasks_Spawn(CharUnlock_TaskZone6, sizeof(CharUnlockData), 0x100, 0, NULL);
        CharUnlock_PlaceZone6();
        SaveGame_UnlockCharacters(2);
    } else {
        return;
    }

    strc = TASK_PAYLOAD(t);
    strc->framesLeft = 0x78;
    strc->screenFader.windowId = 1;
    strc->screenFader.flags = 2;
    strc->screenFader.level = 0;
    strc->screenFader.speed = Q(4);
    strc->screenFader.blendCtrlValue = 0xBF;
    strc->screenFader.blendAlphaValue = 0;

    if (gStageData.taskStageUi != NULL) {
        Tasks_Kill(gStageData.taskStageUi);
        gStageData.taskStageUi = NULL;
    }

    gStageData.stageState = STAGE_STATE_CUTSCENE;

    p = &gPlayers[PLAYER_SLOT_A];
    if (ModChar_HasAttackCompanion(p)) {
        Cheese_RequestAction(0, p);
    }

    p = &gPlayers[PLAYER_SLOT_B];
    if (ModChar_HasAttackCompanion(p)) {
        Cheese_RequestAction(0, p);
    }
}

void ExtraClear_Create(void)
{
    StageController_DestroyPlayersAndCamera();

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();

    Tasks_Spawn(ExtraClear_TaskStartResults, 0U, 0x100U, 0U, NULL);
    gStageData.stageState = STAGE_STATE_RESULTS;
}

void VsOutcomeText_Create(u16 medalIndex, u16 textIndex, u16 showMedal)
{
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;

    if (L != NULL) {
        lua_createtable(L, 0, 4);
        lua_pushstring(L, "mp_result");
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, medalIndex);
        lua_setfield(L, -2, "medal");
        lua_pushinteger(L, textIndex);
        lua_setfield(L, -2, "result_variant");
        lua_pushinteger(L, showMedal);
        lua_setfield(L, -2, "show_medal");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    ModLuaScreens_Open("results", paramsRef, 0x100U, NULL);
    MusManager_StopAndSuspend();
    m4aSongNumStart(BGM_VS_BGM_4);
}

void RingWarp_Create(u16 levelId)
{
    RingWarpData *strc;

    strc = TASK_PAYLOAD(Tasks_Spawn(RingWarp_TaskFadeOut, sizeof(RingWarpData), 0x100U, 0U, NULL));
    strc->levelId = levelId;
    strc->screenFader.windowId = 0;
    strc->screenFader.flags = 1;
    strc->screenFader.level = 0;
    strc->screenFader.speed = Q(4);
    strc->screenFader.blendCtrlValue = 0xBF;
    strc->screenFader.blendAlphaValue = 0;
}

void RingWarp_CreateFactory(void)
{
    ScreenFadeState *fade;

    fade = TASK_PAYLOAD(Tasks_Spawn(RingWarp_TaskFactoryFadeOut, sizeof(ScreenFadeState), 0x100U, 0U, NULL));
    fade->windowId = 0;
    fade->flags = 1;
    fade->level = 0;
    fade->speed = Q(4);
    fade->blendCtrlValue = 0xBF;
    fade->blendAlphaValue = 0;
}

bool32 ExtraBoss_MeetsEnableConditions(void)
{
    const ModCharDef *leader = ModChar_Get(gPlayers[PLAYER_SLOT_A].identityBits.character);
    const char *leaderId = (leader != NULL) ? leader->id : ((gPlayers[PLAYER_SLOT_A].identityBits.character == CHARACTER_SONIC) ? "sonic" : "");
    return ModCampaign_CheckExtraBossUnlock(leaderId);
}

void ActClearTally_ApplyWindowRange(void)
{
    ActClearTallyWindow *strc = TASK_PAYLOAD(gRunningTask);
    gWindowRegs[WINREG_WIN0H] = WIN_RANGE(strc->winMinX, strc->winMaxX);
    gWindowRegs[WINREG_WIN0V] = WIN_RANGE(strc->winMinY, strc->winMaxY);
}

void CharUnlock_PlaceZone2(void)
{
    PlayerActor *p = &gPlayers[PLAYER_SLOT_A];
    PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);

    p->identityBits.animState = PAS_IDLE;
    p->qWorldX = Q(7296);
    p->qWorldY = Q(1714);
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    partner->identityBits.animState = PAS_IDLE;
    partner->qWorldX = Q(7296) - Q(32);
    partner->qWorldY = Q(1714);
    partner->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    gCameraState.targetX = gCameraState.x = 7216;
    gCameraState.targetY = gCameraState.y = 1604;
}

void CharUnlock_TaskZone2Fade(void)
{
    CharUnlockData *strc = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strc->screenFader;

    if (ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) {
        if (--strc->framesLeft == 0) {
            strc->framesLeft = 600;
            NewGameOpeningArrivalA_Create();
            gRunningTask->entryFn = CharUnlock_TaskZone2Wait;
        }
    }
}

void CharUnlock_TaskZone2Wait(void)
{
    CharUnlockData *strc = TASK_PAYLOAD(gRunningTask);
    strc->framesLeft--;
}

// TODO: Unused?
void CharUnlock_BeginExitFade(void)
{
    ScreenFadeState *fade = TASK_PAYLOAD(gRunningTask);
    fade->windowId = 1;
    fade->flags = 1;
    fade->level = 0;
    fade->speed = Q(4);
    fade->blendCtrlValue = 0xBF;
    fade->blendAlphaValue = 0;
    gRunningTask->entryFn = CharUnlock_TaskExitFade;
}

void CharUnlock_TaskExitFade(void)
{
    ScreenFadeState *fade = TASK_PAYLOAD(gRunningTask);
    if (ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) {
        StageController_DestroyPlayersAndCamera();

        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        StageEntry_WarpToLevel(LEVEL_ID_OF(gStageData.zone, ACT_SLOT_HUB_AREA), gStageData.act - 2);
    }
}

void CharUnlock_PlaceZone4(void)
{
    PlayerActor *p = &gPlayers[PLAYER_SLOT_A];
    PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);

    p->identityBits.animState = PAS_IDLE;
    p->qWorldX = Q(7968);
    p->qWorldY = Q(754);
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    partner->identityBits.animState = PAS_IDLE;
    partner->qWorldX = Q(7968) - Q(32);
    partner->qWorldY = Q(754);
    partner->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    gCameraState.targetX = gCameraState.x = 7888;
    gCameraState.targetY = gCameraState.y = 644;
}

void CharUnlock_TaskZone4(void)
{
    CharUnlockData *strc = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strc->screenFader;

    if (ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) {
        if (strc->framesLeft == 60) {
            NewGameOpeningArrivalC_Create();
        }

        if (--strc->framesLeft == 0) {
            gRunningTask->entryFn = CharUnlock_TaskZone4Idle;
        }
    }
}

void CharUnlock_TaskZone4Idle(void) { }

void CharUnlock_PlaceZone6(void)
{
    PlayerActor *p = &gPlayers[PLAYER_SLOT_A];
    PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);

    p->identityBits.animState = PAS_IDLE;
    p->qWorldX = Q(12768);
    p->qWorldY = Q(274);
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    partner->identityBits.animState = PAS_IDLE;
    partner->qWorldX = Q(12768) - Q(32);
    partner->qWorldY = Q(274);
    partner->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_GRAVITY_FLIPPED | MOVE_FLAG_FACING_LEFT);

    gCameraState.x = 12688;
    gCameraState.targetX = 12688;
    gCameraState.y = 164;
    gCameraState.targetY = 164;
}

void CharUnlock_TaskZone6(void)
{
    CharUnlockData *strc = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strc->screenFader;

    if (strc->framesLeft == 120) {
        NewGameOpeningArrivalB_Create();
        strc->framesLeft--;
    }

    if ((ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) && (--strc->framesLeft == 0)) {
        gRunningTask->entryFn = CharUnlock_TaskZone6Idle;
    }
}

void CharUnlock_TaskZone6Idle(void) { }

void RingWarp_TaskFadeOut(void)
{
    RingWarpData *strc10 = TASK_PAYLOAD(gRunningTask);
    if (ScreenFade_Advance(&strc10->screenFader) != FADE_STATE_ACTIVE) {
        StageController_DestroyPlayersAndCamera();
        gRunningTask->entryFn = RingWarp_TaskWarp;
    }
}

void RingWarp_TaskFactoryFadeOut(void)
{
    ScreenFadeState *fade = TASK_PAYLOAD(gRunningTask);
    if (ScreenFade_Advance(fade) != FADE_STATE_ACTIVE) {
        StageController_DestroyPlayersAndCamera();

        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        gStageData.warpId = 1;
        StageController_WarpToZoneAct1(gStageData.zone);
    }
}

void ExtraClear_TaskStartResults(void)
{
    StageResults_Create(0, 0, 0, 0);
    gDisplayControl &= ~DISPCNT_BG_ALL_ON;
    m4aSongNumStart(BGM_EXTRA_CLEAR);
    Tasks_Kill(gRunningTask);
}

void RingWarp_TaskWarp(void)
{
    RingWarpData *strc10 = TASK_PAYLOAD(gRunningTask);
    // BUG: Use-after-free.
    //      Retrieve the value before destroying the task.
    s16 levelId = strc10->levelId;

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();

    StageEntry_WarpToLevel(levelId, 0);
}
