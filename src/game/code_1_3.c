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
#include "code_0_1.h"
#include "game/code_1_3.h"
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

/* TODO: Cleanup declarations and *possibly* split this module.
         (but not before documenting what all this is!) */

void sub_8053440(Strc_220_sub_8053128 *strc220);
void Task_220_805374C(void);
void Task_220_8053B28(void);
void Task_220_8053BAC(void);
void Task_220_8053C70(void);
void Task_220_8053DEC(void);
void Task_220_8053EA4(void);
void Task_220_8053FB8(void);
void Task_220_8054514(void);
void Task_10_8055DA8(void);
void Task_220_80540EC(void);
void Task_220_8054208(void);
void Task_220_805429C(void);
void Task_220_80543F8(void);
void Task_220_805448C(void);
void sub_80545E0(u16 paramA, u16 paramB);
void Code13_ResultsFinish(void);

extern s16 sub_802610C(void);
extern void sub_802613C(void);
extern void sub_8000414(u16 stageId);
extern ColorRaw sub_80C4C0C(ColorRaw color);

typedef struct {
    /* 0x00 */ ScreenFade fade;
    /* 0x0C */ s16 levelId;
} Strc_10_8056120;

typedef struct {
    /* 0x00 */ ScreenFade fade;
    /* 0x0C */ u8 fillerC[0x28];
    /* 0x34 */ u16 unk34;
} Strc_38_8055F28;

typedef struct {
    /* 0x00 */ u8 filler0[0xC];
    /* 0x0C */ Sprite s;
    /* 0x34 */ Sprite s2;
    /* 0x5C */ u16 unk5C;
    /* 0x5E */ u8 unk5E;
    /* 0x5F */ u8 unk5F;
    /* 0x60 */ u8 unk60;
} Strc_64_8056090;

// TODO: Function unused, so this is probably a different, bigger struct.
typedef struct {
    /* 0x00 */ u8 filler0[6];
    /* 0x06 */ int_vcount winMinX;
    /* 0x07 */ int_vcount winMinY;
    /* 0x08 */ int_vcount winMaxX;
    /* 0x09 */ int_vcount winMaxY;
} Strc_sub_80561E8;

void sub_8053284(s32 unused0, s32 unused1, s32 unused2, s32 unused3);
void Task_220_805374C(void);
void Task_220_8053C70(void);
void Task_220_8053DEC(void);
void Task_10_8055DA8(void);
void sub_8055F28(void);
void Task_38_80566A8(void);
void Task_38_8056714(void);
void Task_80567A0(void);
void sub_8056818(void);
void Task_38_8056884(void);
void Task_nullsub_80568C8(void);
void sub_80568CC(void);
void Task_38_8056934(void);
void Task_nullsub_8056980(void);
void Task_10_8056984(void);
void Task_Fade_80569B4(void);
void Task_8056A20(void);
void Task_10_8056A58(void);
void Task_38_8056758(void);
bool32 MetExtraBossEnableConditions(void);
extern void sub_8001EEC(u8 param0);
extern void sub_80AE174(void);
extern void CreateUnkTask9C(void);
extern void sub_80AE770(void);
extern void sub_80B1AF4(s16 character, s16 zone, u8 collectedEmeralds);

extern void sub_809BFE8(s32);
extern void sub_8000414(u16 stageId);
extern void sub_8000538(u16 stageId);
extern s16 sub_802610C(void);
extern void sub_802613C(void);
extern void CreatePreCreditsCutscene(u8);
extern void CreateCredRelatedStrc90(u8);
extern ColorRaw sub_80C4C0C(ColorRaw color);

/* Cheese's pose in each of the boss-clear scene's four steps (shown when a character has an attack companion). */
static const u16 sCheeseBossClear[4][2] = {
    { ANIM_CHEESE_BOSS_DEFEAT, 0 },
    { ANIM_CHEESE_BOSS_DEFEAT, 1 },
    { ANIM_CHEESE_BOSS_DEFEAT, 2 },
    { ANIM_CHEESE_BOSS_DEFEAT, 3 },
};

/* A character's pose in step `step` (0..3) of the boss-clear scene: the animation its "boss_clear"
 * slot names, at that slot's variant + step (the game's five: their BOSS_CLEAR, variants 0..3). */
static void BossClear_SetPose(Sprite *s, s16 character, u8 step)
{
    s16 anim;
    u16 variant;
    if (ModChar_SlotAnim(character, MOD_SLOT_BOSS_CLEAR, &anim, &variant)) {
        s->anim = anim;
        s->variant = (u8)(variant + step);
    }
}

/* Act/boss/MP results tables moved to data/lua/screens/results.lua + ui.results_name (Step 3F). */

static void TaskDestructor_220_sub_8053128(struct Task *t)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(t);
    if (strc->data15C != NULL) {
        EwramFree(strc->data15C);
        strc->data15C = NULL;
    }
    if (strc->data160 != NULL) {
        EwramFree(strc->data160);
        strc->data160 = NULL;
    }
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    VideoConfig_SetForceNativeViewport(FALSE);
}

