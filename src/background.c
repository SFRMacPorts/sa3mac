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

static AnimCmdResult animCmd_GetTiles_BG(void *, Sprite *);
static AnimCmdResult animCmd_GetPalette_BG(void *, Sprite *);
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

const AnimationCommandFunc animCmdTable_BG[12] = {
    animCmd_GetTiles_BG,        animCmd_GetPalette_BG, animCmd_JumpBack_BG,          animCmd_End_BG,
    animCmd_PlaySoundEffect_BG, animCmd_AddHitbox_BG,  animCmd_TranslateSprite_BG,   animCmd_8_BG,
    animCmd_SetIdAndVariant_BG, animCmd_10_BG,         animCmd_SetSpritePriority_BG, animCmd_SetOamOrder_BG,
};

#define ReadInstruction(script, cursor) ((void *)(script) + (cursor * sizeof(s32)))

#define CastPointer(ptr, index) (void *)&(((u8 *)(ptr))[(index)])

/* TRUE if column `col` of the requested target lies inside the source tilemap (see the copy loops below). */
#define BG_SRC_COL_IN_MAP(bg, col) (((bg)->unk1E + (col)) < (bg)->xTiles)

void DrawBackground(Background *background)
{
    struct MapHeader *mapHeader = (struct MapHeader *)gTilemapsRef[background->tilemapId];
    const u16 *pal;
    const u8 *tiles;
    u32 palSize;
    u16 gfxSize;

    // Set tilemap (or tileset, for map chunks) dimensions and graphics
    background->xTiles = mapHeader->tileset.xTiles;
    background->yTiles = mapHeader->tileset.yTiles;
    tiles = mapHeader->tileset.tiles;
    tiles = ModAsset_ResolveBgTiles(background->tilemapId, tiles);
    gfxSize = mapHeader->tileset.tilesSize;

    if (!(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE)) {
        ADD_TO_GRAPHICS_QUEUE(tiles, background->graphics.dest, gfxSize);
        background->flags ^= BACKGROUND_DISABLE_TILESET_UPDATE;
    }

    pal = mapHeader->tileset.palette;
    pal = ModAsset_ResolveBgPalette(background->tilemapId, pal);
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

    background->layout = mapHeader->tileset.map;
    background->layout = ModAsset_ResolveBgMap(background->tilemapId, background->layout);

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
    s32 sp04 = 0;
    s32 bytesPerTileIndex;
    u16 sp0C; // line-size ?
    u16 sp10;
    u16 sp14;
    u32 affine; // -> r3
    u32 bgId; // -> r5 = (bg->flags & BACKGROUND_FLAGS_MASK_BG_ID)
    s32 sb;
    u32 dmaSize;
    s32 i;
    s32 j;
    u16 k;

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
        if (bgId >= 2 && (gDispCnt & (DISPCNT_MODE_1 | DISPCNT_MODE_2)) > DISPCNT_MODE_0) {
            affine = (gBgCntRegs[bgId] >> 14);
            sp0C = (0x10 << affine);
            bytesPerTileIndex = 1;
        } else {
            // _08002BD8
            if (bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
                if (Platform_IsExtendedStageMap(bg->layoutVram)) {
                    sp0C = EXTENDED_BG_MAP_TILES_W;
                } else
                if (gBgCntRegs[bgId] & BGCNT_TXT512x256) {
                    sp0C = 64;
                } else {
                    sp0C = 32;
                }
            } else {
                sp0C = 32;
            }
            affine = (gBgCntRegs[bgId] >> 14);
            if ((affine == 1) || (affine == 3)) {
                // HACK: fixes the course select map
                if (!Platform_IsExtendedStageMap(bg->layoutVram)) {
                    sp0C = 64;
                }
                sp04 = 0x800;
            }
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

                // r2 <- bg->flags
                // r3 <- affine
                // r4 <- sp00
                // r5 <- bg->targetTilesY
                // sb = 0x20
                if (bg->flags & BACKGROUND_FLAG_100) {
                    // _08002C46
                    if (bg->flags & BACKGROUND_FLAG_80) {
                        u32 r0Index = (((bg->unk20 + r5) - 1) * sp00) * bytesPerTileIndex;
                        void *r2Ptr = CastPointer(bg->layout, r0Index);
                        u16 *r4Ptr = CastPointer(r2Ptr, ((bg->unk1E + bg->targetTilesX) - 1) * bytesPerTileIndex);

                        // _08002C7C
                        while (r5-- != 0) {
                            // r5 is now the row offset this line is read from
                            bool32 rowInMap = (bg->unk20 + r5) < bg->yTiles;

                            // _08002C9A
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
                    // r2 <- bg->flags
                    // r3 <- affine
                    // r4 <- sp00
                    // r5 <- r5 = bg->targetTilesY
                    // sb = 0x20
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
// _08002DD4
// HACK: with this block enabled, the map is unreadable off the screen
                        {
                            // __08002E74
                            u32 r0Index = bg->unk20 * sp00 * bytesPerTileIndex;
                            void *r1Ptr = CastPointer(bg->layout, r0Index);
                            void *r4Ptr = CastPointer(r1Ptr, bg->unk1E * bytesPerTileIndex);

                            // r0 = r0Index
                            // r1 = r1Ptr
                            // r2 = sp00
                            // r4 = r4Ptr
                            // r6 = bg
                            // r7 =
                            /*
                             * Many screens ask for a 32x32 target from a map that is only screen sized
                             * (30x20); on hardware the extra tiles were read from whatever followed the
                             * map in ROM and landed off screen. Copy only what the map has.
                             */
                            s32 copyTilesX = bg->targetTilesX;
                            s32 copyTilesY = r5;
                            if (bg->unk1E + copyTilesX > bg->xTiles) {
                                copyTilesX = bg->xTiles - bg->unk1E;
                            }
                            if (bg->unk20 + copyTilesY > bg->yTiles) {
                                copyTilesY = bg->yTiles - bg->unk20;
                            }
                            r5 = (copyTilesX > 0 && copyTilesY > 0) ? copyTilesY : 0;
                            while (r5-- != 0) {
                                // _08002EA4
                                DmaCopy16(3, r4Ptr, r7, (s32)(copyTilesX * bytesPerTileIndex));
                                r7 = CastPointer(r7, sp0C);
                                r4Ptr = CastPointer(r4Ptr, sp00 * bytesPerTileIndex);
                            }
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
                while (bg->scrollX >= sp00 * 8)
                    bg->scrollX -= sp00 * 8;

                while (bg->scrollY >= bg->yTiles * 8) {
                    bg->scrollY -= bg->yTiles * 8;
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
    Tilemap *tilemap = (Tilemap *)gTilemapsRef[bg->tilemapId];
    const u8 *tiles;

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

// (-1)
// No differences to animCmd_GetTiles
static AnimCmdResult animCmd_GetTiles_BG(void *cursor, Sprite *s)
{
    ACmd_GetTiles *cmd = (ACmd_GetTiles *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    if ((s->frameFlags & SPRITE_FLAG_MASK_19) == 0) {
        s32 tileIndex = cmd->tileIndex;
        const void *tiles;
        u16 size;

        if (tileIndex < 0) {
            // Compilers *should* optimize the multiplication with a '<< 6', clearing the
            // high-bit. But if they don't, it could underflow.
            tileIndex &= ~0x80000000;
            tiles = ModSprite_Tiles8bpp(tileIndex);
            size = cmd->numTilesToCopy * TILE_SIZE_8BPP;
        } else {
            tiles = ModSprite_Tiles4bpp(tileIndex);
            size = cmd->numTilesToCopy * TILE_SIZE_4BPP;
        }

        ADD_TO_GRAPHICS_QUEUE(tiles, s->tiles, size);
    }

    return 1;
}

// (-2)
// This is different to animCmd_GetPalette in that:
// - gBgPalette is used instead of gObjPalette
// - gFlags ->  FLAGS_UPDATE_BACKGROUND_PALETTES
//   instead of FLAGS_UPDATE_SPRITE_PALETTES
static AnimCmdResult animCmd_GetPalette_BG(void *cursor, Sprite *s)
{
    ACmd_GetPalette *cmd = (ACmd_GetPalette *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    if (!(s->frameFlags & SPRITE_FLAG_MASK_18)) {
        s32 paletteIndex = cmd->palId;

        if (gFlags & FLAGS_10000) {
            CopyBgPaletteMasked(ModSprite_Palette(paletteIndex), (u8)((s->palId * 16) + (cmd->insertOffset & 0xFF)),
                                cmd->numColors);
        } else {
            DmaCopy16(3, ModSprite_Palette(paletteIndex), &gBgPalette[s->palId * 16 + cmd->insertOffset],
                      cmd->numColors * 2);
            gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
        }
    }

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
        if (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) {
            XOR_SWAP(s->hitboxes[index].b.top, s->hitboxes[index].b.bottom);
        }

        if (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) {
            XOR_SWAP(s->hitboxes[index].b.left, s->hitboxes[index].b.right);
        }
    }

    return 1;
}

void sub_80BE46C(Sprite *s)
{
    const SpriteOffset *dims;
    u32 bgId;

    gBgSprites[gBgSpritesCount] = s;
    gBgSpritesCount++;

    if (s->frameNum != -1) {
        if ((s->frameNum >> 28) == 0) {
            dims = &gRefSpriteTables->dimensions[s->anim][s->frameNum];
        } else {
            dims = (const SpriteOffset *)&((const SpriteOffset2 *)gRefSpriteTables->dimensions[s->anim])[s->frameNum];
        }

        bgId = SPRITE_FLAG_GET(s, BG_ID);
        if ((bgId <= 1) || ((gDispCnt & 0x3) != DISPCNT_MODE_1)) {
            gBgScrollRegs[bgId][0] = Mod(dims->offsetX - s->x, 16);
            gBgScrollRegs[bgId][1] = Mod(dims->offsetY - s->y, 8);
        }

        gBgCntRegs[bgId] &= ~BGCNT_PRIORITY(3);
        gBgCntRegs[bgId] |= SPRITE_FLAG_GET(s, PRIORITY);

        if ((s->frameNum >> 28) == 1) {
            if (s->frameFlags & SPRITE_FLAG_MASK_26) {
                u32 unkC;
                u32 idx;
                u32 count;
                const s32 *tilePtr;
                u16 tileSize;
                const u8 *tilesBase;
                u16 copySize;
                const u8 *src;
                u8 *dst;
                u8 i;

                SPRITE_FLAG_CLEAR(s, 26);

                unkC = ((const SpriteOffset2 *)dims)->unkC;
                idx = unkC & 0x00FFFFFF;
                count = unkC >> 24;
                tilePtr = (const s32 *)&gRefSpriteTables->unk18[idx];

                if (*tilePtr >= 0) {
                    tileSize = 32;
                    tilesBase = gRefSpriteTables->tiles_4bpp;
                } else {
                    tileSize = 64;
                    tilesBase = gRefSpriteTables->tiles_8bpp;
                }

                copySize = tileSize;
                src = tilesBase + ((u32)(*tilePtr++ & 0x7FFFFFFF) * copySize);
                dst = s->tiles;

                for (i = 1; i < count; i++) {
                    const u8 *nextSrc = tilesBase + ((u32)(*tilePtr++ & 0x7FFFFFFF) * tileSize);
                    if (src + copySize == nextSrc) {
                        copySize += tileSize;
                    } else {
                        ADD_TO_GRAPHICS_QUEUE(src, dst, copySize);
                        dst += copySize;
                        copySize = tileSize;
                        src = nextSrc;
                    }
                }

                ADD_TO_GRAPHICS_QUEUE(src, dst, copySize);
            }
        }
    }
}

bool32 sa2__sub_80039E4(void)
{
    OamData oam;
    u8 i;
    u8 subframe;
    u16 shapeAndSize;
    Sprite *s;
    const SpriteOffset *dims;
    u32 bgStride;
    void *bgVram;
    u8 *bgBase;
    const OamDataShort *oamSub;
    u32 tilesX;
    s32 xPos;
    s32 yPos;
    u16 oamX, oamY;
    u16 halfwordBuf;
    s32 tileShift = 5;
    s32 xStep;
    s32 yStep;

    if (gBgSpritesCount != 0) {
        for (i = 0; i < gBgSpritesCount; i++) {
            u32 bgId;
            u16 bgCnt;

            s = gBgSprites[i];
            if (s->frameNum == -1) {
                continue;
            }

            if ((s->frameNum >> 28) == 0) {
                dims = &gRefSpriteTables->dimensions[s->anim][s->frameNum];
            } else {
                dims = (const SpriteOffset *)&((const SpriteOffset2 *)gRefSpriteTables->dimensions[s->anim])[s->frameNum];
            }

            bgId = SPRITE_FLAG_GET(s, BG_ID);
            bgCnt = gBgCntRegs[bgId];
            bgVram = (void *)VRAM + ((bgCnt & BGCNT_CHARBASE(3)) << 12);
            {
                u32 screenBaseMask = ((bgId >= 2) && ((gDispCnt & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
                bgBase = (u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
            }

            if (bgCnt & BGCNT_256COLOR) {
                tileShift = 6;
            }

            if ((bgId >= 2) && ((gDispCnt & 0x3) != DISPCNT_MODE_0)) {
                u16 affine = (bgCnt & BGCNT_AFF1024x1024) >> 14;
                s32 rowStride;
                bgStride = ((u32)((1024 * 1024) << affine)) >> 16;
                oamSub = (const OamDataShort *)gRefSpriteTables->oamData[s->anim];
                oamSub = &oamSub[dims->oamIndex & 0x3FFF];

                for (subframe = 0; subframe < dims->numSubframes; subframe++) {
                    u8 *rowPtr;
                    u32 tileId;
                    u16 shrunkTileId;
                    u8 yt;

                    DmaCopy16(3, oamSub, &oam, sizeof(OamDataShort));
                    rowStride = bgStride;
                    oamSub++;

                    shapeAndSize = ((oam.all.attr0 & 0xC000) >> 12) | ((oam.all.attr1 & 0xC000) >> 14);
                    tilesX = gOamShapesSizes[shapeAndSize][0] >> 3;
                    yt = gOamShapesSizes[shapeAndSize][1] >> 3;

                    yPos = s->y - dims->offsetY;
                    xPos = (s->x - dims->offsetX) & ~0xF;
                    rowPtr = bgBase + (((yPos + (oam.all.attr0 & 0xFF)) >> 3) * bgStride);
                    tileId = ((uintptr_t)s->tiles - (uintptr_t)bgVram) >> tileShift;
                    shrunkTileId = (tileId + (oam.all.attr2 & 0x3FF)) & 0xFF;

                    while (yt-- > 0) {
                        u8 *dst = rowPtr + ((xPos + (oam.all.attr1 & 0x1FF)) >> 3);
                        u8 rowTiles = tilesX;

                        while (rowTiles-- > 0) {
                            *dst++ = (u8)shrunkTileId;
                            shrunkTileId++;
                        }

                        rowPtr += rowStride;
                    }
                }
            } else {
                bgStride = 32;
                if ((gBgCntRegs[bgId] >> 14) & 1) {
                    bgStride = 64;
                }

                oamSub = (const OamDataShort *)gRefSpriteTables->oamData[s->anim];
                oamSub = &oamSub[dims->oamIndex & 0x3FFF];

                for (subframe = 0; subframe < dims->numSubframes; subframe++) {
                    u8 *rowPtr;
                    u16 tileEntry;
                    u8 yt;

                    DmaCopy16(3, oamSub, &oam, sizeof(OamDataShort));
                    oamSub++;

                    shapeAndSize = ((oam.all.attr0 & 0xC000) >> 12) | ((oam.all.attr1 & 0xC000) >> 14);
                    tilesX = gOamShapesSizes[shapeAndSize][0] >> 3;
                    yt = gOamShapesSizes[shapeAndSize][1] >> 3;
                    oamX = oam.all.attr1 & 0x1FF;
                    oamY = oam.all.attr0 & 0xFF;
                    oam.all.attr2 += s->palId << 12;

                    if (((s->frameFlags >> SPRITE_FLAG_SHIFT_Y_FLIP) & 1) != (dims->oamIndex >> 15)) {
                        oam.all.attr1 ^= 0x2000;
                        yPos = ((dims->oamIndex & 0x4000) ? (s->y + dims->offsetY) : (s->y + (dims->height - dims->offsetY)));
                        yPos -= 8;
                        oamY = (u16)(-((s32)oamY << 16) >> 16);
                    } else {
                        yPos = s->y - dims->offsetY;
                    }

                    if (((s->frameFlags >> SPRITE_FLAG_SHIFT_X_FLIP) ^ (dims->oamIndex >> 14)) & 1) {
                        oam.all.attr1 ^= 0x1000;
                        xPos = ((dims->oamIndex & 0x4000) ? (s->x + dims->offsetX) : (s->x + (dims->width - dims->offsetX)));
                        xPos -= 8;
                        oamX = (u16)(-((s32)oamX << 16) >> 16);
                    } else {
                        xPos = s->x - dims->offsetX;
                    }

                    xPos &= ~0xF;
                    yPos &= ~0x7;

                    if (oam.all.attr1 & 0x1000) {
                        xStep = -2;
                    } else {
                        xStep = 2;
                    }

                    if (oam.all.attr1 & 0x2000) {
                        yStep = -(bgStride * 2);
                    } else {
                        yStep = bgStride * 2;
                    }

                    rowPtr = bgBase + (((yPos + (s16)oamY) >> 2) * bgStride);
                    tileEntry = (((uintptr_t)s->tiles - (uintptr_t)bgVram) >> tileShift)
                              + (oam.all.attr2 & 0xF3FF)
                              + ((oam.all.attr1 & 0x3000) >> 2);

                    while (yt-- > 0) {
                        u8 *dst = rowPtr + ((xPos + (s16)oamX) >> 2);
                        u8 rowTiles = tilesX;

                        while (rowTiles-- > 0) {
                            *(u16 *)dst = tileEntry++;
                            dst += xStep;
                        }

                        rowPtr += yStep;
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
    const SpriteOffset *dimensions;
    u32 frameNum = s->frameNum;

    if ((frameNum >> 28) == 0) {
        dimensions = &gRefSpriteTables->dimensions[s->anim][frameNum];
    } else {
        dimensions = (const SpriteOffset *)(((u8 *)gRefSpriteTables->dimensions[s->anim]) + frameNum * 16);
    }

    s->x = dimensions->offsetX;
    s->y = dimensions->offsetY;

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
            tileSize = 32;

            if ((gBgCntRegs[bgIndex] >> 14) & 1)
                tileSize = 64;

            if (gBgSprites_Unknown2[bgIndex][2] == 0xFF) {
                u16 v = gBgSprites_Unknown1[bgIndex];
                s32 stride = tileSize * 2;
                u8 *dest = vramBase + stride * r4;
                DmaFill16(3, v, dest, ((gBgSprites_Unknown2[bgIndex][3] - r4) * tileSize) << 1);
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

    u16 *vramTiles = (void *)BG_CHAR_ADDR_FROM_BGCNT(bg);

    u32 layoutBase = (gBgCntRegs[bg] & BGCNT_SCREENBASE_MASK) << 3;
    u16 *vramLayout = ({ (u16 *)(VRAM + (layoutBase)); }) + y * 32 + x;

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
