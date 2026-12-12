#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "tilemap.h"
#include "trig.h"
#include "lib/m4a/m4a.h"

#include "animation_commands.h"
#if PORTABLE
#include "platform/shared/mod_loader.h"
#include "platform/shared/video_config.h"
#endif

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
#if PORTABLE
    tiles = ModAsset_ResolveBgTiles(background->tilemapId, tiles);
#endif
    gfxSize = mapHeader->tileset.tilesSize;

    if (!(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE)) {
        ADD_TO_GRAPHICS_QUEUE(tiles, background->graphics.dest, gfxSize);
        background->flags ^= BACKGROUND_DISABLE_TILESET_UPDATE;
    }

    pal = mapHeader->tileset.palette;
#if PORTABLE
    pal = ModAsset_ResolveBgPalette(background->tilemapId, pal);
#endif
    palSize = mapHeader->tileset.palLength;
    background->paletteOffset = mapHeader->tileset.palOffset;

    if (!(background->flags & BACKGROUND_DISABLE_PALETTE_UPDATE)) {
        if (gFlags & 0x10000) {
            CopyBgPaletteMasked(pal, background->paletteOffset, palSize);
        } else {
            DmaCopy16(3, pal, gBgPalette + background->paletteOffset, palSize * sizeof(*pal));
            gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
        }
#if PORTABLE
        if (!(gFlags & 0x10000)) {
            ModLoader_ApplyBgPaletteSwaps(background->paletteOffset, palSize);
        }
#endif

        background->flags ^= BACKGROUND_DISABLE_PALETTE_UPDATE;
    }

    background->layout = mapHeader->tileset.map;
#if PORTABLE
    background->layout = ModAsset_ResolveBgMap(background->tilemapId, background->layout);
#endif

    if (background->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
        background->metatileMap = mapHeader->metatileMap;
        background->mapWidth = mapHeader->mapWidth;
        background->mapHeight = mapHeader->mapHeight;
    }

    ADD_TO_BACKGROUNDS_QUEUE(background);
}