void sub_8053128(s16 character1, s16 character2)
{
    Strc_220_sub_8053128 *strc220;
    ScreenFade *fade;

    VideoConfig_SetForceNativeViewport(TRUE);
    strc220 = TASK_DATA(TaskCreate(Task_220_8053904, sizeof(Strc_220_sub_8053128), 0x100U, 0U, TaskDestructor_220_sub_8053128));

    if (ModChar_HasAttackCompanionById(character1)) {
        strc220->cheeseSpriteIndex = CSI_PLAYER_IS_CREAM;
    } else if (ModChar_HasAttackCompanionById(character2)) {
        strc220->cheeseSpriteIndex = CSI_PARTNER_IS_CREAM;
    } else {
        strc220->cheeseSpriteIndex = CSI_NONE;
    }

    sub_8053440(strc220);
    sub_80534DC(strc220, character1, character2);
    sub_805365C(strc220);

    strc220->unk164 = 0;
    strc220->unk166 = 0x8C;
    strc220->unk168 = 0;
    strc220->unk16A = 0;
    strc220->unk16C = 0;
    strc220->unk16E = 0;
    strc220->unk170 = 0x30;
    strc220->unk172 = 0x10;
    strc220->unk174 = 0xFFF0;
    strc220->unk176 = 0;
    strc220->unk178 = 0;
    strc220->playerAnimIndex = character1;
    strc220->partnerAnimIndex = character2;

    strc220->fade.window = 0;
    strc220->fade.flags = 2;
    strc220->fade.brightness = 0;
    strc220->fade.speed = Q(0.5);
    strc220->fade.bldCnt = 0xBF;
    strc220->fade.bldAlpha = 0;
    ScreenFadeUpdateValues(&strc220->fade);

    if (gStageData.levelTimer <= gMedalTimes[gStageData.currentLevel][0]) {
        m4aSongNumStart(MUS_BOSS_CLEAR_GOLD);
    } else {
        m4aSongNumStart(MUS_BOSS_CLEAR);
    }
}

void sub_8053284(s32 unused0, s32 unused1, s32 unused2, s32 unused3)
{
    (void)unused0;
    (void)unused1;
    (void)unused2;
    (void)unused3;
    ModLuaScreens_OpenSimple("results", "act_clear", (int)CURRENT_GAME_MODE, 0x100U, NULL);
}

void sub_80533F4(u16 character)
{
    Strc_10_8055DA8 *temp_r0 = TASK_DATA(TaskCreate(Task_10_8055DA8, sizeof(Strc_10_8055DA8), 0x100U, 0U, NULL));
    temp_r0->character = character;
    temp_r0->unkE = 0;
    temp_r0->fade.window = 0;
    temp_r0->fade.flags = 1;
    temp_r0->fade.brightness = 0;
    temp_r0->fade.speed = Q(4);
    temp_r0->fade.bldCnt = 0xBF;
    temp_r0->fade.bldAlpha = 0;
}

void sub_8053440(Strc_220_sub_8053128 *strc220)
{
    Background *bg = &strc220->bg110;

    gDispCnt = DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_2;
    gBgCntRegs[1] = BGCNT_SCREENBASE(15) | BGCNT_CHARBASE(1) | BGCNT_PRIORITY(2);
    gBgCntRegs[2] = BGCNT_SCREENBASE(3) | BGCNT_CHARBASE(0) | BGCNT_WRAP | BGCNT_AFF256x256 | BGCNT_256COLOR | BGCNT_PRIORITY(1);

    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBgScrollRegs[1][0] = 16;
    gBgScrollRegs[1][1] = 116;
    gBgScrollRegs[2][0] = 0;
    gBgScrollRegs[2][1] = 0;
    gBgScrollRegs[3][0] = 0;
    gBgScrollRegs[3][1] = 0;

    bg->graphics.dest = BG_CHAR_ADDR(0);
    bg->graphics.anim = 0;
    bg->layoutVram = BG_SCREEN_ADDR(3);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_UNKNOWN_422;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->animFrameCounter = 0;
    bg->animDelayCounter = 0;
    bg->flags = BACKGROUND_FLAGS_BG_ID(2) | BACKGROUND_FLAG_4;
    bg->scrollX = 0;
    bg->scrollY = 0;
    DrawBackground(bg);
}

void sub_80534DC(Strc_220_sub_8053128 *strc220, s16 character1, s16 character2)
{
    s16 var_r1;
    s32 temp_r2;
    u32 temp_r4;
    void *temp_r5;
    Sprite *s = &strc220->sprite0;
    SpriteTransform *tf = &strc220->tf[0];

    s->frameFlags = 0x1000;
    s->frameFlags |= 0x20;
    BossClear_SetPose(s, character1, 0);
    s->x = 66;
    s->y = 140;
    s->oamFlags = 0x400;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    tf->rotation = 0;
    tf->qScaleX = -Q(0.25);
    tf->qScaleY = +Q(0.25);
    tf->x = s->x;
    tf->y = s->y;

    s = (Sprite *)&strc220->sprite28;
    tf = &strc220->tf[1];
    s->frameFlags = 0x1000;
    s->frameFlags |= 0x21;
    BossClear_SetPose(s, character2, 0);
    s->x = 48;
    s->y = 140;
    s->oamFlags = SPRITE_OAM_ORDER(17);
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
    tf->rotation = 0;
    tf->qScaleX = -Q(0.125);
    tf->qScaleY = +Q(0.125);
    tf->x = s->x;
    tf->y = s->y;

    if (strc220->cheeseSpriteIndex != CSI_NONE) {
        s = &strc220->sprCheese;
        s->frameFlags = 0x1000;
        s->frameFlags |= (strc220->cheeseSpriteIndex - 1) | 0x20;
        s->anim = sCheeseBossClear[0][0];
        s->x = (strc220->cheeseSpriteIndex != CSI_PLAYER_IS_CREAM) ? 48 : 66;
        s->y = 140;
        s->oamFlags = 0x400;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->variant = sCheeseBossClear[0][1];
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
        s->hitboxes[1].index = -1;
    }
}

