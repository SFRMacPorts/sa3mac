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

#define PAL_ENTRY_BYTES sizeof(ColorBits)

#define BG_PAL_COPY_BYTES  (16 * (PAL_BANK_COLORS * PAL_ENTRY_BYTES))

void Water_BlendPaletteToTint(u32 *dst, u32 *src, u32 mask, s32 size);
void Water_TaskUpdateSurface(void);
bool16 Water_FindBoxInView(WaterEffectState *water);
void Water_OnDestroy(TaskNode *t);
void Water_VBlankLatchSurface(void);
void Water_VCountSwapPalettes(void);
void Water_InitNoOp(WaterEffectState *water);

#include "platform/shared/mod_characters.h"

#define WATER_KEEP_BITS_A 0x7BDE
#define WATER_KEEP_BITS_B 0x739C
#define WATER_KEEP_PAIR_A ((WATER_KEEP_BITS_A << 16) | WATER_KEEP_BITS_A)
#define WATER_KEEP_PAIR_B ((WATER_KEEP_BITS_B << 16) | WATER_KEEP_BITS_B)

#define WATER_SURFACE_TILE_COUNT ((DISPLAY_WIDTH + 16) / 16)

#define WATER_TINT_WORD(in, waterMask)                                                                                            \
    ({                                                                                                                                     \
        u32 temp1, temp2;                                                                                                                  \
        temp1 = (in);                                                                                                                      \
        temp2 = temp1;                                                                                                                     \
        temp2 = ((temp2 & WATER_KEEP_PAIR_A) + (((temp1 & WATER_KEEP_PAIR_B) + (WATER_KEEP_PAIR_B & (waterMask))) >> 1));                                 \
        temp2 >>= 1;                                                                                                                       \
    })

static inline void Water_BlendPaletteInline(u32 *dst, u32 *src, u32 mask, s32 size)
{
    u32 k = (size >> 4);
    while (k-- > 0) {
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
    }
}

void Water_StartStageTask(s32 packedBlendColors, u32 flags)
{
    WaterEffectState *water;
    void *unusedTaskData;
    SpriteInstance *s;

    gCameraState.waterTask = Tasks_Spawn(Water_TaskUpdateSurface, sizeof(WaterEffectState), 0xFFFE, 0, &Water_OnDestroy);
    water = TASK_PAYLOAD(gCameraState.waterTask);
    water->surfaceY = -1;
    water->goalSurfaceY = -1;
    water->surfaceScanline = -1;
    water->latchedSurfaceScanline = -1;
    water->flags = flags & 0x100;
    water->tintPair = packedBlendColors;
    Water_InitNoOp(water);
    s = &water->s;
    s->animId = ANIMATION_WATER_SURFACE;
    s->variant = 0;
    s->lastVariantId = -1;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    SpriteAnim_Step(s);
}

void Water_BlendPaletteToTint(u32 *dst, u32 *src, u32 mask, s32 size)
{
    u32 k = (size >> 4);
    while (k-- > 0) {
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
        *dst++ = WATER_TINT_WORD(*src++, mask);
    }
}

void Water_HalveColorChannels(ColorBits *dst, ColorBits *src, u32 unusedMask, s32 count)
{
    while ((count--) != 0) {
        ColorBits color = ((*src) >> 0x0) & 0x1F;
        u8 g = ((*src) >> 0x5) & 0x1F;
        u8 b = ((*src) >> 0xA) & 0x1F;

        color = (color >> 1) & 0x1F;
        g = (g >> 1) & 0x1F;
        color |= g << 5;
        b = (b >> 1) & 0x1F;
        color |= b << 10;
        *dst = color;

        dst++;
        src++;
    }
}

