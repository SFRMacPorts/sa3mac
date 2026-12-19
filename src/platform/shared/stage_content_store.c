/*
 * The stage content store (Phase 3T Step T4, plan/spec/assets.md).
 * Strictly OS-agnostic C99 (ZERO OS or SDL headers).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "constants/zones.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/stage_content_store.h"
#include "platform/shared/stage_entity_names.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/mod_levels.h"

/* ======================== Engine Symbols in RAM ======================== */

#define SINGLEPAK_BUF_MAX 8192

typedef struct {
    u16 goalX;
    u16 goalY;
    u8 progressAlongY;
} StageGoalProgress; /* StageUiCourseGoal */

const TerrainCollisionData *kTerrainCollisionByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const void *kEntitiesInteractablePlacementsByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const void *kEntitiesItemBoxPlacementsByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const void *kEntitiesEnemyPlacementsByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const u8 *kRingsLayoutByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const PointU16 *kStageRespawnPointsByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));
const void *kStageUiCourseGoalByLevel[VANILLA_NUM_LEVEL_IDS] __attribute__((aligned(4)));

u8 kEntitiesManagerSinglePakLayout[SINGLEPAK_BUF_MAX] __attribute__((aligned(4)));
const void *kSinglePakVsLevelResourceSet[3] __attribute__((aligned(4)));
const void *kSinglePakVsLobbyTilemaps[9] __attribute__((aligned(4)));

extern struct StageMapHeader kSinglePakVsLobbyTilemapSlot0;
extern struct StageMapHeader kSinglePakVsLobbyTilemapSlot1;
extern TilemapAsset kSinglePakVsLobbyTilemapSlot2;
extern TerrainCollisionData kStageCollisionSinglePak;

/* ======================== Internal Data Structures ======================== */

typedef struct {
    u8 *interactables;
    u8 *enemies;
    u8 *itemboxes;
    u8 *rings;
    size_t interactablesBytes;
    u16 regionsX;
    u16 regionsY;
    u32 interactableCount;
    u32 enemyCount;
    u32 itemboxCount;
    u32 ringCount;
    bool8 singlepak;
} StageEntitiesData;

typedef struct {
    char name[96];
    bool8 singlepak;
    bool8 loadedOk;
    StageEntitiesData v; /* vanilla */
    StageEntitiesData m; /* mod override (non-NULL buffers when overridden) */
    bool8 hasMod;
} StageEntitiesEntry;

typedef struct {
    char stageName[96];
    int stageIdx; /* index into sStages, or -1 */
    bool8 hasRings;
    PointU16 *respawn;
    int respawnCount;
    bool8 hasGoalProgress;
    StageGoalProgress goalProgress;
} LevelSlot;

typedef struct {
    char singlepakStage[96];
    int singlepakStageIdx;
    LevelSlot *levels;
    int levelCount;
} ContentsData;

typedef struct {
    char path[160];
    char key[160];
    StageContentFileKind kind;
    int ownerIdx; /* index into sStages for ENTITIES, -1 for CONTENTS */
    char modId[128];
} StageContentFileEntry;

static StageEntitiesEntry *sStages = NULL;
static int sStageCount = 0;

static ContentsData sVanillaContents;
static ContentsData sModContents;
static bool8 sHasModContents = FALSE;

static StageContentFileEntry *sFiles = NULL;
static int sFileCount = 0;
static int sFileCap = 0;
static NameIndex sFileIndex;
static bool8 sFileIndexReady = FALSE;
static bool8 sInitialized = FALSE;

/* ======================== Helpers ======================== */

static void FreeEntitiesData(StageEntitiesData *d)
{
    free(d->interactables);
    free(d->enemies);
    free(d->itemboxes);
    free(d->rings);
    memset(d, 0, sizeof(*d));
}

static void FreeContentsData(ContentsData *c)
{
    if (c->levels != NULL) {
        for (int i = 0; i < c->levelCount; i++) {
            free(c->levels[i].respawn);
        }
        free(c->levels);
    }
    memset(c, 0, sizeof(*c));
    c->singlepakStageIdx = -1;
}

