#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "tilemap.h"
#include "animation_commands_bg.h"
#include "constants/move_states.h"
#include "constants/zones.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/water_effects.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_worlds.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/* External engine symbols owned by camera.c, color.c, water_effects.c, tables_store.c. */
extern BgLayerState gStageBgLayers[4];
extern const u16 kCameraMapLimits[LEVEL_ID_COUNT][2];
extern void Water_StartStageTask(s32 tintPair, u32 flags);
extern void PaletteFilter_UploadBgThroughMap(const u16 *pal, u8 paletteOffset, u16 palSize);

typedef struct StagePalAnimEntry {
    u16 offset;
    u16 length;
    u16 frameCount;
    u16 pad;
    const u16 *ptr;
} StagePalAnimEntry;

extern u16 kBgPaletteAnimDefCounts[];
extern const StagePalAnimEntry *const kBgPaletteAnimSets[];

#define STAGE_FX_ID_MAX   96
#define CAMERA_ID_MAX     64
#define TILES_PER_CHUNK   (METATILE_EDGE_TILES * METATILE_EDGE_TILES) /* 144 */
#define MAX_HBLANK_LINES  MAX_DISPLAY_HEIGHT

enum {
    STAGE_BG_SLOT_FAR_HI = 0,
    STAGE_BG_SLOT_MAP_HI = 1,
    STAGE_BG_SLOT_MAP_LO = 2,
    STAGE_BG_SLOT_FAR_LO = 3,
};

/* ============================================================================
 * Vanilla stage ID mapping (0..72 -> canonical string stage ID)
 * ============================================================================ */

static const char *const kZoneNames[9] = {
    "route_99",     /* ZONE_INDEX_0 */
    "sunset_hill",  /* ZONE_INDEX_1 */
    "ocean_base",   /* ZONE_INDEX_2 */
    "toy_kingdom",  /* ZONE_INDEX_3 */
    "twinkle_snow", /* ZONE_INDEX_4 */
    "cyber_track",  /* ZONE_INDEX_5 */
    "chaos_angel",  /* ZONE_INDEX_6 */
    "final_zone",   /* ZONE_INDEX_FINALE */
    "extra_zone",   /* ZONE_INDEX_EXTRA */
};

static const char *const kActNames[10] = {
    "dummy",         /* ACT_SLOT_PLACEHOLDER */
    "special",       /* ACT_SLOT_SPECIAL_AREA */
    "hub",           /* ACT_SLOT_HUB_AREA */
    "act_1",         /* ACT_SLOT_STAGE_1 */
    "act_2",         /* ACT_SLOT_STAGE_2 */
    "act_3",         /* ACT_SLOT_STAGE_3 */
    "act_4",         /* ACT_SLOT_STAGE_4 */
    "boss",          /* ACT_SLOT_BOSS */
    "bonus_capsule", /* ACT_SLOT_BONUS_CAPSULE */
    "bonus_enemies", /* ACT_SLOT_BONUS_ENEMIES */
};

const char *ModStageFx_VanillaStageId(int level)
{
    static char sBuf[64];
    if (level < 0 || level >= LEVEL_ID_COUNT) {
        return "";
    }
    if (level == LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_SPECIAL_AREA)) {
        return "sonic_factory";
    }
    if (level == LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)) {
        return "chao_playground";
    }
    if (level == LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_ALTAR)) {
        return "altar_emerald";
    }
    if (level == LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_EXTRA_STAGE)) {
        return "nonaggression";
    }
    {
        int zone = level / ZONE_ACT_COUNT;
        int act = level % ZONE_ACT_COUNT;
        if (zone >= 0 && zone < 9 && act >= 0 && act < 10) {
            snprintf(sBuf, sizeof(sBuf), "%s.%s", kZoneNames[zone], kActNames[act]);
            return sBuf;
        }
    }
    snprintf(sBuf, sizeof(sBuf), "stage_%d", level);
    return sBuf;
}

/* ============================================================================
 * Stage Effects Registry (`sa3.stage_fx`)
 * ============================================================================ */

typedef struct {
    char id[STAGE_FX_ID_MAX];
    int ownerMod;
    int onLoadRef;
    int onUpdateRef;
    int onBgScrollRef;
    int onDrawBgRef;
    int onDrawFgRef;
    int onUnloadRef;
    int onPalInitRef;
    int onPalUpdateRef;
    int onWaterInitRef;
    int stateRef; /* per-entry scratch table passed to hooks */
    bool8 used;
    bool8 disabled;
} StageFxDef;

static GrowList sStageFx;
static NameIndex sStageFxIndex;
static bool8 sStageFxReady = FALSE;

static int sActiveStageFxIdx = -1;
static char sActiveStageId[STAGE_FX_ID_MAX] = "";
static int sActiveStageLevel = -1;
static int sStageGravity = 1; /* 1 = down (normal), -1 = up (flipped) */
static bool8 sStageFxUsedWinBlend = FALSE;

/* Dynamic water ranges owned by Lua (replaces fixed GBA water tables). */
static WaterBox *sDynamicWaterRanges = NULL;
static u16 sDynamicWaterCount = 0;

#define SFX_AT(i) GROW_LIST_AT(&sStageFx, StageFxDef, (i))
#define SFX_OK(i) ((i) >= 0 && (u32)(i) < sStageFx.count && SFX_AT(i)->used)

static const char *StageFxNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sStageFx.count) ? SFX_AT(i)->id : "";
}

static void FreezeStageFx(void) { GrowList_Freeze(&sStageFx); }
static void UnfreezeStageFx(void) { sStageFx.frozen = FALSE; }

static void EnsureStageFx(void)
{
    if (sStageFxReady) {
        return;
    }
    sStageFxReady = TRUE;
    GrowList_Init(&sStageFx, sizeof(StageFxDef), GROW_LIST_CEILING, "stage_fx");
    NameIndex_Init(&sStageFxIndex);
    ModLimits_RegisterFreeze(FreezeStageFx, UnfreezeStageFx);
}

static int FindStageFx(const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureStageFx();
    idx = (int)NameIndex_Get(&sStageFxIndex, id, StageFxNameOf, NULL);
    return SFX_OK(idx) ? idx : -1;
}

static void UnrefStageFxSlot(lua_State *L, StageFxDef *d)
{
    if (L == NULL || d == NULL) {
        return;
    }
    if (d->onLoadRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onLoadRef);
    if (d->onUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onUpdateRef);
    if (d->onBgScrollRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onBgScrollRef);
    if (d->onDrawBgRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onDrawBgRef);
    if (d->onDrawFgRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onDrawFgRef);
    if (d->onUnloadRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onUnloadRef);
    if (d->onPalInitRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onPalInitRef);
    if (d->onPalUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onPalUpdateRef);
    if (d->onWaterInitRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->onWaterInitRef);
    if (d->stateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, d->stateRef);
    d->onLoadRef = d->onUpdateRef = d->onBgScrollRef = d->onDrawBgRef = LUA_NOREF;
    d->onDrawFgRef = d->onUnloadRef = d->onPalInitRef = d->onPalUpdateRef = LUA_NOREF;
    d->onWaterInitRef = d->stateRef = LUA_NOREF;
}

static int RefOptFn(lua_State *L, int tblIdx, const char *field, char *err, size_t errSize, bool32 *ok)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return LUA_NOREF;
    }
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field '%s' must be a function", field);
        *ok = FALSE;
        return LUA_NOREF;
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

static bool32 StageFx_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    StageFxDef tmp;
    bool32 ok = TRUE;
    int idx;
    (void)mode;
    (void)file;

    EnsureStageFx();
    if (strlen(id) >= STAGE_FX_ID_MAX) {
        snprintf(err, errSize, "stage_fx id '%s' is too long (max %d chars)", id, STAGE_FX_ID_MAX - 1);
        return FALSE;
    }
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "stage_fx definition must be a table");
        return FALSE;
    }

    memset(&tmp, 0, sizeof(tmp));
    snprintf(tmp.id, sizeof(tmp.id), "%s", id);
    tmp.ownerMod = ModLua_CurrentMod();
    tmp.used = TRUE;
    tmp.disabled = FALSE;
    tmp.onLoadRef = tmp.onUpdateRef = tmp.onBgScrollRef = tmp.onDrawBgRef = LUA_NOREF;
    tmp.onDrawFgRef = tmp.onUnloadRef = tmp.onPalInitRef = tmp.onPalUpdateRef = LUA_NOREF;
    tmp.onWaterInitRef = tmp.stateRef = LUA_NOREF;

    tmp.onLoadRef = RefOptFn(L, defIdx, "on_load", err, errSize, &ok);
    if (ok) tmp.onUpdateRef = RefOptFn(L, defIdx, "on_update", err, errSize, &ok);
    if (ok) tmp.onBgScrollRef = RefOptFn(L, defIdx, "on_bg_scroll", err, errSize, &ok);
    if (ok) tmp.onDrawBgRef = RefOptFn(L, defIdx, "on_draw_bg", err, errSize, &ok);
    if (ok) tmp.onDrawFgRef = RefOptFn(L, defIdx, "on_draw_fg", err, errSize, &ok);
    if (ok) tmp.onUnloadRef = RefOptFn(L, defIdx, "on_unload", err, errSize, &ok);
    if (ok) tmp.onPalInitRef = RefOptFn(L, defIdx, "on_palette_init", err, errSize, &ok);
    if (ok) tmp.onPalUpdateRef = RefOptFn(L, defIdx, "on_palette_update", err, errSize, &ok);
    if (ok) tmp.onWaterInitRef = RefOptFn(L, defIdx, "on_water_init", err, errSize, &ok);

    if (!ok) {
        UnrefStageFxSlot(L, &tmp);
        return FALSE;
    }

    lua_newtable(L);
    tmp.stateRef = luaL_ref(L, LUA_REGISTRYINDEX);

    idx = FindStageFx(id);
    if (idx < 0) {
        StageFxDef *slot = (StageFxDef *)GrowList_Add(&sStageFx, err, errSize);
        if (slot == NULL) {
            UnrefStageFxSlot(L, &tmp);
            return FALSE;
        }
        *slot = tmp;
        idx = (int)sStageFx.count - 1;
        NameIndex_Put(&sStageFxIndex, slot->id, (u32)idx, StageFxNameOf, NULL);
    } else {
        StageFxDef *slot = SFX_AT(idx);
        UnrefStageFxSlot(L, slot);
        *slot = tmp;
    }
    return TRUE;
}

static void StageFx_Disable(const char *id)
{
    int idx = FindStageFx(id);
    if (idx >= 0) {
        SFX_AT(idx)->disabled = TRUE;
    }
}

const ContentKind gContentStageFx = {
    .name = "stage_fx",
    .what = "stage effect",
    .apply = StageFx_Apply,
    .disable = StageFx_Disable,
};

/* ============================================================================
 * Camera Behavior Registry (`sa3.camera` verbs)
 * ============================================================================ */

typedef struct {
    char id[CAMERA_ID_MAX];
    int ownerMod;
    int onInitRef;
    int onUpdateRef;
    int onUpdateMpRef;
    int defRef; /* full definition table (passed as cfg to callbacks) */
    s32 deadzoneX;
    s32 speedY;
    bool8 hasDeadzoneX;
    bool8 hasSpeedY;
    bool8 used;
    bool8 disabled;
} CameraBehaviorDef;

static GrowList sCamBehaviors;
static NameIndex sCamBehaviorIndex;
static bool8 sCamBehaviorsReady = FALSE;
static int sActiveCamBehaviorIdx = -1;
static int sCamVerbsRef = LUA_NOREF;

#define CAM_AT(i) GROW_LIST_AT(&sCamBehaviors, CameraBehaviorDef, (i))
#define CAM_OK(i) ((i) >= 0 && (u32)(i) < sCamBehaviors.count && CAM_AT(i)->used)

static const char *CamBehaviorNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sCamBehaviors.count) ? CAM_AT(i)->id : "";
}

static void FreezeCamBehaviors(void) { GrowList_Freeze(&sCamBehaviors); }
static void UnfreezeCamBehaviors(void) { sCamBehaviors.frozen = FALSE; }

