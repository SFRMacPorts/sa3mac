/*
 * Stage registry (`sa3.stages`), `ModLevel_Resolve*` resolvers, and runtime
 * Tiled `.tmj` + `.png` stage loader (Phase 4 Step 4A-1, plan/spec/game.md).
 *
 * Strictly OS-agnostic C99 (Rule W7: ZERO OS or SDL headers).
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "tilemap.h"
#include "constants/zones.h"
#include "game/sa3/stage/stage.h"

#include "lua.h"
#include "lauxlib.h"

#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/stage_entity_names.h"
#include "platform/shared/tilemap_store.h"

extern void StageEntry_WarpToLevel(s16 level, s16 warpId);

/* Tiled GID flip flag bits (high 3 bits of 32-bit GID). */
#define TILED_FLIP_H 0x80000000u
#define TILED_FLIP_V 0x40000000u
#define TILED_FLIP_D 0x20000000u
#define TILED_GID_MASK 0x1FFFFFFFu

#define METATILE_AXIS  12u
#define METATILE_TILES (METATILE_AXIS * METATILE_AXIS) /* 144 tiles per 12x12 chunk */
#define METATILE_PX    (METATILE_AXIS * 8u)            /* 96 px per chunk */

#define STAGE_CHANGE_PATH_MAX 160
#define STAGE_MERGE_DEPTH_MAX 24

/* ======================== Internal Data Structures ======================== */

typedef struct {
    char path[STAGE_CHANGE_PATH_MAX];
    s32 folder;
} StageFieldChange;

typedef struct {
    u8 layerKind; /* 0=interactables, 1=enemies, 2=itemboxes, 3=rings */
    int index;    /* 0-based object index in layer */
    bool8 hasData[5];
    u8 data[5];
    bool8 hasX;
    bool8 hasY;
    int x;
    int y;
} StageObjOverride;

typedef struct {
    ModStageMeta meta;
    bool8 used;
    bool8 isVanillaSlot;
    bool8 keepZoneOnWarp; /* TRUE for Sonic Factory (1) & Chao Playground (11) */

    /* Rule 13 provenance */
    int defRef; /* Lua registry ref to stored definition table, or LUA_NOREF */
    s32 addedBy;
    s32 replacedBy;
    s32 disabledBy;
    StageFieldChange *changes;
    int changeCount;
    int changeCap;

    /* Runtime tileset & palette (owned when non-NULL) */
    u8 *tiles;
    u32 tilesSize;
    u16 palette[256];
    bool8 hasCustomPalette;

    /* Runtime 12x12 metatiles & foreground layers (owned when non-NULL) */
    u16 *metatiles;
    size_t metatileCount;
    u16 *fg0Map;
    u16 *fg1Map;
    struct StageMapHeader fg0;
    struct StageMapHeader fg1;
    bool8 hasCustomMaps;

    /* Runtime collision (owned when non-NULL) */
    s8 *heightmaps;
    u8 *rotations;
    u16 *flags;
    TerrainCollisionData coll;
    bool8 hasCustomColl;

    /* Optional background whole pictures (Rule 11) */
    BgPicture bg0Pic;
    bool8 hasBg0Pic;
    BgPicture bg1Pic;
    bool8 hasBg1Pic;

    /* Runtime region-bucketed entity buffers (owned when non-NULL) */
    u8 *interactables;
    u8 *enemies;
    u8 *itemboxes;
    u8 *rings;
    u32 interactableCount;
    u32 enemyCount;
    u32 itemboxCount;
    u32 ringCount;
    bool8 hasCustomEntities;

    /* Respawn points & water ranges (owned when non-NULL) */
    PointU16 *respawn;
    int respawnCount;
    bool8 hasCustomRespawn;

    ModWaterRange *waterRanges;
    int waterRangeCount;

    bool8 hasCustomCameraMax;
    bool8 hasCustomGoalProgress;

    StageObjOverride *objOverrides;
    int objOverrideCount;
} ModStageEntry;

static GrowList sStages;
static NameIndex sStageIndex;
static bool8 sStagesReady = FALSE;
static bool8 sVanillaRegistered = FALSE;
static lua_State *sRefVm = NULL;

#define STAGE_AT(i) GROW_LIST_AT(&sStages, ModStageEntry, (i))
#define STAGE_OK(i) ((i) >= 0 && (u32)(i) < sStages.count && STAGE_AT(i)->used)

static const char *StageIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sStages.count) ? STAGE_AT(i)->meta.id : "";
}

static void FreezeStages(void) { GrowList_Freeze(&sStages); }
static void UnfreezeStages(void) { sStages.frozen = FALSE; }

static void EnsureStages(void)
{
    if (sStagesReady) {
        return;
    }
    sStagesReady = TRUE;
    GrowList_Init(&sStages, sizeof(ModStageEntry), GROW_LIST_CEILING, "stages");
    NameIndex_Init(&sStageIndex);
    ModLimits_RegisterFreeze(FreezeStages, UnfreezeStages);
}

/* ======================== Canonical Vanilla Stage IDs ======================== */

static const char *const kZonePrefixes[COURSE_ZONE_COUNT] = {
    "route_99",
    "sunset_hill",
    "ocean_base",
    "toy_kingdom",
    "twinkle_snow",
    "cyber_track",
    "chaos_angel",
};

static const char *const kActSuffixes[ZONE_ACT_COUNT] = {
    "dummy",
    "special",
    "hub",
    "act_1",
    "act_2",
    "act_3",
    "act_4",
    "boss",
    "bonus_capsule",
    "bonus_enemies",
};

static void FormatVanillaStageId(int levelId, char *out, size_t outSize)
{
    if (levelId == 1) {
        snprintf(out, outSize, "sonic_factory");
    } else if (levelId == 11) {
        snprintf(out, outSize, "chao_playground");
    } else if (levelId == 70) {
        snprintf(out, outSize, "final.dummy");
    } else if (levelId == LEVEL_ID_ALTAR_EMERALD) {
        snprintf(out, outSize, "altar_emerald");
    } else if (levelId == LEVEL_ID_EXTRA_STAGE) {
        snprintf(out, outSize, "nonaggression");
    } else if (levelId >= 0 && levelId < COURSE_ZONE_COUNT * ZONE_ACT_COUNT) {
        int z = levelId / ZONE_ACT_COUNT;
        int a = levelId % ZONE_ACT_COUNT;
        snprintf(out, outSize, "%s.%s", kZonePrefixes[z], kActSuffixes[a]);
    } else {
        snprintf(out, outSize, "stage_%d", levelId);
    }
}

/* ======================== Memory Management ======================== */

static void FreeBgPic(BgPicture *pic, bool8 *flag)
{
    if (flag != NULL && *flag) {
        for (int i = 0; i < BG_PICTURE_MAX_FRAMES; i++) {
            free(pic->frames[i]);
            pic->frames[i] = NULL;
        }
        memset(pic, 0, sizeof(*pic));
        *flag = FALSE;
    }
}

static void FreeStageRuntimeData(ModStageEntry *e)
{
    free(e->tiles);
    e->tiles = NULL;
    e->tilesSize = 0;
    e->hasCustomPalette = FALSE;

    free(e->metatiles);
    e->metatiles = NULL;
    e->metatileCount = 0;
    free(e->fg0Map);
    e->fg0Map = NULL;
    free(e->fg1Map);
    e->fg1Map = NULL;
    memset(&e->fg0, 0, sizeof(e->fg0));
    memset(&e->fg1, 0, sizeof(e->fg1));
    e->hasCustomMaps = FALSE;

    free(e->heightmaps);
    e->heightmaps = NULL;
    free(e->rotations);
    e->rotations = NULL;
    free(e->flags);
    e->flags = NULL;
    memset(&e->coll, 0, sizeof(e->coll));
    e->hasCustomColl = FALSE;

    FreeBgPic(&e->bg0Pic, &e->hasBg0Pic);
    FreeBgPic(&e->bg1Pic, &e->hasBg1Pic);

    free(e->interactables);
    e->interactables = NULL;
    free(e->enemies);
    e->enemies = NULL;
    free(e->itemboxes);
    e->itemboxes = NULL;
    free(e->rings);
    e->rings = NULL;
    e->interactableCount = 0;
    e->enemyCount = 0;
    e->itemboxCount = 0;
    e->ringCount = 0;
    e->hasCustomEntities = FALSE;

    free(e->respawn);
    e->respawn = NULL;
    e->respawnCount = 0;
    e->hasCustomRespawn = FALSE;

    free(e->waterRanges);
    e->waterRanges = NULL;
    e->waterRangeCount = 0;

    free(e->objOverrides);
    e->objOverrides = NULL;
    e->objOverrideCount = 0;

    e->hasCustomCameraMax = FALSE;
    e->hasCustomGoalProgress = FALSE;
}

static void FreeStageEntry(lua_State *L, ModStageEntry *e)
{
    if (e->defRef != LUA_NOREF && L != NULL && L == sRefVm) {
        luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    }
    e->defRef = LUA_NOREF;
    free(e->changes);
    e->changes = NULL;
    e->changeCount = 0;
    e->changeCap = 0;
    FreeStageRuntimeData(e);
}

/* ======================== Provenance & Conflicts ======================== */

static void RecordFieldChange(ModStageEntry *e, const char *path, s32 folder)
{
    if (path == NULL) {
        path = "";
    }
    for (int i = 0; i < e->changeCount; i++) {
        if (strcmp(e->changes[i].path, path) == 0) {
            if (e->changes[i].folder > 0 && folder > 0 && e->changes[i].folder != folder) {
                char msg[256];
                snprintf(msg, sizeof(msg), "stage '%s' field '%s' changed by both '%s' and '%s'", e->meta.id, path,
                         Content_FolderName(e->changes[i].folder), Content_FolderName(folder));
                ModConsole_Add(MOD_LOG_WARN, Content_FolderName(folder), msg);
            }
            e->changes[i].folder = folder;
            return;
        }
    }
    if (e->changeCount >= e->changeCap) {
        int newCap = (e->changeCap == 0) ? 8 : e->changeCap * 2;
        StageFieldChange *nc = (StageFieldChange *)realloc(e->changes, (size_t)newCap * sizeof(StageFieldChange));
        if (nc == NULL) {
            return;
        }
        e->changes = nc;
        e->changeCap = newCap;
    }
    snprintf(e->changes[e->changeCount].path, sizeof(e->changes[e->changeCount].path), "%s", path);
    e->changes[e->changeCount].folder = folder;
    e->changeCount++;
}

/* ======================== Region Buffer Packing ======================== */

typedef struct {
    u16 rx, ry;
    u8 lx, ly;
    u8 typeId;
    u8 data[5];
} TmjParsedObj;