static int FindStageByName(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < sStageCount; i++) {
        if (strcmp(sStages[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

/* ======================== Region Packing ======================== */

typedef struct {
    u16 rx, ry;
    u8 lx, ly;
    u8 typeId;
    u8 data[5];
} ParsedObj;

typedef enum {
    LAYER_INTERACTABLES = 0,
    LAYER_ENEMIES,
    LAYER_ITEMBOXES,
    LAYER_RINGS,
} EntityLayerKind;

/* Packs objects into the uncompressed region-indexed binary buffer prefixed by
 * a 4-byte size word `(payloadBytes << 8)`. Preserves exact object order per region. */
static u8 *PackRegionBuffer(const ParsedObj *objs, size_t objCount, u16 regionsX, u16 regionsY, EntityLayerKind kind,
                            size_t *outTotalBytes)
{
    size_t regionCount = (size_t)regionsX * (size_t)regionsY;
    size_t entrySize = (kind == LAYER_RINGS) ? 2u : (kind == LAYER_ITEMBOXES) ? 3u : 8u;
    u32 *counts = NULL;
    u32 *regionStarts = NULL;
    size_t payloadBytes, totalBytes;
    u8 *buf;

    if (outTotalBytes != NULL) {
        *outTotalBytes = 0;
    }
    if (regionCount == 0) {
        regionsX = 1;
        regionsY = 1;
        regionCount = 1;
    }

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
    /* Round payload up to 4-byte multiple */
    payloadBytes = (payloadBytes + 3u) & ~(size_t)3u;
    totalBytes = 4u + payloadBytes;

    /* Allocate +8 extra zero bytes at the tail so any struct read near 0xFF is ASan-safe */
    buf = (u8 *)calloc(1, totalBytes + 8u);
    if (buf == NULL) {
        free(counts);
        free(regionStarts);
        return NULL;
    }

    {
        u32 rlHeader = (u32)(payloadBytes << 8);
        u8 *payload = buf + 4u;
        u32 *hdr = (u32 *)payload;
        u32 *offsets = hdr + 3;
        u32 *cursors = (u32 *)calloc(regionCount, sizeof(u32));
        if (cursors == NULL) {
            free(buf);
            free(counts);
            free(regionStarts);
            return NULL;
        }

        memcpy(buf, &rlHeader, 4u);
        hdr[0] = (u32)payloadBytes;
        hdr[1] = (u32)regionsX;
        hdr[2] = (u32)regionsY;

        for (size_t r = 0; r < regionCount; r++) {
            if (counts[r] > 0) {
                /* Offset is relative to payload + 4 (RING_DATA_BASE / es->interactables - 8) */
                offsets[r] = regionStarts[r] - 4u;
                cursors[r] = regionStarts[r];
            } else {
                offsets[r] = 0u;
            }
        }

        for (size_t i = 0; i < objCount; i++) {
            if (objs[i].rx >= regionsX || objs[i].ry >= regionsY) {
                continue;
            }
            size_t r = (size_t)objs[i].ry * regionsX + objs[i].rx;
            u8 *dst = payload + cursors[r];
            if (kind == LAYER_RINGS) {
                dst[0] = objs[i].lx;
                dst[1] = objs[i].ly;
            } else if (kind == LAYER_ITEMBOXES) {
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

        free(cursors);
    }

    free(counts);
    free(regionStarts);
    if (outTotalBytes != NULL) {
        *outTotalBytes = totalBytes;
    }
    return buf;
}

/* ======================== entities.tmj Parser ======================== */

static bool32 ParseEntitiesTmjBuffer(const u8 *jsonBytes, size_t jsonSize, const char *fileName, StageEntitiesData *out, char *reason,
                                     size_t reasonSize)
{
    JsonValue *root, *sa3, *layers;
    u16 regionsX = 0, regionsY = 0;
    bool8 singlepak = FALSE;
    ParsedObj *layerObjs[4] = { NULL, NULL, NULL, NULL };
    size_t layerCounts[4] = { 0, 0, 0, 0 };

    (void)jsonSize;
    memset(out, 0, sizeof(*out));
    root = Json_Parse((const char *)jsonBytes);
    if (root == NULL || root->type != JSON_OBJECT) {
        Json_Free(root);
        snprintf(reason, reasonSize, "invalid JSON");
        return FALSE;
    }

    sa3 = Json_Get(root, "sa3");
    if (sa3 != NULL && sa3->type == JSON_OBJECT) {
        regionsX = (u16)Json_GetInt(sa3, "regionsX", 0);
        regionsY = (u16)Json_GetInt(sa3, "regionsY", 0);
        singlepak = Json_GetBool(sa3, "singlepak", FALSE);
    }
    if (regionsX == 0) {
        int w = Json_GetInt(root, "width", 1);
        regionsX = (u16)((w > 0) ? ((w + 31) / 32) : 1);
    }
    if (regionsY == 0) {
        int h = Json_GetInt(root, "height", 1);
        regionsY = (u16)((h > 0) ? ((h + 31) / 32) : 1);
    }

    layers = Json_Get(root, "layers");
    if (layers != NULL && layers->type == JSON_ARRAY) {
        for (size_t li = 0; li < layers->count; li++) {
            const JsonValue *layer = layers->items[li];
            const char *lname = Json_GetString(layer, "name", "");
            const JsonValue *objects = Json_Get(layer, "objects");
            int kind = -1;
            if (strcmp(lname, "interactables") == 0) {
                kind = LAYER_INTERACTABLES;
            } else if (strcmp(lname, "enemies") == 0) {
                kind = LAYER_ENEMIES;
            } else if (strcmp(lname, "itemboxes") == 0) {
                kind = LAYER_ITEMBOXES;
            } else if (strcmp(lname, "rings") == 0) {
                kind = LAYER_RINGS;
            }
            if (kind < 0 || objects == NULL || objects->type != JSON_ARRAY || objects->count == 0) {
                continue;
            }

            ParsedObj *arr = (ParsedObj *)calloc(objects->count, sizeof(ParsedObj));
            if (arr == NULL) {
                for (int k = 0; k < 4; k++) free(layerObjs[k]);
                Json_Free(root);
                snprintf(reason, reasonSize, "out of memory");
                return FALSE;
            }
            size_t n = 0;
            for (size_t oi = 0; oi < objects->count; oi++) {
                const JsonValue *obj = objects->items[oi];
                int wx = Json_GetInt(obj, "x", 0);
                int wy = Json_GetInt(obj, "y", 0);
                const char *typeName = Json_GetString(obj, "type", "");
                const JsonValue *props = Json_Get(obj, "properties");
                int typeId = 0;
                int hasRx = 0, hasRy = 0;
                int propRx = 0, propRy = 0;
                u8 data[5] = { 0, 0, 0, 0, 0 };

                if (kind == LAYER_INTERACTABLES) {
                    typeId = singlepak ? StageEntity_MpInteractableId(typeName) : StageEntity_InteractableId(typeName);
                } else if (kind == LAYER_ENEMIES) {
                    typeId = StageEntity_EnemyId(typeName);
                } else if (kind == LAYER_ITEMBOXES) {
                    typeId = StageEntity_ItemboxId(typeName);
                } else {
                    typeId = 0; /* ring */
                }
                if (typeId < 0) {
                    fprintf(stderr, "[STAGE] %s: unknown %s type '%s' (skipped)\n", fileName, lname, typeName);
                    continue;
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

                int rx = hasRx ? propRx : (wx >= 0 ? wx / 256 : 0);
                int ry = hasRy ? propRy : (wy >= 0 ? wy / 256 : 0);
                int lx = (wx - rx * 256) / 8;
                int ly = (wy - ry * 256) / 8;
                if (rx < 0) rx = 0;
                if (ry < 0) ry = 0;
                if (rx >= regionsX || ry >= regionsY) {
                    continue;
                }
                arr[n].rx = (u16)rx;
                arr[n].ry = (u16)ry;
                arr[n].lx = (u8)(lx & 0xFF);
                arr[n].ly = (u8)(ly & 0xFF);
                arr[n].typeId = (u8)typeId;
                memcpy(arr[n].data, data, 5u);
                n++;
            }
            free(layerObjs[kind]);
            layerObjs[kind] = arr;
            layerCounts[kind] = n;
        }
    }

    Json_Free(root);

    out->regionsX = regionsX;
    out->regionsY = regionsY;
    out->singlepak = singlepak;
    out->interactableCount = (u32)layerCounts[LAYER_INTERACTABLES];
    out->enemyCount = (u32)layerCounts[LAYER_ENEMIES];
    out->itemboxCount = (u32)layerCounts[LAYER_ITEMBOXES];
    out->ringCount = (u32)layerCounts[LAYER_RINGS];

    out->interactables = PackRegionBuffer(layerObjs[LAYER_INTERACTABLES], layerCounts[LAYER_INTERACTABLES], regionsX, regionsY,
                                          LAYER_INTERACTABLES, &out->interactablesBytes);
    if (!singlepak) {
        out->enemies = PackRegionBuffer(layerObjs[LAYER_ENEMIES], layerCounts[LAYER_ENEMIES], regionsX, regionsY, LAYER_ENEMIES, NULL);
        out->itemboxes = PackRegionBuffer(layerObjs[LAYER_ITEMBOXES], layerCounts[LAYER_ITEMBOXES], regionsX, regionsY, LAYER_ITEMBOXES,
                                          NULL);
        out->rings = PackRegionBuffer(layerObjs[LAYER_RINGS], layerCounts[LAYER_RINGS], regionsX, regionsY, LAYER_RINGS, NULL);
    }

    for (int k = 0; k < 4; k++) {
        free(layerObjs[k]);
    }

    if (out->interactables == NULL || (!singlepak && (out->enemies == NULL || out->itemboxes == NULL || out->rings == NULL))) {
        FreeEntitiesData(out);
        snprintf(reason, reasonSize, "out of memory packing region buffers");
        return FALSE;
    }
    return TRUE;
}

/* ======================== contents.lua Parser ======================== */

static bool32 ParseContentsLua(const char *fullPath, ContentsData *out, char *err, size_t errSize)
{
    JsonValue *root, *levels;
    FreeContentsData(out);

    root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) {
        return FALSE;
    }

    snprintf(out->singlepakStage, sizeof(out->singlepakStage), "%s", Json_GetString(root, "singlepak", "zone_85D8C64_fg"));
    levels = Json_Get(root, "levels");
    if (levels == NULL || levels->type != JSON_ARRAY) {
        Json_Free(root);
        snprintf(err, errSize, "missing 'levels' array");
        return FALSE;
    }

    if (levels->count > 0) {
        size_t count = levels->count;
        if (count > (size_t)MAX_STAGE_IDS) {
            count = (size_t)MAX_STAGE_IDS;
        }
        out->levels = (LevelSlot *)calloc(count, sizeof(LevelSlot));
        if (out->levels == NULL) {
            Json_Free(root);
            snprintf(err, errSize, "out of memory allocating level slots");
            return FALSE;
        }
        out->levelCount = (int)count;
        for (size_t i = 0; i < count; i++) {
            out->levels[i].stageIdx = -1;
        }
    }

    for (size_t i = 0; i < (size_t)out->levelCount; i++) {
        const JsonValue *lvl = levels->items[i];
        LevelSlot *slot = &out->levels[i];
        if (lvl == NULL || lvl->type != JSON_OBJECT) {
            continue;
        }
        snprintf(slot->stageName, sizeof(slot->stageName), "%s", Json_GetString(lvl, "stage", ""));
        slot->hasRings = Json_GetBool(lvl, "has_rings", FALSE);

        const JsonValue *resp = Json_Get(lvl, "respawn");
        if (resp != NULL && resp->type == JSON_ARRAY && resp->count > 0) {
            slot->respawn = (PointU16 *)calloc(resp->count, sizeof(PointU16));
            if (slot->respawn != NULL) {
                slot->respawnCount = (int)resp->count;
                for (size_t r = 0; r < resp->count; r++) {
                    const JsonValue *pt = resp->items[r];
                    if (pt != NULL && pt->type == JSON_ARRAY && pt->count >= 2) {
                        slot->respawn[r].x = (u16)pt->items[0]->numVal;
                        slot->respawn[r].y = (u16)pt->items[1]->numVal;
                    }
                }
            }
        }

        const JsonValue *gp = Json_Get(lvl, "goal_progress");
        if (gp != NULL && gp->type == JSON_OBJECT) {
            slot->hasGoalProgress = TRUE;
            slot->goalProgress.goalX = (u16)Json_GetInt(gp, "x", 0);
            slot->goalProgress.goalY = (u16)Json_GetInt(gp, "y", 0);
            slot->goalProgress.progressAlongY = (u8)Json_GetInt(gp, "axis", 0);
        }
    }

    Json_Free(root);
    return TRUE;
}

/* ======================== File Registry ======================== */

static void StripExtension(const char *path, char *key, size_t keySize)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot != NULL && (slash == NULL || dot > slash)) {
        size_t len = (size_t)(dot - path);
        if (len >= keySize) {
            len = keySize - 1;
        }
        memcpy(key, path, len);
        key[len] = '\0';
    } else {
        snprintf(key, keySize, "%s", path);
    }
}

static const char *FileKeyAt(void *ud, u32 index)
{
    (void)ud;
    return sFiles[index].key;
}

static void RegisterFile(const char *path, StageContentFileKind kind, int ownerIdx)
{
    if (sFileCount >= sFileCap) {
        int newCap = (sFileCap == 0) ? 64 : sFileCap * 2;
        StageContentFileEntry *nf = (StageContentFileEntry *)realloc(sFiles, (size_t)newCap * sizeof(StageContentFileEntry));
        if (nf == NULL) {
            return;
        }
        sFiles = nf;
        sFileCap = newCap;
    }
    StageContentFileEntry *e = &sFiles[sFileCount];
    memset(e, 0, sizeof(*e));
    snprintf(e->path, sizeof(e->path), "%s", path);
    StripExtension(path, e->key, sizeof(e->key));
    e->kind = kind;
    e->ownerIdx = ownerIdx;
    NameIndex_Put(&sFileIndex, e->key, (u32)sFileCount, FileKeyAt, NULL);
    sFileCount++;
}

static void SetFileModId(const char *key, const char *modId)
{
    if (!sFileIndexReady || key == NULL) {
        return;
    }
    s32 idx = NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
    if (idx >= 0 && idx < sFileCount) {
        snprintf(sFiles[idx].modId, sizeof(sFiles[idx].modId), "%s", (modId != NULL) ? modId : "");
    }
}

/* ======================== Parallel Worker & Table Sync ======================== */

static void LoadStageEntitiesWorker(u32 index, void *user)
{
    StageEntitiesEntry *st = &sStages[index];
    char relPath[256], reason[256];
    size_t sz = 0;
    u8 *buf;

    (void)user;
    snprintf(relPath, sizeof(relPath), "stages/%s/entities.tmj", st->name);
    buf = AssetFiles_Read(relPath, &sz);
    if (buf == NULL) {
        fprintf(stderr, "[STAGE] %s: missing\n", relPath);
        return;
    }
    if (!ParseEntitiesTmjBuffer(buf, sz, relPath, &st->v, reason, sizeof(reason))) {
        free(buf);
        fprintf(stderr, "[STAGE] %s: %s\n", relPath, reason);
        return;
    }
    free(buf);
    st->loadedOk = TRUE;
}

static void SyncEngineTables(void)
{
    const ContentsData *c = sHasModContents ? &sModContents : &sVanillaContents;

    memset((void *)kTerrainCollisionByLevel, 0, sizeof(kTerrainCollisionByLevel));
    memset((void *)kEntitiesInteractablePlacementsByLevel, 0, sizeof(kEntitiesInteractablePlacementsByLevel));
    memset((void *)kEntitiesItemBoxPlacementsByLevel, 0, sizeof(kEntitiesItemBoxPlacementsByLevel));
    memset((void *)kEntitiesEnemyPlacementsByLevel, 0, sizeof(kEntitiesEnemyPlacementsByLevel));
    memset((void *)kRingsLayoutByLevel, 0, sizeof(kRingsLayoutByLevel));
    memset((void *)kStageRespawnPointsByLevel, 0, sizeof(kStageRespawnPointsByLevel));
    memset((void *)kStageUiCourseGoalByLevel, 0, sizeof(kStageUiCourseGoalByLevel));

    for (int lvl = 0; lvl < c->levelCount && lvl < VANILLA_NUM_LEVEL_IDS; lvl++) {
        const LevelSlot *slot = &c->levels[lvl];
        int stIdx = (slot->stageName[0] != '\0') ? FindStageByName(slot->stageName) : -1;

        kTerrainCollisionByLevel[lvl] = (const TerrainCollisionData *)TilemapStore_GetStageCollision(slot->stageName);
        kStageRespawnPointsByLevel[lvl] = slot->respawn;
        kStageUiCourseGoalByLevel[lvl] = slot->hasGoalProgress ? (const void *)&slot->goalProgress : NULL;

        if (stIdx >= 0) {
            const StageEntitiesData *d = sStages[stIdx].hasMod ? &sStages[stIdx].m : &sStages[stIdx].v;
            kEntitiesInteractablePlacementsByLevel[lvl] = d->interactables;
            kEntitiesEnemyPlacementsByLevel[lvl] = d->enemies;
            kEntitiesItemBoxPlacementsByLevel[lvl] = d->itemboxes;
            kRingsLayoutByLevel[lvl] = slot->hasRings ? d->rings : NULL;
        } else {
            kEntitiesInteractablePlacementsByLevel[lvl] = NULL;
            kEntitiesEnemyPlacementsByLevel[lvl] = NULL;
            kEntitiesItemBoxPlacementsByLevel[lvl] = NULL;
            kRingsLayoutByLevel[lvl] = NULL;
        }
    }

    /* Single-pak MP interactables buffer */
    memset(kEntitiesManagerSinglePakLayout, 0, sizeof(kEntitiesManagerSinglePakLayout));
    {
        int spIdx = FindStageByName(c->singlepakStage);
        if (spIdx >= 0) {
            const StageEntitiesData *d = sStages[spIdx].hasMod ? &sStages[spIdx].m : &sStages[spIdx].v;
            if (d->interactables != NULL && d->interactablesBytes > 0) {
                if (d->interactablesBytes <= sizeof(kEntitiesManagerSinglePakLayout)) {
                    memcpy(kEntitiesManagerSinglePakLayout, d->interactables, d->interactablesBytes);
                } else {
                    const StageEntitiesData *v = &sStages[spIdx].v;
                    fprintf(stderr, "[STAGE] single-pak interactables (%u bytes) exceed %u-byte limit; keeping vanilla\n",
                            (unsigned)d->interactablesBytes, (unsigned)sizeof(kEntitiesManagerSinglePakLayout));
                    if (v->interactables != NULL && v->interactablesBytes > 0
                        && v->interactablesBytes <= sizeof(kEntitiesManagerSinglePakLayout)) {
                        memcpy(kEntitiesManagerSinglePakLayout, v->interactables, v->interactablesBytes);
                    }
                }
            }
        }
    }

    /* Single-pak master tables */
    kSinglePakVsLevelResourceSet[0] = (const void *)kSinglePakVsLobbyTilemaps;
    kSinglePakVsLevelResourceSet[1] = (const void *)&kStageCollisionSinglePak;
    kSinglePakVsLevelResourceSet[2] = (const void *)kEntitiesManagerSinglePakLayout;

    kSinglePakVsLobbyTilemaps[0] = (const void *)&kSinglePakVsLobbyTilemapSlot0;
    kSinglePakVsLobbyTilemaps[1] = (const void *)&kSinglePakVsLobbyTilemapSlot1;
    kSinglePakVsLobbyTilemaps[2] = (const void *)&kSinglePakVsLobbyTilemapSlot2;
    kSinglePakVsLobbyTilemaps[3] = NULL;
    for (int i = 0; i < 5; i++) {
        kSinglePakVsLobbyTilemaps[4 + i] = (const void *)TilemapStore_GetSinglePakUi(i);
    }
}

/* ======================== Public Lifecycle API ======================== */

static void AddUniqueStageName(const char *name, bool8 singlepak)
{
    if (name == NULL || name[0] == '\0') {
        return;
    }
    if (FindStageByName(name) >= 0) {
        return;
    }
    StageEntitiesEntry *ns = (StageEntitiesEntry *)realloc(sStages, (size_t)(sStageCount + 1) * sizeof(StageEntitiesEntry));
    if (ns == NULL) {
        return;
    }
    sStages = ns;
    memset(&sStages[sStageCount], 0, sizeof(StageEntitiesEntry));
    snprintf(sStages[sStageCount].name, sizeof(sStages[sStageCount].name), "%s", name);
    sStages[sStageCount].singlepak = singlepak;
    sStageCount++;
}

bool32 StageContentStore_Init(void)
{
    char fullPath[1400], err[256];

    if (sInitialized) {
        return TRUE;
    }

    if (!AssetFiles_Locate("stages/contents.lua", fullPath, sizeof(fullPath))) {
        fprintf(stderr, "[STAGE] stages/contents.lua: missing\n");
        return FALSE;
    }
    if (!ParseContentsLua(fullPath, &sVanillaContents, err, sizeof(err))) {
        fprintf(stderr, "[STAGE] stages/contents.lua: %s\n", err);
        return FALSE;
    }

    /* Collect unique stage names from contents.lua */
    for (int lvl = 0; lvl < sVanillaContents.levelCount; lvl++) {
        AddUniqueStageName(sVanillaContents.levels[lvl].stageName, FALSE);
    }
    AddUniqueStageName(sVanillaContents.singlepakStage, TRUE);

    /* Load all stages/<name>/entities.tmj in parallel */
    Platform_RunParallel((u32)sStageCount, LoadStageEntitiesWorker, NULL);

    for (int i = 0; i < sStageCount; i++) {
        if (!sStages[i].loadedOk) {
            StageContentStore_Shutdown();
            return FALSE;
        }
    }

    /* Build file registry */
    NameIndex_Init(&sFileIndex);
    sFileIndexReady = TRUE;
    RegisterFile("stages/contents.lua", STAGE_CONTENT_FILE_CONTENTS, -1);
    for (int i = 0; i < sStageCount; i++) {
        char p[160];
        snprintf(p, sizeof(p), "stages/%s/entities.tmj", sStages[i].name);
        RegisterFile(p, STAGE_CONTENT_FILE_ENTITIES, i);
    }

    SyncEngineTables();
    sInitialized = TRUE;
    return TRUE;
}

void StageContentStore_Reset(void)
{
    for (int i = 0; i < sStageCount; i++) {
        FreeEntitiesData(&sStages[i].m);
        sStages[i].hasMod = FALSE;
    }
    if (sHasModContents) {
        FreeContentsData(&sModContents);
        sHasModContents = FALSE;
    }
    for (int i = 0; i < sFileCount; i++) {
        sFiles[i].modId[0] = '\0';
    }
    if (sInitialized) {
        SyncEngineTables();
    }
}

static void LogModStageError(const char *modId, const char *gamePath, const char *modPath, const char *reason)
{
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: %s; the game's file is kept", gamePath, reason);
    fprintf(stderr, "[MOD] %s: %s (in place of %s): %s; the game's file is kept\n", (modId != NULL) ? modId : "?", modPath, gamePath,
            reason);
    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
}

static bool32 ValidateModContents(const ContentsData *c, char *err, size_t errSize)
{
    if (c->singlepakStage[0] != '\0') {
        int spIdx = FindStageByName(c->singlepakStage);
        if (spIdx < 0) {
            snprintf(err, errSize, "unknown singlepak stage '%s'", c->singlepakStage);
            return FALSE;
        }
        if (sStages[spIdx].v.interactablesBytes > SINGLEPAK_BUF_MAX) {
            snprintf(err, errSize, "singlepak stage '%s' interactables (%u bytes) exceed %u-byte limit", c->singlepakStage,
                     (unsigned)sStages[spIdx].v.interactablesBytes, (unsigned)SINGLEPAK_BUF_MAX);
            return FALSE;
        }
    }
    for (int lvl = 0; lvl < c->levelCount && lvl < VANILLA_NUM_LEVEL_IDS; lvl++) {
        const char *name = c->levels[lvl].stageName;
        if (name[0] != '\0' && FindStageByName(name) < 0) {
            snprintf(err, errSize, "level %d references unknown stage '%s'", lvl, name);
            return FALSE;
        }
    }
    return TRUE;
}

void StageContentStore_ApplyMods(void)
{
    const char *modId = NULL;
    const char *path;
    char reason[256];
    bool8 changed = FALSE;

    if (!sInitialized) {
        return;
    }
    StageContentStore_Reset();

    /* 1. Check stages/contents.lua override */
    path = ModAsset_FilePath("stages/contents", &modId);
    if (path != NULL) {
        if (!ParseContentsLua(path, &sModContents, reason, sizeof(reason))) {
            LogModStageError(modId, "stages/contents.lua", path, reason);
        } else if (!ValidateModContents(&sModContents, reason, sizeof(reason))) {
            FreeContentsData(&sModContents);
            LogModStageError(modId, "stages/contents.lua", path, reason);
        } else {
            sHasModContents = TRUE;
            SetFileModId("stages/contents", modId);
            changed = TRUE;
        }
    }

    /* 2. Check per-stage entities.tmj overrides */
    {
        const char *activeSinglepak = sHasModContents ? sModContents.singlepakStage : sVanillaContents.singlepakStage;
        for (int i = 0; i < sStageCount; i++) {
            char key[160];
            snprintf(key, sizeof(key), "stages/%s/entities", sStages[i].name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                if (data == NULL) {
                    LogModStageError(modId, key, path, "cannot be read");
                } else {
                    if (!ParseEntitiesTmjBuffer(data, sz, path, &sStages[i].m, reason, sizeof(reason))) {
                        LogModStageError(modId, key, path, reason);
                    } else if ((sStages[i].singlepak || strcmp(sStages[i].name, activeSinglepak) == 0)
                               && sStages[i].m.interactablesBytes > SINGLEPAK_BUF_MAX) {
                        size_t overBytes = sStages[i].m.interactablesBytes;
                        FreeEntitiesData(&sStages[i].m);
                        snprintf(reason, sizeof(reason), "single-pak interactables (%u bytes) exceed %u-byte limit",
                                 (unsigned)overBytes, (unsigned)SINGLEPAK_BUF_MAX);
                        LogModStageError(modId, key, path, reason);
                    } else {
                        sStages[i].hasMod = TRUE;
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                    free(data);
                }
            }
        }
    }

    if (changed) {
        SyncEngineTables();
    }
}

void StageContentStore_Shutdown(void)
{
    StageContentStore_Reset();
    for (int i = 0; i < sStageCount; i++) {
        FreeEntitiesData(&sStages[i].v);
    }
    free(sStages);
    sStages = NULL;
    sStageCount = 0;

    FreeContentsData(&sVanillaContents);
    FreeContentsData(&sModContents);
    sHasModContents = FALSE;

    if (sFileIndexReady) {
        NameIndex_Free(&sFileIndex);
        sFileIndexReady = FALSE;
    }
    free(sFiles);
    sFiles = NULL;
    sFileCount = 0;
    sFileCap = 0;

    memset((void *)kTerrainCollisionByLevel, 0, sizeof(kTerrainCollisionByLevel));
    memset((void *)kEntitiesInteractablePlacementsByLevel, 0, sizeof(kEntitiesInteractablePlacementsByLevel));
    memset((void *)kEntitiesItemBoxPlacementsByLevel, 0, sizeof(kEntitiesItemBoxPlacementsByLevel));
    memset((void *)kEntitiesEnemyPlacementsByLevel, 0, sizeof(kEntitiesEnemyPlacementsByLevel));
    memset((void *)kRingsLayoutByLevel, 0, sizeof(kRingsLayoutByLevel));
    memset((void *)kStageRespawnPointsByLevel, 0, sizeof(kStageRespawnPointsByLevel));
    memset((void *)kStageUiCourseGoalByLevel, 0, sizeof(kStageUiCourseGoalByLevel));
    memset(kEntitiesManagerSinglePakLayout, 0, sizeof(kEntitiesManagerSinglePakLayout));
    memset((void *)kSinglePakVsLevelResourceSet, 0, sizeof(kSinglePakVsLevelResourceSet));
    memset((void *)kSinglePakVsLobbyTilemaps, 0, sizeof(kSinglePakVsLobbyTilemaps));
    sInitialized = FALSE;
}

/* ======================== sa3.assets Inspection API ======================== */

int StageContentStore_FileCount(void) { return sFileCount; }

const char *StageContentStore_FilePath(int index)
{
    return (index >= 0 && index < sFileCount) ? sFiles[index].path : NULL;
}

int StageContentStore_Find(const char *path)
{
    char key[160];
    if (!sFileIndexReady || path == NULL || path[0] == '\0' || strlen(path) >= sizeof(key)) {
        return -1;
    }
    StripExtension(path, key, sizeof(key));
    return NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
}

bool32 StageContentStore_Get(int index, StageContentFileInfo *out)
{
    if (index < 0 || index >= sFileCount || out == NULL) {
        return FALSE;
    }
    const StageContentFileEntry *f = &sFiles[index];
    memset(out, 0, sizeof(*out));
    out->kind = f->kind;
    out->path = f->path;
    out->modId = (f->modId[0] != '\0') ? f->modId : NULL;

    if (f->kind == STAGE_CONTENT_FILE_CONTENTS) {
        const ContentsData *c = sHasModContents ? &sModContents : &sVanillaContents;
        out->levelCount = (u32)c->levelCount;
        return TRUE;
    }
    if (f->ownerIdx >= 0 && f->ownerIdx < sStageCount) {
        const StageEntitiesEntry *st = &sStages[f->ownerIdx];
        const StageEntitiesData *d = st->hasMod ? &st->m : &st->v;
        out->regionsX = d->regionsX;
        out->regionsY = d->regionsY;
        out->interactableCount = d->interactableCount;
        out->enemyCount = d->enemyCount;
        out->itemboxCount = d->itemboxCount;
        out->ringCount = d->ringCount;
        out->singlepak = d->singlepak;
        return TRUE;
    }
    return FALSE;
}

/* ======================== Dynamic Level Accessors (Step 4A-1) ======================== */

static const LevelSlot *GetActiveLevelSlot(int levelId)
{
    const ContentsData *c;
    if (!sInitialized || levelId < 0) {
        return NULL;
    }
    c = sHasModContents ? &sModContents : &sVanillaContents;
    if (levelId >= c->levelCount || c->levels == NULL) {
        return NULL;
    }
    return &c->levels[levelId];
}

static const StageEntitiesData *GetActiveEntitiesForLevel(int levelId, const LevelSlot **outSlot)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    int stIdx;
    if (outSlot != NULL) {
        *outSlot = slot;
    }
    if (slot == NULL || slot->stageName[0] == '\0') {
        return NULL;
    }
    stIdx = FindStageByName(slot->stageName);
    if (stIdx < 0) {
        return NULL;
    }
    return sStages[stIdx].hasMod ? &sStages[stIdx].m : &sStages[stIdx].v;
}

int StageContentStore_LevelCount(void)
{
    const ContentsData *c;
    if (!sInitialized) {
        return 0;
    }
    c = sHasModContents ? &sModContents : &sVanillaContents;
    return c->levelCount;
}

const TerrainCollisionData *StageContentStore_GetCollision(int levelId)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    if (slot == NULL || slot->stageName[0] == '\0') {
        return NULL;
    }
    return (const TerrainCollisionData *)TilemapStore_GetStageCollision(slot->stageName);
}

const void *StageContentStore_GetInteractables(int levelId)
{
    const StageEntitiesData *d = GetActiveEntitiesForLevel(levelId, NULL);
    return (d != NULL) ? d->interactables : NULL;
}

const void *StageContentStore_GetItemboxes(int levelId)
{
    const StageEntitiesData *d = GetActiveEntitiesForLevel(levelId, NULL);
    return (d != NULL) ? d->itemboxes : NULL;
}

const void *StageContentStore_GetEnemies(int levelId)
{
    const StageEntitiesData *d = GetActiveEntitiesForLevel(levelId, NULL);
    return (d != NULL) ? d->enemies : NULL;
}

const u8 *StageContentStore_GetRings(int levelId)
{
    const LevelSlot *slot = NULL;
    const StageEntitiesData *d = GetActiveEntitiesForLevel(levelId, &slot);
    if (d == NULL || slot == NULL || !slot->hasRings) {
        return NULL;
    }
    return d->rings;
}

const PointU16 *StageContentStore_GetRespawn(int levelId, int *outCount)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    if (outCount != NULL) {
        *outCount = (slot != NULL) ? slot->respawnCount : 0;
    }
    return (slot != NULL) ? slot->respawn : NULL;
}

const void *StageContentStore_GetGoalProgress(int levelId)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    if (slot == NULL || !slot->hasGoalProgress) {
        return NULL;
    }
    return (const void *)&slot->goalProgress;
}

const char *StageContentStore_GetStageName(int levelId)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    if (slot == NULL || slot->stageName[0] == '\0') {
        return NULL;
    }
    return slot->stageName;
}

bool32 StageContentStore_HasRings(int levelId)
{
    const LevelSlot *slot = GetActiveLevelSlot(levelId);
    return (slot != NULL) ? slot->hasRings : FALSE;
}
