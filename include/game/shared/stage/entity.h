#ifndef INC_GAME_SHARED_STAGE_ENTITY_H
#define INC_GAME_SHARED_STAGE_ENTITY_H

#include "gba/defines.h"
#include "gba/types.h"
#include "sprite.h"
#include "game/game.h"
//#include "game/stage/player.h"
//#include "game/stage/camera.h"

#define PLACEMENT_PARAM_BYTES_V1 4
#define PLACEMENT_PARAM_BYTES_V2 4
#define PLACEMENT_PARAM_BYTES_V3 5
#define PLACEMENT_PARAM_BYTES    PLACEMENT_PARAM_BYTES_V3

PACKED(EntityPlacement, {
    /* 0x00 */ u8 x; // While an enemy is active, x gets repurposed as a "state"
                     // (e.g. indicating that it's active)
    /* 0x01 */ u8 y;
    /* 0x02 */ u8 index;

    // TODO: Use PACKED_UNION
    union __attribute__((packed)) {
        /* 0x03 */
        s8 signedParams[PLACEMENT_PARAM_BYTES];
        u8 rawParams[PLACEMENT_PARAM_BYTES];
    } params;
});

PACKED(EntityPlacementIndexed, {
    /* 0x00 */ u8 x; // While an enemy is active, x gets repurposed as a "state"
                     // (e.g. indicating that it's active)
    /* 0x01 */ u8 y;
    /* 0x02 */ u8 index;
});

PACKED(RingPlacement, {
    /* 0x00 */ u8 x; // While an enemy is active, x gets repurposed as a "state"
                     // (e.g. indicating that it's active)
    /* 0x01 */ u8 y;
});

// TODO: Maybe this struct is bigger than 0xC in SA3? (0xA in SA1/SA2)
typedef struct {
    /* 0x00 */ EntityPlacement *placement;
    /* 0x04 */ u16 regionX;
    /* 0x06 */ u16 regionY;
    /* 0x08 */ u8 meXAlt;
    /* 0x09 */ u8 idAlt;
    /* 0x0A */ u8 savedPlacementX;
    /* 0x0B */ u8 id;
} EntitySpawnRef;

// EntitySpawnRefCounter merges meXAlt and idAlt into 1 value, as used in
// src/game/interactables/dash_ring.c
// src/game/interactables/warp.c
typedef struct {
    /* 0x00 */ EntityPlacement *placement;
    /* 0x04 */ u16 regionX;
    /* 0x06 */ u16 regionY;
    /* 0x08 */ u16 counter; // only in SA3
    /* 0x0A */ u8 savedPlacementX;
    /* 0x0B */ u8 id;
} EntitySpawnRefCounter;

// Used in IA Ice Spike (originally from SA1?)
typedef struct {
    /* 0x00 */ EntityPlacement *placement;
    /* 0x04 */ s32 qWorldX;
    /* 0x08 */ s32 qWorldY;
    /* 0x0C */ u16 regionX;
    /* 0x0E */ u16 regionY;
    /* 0x10 */ u16 shatterTimer;
    /* 0x12 */ s16 qVelY;
    /* 0x14 */ u8 savedPlacementX;
    /* 0x15 */ u8 id;
    /* 0x16 */ u8 playersOnTopMask;
    /* 0x17 */ u8 layer;
    /* 0x18 */ u8 shardCount;
    /* 0x19 */ u8 stepsPerFrame;
} EntitySpawnRefIceSpike; /* 0x1A ? */

// Used in IA Rotating Handle
typedef struct {
    /* 0x00 */ EntityPlacement *placement;
    /* 0x04 */ u16 regionX;
    /* 0x06 */ u16 regionY;
    /* 0x08 */ u8 pad08[0x2];
    /* 0x0A */ u16 qSpeedAirX; // only in SA3
    /* 0x0A */ u16 qSpeedAirY; // only in SA3
    /* 0x0E */ u8 savedPlacementX;
    /* 0x0F */ u8 id;
} EntitySpawnRefHandle;

