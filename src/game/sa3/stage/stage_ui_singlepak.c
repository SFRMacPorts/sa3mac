#include "global.h"
#include "platform/shared/color_store.h"
#include "core.h"
#include "flags.h"
#include "color.h"
#include "mp_link_sync.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"

// TODO: Make sense of the various sprite array sizes...
#define HUD_SP_SPRITES_FIRST  8
#define HUD_SP_SPRITES_SECOND 5
#define HUD_SP_SPRITES_ALL    (HUD_SP_SPRITES_FIRST + HUD_SP_SPRITES_SECOND)
typedef struct {
    union {
        struct {
            /* 0x000 */ SpriteInstance firstGroup[HUD_SP_SPRITES_FIRST];
            /* 0x140 */ SpriteInstance secondGroup[HUD_SP_SPRITES_SECOND];
        } groups;

        SpriteInstance allSprites[HUD_SP_SPRITES_ALL];
    } s;
    /* 0x208 */ SpriteAffineParams tf;
    /* 0x214 */ ColorBits pulsePalette[16];
    /* 0x234 */ u8 palettePhase;
} SinglePakHudData; /* 0x238 */

void SinglePakHud_TaskMain();
void SinglePakHud_DrawOpponentArrow(void);
bool8 SinglePakHud_IsOpponentVisible();

void SinglePakHud_UpdateTimerDigits(void);
void SinglePakHud_PulseOpponentPalette(void);
void SinglePakHud_InitSprites(SinglePakHudData *strc);

extern const u8 kTimerDigitsSeconds[][2];
extern const u8 kTimerDigitsCentiseconds[][2];
// TODO: These palettes are probably identical to their idle animations, so maybe take from those directly in the future instead?
extern ColorBits kStageUiSinglePakRivalPalettes[4][16]; /* read from extracted/assets at start (palette_store.c) */


// TODO: Take this from pre-compiled graphics info data
#define HUD_SP_MARKER_WIDTH 16

void SinglePakHud_UpdateTimerDigits(void)
{
    u32 seconds;
    u32 minutes;
    u16 minutesDigit;
    u32 totalSeconds;
    u16 index;
    u16 secondsDigits;
    SinglePakHudData *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s;

    seconds = Div(gStageData.stageClock, 60);
    totalSeconds = seconds;
    index = (gStageData.stageClock - (seconds * 60));
    totalSeconds = (u16)totalSeconds;
    s = &strc->s.groups.firstGroup[6];
    s->variant = kTimerDigitsCentiseconds[index][0] + 16;
    s = &strc->s.groups.firstGroup[7];
    s->variant = kTimerDigitsCentiseconds[index][1] + 16;
    minutes = Div(totalSeconds, 60);
    totalSeconds = (totalSeconds - (minutes * 60));

    secondsDigits = totalSeconds;
    minutesDigit = minutes;
    s = &strc->s.groups.firstGroup[4];
    s->variant = kTimerDigitsSeconds[secondsDigits][0] + 16;
    s = &strc->s.groups.firstGroup[5];
    s->variant = kTimerDigitsSeconds[secondsDigits][1] + 16;
    s = &strc->s.groups.firstGroup[3];
    s->variant = minutesDigit + 16;
}

// TODO: Make this color-format-independent!
void SinglePakHud_PulseOpponentPalette(void)
{
    s32 unusedWord;
    s8 unusedDelta;
    s8 i;
    u16 srcColor;
    u16 whiteMix;
    u8 *unusedPtr;
    u8 unusedByte;
    u8 unusedByteB;
    s8 pulseLevel;
    s8 local_var;
    u32 channelMask;

    SinglePakHudData *strc = TASK_PAYLOAD(gRunningTask);

    if (gStageData.vsRivalIndex < MULTI_ROSTER_SIZE) {
        strc->palettePhase = (strc->palettePhase + 1) % 64u;
        if (0x20 & strc->palettePhase) {
            pulseLevel = 0x40 - strc->palettePhase;
        } else {
            pulseLevel = strc->palettePhase;
        }

        for (i = 0, local_var = pulseLevel; i < (s32)ARRAY_COUNT(strc->pulsePalette); i++) {
            ColorBits r, g, b;

            srcColor = kStageUiSinglePakRivalPalettes[gStageData.vsRivalIndex][i];

            whiteMix = (31 * (32 - local_var)) >> 5;
            r = ((((srcColor & 0x1F) * local_var) >> 5) + whiteMix) & 0x1F;
            g = (((((srcColor >> 5) & 0x1F) * local_var) >> 5) + whiteMix) & 0x1F;
            b = (((((srcColor >> 10) & 0x1F) * local_var) >> 5) + whiteMix) & 0x1F;
            strc->pulsePalette[i] = r | (g << 5) | b << 10;
        }

        Colors_FillRows("stage_ui_singlepak", strc->pulsePalette, 8 * PAL_BANK_COLORS, ARRAY_COUNT(strc->pulsePalette));
    }
}

