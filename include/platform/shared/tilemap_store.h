#ifndef GUARD_PLATFORM_SHARED_TILEMAP_STORE_H
#define GUARD_PLATFORM_SHARED_TILEMAP_STORE_H

#include <stddef.h>

#include "gba/types.h"
#include "tilemap.h"

/*
 * The tilemap & background store (Phase 3T Step T3, plan/spec/assets.md).
 *
 * Reads portable stage foregrounds, stage background whole pictures, and
 * menu/title/cutscene tilemaps from vanilla/ (and mod overrides) into RAM,
 * populating the engine symbols:
 *   - const TilemapAsset *kTilemapRegistry[469]
 *   - all 48 Collision CollHeader_* structs
 *   - u16 Palette_unknown_{307,308,318,319,354,424}[256]
 *   - u16 kGbPlayerLogoTilemap[0x280]
 *   - struct StageMapHeader kSinglePakVsLobbyTilemapSlot0, kSinglePakVsLobbyTilemapSlot1
 *   - Tilemap kSinglePakVsLobbyTilemapSlot2
 *
 * File layout under vanilla/ (and mods/ at identical relative paths):
 *   tilemaps/index.lua                Master manifest mapping kTilemapRegistry[0..468],
 *                                     CollHeader_* names, and Palette_unknown_* aliases.
 *   stages/<name>/tiles.png           8-bit indexed tileset PNG (real colours, tRNS[0]=0).
 *   stages/<name>/anim.png            Optional animated tileset strip PNG.
 *   stages/<name>/palette.pal         256-colour JASC-PAL colour list.
 *   stages/<name>/map.tmj             Tiled JSON: fg0 & fg1 chunk grids, 12x12 chunks,
 *                                     collision heightmaps/rotations/flags/metatiles.
 *   backgrounds/<name>/layer.png      8-bit indexed whole-picture PNG (or frame_0..N-1.png).
 *   backgrounds/<name>/palette.pal    256-colour JASC-PAL colour list.
 *   backgrounds/<name>/layer.lua      Metadata: width, height, frames, anim_delay, pal_offset, pal_length.
 *   tilemaps/<name>/tiles.png         8-bit indexed tileset PNG (4bpp or 8bpp, real colours).
 *   tilemaps/<name>/anim.png          Optional animated tileset strip PNG.
 *   tilemaps/<name>/palette.pal       JASC-PAL colour list.
 *   tilemaps/<name>/map.tmj           Tiled JSON: text (u16) or affine (u8) map + palrows.
 */

#define TILEMAP_STORE_COUNT   469
#define BG_PICTURE_MAX_FRAMES 32

/* Background picture viewport scaling mode. */
typedef enum {
    BG_SCALE_GBA_STRETCH = 0, /* Vanilla 240x160 parallax surface stretched to viewport */
    BG_SCALE_NATIVE = 1,      /* Native gDisplayWidth x gDisplayHeight 1:1 pixel rendering */
} BgScaleMode;

/* Decoded stage background whole-picture layer (indexed 8-bit pixels, 0 = transparent). */
typedef struct {
    u8 *frames[BG_PICTURE_MAX_FRAMES]; /* row-major width * height; 0 = transparent, 1..255 = gBgPaletteShadow[idx] */
    u16 width;                         /* picture width in pixels */
    u16 height;                        /* picture height in pixels */
    u8 frameCount;                     /* 1..BG_PICTURE_MAX_FRAMES */
    u8 animDelay;                      /* game frames per animation step (0 if static) */
    /* Lua-configured metadata from backgrounds/<name>/layer.lua (zero-init = vanilla defaults) */
    u8 noWrapX;                        /* 0 = wrap_x true (default), 1 = wrap_x false */
    u8 noWrapY;                        /* 0 = wrap_y true (default), 1 = wrap_y false */
    u8 scaleMode;                      /* BgScaleMode: 0 = gba_stretch (default), 1 = native / pixel_1x */
    bool8 hasScrollScale;              /* 0 = 1.0f/1.0f default; 1 = use scrollScaleX/scrollScaleY */
    u16 wrapWidth;                     /* 0 = auto (BGCNT map pixel width if width <= mapPixelW, else width) */
    u16 wrapHeight;                    /* 0 = auto (BGCNT map pixel height if height <= mapPixelH, else height) */
    f32 scrollScaleX;                  /* horizontal scroll multiplier (when hasScrollScale != 0) */
    f32 scrollScaleY;                  /* vertical scroll multiplier (when hasScrollScale != 0) */
} BgPicture;