// Used in IA Rocket
typedef struct {
    /* 0x00 */ EntityPlacement *placement;
    /* 0x04 */ u16 regionX;
    /* 0x06 */ u16 regionY;
    /* 0x08 */ u8 savedPlacementX;
    /* 0x09 */ u8 id;
    /* 0x0A */ u8 riderFlags;
    /* 0x0B */ u8 pad0B;
} EntitySpawnRefRocket;

// TODO maybe(?): Integrate this with every enemy
typedef struct {
    EntitySpawnRef base;
    SpriteInstance s;
} EnemyHeader;

// After a EntityPlacement is initialized, its x-value in the layout-data gets set to -2.
// TODO:
// Find out whether casting these to u8 can work while still matching!
#define PLACEMENT_MARK_LIST_END (-1)
#define PLACEMENT_MARK_SPAWNED  (-2)
#define PLACEMENT_MARK_NEG3     (-3)

// TODO: Find a way to simplify/remove this macro!
#define MARK_PLACEMENT_SPAWNED(mapEnt)                                                                                                 \
    {                                                                                                                                      \
        s32 negativeTwo;                                                                                                                   \
        s16 forMatching;                                                                                                                   \
        negativeTwo = PLACEMENT_MARK_SPAWNED;                                                                                        \
        forMatching = negativeTwo;                                                                                                         \
        mapEnt->x = forMatching;                                                                                                           \
    }

#define MARK_PLACEMENT_PENDING(mapEnt, initialX)                                                                                   \
    {                                                                                                                                      \
        mapEnt->x = initialX;                                                                                                              \
    }

// Used by Enemies that do not appear in EASY-mode
#define ENEMY_SPAWN_ALLOWED (gGameMode == PLAY_MODE_TIME_TRIAL || gDifficultyLevel != DIFFICULTY_LEVEL_RELAXED)

// Used for bosses
#define BOSS_HARD_VARIANT_ACTIVE (gDifficultyLevel != DIFFICULTY_LEVEL_STANDARD && gGameMode != PLAY_MODE_BOSS_TIME_TRIAL)

#define ENEMY_SPAWN_ALLOWED_PAST_ZONE1                                                                                     \
    (gGameMode == PLAY_MODE_TIME_TRIAL || gCurrentLevel > 3 || gDifficultyLevel != DIFFICULTY_LEVEL_RELAXED)

#define BADNIK_INIT_SPAWN_POS(_enemy, _mapEntity)                                                                                     \
    _enemy->spawnX = Q_24_8(WORLD_FROM_REGION_TILE(_mapEntity->x, spriteRegionX));                                                                   \
    _enemy->spawnY = Q_24_8(WORLD_FROM_REGION_TILE(_mapEntity->y, spriteRegionY));

#define BADNIK_INIT_SPAWN_AIR(_enemy, _mapEntity)                                                                                     \
    BADNIK_INIT_SPAWN_POS(_enemy, _mapEntity);                                                                                        \
    _enemy->offsetX = 0;                                                                                                                   \
    _enemy->offsetY = 0;

#define BADNIK_INIT_SPAWN_FLOOR(_enemy, _mapEntity)                                                                                     \
    BADNIK_INIT_SPAWN_POS(_enemy, _mapEntity);                                                                                        \
    _enemy->offsetX = 0;                                                                                                                   \
    _enemy->offsetY                                                                                                                        \
        = Q_24_8(Terrain_MeasureTileDistanceAngle(FIXED_24_8_TRUNC(_enemy->spawnY), FIXED_24_8_TRUNC(_enemy->spawnX), _enemy->clampParam, 8, NULL, Terrain_ProbeTileAngleAlongY));

#define BADNIK_STEP_DRAW_RAW(_s, _posX, _posY, code_insert)                                                                                 \
    { code_insert };                                                                                                                       \
    SpriteAnim_Step(_s);                                                                                                             \
    SpriteDraw_Emit(_s);