static void EnsureCamBehaviors(void)
{
    if (sCamBehaviorsReady) {
        return;
    }
    sCamBehaviorsReady = TRUE;
    GrowList_Init(&sCamBehaviors, sizeof(CameraBehaviorDef), GROW_LIST_CEILING, "camera behaviors");
    NameIndex_Init(&sCamBehaviorIndex);
    ModLimits_RegisterFreeze(FreezeCamBehaviors, UnfreezeCamBehaviors);
}

static int FindCamBehavior(const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureCamBehaviors();
    idx = (int)NameIndex_Get(&sCamBehaviorIndex, id, CamBehaviorNameOf, NULL);
    return CAM_OK(idx) ? idx : -1;
}

static void UnrefCamBehaviorSlot(lua_State *L, CameraBehaviorDef *c)
{
    if (L == NULL || c == NULL) {
        return;
    }
    if (c->onInitRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, c->onInitRef);
    if (c->onUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, c->onUpdateRef);
    if (c->onUpdateMpRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, c->onUpdateMpRef);
    if (c->defRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, c->defRef);
    c->onInitRef = c->onUpdateRef = c->onUpdateMpRef = c->defRef = LUA_NOREF;
}

static bool32 Camera_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    CameraBehaviorDef tmp;
    bool32 ok = TRUE;
    int idx;
    (void)mode;
    (void)file;

    EnsureCamBehaviors();
    if (strlen(id) >= CAMERA_ID_MAX) {
        snprintf(err, errSize, "camera behavior id '%s' is too long (max %d chars)", id, CAMERA_ID_MAX - 1);
        return FALSE;
    }
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "camera behavior definition must be a table");
        return FALSE;
    }

    memset(&tmp, 0, sizeof(tmp));
    snprintf(tmp.id, sizeof(tmp.id), "%s", id);
    tmp.ownerMod = ModLua_CurrentMod();
    tmp.used = TRUE;
    tmp.disabled = FALSE;
    tmp.onInitRef = tmp.onUpdateRef = tmp.onUpdateMpRef = tmp.defRef = LUA_NOREF;

    tmp.onInitRef = RefOptFn(L, defIdx, "on_init", err, errSize, &ok);
    if (ok) tmp.onUpdateRef = RefOptFn(L, defIdx, "on_update", err, errSize, &ok);
    if (ok) tmp.onUpdateMpRef = RefOptFn(L, defIdx, "on_update_multiplayer", err, errSize, &ok);
    if (ok) {
        lua_getfield(L, defIdx, "deadzone_x");
        if (lua_isinteger(L, -1)) {
            tmp.deadzoneX = (s32)lua_tointeger(L, -1);
            tmp.hasDeadzoneX = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, defIdx, "speed_y");
        if (lua_isinteger(L, -1)) {
            tmp.speedY = (s32)lua_tointeger(L, -1);
            tmp.hasSpeedY = TRUE;
        }
        lua_pop(L, 1);
    }

    if (!ok) {
        UnrefCamBehaviorSlot(L, &tmp);
        return FALSE;
    }

    lua_pushvalue(L, defIdx);
    tmp.defRef = luaL_ref(L, LUA_REGISTRYINDEX);

    idx = FindCamBehavior(id);
    if (idx < 0) {
        CameraBehaviorDef *slot = (CameraBehaviorDef *)GrowList_Add(&sCamBehaviors, err, errSize);
        if (slot == NULL) {
            UnrefCamBehaviorSlot(L, &tmp);
            return FALSE;
        }
        *slot = tmp;
        idx = (int)sCamBehaviors.count - 1;
        NameIndex_Put(&sCamBehaviorIndex, slot->id, (u32)idx, CamBehaviorNameOf, NULL);
    } else {
        CameraBehaviorDef *slot = CAM_AT(idx);
        UnrefCamBehaviorSlot(L, slot);
        *slot = tmp;
    }

    if (strcmp(id, "default") == 0 && sActiveCamBehaviorIdx < 0) {
        sActiveCamBehaviorIdx = idx;
    }
    if (gInGameplayStage && idx == sActiveCamBehaviorIdx) {
        if (CAM_AT(idx)->hasDeadzoneX) gCameraState.deadZoneX = CAM_AT(idx)->deadzoneX;
        if (CAM_AT(idx)->hasSpeedY) gCameraState.maxScrollSpeedY = CAM_AT(idx)->speedY;
    }
    return TRUE;
}

static void Camera_Disable(const char *id)
{
    int idx = FindCamBehavior(id);
    if (idx >= 0) {
        CAM_AT(idx)->disabled = TRUE;
        if (sActiveCamBehaviorIdx == idx) {
            sActiveCamBehaviorIdx = -1;
        }
    }
}

const ContentKind gContentCamera = {
    .name = "camera",
    .what = "camera behavior",
    .apply = Camera_Apply,
    .disable = Camera_Disable,
};

/* ============================================================================
 * Copy-On-Write (COW) Stage Tile & Chunk Buffers (`sa3.tiles`)
 * ============================================================================ */

typedef struct {
    bool8 active;
    u16 mapW;
    u16 mapH;
    u16 chunkCount;
    u16 chunkCap;
    const TerrainCollisionData *origColl;
    TerrainCollisionData mutColl;
    u16 *visMap[TERRAIN_MAP_LAYERS];
    MetatileIndexType *collMap[TERRAIN_MAP_LAYERS];
    u16 *visMetatiles;  /* chunkCap * 144 u16 entries */
    u16 *collMetatiles; /* chunkCap * 144 u16 entries */
} CowTileState;

static CowTileState sCowTiles;

static void FreeCowTiles(void)
{
    if (sCowTiles.active && sCowTiles.origColl != NULL) {
        if (gTerrainActiveCollision == &sCowTiles.mutColl) {
            gTerrainActiveCollision = sCowTiles.origColl;
        }
    }
    free(sCowTiles.visMap[0]);
    free(sCowTiles.visMap[1]);
    free(sCowTiles.collMap[0]);
    free(sCowTiles.collMap[1]);
    free(sCowTiles.visMetatiles);
    free(sCowTiles.collMetatiles);
    memset(&sCowTiles, 0, sizeof(sCowTiles));
}

static u16 DetectStageChunkCount(const TerrainCollisionData *coll, const BgLayerState *bg0, const BgLayerState *bg1)
{
    u32 maxIdx = 0;
    u32 cells, i;
    if (coll != NULL) {
        cells = (u32)coll->mapColumns * (u32)coll->mapRows;
        for (int layer = 0; layer < TERRAIN_MAP_LAYERS; layer++) {
            if (coll->layerMaps[layer] != NULL) {
                for (i = 0; i < cells; i++) {
                    if (coll->layerMaps[layer][i] > maxIdx) {
                        maxIdx = coll->layerMaps[layer][i];
                    }
                }
            }
        }
    }
    if (bg0 != NULL && bg0->metatileGrid != NULL) {
        cells = (u32)bg0->gridWidth * (u32)bg0->gridHeight;
        for (i = 0; i < cells; i++) {
            if (bg0->metatileGrid[i] > maxIdx) {
                maxIdx = bg0->metatileGrid[i];
            }
        }
    }
    if (bg1 != NULL && bg1->metatileGrid != NULL) {
        cells = (u32)bg1->gridWidth * (u32)bg1->gridHeight;
        for (i = 0; i < cells; i++) {
            if (bg1->metatileGrid[i] > maxIdx) {
                maxIdx = bg1->metatileGrid[i];
            }
        }
    }
    return (u16)(maxIdx + 1u);
}

static void MarkStageBgsDirty(void)
{
    gStageBgLayers[STAGE_BG_SLOT_MAP_HI].lastScrollX = 32767;
    gStageBgLayers[STAGE_BG_SLOT_MAP_HI].lastScrollY = 32767;
    gStageBgLayers[STAGE_BG_SLOT_MAP_LO].lastScrollX = 32767;
    gStageBgLayers[STAGE_BG_SLOT_MAP_LO].lastScrollY = 32767;
}

static bool32 EnsureCowTiles(lua_State *L)
{
    if (sCowTiles.active) {
        return TRUE;
    }
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        luaL_error(L, "sa3.tiles: no active stage map is loaded");
        return FALSE;
    }

    const TerrainCollisionData *orig = gTerrainActiveCollision;
    BgLayerState *bgFg = &gStageBgLayers[STAGE_BG_SLOT_MAP_HI];
    BgLayerState *bgBg = &gStageBgLayers[STAGE_BG_SLOT_MAP_LO];

    u16 w = orig->mapColumns;
    u16 h = orig->mapRows;
    if (w == 0 || h == 0) {
        luaL_error(L, "sa3.tiles: stage map dimensions are zero");
        return FALSE;
    }

    u16 count = DetectStageChunkCount(orig, bgFg, bgBg);
    u16 cap = (u16)(count + 64u);
    if (cap < count) {
        cap = count;
    }

    size_t mapCells = (size_t)w * (size_t)h;
    sCowTiles.visMap[0] = (u16 *)calloc(mapCells, sizeof(u16));
    sCowTiles.visMap[1] = (u16 *)calloc(mapCells, sizeof(u16));
    sCowTiles.collMap[0] = (MetatileIndexType *)calloc(mapCells, sizeof(MetatileIndexType));
    sCowTiles.collMap[1] = (MetatileIndexType *)calloc(mapCells, sizeof(MetatileIndexType));
    sCowTiles.visMetatiles = (u16 *)calloc((size_t)cap * TILES_PER_CHUNK, sizeof(u16));
    sCowTiles.collMetatiles = (u16 *)calloc((size_t)cap * TILES_PER_CHUNK, sizeof(u16));

    if (!sCowTiles.visMap[0] || !sCowTiles.visMap[1] || !sCowTiles.collMap[0] || !sCowTiles.collMap[1]
        || !sCowTiles.visMetatiles || !sCowTiles.collMetatiles) {
        FreeCowTiles();
        luaL_error(L, "sa3.tiles: out of memory cloning stage map");
        return FALSE;
    }

    if (bgFg->metatileGrid != NULL && bgFg->gridWidth == w && bgFg->gridHeight == h) {
        memcpy(sCowTiles.visMap[0], bgFg->metatileGrid, mapCells * sizeof(u16));
    }
    if (bgBg->metatileGrid != NULL && bgBg->gridWidth == w && bgBg->gridHeight == h) {
        memcpy(sCowTiles.visMap[1], bgBg->metatileGrid, mapCells * sizeof(u16));
    }
    if (orig->layerMaps[0] != NULL) {
        memcpy(sCowTiles.collMap[0], orig->layerMaps[0], mapCells * sizeof(MetatileIndexType));
    }
    if (orig->layerMaps[1] != NULL) {
        memcpy(sCowTiles.collMap[1], orig->layerMaps[1], mapCells * sizeof(MetatileIndexType));
    }

    if (bgFg->mapSrc != NULL) {
        memcpy(sCowTiles.visMetatiles, bgFg->mapSrc, (size_t)count * TILES_PER_CHUNK * sizeof(u16));
    } else if (bgBg->mapSrc != NULL) {
        memcpy(sCowTiles.visMetatiles, bgBg->mapSrc, (size_t)count * TILES_PER_CHUNK * sizeof(u16));
    }
    if (orig->blockDefs != NULL) {
        memcpy(sCowTiles.collMetatiles, orig->blockDefs, (size_t)count * TILES_PER_CHUNK * sizeof(u16));
    }

    sCowTiles.origColl = orig;
    sCowTiles.mutColl = *orig;
    sCowTiles.mutColl.layerMaps[0] = sCowTiles.collMap[0];
    sCowTiles.mutColl.layerMaps[1] = sCowTiles.collMap[1];
    sCowTiles.mutColl.blockDefs = sCowTiles.collMetatiles;
    sCowTiles.mapW = w;
    sCowTiles.mapH = h;
    sCowTiles.chunkCount = count;
    sCowTiles.chunkCap = cap;
    sCowTiles.active = TRUE;

    gTerrainActiveCollision = &sCowTiles.mutColl;
    bgFg->metatileGrid = sCowTiles.visMap[0];
    bgBg->metatileGrid = sCowTiles.visMap[1];
    bgFg->mapSrc = sCowTiles.visMetatiles;
    bgBg->mapSrc = sCowTiles.visMetatiles;
    return TRUE;
}