typedef enum {
    TMJ_LAYER_INTERACTABLES = 0,
    TMJ_LAYER_ENEMIES = 1,
    TMJ_LAYER_ITEMBOXES = 2,
    TMJ_LAYER_RINGS = 3,
} TmjEntityLayerKind;

static u8 *PackRegionBuffer(const TmjParsedObj *objs, size_t objCount, u16 regionsX, u16 regionsY, TmjEntityLayerKind kind)
{
    size_t regionCount;
    size_t entrySize = (kind == TMJ_LAYER_RINGS) ? 2u : (kind == TMJ_LAYER_ITEMBOXES) ? 3u : 8u;
    u32 *counts = NULL;
    u32 *regionStarts = NULL;
    u32 *cursors = NULL;
    size_t payloadBytes, totalBytes;
    u8 *buf = NULL;

    if (regionsX == 0) regionsX = 1;
    if (regionsY == 0) regionsY = 1;
    regionCount = (size_t)regionsX * (size_t)regionsY;

    counts = (u32 *)calloc(regionCount, sizeof(u32));
    regionStarts = (u32 *)calloc(regionCount, sizeof(u32));
    if (counts == NULL || regionStarts == NULL) {
        free(counts);
        free(regionStarts);
        return NULL;
    }

    for (size_t i = 0; i < objCount; i++) {
        if (objs[i].rx < regionsX && objs[i].ry < regionsY) {
            counts[(size_t)objs[i].ry * regionsX + objs[i].rx]++;
        }
    }

    payloadBytes = 12u + regionCount * 4u;
    for (size_t r = 0; r < regionCount; r++) {
        if (counts[r] > 0) {
            regionStarts[r] = (u32)payloadBytes;
            payloadBytes += (size_t)counts[r] * entrySize + 1u;
        }
    }
    payloadBytes = (payloadBytes + 3u) & ~(size_t)3u;
    totalBytes = 4u + payloadBytes;

    buf = (u8 *)calloc(1, totalBytes + 8u);
    cursors = (u32 *)calloc(regionCount, sizeof(u32));
    if (buf == NULL || cursors == NULL) {
        free(buf);
        free(cursors);
        free(counts);
        free(regionStarts);
        return NULL;
    }

    {
        u32 rlHeader = (u32)(payloadBytes << 8);
        u8 *payload = buf + 4u;
        u32 *hdr = (u32 *)payload;
        u32 *offsets = hdr + 3;

        memcpy(buf, &rlHeader, 4u);
        hdr[0] = (u32)payloadBytes;
        hdr[1] = (u32)regionsX;
        hdr[2] = (u32)regionsY;

        for (size_t r = 0; r < regionCount; r++) {
            if (counts[r] > 0) {
                offsets[r] = regionStarts[r] - 4u;
                cursors[r] = regionStarts[r];
            } else {
                offsets[r] = 0u;
            }
        }

        for (size_t i = 0; i < objCount; i++) {
            size_t r;
            u8 *dst;
            if (objs[i].rx >= regionsX || objs[i].ry >= regionsY) {
                continue;
            }
            r = (size_t)objs[i].ry * regionsX + objs[i].rx;
            dst = payload + cursors[r];
            if (kind == TMJ_LAYER_RINGS) {
                dst[0] = objs[i].lx;
                dst[1] = objs[i].ly;
            } else if (kind == TMJ_LAYER_ITEMBOXES) {
                dst[0] = objs[i].lx;
                dst[1] = objs[i].ly;
                dst[2] = objs[i].typeId;
            } else {
                dst[0] = objs[i].lx;
                dst[1] = objs[i].ly;
                dst[2] = objs[i].typeId;
                memcpy(dst + 3, objs[i].data, 5u);
            }
            cursors[r] += (u32)entrySize;
        }

        for (size_t r = 0; r < regionCount; r++) {
            if (counts[r] > 0) {
                payload[cursors[r]] = 0xFFu;
            }
        }
    }

    free(cursors);
    free(counts);
    free(regionStarts);
    return buf;
}

/* ======================== Path Resolution Helper ======================== */

static bool32 ResolveStageFilePath(int modIdx, const char *baseDir, const char *relPath, char *outPath, size_t outSize)
{
    char combined[512];
    if (relPath == NULL || relPath[0] == '\0') {
        return FALSE;
    }
    if (baseDir != NULL && baseDir[0] != '\0' && strchr(relPath, '/') == NULL) {
        snprintf(combined, sizeof(combined), "%s/%s", baseDir, relPath);
    } else {
        snprintf(combined, sizeof(combined), "%s", relPath);
    }

    if (modIdx >= 0) {
        if (ModLua_ResolveModPath(modIdx, combined, outPath, outSize)) {
            return TRUE;
        }
        if (combined[0] != '\0' && strcmp(combined, relPath) != 0 && ModLua_ResolveModPath(modIdx, relPath, outPath, outSize)) {
            return TRUE;
        }
    }
    if (AssetFiles_Locate(combined, outPath, outSize)) {
        return TRUE;
    }
    if (strcmp(combined, relPath) != 0 && AssetFiles_Locate(relPath, outPath, outSize)) {
        return TRUE;
    }
    return FALSE;
}

static void ExtractParentDir(const char *path, char *outDir, size_t outSize)
{
    const char *slash;
    if (path == NULL || outSize == 0) {
        if (outSize > 0) outDir[0] = '\0';
        return;
    }
    slash = strrchr(path, '/');
    if (slash == NULL) {
        outDir[0] = '\0';
        return;
    }
    {
        size_t len = (size_t)(slash - path);
        if (len >= outSize) {
            len = outSize - 1;
        }
        memcpy(outDir, path, len);
        outDir[len] = '\0';
    }
}

/* ======================== 12x12 Metatile Builder ======================== */

typedef struct {
    u16 *metatiles; /* count * 144 u16s */
    size_t count;
    size_t cap;
} MetatilePool;

static void MetatilePool_Init(MetatilePool *p)
{
    memset(p, 0, sizeof(*p));
    /* Reserve metatile 0 as all-empty */
    p->cap = 64;
    p->metatiles = (u16 *)calloc(p->cap * METATILE_TILES, sizeof(u16));
    if (p->metatiles != NULL) {
        p->count = 1;
    }
}

static u16 MetatilePool_FindOrAdd(MetatilePool *p, const u16 block[METATILE_TILES], bool32 *ok)
{
    for (size_t i = 0; i < p->count; i++) {
        if (memcmp(&p->metatiles[i * METATILE_TILES], block, METATILE_TILES * sizeof(u16)) == 0) {
            return (u16)i;
        }
    }
    if (p->count >= 65535u) {
        *ok = FALSE;
        return 0;
    }
    if (p->count >= p->cap) {
        size_t newCap = p->cap * 2;
        u16 *nm = (u16 *)realloc(p->metatiles, newCap * METATILE_TILES * sizeof(u16));
        if (nm == NULL) {
            *ok = FALSE;
            return 0;
        }
        p->metatiles = nm;
        p->cap = newCap;
    }
    memcpy(&p->metatiles[p->count * METATILE_TILES], block, METATILE_TILES * sizeof(u16));
    return (u16)(p->count++);
}

static u16 DecodeTiledGidToGbaTile(u32 rawGid, u32 firstGid)
{
    u32 gid = rawGid & TILED_GID_MASK;
    u16 tile = 0;
    if (gid == 0 || gid < firstGid) {
        return 0;
    }
    tile = (u16)((gid - firstGid) & TILEENTRY_INDEX_MASK);
    if (rawGid & TILED_FLIP_H) {
        tile |= TILEENTRY_HFLIP_MASK;
    }
    if (rawGid & TILED_FLIP_V) {
        tile |= TILEENTRY_VFLIP_MASK;
    }
    return tile;
}

/* ======================== Runtime Tiled .tmj + .png Loader ======================== */

static bool32 LoadBgPictureFile(int modIdx, const char *baseDir, const char *relPath, BgPicture *outPic, char *err, size_t errSize)
{
    char fullPath[1400], reason[256];
    size_t sz = 0;
    u8 *bytes;
    AssetPicture pic;

    memset(outPic, 0, sizeof(*outPic));
    if (!ResolveStageFilePath(modIdx, baseDir, relPath, fullPath, sizeof(fullPath))) {
        snprintf(err, errSize, "background image '%s': file not found", relPath);
        return FALSE;
    }
    bytes = AssetFiles_ReadFile(fullPath, &sz);
    if (bytes == NULL) {
        snprintf(err, errSize, "background image '%s': cannot read file", relPath);
        return FALSE;
    }
    memset(&pic, 0, sizeof(pic));
    if (!AssetFiles_DecodePicture(bytes, sz, &pic, reason, sizeof(reason))) {
        free(bytes);
        snprintf(err, errSize, "background image '%s': %s", relPath, reason);
        return FALSE;
    }
    free(bytes);

    if (pic.pixels == NULL) {
        AssetFiles_FreePicture(&pic);
        snprintf(err, errSize, "background image '%s': must be an indexed PNG (Rule 11)", relPath);
        return FALSE;
    }

    outPic->frames[0] = pic.pixels;
    pic.pixels = NULL; /* transferred ownership */
    outPic->width = (u16)pic.width;
    outPic->height = (u16)pic.height;
    outPic->frameCount = 1;
    outPic->animDelay = 0;
    AssetFiles_FreePicture(&pic);
    return TRUE;
}

