#ifndef GUARD_PLATFORM_SHARED_STAGE_CONTENT_STORE_H
#define GUARD_PLATFORM_SHARED_STAGE_CONTENT_STORE_H

#include <stddef.h>

#include "gba/types.h"

/*
 * The stage content store (Phase 3T Step T4, plan/spec/assets.md).
 *
 * Reads portable per-stage entity/ring placement files and the 73-slot level
 * table from vanilla/ (and mod overrides) into RAM, populating the engine
 * symbols:
 *   - const TerrainCollisionData *kTerrainCollisionByLevel[73]
 *   - const void *kEntitiesInteractablePlacementsByLevel[73]
 *   - const void *kEntitiesItemBoxPlacementsByLevel[73]
 *   - const void *kEntitiesEnemyPlacementsByLevel[73]
 *   - const u8 *kRingsLayoutByLevel[73]
 *   - const PointU16 *kStageRespawnPointsByLevel[73]
 *   - const void *kStageUiCourseGoalByLevel[73]       (StageUiCourseGoal goal progress endpoints)
 *   - const void *kEntitiesManagerSinglePakLayout      (single-pak MP interactables buffer)
 *   - const void *kSinglePakVsLevelResourceSet[3]
 *   - const void *kSinglePakVsLobbyTilemaps[9]
 *
 * Every entity/ring buffer in RAM uses the uncompressed region-indexed layout
 * prefixed by a 4-byte size word `(payloadBytes << 8)`, so callers copy
 * `payloadBytes = (*(const u32 *)src) >> 8` bytes directly from `(const u8 *)src + 4`
 * via `memcpy` (zero runtime RL compression).
 *
 * File layout under vanilla/ (and mods/ at identical relative paths):
 *   stages/contents.lua           73-slot level table (stage, has_rings, respawn, goal_progress)
 *   stages/<name>/entities.tmj    Tiled JSON with 4 objectgroup layers:
 *                                 interactables, enemies, itemboxes, rings
 */

/* Loads vanilla/stages/contents.lua and all stages/<name>/entities.tmj into RAM.
 * Must be called right after TilemapStore_Init(). */
bool32 StageContentStore_Init(void);

/* Restores vanilla state, then applies any enabled mod overrides in load order. */
void StageContentStore_ApplyMods(void);

/* Restores all tables back to vanilla state (frees mod-allocated overrides). */
void StageContentStore_Reset(void);

/* Releases all heap memory allocated by the stage content store (called on exit). */
void StageContentStore_Shutdown(void);

/* ---------- sa3.assets inspection API ---------- */

typedef enum {
    STAGE_CONTENT_FILE_ENTITIES = 0, /* stages/<name>/entities.tmj */
    STAGE_CONTENT_FILE_CONTENTS,     /* stages/contents.lua */
} StageContentFileKind;

typedef struct {
    StageContentFileKind kind;
    const char *path;
    const char *modId; /* NULL if vanilla */
    /* For ENTITIES: */
    u16 regionsX;
    u16 regionsY;
    u32 interactableCount;
    u32 enemyCount;
    u32 itemboxCount;
    u32 ringCount;
    bool8 singlepak;
    /* For CONTENTS: */
    u32 levelCount;
} StageContentFileInfo;

int StageContentStore_FileCount(void);
const char *StageContentStore_FilePath(int index);
int StageContentStore_Find(const char *path);
bool32 StageContentStore_Get(int index, StageContentFileInfo *out);

#endif // GUARD_PLATFORM_SHARED_STAGE_CONTENT_STORE_H