static bool32 GrowCowChunks(lua_State *L, u16 needed)
{
    if (needed <= sCowTiles.chunkCap) {
        return TRUE;
    }
    u32 newCap = sCowTiles.chunkCap;
    while (newCap < needed) {
        newCap = (newCap < 256) ? (newCap + 64) : (newCap * 2);
        if (newCap > 65535) {
            newCap = 65535;
            break;
        }
    }
    if (newCap < needed) {
        luaL_error(L, "sa3.tiles: exceeded 65535 chunk limit");
        return FALSE;
    }

    u16 *newVis = (u16 *)realloc(sCowTiles.visMetatiles, (size_t)newCap * TILES_PER_CHUNK * sizeof(u16));
    u16 *newColl = (u16 *)realloc(sCowTiles.collMetatiles, (size_t)newCap * TILES_PER_CHUNK * sizeof(u16));
    if (!newVis || !newColl) {
        if (newVis) sCowTiles.visMetatiles = newVis;
        if (newColl) sCowTiles.collMetatiles = newColl;
        luaL_error(L, "sa3.tiles: out of memory growing chunk pool");
        return FALSE;
    }
    memset(newVis + (size_t)sCowTiles.chunkCap * TILES_PER_CHUNK, 0,
           (size_t)(newCap - sCowTiles.chunkCap) * TILES_PER_CHUNK * sizeof(u16));
    memset(newColl + (size_t)sCowTiles.chunkCap * TILES_PER_CHUNK, 0,
           (size_t)(newCap - sCowTiles.chunkCap) * TILES_PER_CHUNK * sizeof(u16));

    sCowTiles.visMetatiles = newVis;
    sCowTiles.collMetatiles = newColl;
    sCowTiles.chunkCap = (u16)newCap;
    sCowTiles.mutColl.blockDefs = sCowTiles.collMetatiles;
    gStageBgLayers[STAGE_BG_SLOT_MAP_HI].mapSrc = sCowTiles.visMetatiles;
    gStageBgLayers[STAGE_BG_SLOT_MAP_LO].mapSrc = sCowTiles.visMetatiles;
    return TRUE;
}

static int CheckTileLayer(lua_State *L, int idx)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        if (strcmp(s, "fg") == 0 || strcmp(s, "front") == 0) return 0;
        if (strcmp(s, "bg") == 0 || strcmp(s, "back") == 0) return 1;
        return luaL_argerror(L, idx, "layer must be \"fg\", \"bg\", 0, or 1");
    }
    lua_Integer v = luaL_checkinteger(L, idx);
    luaL_argcheck(L, v == 0 || v == 1, idx, "layer must be \"fg\" (0) or \"bg\" (1)");
    return (int)v;
}

static void ParseTileSpec(lua_State *L, int idx, u16 *outVis, u16 *outColl)
{
    if (lua_isinteger(L, idx)) {
        u16 t = (u16)(lua_tointeger(L, idx) & TILEENTRY_INDEX_MASK);
        *outVis = t;
        *outColl = t;
        return;
    }
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "tile");
    u16 tile = (u16)(luaL_optinteger(L, -1, 0) & TILEENTRY_INDEX_MASK);
    lua_pop(L, 1);

    lua_getfield(L, idx, "flip_x");
    bool32 fx = lua_toboolean(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "flip_y");
    bool32 fy = lua_toboolean(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "palette");
    u16 pal = (u16)(luaL_optinteger(L, -1, 0) & 0xF);
    lua_pop(L, 1);

    lua_getfield(L, idx, "coll_tile");
    u16 coll = lua_isnil(L, -1) ? tile : (u16)(luaL_checkinteger(L, -1) & 0xFFFF);
    lua_pop(L, 1);

    *outVis = (u16)(tile | (fx ? TILEENTRY_HFLIP_MASK : 0) | (fy ? TILEENTRY_VFLIP_MASK : 0) | (pal << 12));
    *outColl = coll;
}

static int Tiles_MapSize(lua_State *L)
{
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushinteger(L, 0);
        lua_pushinteger(L, 0);
        lua_pushinteger(L, TILE_WIDTH);
        lua_pushinteger(L, METATILE_EDGE_TILES);
        return 4;
    }
    lua_pushinteger(L, gTerrainActiveCollision->mapColumns);
    lua_pushinteger(L, gTerrainActiveCollision->mapRows);
    lua_pushinteger(L, TILE_WIDTH);
    lua_pushinteger(L, METATILE_EDGE_TILES);
    return 4;
}

static int Tiles_ChunkCount(lua_State *L)
{
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushinteger(L, 0);
        return 1;
    }
    if (sCowTiles.active) {
        lua_pushinteger(L, sCowTiles.chunkCount);
    } else {
        lua_pushinteger(L, DetectStageChunkCount(gTerrainActiveCollision, &gStageBgLayers[STAGE_BG_SLOT_MAP_HI],
                                                 &gStageBgLayers[STAGE_BG_SLOT_MAP_LO]));
    }
    return 1;
}

static int Tiles_GetChunk(lua_State *L)
{
    int layer = CheckTileLayer(L, 1);
    lua_Integer cx = luaL_checkinteger(L, 2);
    lua_Integer cy = luaL_checkinteger(L, 3);
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushnil(L);
        return 1;
    }
    if (cx < 0 || cy < 0 || cx >= gTerrainActiveCollision->mapColumns || cy >= gTerrainActiveCollision->mapRows) {
        lua_pushnil(L);
        return 1;
    }
    u32 cell = (u32)cy * (u32)gTerrainActiveCollision->mapColumns + (u32)cx;
    BgLayerState *bg = &gStageBgLayers[layer == 0 ? STAGE_BG_SLOT_MAP_HI : STAGE_BG_SLOT_MAP_LO];
    if (bg->metatileGrid != NULL) {
        lua_pushinteger(L, bg->metatileGrid[cell]);
    } else if (gTerrainActiveCollision->layerMaps[layer] != NULL) {
        lua_pushinteger(L, gTerrainActiveCollision->layerMaps[layer][cell]);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Tiles_SetChunk(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.tiles.set_chunk");
    int layer = CheckTileLayer(L, 1);
    lua_Integer cx = luaL_checkinteger(L, 2);
    lua_Integer cy = luaL_checkinteger(L, 3);
    lua_Integer chunkId = luaL_checkinteger(L, 4);
    EnsureCowTiles(L);
    luaL_argcheck(L, cx >= 0 && cx < sCowTiles.mapW, 2, "chunk x out of range");
    luaL_argcheck(L, cy >= 0 && cy < sCowTiles.mapH, 3, "chunk y out of range");
    luaL_argcheck(L, chunkId >= 0 && chunkId < sCowTiles.chunkCount, 4, "chunk_id out of range");

    u32 cell = (u32)cy * (u32)sCowTiles.mapW + (u32)cx;
    sCowTiles.visMap[layer][cell] = (u16)chunkId;
    sCowTiles.collMap[layer][cell] = (MetatileIndexType)chunkId;
    MarkStageBgsDirty();
    return 0;
}

static int Tiles_GetTile(lua_State *L)
{
    int layer = CheckTileLayer(L, 1);
    lua_Integer tx = luaL_checkinteger(L, 2);
    lua_Integer ty = luaL_checkinteger(L, 3);
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_Integer maxTx = (lua_Integer)gTerrainActiveCollision->mapColumns * METATILE_EDGE_TILES;
    lua_Integer maxTy = (lua_Integer)gTerrainActiveCollision->mapRows * METATILE_EDGE_TILES;
    if (tx < 0 || ty < 0 || tx >= maxTx || ty >= maxTy) {
        lua_pushnil(L);
        return 1;
    }

    u32 cx = (u32)(tx / METATILE_EDGE_TILES);
    u32 cy = (u32)(ty / METATILE_EDGE_TILES);
    u32 lx = (u32)(tx % METATILE_EDGE_TILES);
    u32 ly = (u32)(ty % METATILE_EDGE_TILES);
    u32 cell = cy * (u32)gTerrainActiveCollision->mapColumns + cx;
    u32 sub = ly * METATILE_EDGE_TILES + lx;

    BgLayerState *bg = &gStageBgLayers[layer == 0 ? STAGE_BG_SLOT_MAP_HI : STAGE_BG_SLOT_MAP_LO];
    u16 chunkId = (bg->metatileGrid != NULL) ? bg->metatileGrid[cell]
                  : (gTerrainActiveCollision->layerMaps[layer] != NULL ? gTerrainActiveCollision->layerMaps[layer][cell] : 0);
    u16 visRaw = (bg->mapSrc != NULL) ? bg->mapSrc[(size_t)chunkId * TILES_PER_CHUNK + sub] : 0;
    u16 collTile = (gTerrainActiveCollision->blockDefs != NULL)
                       ? gTerrainActiveCollision->blockDefs[(size_t)chunkId * TILES_PER_CHUNK + sub]
                       : 0;

    lua_createtable(L, 0, 8);
    lua_pushinteger(L, visRaw & TILEENTRY_INDEX_MASK);
    lua_setfield(L, -2, "tile");
    lua_pushboolean(L, (visRaw & TILEENTRY_HFLIP_MASK) != 0);
    lua_setfield(L, -2, "flip_x");
    lua_pushboolean(L, (visRaw & TILEENTRY_VFLIP_MASK) != 0);
    lua_setfield(L, -2, "flip_y");
    lua_pushinteger(L, (visRaw & TILEENTRY_PALBANK_MASK) >> 12);
    lua_setfield(L, -2, "palette");
    lua_pushinteger(L, collTile);
    lua_setfield(L, -2, "coll_tile");
    lua_pushinteger(L, (gTerrainActiveCollision->flags != NULL) ? gTerrainActiveCollision->flags[collTile] : 0);
    lua_setfield(L, -2, "flags");
    lua_pushinteger(L, (gTerrainActiveCollision->tileAngles != NULL) ? gTerrainActiveCollision->tileAngles[collTile] : 0);
    lua_setfield(L, -2, "angle");
    lua_pushinteger(L, chunkId);
    lua_setfield(L, -2, "chunk_id");
    return 1;
}

static int Tiles_SetTile(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.tiles.set_tile");
    int layer = CheckTileLayer(L, 1);
    lua_Integer tx = luaL_checkinteger(L, 2);
    lua_Integer ty = luaL_checkinteger(L, 3);
    EnsureCowTiles(L);

    lua_Integer maxTx = (lua_Integer)sCowTiles.mapW * METATILE_EDGE_TILES;
    lua_Integer maxTy = (lua_Integer)sCowTiles.mapH * METATILE_EDGE_TILES;
    luaL_argcheck(L, tx >= 0 && tx < maxTx, 2, "tile x out of range");
    luaL_argcheck(L, ty >= 0 && ty < maxTy, 3, "tile y out of range");

    u16 visVal = 0, collVal = 0;
    ParseTileSpec(L, 4, &visVal, &collVal);

    u32 cx = (u32)(tx / METATILE_EDGE_TILES);
    u32 cy = (u32)(ty / METATILE_EDGE_TILES);
    u32 lx = (u32)(tx % METATILE_EDGE_TILES);
    u32 ly = (u32)(ty % METATILE_EDGE_TILES);
    u32 cell = cy * (u32)sCowTiles.mapW + cx;
    u32 sub = ly * METATILE_EDGE_TILES + lx;

    u16 chunkId = sCowTiles.visMap[layer][cell];

    /* Check if this chunk is referenced by any other cell; if so, clone it first
     * so editing one tile never mutates unrelated parts of the stage. */
    u32 refs = 0;
    u32 totalCells = (u32)sCowTiles.mapW * (u32)sCowTiles.mapH;
    for (int l = 0; l < TERRAIN_MAP_LAYERS && refs < 2; l++) {
        for (u32 i = 0; i < totalCells && refs < 2; i++) {
            if (sCowTiles.visMap[l][i] == chunkId) {
                refs++;
            }
        }
    }
    if (refs > 1) {
        u16 newId = sCowTiles.chunkCount;
        GrowCowChunks(L, (u16)(newId + 1u));
        memcpy(sCowTiles.visMetatiles + (size_t)newId * TILES_PER_CHUNK,
               sCowTiles.visMetatiles + (size_t)chunkId * TILES_PER_CHUNK, TILES_PER_CHUNK * sizeof(u16));
        memcpy(sCowTiles.collMetatiles + (size_t)newId * TILES_PER_CHUNK,
               sCowTiles.collMetatiles + (size_t)chunkId * TILES_PER_CHUNK, TILES_PER_CHUNK * sizeof(u16));
        sCowTiles.chunkCount = (u16)(newId + 1u);
        chunkId = newId;
        sCowTiles.visMap[layer][cell] = chunkId;
        sCowTiles.collMap[layer][cell] = (MetatileIndexType)chunkId;
    }

    sCowTiles.visMetatiles[(size_t)chunkId * TILES_PER_CHUNK + sub] = visVal;
    sCowTiles.collMetatiles[(size_t)chunkId * TILES_PER_CHUNK + sub] = collVal;
    MarkStageBgsDirty();
    lua_pushinteger(L, chunkId);
    return 1;
}

static int Tiles_GetChunkTiles(lua_State *L)
{
    lua_Integer chunkId = luaL_checkinteger(L, 1);
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushnil(L);
        return 1;
    }
    BgLayerState *bg = &gStageBgLayers[STAGE_BG_SLOT_MAP_HI];
    u16 count = sCowTiles.active
                    ? sCowTiles.chunkCount
                    : DetectStageChunkCount(gTerrainActiveCollision, bg, &gStageBgLayers[STAGE_BG_SLOT_MAP_LO]);
    luaL_argcheck(L, chunkId >= 0 && chunkId < count, 1, "chunk_id out of range");

    lua_createtable(L, TILES_PER_CHUNK, 0);
    for (int i = 0; i < TILES_PER_CHUNK; i++) {
        u16 visRaw = (bg->mapSrc != NULL) ? bg->mapSrc[(size_t)chunkId * TILES_PER_CHUNK + i] : 0;
        u16 collTile = (gTerrainActiveCollision->blockDefs != NULL)
                           ? gTerrainActiveCollision->blockDefs[(size_t)chunkId * TILES_PER_CHUNK + i]
                           : 0;
        lua_createtable(L, 0, 5);
        lua_pushinteger(L, visRaw & TILEENTRY_INDEX_MASK);
        lua_setfield(L, -2, "tile");
        lua_pushboolean(L, (visRaw & TILEENTRY_HFLIP_MASK) != 0);
        lua_setfield(L, -2, "flip_x");
        lua_pushboolean(L, (visRaw & TILEENTRY_VFLIP_MASK) != 0);
        lua_setfield(L, -2, "flip_y");
        lua_pushinteger(L, (visRaw & TILEENTRY_PALBANK_MASK) >> 12);
        lua_setfield(L, -2, "palette");
        lua_pushinteger(L, collTile);
        lua_setfield(L, -2, "coll_tile");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Tiles_CreateChunk(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.tiles.create_chunk");
    luaL_checktype(L, 1, LUA_TTABLE);
    EnsureCowTiles(L);

    u16 newId = sCowTiles.chunkCount;
    GrowCowChunks(L, (u16)(newId + 1u));

    u16 *visDst = sCowTiles.visMetatiles + (size_t)newId * TILES_PER_CHUNK;
    u16 *collDst = sCowTiles.collMetatiles + (size_t)newId * TILES_PER_CHUNK;

    if (!lua_isnoneornil(L, 2)) {
        lua_Integer baseId = luaL_checkinteger(L, 2);
        luaL_argcheck(L, baseId >= 0 && baseId < sCowTiles.chunkCount, 2, "base_chunk_id out of range");
        memcpy(visDst, sCowTiles.visMetatiles + (size_t)baseId * TILES_PER_CHUNK, TILES_PER_CHUNK * sizeof(u16));
        memcpy(collDst, sCowTiles.collMetatiles + (size_t)baseId * TILES_PER_CHUNK, TILES_PER_CHUNK * sizeof(u16));
    } else {
        memset(visDst, 0, TILES_PER_CHUNK * sizeof(u16));
        memset(collDst, 0, TILES_PER_CHUNK * sizeof(u16));
    }

    for (int i = 0; i < TILES_PER_CHUNK; i++) {
        lua_rawgeti(L, 1, i + 1);
        if (!lua_isnil(L, -1)) {
            u16 visVal = 0, collVal = 0;
            ParseTileSpec(L, -1, &visVal, &collVal);
            visDst[i] = visVal;
            collDst[i] = collVal;
        }
        lua_pop(L, 1);
    }

    sCowTiles.chunkCount = (u16)(newId + 1u);
    lua_pushinteger(L, newId);
    return 1;
}

static int Tiles_GetTileCollision(lua_State *L)
{
    lua_Integer collTile = luaL_checkinteger(L, 1);
    luaL_argcheck(L, collTile >= 0 && collTile <= 0xFFFF, 1, "coll_tile out of range");
    if (!gInGameplayStage || gTerrainActiveCollision == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 3);
    lua_createtable(L, 8, 0);
    for (int i = 0; i < 8; i++) {
        s8 h = (gTerrainActiveCollision->heightProfiles != NULL) ? gTerrainActiveCollision->heightProfiles[(size_t)collTile * 8 + i] : 0;
        lua_pushinteger(L, h);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "heights");
    lua_pushinteger(L, (gTerrainActiveCollision->tileAngles != NULL) ? gTerrainActiveCollision->tileAngles[collTile] : 0);
    lua_setfield(L, -2, "angle");
    lua_pushinteger(L, (gTerrainActiveCollision->flags != NULL) ? gTerrainActiveCollision->flags[collTile] : 0);
    lua_setfield(L, -2, "flags");
    return 1;
}

static const luaL_Reg kTilesFuncs[] = {
    { "map_size", Tiles_MapSize },
    { "chunk_count", Tiles_ChunkCount },
    { "get_chunk", Tiles_GetChunk },
    { "set_chunk", Tiles_SetChunk },
    { "get_tile", Tiles_GetTile },
    { "set_tile", Tiles_SetTile },
    { "get_chunk_tiles", Tiles_GetChunkTiles },
    { "create_chunk", Tiles_CreateChunk },
    { "get_tile_collision", Tiles_GetTileCollision },
    { NULL, NULL },
};

/* ============================================================================
 * Stage Effects Runtime Primitives (`sa3.stage_fx.*`)
 * ============================================================================ */

static int CheckBgId(lua_State *L, int idx)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        if (strcmp(s, "bg1") == 0 || strcmp(s, "hi") == 0) return 0;
        if (strcmp(s, "fg") == 0 || strcmp(s, "stage_fg") == 0) return 1;
        if (strcmp(s, "bg") == 0 || strcmp(s, "stage_bg") == 0) return 2;
        if (strcmp(s, "bg0") == 0 || strcmp(s, "lo") == 0) return 3;
        return luaL_argerror(L, idx, "bg must be 0..3 or \"bg0\"/\"bg1\"/\"fg\"/\"bg\"");
    }
    lua_Integer v = luaL_checkinteger(L, idx);
    luaL_argcheck(L, v >= 0 && v < 4, idx, "bg id must be 0..3");
    return (int)v;
}