static bool32 ParseTmjEntitiesFromLayers(const JsonValue *layers, u16 regionsX, u16 regionsY, const StageObjOverride *overrides,
                                        int overrideCount, ModStageEntry *e, char *err, size_t errSize)
{
    TmjParsedObj *layerObjs[4] = { NULL, NULL, NULL, NULL };
    size_t layerCounts[4] = { 0, 0, 0, 0 };
    size_t layerCaps[4] = { 0, 0, 0, 0 };

    if (layers != NULL && layers->type == JSON_ARRAY) {
        for (size_t li = 0; li < layers->count; li++) {
            const JsonValue *layer = layers->items[li];
            const char *ltype = Json_GetString(layer, "type", "");
            const char *lname = Json_GetString(layer, "name", "");
            const JsonValue *objects = Json_Get(layer, "objects");
            int defaultKind = -1;

            if (strcmp(ltype, "objectgroup") != 0 || objects == NULL || objects->type != JSON_ARRAY || objects->count == 0) {
                continue;
            }
            if (strcmp(lname, "interactables") == 0) defaultKind = TMJ_LAYER_INTERACTABLES;
            else if (strcmp(lname, "enemies") == 0) defaultKind = TMJ_LAYER_ENEMIES;
            else if (strcmp(lname, "itemboxes") == 0) defaultKind = TMJ_LAYER_ITEMBOXES;
            else if (strcmp(lname, "rings") == 0) defaultKind = TMJ_LAYER_RINGS;
            else if (strcmp(lname, "objects") == 0) defaultKind = -2; /* auto-classify by type */
            else continue;

            for (size_t oi = 0; oi < objects->count; oi++) {
                const JsonValue *obj = objects->items[oi];
                int wx = Json_GetInt(obj, "x", 0);
                int wy = Json_GetInt(obj, "y", 0);
                const char *typeName = Json_GetString(obj, "type", "");
                const JsonValue *props = Json_Get(obj, "properties");
                int kind = defaultKind;
                int typeId = -1;
                int hasRx = 0, hasRy = 0, propRx = 0, propRy = 0;
                u8 data[5] = { 0, 0, 0, 0, 0 };

                if (typeName[0] == '\0') {
                    typeName = Json_GetString(obj, "class", "");
                }

                if (kind == -2) {
                    if (strcmp(typeName, "ring") == 0) {
                        kind = TMJ_LAYER_RINGS;
                        typeId = 0;
                    } else if ((typeId = StageEntity_ItemboxId(typeName)) >= 0) {
                        kind = TMJ_LAYER_ITEMBOXES;
                    } else if ((typeId = StageEntity_EnemyId(typeName)) >= 0) {
                        kind = TMJ_LAYER_ENEMIES;
                    } else if ((typeId = StageEntity_InteractableId(typeName)) >= 0) {
                        kind = TMJ_LAYER_INTERACTABLES;
                    } else {
                        /* Custom Lua object type: store in interactables with typeId 0 for now */
                        kind = TMJ_LAYER_INTERACTABLES;
                        typeId = 0;
                    }
                } else if (kind == TMJ_LAYER_INTERACTABLES) {
                    typeId = StageEntity_InteractableId(typeName);
                    if (typeId < 0) typeId = 0;
                } else if (kind == TMJ_LAYER_ENEMIES) {
                    typeId = StageEntity_EnemyId(typeName);
                    if (typeId < 0) continue;
                } else if (kind == TMJ_LAYER_ITEMBOXES) {
                    typeId = StageEntity_ItemboxId(typeName);
                    if (typeId < 0) continue;
                } else {
                    typeId = 0;
                }

                if (props != NULL && props->type == JSON_ARRAY) {
                    for (size_t pi = 0; pi < props->count; pi++) {
                        const JsonValue *pr = props->items[pi];
                        const char *pn = Json_GetString(pr, "name", "");
                        int pv = Json_GetInt(pr, "value", 0);
                        if (strcmp(pn, "data0") == 0) data[0] = (u8)pv;
                        else if (strcmp(pn, "data1") == 0) data[1] = (u8)pv;
                        else if (strcmp(pn, "data2") == 0) data[2] = (u8)pv;
                        else if (strcmp(pn, "data3") == 0) data[3] = (u8)pv;
                        else if (strcmp(pn, "data4") == 0) data[4] = (u8)pv;
                        else if (strcmp(pn, "regionX") == 0) { propRx = pv; hasRx = 1; }
                        else if (strcmp(pn, "regionY") == 0) { propRy = pv; hasRy = 1; }
                    }
                }

                /* Apply any sa3.stages.overwrite object property overrides */
                for (int ov = 0; ov < overrideCount; ov++) {
                    if (overrides[ov].layerKind == (u8)kind && overrides[ov].index == (int)layerCounts[kind]) {
                        if (overrides[ov].hasX) wx = overrides[ov].x;
                        if (overrides[ov].hasY) wy = overrides[ov].y;
                        for (int d = 0; d < 5; d++) {
                            if (overrides[ov].hasData[d]) {
                                data[d] = overrides[ov].data[d];
                            }
                        }
                    }
                }

                {
                    int rx = hasRx ? propRx : (wx >= 0 ? wx / 256 : 0);
                    int ry = hasRy ? propRy : (wy >= 0 ? wy / 256 : 0);
                    int lx = (wx - rx * 256) / 8;
                    int ly = (wy - ry * 256) / 8;
                    if (rx < 0) rx = 0;
                    if (ry < 0) ry = 0;
                    if (rx >= regionsX || ry >= regionsY) {
                        continue;
                    }
                    if (layerCounts[kind] >= layerCaps[kind]) {
                        size_t newCap = (layerCaps[kind] == 0) ? 32u : layerCaps[kind] * 2u;
                        TmjParsedObj *na = (TmjParsedObj *)realloc(layerObjs[kind], newCap * sizeof(TmjParsedObj));
                        if (na == NULL) {
                            for (int k = 0; k < 4; k++) free(layerObjs[k]);
                            snprintf(err, errSize, "out of memory parsing stage objects");
                            return FALSE;
                        }
                        layerObjs[kind] = na;
                        layerCaps[kind] = newCap;
                    }
                    {
                        TmjParsedObj *dst = &layerObjs[kind][layerCounts[kind]++];
                        dst->rx = (u16)rx;
                        dst->ry = (u16)ry;
                        dst->lx = (u8)(lx & 0xFF);
                        dst->ly = (u8)(ly & 0xFF);
                        dst->typeId = (u8)typeId;
                        memcpy(dst->data, data, 5u);
                    }
                }
            }
        }
    }

    e->interactableCount = (u32)layerCounts[TMJ_LAYER_INTERACTABLES];
    e->enemyCount = (u32)layerCounts[TMJ_LAYER_ENEMIES];
    e->itemboxCount = (u32)layerCounts[TMJ_LAYER_ITEMBOXES];
    e->ringCount = (u32)layerCounts[TMJ_LAYER_RINGS];

    e->interactables = PackRegionBuffer(layerObjs[TMJ_LAYER_INTERACTABLES], layerCounts[TMJ_LAYER_INTERACTABLES], regionsX, regionsY,
                                        TMJ_LAYER_INTERACTABLES);
    e->enemies = PackRegionBuffer(layerObjs[TMJ_LAYER_ENEMIES], layerCounts[TMJ_LAYER_ENEMIES], regionsX, regionsY, TMJ_LAYER_ENEMIES);
    e->itemboxes = PackRegionBuffer(layerObjs[TMJ_LAYER_ITEMBOXES], layerCounts[TMJ_LAYER_ITEMBOXES], regionsX, regionsY,
                                    TMJ_LAYER_ITEMBOXES);
    e->rings = PackRegionBuffer(layerObjs[TMJ_LAYER_RINGS], layerCounts[TMJ_LAYER_RINGS], regionsX, regionsY, TMJ_LAYER_RINGS);

    for (int k = 0; k < 4; k++) {
        free(layerObjs[k]);
    }

    if (e->interactables == NULL || e->enemies == NULL || e->itemboxes == NULL || e->rings == NULL) {
        snprintf(err, errSize, "out of memory packing stage entity regions");
        return FALSE;
    }
    e->hasCustomEntities = TRUE;
    return TRUE;
}

