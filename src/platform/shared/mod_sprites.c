#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "malloc_ewram.h"
#include "malloc_vram.h"
#include "sprite.h"
#include "animation_commands.h"
#include "constants/anim_commands.h"
#include "game/shared/stage/camera.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_audio.h"

extern const SpriteTables gSpriteTables;

/* ------------------------------------------------------------------ */
/* Extended sprite tables & per-slot refcounted memory                 */
/* ------------------------------------------------------------------ */

typedef struct {
    bool8 used;
    bool8 owned;
    bool8 pendingFree;
    bool8 sharesGeom;
    int ownerMod;
    int refCount;
    int tileSourceSlot;  /* >= 0 when sharing tileBuf from another slot (recolour) */
    int aliasSourceSlot; /* >= 0 when aliasing another slot via ModSprite_Alias */
    u64 key;
    ModSpriteInfo info;

    u8 *tileBuf;
    size_t tileBufBytes;
    u32 *frameTileOffsets;
    u16 frameTileOffsetCount;

    u16 **palettes;
    u16 *palCounts;
    u16 *palOffsets;
    int paletteCount;

    SpriteOffset *dims;
    size_t dimsBytes;
    u16 *oam;
    size_t oamBytes;

    const ACmd **scripts;
    s32 **ownedScripts;
    int ownedScriptCount;

    size_t trackedBytes;
} AnimSlot;

typedef struct {
    bool8 active;
    int ownerMod;
    int backingSlot; /* >= 0 if pointing into sSlots, -1 if aliasing another ROM anim */
    u16 variantCount;
} RomReplaceInfo;

static const ACmd **sAnimations[MOD_SPRITE_ANIM_END];
static const SpriteOffset *sDimensions[MOD_SPRITE_ANIM_END];
static const u16 *sOamData[MOD_SPRITE_ANIM_END];

static const ACmd **sOrigRomAnimations[MOD_SPRITE_ANIM_BASE];
static const SpriteOffset *sOrigRomDimensions[MOD_SPRITE_ANIM_BASE];
static const u16 *sOrigRomOamData[MOD_SPRITE_ANIM_BASE];
static RomReplaceInfo sRomReplaces[MOD_SPRITE_ANIM_BASE];

static AnimSlot sSlots[MOD_SPRITE_ANIM_COUNT];
static size_t sLiveBytes = 0;
static bool8 sTablesReady = FALSE;
static SpriteTables *sTables = NULL;

/* What an unassigned runtime anim id shows: nothing, for any frame number. */
static const s32 sEmptyScript[] = { ANIM_CMD__END, 0 };
static const ACmd *const sEmptyVariants[MOD_SPRITE_MAX_VARIANTS] = {
    [0 ... MOD_SPRITE_MAX_VARIANTS - 1] = (const ACmd *)sEmptyScript,
};
static const SpriteOffset sEmptyDimensions[MOD_SPRITE_MAX_FRAMES];
static const u16 sEmptyOam[3];

static void EnsureTables(void)
{
    if (sTablesReady) {
        return;
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_BASE; i++) {
        sOrigRomAnimations[i] = (const ACmd **)gSpriteTables.animations[i];
        sOrigRomDimensions[i] = gSpriteTables.dimensions[i];
        sOrigRomOamData[i] = gSpriteTables.oamData[i];
        sAnimations[i] = sOrigRomAnimations[i];
        sDimensions[i] = sOrigRomDimensions[i];
        sOamData[i] = sOrigRomOamData[i];
    }
    for (int i = MOD_SPRITE_ANIM_BASE; i < MOD_SPRITE_ANIM_END; i++) {
        sAnimations[i] = (const ACmd **)sEmptyVariants;
        sDimensions[i] = sEmptyDimensions;
        sOamData[i] = sEmptyOam;
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        sSlots[i].tileSourceSlot = -1;
        sSlots[i].aliasSourceSlot = -1;
    }

    SpriteTables init = {
        (const ACmd **const *)sAnimations, (const SpriteOffset *const *)sDimensions, (const u16 **const)sOamData, gSpriteTables.palettes,
        gSpriteTables.tiles_4bpp,          gSpriteTables.tiles_8bpp,                 gSpriteTables.unk18,
    };
    sTables = (SpriteTables *)malloc(sizeof(SpriteTables));
    memcpy(sTables, &init, sizeof(SpriteTables));
    sTablesReady = TRUE;
}

const SpriteTables *ModSprite_GetTables(void)
{
    EnsureTables();
    return sTables;
}

/* ------------------------------------------------------------------ */
/* Slot reference counting, DMA queue scrubbing & freeing              */
/* ------------------------------------------------------------------ */

static s32 EncodeTileIndex(int slotIdx, int frameIdx, u8 bpp)
{
    u32 raw = (u32)MOD_SPRITE_TILE_BASE | (((u32)slotIdx & 0x1FFFu) << 10) | ((u32)frameIdx & 0x3FFu);
    if (bpp == 8) {
        raw |= 0x80000000u;
    }
    return (s32)raw;
}

static s32 EncodePalId(int slotIdx, int localPalIdx)
{
    return (s32)(MOD_SPRITE_PAL_BASE | (((u32)slotIdx & 0x1FFFu) << 6) | ((u32)localPalIdx & 0x3Fu));
}

static void ScrubGraphicsQueueForRange(const u8 *buf, size_t bytes)
{
    if (buf == NULL || bytes == 0) {
        return;
    }
    const u8 *end = buf + bytes;
    for (u32 q = 0; q < ARRAY_COUNT(gVramGraphicsCopyQueue); q++) {
        const u8 *src = (const u8 *)gVramGraphicsCopyQueue[q].src;
        if (src != NULL && src >= buf && src < end) {
            gVramGraphicsCopyQueue[q].src = NULL;
            gVramGraphicsCopyQueue[q].size = 0;
        }
    }
}

static void FreeAnimSlot(int slotIdx);

static void AddSlotRef(int slotIdx)
{
    if (slotIdx >= 0 && slotIdx < MOD_SPRITE_ANIM_COUNT && sSlots[slotIdx].used) {
        sSlots[slotIdx].refCount++;
    }
}

static void ReleaseSlotRef(int slotIdx)
{
    if (slotIdx < 0 || slotIdx >= MOD_SPRITE_ANIM_COUNT || !sSlots[slotIdx].used) {
        return;
    }
    if (sSlots[slotIdx].refCount > 0) {
        sSlots[slotIdx].refCount--;
    }
    if (sSlots[slotIdx].pendingFree && sSlots[slotIdx].refCount == 0) {
        FreeAnimSlot(slotIdx);
    }
}

static void FreeAnimSlot(int slotIdx)
{
    if (slotIdx < 0 || slotIdx >= MOD_SPRITE_ANIM_COUNT) {
        return;
    }
    AnimSlot *slot = &sSlots[slotIdx];
    if (!slot->used) {
        return;
    }
    if (slot->refCount > 0) {
        slot->pendingFree = TRUE;
        return;
    }

    int animId = MOD_SPRITE_ANIM_BASE + slotIdx;
    sAnimations[animId] = (const ACmd **)sEmptyVariants;
    sDimensions[animId] = sEmptyDimensions;
    sOamData[animId] = sEmptyOam;

    if (slot->tileBuf != NULL) {
        ScrubGraphicsQueueForRange(slot->tileBuf, slot->tileBufBytes);
        free(slot->tileBuf);
    }
    free(slot->frameTileOffsets);
    if (slot->palettes != NULL) {
        for (int i = 0; i < slot->paletteCount; i++) {
            free(slot->palettes[i]);
        }
        free(slot->palettes);
    }
    free(slot->palCounts);
    free(slot->palOffsets);
    if (!slot->sharesGeom) {
        free(slot->dims);
        free(slot->oam);
    }
    if (slot->ownedScripts != NULL) {
        for (int i = 0; i < slot->ownedScriptCount; i++) {
            free(slot->ownedScripts[i]);
        }
        free(slot->ownedScripts);
    }
    free((void *)slot->scripts);

    if (sLiveBytes >= slot->trackedBytes) {
        sLiveBytes -= slot->trackedBytes;
    } else {
        sLiveBytes = 0;
    }

    int parentTile = slot->tileSourceSlot;
    int parentAlias = slot->aliasSourceSlot;
    memset(slot, 0, sizeof(*slot));
    slot->tileSourceSlot = -1;
    slot->aliasSourceSlot = -1;

    if (parentTile >= 0) {
        ReleaseSlotRef(parentTile);
    }
    if (parentAlias >= 0) {
        ReleaseSlotRef(parentAlias);
    }
}

static int AllocSlotIdx(void)
{
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (!sSlots[i].used && !sSlots[i].pendingFree) {
            return i;
        }
    }
    return -1;
}

const u8 *ModSprite_CustomTiles(s32 tileIndex)
{
    static const u8 sBlank4[TILE_SIZE_4BPP * 64];
    u32 u = (u32)tileIndex & 0x7FFFFFFFu;
    if (u < (u32)MOD_SPRITE_TILE_BASE) {
        return sBlank4;
    }
    u32 rel = u - (u32)MOD_SPRITE_TILE_BASE;
    int slotIdx = (int)((rel >> 10) & 0x1FFFu);
    u32 frameIdx = rel & 0x3FFu;
    if (slotIdx < 0 || slotIdx >= MOD_SPRITE_ANIM_COUNT || !sSlots[slotIdx].used) {
        return sBlank4;
    }
    const AnimSlot *slot = &sSlots[slotIdx];
    if (slot->tileSourceSlot >= 0 && slot->tileSourceSlot < MOD_SPRITE_ANIM_COUNT && sSlots[slot->tileSourceSlot].used) {
        slot = &sSlots[slot->tileSourceSlot];
    }
    if (slot->info.bpp != 4 || slot->tileBuf == NULL || frameIdx >= slot->frameTileOffsetCount) {
        return sBlank4;
    }
    size_t byteOff = (size_t)slot->frameTileOffsets[frameIdx] * TILE_SIZE_4BPP;
    if (byteOff >= slot->tileBufBytes) {
        return sBlank4;
    }
    return &slot->tileBuf[byteOff];
}

const u8 *ModSprite_CustomTiles8bpp(s32 tileIndex)
{
    static const u8 sBlank8[TILE_SIZE_8BPP * 64];
    u32 u = (u32)tileIndex & 0x7FFFFFFFu;
    if (u < (u32)MOD_SPRITE_TILE_BASE) {
        return sBlank8;
    }
    u32 rel = u - (u32)MOD_SPRITE_TILE_BASE;
    int slotIdx = (int)((rel >> 10) & 0x1FFFu);
    u32 frameIdx = rel & 0x3FFu;
    if (slotIdx < 0 || slotIdx >= MOD_SPRITE_ANIM_COUNT || !sSlots[slotIdx].used) {
        return sBlank8;
    }
    const AnimSlot *slot = &sSlots[slotIdx];
    if (slot->tileSourceSlot >= 0 && slot->tileSourceSlot < MOD_SPRITE_ANIM_COUNT && sSlots[slot->tileSourceSlot].used) {
        slot = &sSlots[slot->tileSourceSlot];
    }
    if (slot->info.bpp != 8 || slot->tileBuf == NULL || frameIdx >= slot->frameTileOffsetCount) {
        return sBlank8;
    }
    size_t byteOff = (size_t)slot->frameTileOffsets[frameIdx] * TILE_SIZE_8BPP;
    if (byteOff >= slot->tileBufBytes) {
        return sBlank8;
    }
    return &slot->tileBuf[byteOff];
}

const u16 *ModSprite_CustomPalette(s32 palId)
{
    static const u16 sBlankPal[256];
    if (palId < MOD_SPRITE_PAL_BASE) {
        return sBlankPal;
    }
    u32 rel = (u32)(palId - MOD_SPRITE_PAL_BASE);
    int slotIdx = (int)(rel >> 6);
    int palIdx = (int)(rel & 0x3Fu);
    if (slotIdx < 0 || slotIdx >= MOD_SPRITE_ANIM_COUNT || !sSlots[slotIdx].used) {
        return sBlankPal;
    }
    const AnimSlot *slot = &sSlots[slotIdx];
    if (palIdx < 0 || palIdx >= slot->paletteCount || slot->palettes == NULL || slot->palettes[palIdx] == NULL) {
        return sBlankPal;
    }
    return slot->palettes[palIdx];
}

/* ------------------------------------------------------------------ */
/* Slots & aliasing                                                    */
/* ------------------------------------------------------------------ */

int ModSprite_AllocBlock(int count)
{
    EnsureTables();
    if (count <= 0 || count > MOD_SPRITE_ANIM_COUNT) {
        return -1;
    }
    for (int first = 0; first <= MOD_SPRITE_ANIM_COUNT - count; first++) {
        bool32 freeRun = TRUE;
        for (int j = 0; j < count; j++) {
            if (sSlots[first + j].used || sSlots[first + j].pendingFree) {
                freeRun = FALSE;
                first += j;
                break;
            }
        }
        if (freeRun) {
            for (int j = 0; j < count; j++) {
                AnimSlot *s = &sSlots[first + j];
                memset(s, 0, sizeof(*s));
                s->used = TRUE;
                s->tileSourceSlot = -1;
                s->aliasSourceSlot = -1;
                s->info.animId = (u16)(MOD_SPRITE_ANIM_BASE + first + j);
                s->info.bpp = 4;
            }
            return MOD_SPRITE_ANIM_BASE + first;
        }
    }
    return -1;
}

bool32 ModSprite_Alias(int dst, int src)
{
    EnsureTables();
    if (dst < MOD_SPRITE_ANIM_BASE || dst >= MOD_SPRITE_ANIM_END || src < 0 || src >= MOD_SPRITE_ANIM_END) {
        return FALSE;
    }
    AnimSlot *slot = &sSlots[dst - MOD_SPRITE_ANIM_BASE];
    if (!slot->used || slot->owned) {
        return FALSE;
    }
    int oldAlias = slot->aliasSourceSlot;
    slot->aliasSourceSlot = -1;

    sAnimations[dst] = sAnimations[src];
    sDimensions[dst] = sDimensions[src];
    sOamData[dst] = sOamData[src];
    memset(&slot->info, 0, sizeof(slot->info));
    if (src >= MOD_SPRITE_ANIM_BASE) {
        int srcSlot = src - MOD_SPRITE_ANIM_BASE;
        if (sSlots[srcSlot].used) {
            slot->info = sSlots[srcSlot].info;
            slot->aliasSourceSlot = srcSlot;
            AddSlotRef(srcSlot);
        }
    } else {
        slot->info.variantCount = (u16)ModSprite_VariantCount(src);
        slot->info.maxTiles = ModSprite_MaxTiles(src);
        slot->info.bpp = 4;
    }
    slot->info.animId = (u16)dst;

    if (oldAlias >= 0) {
        ReleaseSlotRef(oldAlias);
    }
    return TRUE;
}

bool32 ModSprite_GetInfo(int animId, ModSpriteInfo *out)
{
    EnsureTables();
    if (animId >= 0 && animId < MOD_SPRITE_ANIM_BASE) {
        const RomReplaceInfo *r = &sRomReplaces[animId];
        if (!r->active) {
            return FALSE;
        }
        if (out != NULL) {
            if (r->backingSlot >= 0 && sSlots[r->backingSlot].used) {
                *out = sSlots[r->backingSlot].info;
            } else {
                memset(out, 0, sizeof(*out));
                out->variantCount = r->variantCount;
                out->bpp = 4;
            }
            out->animId = (u16)animId;
            out->replaced = TRUE;
        }
        return TRUE;
    }
    if (animId < MOD_SPRITE_ANIM_BASE || animId >= MOD_SPRITE_ANIM_END || !sSlots[animId - MOD_SPRITE_ANIM_BASE].used) {
        return FALSE;
    }
    if (out != NULL) {
        *out = sSlots[animId - MOD_SPRITE_ANIM_BASE].info;
    }
    return TRUE;
}

