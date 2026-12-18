#ifndef INC_GAME_SHARED_ENTITIES_MANAGER_H
#define INC_GAME_SHARED_ENTITIES_MANAGER_H

#include "global.h"
#include "sprite.h"
#include "task.h"
#include "game/shared/stage/camera.h" // CameraPosInt
#include "game/shared/stage/entity.h"

// TODO: merge with the below
typedef struct {
    /* 0x00 */ EntitySpawnRef base;
    /* 0x0C */ SpriteInstance s;
} EntityBaseSprite;

typedef struct {
    /* 0x00 */ EntitySpawnRef base;
    /* 0x0C */ SpriteInstance visual;
} EntityBaseDrawn;

typedef struct {
    /* 0x00 */ u32 unpackedSize; // unsigned Q_24_8
    /* 0x04 */ u32 gridColumns;
    /* 0x08 */ u32 gridRows;
    /* 0x0C */ u32 offsets[0]; // (h*v) * sizeof(u32)

    /* *** Data the offsets point to goes here ***
     * - each different per type
     * - Array per region:
     *  - IAs / Enemies: X/Y Pos, Type, 4 data bytes (5 in SA3)
     *  - Rings have X/Y position
     *  - Itemboxes have X/Y Pos and Type */
} EntityRegionMap; /* Unknown size */

typedef struct EntitiesStreamState {
    /* 0x00|0x00 */ EntityRegionMap *interactableMap;
    /* 0x04|0x04 */ EntityRegionMap *itemMap;
    /* 0x08|0x08 */ EntityRegionMap *enemyMap;
    /* 0x0C|0x0C */ CameraPosInt lastCamX;
    /* 0x0E|0x10 */ CameraPosInt lastCamY;
    /* 0x10|0x14 */ bool8 needsFullSpawn; // something like "needToCreateEntities" / "enableSpawnEntities" ?
    /* 0x18|0x18 */ struct TaskNode *setupTask;
    u16 prevDisplayWidth;
    u16 prevDisplayHeight;
} EntitiesStreamState;
extern struct TaskNode *gEntitiesManagerTask;

void EntitiesManager_Spawn(void);
bool32 EntitiesManager_IsWorldOrScreenPtActive(s32 worldX, s32 worldY, s32 screenX, s32 screenY);

void CreateEnemyDefeatScoreAndManageLives(s16 x, s16 y);

bool32 EntitiesManager_IsScreenPosInNarrowMargin(s32, s32);
void EntitiesManager_Teardown(void);

#endif