static bool32 LoadStageFromTmj(int modIdx, const char *tmjRelPath, const char *tilesetRelPath, const char *palRelPath,
                               const char *entitiesTmjRelPath, ModStageEntry *e, char *err, size_t errSize)
{
    char fullTmjPath[1400], baseDir[512], tilesFullPath[1400], reason[256];
    size_t tmjSz = 0, pngSz = 0;
    u8 *tmjBytes = NULL, *pngBytes = NULL;
    JsonValue *root = NULL;
    const JsonValue *sa3Obj = NULL;
    const JsonValue *tilesets = NULL;
    const JsonValue *layers = NULL;
    u32 firstGid = 1;
    const char *tsImage = tilesetRelPath;
    AssetTiles at;

    if (!ResolveStageFilePath(modIdx, NULL, tmjRelPath, fullTmjPath, sizeof(fullTmjPath))) {
        snprintf(err, errSize, "map '%s': file not found", tmjRelPath);
        return FALSE;
    }
    ExtractParentDir(tmjRelPath, baseDir, sizeof(baseDir));

    tmjBytes = AssetFiles_ReadFile(fullTmjPath, &tmjSz);
    if (tmjBytes == NULL) {
        snprintf(err, errSize, "map '%s': cannot read file", tmjRelPath);
        return FALSE;
    }
    root = Json_Parse((const char *)tmjBytes);
    free(tmjBytes);
    if (root == NULL || root->type != JSON_OBJECT) {
        Json_Free(root);
        snprintf(err, errSize, "map '%s': invalid JSON", tmjRelPath);
        return FALSE;
    }

    tilesets = Json_Get(root, "tilesets");
    if (tilesets != NULL && tilesets->type == JSON_ARRAY && tilesets->count > 0) {
        const JsonValue *ts0 = tilesets->items[0];
        firstGid = (u32)Json_GetInt(ts0, "firstgid", 1);
        if (tsImage == NULL || tsImage[0] == '\0') {
            tsImage = Json_GetString(ts0, "image", "");
        }
    }

    /* 1. Decode tileset PNG + optional .pal */
    if (tsImage == NULL || tsImage[0] == '\0') {
        Json_Free(root);
        snprintf(err, errSize, "map '%s': missing tileset PNG (tilesets[0].image or def.tileset)", tmjRelPath);
        return FALSE;
    }
    if (!ResolveStageFilePath(modIdx, baseDir, tsImage, tilesFullPath, sizeof(tilesFullPath))) {
        Json_Free(root);
        snprintf(err, errSize, "tileset '%s': file not found", tsImage);
        return FALSE;
    }
    pngBytes = AssetFiles_ReadFile(tilesFullPath, &pngSz);
    if (pngBytes == NULL) {
        Json_Free(root);
        snprintf(err, errSize, "tileset '%s': cannot read file", tsImage);
        return FALSE;
    }
    memset(&at, 0, sizeof(at));
    if (!AssetFiles_DecodePngTilesReason(pngBytes, pngSz, 8, &at, reason, sizeof(reason))) {
        free(pngBytes);
        Json_Free(root);
        snprintf(err, errSize, "tileset '%s': %s", tsImage, reason);
        return FALSE;
    }
    free(pngBytes);

    e->tiles = at.tiles;
    e->tilesSize = (u32)at.size;
    at.tiles = NULL; /* ownership transferred */
    memcpy(e->palette, at.palette, sizeof(e->palette));
    e->hasCustomPalette = TRUE;
    AssetFiles_FreeTiles(&at);

    /* Optional external .pal override */
    if (palRelPath != NULL && palRelPath[0] != '\0') {
        char palFullPath[1400];
        size_t palSz = 0;
        u8 *palBytes;
        if (!ResolveStageFilePath(modIdx, baseDir, palRelPath, palFullPath, sizeof(palFullPath))) {
            Json_Free(root);
            snprintf(err, errSize, "palette '%s': file not found", palRelPath);
            return FALSE;
        }
        palBytes = AssetFiles_ReadFile(palFullPath, &palSz);
        if (palBytes == NULL) {
            Json_Free(root);
            snprintf(err, errSize, "palette '%s': cannot read file", palRelPath);
            return FALSE;
        }
        if (AssetFiles_ParsePalReason(palBytes, palSz, e->palette, 256, reason, sizeof(reason)) < 0) {
            free(palBytes);
            Json_Free(root);
            snprintf(err, errSize, "palette '%s': %s", palRelPath, reason);
            return FALSE;
        }
        free(palBytes);
    }

    /* 2. Parse foreground 12x12 metatiles & collision */
    sa3Obj = Json_Get(root, "sa3");
    layers = Json_Get(root, "layers");

    if (sa3Obj != NULL && sa3Obj->type == JSON_OBJECT && Json_Get(sa3Obj, "fg0") != NULL) {
        /* SA3-native .tmj format (Step T3 format) */
        const JsonValue *fg0Arr = Json_Get(sa3Obj, "fg0");
        const JsonValue *fg1Arr = Json_Get(sa3Obj, "fg1");
        const JsonValue *chunkGids = Json_Get(sa3Obj, "chunk_gids");
        const JsonValue *collObj = Json_Get(sa3Obj, "collision");
        u16 mapW = (u16)Json_GetInt(sa3Obj, "mapWidth", 1);
        u16 mapH = (u16)Json_GetInt(sa3Obj, "mapHeight", 1);
        size_t mapCells = (size_t)mapW * (size_t)mapH;

        if (fg0Arr == NULL || fg0Arr->type != JSON_ARRAY || fg0Arr->count < mapCells || chunkGids == NULL
            || chunkGids->type != JSON_ARRAY || chunkGids->count < METATILE_TILES) {
            Json_Free(root);
            snprintf(err, errSize, "map '%s': malformed sa3 chunk/fg0 arrays", tmjRelPath);
            return FALSE;
        }

        e->metatileCount = chunkGids->count / METATILE_TILES;
        e->metatiles = (u16 *)calloc(e->metatileCount * METATILE_TILES, sizeof(u16));
        e->fg0Map = (u16 *)calloc(mapCells, sizeof(u16));
        e->fg1Map = (u16 *)calloc(mapCells, sizeof(u16));
        if (e->metatiles == NULL || e->fg0Map == NULL || e->fg1Map == NULL) {
            Json_Free(root);
            snprintf(err, errSize, "map '%s': out of memory allocating metatile maps", tmjRelPath);
            return FALSE;
        }

        for (size_t i = 0; i < e->metatileCount * METATILE_TILES; i++) {
            u32 rawGid = (u32)chunkGids->items[i]->numVal;
            e->metatiles[i] = DecodeTiledGidToGbaTile(rawGid, firstGid);
        }
        for (size_t i = 0; i < mapCells; i++) {
            e->fg0Map[i] = (u16)fg0Arr->items[i]->numVal;
            e->fg1Map[i] = (fg1Arr != NULL && fg1Arr->type == JSON_ARRAY && i < fg1Arr->count) ? (u16)fg1Arr->items[i]->numVal : 0;
        }

        e->meta.mapWidth = mapW;
        e->meta.mapHeight = mapH;

        if (collObj != NULL && collObj->type == JSON_OBJECT) {
            const JsonValue *hm = Json_Get(collObj, "heightmaps");
            const JsonValue *rot = Json_Get(collObj, "rotations");
            const JsonValue *flg = Json_Get(collObj, "flags");
            size_t hmCount = (hm != NULL && hm->type == JSON_ARRAY) ? hm->count : 0;
            size_t rotCount = (rot != NULL && rot->type == JSON_ARRAY) ? rot->count : 0;
            size_t flgCount = (flg != NULL && flg->type == JSON_ARRAY) ? flg->count : 0;

            if (hmCount < 1024u * 8u) hmCount = 1024u * 8u;
            if (rotCount < 1024u) rotCount = 1024u;
            if (flgCount < 128u) flgCount = 128u;

            e->heightmaps = (s8 *)calloc(hmCount, sizeof(s8));
            e->rotations = (u8 *)calloc(rotCount, sizeof(u8));
            e->flags = (u16 *)calloc(flgCount, sizeof(u16));
            if (e->heightmaps == NULL || e->rotations == NULL || e->flags == NULL) {
                Json_Free(root);
                snprintf(err, errSize, "map '%s': out of memory allocating collision tables", tmjRelPath);
                return FALSE;
            }
            if (hm != NULL && hm->type == JSON_ARRAY) {
                for (size_t i = 0; i < hm->count; i++) e->heightmaps[i] = (s8)(int)hm->items[i]->numVal;
            }
            if (rot != NULL && rot->type == JSON_ARRAY) {
                for (size_t i = 0; i < rot->count; i++) e->rotations[i] = (u8)(int)rot->items[i]->numVal;
            }
            if (flg != NULL && flg->type == JSON_ARRAY) {
                for (size_t i = 0; i < flg->count; i++) e->flags[i] = (u16)(int)flg->items[i]->numVal;
            }
            e->coll.heightProfiles = e->heightmaps;
            e->coll.tileAngles = e->rotations;
            e->coll.blockDefs = e->metatiles;
            e->coll.layerMaps[0] = e->fg0Map;
            e->coll.layerMaps[1] = e->fg1Map;
            e->coll.flags = e->flags;
            e->coll.mapColumns = (u16)Json_GetInt(collObj, "levelX", mapW);
            e->coll.mapRows = (u16)Json_GetInt(collObj, "levelY", mapH);
            e->coll.widthPx = (u32)Json_GetInt(collObj, "pxWidth", (int)(mapW * METATILE_PX));
            e->coll.heightPx = (u32)Json_GetInt(collObj, "pxHeight", (int)(mapH * METATILE_PX));
            e->hasCustomColl = TRUE;
        }
    } else {
        /* Standard Tiled .tmj format: tile layers "fg" / "bg" / "collision" */
        int tilesW = Json_GetInt(root, "width", 0);
        int tilesH = Json_GetInt(root, "height", 0);
        u16 mapW, mapH;
        size_t mapCells;
        const JsonValue *fgData = NULL;
        const JsonValue *bgData = NULL;
        const JsonValue *collData = NULL;
        MetatilePool pool;
        bool32 poolOk = TRUE;

        if (tilesW <= 0 || tilesH <= 0) {
            Json_Free(root);
            snprintf(err, errSize, "map '%s': width and height must be positive", tmjRelPath);
            return FALSE;
        }
        mapW = (u16)((tilesW + (int)METATILE_AXIS - 1) / (int)METATILE_AXIS);
        mapH = (u16)((tilesH + (int)METATILE_AXIS - 1) / (int)METATILE_AXIS);
        mapCells = (size_t)mapW * (size_t)mapH;

        if (layers != NULL && layers->type == JSON_ARRAY) {
            for (size_t li = 0; li < layers->count; li++) {
                const JsonValue *layer = layers->items[li];
                const char *ltype = Json_GetString(layer, "type", "");
                const char *lname = Json_GetString(layer, "name", "");
                const JsonValue *data = Json_Get(layer, "data");
                if (strcmp(ltype, "tilelayer") != 0 || data == NULL || data->type != JSON_ARRAY) {
                    continue;
                }
                if (strcmp(lname, "fg") == 0 || strcmp(lname, "fg0") == 0) {
                    fgData = data;
                } else if (strcmp(lname, "bg") == 0 || strcmp(lname, "fg1") == 0) {
                    bgData = data;
                } else if (strcmp(lname, "collision") == 0) {
                    collData = data;
                }
            }
        }
        if (fgData == NULL) {
            Json_Free(root);
            snprintf(err, errSize, "map '%s': missing 'fg' tile layer", tmjRelPath);
            return FALSE;
        }

        MetatilePool_Init(&pool);
        e->fg0Map = (u16 *)calloc(mapCells, sizeof(u16));
        e->fg1Map = (u16 *)calloc(mapCells, sizeof(u16));
        if (pool.metatiles == NULL || e->fg0Map == NULL || e->fg1Map == NULL) {
            free(pool.metatiles);
            Json_Free(root);
            snprintf(err, errSize, "map '%s': out of memory allocating 12x12 metatile maps", tmjRelPath);
            return FALSE;
        }

        for (u16 my = 0; my < mapH && poolOk; my++) {
            for (u16 mx = 0; mx < mapW && poolOk; mx++) {
                u16 block0[METATILE_TILES];
                u16 block1[METATILE_TILES];
                memset(block0, 0, sizeof(block0));
                memset(block1, 0, sizeof(block1));

                for (u32 ty = 0; ty < METATILE_AXIS; ty++) {
                    int wy = (int)my * (int)METATILE_AXIS + (int)ty;
                    if (wy >= tilesH) continue;
                    for (u32 tx = 0; tx < METATILE_AXIS; tx++) {
                        int wx = (int)mx * (int)METATILE_AXIS + (int)tx;
                        size_t srcIdx;
                        if (wx >= tilesW) continue;
                        srcIdx = (size_t)wy * (size_t)tilesW + (size_t)wx;
                        if (srcIdx < fgData->count) {
                            block0[ty * METATILE_AXIS + tx] = DecodeTiledGidToGbaTile((u32)fgData->items[srcIdx]->numVal, firstGid);
                        }
                        if (bgData != NULL && srcIdx < bgData->count) {
                            block1[ty * METATILE_AXIS + tx] = DecodeTiledGidToGbaTile((u32)bgData->items[srcIdx]->numVal, firstGid);
                        }
                    }
                }
                e->fg0Map[(size_t)my * mapW + mx] = MetatilePool_FindOrAdd(&pool, block0, &poolOk);
                e->fg1Map[(size_t)my * mapW + mx] = (bgData != NULL) ? MetatilePool_FindOrAdd(&pool, block1, &poolOk) : 0;
            }
        }

        if (!poolOk) {
            free(pool.metatiles);
            Json_Free(root);
            snprintf(err, errSize, "map '%s': metatile pool limit exceeded or out of memory", tmjRelPath);
            return FALSE;
        }
        e->metatiles = pool.metatiles;
        e->metatileCount = pool.count;
        e->meta.mapWidth = mapW;
        e->meta.mapHeight = mapH;

        /* Build collision tables (1024 tile slots, matching GBA 10-bit tile index) */
        e->heightmaps = (s8 *)calloc(1024u * 8u, sizeof(s8));
        e->rotations = (u8 *)calloc(1024u, sizeof(u8));
        e->flags = (u16 *)calloc(128u, sizeof(u16));
        if (e->heightmaps == NULL || e->rotations == NULL || e->flags == NULL) {
            Json_Free(root);
            snprintf(err, errSize, "map '%s': out of memory allocating collision tables", tmjRelPath);
            return FALSE;
        }

        /* Default: if a "collision" layer is present, any tile index referenced there is solid (8x8)
         * unless overridden by explicit per-tile properties in tilesets[0].tiles[]. */
        if (collData != NULL) {
            for (size_t i = 0; i < collData->count; i++) {
                u32 rawGid = (u32)collData->items[i]->numVal;
                u32 gid = rawGid & TILED_GID_MASK;
                if (gid >= firstGid) {
                    u32 tid = (gid - firstGid) & TILEENTRY_INDEX_MASK;
                    if (tid > 0 && tid < 1024u) {
                        for (int k = 0; k < 8; k++) {
                            /* High nibble = vertical height (8 -> -8 signed = 0x80), low nibble = horiz width (8 -> 0x08) */
                            e->heightmaps[tid * 8u + (u32)k] = (s8)0x88;
                        }
                    }
                }
            }
        } else {
            /* No explicit collision layer: mark all non-zero tiles used in fg as solid 8x8 unless
             * per-tile properties below specify otherwise. */
            for (size_t i = 0; i < e->metatileCount * METATILE_TILES; i++) {
                u32 tid = e->metatiles[i] & TILEENTRY_INDEX_MASK;
                if (tid > 0 && tid < 1024u) {
                    for (int k = 0; k < 8; k++) {
                        e->heightmaps[tid * 8u + (u32)k] = (s8)0x88;
                    }
                }
            }
        }

        /* Apply explicit per-tile collision properties from tilesets[0].tiles[] */
        if (tilesets != NULL && tilesets->type == JSON_ARRAY && tilesets->count > 0) {
            const JsonValue *tsTiles = Json_Get(tilesets->items[0], "tiles");
            if (tsTiles != NULL && tsTiles->type == JSON_ARRAY) {
                for (size_t ti = 0; ti < tsTiles->count; ti++) {
                    const JsonValue *tObj = tsTiles->items[ti];
                    int tid = Json_GetInt(tObj, "id", -1);
                    const JsonValue *props = Json_Get(tObj, "properties");
                    if (tid < 0 || tid >= 1024 || props == NULL || props->type != JSON_ARRAY) {
                        continue;
                    }
                    for (size_t pi = 0; pi < props->count; pi++) {
                        const JsonValue *pr = props->items[pi];
                        const char *pn = Json_GetString(pr, "name", "");
                        if (strcmp(pn, "angle") == 0 || strcmp(pn, "tile_rotation") == 0) {
                            e->rotations[tid] = (u8)(Json_GetInt(pr, "value", 0) & 0xFF);
                        } else if (strcmp(pn, "top_solid") == 0) {
                            if (Json_GetBool(pr, "value", FALSE)) {
                                e->flags[tid / 8] |= (u16)(1u << ((tid % 8) * 2));
                            }
                        } else if (strcmp(pn, "flags") == 0) {
                            u16 f = (u16)(Json_GetInt(pr, "value", 0) & 0x3);
                            e->flags[tid / 8] &= (u16)~(3u << ((tid % 8) * 2));
                            e->flags[tid / 8] |= (u16)(f << ((tid % 8) * 2));
                        } else if (strcmp(pn, "solid") == 0) {
                            if (!Json_GetBool(pr, "value", TRUE)) {
                                memset(&e->heightmaps[tid * 8], 0, 8u);
                            } else {
                                for (int k = 0; k < 8; k++) e->heightmaps[tid * 8 + k] = (s8)0x88;
                            }
                        } else if (strcmp(pn, "height_map") == 0) {
                            const char *sv = Json_GetString(pr, "value", "");
                            if (sv[0] != '\0') {
                                int k = 0;
                                const char *p = sv;
                                while (*p != '\0' && k < 8) {
                                    char *endp = NULL;
                                    long v = strtol(p, &endp, 0);
                                    if (endp == p) break;
                                    e->heightmaps[tid * 8 + k++] = (s8)v;
                                    p = endp;
                                    while (*p == ',' || *p == ' ' || *p == '\t') p++;
                                }
                            }
                        }
                    }
                }
            }
        }

        e->coll.heightProfiles = e->heightmaps;
        e->coll.tileAngles = e->rotations;
        e->coll.blockDefs = e->metatiles;
        e->coll.layerMaps[0] = e->fg0Map;
        e->coll.layerMaps[1] = e->fg1Map;
        e->coll.flags = e->flags;
        e->coll.mapColumns = mapW;
        e->coll.mapRows = mapH;
        e->coll.widthPx = (u32)mapW * METATILE_PX;
        e->coll.heightPx = (u32)mapH * METATILE_PX;
        e->hasCustomColl = TRUE;
    }

    /* 3. Wire StageMapHeader fg0 & fg1 structs */
    memset(&e->fg0, 0, sizeof(e->fg0));
    e->fg0.baseTilemap.widthTiles = METATILE_AXIS;
    e->fg0.baseTilemap.heightTiles = METATILE_AXIS;
    e->fg0.baseTilemap.tiles = e->tiles;
    e->fg0.baseTilemap.tileBytes = e->tilesSize;
    e->fg0.baseTilemap.paletteSrc = e->palette;
    e->fg0.baseTilemap.paletteStart = 0;
    e->fg0.baseTilemap.paletteCount = 256;
    e->fg0.baseTilemap.mapEntries = e->metatiles;
    e->fg0.metatileGrid = e->fg0Map;
    e->fg0.widthMetatiles = e->meta.mapWidth;
    e->fg0.heightMetatiles = e->meta.mapHeight;

    e->fg1 = e->fg0;
    e->fg1.metatileGrid = e->fg1Map;
    e->hasCustomMaps = TRUE;

    if (!e->hasCustomCameraMax) {
        e->meta.cameraMaxX = (u16)e->coll.widthPx;
        e->meta.cameraMaxY = (u16)e->coll.heightPx;
    }

    /* 4. Parse objectgroup layers from map .tmj or separate entities .tmj */
    {
        u16 regionsX = (u16)((e->coll.widthPx + 255u) / 256u);
        u16 regionsY = (u16)((e->coll.heightPx + 255u) / 256u);
        if (entitiesTmjRelPath != NULL && entitiesTmjRelPath[0] != '\0') {
            char entFullPath[1400];
            size_t entSz = 0;
            u8 *entBytes;
            JsonValue *entRoot;
            if (!ResolveStageFilePath(modIdx, baseDir, entitiesTmjRelPath, entFullPath, sizeof(entFullPath))) {
                Json_Free(root);
                snprintf(err, errSize, "entities '%s': file not found", entitiesTmjRelPath);
                return FALSE;
            }
            entBytes = AssetFiles_ReadFile(entFullPath, &entSz);
            if (entBytes == NULL) {
                Json_Free(root);
                snprintf(err, errSize, "entities '%s': cannot read file", entitiesTmjRelPath);
                return FALSE;
            }
            entRoot = Json_Parse((const char *)entBytes);
            free(entBytes);
            if (entRoot == NULL || entRoot->type != JSON_OBJECT) {
                Json_Free(entRoot);
                Json_Free(root);
                snprintf(err, errSize, "entities '%s': invalid JSON", entitiesTmjRelPath);
                return FALSE;
            }
            if (!ParseTmjEntitiesFromLayers(Json_Get(entRoot, "layers"), regionsX, regionsY, e->objOverrides, e->objOverrideCount, e, err,
                                            errSize)) {
                Json_Free(entRoot);
                Json_Free(root);
                return FALSE;
            }
            Json_Free(entRoot);
        } else {
            if (!ParseTmjEntitiesFromLayers(layers, regionsX, regionsY, e->objOverrides, e->objOverrideCount, e, err, errSize)) {
                Json_Free(root);
                return FALSE;
            }
        }
    }

    Json_Free(root);
    return TRUE;
}

