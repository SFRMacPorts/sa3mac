#ifndef GUARD_PLATFORM_SHARED_MISC_STORE_H
#define GUARD_PLATFORM_SHARED_MISC_STORE_H

#include <stddef.h>

#include "gba/types.h"

/*
 * The misc data & compressed leftovers store (Phase 3T Step T5, plan/spec/assets.md).
 *
 * Reads portable Lua/PAL files from vanilla/ (and mod overrides) into RAM,
 * populating the engine symbols formerly in gb_player_gfx.c, ia_bonus_capsule.c,
 * data_x.c, and data3.c:
 *   - u8 kLinkDebugAsciiGlyphs[0x200]
 *   - const void *kDemoPlayRecordings[6] (uncompressed u16 frame input arrays)
 *   - u16 kPlayerFxDrownCountdownSprites[6][3], kPlayerShieldTileLoads[4][2], kCheeseSpriteAnimPairs[33][2]
 *   - u16 kCharSelectCharacterPalettes[10][16], kCharSelectLockedPalette[16]
 *   - u8 kBonusCapsuleDebrisLeftAnim[0x240], kBonusCapsuleDebrisLeftNodes[0x14C],
 *        kBonusCapsuleDebrisRightAnim[0x2D0], kBonusCapsuleDebrisRightNodes[0x14C]
 *   - Special Stage courses kSpecialStageObjectTableSlot0..080E1E04 + kSpecialStageObjectTables[7]
 *   - Special Stage HUD kSpecialStageResultEmeraldTiles[5], kSpecialStageResultEmeraldSprites[8],
 *                       kSpecialStageResultOrbitXInit[12], kSpecialStageResultOrbitYInit[12]
 *
 * File layout under vanilla/ (and mods/ at identical relative paths):
 *   misc/debug_ascii.lua              512-byte kLinkDebugAsciiGlyphs
 *   demos/demo_0.lua .. demo_5.lua    Uncompressed u16 demo input recordings
 *   special_stage/zone_1..7.lua       Special Stage course object tables
 *   special_stage/hud.lua             Special Stage HUD icons/items/offsets
 *   misc/bonus_capsule.lua            4 bonus capsule keyframe tables
 *   misc/player_tile_info.lua         Shields, Cheese, and extra player tile info
 *   misc/char_select_pal_0..4.pal     Character select portrait palettes (16 colours)
 *   misc/char_select_locked.pal       Locked character select palette (16 colours)
 */

#define MISC_STORE_DEMO_COUNT          6
#define MISC_STORE_SPECIAL_STAGE_COUNT 7

/* Loads all T5 files from vanilla/ into RAM. Call right after StageContentStore_Init(). */
bool32 MiscStore_Init(void);

/* Restores vanilla state, then applies any enabled mod overrides in load order. */
void MiscStore_ApplyMods(void);

/* Restores all tables back to vanilla state (frees mod-allocated overrides). */
void MiscStore_Reset(void);

/* Releases all heap memory allocated by the misc store (called on exit). */
void MiscStore_Shutdown(void);

/* Byte size of the uncompressed demo recording buffer kDemoPlayRecordings[zoneIndex]. */
size_t MiscStore_GetDemoSize(int zoneIndex);

/* ---------- sa3.assets inspection API ---------- */

typedef enum {
    MISC_FILE_DEBUG_ASCII = 0,
    MISC_FILE_DEMO,
    MISC_FILE_SPECIAL_STAGE_COURSE,
    MISC_FILE_SPECIAL_STAGE_HUD,
    MISC_FILE_BONUS_CAPSULE,
    MISC_FILE_PLAYER_TILE_INFO,
    MISC_FILE_CHAR_SELECT_PAL,
} MiscFileKind;

typedef struct {
    MiscFileKind kind;
    const char *path;
    const char *modId; /* NULL if vanilla */
    /* DEMO: */
    u32 frameCount;
    /* SPECIAL_STAGE_COURSE: */
    u32 objectCount;
    /* CHAR_SELECT_PAL: */
    const u16 *colors;
    int colorCount;
    /* Generic size in bytes: */
    u32 byteSize;
} MiscFileInfo;

int MiscStore_FileCount(void);
const char *MiscStore_FilePath(int index);
int MiscStore_Find(const char *path);
bool32 MiscStore_Get(int index, MiscFileInfo *out);

#endif // GUARD_PLATFORM_SHARED_MISC_STORE_H