static u16 ParseColor555(lua_State *L, int idx)
{
    if (lua_isinteger(L, idx)) {
        return (u16)(lua_tointeger(L, idx) & 0x7FFF);
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        unsigned int r = 0, g = 0, b = 0;
        if (s[0] == '#') s++;
        if (sscanf(s, "%02x%02x%02x", &r, &g, &b) == 3) {
            return Rgba_To555(RGBA(r, g, b, 255));
        }
        return (u16)luaL_argerror(L, idx, "color string must be \"#rrggbb\"");
    }
    return (u16)luaL_argerror(L, idx, "color must be a 15-bit integer or \"#rrggbb\" string");
}

static int StageFx_SetBgScroll(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_bg_scroll");
    int bg = CheckBgId(L, 1);
    s16 x = (s16)luaL_checkinteger(L, 2);
    s16 y = (s16)luaL_checkinteger(L, 3);
    gBgScrollShadow[bg][0] = x;
    gBgScrollShadow[bg][1] = y;
    return 0;
}

static int StageFx_GetBgScroll(lua_State *L)
{
    int bg = CheckBgId(L, 1);
    lua_pushinteger(L, gBgScrollShadow[bg][0]);
    lua_pushinteger(L, gBgScrollShadow[bg][1]);
    return 2;
}