int ModSprite_VariantCount(int animId)
{
    EnsureTables();
    if (animId >= 0 && animId < NUM_SPRITE_ANIMATIONS) {
        if (sRomReplaces[animId].active) {
            return (int)sRomReplaces[animId].variantCount;
        }
        return gAnimVariantCounts[animId];
    }
    ModSpriteInfo info;
    return ModSprite_GetInfo(animId, &info) ? info.variantCount : 0;
}

static int AnimCmdWords(const s32 *cmd)
{
    switch (cmd[0]) {
        case ANIM_CMD__TILES:
        case ANIM_CMD__PALETTE:
        case ANIM_CMD__HITBOX:
        case ANIM_CMD__8:
            return 3;
        case ANIM_CMD__PLAY_SOUND:
        case ANIM_CMD__TRANSLATE:
        case ANIM_CMD__CHANGE_ANIM:
        case ANIM_CMD__SET_PRIORITY:
        case ANIM_CMD__12:
            return 2;
        case ANIM_CMD__10:
            return 4;
        case ANIM_CMD__JUMP_BACK:
        case ANIM_CMD__END:
            return 0;
        default:
            return (cmd[0] < 0) ? 0 : 2;
    }
}

static u16 ScanScriptMaxTiles(const ACmd *script)
{
    u16 maxTiles = 0;
    const s32 *cmd = (const s32 *)script;
    for (int guard = 0; cmd != NULL && guard < 4096; guard++) {
        if (cmd[0] == ANIM_CMD__TILES) {
            const ACmd_GetTiles *tc = (const ACmd_GetTiles *)cmd;
            u32 slots = tc->numTilesToCopy * ((tc->tileIndex < 0) ? 2u : 1u);
            if (slots > maxTiles && slots <= 0xFFFFu) {
                maxTiles = (u16)slots;
            }
        }
        int words = AnimCmdWords(cmd);
        if (words == 0) {
            break;
        }
        cmd += words;
    }
    return maxTiles;
}

static u16 RomAnimMaxTiles(int animId)
{
    EnsureTables();
    if (animId < 0 || animId >= MOD_SPRITE_ANIM_BASE || sAnimations[animId] == NULL) {
        return 64;
    }
    int variants = ModSprite_VariantCount(animId);
    u16 maxTiles = 0;
    for (int v = 0; v < variants; v++) {
        u16 t = ScanScriptMaxTiles(sAnimations[animId][v]);
        if (t > maxTiles) {
            maxTiles = t;
        }
    }
    return (maxTiles > 0) ? maxTiles : 64;
}