/* ======================== Vanilla Stage Registration ======================== */

void ModLevels_RegisterVanilla(void)
{
    int count;
    EnsureStages();
    if (sVanillaRegistered) {
        return;
    }
    sVanillaRegistered = TRUE;

    count = StageContentStore_LevelCount();
    if (count < VANILLA_NUM_LEVEL_IDS) {
        count = VANILLA_NUM_LEVEL_IDS;
    }

    for (int lvl = 0; lvl < count; lvl++) {
        char id[MOD_STAGE_ID_MAX];
        char why[128];
        ModStageEntry *e;
        const TerrainCollisionData *coll;

        FormatVanillaStageId(lvl, id, sizeof(id));
        if (NameIndex_Get(&sStageIndex, id, StageIdOf, NULL) >= 0) {
            continue;
        }
        e = (ModStageEntry *)GrowList_Add(&sStages, why, sizeof(why));
        if (e == NULL) {
            break;
        }
        memset(e, 0, sizeof(*e));
        snprintf(e->meta.id, sizeof(e->meta.id), "%s", id);
        e->meta.levelId = (int)sStages.count - 1;
        e->used = TRUE;
        e->isVanillaSlot = TRUE;
        e->defRef = LUA_NOREF;
        e->addedBy = 0; /* vanilla */
        e->replacedBy = -1;
        e->disabledBy = -1;

        /* Populate zone / act / hub / time-limit metadata matching vanilla StageEntry_WarpToLevel */
        if (lvl == 0) {
            e->meta.zone = 0;
            e->meta.act = 0;
        } else if (lvl == 1) {
            e->meta.zone = 0;
            e->meta.act = 1;
            e->meta.isHub = TRUE;
            e->meta.disableTimeLimit = TRUE;
            e->keepZoneOnWarp = TRUE;
        } else if (lvl == 11) {
            e->meta.zone = 1;
            e->meta.act = 1;
            e->meta.isHub = TRUE;
            e->meta.disableTimeLimit = TRUE;
            e->keepZoneOnWarp = TRUE;
        } else if (lvl == LEVEL_ID_ALTAR_EMERALD || lvl == LEVEL_ID_EXTRA_STAGE) {
            e->meta.zone = (s16)(lvl - 64);
            e->meta.act = 1;
            e->meta.disableTimeLimit = FALSE;
        } else if (lvl < LEVEL_ID_ALTAR_EMERALD) {
            s16 z = (s16)((lvl - 1) / ZONE_ACT_COUNT);
            u8 a = (u8)((lvl - (z * ZONE_ACT_COUNT + 1)) + 1);
            e->meta.zone = z;
            e->meta.act = a;
            e->meta.isHub = (a == ACT_SLOT_HUB_AREA) ? TRUE : FALSE;
            e->meta.disableTimeLimit = (z < COURSE_ZONE_COUNT && (a == 1 || a == 2 || a == 8 || a == 9)) ? TRUE : FALSE;
        } else {
            e->meta.zone = -1;
            e->meta.act = 0;
        }

        e->meta.hasRings = StageContentStore_HasRings(lvl) ? TRUE : FALSE;
        coll = StageContentStore_GetCollision(lvl);
        if (coll != NULL) {
            e->meta.mapWidth = coll->mapColumns;
            e->meta.mapHeight = coll->mapRows;
            e->meta.cameraMaxX = (u16)coll->widthPx;
            e->meta.cameraMaxY = (u16)coll->heightPx;
        }
        {
            const u16 *gp = (const u16 *)StageContentStore_GetGoalProgress(lvl);
            if (gp != NULL) {
                e->meta.hasGoalProgress = TRUE;
                e->meta.goalProgress.x = gp[0];
                e->meta.goalProgress.y = gp[1];
                e->meta.goalProgress.axis = ((const u8 *)gp)[4];
            }
        }

        NameIndex_Put(&sStageIndex, e->meta.id, (u32)e->meta.levelId, StageIdOf, NULL);
    }
}