static int StageFx_SetBgRegs(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_bg_regs");
    int bg = CheckBgId(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    BgLayerState *b = &gStageBgLayers[bg];

    lua_getfield(L, 2, "charbase");
    if (!lua_isnil(L, -1)) {
        int cb = (int)luaL_checkinteger(L, -1);
        luaL_argcheck(L, cb >= 0 && cb <= 3, 2, "charbase must be 0..3");
        b->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(cb);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "screenbase");
    if (!lua_isnil(L, -1)) {
        int sb = (int)luaL_checkinteger(L, -1);
        luaL_argcheck(L, sb >= 0 && sb <= 31, 2, "screenbase must be 0..31");
        b->vramMap = (void *)BG_SCREEN_ADDR(sb);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "clear_screenbase");
    if (lua_toboolean(L, -1) && b->vramMap != NULL) {
        memset(b->vramMap, 0, 0x800);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "target_tiles_x");
    if (!lua_isnil(L, -1)) {
        b->viewTilesX = (u16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "target_tiles_y");
    if (!lua_isnil(L, -1)) {
        b->viewTilesY = (u16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "flags");
    if (!lua_isnil(L, -1)) {
        b->flags = (u16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "bgcnt");
    if (!lua_isnil(L, -1)) {
        gBgControlRegs[bg] = (u16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "tilemap_id");
    if (!lua_isnil(L, -1)) {
        b->mapAssetId = (u16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "draw");
    if (lua_toboolean(L, -1)) {
        BgLayer_RenderTilemap(b);
    }
    lua_pop(L, 1);

    return 0;
}

static int StageFx_UpdateBgAnimTiles(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.update_bg_anim_tiles");
    int bg = CheckBgId(L, 1);
    BgLayer_StreamAnimFrames(&gStageBgLayers[bg]);
    return 0;
}

static int StageFx_SetParallaxMask(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_parallax_mask");
    gParallaxBgMask = (u8)(luaL_checkinteger(L, 1) & 0xF);
    return 0;
}

static int StageFx_GetParallaxMask(lua_State *L)
{
    lua_pushinteger(L, gParallaxBgMask);
    return 1;
}

static winreg_t ReadWinRangeEntry(lua_State *L, int idx)
{
    idx = lua_absindex(L, idx);
    if (lua_istable(L, idx)) {
        lua_rawgeti(L, idx, 1);
        lua_Integer left = (lua_Integer)lround((double)lua_tonumber(L, -1));
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 2);
        lua_Integer right = (lua_Integer)lround((double)lua_tonumber(L, -1));
        lua_pop(L, 1);
        if (left < 0) left = 0;
        if (left > 0xFFFF) left = 0xFFFF;
        if (right < 0) right = 0;
        if (right > 0xFFFF) right = 0xFFFF;
        return WIN_RANGE((u16)left, (u16)right);
    }
    return (winreg_t)(u32)lua_tointeger(L, idx);
}

static u16 ClampWinCoord(lua_State *L, int idx)
{
    lua_Integer v = (lua_Integer)lround((double)luaL_checknumber(L, idx));
    if (v < 0) {
        return 0;
    }
    if (v > 0xFFFF) {
        return 0xFFFF;
    }
    return (u16)v;
}

static int StageFx_SetDispCntMask(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_disp_cnt_mask");
    u16 bits = (u16)luaL_checkinteger(L, 1);
    bool32 replace = lua_toboolean(L, 2);
    if (replace) {
        gStageData.mapLayerDispCnt = bits;
    } else {
        gStageData.mapLayerDispCnt |= bits;
    }
    return 0;
}

static int StageFx_SetDispCntBits(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_disp_cnt_bits");
    u16 setMask = (u16)(u32)luaL_optinteger(L, 1, 0);
    u16 clearMask = (u16)(u32)luaL_optinteger(L, 2, 0);
    if (clearMask != 0) {
        gDisplayControl &= (u16)~clearMask;
    }
    if (setMask != 0) {
        gDisplayControl |= setMask;
        if ((setMask & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON)) != 0) {
            sStageFxUsedWinBlend = TRUE;
        }
    }
    return 0;
}

static int StageFx_GetDispCnt(lua_State *L)
{
    lua_pushinteger(L, gDisplayControl);
    return 1;
}

static int StageFx_SetWin(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_win");
    sStageFxUsedWinBlend = TRUE;
    int winIdx = (int)luaL_checkinteger(L, 1);
    luaL_argcheck(L, winIdx == 0 || winIdx == 1, 1, "win_idx must be 0 or 1");
    u16 x0 = ClampWinCoord(L, 2);
    u16 x1 = ClampWinCoord(L, 3);
    u16 y0 = ClampWinCoord(L, 4);
    u16 y1 = ClampWinCoord(L, 5);
    if (winIdx == 0) {
        gWindowRegs[WINREG_WIN0H] = WIN_RANGE(x0, x1);
        gWindowRegs[WINREG_WIN0V] = WIN_RANGE(y0, y1);
    } else {
        gWindowRegs[WINREG_WIN1H] = WIN_RANGE(x0, x1);
        gWindowRegs[WINREG_WIN1V] = WIN_RANGE(y0, y1);
    }
    if (!lua_isnoneornil(L, 6)) {
        gWindowRegs[WINREG_WININ] = (winreg_t)(u32)luaL_checkinteger(L, 6);
    }
    if (!lua_isnoneornil(L, 7)) {
        gWindowRegs[WINREG_WINOUT] = (winreg_t)(u32)luaL_checkinteger(L, 7);
    }
    return 0;
}

static int StageFx_ClearWin(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.clear_win");
    u16 clearMask = (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON);
    if (!lua_isnoneornil(L, 1)) {
        if (lua_isboolean(L, 1)) {
            clearMask = lua_toboolean(L, 1) ? (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON) : 0;
        } else {
            clearMask = (u16)((u32)luaL_checkinteger(L, 1) & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON));
        }
    }
    if (clearMask != 0) {
        gDisplayControl &= (u16)~clearMask;
    }
    if (clearMask & DISPCNT_WIN0_ON) {
        gWindowRegs[WINREG_WIN0H] = 0;
        gWindowRegs[WINREG_WIN0V] = 0;
        gWindowRegs[WINREG_WININ] &= (winreg_t)~0x00FFu;
    }
    if (clearMask & DISPCNT_WIN1_ON) {
        gWindowRegs[WINREG_WIN1H] = 0;
        gWindowRegs[WINREG_WIN1V] = 0;
        gWindowRegs[WINREG_WININ] &= (winreg_t)~0xFF00u;
    }
    if ((gDisplayControl & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON)) == 0) {
        memset(gWindowRegs, 0, sizeof(gWindowRegs));
    }
    return 0;
}

static int StageFx_SetBlend(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_blend");
    sStageFxUsedWinBlend = TRUE;
    gBlendRegs.ctrlBits = (u16)(u32)luaL_checkinteger(L, 1);
    if (!lua_isnoneornil(L, 2)) {
        gBlendRegs.alphaWeights = (u16)(u32)luaL_checkinteger(L, 2);
    }
    if (!lua_isnoneornil(L, 3)) {
        gBlendRegs.fadeAmount = (u16)(u32)luaL_checkinteger(L, 3);
    }
    return 0;
}

static int StageFx_GetBlend(lua_State *L)
{
    lua_pushinteger(L, gBlendRegs.ctrlBits);
    lua_pushinteger(L, gBlendRegs.alphaWeights);
    lua_pushinteger(L, gBlendRegs.fadeAmount);
    return 3;
}

static int StageFx_ClearBlend(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.clear_blend");
    (void)L;
    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;
    return 0;
}

static int StageFx_SetHBlank(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_hblank");
    const char *target = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    void *reg = NULL;
    bool32 isWinH = FALSE;
    if (strcmp(target, "bg0_x") == 0) reg = (void *)&REG_BG0HOFS;
    else if (strcmp(target, "bg0_y") == 0) reg = (void *)&REG_BG0VOFS;
    else if (strcmp(target, "bg1_x") == 0) reg = (void *)&REG_BG1HOFS;
    else if (strcmp(target, "bg1_y") == 0) reg = (void *)&REG_BG1VOFS;
    else if (strcmp(target, "bg2_x") == 0) reg = (void *)&REG_BG2HOFS;
    else if (strcmp(target, "bg2_y") == 0) reg = (void *)&REG_BG2VOFS;
    else if (strcmp(target, "bg3_x") == 0) reg = (void *)&REG_BG3HOFS;
    else if (strcmp(target, "bg3_y") == 0) reg = (void *)&REG_BG3VOFS;
    else if (strcmp(target, "win0_h") == 0) { reg = (void *)&REG_WIN0H; isWinH = TRUE; }
    else if (strcmp(target, "win1_h") == 0) { reg = (void *)&REG_WIN1H; isWinH = TRUE; }
    else {
        return luaL_argerror(L, 1, "target must be \"bg0_x\"..\"bg3_y\", \"win0_h\", or \"win1_h\"");
    }

    if (gHBlankScrollFront == NULL) {
        return 0;
    }

    if (isWinH) {
        sStageFxUsedWinBlend = TRUE;
        lua_Integer len = luaL_len(L, 2);
        int limit = (len > (lua_Integer)DISPLAY_HEIGHT) ? (int)len : (int)DISPLAY_HEIGHT;
        if (limit > MAX_HBLANK_LINES) {
            limit = MAX_HBLANK_LINES;
        }
        winreg_t *dst = (winreg_t *)gHBlankScrollFront;
        for (int i = 0; i < MAX_HBLANK_LINES; i++) {
            dst[i] = 0;
        }
        for (int i = 0; i < limit; i++) {
            lua_rawgeti(L, 2, i + 1);
            if (!lua_isnil(L, -1)) {
                dst[i] = ReadWinRangeEntry(L, -1);
            }
            lua_pop(L, 1);
        }
        gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
        gHBlankDmaDest = reg;
        gHBlankDmaBytes = (u16)sizeof(winreg_t);
        return 0;
    }

    lua_Integer n = luaL_len(L, 2);
    if (n > MAX_HBLANK_LINES) {
        n = MAX_HBLANK_LINES;
    }
    u16 *dst = (u16 *)gHBlankScrollFront;
    for (lua_Integer i = 0; i < n; i++) {
        lua_rawgeti(L, 2, i + 1);
        dst[i] = (u16)(lua_tointeger(L, -1) & 0xFFFF);
        lua_pop(L, 1);
    }
    for (lua_Integer i = n; i < MAX_HBLANK_LINES; i++) {
        dst[i] = 0;
    }

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = reg;
    gHBlankDmaBytes = 2;
    return 0;
}

static int StageFx_GetHBlankLines(lua_State *L)
{
    int bg = CheckBgId(L, 1);
    s32 lines = (!(gParallaxBgMask & (1 << bg))) ? (s32)DISPLAY_HEIGHT : (s32)BG_NATIVE_HEIGHT;
    lua_pushinteger(L, lines);
    return 1;
}

static int StageFx_ClearHBlank(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.clear_hblank");
    (void)L;
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    return 0;
}

static int StageFx_SetBgColor(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_bg_color");
    lua_Integer idx = luaL_checkinteger(L, 1);
    luaL_argcheck(L, idx >= 0 && idx < 256, 1, "palette index must be 0..255");
    u16 c555 = ParseColor555(L, 2);
    if (FLAGS_PALETTE_FILTER_BG & gCoreFlags) {
        PaletteFilter_UploadBgThroughMap(&c555, (u8)idx, 1);
    } else {
        gBgPaletteShadow[idx] = c555;
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    }
    return 0;
}

static int StageFx_GetBgColor(lua_State *L)
{
    lua_Integer idx = luaL_checkinteger(L, 1);
    luaL_argcheck(L, idx >= 0 && idx < 256, 1, "palette index must be 0..255");
    lua_pushinteger(L, gBgPaletteShadow[idx]);
    return 1;
}

static int StageFx_CopyBgPalette(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.copy_bg_palette");
    lua_Integer offset = luaL_checkinteger(L, 1);
    luaL_argcheck(L, offset >= 0 && offset < 256, 1, "palette offset must be 0..255");
    luaL_checktype(L, 2, LUA_TTABLE);
    bool32 forceMasked = lua_toboolean(L, 3);

    lua_Integer count = luaL_len(L, 2);
    if (count <= 0) {
        return 0;
    }
    if (offset + count > 256) {
        count = 256 - offset;
    }
    u16 buf[256];
    for (lua_Integer i = 0; i < count; i++) {
        lua_rawgeti(L, 2, i + 1);
        buf[i] = ParseColor555(L, -1);
        lua_pop(L, 1);
    }
    if (forceMasked || (FLAGS_PALETTE_FILTER_BG & gCoreFlags)) {
        PaletteFilter_UploadBgThroughMap(buf, (u8)offset, (u16)count);
    } else {
        memcpy(&gBgPaletteShadow[offset], buf, (size_t)count * sizeof(u16));
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    }
    return 0;
}

static int StageFx_ApplyBgColorList(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.apply_bg_color_list");
    lua_Integer offset = luaL_checkinteger(L, 1);
    luaL_argcheck(L, offset >= 0 && offset < 256, 1, "palette offset must be 0..255");
    const char *name = luaL_checkstring(L, 2);
    u16 listId = Colors_Find(name);
    if (listId == COLORS_NONE) {
        return luaL_error(L, "sa3.stage_fx.apply_bg_color_list: unknown color list '%s'", name);
    }
    const ColorList *cl = Colors_Get(listId);
    if (cl == NULL || cl->count == 0) {
        return 0;
    }
    u16 count = cl->count;
    if (offset + count > 256) {
        count = (u16)(256 - offset);
    }
    if (FLAGS_PALETTE_FILTER_BG & gCoreFlags) {
        PaletteFilter_UploadBgThroughMap(cl->c555, (u8)offset, count);
    } else {
        memcpy(&gBgPaletteShadow[offset], cl->c555, (size_t)count * sizeof(u16));
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    }
    return 0;
}

static int StageFx_GetPalAnimData(lua_State *L)
{
    lua_Integer slot = luaL_checkinteger(L, 1);
    if (slot < 0 || slot >= 26) {
        lua_newtable(L);
        return 1;
    }
    u16 entryCount = kBgPaletteAnimDefCounts[slot];
    const StagePalAnimEntry *entries = kBgPaletteAnimSets[slot];
    lua_createtable(L, entryCount, 0);
    if (entries == NULL || entryCount == 0) {
        return 1;
    }
    for (u16 i = 0; i < entryCount; i++) {
        const StagePalAnimEntry *e = &entries[i];
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, e->offset);
        lua_setfield(L, -2, "offset");
        lua_pushinteger(L, e->length);
        lua_setfield(L, -2, "length");

        lua_createtable(L, e->frameCount, 0);
        if (e->ptr != NULL) {
            u32 stride = (u32)e->length + 1u;
            for (u16 f = 0; f < e->frameCount; f++) {
                const u16 *framePtr = &e->ptr[(size_t)f * stride];
                lua_createtable(L, 0, 2);
                lua_pushinteger(L, framePtr[0]);
                lua_setfield(L, -2, "delay");
                lua_createtable(L, e->length, 0);
                for (u16 c = 0; c < e->length; c++) {
                    lua_pushinteger(L, framePtr[1 + c]);
                    lua_rawseti(L, -2, c + 1);
                }
                lua_setfield(L, -2, "colors");
                lua_rawseti(L, -2, f + 1);
            }
        }
        lua_setfield(L, -2, "frames");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int StageFx_SetPlayerColors(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_player_colors");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (p->bodyDraw == NULL) {
        return 0;
    }
    if (lua_isnoneornil(L, 2)) {
        p->bodyDraw->s.colors = COLORS_NONE;
        return 0;
    }
    const char *name = luaL_checkstring(L, 2);
    u16 id = Colors_Find(name);
    if (id == COLORS_NONE) {
        return luaL_error(L, "sa3.stage_fx.set_player_colors: unknown color list '%s'", name);
    }
    p->bodyDraw->s.colors = id;
    return 0;
}

static int StageFx_SetPlayerLook(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_player_look");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (p->bodyDraw == NULL) {
        return 0;
    }
    if (lua_isnoneornil(L, 2)) {
        p->bodyDraw->s.look = LOOK_NONE;
        return 0;
    }
    const char *name = luaL_checkstring(L, 2);
    u16 id = Look_Find(name);
    if (id == LOOK_NONE) {
        return luaL_error(L, "sa3.stage_fx.set_player_look: unknown look '%s'", name);
    }
    p->bodyDraw->s.look = id;
    return 0;
}

static void ClearDynamicWater(void)
{
    free(sDynamicWaterRanges);
    sDynamicWaterRanges = NULL;
    sDynamicWaterCount = 0;
    gStageData.waterBoxes = NULL;
    gStageData.waterBoxCount = 0;
}

static int StageFx_SetWaterRanges(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_water_ranges");
    luaL_checktype(L, 1, LUA_TTABLE);
    u16 blend = (u16)luaL_optinteger(L, 2, 0);
    u32 flags = (u32)luaL_optinteger(L, 3, 0);

    lua_Integer n = luaL_len(L, 1);
    if (n <= 0) {
        ClearDynamicWater();
        return 0;
    }
    if (n > 255) {
        n = 255;
    }

    WaterBox *arr = (WaterBox *)calloc((size_t)n, sizeof(WaterBox));
    if (arr == NULL) {
        return luaL_error(L, "sa3.stage_fx.set_water_ranges: out of memory");
    }

    for (lua_Integer i = 0; i < n; i++) {
        lua_rawgeti(L, 1, i + 1);
        if (!lua_istable(L, -1)) {
            free(arr);
            return luaL_error(L, "sa3.stage_fx.set_water_ranges: entry %d must be a table", (int)(i + 1));
        }
        lua_getfield(L, -1, "min_x"); arr[i].leftEdge = (u16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
        lua_getfield(L, -1, "min_y"); arr[i].topEdge = (u16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
        lua_getfield(L, -1, "max_x"); arr[i].maxX = (u16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
        lua_getfield(L, -1, "max_y"); arr[i].bottomEdge = (u16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
        lua_pop(L, 1);
    }

    free(sDynamicWaterRanges);
    sDynamicWaterRanges = arr;
    sDynamicWaterCount = (u16)n;
    gStageData.waterBoxes = sDynamicWaterRanges;
    gStageData.waterBoxCount = (u8)sDynamicWaterCount;

    s32 blendPacked = (s32)(((u32)blend << 16) | (u32)blend);
    if (gCameraState.waterTask == NULL) {
        Water_StartStageTask(blendPacked, flags);
    } else {
        WaterEffectState *w = (WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
        w->tintPair = (u32)blendPacked;
        w->flags = flags & 0x100;
    }
    return 0;
}

static int StageFx_ClearWater(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.clear_water");
    (void)L;
    ClearDynamicWater();
    if (gCameraState.waterTask != NULL) {
        Tasks_Kill(gCameraState.waterTask);
        gCameraState.waterTask = NULL;
    }
    return 0;
}

static int GetCurrentWaterY(void)
{
    if (gCameraState.waterTask != NULL) {
        const WaterEffectState *w = (const WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
        if (w->surfaceY >= 0) {
            return w->surfaceY;
        }
    }
    if (gStageData.waterBoxCount > 0 && gStageData.waterBoxes != NULL) {
        return gStageData.waterBoxes[0].topEdge;
    }
    return -1;
}

static void SetCurrentWaterY(lua_State *L, int y)
{
    if (y < 0) {
        ClearDynamicWater();
        if (gCameraState.waterTask != NULL) {
            Tasks_Kill(gCameraState.waterTask);
            gCameraState.waterTask = NULL;
        }
        return;
    }
    if (y > 0xFFFF) {
        y = 0xFFFF;
    }
    if (sDynamicWaterRanges == NULL) {
        /* Copy existing stage water ranges or create a full-stage water rect. */
        u16 count = (gStageData.waterBoxCount > 0 && gStageData.waterBoxes != NULL)
                        ? gStageData.waterBoxCount
                        : 1;
        sDynamicWaterRanges = (WaterBox *)calloc(count, sizeof(WaterBox));
        if (sDynamicWaterRanges == NULL) {
            luaL_error(L, "water_y: out of memory");
            return;
        }
        sDynamicWaterCount = count;
        if (gStageData.waterBoxCount > 0 && gStageData.waterBoxes != NULL) {
            memcpy(sDynamicWaterRanges, gStageData.waterBoxes, count * sizeof(WaterBox));
        } else {
            sDynamicWaterRanges[0].leftEdge = 0;
            sDynamicWaterRanges[0].topEdge = (u16)y;
            sDynamicWaterRanges[0].maxX = (u16)(gCameraState.maxX > 0 ? gCameraState.maxX : 0xFFFF);
            sDynamicWaterRanges[0].bottomEdge = (u16)(gCameraState.limitBottom > 0 ? gCameraState.limitBottom : 0xFFFF);
        }
        gStageData.waterBoxes = sDynamicWaterRanges;
        gStageData.waterBoxCount = (u8)sDynamicWaterCount;
    }
    for (u16 i = 0; i < sDynamicWaterCount; i++) {
        sDynamicWaterRanges[i].topEdge = (u16)y;
    }
    if (gCameraState.waterTask == NULL) {
        Water_StartStageTask((0x7FC2 << 16) | 0x7FC2, 0);
    }
    if (gCameraState.waterTask != NULL) {
        WaterEffectState *w = (WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
        w->surfaceY = (s16)y;
        w->goalSurfaceY = (s16)y;
    }
}

static int StageFx_GetWaterY(lua_State *L)
{
    int y = GetCurrentWaterY();
    if (y < 0) {
        lua_pushnil(L);
    } else {
        lua_pushinteger(L, y);
    }
    return 1;
}

static int StageFx_SetWaterY(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_water_y");
    if (lua_isnoneornil(L, 1)) {
        SetCurrentWaterY(L, -1);
    } else {
        SetCurrentWaterY(L, (int)luaL_checkinteger(L, 1));
    }
    return 0;
}

static int StageFx_IsWaterActive(lua_State *L)
{
    bool32 active = FALSE;
    if (gCameraState.waterTask != NULL) {
        const WaterEffectState *w = (const WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
        active = w->isActive != 0;
    }
    lua_pushboolean(L, active);
    return 1;
}

static void ApplyStageGravity(int dir)
{
    sStageGravity = (dir < 0) ? -1 : 1;
    if (!gInGameplayStage) {
        return;
    }
    for (int i = 0; i < (int)ARRAY_COUNT(gPlayers); i++) {
        if (sStageGravity < 0) {
            gPlayers[i].moveState |= MOVE_FLAG_GRAVITY_FLIPPED;
        } else {
            gPlayers[i].moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
        }
    }
}

static int ParseGravityArg(lua_State *L, int idx)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        if (strcmp(s, "down") == 0 || strcmp(s, "normal") == 0) return 1;
        if (strcmp(s, "up") == 0 || strcmp(s, "flipped") == 0) return -1;
        return luaL_argerror(L, idx, "gravity must be \"down\", \"up\", 1, or -1");
    }
    lua_Number n = luaL_checknumber(L, idx);
    return (n < 0) ? -1 : 1;
}

static int StageFx_GetGravity(lua_State *L)
{
    lua_pushinteger(L, sStageGravity);
    return 1;
}

static int StageFx_SetGravity(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.set_gravity");
    ApplyStageGravity(ParseGravityArg(L, 1));
    return 0;
}

static int StageFx_Sin(lua_State *L)
{
    lua_Integer angle = luaL_checkinteger(L, 1);
    lua_pushinteger(L, SIN(angle & 0x3FF));
    return 1;
}

static int StageFx_Cos(lua_State *L)
{
    lua_Integer angle = luaL_checkinteger(L, 1);
    lua_pushinteger(L, COS(angle & 0x3FF));
    return 1;
}

static int StageFx_ActiveStageId(lua_State *L)
{
    if (sActiveStageId[0] != '\0') {
        lua_pushstring(L, sActiveStageId);
    } else if (gInGameplayStage) {
        lua_pushstring(L, ModStageFx_VanillaStageId(gStageData.mapId));
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int StageFx_VanillaStageIdLua(lua_State *L)
{
    lua_Integer level = luaL_checkinteger(L, 1);
    lua_pushstring(L, ModStageFx_VanillaStageId((int)level));
    return 1;
}

static int StageFx_LoadStageScriptLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage_fx.load_stage_script");
    const char *stageId = luaL_checkstring(L, 1);
    const char *relPath = luaL_checkstring(L, 2);
    char fullPath[1536];
    int modIdx = ModLua_CurrentMod();
    if (modIdx >= 0) {
        if (!ModLua_ResolveModPath(modIdx, relPath, fullPath, sizeof(fullPath))) {
            return luaL_error(L, "sa3.stage_fx.load_stage_script: unsafe path '%s'", relPath);
        }
    } else {
        if (!ModLua_VanillaPath(relPath, fullPath, sizeof(fullPath))) {
            return luaL_error(L, "sa3.stage_fx.load_stage_script: cannot resolve '%s'", relPath);
        }
    }
    lua_pushboolean(L, ModStageFx_LoadStageScript(stageId, fullPath));
    return 1;
}

static const luaL_Reg kStageFxFuncs[] = {
    { "set_bg_scroll", StageFx_SetBgScroll },
    { "get_bg_scroll", StageFx_GetBgScroll },
    { "set_bg_regs", StageFx_SetBgRegs },
    { "update_bg_anim_tiles", StageFx_UpdateBgAnimTiles },
    { "set_parallax_mask", StageFx_SetParallaxMask },
    { "get_parallax_mask", StageFx_GetParallaxMask },
    { "set_disp_cnt_mask", StageFx_SetDispCntMask },
    { "set_dispcnt_bits", StageFx_SetDispCntBits },
    { "get_dispcnt", StageFx_GetDispCnt },
    { "set_win", StageFx_SetWin },
    { "clear_win", StageFx_ClearWin },
    { "set_blend", StageFx_SetBlend },
    { "get_blend", StageFx_GetBlend },
    { "clear_blend", StageFx_ClearBlend },
    { "set_hblank", StageFx_SetHBlank },
    { "get_hblank_lines", StageFx_GetHBlankLines },
    { "clear_hblank", StageFx_ClearHBlank },
    { "set_bg_color", StageFx_SetBgColor },
    { "get_bg_color", StageFx_GetBgColor },
    { "copy_bg_palette", StageFx_CopyBgPalette },
    { "apply_bg_color_list", StageFx_ApplyBgColorList },
    { "get_pal_anim_data", StageFx_GetPalAnimData },
    { "set_player_colors", StageFx_SetPlayerColors },
    { "set_player_look", StageFx_SetPlayerLook },
    { "set_water_ranges", StageFx_SetWaterRanges },
    { "clear_water", StageFx_ClearWater },
    { "get_water_y", StageFx_GetWaterY },
    { "set_water_y", StageFx_SetWaterY },
    { "is_water_active", StageFx_IsWaterActive },
    { "get_gravity", StageFx_GetGravity },
    { "set_gravity", StageFx_SetGravity },
    { "sin", StageFx_Sin },
    { "cos", StageFx_Cos },
    { "active_stage_id", StageFx_ActiveStageId },
    { "vanilla_stage_id", StageFx_VanillaStageIdLua },
    { "load_stage_script", StageFx_LoadStageScriptLua },
    { NULL, NULL },
};

/* ============================================================================
 * Stage Script Loader & Hook Dispatchers
 * ============================================================================ */

bool32 ModStageFx_LoadStageScript(const char *stageId, const char *scriptPath)
{
    lua_State *L = ModLua_State();
    if (L == NULL || stageId == NULL || stageId[0] == '\0' || scriptPath == NULL || scriptPath[0] == '\0') {
        return FALSE;
    }

    int top = lua_gettop(L);
    if (luaL_loadfile(L, scriptPath) != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        ModLua_LogLevel(ModLua_CurrentMod(), MOD_LOG_ERROR, "stage.lua '%s': %s", scriptPath, msg ? msg : "load error");
        lua_settop(L, top);
        return FALSE;
    }

    if (!ModLua_PCall(ModLua_CurrentMod(), 0, 1, "stage.lua")) {
        lua_settop(L, top);
        return FALSE;
    }

    if (lua_istable(L, -1)) {
        char err[256];
        bool32 ok = StageFx_Apply(L, stageId, lua_gettop(L), CONTENT_REPLACE, scriptPath, err, sizeof(err));
        if (!ok) {
            ModLua_LogLevel(ModLua_CurrentMod(), MOD_LOG_ERROR, "stage.lua '%s': %s", scriptPath, err);
            lua_settop(L, top);
            return FALSE;
        }
    }

    lua_settop(L, top);
    return TRUE;
}

static int ResolveActiveStageFx(int level, const char *stageId)
{
    int idx = -1;
    if (stageId != NULL && stageId[0] != '\0') {
        idx = FindStageFx(stageId);
        if (idx >= 0 && !SFX_AT(idx)->disabled) {
            return idx;
        }
    }
    const char *vanillaId = ModStageFx_VanillaStageId(level);
    if (vanillaId != NULL && vanillaId[0] != '\0') {
        idx = FindStageFx(vanillaId);
        if (idx >= 0 && !SFX_AT(idx)->disabled) {
            return idx;
        }
    }
    return -1;
}

static void PushStageCtx(lua_State *L, const StageFxDef *d)
{
    if (d->stateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, d->stateRef);
    } else {
        lua_newtable(L);
    }
    lua_pushstring(L, sActiveStageId);
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, sActiveStageLevel);
    lua_setfield(L, -2, "level");
}

void ModStageFx_OnStageLoad(int level, const char *stageId)
{
    lua_State *L = ModLua_State();
    FreeCowTiles();
    sStageGravity = 1;
    sActiveStageLevel = level;
    if (stageId != NULL && stageId[0] != '\0') {
        snprintf(sActiveStageId, sizeof(sActiveStageId), "%s", stageId);
    } else {
        snprintf(sActiveStageId, sizeof(sActiveStageId), "%s", ModStageFx_VanillaStageId(level));
    }

    sActiveStageFxIdx = ResolveActiveStageFx(level, sActiveStageId);
    if (L == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    if (d->disabled || d->onLoadRef == LUA_NOREF) {
        return;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onLoadRef);
    PushStageCtx(L, d);
    ModLua_PCall(d->ownerMod, 1, 0, "stage.lua on_load");
    lua_settop(L, top);
}

void ModStageFx_OnUpdate(void)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    if (d->disabled || d->onUpdateRef == LUA_NOREF) {
        return;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onUpdateRef);
    PushStageCtx(L, d);
    ModLua_PCall(d->ownerMod, 1, 0, "stage.lua on_update");
    lua_settop(L, top);
}

bool32 ModStageFx_OnBgScroll(s32 camX, s32 camY)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return FALSE;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    if (d->disabled || d->onBgScrollRef == LUA_NOREF) {
        return FALSE;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onBgScrollRef);
    lua_pushinteger(L, camX);
    lua_pushinteger(L, camY);
    PushStageCtx(L, d);
    bool32 ok = ModLua_PCall(d->ownerMod, 3, 0, "stage.lua on_bg_scroll");
    lua_settop(L, top);
    return ok;
}

bool32 ModStageFx_HasDrawBg(void)
{
    if (ModLua_State() == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return FALSE;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    return (!d->disabled && d->onDrawBgRef != LUA_NOREF) ? TRUE : FALSE;
}

void ModStageFx_OnDrawBg(u16 *fb, int w, int h)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    if (d->disabled || d->onDrawBgRef == LUA_NOREF) {
        return;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onDrawBgRef);
    ModLuaApi_PushHud(L, fb, w, h);
    PushStageCtx(L, d);
    ModLua_PCall(d->ownerMod, 2, 0, "stage.lua on_draw_bg");
    ModLuaApi_EndHudScope();
    lua_settop(L, top);
}

void ModStageFx_OnDrawFg(u16 *fb, int w, int h)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !SFX_OK(sActiveStageFxIdx)) {
        return;
    }
    StageFxDef *d = SFX_AT(sActiveStageFxIdx);
    if (d->disabled || d->onDrawFgRef == LUA_NOREF) {
        return;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onDrawFgRef);
    ModLuaApi_PushHud(L, fb, w, h);
    PushStageCtx(L, d);
    ModLua_PCall(d->ownerMod, 2, 0, "stage.lua on_draw_fg");
    ModLuaApi_EndHudScope();
    lua_settop(L, top);
}

void ModStageFx_OnStageUnload(void)
{
    lua_State *L = ModLua_State();
    if (L != NULL && SFX_OK(sActiveStageFxIdx)) {
        StageFxDef *d = SFX_AT(sActiveStageFxIdx);
        if (!d->disabled && d->onUnloadRef != LUA_NOREF) {
            int top = lua_gettop(L);
            lua_rawgeti(L, LUA_REGISTRYINDEX, d->onUnloadRef);
            PushStageCtx(L, d);
            ModLua_PCall(d->ownerMod, 1, 0, "stage.lua on_unload");
            lua_settop(L, top);
        }
    }
    FreeCowTiles();
    ClearDynamicWater();
    if (sStageFxUsedWinBlend) {
        gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
        gDisplayControl &= (u16)~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON);
        memset(gWindowRegs, 0, sizeof(gWindowRegs));
        memset(&gBlendRegs, 0, sizeof(gBlendRegs));
        sStageFxUsedWinBlend = FALSE;
    }
    sActiveStageFxIdx = -1;
    sActiveStageId[0] = '\0';
    sActiveStageLevel = -1;
    sStageGravity = 1;
}

/* ---- Background Palette Cycling Dispatch ---- */

static int FindPaletteHandler(void)
{
    if (SFX_OK(sActiveStageFxIdx)) {
        StageFxDef *d = SFX_AT(sActiveStageFxIdx);
        if (!d->disabled && (d->onPalInitRef != LUA_NOREF || d->onPalUpdateRef != LUA_NOREF)) {
            return sActiveStageFxIdx;
        }
    }
    int idx = FindStageFx("palettes");
    if (idx >= 0 && !SFX_AT(idx)->disabled) {
        return idx;
    }
    return -1;
}

bool32 ModStageFx_OnPaletteInit(u8 slot)
{
    lua_State *L = ModLua_State();
    int idx = FindPaletteHandler();
    if (L == NULL || idx < 0) {
        return FALSE;
    }
    StageFxDef *d = SFX_AT(idx);
    if (d->onPalInitRef == LUA_NOREF) {
        return FALSE;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onPalInitRef);
    lua_pushinteger(L, slot);
    PushStageCtx(L, d);
    bool32 ok = ModLua_PCall(d->ownerMod, 2, 0, "stage_fx on_palette_init");
    lua_settop(L, top);
    return ok;
}

bool32 ModStageFx_OnPaletteUpdate(u8 slot)
{
    lua_State *L = ModLua_State();
    int idx = FindPaletteHandler();
    if (L == NULL || idx < 0) {
        return FALSE;
    }
    StageFxDef *d = SFX_AT(idx);
    if (d->onPalUpdateRef == LUA_NOREF) {
        return FALSE;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, d->onPalUpdateRef);
    lua_pushinteger(L, slot);
    PushStageCtx(L, d);
    bool32 ok = ModLua_PCall(d->ownerMod, 2, 0, "stage_fx on_palette_update");
    lua_settop(L, top);
    return ok;
}

/* ---- Water Initialization Dispatch ---- */

bool32 ModStageFx_InitWater(int level, const char *stageId)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return FALSE;
    }
    const char *id = (stageId != NULL && stageId[0] != '\0') ? stageId : ModStageFx_VanillaStageId(level);
    int idx = ResolveActiveStageFx(level, id);
    if (idx >= 0 && !SFX_AT(idx)->disabled && SFX_AT(idx)->onWaterInitRef != LUA_NOREF) {
        StageFxDef *d = SFX_AT(idx);
        int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, d->onWaterInitRef);
        lua_pushstring(L, id);
        lua_pushinteger(L, level);
        bool32 ok = ModLua_PCall(d->ownerMod, 2, 0, "stage_fx on_water_init");
        lua_settop(L, top);
        return ok;
    }
    idx = FindStageFx("water");
    if (idx >= 0 && !SFX_AT(idx)->disabled && SFX_AT(idx)->onWaterInitRef != LUA_NOREF) {
        StageFxDef *d = SFX_AT(idx);
        int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, d->onWaterInitRef);
        lua_pushstring(L, id);
        lua_pushinteger(L, level);
        bool32 ok = ModLua_PCall(d->ownerMod, 2, 0, "stage_fx water on_water_init");
        lua_settop(L, top);
        return ok;
    }
    return FALSE;
}