void sub_805365C(Strc_220_sub_8053128 *strc220)
{
    s16 temp_r4_2;
    s16 var_r5;
    u16 temp_r4;
    u32 temp_r0_2;
    void *temp_r0;
    void *var_r4;
    DmaIoData sp00 = { 0x100, 0, 0, 0x100, 0, 0, 0, 0 };
    const s32 countA = MAX_DISPLAY_HEIGHT;
    const s32 countB = 256;

    strc220->data15C = EwramMalloc(countA * sizeof(sp00));

    var_r4 = strc220->data15C;
    for (var_r5 = 0; var_r5 < countA; var_r5++, var_r4 += sizeof(DmaIoData)) {
        CpuCopy16(&sp00, var_r4, sizeof(sp00));
    }

    strc220->data160 = EwramMalloc(countB * sizeof(u32));
    for (var_r5 = 0; var_r5 < countB; var_r5++) {
        strc220->data160[var_r5] = 0x100000 / (0x400 + (var_r5 * 0x10));
    }
}

void sub_80536F0(Strc_220_sub_8053128 *strc220)
{
    Sprite *var_r2 = &strc220->sprites17C[0];
    s16 i;

    for (i = 0; i < 4; i++, var_r2++) {
        // NOTE(Jace): I know this is a debug graphic
        //             but not assigning it a VRAM pointer is weird...
        var_r2->frameFlags |= 0x80000;
        var_r2->anim = ANIM_DEBUG_CONV_TEXT;
        var_r2->x = 0;
        var_r2->y = 0;
        var_r2->oamFlags = 0;
        var_r2->qAnimDelay = 0;
        var_r2->prevAnim = -1;
        var_r2->variant = i;
        var_r2->prevVariant = -1;
        var_r2->animSpeed = 0x10;
        var_r2->hitboxes[0].index = -1;
    }
}

// TODO: Fake-match
void Task_220_805374C(void)
{
    DmaIoData *ioData;
    s16 line;
    s16 diff;
    u16 var_r4;

    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    gHBlankCopySize = sizeof(DmaIoData);
    gHBlankCopyTarget = (void *)&REG_BG2PA;

    gBgOffsetsHBlankPrimary = ioData = strc->data15C;
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    strc->unk168 += strc->unk16E;
    strc->unk168 &= 0xFFF;
    strc->unk16A += strc->unk170;
    strc->unk16A &= 0x7FF;
    strc->unk176 += strc->unk172;
    strc->unk178 += strc->unk174;
    gBgScrollRegs[0][0] = (strc->unk176 >> 4) & 0xFF;
    gBgScrollRegs[0][1] = (strc->unk178 >> 4) & 0xFF;

    for (line = 0; line < 160; line++, ioData++) {
        diff = ABS(line - strc->unk166);

        var_r4 = (strc->data160[diff] * diff * 2) + ((u16)strc->unk16A * 0x10);
        if (line < strc->unk166) {
            if ((s16)var_r4 < 0) {
                var_r4 -= 0x8000;
            }
        } else {
            if ((s16)var_r4 >= 0) {
                var_r4 += 0x8000;
            }
        }

        ioData->bg2pa = (s16)((u32)strc->data160[diff] / 4);
        ioData->bg2x_l = ((u32)(strc->data160[diff] * strc->unk164) / 4) + (strc->unk168 * 0x10);
        ioData->bg2y_l = (s16)var_r4;
    }
}

void Task_220_8053904(void)
{
    s16 *sp0;
    s16 temp_r0;
    s16 temp_r0_2;
    s16 temp_r0_4;
    s16 temp_r1_2;
    s16 temp_r1_4;
    s32 temp_r0_3;
    s32 temp_r1;
    s32 temp_r1_3;
    void *temp_r1_5;
    SpriteTransform *tf;

    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    gDispCnt = DISPCNT_OBJ_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    temp_r1 = (s32)(++strc->unk16C) >> 3;
    if (temp_r1 < 12) {
        strc->tf[0].y = strc->sprite0.y = strc->unk166 + temp_r1;
        strc->tf[1].y = strc->sprite28.y = ((strc->unk16C >> 3) + (u16)strc->unk166) - (strc->unk16C >> 4);
    }

    strc->tf[0].x = strc->sprite0.x = ((130 - ((96 - strc->unk16C) >> 1)) - ((96 - strc->unk16C) >> 2)) + ((96 - strc->unk16C) >> 3);
    strc->tf[1].x = strc->sprite28.x = 96 - ((96 - strc->unk16C) >> 2);
    strc->tf[0].qScaleX = -(((u16)strc->unk16C * 2) + Q(0.25));
    strc->tf[0].qScaleY = +(((u16)strc->unk16C * 2) + Q(0.25));
    strc->tf[1].qScaleX = -(((u16)strc->unk16C * 2) + Q(0.125));
    strc->tf[1].qScaleY = +(((u16)strc->unk16C * 2) + Q(0.125));
    Task_220_8054514();

    if ((UpdateScreenFade(&strc->fade) != SCREEN_FADE_RUNNING) && (strc->unk16C >= 96)) {
        strc->unk16C = 0;
        strc->unk16E = 0;
        strc->unk164 = 0;
        strc->unk166 = 0x8C;
        BossClear_SetPose(&strc->sprite0, strc->playerAnimIndex, 0);
        strc->sprite0.frameFlags |= SPRITE_FLAG_MASK_ROT_SCALE_ENABLE | SPRITE_FLAG(ROT_SCALE, 0);
        strc->tf[0].qScaleX = -Q(1);
        strc->tf[0].qScaleY = +Q(1);
        strc->tf[0].x = 130;
        strc->tf[0].y = 150;
        BossClear_SetPose((Sprite *)&strc->sprite28, strc->partnerAnimIndex, 0);
        strc->sprite28.frameFlags |= SPRITE_FLAG_MASK_ROT_SCALE_ENABLE | SPRITE_FLAG(ROT_SCALE, 1);
        strc->tf[1].qScaleX = -Q(0.875);
        strc->tf[1].qScaleY = +Q(0.875);
        strc->tf[1].x = 96;
        strc->tf[1].y = 150;

        if (strc->cheeseSpriteIndex != CSI_NONE) {
            u32 flags;
            strc->sprCheese.anim = sCheeseBossClear[0][0];
            strc->sprCheese.variant = sCheeseBossClear[0][1];
            flags = strc->sprCheese.frameFlags;
            flags |= SPRITE_FLAG_MASK_ROT_SCALE_ENABLE;
            strc->sprCheese.frameFlags = flags | (strc->cheeseSpriteIndex - 1);
        }

        gBldRegs.bldCnt = 0x244;
        gBldRegs.bldAlpha = 0x10;
        gBldRegs.bldY = 0;
        gCurTask->main = Task_220_8053B28;
    }
}

