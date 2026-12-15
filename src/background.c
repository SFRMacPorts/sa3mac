#include <string.h>
#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "tilemap.h"
#include "trig.h"
#include "lib/m4a/m4a.h"

#include "animation_commands.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/mod_levels.h"

BgPictureBinding gBgPictureLayers[4];

typedef struct {
    const void *pic;
    u8 frameIdx;
    u8 pending;
} PendingBgPicFrame;

static PendingBgPicFrame sPendingBgPicFrame[4];

static void ClearPendingBgPicFrame(u32 bgId)
{
    if (bgId < 4) {
        sPendingBgPicFrame[bgId].pic = NULL;
        sPendingBgPicFrame[bgId].frameIdx = 0;
        sPendingBgPicFrame[bgId].pending = 0;
    }
}

static AnimCmdResult animCmd_Unused_BG(void *, Sprite *);
static AnimCmdResult animCmd_Colors_BG(void *, Sprite *);
static AnimCmdResult animCmd_Look_BG(void *, Sprite *);
static AnimCmdResult animCmd_JumpBack_BG(void *, Sprite *);
static AnimCmdResult animCmd_End_BG(void *, Sprite *);
static AnimCmdResult animCmd_PlaySoundEffect_BG(void *, Sprite *);
static AnimCmdResult animCmd_AddHitbox_BG(void *, Sprite *);
static AnimCmdResult animCmd_TranslateSprite_BG(void *, Sprite *);
static AnimCmdResult animCmd_8_BG(void *, Sprite *);
static AnimCmdResult animCmd_SetIdAndVariant_BG(void *, Sprite *);
static AnimCmdResult animCmd_10_BG(void *, Sprite *);
static AnimCmdResult animCmd_SetSpritePriority_BG(void *, Sprite *);
static AnimCmdResult animCmd_SetOamOrder_BG(void *, Sprite *);

extern void CopyBgPaletteMasked(const u16 *pal, u8 paletteOffset, u16 palSize);

const AnimationCommandFunc animCmdTable_BG[13] = {
    animCmd_Unused_BG,          animCmd_Colors_BG,     animCmd_JumpBack_BG,          animCmd_End_BG,
    animCmd_PlaySoundEffect_BG, animCmd_AddHitbox_BG,  animCmd_TranslateSprite_BG,   animCmd_8_BG,
    animCmd_SetIdAndVariant_BG, animCmd_10_BG,         animCmd_SetSpritePriority_BG, animCmd_SetOamOrder_BG,
    animCmd_Look_BG,
};

#define ReadInstruction(script, cursor) ((void *)(script) + (cursor * sizeof(s32)))

#define CastPointer(ptr, index) (void *)&(((u8 *)(ptr))[(index)])

/* TRUE if column `col` of the requested target lies inside the source tilemap (see the copy loops below). */
#define BG_SRC_COL_IN_MAP(bg, col) (((bg)->unk1E + (col)) < (bg)->xTiles)

/*
 * Return TRUE if hardware BG layer `layer`'s screenbase in gBgCntRegs matches `layoutVram`.
 */