void Water_TaskUpdateSurface(void)
{
    PointS16 surfaceSpritePositions[(MAX_DISPLAY_WIDTH + 31) / 16];
    struct CameraState *cam;
    SpriteInstance *s;
    WaterEffectState *water;
    PointS16 *unusedPosPtr;
    PointS16 *posCursor;
    s16 unusedS16A;
    s16 zone;
    s16 unusedS16B;
    s16 playerPalCount;
    s32 unusedS32;
    s8 unusedS8;
    u16 unusedU16A;
    u16 unusedU16B;
    u16 unusedU16C;
    u32 unusedU32A;
    u32 unusedU32B;
    u32 unusedU32C;
    s16 i;
    s16 line;
    s16 sprIdx;
    s16 zonePalOffset;
    u8 unusedU8;
    u16 *hofsCursor;

    water = TASK_PAYLOAD(gRunningTask);
    cam = &gCameraState;
    zonePalOffset = 0;
    if (Water_FindBoxInView(water)) {
        water->isActive = TRUE;
        cam->waterVisible = 1;
    } else {
        water->isActive = FALSE;
        cam->waterVisible = 0;
    }
    if (!water->isActive) {
        gCoreFlags &= ~FLAGS_ENABLE_VCOUNT_INTR;
        return;
    }

    {
        s16 surfaceScreenY = (water->surfaceY - gCameraState.y);
        if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
            u32 timer = ((u32)(gStageData.timer & 0x1FF) >> 1);
            gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
            gHBlankDmaDest = (void *)&REG_BG3HOFS;
            gHBlankDmaBytes = 2;
            hofsCursor = gHBlankScrollFront;

            {
                s32 bgWaterY = VideoConfig_WorldYToBgY(surfaceScreenY);
                for (line = 0; line < BG_NATIVE_HEIGHT; line++) {
                    if (bgWaterY < line) {
                        *hofsCursor = (SIN(((timer + (line * 2)) * 0x10) & TRIG_INDEX_MASK) >> 0xC) + 8;
                    } else {
                        *hofsCursor = (u16)gBgScrollShadow[3][0];
                    }
                    hofsCursor++;
                }
            }
        }
    }

    zone = (gStageData.zone - 1);
    if (gStageData.zone == 4 && gStageData.act == 9) {
        zonePalOffset++;
    }
    if (ACTIVE_PLAY_MODE != GAME_MODE_MP_MULTI_PACK) {
        playerPalCount = 3;
    } else {
        playerPalCount = 4;
    }
    /* Sprites below the water line take their underwater colours (color_store.h): the game's list
     * for each list it keeps on this zone, each character's own for its normal colours, and the
     * zone's water look for anything else. */
    gSpriteWaterZone = zone + zonePalOffset;
    gSpriteWaterLook = Colors_WaterLook(gSpriteWaterZone, (u16)water->tintPair);
    for (i = 0; i < playerPalCount; i++) {
        u16 character = gPlayers[i].identityBits.character;
        const ModCharDef *c = ModChar_Get(character);
        u16 under = ModChar_UnderwaterColors(character, gSpriteWaterZone);
        if (c != NULL && c->colors.normal != COLORS_NONE && under != COLORS_NONE) {
            Colors_SetUnderwater(c->colors.normal, gSpriteWaterZone, under);
        }
    }

    Water_BlendPaletteToTint((u32 *)&water->palStore.shadowPals[16][0], (u32 *)gBgPaletteShadow, water->tintPair, 0x100);

    gVBlankQueue[gVBlankQueueCount++] = Water_VBlankLatchSurface;
    gCoreFlags |= SYS_FLAG_VBLANK_HOOKS_ON;

    if (water->surfaceY <= cam->y) {
        water->surfaceScanline = 0;
    } else if (water->surfaceY < (cam->y + DISPLAY_HEIGHT)) {
        water->surfaceScanline = water->surfaceY - cam->y;
    } else {
        water->surfaceScanline = -1;
    }

    if ((int_vcount)(water->latchedSurfaceScanline - 1) < (DISPLAY_HEIGHT - 1)) {
        s32 theX;
        s32 theY;
        s16 baseX;
        s = &water->s;
        theX = cam->x;
        theX += (gStageData.timer >> 2);
        theX &= 7;
        theX = -theX;
        s->x = theX;
        baseX = theX;
        theY = s->y = water->surfaceScanline + 1;

        s->frameFlags |= (FRAME_BIT_MASK_WATER_SURFACE | FRAME_BIT_MASK_SKIP_TILE_LOAD | FRAME_BIT_MASK_SKIP_PALETTE_LOAD);
        SpriteAnim_Step(s);

        if (gStageData.timer & 0x2) {
            s32 surfaceSpriteCount = MIN((s32)ARRAY_COUNT(surfaceSpritePositions), (s32)((DISPLAY_WIDTH + 23) / 16));
            posCursor = &surfaceSpritePositions[0];

            for (sprIdx = surfaceSpriteCount; sprIdx > 0; sprIdx--, posCursor++) {
                baseX += 16;
                posCursor->x = baseX;
                posCursor->y = theY;
            }

            SpriteDraw_EmitAtOffsets(s, surfaceSpritePositions, surfaceSpriteCount);
        }
    }

    if ((int_vcount)(water->surfaceScanline - 1) < (DISPLAY_HEIGHT - 1)) {
        REG_IME = 0;
        gIrqVectorTable[INTR_INDEX_VCOUNT] = Water_VCountSwapPalettes;
        REG_IME = 1;
        gVCountIntrLine = water->surfaceScanline - 1;
        gCoreFlags |= FLAGS_ENABLE_VCOUNT_INTR;
    } else {
        REG_IME = 0;
        gIrqVectorTable[INTR_INDEX_VCOUNT] = kIrqVectorTemplate[INTR_INDEX_VCOUNT];
        REG_IME = 1;

        gCoreFlags &= ~FLAGS_ENABLE_VCOUNT_INTR;
    }
}