/* ======================== Lua Table Helpers (Rule 13) ======================== */

static bool32 IsSequenceTable(lua_State *L, int idx)
{
    lua_Integer n = 0;
    lua_Integer count = 0;
    idx = lua_absindex(L, idx);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pop(L, 1);
        if (!lua_isinteger(L, -1)) {
            lua_pop(L, 1);
            return FALSE;
        }
        {
            lua_Integer k = lua_tointeger(L, -1);
            if (k <= 0) {
                lua_pop(L, 1);
                return FALSE;
            }
            if (k > n) n = k;
            count++;
        }
    }
    return (count > 0 && count == n) ? TRUE : FALSE;
}

static void DeepCopyValue(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx) || depth >= STAGE_MERGE_DEPTH_MAX) {
        lua_pushvalue(L, idx);
        return;
    }
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        DeepCopyValue(L, -2, depth + 1);
        DeepCopyValue(L, -2, depth + 1);
        lua_rawset(L, -4);
        lua_pop(L, 1);
    }
}

static void DeepMergeTable(lua_State *L, int dstIdx, int srcIdx, const char *prefix, ModStageEntry *e, s32 folder, int depth)
{
    dstIdx = lua_absindex(L, dstIdx);
    srcIdx = lua_absindex(L, srcIdx);
    if (depth >= STAGE_MERGE_DEPTH_MAX) {
        return;
    }
    lua_pushnil(L);
    while (lua_next(L, srcIdx) != 0) {
        char path[STAGE_CHANGE_PATH_MAX];
        if (lua_type(L, -2) == LUA_TSTRING) {
            const char *k = lua_tostring(L, -2);
            if (prefix != NULL && prefix[0] != '\0') {
                snprintf(path, sizeof(path), "%s.%s", prefix, k);
            } else {
                snprintf(path, sizeof(path), "%s", k);
            }
        } else if (lua_isinteger(L, -2)) {
            snprintf(path, sizeof(path), "%s[%lld]", (prefix != NULL) ? prefix : "", (long long)lua_tointeger(L, -2));
        } else {
            snprintf(path, sizeof(path), "%s", (prefix != NULL) ? prefix : "");
        }

        if (Content_IsNone(L, -1)) {
            lua_pushvalue(L, -2);
            lua_pushnil(L);
            lua_rawset(L, dstIdx);
            RecordFieldChange(e, path, folder);
        } else if (lua_istable(L, -1) && !IsSequenceTable(L, -1)) {
            lua_pushvalue(L, -2);
            lua_rawget(L, dstIdx);
            if (lua_istable(L, -1)) {
                DeepMergeTable(L, -1, -2, path, e, folder, depth + 1);
                lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
                lua_pushvalue(L, -2);
                DeepCopyValue(L, -2, depth + 1);
                lua_rawset(L, dstIdx);
                RecordFieldChange(e, path, folder);
            }
        } else {
            lua_pushvalue(L, -2);
            DeepCopyValue(L, -2, depth + 1);
            lua_rawset(L, dstIdx);
            RecordFieldChange(e, path, folder);
        }
        lua_pop(L, 1);
    }
}

/* Synthesizes a Lua definition table representing a vanilla stage slot (used by get/overwrite). */
static void PushVanillaStageDef(lua_State *L, const ModStageEntry *e)
{
    int respCount = 0;
    const PointU16 *resp = ModLevel_ResolveRespawn(e->meta.levelId, &respCount);

    lua_newtable(L);
    lua_pushstring(L, e->meta.id);
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, e->meta.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, e->meta.act);
    lua_setfield(L, -2, "act");
    lua_pushboolean(L, e->meta.isHub ? 1 : 0);
    lua_setfield(L, -2, "is_hub");
    if (e->meta.teamSize == 1 || e->meta.teamSize == 2) {
        lua_pushinteger(L, e->meta.teamSize);
        lua_setfield(L, -2, "team_size");
    }
    lua_pushboolean(L, e->meta.disableTimeLimit ? 1 : 0);
    lua_setfield(L, -2, "disable_time_limit");
    lua_pushboolean(L, e->meta.hasRings ? 1 : 0);
    lua_setfield(L, -2, "has_rings");
    if (e->meta.musicCue[0] != '\0') {
        lua_pushstring(L, e->meta.musicCue);
        lua_setfield(L, -2, "music");
    }
    if (e->meta.bossMusicCue[0] != '\0') {
        lua_pushstring(L, e->meta.bossMusicCue);
        lua_setfield(L, -2, "boss_music");
    }
    if (e->meta.stageScript[0] != '\0') {
        lua_pushstring(L, e->meta.stageScript);
        lua_setfield(L, -2, "script");
    }
    if (resp != NULL && respCount > 0) {
        lua_createtable(L, respCount, 0);
        for (int i = 0; i < respCount; i++) {
            lua_createtable(L, 0, 2);
            lua_pushinteger(L, resp[i].x);
            lua_setfield(L, -2, "x");
            lua_pushinteger(L, resp[i].y);
            lua_setfield(L, -2, "y");
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "respawn");
    }
    if (e->meta.cameraMaxX > 0 || e->meta.cameraMaxY > 0) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, e->meta.cameraMaxX);
        lua_setfield(L, -2, "x");
        lua_pushinteger(L, e->meta.cameraMaxY);
        lua_setfield(L, -2, "y");
        lua_setfield(L, -2, "camera_max");
    }
}

/* ======================== Applying a Stage Definition ======================== */

