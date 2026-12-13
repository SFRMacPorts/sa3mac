#ifndef GUARD_PLATFORM_SHARED_MOD_SPRITES_H
#define GUARD_PLATFORM_SHARED_MOD_SPRITES_H

/*
 * Runtime sprite animations and managed sprite instances.
 *
 * The engine's sprite tables are extended past the ROM's NUM_SPRITE_ANIMATIONS: a mod's
 * .png sheet + frame description (4bpp or 8bpp, multi-palette, full ACmd set) is sliced
 * into GBA OAM pieces and tiles, and a normal animation script (ACmd) is generated for it.
 * The result is an ordinary anim id that src/sprite.c renders through the regular OAM pipeline.
 */

#include "global.h"
#include "core.h"
#include "data/sprite_data.h"
#include "platform/shared/json_lite.h"

#define MOD_SPRITE_ANIM_BASE  NUM_SPRITE_ANIMATIONS
#define MOD_SPRITE_ANIM_COUNT 8192
#define MOD_SPRITE_ANIM_END   (MOD_SPRITE_ANIM_BASE + MOD_SPRITE_ANIM_COUNT)

/* Tile / palette ids used by generated scripts (far above anything in the ROM). */
#define MOD_SPRITE_TILE_BASE 0x01000000
#define MOD_SPRITE_PAL_BASE  0x00100000

#define MOD_SPRITE_MAX_FRAMES      1024
#define MOD_SPRITE_MAX_VARIANTS    32
#define MOD_SPRITE_MAX_PALETTES    32
#define MOD_SPRITE_MAX_FRAME_SIZE  256
#define MOD_SPRITE_MAX_FRAME_PARTS 64
#define MOD_SPRITE_MAX_INSTANCES   128

typedef struct {
    u16 animId;
    u16 frameCount;
    u16 variantCount;
    u16 maxTiles; /* 4bpp VRAM tile slots a Sprite showing this animation must allocate */
    u16 maxParts; /* most OAM entries any frame uses */
    u8 bpp;       /* 4 or 8 */
    u8 paletteCount;
    bool8 replaced;
} ModSpriteInfo;

typedef struct {
    int activeSlots;
    int activeInstances;
    int activeRomReplaces;
    size_t liveBytes;
} ModSpriteStats;

typedef struct {
    bool8 valid;
    bool8 visible;
    bool8 worldSpace;
    bool8 flipH;
    bool8 flipV;
    u8 priority;
    u8 oamOrder;
    s8 palette;
    u8 variant;
    u16 anim;
    f32 x;
    f32 y;
    f32 speed;
    f32 rotation;
    f32 scaleX;
    f32 scaleY;
} ModSpriteInstanceState;

/* The sprite tables the engine should use (ROM tables + runtime animations). */
const SpriteTables *ModSprite_GetTables(void);

/*
 * Loads a sheet described by `def` (see docs/MODDING_LUA.md section 12); `sheetPath` is the
 * resolved .png path. Returns the new anim id, or -1 with a message in err. Loading the same
 * unchanged sheet + description again returns the same id.
 */
int ModSprite_Load(const JsonValue *def, const char *sheetPath, char *err, size_t errSize);
int ModSprite_LoadEx(const JsonValue *def, const char *sheetPath, int ownerMod, const char *modRootDir, char *err, size_t errSize);
int ModSprite_Recolor(int baseAnimId, const JsonValue *palDef, int ownerMod, const char *modRootDir, char *err, size_t errSize);
bool32 ModSprite_ReplaceRom(int romAnimId, const JsonValue *defOrNull, int existingAnimId, int ownerMod, const char *modRootDir,
                            char *err, size_t errSize);
bool32 ModSprite_RestoreRom(int romAnimId);
bool32 ModSprite_GetInfo(int animId, ModSpriteInfo *out);

/* A contiguous block of `count` anim ids that alias (or later replace) other animations. */
int ModSprite_AllocBlock(int count);
/* Makes anim id `dst` render exactly like `src` (vanilla or runtime). */
bool32 ModSprite_Alias(int dst, int src);
/* Most 4bpp VRAM tile slots any frame of an animation needs; 0 if unknown. */
u16 ModSprite_MaxTiles(int animId);
/* Variants of any animation, game or mod (0: no such animation). */
int ModSprite_VariantCount(int animId);

const u8 *ModSprite_CustomTiles(s32 tileIndex);
const u8 *ModSprite_CustomTiles8bpp(s32 tileIndex);
const u16 *ModSprite_CustomPalette(s32 palId);

static inline const u8 *ModSprite_Tiles4bpp(s32 tileIndex)
{
    if (tileIndex >= MOD_SPRITE_TILE_BASE) {
        return ModSprite_CustomTiles(tileIndex);
    }
    return &gRefSpriteTables->tiles_4bpp[tileIndex * TILE_SIZE_4BPP];
}

static inline const u8 *ModSprite_Tiles8bpp(s32 tileIndex)
{
    if (tileIndex >= MOD_SPRITE_TILE_BASE) {
        return ModSprite_CustomTiles8bpp(tileIndex);
    }
    return &gRefSpriteTables->tiles_8bpp[tileIndex * TILE_SIZE_8BPP];
}

static inline const u16 *ModSprite_Palette(s32 palId)
{
    if (palId >= MOD_SPRITE_PAL_BASE) {
        return ModSprite_CustomPalette(palId);
    }
    return &gRefSpriteTables->palettes[palId * 16];
}

/*
 * Software-draws one frame of any animation (first variant's palette) into a BGR555 surface,
 * with the frame's anchor at x/y. For menus and previews; in-game sprites go through OAM.
 */
void ModSprite_BlitFrame(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 opaqueMask);
/* The first frame a variant shows (its frame index and size); FALSE if it shows none. */
bool32 ModSprite_VariantFirstFrame(int animId, int variant, int *outFrame, SpriteOffset *outDim);
void ModSprite_BlitFrameVariant(u16 *fb, int fbW, int fbH, int x, int y, int animId, int variant, int frame, u16 opaqueMask);

/* Managed sprite instances (Lua sa3.sprites.spawn) */
int ModSprite_SpawnInstance(int animId, int ownerMod, u32 *outGen, char *err, size_t errSize);
bool32 ModSprite_IsInstanceValid(int idx, u32 gen);
bool32 ModSprite_GetInstanceState(int idx, u32 gen, ModSpriteInstanceState *out);
bool32 ModSprite_SetInstanceState(int idx, u32 gen, const ModSpriteInstanceState *in, char *err, size_t errSize);
bool32 ModSprite_ResetInstanceAnim(int idx, u32 gen);
bool32 ModSprite_DestroyInstance(int idx, u32 gen);
bool32 ModSprite_GetInstanceHitbox(int idx, u32 gen, int slot, Hitbox *out);
void ModSprite_UpdateInstances(void);

/* Lifecycle & diagnostics */
void ModSprite_ResetForReload(void);
void ModSprite_Shutdown(void);
void ModSprite_GetStats(ModSpriteStats *out);

#endif // GUARD_PLATFORM_SHARED_MOD_SPRITES_H
