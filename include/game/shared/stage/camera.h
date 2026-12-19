#ifndef INC_GAME_SHARED_STAGE_CAMERA_H
#define INC_GAME_SHARED_STAGE_CAMERA_H

#include "core.h" // struct TerrainCollisionData
//#include "tilemap.h"
#include "constants/zones.h"

typedef s32 CameraPosInt;

// TODO: Move TILE_WIDTH into "include/tilemap.h"
#define TILE_WIDTH          8
#define STAGE_REGION_PX     256
#define METATILE_EDGE_TILES 12

#define WORLD_FROM_REGION_TILE(pos, region) ((pos)*TILE_WIDTH + (region)*STAGE_REGION_PX)

// Some entities (e.g. Enemy GaoGao) set the region-internal position
// on initialization, including the ((pos) * TILE_WIDTH) multiplication.
// That's why we need a separate macro for those cases.
#define WORLD_FROM_REGION_PX(rawPos, region) ((rawPos) + (region)*STAGE_REGION_PX)

#define CAMERA_VIEW_MARGIN_X ((DISPLAY_WIDTH) + (STAGE_REGION_PX))
#define CAMERA_VIEW_MARGIN_Y ((DISPLAY_HEIGHT) + ((STAGE_REGION_PX) / 2))

typedef void (*CameraBgScrollFn)(s32, s32);

#define CAMERA_FOLLOW_SPECTATE 4

// TODO: struct CameraState is mostly from SA2!
//       So, many members are likely wrong!
struct CameraState {
    /* 0x00 */ s32 x;
    /* 0x04 */ s32 y;
    /* 0x08 */ s16 lookOffsetX;
    /* 0x0A */ s16 lookOffsetY;
    /* 0x0C */ s16 rumbleOffsetX;
    /* 0x0E */ s16 shakeOffsetY;
    /* 0x10 */ s32 limitTop;
    /* 0x14 */ s32 limitBottom;
    /* 0x18 */ s32 limitLeft;
    /* 0x1C */ s32 maxX;
    /* 0x20 */ s32 qMaxScrollSpeedX;
    /* 0x24 */ s32 maxScrollSpeedY;

    /* 0x28 */ CameraPosInt targetX; // some x
    /* 0x2c */ CameraPosInt targetY; // some y
    /* 0x30 */ s32 dx;
    /* 0x34 */ s32 dy;

    /* 0x38 */ s32 deadZoneX;
    /* 0x3c */ s32 deadZoneY;
    /* 0x40 */ s32 targetBiasY;
    /* 0x44 */ s32 pad44;
    /* 0x48 */ struct TaskNode *updateTask;
    /* 0x4C */ struct TaskNode *mapDrawTask;
    /* 0x50 */ struct TaskNode *stageBgTask;
    /* 0x54 */ struct TaskNode *waterTask;

    // 0x4 = spectator
    // mode
    /* 0x58 */ s16 qLookAheadSpeedX;
    /* 0x5A */ s16 followPauseFrames;
    /* 0x5C */ u16 targetLockFlags;
    /* 0x5C */ u8 pad5E[2];
    /* 0x60 */ s16 pad60;
    /* 0x62 */ s16 postClampOffsetX; // some x, is this a 2nd shakeOffset vector?
    /* 0x64 */ s16 postClampOffsetY; // some y, is this a 2nd shakeOffset vector?
    //    /* 0x66 */ u8 spectatorTarget;
    /* 0x66 */ s16 easedSpriteOffsetY;
    /* 0x68 */ u8 pad68;
    /* 0x69 */ u8 waterVisible;
    /* 0x6A */ s16 wrapDeltaX;
}; /* size (SA3): 0x6C */

extern struct CameraState gCameraState;
/* Port: a left bound for the players only, further right than the camera's limitLeft (sa3.camera.player_min_x).
 * CAMERA_PLAYER_MIN_X_NONE when unset; reset on every stage load. */
#define CAMERA_PLAYER_MIN_X_NONE (-0x8000)
extern s32 gCameraPlayerMinX;

// TODO: Merge all these into one!
#define OFFSCREEN_RADII_XY(x, y, radiusX, radiusY)                                                                                          \
    ((x < -(radiusX)) || (x > DISPLAY_WIDTH + (radiusX)) || (y < -(radiusY)) || (y > DISPLAY_HEIGHT + (radiusY)))

// No idea on this one
#define OFFSCREEN_RADII_XY_LOWBIAS(x, y, radiusX, radiusY)                                                                                          \
    ((x < -(radiusX)) || (x > DISPLAY_WIDTH + (radiusX)) || ((y) + (radiusY) < 0) || (y > DISPLAY_HEIGHT + (radiusY)))

// TODO: Merge all these into one!
#define OFFSCREEN_RADIUS_SQUARE(UNUSED, x, y, radius) OFFSCREEN_RADII_XY(x, y, radius, radius)

#define OFFSCREEN_BY_DIM_CAST(castType, x, y, dim)                                                                                           \
    (((castType)(x + (dim / 2)) > DISPLAY_WIDTH + dim) || (y + (dim / 2) < 0) || (y > DISPLAY_HEIGHT + (dim / 2)))

#define OFFSCREEN_BY_DIM OFFSCREEN_BY_DIM_CAST

// @NOTE/INVESTIGATE: Some places match with u16, some with u32,
// but u16 is more common, so it's the default.
#define OFFSCREEN_BEYOND_REGION(_x, _y)                 OFFSCREEN_BY_DIM(u16, _x, _y, STAGE_REGION_PX)
#define OFFSCREEN_BEYOND_REGION_CAST(castType, _x, _y) OFFSCREEN_BY_DIM(castType, _x, _y, STAGE_REGION_PX)

#define OUTSIDE_CAMERA_WINDOW(_x, _y)                                                                                                    \
    ((_x) > gCameraState.x + (DISPLAY_WIDTH + (STAGE_REGION_PX / 2)) || (_x) < gCameraState.x - (STAGE_REGION_PX / 2)                              \
     || (_y) > gCameraState.y + CAMERA_VIEW_MARGIN_Y || (_y) < gCameraState.y - (STAGE_REGION_PX / 2))

// TODO: Remove macro and replace calls of it with 'OFFSCREEN_BY_DIM' once rewritten.
#define OFFSCREEN_GRAVITY_ZONE(x, y) OFFSCREEN_RADIUS_SQUARE(u16, x, y, (STAGE_REGION_PX / 2))

#define OFFSCREEN_LOOP_ZONE(x, y) OFFSCREEN_RADII_XY_LOWBIAS(x, y, (STAGE_REGION_PX / 2), (STAGE_REGION_PX / 2))

bool32 EntitiesManager_IsWorldPosInRange(s32 worldX, s32 worldY);
bool32 EntitiesManager_IsScreenPosInWideMargin(s32 screenX, s32 screenY);

void Camera_UpdateStageBgTargetTiles(void);
void StageCamera_ResolveMaxCoords(int level, u16 *outMaxX, u16 *outMaxY);
void Camera_ResolveViewClamp(s32 minVal, s32 maxVal, s32 viewSpan, s32 levelMax, bool32 centerNarrow, bool32 preEase, s32 *outLo,
                             s32 *outHi);

extern const TerrainCollisionData *gTerrainActiveCollision;
extern const TerrainCollisionData *const kTerrainCollisionByLevel[LEVEL_ID_COUNT];

#endif // INC_GAME_SHARED_STAGE_CAMERA_H
