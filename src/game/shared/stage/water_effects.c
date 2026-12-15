#include "global.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "color.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/water_effects.h"
#include "game/sa3/stage/stage.h"
#include "constants/anim_commands.h"
#include "constants/animations.h"
#include "platform/shared/video_config.h"
#include "platform/shared/color_store.h"
#include "platform/shared/sprite_store.h"

/* This module is certainly based on the SA2 code, but heavily modified in SA3. */

#define COLOR_SIZE sizeof(ColorRaw)

#define BG_COPY_SIZE  (16 * (PALETTE_LEN_4BPP * COLOR_SIZE))

void MaskPaletteWithUnderwaterColor(u32 *dst, u32 *src, u32 mask, s32 size);
void Task_StageWaterTask(void);
bool16 IsWaterVisible(Water *water);
void TaskDestructor_8052C18(Task *t);
void sub_8052C54(void);
void VCountCB_WaterEffectCopyPalettes(void);
void sub_8052D2C(Water *water);

#include "platform/shared/mod_characters.h"

#define WATER_MASK_COLOR_A 0x7BDE
#define WATER_MASK_COLOR_B 0x739C
#define WATER_MASK_A       ((WATER_MASK_COLOR_A << 16) | WATER_MASK_COLOR_A)
#define WATER_MASK_B       ((WATER_MASK_COLOR_B << 16) | WATER_MASK_COLOR_B)

#define WATER_SURFACE_SPRITE_COUNT ((DISPLAY_WIDTH + 16) / 16)

#define WATER_MASK_PALETTE_CHUNK(in, waterMask)                                                                                            \
    ({                                                                                                                                     \
        u32 temp1, temp2;                                                                                                                  \
        temp1 = (in);                                                                                                                      \
        temp2 = temp1;                                                                                                                     \
        temp2 = ((temp2 & WATER_MASK_A) + (((temp1 & WATER_MASK_B) + (WATER_MASK_B & (waterMask))) >> 1));                                 \
        temp2 >>= 1;                                                                                                                       \
    })

static inline void MaskPaletteWithUnderwaterColor_inline(u32 *dst, u32 *src, u32 mask, s32 size)
{
    u32 k = (size >> 4);
    while (k-- > 0) {
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
    }
}

void CreateStageWaterTask(s32 arg0, u32 flags)
{
    Water *water;
    void *temp_r0;
    Sprite *s;

    gCamera.task54 = TaskCreate(Task_StageWaterTask, sizeof(Water), 0xFFFE, 0, &TaskDestructor_8052C18);
    water = TASK_DATA(gCamera.task54);
    water->currentWaterLevel = -1;
    water->targetWaterLevel = -1;
    water->SA2_LABEL(unk2) = -1;
    water->SA2_LABEL(unk1) = -1;
    water->flags = flags & 0x100;
    water->blendColors = arg0;
    sub_8052D2C(water);
    s = &water->s;
    s->anim = ANIM_WATER_SURFACE;
    s->variant = 0;
    s->prevVariant = -1;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->frameFlags = 0;
    UpdateSpriteAnimation(s);
}

void MaskPaletteWithUnderwaterColor(u32 *dst, u32 *src, u32 mask, s32 size)
{
    u32 k = (size >> 4);
    while (k-- > 0) {
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
        *dst++ = WATER_MASK_PALETTE_CHUNK(*src++, mask);
    }
}

void sub_805274C(ColorRaw *arg0, ColorRaw *arg1, u32 arg2, s32 count)
{
    while ((count--) != 0) {
        ColorRaw color = ((*arg1) >> 0x0) & 0x1F;
        u8 g = ((*arg1) >> 0x5) & 0x1F;
        u8 b = ((*arg1) >> 0xA) & 0x1F;

        color = (color >> 1) & 0x1F;
        g = (g >> 1) & 0x1F;
        color |= g << 5;
        b = (b >> 1) & 0x1F;
        color |= b << 10;
        *arg0 = color;

        arg0++;
        arg1++;
    }
}