void Task_220_8053B28(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    if ((GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();

    strc->tf[0].y = strc->sprite0.y = (u16)strc->unk166 + 10;
    strc->tf[1].y = strc->sprite28.y = (u16)strc->unk166 + 5;
    Task_220_8054514();

    if (++strc->unk16C >= 180) {
        strc->unk16C = 0;
        gCurTask->main = Task_220_8053BAC;
    }
}

void Task_220_8053BAC(void)
{
    s16 temp_r0;
    s16 temp_r0_2;
    s16 temp_r0_3;
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = +0x10;
    strc->unk174 = -0x10 - (strc->unk16C >> 1);

    if (++strc->unk16C <= 32) {
        strc->unk166 = (SIN(strc->unk16C * 8) >> 8) + 140;
    }

    strc->tf[0].y = strc->sprite0.y = (u16)strc->unk166 + 10;
    strc->tf[1].y = strc->sprite28.y = strc->unk166 + 5;
    Task_220_8054514();

    if (strc->unk16C >= 64) {
        gCurTask->main = Task_220_8053C70;
    }
}

void Task_220_8053C70(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();

    strc->unk172 = ((s32)(strc->unk16C - 64) >> 2) + 0x10;
    strc->unk174 = ((s32)(strc->unk16C - 64) >> 1) - 0x30;
    strc->unk16C++;
    strc->unk16E = strc->unk16C - 64;
    strc->unk170 = 48 - ((strc->unk16C - 64) >> 1);
    strc->tf[0].y = strc->sprite0.y = (u16)strc->unk166 + 10;
    strc->tf[1].y = strc->sprite28.y = (u16)strc->unk166 + 5;
    Task_220_8054514();

    if (strc->unk16C >= 128) {
        BossClear_SetPose(&strc->sprite0, strc->playerAnimIndex, 1);
        strc->sprite0.frameFlags &= ~0x20;
        strc->sprite0.frameFlags |= 0x400;
        strc->sprite0.x = 130;
        strc->sprite0.y = 150;
        BossClear_SetPose((Sprite *)&strc->sprite28, strc->partnerAnimIndex, 1);
        strc->sprite28.frameFlags = (strc->sprite28.frameFlags & ~0x21) | 0x400;
        strc->sprite28.x = 80;
        strc->sprite28.y = 150;

        if (strc->cheeseSpriteIndex != CSI_NONE) {
            strc->sprCheese.anim = sCheeseBossClear[1][0];
            strc->sprCheese.variant = sCheeseBossClear[1][1];
            strc->sprCheese.frameFlags &= ~((strc->cheeseSpriteIndex - 1) | 0x20);
            strc->sprCheese.frameFlags |= 0x400;
        }

        strc->unk16E = 0x40;
        strc->unk170 = 0;
        gCurTask->main = Task_220_8053DEC;
    }
}

void Task_220_8053DEC(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 temp_r0;

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x20;
    if ((s32)strc->unk174 > 0) {
        strc->unk174 = (u16)strc->unk174 - 1;
    }
    strc->unk16C = (u16)strc->unk16C + 2;
    strc->unk166 = (SIN(strc->unk16C * 2) >> 8) + 0x8C;
    strc->sprite0.x = 0x82;
    strc->sprite0.y = (u16)strc->unk166 + 0xA;
    strc->sprite28.x = 0x50;
    strc->sprite28.y = strc->unk166 + 0xA;
    Task_220_805448C();
    if ((s32)strc->unk16C > 0xFF) {
        strc->unk16C = 0;
        gCurTask->main = (void (*)())Task_220_8053EA4;
    }
}

void Task_220_8053EA4(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 temp_r0;
    s16 temp_r0_2;

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x20;
    strc->unk174 = 0;
    strc->sprite0.y = (u16)strc->unk166 + 10;
    strc->sprite28.y = strc->unk166 + 10;
    Task_220_805448C();
    if (strc->unk16C == 0x50) {
        sub_80545E0(strc->playerAnimIndex, strc->partnerAnimIndex);
    }

    if (++strc->unk16C >= 120) {
        BossClear_SetPose(&strc->sprite0, strc->playerAnimIndex, 2);
        BossClear_SetPose((Sprite *)&strc->sprite28, strc->partnerAnimIndex, 2);
        if (strc->cheeseSpriteIndex != CSI_NONE) {
            strc->sprCheese.anim = sCheeseBossClear[2][0];
            strc->sprCheese.variant = sCheeseBossClear[2][1];
        }
        strc->unk16C = 0;
        gCurTask->main = Task_220_8053FB8;
    }
}

void Task_220_8053FB8(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x20;
    strc->unk174 = 0;
    strc->sprite0.y = strc->unk166 + 10;
    strc->sprite28.y = strc->unk166 + 10;
    Task_220_805448C();
    if (strc->unk164 > -240) {
        strc->unk164--;
    }

    if (++strc->unk16C > 0x01A3) {
        strc->unk16C = 0;
        BossClear_SetPose(&strc->sprite0, strc->playerAnimIndex, 3);
        strc->sprite0.frameFlags |= 0x20;
        BossClear_SetPose((Sprite *)&strc->sprite28, strc->partnerAnimIndex, 3);
        strc->sprite28.frameFlags |= 0x21;

        if (strc->cheeseSpriteIndex != CSI_NONE) {
            strc->sprCheese.anim = sCheeseBossClear[3][0];
            strc->sprCheese.variant = sCheeseBossClear[3][1];
            strc->sprCheese.frameFlags |= 0x20 | (strc->cheeseSpriteIndex - 1);
        }
        gCurTask->main = (void (*)())Task_220_80540EC;
    }
}

void Task_220_80540EC(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 *unk166;
    s32 var;

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    if (strc->unk172 > 0x10) {
        strc->unk172--;
    }
    if (strc->unk174 < 16) {
        strc->unk174++;
    }

    strc->tf[0].x = strc->sprite0.x = (strc->unk16C >> 2) + 0x82;
    unk166 = &strc->unk166;
    var = ((strc->unk16C >> 3) - 10);
    strc->sprite0.y = *unk166 - var;
    strc->tf[0].y = strc->sprite0.y;
    strc->tf[1].x = strc->sprite28.x = (strc->unk16C >> 1) + 0x50;
    strc->tf[1].y = strc->sprite28.y = strc->unk166 + 10;
    strc->tf[0].qScaleX = strc->unk16C - Q(1);
    strc->tf[0].qScaleY = Q(1) - strc->unk16C;
    Task_220_8054514();
    strc->unk16E = (0x23 - (u16)strc->unk16C) * 2;
    strc->unk170 = 0 - ((u16)strc->unk16C * 2);

    if (++strc->unk16C > 0x1F) {
        strc->unk16C = 0;
        strc->unk16E = 0x10;
        strc->unk170 = -0x20;
        gCurTask->main = Task_220_8054208;
    }
}

void Task_220_8054208(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 temp_r0;
    s16 temp_r0_2;
    s16 temp_r0_3;

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x10;
    strc->unk174 = 0x10;
    strc->tf[0].y = strc->sprite0.y = strc->unk166 + 7;
    strc->tf[1].y = strc->sprite28.y = strc->unk166 + 0xB;
    Task_220_8054514();

    if (++strc->unk16C > 0x1D) {
        strc->unk16C = 0;
        gCurTask->main = (void (*)())Task_220_805429C;
    }
}

void Task_220_805429C(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 temp_r0_3;
    s16 temp_r0_4;
    s16 temp_r0_5;
    s16 temp_r0_6;
    s16 temp_r0_7;
    s16 temp_r0_8;
    s16 temp_r1;
    s16 temp_r1_2;
    s32 temp_r0;
    s32 temp_r0_2;
    s16 *unk166;

    if (((u32)GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (sub_802610C() != 0)) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x10;
    strc->unk174 = 0x10;
    temp_r0 = (s32)((strc->unk16C + 0x20) >> 3);
    if (temp_r0 < 10) {
        s32 var;
        unk166 = &strc->unk166;
        var = (temp_r0 - 10);
        strc->tf[0].y = strc->sprite0.y = *unk166 - var;
    }
    temp_r0 = strc->unk16C >> 3;
    if (temp_r0 < 10) {
        s32 var;
        unk166 = &strc->unk166;
        var = (temp_r0 - 10);
        strc->tf[1].y = strc->sprite28.y = (u16)*unk166 - var;
    }

    if (strc->unk16C < 0xC0) {
        strc->tf[0].x = strc->sprite0.x = ((s32)(strc->unk16C + 0x40) >> 3) + 0x82;
        strc->tf[0].qScaleX = (u16)strc->unk16C - 0xE0;
        strc->tf[0].qScaleY = 0xE0 - (u16)strc->unk16C;
    }

    strc->tf[1].x = strc->sprite28.x = (strc->unk16C >> 2) + 0x60;
    strc->tf[1].qScaleX = (u16)strc->unk16C - 0xE0;
    strc->tf[1].qScaleY = 0xE0 - (u16)strc->unk16C;
    Task_220_8054514();
    if (++strc->unk16C == 0x9F) {
        strc->fade.window = 0;
        strc->fade.flags = 1;
        strc->fade.brightness = 0;
        strc->fade.speed = 0x80;
        strc->fade.bldCnt = 0xBF;
        strc->fade.bldAlpha = 0;
    } else if (strc->unk16C > 0x9F) {
        UpdateScreenFade(&strc->fade);
    }
    if (strc->unk16C > 0xDF) {
        m4aMPlayFadeOut(&gMPlayInfo_BGM, 1U);
        gCurTask->main = Task_220_80543F8;
    }
}

void Task_220_80543F8(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    s16 temp_r0;

    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE) && sub_802610C()) {
        sub_802613C();
        return;
    }
    Task_220_805374C();
    strc->unk172 = 0x10;
    strc->unk174 = 0x10;

    if (++strc->unk16C >= 60) {
        sub_8000414(gStageData.currentLevel);
        if (gStageData.zone != 6) {
            StageIntro_ShowZoneName(gStageData.zone + 1, 0U, 0U);
            TaskDestroy(gCurTask);
            return;
        }
        WarpToMap(0x47, 0);
    }
}

void Task_220_805448C(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    Sprite *s;
    u16 var_r1;

    UpdateSpriteAnimation(&strc->sprite0);
    DisplaySprite(&strc->sprite0);
    s = (Sprite *)&strc->sprite28;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    if (strc->cheeseSpriteIndex != CSI_NONE) {
        UpdateSpriteAnimation(&strc->sprCheese);
        if (strc->cheeseSpriteIndex == CSI_PLAYER_IS_CREAM) {
            strc->sprCheese.x = (s16)(u16)strc->sprite0.x;
            strc->sprCheese.y = (u16)strc->sprite0.y;
        } else {
            strc->sprCheese.x = (s16)(u16)strc->sprite28.x;
            strc->sprCheese.y = (u16)strc->sprite28.y;
        }
        DisplaySprite(&strc->sprCheese);
    }
}

void Task_220_8054514(void)
{
    Strc_220_sub_8053128 *strc = TASK_DATA(gCurTask);
    Sprite *s;
    Sprite *s2;

    UpdateSpriteAnimation(&strc->sprite0);
    TransformSprite(&strc->sprite0, &strc->tf[0]);
    DisplaySprite(&strc->sprite0);

    s2 = (Sprite *)&strc->sprite28;
    UpdateSpriteAnimation(s2);
    TransformSprite(s2, &strc->tf[1]);
    DisplaySprite(s2);

    if (strc->cheeseSpriteIndex != CSI_NONE) {
        s = &strc->sprCheese;
        UpdateSpriteAnimation(s);
        if (strc->cheeseSpriteIndex == CSI_PLAYER_IS_CREAM) {
            strc->sprCheese.x = (s16)(u16)strc->sprite0.x;
            strc->sprCheese.y = (s16)(u16)strc->sprite0.y;
            TransformSprite(s, &strc->tf[0]);
        } else {
            strc->sprCheese.x = (s16)(u16)strc->sprite28.x;
            strc->sprCheese.y = (s16)(u16)strc->sprite28.y;
            TransformSprite(s, &strc->tf[1]);
        }
        DisplaySprite(&strc->sprCheese);
    }
}

void sub_80545E0(u16 paramA, u16 paramB)
{
    Strc_220_sub_8053128 *callingStrc = TASK_DATA(gCurTask);
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;

    callingStrc->fade.window = 0;
    callingStrc->fade.flags = 1;
    callingStrc->fade.brightness = 0;
    callingStrc->fade.speed = 0x400;
    callingStrc->fade.bldCnt = 0xBF;
    callingStrc->fade.bldAlpha = 0;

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
    ModLuaScreens_Open("results", paramsRef, 0x101U, &callingStrc->fade);
}

void Code13_ResultsFinish(void)
{
    u32 var_r4;
    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        sub_809BFE8(1);
    } else if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
        sub_8000538(gStageData.currentLevel);
        sub_8003D2C();

        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        CreateMainMenu(0, 2U);
    } else if (CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
        sub_8000538(gStageData.currentLevel);
        sub_8003D2C();

        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        CreateMainMenu(0, 3U);
    } else {
        sub_8000414(gStageData.currentLevel);

        if (gStageData.currentLevel == 72) {
            const char *campId = ModCampaign_GetActiveId();
            const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_1].charFlags.character);
            const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_2].charFlags.character);
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();

            if (!ModEndings_TriggerBestForEnding(campId ? campId : "vanilla_sa3",
                                                 p1Def ? p1Def->id : "sonic",
                                                 p2Def ? p2Def->id : "tails",
                                                 "true", 72)) {
                CreateCredRelatedStrc90(0);
            }
        } else if (gStageData.currentLevel == 71) {
            var_r4 = MetExtraBossEnableConditions() ? 1 : 0;
            if (var_r4 != 0) {
                sub_8003D2C();

                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();

                gStageData.unkBA = 0;
                WarpToMap(STAGE_NONAGGRESSION, 0);
            } else {
                const char *campId = ModCampaign_GetActiveId();
                const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_1].charFlags.character);
                const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_2].charFlags.character);
                sub_8003D2C();

                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();

                if (!ModEndings_TriggerBestForEnding(campId ? campId : "vanilla_sa3",
                                                     p1Def ? p1Def->id : "sonic",
                                                     p2Def ? p2Def->id : "tails",
                                                     "normal", 71)) {
                    CreatePreCreditsCutscene(0);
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
            const ModCharDef *p1Def = ModChar_Get(gPlayers[PLAYER_1].charFlags.character);
            const ModCharDef *p2Def = ModChar_Get(gPlayers[PLAYER_2].charFlags.character);
            int actNum = (gStageData.act >= ACT_1 && gStageData.act <= ACT_3) ? (gStageData.act - ACT_1 + 1) : 0;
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
            ctx.isBoss = (gStageData.act == ACT_BOSS) ? TRUE : FALSE;
            ctx.timeFrames = gStageData.levelTimer;
            ctx.rings = gStageData.rings;
            ctx.leaderId = (p1Def != NULL) ? p1Def->id : "";
            ctx.partnerId = (p2Def != NULL) ? p2Def->id : "";
            ctx.outcome = "clear";

            if (ModCampaign_OnStageComplete(&ctx, &tr)) {
                if (tr.kind == MOD_TRANSITION_CUTSCENE && tr.targetId[0] != '\0') {
                    bool32 isVanillaRescue
                        = ((strcmp(tr.targetId, "unlock_knuckles") == 0 && gStageData.zone == ZONE_2)
                           || (strcmp(tr.targetId, "unlock_amy") == 0 && gStageData.zone == ZONE_4)
                           || (strcmp(tr.targetId, "unlock_cream") == 0 && gStageData.zone == ZONE_6));
                    if (isVanillaRescue) {
                        sub_8055F28();
                        TaskDestroy(gCurTask);
                        handled = TRUE;
                    } else if (ModCutscenes_Has(tr.targetId) && ModCutscenes_PlayFullscreen(tr.targetId, LUA_NOREF)) {
                        handled = TRUE;
                    }
                } else if (tr.kind == MOD_TRANSITION_EVALUATE_ENDING) {
                    const char *campId = ModCampaign_GetActiveId();
                    sub_8003D2C();
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    if (!ModEndings_TriggerBest(campId ? campId : "vanilla_sa3",
                                                p1Def ? p1Def->id : "sonic",
                                                p2Def ? p2Def->id : "tails")) {
                        CreatePreCreditsCutscene(0);
                    }
                    handled = TRUE;
                }
            } else if ((gPlayers[PLAYER_1].charFlags.character == SONIC)
                       && (((gStageData.currentLevel == LEVEL_INDEX(ZONE_2, ACT_3))
                            && !(LOADED_SAVE->unlockedCharacters & CHARACTER_BIT(KNUCKLES)))
                           || ((gStageData.currentLevel == LEVEL_INDEX(ZONE_4, ACT_3))
                               && !(LOADED_SAVE->unlockedCharacters & CHARACTER_BIT(AMY)))
                           || ((gStageData.currentLevel == LEVEL_INDEX(ZONE_6, ACT_3))
                               && !(LOADED_SAVE->unlockedCharacters & CHARACTER_BIT(CREAM))))) {
                sub_8055F28();
                TaskDestroy(gCurTask);
                handled = TRUE;
            }

            if (!handled) {
                sub_8003D2C();

                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();

                WarpToMap(LEVEL_INDEX(gStageData.zone, ACT_HUB), gStageData.act - 2);
            }
        }
    }
}