static bool32 BgLayerMatchesLayoutVram(u32 layer, const void *layoutVram)
{
    u16 bgCnt;
    u32 screenBaseMask;
    const u8 *layerBase;

    if (layer >= 4 || layoutVram == NULL) {
        return FALSE;
    }
    bgCnt = gBgCntRegs[layer];
    screenBaseMask = (layer >= 2 && (gDispCnt & (DISPCNT_MODE_1 | DISPCNT_MODE_2)) > DISPCNT_MODE_0)
                         ? 0x1F00u
                         : (u32)BGCNT_SCREENBASE_MASK;
    layerBase = (const u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
    return layoutVram == layerBase;
}

/*
 * Resolve which hardware BG layer owns `layoutVram` so tilemap writers use the stride and mode of
 * the layer that actually displays the map, not `bg->flags & BACKGROUND_FLAGS_MASK_BG_ID` (which
 * callers like Time Record tag differently from the target screenbase).
 */
static u32 ResolveBgLayerForLayoutVram(const void *layoutVram, u32 flags)
{
    u32 fallbackBgId = flags & BACKGROUND_FLAGS_MASK_BG_ID;
    u32 k;

    if (layoutVram == NULL || Platform_IsExtendedStageMap(layoutVram)) {
        return fallbackBgId;
    }
    if (BgLayerMatchesLayoutVram(fallbackBgId, layoutVram)) {
        return fallbackBgId;
    }
    for (k = 0; k < 4; k++) {
        if ((gDispCnt & (DISPCNT_BG0_ON << k)) && BgLayerMatchesLayoutVram(k, layoutVram)) {
            return k;
        }
    }
    for (k = 0; k < 4; k++) {
        if (BgLayerMatchesLayoutVram(k, layoutVram)) {
            return k;
        }
    }
    return fallbackBgId;
}

void DrawBackground(Background *background)
{
    const struct MapHeader *customMap = NULL;
    if (background->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
        int lvl = (int)(background->tilemapId / 4);
        u32 sub = background->tilemapId & 3u;
        if (sub == 0) {
            customMap = ModLevel_ResolveFg0(lvl);
        } else if (sub == 1) {
            customMap = ModLevel_ResolveFg1(lvl);
        }
    }
    struct MapHeader *mapHeader = (customMap != NULL) ? (struct MapHeader *)customMap : (struct MapHeader *)gTilemapsRef[background->tilemapId];
    const BgPicture *pic = (customMap != NULL) ? NULL : TilemapStore_GetPicture(background->tilemapId);
    u32 bgId = ResolveBgLayerForLayoutVram(background->layoutVram, background->flags);
    const u16 *pal;
    const u8 *tiles;
    u32 palSize;
    u16 gfxSize;

    // Set tilemap (or tileset, for map chunks) dimensions and graphics
    background->xTiles = mapHeader->tileset.xTiles;
    background->yTiles = mapHeader->tileset.yTiles;

    pal = mapHeader->tileset.palette;
    if (customMap == NULL) {
        pal = ModAsset_ResolveBgPalette(background->tilemapId, pal);
    }
    palSize = mapHeader->tileset.palLength;
    background->paletteOffset = mapHeader->tileset.palOffset;

    if (!(background->flags & BACKGROUND_DISABLE_PALETTE_UPDATE)) {
        if (gFlags & 0x10000) {
            CopyBgPaletteMasked(pal, background->paletteOffset, palSize);
        } else {
            DmaCopy16(3, pal, gBgPalette + background->paletteOffset, palSize * sizeof(*pal));
            gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
        }
        if (!(gFlags & 0x10000)) {
            ModLoader_ApplyBgPaletteSwaps(background->paletteOffset, palSize);
        }

        background->flags ^= BACKGROUND_DISABLE_PALETTE_UPDATE;
    }

    if (pic != NULL) {
        if (!(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE)) {
            background->flags ^= BACKGROUND_DISABLE_TILESET_UPDATE;
        }
        gBgPictureLayers[bgId].pic = pic;
        gBgPictureLayers[bgId].frameIdx = (background->animFrameCounter < pic->frameCount) ? background->animFrameCounter : 0;
        ClearPendingBgPicFrame(bgId);
        return;
    }

    gBgPictureLayers[bgId].pic = NULL;
    gBgPictureLayers[bgId].frameIdx = 0;
    ClearPendingBgPicFrame(bgId);

    tiles = mapHeader->tileset.tiles;
    if (customMap == NULL) {
        tiles = ModAsset_ResolveBgTiles(background->tilemapId, tiles);
    }
    gfxSize = mapHeader->tileset.tilesSize;

    if (!(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE)) {
        ADD_TO_GRAPHICS_QUEUE(tiles, background->graphics.dest, gfxSize);
        background->flags ^= BACKGROUND_DISABLE_TILESET_UPDATE;
    }

    background->layout = mapHeader->tileset.map;
    if (customMap == NULL) {
        background->layout = ModAsset_ResolveBgMap(background->tilemapId, background->layout);
    }

    if (background->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
        background->metatileMap = mapHeader->metatileMap;
        background->mapWidth = mapHeader->mapWidth;
        background->mapHeight = mapHeader->mapHeight;
    }

    ADD_TO_BACKGROUNDS_QUEUE(background);
}

// Code copy-pasted from SA2
// 2026, July 6th
bool32 sa2__sub_8002B20(void)
{
    u16 sp00;
    s32 bytesPerTileIndex;
    u16 sp0C; // line-size ?
    u16 sp10;
    u16 sp14;
    u32 affine; // -> r3
    u32 bgId; // -> r5 = (bg->flags & BACKGROUND_FLAGS_MASK_BG_ID)
    u32 layoutBgId;
    s32 sb;
    u32 dmaSize;
    s32 i;
    s32 j;
    u16 k;

    for (i = 0; i < 4; i++) {
        if (sPendingBgPicFrame[i].pending) {
            if (gBgPictureLayers[i].pic == sPendingBgPicFrame[i].pic) {
                gBgPictureLayers[i].frameIdx = sPendingBgPicFrame[i].frameIdx;
            }
            ClearPendingBgPicFrame((u32)i);
        }
    }

    while (gBackgroundsCopyQueueCursor != gBackgroundsCopyQueueIndex) {
        Background *bg;

        // _08002B64
        REG_VCOUNT;
        {
            Background **backgrounds = &gBackgroundsCopyQueue[0];
            s32 index = gBackgroundsCopyQueueCursor;
            bg = backgrounds[index];
            gBackgroundsCopyQueueCursor = (gBackgroundsCopyQueueCursor + 1) % ARRAY_COUNT(gBackgroundsCopyQueue);

            if ((bg->flags & BACKGROUND_FLAG_20) && (bg->scrollX == bg->prevScrollX) && bg->scrollY == bg->prevScrollY)
                continue;
        }
        // NOTE: register r4 = sp00
        sp00 = bg->xTiles;

        bgId = (bg->flags & BACKGROUND_FLAGS_MASK_BG_ID);
        layoutBgId = ResolveBgLayerForLayoutVram(bg->layoutVram, bgId);
        if (Platform_IsExtendedStageMap(bg->layoutVram)) {
            sp0C = EXTENDED_BG_MAP_TILES_W;
            bytesPerTileIndex = 2;
        } else if (layoutBgId >= 2 && (gDispCnt & (DISPCNT_MODE_1 | DISPCNT_MODE_2)) > DISPCNT_MODE_0) {
            affine = (gBgCntRegs[layoutBgId] >> 14);
            sp0C = (0x10 << affine);
            bytesPerTileIndex = 1;
        } else {
            // _08002BD8
            affine = (gBgCntRegs[layoutBgId] >> 14);
            sp0C = ((affine == 1) || (affine == 3)) ? 64 : 32;
            bytesPerTileIndex = 2;
        }

        // _08002BF8
        sp0C = (u16)(sp0C * bytesPerTileIndex);

        if (!(bg->flags & BACKGROUND_FLAG_20)) {
            if (!(bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP)) {
                // _08002C20
                u8 *r1 = CastPointer(bg->layoutVram, bg->unk24 * sp0C);
                u16 *r7 = CastPointer(r1, bg->unk22 * bytesPerTileIndex);
                u16 r5 = bg->targetTilesY;
                u16 k;

                if (bg->flags & BACKGROUND_FLAG_100) {
                    // _08002C46
                    if (bg->flags & BACKGROUND_FLAG_80) {
                        u32 r0Index = (((bg->unk20 + r5) - 1) * sp00) * bytesPerTileIndex;
                        void *r2Ptr = CastPointer(bg->layout, r0Index);
                        u16 *r4Ptr = CastPointer(r2Ptr, ((bg->unk1E + bg->targetTilesX) - 1) * bytesPerTileIndex);

                        // _08002C7C
                        while (r5-- != 0) {
                            bool32 rowInMap = (bg->unk20 + r5) < bg->yTiles;
                            for (k = 0; k < bg->targetTilesX; k++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, bg->targetTilesX - 1 - k)) {
                                    r7[k] = (*(r4Ptr - k) ^ TileMask_FlipXY);
                                }
                            }
                            r7 = CastPointer(r7, sp0C);
                            r4Ptr = (void *)(((u8 *)r4Ptr) - (sp00 * bytesPerTileIndex));
                        }
                    } else {
                        // _08002CD4
                        u32 someIndex = (bg->unk20 * sp00);
                        void *r2Ptr = CastPointer(bg->layout, someIndex * bytesPerTileIndex);
                        u32 index2 = ((bg->unk1E + bg->targetTilesX) - 1);
                        u16 *r4Ptr = CastPointer(r2Ptr, index2 * bytesPerTileIndex);

                        // _08002D08
                        while (r5-- != 0) {
                            bool32 rowInMap = (bg->unk20 + (bg->targetTilesY - 1 - r5)) < bg->yTiles;
                            for (k = 0; k < bg->targetTilesX; k++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, bg->targetTilesX - 1 - k)) {
                                    r7[k] = (*(r4Ptr - k) ^ TileMask_FlipX);
                                }
                            }
                            r7 = CastPointer(r7, sp0C);
                            r4Ptr = CastPointer(r4Ptr, (sp00 * bytesPerTileIndex));
                        }
                    }
                } else {
                    u16 *r4Ptr;
                    // _08002D50
                    if (bg->flags & BACKGROUND_FLAG_80) {
                        u32 r0Index = (((bg->unk20 + r5) - 1) * sp00);
                        void *r1Ptr = CastPointer(bg->layout, r0Index * bytesPerTileIndex);
                        r4Ptr = CastPointer(r1Ptr, bg->unk1E * bytesPerTileIndex);

                        while (r5-- != 0) {
                            u16 i;
                            bool32 rowInMap = (bg->unk20 + r5) < bg->yTiles;
                            sb = sp00 * bytesPerTileIndex;
                            for (i = 0; i < bg->targetTilesX; i++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, i)) {
                                    r7[i] = r4Ptr[i] ^ 0x800;
                                }
                            }
                            r7 = CastPointer(r7, sp0C);
                            r4Ptr = (u16 *)(((u8 *)r4Ptr) - sb);
                        }
                    } else {
                        u32 r0Index = bg->unk20 * sp00 * bytesPerTileIndex;
                        void *r1Ptr = CastPointer(bg->layout, r0Index);
                        void *r4Ptr = CastPointer(r1Ptr, bg->unk1E * bytesPerTileIndex);
                        s32 copyTilesX = bg->targetTilesX;
                        s32 copyTilesY = r5;
                        if (bg->unk1E + copyTilesX > bg->xTiles) {
                            copyTilesX = bg->xTiles - bg->unk1E;
                        }
                        if (bg->unk20 + copyTilesY > bg->yTiles) {
                            copyTilesY = bg->yTiles - bg->unk20;
                        }
                        r5 = (copyTilesX > 0 && copyTilesY > 0) ? (u16)copyTilesY : 0;
                        while (r5-- != 0) {
                            DmaCopy16(3, r4Ptr, r7, (s32)(copyTilesX * bytesPerTileIndex));
                            r7 = CastPointer(r7, sp0C);
                            r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                        }
                    }
                }
            } else {
                // ( (bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) != 0)

                // r3 = affine
                // r6 = bg
                // _08002ED4
                s32 sp18;
                s32 sp1C;
                u32 sp20;
                s32 r1;
                sp10 = bg->unk1E;
                sp14 = bg->unk20;

                // _08002EE8
                for (i = 0; i < bg->targetTilesX; i += r1) {
                    s32 r5Res;
                    s32 r8;
                    s32 sp10_i = sp10 + i;
                    s32 temp;

                    sp18 = Div(sp10_i, bg->xTiles);
                    r1 = bg->xTiles;
                    r5Res = sp18;

                    sp1C = sp10_i - r5Res * bg->xTiles;

                    r8 = bg->targetTilesY;
                    temp = (bg->targetTilesX - i);
                    r1 -= sp1C;
                    if (r1 > temp)
                        r1 = (bg->targetTilesX - i);

                    sp20 = r1 * bytesPerTileIndex;

                    // _08002F28
                    // sb = j
                    for (j = 0; j < bg->targetTilesY;) {
                        void *dmaSrc, *dmaDest;
                        s32 r5;
                        const u16 *r1Ptr;
                        void *r2Ptr;
                        void *r0Ptr;
                        s32 temp2;
                        u32 v;
                        s32 r4 = sp14 + j;
                        s32 result = Div(r4, bg->yTiles);
                        r4 -= result * bg->yTiles;
                        r5 = bg->yTiles - r4;

                        result *= bg->mapWidth;
                        r2Ptr = (void *)bg->metatileMap;
                        temp2 = sp18 << 1;
                        r0Ptr = CastPointer(r2Ptr, result * 2);
                        r1Ptr = CastPointer(r0Ptr, temp2);

                        // r1 = v
                        v = *((u16 *)r1Ptr) * bg->xTiles * bg->yTiles;
                        v += r4 * bg->xTiles + sp1C;
                        v *= bytesPerTileIndex;

                        dmaSrc = ((u8 *)bg->layout) + v;

                        {
                            void *r0;
                            r0 = CastPointer(bg->layoutVram, bg->unk24);
                            r0 = CastPointer(r0, sp0C * j);
                            r0 = CastPointer(r0, bg->unk22);
                            dmaDest = CastPointer(r0, i * bytesPerTileIndex);
                        }

                        j += r5;

                        if (r5 > r8)
                            r5 = r8;

                        r8 -= r5;

                        while (r5-- != 0) {
                            DmaCopy16(3, dmaSrc, dmaDest, (s32)sp20);
                            dmaDest += sp0C;
                            dmaSrc += sp00 * bytesPerTileIndex;
                        }
                    }
                }
                // _08002FD6
            }
        } else {
            // r2 <- bg->flags
            // r3 <- bg->unk30
            // r4 <- sp00 == bg->xTiles
            // r5 <- bgId
            // _08002FE8
            if (!(bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP)) {
                // u32 vR2 = bg->xTiles;
                if (sp00 > 0) {
                    while (bg->scrollX >= sp00 * 8)
                        bg->scrollX -= sp00 * 8;
                }

                if (bg->yTiles > 0) {
                    while (bg->scrollY >= bg->yTiles * 8) {
                        bg->scrollY -= bg->yTiles * 8;
                    }
                }
            }
            //_08003034
            gBgScrollRegs[bgId][0] = bg->scrollX & 0x7;
            gBgScrollRegs[bgId][1] = bg->scrollY & 0x7;

            // If a new line of tiles has to be loaded on either axis...
            if ((bg->prevScrollX >> 3 != bg->scrollX >> 3) || (bg->prevScrollY >> 3 != bg->scrollY >> 3)) {
                if (!(bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP)) {
                    // _08003072
                    // TODO: Something'S wrong with the types here (r2 should be s16?)
                    u16 *r7Ptr;
                    s16 r2;
                    u16 r5;
                    u16 *sp3C;
                    u32 notherIndex;
                    sp10 = (u16)((bg->scrollX >> 3) + bg->unk1E);
                    sp14 = (u16)((bg->scrollY >> 3) + bg->unk20);

                    notherIndex = (bg->unk24 * sp0C);
                    r7Ptr = CastPointer(bg->layoutVram, notherIndex);
                    r7Ptr = CastPointer(r7Ptr, bg->unk22 * bytesPerTileIndex);

                    if (((bg->targetTilesX + sp10) + 1) > bg->xTiles) {
                        r2 = (bg->targetTilesX + sp10) - (bg->xTiles - 1);
                    } else {
                        r2 = 0;
                    }

                    r5 = bg->targetTilesY + 1;
                    if (bg->flags & BACKGROUND_FLAG_100) {
                        // _080030D4
                        if (bg->flags & BACKGROUND_FLAG_80) {
                            // _080030DC
                            u32 index = ((bg->unk20 + r5) - 1) * bg->xTiles;
                            u16 *r1Ptr = CastPointer(bg->layout, index * bytesPerTileIndex);
                            u32 index2 = ((bg->unk1E + bg->targetTilesX) - 1);
                            u16 *r4Ptr = CastPointer(r1Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                // _08003108
                                for (k = 0; k < bg->targetTilesX; k++) {
                                    u32 mask = TileMask_FlipXY;
                                    // _08003126
                                    sp3C = &r7Ptr[k];
                                    *sp3C = (r4Ptr[0 - k] ^ mask);
                                }
                                r7Ptr = CastPointer(r7Ptr, sp0C);
                                r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                            }
                        } else {
                            // _08003158
                            u32 index;
                            u16 *r1Ptr;
                            u32 index2;
                            u16 *r4Ptr;
                            index = bg->unk20 * bg->xTiles;
                            index *= bytesPerTileIndex;
                            r1Ptr = (u16 *)&((u8 *)bg->layout)[index];
                            index2 = bg->unk1E + bg->targetTilesX - 1;
                            r4Ptr = CastPointer(r1Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                // _08003180
                                for (k = 0; k < bg->targetTilesX; k++) {
                                    // _0800319E
                                    sp3C = &r7Ptr[k];
                                    *sp3C = (r4Ptr[0 - k] ^ TileMask_FlipX);
                                }
                                r7Ptr = CastPointer(r7Ptr, sp0C);
                                r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                            }
                        }
                    } else {
                        // _080031D0
                        if (bg->flags & BACKGROUND_FLAG_80) {
                            // _080031D8
                            u32 index = ((sp14 + r5) - 1) * bg->xTiles;
                            u16 *r0Ptr = (u16 *)&((u8 *)bg->layout)[index * bytesPerTileIndex];
                            u32 index2 = sp10;
                            u16 *r4Ptr = CastPointer(r0Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                u16 k;

                                for (k = 0; k < bg->targetTilesX; k++) {
                                    sp3C = &r7Ptr[k];
                                    *sp3C = r4Ptr[k] ^ TileMask_FlipY;
                                }
                                r7Ptr = CastPointer(r7Ptr, sp0C);
                                r4Ptr = (void *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                            }
                        } else {
                            // _08003254
                            u32 index = (sp14 * bg->xTiles);
                            u16 *r0Ptr = CastPointer(bg->layout, index * bytesPerTileIndex);
                            u32 index2 = sp10;
                            u16 *r4Ptr = CastPointer(r0Ptr, index2 * bytesPerTileIndex);

                            // _08003298
                            while (r5-- != 0) {
                                s32 var = r2 - 1;
                                DmaCopy16(3, r4Ptr, r7Ptr, (s32)({
                                              dmaSize = bg->targetTilesX - var;
                                              dmaSize *= bytesPerTileIndex;
                                              dmaSize;
                                          }));

                                r7Ptr = CastPointer(r7Ptr, sp0C);
                                r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                            }
                        }
                    }
                    // _080032C4
                    if (r2 != 0) {
                        // _080032CE
                        u8 *r1 = CastPointer(bg->layoutVram, bg->unk24 * sp0C); // <- r1
                        u32 displayTile = bg->unk22 + bg->xTiles - sp10; // <- r0
                        u16 *r7Ptr = CastPointer(r1, displayTile * bytesPerTileIndex);
                        u16 r5 = (bg->targetTilesY + 1);

                        if (bg->flags & BACKGROUND_FLAG_100) {
                            if (bg->flags & BACKGROUND_FLAG_80) {
                                // _08003306
                                u32 index = ((sp14 + r5) - 1) * bg->xTiles;
                                u16 *r1Ptr = CastPointer(bg->layout, index * bytesPerTileIndex);
                                u16 *r4Ptr = CastPointer(r1Ptr, (r2 - 1) * bytesPerTileIndex);

                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < bg->targetTilesX; k++) {
                                        r7Ptr[k] = *(r4Ptr - k) ^ TileMask_FlipXY;
                                    }
                                    r7Ptr = CastPointer(r7Ptr, sp0C);
                                    r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                                }
                            } else {
                                // _08003380
                                u32 index;
                                u16 *r4Ptr;
                                index = sp14 * bg->xTiles;
                                index *= bytesPerTileIndex;
                                r1 = &((u8 *)bg->layout)[index];
                                r4Ptr = (u16 *)&r1[(r2 - 1) * bytesPerTileIndex];

                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < bg->targetTilesX; k++) {
                                        r7Ptr[k] = *(r4Ptr - k) ^ TileMask_FlipX;
                                    }
                                    r7Ptr = CastPointer(r7Ptr, sp0C);
                                    r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                                }
                            }
                        } else {
                            // _080033F4
                            if (bg->flags & BACKGROUND_FLAG_80) {
                                // _080033FC
                                u32 index = ((sp14 + r5) - 1) * bg->xTiles;
                                u16 *r4Ptr = (u16 *)&((u8 *)bg->layout)[index * bytesPerTileIndex];

                                // u32 sp30 = r2;
                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < r2; k++) {
                                        u16 *sp3C = &r7Ptr[k];
                                        *sp3C = r4Ptr[k] ^ TileMask_FlipY;
                                    }
                                    r7Ptr = CastPointer(r7Ptr, sp0C);
                                    r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                                }
                            } else {
                                // _08003474
                                u32 index = (sp14 * bg->xTiles);
                                u16 *r4Ptr = CastPointer(bg->layout, index * bytesPerTileIndex);

                                while (r5-- != 0) {
                                    dmaSize = bytesPerTileIndex * r2;
                                    // _08003492
                                    DmaCopy16(3, r4Ptr, r7Ptr, (s32)dmaSize);

                                    r7Ptr = CastPointer(r7Ptr, sp0C);
                                    r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                                }
                            }
                        }
                    }
                } else {
                    // Tilemap is Level Map

                    // _080034DC
                    sp10 = (bg->scrollX / 8) + bg->unk1E;
                    sp14 = (bg->scrollY / 8) + bg->unk20;
                    {
                        bool32 isExtMap = Platform_IsExtendedStageMap(bg->layoutVram);
                        s32 extIdx = (bg->layoutVram == (void *)gExtendedStageMaps[0]) ? 0 : 1;
                        s32 maxTilesX = (isExtMap && bg->targetTilesX > EXTENDED_BG_MAP_TILES_W) ? EXTENDED_BG_MAP_TILES_W : bg->targetTilesX;
                        s32 maxTilesY = (isExtMap && bg->targetTilesY > EXTENDED_BG_MAP_TILES_H) ? EXTENDED_BG_MAP_TILES_H : bg->targetTilesY;

                    for (i = 0; i < maxTilesX;) {
                        // _08003500
                        s32 r4 = sp10 + i;
                        s32 sp24 = Div(r4, bg->xTiles);
                        s32 r1 = bg->xTiles;
                        s32 sp28 = r4 - (sp24 * r1);
                        s32 sp2C;
                        // s32 sp34;
                        s32 r8 = maxTilesY;
                        s32 remainingX = maxTilesX - i;
                        r1 = r1 - sp28;

                        if (r1 > remainingX)
                            r1 = remainingX;

                        // _0800352E
                        sp2C = r1 * bytesPerTileIndex;

                        for (j = 0; j < maxTilesY;) {
                            // _08003542
                            s32 divident = sp14 + j;
                            s32 yPos = Div(divident, bg->yTiles);
                            s32 new_r4 = divident - (yPos * bg->yTiles);
                            s32 r5 = bg->yTiles - new_r4;
                            { // _0800355C
                                u8 *destPtr = CastPointer(bg->layoutVram, bg->unk24);
                                u8 *dmaDest;
                                destPtr += sp0C * j;
                                destPtr += +bg->unk22;
                                dmaDest = CastPointer(destPtr, i * bytesPerTileIndex);

                                if (sp24 < 0 || sp24 >= bg->mapWidth || yPos < 0 || yPos >= bg->mapHeight || bg->metatileMap == NULL) {
                                    j += r5;
                                    if (r5 > r8)
                                        r5 = r8;
                                    r8 -= r5;
                                    while (r5-- != 0) {
                                        memset(dmaDest, 0, sp2C);
                                        if (isExtMap) {
                                            ptrdiff_t off = (u16 *)dmaDest - gExtendedStageMaps[extIdx];
                                            if (off >= 0
                                                && (size_t)off + (size_t)r1 <= (size_t)(EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H)) {
                                                memset(&gExtendedStageMapValid[extIdx][off], 0, (size_t)r1);
                                            }
                                        }
                                        dmaDest += sp0C;
                                    }
                                    continue;
                                }
                                {
                                s32 metatileIndex;
                                s32 otherVal;
                                const u16 *r1Ptr = CastPointer(CastPointer((void *)bg->metatileMap, (yPos * bg->mapWidth) * 2), sp24 << 1);
                                s32 mtIndex = *r1Ptr;
                                // TEMP: Crash-Fix
                                // 1024: 2^10, max. metatile num
                                // the other 6 bits in a metatile index are used for tile flipping and the palette
                                if (mtIndex >= 1024) {
                                    mtIndex = 0;
                                }
                                metatileIndex = mtIndex * bg->xTiles * bg->yTiles;

                                otherVal = new_r4 * bg->xTiles;
                                otherVal += sp28;
                                otherVal += metatileIndex;

                                {
                                    // r4 <- dmaSrc
                                    u8 *dmaSrc = CastPointer(bg->layout, otherVal * bytesPerTileIndex);

                                    j += r5;

                                    if (r5 > r8)
                                        r5 = r8;
                                    r8 -= r5;

                                    // _080035A4
                                    while (r5-- != 0) {
                                        dmaSize = sp2C;
                                        DmaCopy16(3, dmaSrc, dmaDest, (s32)dmaSize);
                                        if (isExtMap) {
                                            ptrdiff_t off = (u16 *)dmaDest - gExtendedStageMaps[extIdx];
                                            if (off >= 0
                                                && (size_t)off + (size_t)r1 <= (size_t)(EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H)) {
                                                memset(&gExtendedStageMapValid[extIdx][off], 1, (size_t)r1);
                                            }
                                        }
                                        dmaDest += sp0C;
                                        dmaSrc += sp00 * bytesPerTileIndex;
                                    }
                                }
                                }
                            }
                        }

                        i += r1;
                    }
                    }
                }
            }
        }
        // _080035FA
        REG_VCOUNT;
        bg->prevScrollX = bg->scrollX;
        bg->prevScrollY = bg->scrollY;
    }

    return 1;
}