void Task_StageWaterTask(void)
{
    Vec2_16 surfaceSpritePositions[(MAX_DISPLAY_WIDTH + 31) / 16];
    struct Camera *sp68;
    Sprite *s;
    Water *water;
    Vec2_16 *temp_r1_5;
    Vec2_16 *var_r4;
    s16 temp_r0_3;
    s16 zone;
    s16 temp_r4_3;
    s16 var_r5;
    s32 temp_r1_3;
    s8 var_r0_2;
    u16 temp_r1_4;
    u16 temp_r4_2;
    u16 var_r0;
    u32 temp_r0;
    u32 temp_r0_4;
    u32 var_r0_3;
    s16 i;
    s16 line;
    s16 sprIdx;
    s16 var_sb;
    u8 temp_r0_2;
    u16 *var_r2;

    water = TASK_DATA(gCurTask);
    sp68 = &gCamera;
    var_sb = 0;
    if (IsWaterVisible(water)) {
        water->isActive = TRUE;
        sp68->unk69 = 1;
    } else {
        water->isActive = FALSE;
        sp68->unk69 = 0;
    }
    if (!water->isActive) {
        gFlags &= ~FLAGS_40;
        return;
    }

    {
        s16 someY = (water->currentWaterLevel - gCamera.y);
        if (GAME_MODE_IS_SINGLE_PLAYER(CURRENT_GAME_MODE)) {
            u32 timer = ((u32)(gStageData.timer & 0x1FF) >> 1);
            gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
            gHBlankCopyTarget = (void *)&REG_BG3HOFS;
            gHBlankCopySize = 2;
            var_r2 = gBgOffsetsHBlankPrimary;

            {
                s32 bgWaterY = VideoConfig_WorldYToBgY(someY);
                for (line = 0; line < BG_NATIVE_HEIGHT; line++) {
                    if (bgWaterY < line) {
                        *var_r2 = (SIN(((timer + (line * 2)) * 0x10) & ONE_CYCLE) >> 0xC) + 8;
                    } else {
                        *var_r2 = (u16)gBgScrollRegs[3][0];
                    }
                    var_r2++;
                }
            }
        }
    }

    zone = (gStageData.zone - 1);
    if (gStageData.zone == 4 && gStageData.act == 9) {
        var_sb++;
    }
    if (CURRENT_GAME_MODE != GAME_MODE_MP_MULTI_PACK) {
        var_r5 = 3;
    } else {
        var_r5 = 4;
    }
    /* Sprites below the water line take their underwater colours (color_store.h): the game's list
     * for each list it keeps on this zone, each character's own for its normal colours, and the
     * zone's water look for anything else. */
    gSpriteWaterZone = zone + var_sb;
    gSpriteWaterLook = Colors_WaterLook(gSpriteWaterZone, (u16)water->blendColors);
    for (i = 0; i < var_r5; i++) {
        u16 character = gPlayers[i].charFlags.character;
        const ModCharDef *c = ModChar_Get(character);
        u16 under = ModChar_UnderwaterColors(character, gSpriteWaterZone);
        if (c != NULL && c->colors.normal != COLORS_NONE && under != COLORS_NONE) {
            Colors_SetUnderwater(c->colors.normal, gSpriteWaterZone, under);
        }
    }

    MaskPaletteWithUnderwaterColor((u32 *)&water->wd.pal[16][0], (u32 *)gBgPalette, water->blendColors, 0x100);

    gVBlankCallbacks[gNumVBlankCallbacks++] = sub_8052C54;
    gFlags |= FLAGS_EXECUTE_VBLANK_CALLBACKS;

    if (water->currentWaterLevel <= sp68->y) {
        water->SA2_LABEL(unk2) = 0;
    } else if (water->currentWaterLevel < (sp68->y + DISPLAY_HEIGHT)) {
        water->SA2_LABEL(unk2) = water->currentWaterLevel - sp68->y;
    } else {
        water->SA2_LABEL(unk2) = -1;
    }

    if ((int_vcount)(water->SA2_LABEL(unk1) - 1) < (DISPLAY_HEIGHT - 1)) {
        s32 theX;
        s32 theY;
        s16 baseX;
        s = &water->s;
        theX = sp68->x;
        theX += (gStageData.timer >> 2);
        theX &= 7;
        theX = -theX;
        s->x = theX;
        baseX = theX;
        theY = s->y = water->SA2_LABEL(unk2) + 1;

        s->frameFlags |= (SPRITE_FLAG_MASK_19 | SPRITE_FLAG_MASK_18);
        UpdateSpriteAnimation(s);

        if (gStageData.timer & 0x2) {
            s32 surfaceSpriteCount = MIN((s32)ARRAY_COUNT(surfaceSpritePositions), (s32)((DISPLAY_WIDTH + 23) / 16));
            var_r4 = &surfaceSpritePositions[0];
            DisplaySprite(s);

            for (sprIdx = surfaceSpriteCount; sprIdx > 0; sprIdx--, var_r4++) {
                baseX += 16;
                var_r4->x = baseX;
                var_r4->y = theY;
            }

            DisplaySprites(s, surfaceSpritePositions, surfaceSpriteCount);
        }
    }

    if ((int_vcount)(water->SA2_LABEL(unk2) - 1) < (DISPLAY_HEIGHT - 1)) {
        REG_IME = 0;
        gIntrTable[INTR_INDEX_VCOUNT] = VCountCB_WaterEffectCopyPalettes;
        REG_IME = 1;
        sa2__gUnknown_03002874 = water->SA2_LABEL(unk2) - 1;
        gFlags |= FLAGS_40;
    } else {
        REG_IME = 0;
        gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
        REG_IME = 1;

        gFlags &= ~FLAGS_40;
    }
}