static bool32 ParseStageDefFromTable(lua_State *L, int defIdx, int modIdx, bool32 requireMap, ModStageEntry *e, char *err, size_t errSize)
{
    const char *mapPath = NULL;
    const char *tilesetPath = NULL;
    const char *palPath = NULL;
    const char *entPath = NULL;
    const char *bg0Path = NULL;
    const char *bg1Path = NULL;
    char baseDir[512];

    defIdx = lua_absindex(L, defIdx);
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "stage definition must be a table");
        return FALSE;
    }

    /* Optional metadata fields */
    lua_getfield(L, defIdx, "music");
    if (lua_isstring(L, -1)) {
        snprintf(e->meta.musicCue, sizeof(e->meta.musicCue), "%s", lua_tostring(L, -1));
    } else if (lua_isnil(L, -1)) {
        e->meta.musicCue[0] = '\0';
    } else {
        lua_pop(L, 1);
        snprintf(err, errSize, "music: must be a cue name string");
        return FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "boss_music");
    if (lua_isstring(L, -1)) {
        snprintf(e->meta.bossMusicCue, sizeof(e->meta.bossMusicCue), "%s", lua_tostring(L, -1));
    } else if (lua_isnil(L, -1)) {
        e->meta.bossMusicCue[0] = '\0';
    } else {
        lua_pop(L, 1);
        snprintf(err, errSize, "boss_music: must be a cue name string");
        return FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "script");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_getfield(L, defIdx, "stage_script");
    }
    if (lua_isstring(L, -1)) {
        snprintf(e->meta.stageScript, sizeof(e->meta.stageScript), "%s", lua_tostring(L, -1));
    } else if (lua_isnil(L, -1)) {
        e->meta.stageScript[0] = '\0';
    } else {
        lua_pop(L, 1);
        snprintf(err, errSize, "script: must be a path string");
        return FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "zone");
    if (lua_isinteger(L, -1)) e->meta.zone = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "act");
    if (lua_isinteger(L, -1)) e->meta.act = (u8)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "is_hub");
    if (lua_isboolean(L, -1)) e->meta.isHub = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "team_size");
    if (lua_isinteger(L, -1)) {
        lua_Integer ts = lua_tointeger(L, -1);
        if (ts != 1 && ts != 2) {
            lua_pop(L, 1);
            snprintf(err, errSize, "team_size: must be 1, 2, or omitted");
            return FALSE;
        }
        e->meta.teamSize = (s8)ts;
    } else if (lua_isnil(L, -1)) {
        e->meta.teamSize = 0;
    } else {
        lua_pop(L, 1);
        snprintf(err, errSize, "team_size: must be 1, 2, or omitted");
        return FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "disable_time_limit");
    if (lua_isboolean(L, -1)) e->meta.disableTimeLimit = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "has_rings");
    if (lua_isboolean(L, -1)) e->meta.hasRings = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    /* Free previous dynamic data before re-applying */
    FreeStageRuntimeData(e);

    /* Respawn points: { { x = ..., y = ... }, ... } or { { x, y }, ... } */
    lua_getfield(L, defIdx, "respawn");
    if (lua_istable(L, -1)) {
        int n = (int)luaL_len(L, -1);
        if (n > 0) {
            e->respawn = (PointU16 *)calloc((size_t)n, sizeof(PointU16));
            if (e->respawn == NULL) {
                lua_pop(L, 1);
                snprintf(err, errSize, "out of memory allocating respawn points");
                return FALSE;
            }
            e->respawnCount = n;
            e->hasCustomRespawn = TRUE;
            for (int i = 0; i < n; i++) {
                lua_rawgeti(L, -1, i + 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "x");
                    if (lua_isnil(L, -1)) {
                        lua_pop(L, 1);
                        lua_rawgeti(L, -1, 1);
                    }
                    e->respawn[i].x = (u16)lua_tointeger(L, -1);
                    lua_pop(L, 1);

                    lua_getfield(L, -1, "y");
                    if (lua_isnil(L, -1)) {
                        lua_pop(L, 1);
                        lua_rawgeti(L, -1, 2);
                    }
                    e->respawn[i].y = (u16)lua_tointeger(L, -1);
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 1);

    /* Water ranges: { { min_x = ..., min_y = ..., max_x = ..., max_y = ... }, ... } */
    lua_getfield(L, defIdx, "water_ranges");
    if (lua_istable(L, -1)) {
        int n = (int)luaL_len(L, -1);
        if (n > 0) {
            e->waterRanges = (ModWaterRange *)calloc((size_t)n, sizeof(ModWaterRange));
            if (e->waterRanges == NULL) {
                lua_pop(L, 1);
                snprintf(err, errSize, "out of memory allocating water_ranges");
                return FALSE;
            }
            e->waterRangeCount = n;
            for (int i = 0; i < n; i++) {
                lua_rawgeti(L, -1, i + 1);
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, "min_x"); e->waterRanges[i].minX = (s32)lua_tointeger(L, -1); lua_pop(L, 1);
                    lua_getfield(L, -1, "min_y"); e->waterRanges[i].minY = (s32)lua_tointeger(L, -1); lua_pop(L, 1);
                    lua_getfield(L, -1, "max_x"); e->waterRanges[i].maxX = (s32)lua_tointeger(L, -1); lua_pop(L, 1);
                    lua_getfield(L, -1, "max_y"); e->waterRanges[i].maxY = (s32)lua_tointeger(L, -1); lua_pop(L, 1);
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 1);

    /* Camera max override */
    lua_getfield(L, defIdx, "camera_max");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "x");
        if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_getfield(L, -1, "max_x"); }
        if (lua_isinteger(L, -1)) {
            e->meta.cameraMaxX = (u16)lua_tointeger(L, -1);
            e->hasCustomCameraMax = TRUE;
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "y");
        if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_getfield(L, -1, "max_y"); }
        if (lua_isinteger(L, -1)) {
            e->meta.cameraMaxY = (u16)lua_tointeger(L, -1);
            e->hasCustomCameraMax = TRUE;
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    /* Goal progress override */
    lua_getfield(L, defIdx, "goal_progress");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "x"); e->meta.goalProgress.x = (u16)lua_tointeger(L, -1); lua_pop(L, 1);
        lua_getfield(L, -1, "y"); e->meta.goalProgress.y = (u16)lua_tointeger(L, -1); lua_pop(L, 1);
        lua_getfield(L, -1, "axis"); e->meta.goalProgress.axis = (u8)lua_tointeger(L, -1); lua_pop(L, 1);
        e->meta.hasGoalProgress = TRUE;
        e->hasCustomGoalProgress = TRUE;
    }
    lua_pop(L, 1);

    /* Object property overrides table (for sa3.stages.overwrite) */
    lua_getfield(L, defIdx, "object_overrides");
    if (lua_istable(L, -1)) {
        int n = (int)luaL_len(L, -1);
        if (n > 0) {
            e->objOverrides = (StageObjOverride *)calloc((size_t)n, sizeof(StageObjOverride));
            if (e->objOverrides != NULL) {
                e->objOverrideCount = n;
                for (int i = 0; i < n; i++) {
                    lua_rawgeti(L, -1, i + 1);
                    if (lua_istable(L, -1)) {
                        StageObjOverride *ov = &e->objOverrides[i];
                        lua_getfield(L, -1, "layer");
                        if (lua_isstring(L, -1)) {
                            const char *ln = lua_tostring(L, -1);
                            if (strcmp(ln, "enemies") == 0) ov->layerKind = TMJ_LAYER_ENEMIES;
                            else if (strcmp(ln, "itemboxes") == 0) ov->layerKind = TMJ_LAYER_ITEMBOXES;
                            else if (strcmp(ln, "rings") == 0) ov->layerKind = TMJ_LAYER_RINGS;
                            else ov->layerKind = TMJ_LAYER_INTERACTABLES;
                        }
                        lua_pop(L, 1);

                        lua_getfield(L, -1, "index");
                        ov->index = (int)lua_tointeger(L, -1);
                        lua_pop(L, 1);

                        lua_getfield(L, -1, "x");
                        if (lua_isinteger(L, -1)) { ov->hasX = TRUE; ov->x = (int)lua_tointeger(L, -1); }
                        lua_pop(L, 1);

                        lua_getfield(L, -1, "y");
                        if (lua_isinteger(L, -1)) { ov->hasY = TRUE; ov->y = (int)lua_tointeger(L, -1); }
                        lua_pop(L, 1);

                        for (int d = 0; d < 5; d++) {
                            char key[8];
                            snprintf(key, sizeof(key), "data%d", d);
                            lua_getfield(L, -1, key);
                            if (lua_isinteger(L, -1)) {
                                ov->hasData[d] = TRUE;
                                ov->data[d] = (u8)lua_tointeger(L, -1);
                            }
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                }
            }
        }
    }
    lua_pop(L, 1);

    /* Map / tileset / palette / entities paths */
    lua_getfield(L, defIdx, "map");
    if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_getfield(L, defIdx, "tmj"); }
    if (lua_isstring(L, -1)) mapPath = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "tileset");
    if (lua_isstring(L, -1)) tilesetPath = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "palette");
    if (lua_isstring(L, -1)) palPath = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "entities");
    if (lua_isstring(L, -1)) entPath = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "bg0");
    if (lua_isstring(L, -1)) bg0Path = lua_tostring(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "bg1");
    if (lua_isstring(L, -1)) bg1Path = lua_tostring(L, -1);
    lua_pop(L, 1);

    baseDir[0] = '\0';
    if (mapPath != NULL && mapPath[0] != '\0') {
        ExtractParentDir(mapPath, baseDir, sizeof(baseDir));
        if (!LoadStageFromTmj(modIdx, mapPath, tilesetPath, palPath, entPath, e, err, errSize)) {
            FreeStageRuntimeData(e);
            return FALSE;
        }
        e->meta.isCustom = TRUE;
    } else if (requireMap) {
        snprintf(err, errSize, "stage definition requires a 'map' (.tmj) path");
        return FALSE;
    }

    if (bg0Path != NULL && bg0Path[0] != '\0') {
        if (!LoadBgPictureFile(modIdx, baseDir, bg0Path, &e->bg0Pic, err, errSize)) {
            FreeStageRuntimeData(e);
            return FALSE;
        }
        e->hasBg0Pic = TRUE;
    }
    if (bg1Path != NULL && bg1Path[0] != '\0') {
        if (!LoadBgPictureFile(modIdx, baseDir, bg1Path, &e->bg1Pic, err, errSize)) {
            FreeStageRuntimeData(e);
            return FALSE;
        }
        e->hasBg1Pic = TRUE;
    }

    return TRUE;
}

/* ======================== sa3.stages Rule 13 Verbs ======================== */

static void CheckLoadingOrError(lua_State *L, const char *verb)
{
    if (!Content_IsLoading()) {
        luaL_error(L, "sa3.stages.%s can only be called while content loads (Rule 10 / Rule 13)", verb);
    }
}

static int Stages_AddL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    char why[160];
    int existing;
    ModStageEntry *e;
    s32 folder = Content_CurrentFolder();
    int modIdx = ModLua_CurrentMod();

    CheckLoadingOrError(L, "add");
    luaL_checktype(L, 2, LUA_TTABLE);
    if (id[0] == '\0' || strlen(id) >= MOD_STAGE_ID_MAX) {
        return luaL_error(L, "sa3.stages.add: stage id must be 1..%d characters", MOD_STAGE_ID_MAX - 1);
    }

    ModLevels_RegisterVanilla();
    existing = ModLevels_FindById(id);
    if (existing >= 0) {
        return luaL_error(L, "sa3.stages.add: stage '%s' already exists (added by '%s')", id,
                          Content_FolderName(STAGE_AT(existing)->addedBy));
    }

    e = (ModStageEntry *)GrowList_Add(&sStages, why, sizeof(why));
    if (e == NULL) {
        return luaL_error(L, "sa3.stages.add('%s'): %s", id, why);
    }
    memset(e, 0, sizeof(*e));
    snprintf(e->meta.id, sizeof(e->meta.id), "%s", id);
    e->meta.levelId = (int)sStages.count - 1;
    e->meta.zone = -1;
    e->meta.hasRings = TRUE;
    e->used = TRUE;
    e->defRef = LUA_NOREF;
    e->addedBy = folder;
    e->replacedBy = -1;
    e->disabledBy = -1;

    if (!ParseStageDefFromTable(L, 2, modIdx, TRUE, e, err, sizeof(err))) {
        e->used = FALSE;
        sStages.count--;
        return luaL_error(L, "sa3.stages.add('%s'): %s", id, err);
    }

    DeepCopyValue(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    sRefVm = L;
    NameIndex_Put(&sStageIndex, e->meta.id, (u32)e->meta.levelId, StageIdOf, NULL);
    return 0;
}

static int Stages_OverwriteL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    int idx;
    ModStageEntry *e;
    s32 folder = Content_CurrentFolder();
    int modIdx = ModLua_CurrentMod();

    CheckLoadingOrError(L, "overwrite");
    luaL_checktype(L, 2, LUA_TTABLE);
    ModLevels_RegisterVanilla();

    idx = ModLevels_FindById(id);
    if (idx < 0) {
        return luaL_error(L, "sa3.stages.overwrite: unknown stage '%s'", id);
    }
    e = STAGE_AT(idx);

    if (e->defRef == LUA_NOREF) {
        PushVanillaStageDef(L, e);
        e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
        sRefVm = L;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    DeepMergeTable(L, -1, 2, "", e, folder, 0);

    if (!ParseStageDefFromTable(L, -1, modIdx, !e->isVanillaSlot, e, err, sizeof(err))) {
        lua_pop(L, 1);
        return luaL_error(L, "sa3.stages.overwrite('%s'): %s", id, err);
    }
    lua_pop(L, 1);
    return 0;
}

static int Stages_ReplaceL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    int idx;
    ModStageEntry *e;
    s32 folder = Content_CurrentFolder();
    int modIdx = ModLua_CurrentMod();

    CheckLoadingOrError(L, "replace");
    luaL_checktype(L, 2, LUA_TTABLE);
    ModLevels_RegisterVanilla();

    idx = ModLevels_FindById(id);
    if (idx < 0) {
        return luaL_error(L, "sa3.stages.replace: unknown stage '%s'", id);
    }
    e = STAGE_AT(idx);

    if (!ParseStageDefFromTable(L, 2, modIdx, TRUE, e, err, sizeof(err))) {
        return luaL_error(L, "sa3.stages.replace('%s'): %s", id, err);
    }

    if (e->defRef != LUA_NOREF && sRefVm == L) {
        luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    }
    DeepCopyValue(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    sRefVm = L;

    e->replacedBy = folder;
    e->disabledBy = -1;
    e->meta.disabled = FALSE;
    e->changeCount = 0;
    return 0;
}

static int Stages_DisableL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int idx;
    ModStageEntry *e;

    CheckLoadingOrError(L, "disable");
    ModLevels_RegisterVanilla();

    idx = ModLevels_FindById(id);
    if (idx < 0) {
        return luaL_error(L, "sa3.stages.disable: unknown stage '%s'", id);
    }
    e = STAGE_AT(idx);
    e->meta.disabled = TRUE;
    e->disabledBy = Content_CurrentFolder();
    return 0;
}

static int Stages_GetL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int idx;
    const ModStageEntry *e;

    ModLevels_RegisterVanilla();
    idx = ModLevels_FindById(id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    e = STAGE_AT(idx);
    if (e->defRef != LUA_NOREF && sRefVm == L) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        DeepCopyValue(L, -1, 0);
        lua_remove(L, -2);
    } else {
        PushVanillaStageDef(L, e);
    }
    return 1;
}