void Task_10_8055DA8(void)
{
    Strc_10_8055DA8 *strc = TASK_DATA(gCurTask);
    ScreenFade *fade = &strc->fade;

    if (strc->unkE == 0) {
        if (UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) {
            strc->unkE = 1;
        }
    } else {
        sub_8001E58();
        sub_8003D2C();

        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        gStageData.unkD = 0;
        {
            Player *players = gPlayers;
            Player *p = &players[gStageData.playerIndex];
            sub_80B1AF4(p->charFlags.character, gStageData.zone, (u8)(ModCampaign_CollectibleMask(NULL) & 0xFFu));
        }
    }
}

void sub_8055F28(void)
{
    struct Task *t;
    Strc_38_8055F28 *strc;
    Player *p;

    if (gStageData.zone == ZONE_2) {
        t = TaskCreate(Task_38_8056714, sizeof(Strc_38_8055F28), 0x100, 0, NULL);
        Task_38_80566A8();
        sub_8001EEC(8);
    } else if (gStageData.zone == ZONE_4) {
        t = TaskCreate(Task_38_8056884, sizeof(Strc_38_8055F28), 0x100, 0, NULL);
        sub_8056818();
        sub_8001EEC(16);
    } else if (gStageData.zone == ZONE_6) {
        t = TaskCreate(Task_38_8056934, sizeof(Strc_38_8055F28), 0x100, 0, NULL);
        sub_80568CC();
        sub_8001EEC(2);
    } else {
        return;
    }

    strc = TASK_DATA(t);
    strc->unk34 = 0x78;
    strc->fade.window = 1;
    strc->fade.flags = 2;
    strc->fade.brightness = 0;
    strc->fade.speed = Q(4);
    strc->fade.bldCnt = 0xBF;
    strc->fade.bldAlpha = 0;

    if (gStageData.taskA4 != NULL) {
        TaskDestroy(gStageData.taskA4);
        gStageData.taskA4 = NULL;
    }

    gStageData.unk4 = 9;

    p = &gPlayers[PLAYER_1];
    if (ModChar_HasAttackCompanion(p)) {
        sub_801EBC0(0, p);
    }

    p = &gPlayers[PLAYER_2];
    if (ModChar_HasAttackCompanion(p)) {
        sub_801EBC0(0, p);
    }
}