void SinglePakHud_InitSprites(SinglePakHudData *strc)
{
    SpriteInstance spriteTemplate;
    s32 unusedSlot;
    SpriteInstance *s;
    s16 i;

    CpuFill32(0, &spriteTemplate, sizeof(spriteTemplate));
    spriteTemplate.lastAnimId = -1;
    spriteTemplate.lastVariantId = -1;
    spriteTemplate.playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    spriteTemplate.hitboxSlots[0].index = -1;

    s = &strc->s.allSprites[0];
    for (i = 0; i < (s32)ARRAY_COUNT(strc->s.allSprites); i++, s++) {
        CpuCopy32(&spriteTemplate, s, sizeof(spriteTemplate));
    }

    s = &strc->s.allSprites[0];
    s->animId = 1421;
    s->variant = 0;
    s->x = 140;
    s->y = 10;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 26;
    s->x = 180;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 26;
    s->x = 210;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 16;
    s->x = 170;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 16;
    s->x = 190;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 16;
    s->x = 200;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 16;
    s->x = 220;
    s->y = 20;

    s++;
    s->animId = ANIMATION_ASCII;
    s->variant = 16;
    s->x = 230;
    s->y = 20;

    s++;
    s->animId = ANIMATION_VS_CHAO_ICON;
    s->variant = 0;
    s->frameFlags |= 0x40000;
    s->colors = Colors_Row("stage_ui_singlepak", 0);
    s->x = 10;
    s->y = 2;

    s++;
    s->animId = ANIMATION_VS_CHAO_ICON;
    s->variant = 0;
    s->frameFlags |= 0x40000;
    s->colors = Colors_Row("stage_ui_singlepak", 1);
    s->x = 30;
    s->y = 2;

    s++;
    s->animId = ANIMATION_VS_CHAO_ICON;
    s->variant = 0;
    s->frameFlags |= 0x40000;
    s->colors = Colors_Row("stage_ui_singlepak", 2);
    s->x = 50;
    s->y = 2;

    s++;
    s->animId = ANIMATION_VS_CHAO_ICON;
    s->variant = 0;
    s->frameFlags |= 0x40000;
    s->colors = Colors_Row("stage_ui_singlepak", 3);
    s->x = 70;
    s->y = 2;

    s++;
    s->animId = ANIMATION_INDICATOR_SONIC;
    s->variant = 0;
    s->frameFlags |= 0x40020 | gAffineSlotNext;
    s->colors = Colors_Row("stage_ui_singlepak", 8);
    s->x = 120;
    s->y = 140;

    gAffineSlotNext += 1;
    strc->tf.rotation = 0;
    strc->tf.qScaleX = Q(1);
    strc->tf.qScaleY = Q(1);
    strc->tf.x = 120;
    strc->tf.y = 140;
    SpriteXform_Apply(s, &strc->tf);

    /* rows 0-3: the four players' colours */
    for (i = 0; i < 4; i++) {
        Colors_FillRows("stage_ui_singlepak", kStageUiSinglePakRivalPalettes[i], i * PAL_BANK_COLORS, 16);
    }

    s = &strc->s.allSprites[0];
    for (i = 0; i < (s32)ARRAY_COUNT(strc->s.allSprites); i++, s++) {
        SpriteAnim_Step(s);
    }
}

void SinglePakHud_DrawSprites()
{
    SpriteInstance *sprite;
    SpriteInstance *s2;
    s16 i;
    u32 flashPalId;
    u32 timer;
    u32 max;
    u8 pPalId;

    SinglePakHudData *strc = TASK_PAYLOAD(gRunningTask);

    for (i = 0; i < HUD_SP_SPRITES_SECOND - 1; i++) {
        if (gStageData.vsRivalIndex == i) {
            strc->s.groups.secondGroup[i].colors = Colors_Row("stage_ui_singlepak", 8);
        } else {
            strc->s.groups.secondGroup[i].colors = Colors_Row("stage_ui_singlepak", i);
        }
    }

    if ((gStageData.vsRivalIndex != gStageData.playerIndex) && (gStageData.vsRivalIndex != 0xFF)
        && !SinglePakHud_IsOpponentVisible()) {
        SinglePakHud_DrawOpponentArrow();
        sprite = &strc->s.groups.secondGroup[HUD_SP_SPRITES_SECOND - 1];
        SpriteAnim_Step(sprite);
        SpriteDraw_Emit(sprite);
    }
    sprite = &strc->s.groups.secondGroup[0];
    for (i = 0; i < 4; i++, sprite++) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i)) {
            SpriteAnim_Step(sprite);
            SpriteDraw_Emit(sprite);
        }
    }
    sprite = &strc->s.allSprites[0];
    SpriteAnim_Step(sprite);
    SpriteDraw_Emit(sprite);