#define BADNIK_STEP_DRAW_HOOK(_s, _posX, _posY, code_insert) BADNIK_STEP_DRAW_RAW(_s, FIXED_24_8_SHIFT(_posX), FIXED_24_8_SHIFT(_posY), code_insert);

#define BADNIK_STEP_DRAW(_s, _posX, _posY) BADNIK_STEP_DRAW_HOOK(_s, _posX, _posY, {});

#define BADNIK_SYNC_SCREEN_POS_RAW(_enemy, _sprite, _posX, _posY, _offsetX, _offsetY)                                                       \
    _posX = FIXED_24_8_TRUNC(_enemy->spawnX + _offsetX);                                                                                      \
    _posY = FIXED_24_8_TRUNC(_enemy->spawnY + _offsetY);                                                                                      \
    _sprite->x = _posX - gCameraState.x;                                                                                                        \
    _sprite->y = _posY - gCameraState.y;

#define BADNIK_SYNC_SCREEN_POS(_enemy, _sprite, _posX, _posY)                                                                               \
    BADNIK_SYNC_SCREEN_POS_RAW(_enemy, _sprite, _posX, _posY, _enemy->offsetX, _enemy->offsetY)

#define BADNIK_SYNC_SCREEN_POS_FIXED(_enemy, _sprite, _posX, _posY) BADNIK_SYNC_SCREEN_POS_RAW(_enemy, _sprite, _posX, _posY, 0, 0)

#define BADNIK_FACE_PLAYER(_posX, s)                                                                                                     \
    if (gPlayer.x < _posX) {                                                                                                               \
        FRAME_BIT_LOWER(s, X_FLIP);                                                                                                      \
    } else {                                                                                                                               \
        FRAME_BIT_RAISE(s, X_FLIP);                                                                                                        \
    }

#define BADNIK_FLIP_FACING(_s)                                                                                                              \
    if (_s->frameFlags & FRAME_BIT_MASK_X_FLIP) {                                                                                             \
        FRAME_BIT_LOWER(_s, X_FLIP);                                                                                                     \
    } else {                                                                                                                               \
        FRAME_BIT_RAISE(_s, X_FLIP);                                                                                                       \
    }

#define BADNIK_PAST_PATROL_LEFT(_enemy, _mapEntity) ((FIXED_24_8_TRUNC(_enemy->offsetX) <= _mapEntity->d.sData[0] * TILE_WIDTH))

#define BADNIK_PAST_PATROL_RIGHT(_enemy, _mapEntity)                                                                                     \
    ((FIXED_24_8_TRUNC(_enemy->offsetX) >= (_mapEntity->d.sData[0] * TILE_WIDTH + _mapEntity->d.uData[2] * TILE_WIDTH)))

#define BADNIK_PAST_PATROL_TOP_RAW(_enemy, _mapEntity, _offsetY) ((_offsetY <= _mapEntity->d.sData[1] * TILE_WIDTH))

#define BADNIK_PAST_PATROL_TOP(_enemy, _mapEntity) BADNIK_PAST_PATROL_TOP_RAW(_enemy, _mapEntity, FIXED_24_8_TRUNC(_enemy->offsetY))

#define BADNIK_PAST_PATROL_BOTTOM_RAW(_enemy, _mapEntity, _offsetY)                                                                      \
    ((_offsetY >= (_mapEntity->d.sData[1] * TILE_WIDTH + _mapEntity->d.uData[3] * TILE_WIDTH)))

#define BADNIK_PAST_PATROL_BOTTOM(_enemy, _mapEntity) BADNIK_PAST_PATROL_BOTTOM_RAW(_enemy, _mapEntity, FIXED_24_8_TRUNC(_enemy->offsetY))

#define BADNIK_PROBE_FLOOR_STEP(_enemy, _unknownBool, _task)                                                                           \
    Terrain_MeasureTileDistance(FIXED_24_8_TRUNC(_enemy->spawnY + _enemy->offsetY), FIXED_24_8_TRUNC(_enemy->spawnX + _enemy->offsetX), _unknownBool, 8, _task);