// Matches in SA2!
// (99.89%) https://decomp.me/scratch/renVB
void UpdateBgAnimationTiles(Background *bg)
{
    const struct MapHeader *customMap = NULL;
    if (bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
        int lvl = (int)(bg->tilemapId / 4);
        u32 sub = bg->tilemapId & 3u;
        if (sub == 0) {
            customMap = ModLevel_ResolveFg0(lvl);
        } else if (sub == 1) {
            customMap = ModLevel_ResolveFg1(lvl);
        }
    }
    const BgPicture *pic = (customMap != NULL) ? NULL : TilemapStore_GetPicture(bg->tilemapId);
    Tilemap *tilemap = (customMap != NULL) ? (Tilemap *)&customMap->tileset : (Tilemap *)gTilemapsRef[bg->tilemapId];
    const u8 *tiles;

    if (pic != NULL) {
        if (pic->frameCount > 1 && pic->animDelay > 0) {
            if (pic->animDelay <= ++bg->animDelayCounter) {
                u32 bgId = ResolveBgLayerForLayoutVram(bg->layoutVram, bg->flags);
                bg->animDelayCounter = 0;
                if (pic->frameCount <= ++bg->animFrameCounter) {
                    bg->animFrameCounter = 0;
                }
                if (bgId < 4 && gBgPictureLayers[bgId].pic == pic) {
                    sPendingBgPicFrame[bgId].pic = pic;
                    sPendingBgPicFrame[bgId].frameIdx = bg->animFrameCounter;
                    sPendingBgPicFrame[bgId].pending = 1;
                }
            }
        }
        return;
    }

    if (tilemap->animFrameCount > 0) {
        if (tilemap->animDelay <= ++bg->animDelayCounter) {
            u32 animTileSize;

            bg->animDelayCounter = 0;

            if (tilemap->animFrameCount <= ++bg->animFrameCounter)
                bg->animFrameCounter = 0;

            animTileSize = tilemap->animTileSize;

            if (!(bg->flags & BACKGROUND_UPDATE_ANIMATIONS)) {
                if (bg->animFrameCounter == 0) {
                    tiles = tilemap->tiles;
                } else {
                    u32 tilesSize;
                    const u8 *_tiles = tilemap->tiles;
                    tilesSize = tilemap->tilesSize;
                    _tiles += tilesSize;
                    tiles = _tiles + (bg->animFrameCounter - 1) * animTileSize;
                }

                ADD_TO_GRAPHICS_QUEUE(tiles, bg->graphics.dest, animTileSize);
            } else {
                // TODO: Fake-match
                u8 *_tiles = bg->graphics.dest;
                _tiles += tilemap->tilesSize;
                tiles = _tiles + (bg->animFrameCounter * animTileSize);
                ADD_TO_GRAPHICS_QUEUE(tiles, bg->graphics.dest, animTileSize);
            }
        }
    }
}