// Code copy-pasted from SA2
// 2026, July 6th
#ifndef NON_MATCHING // TODO: Fake-match
bool32 sa2__sub_8002B20(void)
{
    volatile u32 sp0, sp4, sp8, sp12, sp16, sp20, sp24, sp28, sp32, sp36, sp40, sp44, sp48, sp52, sp56, sp60, sp64;
    u32 bgId;
    u32 affine;

    asm("" : "=m"(sp0), "=m"(sp4), "=m"(sp8), "=m"(sp12), "=m"(sp16), "=m"(sp20), "=m"(sp24), "=m"(sp28));
    asm("" : "=m"(sp32), "=m"(sp36), "=m"(sp40), "=m"(sp44), "=m"(sp48), "=m"(sp52), "=m"(sp56), "=m"(sp60), "=m"(sp64));
    sp4 = 0;

    {
        register vu8 *cursor_r3 asm("r3");
        register vu8 *index_r4 asm("r4");
        {
            register vu8 *c0 asm("r0") = &gBackgroundsCopyQueueCursor;
            register vu8 *i1 asm("r1") = &gBackgroundsCopyQueueIndex;
            register u32 cval asm("r2") = *c0;
            asm("" : "+r"(c0), "+r"(i1), "+r"(cval));
            cursor_r3 = c0;
            index_r4 = i1;
            {
                register u32 ival asm("r1") = *index_r4;
                asm("" : "+r"(ival));
                if (cval == ival)
                    goto ret_true;
            }
        }
    loop_top:;
        {
            Background *bg;
            register u32 b_r0 asm("r0");
            register u32 flags asm("r2");
            register u32 bgId_r4 asm("r4");

#if !PORTABLE
            if (!(REG_DISPSTAT & DISPSTAT_VBLANK))
                return FALSE;
#endif

            REG_VCOUNT;
            {
                Background **backgrounds = &gBackgroundsCopyQueue[0];
                s32 index = *cursor_r3;
                bg = backgrounds[index];
                *cursor_r3 = (index + 1) % ARRAY_COUNT(gBackgroundsCopyQueue);
            }
            flags = bg->flags;
            if ((flags & BACKGROUND_FLAG_20) && (bg->scrollX == bg->prevScrollX) && (bg->scrollY == bg->prevScrollY))
                goto loop_check;

            {
                register u32 xt asm("r3") = bg->xTiles;
                sp0 = xt;
            }
            {
                u32 sp0_keep;
                {
                    register u32 mask3 asm("r3") = BACKGROUND_FLAGS_MASK_BG_ID;
                    asm("" : "+r"(mask3));
                    bgId_r4 = mask3 & flags;
                    sp0_keep = sp0;
                    if (bgId_r4 >= 2) {
                        register u32 disp_r1 asm("r1") = gDispCnt;
                        register u32 tmp_r0 asm("r0") = mask3;
                        asm("" : "+r"(tmp_r0) : "r"(mask3));
                        if ((tmp_r0 & disp_r1) > DISPCNT_MODE_0) {
                            register const u16 *regs_r1 asm("r1") = gBgCntRegs;
                            register u32 off_r0 asm("r0") = bgId_r4 << 1;
                            register u32 val_r0 asm("r0") = *(u16 *)(off_r0 + (u32)regs_r1);
                            register u32 aff_r3 asm("r3") = val_r0 >> 14;
                            sp12 = (u16)(0x10 << aff_r3);
                            b_r0 = 1;
                            asm("" : "+r"(b_r0));
                            goto L_d2;
                        }
                    }
                }
        asm volatile(
            ".syntax unified\n\t"
                ".Lb20_080BD55C:\n\t"
                "movs r1, #0x20\n\t"
                "str r1, [sp, #0xc]\n\t"
                "ldr r0, .Lb20_080BD650\n\t"
                "lsls r1, r4, #1\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r1]\n\t"
                "lsrs r3, r0, #0xe\n\t"
                "cmp r3, #1\n\t"
                "beq .Lb20_080BD572\n\t"
                "cmp r3, #3\n\t"
                "bne .Lb20_080BD578\n\t"
                ".Lb20_080BD572:\n\t"
                "movs r2, #0x80\n\t"
                "lsls r2, r2, #4\n\t"
                "str r2, [sp, #4]\n\t"
                ".Lb20_080BD578:\n\t"
            "movs %0, #2\n\t"
            ".syntax divided"
            : "=r"(b_r0) : "r"(bg) : "r1", "r2", "r3", "r4", "r5", "r7", "memory"
        );
    L_d2:
        asm volatile(
            ".syntax unified\n\t"
            "str %0, [sp, #8]\n\t"
                "ldr r1, [sp, #0xc]\n\t"
                "ldr r2, [sp, #8]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r2, r0\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "str r0, [sp, #0xc]\n\t"
                "ldrh r2, [r6, #0x2e]\n\t"
                "movs r0, #0x20\n\t"
                "mov r9, r0\n\t"
                "ands r0, r2\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BD598\n\t"
                "b .Lb20_080BD978\n\t"
                ".Lb20_080BD598:\n\t"
                "movs r0, #0x40\n\t"
                "ands r0, r2\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BD5A2\n\t"
                "b .Lb20_080BD868\n\t"
                ".Lb20_080BD5A2:\n\t"
                "ldrh r0, [r6, #0x24]\n\t"
                "ldr r1, [sp, #0xc]\n\t"
                "muls r0, r1, r0\n\t"
                "ldr r1, [r6, #0xc]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r4, [r6, #0x22]\n\t"
                "mov r8, r4\n\t"
                "ldr r4, [sp, #8]\n\t"
                "mov r0, r8\n\t"
                "muls r0, r4, r0\n\t"
                "adds r4, r1, r0\n\t"
                "ldrh r5, [r6, #0x28]\n\t"
                "movs r1, #0x80\n\t"
                "lsls r1, r1, #1\n\t"
                "adds r0, r1, #0\n\t"
                "ands r0, r2\n\t"
                "cmp r0, #0\n\t"
                "bne .Lb20_080BD5C8\n\t"
                "b .Lb20_080BD6D4\n\t"
                ".Lb20_080BD5C8:\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r2\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BD658\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "adds r0, r0, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [r6, #0x10]\n\t"
                "adds r2, r2, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "adds r0, r0, r1\n\t"
                "subs r0, #1\n\t"
                "ldr r3, [sp, #8]\n\t"
                "muls r0, r3, r0\n\t"
                "adds r2, r2, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BD654\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BD5FE\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".Lb20_080BD5FE:\n\t"
                "ldr r1, [sp]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r3, r0\n\t"
                "mov r8, r0\n\t"
                "adds r3, r7, #0\n\t"
                "mov sl, r3\n\t"
                ".Lb20_080BD60A:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BD63C\n\t"
                "movs r0, #0xc0\n\t"
                "lsls r0, r0, #4\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BD61E:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "mov ip, r1\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "mov r1, ip\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BD61E\n\t"
                ".Lb20_080BD63C:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r1, r8\n\t"
                "subs r2, r2, r1\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, sl\n\t"
                "bne .Lb20_080BD60A\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD650: .4byte gBgCntRegs\n\t"
                ".Lb20_080BD654: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BD658:\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [r6, #0x10]\n\t"
                "adds r2, r2, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "adds r0, r0, r1\n\t"
                "subs r0, #1\n\t"
                "ldr r3, [sp, #8]\n\t"
                "muls r0, r3, r0\n\t"
                "adds r2, r2, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BD6D0\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BD682\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".Lb20_080BD682:\n\t"
                "ldr r1, [sp]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r3, r0\n\t"
                "mov r8, r0\n\t"
                "adds r3, r7, #0\n\t"
                "mov sl, r3\n\t"
                ".Lb20_080BD68E:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BD6C0\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #3\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BD6A2:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "mov ip, r1\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "mov r1, ip\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BD6A2\n\t"
                ".Lb20_080BD6C0:\n\t"
                "adds r4, r5, #0\n\t"
                "add r2, r8\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, sl\n\t"
                "bne .Lb20_080BD68E\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD6D0: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BD6D4:\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r2\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BD758\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "adds r0, r0, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r1, [sp, #8]\n\t"
                "muls r0, r1, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BD754\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BD704\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".Lb20_080BD704:\n\t"
                "ldr r0, [sp]\n\t"
                "ldr r1, [sp, #8]\n\t"
                "adds r7, r0, #0\n\t"
                "muls r7, r1, r7\n\t"
                "mov r8, r7\n\t"
                "mov sl, r3\n\t"
                ".Lb20_080BD710:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BD742\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #4\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BD724:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "mov ip, r1\n\t"
                "adds r0, r0, r2\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "mov r1, ip\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BD724\n\t"
                ".Lb20_080BD742:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r1, r8\n\t"
                "subs r2, r2, r1\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, sl\n\t"
                "bne .Lb20_080BD710\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD754: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BD758:\n\t"
                "movs r0, #1\n\t"
                "ands r3, r0\n\t"
                "cmp r3, #0\n\t"
                "beq .Lb20_080BD804\n\t"
                "ldr r2, [sp, #8]\n\t"
                "cmp r2, #2\n\t"
                "bne .Lb20_080BD804\n\t"
                "mov r3, r9\n\t"
                "mov r0, r8\n\t"
                "subs r3, r3, r0\n\t"
                "mov r9, r3\n\t"
                "cmp r3, #0\n\t"
                "ble .Lb20_080BD804\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "add r0, r8\n\t"
                "adds r3, r0, #0\n\t"
                "subs r3, #0x20\n\t"
                "cmp r3, #0\n\t"
                "ble .Lb20_080BD804\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "muls r0, r7, r0\n\t"
                "lsls r0, r0, #1\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "lsls r0, r0, #1\n\t"
                "adds r2, r1, r0\n\t"
                "mov r1, r9\n\t"
                "lsls r1, r1, #1\n\t"
                "mov r9, r1\n\t"
                "lsls r3, r3, #1\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BD7FC\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BD7A6\n\t"
                "bl .Lb20_080BDF9E\n\t"
                ".Lb20_080BD7A6:\n\t"
                "ldr r1, .Lb20_080BD800\n\t"
                "mov r0, r9\n\t"
                "asrs r0, r0, #1\n\t"
                "mov r8, r0\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #0x18\n\t"
                "mov r7, r8\n\t"
                "orrs r7, r0\n\t"
                "mov r8, r7\n\t"
                "asrs r3, r3, #1\n\t"
                "mov ip, r3\n\t"
                "orrs r3, r0\n\t"
                "mov ip, r3\n\t"
                ".Lb20_080BD7C0:\n\t"
                "str r2, [r1]\n\t"
                "str r4, [r1, #4]\n\t"
                "mov r7, r8\n\t"
                "str r7, [r1, #8]\n\t"
                "ldr r0, [r1, #8]\n\t"
                "mov r3, r9\n\t"
                "adds r0, r2, r3\n\t"
                "str r0, [r1]\n\t"
                "ldr r7, [sp, #4]\n\t"
                "adds r0, r4, r7\n\t"
                "str r0, [r1, #4]\n\t"
                "mov r0, ip\n\t"
                "str r0, [r1, #8]\n\t"
                "ldr r0, [r1, #8]\n\t"
                "ldr r3, [sp, #0xc]\n\t"
                "adds r4, r4, r3\n\t"
                "ldr r0, [sp]\n\t"
                "ldr r3, [sp, #8]\n\t"
                "adds r7, r0, #0\n\t"
                "muls r7, r3, r7\n\t"
                "mov sl, r7\n\t"
                "add r2, sl\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BD7FC\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BD7C0\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD7FC: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BD800: .4byte 0x040000D4\n\t"
                ".Lb20_080BD804:\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r1, [sp, #8]\n\t"
                "muls r0, r1, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BD860\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BD826\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BD826:\n\t"
                "ldr r1, .Lb20_080BD864\n\t"
                "movs r7, #0x80\n\t"
                "lsls r7, r7, #0x18\n\t"
                "mov r8, r7\n\t"
                "mov r9, r3\n\t"
                "ldr r0, [sp]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "adds r3, r0, #0\n\t"
                "muls r3, r7, r3\n\t"
                ".Lb20_080BD838:\n\t"
                "str r2, [r1]\n\t"
                "str r4, [r1, #4]\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "muls r0, r7, r0\n\t"
                "asrs r0, r0, #1\n\t"
                "mov r7, r8\n\t"
                "orrs r0, r7\n\t"
                "str r0, [r1, #8]\n\t"
                "ldr r0, [r1, #8]\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r4, r4, r0\n\t"
                "adds r2, r2, r3\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, r9\n\t"
                "bne .Lb20_080BD838\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD860: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BD864: .4byte 0x040000D4\n\t"
                ".Lb20_080BD868:\n\t"
                "ldrh r1, [r6, #0x1e]\n\t"
                "str r1, [sp, #0x10]\n\t"
                "ldrh r2, [r6, #0x20]\n\t"
                "str r2, [sp, #0x14]\n\t"
                "movs r3, #0\n\t"
                "mov sl, r3\n\t"
                "ldrh r4, [r6, #0x26]\n\t"
                "cmp sl, r4\n\t"
                "blt .Lb20_080BD87C\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BD87C:\n\t"
                "ldr r4, [sp, #0x10]\n\t"
                "add r4, sl\n\t"
                "ldrh r1, [r6, #0x14]\n\t"
                "adds r0, r4, #0\n\t"
                "bl Div\n\t"
                "str r0, [sp, #0x18]\n\t"
                "ldrh r1, [r6, #0x14]\n\t"
                "adds r7, r0, #0\n\t"
                "adds r0, r7, #0\n\t"
                "muls r0, r1, r0\n\t"
                "subs r4, r4, r0\n\t"
                "str r4, [sp, #0x1c]\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "mov r8, r0\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "mov r2, sl\n\t"
                "subs r0, r0, r2\n\t"
                "subs r1, r1, r4\n\t"
                "cmp r1, r0\n\t"
                "ble .Lb20_080BD8A8\n\t"
                "adds r1, r0, #0\n\t"
                ".Lb20_080BD8A8:\n\t"
                "ldr r4, [sp, #8]\n\t"
                "adds r3, r1, #0\n\t"
                "muls r3, r4, r3\n\t"
                "str r3, [sp, #0x20]\n\t"
                "movs r7, #0\n\t"
                "mov r9, r7\n\t"
                "add r1, sl\n\t"
                "str r1, [sp, #0x38]\n\t"
                "cmp r9, r8\n\t"
                "bge .Lb20_080BD968\n\t"
                ".Lb20_080BD8BC:\n\t"
                "ldr r4, [sp, #0x14]\n\t"
                "add r4, r9\n\t"
                "ldrh r1, [r6, #0x16]\n\t"
                "adds r0, r4, #0\n\t"
                "bl Div\n\t"
                "ldrh r3, [r6, #0x16]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r3, r1\n\t"
                "subs r4, r4, r1\n\t"
                "subs r5, r3, r4\n\t"
                "ldrh r1, [r6, #0x3c]\n\t"
                "lsls r1, r1, #1\n\t"
                "muls r1, r0, r1\n\t"
                "ldr r0, [sp, #0x18]\n\t"
                "lsls r2, r0, #1\n\t"
                "ldr r0, [r6, #0x38]\n\t"
                "adds r0, r0, r1\n\t"
                "adds r0, r0, r2\n\t"
                "ldrh r0, [r0]\n\t"
                "ldrh r2, [r6, #0x14]\n\t"
                "muls r0, r2, r0\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r3, r1\n\t"
                "adds r0, r4, #0\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [sp, #0x1c]\n\t"
                "adds r0, r0, r2\n\t"
                "adds r1, r1, r0\n\t"
                "ldr r3, [sp, #8]\n\t"
                "muls r1, r3, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r0, r0, r1\n\t"
                "str r0, [sp, #0x40]\n\t"
                "ldrh r1, [r6, #0x24]\n\t"
                "ldr r0, [r6, #0xc]\n\t"
                "adds r0, r0, r1\n\t"
                "ldr r4, [sp, #0xc]\n\t"
                "mov r1, r9\n\t"
                "muls r1, r4, r1\n\t"
                "adds r0, r0, r1\n\t"
                "ldrh r7, [r6, #0x22]\n\t"
                "adds r0, r0, r7\n\t"
                "mov r1, sl\n\t"
                "muls r1, r3, r1\n\t"
                "adds r3, r0, r1\n\t"
                "add r9, r5\n\t"
                "cmp r5, r8\n\t"
                "ble .Lb20_080BD920\n\t"
                "mov r5, r8\n\t"
                ".Lb20_080BD920:\n\t"
                "mov r0, r8\n\t"
                "subs r0, r0, r5\n\t"
                "mov r8, r0\n\t"
                "adds r0, r5, #0\n\t"
                "subs r5, #1\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BD962\n\t"
                "ldr r2, .Lb20_080BD974\n\t"
                "ldr r1, [sp, #0x20]\n\t"
                "lsrs r0, r1, #0x1f\n\t"
                "adds r0, r1, r0\n\t"
                "asrs r1, r0, #1\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #0x18\n\t"
                "orrs r1, r0\n\t"
                "ldr r7, [sp]\n\t"
                "ldr r0, [sp, #8]\n\t"
                "adds r4, r7, #0\n\t"
                "muls r4, r0, r4\n\t"
                "mov ip, r4\n\t"
                ".Lb20_080BD948:\n\t"
                "ldr r4, [sp, #0x40]\n\t"
                "str r4, [r2]\n\t"
                "str r3, [r2, #4]\n\t"
                "str r1, [r2, #8]\n\t"
                "ldr r0, [r2, #8]\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "adds r3, r3, r7\n\t"
                "add r4, ip\n\t"
                "str r4, [sp, #0x40]\n\t"
                "adds r0, r5, #0\n\t"
                "subs r5, #1\n\t"
                "cmp r0, #0\n\t"
                "bne .Lb20_080BD948\n\t"
                ".Lb20_080BD962:\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "cmp r9, r0\n\t"
                "blt .Lb20_080BD8BC\n\t"
                ".Lb20_080BD968:\n\t"
                "ldr r1, [sp, #0x38]\n\t"
                "mov sl, r1\n\t"
                "ldrh r2, [r6, #0x26]\n\t"
                "cmp sl, r2\n\t"
                "blt .Lb20_080BD87C\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BD974: .4byte 0x040000D4\n\t"
                ".Lb20_080BD978:\n\t"
                "movs r0, #0x40\n\t"
                "ands r0, r2\n\t"
                "ldrh r3, [r6, #0x30]\n\t"
                "ldr r1, .Lb20_080BDA48\n\t"
                "mov r9, r1\n\t"
                "lsls r4, r4, #2\n\t"
                "mov r8, r4\n\t"
                "cmp r0, #0\n\t"
                "bne .Lb20_080BD9C4\n\t"
                "adds r2, r7, #0\n\t"
                "lsls r0, r7, #3\n\t"
                "ldrh r4, [r6, #0x16]\n\t"
                "ldrh r5, [r6, #0x32]\n\t"
                "cmp r3, r0\n\t"
                "blt .Lb20_080BD9A8\n\t"
                ".Lb20_080BD996:\n\t"
                "lsls r1, r2, #3\n\t"
                "ldrh r0, [r6, #0x30]\n\t"
                "subs r0, r0, r1\n\t"
                "strh r0, [r6, #0x30]\n\t"
                "ldrh r1, [r6, #0x30]\n\t"
                "adds r2, r7, #0\n\t"
                "lsls r0, r7, #3\n\t"
                "cmp r1, r0\n\t"
                "bge .Lb20_080BD996\n\t"
                ".Lb20_080BD9A8:\n\t"
                "adds r2, r4, #0\n\t"
                "lsls r0, r2, #3\n\t"
                "ldrh r3, [r6, #0x30]\n\t"
                "cmp r5, r0\n\t"
                "blt .Lb20_080BD9C4\n\t"
                ".Lb20_080BD9B2:\n\t"
                "lsls r1, r2, #3\n\t"
                "ldrh r0, [r6, #0x32]\n\t"
                "subs r0, r0, r1\n\t"
                "strh r0, [r6, #0x32]\n\t"
                "ldrh r1, [r6, #0x32]\n\t"
                "adds r2, r4, #0\n\t"
                "lsls r0, r2, #3\n\t"
                "cmp r1, r0\n\t"
                "bge .Lb20_080BD9B2\n\t"
                ".Lb20_080BD9C4:\n\t"
                "mov r0, r8\n\t"
                "add r0, r9\n\t"
                "movs r2, #7\n\t"
                "ands r3, r2\n\t"
                "strh r3, [r0]\n\t"
                "mov r1, r9\n\t"
                "adds r1, #2\n\t"
                "add r1, r8\n\t"
                "ldrh r0, [r6, #0x32]\n\t"
                "ands r0, r2\n\t"
                "strh r0, [r1]\n\t"
                "ldrh r0, [r6, #0x34]\n\t"
                "ldrh r4, [r6, #0x30]\n\t"
                "lsrs r2, r4, #3\n\t"
                "lsrs r0, r0, #3\n\t"
                "cmp r0, r2\n\t"
                "bne .Lb20_080BD9F4\n\t"
                "ldrh r1, [r6, #0x36]\n\t"
                "ldrh r0, [r6, #0x32]\n\t"
                "lsrs r1, r1, #3\n\t"
                "lsrs r0, r0, #3\n\t"
                "cmp r1, r0\n\t"
                "bne .Lb20_080BD9F4\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BD9F4:\n\t"
                "ldrh r1, [r6, #0x2e]\n\t"
                "movs r0, #0x40\n\t"
                "ands r0, r1\n\t"
                "adds r3, r1, #0\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDA02\n\t"
                "b .Lb20_080BDE84\n\t"
                ".Lb20_080BDA02:\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "adds r0, r0, r2\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "str r0, [sp, #0x10]\n\t"
                "ldrh r0, [r6, #0x32]\n\t"
                "lsrs r0, r0, #3\n\t"
                "ldrh r2, [r6, #0x20]\n\t"
                "adds r0, r0, r2\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "str r0, [sp, #0x14]\n\t"
                "ldrh r0, [r6, #0x24]\n\t"
                "ldr r4, [sp, #0xc]\n\t"
                "muls r0, r4, r0\n\t"
                "ldr r1, [r6, #0xc]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x22]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "muls r0, r7, r0\n\t"
                "adds r4, r1, r0\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "ldr r1, [sp, #0x10]\n\t"
                "adds r2, r1, r0\n\t"
                "adds r1, r2, #1\n\t"
                "ldrh r7, [r6, #0x14]\n\t"
                "mov r9, r0\n\t"
                "cmp r1, r7\n\t"
                "ble .Lb20_080BDA4C\n\t"
                "subs r0, r7, #1\n\t"
                "subs r0, r2, r0\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "mov r8, r0\n\t"
                "b .Lb20_080BDA50\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDA48: .4byte gBgScrollRegs\n\t"
                ".Lb20_080BDA4C:\n\t"
                "movs r2, #0\n\t"
                "mov r8, r2\n\t"
                ".Lb20_080BDA50:\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "adds r0, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "movs r1, #0x80\n\t"
                "lsls r1, r1, #1\n\t"
                "adds r0, r1, #0\n\t"
                "ands r0, r3\n\t"
                "cmp r0, #0\n\t"
                "bne .Lb20_080BDA66\n\t"
                "b .Lb20_080BDB6C\n\t"
                ".Lb20_080BDA66:\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r3\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDAF0\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "adds r0, r0, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "add r0, r9\n\t"
                "subs r0, #1\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "mov r3, r8\n\t"
                "lsls r3, r3, #0x10\n\t"
                "mov sl, r3\n\t"
                "ldr r7, .Lb20_080BDAEC\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BDA9C\n\t"
                "b .Lb20_080BDC66\n\t"
                ".Lb20_080BDA9C:\n\t"
                "ldr r1, [sp]\n\t"
                "ldr r3, [sp, #8]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r3, r0\n\t"
                "mov r8, r0\n\t"
                "mov ip, r7\n\t"
                ".Lb20_080BDAA8:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BDADA\n\t"
                "movs r0, #0xc0\n\t"
                "lsls r0, r0, #4\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDABC:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "str r1, [sp, #0x3c]\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "ldr r1, [sp, #0x3c]\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BDABC\n\t"
                ".Lb20_080BDADA:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r1, r8\n\t"
                "subs r2, r2, r1\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, ip\n\t"
                "bne .Lb20_080BDAA8\n\t"
                "b .Lb20_080BDC66\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDAEC: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDAF0:\n\t"
                "ldrh r0, [r6, #0x20]\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x1e]\n\t"
                "add r0, r9\n\t"
                "subs r0, #1\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "mov r3, r8\n\t"
                "lsls r3, r3, #0x10\n\t"
                "mov sl, r3\n\t"
                "ldr r7, .Lb20_080BDB68\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BDB1A\n\t"
                "b .Lb20_080BDC66\n\t"
                ".Lb20_080BDB1A:\n\t"
                "ldr r1, [sp]\n\t"
                "ldr r3, [sp, #8]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r3, r0\n\t"
                "mov r8, r0\n\t"
                "mov ip, r7\n\t"
                ".Lb20_080BDB26:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BDB58\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #3\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDB3A:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "str r1, [sp, #0x3c]\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "ldr r1, [sp, #0x3c]\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BDB3A\n\t"
                ".Lb20_080BDB58:\n\t"
                "adds r4, r5, #0\n\t"
                "add r2, r8\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, ip\n\t"
                "bne .Lb20_080BDB26\n\t"
                "b .Lb20_080BDC66\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDB68: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDB6C:\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r3\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDBF4\n\t"
                "ldr r1, [sp, #0x14]\n\t"
                "adds r0, r1, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r2, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r0, r0, r1\n\t"
                "ldr r3, [sp, #0x10]\n\t"
                "adds r1, r3, #0\n\t"
                "muls r1, r2, r1\n\t"
                "adds r2, r0, r1\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "mov r7, r8\n\t"
                "lsls r7, r7, #0x10\n\t"
                "mov sl, r7\n\t"
                "ldr r0, .Lb20_080BDBF0\n\t"
                "cmp r5, r0\n\t"
                "beq .Lb20_080BDC66\n\t"
                "ldr r3, [sp]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "adds r1, r3, #0\n\t"
                "muls r1, r7, r1\n\t"
                "mov r8, r1\n\t"
                "mov ip, r0\n\t"
                ".Lb20_080BDBAC:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BDBDE\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #4\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDBC0:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "str r1, [sp, #0x3c]\n\t"
                "adds r0, r0, r2\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "ldr r1, [sp, #0x3c]\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BDBC0\n\t"
                ".Lb20_080BDBDE:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r1, r8\n\t"
                "subs r2, r2, r1\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, ip\n\t"
                "bne .Lb20_080BDBAC\n\t"
                "b .Lb20_080BDC66\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDBF0: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDBF4:\n\t"
                "ldr r2, [sp, #0x14]\n\t"
                "adds r0, r2, #0\n\t"
                "muls r0, r7, r0\n\t"
                "ldr r3, [sp, #8]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r3, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r0, r0, r1\n\t"
                "ldr r7, [sp, #0x10]\n\t"
                "adds r1, r7, #0\n\t"
                "muls r1, r3, r1\n\t"
                "adds r2, r0, r1\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "mov r0, r8\n\t"
                "lsls r0, r0, #0x10\n\t"
                "mov sl, r0\n\t"
                "ldr r1, .Lb20_080BDD1C\n\t"
                "cmp r5, r1\n\t"
                "beq .Lb20_080BDC66\n\t"
                "ldr r3, .Lb20_080BDD20\n\t"
                "asrs r0, r0, #0x10\n\t"
                "subs r0, #1\n\t"
                "mov r8, r0\n\t"
                "mov ip, r1\n\t"
                "movs r7, #0x80\n\t"
                "lsls r7, r7, #0x18\n\t"
                "mov r9, r7\n\t"
                "ldr r1, [sp]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r7, r0\n\t"
                "str r0, [sp, #0x40]\n\t"
                ".Lb20_080BDC38:\n\t"
                "str r2, [r3]\n\t"
                "str r4, [r3, #4]\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "mov r1, r8\n\t"
                "subs r0, r0, r1\n\t"
                "ldr r7, [sp, #8]\n\t"
                "muls r0, r7, r0\n\t"
                "lsrs r1, r0, #0x1f\n\t"
                "adds r0, r0, r1\n\t"
                "asrs r0, r0, #1\n\t"
                "mov r1, r9\n\t"
                "orrs r0, r1\n\t"
                "str r0, [r3, #8]\n\t"
                "ldr r0, [r3, #8]\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "adds r4, r4, r7\n\t"
                "ldr r0, [sp, #0x40]\n\t"
                "adds r2, r2, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, ip\n\t"
                "bne .Lb20_080BDC38\n\t"
                ".Lb20_080BDC66:\n\t"
                "mov r1, sl\n\t"
                "asrs r7, r1, #0x10\n\t"
                "cmp r7, #0\n\t"
                "bne .Lb20_080BDC70\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BDC70:\n\t"
                "ldrh r0, [r6, #0x24]\n\t"
                "ldr r2, [sp, #0xc]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r1, [r6, #0xc]\n\t"
                "adds r1, r1, r0\n\t"
                "ldrh r0, [r6, #0x22]\n\t"
                "ldrh r2, [r6, #0x14]\n\t"
                "adds r0, r0, r2\n\t"
                "ldr r3, [sp, #0x10]\n\t"
                "subs r0, r0, r3\n\t"
                "ldr r4, [sp, #8]\n\t"
                "muls r0, r4, r0\n\t"
                "adds r4, r1, r0\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "adds r0, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldrh r1, [r6, #0x2e]\n\t"
                "movs r3, #0x80\n\t"
                "lsls r3, r3, #1\n\t"
                "adds r0, r3, #0\n\t"
                "ands r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDD98\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDD24\n\t"
                "ldr r1, [sp, #0x14]\n\t"
                "adds r0, r1, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "subs r0, r7, #1\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BDD1C\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BDCCC\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BDCCC:\n\t"
                "ldr r0, [sp]\n\t"
                "ldr r1, [sp, #8]\n\t"
                "adds r7, r0, #0\n\t"
                "muls r7, r1, r7\n\t"
                "mov r8, r7\n\t"
                "mov sl, r3\n\t"
                ".Lb20_080BDCD8:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BDD0A\n\t"
                "movs r0, #0xc0\n\t"
                "lsls r0, r0, #4\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDCEC:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "mov ip, r1\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "mov r1, ip\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BDCEC\n\t"
                ".Lb20_080BDD0A:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r1, r8\n\t"
                "subs r2, r2, r1\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, sl\n\t"
                "bne .Lb20_080BDCD8\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDD1C: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDD20: .4byte 0x040000D4\n\t"
                ".Lb20_080BDD24:\n\t"
                "ldr r3, [sp, #0x14]\n\t"
                "adds r0, r3, #0\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r1, [sp, #8]\n\t"
                "muls r0, r1, r0\n\t"
                "ldr r1, [r6, #0x10]\n\t"
                "adds r1, r1, r0\n\t"
                "subs r0, r7, #1\n\t"
                "ldr r2, [sp, #8]\n\t"
                "muls r0, r2, r0\n\t"
                "adds r2, r1, r0\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BDD94\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BDD48\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BDD48:\n\t"
                "ldr r0, [sp]\n\t"
                "ldr r1, [sp, #8]\n\t"
                "adds r7, r0, #0\n\t"
                "muls r7, r1, r7\n\t"
                "mov r8, r7\n\t"
                "mov sl, r3\n\t"
                ".Lb20_080BDD54:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "ldrh r1, [r6, #0x26]\n\t"
                "cmp r3, r1\n\t"
                "bhs .Lb20_080BDD86\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #3\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDD68:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "mov ip, r1\n\t"
                "subs r0, r2, r0\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "mov r1, ip\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "cmp r3, r0\n\t"
                "blo .Lb20_080BDD68\n\t"
                ".Lb20_080BDD86:\n\t"
                "adds r4, r5, #0\n\t"
                "add r2, r8\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "cmp r5, sl\n\t"
                "bne .Lb20_080BDD54\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDD94: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDD98:\n\t"
                "movs r0, #0x80\n\t"
                "ands r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDE1C\n\t"
                "ldr r1, [sp, #0x14]\n\t"
                "adds r0, r1, r5\n\t"
                "subs r0, #1\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r2, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r2, r0, r1\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BDE18\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BDDC0\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BDDC0:\n\t"
                "mov r0, sl\n\t"
                "str r0, [sp, #0x30]\n\t"
                "mov sl, r7\n\t"
                "ldr r3, [sp]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "adds r1, r3, #0\n\t"
                "muls r1, r7, r1\n\t"
                "mov r8, r1\n\t"
                ".Lb20_080BDDD0:\n\t"
                "movs r3, #0\n\t"
                "subs r7, r5, #1\n\t"
                "ldr r0, [sp, #0xc]\n\t"
                "adds r5, r4, r0\n\t"
                "cmp r3, sl\n\t"
                "bge .Lb20_080BDE04\n\t"
                "movs r1, #0x80\n\t"
                "lsls r1, r1, #4\n\t"
                "mov r9, r1\n\t"
                "ldr r0, [sp, #0x30]\n\t"
                "asrs r0, r0, #0x10\n\t"
                "mov ip, r0\n\t"
                ".Lb20_080BDDE8:\n\t"
                "lsls r0, r3, #1\n\t"
                "adds r1, r0, r4\n\t"
                "str r1, [sp, #0x3c]\n\t"
                "adds r0, r0, r2\n\t"
                "ldrh r0, [r0]\n\t"
                "mov r1, r9\n\t"
                "eors r0, r1\n\t"
                "ldr r1, [sp, #0x3c]\n\t"
                "strh r0, [r1]\n\t"
                "adds r0, r3, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r3, r0, #0x10\n\t"
                "cmp r3, ip\n\t"
                "blt .Lb20_080BDDE8\n\t"
                ".Lb20_080BDE04:\n\t"
                "adds r4, r5, #0\n\t"
                "mov r3, r8\n\t"
                "subs r2, r2, r3\n\t"
                "lsls r0, r7, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BDE18\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BDDD0\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDE18: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDE1C:\n\t"
                "ldr r1, [sp, #0x14]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r2, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r2, r0, r1\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r3, .Lb20_080BDE7C\n\t"
                "cmp r5, r3\n\t"
                "bne .Lb20_080BDE3A\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".Lb20_080BDE3A:\n\t"
                "ldr r3, .Lb20_080BDE80\n\t"
                "ldr r1, [sp, #8]\n\t"
                "adds r0, r7, #0\n\t"
                "muls r0, r1, r0\n\t"
                "lsrs r1, r0, #0x1f\n\t"
                "adds r0, r0, r1\n\t"
                "asrs r0, r0, #1\n\t"
                "mov r8, r0\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #0x18\n\t"
                "mov r7, r8\n\t"
                "orrs r7, r0\n\t"
                "mov r8, r7\n\t"
                "ldr r1, [sp]\n\t"
                "ldr r7, [sp, #8]\n\t"
                "adds r0, r1, #0\n\t"
                "muls r0, r7, r0\n\t"
                "mov r9, r0\n\t"
                ".Lb20_080BDE5E:\n\t"
                "str r2, [r3]\n\t"
                "str r4, [r3, #4]\n\t"
                "mov r0, r8\n\t"
                "str r0, [r3, #8]\n\t"
                "ldr r0, [r3, #8]\n\t"
                "ldr r1, [sp, #0xc]\n\t"
                "adds r4, r4, r1\n\t"
                "add r2, r9\n\t"
                "subs r0, r5, #1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r5, r0, #0x10\n\t"
                "ldr r7, .Lb20_080BDE7C\n\t"
                "cmp r5, r7\n\t"
                "bne .Lb20_080BDE5E\n\t"
                "b .Lb20_080BDF9E\n\t"
                ".align 2, 0\n\t"
                ".Lb20_080BDE7C: .4byte 0x0000FFFF\n\t"
                ".Lb20_080BDE80: .4byte 0x040000D4\n\t"
                ".Lb20_080BDE84:\n\t"
                "lsrs r0, r4, #3\n\t"
                "ldrh r1, [r6, #0x1e]\n\t"
                "adds r0, r0, r1\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "str r0, [sp, #0x10]\n\t"
                "ldrh r0, [r6, #0x32]\n\t"
                "lsrs r0, r0, #3\n\t"
                "ldrh r2, [r6, #0x20]\n\t"
                "adds r0, r0, r2\n\t"
                "lsls r0, r0, #0x10\n\t"
                "lsrs r0, r0, #0x10\n\t"
                "str r0, [sp, #0x14]\n\t"
                "movs r3, #0\n\t"
                "mov sl, r3\n\t"
                "ldrh r4, [r6, #0x26]\n\t"
                "cmp sl, r4\n\t"
                "bge .Lb20_080BDF9E\n\t"
                ".Lb20_080BDEA8:\n\t"
                "ldr r4, [sp, #0x10]\n\t"
                "add r4, sl\n\t"
                "ldrh r1, [r6, #0x14]\n\t"
                "adds r0, r4, #0\n\t"
                "bl Div\n\t"
                "str r0, [sp, #0x24]\n\t"
                "ldrh r1, [r6, #0x14]\n\t"
                "adds r7, r0, #0\n\t"
                "adds r0, r7, #0\n\t"
                "muls r0, r1, r0\n\t"
                "subs r4, r4, r0\n\t"
                "str r4, [sp, #0x28]\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "mov r8, r0\n\t"
                "ldrh r0, [r6, #0x26]\n\t"
                "mov r2, sl\n\t"
                "subs r0, r0, r2\n\t"
                "subs r1, r1, r4\n\t"
                "cmp r1, r0\n\t"
                "ble .Lb20_080BDED4\n\t"
                "adds r1, r0, #0\n\t"
                ".Lb20_080BDED4:\n\t"
                "ldr r4, [sp, #8]\n\t"
                "adds r3, r1, #0\n\t"
                "muls r3, r4, r3\n\t"
                "str r3, [sp, #0x2c]\n\t"
                "movs r7, #0\n\t"
                "mov r9, r7\n\t"
                "add r1, sl\n\t"
                "str r1, [sp, #0x34]\n\t"
                "cmp r9, r8\n\t"
                "bge .Lb20_080BDF94\n\t"
                ".Lb20_080BDEE8:\n\t"
                "ldr r4, [sp, #0x14]\n\t"
                "add r4, r9\n\t"
                "ldrh r1, [r6, #0x16]\n\t"
                "adds r0, r4, #0\n\t"
                "bl Div\n\t"
                "ldrh r3, [r6, #0x16]\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r3, r1\n\t"
                "subs r4, r4, r1\n\t"
                "subs r5, r3, r4\n\t"
                "ldrh r1, [r6, #0x3c]\n\t"
                "lsls r1, r1, #1\n\t"
                "muls r1, r0, r1\n\t"
                "ldr r0, [sp, #0x24]\n\t"
                "lsls r2, r0, #1\n\t"
                "ldr r0, [r6, #0x38]\n\t"
                "adds r0, r0, r1\n\t"
                "adds r0, r0, r2\n\t"
                "ldrh r0, [r0]\n\t"
                "ldrh r2, [r6, #0x14]\n\t"
                "muls r0, r2, r0\n\t"
                "adds r1, r0, #0\n\t"
                "muls r1, r3, r1\n\t"
                "adds r0, r4, #0\n\t"
                "muls r0, r2, r0\n\t"
                "ldr r2, [sp, #0x28]\n\t"
                "adds r0, r0, r2\n\t"
                "adds r1, r1, r0\n\t"
                "ldr r3, [sp, #8]\n\t"
                "muls r1, r3, r1\n\t"
                "ldr r0, [r6, #0x10]\n\t"
                "adds r0, r0, r1\n\t"
                "str r0, [sp, #0x40]\n\t"
                "ldrh r1, [r6, #0x24]\n\t"
                "ldr r0, [r6, #0xc]\n\t"
                "adds r0, r0, r1\n\t"
                "ldr r4, [sp, #0xc]\n\t"
                "mov r1, r9\n\t"
                "muls r1, r4, r1\n\t"
                "adds r0, r0, r1\n\t"
                "ldrh r7, [r6, #0x22]\n\t"
                "adds r0, r0, r7\n\t"
                "mov r1, sl\n\t"
                "muls r1, r3, r1\n\t"
                "adds r3, r0, r1\n\t"
                "add r9, r5\n\t"
                "cmp r5, r8\n\t"
                "ble .Lb20_080BDF4C\n\t"
                "mov r5, r8\n\t"
                ".Lb20_080BDF4C:\n\t"
                "mov r0, r8\n\t"
                "subs r0, r0, r5\n\t"
                "mov r8, r0\n\t"
                "adds r0, r5, #0\n\t"
                "subs r5, #1\n\t"
                "cmp r0, #0\n\t"
                "beq .Lb20_080BDF8E\n\t"
            "\n\t.syntax divided"
            : : "r"(b_r0), "r"(bg), "l"(sp0_keep) : "r1", "r2", "r3", "r4", "r5", "r7", "r8", "r9", "r10", "r12", "lr", "memory"
        );
            }
        {
            register u32 dma_r2 asm("r2") = (u32)&REG_DMA3SAD;
            asm volatile(
                ".syntax unified\n\t"
                "ldr r1, [sp, #0x2c]\n\t"
                "lsrs r0, r1, #0x1f\n\t"
                "adds r0, r1, r0\n\t"
                "asrs r1, r0, #1\n\t"
                "movs r0, #0x80\n\t"
                "lsls r0, r0, #0x18\n\t"
                "orrs r1, r0\n\t"
                "ldr r7, [sp]\n\t"
                "ldr r0, [sp, #8]\n\t"
                "adds r4, r7, #0\n\t"
                "muls r4, r0, r4\n\t"
                "mov ip, r4\n\t"
                ".Lb20_080BDF74:\n\t"
                "ldr r4, [sp, #0x40]\n\t"
                "str r4, [r2]\n\t"
                "str r3, [r2, #4]\n\t"
                "str r1, [r2, #8]\n\t"
                "ldr r0, [r2, #8]\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "adds r3, r3, r7\n\t"
                "add r4, ip\n\t"
                "str r4, [sp, #0x40]\n\t"
                "adds r0, r5, #0\n\t"
                "subs r5, #1\n\t"
                "cmp r0, #0\n\t"
                "bne .Lb20_080BDF74\n\t"
                ".Lb20_080BDF8E:\n\t"
                "ldrh r0, [r6, #0x28]\n\t"
                "cmp r9, r0\n\t"
                "blt .Lb20_080BDEE8\n\t"
                ".Lb20_080BDF94:\n\t"
                "ldr r1, [sp, #0x34]\n\t"
                "mov sl, r1\n\t"
                "ldrh r2, [r6, #0x26]\n\t"
                "cmp sl, r2\n\t"
                "blt .Lb20_080BDEA8\n\t"
                ".Lb20_080BDF9E:\n\t"
                "\n\t.syntax divided"
                : : "r"(dma_r2), "r"(bg) : "r0", "r1", "r3", "r4", "r5", "r7", "r8", "r9", "r10", "r12", "lr", "memory"
            );
        }
        {
            register u32 vc asm("r0") = (u32)&REG_VCOUNT;
            asm("" : "+r"(vc));
            (void)*(vu16 *)vc;
        }
        bg->prevScrollX = bg->scrollX;
        bg->prevScrollY = bg->scrollY;
        cursor_r3 = &gBackgroundsCopyQueueCursor;
        index_r4 = &gBackgroundsCopyQueueIndex;
    loop_check:
        {
            register u32 c0 asm("r0") = *cursor_r3;
            register u32 iv asm("r7");
            asm("ldrb %0, [%1]" : "=l"(iv) : "l"(index_r4));
            asm("" : "+r"(c0));
            if (c0 != iv)
                goto loop_top;
        }
        }
    }
ret_true:
    return TRUE;
}
#else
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

#if (GAME <= GAME_SA2)
    // TODO: RENDERER #defines in SA3
#if (RENDERER == RENDERER_OPENGL)
    // TEMP
    Platform_ProcessBackgroundsCopyQueue();
    return TRUE;
#endif
#endif

    while (gBackgroundsCopyQueueCursor != gBackgroundsCopyQueueIndex) {
        Background *bg;

#if !PORTABLE
        // TODO: This #if should not be required.
        if (!(REG_DISPSTAT & DISPSTAT_VBLANK))
            return FALSE;
#endif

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
#if WIDESCREEN_HACK
            if (bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
#if PORTABLE
                if (Platform_IsExtendedStageMap(bg->layoutVram)) {
                    sp0C = EXTENDED_BG_MAP_TILES_W;
                } else
#endif
                if (gBgCntRegs[bgId] & BGCNT_TXT512x256) {
                    sp0C = 64;
                } else {
                    sp0C = 32;
                }
            } else {
                sp0C = 32;
            }
#else
            sp0C = 32;
#endif
            affine = (gBgCntRegs[bgId] >> 14);
            if ((affine == 1) || (affine == 3)) {
                // HACK: fixes the course select map
#if NON_MATCHING
#if PORTABLE
                if (!Platform_IsExtendedStageMap(bg->layoutVram)) {
                    sp0C = 64;
                }
#else
                sp0C = 64;
#endif
#endif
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

                            // _08002C9A
                            for (k = 0; k < bg->targetTilesX; k++) {
                                r7[k] = (*(r4Ptr - k) ^ TileMask_FlipXY);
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
                            for (k = 0; k < bg->targetTilesX; k++) {
                                r7[k] = (*(r4Ptr - k) ^ TileMask_FlipX);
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
                            sb = sp00 * bytesPerTileIndex;

                            for (i = 0; i < bg->targetTilesX; i++) {
                                r7[i] = r4Ptr[i] ^ 0x800;
                            }

                            r7 = CastPointer(r7, sp0C);

                            r4Ptr = (u16 *)(((u8 *)r4Ptr) - sb);
                        }
                    } else {
// _08002DD4
// HACK: with this block enabled, the map is unreadable off the screen
#ifndef NON_MATCHING
                        if ((affine & 1) && (bytesPerTileIndex == 2) && ((32 - bg->unk22) > 0)
                            && ((bg->targetTilesX + bg->unk22 - 32) > 0)) {
                            s32 vR2;
                            // __08002DF8
                            r4Ptr = (u16 *)(&bg->layout[bg->unk20 * sp00] + bg->unk1E);
                            sb = (32 - bg->unk22) * 2;
                            vR2 = (bg->targetTilesX + bg->unk22 - 32) * 2;

                            while (r5-- != 0) {
                                // _08002E1C
                                // r7 <- bytesPerTileIndex
                                DmaCopy16(3, r4Ptr, r7, sb);
                                DmaCopy16(3, CastPointer(r4Ptr, sb), CastPointer(r7, sp04), vR2);

                                r7 = CastPointer(r7, sp0C);
                                r4Ptr = CastPointer(r4Ptr, (sp00 * bytesPerTileIndex));
                            }

                        } else
#endif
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
                            while (r5-- != 0) {
                                // _08002EA4
                                DmaCopy16(3, r4Ptr, r7, (s32)(bg->targetTilesX * bytesPerTileIndex));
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
#ifndef NON_MATCHING
                        register const u16 *r1Ptr asm("r1");
                        register void *r2Ptr asm("r2");
                        register void *r0Ptr asm("r0");
#else
                        const u16 *r1Ptr;
                        void *r2Ptr;
                        void *r0Ptr;
#endif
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
#if PORTABLE
                        bool32 isExtMap = Platform_IsExtendedStageMap(bg->layoutVram);
                        s32 extIdx = (bg->layoutVram == (void *)gExtendedStageMaps[0]) ? 0 : 1;
                        s32 maxTilesX = (isExtMap && bg->targetTilesX > EXTENDED_BG_MAP_TILES_W) ? EXTENDED_BG_MAP_TILES_W : bg->targetTilesX;
                        s32 maxTilesY = (isExtMap && bg->targetTilesY > EXTENDED_BG_MAP_TILES_H) ? EXTENDED_BG_MAP_TILES_H : bg->targetTilesY;
#else
                        s32 maxTilesX = bg->targetTilesX;
                        s32 maxTilesY = bg->targetTilesY;
#endif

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

#if PORTABLE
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
#endif
                                {
                                s32 metatileIndex;
                                s32 otherVal;
                                const u16 *r1Ptr = CastPointer(CastPointer((void *)bg->metatileMap, (yPos * bg->mapWidth) * 2), sp24 << 1);
                                s32 mtIndex = *r1Ptr;
#if NON_MATCHING
                                // TEMP: Crash-Fix
                                // 1024: 2^10, max. metatile num
                                // the other 6 bits in a metatile index are used for tile flipping and the palette
                                if (mtIndex >= 1024) {
                                    mtIndex = 0;
                                }
#endif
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
#if PORTABLE
                                        if (isExtMap) {
                                            ptrdiff_t off = (u16 *)dmaDest - gExtendedStageMaps[extIdx];
                                            if (off >= 0
                                                && (size_t)off + (size_t)r1 <= (size_t)(EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H)) {
                                                memset(&gExtendedStageMapValid[extIdx][off], 1, (size_t)r1);
                                            }
                                        }
#endif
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
#endif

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
#ifndef NON_MATCHING
                register Background *_bg asm("r4");
                u8 *_tiles;
                asm("" : "=r"(_bg) : "0"(bg));
                _tiles = _bg->graphics.dest;
#else
                // TODO: Fake-match
                u8 *_tiles = bg->graphics.dest;
#endif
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
#if (ENGINE >= ENGINE_1 && ENGINE <= ENGINE_2)
    if (s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER)
        return ACMD_RESULT__ENDED;

    SPRITE_INIT_ANIM_IF_CHANGED(s);
#elif (ENGINE == ENGINE_3)
    SPRITE_INIT_ANIM_IF_CHANGED(s);

    if (s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER) {
        return ACMD_RESULT__ENDED;
    }
#endif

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
#ifndef NON_MATCHING
                register const ACmd *newScript asm("r1");
#else
                ACmd *newScript;
#endif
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

#if (ENGINE <= ENGINE_2)
        {
            s32 frame = ((ACmd_ShowFrame *)cmd)->index;
            if (frame != -1) {
                const SpriteTables *sprTables = gRefSpriteTables;

                s->dimensions = &sprTables->dimensions[s->anim][frame];
            } else {
                s->dimensions = (void *)-1;
            }
        }
#endif

#if (ENGINE == ENGINE_3)
        // TODO: These are in UpdateSpriteAnimation() in SA1|SA2, but not in SA3!?
        s->frameNum = ((ACmd_ShowFrame *)cmd)->index;
        s->frameFlags |= SPRITE_FLAG_MASK_26;
#endif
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
#ifdef BUG_FIX
            // Compilers *should* optimize the multiplication with a '<< 6', clearing the
            // high-bit. But if they don't, it could underflow.
            tileIndex &= ~0x80000000;
#endif
            tiles = &gRefSpriteTables->tiles_8bpp[tileIndex * TILE_SIZE_8BPP];
            size = cmd->numTilesToCopy * TILE_SIZE_8BPP;
        } else {
            tiles = &gRefSpriteTables->tiles_4bpp[tileIndex * TILE_SIZE_4BPP];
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
            CopyBgPaletteMasked(&gRefSpriteTables->palettes[paletteIndex * 16], (u8)((s->palId * 16) + (cmd->insertOffset & 0xFF)),
                                cmd->numColors);
        } else {
            DmaCopy16(3, &gRefSpriteTables->palettes[paletteIndex * 16], &gBgPalette[s->palId * 16 + cmd->insertOffset],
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

#ifndef NON_MATCHING // TODO: Fake-match
bool32 sa2__sub_80039E4(void)
{
    volatile OamData oam;
    volatile u32 sp8, sp12, sp16, sp20, sp24, sp28, sp32, sp36, sp40, sp44, sp48, sp52, sp56, sp60, sp64;
    u8 i;
    Sprite *s;
    register const SpriteOffset *dims asm("sl");

    asm("" : "=m"(oam));
    asm("" : "=m"(sp8), "=m"(sp12), "=m"(sp16), "=m"(sp20), "=m"(sp24), "=m"(sp28), "=m"(sp32), "=m"(sp36));
    sp40 = 5;
    asm("" : "=m"(sp44), "=m"(sp48), "=m"(sp52), "=m"(sp56), "=m"(sp60), "=m"(sp64));

#if !PORTABLE
    if (!(REG_DISPSTAT & DISPSTAT_VBLANK)) {
        return FALSE;
    }
#endif

    if (gBgSpritesCount != 0) {
        const SpriteTables * const *tables;
        i = 0;
        if (i < gBgSpritesCount) {
        { u32 frameNum;
        loop_top:
            {
                register u32 off_r0 asm("r0") = (u32)i << 2;
                register Sprite * const *base_r1 asm("r1") = gBgSprites;
                s = *(Sprite **)(off_r0 + (u32)base_r1);
            }
            sp12 = (u32)s;
            frameNum = s->frameNum;
            {
                register s32 neg1 asm("r0") = -1;
                register u32 next_i asm("r2") = i + 1;
                asm("" : "+r"(neg1));
                sp60 = next_i;
                if ((s32)frameNum == neg1) {
                    goto next_iter;
                }
            }
            asm("" :: "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i));
            asm("" :: "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i));
            asm("" :: "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i));
            asm("" :: "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i), "r"(i));
            if ((frameNum >> 28) == 0) {
                register const SpriteTables * const *t4 asm("r4") = &gRefSpriteTables;
                const SpriteTables *td = *t4;
                register Sprite *s5 asm("r5") = (Sprite *)sp12;
                register u32 anim2 asm("r2") = s5->anim;
                dims = &td->dimensions[anim2][frameNum];
                tables = t4;
                asm("" :: "r"(tables), "r"(anim2));
            } else {
                asm volatile(
                    "ldr r7, =gRefSpriteTables\n\t"
                    "ldr r0, [r7, #0]\n\t"
                    "ldr r1, [sp, #12]\n\t"
                    "ldrh r2, [r1, #12]\n\t"
                    "ldr r1, [r0, #4]\n\t"
                    "lsl r0, r2, #2\n\t"
                    "add r0, r0, r1\n\t"
                    "lsl r1, %2, #4\n\t"
                    "ldr r0, [r0, #0]\n\t"
                    "add r0, r0, r1\n\t"
                    "mov sl, r0"
                    : "=r"(dims), "=r"(tables) : "r"(frameNum) : "r0", "r1", "r2"
                );
            }
            asm volatile(
                "ldr r3, [sp, #12]\n\t"
                "ldr r0, [r3, #8]\n\t"
                "mov r1, #192\n\t"
                "lsl r1, r1, #9\n\t"
                "and r0, r1\n\t"
                "lsr r4, r0, #15\n\t"
                "lsl r0, r4, #1\n\t"
                "ldr r5, =gBgCntRegs\n\t"
                "add r0, r0, r5\n\t"
                "ldrh r3, [r0, #0]\n\t"
                "mov r0, #12\n\t"
                "and r0, r3\n\t"
                "lsl r0, r0, #12\n\t"
                "mov r1, #192\n\t"
                "lsl r1, r1, #19\n\t"
                "add r0, r0, r1\n\t"
                "str r0, [sp, #20]\n\t"
                "mov r0, #248\n\t"
                "lsl r0, r0, #5\n\t"
                "and r0, r3\n\t"
                "lsl r0, r0, #3\n\t"
                "add r0, r0, r1\n\t"
                "str r0, [sp, #24]\n\t"
                "mov r0, #128\n\t"
                "and r0, r3\n\t"
                "cmp r0, #0\n\t"
                "beq 3f\n\t"
                "mov r0, #6\n\t"
                "str r0, [sp, #40]\n"
                "3:\n\t"
                "cmp r4, #1\n\t"
                "bhi 4f\n\t"
                "b 10f\n"
                "4:\n\t"
                "ldr r0, =gDispCnt\n\t"
                "ldrh r1, [r0, #0]\n\t"
                "mov r0, #3\n\t"
                "and r0, r1\n\t"
                "cmp r0, #0\n\t"
                "bne 5f\n\t"
                "b 10f\n"
                "5:\n\t"
                "lsr r1, r3, #14\n\t"
                "mov r0, #128\n\t"
                "lsl r0, r0, #13\n\t"
                "lsl r0, r1\n\t"
                "lsr r0, r0, #16\n\t"
                "str r0, [sp, #16]\n\t"
                "ldr r0, [%1, #0]\n\t"
                "ldr r1, [r0, #8]\n\t"
                "lsl r0, r2, #2\n\t"
                "add r0, r0, r1\n\t"
                "ldr r0, [r0, #0]\n\t"
                "str r0, [sp, #28]\n\t"
                "mov r1, sl\n\t"
                "ldrh r0, [r1, #0]\n\t"
                "ldr r1, =0x00003FFF\n\t"
                "and r1, r0\n\t"
                "lsl r0, r1, #1\n\t"
                "add r0, r0, r1\n\t"
                "lsl r0, r0, #1\n\t"
                "ldr r2, [sp, #28]\n\t"
                "add r2, r2, r0\n\t"
                "str r2, [sp, #28]\n\t"
                "mov r3, #0\n\t"
                "str r3, [sp, #8]\n\t"
                "add %2, #1\n\t"
                "str %2, [sp, #60]\n\t"
                "mov r4, sl\n\t"
                "ldrh r4, [r4, #2]\n\t"
                "cmp r3, r4\n\t"
                "bcc 1f\n\t"
                "b 99f\n"
                "1:\n\t"
                : : "r"(dims), "r"(tables), "r"(i) : "r0", "r1", "r2", "r3", "r4", "r5", "memory"
            );
            asm volatile(
                "mov r9, sp\n\t"
                "ldr r5, [sp, #16]\n\t"
                "lsl r0, r5, #24\n\t"
                "lsr r0, r0, #24\n\t"
                "str r0, [sp, #48]\n"
                "6:\n\t"
                "ldr r1, =0x040000D4\n\t"
                "ldr r6, [sp, #28]\n\t"
                "str r6, [r1, #0]\n\t"
                "mov r7, sp\n\t"
                "str r7, [r1, #4]\n\t"
                "ldr r0, =0x80000003\n\t"
                "str r0, [r1, #8]\n\t"
                "ldr r0, [r1, #8]\n\t"
                "add r6, #6\n\t"
                "str r6, [sp, #28]\n\t"
                "mov r0, r9\n\t"
                "ldrh r3, [r0, #0]\n\t"
                "mov r1, #192\n\t"
                "lsl r1, r1, #8\n\t"
                "and r1, r3\n\t"
                "lsr r1, r1, #12\n\t"
                "ldrh r2, [r0, #2]\n\t"
                "mov r0, #192\n\t"
                "lsl r0, r0, #8\n\t"
                "and r0, r2\n\t"
                "lsr r0, r0, #14\n\t"
                "orr r1, r0\n\t"
                "lsl r1, r1, #1\n\t"
                "ldr r2, =gOamShapesSizes\n\t"
                "add r0, r1, r2\n\t"
                "ldrb r0, [r0, #0]\n\t"
                "lsr r0, r0, #3\n\t"
                "str r0, [sp, #32]\n\t"
                "ldr r4, =gOamShapesSizes + 1\n\t"
                "add r1, r1, r4\n\t"
                "ldrb r0, [r1, #0]\n\t"
                "lsr r0, r0, #3\n\t"
                "mov ip, r0\n\t"
                "mov r4, ip\n\t"
                "ldr r5, [sp, #12]\n\t"
                "mov r6, #18\n\t"
                "ldrsh r1, [r5, r6]\n\t"
                "mov r7, sl\n\t"
                "mov r2, #10\n\t"
                "ldrsh r0, [r7, r2]\n\t"
                "sub r5, r1, r0\n\t"
                "ldr r6, [sp, #12]\n\t"
                "mov r7, #16\n\t"
                "ldrsh r1, [r6, r7]\n\t"
                "mov r2, sl\n\t"
                "mov r6, #8\n\t"
                "ldrsh r0, [r2, r6]\n\t"
                "sub r1, r1, r0\n\t"
                "mov r8, r1\n\t"
                "mov r0, #16\n\t"
                "neg r0, r0\n\t"
                "mov r7, r8\n\t"
                "and r7, r0\n\t"
                "mov r8, r7\n\t"
                "mov r0, #255\n\t"
                "and r0, r3\n\t"
                "add r0, r5, r0\n\t"
                "asr r0, r0, #3\n\t"
                "ldr r1, [sp, #16]\n\t"
                "mul r0, r1\n\t"
                "ldr r2, [sp, #24]\n\t"
                "add r7, r2, r0\n\t"
                "ldr r3, [sp, #12]\n\t"
                "ldr r1, [r3, #0]\n\t"
                "ldr r5, [sp, #20]\n\t"
                "sub r1, r1, r5\n\t"
                "ldr r6, [sp, #40]\n\t"
                "lsr r1, r6\n\t"
                "mov r0, r9\n\t"
                "ldrh r2, [r0, #4]\n\t"
                "ldr r0, =0x000003FF\n\t"
                "and r0, r2\n\t"
                "add r5, r1, r0\n\t"
                "mov r1, #255\n\t"
                "and r5, r1\n\t"
                "sub r0, r4, #1\n\t"
                "lsl r0, r0, #24\n\t"
                "lsr r0, r0, #24\n\t"
                "mov ip, r0\n\t"
                "ldr r2, [sp, #8]\n\t"
                "add r2, #1\n\t"
                "str r2, [sp, #64]\n\t"
                "cmp r4, #0\n\t"
                "beq 9f\n"
                "ldr r3, [sp, #48]\n\t"
                "lsl r0, r3, #24\n\t"
                "asr r0, r0, #24\n\t"
                "str r0, [sp, #52]\n"
                "7:\n\t"
                "mov r4, r9\n\t"
                "ldrh r0, [r4, #2]\n\t"
                "ldr r1, =0x000001FF\n\t"
                "and r1, r0\n\t"
                "add r1, r8\n\t"
                "asr r1, r1, #3\n\t"
                "add r2, r7, r1\n\t"
                "ldr r0, [sp, #32]\n\t"
                "sub r0, #1\n\t"
                "lsl r0, r0, #24\n\t"
                "lsr r3, r0, #24\n\t"
                "mov r6, ip\n\t"
                "sub r6, #1\n\t"
                "ldr r0, [sp, #32]\n\t"
                "cmp r0, #0\n\t"
                "beq 8f\n\t"
                "mov r4, #1\n"
                "20:\n\t"
                "add r0, r2, #0\n\t"
                "and r0, r4\n\t"
                "cmp r0, #0\n\t"
                "bne 21f\n\t"
                "str r5, [sp, #36]\n\t"
                "b 22f\n\t"
                ".align 2, 0\n\t"
                ".ltorg\n"
                "21:\n\t"
                "lsl r0, r5, #8\n\t"
                "ldr r1, [sp, #36]\n\t"
                "orr r1, r0\n\t"
                "lsl r0, r1, #16\n\t"
                "lsr r0, r0, #16\n\t"
                "str r0, [sp, #36]\n\t"
                "strh r0, [r2, #0]\n"
                "22:\n\t"
                "add r0, r5, #1\n\t"
                "lsl r0, r0, #16\n\t"
                "lsr r5, r0, #16\n\t"
                "add r2, #1\n\t"
                "add r1, r3, #0\n\t"
                "sub r0, r1, #1\n\t"
                "lsl r0, r0, #24\n\t"
                "lsr r3, r0, #24\n\t"
                "cmp r1, #0\n\t"
                "bne 20b\n"
                "8:\n\t"
                "add r0, r2, #0\n\t"
                "mov r1, #1\n\t"
                "and r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq 23f\n\t"
                "ldrh r1, [r2, #0]\n\t"
                "mov r0, #255\n\t"
                "lsl r0, r0, #8\n\t"
                "and r0, r1\n\t"
                "ldr r3, [sp, #36]\n\t"
                "orr r0, r3\n\t"
                "strh r0, [r2, #0]\n"
                "23:\n\t"
                "ldr r4, [sp, #52]\n\t"
                "add r7, r7, r4\n\t"
                "mov r1, ip\n\t"
                "lsl r0, r6, #24\n\t"
                "lsr r0, r0, #24\n\t"
                "mov ip, r0\n\t"
                "cmp r1, #0\n\t"
                "bne 7b\n"
                "9:\n\t"
                "ldr r5, [sp, #64]\n\t"
                "lsl r0, r5, #24\n\t"
                "lsr r0, r0, #24\n\t"
                "str r0, [sp, #8]\n\t"
                "mov r6, sl\n\t"
                "ldrh r6, [r6, #2]\n\t"
                "cmp r0, r6\n\t"
                "bcs 98f\n\t"
                "b 6b\n"
                "98:\n\t"
                "b 99f\n"
                "10:\n\t"
                "mov r0, #0x20\n\t"
                "str r0, [sp, #0x10]\n\t"
                "lsl r0, r4, #1\n\t"
                "add r0, r0, r5\n\t"
                "ldrh r0, [r0]\n\t"
                "lsr r1, r0, #0xe\n\t"
                "sub r0, r1, #2\n\t"
                "lsl r0, r0, #0x18\n\t"
                "lsr r0, r0, #0x18\n\t"
                "cmp r0, #1\n\t"
                "bhi .L_inc_080BE93C\n\t"
                "mov r1, #0x40\n\t"
                "str r1, [sp, #0x10]\n\t"
                ".L_inc_080BE93C:\n\t"
                "ldr r0, [r7]\n\t"
                "ldr r1, [r0, #8]\n\t"
                "lsl r0, r2, #2\n\t"
                "add r0, r0, r1\n\t"
                "ldr r0, [r0]\n\t"
                "str r0, [sp, #0x1c]\n\t"
                "mov r2, sl\n\t"
                "ldrh r0, [r2]\n\t"
                "ldr r1, =0x00003FFF\n\t"
                "and r1, r0\n\t"
                "lsl r0, r1, #1\n\t"
                "add r0, r0, r1\n\t"
                "lsl r0, r0, #1\n\t"
                "ldr r3, [sp, #0x1c]\n\t"
                "add r3, r3, r0\n\t"
                "str r3, [sp, #0x1c]\n\t"
                "mov r4, #0\n\t"
                "str r4, [sp, #8]\n\t"
                "add r6, #1\n\t"
                "str r6, [sp, #0x3c]\n\t"
                "ldrh r5, [r2, #2]\n\t"
                "cmp r4, r5\n\t"
                "blo .L_inc_080BE96C\n\t"
                "b 99f\n\t"
                ".L_inc_080BE96C:\n\t"
                "mov r9, sp\n\t"
                ".L_inc_080BE96E:\n\t"
                "ldr r1, =0x040000D4\n\t"
                "ldr r6, [sp, #0x1c]\n\t"
                "str r6, [r1]\n\t"
                "mov r7, sp\n\t"
                "str r7, [r1, #4]\n\t"
                "ldr r0, =0x80000003\n\t"
                "str r0, [r1, #8]\n\t"
                "ldr r0, [r1, #8]\n\t"
                "add r6, #6\n\t"
                "str r6, [sp, #0x1c]\n\t"
                "mov r0, r9\n\t"
                "ldrh r2, [r0]\n\t"
                "mov r1, #0xc0\n\t"
                "lsl r1, r1, #8\n\t"
                "and r1, r2\n\t"
                "lsr r1, r1, #0xc\n\t"
                "ldrh r3, [r0, #2]\n\t"
                "mov r0, #0xc0\n\t"
                "lsl r0, r0, #8\n\t"
                "and r0, r3\n\t"
                "lsr r0, r0, #0xe\n\t"
                "orr r1, r0\n\t"
                "lsl r1, r1, #1\n\t"
                "ldr r4, =gOamShapesSizes\n\t"
                "add r0, r1, r4\n\t"
                "ldrb r0, [r0]\n\t"
                "lsr r0, r0, #3\n\t"
                "str r0, [sp, #0x20]\n\t"
                "ldr r5, =gOamShapesSizes+1\n\t"
                "add r1, r1, r5\n\t"
                "ldrb r0, [r1]\n\t"
                "lsr r0, r0, #3\n\t"
                "mov ip, r0\n\t"
                "ldr r4, =0x000001FF\n\t"
                "and r4, r3\n\t"
                "mov r6, #0xff\n\t"
                "and r6, r2\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "ldrb r0, [r7, #0x1f]\n\t"
                "lsl r0, r0, #0xc\n\t"
                "mov r1, r9\n\t"
                "ldrh r1, [r1, #4]\n\t"
                "add r0, r0, r1\n\t"
                "mov r2, r9\n\t"
                "strh r0, [r2, #4]\n\t"
                "ldr r1, [r7, #8]\n\t"
                "lsr r1, r1, #0xb\n\t"
                "mov r5, #1\n\t"
                "and r1, r5\n\t"
                "mov r7, sl\n\t"
                "ldrh r0, [r7]\n\t"
                "lsr r0, r0, #0xf\n\t"
                "cmp r1, r0\n\t"
                "beq .L_inc_080BEA32\n\t"
                "mov r1, #0x80\n\t"
                "lsl r1, r1, #6\n\t"
                "add r0, r1, #0\n\t"
                "eor r0, r3\n\t"
                "strh r0, [r2, #2]\n\t"
                "ldrh r1, [r7]\n\t"
                "mov r0, #0x80\n\t"
                "lsl r0, r0, #7\n\t"
                "and r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .L_inc_080BEA14\n\t"
                "ldr r2, [sp, #0xc]\n\t"
                "mov r3, #0x12\n\t"
                "ldrsh r0, [r2, r3]\n\t"
                "mov r5, #0xa\n\t"
                "ldrsh r1, [r7, r5]\n\t"
                "b .L_inc_080BEA24\n\t"
                ".align 2, 0\n\t"
                ".ltorg\n\t"
                ".L_inc_080BEA14:\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "mov r1, #0x12\n\t"
                "ldrsh r0, [r7, r1]\n\t"
                "mov r2, sl\n\t"
                "ldrh r1, [r2, #6]\n\t"
                "mov r3, #0xa\n\t"
                "ldrsh r2, [r2, r3]\n\t"
                "sub r1, r1, r2\n\t"
                ".L_inc_080BEA24:\n\t"
                "add r0, r0, r1\n\t"
                "add r5, r0, #0\n\t"
                "sub r5, #8\n\t"
                "lsl r0, r6, #0x10\n\t"
                "neg r0, r0\n\t"
                "lsr r6, r0, #0x10\n\t"
                "b .L_inc_080BEA40\n\t"
                ".L_inc_080BEA32:\n\t"
                "ldr r5, [sp, #0xc]\n\t"
                "mov r7, #0x12\n\t"
                "ldrsh r1, [r5, r7]\n\t"
                "mov r2, sl\n\t"
                "mov r3, #0xa\n\t"
                "ldrsh r0, [r2, r3]\n\t"
                "sub r5, r1, r0\n\t"
                ".L_inc_080BEA40:\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "ldr r1, [r7, #8]\n\t"
                "lsr r1, r1, #0xa\n\t"
                "mov r2, sl\n\t"
                "ldrh r0, [r2]\n\t"
                "lsr r0, r0, #0xe\n\t"
                "eor r0, r1\n\t"
                "mov r3, #1\n\t"
                "and r0, r3\n\t"
                "cmp r0, #0\n\t"
                "beq .L_inc_080BEA9C\n\t"
                "mov r7, r9\n\t"
                "ldrh r0, [r7, #2]\n\t"
                "mov r2, #0x80\n\t"
                "lsl r2, r2, #5\n\t"
                "add r1, r2, #0\n\t"
                "eor r0, r1\n\t"
                "strh r0, [r7, #2]\n\t"
                "mov r3, sl\n\t"
                "ldrh r1, [r3]\n\t"
                "mov r0, #0x80\n\t"
                "lsl r0, r0, #7\n\t"
                "and r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .L_inc_080BEA7E\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "mov r1, #0x10\n\t"
                "ldrsh r0, [r7, r1]\n\t"
                "mov r2, #8\n\t"
                "ldrsh r1, [r3, r2]\n\t"
                "b .L_inc_080BEA8E\n\t"
                ".L_inc_080BEA7E:\n\t"
                "ldr r3, [sp, #0xc]\n\t"
                "mov r7, #0x10\n\t"
                "ldrsh r0, [r3, r7]\n\t"
                "mov r2, sl\n\t"
                "ldrh r1, [r2, #4]\n\t"
                "mov r3, #8\n\t"
                "ldrsh r2, [r2, r3]\n\t"
                "sub r1, r1, r2\n\t"
                ".L_inc_080BEA8E:\n\t"
                "add r0, r0, r1\n\t"
                "sub r0, #8\n\t"
                "mov r8, r0\n\t"
                "lsl r0, r4, #0x10\n\t"
                "neg r0, r0\n\t"
                "lsr r4, r0, #0x10\n\t"
                "b .L_inc_080BEAAC\n\t"
                ".L_inc_080BEA9C:\n\t"
                "ldr r7, [sp, #0xc]\n\t"
                "mov r0, #0x10\n\t"
                "ldrsh r1, [r7, r0]\n\t"
                "mov r2, sl\n\t"
                "mov r3, #8\n\t"
                "ldrsh r0, [r2, r3]\n\t"
                "sub r1, r1, r0\n\t"
                "mov r8, r1\n\t"
                ".L_inc_080BEAAC:\n\t"
                "mov r0, #0x10\n\t"
                "neg r0, r0\n\t"
                "mov r7, r8\n\t"
                "and r7, r0\n\t"
                "mov r8, r7\n\t"
                "add r0, #8\n\t"
                "and r5, r0\n\t"
                "mov r0, r9\n\t"
                "ldrh r1, [r0, #2]\n\t"
                "mov r0, #0x80\n\t"
                "lsl r0, r0, #5\n\t"
                "and r0, r1\n\t"
                "mov r2, #2\n\t"
                "str r2, [sp, #0x2c]\n\t"
                "cmp r0, #0\n\t"
                "beq .L_inc_080BEAD0\n\t"
                "mov r3, #0xfe\n\t"
                "str r3, [sp, #0x2c]\n\t"
                ".L_inc_080BEAD0:\n\t"
                "mov r0, #0x80\n\t"
                "lsl r0, r0, #6\n\t"
                "and r0, r1\n\t"
                "cmp r0, #0\n\t"
                "beq .L_inc_080BEAE2\n\t"
                "ldr r7, [sp, #0x10]\n\t"
                "lsl r0, r7, #0x19\n\t"
                "neg r0, r0\n\t"
                "b .L_inc_080BEAE6\n\t"
                ".L_inc_080BEAE2:\n\t"
                "ldr r1, [sp, #0x10]\n\t"
                "lsl r0, r1, #0x19\n\t"
                ".L_inc_080BEAE6:\n\t"
                "lsr r0, r0, #0x18\n\t"
                "str r0, [sp, #0x30]\n\t"
                "lsl r0, r6, #0x10\n\t"
                "asr r0, r0, #0x10\n\t"
                "add r0, r5, r0\n\t"
                "asr r0, r0, #2\n\t"
                "ldr r2, [sp, #0x10]\n\t"
                "mul r0, r2, r0\n\t"
                "ldr r3, [sp, #0x18]\n\t"
                "add r7, r3, r0\n\t"
                "ldr r5, [sp, #0xc]\n\t"
                "ldr r1, [r5]\n\t"
                "ldr r6, [sp, #0x14]\n\t"
                "sub r1, r1, r6\n\t"
                "ldr r0, [sp, #0x28]\n\t"
                "lsr r1, r0\n\t"
                "mov r3, r9\n\t"
                "ldrh r2, [r3, #4]"
                : : : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r12", "memory"
            );
            {
                register u32 f3ff asm("r0") = 0xF3FF;
                asm volatile(
                "and %0, r2\n\t"
                "add r1, r1, r0\n\t"
                "ldrh r2, [r3, #2]\n\t"
                "mov r0, #0xc0\n\t"
                "lsl r0, r0, #6\n\t"
                "and r0, r2\n\t"
                "lsr r0, r0, #2\n\t"
                "add r1, r1, r0\n\t"
                "lsl r1, r1, #0x10\n\t"
                "lsr r5, r1, #0x10\n\t"
                "mov r1, ip\n\t"
                "sub r0, r1, #1\n\t"
                "lsl r0, r0, #0x18\n\t"
                "lsr r0, r0, #0x18\n\t"
                "mov ip, r0\n\t"
                "ldr r6, [sp, #8]\n\t"
                "add r6, #1\n\t"
                "str r6, [sp, #0x40]\n\t"
                "cmp r1, #0\n\t"
                "beq .L_inc_080BEB88\n\t"
                "lsl r0, r4, #0x10\n\t"
                "asr r0, r0, #0x10\n\t"
                "add r0, r8\n\t"
                "asr r0, r0, #2\n\t"
                "str r0, [sp, #0x38]\n\t"
                "ldr r1, [sp, #0x30]\n\t"
                "lsl r0, r1, #0x18\n\t"
                "asr r0, r0, #0x18\n\t"
                "mov r8, r0\n\t"
                ".L_inc_080BEB46:\n\t"
                "ldr r3, [sp, #0x38]\n\t"
                "add r2, r7, r3\n\t"
                "ldr r0, [sp, #0x20]\n\t"
                "sub r0, #1\n\t"
                "lsl r0, r0, #0x18\n\t"
                "lsr r3, r0, #0x18\n\t"
                "mov r6, ip\n\t"
                "sub r6, #1\n\t"
                "ldr r4, [sp, #0x20]\n\t"
                "cmp r4, #0\n\t"
                "beq .L_inc_080BEB7A\n\t"
                "ldr r1, [sp, #0x2c]\n\t"
                "lsl r0, r1, #0x18\n\t"
                "asr r4, r0, #0x18\n\t"
                ".L_inc_080BEB62:\n\t"
                "add r1, r5, #0\n\t"
                "add r0, r1, #1\n\t"
                "lsl r0, r0, #0x10\n\t"
                "lsr r5, r0, #0x10\n\t"
                "strh r1, [r2]\n\t"
                "add r2, r2, r4\n\t"
                "add r1, r3, #0\n\t"
                "sub r0, r1, #1\n\t"
                "lsl r0, r0, #0x18\n\t"
                "lsr r3, r0, #0x18\n\t"
                "cmp r1, #0\n\t"
                "bne .L_inc_080BEB62\n\t"
                ".L_inc_080BEB7A:\n\t"
                "add r7, r8\n\t"
                "mov r1, ip\n\t"
                "lsl r0, r6, #0x18\n\t"
                "lsr r0, r0, #0x18\n\t"
                "mov ip, r0\n\t"
                "cmp r1, #0\n\t"
                "bne .L_inc_080BEB46\n\t"
                ".L_inc_080BEB88:\n\t"
                "ldr r2, [sp, #0x40]\n\t"
                "lsl r0, r2, #0x18\n\t"
                "lsr r0, r0, #0x18\n\t"
                "str r0, [sp, #8]\n\t"
                "mov r3, sl\n\t"
                "ldrh r3, [r3, #2]\n\t"
                "cmp r0, r3\n\t"
                "bhs 99f\n\t"
                "b .L_inc_080BE96E\n\t"
                "99:"
                : : "r"(f3ff) : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r12", "memory"
            );
            }
        next_iter:
            {
                register u32 r4_i asm("r4") = sp60;
                register u32 lim asm("r5");
                i = r4_i;
                asm("" :: "r"(r4_i));
                asm("ldrb %0, [%0]" : "=l"(lim) : "0"(&gBgSpritesCount));
                if (i < lim) {
                    goto loop_top;
                }
            }
        }
        }
        {
            register u32 zero asm("r0") = 0;
            register vu8 *cnt asm("r6");
            asm("" : "+r"(zero));
            cnt = &gBgSpritesCount;
            *cnt = zero;
        }
    }

    return TRUE;
}
#else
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
#if PORTABLE
    s32 xStep;
    s32 yStep;
#else
    s8 xStep;
    s8 yStep;
#endif

#if !PORTABLE
    if (!(REG_DISPSTAT & DISPSTAT_VBLANK)) {
        return FALSE;
    }
#endif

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
#if PORTABLE
            {
                u32 screenBaseMask = ((bgId >= 2) && ((gDispCnt & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
                bgBase = (u8 *)VRAM + ((bgCnt & screenBaseMask) << 3);
            }
#else
            bgBase = (u8 *)VRAM + ((bgCnt & BGCNT_SCREENBASE_MASK) << 3);
#endif

            if (bgCnt & BGCNT_256COLOR) {
                tileShift = 6;
            }

            if ((bgId >= 2) && ((gDispCnt & 0x3) != DISPCNT_MODE_0)) {
                u16 affine = (bgCnt & BGCNT_AFF1024x1024) >> 14;
#if PORTABLE
                s32 rowStride;
#else
                u8 rowStride;
#endif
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

#if PORTABLE
                        while (rowTiles-- > 0) {
                            *dst++ = (u8)shrunkTileId;
                            shrunkTileId++;
                        }

                        rowPtr += rowStride;
#else
                        while (rowTiles-- > 0) {
                            if (!((uintptr_t)dst & 1)) {
                                halfwordBuf = shrunkTileId;
                            } else {
                                halfwordBuf |= (shrunkTileId << 8);
                                *(u16 *)dst = halfwordBuf;
                            }
                            shrunkTileId++;
                            dst++;
                        }

                        if ((uintptr_t)dst & 1) {
                            *(u16 *)dst = (*(u16 *)dst & 0xFF00) | halfwordBuf;
                        }

                        rowPtr += (s8)rowStride;
#endif
                    }
                }
            } else {
                bgStride = 32;
#if PORTABLE
                if ((gBgCntRegs[bgId] >> 14) & 1) {
                    bgStride = 64;
                }
#else
                if ((u8)((gBgCntRegs[bgId] >> 14) - 2) <= 1) {
                    bgStride = 64;
                }
#endif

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
#endif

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
#if PORTABLE
        {
            u32 screenBaseMask = ((bgIndex > 1) && ((gDispCnt & 3) != DISPCNT_MODE_0)) ? 0x1F00 : BGCNT_SCREENBASE_MASK;
            vramBase = vram + ((bgCnt & screenBaseMask) << 3);
        }
#else
        vramBase = vram + ((bgCnt & BGCNT_SCREENBASE_MASK) << 3);
#endif
        r4 = gBgSprites_Unknown2[bgIndex][1];
        sp08 = gBgSprites_Unknown2[bgIndex][0];

        if ((bgIndex > 1) && (gDispCnt & (DISPCNT_MODE_2 | DISPCNT_MODE_1 | DISPCNT_MODE_0))) {
            u16 bgSize;
            vramBase += sp08;
#ifndef NON_MATCHING // TODO: Fake-match
            {
                register u32 s asm("r2") = bgCnt >> 14;
                bgSize = (0x10 << s);
            }
#else
            bgSize = (0x10 << (bgCnt >> 14));
#endif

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

#ifndef NON_MATCHING // TODO: Fake-match
            {
                register u32 r asm("r0") = gBgCntRegs[bgIndex];
                register u32 s asm("r2") = r >> 14;
                register u32 d asm("r0") = (u8)(s - 2);
                if (d <= 1)
                    tileSize = 64;
            }

            asm(""
                ::"r"(tileSize),
                "r"(tileSize), "r"(tileSize), "r"(tileSize), "r"(tileSize), "r"(tileSize), "r"(tileSize), "r"(tileSize));
#else
#if PORTABLE
            if ((gBgCntRegs[bgIndex] >> 14) & 1)
                tileSize = 64;
#else
            if ((u8)((gBgCntRegs[bgIndex] >> 14) - 2) <= 1)
                tileSize = 64;
#endif
#endif

            if (gBgSprites_Unknown2[bgIndex][2] == 0xFF) {
                u16 v = gBgSprites_Unknown1[bgIndex];
                s32 stride = tileSize * 2;
                u8 *dest = vramBase + stride * r4;
                DmaFill16(3, v, dest, ((gBgSprites_Unknown2[bgIndex][3] - r4) * tileSize) << 1);
            } else {
                for (; r4 <= gBgSprites_Unknown2[bgIndex][3]; r4++) {
                    u16 v = gBgSprites_Unknown1[bgIndex];
#ifndef NON_MATCHING // TODO: Fake-match
                    u8 *dest = vramBase + r4 * (tileSize << 1);
#else
                    u8 *dest = vramBase + r4 * (tileSize * 2);
#endif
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
#ifndef NON_MATCHING
        vramLayout++;
        vramLayout--;
#endif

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

#ifdef BUG_FIX
    return 1; // I think this should be the correct behavior?
#else
    return (s32)cursor;
#endif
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

#if (GAME >= GAME_SA3)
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
#ifndef NON_MATCHING
                    vu32 *dmaRegs = (vu32 *)&REG_DMA3SAD;
                    u32 cnt = (dmaBytes / 2) | 0x80000000;
                    s32 srcStep = param5 * param3;

                    do {
                        dmaRegs[0] = (vu32)src;
                        dmaRegs[1] = (vu32)dst;
                        dmaRegs[2] = cnt;
                        dmaRegs[2];
                        dst += param4;
                        src += srcStep;
                    } while (spanY-- != 0);
#else
                    s32 srcStep = param5 * param3;
                    do {
                        DmaCopy16(3, src, dst, dmaBytes);
                        dst += param4;
                        src += srcStep;
                    } while (spanY-- != 0);
#endif
                }
            } while (x < bg->targetTilesY);
        }
        y = nextY;
    }
}
#endif
