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
static s16 sSubZeroScrollOffset[4][2];

void Background_SetSubZeroScrollOffset(u32 bgId, s16 offX, s16 offY)
{
    if (bgId < 4) {
        sSubZeroScrollOffset[bgId][0] = offX;
        sSubZeroScrollOffset[bgId][1] = offY;
    }
}

void Background_ResetSubZeroScrollOffsets(void)
{
    memset(sSubZeroScrollOffset, 0, sizeof(sSubZeroScrollOffset));
}

static void ClearPendingBgPicFrame(u32 bgId)
{
    if (bgId < 4) {
        sPendingBgPicFrame[bgId].pic = NULL;
        sPendingBgPicFrame[bgId].frameIdx = 0;
        sPendingBgPicFrame[bgId].pending = 0;
    }
}

static AnimStepResult animCmd_Unused_BG(void *, SpriteInstance *);
static AnimStepResult animCmd_Colors_BG(void *, SpriteInstance *);
static AnimStepResult animCmd_Look_BG(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_LoopBack(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_Finish(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_TriggerSound(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_InstallHitbox(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_OffsetSprite(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_SkipOp8(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_SwitchAnim(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_SkipOp10(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_IgnorePriority(void *, SpriteInstance *);
static AnimStepResult BgAnimCmd_IgnoreOamOrder(void *, SpriteInstance *);

extern void PaletteFilter_UploadBgThroughMap(const u16 *pal, u8 paletteOffset, u16 palSize);

const AnimOpHandler kBgAnimCmdHandlers[13] = {
    animCmd_Unused_BG,          animCmd_Colors_BG,     BgAnimCmd_LoopBack,          BgAnimCmd_Finish,
    BgAnimCmd_TriggerSound, BgAnimCmd_InstallHitbox,  BgAnimCmd_OffsetSprite,   BgAnimCmd_SkipOp8,
    BgAnimCmd_SwitchAnim, BgAnimCmd_SkipOp10,         BgAnimCmd_IgnorePriority, BgAnimCmd_IgnoreOamOrder,
    animCmd_Look_BG,
};

#define ANIM_SCRIPT_AT(script, cursor) ((void *)(script) + (cursor * sizeof(s32)))

#define PTR_BYTE_OFFSET(ptr, index) (void *)&(((u8 *)(ptr))[(index)])

/* TRUE if column `col` of the requested target lies inside the source tilemap (see the copy loops below). */
#define BG_SRC_COL_IN_MAP(bg, col) (((bg)->srcTileX + (col)) < (bg)->srcMapTilesX)

/*
 * Return TRUE if hardware BG layer `layer`'s screenbase in gBgControlRegs matches `layoutVram`.
 */
static bool32 BgLayerMatchesLayoutVram(u32 layer, const void *layoutVram)
{
    u16 bgCnt;
    u32 screenBaseMask;
    const u8 *layerBase;

    if (layer >= 4 || layoutVram == NULL) {
        return FALSE;
    }
    bgCnt = gBgControlRegs[layer];
    screenBaseMask = (layer >= 2 && (gDisplayControl & (DISPCNT_MODE_1 | DISPCNT_MODE_2)) > DISPCNT_MODE_0)
                         ? 0x1F00u
                         : (u32)BGCNT_SCREENBASE_MASK;
    layerBase = (const u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
    return layoutVram == layerBase;
}

/*
 * Resolve which hardware BG layer owns `layoutVram` so tilemap writers use the stride and mode of
 * the layer that actually displays the map, not `bg->flags & BGLAYER_FLAGS_SLOT_MASK` (which
 * callers like Time Record tag differently from the target screenbase).
 */
static u32 ResolveBgLayerForLayoutVram(const void *layoutVram, u32 flags)
{
    u32 fallbackBgId = flags & BGLAYER_FLAGS_SLOT_MASK;
    u32 k;

    if (layoutVram == NULL || Platform_IsExtendedStageMap(layoutVram)) {
        return fallbackBgId;
    }
    if (BgLayerMatchesLayoutVram(fallbackBgId, layoutVram)) {
        return fallbackBgId;
    }
    for (k = 0; k < 4; k++) {
        if ((gDisplayControl & (DISPCNT_BG0_ON << k)) && BgLayerMatchesLayoutVram(k, layoutVram)) {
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

void BgLayer_RenderTilemap(BgLayerState *background)
{
    const struct StageMapHeader *customMap = NULL;
    if (background->flags & BGLAYER_FLAG_STAGE_METATILES) {
        int lvl = (int)(background->mapAssetId / 4);
        u32 sub = background->mapAssetId & 3u;
        if (sub == 0) {
            customMap = ModLevel_ResolveFg0(lvl);
        } else if (sub == 1) {
            customMap = ModLevel_ResolveFg1(lvl);
        }
    }
    struct StageMapHeader *mapHeader = (customMap != NULL) ? (struct StageMapHeader *)customMap : (struct StageMapHeader *)gTilemapTable[background->mapAssetId];
    const BgPicture *pic = (customMap != NULL) ? NULL : TilemapStore_GetPicture(background->mapAssetId);
    u32 bgId = ResolveBgLayerForLayoutVram(background->vramMap, background->flags);
    const u16 *pal;
    const u8 *tiles;
    u32 palSize;
    u16 gfxSize;

    // Set tilemap (or tileset, for map chunks) dimensions and graphics
    background->srcMapTilesX = mapHeader->baseTilemap.widthTiles;
    background->srcMapTilesY = mapHeader->baseTilemap.heightTiles;

    pal = mapHeader->baseTilemap.paletteSrc;
    if (customMap == NULL) {
        pal = ModAsset_ResolveBgPalette(background->mapAssetId, pal);
    }
    palSize = mapHeader->baseTilemap.paletteCount;
    background->paletteOffset = mapHeader->baseTilemap.paletteStart;

    if (!(background->flags & BGLAYER_SKIP_PALETTE_UPLOAD)) {
        if (gCoreFlags & 0x10000) {
            PaletteFilter_UploadBgThroughMap(pal, background->paletteOffset, palSize);
        } else {
            DmaCopy16(3, pal, gBgPaletteShadow + background->paletteOffset, palSize * sizeof(*pal));
            gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
        }
        if (!(gCoreFlags & 0x10000)) {
            ModLoader_ApplyBgPaletteSwaps(background->paletteOffset, palSize);
        }

        background->flags ^= BGLAYER_SKIP_PALETTE_UPLOAD;
    }

    if (pic != NULL) {
        if (!(background->flags & BGLAYER_SKIP_TILE_UPLOAD)) {
            background->flags ^= BGLAYER_SKIP_TILE_UPLOAD;
        }
        gBgPictureLayers[bgId].pic = pic;
        gBgPictureLayers[bgId].frameIdx = (background->animFrameIdx < pic->frameCount) ? background->animFrameIdx : 0;
        ClearPendingBgPicFrame(bgId);
        return;
    }

    gBgPictureLayers[bgId].pic = NULL;
    gBgPictureLayers[bgId].frameIdx = 0;
    ClearPendingBgPicFrame(bgId);

    tiles = mapHeader->baseTilemap.tiles;
    if (customMap == NULL) {
        tiles = ModAsset_ResolveBgTiles(background->mapAssetId, tiles);
    }
    gfxSize = mapHeader->baseTilemap.tileBytes;

    if (!(background->flags & BGLAYER_SKIP_TILE_UPLOAD)) {
        VRAM_COPY_ENQUEUE(tiles, background->tileGfx.dstAddr, gfxSize);
        background->flags ^= BGLAYER_SKIP_TILE_UPLOAD;
    }

    background->mapSrc = mapHeader->baseTilemap.mapEntries;
    if (customMap == NULL) {
        background->mapSrc = ModAsset_ResolveBgMap(background->mapAssetId, background->mapSrc);
    }

    if (background->flags & BGLAYER_FLAG_STAGE_METATILES) {
        background->metatileGrid = mapHeader->metatileGrid;
        background->gridWidth = mapHeader->widthMetatiles;
        background->gridHeight = mapHeader->heightMetatiles;
    }

    BG_UPDATE_ENQUEUE(background);
}

// Code copy-pasted from SA2
// 2026, July 6th
bool32 BgLayer_ProcessCopyQueue(void)
{
    u16 sp00;
    s32 bytesPerTileIndex;
    u16 sp0C; // line-size ?
    u16 sp10;
    u16 sp14;
    u32 affine; // -> r3
    u32 bgId; // -> r5 = (bg->flags & BGLAYER_FLAGS_SLOT_MASK)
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

    while (gBgUploadQueueRead != gBgUploadQueueWrite) {
        BgLayerState *bg;

        // _08002B64
        REG_VCOUNT;
        {
            BgLayerState **backgrounds = &gBgUploadQueue[0];
            s32 index = gBgUploadQueueRead;
            bg = backgrounds[index];
            gBgUploadQueueRead = (gBgUploadQueueRead + 1) % ARRAY_COUNT(gBgUploadQueue);

            if ((bg->flags & BACKGROUND_FLAG_REDRAW_ON_SCROLL) && (bg->scrollX == bg->lastScrollX) && bg->scrollY == bg->lastScrollY)
                continue;
        }
        // NOTE: register r4 = sp00
        sp00 = bg->srcMapTilesX;

        bgId = (bg->flags & BGLAYER_FLAGS_SLOT_MASK);
        layoutBgId = ResolveBgLayerForLayoutVram(bg->vramMap, bgId);
        if (Platform_IsExtendedStageMap(bg->vramMap)) {
            sp0C = EXTENDED_BG_MAP_TILES_W;
            bytesPerTileIndex = 2;
        } else if (layoutBgId >= 2 && (gDisplayControl & (DISPCNT_MODE_1 | DISPCNT_MODE_2)) > DISPCNT_MODE_0) {
            affine = (gBgControlRegs[layoutBgId] >> 14);
            sp0C = (0x10 << affine);
            bytesPerTileIndex = 1;
        } else {
            // _08002BD8
            affine = (gBgControlRegs[layoutBgId] >> 14);
            sp0C = ((affine == 1) || (affine == 3)) ? 64 : 32;
            bytesPerTileIndex = 2;
        }

        // _08002BF8
        sp0C = (u16)(sp0C * bytesPerTileIndex);

        if (!(bg->flags & BACKGROUND_FLAG_REDRAW_ON_SCROLL)) {
            if (!(bg->flags & BGLAYER_FLAG_STAGE_METATILES)) {
                // _08002C20
                u8 *r1 = PTR_BYTE_OFFSET(bg->vramMap, bg->destTileY * sp0C);
                u16 *r7 = PTR_BYTE_OFFSET(r1, bg->destTileX * bytesPerTileIndex);
                u16 r5 = bg->viewTilesY;
                u16 k;

                if (bg->flags & BACKGROUND_FLAG_FLIP_X) {
                    // _08002C46
                    if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                        u32 r0Index = (((bg->srcTileY + r5) - 1) * sp00) * bytesPerTileIndex;
                        void *r2Ptr = PTR_BYTE_OFFSET(bg->mapSrc, r0Index);
                        u16 *r4Ptr = PTR_BYTE_OFFSET(r2Ptr, ((bg->srcTileX + bg->viewTilesX) - 1) * bytesPerTileIndex);

                        // _08002C7C
                        while (r5-- != 0) {
                            bool32 rowInMap = (bg->srcTileY + r5) < bg->srcMapTilesY;
                            for (k = 0; k < bg->viewTilesX; k++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, bg->viewTilesX - 1 - k)) {
                                    r7[k] = (*(r4Ptr - k) ^ TILEREF_HVFLIP_BITS);
                                }
                            }
                            r7 = PTR_BYTE_OFFSET(r7, sp0C);
                            r4Ptr = (void *)(((u8 *)r4Ptr) - (sp00 * bytesPerTileIndex));
                        }
                    } else {
                        // _08002CD4
                        u32 someIndex = (bg->srcTileY * sp00);
                        void *r2Ptr = PTR_BYTE_OFFSET(bg->mapSrc, someIndex * bytesPerTileIndex);
                        u32 index2 = ((bg->srcTileX + bg->viewTilesX) - 1);
                        u16 *r4Ptr = PTR_BYTE_OFFSET(r2Ptr, index2 * bytesPerTileIndex);

                        // _08002D08
                        while (r5-- != 0) {
                            bool32 rowInMap = (bg->srcTileY + (bg->viewTilesY - 1 - r5)) < bg->srcMapTilesY;
                            for (k = 0; k < bg->viewTilesX; k++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, bg->viewTilesX - 1 - k)) {
                                    r7[k] = (*(r4Ptr - k) ^ TILEREF_HFLIP_BIT);
                                }
                            }
                            r7 = PTR_BYTE_OFFSET(r7, sp0C);
                            r4Ptr = PTR_BYTE_OFFSET(r4Ptr, (sp00 * bytesPerTileIndex));
                        }
                    }
                } else {
                    u16 *r4Ptr;
                    // _08002D50
                    if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                        u32 r0Index = (((bg->srcTileY + r5) - 1) * sp00);
                        void *r1Ptr = PTR_BYTE_OFFSET(bg->mapSrc, r0Index * bytesPerTileIndex);
                        r4Ptr = PTR_BYTE_OFFSET(r1Ptr, bg->srcTileX * bytesPerTileIndex);

                        while (r5-- != 0) {
                            u16 i;
                            bool32 rowInMap = (bg->srcTileY + r5) < bg->srcMapTilesY;
                            sb = sp00 * bytesPerTileIndex;
                            for (i = 0; i < bg->viewTilesX; i++) {
                                if (rowInMap && BG_SRC_COL_IN_MAP(bg, i)) {
                                    r7[i] = r4Ptr[i] ^ 0x800;
                                }
                            }
                            r7 = PTR_BYTE_OFFSET(r7, sp0C);
                            r4Ptr = (u16 *)(((u8 *)r4Ptr) - sb);
                        }
                    } else {
                        u32 r0Index = bg->srcTileY * sp00 * bytesPerTileIndex;
                        void *r1Ptr = PTR_BYTE_OFFSET(bg->mapSrc, r0Index);
                        void *r4Ptr = PTR_BYTE_OFFSET(r1Ptr, bg->srcTileX * bytesPerTileIndex);
                        s32 copyTilesX = bg->viewTilesX;
                        s32 copyTilesY = r5;
                        if (bg->srcTileX + copyTilesX > bg->srcMapTilesX) {
                            copyTilesX = bg->srcMapTilesX - bg->srcTileX;
                        }
                        if (bg->srcTileY + copyTilesY > bg->srcMapTilesY) {
                            copyTilesY = bg->srcMapTilesY - bg->srcTileY;
                        }
                        r5 = (copyTilesX > 0 && copyTilesY > 0) ? (u16)copyTilesY : 0;
                        while (r5-- != 0) {
                            DmaCopy16(3, r4Ptr, r7, (s32)(copyTilesX * bytesPerTileIndex));
                            r7 = PTR_BYTE_OFFSET(r7, sp0C);
                            r4Ptr = PTR_BYTE_OFFSET(r4Ptr, sp00 * bytesPerTileIndex);
                        }
                    }
                }
            } else {
                // ( (bg->flags & BGLAYER_FLAG_STAGE_METATILES) != 0)

                // r3 = affine
                // r6 = bg
                // _08002ED4
                s32 sp18;
                s32 sp1C;
                u32 sp20;
                s32 r1;
                sp10 = bg->srcTileX;
                sp14 = bg->srcTileY;

                // _08002EE8
                for (i = 0; i < bg->viewTilesX; i += r1) {
                    s32 r5Res;
                    s32 r8;
                    s32 sp10_i = sp10 + i;
                    s32 temp;

                    sp18 = Div(sp10_i, bg->srcMapTilesX);
                    r1 = bg->srcMapTilesX;
                    r5Res = sp18;

                    sp1C = sp10_i - r5Res * bg->srcMapTilesX;

                    r8 = bg->viewTilesY;
                    temp = (bg->viewTilesX - i);
                    r1 -= sp1C;
                    if (r1 > temp)
                        r1 = (bg->viewTilesX - i);

                    sp20 = r1 * bytesPerTileIndex;

                    // _08002F28
                    // sb = j
                    for (j = 0; j < bg->viewTilesY;) {
                        void *dmaSrc, *dmaDest;
                        s32 r5;
                        const u16 *r1Ptr;
                        void *r2Ptr;
                        void *r0Ptr;
                        s32 temp2;
                        u32 v;
                        s32 r4 = sp14 + j;
                        s32 result = Div(r4, bg->srcMapTilesY);
                        r4 -= result * bg->srcMapTilesY;
                        r5 = bg->srcMapTilesY - r4;

                        result *= bg->gridWidth;
                        r2Ptr = (void *)bg->metatileGrid;
                        temp2 = sp18 << 1;
                        r0Ptr = PTR_BYTE_OFFSET(r2Ptr, result * 2);
                        r1Ptr = PTR_BYTE_OFFSET(r0Ptr, temp2);

                        // r1 = v
                        v = *((u16 *)r1Ptr) * bg->srcMapTilesX * bg->srcMapTilesY;
                        v += r4 * bg->srcMapTilesX + sp1C;
                        v *= bytesPerTileIndex;

                        dmaSrc = ((u8 *)bg->mapSrc) + v;

                        {
                            void *r0;
                            r0 = PTR_BYTE_OFFSET(bg->vramMap, bg->destTileY);
                            r0 = PTR_BYTE_OFFSET(r0, sp0C * j);
                            r0 = PTR_BYTE_OFFSET(r0, bg->destTileX);
                            dmaDest = PTR_BYTE_OFFSET(r0, i * bytesPerTileIndex);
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
            // r3 <- bg->scrollX
            // r4 <- sp00 == bg->xTiles
            // r5 <- bgId
            // _08002FE8
            if (!(bg->flags & BGLAYER_FLAG_STAGE_METATILES)) {
                // u32 vR2 = bg->xTiles;
                if (sp00 > 0) {
                    while (bg->scrollX >= sp00 * 8)
                        bg->scrollX -= sp00 * 8;
                }

                if (bg->srcMapTilesY > 0) {
                    while (bg->scrollY >= bg->srcMapTilesY * 8) {
                        bg->scrollY -= bg->srcMapTilesY * 8;
                    }
                }
            }
            //_08003034
            if (bg->flags & BGLAYER_FLAG_STAGE_METATILES) {
                gBgScrollShadow[bgId][0] = (s16)((bg->scrollX & 0x7) + sSubZeroScrollOffset[bgId][0]);
                gBgScrollShadow[bgId][1] = (s16)((bg->scrollY & 0x7) + sSubZeroScrollOffset[bgId][1]);
            } else {
                gBgScrollShadow[bgId][0] = bg->scrollX & 0x7;
                gBgScrollShadow[bgId][1] = bg->scrollY & 0x7;
            }

            // If a new line of tiles has to be loaded on either axis...
            if ((bg->lastScrollX >> 3 != bg->scrollX >> 3) || (bg->lastScrollY >> 3 != bg->scrollY >> 3)) {
                if (!(bg->flags & BGLAYER_FLAG_STAGE_METATILES)) {
                    // _08003072
                    // TODO: EggescRigHeader'S wrong with the types here (r2 should be s16?)
                    u16 *r7Ptr;
                    s16 r2;
                    u16 r5;
                    u16 *sp3C;
                    u32 dstRowOffset;
                    sp10 = (u16)((bg->scrollX >> 3) + bg->srcTileX);
                    sp14 = (u16)((bg->scrollY >> 3) + bg->srcTileY);

                    dstRowOffset = (bg->destTileY * sp0C);
                    r7Ptr = PTR_BYTE_OFFSET(bg->vramMap, dstRowOffset);
                    r7Ptr = PTR_BYTE_OFFSET(r7Ptr, bg->destTileX * bytesPerTileIndex);

                    if (((bg->viewTilesX + sp10) + 1) > bg->srcMapTilesX) {
                        r2 = (bg->viewTilesX + sp10) - (bg->srcMapTilesX - 1);
                    } else {
                        r2 = 0;
                    }

                    r5 = bg->viewTilesY + 1;
                    if (bg->flags & BACKGROUND_FLAG_FLIP_X) {
                        // _080030D4
                        if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                            // _080030DC
                            u32 index = ((bg->srcTileY + r5) - 1) * bg->srcMapTilesX;
                            u16 *r1Ptr = PTR_BYTE_OFFSET(bg->mapSrc, index * bytesPerTileIndex);
                            u32 index2 = ((bg->srcTileX + bg->viewTilesX) - 1);
                            u16 *r4Ptr = PTR_BYTE_OFFSET(r1Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                // _08003108
                                for (k = 0; k < bg->viewTilesX; k++) {
                                    u32 mask = TILEREF_HVFLIP_BITS;
                                    // _08003126
                                    sp3C = &r7Ptr[k];
                                    *sp3C = (r4Ptr[0 - k] ^ mask);
                                }
                                r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                            }
                        } else {
                            // _08003158
                            u32 index;
                            u16 *r1Ptr;
                            u32 index2;
                            u16 *r4Ptr;
                            index = bg->srcTileY * bg->srcMapTilesX;
                            index *= bytesPerTileIndex;
                            r1Ptr = (u16 *)&((u8 *)bg->mapSrc)[index];
                            index2 = bg->srcTileX + bg->viewTilesX - 1;
                            r4Ptr = PTR_BYTE_OFFSET(r1Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                // _08003180
                                for (k = 0; k < bg->viewTilesX; k++) {
                                    // _0800319E
                                    sp3C = &r7Ptr[k];
                                    *sp3C = (r4Ptr[0 - k] ^ TILEREF_HFLIP_BIT);
                                }
                                r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                r4Ptr = PTR_BYTE_OFFSET(r4Ptr, sp00 * bytesPerTileIndex);
                            }
                        }
                    } else {
                        // _080031D0
                        if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                            // _080031D8
                            u32 index = ((sp14 + r5) - 1) * bg->srcMapTilesX;
                            u16 *r0Ptr = (u16 *)&((u8 *)bg->mapSrc)[index * bytesPerTileIndex];
                            u32 index2 = sp10;
                            u16 *r4Ptr = PTR_BYTE_OFFSET(r0Ptr, index2 * bytesPerTileIndex);

                            while (r5-- != 0) {
                                u16 k;

                                for (k = 0; k < bg->viewTilesX; k++) {
                                    sp3C = &r7Ptr[k];
                                    *sp3C = r4Ptr[k] ^ TILEREF_VFLIP_BIT;
                                }
                                r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                r4Ptr = (void *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                            }
                        } else {
                            // _08003254
                            u32 index = (sp14 * bg->srcMapTilesX);
                            u16 *r0Ptr = PTR_BYTE_OFFSET(bg->mapSrc, index * bytesPerTileIndex);
                            u32 index2 = sp10;
                            u16 *r4Ptr = PTR_BYTE_OFFSET(r0Ptr, index2 * bytesPerTileIndex);

                            // _08003298
                            while (r5-- != 0) {
                                s32 var = r2 - 1;
                                DmaCopy16(3, r4Ptr, r7Ptr, (s32)({
                                              dmaSize = bg->viewTilesX - var;
                                              dmaSize *= bytesPerTileIndex;
                                              dmaSize;
                                          }));

                                r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                r4Ptr = PTR_BYTE_OFFSET(r4Ptr, sp00 * bytesPerTileIndex);
                            }
                        }
                    }
                    // _080032C4
                    if (r2 != 0) {
                        // _080032CE
                        u8 *r1 = PTR_BYTE_OFFSET(bg->vramMap, bg->destTileY * sp0C); // <- r1
                        u32 displayTile = bg->destTileX + bg->srcMapTilesX - sp10; // <- r0
                        u16 *r7Ptr = PTR_BYTE_OFFSET(r1, displayTile * bytesPerTileIndex);
                        u16 r5 = (bg->viewTilesY + 1);

                        if (bg->flags & BACKGROUND_FLAG_FLIP_X) {
                            if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                                // _08003306
                                u32 index = ((sp14 + r5) - 1) * bg->srcMapTilesX;
                                u16 *r1Ptr = PTR_BYTE_OFFSET(bg->mapSrc, index * bytesPerTileIndex);
                                u16 *r4Ptr = PTR_BYTE_OFFSET(r1Ptr, (r2 - 1) * bytesPerTileIndex);

                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < bg->viewTilesX; k++) {
                                        r7Ptr[k] = *(r4Ptr - k) ^ TILEREF_HVFLIP_BITS;
                                    }
                                    r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                    r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                                }
                            } else {
                                // _08003380
                                u32 index;
                                u16 *r4Ptr;
                                index = sp14 * bg->srcMapTilesX;
                                index *= bytesPerTileIndex;
                                r1 = &((u8 *)bg->mapSrc)[index];
                                r4Ptr = (u16 *)&r1[(r2 - 1) * bytesPerTileIndex];

                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < bg->viewTilesX; k++) {
                                        r7Ptr[k] = *(r4Ptr - k) ^ TILEREF_HFLIP_BIT;
                                    }
                                    r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                    r4Ptr = PTR_BYTE_OFFSET(r4Ptr, sp00 * bytesPerTileIndex);
                                }
                            }
                        } else {
                            // _080033F4
                            if (bg->flags & BACKGROUND_FLAG_FLIP_Y) {
                                // _080033FC
                                u32 index = ((sp14 + r5) - 1) * bg->srcMapTilesX;
                                u16 *r4Ptr = (u16 *)&((u8 *)bg->mapSrc)[index * bytesPerTileIndex];

                                // u32 sp30 = r2;
                                while (--r5 != (u16)-1) {
                                    for (k = 0; k < r2; k++) {
                                        u16 *sp3C = &r7Ptr[k];
                                        *sp3C = r4Ptr[k] ^ TILEREF_VFLIP_BIT;
                                    }
                                    r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                    r4Ptr = (u16 *)(((u8 *)r4Ptr) - sp00 * bytesPerTileIndex);
                                }
                            } else {
                                // _08003474
                                u32 index = (sp14 * bg->srcMapTilesX);
                                u16 *r4Ptr = PTR_BYTE_OFFSET(bg->mapSrc, index * bytesPerTileIndex);

                                while (r5-- != 0) {
                                    dmaSize = bytesPerTileIndex * r2;
                                    // _08003492
                                    DmaCopy16(3, r4Ptr, r7Ptr, (s32)dmaSize);

                                    r7Ptr = PTR_BYTE_OFFSET(r7Ptr, sp0C);
                                    r4Ptr = PTR_BYTE_OFFSET(r4Ptr, sp00 * bytesPerTileIndex);
                                }
                            }
                        }
                    }
                } else {
                    // TilemapAsset is Level Map

                    // _080034DC
                    sp10 = (bg->scrollX / 8) + bg->srcTileX;
                    sp14 = (bg->scrollY / 8) + bg->srcTileY;
                    {
                        bool32 isExtMap = Platform_IsExtendedStageMap(bg->vramMap);
                        s32 extIdx = (bg->vramMap == (void *)gExtendedStageMaps[0]) ? 0 : 1;
                        s32 maxTilesX = (isExtMap && bg->viewTilesX > EXTENDED_BG_MAP_TILES_W) ? EXTENDED_BG_MAP_TILES_W : bg->viewTilesX;
                        s32 maxTilesY = (isExtMap && bg->viewTilesY > EXTENDED_BG_MAP_TILES_H) ? EXTENDED_BG_MAP_TILES_H : bg->viewTilesY;

                    for (i = 0; i < maxTilesX;) {
                        // _08003500
                        s32 r4 = sp10 + i;
                        s32 sp24 = Div(r4, bg->srcMapTilesX);
                        s32 r1 = bg->srcMapTilesX;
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
                            s32 yPos = Div(divident, bg->srcMapTilesY);
                            s32 new_r4 = divident - (yPos * bg->srcMapTilesY);
                            s32 r5 = bg->srcMapTilesY - new_r4;
                            { // _0800355C
                                u8 *destPtr = PTR_BYTE_OFFSET(bg->vramMap, bg->destTileY);
                                u8 *dmaDest;
                                destPtr += sp0C * j;
                                destPtr += +bg->destTileX;
                                dmaDest = PTR_BYTE_OFFSET(destPtr, i * bytesPerTileIndex);

                                if (sp24 < 0 || sp24 >= bg->gridWidth || yPos < 0 || yPos >= bg->gridHeight || bg->metatileGrid == NULL) {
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
                                const u16 *r1Ptr = PTR_BYTE_OFFSET(PTR_BYTE_OFFSET((void *)bg->metatileGrid, (yPos * bg->gridWidth) * 2), sp24 << 1);
                                s32 mtIndex = *r1Ptr;
                                // TEMP: Crash-Fix
                                // 1024: 2^10, max. metatile num
                                // the other 6 bits in a metatile index are used for tile flipping and the palette
                                if (mtIndex >= 1024) {
                                    mtIndex = 0;
                                }
                                metatileIndex = mtIndex * bg->srcMapTilesX * bg->srcMapTilesY;

                                otherVal = new_r4 * bg->srcMapTilesX;
                                otherVal += sp28;
                                otherVal += metatileIndex;

                                {
                                    // r4 <- dmaSrc
                                    u8 *dmaSrc = PTR_BYTE_OFFSET(bg->mapSrc, otherVal * bytesPerTileIndex);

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
        bg->lastScrollX = bg->scrollX;
        bg->lastScrollY = bg->scrollY;
    }

    return 1;
}

// Matches in SA2!
// (99.89%) https://decomp.me/scratch/renVB
void BgLayer_StreamAnimFrames(BgLayerState *bg)
{
    const struct StageMapHeader *customMap = NULL;
    if (bg->flags & BGLAYER_FLAG_STAGE_METATILES) {
        int lvl = (int)(bg->mapAssetId / 4);
        u32 sub = bg->mapAssetId & 3u;
        if (sub == 0) {
            customMap = ModLevel_ResolveFg0(lvl);
        } else if (sub == 1) {
            customMap = ModLevel_ResolveFg1(lvl);
        }
    }
    const BgPicture *pic = (customMap != NULL) ? NULL : TilemapStore_GetPicture(bg->mapAssetId);
    TilemapAsset *tilemap = (customMap != NULL) ? (TilemapAsset *)&customMap->baseTilemap : (TilemapAsset *)gTilemapTable[bg->mapAssetId];
    const u8 *tiles;

    if (pic != NULL) {
        if (pic->frameCount > 1 && pic->animDelay > 0) {
            if (pic->animDelay <= ++bg->animTicksLeft) {
                u32 bgId = ResolveBgLayerForLayoutVram(bg->vramMap, bg->flags);
                bg->animTicksLeft = 0;
                if (pic->frameCount <= ++bg->animFrameIdx) {
                    bg->animFrameIdx = 0;
                }
                if (bgId < 4 && gBgPictureLayers[bgId].pic == pic) {
                    sPendingBgPicFrame[bgId].pic = pic;
                    sPendingBgPicFrame[bgId].frameIdx = bg->animFrameIdx;
                    sPendingBgPicFrame[bgId].pending = 1;
                }
            }
        }
        return;
    }

    if (tilemap->animFrames > 0) {
        if (tilemap->animDelay <= ++bg->animTicksLeft) {
            u32 animTileSize;

            bg->animTicksLeft = 0;

            if (tilemap->animFrames <= ++bg->animFrameIdx)
                bg->animFrameIdx = 0;

            animTileSize = tilemap->animFrameBytes;

            if (!(bg->flags & BGLAYER_FLAG_ANIMATE_TILES)) {
                if (bg->animFrameIdx == 0) {
                    tiles = tilemap->tiles;
                } else {
                    u32 tilesSize;
                    const u8 *_tiles = tilemap->tiles;
                    tilesSize = tilemap->tileBytes;
                    _tiles += tilesSize;
                    tiles = _tiles + (bg->animFrameIdx - 1) * animTileSize;
                }

                VRAM_COPY_ENQUEUE(tiles, bg->tileGfx.dstAddr, animTileSize);
            } else {
                // TODO: Fake-match
                u8 *_tiles = bg->tileGfx.dstAddr;
                _tiles += tilemap->tileBytes;
                tiles = _tiles + (bg->animFrameIdx * animTileSize);
                VRAM_COPY_ENQUEUE(tiles, bg->tileGfx.dstAddr, animTileSize);
            }
        }
    }
}

// Differences to SpriteAnim_Step:
// - SPRITE_RESTART_IF_ANIM_CHANGED gets executed *after* the if, in SA1|SA2.
// - Uses kBgAnimCmdHandlers instead of kSpriteAnimCmdHandlers
AnimStepResult BgAnim_StepSprite(SpriteInstance *s)
{
    SPRITE_RESTART_IF_ANIM_CHANGED(s);

    if (s->frameFlags & FRAME_BIT_MASK_ANIM_OVER) {
        return ANIM_STEP_FINISHED;
    }

    if (s->qFrameTimer > 0)
        s->qFrameTimer -= s->playbackRate * 16;
    else {
        AnimStepResult ret;
        const AnimOpRecord *cmd;
        const AnimOpRecord *script;
        const AnimOpRecord **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gSpriteTableBase->animations[s->animId];
        script = variants[s->variant];
        cmd = ANIM_SCRIPT_AT(script, s->scriptPos);
        while (cmd->id < 0) {
            // TODO: Fix types to make these const
            ret = kBgAnimCmdHandlers[~cmd->id]((void *)cmd, s);
            if (ret != 1) {
                AnimOpRecord *newScript;
                if (ret != -1) {
                    return ret;
                }

                // animation has changed
                variants = gSpriteTableBase->animations[s->animId];
                newScript = (AnimOpRecord *)variants[s->variant];
                // reset cursor
                s->scriptPos = 0;
                // load the new script
                script = newScript;
            }
            cmd = ANIM_SCRIPT_AT(script, s->scriptPos);
        }

        // Display the image 'index' for 'delay' frames
        s->qFrameTimer += (((AnimOpHoldFrame *)cmd)->holdFrames << 8);
        s->qFrameTimer -= s->playbackRate * 16;

        // TODO: These are in SpriteAnim_Step() in SA1|SA2, but not in SA3!?
        s->frameIdx = ((AnimOpHoldFrame *)cmd)->index;
        s->frameFlags |= FRAME_BIT_MASK_FRAME_TILES_PENDING;
        s->scriptPos += 2;
    }
    return ANIM_STEP_CONTINUE;
}

s32 BgLayer_SeekSpriteAnimation(SpriteInstance *s, u16 seekFrames)
{
    s32 framesLeft = seekFrames;
    s32 res;
    s32 elapsedFrames = 0;
    s32 loopFrames = elapsedFrames;

    s->lastVariantId = s->variant;
    s->lastAnimId = s->animId;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    FRAME_BIT_LOWER(s, ANIM_OVER);

    {
        const AnimOpRecord *cmd;
        const AnimOpRecord *script;
        const AnimOpRecord **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gSpriteTableBase->animations[s->animId];
        script = variants[s->variant];

        if (framesLeft >= 0) {
            const AnimOpHandler *tbl;
            do {
                s32 cmdId;
                cmd = ANIM_SCRIPT_AT(script, s->scriptPos);
                cmdId = cmd->id;

                if (cmdId < 0) {
                    tbl = kBgAnimCmdHandlers;
                    do {
                        // TODO: Fix types to make these const
                        if (cmdId == -3) {
                            loopFrames = elapsedFrames;
                        }
                        res = tbl[~cmdId]((void *)cmd, s);
                        if (res != 1) {
                            AnimOpRecord *newScript;

                            if (res != -1) {
                                return res;
                            }

                            // animation has changed
                            variants = gSpriteTableBase->animations[s->animId];
                            newScript = (AnimOpRecord *)variants[s->variant];
                            // reset cursor
                            s->scriptPos = 0;
                            // load the new script
                            script = newScript;
                        }

                        cmd = ANIM_SCRIPT_AT(script, s->scriptPos);
                        cmdId = cmd->id;
                    } while (cmdId < 0);
                }

                // Display the image 'index' for 'delay' frames
                s->qFrameTimer = (((AnimOpHoldFrame *)cmd)->holdFrames << 8);
                framesLeft = (framesLeft - (((AnimOpHoldFrame *)cmd)->holdFrames));
                s->qFrameTimer = -FIXED_SHL_SHORT(framesLeft);

                if ((loopFrames != 0) && framesLeft > 0) {
                    framesLeft = Mod(framesLeft, loopFrames);
                } else {
                    elapsedFrames += ((AnimOpHoldFrame *)cmd)->holdFrames;
                }

                s->frameIdx = ((AnimOpHoldFrame *)cmd)->index;
                s->frameFlags |= FRAME_BIT_MASK_FRAME_TILES_PENDING;
                s->scriptPos += 2;
            } while (framesLeft >= 0);
        }
    }

    return 1;
}

// (-1): animations no longer load tiles
static AnimStepResult animCmd_Unused_BG(void *cursor, SpriteInstance *s)
{
    (void)cursor;
    s->scriptPos += 1;
    return 1;
}

// (-2): the colour list of the following pictures; the background's colours follow it when the
// picture is next put on the background (BgLayer_DrawQueuedSprites)
static AnimStepResult animCmd_Colors_BG(void *cursor, SpriteInstance *s)
{
    ACmd_Colors *cmd = (ACmd_Colors *)cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    s->animColors = (u16)cmd->list;
    return 1;
}

// (-13)
static AnimStepResult animCmd_Look_BG(void *cursor, SpriteInstance *s)
{
    ACmd_Look *cmd = (ACmd_Look *)cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    s->look = (u16)cmd->look;
    return 1;
}

static AnimStepResult BgAnimCmd_InstallHitbox(void *cursor, SpriteInstance *s)
{
    AnimOpAddHitbox *cmd = (AnimOpAddHitbox *)cursor;
    s32 index = cmd->hitbox.index & 0xF;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    DmaCopy32(3, &cmd->hitbox, &s->hitboxSlots[index].index, sizeof(HitboxSlot));

    if ((cmd->hitbox.bounds.xMin == 0) && (cmd->hitbox.bounds.yMin == 0) && (cmd->hitbox.bounds.xMax == 0) && (cmd->hitbox.bounds.yMax == 0)) {
        s->hitboxSlots[index].index = -1;
    } else {
        Rect16 *b = &s->hitboxSlots[index].bounds;
        if (s->frameFlags & FRAME_BIT_MASK_Y_FLIP) {
            s16 top = b->yMin;
            b->yMin = b->yMax;
            b->yMax = top;
        }

        if (s->frameFlags & FRAME_BIT_MASK_X_FLIP) {
            s16 left = b->xMin;
            b->xMin = b->xMax;
            b->xMax = left;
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
    const SpriteInstance *s;
    u8 *vram;      /* where its tiles go */
    u8 row;        /* its row of the background's colours (16-colour backgrounds) */
    u32 picture;   /* what the tiles and colours hold now */
    u16 colors;
    u16 tileCount;
    u16 tileOf[1024]; /* each 8x8 block of the picture: 0 empty, else 1 + its tile */
} BgTarget;
static BgTarget sBgTargets[BG_TARGETS_MAX];

void Sprite_SetBgTarget(const SpriteInstance *s, void *bgVram, u8 paletteRow)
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

static BgTarget *BgTargetOf(const SpriteInstance *s)
{
    for (int k = 0; k < BG_TARGETS_MAX; k++) {
        if (sBgTargets[k].s == s && sBgTargets[k].vram != NULL) {
            return &sBgTargets[k];
        }
    }
    return NULL;
}

void BgLayer_QueueSprite(SpriteInstance *s)
{
    const SpriteFrame *frame;
    u32 bgId;

    gBgSpriteList[gBgSpriteListCount] = s;
    gBgSpriteListCount++;

    frame = SpriteGetFrame(s);
    if (frame != NULL) {
        bgId = FRAME_BIT_GET(s, BG_ID);
        if ((bgId <= 1) || ((gDisplayControl & 0x3) != DISPCNT_MODE_1)) {
            gBgScrollShadow[bgId][0] = Mod(frame->originX - s->x, 16);
            gBgScrollShadow[bgId][1] = Mod(frame->originY - s->y, 8);
        }

        gBgControlRegs[bgId] &= ~BGCNT_PRIORITY(3);
        gBgControlRegs[bgId] |= FRAME_BIT_GET(s, PRIORITY);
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
            if (gCoreFlags & FLAGS_PALETTE_FILTER_BG) {
                PaletteFilter_UploadBgThroughMap(&c, (u8)at, 1);
            } else {
                gBgPaletteShadow[at] = c;
            }
        }
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
        t->colors = list;
    } else {
        t->colors = COLORS_NONE;
    }
    t->picture = pictureId;
}

bool32 BgLayer_DrawQueuedSprites(void)
{
    u8 i;
    SpriteInstance *s;

    if (gBgSpriteListCount != 0) {
        for (i = 0; i < gBgSpriteListCount; i++) {
            const SpriteFrame *frame;
            const Picture *p;
            BgTarget *t;
            u32 bgId;
            u16 bgCnt, list;
            u8 *bgBase;
            bool32 is8bpp, affine, flipX, flipY;
            s32 left, top, bw, bh;
            u16 tileBase;

            s = gBgSpriteList[i];
            frame = SpriteGetFrame(s);
            t = BgTargetOf(s);
            p = (frame != NULL) ? Picture_Get(frame->picture) : NULL;
            if (p == NULL || t == NULL) {
                continue;
            }

            bgId = FRAME_BIT_GET(s, BG_ID);
            gBgPictureLayers[bgId].pic = NULL;
            gBgPictureLayers[bgId].frameIdx = 0;
            ClearPendingBgPicFrame(bgId);
            bgCnt = gBgControlRegs[bgId];
            {
                u32 screenBaseMask = ((bgId >= 2) && ((gDisplayControl & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
                bgBase = (u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
            }
            affine = (bgId >= 2) && ((gDisplayControl & 0x3) != DISPCNT_MODE_0);
            is8bpp = affine || (bgCnt & BGCNT_256COLOR);
            list = s->colors != COLORS_NONE ? s->colors : s->animColors;
            list = Colors_Resolve(list != COLORS_NONE ? list : p->list);
            {
                bool32 skipPalette = (s->frameFlags & FRAME_BIT_MASK_SKIP_PALETTE_LOAD) != 0;
                if (t->picture != frame->picture || (!skipPalette && t->colors != list)) {
                    UploadBgPicture(t, p, frame->picture, list, is8bpp, skipPalette);
                }
            }
            tileBase = (u16)(((uintptr_t)t->vram - ((uintptr_t)VRAM + ((bgCnt & BGCNT_CHARBASE(3)) << 12))) >> (is8bpp ? 6 : 5));
            bw = (p->width + 7) / 8;
            bh = (p->height + 7) / 8;
            flipX = !affine && (s->frameFlags & FRAME_BIT_MASK_X_FLIP);
            flipY = !affine && (s->frameFlags & FRAME_BIT_MASK_Y_FLIP);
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
                u32 stride = ((gBgControlRegs[bgId] >> 14) & 1) ? 64 : 32;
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

        gBgSpriteListCount = 0;
    }

    return TRUE;
}

void BgLayer_ComputeAffineReg(u16 rotation, s16 qScaleX, s16 qScaleY, s16 pivotX, s16 pivotY, s16 screenX, s16 screenY, BgAffineParams *affine)
{
    affine->dxPerCol = (COS_AS_Q8(rotation) * (s16)Div(0x10000, qScaleX)) >> 8;
    affine->dxPerRow = (SIN_AS_Q8(rotation) * (s16)Div(0x10000, qScaleX)) >> 8;
    affine->dyPerCol = ((-SIN(rotation) >> 6) * (s16)Div(0x10000, qScaleY)) >> 8;
    affine->pd = (COS_AS_Q8(rotation) * (s16)Div(0x10000, qScaleY)) >> 8;

    screenX *= -1;
    screenY *= -1;
    {
        // reference point X
        s32 termX = (s16)affine->dxPerCol * screenX;
        s32 termY = (s16)affine->dxPerRow * screenY;

        affine->x = (termX + termY) + pivotX * 256;
    }
    {
        // reference point Y
        s32 termX = (s16)affine->dyPerCol * screenX;
        s32 termY = (s16)affine->pd * screenY;

        affine->y = (termX + termY) + pivotY * 256;
    }
}

// Not in SA2
void BgLayer_TransformSprite(SpriteInstance *s, SpriteAffineParams *transform, BgAffineParams *affine)
{
    const SpriteFrame *dimensions = SpriteGetFrame(s);

    if (dimensions == NULL) {
        return;
    }
    s->x = dimensions->originX;
    s->y = dimensions->originY;

    affine->dxPerCol = (COS_AS_Q8(transform->rotation) * (s16)Div(0x10000, transform->qScaleX)) >> 8;
    affine->dxPerRow = (SIN_AS_Q8(transform->rotation) * (s16)Div(0x10000, transform->qScaleX)) >> 8;
    affine->dyPerCol = ((-SIN(transform->rotation) >> 6) * (s16)Div(0x10000, transform->qScaleY)) >> 8;
    affine->pd = (COS_AS_Q8(transform->rotation) * (s16)Div(0x10000, transform->qScaleY)) >> 8;

    affine->x = ((s16)affine->dxPerCol * -transform->x + (s16)affine->dxPerRow * -transform->y) + (s->x << 8);
    affine->y = ((s16)affine->dyPerCol * -transform->x + (s16)affine->pd * -transform->y) + (s->y << 8);
}

u32 BgLayer_FillQueuedRects(void)
{
    u8 bgIndex = 0;

    for (; bgIndex < 4; bgIndex++) {
        u16 bgCnt;
        u8 *vramBase;
        u8 tileY;
        s32 leftTileX;
        u8 *vram;

        if ((gBgFillRects[bgIndex][1] == gBgFillRects[bgIndex][3])
            && (gBgFillRects[bgIndex][0] == gBgFillRects[bgIndex][2]))
            continue;

        bgCnt = gBgControlRegs[bgIndex];
        vram = (u8 *)VRAM;
        {
            u32 screenBaseMask = ((bgIndex > 1) && ((gDisplayControl & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
            vramBase = vram + ((bgCnt & screenBaseMask) << 3);
        }
        tileY = gBgFillRects[bgIndex][1];
        leftTileX = gBgFillRects[bgIndex][0];

        if ((bgIndex > 1) && (gDisplayControl & (DISPCNT_MODE_2 | DISPCNT_MODE_1 | DISPCNT_MODE_0))) {
            u16 bgSize;
            vramBase += leftTileX;
            bgSize = (0x10 << (bgCnt >> 14));

            if (gBgFillRects[bgIndex][3] == 0xFF) {
                u16 v = gBgFillTiles[bgIndex];
                u8 *dest;
                v |= v << 8;
                dest = vramBase + tileY * bgSize;
                DmaFill16(3, v, dest, (gBgFillRects[bgIndex][3] - tileY) * bgSize);
            } else {
                for (; tileY <= gBgFillRects[bgIndex][3]; tileY++) {
                    u16 v = gBgFillTiles[bgIndex];
                    u8 *dest;
                    v |= v << 8;
                    dest = vramBase + tileY * bgSize;
                    DmaFill16(3, v, dest, (gBgFillRects[bgIndex][2] - leftTileX + 1) >> 1);
                }
            }
        } else {
            s32 tileSize;
            vramBase += leftTileX * 2;
            tileSize = ((bgCnt >> 14) & 1) ? 64 : 32;

            if (gBgFillRects[bgIndex][2] == 0xFF) {
                u16 v = gBgFillTiles[bgIndex];
                s32 stride = tileSize * 2;
                u32 endRow = gBgFillRects[bgIndex][3];
                /*
                 * 512x256 layers are stored row-major as 64x32 in sdl2.c, whereas GBA callers
                 * pass rows=0x40 (64 half-rows of 32 tiles = 4 KB). Clamp to 32 rows so full
                 * clears stay 4 KB and never overwrite adjacent charblocks or OBJ VRAM.
                 */
                if ((bgCnt >> 14) == 1 && endRow > 32) {
                    endRow = 32;
                }
                if (endRow > tileY) {
                    u8 *dest = vramBase + stride * tileY;
                    DmaFill16(3, v, dest, ((s32)(endRow - tileY) * tileSize) << 1);
                }
            } else {
                for (; tileY <= gBgFillRects[bgIndex][3]; tileY++) {
                    u16 v = gBgFillTiles[bgIndex];
                    u8 *dest = vramBase + tileY * (tileSize * 2);
                    DmaFill16(3, v, dest, (gBgFillRects[bgIndex][2] - leftTileX + 1) * 2);
                }
            }
        }

        DmaFill32(3, 0, &gBgFillRects[bgIndex], ARRAY_COUNT(gBgFillRects[bgIndex]));
    }

    return 1;
}

// Copies the font to VRAM and displays the input text by using it as tileset.
s32 BgText_DrawString(void *dest, const void *font, u16 x, u16 y, u8 bg, const char *text, u8 palette)
{
    u8 i = 0;

    if (bg < 4) {
        gBgPictureLayers[bg].pic = NULL;
        gBgPictureLayers[bg].frameIdx = 0;
        ClearPendingBgPicFrame(bg);
    }

    u16 *vramTiles = (void *)BG_CHAR_ADDR_FROM_BGCNT(bg);

    u32 layoutBase = (gBgControlRegs[bg] & BGCNT_SCREENBASE_MASK) << 3;
    u32 rowTiles = ((gBgControlRegs[bg] >> 14) & 1) ? 64u : 32u;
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
AnimStepResult BgAnimCmd_LoopBack(void *cursor, SpriteInstance *s)
{
    AnimOpRewind *cmd = cursor;
    s->scriptPos -= cmd->offset;

    return 1;
}

// (-4)
static AnimStepResult BgAnimCmd_Finish(void *cursor, SpriteInstance *s)
{
    (void)cursor;
    FRAME_BIT_RAISE(s, ANIM_OVER);

    return 0;
}

// (-5)
static AnimStepResult BgAnimCmd_TriggerSound(void *cursor, SpriteInstance *s)
{
    AnimOpPlaySound *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    m4aSongNumStart(cmd->songNumber);

    return 1;
}

// (-7)
static AnimStepResult BgAnimCmd_OffsetSprite(void *cursor, SpriteInstance *s)
{
    AnimOpShiftSprite *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    s->x += cmd->x;
    s->y += cmd->y;

    return 1;
}

// (-8)
static AnimStepResult BgAnimCmd_SkipOp8(void *cursor, SpriteInstance *s)
{
    AnimOpNoopTwoOperands *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    return 1;
}

static AnimStepResult BgAnimCmd_SwitchAnim(void *cursor, SpriteInstance *s)
{
    AnimOpSwitchAnim *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    s->animId = cmd->animId;
    s->lastVariantId = 0xFF;
    s->variant = cmd->variant;

    return -1;
}

static AnimStepResult BgAnimCmd_SkipOp10(void *cursor, SpriteInstance *s)
{
    AnimOpNoopThreeOperands *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    return 1; // I think this should be the correct behavior?
}

// This is not a NOP-instruction in the regular version
static AnimStepResult BgAnimCmd_IgnorePriority(void *cursor, SpriteInstance *s)
{
    AnimOpSetLayerPriority *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    return 1;
}

// This is not a NOP-instruction in the regular version
static AnimStepResult BgAnimCmd_IgnoreOamOrder(void *cursor, SpriteInstance *s)
{
    AnimOpSetDrawOrder *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    return 1;
}

void BgLayer_CopyMetatileRegion(BgLayerState *bg, u16 srcTileX, u16 srcTileY, u8 bytesPerTileIndex, u16 vramRowBytes, u16 srcRowTiles)
{
    s32 colsDone = 0;

    while (colsDone < bg->viewTilesX) {
        s32 absTileX = srcTileX + colsDone;
        s32 metatileX = Div(absTileX, bg->srcMapTilesX);
        s32 tileXInMetatile = absTileX - metatileX * bg->srcMapTilesX;
        s32 remY = bg->viewTilesY;
        s32 remX = bg->viewTilesX - colsDone;
        s32 spanX = bg->srcMapTilesX - tileXInMetatile;
        s32 dmaBytes;
        s32 rowsDone;
        s32 nextColsDone;

        if (spanX > remX) {
            spanX = remX;
        }
        dmaBytes = spanX * bytesPerTileIndex;
        rowsDone = 0;
        nextColsDone = colsDone + spanX;

        if (rowsDone < remY) {
            do {
                s32 absTileY = srcTileY + rowsDone;
                s32 metatileY = Div(absTileY, bg->srcMapTilesY);
                s32 tileYInMetatile = absTileY - metatileY * bg->srcMapTilesY;
                s32 spanY = bg->srcMapTilesY - tileYInMetatile;
                u16 metatile = *(const u16 *)((const u8 *)bg->metatileGrid + metatileY * (bg->gridWidth << 1) + (metatileX << 1));
                s32 tileIndex = (metatile * bg->srcMapTilesX * bg->srcMapTilesY) + (tileYInMetatile * bg->srcMapTilesX + tileXInMetatile);
                u8 *src = (u8 *)bg->mapSrc + (tileIndex * bytesPerTileIndex);
                u8 *dst = (u8 *)bg->vramMap + bg->destTileY + (rowsDone * vramRowBytes) + bg->destTileX + (colsDone * bytesPerTileIndex);

                rowsDone += spanY;
                if (spanY > remY) {
                    spanY = remY;
                }
                remY -= spanY;

                if (spanY-- != 0) {
                    s32 srcStep = srcRowTiles * bytesPerTileIndex;
                    do {
                        DmaCopy16(3, src, dst, dmaBytes);
                        dst += vramRowBytes;
                        src += srcStep;
                    } while (spanY-- != 0);
                }
            } while (rowsDone < bg->viewTilesY);
        }
        colsDone = nextColsDone;
    }
}