// Differences to UpdateSpriteAnimation:
// - SPRITE_INIT_ANIM_IF_CHANGED gets executed *after* the if, in SA1|SA2.
// - Uses animCmdTable_BG instead of animCmdTable
AnimCmdResult UpdateSpriteAnimation_BG(Sprite *s)
{
    SPRITE_INIT_ANIM_IF_CHANGED(s);

    if (s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER) {
        return ACMD_RESULT__ENDED;
    }

    if (s->qAnimDelay > 0)
        s->qAnimDelay -= s->animSpeed * 16;
    else {
        AnimCmdResult ret;
        const ACmd *cmd;
        const ACmd *script;
        const ACmd **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gRefSpriteTables->animations[s->anim];
        script = variants[s->variant];
        cmd = ReadInstruction(script, s->animCursor);
        while (cmd->id < 0) {
            // TODO: Fix types to make these const
            ret = animCmdTable_BG[~cmd->id]((void *)cmd, s);
            if (ret != 1) {
                ACmd *newScript;
                if (ret != -1) {
                    return ret;
                }

                // animation has changed
                variants = gRefSpriteTables->animations[s->anim];
                newScript = (ACmd *)variants[s->variant];
                // reset cursor
                s->animCursor = 0;
                // load the new script
                script = newScript;
            }
            cmd = ReadInstruction(script, s->animCursor);
        }

        // Display the image 'index' for 'delay' frames
        s->qAnimDelay += (((ACmd_ShowFrame *)cmd)->delay << 8);
        s->qAnimDelay -= s->animSpeed * 16;

        // TODO: These are in UpdateSpriteAnimation() in SA1|SA2, but not in SA3!?
        s->frameNum = ((ACmd_ShowFrame *)cmd)->index;
        s->frameFlags |= SPRITE_FLAG_MASK_26;
        s->animCursor += 2;
    }
    return ACMD_RESULT__RUNNING;
}