u16 ModSprite_MaxTiles(int animId)
{
    ModSpriteInfo info;
    if (ModSprite_GetInfo(animId, &info)) {
        return info.maxTiles;
    }
    if (animId >= 0 && animId < MOD_SPRITE_ANIM_BASE) {
        return RomAnimMaxTiles(animId);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Software preview                                                    */
/* ------------------------------------------------------------------ */

bool32 ModSprite_VariantFirstFrame(int animId, int variant, int *outFrame, SpriteOffset *outDim)
{
    EnsureTables();
    if (variant < 0 || variant >= ModSprite_VariantCount(animId)) {
        return FALSE;
    }
    const s32 *cmd = (const s32 *)sAnimations[animId][variant];
    for (int guard = 0; cmd != NULL && guard < 4096; guard++) {
        int words = AnimCmdWords(cmd);
        if (words == 0) {
            return FALSE;
        }
        if (cmd[0] >= 0) {
            if (outFrame != NULL) {
                *outFrame = cmd[1];
            }
            if (outDim != NULL) {
                *outDim = sDimensions[animId][cmd[1]];
            }
            return TRUE;
        }
        cmd += words;
    }
    return FALSE;
}

void ModSprite_BlitFrame(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 opaqueMask)
{
    ModSprite_BlitFrameVariant(fb, fbW, fbH, x, y, animId, 0, frame, opaqueMask);
}

void ModSprite_BlitFrameVariant(u16 *fb, int fbW, int fbH, int x, int y, int animId, int variant, int frame, u16 opaqueMask)
{
    EnsureTables();
    if (fb == NULL || frame < 0 || variant < 0 || variant >= ModSprite_VariantCount(animId)) {
        return;
    }
    const s32 *cmd = (const s32 *)sAnimations[animId][variant];
    const u8 *tiles = NULL;
    bool32 is8bpp = FALSE;
    u16 pal[256];
    bool32 havePalette = FALSE;
    bool32 found = FALSE;
    memset(pal, 0, sizeof(pal));
    for (int guard = 0; guard < 4096 && !found; guard++) {
        switch (cmd[0]) {
            case ANIM_CMD__TILES:
            {
                const ACmd_GetTiles *tc = (const ACmd_GetTiles *)cmd;
                is8bpp = (tc->tileIndex < 0);
                tiles = is8bpp ? ModSprite_Tiles8bpp((s32)((u32)tc->tileIndex & 0x7FFFFFFFu)) : ModSprite_Tiles4bpp(tc->tileIndex);
                cmd += 3;
            } break;
            case ANIM_CMD__PALETTE:
            {
                const ACmd_GetPalette *pc = (const ACmd_GetPalette *)cmd;
                const u16 *src = ModSprite_Palette(pc->palId);
                for (int i = 0; src != NULL && i < pc->numColors && pc->insertOffset + i < 256; i++) {
                    pal[pc->insertOffset + i] = src[i];
                }
                havePalette = havePalette || (src != NULL);
                cmd += 3;
            } break;
            case ANIM_CMD__HITBOX:
            case ANIM_CMD__8:
                cmd += 3;
                break;
            case ANIM_CMD__PLAY_SOUND:
            case ANIM_CMD__TRANSLATE:
            case ANIM_CMD__SET_PRIORITY:
            case ANIM_CMD__12:
                cmd += 2;
                break;
            case ANIM_CMD__CHANGE_ANIM:
            {
                const ACmd_SetIdAndVariant *cc = (const ACmd_SetIdAndVariant *)cmd;
                if (cc->animId < MOD_SPRITE_ANIM_END && cc->variant < ModSprite_VariantCount(cc->animId)) {
                    animId = cc->animId;
                    cmd = (const s32 *)sAnimations[animId][cc->variant];
                } else {
                    guard = 4096;
                }
            } break;
            case ANIM_CMD__10:
                cmd += 4;
                break;
            case ANIM_CMD__JUMP_BACK:
            case ANIM_CMD__END:
                guard = 4096;
                break;
            default:
                if (cmd[0] < 0) {
                    guard = 4096;
                } else if (cmd[1] == frame) {
                    found = TRUE;
                } else {
                    cmd += 2;
                }
                break;
        }
    }
    if (!found || tiles == NULL || !havePalette) {
        return;
    }

    const SpriteOffset *dim = &sDimensions[animId][frame];
    const u16 *oam = &sOamData[animId][(dim->oamIndex & 0x3FFF) * 3];
    for (int part = 0; part < dim->numSubframes; part++, oam += 3) {
        int shape = (oam[0] >> 14) & 3;
        int size = (oam[1] >> 14) & 3;
        if (shape > 2) {
            continue;
        }
        int palBank = (oam[2] >> 12) & 0xF;
        int w = gOamShapesSizes[shape * 4 + size][0];
        int h = gOamShapesSizes[shape * 4 + size][1];
        int partX = oam[1] & 0x1FF;
        int partY = oam[0] & 0xFF;
        if (partX > 0xFF) {
            partX -= 0x200;
        }
        if (partY > 0x7F) {
            partY -= 0x100;
        }
        bool32 flipX = (oam[1] & 0x1000) != 0;
        bool32 flipY = (oam[1] & 0x2000) != 0;
        const u8 *partTiles = &tiles[(oam[2] & 0x3FF) * (is8bpp ? TILE_SIZE_8BPP : TILE_SIZE_4BPP)];
        for (int py = 0; py < h; py++) {
            for (int px = 0; px < w; px++) {
                int sx = flipX ? (w - 1 - px) : px;
                int sy = flipY ? (h - 1 - py) : py;
                int tileNum = (sy / 8) * (w / 8) + (sx / 8);
                u8 index;
                u16 color;
                if (is8bpp) {
                    index = partTiles[tileNum * TILE_SIZE_8BPP + (sy % 8) * 8 + (sx % 8)];
                    color = pal[index];
                } else {
                    u8 byte = partTiles[tileNum * TILE_SIZE_4BPP + (sy % 8) * 4 + (sx % 8) / 2];
                    index = ((sx % 8) & 1) ? (byte >> 4) : (byte & 0xF);
                    color = pal[(palBank * 16 + index) & 0xFF];
                }
                int dx = x - dim->offsetX + partX + px;
                int dy = y - dim->offsetY + partY + py;
                if (index != 0 && dx >= 0 && dy >= 0 && dx < fbW && dy < fbH) {
                    fb[dy * fbW + dx] = (u16)((color & 0x7FFF) | opaqueMask);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Helpers: path resolution, hashing, palette & ACmd parsing           */
/* ------------------------------------------------------------------ */

static bool32 FailMsg(char *err, size_t errSize, const char *fmt, const char *arg)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, arg);
    }
    return FALSE;
}

static bool32 Fail(char *err, size_t errSize, const char *fmt, int a, int b)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, a, b);
    }
    return FALSE;
}

static int ClampS8(int v) { return (v < -128) ? -128 : (v > 127) ? 127 : v; }

static bool32 IsSafeRel(const char *rel)
{
    if (rel == NULL || rel[0] == '\0' || rel[0] == '/' || rel[0] == '\\') {
        return FALSE;
    }
    if (strstr(rel, "..") != NULL || strchr(rel, '\\') != NULL) {
        return FALSE;
    }
    for (const unsigned char *p = (const unsigned char *)rel; *p != '\0'; p++) {
        if (*p < 32) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 ResolveRootRel(const char *rootDir, const char *rel, char *out, size_t outSize)
{
    if (rootDir == NULL || !IsSafeRel(rel)) {
        return FALSE;
    }
    int n = snprintf(out, outSize, "%s/%s", rootDir, rel);
    return (n > 0 && (size_t)n < outSize);
}

static bool32 EndsWithCI(const char *s, const char *suffix)
{
    size_t sl = strlen(s);
    size_t xl = strlen(suffix);
    if (sl < xl) {
        return FALSE;
    }
    const char *a = s + sl - xl;
    for (size_t i = 0; i < xl; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)suffix[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

static u64 HashBytes(u64 h, const void *data, size_t size)
{
    const u8 *p = (const u8 *)data;
    for (size_t i = 0; i < size; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

static u64 HashJson(u64 h, const JsonValue *v)
{
    if (v == NULL) {
        return HashBytes(h, "~", 1);
    }
    u8 type = (u8)v->type;
    h = HashBytes(h, &type, 1);
    switch (v->type) {
        case JSON_BOOL:
            h = HashBytes(h, &v->boolVal, sizeof(v->boolVal));
            break;
        case JSON_NUMBER:
            h = HashBytes(h, &v->numVal, sizeof(v->numVal));
            break;
        case JSON_STRING:
            if (v->strVal != NULL) {
                h = HashBytes(h, v->strVal, strlen(v->strVal) + 1);
            }
            break;
        case JSON_ARRAY:
        case JSON_OBJECT:
            for (size_t i = 0; i < v->count; i++) {
                if (v->type == JSON_OBJECT && v->keys[i] != NULL) {
                    h = HashBytes(h, v->keys[i], strlen(v->keys[i]) + 1);
                }
                h = HashJson(h, v->items[i]);
            }
            break;
        default:
            break;
    }
    return h;
}

static int ClampByte(int v) { return (v < 0) ? 0 : (v > 255) ? 255 : v; }

static bool32 ParseHexColor(const char *s, u16 *outColor)
{
    if (s == NULL) {
        return FALSE;
    }
    if (s[0] == '#') {
        s++;
    }
    if (strlen(s) != 6) {
        return FALSE;
    }
    unsigned int r = 0, g = 0, b = 0;
    if (sscanf(s, "%02x%02x%02x", &r, &g, &b) != 3) {
        return FALSE;
    }
    *outColor = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
    return TRUE;
}

static bool32 ParseColorArray(const JsonValue *arr, u16 *outPal, int maxColors, int *outCount, char *err, size_t errSize)
{
    if (arr == NULL || arr->type != JSON_ARRAY) {
        return FailMsg(err, errSize, "palette colors must be an array%s", "");
    }
    if ((int)arr->count > maxColors || arr->count == 0) {
        return Fail(err, errSize, "palette color count %d out of range (1..%d)", (int)arr->count, maxColors);
    }
    memset(outPal, 0, sizeof(u16) * 256);
    for (size_t i = 0; i < arr->count; i++) {
        const JsonValue *item = arr->items[i];
        if (item == NULL) {
            return Fail(err, errSize, "palette entry %d is null", (int)i, 0);
        }
        if (item->type == JSON_NUMBER) {
            outPal[i] = (u16)((u32)item->numVal & 0x7FFFu);
        } else if (item->type == JSON_STRING) {
            if (!ParseHexColor(item->strVal, &outPal[i])) {
                return FailMsg(err, errSize, "invalid hex colour '%s' in palette", item->strVal ? item->strVal : "");
            }
        } else if (item->type == JSON_ARRAY && item->count >= 3 && item->items[0]->type == JSON_NUMBER
                   && item->items[1]->type == JSON_NUMBER && item->items[2]->type == JSON_NUMBER) {
            int r = ClampByte((int)item->items[0]->numVal);
            int g = ClampByte((int)item->items[1]->numVal);
            int b = ClampByte((int)item->items[2]->numVal);
            outPal[i] = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
        } else {
            return Fail(err, errSize, "palette entry %d must be BGR555 int, [r,g,b], or \"#RRGGBB\"", (int)i, 0);
        }
    }
    *outCount = (int)arr->count;
    return TRUE;
}

static bool32 ParsePaletteSpec(const JsonValue *spec, int bpp, const char *modRootDir, u16 *outPal, u16 *outCount, u16 *outOffset,
                               char *err, size_t errSize)
{
    int maxColors = (bpp == 8) ? 256 : 16;
    *outOffset = 0;
    *outCount = (u16)maxColors;
    memset(outPal, 0, sizeof(u16) * 256);

    if (spec == NULL) {
        return FailMsg(err, errSize, "missing palette definition%s", "");
    }

    const JsonValue *source = spec;
    if (spec->type == JSON_OBJECT) {
        int off = Json_GetInt(spec, "offset", 0);
        if (off < 0 || off > 255) {
            return Fail(err, errSize, "palette offset %d out of range (0..255)", off, 0);
        }
        *outOffset = (u16)off;
        source = Json_Get(spec, "colors");
        if (source == NULL) {
            source = Json_Get(spec, "file");
        }
        if (source == NULL) {
            return FailMsg(err, errSize, "palette object requires \"colors\" or \"file\"%s", "");
        }
    }

    int count = 0;
    if (source->type == JSON_ARRAY) {
        if (!ParseColorArray(source, outPal, maxColors, &count, err, errSize)) {
            return FALSE;
        }
    } else if (source->type == JSON_STRING) {
        char path[1536];
        if (!ResolveRootRel(modRootDir, source->strVal, path, sizeof(path))) {
            return FailMsg(err, errSize, "invalid palette file path '%s'", source->strVal ? source->strVal : "");
        }
        if (EndsWithCI(path, ".pal")) {
            if (!ModUtil_LoadJascPal(path, outPal, maxColors, &count)) {
                return FailMsg(err, errSize, "cannot read JASC palette '%s'", source->strVal);
            }
        } else if (EndsWithCI(path, ".png")) {
            ModImage tmp;
            if (!ModUtil_LoadPngIndexedStrict(path, bpp, &tmp, err, errSize)) {
                return FALSE;
            }
            count = (tmp.paletteCount > maxColors) ? maxColors : tmp.paletteCount;
            memcpy(outPal, tmp.palette, (size_t)count * sizeof(u16));
            ModUtil_FreeImage(&tmp);
        } else {
            return FailMsg(err, errSize, "unsupported palette file '%s' (expected .pal or .png)", source->strVal);
        }
    } else {
        return FailMsg(err, errSize, "palette must be an array, file path, or {colors/file, offset} object%s", "");
    }

    if (spec->type == JSON_OBJECT) {
        int reqCount = Json_GetInt(spec, "count", count);
        if (reqCount > 0 && reqCount <= maxColors) {
            count = reqCount;
        }
    }
    if (*outOffset + count > 256) {
        count = 256 - *outOffset;
    }
    *outCount = (u16)count;
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Sheet slicing (4bpp and 8bpp)                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    int x, y, w, h;
    int anchorX, anchorY;
    int duration;
    bool8 hasDuration;

    Hitbox hitboxes[16];
    u16 hitboxMask;

    s32 sound;
    bool8 hasTranslate;
    s16 transX, transY;
    s8 priority;  /* -1 = unset, 0..3 */
    s8 oamOrder;  /* -1 = unset, 0..31 */
    s16 palIdx;   /* -1 = inherit variant */
    s16 palOffset;/* -1 = inherit */
    s32 changeAnim;
    u16 changeVariant;

    /* generated */
    u8 *tiles;
    int tileCount;
    u16 oam[MOD_SPRITE_MAX_FRAME_PARTS][3];
    int partCount;
    s32 tileIndex;
} FrameBuild;

typedef struct {
    int frameIdx;
    int duration; /* -1 = use frame default */
    s32 sound;    /* -1 = unset */
    bool8 hasTranslate;
    s16 transX, transY;
    s8 priority;
    s8 oamOrder;
    s16 palIdx;
    s16 palOffset;
    s32 changeAnim;
    u16 changeVariant;
} VariantStep;

typedef struct {
    VariantStep steps[MOD_SPRITE_MAX_FRAMES];
    int stepCount;
    int loopFrame; /* position in steps[], or -1 to play once */
    int palIdx;    /* default 0 */
    int palOffset; /* default sheet palette_offset */
    s8 priority;
    s8 oamOrder;
    s32 sound;
    s32 nextAnim;
    u16 nextVariant;
} VariantBuild;

static const u8 kOamShapes[12][4] = {
    { 8, 8, 0, 3 }, { 8, 4, 1, 3 }, { 4, 8, 2, 3 }, { 4, 4, 0, 2 }, { 4, 2, 1, 2 }, { 2, 4, 2, 2 },
    { 2, 2, 0, 1 }, { 4, 1, 1, 1 }, { 1, 4, 2, 1 }, { 2, 1, 1, 0 }, { 1, 2, 2, 0 }, { 1, 1, 0, 0 },
};

typedef struct {
    const ModImage *img;
    FrameBuild *f;
    u8 bpp;
    u8 *tiles;
    bool8 overflow;
} SliceCtx;

static u8 FramePixel(const SliceCtx *c, int px, int py)
{
    if (px < 0 || py < 0 || px >= c->f->w || py >= c->f->h) {
        return 0;
    }
    u8 raw = c->img->pixels[(size_t)(c->f->y + py) * c->img->width + (size_t)(c->f->x + px)];
    return (c->bpp == 8) ? raw : (u8)(raw & 0xFu);
}

static void EmitPart(SliceCtx *c, int tx, int ty, const u8 *shape)
{
    int wTiles = shape[0];
    int hTiles = shape[1];
    bool32 any = FALSE;
    for (int py = ty * 8; py < (ty + hTiles) * 8 && !any; py++) {
        for (int px = tx * 8; px < (tx + wTiles) * 8; px++) {
            if (FramePixel(c, px, py) != 0) {
                any = TRUE;
                break;
            }
        }
    }
    if (!any) {
        return;
    }
    FrameBuild *f = c->f;
    int maxTileUnits = (c->bpp == 8) ? 512 : 1024;
    if (f->partCount >= MOD_SPRITE_MAX_FRAME_PARTS || f->tileCount + wTiles * hTiles > maxTileUnits) {
        c->overflow = TRUE;
        return;
    }

    u16 *oam = f->oam[f->partCount++];
    oam[0] = (u16)(((ty * 8) & 0xFF) | (shape[2] << 14) | ((c->bpp == 8) ? 0x2000u : 0u));
    oam[1] = (u16)(((tx * 8) & 0x1FF) | (shape[3] << 14));
    oam[2] = (u16)(f->tileCount & 0x3FF);

    if (c->bpp == 8) {
        for (int row = 0; row < hTiles; row++) {
            for (int col = 0; col < wTiles; col++) {
                u8 *dst = &c->tiles[(size_t)f->tileCount * TILE_SIZE_8BPP];
                for (int y = 0; y < 8; y++) {
                    for (int x = 0; x < 8; x++) {
                        dst[y * 8 + x] = FramePixel(c, (tx + col) * 8 + x, (ty + row) * 8 + y);
                    }
                }
                f->tileCount++;
            }
        }
    } else {
        for (int row = 0; row < hTiles; row++) {
            for (int col = 0; col < wTiles; col++) {
                u8 *dst = &c->tiles[(size_t)f->tileCount * TILE_SIZE_4BPP];
                for (int y = 0; y < 8; y++) {
                    for (int x = 0; x < 8; x += 2) {
                        u8 lo = FramePixel(c, (tx + col) * 8 + x, (ty + row) * 8 + y);
                        u8 hi = FramePixel(c, (tx + col) * 8 + x + 1, (ty + row) * 8 + y);
                        dst[y * 4 + x / 2] = (u8)(lo | (hi << 4));
                    }
                }
                f->tileCount++;
            }
        }
    }
}

static void SliceRect(SliceCtx *c, int tx, int ty, int wTiles, int hTiles)
{
    if (wTiles <= 0 || hTiles <= 0 || c->overflow) {
        return;
    }
    for (int i = 0; i < 12; i++) {
        const u8 *shape = kOamShapes[i];
        if (shape[0] <= wTiles && shape[1] <= hTiles) {
            EmitPart(c, tx, ty, shape);
            SliceRect(c, tx + shape[0], ty, wTiles - shape[0], shape[1]);
            SliceRect(c, tx, ty + shape[1], wTiles, hTiles - shape[1]);
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Frame / command parsing                                             */
/* ------------------------------------------------------------------ */

static void ParseSingleHitbox(const JsonValue *hb, int slot, FrameBuild *f)
{
    if (hb == NULL || hb->type != JSON_OBJECT || slot < 0 || slot >= 16) {
        return;
    }
    f->hitboxMask |= (u16)(1u << slot);
    f->hitboxes[slot].index = slot;
    f->hitboxes[slot].b.left = (s8)ClampS8(Json_GetInt(hb, "left", 0));
    f->hitboxes[slot].b.top = (s8)ClampS8(Json_GetInt(hb, "top", 0));
    f->hitboxes[slot].b.right = (s8)ClampS8(Json_GetInt(hb, "right", 0));
    f->hitboxes[slot].b.bottom = (s8)ClampS8(Json_GetInt(hb, "bottom", 0));
}

/* "sound": a cue name ("se.jump", "rom.116") or a cue number. FALSE (with the reason in err) when it names no cue. */
static bool32 ParseActionFields(const JsonValue *obj, s32 *sound, bool8 *hasTranslate, s16 *transX, s16 *transY, s8 *priority, s8 *oamOrder,
                                s16 *palIdx, s16 *palOffset, s32 *changeAnim, u16 *changeVariant, char *err, size_t errSize)
{
    *sound = -1;
    *hasTranslate = FALSE;
    *transX = 0;
    *transY = 0;
    *priority = -1;
    *oamOrder = -1;
    *palIdx = -1;
    *palOffset = -1;
    *changeAnim = -1;
    *changeVariant = 0;
    if (obj == NULL || obj->type != JSON_OBJECT) {
        return TRUE;
    }

    const JsonValue *v = Json_Get(obj, "sound");
    if (v != NULL && v->type == JSON_NUMBER) {
        /* a negative number means no sound, as it always has */
        /* a number has to be a cue that exists (a name that is only reserved has a number too) */
        if (v->numVal >= ModAudio_CueCount() || v->numVal != (double)(s32)v->numVal
            || (v->numVal >= 0 && !ModAudio_GetCueInfo((int)v->numVal, NULL))) {
            return Fail(err, errSize, "sound %d is not a sound cue (cue numbers are 0 to %d)", (int)v->numVal, ModAudio_CueCount() - 1);
        }
        *sound = (v->numVal < 0) ? -1 : (s32)v->numVal;
    } else if (v != NULL && v->type == JSON_STRING) {
        /* a name that is not a cue yet is reserved: the mod may register it later */
        *sound = ModAudio_ReserveCue(v->strVal, -1, "an animation's \"sound\"");
        if (*sound == MOD_AUDIO_NO_CUE) {
            return FailMsg(err, errSize, "sound '%s' cannot be the name of a sound cue", v->strVal);
        }
    }

    v = Json_Get(obj, "translate");
    if (v != NULL && v->type == JSON_OBJECT) {
        *hasTranslate = TRUE;
        *transX = (s16)Json_GetInt(v, "x", 0);
        *transY = (s16)Json_GetInt(v, "y", 0);
    } else if (v != NULL && v->type == JSON_ARRAY && v->count >= 2) {
        *hasTranslate = TRUE;
        *transX = (s16)(v->items[0] ? (int)v->items[0]->numVal : 0);
        *transY = (s16)(v->items[1] ? (int)v->items[1]->numVal : 0);
    }

    v = Json_Get(obj, "priority");
    if (v != NULL && v->type == JSON_NUMBER) {
        int p = (int)v->numVal;
        if (p >= 0 && p <= 3) {
            *priority = (s8)p;
        }
    }

    v = Json_Get(obj, "oam_order");
    if (v != NULL && v->type == JSON_NUMBER) {
        int o = (int)v->numVal;
        if (o >= 0 && o <= 31) {
            *oamOrder = (s8)o;
        }
    }

    v = Json_Get(obj, "palette");
    if (v != NULL && v->type == JSON_NUMBER) {
        int p = (int)v->numVal;
        if (p >= 0 && p < MOD_SPRITE_MAX_PALETTES) {
            *palIdx = (s16)p;
        }
    }

    v = Json_Get(obj, "palette_offset");
    if (v != NULL && v->type == JSON_NUMBER) {
        int off = (int)v->numVal;
        if (off >= 0 && off < 256) {
            *palOffset = (s16)off;
        }
    }

    v = Json_Get(obj, "change_anim");
    if (v == NULL) {
        v = Json_Get(obj, "next_anim");
    }
    if (v != NULL && v->type == JSON_NUMBER) {
        *changeAnim = (s32)v->numVal;
        *changeVariant = (u16)Json_GetInt(obj, "change_variant", Json_GetInt(obj, "next_variant", 0));
    } else if (v != NULL && v->type == JSON_OBJECT) {
        *changeAnim = Json_GetInt(v, "anim", -1);
        *changeVariant = (u16)Json_GetInt(v, "variant", 0);
    }
    return TRUE;
}

static bool32 ParseSingleFrameSpec(const JsonValue *fj, const JsonValue *grid, int gridW, int gridH, const ModImage *img, FrameBuild *f,
                                   int idxLabel, char *err, size_t errSize)
{
    int cell = -1;
    if (fj != NULL && fj->type == JSON_NUMBER) {
        cell = (int)fj->numVal;
        fj = NULL;
    } else if (fj == NULL || fj->type != JSON_OBJECT) {
        return Fail(err, errSize, "frame %d must be an object (or a grid cell number)", idxLabel, 0);
    } else {
        cell = Json_GetInt(fj, "cell", -1);
    }

    int defW = 0, defH = 0, defX = 0, defY = 0;
    const JsonValue *defaults = NULL;
    if (cell >= 0) {
        if (grid == NULL || gridW <= 0 || gridH <= 0 || (int)(img->width / (u32)gridW) == 0) {
            return Fail(err, errSize, "frame %d names a cell but the sheet has no valid \"grid\"", idxLabel, 0);
        }
        int cols = (int)(img->width / (u32)gridW);
        defW = gridW;
        defH = gridH;
        defX = (cell % cols) * gridW;
        defY = (cell / cols) * gridH;
        defaults = grid;
    }

    f->x = Json_GetInt(fj, "x", defX);
    f->y = Json_GetInt(fj, "y", defY);
    f->w = Json_GetInt(fj, "w", defW);
    f->h = Json_GetInt(fj, "h", defH);
    if (f->w <= 0 || f->h <= 0 || f->w > MOD_SPRITE_MAX_FRAME_SIZE || f->h > MOD_SPRITE_MAX_FRAME_SIZE) {
        return Fail(err, errSize, "frame %d has an invalid size (max %d pixels per side)", idxLabel, MOD_SPRITE_MAX_FRAME_SIZE);
    }
    if (f->x < 0 || f->y < 0 || (u32)(f->x + f->w) > img->width || (u32)(f->y + f->h) > img->height) {
        return Fail(err, errSize, "frame %d lies outside the %d pixel wide sheet", idxLabel, (int)img->width);
    }
    f->anchorX = Json_GetInt(fj, "anchor_x", Json_GetInt(defaults, "anchor_x", f->w / 2));
    f->anchorY = Json_GetInt(fj, "anchor_y", Json_GetInt(defaults, "anchor_y", f->h / 2));

    const JsonValue *durJ = (fj != NULL) ? Json_Get(fj, "duration") : NULL;
    f->hasDuration = (durJ != NULL && durJ->type == JSON_NUMBER);
    f->duration = Json_GetInt(fj, "duration", Json_GetInt(defaults, "duration", 4));
    if (f->duration < 1) {
        f->duration = 1;
    }
    if (f->duration > 0x7FFF) {
        f->duration = 0x7FFF;
    }

    f->hitboxMask = 0;
    if (fj != NULL) {
        ParseSingleHitbox(Json_Get(fj, "hitbox"), 0, f);
        ParseSingleHitbox(Json_Get(fj, "attackbox"), 1, f);
        const JsonValue *hbs = Json_Get(fj, "hitboxes");
        if (hbs != NULL && hbs->type == JSON_ARRAY) {
            for (size_t k = 0; k < hbs->count && k < 16; k++) {
                if (hbs->items[k] != NULL && hbs->items[k]->type == JSON_OBJECT) {
                    int slot = Json_GetInt(hbs->items[k], "slot", (int)k);
                    ParseSingleHitbox(hbs->items[k], slot, f);
                }
            }
        } else if (hbs != NULL && hbs->type == JSON_OBJECT) {
            for (size_t k = 0; k < hbs->count; k++) {
                if (hbs->keys[k] != NULL) {
                    int slot = atoi(hbs->keys[k]);
                    ParseSingleHitbox(hbs->items[k], slot, f);
                }
            }
        }
    }

    return ParseActionFields(fj, &f->sound, &f->hasTranslate, &f->transX, &f->transY, &f->priority, &f->oamOrder, &f->palIdx, &f->palOffset,
                             &f->changeAnim, &f->changeVariant, err, errSize);
}

static bool32 ParseFrames(const JsonValue *def, const ModImage *img, FrameBuild *frames, int *outCount, char *err, size_t errSize)
{
    const JsonValue *arr = Json_Get(def, "frames");
    if (arr == NULL || arr->type != JSON_ARRAY || arr->count == 0) {
        return Fail(err, errSize, "sprite sheet has no \"frames\" array", 0, 0);
    }
    if (arr->count > MOD_SPRITE_MAX_FRAMES) {
        return Fail(err, errSize, "too many frames (%d, max %d)", (int)arr->count, MOD_SPRITE_MAX_FRAMES);
    }
    const JsonValue *grid = Json_Get(def, "grid");
    if (grid != NULL && grid->type != JSON_OBJECT) {
        grid = NULL;
    }
    int gridW = Json_GetInt(grid, "w", 0);
    int gridH = Json_GetInt(grid, "h", 0);
    for (size_t i = 0; i < arr->count; i++) {
        if (!ParseSingleFrameSpec(arr->items[i], grid, gridW, gridH, img, &frames[i], (int)i, err, errSize)) {
            return FALSE;
        }
    }
    *outCount = (int)arr->count;
    return TRUE;
}

static bool32 ParseVariant(const JsonValue *vj, int frameCount, int defaultLoop, int defaultPalOffset, int paletteCount, VariantBuild *v,
                           char *err, size_t errSize)
{
    v->palIdx = 0;
    v->palOffset = defaultPalOffset;
    v->priority = -1;
    v->oamOrder = -1;
    v->sound = -1;
    v->nextAnim = -1;
    v->nextVariant = 0;

    if (vj != NULL && vj->type == JSON_OBJECT) {
        s16 dummyPal = -1, dummyPalOff = -1;
        bool8 dummyTr = FALSE;
        s16 dtx = 0, dty = 0;
        if (!ParseActionFields(vj, &v->sound, &dummyTr, &dtx, &dty, &v->priority, &v->oamOrder, &dummyPal, &dummyPalOff, &v->nextAnim,
                               &v->nextVariant, err, errSize)) {
            return FALSE;
        }
        if (dummyPal >= 0) {
            v->palIdx = dummyPal;
        }
        if (dummyPalOff >= 0) {
            v->palOffset = dummyPalOff;
        }
    }
    if (v->palIdx < 0 || v->palIdx >= paletteCount) {
        return Fail(err, errSize, "variant palette %d out of range (sheet has %d palettes)", v->palIdx, paletteCount);
    }

    const JsonValue *list = (vj != NULL) ? Json_Get(vj, "frames") : NULL;
    if (list != NULL && list->type == JSON_ARRAY && list->count > 0) {
        if (list->count > MOD_SPRITE_MAX_FRAMES) {
            return Fail(err, errSize, "variant lists too many frames (%d)", (int)list->count, 0);
        }
        for (size_t i = 0; i < list->count; i++) {
            const JsonValue *item = list->items[i];
            VariantStep *st = &v->steps[v->stepCount++];
            memset(st, 0, sizeof(*st));
            st->duration = -1;
            st->sound = -1;
            st->priority = -1;
            st->oamOrder = -1;
            st->palIdx = -1;
            st->palOffset = -1;
            st->changeAnim = -1;
            if (item != NULL && item->type == JSON_NUMBER) {
                st->frameIdx = (int)item->numVal;
            } else if (item != NULL && item->type == JSON_OBJECT) {
                st->frameIdx = Json_GetInt(item, "frame", -1);
                const JsonValue *durJ = Json_Get(item, "duration");
                if (durJ != NULL && durJ->type == JSON_NUMBER) {
                    st->duration = (int)durJ->numVal;
                    if (st->duration < 1) {
                        st->duration = 1;
                    }
                    if (st->duration > 0x7FFF) {
                        st->duration = 0x7FFF;
                    }
                }
                if (!ParseActionFields(item, &st->sound, &st->hasTranslate, &st->transX, &st->transY, &st->priority, &st->oamOrder,
                                       &st->palIdx, &st->palOffset, &st->changeAnim, &st->changeVariant, err, errSize)) {
                    return FALSE;
                }
                if (st->palIdx >= paletteCount) {
                    return Fail(err, errSize, "frame step palette %d out of range", st->palIdx, 0);
                }
            } else {
                return Fail(err, errSize, "variant frame entry %d must be an index or step table", (int)i, 0);
            }
            if (st->frameIdx < 0 || st->frameIdx >= frameCount) {
                return Fail(err, errSize, "variant references frame %d but the sheet has %d frames", st->frameIdx, frameCount);
            }
        }
    } else {
        for (int i = 0; i < frameCount; i++) {
            VariantStep *st = &v->steps[v->stepCount++];
            memset(st, 0, sizeof(*st));
            st->frameIdx = i;
            st->duration = -1;
            st->sound = -1;
            st->priority = -1;
            st->oamOrder = -1;
            st->palIdx = -1;
            st->palOffset = -1;
            st->changeAnim = -1;
        }
    }

    v->loopFrame = defaultLoop;
    const JsonValue *loop = (vj != NULL) ? Json_Get(vj, "loop_frame") : NULL;
    if (loop != NULL) {
        v->loopFrame = (loop->type == JSON_NUMBER) ? (int)loop->numVal : -1;
    }
    if (v->loopFrame >= v->stepCount) {
        return Fail(err, errSize, "loop_frame %d is past the last frame (%d frames)", v->loopFrame, v->stepCount);
    }
    return TRUE;
}

/* Emit typed ACmds (or count words when out == NULL). */
static int EmitOrCountVariantScript(s32 *out, const VariantBuild *v, const FrameBuild *frames, int slotIdx, const u16 *palCounts,
                                    const u16 *palOffsets)
{
    int cursor = 0;
    int loopCursor = 0;
    u16 usedHitboxes = 0;
    for (int i = 0; i < v->stepCount; i++) {
        usedHitboxes |= frames[v->steps[i].frameIdx].hitboxMask;
    }

    int curPal = v->palIdx;
    int curPalOff = (v->palOffset >= 0) ? v->palOffset : palOffsets[curPal];

    if (out != NULL) {
        ACmd_GetPalette pc;
        memset(&pc, 0, sizeof(pc));
        pc.cmdId = ANIM_CMD__PALETTE;
        pc.palId = EncodePalId(slotIdx, curPal);
        pc.numColors = palCounts[curPal];
        pc.insertOffset = (u16)curPalOff;
        memcpy(&out[cursor], &pc, sizeof(pc));
    }
    cursor += 3;

    if (v->priority >= 0) {
        if (out != NULL) {
            ACmd_SetSpritePriority cmd = { ANIM_CMD__SET_PRIORITY, v->priority };
            memcpy(&out[cursor], &cmd, sizeof(cmd));
        }
        cursor += 2;
    }
    if (v->oamOrder >= 0) {
        if (out != NULL) {
            ACmd_SetOamOrder cmd = { ANIM_CMD__12, v->oamOrder };
            memcpy(&out[cursor], &cmd, sizeof(cmd));
        }
        cursor += 2;
    }
    if (v->sound >= 0) {
        if (out != NULL) {
            ACmd_PlaySoundEffect cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.cmdId = ANIM_CMD__PLAY_SOUND;
            cmd.songId = (u16)v->sound;
            memcpy(&out[cursor], &cmd, sizeof(cmd));
        }
        cursor += 2;
    }

    for (int i = 0; i < v->stepCount; i++) {
        const VariantStep *st = &v->steps[i];
        const FrameBuild *f = &frames[st->frameIdx];
        if (i == v->loopFrame) {
            loopCursor = cursor;
        }

        int targetPal = (st->palIdx >= 0) ? st->palIdx : (f->palIdx >= 0) ? f->palIdx : -1;
        int targetPalOff = (st->palOffset >= 0) ? st->palOffset : (f->palOffset >= 0) ? f->palOffset : -1;
        if (targetPal >= 0 || targetPalOff >= 0) {
            int pIdx = (targetPal >= 0) ? targetPal : curPal;
            int pOff = (targetPalOff >= 0) ? targetPalOff : palOffsets[pIdx];
            if (pIdx != curPal || pOff != curPalOff) {
                curPal = pIdx;
                curPalOff = pOff;
                if (out != NULL) {
                    ACmd_GetPalette pc;
                    memset(&pc, 0, sizeof(pc));
                    pc.cmdId = ANIM_CMD__PALETTE;
                    pc.palId = EncodePalId(slotIdx, curPal);
                    pc.numColors = palCounts[curPal];
                    pc.insertOffset = (u16)curPalOff;
                    memcpy(&out[cursor], &pc, sizeof(pc));
                }
                cursor += 3;
            }
        }

        if (f->tileCount > 0) {
            if (out != NULL) {
                ACmd_GetTiles tc = { ANIM_CMD__TILES, f->tileIndex, (u32)f->tileCount };
                memcpy(&out[cursor], &tc, sizeof(tc));
            }
            cursor += 3;
        }

        for (int hbSlot = 0; hbSlot < 16; hbSlot++) {
            if (!(usedHitboxes & (1u << hbSlot))) {
                continue;
            }
            if (out != NULL) {
                ACmd_Hitbox hc;
                memset(&hc, 0, sizeof(hc));
                hc.cmdId = ANIM_CMD__HITBOX;
                if (f->hitboxMask & (1u << hbSlot)) {
                    hc.hitbox = f->hitboxes[hbSlot];
                } else {
                    hc.hitbox.index = hbSlot;
                }
                memcpy(&out[cursor], &hc, sizeof(hc));
            }
            cursor += 3;
        }

        s8 prio = (st->priority >= 0) ? st->priority : f->priority;
        if (prio >= 0) {
            if (out != NULL) {
                ACmd_SetSpritePriority cmd = { ANIM_CMD__SET_PRIORITY, prio };
                memcpy(&out[cursor], &cmd, sizeof(cmd));
            }
            cursor += 2;
        }

        s8 ord = (st->oamOrder >= 0) ? st->oamOrder : f->oamOrder;
        if (ord >= 0) {
            if (out != NULL) {
                ACmd_SetOamOrder cmd = { ANIM_CMD__12, ord };
                memcpy(&out[cursor], &cmd, sizeof(cmd));
            }
            cursor += 2;
        }

        s32 snd = (st->sound >= 0) ? st->sound : f->sound;
        if (snd >= 0) {
            if (out != NULL) {
                ACmd_PlaySoundEffect cmd;
                memset(&cmd, 0, sizeof(cmd));
                cmd.cmdId = ANIM_CMD__PLAY_SOUND;
                cmd.songId = (u16)snd;
                memcpy(&out[cursor], &cmd, sizeof(cmd));
            }
            cursor += 2;
        }

        if (st->hasTranslate || f->hasTranslate) {
            if (out != NULL) {
                ACmd_TranslateSprite cmd;
                memset(&cmd, 0, sizeof(cmd));
                cmd.cmdId = ANIM_CMD__TRANSLATE;
                cmd.x = (u16)(st->hasTranslate ? st->transX : f->transX);
                cmd.y = (u16)(st->hasTranslate ? st->transY : f->transY);
                memcpy(&out[cursor], &cmd, sizeof(cmd));
            }
            cursor += 2;
        }

        s32 chAnim = (st->changeAnim >= 0) ? st->changeAnim : f->changeAnim;
        u16 chVar = (st->changeAnim >= 0) ? st->changeVariant : f->changeVariant;
        if (chAnim >= 0) {
            if (out != NULL) {
                ACmd_SetIdAndVariant cmd;
                memset(&cmd, 0, sizeof(cmd));
                cmd.cmdId = ANIM_CMD__CHANGE_ANIM;
                cmd.animId = (AnimId)chAnim;
                cmd.variant = chVar;
                memcpy(&out[cursor], &cmd, sizeof(cmd));
            }
            cursor += 2;
        }

        int dur = (st->duration > 0) ? st->duration : f->duration;
        if (out != NULL) {
            ACmd_ShowFrame sf = { dur, st->frameIdx };
            memcpy(&out[cursor], &sf, sizeof(sf));
        }
        cursor += 2;
    }

    if (v->loopFrame >= 0) {
        if (out != NULL) {
            ACmd_JumpBack jb = { ANIM_CMD__JUMP_BACK, cursor - loopCursor };
            memcpy(&out[cursor], &jb, sizeof(jb));
        }
        cursor += 2;
    } else if (v->nextAnim >= 0) {
        if (out != NULL) {
            ACmd_SetIdAndVariant ca;
            memset(&ca, 0, sizeof(ca));
            ca.cmdId = ANIM_CMD__CHANGE_ANIM;
            ca.animId = (AnimId)v->nextAnim;
            ca.variant = v->nextVariant;
            memcpy(&out[cursor], &ca, sizeof(ca));
        }
        cursor += 2;
    } else {
        if (out != NULL) {
            out[cursor] = ANIM_CMD__END;
            out[cursor + 1] = 0;
        }
        cursor += 2;
    }

    return cursor;
}

/* ------------------------------------------------------------------ */
/* ModSprite_Load / ModSprite_LoadEx                                   */
/* ------------------------------------------------------------------ */

int ModSprite_Load(const JsonValue *def, const char *sheetPath, char *err, size_t errSize)
{
    return ModSprite_LoadEx(def, sheetPath, -1, NULL, err, errSize);
}

int ModSprite_LoadEx(const JsonValue *def, const char *sheetPath, int ownerMod, const char *modRootDir, char *err, size_t errSize)
{
    EnsureTables();
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (def == NULL || def->type != JSON_OBJECT || sheetPath == NULL) {
        Fail(err, errSize, "sprite sheet description must be an object", 0, 0);
        return -1;
    }
    int bpp = Json_GetInt(def, "bpp", 4);
    if (bpp != 4 && bpp != 8) {
        Fail(err, errSize, "bpp must be 4 or 8, got %d", bpp, 0);
        return -1;
    }

    size_t fileSize = 0;
    u8 *fileData = ModUtil_ReadFile(sheetPath, &fileSize);
    if (fileData == NULL) {
        FailMsg(err, errSize, "cannot read sprite sheet '%s'", sheetPath);
        return -1;
    }
    u64 key = HashJson(HashBytes(0xCBF29CE484222325ull, fileData, fileSize), def);
    key = HashBytes(key, &ownerMod, sizeof(ownerMod));
    free(fileData);
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used && sSlots[i].owned && !sSlots[i].pendingFree && sSlots[i].key == key) {
            return MOD_SPRITE_ANIM_BASE + i;
        }
    }

    int slotIdx = AllocSlotIdx();
    if (slotIdx < 0) {
        Fail(err, errSize, "out of runtime animation ids (max %d)", MOD_SPRITE_ANIM_COUNT, 0);
        return -1;
    }

    ModImage img;
    if (!ModUtil_LoadPngIndexedStrict(sheetPath, bpp, &img, err, errSize)) {
        return -1;
    }

    int result = -1;
    int frameCount = 0;
    int variantCount = 0;
    int paletteCount = 1;
    u16 **palettes = NULL;
    u16 *palCounts = NULL;
    u16 *palOffsets = NULL;
    u8 *tileBuf = NULL;
    u32 *frameTileOffsets = NULL;
    SpriteOffset *dims = NULL;
    u16 *oam = NULL;
    const ACmd **scripts = NULL;
    s32 **ownedScripts = NULL;
    int ownedScriptCount = 0;

    FrameBuild *frames = (FrameBuild *)calloc(MOD_SPRITE_MAX_FRAMES, sizeof(FrameBuild));
    VariantBuild *variants = (VariantBuild *)calloc(MOD_SPRITE_MAX_VARIANTS, sizeof(VariantBuild));
    if (frames == NULL || variants == NULL) {
        Fail(err, errSize, "out of memory", 0, 0);
        goto done;
    }
    if (!ParseFrames(def, &img, frames, &frameCount, err, errSize)) {
        goto done;
    }

    /* Parse palettes (sheet default, optional "palette" override, optional "palettes" list). */
    int sheetPalOffset = Json_GetInt(def, "palette_offset", 0);
    if (sheetPalOffset < 0 || sheetPalOffset > 255) {
        Fail(err, errSize, "palette_offset %d out of range (0..255)", sheetPalOffset, 0);
        goto done;
    }
    const JsonValue *palsArr = Json_Get(def, "palettes");
    const JsonValue *palSingle = Json_Get(def, "palette");
    if (palsArr != NULL && palsArr->type == JSON_ARRAY && palsArr->count > 0) {
        if (palsArr->count > MOD_SPRITE_MAX_PALETTES) {
            Fail(err, errSize, "too many palettes (%d, max %d)", (int)palsArr->count, MOD_SPRITE_MAX_PALETTES);
            goto done;
        }
        paletteCount = (int)palsArr->count;
    } else {
        paletteCount = 1;
    }
    palettes = (u16 **)calloc((size_t)paletteCount, sizeof(u16 *));
    palCounts = (u16 *)calloc((size_t)paletteCount, sizeof(u16));
    palOffsets = (u16 *)calloc((size_t)paletteCount, sizeof(u16));
    if (palettes == NULL || palCounts == NULL || palOffsets == NULL) {
        Fail(err, errSize, "out of memory", 0, 0);
        goto done;
    }
    for (int p = 0; p < paletteCount; p++) {
        palettes[p] = (u16 *)calloc(256, sizeof(u16));
        if (palettes[p] == NULL) {
            Fail(err, errSize, "out of memory", 0, 0);
            goto done;
        }
        const JsonValue *spec = (palsArr != NULL && palsArr->type == JSON_ARRAY && palsArr->count > 0) ? palsArr->items[p]
                              : (p == 0 && palSingle != NULL)                                        ? palSingle
                                                                                                     : NULL;
        if (spec != NULL) {
            if (!ParsePaletteSpec(spec, bpp, modRootDir, palettes[p], &palCounts[p], &palOffsets[p], err, errSize)) {
                goto done;
            }
            if (spec->type != JSON_OBJECT) {
                palOffsets[p] = (u16)sheetPalOffset;
            }
        } else {
            int cnt = (bpp == 8) ? 256 : 16;
            if (img.paletteCount > 0 && img.paletteCount < cnt) {
                cnt = img.paletteCount;
            }
            memcpy(palettes[p], img.palette, (size_t)cnt * sizeof(u16));
            palCounts[p] = (u16)((bpp == 8) ? 256 : 16);
            palOffsets[p] = (u16)sheetPalOffset;
        }
    }

    int defaultLoop = 0;
    const JsonValue *loop = Json_Get(def, "loop_frame");
    if (loop != NULL) {
        defaultLoop = (loop->type == JSON_NUMBER) ? (int)loop->numVal : -1;
    }
    const JsonValue *vars = Json_Get(def, "variants");
    if (vars != NULL && vars->type == JSON_ARRAY && vars->count > 0) {
        if (vars->count > MOD_SPRITE_MAX_VARIANTS) {
            Fail(err, errSize, "too many variants (%d, max %d)", (int)vars->count, MOD_SPRITE_MAX_VARIANTS);
            goto done;
        }
        for (size_t i = 0; i < vars->count; i++) {
            if (!ParseVariant(vars->items[i], frameCount, defaultLoop, sheetPalOffset, paletteCount, &variants[i], err, errSize)) {
                goto done;
            }
        }
        variantCount = (int)vars->count;
    } else {
        if (!ParseVariant(NULL, frameCount, defaultLoop, sheetPalOffset, paletteCount, &variants[0], err, errSize)) {
            goto done;
        }
        variantCount = 1;
    }

    size_t tileSize = (bpp == 8) ? TILE_SIZE_8BPP : TILE_SIZE_4BPP;
    int totalParts = 0;
    int maxTileUnits = 1;
    int maxParts = 0;
    u32 totalTiles = 0;
    for (int i = 0; i < frameCount; i++) {
        FrameBuild *f = &frames[i];
        int wTiles = (f->w + 7) / 8;
        int hTiles = (f->h + 7) / 8;
        SliceCtx ctx = { &img, f, (u8)bpp, (u8 *)calloc((size_t)wTiles * hTiles, tileSize), FALSE };
        if (ctx.tiles == NULL) {
            Fail(err, errSize, "out of memory", 0, 0);
            goto done;
        }
        f->tiles = ctx.tiles;
        SliceRect(&ctx, 0, 0, wTiles, hTiles);
        if (ctx.overflow) {
            Fail(err, errSize, "frame %d needs too many OAM pieces or tiles; use a smaller frame", i, 0);
            goto done;
        }
        totalParts += f->partCount;
        totalTiles += (u32)f->tileCount;
        if (f->tileCount > maxTileUnits) {
            maxTileUnits = f->tileCount;
        }
        if (f->partCount > maxParts) {
            maxParts = f->partCount;
        }
    }
    if (totalParts > 0x3FFF) {
        Fail(err, errSize, "sheet needs too many OAM pieces (%d)", totalParts, 0);
        goto done;
    }

    size_t tileBufBytes = (totalTiles > 0 ? totalTiles : 1u) * tileSize;
    tileBuf = (u8 *)calloc(tileBufBytes, 1);
    frameTileOffsets = (u32 *)calloc((size_t)frameCount, sizeof(u32));
    size_t dimsBytes = (size_t)frameCount * sizeof(SpriteOffset);
    dims = (SpriteOffset *)calloc((size_t)frameCount, sizeof(SpriteOffset));
    size_t oamBytes = ((size_t)totalParts + 1u) * 3u * sizeof(u16);
    oam = (u16 *)calloc((size_t)totalParts + 1u, 3u * sizeof(u16));
    scripts = (const ACmd **)calloc(MOD_SPRITE_MAX_VARIANTS, sizeof(ACmd *));
    ownedScripts = (s32 **)calloc((size_t)variantCount, sizeof(s32 *));
    if (tileBuf == NULL || frameTileOffsets == NULL || dims == NULL || oam == NULL || scripts == NULL || ownedScripts == NULL) {
        Fail(err, errSize, "out of memory", 0, 0);
        goto done;
    }

    u32 tileCursor = 0;
    int oamCursor = 0;
    for (int i = 0; i < frameCount; i++) {
        FrameBuild *f = &frames[i];
        frameTileOffsets[i] = tileCursor;
        if (f->tileCount > 0) {
            memcpy(&tileBuf[(size_t)tileCursor * tileSize], f->tiles, (size_t)f->tileCount * tileSize);
            f->tileIndex = EncodeTileIndex(slotIdx, i, (u8)bpp);
            tileCursor += (u32)f->tileCount;
        }
        dims[i].oamIndex = (u16)oamCursor;
        dims[i].numSubframes = (u16)f->partCount;
        dims[i].width = (u16)(((f->w + 7) / 8) * 8);
        dims[i].height = (u16)(((f->h + 7) / 8) * 8);
        dims[i].offsetX = (s16)f->anchorX;
        dims[i].offsetY = (s16)f->anchorY;
        memcpy(&oam[oamCursor * 3], f->oam, (size_t)f->partCount * 3 * sizeof(u16));
        oamCursor += f->partCount;
    }

    size_t scriptBytesTotal = 0;
    for (int i = 0; i < variantCount; i++) {
        const VariantBuild *v = &variants[i];
        int words = EmitOrCountVariantScript(NULL, v, frames, slotIdx, palCounts, palOffsets);
        s32 *script = (s32 *)calloc((size_t)words, sizeof(s32));
        if (script == NULL) {
            Fail(err, errSize, "out of memory", 0, 0);
            goto done;
        }
        EmitOrCountVariantScript(script, v, frames, slotIdx, palCounts, palOffsets);
        ownedScripts[ownedScriptCount++] = script;
        scripts[i] = (const ACmd *)script;
        scriptBytesTotal += (size_t)words * sizeof(s32);
    }
    for (int i = variantCount; i < MOD_SPRITE_MAX_VARIANTS; i++) {
        scripts[i] = scripts[0];
    }

    AnimSlot *slot = &sSlots[slotIdx];
    memset(slot, 0, sizeof(*slot));
    slot->used = TRUE;
    slot->owned = TRUE;
    slot->ownerMod = ownerMod;
    slot->tileSourceSlot = -1;
    slot->aliasSourceSlot = -1;
    slot->key = key;
    slot->info.animId = (u16)(MOD_SPRITE_ANIM_BASE + slotIdx);
    slot->info.frameCount = (u16)frameCount;
    slot->info.variantCount = (u16)variantCount;
    slot->info.maxTiles = (u16)((bpp == 8) ? (maxTileUnits * 2) : maxTileUnits);
    slot->info.maxParts = (u16)maxParts;
    slot->info.bpp = (u8)bpp;
    slot->info.paletteCount = (u8)paletteCount;
    slot->tileBuf = tileBuf;
    slot->tileBufBytes = tileBufBytes;
    slot->frameTileOffsets = frameTileOffsets;
    slot->frameTileOffsetCount = (u16)frameCount;
    slot->palettes = palettes;
    slot->palCounts = palCounts;
    slot->palOffsets = palOffsets;
    slot->paletteCount = paletteCount;
    slot->dims = dims;
    slot->dimsBytes = dimsBytes;
    slot->oam = oam;
    slot->oamBytes = oamBytes;
    slot->scripts = scripts;
    slot->ownedScripts = ownedScripts;
    slot->ownedScriptCount = ownedScriptCount;
    slot->trackedBytes = tileBufBytes + (size_t)frameCount * sizeof(u32) + (size_t)paletteCount * 256u * sizeof(u16) + dimsBytes
                         + oamBytes + scriptBytesTotal;
    sLiveBytes += slot->trackedBytes;

    sAnimations[MOD_SPRITE_ANIM_BASE + slotIdx] = scripts;
    sDimensions[MOD_SPRITE_ANIM_BASE + slotIdx] = dims;
    sOamData[MOD_SPRITE_ANIM_BASE + slotIdx] = oam;
    result = MOD_SPRITE_ANIM_BASE + slotIdx;

    /* Ownership transferred to slot */
    tileBuf = NULL;
    frameTileOffsets = NULL;
    palettes = NULL;
    palCounts = NULL;
    palOffsets = NULL;
    dims = NULL;
    oam = NULL;
    scripts = NULL;
    ownedScripts = NULL;
    ownedScriptCount = 0;

done:
    if (frames != NULL) {
        for (int i = 0; i < MOD_SPRITE_MAX_FRAMES; i++) {
            free(frames[i].tiles);
        }
    }
    free(frames);
    free(variants);
    ModUtil_FreeImage(&img);
    free(tileBuf);
    free(frameTileOffsets);
    if (palettes != NULL) {
        for (int i = 0; i < paletteCount; i++) {
            free(palettes[i]);
        }
        free(palettes);
    }
    free(palCounts);
    free(palOffsets);
    free(dims);
    free(oam);
    if (ownedScripts != NULL) {
        for (int i = 0; i < ownedScriptCount; i++) {
            free(ownedScripts[i]);
        }
        free(ownedScripts);
    }
    free((void *)scripts);
    return result;
}

/* ------------------------------------------------------------------ */
/* Recolouring (palette-only variants without duplicating tiles)       */
/* ------------------------------------------------------------------ */

static int CountVariantWords(const ACmd *script)
{
    const s32 *cmd = (const s32 *)script;
    int count = 0;
    for (int guard = 0; cmd != NULL && guard < 4096; guard++) {
        int words = AnimCmdWords(cmd);
        if (words == 0) {
            return count + 2;
        }
        count += words;
        cmd += words;
    }
    return count + 2;
}

int ModSprite_Recolor(int baseAnimId, const JsonValue *palDef, int ownerMod, const char *modRootDir, char *err, size_t errSize)
{
    EnsureTables();
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (baseAnimId < 0 || baseAnimId >= MOD_SPRITE_ANIM_END) {
        Fail(err, errSize, "unknown base animation %d", baseAnimId, 0);
        return -1;
    }

    int baseVariants = ModSprite_VariantCount(baseAnimId);
    if (baseVariants <= 0) {
        Fail(err, errSize, "base animation %d has no variants", baseAnimId, 0);
        return -1;
    }

    int tileSource = -1;
    int bpp = 4;
    ModSpriteInfo baseInfo;
    memset(&baseInfo, 0, sizeof(baseInfo));
    if (baseAnimId >= MOD_SPRITE_ANIM_BASE) {
        int baseSlotIdx = baseAnimId - MOD_SPRITE_ANIM_BASE;
        if (!sSlots[baseSlotIdx].used || sSlots[baseSlotIdx].pendingFree) {
            Fail(err, errSize, "base animation %d is not loaded", baseAnimId, 0);
            return -1;
        }
        baseInfo = sSlots[baseSlotIdx].info;
        bpp = baseInfo.bpp;
        tileSource = (sSlots[baseSlotIdx].tileSourceSlot >= 0) ? sSlots[baseSlotIdx].tileSourceSlot : baseSlotIdx;
    } else {
        baseInfo.variantCount = (u16)baseVariants;
        baseInfo.maxTiles = RomAnimMaxTiles(baseAnimId);
        baseInfo.bpp = 4;
    }

    int slotIdx = AllocSlotIdx();
    if (slotIdx < 0) {
        Fail(err, errSize, "out of runtime animation ids (max %d)", MOD_SPRITE_ANIM_COUNT, 0);
        return -1;
    }

    u16 **palettes = (u16 **)calloc(1, sizeof(u16 *));
    u16 *palCounts = (u16 *)calloc(1, sizeof(u16));
    u16 *palOffsets = (u16 *)calloc(1, sizeof(u16));
    const ACmd **scripts = (const ACmd **)calloc(MOD_SPRITE_MAX_VARIANTS, sizeof(ACmd *));
    s32 **ownedScripts = (s32 **)calloc((size_t)baseVariants, sizeof(s32 *));
    if (palettes == NULL || palCounts == NULL || palOffsets == NULL || scripts == NULL || ownedScripts == NULL) {
        free(palettes);
        free(palCounts);
        free(palOffsets);
        free((void *)scripts);
        free(ownedScripts);
        Fail(err, errSize, "out of memory", 0, 0);
        return -1;
    }
    palettes[0] = (u16 *)calloc(256, sizeof(u16));
    if (palettes[0] == NULL || !ParsePaletteSpec(palDef, bpp, modRootDir, palettes[0], &palCounts[0], &palOffsets[0], err, errSize)) {
        free(palettes[0]);
        free(palettes);
        free(palCounts);
        free(palOffsets);
        free((void *)scripts);
        free(ownedScripts);
        return -1;
    }

    int ownedScriptCount = 0;
    size_t scriptBytes = 0;
    s32 newPalId = EncodePalId(slotIdx, 0);

    for (int v = 0; v < baseVariants; v++) {
        const ACmd *orig = sAnimations[baseAnimId][v];
        int origWords = CountVariantWords(orig);
        const s32 *src = (const s32 *)orig;
        bool32 hasPalCmd = FALSE;
        for (int pos = 0; pos < origWords;) {
            if (src[pos] == ANIM_CMD__PALETTE) {
                hasPalCmd = TRUE;
                break;
            }
            int w = AnimCmdWords(&src[pos]);
            if (w == 0) {
                break;
            }
            pos += w;
        }
        int extra = hasPalCmd ? 0 : 3;
        s32 *dst = (s32 *)calloc((size_t)(origWords + extra), sizeof(s32));
        if (dst == NULL) {
            for (int k = 0; k < ownedScriptCount; k++) {
                free(ownedScripts[k]);
            }
            free(ownedScripts);
            free((void *)scripts);
            free(palettes[0]);
            free(palettes);
            free(palCounts);
            free(palOffsets);
            Fail(err, errSize, "out of memory", 0, 0);
            return -1;
        }
        int outPos = 0;
        if (!hasPalCmd) {
            ACmd_GetPalette pc;
            memset(&pc, 0, sizeof(pc));
            pc.cmdId = ANIM_CMD__PALETTE;
            pc.palId = newPalId;
            pc.numColors = palCounts[0];
            pc.insertOffset = palOffsets[0];
            memcpy(&dst[outPos], &pc, sizeof(pc));
            outPos += 3;
        }
        for (int pos = 0; pos < origWords;) {
            int w = AnimCmdWords(&src[pos]);
            if (w == 0) {
                dst[outPos++] = src[pos];
                dst[outPos++] = (src[pos] == ANIM_CMD__JUMP_BACK) ? src[pos + 1] : 0;
                break;
            }
            if (src[pos] == ANIM_CMD__PALETTE) {
                ACmd_GetPalette pc;
                memcpy(&pc, &src[pos], sizeof(pc));
                pc.palId = newPalId;
                pc.numColors = palCounts[0];
                if (palDef->type == JSON_OBJECT && Json_Get(palDef, "offset") != NULL) {
                    pc.insertOffset = palOffsets[0];
                }
                memcpy(&dst[outPos], &pc, sizeof(pc));
            } else {
                memcpy(&dst[outPos], &src[pos], (size_t)w * sizeof(s32));
            }
            outPos += w;
            pos += w;
        }
        ownedScripts[ownedScriptCount++] = dst;
        scripts[v] = (const ACmd *)dst;
        scriptBytes += (size_t)(origWords + extra) * sizeof(s32);
    }
    for (int v = baseVariants; v < MOD_SPRITE_MAX_VARIANTS; v++) {
        scripts[v] = scripts[0];
    }

    AnimSlot *slot = &sSlots[slotIdx];
    memset(slot, 0, sizeof(*slot));
    slot->used = TRUE;
    slot->owned = TRUE;
    slot->sharesGeom = TRUE;
    slot->ownerMod = ownerMod;
    slot->tileSourceSlot = tileSource;
    slot->aliasSourceSlot = -1;
    if (tileSource >= 0) {
        AddSlotRef(tileSource);
    }
    slot->info = baseInfo;
    slot->info.animId = (u16)(MOD_SPRITE_ANIM_BASE + slotIdx);
    slot->info.variantCount = (u16)baseVariants;
    slot->info.paletteCount = 1;
    slot->palettes = palettes;
    slot->palCounts = palCounts;
    slot->palOffsets = palOffsets;
    slot->paletteCount = 1;
    slot->dims = (SpriteOffset *)sDimensions[baseAnimId];
    slot->oam = (u16 *)sOamData[baseAnimId];
    slot->scripts = scripts;
    slot->ownedScripts = ownedScripts;
    slot->ownedScriptCount = ownedScriptCount;
    slot->trackedBytes = 256u * sizeof(u16) + scriptBytes;
    sLiveBytes += slot->trackedBytes;

    int newAnim = MOD_SPRITE_ANIM_BASE + slotIdx;
    sAnimations[newAnim] = scripts;
    sDimensions[newAnim] = sDimensions[baseAnimId];
    sOamData[newAnim] = sOamData[baseAnimId];
    return newAnim;
}

/* ------------------------------------------------------------------ */
/* ROM animation replacement & restoration                             */
/* ------------------------------------------------------------------ */

typedef struct {
    int origFrameIdx;
    FrameBuild fb;
    u16 customPal[256];
    u16 customPalCount;
    u16 customPalOffset;
    bool8 hasCustomPal;
} RomFramePatch;

bool32 ModSprite_RestoreRom(int romAnimId)
{
    EnsureTables();
    if (romAnimId < 0 || romAnimId >= MOD_SPRITE_ANIM_BASE) {
        return FALSE;
    }
    RomReplaceInfo *r = &sRomReplaces[romAnimId];
    if (!r->active) {
        return FALSE;
    }
    sAnimations[romAnimId] = sOrigRomAnimations[romAnimId];
    sDimensions[romAnimId] = sOrigRomDimensions[romAnimId];
    sOamData[romAnimId] = sOrigRomOamData[romAnimId];
    int backing = r->backingSlot;
    memset(r, 0, sizeof(*r));
    r->backingSlot = -1;
    if (backing >= 0) {
        ReleaseSlotRef(backing);
    }
    return TRUE;
}

static bool32 ReplaceRomPerFrame(int romAnimId, const JsonValue *def, int ownerMod, const char *modRootDir, char *err, size_t errSize)
{
    const JsonValue *repMap = Json_Get(def, "replace_frames");
    if (repMap == NULL || repMap->type != JSON_OBJECT || repMap->count == 0) {
        return FailMsg(err, errSize, "replace_frames must be a non-empty object%s", "");
    }
    int bpp = Json_GetInt(def, "bpp", 4);
    if (bpp != 4 && bpp != 8) {
        return Fail(err, errSize, "bpp must be 4 or 8, got %d", bpp, 0);
    }

    const char *defaultSheetRel = Json_GetString(def, "sheet", NULL);
    ModImage defaultImg;
    memset(&defaultImg, 0, sizeof(defaultImg));
    bool32 haveDefaultImg = FALSE;
    if (defaultSheetRel != NULL) {
        char sheetPath[1536];
        if (!ResolveRootRel(modRootDir, defaultSheetRel, sheetPath, sizeof(sheetPath))) {
            return FailMsg(err, errSize, "invalid sheet path '%s'", defaultSheetRel);
        }
        if (!ModUtil_LoadPngIndexedStrict(sheetPath, bpp, &defaultImg, err, errSize)) {
            return FALSE;
        }
        haveDefaultImg = TRUE;
    }

    int romVariants = gAnimVariantCounts[romAnimId];
    if (romVariants <= 0 || sOrigRomAnimations[romAnimId] == NULL || sOrigRomDimensions[romAnimId] == NULL
        || sOrigRomOamData[romAnimId] == NULL) {
        ModUtil_FreeImage(&defaultImg);
        return Fail(err, errSize, "ROM animation %d cannot be patched per-frame", romAnimId, 0);
    }

    /* Find highest frame index and OAM footprint referenced by the original ROM animation. */
    int maxFrame = 0;
    for (int v = 0; v < romVariants; v++) {
        const s32 *cmd = (const s32 *)sOrigRomAnimations[romAnimId][v];
        for (int guard = 0; cmd != NULL && guard < 4096; guard++) {
            int words = AnimCmdWords(cmd);
            if (words == 0) {
                break;
            }
            if (cmd[0] >= 0 && cmd[1] > maxFrame) {
                maxFrame = cmd[1];
            }
            cmd += words;
        }
    }

    int patchCount = (int)repMap->count;
    RomFramePatch *patches = (RomFramePatch *)calloc((size_t)patchCount, sizeof(RomFramePatch));
    if (patches == NULL) {
        ModUtil_FreeImage(&defaultImg);
        return Fail(err, errSize, "out of memory", 0, 0);
    }

    const JsonValue *grid = Json_Get(def, "grid");
    if (grid != NULL && grid->type != JSON_OBJECT) {
        grid = NULL;
    }
    int gridW = Json_GetInt(grid, "w", 0);
    int gridH = Json_GetInt(grid, "h", 0);

    bool32 haveTopPal = FALSE;
    u16 topPal[256];
    u16 topPalCount = (u16)((bpp == 8) ? 256 : 16);
    u16 topPalOffset = (u16)Json_GetInt(def, "palette_offset", 0);
    const JsonValue *topPalSpec = Json_Get(def, "palette");
    if (topPalSpec != NULL && topPalSpec->type != JSON_NUMBER) {
        if (!ParsePaletteSpec(topPalSpec, bpp, modRootDir, topPal, &topPalCount, &topPalOffset, err, errSize)) {
            free(patches);
            ModUtil_FreeImage(&defaultImg);
            return FALSE;
        }
        haveTopPal = TRUE;
    }

    size_t tileSize = (bpp == 8) ? TILE_SIZE_8BPP : TILE_SIZE_4BPP;
    int totalNewParts = 0;
    u32 totalNewTiles = 0;
    int maxNewTileUnits = 0;
    int maxParts = 0;

    for (int p = 0; p < patchCount; p++) {
        const char *k = repMap->keys[p];
        const JsonValue *fj = repMap->items[p];
        if (k == NULL || fj == NULL) {
            goto fail_patches;
        }
        char *endPtr = NULL;
        long fIdx = strtol(k, &endPtr, 10);
        if (endPtr == k || *endPtr != '\0' || fIdx < 0 || fIdx > maxFrame) {
            Fail(err, errSize, "replace_frames key '%s' is outside frame range 0..%d", k ? (int)atoi(k) : -1, maxFrame);
            goto fail_patches;
        }
        patches[p].origFrameIdx = (int)fIdx;

        ModImage localImg;
        memset(&localImg, 0, sizeof(localImg));
        const ModImage *useImg = &defaultImg;
        const char *frameSheet = (fj->type == JSON_OBJECT) ? Json_GetString(fj, "sheet", NULL) : NULL;
        if (frameSheet != NULL) {
            char spath[1536];
            if (!ResolveRootRel(modRootDir, frameSheet, spath, sizeof(spath))
                || !ModUtil_LoadPngIndexedStrict(spath, bpp, &localImg, err, errSize)) {
                goto fail_patches;
            }
            useImg = &localImg;
        } else if (!haveDefaultImg) {
            FailMsg(err, errSize, "replace_frames requires top-level or per-frame \"sheet\"%s", "");
            goto fail_patches;
        }

        if (!ParseSingleFrameSpec(fj, grid, gridW, gridH, useImg, &patches[p].fb, (int)fIdx, err, errSize)) {
            ModUtil_FreeImage(&localImg);
            goto fail_patches;
        }

        int wTiles = (patches[p].fb.w + 7) / 8;
        int hTiles = (patches[p].fb.h + 7) / 8;
        SliceCtx ctx = { useImg, &patches[p].fb, (u8)bpp, (u8 *)calloc((size_t)wTiles * hTiles, tileSize), FALSE };
        if (ctx.tiles == NULL) {
            ModUtil_FreeImage(&localImg);
            Fail(err, errSize, "out of memory", 0, 0);
            goto fail_patches;
        }
        patches[p].fb.tiles = ctx.tiles;
        SliceRect(&ctx, 0, 0, wTiles, hTiles);
        if (ctx.overflow) {
            ModUtil_FreeImage(&localImg);
            Fail(err, errSize, "replacement frame %d needs too many OAM pieces or tiles", (int)fIdx, 0);
            goto fail_patches;
        }

        const JsonValue *fPal = (fj->type == JSON_OBJECT) ? Json_Get(fj, "palette") : NULL;
        if (fPal != NULL && fPal->type != JSON_NUMBER) {
            if (!ParsePaletteSpec(fPal, bpp, modRootDir, patches[p].customPal, &patches[p].customPalCount, &patches[p].customPalOffset, err,
                                  errSize)) {
                ModUtil_FreeImage(&localImg);
                goto fail_patches;
            }
            patches[p].hasCustomPal = TRUE;
        } else if (haveTopPal) {
            memcpy(patches[p].customPal, topPal, sizeof(topPal));
            patches[p].customPalCount = topPalCount;
            patches[p].customPalOffset = topPalOffset;
            patches[p].hasCustomPal = TRUE;
        } else if (frameSheet != NULL || (fj->type == JSON_OBJECT && Json_Get(fj, "use_sheet_palette") != NULL)) {
            int cnt = (useImg->paletteCount > 0 && useImg->paletteCount < ((bpp == 8) ? 256 : 16)) ? useImg->paletteCount
                                                                                                   : ((bpp == 8) ? 256 : 16);
            memcpy(patches[p].customPal, useImg->palette, (size_t)cnt * sizeof(u16));
            patches[p].customPalCount = (u16)((bpp == 8) ? 256 : 16);
            patches[p].customPalOffset = topPalOffset;
            patches[p].hasCustomPal = TRUE;
        }

        ModUtil_FreeImage(&localImg);
        totalNewParts += patches[p].fb.partCount;
        totalNewTiles += (u32)patches[p].fb.tileCount;
        if (patches[p].fb.tileCount > maxNewTileUnits) {
            maxNewTileUnits = patches[p].fb.tileCount;
        }
        if (patches[p].fb.partCount > maxParts) {
            maxParts = patches[p].fb.partCount;
        }
    }

    int slotIdx = AllocSlotIdx();
    if (slotIdx < 0) {
        Fail(err, errSize, "out of runtime animation ids", 0, 0);
        goto fail_patches;
    }

    int maxOamEnd = 0;
    for (int f = 0; f <= maxFrame; f++) {
        int end = (sOrigRomDimensions[romAnimId][f].oamIndex & 0x3FFF) + sOrigRomDimensions[romAnimId][f].numSubframes;
        if (end > maxOamEnd) {
            maxOamEnd = end;
        }
        if (sOrigRomDimensions[romAnimId][f].numSubframes > maxParts) {
            maxParts = sOrigRomDimensions[romAnimId][f].numSubframes;
        }
    }

    size_t tileBufBytes = (totalNewTiles > 0 ? totalNewTiles : 1u) * tileSize;
    u8 *tileBuf = (u8 *)calloc(tileBufBytes, 1);
    u32 *frameTileOffsets = (u32 *)calloc((size_t)patchCount, sizeof(u32));
    size_t dimsBytes = (size_t)(maxFrame + 1) * sizeof(SpriteOffset);
    SpriteOffset *dims = (SpriteOffset *)calloc((size_t)(maxFrame + 1), sizeof(SpriteOffset));
    size_t oamBytes = ((size_t)(maxOamEnd + totalNewParts) + 1u) * 3u * sizeof(u16);
    u16 *oam = (u16 *)calloc((size_t)(maxOamEnd + totalNewParts) + 1u, 3u * sizeof(u16));
    const ACmd **scripts = (const ACmd **)calloc(MOD_SPRITE_MAX_VARIANTS, sizeof(ACmd *));
    s32 **ownedScripts = (s32 **)calloc((size_t)romVariants, sizeof(s32 *));

    int customPalCount = 0;
    for (int p = 0; p < patchCount; p++) {
        if (patches[p].hasCustomPal) {
            customPalCount++;
        }
    }
    u16 **palettes = (customPalCount > 0) ? (u16 **)calloc((size_t)customPalCount, sizeof(u16 *)) : NULL;
    u16 *palCounts = (customPalCount > 0) ? (u16 *)calloc((size_t)customPalCount, sizeof(u16)) : NULL;
    u16 *palOffsets = (customPalCount > 0) ? (u16 *)calloc((size_t)customPalCount, sizeof(u16)) : NULL;

    if (tileBuf == NULL || frameTileOffsets == NULL || dims == NULL || oam == NULL || scripts == NULL || ownedScripts == NULL
        || (customPalCount > 0 && (palettes == NULL || palCounts == NULL || palOffsets == NULL))) {
        free(tileBuf);
        free(frameTileOffsets);
        free(dims);
        free(oam);
        free((void *)scripts);
        free(ownedScripts);
        free(palettes);
        free(palCounts);
        free(palOffsets);
        Fail(err, errSize, "out of memory", 0, 0);
        goto fail_patches;
    }

    memcpy(dims, sOrigRomDimensions[romAnimId], dimsBytes);
    if (maxOamEnd > 0) {
        memcpy(oam, sOrigRomOamData[romAnimId], (size_t)maxOamEnd * 3u * sizeof(u16));
    }

    u32 tileCursor = 0;
    int oamCursor = maxOamEnd;
    int palIdxCursor = 0;
    s32 patchPalIds[MOD_SPRITE_MAX_FRAMES];
    for (int p = 0; p < patchCount; p++) {
        frameTileOffsets[p] = tileCursor;
        if (patches[p].fb.tileCount > 0) {
            memcpy(&tileBuf[(size_t)tileCursor * tileSize], patches[p].fb.tiles, (size_t)patches[p].fb.tileCount * tileSize);
            patches[p].fb.tileIndex = EncodeTileIndex(slotIdx, p, (u8)bpp);
            tileCursor += (u32)patches[p].fb.tileCount;
        }
        int fIdx = patches[p].origFrameIdx;
        dims[fIdx].oamIndex = (u16)oamCursor;
        dims[fIdx].numSubframes = (u16)patches[p].fb.partCount;
        dims[fIdx].width = (u16)(((patches[p].fb.w + 7) / 8) * 8);
        dims[fIdx].height = (u16)(((patches[p].fb.h + 7) / 8) * 8);
        dims[fIdx].offsetX = (s16)patches[p].fb.anchorX;
        dims[fIdx].offsetY = (s16)patches[p].fb.anchorY;
        memcpy(&oam[oamCursor * 3], patches[p].fb.oam, (size_t)patches[p].fb.partCount * 3u * sizeof(u16));
        oamCursor += patches[p].fb.partCount;

        if (patches[p].hasCustomPal) {
            palettes[palIdxCursor] = (u16 *)calloc(256, sizeof(u16));
            memcpy(palettes[palIdxCursor], patches[p].customPal, 256u * sizeof(u16));
            palCounts[palIdxCursor] = patches[p].customPalCount;
            palOffsets[palIdxCursor] = patches[p].customPalOffset;
            patchPalIds[p] = EncodePalId(slotIdx, palIdxCursor);
            palIdxCursor++;
        } else {
            patchPalIds[p] = -1;
        }
    }

    size_t scriptBytes = 0;
    int ownedScriptCount = 0;
    for (int v = 0; v < romVariants; v++) {
        const s32 *orig = (const s32 *)sOrigRomAnimations[romAnimId][v];
        int origWords = CountVariantWords((const ACmd *)orig);
        int *offsetMap = (int *)calloc((size_t)origWords + 1, sizeof(int));

        /* Two passes: pass 0 measures words & builds offsetMap; pass 1 writes words. */
        s32 *dst = NULL;
        int finalWords = 0;
        for (int pass = 0; pass < 2; pass++) {
            s32 lastOrigPal[3] = { 0, 0, 0 };
            s32 lastOrigTiles[3] = { 0, 0, 0 };
            bool32 haveOrigPal = FALSE;
            bool32 haveOrigTiles = FALSE;
            bool32 activeCustomPal = FALSE;
            bool32 activeCustomTiles = FALSE;
            int outPos = 0;
            for (int pos = 0; pos < origWords;) {
                offsetMap[pos] = outPos;
                int w = AnimCmdWords(&orig[pos]);
                if (w == 0) {
                    if (orig[pos] == ANIM_CMD__JUMP_BACK) {
                        int targetOrig = pos - orig[pos + 1];
                        int targetNew = (targetOrig >= 0 && targetOrig < origWords) ? offsetMap[targetOrig] : 0;
                        if (pass == 1) {
                            dst[outPos] = ANIM_CMD__JUMP_BACK;
                            dst[outPos + 1] = outPos - targetNew;
                        }
                        outPos += 2;
                    } else {
                        if (pass == 1) {
                            dst[outPos] = ANIM_CMD__END;
                            dst[outPos + 1] = 0;
                        }
                        outPos += 2;
                    }
                    break;
                }
                if (orig[pos] == ANIM_CMD__PALETTE) {
                    memcpy(lastOrigPal, &orig[pos], sizeof(lastOrigPal));
                    haveOrigPal = TRUE;
                    activeCustomPal = FALSE;
                    if (pass == 1) {
                        memcpy(&dst[outPos], &orig[pos], 3u * sizeof(s32));
                    }
                    outPos += 3;
                } else if (orig[pos] == ANIM_CMD__TILES) {
                    memcpy(lastOrigTiles, &orig[pos], sizeof(lastOrigTiles));
                    haveOrigTiles = TRUE;
                    activeCustomTiles = FALSE;
                    if (pass == 1) {
                        memcpy(&dst[outPos], &orig[pos], 3u * sizeof(s32));
                    }
                    outPos += 3;
                } else if (orig[pos] >= 0) {
                    int fIdx = orig[pos + 1];
                    int match = -1;
                    for (int p = 0; p < patchCount; p++) {
                        if (patches[p].origFrameIdx == fIdx) {
                            match = p;
                            break;
                        }
                    }
                    if (match >= 0) {
                        const RomFramePatch *rp = &patches[match];
                        if (rp->hasCustomPal) {
                            if (pass == 1) {
                                ACmd_GetPalette pc;
                                memset(&pc, 0, sizeof(pc));
                                pc.cmdId = ANIM_CMD__PALETTE;
                                pc.palId = patchPalIds[match];
                                pc.numColors = rp->customPalCount;
                                pc.insertOffset = rp->customPalOffset;
                                memcpy(&dst[outPos], &pc, sizeof(pc));
                            }
                            outPos += 3;
                            activeCustomPal = TRUE;
                        }
                        if (rp->fb.tileCount > 0) {
                            if (pass == 1) {
                                ACmd_GetTiles tc = { ANIM_CMD__TILES, rp->fb.tileIndex, (u32)rp->fb.tileCount };
                                memcpy(&dst[outPos], &tc, sizeof(tc));
                            }
                            outPos += 3;
                            activeCustomTiles = TRUE;
                        }
                        if (pass == 1) {
                            dst[outPos] = rp->fb.hasDuration ? rp->fb.duration : orig[pos];
                            dst[outPos + 1] = fIdx;
                        }
                        outPos += 2;
                    } else {
                        if (activeCustomPal && haveOrigPal) {
                            if (pass == 1) {
                                memcpy(&dst[outPos], lastOrigPal, sizeof(lastOrigPal));
                            }
                            outPos += 3;
                            activeCustomPal = FALSE;
                        }
                        if (activeCustomTiles && haveOrigTiles) {
                            if (pass == 1) {
                                memcpy(&dst[outPos], lastOrigTiles, sizeof(lastOrigTiles));
                            }
                            outPos += 3;
                            activeCustomTiles = FALSE;
                        }
                        if (pass == 1) {
                            dst[outPos] = orig[pos];
                            dst[outPos + 1] = orig[pos + 1];
                        }
                        outPos += 2;
                    }
                } else {
                    if (pass == 1) {
                        memcpy(&dst[outPos], &orig[pos], (size_t)w * sizeof(s32));
                    }
                    outPos += w;
                }
                pos += w;
            }
            if (pass == 0) {
                finalWords = outPos;
                dst = (s32 *)calloc((size_t)finalWords, sizeof(s32));
            }
        }
        free(offsetMap);
        ownedScripts[ownedScriptCount++] = dst;
        scripts[v] = (const ACmd *)dst;
        scriptBytes += (size_t)finalWords * sizeof(s32);
    }
    for (int v = romVariants; v < MOD_SPRITE_MAX_VARIANTS; v++) {
        scripts[v] = scripts[0];
    }

    u16 origMaxTiles = RomAnimMaxTiles(romAnimId);
    u16 newMaxTiles = (u16)((bpp == 8) ? (maxNewTileUnits * 2) : maxNewTileUnits);
    AnimSlot *slot = &sSlots[slotIdx];
    memset(slot, 0, sizeof(*slot));
    slot->used = TRUE;
    slot->owned = TRUE;
    slot->ownerMod = ownerMod;
    slot->tileSourceSlot = -1;
    slot->aliasSourceSlot = -1;
    slot->info.animId = (u16)(MOD_SPRITE_ANIM_BASE + slotIdx);
    slot->info.frameCount = (u16)(maxFrame + 1);
    slot->info.variantCount = (u16)romVariants;
    slot->info.maxTiles = (newMaxTiles > origMaxTiles) ? newMaxTiles : origMaxTiles;
    slot->info.maxParts = (u16)maxParts;
    slot->info.bpp = (u8)bpp;
    slot->info.paletteCount = (u8)customPalCount;
    slot->tileBuf = tileBuf;
    slot->tileBufBytes = tileBufBytes;
    slot->frameTileOffsets = frameTileOffsets;
    slot->frameTileOffsetCount = (u16)patchCount;
    slot->palettes = palettes;
    slot->palCounts = palCounts;
    slot->palOffsets = palOffsets;
    slot->paletteCount = customPalCount;
    slot->dims = dims;
    slot->dimsBytes = dimsBytes;
    slot->oam = oam;
    slot->oamBytes = oamBytes;
    slot->scripts = scripts;
    slot->ownedScripts = ownedScripts;
    slot->ownedScriptCount = ownedScriptCount;
    slot->trackedBytes = tileBufBytes + (size_t)patchCount * sizeof(u32) + (size_t)customPalCount * 256u * sizeof(u16) + dimsBytes
                         + oamBytes + scriptBytes;
    sLiveBytes += slot->trackedBytes;

    int backAnimId = MOD_SPRITE_ANIM_BASE + slotIdx;
    sAnimations[backAnimId] = scripts;
    sDimensions[backAnimId] = dims;
    sOamData[backAnimId] = oam;

    ModSprite_RestoreRom(romAnimId);
    sAnimations[romAnimId] = scripts;
    sDimensions[romAnimId] = dims;
    sOamData[romAnimId] = oam;
    sRomReplaces[romAnimId].active = TRUE;
    sRomReplaces[romAnimId].ownerMod = ownerMod;
    sRomReplaces[romAnimId].backingSlot = slotIdx;
    sRomReplaces[romAnimId].variantCount = (u16)romVariants;
    AddSlotRef(slotIdx);

    for (int p = 0; p < patchCount; p++) {
        free(patches[p].fb.tiles);
    }
    free(patches);
    ModUtil_FreeImage(&defaultImg);
    return TRUE;

fail_patches:
    for (int p = 0; p < patchCount; p++) {
        free(patches[p].fb.tiles);
    }
    free(patches);
    ModUtil_FreeImage(&defaultImg);
    return FALSE;
}

bool32 ModSprite_ReplaceRom(int romAnimId, const JsonValue *defOrNull, int existingAnimId, int ownerMod, const char *modRootDir,
                            char *err, size_t errSize)
{
    EnsureTables();
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (romAnimId < 0 || romAnimId >= MOD_SPRITE_ANIM_BASE) {
        return Fail(err, errSize, "ROM animation id %d out of range (0..%d)", romAnimId, MOD_SPRITE_ANIM_BASE - 1);
    }

    if (defOrNull != NULL && Json_Get(defOrNull, "replace_frames") != NULL) {
        return ReplaceRomPerFrame(romAnimId, defOrNull, ownerMod, modRootDir, err, errSize);
    }

    int srcAnim = existingAnimId;
    if (srcAnim < 0 && defOrNull != NULL) {
        const char *sheetRel = Json_GetString(defOrNull, "sheet", NULL);
        char sheetPath[1536];
        if (sheetRel == NULL || !ResolveRootRel(modRootDir, sheetRel, sheetPath, sizeof(sheetPath))) {
            return FailMsg(err, errSize, "replace() sheet must be a valid .png path inside the mod%s", "");
        }
        srcAnim = ModSprite_LoadEx(defOrNull, sheetPath, ownerMod, modRootDir, err, errSize);
        if (srcAnim < 0) {
            return FALSE;
        }
    }
    if (srcAnim < 0 || srcAnim >= MOD_SPRITE_ANIM_END) {
        return Fail(err, errSize, "replace() invalid replacement animation %d", srcAnim, 0);
    }

    int backingSlot = -1;
    if (srcAnim >= MOD_SPRITE_ANIM_BASE) {
        backingSlot = srcAnim - MOD_SPRITE_ANIM_BASE;
        if (!sSlots[backingSlot].used || sSlots[backingSlot].pendingFree) {
            return Fail(err, errSize, "replacement animation %d is not loaded", srcAnim, 0);
        }
    }
    int variants = ModSprite_VariantCount(srcAnim);
    if (variants <= 0) {
        return Fail(err, errSize, "replacement animation %d has no variants", srcAnim, 0);
    }

    ModSprite_RestoreRom(romAnimId);
    sAnimations[romAnimId] = (srcAnim < MOD_SPRITE_ANIM_BASE) ? sOrigRomAnimations[srcAnim] : sAnimations[srcAnim];
    sDimensions[romAnimId] = (srcAnim < MOD_SPRITE_ANIM_BASE) ? sOrigRomDimensions[srcAnim] : sDimensions[srcAnim];
    sOamData[romAnimId] = (srcAnim < MOD_SPRITE_ANIM_BASE) ? sOrigRomOamData[srcAnim] : sOamData[srcAnim];
    sRomReplaces[romAnimId].active = TRUE;
    sRomReplaces[romAnimId].ownerMod = ownerMod;
    sRomReplaces[romAnimId].backingSlot = backingSlot;
    sRomReplaces[romAnimId].variantCount = (u16)variants;
    if (backingSlot >= 0) {
        AddSlotRef(backingSlot);
    }
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Managed Lua sprite instances                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    bool8 active;
    bool8 visible;
    bool8 worldSpace;
    bool8 flipH;
    bool8 flipV;
    bool8 needsReupload;
    u8 priority;
    u8 oamOrder;
    s8 fixedPalBank; /* -1 = auto managed, 0..15 = explicit */
    u8 activePalBank;
    int ownerMod;
    int slotRef; /* >= 0 if holding a ref on an AnimSlot */
    u32 generation;
    f32 x;
    f32 y;
    f32 speed;
    f32 rotation;
    f32 scaleX;
    f32 scaleY;
    u16 anim;
    u8 variant;
    void *vramTiles;
    u32 vramEpoch;
    void *vramHeapStart;
    u16 vramTileCapacity;
    Sprite s;
    Hitbox extraHitboxes[15];
} ModSpriteInstance;

static ModSpriteInstance sInstances[MOD_SPRITE_MAX_INSTANCES];
static u32 sNextGen = 1;
static u8 sManagedPalRotor = 0;

static void AttachSlotRefForAnim(ModSpriteInstance *inst, u16 animId)
{
    int oldRef = inst->slotRef;
    inst->slotRef = -1;
    if (animId >= MOD_SPRITE_ANIM_BASE && animId < MOD_SPRITE_ANIM_END) {
        int sIdx = (int)animId - MOD_SPRITE_ANIM_BASE;
        if (sSlots[sIdx].used) {
            inst->slotRef = sIdx;
            AddSlotRef(sIdx);
        }
    } else if (animId < MOD_SPRITE_ANIM_BASE && sRomReplaces[animId].active && sRomReplaces[animId].backingSlot >= 0) {
        int sIdx = sRomReplaces[animId].backingSlot;
        if (sSlots[sIdx].used) {
            inst->slotRef = sIdx;
            AddSlotRef(sIdx);
        }
    }
    if (oldRef >= 0) {
        ReleaseSlotRef(oldRef);
    }
}

static bool32 AnimIs8bpp(u16 animId, u8 variant)
{
    ModSpriteInfo info;
    if (ModSprite_GetInfo(animId, &info)) {
        return (info.bpp == 8);
    }
    if (animId < MOD_SPRITE_ANIM_END && sAnimations[animId] != NULL && variant < ModSprite_VariantCount(animId)) {
        const s32 *cmd = (const s32 *)sAnimations[animId][variant];
        for (int g = 0; cmd != NULL && g < 256; g++) {
            if (cmd[0] == ANIM_CMD__TILES) {
                return (cmd[1] < 0);
            }
            int w = AnimCmdWords(cmd);
            if (w == 0) {
                break;
            }
            cmd += w;
        }
    }
    return FALSE;
}

static u8 PickManagedPalBank(const ModSpriteInstance *inst)
{
    if (AnimIs8bpp(inst->anim, inst->variant)) {
        return 0;
    }
    if (inst->fixedPalBank >= 0 && inst->fixedPalBank < 16) {
        return (u8)inst->fixedPalBank;
    }
    /* Allocate from upper OBJ banks 15..12 without disturbing player/HUD banks. */
    static const u8 kManagedBanks[4] = { 15, 14, 13, 12 };
    u8 bank = kManagedBanks[sManagedPalRotor % 4u];
    sManagedPalRotor++;
    return bank;
}

static void ReuploadCurrentTilesAndPalette(ModSpriteInstance *inst)
{
    if (inst->s.anim >= MOD_SPRITE_ANIM_END || sAnimations[inst->s.anim] == NULL) {
        return;
    }
    int variants = ModSprite_VariantCount(inst->s.anim);
    if (inst->s.variant >= variants) {
        return;
    }
    const s32 *script = (const s32 *)sAnimations[inst->s.anim][inst->s.variant];
    const s32 *lastPal = NULL;
    const s32 *lastTiles = NULL;
    int limit = (int)inst->s.animCursor;
    for (int pos = 0; pos < limit;) {
        if (script[pos] == ANIM_CMD__PALETTE) {
            lastPal = &script[pos];
        } else if (script[pos] == ANIM_CMD__TILES) {
            lastTiles = &script[pos];
        }
        int w = AnimCmdWords(&script[pos]);
        if (w == 0) {
            break;
        }
        pos += w;
    }
    if (lastPal != NULL) {
        const ACmd_GetPalette *pc = (const ACmd_GetPalette *)lastPal;
        const u16 *palSrc = ModSprite_Palette(pc->palId);
        if (palSrc != NULL) {
            DmaCopy16(3, palSrc, &gObjPalette[inst->s.palId * PALETTE_LEN_4BPP + pc->insertOffset], pc->numColors * 2);
            gFlags |= FLAGS_UPDATE_SPRITE_PALETTES;
        }
    }
    if (lastTiles != NULL && inst->s.tiles != NULL && inst->s.tiles != ewram_end) {
        const ACmd_GetTiles *tc = (const ACmd_GetTiles *)lastTiles;
        const void *src = NULL;
        u16 copySize = 0;
        if (tc->tileIndex < 0) {
            src = ModSprite_Tiles8bpp((s32)((u32)tc->tileIndex & 0x7FFFFFFFu));
            copySize = (u16)(tc->numTilesToCopy * TILE_SIZE_8BPP);
        } else {
            src = ModSprite_Tiles4bpp(tc->tileIndex);
            copySize = (u16)(tc->numTilesToCopy * TILE_SIZE_4BPP);
        }
        ADD_TO_GRAPHICS_QUEUE(src, inst->s.tiles, copySize);
    }
}

int ModSprite_SpawnInstance(int animId, int ownerMod, u32 *outGen, char *err, size_t errSize)
{
    EnsureTables();
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (animId < 0 || animId >= MOD_SPRITE_ANIM_END || ModSprite_VariantCount(animId) <= 0) {
        Fail(err, errSize, "sa3.sprites.spawn: unknown animation %d", animId, 0);
        return -1;
    }
    int slot = -1;
    for (int i = 0; i < MOD_SPRITE_MAX_INSTANCES; i++) {
        if (!sInstances[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        Fail(err, errSize, "sa3.sprites.spawn: too many sprite instances (max %d)", MOD_SPRITE_MAX_INSTANCES, 0);
        return -1;
    }

    ModSpriteInstance *inst = &sInstances[slot];
    memset(inst, 0, sizeof(*inst));
    inst->active = TRUE;
    inst->visible = TRUE;
    inst->worldSpace = TRUE;
    inst->priority = 2;
    inst->oamOrder = 16;
    inst->fixedPalBank = -1;
    inst->ownerMod = ownerMod;
    inst->slotRef = -1;
    inst->generation = sNextGen++;
    if (sNextGen == 0) {
        sNextGen = 1;
    }
    inst->speed = 1.0f;
    inst->scaleX = 1.0f;
    inst->scaleY = 1.0f;
    inst->anim = (u16)animId;
    inst->variant = 0;

    AttachSlotRefForAnim(inst, (u16)animId);
    inst->activePalBank = PickManagedPalBank(inst);

    inst->s.anim = (u16)animId;
    inst->s.prevAnim = 0xFFFF;
    inst->s.variant = 0;
    inst->s.prevVariant = 0xFF;
    inst->s.frameNum = 0;
    inst->s.animSpeed = SPRITE_ANIM_SPEED(1.0f);
    inst->s.palId = inst->activePalBank;
    inst->s.oamFlags = SPRITE_OAM_ORDER(inst->oamOrder);
    inst->s.frameFlags = SPRITE_FLAG(PRIORITY, inst->priority);
    for (int h = 0; h < 16; h++) {
        inst->s.hitboxes[h].index = -1;
    }

    if (outGen != NULL) {
        *outGen = inst->generation;
    }
    return slot;
}

static ModSpriteInstance *ResolveInstance(int idx, u32 gen)
{
    if (idx < 0 || idx >= MOD_SPRITE_MAX_INSTANCES) {
        return NULL;
    }
    ModSpriteInstance *inst = &sInstances[idx];
    if (!inst->active || inst->generation != gen) {
        return NULL;
    }
    return inst;
}

bool32 ModSprite_IsInstanceValid(int idx, u32 gen) { return ResolveInstance(idx, gen) != NULL; }

bool32 ModSprite_GetInstanceState(int idx, u32 gen, ModSpriteInstanceState *out)
{
    const ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || out == NULL) {
        return FALSE;
    }
    out->valid = TRUE;
    out->visible = inst->visible;
    out->worldSpace = inst->worldSpace;
    out->flipH = inst->flipH;
    out->flipV = inst->flipV;
    out->priority = inst->priority;
    out->oamOrder = inst->oamOrder;
    out->palette = inst->fixedPalBank;
    out->variant = inst->variant;
    out->anim = inst->anim;
    out->x = inst->x;
    out->y = inst->y;
    out->speed = inst->speed;
    out->rotation = inst->rotation;
    out->scaleX = inst->scaleX;
    out->scaleY = inst->scaleY;
    return TRUE;
}

bool32 ModSprite_SetInstanceState(int idx, u32 gen, const ModSpriteInstanceState *in, char *err, size_t errSize)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || in == NULL) {
        return FailMsg(err, errSize, "sprite instance has been destroyed%s", "");
    }
    if (in->anim != inst->anim) {
        if (ModSprite_VariantCount(in->anim) <= 0) {
            return Fail(err, errSize, "unknown animation %d", in->anim, 0);
        }
        inst->anim = in->anim;
        inst->s.anim = in->anim;
        inst->s.prevAnim = 0xFFFF;
        inst->s.prevVariant = 0xFF;
        inst->s.animCursor = 0;
        inst->s.qAnimDelay = 0;
        AttachSlotRefForAnim(inst, in->anim);
        if (inst->fixedPalBank < 0) {
            inst->activePalBank = PickManagedPalBank(inst);
        }
    }
    if (in->variant != inst->variant) {
        if (in->variant >= ModSprite_VariantCount(inst->anim)) {
            return Fail(err, errSize, "variant %d out of range for animation %d", in->variant, inst->anim);
        }
        inst->variant = in->variant;
        inst->s.variant = in->variant;
        inst->s.prevVariant = 0xFF;
        inst->s.animCursor = 0;
        inst->s.qAnimDelay = 0;
    }
    if (in->palette != inst->fixedPalBank) {
        inst->fixedPalBank = in->palette;
        inst->activePalBank = (in->palette >= 0) ? (u8)(in->palette & 0xF) : PickManagedPalBank(inst);
        inst->needsReupload = TRUE;
    }
    inst->visible = in->visible;
    inst->worldSpace = in->worldSpace;
    inst->flipH = in->flipH;
    inst->flipV = in->flipV;
    inst->priority = (u8)(in->priority & 3u);
    inst->oamOrder = (u8)(in->oamOrder & 31u);
    inst->x = in->x;
    inst->y = in->y;
    inst->speed = (in->speed < 0.0f) ? 0.0f : (in->speed > 15.0f) ? 15.0f : in->speed;
    inst->rotation = in->rotation;
    inst->scaleX = in->scaleX;
    inst->scaleY = in->scaleY;
    return TRUE;
}

bool32 ModSprite_ResetInstanceAnim(int idx, u32 gen)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL) {
        return FALSE;
    }
    inst->s.prevAnim = 0xFFFF;
    inst->s.prevVariant = 0xFF;
    inst->s.animCursor = 0;
    inst->s.qAnimDelay = 0;
    SPRITE_FLAG_CLEAR(&inst->s, ANIM_OVER);
    return TRUE;
}

bool32 ModSprite_DestroyInstance(int idx, u32 gen)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL) {
        return FALSE;
    }
    if (inst->vramTiles != NULL && inst->vramTiles != ewram_end && inst->vramEpoch == gVramHeapEpoch
        && inst->vramHeapStart == gVramHeapStartAddr) {
        VramFree(inst->vramTiles);
    }
    int oldRef = inst->slotRef;
    memset(inst, 0, sizeof(*inst));
    inst->slotRef = -1;
    if (oldRef >= 0) {
        ReleaseSlotRef(oldRef);
    }
    return TRUE;
}

bool32 ModSprite_GetInstanceHitbox(int idx, u32 gen, int slot, Hitbox *out)
{
    const ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || out == NULL || slot < 0 || slot >= 16) {
        return FALSE;
    }
    *out = inst->s.hitboxes[slot];
    return HITBOX_IS_ACTIVE(*out);
}

void ModSprite_UpdateInstances(void)
{
    EnsureTables();
    if (gRefSpriteTables == NULL || (gFlags & FLAGS_PAUSE_GAME)) {
        return;
    }

    for (int i = 0; i < MOD_SPRITE_MAX_INSTANCES; i++) {
        ModSpriteInstance *inst = &sInstances[i];
        if (!inst->active) {
            continue;
        }
        if (inst->anim >= MOD_SPRITE_ANIM_END || ModSprite_VariantCount(inst->anim) <= 0) {
            continue;
        }

        u16 neededTiles = ModSprite_MaxTiles(inst->anim);
        if (neededTiles == 0) {
            neededTiles = 64;
        }
        if (inst->vramTiles == NULL || inst->vramTiles == ewram_end || inst->vramEpoch != gVramHeapEpoch
            || inst->vramHeapStart != gVramHeapStartAddr || inst->vramTileCapacity < neededTiles) {
            if (inst->vramTiles != NULL && inst->vramTiles != ewram_end && inst->vramEpoch == gVramHeapEpoch
                && inst->vramHeapStart == gVramHeapStartAddr) {
                VramFree(inst->vramTiles);
            }
            inst->vramTiles = VramMalloc(neededTiles);
            inst->vramEpoch = gVramHeapEpoch;
            inst->vramHeapStart = gVramHeapStartAddr;
            inst->vramTileCapacity = (inst->vramTiles != NULL && inst->vramTiles != ewram_end) ? neededTiles : 0;
            inst->s.tiles = inst->vramTiles;
            if (inst->s.prevVariant != 0xFF) {
                inst->needsReupload = TRUE;
            }
        }

        if (inst->s.tiles == NULL || inst->s.tiles == ewram_end) {
            continue;
        }

        inst->s.palId = AnimIs8bpp(inst->anim, inst->variant) ? 0 : inst->activePalBank;
        inst->s.oamFlags = SPRITE_OAM_ORDER(inst->oamOrder);
        SPRITE_FLAG_CLEAR(&inst->s, PRIORITY);
        SPRITE_FLAG_SET_VALUE(&inst->s, PRIORITY, inst->priority);
        inst->s.animSpeed = (u8)SPRITE_ANIM_SPEED(inst->speed);

        if (inst->needsReupload) {
            ReuploadCurrentTilesAndPalette(inst);
            inst->needsReupload = FALSE;
        }

        if (inst->speed > 0.0f || inst->s.prevVariant == 0xFF || inst->s.prevAnim != inst->s.anim) {
            s16 preX = inst->s.x;
            s16 preY = inst->s.y;
            u32 prePrio = SPRITE_FLAG_GET(&inst->s, PRIORITY);
            u16 preOamOrder = GET_SPRITE_OAM_ORDER(&inst->s);
            UpdateSpriteAnimation(&inst->s);
            if (inst->s.x != preX || inst->s.y != preY) {
                inst->x += (f32)(inst->s.x - preX);
                inst->y += (f32)(inst->s.y - preY);
            }
            if (SPRITE_FLAG_GET(&inst->s, PRIORITY) != prePrio) {
                inst->priority = (u8)SPRITE_FLAG_GET(&inst->s, PRIORITY);
            }
            if (GET_SPRITE_OAM_ORDER(&inst->s) != preOamOrder) {
                inst->oamOrder = (u8)GET_SPRITE_OAM_ORDER(&inst->s);
            }
        }

        if (inst->s.anim != inst->anim) {
            inst->anim = inst->s.anim;
            AttachSlotRefForAnim(inst, inst->anim);
        }
        inst->variant = inst->s.variant;

        if (!inst->visible || inst->s.frameNum == (u32)-1) {
            continue;
        }

        s32 sx = (s32)lroundf(inst->x);
        s32 sy = (s32)lroundf(inst->y);
        if (inst->worldSpace) {
            sx -= gCamera.x;
            sy -= gCamera.y;
        }

        bool32 useAffine = (inst->rotation != 0.0f || inst->scaleX != 1.0f || inst->scaleY != 1.0f);
        if (useAffine) {
            if (fabsf(inst->scaleX) < 0.05f || fabsf(inst->scaleY) < 0.05f || gNextFreeAffineIndex >= 32) {
                continue;
            }
            u16 affIdx = gNextFreeAffineIndex++;
            SPRITE_FLAG_CLEAR(&inst->s, X_FLIP);
            SPRITE_FLAG_CLEAR(&inst->s, Y_FLIP);
            SPRITE_FLAG_CLEAR(&inst->s, ROT_SCALE);
            SPRITE_FLAG_SET_VALUE(&inst->s, ROT_SCALE, affIdx);
            SPRITE_FLAG_SET(&inst->s, ROT_SCALE_ENABLE);
            SPRITE_FLAG_SET(&inst->s, ROT_SCALE_DOUBLE_SIZE);

            SpriteTransform tf;
            tf.rotation = (u16)(((int)lroundf(inst->rotation * 1024.0f / 360.0f)) & 1023);
            tf.qScaleX = (s16)lroundf((inst->flipH ? -inst->scaleX : inst->scaleX) * 256.0f);
            tf.qScaleY = (s16)lroundf((inst->flipV ? -inst->scaleY : inst->scaleY) * 256.0f);
            tf.x = (s16)sx;
            tf.y = (s16)sy;
            TransformSprite(&inst->s, &tf);
            DisplaySprite(&inst->s);
        } else {
            SPRITE_FLAG_CLEAR(&inst->s, ROT_SCALE_ENABLE);
            SPRITE_FLAG_CLEAR(&inst->s, ROT_SCALE_DOUBLE_SIZE);
            SPRITE_FLAG_CLEAR(&inst->s, ROT_SCALE);
            if (inst->flipH) {
                SPRITE_FLAG_SET(&inst->s, X_FLIP);
            } else {
                SPRITE_FLAG_CLEAR(&inst->s, X_FLIP);
            }
            if (inst->flipV) {
                SPRITE_FLAG_SET(&inst->s, Y_FLIP);
            } else {
                SPRITE_FLAG_CLEAR(&inst->s, Y_FLIP);
            }
            inst->s.x = (s16)sx;
            inst->s.y = (s16)sy;
            DisplaySprite(&inst->s);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Lifecycle & diagnostics                                             */
/* ------------------------------------------------------------------ */

void ModSprite_ResetForReload(void)
{
    EnsureTables();
    for (int i = 0; i < MOD_SPRITE_MAX_INSTANCES; i++) {
        if (sInstances[i].active) {
            ModSprite_DestroyInstance(i, sInstances[i].generation);
        }
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_BASE; i++) {
        if (sRomReplaces[i].active) {
            ModSprite_RestoreRom(i);
        }
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used && !sSlots[i].owned) {
            sSlots[i].refCount = 0;
            FreeAnimSlot(i);
        }
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used) {
            sSlots[i].pendingFree = TRUE;
            if (sSlots[i].refCount == 0) {
                FreeAnimSlot(i);
            }
        }
    }
    /* Second pass for any parent slots whose children just released them. */
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used && sSlots[i].pendingFree && sSlots[i].refCount == 0) {
            FreeAnimSlot(i);
        }
    }
    sManagedPalRotor = 0;
}

void ModSprite_Shutdown(void)
{
    if (!sTablesReady) {
        return;
    }
    ModSprite_ResetForReload();
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used) {
            sSlots[i].refCount = 0;
            sSlots[i].pendingFree = FALSE;
            FreeAnimSlot(i);
        }
    }
    free(sTables);
    sTables = NULL;
    sTablesReady = FALSE;
    sLiveBytes = 0;
}

void ModSprite_GetStats(ModSpriteStats *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < MOD_SPRITE_ANIM_COUNT; i++) {
        if (sSlots[i].used && !sSlots[i].pendingFree) {
            out->activeSlots++;
        }
    }
    for (int i = 0; i < MOD_SPRITE_MAX_INSTANCES; i++) {
        if (sInstances[i].active) {
            out->activeInstances++;
        }
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_BASE; i++) {
        if (sRomReplaces[i].active) {
            out->activeRomReplaces++;
        }
    }
    out->liveBytes = sLiveBytes;
}