void sub_805602C(void)
{
    sub_8003D2C();

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();

    TaskCreate(Task_8056A20, 0U, 0x100U, 0U, NULL);
    gStageData.unk4 = 6;
}

void sub_8056090(u16 arg0, u16 arg1, u16 arg2)
{
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;

    if (L != NULL) {
        lua_createtable(L, 0, 4);
        lua_pushstring(L, "mp_result");
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, arg0);
        lua_setfield(L, -2, "medal");
        lua_pushinteger(L, arg1);
        lua_setfield(L, -2, "result_variant");
        lua_pushinteger(L, arg2);
        lua_setfield(L, -2, "show_medal");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    ModLuaScreens_Open("results", paramsRef, 0x100U, NULL);
    sub_80299FC();
    m4aSongNumStart(MUS_VS_BGM_4);
}

void sub_8056120(u16 levelId)
{
    Strc_10_8056120 *strc;

    strc = TASK_DATA(TaskCreate(Task_10_8056984, sizeof(Strc_10_8056120), 0x100U, 0U, NULL));
    strc->levelId = levelId;
    strc->fade.window = 0;
    strc->fade.flags = 1;
    strc->fade.brightness = 0;
    strc->fade.speed = Q(4);
    strc->fade.bldCnt = 0xBF;
    strc->fade.bldAlpha = 0;
}