s32 sub_80BE190(Sprite *s, u16 in_param1)
{
    s32 param1 = in_param1;
    s32 res;
    s32 ret = 0;
    s32 r9 = ret;

    s->prevVariant = s->variant;
    s->prevAnim = s->anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    SPRITE_FLAG_CLEAR(s, ANIM_OVER);

    {
        const ACmd *cmd;
        const ACmd *script;
        const ACmd **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gRefSpriteTables->animations[s->anim];
        script = variants[s->variant];

        if (param1 >= 0) {
            const AnimationCommandFunc *tbl;
            do {
                s32 cmdId;
                cmd = ReadInstruction(script, s->animCursor);
                cmdId = cmd->id;

                if (cmdId < 0) {
                    tbl = animCmdTable_BG;
                    do {
                        // TODO: Fix types to make these const
                        if (cmdId == -3) {
                            r9 = ret;
                        }
                        res = tbl[~cmdId]((void *)cmd, s);
                        if (res != 1) {
                            ACmd *newScript;

                            if (res != -1) {
                                return res;
                            }

                            // animation has changed
                            variants = gRefSpriteTables->animations[s->anim];
                            newScript = (ACmd *)variants[s->variant];
                            // reset cursor
                            s->animCursor = 0;
                            // load the new script
                            script = newScript;
                        }

                        cmd = ReadInstruction(script, s->animCursor);
                        cmdId = cmd->id;
                    } while (cmdId < 0);
                }

                // Display the image 'index' for 'delay' frames
                s->qAnimDelay = (((ACmd_ShowFrame *)cmd)->delay << 8);
                param1 = (param1 - (((ACmd_ShowFrame *)cmd)->delay));
                s->qAnimDelay = -QS(param1);

                if ((r9 != 0) && param1 > 0) {
                    param1 = Mod(param1, r9);
                } else {
                    ret += ((ACmd_ShowFrame *)cmd)->delay;
                }

                s->frameNum = ((ACmd_ShowFrame *)cmd)->index;
                s->frameFlags |= SPRITE_FLAG_MASK_26;
                s->animCursor += 2;
            } while (param1 >= 0);
        }
    }

    return 1;
}