static int Stages_ListL(lua_State *L)
{
    int outIdx = 1;
    ModLevels_RegisterVanilla();
    lua_newtable(L);
    for (u32 i = 0; i < sStages.count; i++) {
        const ModStageEntry *e = STAGE_AT(i);
        if (e->used && !e->meta.disabled) {
            lua_pushstring(L, e->meta.id);
            lua_rawseti(L, -2, outIdx++);
        }
    }
    return 1;
}

static int Stages_InfoL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int idx;
    const ModStageEntry *e;

    ModLevels_RegisterVanilla();
    idx = ModLevels_FindById(id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    e = STAGE_AT(idx);

    lua_newtable(L);
    lua_pushstring(L, e->meta.id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, Content_FolderName(e->addedBy));
    lua_setfield(L, -2, "added_by");
    if (e->replacedBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->replacedBy));
        lua_setfield(L, -2, "replaced_by");
    }
    if (e->disabledBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->disabledBy));
        lua_setfield(L, -2, "disabled_by");
    }
    lua_pushboolean(L, e->meta.disabled ? 1 : 0);
    lua_setfield(L, -2, "disabled");

    lua_newtable(L);
    for (int i = 0; i < e->changeCount; i++) {
        lua_pushstring(L, Content_FolderName(e->changes[i].folder));
        lua_setfield(L, -2, e->changes[i].path);
    }
    lua_setfield(L, -2, "changes");

    lua_pushinteger(L, e->meta.mapWidth);
    lua_setfield(L, -2, "map_width");
    lua_pushinteger(L, e->meta.mapHeight);
    lua_setfield(L, -2, "map_height");
    lua_pushboolean(L, e->meta.isHub ? 1 : 0);
    lua_setfield(L, -2, "is_hub");
    if (e->meta.teamSize == 1 || e->meta.teamSize == 2) {
        lua_pushinteger(L, e->meta.teamSize);
        lua_setfield(L, -2, "team_size");
    }
    lua_pushboolean(L, e->meta.hasRings ? 1 : 0);
    lua_setfield(L, -2, "has_rings");
    if (e->meta.musicCue[0] != '\0') {
        lua_pushstring(L, e->meta.musicCue);
        lua_setfield(L, -2, "music");
    }
    if (e->meta.bossMusicCue[0] != '\0') {
        lua_pushstring(L, e->meta.bossMusicCue);
        lua_setfield(L, -2, "boss_music");
    }
    lua_pushinteger(L, (lua_Integer)e->interactableCount);
    lua_setfield(L, -2, "interactable_count");
    lua_pushinteger(L, (lua_Integer)e->enemyCount);
    lua_setfield(L, -2, "enemy_count");
    lua_pushinteger(L, (lua_Integer)e->itemboxCount);
    lua_setfield(L, -2, "itembox_count");
    lua_pushinteger(L, (lua_Integer)e->ringCount);
    lua_setfield(L, -2, "ring_count");
    return 1;
}

/* ======================== Lifecycle & Installation ======================== */

void ModLevels_Install(struct lua_State *L)
{
    static const luaL_Reg kStagesVerbs[] = {
        { "add", Stages_AddL },
        { "overwrite", Stages_OverwriteL },
        { "replace", Stages_ReplaceL },
        { "disable", Stages_DisableL },
        { "get", Stages_GetL },
        { "list", Stages_ListL },
        { "info", Stages_InfoL },
        { NULL, NULL },
    };

    EnsureStages();
    ModLevels_RegisterVanilla();
    sRefVm = L;

    /* Stack top: plain `sa3` table (before sealing). */
    luaL_newlib(L, kStagesVerbs);
    lua_setfield(L, -2, "stages");
}

void ModLevels_Reset(void)
{
    lua_State *L = ModLua_State();
    if (!sStagesReady) {
        return;
    }
    for (u32 i = 0; i < sStages.count; i++) {
        FreeStageEntry(L, STAGE_AT(i));
    }
    GrowList_Clear(&sStages);
    NameIndex_Clear(&sStageIndex);
    sVanillaRegistered = FALSE;
    sRefVm = NULL;
}

void ModLevels_Shutdown(void)
{
    ModLevels_Reset();
    if (sStagesReady) {
        GrowList_Free(&sStages);
        NameIndex_Free(&sStageIndex);
        sStagesReady = FALSE;
    }
}

/* ======================== Public Resolvers (ModLevel_Resolve*) ======================== */

static const ModStageEntry *EntryForLevel(int levelId)
{
    if (!sVanillaRegistered) {
        ModLevels_RegisterVanilla();
    }
    return STAGE_OK(levelId) ? STAGE_AT(levelId) : NULL;
}

int ModLevels_Count(void)
{
    if (!sVanillaRegistered) {
        ModLevels_RegisterVanilla();
    }
    return (int)sStages.count;
}

int ModLevels_FindById(const char *stageId)
{
    s32 idx;
    if (stageId == NULL || stageId[0] == '\0') {
        return -1;
    }
    if (!sVanillaRegistered) {
        ModLevels_RegisterVanilla();
    }
    idx = NameIndex_Get(&sStageIndex, stageId, StageIdOf, NULL);
    return STAGE_OK(idx) ? (int)idx : -1;
}

const char *ModLevels_GetId(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    return (e != NULL) ? e->meta.id : NULL;
}

bool32 ModLevels_IsValid(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    return (e != NULL && !e->meta.disabled) ? TRUE : FALSE;
}

bool32 ModLevels_IsDisabled(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    return (e != NULL && e->meta.disabled) ? TRUE : FALSE;
}

const ModStageMeta *ModStage_GetMeta(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    return (e != NULL) ? &e->meta : NULL;
}

const TerrainCollisionData *ModLevel_ResolveCollision(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    if (e->hasCustomColl) {
        return &e->coll;
    }
    return StageContentStore_GetCollision(levelId);
}

const struct StageMapHeader *ModLevel_ResolveFg0(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    return e->hasCustomMaps ? &e->fg0 : NULL;
}

const struct StageMapHeader *ModLevel_ResolveFg1(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    return e->hasCustomMaps ? &e->fg1 : NULL;
}

const TilemapAsset *ModLevel_ResolveBg0(int levelId)
{
    (void)levelId;
    return NULL;
}

const TilemapAsset *ModLevel_ResolveBg1(int levelId)
{
    (void)levelId;
    return NULL;
}

const BgPicture *ModLevel_ResolveBg0Picture(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || !e->hasBg0Pic) {
        return NULL;
    }
    return &e->bg0Pic;
}

const BgPicture *ModLevel_ResolveBg1Picture(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || !e->hasBg1Pic) {
        return NULL;
    }
    return &e->bg1Pic;
}

void ModLevel_ResolveCameraMax(int levelId, u16 *outMaxX, u16 *outMaxY)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    u16 mx = 0, my = 0;
    if (e != NULL && !e->meta.disabled) {
        if (e->hasCustomCameraMax || e->hasCustomColl) {
            mx = e->meta.cameraMaxX;
            my = e->meta.cameraMaxY;
        } else {
            const TerrainCollisionData *coll = StageContentStore_GetCollision(levelId);
            if (coll != NULL) {
                mx = (u16)coll->widthPx;
                my = (u16)coll->heightPx;
            }
        }
    }
    if (outMaxX != NULL) *outMaxX = mx;
    if (outMaxY != NULL) *outMaxY = my;
}

const void *ModLevel_ResolveInteractables(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    if (e->hasCustomEntities) {
        return e->interactables;
    }
    return StageContentStore_GetInteractables(levelId);
}

const void *ModLevel_ResolveEnemies(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    if (e->hasCustomEntities) {
        return e->enemies;
    }
    return StageContentStore_GetEnemies(levelId);
}

const void *ModLevel_ResolveItemboxes(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    if (e->hasCustomEntities) {
        return e->itemboxes;
    }
    return StageContentStore_GetItemboxes(levelId);
}

const u8 *ModLevel_ResolveRings(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || !e->meta.hasRings) {
        return NULL;
    }
    if (e->hasCustomEntities) {
        return e->rings;
    }
    return StageContentStore_GetRings(levelId);
}

const PointU16 *ModLevel_ResolveRespawn(int levelId, int *outCount)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        if (outCount != NULL) *outCount = 0;
        return NULL;
    }
    if (e->hasCustomRespawn) {
        if (outCount != NULL) *outCount = e->respawnCount;
        return e->respawn;
    }
    return StageContentStore_GetRespawn(levelId, outCount);
}

const void *ModLevel_ResolveGoalProgress(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return NULL;
    }
    if (e->hasCustomGoalProgress) {
        return (const void *)&e->meta.goalProgress;
    }
    return StageContentStore_GetGoalProgress(levelId);
}

const char *ModLevel_ResolveMusic(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || e->meta.musicCue[0] == '\0') {
        return NULL;
    }
    return e->meta.musicCue;
}

const char *ModLevel_ResolveBossMusic(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || e->meta.bossMusicCue[0] == '\0') {
        return NULL;
    }
    return e->meta.bossMusicCue;
}

const ModWaterRange *ModLevel_ResolveWaterRanges(int levelId, int *outCount)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || e->waterRanges == NULL || e->waterRangeCount <= 0) {
        if (outCount != NULL) *outCount = 0;
        return NULL;
    }
    if (outCount != NULL) *outCount = e->waterRangeCount;
    return e->waterRanges;
}

const char *ModLevel_ResolveStageScript(int levelId)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled || e->meta.stageScript[0] == '\0') {
        return NULL;
    }
    return e->meta.stageScript;
}

bool32 ModLevel_ResolveWarpTarget(int levelId, s16 *outZone, u8 *outAct, bool8 *outDisableTimeLimit)
{
    const ModStageEntry *e = EntryForLevel(levelId);
    if (e == NULL || e->meta.disabled) {
        return FALSE;
    }
    if (outZone != NULL) {
        *outZone = e->keepZoneOnWarp ? -1 : e->meta.zone;
    }
    if (outAct != NULL) {
        *outAct = e->meta.act;
    }
    if (outDisableTimeLimit != NULL) {
        *outDisableTimeLimit = e->meta.disableTimeLimit;
    }
    return TRUE;
}

bool32 ModLevels_WarpById(const char *stageId, s16 warpId)
{
    int levelId = ModLevels_FindById(stageId);
    if (levelId < 0 || ModLevels_IsDisabled(levelId)) {
        return FALSE;
    }
    StageEntry_WarpToLevel((s16)levelId, warpId);
    return TRUE;
}

const char *ModLevels_CurrentStageId(void)
{
    return ModLevels_GetId((int)gStageData.mapId);
}