/* ---- Camera Behavior Dispatch ---- */

static CameraBehaviorDef *ActiveCameraDef(void)
{
    if (CAM_OK(sActiveCamBehaviorIdx) && !CAM_AT(sActiveCamBehaviorIdx)->disabled) {
        return CAM_AT(sActiveCamBehaviorIdx);
    }
    int defIdx = FindCamBehavior("default");
    if (defIdx >= 0 && !CAM_AT(defIdx)->disabled) {
        sActiveCamBehaviorIdx = defIdx;
        return CAM_AT(defIdx);
    }
    return NULL;
}

void ModStageFx_ApplyCameraDefaults(void)
{
    CameraBehaviorDef *c = NULL;
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        int mpIdx = FindCamBehavior("multiplayer");
        if (mpIdx >= 0 && !CAM_AT(mpIdx)->disabled) {
            c = CAM_AT(mpIdx);
        }
    }
    if (c == NULL) {
        c = ActiveCameraDef();
    }
    if (c != NULL) {
        if (c->hasDeadzoneX) gCameraState.deadZoneX = c->deadzoneX;
        if (c->hasSpeedY) gCameraState.maxScrollSpeedY = c->speedY;
    }
}

bool32 ModStageFx_UpdateCamera(s16 arg0)
{
    lua_State *L = ModLua_State();
    CameraBehaviorDef *c = ActiveCameraDef();
    if (L == NULL || c == NULL || c->onUpdateRef == LUA_NOREF) {
        return FALSE;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, c->onUpdateRef);
    lua_getglobal(L, "sa3");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "camera");
        lua_remove(L, -2);
    } else {
        lua_pop(L, 1);
        lua_pushnil(L);
    }
    ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
    if (c->defRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c->defRef);
    } else {
        lua_newtable(L);
    }
    lua_pushinteger(L, arg0);
    bool32 ok = ModLua_PCall(c->ownerMod, 4, 0, "camera on_update");
    lua_settop(L, top);
    return ok;
}

