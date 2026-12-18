#ifndef GUARD_PLATFORM_SHARED_MOD_LEVELS_H
#define GUARD_PLATFORM_SHARED_MOD_LEVELS_H

/*
 * Stage registry (`sa3.stages`), `ModLevel_Resolve*` resolvers, and runtime
 * Tiled `.tmj` + `.png` stage loader (Phase 4 Step 4A-1, plan/spec/game.md).
 *
 * Strictly OS-agnostic C99 (no OS/SDL headers, no lua.h pulled into engine C).
 * Stages are identified by string IDs at the Lua boundary and numbered
 * dynamically at load time with no fixed LEVEL_ID_COUNT = 73 cap.
 */

#include <stddef.h>

#include "gba/types.h"
#include "core.h"
#include "tilemap.h"
#include "platform/shared/tilemap_store.h"

struct lua_State;

#define MOD_STAGE_ID_MAX   128
#define MOD_STAGE_CUE_MAX  128
#define MOD_STAGE_PATH_MAX 256

typedef struct {
    s32 minX;
    s32 minY;
    s32 maxX;
    s32 maxY;
} ModWaterRange;

typedef struct {
    u16 x;
    u16 y;
    u8 axis;
} ModGoalProgress;

typedef struct {
    char id[MOD_STAGE_ID_MAX];           /* string stage ID (e.g. "route_99.act_1", "author.zone1_act1") */
    int levelId;                         /* numeric runtime ID assigned in load order (0..N-1) */
    s16 zone;                            /* logical zone index (-1 if custom/unassigned) */
    u8 act;                              /* logical act index */
    s8 teamSize;                         /* 0 = unset (inherit world/chapter), 1 = solo, 2 = duo */
    bool8 isHub;                         /* TRUE for hub stages (Sonic Factory, Chao Playground, ZONE_LOOP_VAR Hubs) */
    bool8 disableTimeLimit;              /* TRUE if stage has no 10-minute timer */
    bool8 hasRings;                      /* TRUE if stage has ring placement */
    bool8 hasGoalProgress;               /* TRUE if goalProgress is valid */
    bool8 disabled;                      /* TRUE if disabled via sa3.stages.disable() */
    bool8 isCustom;                      /* TRUE if loaded from runtime .tmj + .png via sa3.stages */
    u16 mapWidth;                        /* width in 12x12 metatiles (96px each) */
    u16 mapHeight;                       /* height in 12x12 metatiles (96px each) */
    u16 cameraMaxX;                      /* camera max X in pixels */
    u16 cameraMaxY;                      /* camera max Y in pixels */
    ModGoalProgress goalProgress;
    char musicCue[MOD_STAGE_CUE_MAX];     /* stage music cue name ("" = none/default) */
    char bossMusicCue[MOD_STAGE_CUE_MAX]; /* boss music cue name ("" = none/default) */
    char stageScript[MOD_STAGE_PATH_MAX]; /* optional stage.lua path */
} ModStageMeta;

/* ---- Lifecycle & Lua installation (called by mod_lua.c integrator pass) ---- */
void ModLevels_Install(struct lua_State *L);
void ModLevels_Reset(void);
void ModLevels_Shutdown(void);

/* Populates the stage registry with all vanilla stages from StageContentStore / TilemapStore
 * under canonical string IDs. Idempotent: safe to call multiple times or after ModLevels_Reset(). */
void ModLevels_RegisterVanilla(void);

/* ---- Stage ID <-> numeric runtime level ID lookup ---- */
int ModLevels_Count(void);
int ModLevels_FindById(const char *stageId);
const char *ModLevels_GetId(int levelId);
bool32 ModLevels_IsValid(int levelId);
bool32 ModLevels_IsDisabled(int levelId);

/* ---- ModLevel_Resolve* & ModStage_GetMeta (replaces LEVEL_ID_COUNT = 73 fixed caps) ---- */
const ModStageMeta *ModStage_GetMeta(int levelId);
const TerrainCollisionData *ModLevel_ResolveCollision(int levelId);
const struct StageMapHeader *ModLevel_ResolveFg0(int levelId);
const struct StageMapHeader *ModLevel_ResolveFg1(int levelId);
const TilemapAsset *ModLevel_ResolveBg0(int levelId);
const TilemapAsset *ModLevel_ResolveBg1(int levelId);
const BgPicture *ModLevel_ResolveBg0Picture(int levelId);
const BgPicture *ModLevel_ResolveBg1Picture(int levelId);
void ModLevel_ResolveCameraMax(int levelId, u16 *outMaxX, u16 *outMaxY);
const void *ModLevel_ResolveInteractables(int levelId);
const void *ModLevel_ResolveEnemies(int levelId);
const void *ModLevel_ResolveItemboxes(int levelId);
const u8 *ModLevel_ResolveRings(int levelId);
const PointU16 *ModLevel_ResolveRespawn(int levelId, int *outCount);
const void *ModLevel_ResolveGoalProgress(int levelId);
const char *ModLevel_ResolveMusic(int levelId);
const char *ModLevel_ResolveBossMusic(int levelId);
const ModWaterRange *ModLevel_ResolveWaterRanges(int levelId, int *outCount);
const char *ModLevel_ResolveStageScript(int levelId);
bool32 ModLevel_ResolveWarpTarget(int levelId, s16 *outZone, u8 *outAct, bool8 *outDisableTimeLimit);

/* ---- Terrain collision binder (defined in terrain_collision.c) ---- */
void TerrainCollision_SetLevel(int levelId);

/* ---- Runtime string-ID warp & current stage helpers ---- */
bool32 ModLevels_WarpById(const char *stageId, s16 warpId);
const char *ModLevels_CurrentStageId(void);

/* ---- Stage Content Store dynamic accessors (defined in stage_content_store.c) ---- */
int StageContentStore_LevelCount(void);
const TerrainCollisionData *StageContentStore_GetCollision(int levelId);
const void *StageContentStore_GetInteractables(int levelId);
const void *StageContentStore_GetItemboxes(int levelId);
const void *StageContentStore_GetEnemies(int levelId);
const u8 *StageContentStore_GetRings(int levelId);
const PointU16 *StageContentStore_GetRespawn(int levelId, int *outCount);
const void *StageContentStore_GetGoalProgress(int levelId);
const char *StageContentStore_GetStageName(int levelId);
bool32 StageContentStore_HasRings(int levelId);

#endif // GUARD_PLATFORM_SHARED_MOD_LEVELS_H
