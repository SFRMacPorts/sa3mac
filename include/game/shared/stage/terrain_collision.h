#ifndef INC_GAME_SHARED_STAGE_TERRAIN_COLLISION_H
#define INC_GAME_SHARED_STAGE_TERRAIN_COLLISION_H

#include "global.h"
#include "core.h"

typedef s32 (*TerrainTileProbeFn)(s32, s32, s32);
s32 Terrain_ProbeTileAlongX(s32, s32, s32);
s32 Terrain_ProbeTileAlongY(s32, s32, s32);

typedef s32 (*TerrainTileAngleProbeFn)(s32, s32, s32, u8 *);
s32 Terrain_ProbeTileAngleAlongX(s32, s32, s32, u8 *);
s32 Terrain_ProbeTileAngleAlongY(s32, s32, s32, u8 *);
s32 Terrain_MeasureTileDistanceAngle(s32, s32, s32, s32, u8 *, TerrainTileAngleProbeFn);

// ground collision clamp functions
s32 Terrain_ScanSurfaceDistance(s32, s32, s32, s32, u8 *, TerrainTileAngleProbeFn);
s32 Terrain_ScanSurfaceDistanceFar(s32, s32, s32, s32, u8 *, TerrainTileAngleProbeFn);

void Terrain_ResetTileCaches(void);
s32 Terrain_MeasureTileDistance(s32, s32, s32, s32, TerrainTileProbeFn);

extern const TerrainCollisionData *gTerrainActiveCollision;
extern const TerrainCollisionData *const kTerrainCollisionByLevel[];

#endif // INC_GAME_SHARED_STAGE_TERRAIN_COLLISION_H