#define BADNIK_PROBE_FLOOR_STEP_XFIRST(_enemy, _unknownBool)                                                                          \
    Terrain_MeasureTileDistance(FIXED_24_8_TRUNC(_enemy->spawnX + _enemy->offsetX), FIXED_24_8_TRUNC(_enemy->spawnY + _enemy->offsetY), _unknownBool, 8,         \
                Terrain_ProbeTileAlongY);

#define BADNIK_SNAP_TO_FLOOR_RAW(_enemy, _unknownBool, _p)                                                                                \
    {                                                                                                                                      \
        s32 delta = Terrain_MeasureTileDistanceAngle(FIXED_24_8_TRUNC(_enemy->spawnY + _enemy->offsetY), FIXED_24_8_TRUNC(_enemy->spawnX + _enemy->offsetX),          \
                                _unknownBool, 8, _p, Terrain_ProbeTileAngleAlongY);                                                                         \
                                                                                                                                           \
        if (delta < 0) {                                                                                                                   \
            _enemy->offsetY += Q_24_8(delta);                                                                                              \
            delta = BADNIK_PROBE_FLOOR_STEP(_enemy, _unknownBool, Terrain_ProbeTileAlongY);                                                        \
        }                                                                                                                                  \
                                                                                                                                           \
        if (delta > 0) {                                                                                                                   \
            _enemy->offsetY += Q_24_8(delta);                                                                                              \
        }                                                                                                                                  \
    }

#define BADNIK_SNAP_TO_FLOOR(_enemy, _unknownBool) BADNIK_SNAP_TO_FLOOR_RAW(_enemy, _unknownBool, NULL)

#define BADNIK_SNAP_TO_FLOOR_FLIPPED(_enemy, _unknownBool)                                                                                      \
    {                                                                                                                                      \
        s32 delta = Terrain_MeasureTileDistanceAngle(FIXED_24_8_TRUNC(_enemy->spawnY + _enemy->offsetY), FIXED_24_8_TRUNC(_enemy->spawnX + _enemy->offsetX),          \
                                _unknownBool, -8, NULL, Terrain_ProbeTileAngleAlongY);                                                                      \
                                                                                                                                           \
        if (delta < 0) {                                                                                                                   \
            _enemy->offsetY -= Q_24_8(delta);                                                                                              \
            delta = BADNIK_PROBE_FLOOR_STEP(_enemy, _unknownBool, Terrain_ProbeTileAlongY);                                                        \
        }                                                                                                                                  \
                                                                                                                                           \
        if (delta > 0) {                                                                                                                   \
            _enemy->offsetY -= Q_24_8(delta);                                                                                              \
        }                                                                                                                                  \
    }

#define BADNIK_KILL_WHEN_FAR(_enemy, _mapEntity, _sprite)                                                                     \
    if (OFFSCREEN_BEYOND_REGION(_sprite->x, _sprite->y)) {                                                                                     \
        MARK_PLACEMENT_PENDING(_mapEntity, _enemy->base.meX);                                                                      \
        Tasks_Kill(gRunningTask);                                                                                                             \
        return;                                                                                                                            \
    }

#define BADNIK_KILL_OFFSCREEN_RAW(_enemy, _mapEntity, _sprite, _posX, _posY)                                                          \
    if (OUTSIDE_CAMERA_WINDOW(_posX, _posY)) {                                                                                           \
        BADNIK_KILL_WHEN_FAR(_enemy, _mapEntity, _sprite);                                                                    \
    }

#define BADNIK_KILL_OFFSCREEN(_enemy, _mapEntity, _sprite)                                                                            \
    BADNIK_KILL_OFFSCREEN_RAW(_enemy, _mapEntity, _sprite, FIXED_24_8_TRUNC(_enemy->spawnX), FIXED_24_8_TRUNC(_enemy->spawnY))

#endif // INC_GAME_SHARED_STAGE_ENTITY_H