// (-1): animations no longer load tiles
static AnimCmdResult animCmd_Unused_BG(void *cursor, Sprite *s)
{
    (void)cursor;
    s->animCursor += 1;
    return 1;
}

// (-2): the colour list of the following pictures; the background's colours follow it when the
// picture is next put on the background (sa2__sub_80039E4)
static AnimCmdResult animCmd_Colors_BG(void *cursor, Sprite *s)
{
    ACmd_Colors *cmd = (ACmd_Colors *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    s->animColors = (u16)cmd->list;
    return 1;
}

// (-13)
static AnimCmdResult animCmd_Look_BG(void *cursor, Sprite *s)
{
    ACmd_Look *cmd = (ACmd_Look *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    s->look = (u16)cmd->look;
    return 1;
}

static AnimCmdResult animCmd_AddHitbox_BG(void *cursor, Sprite *s)
{
    ACmd_Hitbox *cmd = (ACmd_Hitbox *)cursor;
    s32 index = cmd->hitbox.index & 0xF;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    DmaCopy32(3, &cmd->hitbox, &s->hitboxes[index].index, sizeof(Hitbox));

    if ((cmd->hitbox.b.left == 0) && (cmd->hitbox.b.top == 0) && (cmd->hitbox.b.right == 0) && (cmd->hitbox.b.bottom == 0)) {
        s->hitboxes[index].index = -1;
    } else {
        Rect16 *b = &s->hitboxes[index].b;
        if (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) {
            s16 top = b->top;
            b->top = b->bottom;
            b->bottom = top;
        }

        if (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) {
            s16 left = b->left;
            b->left = b->right;
            b->right = left;
        }
    }

    return 1;
}

/*
 * Sprites drawn on a background (the game's big bosses and a few screens): each one's current
 * picture is cut into the background's 8x8 tiles at the place in background video memory the game
 * gave it (Sprite_SetBgTarget), its colours go to its row of the background's colours, and its
 * tiles are laid on the background's map where the sprite stands. Backgrounds stay tiles in this
 * step (LUA_MOD_PLAN.md Phase 3T, Step T2R); only what used to come from sprite tiles changed.
 */
#define BG_TARGETS_MAX 16
typedef struct {
    const Sprite *s;
    u8 *vram;      /* where its tiles go */
    u8 row;        /* its row of the background's colours (16-colour backgrounds) */
    u32 picture;   /* what the tiles and colours hold now */
    u16 colors;
    u16 tileCount;
    u16 tileOf[1024]; /* each 8x8 block of the picture: 0 empty, else 1 + its tile */
} BgTarget;
static BgTarget sBgTargets[BG_TARGETS_MAX];

void Sprite_SetBgTarget(const Sprite *s, void *bgVram, u8 paletteRow)
{
    int k, free = -1;
    for (k = 0; k < BG_TARGETS_MAX; k++) {
        if (sBgTargets[k].s == s) {
            break;
        }
        if (free < 0 && sBgTargets[k].s == NULL) {
            free = k;
        }
    }
    if (k == BG_TARGETS_MAX) {
        k = (free >= 0) ? free : 0;
    }
    memset(&sBgTargets[k], 0, sizeof(sBgTargets[k]));
    sBgTargets[k].s = s;
    sBgTargets[k].vram = (u8 *)bgVram;
    sBgTargets[k].row = paletteRow;
}

void Sprite_BgTargetsChanged(void)
{
    for (int k = 0; k < BG_TARGETS_MAX; k++) {
        sBgTargets[k].picture = PICTURE_NONE;
    }
}

static BgTarget *BgTargetOf(const Sprite *s)
{
    for (int k = 0; k < BG_TARGETS_MAX; k++) {
        if (sBgTargets[k].s == s && sBgTargets[k].vram != NULL) {
            return &sBgTargets[k];
        }
    }
    return NULL;
}

void sub_80BE46C(Sprite *s)
{
    const SpriteFrame *frame;
    u32 bgId;

    gBgSprites[gBgSpritesCount] = s;
    gBgSpritesCount++;

    frame = SpriteGetFrame(s);
    if (frame != NULL) {
        bgId = SPRITE_FLAG_GET(s, BG_ID);
        if ((bgId <= 1) || ((gDispCnt & 0x3) != DISPCNT_MODE_1)) {
            gBgScrollRegs[bgId][0] = Mod(frame->originX - s->x, 16);
            gBgScrollRegs[bgId][1] = Mod(frame->originY - s->y, 8);
        }

        gBgCntRegs[bgId] &= ~BGCNT_PRIORITY(3);
        gBgCntRegs[bgId] |= SPRITE_FLAG_GET(s, PRIORITY);
    }
}

/* Cuts the picture into tiles at the target and writes its colours (when either changed). */
static void UploadBgPicture(BgTarget *t, const Picture *p, u32 pictureId, u16 list, bool32 is8bpp, bool32 skipPalette)
{
    int bw = (p->width + 7) / 8, bh = (p->height + 7) / 8;
    const ColorList *l = Colors_Get(list);
    const u16 *colors = (l != NULL) ? l->c555 : p->palette555;
    int colorCount = (l != NULL) ? l->count : p->colorCount;
    u32 used[8] = { 0 };
    int tileSize = is8bpp ? TILE_SIZE_8BPP : TILE_SIZE_4BPP;
    u16 next = 0;

    if (t->picture != pictureId) {
        /* every 8x8 block of the picture in order, the clear ones too, as the game laid its tiles
         * out there: other layers' maps may use a clear one */
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                u8 tile[TILE_SIZE_8BPP];
                bool32 any = FALSE;
                int block = by * bw + bx;
                memset(tile, 0, sizeof(tile));
                for (int y = 0; y < 8; y++) {
                    for (int x = 0; x < 8; x++) {
                        int px = bx * 8 + x, py = by * 8 + y;
                        u8 c = 0;
                        if (px < p->width && py < p->height && p->pixels != NULL) {
                            c = p->pixels[py * p->width + px];
                        }
                        if (c == 0) {
                            continue;
                        }
                        any = TRUE;
                        used[c >> 5] |= 1u << (c & 31);
                        if (is8bpp) {
                            tile[y * 8 + x] = c;
                        } else {
                            tile[y * 4 + x / 2] |= (u8)((c & 0xF) << ((x & 1) * 4));
                        }
                    }
                }
                if (block < (int)ARRAY_COUNT(t->tileOf)) {
                    t->tileOf[block] = any ? (u16)(1 + next) : 0;
                }
                memcpy(t->vram + next * tileSize, tile, tileSize);
                next++;
            }
        }
        t->tileCount = next;
    } else if (!skipPalette) {
        for (int i = 0; p->pixels != NULL && i < p->width * p->height; i++) {
            used[p->pixels[i] >> 5] |= 1u << (p->pixels[i] & 31);
        }
    }
    if (!skipPalette) {
        /* its colours: a 256-colour background takes each colour the picture uses at its own index;
         * a 16-colour one takes colours 1..15 at the sprite's row */
        for (int i = 1; i < 256 && i < colorCount; i++) {
            int at;
            u16 c;
            if (is8bpp ? !(used[i >> 5] & (1u << (i & 31))) : (i > 15)) {
                continue;
            }
            at = is8bpp ? i : t->row * 16 + i;
            c = colors[i];
            if (gFlags & FLAGS_10000) {
                CopyBgPaletteMasked(&c, (u8)at, 1);
            } else {
                gBgPalette[at] = c;
            }
        }
        gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
        t->colors = list;
    } else {
        t->colors = COLORS_NONE;
    }
    t->picture = pictureId;
}