bool32 ModStageFx_UpdateCameraMultiplayer(void)
{
    lua_State *L = ModLua_State();
    int mpIdx = FindCamBehavior("multiplayer");
    CameraBehaviorDef *c = (mpIdx >= 0 && !CAM_AT(mpIdx)->disabled) ? CAM_AT(mpIdx) : ActiveCameraDef();
    if (L == NULL || c == NULL) {
        return FALSE;
    }
    int fnRef = (c->onUpdateMpRef != LUA_NOREF) ? c->onUpdateMpRef : c->onUpdateRef;
    if (fnRef == LUA_NOREF) {
        return FALSE;
    }
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, fnRef);
    lua_getglobal(L, "sa3");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "camera");
        lua_remove(L, -2);
    } else {
        lua_pop(L, 1);
        lua_pushnil(L);
    }
    ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
    if (c->defRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c->defRef);
    } else {
        lua_newtable(L);
    }
    bool32 ok = ModLua_PCall(c->ownerMod, 3, 0, "camera on_update_multiplayer");
    lua_settop(L, top);
    return ok;
}

/* ============================================================================
 * Proxy Extensions for `sa3.stage` and `sa3.camera`
 * ============================================================================ */

bool32 ModStageFx_StageGet(lua_State *L, const char *k)
{
    if (strcmp(k, "water_y") == 0) {
        int y = GetCurrentWaterY();
        if (y < 0) lua_pushnil(L);
        else lua_pushinteger(L, y);
        return TRUE;
    }
    if (strcmp(k, "water_target_y") == 0) {
        if (gCameraState.waterTask != NULL) {
            const WaterEffectState *w = (const WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
            lua_pushinteger(L, w->goalSurfaceY);
        } else {
            lua_pushnil(L);
        }
        return TRUE;
    }
    if (strcmp(k, "water_active") == 0) {
        bool32 active = FALSE;
        if (gCameraState.waterTask != NULL) {
            active = ((const WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask))->isActive != 0;
        }
        lua_pushboolean(L, active);
        return TRUE;
    }
    if (strcmp(k, "gravity") == 0) {
        lua_pushinteger(L, sStageGravity);
        return TRUE;
    }
    if (strcmp(k, "stage_id") == 0) {
        if (sActiveStageId[0] != '\0') lua_pushstring(L, sActiveStageId);
        else if (gInGameplayStage) lua_pushstring(L, ModStageFx_VanillaStageId(gStageData.mapId));
        else lua_pushnil(L);
        return TRUE;
    }
    if (strcmp(k, "team_size") == 0) {
        if (!gInGameplayStage) {
            lua_pushnil(L);
            return TRUE;
        }
        int level = gStageData.mapId;
        const char *stageId = (sActiveStageId[0] != '\0') ? sActiveStageId : ModStageFx_VanillaStageId(level);
        const ModStageMeta *meta = ModStage_GetMeta(level);
        if (meta != NULL && (meta->teamSize == 1 || meta->teamSize == 2)) {
            lua_pushinteger(L, meta->teamSize);
            return TRUE;
        }
        int ts = ModWorld_GetTeamSize(level, stageId, 0);
        if (ts == 1 || ts == 2) {
            lua_pushinteger(L, ts);
        } else {
            lua_pushnil(L);
        }
        return TRUE;
    }
    return FALSE;
}

bool32 ModStageFx_StageSet(lua_State *L, const char *k)
{
    if (strcmp(k, "water_y") == 0) {
        ModLua_DenyInAudioScope(L, "a write to sa3.stage.water_y");
        if (lua_isnoneornil(L, 3)) SetCurrentWaterY(L, -1);
        else SetCurrentWaterY(L, (int)luaL_checkinteger(L, 3));
        return TRUE;
    }
    if (strcmp(k, "water_target_y") == 0) {
        ModLua_DenyInAudioScope(L, "a write to sa3.stage.water_target_y");
        if (gCameraState.waterTask != NULL) {
            WaterEffectState *w = (WaterEffectState *)TASK_PAYLOAD(gCameraState.waterTask);
            w->goalSurfaceY = (s16)luaL_checkinteger(L, 3);
        }
        return TRUE;
    }
    if (strcmp(k, "gravity") == 0) {
        ModLua_DenyInAudioScope(L, "a write to sa3.stage.gravity");
        ApplyStageGravity(ParseGravityArg(L, 3));
        return TRUE;
    }
    return FALSE;
}

static int Camera_SetActive(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.set_active");
    const char *id = luaL_checkstring(L, 1);
    int idx = FindCamBehavior(id);
    if (idx < 0 || CAM_AT(idx)->disabled) {
        return luaL_error(L, "sa3.camera.set_active: unknown or disabled camera behavior '%s'", id);
    }
    sActiveCamBehaviorIdx = idx;
    if (gInGameplayStage) {
        if (CAM_AT(idx)->hasDeadzoneX) gCameraState.deadZoneX = CAM_AT(idx)->deadzoneX;
        if (CAM_AT(idx)->hasSpeedY) gCameraState.maxScrollSpeedY = CAM_AT(idx)->speedY;
    }
    return 0;
}

bool32 ModStageFx_CameraGet(lua_State *L, const char *k)
{
    /* Rule 13 verbs on sa3.camera (add, overwrite, replace, disable, get, list, info) */
    if (sCamVerbsRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, sCamVerbsRef);
        lua_getfield(L, -1, k);
        if (!lua_isnil(L, -1)) {
            lua_remove(L, -2);
            return TRUE;
        }
        lua_pop(L, 2);
    }

    if (strcmp(k, "set_active") == 0) {
        lua_pushcfunction(L, Camera_SetActive);
        return TRUE;
    }
    if (strcmp(k, "active") == 0) {
        CameraBehaviorDef *c = ActiveCameraDef();
        if (c != NULL) lua_pushstring(L, c->id);
        else lua_pushnil(L);
        return TRUE;
    }

    /* Low-level camera state fields used by data/lua/camera.lua */
    if (strcmp(k, "target_x") == 0) { lua_pushinteger(L, gCameraState.targetX); return TRUE; }
    if (strcmp(k, "target_y") == 0) { lua_pushinteger(L, gCameraState.targetY); return TRUE; }
    if (strcmp(k, "speed_x_q") == 0) { lua_pushinteger(L, gCameraState.qMaxScrollSpeedX); return TRUE; }
    if (strcmp(k, "speed_y") == 0) { lua_pushinteger(L, gCameraState.maxScrollSpeedY); return TRUE; }
    if (strcmp(k, "deadzone_x") == 0) { lua_pushinteger(L, gCameraState.deadZoneX); return TRUE; }
    if (strcmp(k, "deadzone_y") == 0) { lua_pushinteger(L, gCameraState.deadZoneY); return TRUE; }
    if (strcmp(k, "follow_delay") == 0) { lua_pushinteger(L, gCameraState.followPauseFrames); return TRUE; }
    if (strcmp(k, "look_offset_y") == 0) { lua_pushinteger(L, gCameraState.targetBiasY); return TRUE; }
    if (strcmp(k, "vertical_offset") == 0) { lua_pushinteger(L, gCameraState.easedSpriteOffsetY); return TRUE; }
    if (strcmp(k, "shake2_x") == 0) { lua_pushinteger(L, gCameraState.postClampOffsetX); return TRUE; }
    if (strcmp(k, "shake2_y") == 0) { lua_pushinteger(L, gCameraState.postClampOffsetY); return TRUE; }
    if (strcmp(k, "wrap_offset") == 0) { lua_pushinteger(L, gCameraState.wrapDeltaX); return TRUE; }
    if (strcmp(k, "cam_x_vel_avg") == 0) { lua_pushinteger(L, gCameraState.qLookAheadSpeedX); return TRUE; }
    if (strcmp(k, "lock_flags") == 0) { lua_pushinteger(L, gCameraState.targetLockFlags); return TRUE; }
    if (strcmp(k, "view_center_x") == 0) { lua_pushinteger(L, DISPLAY_CENTER_X); return TRUE; }
    if (strcmp(k, "view_center_y") == 0) { lua_pushinteger(L, DISPLAY_CENTER_Y); return TRUE; }
    if (strcmp(k, "max_level_x") == 0 || strcmp(k, "max_level_y") == 0) {
        u16 maxX = 0;
        u16 maxY = 0;
        int level = gStageData.mapId;
        ModLevel_ResolveCameraMax(level, &maxX, &maxY);
        if (level >= 0 && level < LEVEL_ID_COUNT) {
            const ModStageMeta *meta = ModStage_GetMeta(level);
            const TerrainCollisionData *coll = StageContentStore_GetCollision(level);
            bool32 isVanillaDefault = (meta == NULL || !meta->isCustom)
                && (coll != NULL && maxX == (u16)coll->widthPx && maxY == (u16)coll->heightPx);
            if (isVanillaDefault || (maxX == 0 && maxY == 0)) {
                maxX = kCameraMapLimits[level][0];
                maxY = kCameraMapLimits[level][1];
            }
        } else if (maxX == 0 && maxY == 0) {
            maxX = (u16)gCameraState.maxX;
            maxY = (u16)gCameraState.limitBottom;
        }
        lua_pushinteger(L, (strcmp(k, "max_level_x") == 0) ? (s32)maxX : (s32)maxY);
        return TRUE;
    }
    if (strcmp(k, "resolved_target") == 0) {
        const PlayerActor *p = &gPlayers[gStageData.playerIndex];
        const ModCharDef *cdef = ModChar_GetForPlayer(p);
        s32 tx = I(p->qWorldX);
        s32 ty = I(p->qWorldY);
        s16 sx = p->qSpeedAirX;
        bool32 isPoint = ModCamera_GetTarget(&tx, &ty, &sx);
        bool32 isClimbing = (cdef != NULL && cdef->abilities.canClimb && p->identityBits.airActionPhase == 9);
        lua_createtable(L, 0, 10);
        lua_pushinteger(L, tx); lua_setfield(L, -2, "x");
        lua_pushinteger(L, ty); lua_setfield(L, -2, "y");
        lua_pushinteger(L, sx); lua_setfield(L, -2, "speed_x_q");
        lua_pushboolean(L, isPoint); lua_setfield(L, -2, "is_point");
        lua_pushinteger(L, p->qLookShiftX >> 4); lua_setfield(L, -2, "shift_x");
        lua_pushinteger(L, p->qLookShiftY >> 4); lua_setfield(L, -2, "shift_y");
        lua_pushinteger(L, p->spriteOffsetY); lua_setfield(L, -2, "sprite_offset_y");
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) != 0); lua_setfield(L, -2, "gravity_flipped");
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_IN_AIR) != 0 && !isClimbing); lua_setfield(L, -2, "air_deadzone");
        lua_pushboolean(L, ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART); lua_setfield(L, -2, "is_single_pak");
        return TRUE;
    }
    return FALSE;
}