/* Per-BG-slot runtime overrides set by Lua (sa3.stage.set_bg_layer_opts); reset on stage/mod reload. */
typedef struct {
    bool8 hasScaleMode;
    u8 scaleMode;        /* BgScaleMode: 0 = BG_SCALE_GBA_STRETCH, 1 = BG_SCALE_NATIVE */
    bool8 hasWrapX;
    bool8 wrapX;
    bool8 hasWrapY;
    bool8 wrapY;
    bool8 hasWrapWidth;
    u16 wrapWidth;       /* 0 = auto */
    bool8 hasWrapHeight;
    u16 wrapHeight;      /* 0 = auto */
    bool8 hasScrollScaleX;
    f32 scrollScaleX;
    bool8 hasScrollScaleY;
    f32 scrollScaleY;
    bool8 hasScrollX;
    s32 scrollX;         /* unmasked 32-bit horizontal scroll coordinate */
    bool8 hasScrollY;
    s32 scrollY;         /* unmasked 32-bit vertical scroll coordinate */
    bool8 clampLeftX;    /* when true & srcX < 0, repeat leftmost 8px pattern (srcX & 7) */
    bool8 hasCrop;       /* when true, only layer pixels inside the crop rectangle are drawn */
    s32 cropX;           /* crop rectangle in scrolled layer coordinates (screen pixel + scroll), before wrapping */
    s32 cropY;
    s32 cropWidth;
    s32 cropHeight;
} BgPictureRuntimeOpts;

extern BgPictureRuntimeOpts gBgLayerRuntimeOpts[4];

/* Resets all 4 slots of gBgLayerRuntimeOpts to unset/defaults. */
void TilemapStore_ResetBgLayerRuntimeOpts(void);

/* Active picture-layer binding for each hardware BG slot 0..3 (defined in src/background.c). */
typedef struct {
    const BgPicture *pic; /* NULL if this BG slot renders from tilemap VRAM */
    u8 frameIdx;          /* active frame index 0..pic->frameCount-1 */
} BgPictureBinding;

extern BgPictureBinding gBgPictureLayers[4];

/* Loads vanilla/tilemaps/index.lua and all stages, backgrounds, and tilemaps into RAM.
 * Must be called after PaletteStore_Init() and before Sa3UiAssets_InitFromGameData(). */
bool32 TilemapStore_Init(void);

/* Restores vanilla state, then applies any enabled mod overrides in load order. */
void TilemapStore_ApplyMods(void);

/* Restores all tables and BgPictures back to vanilla state (frees mod-allocated overrides). */
void TilemapStore_Reset(void);

/* Releases all heap memory allocated by the tilemap store (called on exit). */
void TilemapStore_Shutdown(void);

/* Returns the BgPicture for the active tilemapId (respects gTilemapTable, including single-pak),
 * or NULL if this tilemap is rendered as tiles. */
const BgPicture *TilemapStore_GetPicture(u16 tilemapId);

/* Returns the BgPicture bound to a specific Tilemap header pointer, or NULL if tile-based. */
const BgPicture *TilemapStore_GetPictureByMap(const TilemapAsset *tm);

/* Returns one of the 5 single-pak UI Tilemap headers (singlepak_ui_4..8, slot 0..4) for kSinglePakVsLobbyTilemaps[4..8]. */
const TilemapAsset *TilemapStore_GetSinglePakUi(int index);

/* Resolves a stage Collision struct by stage name (e.g. "zone_1_act_1_fg"), or NULL. */
const void *TilemapStore_GetStageCollision(const char *stageName);

/* ---------- sa3.assets inspection API ---------- */

typedef enum {
    TILEMAP_FILE_STAGE_TILES = 0,  /* stages/<name>/tiles.png or anim.png */
    TILEMAP_FILE_STAGE_PAL,        /* stages/<name>/palette.pal */
    TILEMAP_FILE_STAGE_MAP,        /* stages/<name>/map.tmj */
    TILEMAP_FILE_BG_PICTURE,       /* backgrounds/<name>/layer.png or frame_<k>.png */
    TILEMAP_FILE_BG_PAL,           /* backgrounds/<name>/palette.pal */
    TILEMAP_FILE_TILEMAP_TILES,    /* tilemaps/<name>/tiles.png or anim.png */
    TILEMAP_FILE_TILEMAP_PAL,      /* tilemaps/<name>/palette.pal */
    TILEMAP_FILE_TILEMAP_MAP,      /* tilemaps/<name>/map.tmj */
} TilemapFileKind;

typedef struct {
    TilemapFileKind kind;
    const char *path;     /* e.g. "backgrounds/kStageMap1Act1Bg0/layer.png" */
    const char *modId;    /* NULL if vanilla */
    /* PAL: */
    const u16 *colors;
    int colorCount;
    /* BG_PICTURE: */
    const u8 *pixels;
    u16 width;
    u16 height;
    /* ANIM_LOAD_TILES: */
    const u8 *tiles;
    u32 tilesSize;
    u8 bpp;               /* 4 or 8 */
    /* MAP: */
    u16 mapWidth;
    u16 mapHeight;
    bool8 isStage;
    bool8 isAffine;
} TilemapFileInfo;

int TilemapStore_FileCount(void);
const char *TilemapStore_FilePath(int index);
int TilemapStore_Find(const char *path);
bool32 TilemapStore_Get(int index, TilemapFileInfo *out);

#endif // GUARD_PLATFORM_SHARED_TILEMAP_STORE_H