bool32 sa2__sub_80039E4(void)
{
    u8 i;
    Sprite *s;

    if (gBgSpritesCount != 0) {
        for (i = 0; i < gBgSpritesCount; i++) {
            const SpriteFrame *frame;
            const Picture *p;
            BgTarget *t;
            u32 bgId;
            u16 bgCnt, list;
            u8 *bgBase;
            bool32 is8bpp, affine, flipX, flipY;
            s32 left, top, bw, bh;
            u16 tileBase;

            s = gBgSprites[i];
            frame = SpriteGetFrame(s);
            t = BgTargetOf(s);
            p = (frame != NULL) ? Picture_Get(frame->picture) : NULL;
            if (p == NULL || t == NULL) {
                continue;
            }

            bgId = SPRITE_FLAG_GET(s, BG_ID);
            gBgPictureLayers[bgId].pic = NULL;
            gBgPictureLayers[bgId].frameIdx = 0;
            ClearPendingBgPicFrame(bgId);
            bgCnt = gBgCntRegs[bgId];
            {
                u32 screenBaseMask = ((bgId >= 2) && ((gDispCnt & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
                bgBase = (u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
            }
            affine = (bgId >= 2) && ((gDispCnt & 0x3) != DISPCNT_MODE_0);
            is8bpp = affine || (bgCnt & BGCNT_256COLOR);
            list = s->colors != COLORS_NONE ? s->colors : s->animColors;
            list = Colors_Resolve(list != COLORS_NONE ? list : p->list);
            {
                bool32 skipPalette = (s->frameFlags & SPRITE_FLAG_MASK_18) != 0;
                if (t->picture != frame->picture || (!skipPalette && t->colors != list)) {
                    UploadBgPicture(t, p, frame->picture, list, is8bpp, skipPalette);
                }
            }
            tileBase = (u16)(((uintptr_t)t->vram - ((uintptr_t)VRAM + ((bgCnt & BGCNT_CHARBASE(3)) << 12))) >> (is8bpp ? 6 : 5));
            bw = (p->width + 7) / 8;
            bh = (p->height + 7) / 8;
            flipX = !affine && (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP);
            flipY = !affine && (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP);
            left = s->x - (flipX ? p->width - frame->originX : frame->originX);
            top = s->y - (flipY ? p->height - frame->originY : frame->originY);
            left &= ~0xF;
            if (!affine) {
                top &= ~0x7;
            }

            if (affine) {
                u16 affineSize = (bgCnt & BGCNT_AFF1024x1024) >> 14;
                u32 stride = ((u32)((1024 * 1024) << affineSize)) >> 16;
                for (s32 by = 0; by < bh; by++) {
                    for (s32 bx = 0; bx < bw; bx++) {
                        s32 block = by * bw + bx;
                        u16 tile = (block < (s32)ARRAY_COUNT(t->tileOf)) ? t->tileOf[block] : 0;
                        s32 col = (left >> 3) + bx, row = (top >> 3) + by;
                        if (tile == 0 || col < 0 || row < 0 || (u32)col >= stride) {
                            continue;
                        }
                        bgBase[row * stride + col] = (u8)(tileBase + tile - 1);
                    }
                }
            } else {
                u32 stride = ((gBgCntRegs[bgId] >> 14) & 1) ? 64 : 32;
                for (s32 by = 0; by < bh; by++) {
                    for (s32 bx = 0; bx < bw; bx++) {
                        s32 block = by * bw + bx;
                        u16 tile = (block < (s32)ARRAY_COUNT(t->tileOf)) ? t->tileOf[block] : 0;
                        s32 col = (left >> 3) + (flipX ? bw - 1 - bx : bx);
                        s32 row = (top >> 3) + (flipY ? bh - 1 - by : by);
                        u16 entry;
                        if (tile == 0 || col < 0 || row < 0 || (u32)col >= stride) {
                            continue;
                        }
                        entry = (u16)((tileBase + tile - 1) & 0x3FF) | (flipX ? 0x400 : 0) | (flipY ? 0x800 : 0)
                              | (is8bpp ? 0 : ((u16)t->row << 12));
                        ((u16 *)bgBase)[row * stride + col] = entry;
                    }
                }
            }
        }

        gBgSpritesCount = 0;
    }

    return TRUE;
}

void sa2__sub_8003EE4(u16 p0, s16 p1, s16 p2, s16 p3, s16 p4, s16 p5, s16 p6, BgAffineReg *affine)
{
    affine->pa = (COS_24_8(p0) * (s16)Div(0x10000, p1)) >> 8;
    affine->pb = (SIN_24_8(p0) * (s16)Div(0x10000, p1)) >> 8;
    affine->pc = ((-SIN(p0) >> 6) * (s16)Div(0x10000, p2)) >> 8;
    affine->pd = (COS_24_8(p0) * (s16)Div(0x10000, p2)) >> 8;

    p5 *= -1;
    p6 *= -1;
    {
        // __sa2__sub_8003FA8
        s32 r1 = (s16)affine->pa * p5;
        s32 r3 = (s16)affine->pb * p6;

        affine->x = (r1 + r3) + p3 * 256;
    }
    {
        // __sa2__sub_8003FBE
        s32 r1 = (s16)affine->pc * p5;
        s32 r3 = (s16)affine->pd * p6;

        affine->y = (r1 + r3) + p4 * 256;
    }
}

// Not in SA2
void sub_80BECF8(Sprite *s, SpriteTransform *transform, BgAffineReg *affine)
{
    const SpriteFrame *dimensions = SpriteGetFrame(s);

    if (dimensions == NULL) {
        return;
    }
    s->x = dimensions->originX;
    s->y = dimensions->originY;

    affine->pa = (COS_24_8(transform->rotation) * (s16)Div(0x10000, transform->qScaleX)) >> 8;
    affine->pb = (SIN_24_8(transform->rotation) * (s16)Div(0x10000, transform->qScaleX)) >> 8;
    affine->pc = ((-SIN(transform->rotation) >> 6) * (s16)Div(0x10000, transform->qScaleY)) >> 8;
    affine->pd = (COS_24_8(transform->rotation) * (s16)Div(0x10000, transform->qScaleY)) >> 8;

    affine->x = ((s16)affine->pa * -transform->x + (s16)affine->pb * -transform->y) + (s->x << 8);
    affine->y = ((s16)affine->pc * -transform->x + (s16)affine->pd * -transform->y) + (s->y << 8);
}

u32 sa2__sub_8004010(void)
{
    u8 bgIndex = 0;

    for (; bgIndex < 4; bgIndex++) {
        u16 bgCnt;
        u8 *vramBase;
        u8 r4;
        s32 sp08;
        u8 *vram;

        if ((gBgSprites_Unknown2[bgIndex][1] == gBgSprites_Unknown2[bgIndex][3])
            && (gBgSprites_Unknown2[bgIndex][0] == gBgSprites_Unknown2[bgIndex][2]))
            continue;

        bgCnt = gBgCntRegs[bgIndex];
        vram = (u8 *)VRAM;
        {
            u32 screenBaseMask = ((bgIndex > 1) && ((gDispCnt & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
            vramBase = vram + ((bgCnt & screenBaseMask) << 3);
        }
        r4 = gBgSprites_Unknown2[bgIndex][1];
        sp08 = gBgSprites_Unknown2[bgIndex][0];

        if ((bgIndex > 1) && (gDispCnt & (DISPCNT_MODE_2 | DISPCNT_MODE_1 | DISPCNT_MODE_0))) {
            u16 bgSize;
            vramBase += sp08;
            bgSize = (0x10 << (bgCnt >> 14));

            if (gBgSprites_Unknown2[bgIndex][3] == 0xFF) {
                u16 v = gBgSprites_Unknown1[bgIndex];
                u8 *dest;
                v |= v << 8;
                dest = vramBase + r4 * bgSize;
                DmaFill16(3, v, dest, (gBgSprites_Unknown2[bgIndex][3] - r4) * bgSize);
            } else {
                for (; r4 <= gBgSprites_Unknown2[bgIndex][3]; r4++) {
                    u16 v = gBgSprites_Unknown1[bgIndex];
                    u8 *dest;
                    v |= v << 8;
                    dest = vramBase + r4 * bgSize;
                    DmaFill16(3, v, dest, (gBgSprites_Unknown2[bgIndex][2] - sp08 + 1) >> 1);
                }
            }
        } else {
            s32 tileSize;
            vramBase += sp08 * 2;
            tileSize = ((bgCnt >> 14) & 1) ? 64 : 32;

            if (gBgSprites_Unknown2[bgIndex][2] == 0xFF) {
                u16 v = gBgSprites_Unknown1[bgIndex];
                s32 stride = tileSize * 2;
                u32 endRow = gBgSprites_Unknown2[bgIndex][3];
                /*
                 * 512x256 layers are stored row-major as 64x32 in sdl2.c, whereas GBA callers
                 * pass rows=0x40 (64 half-rows of 32 tiles = 4 KB). Clamp to 32 rows so full
                 * clears stay 4 KB and never overwrite adjacent charblocks or OBJ VRAM.
                 */
                if ((bgCnt >> 14) == 1 && endRow > 32) {
                    endRow = 32;
                }
                if (endRow > r4) {
                    u8 *dest = vramBase + stride * r4;
                    DmaFill16(3, v, dest, ((s32)(endRow - r4) * tileSize) << 1);
                }
            } else {
                for (; r4 <= gBgSprites_Unknown2[bgIndex][3]; r4++) {
                    u16 v = gBgSprites_Unknown1[bgIndex];
                    u8 *dest = vramBase + r4 * (tileSize * 2);
                    DmaFill16(3, v, dest, (gBgSprites_Unknown2[bgIndex][2] - sp08 + 1) * 2);
                }
            }
        }

        DmaFill32(3, 0, &gBgSprites_Unknown2[bgIndex], ARRAY_COUNT(gBgSprites_Unknown2[bgIndex]));
    }

    return 1;
}

// Copies the font to VRAM and displays the input text by using it as tileset.
s32 RenderText(void *dest, const void *font, u16 x, u16 y, u8 bg, const char *text, u8 palette)
{
    u8 i = 0;

    if (bg < 4) {
        gBgPictureLayers[bg].pic = NULL;
        gBgPictureLayers[bg].frameIdx = 0;
        ClearPendingBgPicFrame(bg);
    }

    u16 *vramTiles = (void *)BG_CHAR_ADDR_FROM_BGCNT(bg);

    u32 layoutBase = (gBgCntRegs[bg] & BGCNT_SCREENBASE_MASK) << 3;
    u32 rowTiles = ((gBgCntRegs[bg] >> 14) & 1) ? 64u : 32u;
    u16 *vramLayout = ({ (u16 *)(VRAM + (layoutBase)); }) + y * rowTiles + x;

    for (; text[i] != 0; i++) {
        u16 *copyDest = dest + (i * TILE_SIZE_4BPP);
        u16 tile;
        u16 *addr;
        CpuFastCopy(font + (text[i] * TILE_SIZE_4BPP), copyDest, TILE_SIZE_4BPP);

        tile = (copyDest - vramTiles) / 16u;

        addr = &vramLayout[i];

        *addr = (palette << 12) | tile;
    }

    return i * TILE_SIZE_4BPP;
}

// (-3)
AnimCmdResult animCmd_JumpBack_BG(void *cursor, Sprite *s)
{
    ACmd_JumpBack *cmd = cursor;
    s->animCursor -= cmd->offset;

    return 1;
}

// (-4)
static AnimCmdResult animCmd_End_BG(void *cursor, Sprite *s)
{
    (void)cursor;
    SPRITE_FLAG_SET(s, ANIM_OVER);

    return 0;
}

// (-5)
static AnimCmdResult animCmd_PlaySoundEffect_BG(void *cursor, Sprite *s)
{
    ACmd_PlaySoundEffect *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    m4aSongNumStart(cmd->songId);

    return 1;
}

// (-7)
static AnimCmdResult animCmd_TranslateSprite_BG(void *cursor, Sprite *s)
{
    ACmd_TranslateSprite *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    s->x += cmd->x;
    s->y += cmd->y;

    return 1;
}

// (-8)
static AnimCmdResult animCmd_8_BG(void *cursor, Sprite *s)
{
    ACmd_8 *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    return 1;
}

static AnimCmdResult animCmd_SetIdAndVariant_BG(void *cursor, Sprite *s)
{
    ACmd_SetIdAndVariant *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    s->anim = cmd->animId;
    s->prevVariant = 0xFF;
    s->variant = cmd->variant;

    return -1;
}

static AnimCmdResult animCmd_10_BG(void *cursor, Sprite *s)
{
    ACmd_10 *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    return 1; // I think this should be the correct behavior?
}

// This is not a NOP-instruction in the regular version
static AnimCmdResult animCmd_SetSpritePriority_BG(void *cursor, Sprite *s)
{
    ACmd_SetSpritePriority *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    return 1;
}

// This is not a NOP-instruction in the regular version
static AnimCmdResult animCmd_SetOamOrder_BG(void *cursor, Sprite *s)
{
    ACmd_SetOamOrder *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    return 1;
}

void sub_80BF1CC(Background *bg, u16 param1, u16 param2, u8 param3, u16 param4, u16 param5)
{
    s32 y = 0;

    while (y < bg->targetTilesX) {
        s32 tempY = param1 + y;
        s32 divY = Div(tempY, bg->xTiles);
        s32 modY = tempY - divY * bg->xTiles;
        s32 remY = bg->targetTilesY;
        s32 remX = bg->targetTilesX - y;
        s32 spanX = bg->xTiles - modY;
        s32 dmaBytes;
        s32 x;
        s32 nextY;

        if (spanX > remX) {
            spanX = remX;
        }
        dmaBytes = spanX * param3;
        x = 0;
        nextY = y + spanX;

        if (x < remY) {
            do {
                s32 tempX = param2 + x;
                s32 divX = Div(tempX, bg->yTiles);
                s32 modX = tempX - divX * bg->yTiles;
                s32 spanY = bg->yTiles - modX;
                u16 metatile = *(const u16 *)((const u8 *)bg->metatileMap + divX * (bg->mapWidth << 1) + (divY << 1));
                s32 tileIndex = (metatile * bg->xTiles * bg->yTiles) + (modX * bg->xTiles + modY);
                u8 *src = (u8 *)bg->layout + (tileIndex * param3);
                u8 *dst = (u8 *)bg->layoutVram + bg->unk24 + (x * param4) + bg->unk22 + (y * param3);

                x += spanY;
                if (spanY > remY) {
                    spanY = remY;
                }
                remY -= spanY;

                if (spanY-- != 0) {
                    s32 srcStep = param5 * param3;
                    do {
                        DmaCopy16(3, src, dst, dmaBytes);
                        dst += param4;
                        src += srcStep;
                    } while (spanY-- != 0);
                }
            } while (x < bg->targetTilesY);
        }
        y = nextY;
    }
}