void sub_8056168(void)
{
    ScreenFade *fade;

    fade = TASK_DATA(TaskCreate(Task_Fade_80569B4, sizeof(ScreenFade), 0x100U, 0U, NULL));
    fade->window = 0;
    fade->flags = 1;
    fade->brightness = 0;
    fade->speed = Q(4);
    fade->bldCnt = 0xBF;
    fade->bldAlpha = 0;
}

bool32 MetExtraBossEnableConditions(void)
{
    const ModCharDef *leader = ModChar_Get(gPlayers[PLAYER_1].charFlags.character);
    const char *leaderId = (leader != NULL) ? leader->id : ((gPlayers[PLAYER_1].charFlags.character == SONIC) ? "sonic" : "");
    return ModCampaign_CheckExtraBossUnlock(leaderId);
}

void sub_80561E8(void)
{
    Strc_sub_80561E8 *strc = TASK_DATA(gCurTask);
    gWinRegs[WINREG_WIN0H] = WIN_RANGE(strc->winMinX, strc->winMaxX);
    gWinRegs[WINREG_WIN0V] = WIN_RANGE(strc->winMinY, strc->winMaxY);
}

void Task_38_80566A8(void)
{
    Player *p = &gPlayers[PLAYER_1];
    Player *partner = GET_SP_PLAYER_V1(PLAYER_2);

    p->charFlags.anim0 = 0;
    p->qWorldX = Q(7296);
    p->qWorldY = Q(1714);
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    partner->charFlags.anim0 = 0;
    partner->qWorldX = Q(7296) - Q(32);
    partner->qWorldY = Q(1714);
    partner->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    gCamera.SA2_LABEL(unk10) = gCamera.x = 7216;
    gCamera.SA2_LABEL(unk14) = gCamera.y = 1604;
}