bool16 IsWaterVisible(Water *water)
{
    WaterRange *waterRange;
    s16 i;
    s32 count = gStageData.waterRangesCount;

    if (count == 0) {
        return FALSE;
    }

    {
        s32 camMinX, camMaxX, camMinY, camMaxY;
        s32 rMinX, rMaxX, rMinY, rMaxY;
        camMinX = gCamera.x;
        camMaxX = camMinX + DISPLAY_WIDTH;
        camMinY = gCamera.y;
        camMaxY = camMinY + DISPLAY_HEIGHT;

        for (waterRange = gStageData.waterRanges, i = 0; i < gStageData.waterRangesCount; i++, waterRange++) {
            rMinX = waterRange->minX;
            rMinY = waterRange->minY;
            rMaxX = waterRange->maxX;
            rMaxY = waterRange->maxY;

            if ((rMinX < camMaxX) && (rMinY < camMaxY) && (rMaxX > camMinX) && (rMaxY > camMinY)) {
                water->currentWaterLevel = waterRange->minY;
                water->targetWaterLevel = waterRange->minY;
                return TRUE;
            }
        }
    }

    return FALSE;
}

void TaskDestructor_8052C18(Task *t)
{
    gFlags &= ~FLAGS_40;
    gSpriteUnderwaterNow = FALSE;
    REG_IME = 0;
    gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
    REG_IME = 1;
    gCamera.task54 = NULL;
}

void sub_8052C54(void)
{
    Water *water = TASK_DATA(gCamera.task54);
    water->SA2_LABEL(unk1) = water->SA2_LABEL(unk2);
    water->flags &= ~1;

    if (water->SA2_LABEL(unk2) == 0) {
        DmaCopy32(3, &water->wd.pal[16][0], BG_PLTT, BG_COPY_SIZE);
        gSpriteUnderwaterNow = TRUE;
        gFlags |= (FLAGS_UPDATE_BACKGROUND_PALETTES | FLAGS_UPDATE_SPRITE_PALETTES);
    }
}

// The background colours below the water line; sprites take their underwater colours from this line
// on (color_store.h)
void VCountCB_WaterEffectCopyPalettes(void)
{
    Water *water = TASK_DATA(gCamera.task54);

    DmaCopy32(3, &water->wd.pal[16][0], BG_PLTT, BG_COPY_SIZE);
    gSpriteUnderwaterNow = TRUE;
    gFlags |= (FLAGS_UPDATE_BACKGROUND_PALETTES | FLAGS_UPDATE_SPRITE_PALETTES);

    REG_IF = INTR_FLAG_VCOUNT;
}

void sub_8052D2C(Water *smol) { }