bool16 Water_FindBoxInView(WaterEffectState *water)
{
    WaterBox *waterRange;
    s16 i;
    s32 count = gStageData.waterBoxCount;

    if (count == 0) {
        return FALSE;
    }

    {
        s32 camMinX, camMaxX, camMinY, camMaxY;
        s32 rMinX, rMaxX, rMinY, rMaxY;
        camMinX = gCameraState.x;
        camMaxX = camMinX + DISPLAY_WIDTH;
        camMinY = gCameraState.y;
        camMaxY = camMinY + DISPLAY_HEIGHT;

        for (waterRange = gStageData.waterBoxes, i = 0; i < gStageData.waterBoxCount; i++, waterRange++) {
            rMinX = waterRange->leftEdge;
            rMinY = waterRange->topEdge;
            rMaxX = waterRange->maxX;
            rMaxY = waterRange->bottomEdge;

            if ((rMinX < camMaxX) && (rMinY < camMaxY) && (rMaxX > camMinX) && (rMaxY > camMinY)) {
                water->surfaceY = waterRange->topEdge;
                water->goalSurfaceY = waterRange->topEdge;
                return TRUE;
            }
        }
    }

    return FALSE;
}

void Water_OnDestroy(TaskNode *t)
{
    gCoreFlags &= ~FLAGS_ENABLE_VCOUNT_INTR;
    gSpriteUnderwaterNow = FALSE;
    REG_IME = 0;
    gIrqVectorTable[INTR_INDEX_VCOUNT] = kIrqVectorTemplate[INTR_INDEX_VCOUNT];
    REG_IME = 1;
    gCameraState.waterTask = NULL;
}

void Water_VBlankLatchSurface(void)
{
    if (gCameraState.waterTask == NULL) {
        return;
    }
    WaterEffectState *water = TASK_PAYLOAD(gCameraState.waterTask);
    water->latchedSurfaceScanline = water->surfaceScanline;
    water->flags &= ~1;

    if (water->surfaceScanline == 0) {
        DmaCopy32(3, &water->palStore.shadowPals[16][0], BG_PLTT, BG_PAL_COPY_BYTES);
        gSpriteUnderwaterNow = TRUE;
        gCoreFlags |= (SYS_FLAG_BG_PAL_DIRTY | SYS_FLAG_OBJ_PAL_DIRTY);
    }
}

// The background colours below the water line; sprites take their underwater colours from this line
// on (color_store.h)
void Water_VCountSwapPalettes(void)
{
    if (gCameraState.waterTask == NULL) {
        REG_IF = INTR_FLAG_VCOUNT;
        return;
    }
    WaterEffectState *water = TASK_PAYLOAD(gCameraState.waterTask);

    DmaCopy32(3, &water->palStore.shadowPals[16][0], BG_PLTT, BG_PAL_COPY_BYTES);
    gSpriteUnderwaterNow = TRUE;
    gCoreFlags |= (SYS_FLAG_BG_PAL_DIRTY | SYS_FLAG_OBJ_PAL_DIRTY);

    REG_IF = INTR_FLAG_VCOUNT;
}

void Water_InitNoOp(WaterEffectState *water) { }