void Task_38_8056714(void)
{
    Strc_38_8055F28 *strc = TASK_DATA(gCurTask);
    ScreenFade *fade = &strc->fade;

    if (UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) {
        if (--strc->unk34 == 0) {
            strc->unk34 = 600;
            sub_80AE770();
            gCurTask->main = Task_38_8056758;
        }
    }
}

void Task_38_8056758(void)
{
    Strc_38_8055F28 *strc = TASK_DATA(gCurTask);
    strc->unk34--;
}

// TODO: Unused?
void sub_8056770(void)
{
    ScreenFade *fade = TASK_DATA(gCurTask);
    fade->window = 1;
    fade->flags = 1;
    fade->brightness = 0;
    fade->speed = Q(4);
    fade->bldCnt = 0xBF;
    fade->bldAlpha = 0;
    gCurTask->main = Task_80567A0;
}

void Task_80567A0(void)
{
    ScreenFade *fade = TASK_DATA(gCurTask);
    if (UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) {
        sub_8003D2C();

        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        WarpToMap(LEVEL_INDEX(gStageData.zone, ACT_HUB), gStageData.act - 2);
    }
}

void sub_8056818(void)
{
    Player *p = &gPlayers[PLAYER_1];
    Player *partner = GET_SP_PLAYER_V1(PLAYER_2);

    p->charFlags.anim0 = 0;
    p->qWorldX = Q(7968);
    p->qWorldY = Q(754);
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    partner->charFlags.anim0 = 0;
    partner->qWorldX = Q(7968) - Q(32);
    partner->qWorldY = Q(754);
    partner->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    gCamera.SA2_LABEL(unk10) = gCamera.x = 7888;
    gCamera.SA2_LABEL(unk14) = gCamera.y = 644;
}

void Task_38_8056884(void)
{
    Strc_38_8055F28 *strc = TASK_DATA(gCurTask);
    ScreenFade *fade = &strc->fade;

    if (UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) {
        if (strc->unk34 == 60) {
            sub_80AE174();
        }

        if (--strc->unk34 == 0) {
            gCurTask->main = Task_nullsub_80568C8;
        }
    }
}

void Task_nullsub_80568C8(void) { }

void sub_80568CC(void)
{
    Player *p = &gPlayers[PLAYER_1];
    Player *partner = GET_SP_PLAYER_V1(PLAYER_2);

    p->charFlags.anim0 = 0;
    p->qWorldX = Q(12768);
    p->qWorldY = Q(274);
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    partner->charFlags.anim0 = 0;
    partner->qWorldX = Q(12768) - Q(32);
    partner->qWorldY = Q(274);
    partner->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_GRAVITY_SWITCHED | MOVESTATE_FACING_LEFT);

    gCamera.x = 12688;
    gCamera.SA2_LABEL(unk10) = 12688;
    gCamera.y = 164;
    gCamera.SA2_LABEL(unk14) = 164;
}

void Task_38_8056934(void)
{
    Strc_38_8055F28 *strc = TASK_DATA(gCurTask);
    ScreenFade *fade = &strc->fade;

    if (strc->unk34 == 120) {
        CreateUnkTask9C();
        strc->unk34--;
    }

    if ((UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) && (--strc->unk34 == 0)) {
        gCurTask->main = Task_nullsub_8056980;
    }
}

void Task_nullsub_8056980(void) { }

void Task_10_8056984(void)
{
    Strc_10_8056120 *strc10 = TASK_DATA(gCurTask);
    if (UpdateScreenFade(&strc10->fade) != SCREEN_FADE_RUNNING) {
        sub_8003D2C();
        gCurTask->main = Task_10_8056A58;
    }
}

void Task_Fade_80569B4(void)
{
    ScreenFade *fade = TASK_DATA(gCurTask);
    if (UpdateScreenFade(fade) != SCREEN_FADE_RUNNING) {
        sub_8003D2C();

        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        gStageData.warpId = 1;
        sub_8003D04(gStageData.zone);
    }
}

void Task_8056A20(void)
{
    sub_8053284(0, 0, 0, 0);
    gDispCnt &= ~DISPCNT_BG_ALL_ON;
    m4aSongNumStart(MUS_EXTRA_CLEAR);
    TaskDestroy(gCurTask);
}

void Task_10_8056A58(void)
{
    Strc_10_8056120 *strc10 = TASK_DATA(gCurTask);
    // BUG: Use-after-free.
    //      Retrieve the value before destroying the task.
    s16 levelId = strc10->levelId;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();

    WarpToMap(levelId, 0);
}