bool32 ModStageFx_CameraSet(lua_State *L, const char *k)
{
    if (strcmp(k, "dx") == 0) { gCameraState.dx = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "dy") == 0) { gCameraState.dy = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "target_x") == 0) { gCameraState.targetX = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "target_y") == 0) { gCameraState.targetY = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "speed_x_q") == 0) { gCameraState.qMaxScrollSpeedX = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "speed_y") == 0) { gCameraState.maxScrollSpeedY = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "deadzone_x") == 0) { gCameraState.deadZoneX = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "deadzone_y") == 0) { gCameraState.deadZoneY = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "follow_delay") == 0) { gCameraState.followPauseFrames = (s16)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "look_offset_y") == 0) { gCameraState.targetBiasY = (s32)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "vertical_offset") == 0) { gCameraState.easedSpriteOffsetY = (s16)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "wrap_offset") == 0) { gCameraState.wrapDeltaX = (s16)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "cam_x_vel_avg") == 0) { gCameraState.qLookAheadSpeedX = (s16)luaL_checkinteger(L, 3); return TRUE; }
    if (strcmp(k, "lock_flags") == 0) { gCameraState.targetLockFlags = (u16)luaL_checkinteger(L, 3); return TRUE; }
    return FALSE;
}

/* ============================================================================
 * Module Install & Reset
 * ============================================================================ */

void ModStageFx_Install(lua_State *L)
{
    EnsureStageFx();
    EnsureCamBehaviors();

    /* 1. sa3.stage_fx (Rule 13 verbs + runtime stage FX primitives) */
    lua_newtable(L);
    int sfxTbl = lua_gettop(L);
    Content_InstallVerbs(L, sfxTbl, &gContentStageFx);
    luaL_setfuncs(L, kStageFxFuncs, 0);
    ModLua_MakeReadOnly(L);
    lua_setfield(L, -2, "stage_fx");

    /* 2. sa3.tiles (Tiles-from-Lua runtime API) */
    lua_newtable(L);
    luaL_setfuncs(L, kTilesFuncs, 0);
    ModLua_MakeReadOnly(L);
    lua_setfield(L, -2, "tiles");

    /* 3. Camera behavior verbs table (exposed via ModStageFx_CameraGet on sa3.camera,
     *    and also as sa3.camera_behaviors for direct table access). */
    lua_newtable(L);
    int camTbl = lua_gettop(L);
    Content_InstallVerbs(L, camTbl, &gContentCamera);
    lua_pushcfunction(L, Camera_SetActive);
    lua_setfield(L, camTbl, "set_active");
    lua_pushvalue(L, camTbl);
    sCamVerbsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    ModLua_MakeReadOnly(L);
    lua_setfield(L, -2, "camera_behaviors");
}

void ModStageFx_Reset(void)
{
    lua_State *L = ModLua_State();

    FreeCowTiles();
    ClearDynamicWater();

    if (sStageFxReady) {
        if (L != NULL) {
            for (u32 i = 0; i < sStageFx.count; i++) {
                UnrefStageFxSlot(L, SFX_AT(i));
            }
        }
        GrowList_Clear(&sStageFx);
        NameIndex_Clear(&sStageFxIndex);
    }

    if (sCamBehaviorsReady) {
        if (L != NULL) {
            for (u32 i = 0; i < sCamBehaviors.count; i++) {
                UnrefCamBehaviorSlot(L, CAM_AT(i));
            }
        }
        GrowList_Clear(&sCamBehaviors);
        NameIndex_Clear(&sCamBehaviorIndex);
    }

    if (L != NULL && sCamVerbsRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sCamVerbsRef);
    }
    sCamVerbsRef = LUA_NOREF;
    sActiveStageFxIdx = -1;
    sActiveCamBehaviorIdx = -1;
    sActiveStageId[0] = '\0';
    sActiveStageLevel = -1;
    sStageGravity = 1;
}