#define HUD_SP_LOOP_SPRITES 2
    sprite = &strc->s.allSprites[1];
    for (i = 0; i < HUD_SP_LOOP_SPRITES; i++, sprite++) {
        SpriteAnim_Step(sprite);
        SpriteDraw_Emit(sprite);
    }

    if ((gStageData.stageClock < DURATION_FRAMES(1, 0)) && (gStageData.stageClock & 0x10)) {
        flashPalId = 1;
    } else {
        flashPalId = 0;
    }

    for (i = 0; i < (HUD_SP_SPRITES_FIRST - HUD_SP_LOOP_SPRITES - 1); i++, sprite++) {
        SpriteAnim_Step(sprite);
        sprite->colors = flashPalId ? Colors_Find("hud.warning") : COLORS_NONE;
        SpriteDraw_Emit(sprite);
        sprite->colors = COLORS_NONE;
    }
#undef HUD_SP_LOOP_SPRITES
}

void SinglePakHud_DrawOpponentArrow()
{
    PlayerActor *player;
    PlayerActor *opponent;
    s16 indicatorX;
    s16 indicatorY;
    SpriteInstance *s;
    SpriteAffineParams *tf;
    SinglePakHudData *strc = TASK_PAYLOAD(gRunningTask);

    player = &gPlayers[gStageData.playerIndex];
    opponent = &gPlayers[gStageData.vsRivalIndex];
    s = &strc->s.groups.secondGroup[4];
    indicatorX = I(player->qWorldX - opponent->qWorldX);
    indicatorY = I(player->qWorldY - opponent->qWorldY);
    s->frameFlags = 0x40020 | gAffineSlotNext;
    gAffineSlotNext++;

    strc->tf.rotation = (Sprite_CalcVectorAngle(indicatorY >> 2, indicatorX >> 2) - Q(1)) & 0x3FF;

    indicatorX = -indicatorX;
    indicatorX += (I(player->qWorldX) - gCameraState.x);
    indicatorY = -indicatorY;
    indicatorY += (I(player->qWorldY) - gCameraState.y);

    if (indicatorX < HUD_SP_MARKER_WIDTH) {
        indicatorX = HUD_SP_MARKER_WIDTH;
    } else if (indicatorX > DISPLAY_WIDTH - HUD_SP_MARKER_WIDTH) {
        indicatorX = DISPLAY_WIDTH - HUD_SP_MARKER_WIDTH;
    }

    if (indicatorY < HUD_SP_MARKER_WIDTH + 8) {
        indicatorY = HUD_SP_MARKER_WIDTH + 8;
    } else if (indicatorY > DISPLAY_HEIGHT - HUD_SP_MARKER_WIDTH) {
        indicatorY = DISPLAY_HEIGHT - HUD_SP_MARKER_WIDTH;
    }
    strc->tf.x = indicatorX;
    strc->tf.y = indicatorY;
    SpriteXform_Apply(s, &strc->tf);
}

void SinglePakHud_Create(void)
{
    SinglePakHudData *strc;

    strc = TASK_PAYLOAD(Tasks_Spawn(SinglePakHud_TaskMain, sizeof(SinglePakHudData), 0x2100U, 0U, NULL));
    SinglePakHud_InitSprites(strc);
    strc->palettePhase = 0;
}

void SinglePakHud_TaskMain(void)
{
    SinglePakHud_UpdateTimerDigits();
    SinglePakHud_PulseOpponentPalette();
    SinglePakHud_DrawSprites();
}

bool8 SinglePakHud_IsOpponentVisible(void)
{
    PlayerActor *opponent = &gPlayers[gStageData.vsRivalIndex];
    SpriteInstanceHb2 *s = &opponent->bodyDraw->s;

    if ((s->x > 0) && (s->x < DISPLAY_WIDTH) && (s->y > 0) && (s->y < DISPLAY_HEIGHT)) {
        return TRUE;
    }
    return FALSE;
}
