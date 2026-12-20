#include "global.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "malloc_ewram.h"
//#include "sprite.h"
#include "game/shared/stage/camera.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/tilemap_table.h"
#include "constants/move_states.h"
#include "constants/tilemaps.h"
#include "constants/zones.h"
#include "animation_commands_bg.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/tilemap_store.h"

extern void ModStageFx_ApplyCameraDefaults(void);
extern void Background_SetSubZeroScrollOffset(u32 bgId, s16 offX, s16 offY);
extern void Background_ResetSubZeroScrollOffsets(void);

static void Task_StageFxBgScroll(void)
{
    ModStageFx_OnBgScroll(gCameraState.x, gCameraState.y);
}

// From SA2 - Start
#define BG_DIMS_ENTRY(w, h, charBase, screenBase)                                                                                         \
    {                                                                                                                                      \
        ((w) / TILE_WIDTH), ((h) / TILE_WIDTH), charBase, screenBase                                                                       \
    }
#define BG_DIMS_TILES_X(arr)      ((arr)[0])
#define BG_DIMS_TILES_Y(arr)     ((arr)[1])
#define BG_DIMS_CHARBLOCK(arr)   ((arr)[2])
#define BG_DIMS_SCREENBLOCK(arr) ((arr)[3])

#define CAM_LAYER_MAP_FRONT 0
#define CAM_LAYER_MAP_BACK  1
#define CAM_LAYER_FAR_A     2
#define CAM_LAYER_FAR_B     3

#define SCRNBLK_CANYON_CLOUDS 27

#define CAM_SCRNBLK_FAR_A     48
#define CAM_SCRNBLK_FAR_B     50
#define CAM_SCRNBLK_FAR_C     58
#define CAM_SCRNBLK_MAP_FRONT 52
#define CAM_SCRNBLK_MAP_BACK  56
// From SA2 - End

enum {
    STAGE_BG_SLOT_FAR_HI = 0,
    STAGE_BG_SLOT_MAP_HI = 1,
    STAGE_BG_SLOT_MAP_LO = 2,
    STAGE_BG_SLOT_FAR_LO = 3,

    STAGE_BG_SLOT_COUNT
};

#define STAGE_BG_SCRATCH_WORDS 16
typedef struct StageBgState {
    /* 0x00 */ s32 x;
    /* 0x04 */ s32 y;
    /* 0x08 */ u32 *data;
} StageBgState;

typedef struct StageBgProcPair {
    /* 0x00 */ NoArgCallback setup;
    /* 0x04 */ TaskEntryFn tick; // gRunningTask -> StageBgState
} StageBgProcPair;

struct CameraState gCameraState = { 0 };
BgLayerState ALIGNED(16) gStageBgLayers[STAGE_BG_SLOT_COUNT] = { 0 };
extern const TerrainCollisionData kStageCollisionSinglePak;

void StageBg_InitSinglePak(void);
void StageBg_TaskSinglePakParallax(void);
void Camera_TaskFollowWhileAlive(void);
void Camera_TaskFollowAlways(void);
void Camera_TaskExtraAutoScroll(void);
void Camera_TaskShowMapLayers(void);
void Camera_TaskShowBossMapLayer(void);
void Camera_TaskShowExtraMapLayer(void);
void Camera_OnDestroy(struct TaskNode *t);
void StageBg_OnDestroy(struct TaskNode *t);

// BG Init/Update procs
void StageBg_InitHub(void);
void StageBg_InitZone1(void);
void StageBg_TaskZone1Parallax(void);
void StageBg_TaskZone4Sway(void);
void StageBg_BuildZone4SwayLines(void);
void StageBg_BuildZone5WaveLines(void);
void StageBg_BuildZone6DriftLines(void);
void StageBg_ScrollZone7LowerHalf(void);
void StageBg_TaskSonicFactoryDrift(void);
void StageBg_TaskZone1HubParallax(void);
void StageBg_InitZone1Boss(void);
void StageBg_TaskZone1BossParallax(void);
void Camera_TaskDrawMapLayers(void);
void Camera_TaskDrawBossMapLayer(void);
void Camera_TaskDrawExtraMapLayer(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitChaoPlayground(void);
void StageBg_TaskChaoPlaygroundStatic(void);
void StageBg_InitHub(void);
void StageBg_TaskZone2HubParallax(void);
void StageBg_InitZone2(void);
void StageBg_TaskZone2Parallax(void);
void StageBg_BuildZone1ParallaxLines(void);
void StageBg_InitZone2(void);
void StageBg_BuildZone3WaveLines(void);
void StageBg_TaskZone2Parallax(void);
void StageBg_InitZone2(void);
void StageBg_TaskZone2Parallax(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitHub(void);
void StageBg_TaskZone3HubParallax(void);
void StageBg_InitZone3(void);
void StageBg_TaskZone3Parallax(void);
void StageBg_InitZone3(void);
void StageBg_TaskZone3Parallax(void);
void StageBg_InitZone3(void);
void StageBg_TaskZone3Parallax(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitHub(void);
void StageBg_TaskZone4HubParallax(void);
void StageBg_InitZone4(void);
void StageBg_InitZone4(void);
void StageBg_InitZone4(void);
void StageBg_InitZone4Boss(void);
void StageBg_TaskZone4BossParallax(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitHub(void);
void StageBg_TaskZone5HubStatic(void);
void StageBg_InitZone5(void);
void StageBg_TaskZone5Parallax(void);
void StageBg_InitZone5(void);
void StageBg_TaskZone5Parallax(void);
void StageBg_InitZone5(void);
void StageBg_TaskZone5Parallax(void);
void StageBg_InitZone5Boss(void);
void StageBg_TaskZone5BossFollow(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitHub(void);
void StageBg_TaskZone6HubParallax(void);
void StageBg_InitZone6(void);
void StageBg_TaskZone6Parallax(void);
void StageBg_InitZone6(void);
void StageBg_TaskZone6Parallax(void);
void StageBg_InitZone6(void);
void StageBg_TaskZone6Parallax(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitHub(void);
void StageBg_TaskZone7HubParallax(void);
void StageBg_InitZone7(void);
void StageBg_TaskZone7Act1Regions(void);
void StageBg_InitZone7(void);
void StageBg_TaskZone7Act2Regions(void);
void StageBg_InitZone7(void);
void StageBg_TaskZone7Act3LowerHalf(void);
void StageBg_InitZone7Boss(void);
void StageBg_TaskZone7BossParallax(void);
void StageBg_InitBonusCapsule(void);
void StageBg_TaskBonusCapsuleStatic(void);
void StageBg_InitBonusEnemies(void);
void StageBg_TaskBonusEnemiesParallax(void);
void StageBg_InitAltarEmerald(void);
void StageBg_TaskAltarEmeraldStatic(void);
void StageBg_InitNonaggression(void);
void StageBg_TaskNonaggressionStatic(void);

const BgLayerState kCameraLayerTemplates[4] = {
    [CAM_LAYER_MAP_FRONT] = {
        .tileGfx = {  
            .src = NULL,  
            .dstAddr = (void*)BG_VRAM,  
            .byteCount = 0,  
            .animId = 0,
        },
        .vramMap = (void*)gExtendedStageMaps[0],
        .mapSrc = NULL,
        .srcMapTilesX = 0,
        .srcMapTilesY = 0,
        .reserved18 = 0,
        .reserved1A = 0,
        .mapAssetId = 0,
        .srcTileX = 0,
        .srcTileY = 0,
        .destTileX = 0,
        .destTileY = 0,
        .viewTilesX = 0,
        .viewTilesY = 0,
        .paletteOffset = 0,
        .animFrameIdx = 0,
        .animTicksLeft = 0,
        .flags = BGLAYER_FLAG_STAGE_METATILES | BACKGROUND_FLAG_REDRAW_ON_SCROLL | BGLAYER_SKIP_PALETTE_UPLOAD | BGLAYER_SKIP_TILE_UPLOAD | BGLAYER_FLAGS_SLOT(1),
        .scrollX = 0,
        .scrollY = 0,
        .lastScrollX = 32767,
        .lastScrollY = 32767,
        .metatileGrid = NULL,
        .gridWidth = 0,
        .gridHeight = 0,
    },
    [CAM_LAYER_MAP_BACK] = {
        .tileGfx = {  
            .src = NULL,  
            .dstAddr = (void*)BG_VRAM,  
            .byteCount = 0,  
            .animId = 0,
        },
        .vramMap = (void*)gExtendedStageMaps[1],
        .mapSrc = NULL,
        .srcMapTilesX = 0,
        .srcMapTilesY = 0,
        .reserved18 = 0,
        .reserved1A = 0,
        .mapAssetId = 0,
        .srcTileX = 0,
        .srcTileY = 0,
        .destTileX = 0,
        .destTileY = 0,
        .viewTilesX = 0,
        .viewTilesY = 0,
        .paletteOffset = 0,
        .animFrameIdx = 0,
        .animTicksLeft = 0,
        .flags = BGLAYER_FLAG_STAGE_METATILES | BACKGROUND_FLAG_REDRAW_ON_SCROLL | BGLAYER_FLAGS_SLOT(2),
        .scrollX = 0,
        .scrollY = 0,
        .lastScrollX = 32767,
        .lastScrollY = 32767,
        .metatileGrid = NULL,
        .gridWidth = 0,
        .gridHeight = 0,
    },
    [CAM_LAYER_FAR_A] = {
        .tileGfx = {  
            .src = NULL,  
            .dstAddr = (void*)BG_SCREEN_ADDR(16),  
            .byteCount = 0,  
            .animId = 0,
        },
        .vramMap = (void*)BG_SCREEN_ADDR(CAM_SCRNBLK_FAR_B),
        .mapSrc = NULL,
        .srcMapTilesX = 0,
        .srcMapTilesY = 0,
        .reserved18 = 0,
        .reserved1A = 0,
        .mapAssetId = 0,
        .srcTileX = 0,
        .srcTileY = 0,
        .destTileX = 0,
        .destTileY = 0,
        .viewTilesX = (256 / TILE_WIDTH),
        .viewTilesY = (256 / TILE_WIDTH),
        .paletteOffset = 0,
        .animFrameIdx = 0,
        .animTicksLeft = 0,
        .flags = BGLAYER_SKIP_PALETTE_UPLOAD | BGLAYER_FLAGS_SLOT(3),
        .scrollX = 0,
        .scrollY = 0,
        .lastScrollX = 32767,
        .lastScrollY = 32767,
        .metatileGrid = NULL,
        .gridWidth = 0,
        .gridHeight = 0,
    },
    [CAM_LAYER_FAR_B] = {
        .tileGfx = {  
            .src = NULL,  
            .dstAddr = (void*)BG_CHAR_ADDR(3),  
            .byteCount = 0,  
            .animId = 0,
        },
        .vramMap = (void*)BG_SCREEN_ADDR(CAM_SCRNBLK_FAR_A),
        .mapSrc = NULL,
        .srcMapTilesX = 0,
        .srcMapTilesY = 0,
        .reserved18 = 0,
        .reserved1A = 0,
        .mapAssetId = 0,
        .srcTileX = 0,
        .srcTileY = 0,
        .destTileX = 0,
        .destTileY = 0,
        .viewTilesX = (256 / TILE_WIDTH),
        .viewTilesY = (256 / TILE_WIDTH),
        .paletteOffset = 0,
        .animFrameIdx = 0,
        .animTicksLeft = 0,
        .flags = BGLAYER_SKIP_PALETTE_UPLOAD | BGLAYER_FLAGS_SLOT(0),
        .scrollX = 0,
        .scrollY = 0,
        .lastScrollX = 32767,
        .lastScrollY = 32767,
        .metatileGrid = NULL,
        .gridWidth = 0,
        .gridHeight = 0,
    },
};

const u16 kCameraMapLimits[LEVEL_ID_COUNT][2] = {
    /*        maxX,   maxY */
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_SPECIAL_AREA)] = { 0x0240, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_HUB_AREA)] = { 0x0B40, 0x0360 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_1)] = { 0x3300, 0x0CC0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_2)] = { 0x3660, 0x0B40 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_3)] = { 0x3420, 0x0D20 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BOSS)] = { 0x0960, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BONUS_ENEMIES)] = { 0x0420, 0x03C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)] = { 0x02A0, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_HUB_AREA)] = { 0x0660, 0x0480 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_1)] = { 0x3A20, 0x0960 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_2)] = { 0x2340, 0x0A20 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_3)] = { 0x1D40, 0x0C60 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BOSS)] = { 0x0840, 0x01E0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BONUS_ENEMIES)] = { 0x0420, 0x03C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_SPECIAL_AREA)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_HUB_AREA)] = { 0x05A0, 0x06C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_1)] = { 0x14A0, 0x1860 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_2)] = { 0x1680, 0x1860 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_3)] = { 0x1860, 0x0F60 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BOSS)] = { 0x0840, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BONUS_ENEMIES)] = { 0x0360, 0x0480 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_SPECIAL_AREA)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_HUB_AREA)] = { 0x0660, 0x0600 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_1)] = { 0x3420, 0x0D80 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_2)] = { 0x37E0, 0x0C60 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_3)] = { 0x1FE0, 0x0B40 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BOSS)] = { 0x08A0, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BONUS_ENEMIES)] = { 0x0300, 0x0420 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_SPECIAL_AREA)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_HUB_AREA)] = { 0x0600, 0x0540 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_1)] = { 0x3480, 0x0D80 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_2)] = { 0x33C0, 0x0F60 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_3)] = { 0x4B00, 0x0BA0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BOSS)] = { 0x07E0, 0x0660 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BONUS_ENEMIES)] = { 0x04E0, 0x0300 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_SPECIAL_AREA)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_HUB_AREA)] = { 0x0720, 0x0600 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_1)] = { 0x3CC0, 0x0A80 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_2)] = { 0x3240, 0x0960 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_3)] = { 0x32A0, 0x0660 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BOSS)] = { 0x09C0, 0x01E0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BONUS_ENEMIES)] = { 0x0420, 0x03C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_SPECIAL_AREA)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_HUB_AREA)] = { 0x0780, 0x0600 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_1)] = { 0x4380, 0x0F00 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_2)] = { 0x5520, 0x1020 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_3)] = { 0x2EE0, 0x0780 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_4)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BOSS)] = { 0x06C0, 0x0420 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BONUS_CAPSULE)] = { 0x0120, 0x00C0 }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BONUS_ENEMIES)] = { 0x0420, 0x0420 }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_PLACEHOLDER)] = { 0x0000, 0x0000 }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_ALTAR)] = { 0x0960, 0x0120 }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_EXTRA_STAGE)] = { 0x0B40, 0x00F0 }, //
};

const StageBgProcPair kStageBgProcsByLevel[LEVEL_ID_COUNT] = {
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_SPECIAL_AREA)] = { StageBg_InitZone1, StageBg_TaskSonicFactoryDrift }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone1HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_1)] = { StageBg_InitZone1, StageBg_TaskZone1Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_2)] = { StageBg_InitZone1, StageBg_TaskZone1Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_3)] = { StageBg_InitZone1, StageBg_TaskZone1Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BOSS)] = { StageBg_InitZone1Boss, StageBg_TaskZone1BossParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)] = { StageBg_InitChaoPlayground, StageBg_TaskChaoPlaygroundStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone2HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_1)] = { StageBg_InitZone2, StageBg_TaskZone2Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_2)] = { StageBg_InitZone2, StageBg_TaskZone2Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_3)] = { StageBg_InitZone2, StageBg_TaskZone2Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BOSS)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_SPECIAL_AREA)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone3HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_1)] = { StageBg_InitZone3, StageBg_TaskZone3Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_2)] = { StageBg_InitZone3, StageBg_TaskZone3Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_3)] = { StageBg_InitZone3, StageBg_TaskZone3Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BOSS)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_SPECIAL_AREA)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone4HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_1)] = { StageBg_InitZone4, StageBg_TaskZone4Sway }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_2)] = { StageBg_InitZone4, StageBg_TaskZone4Sway }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_3)] = { StageBg_InitZone4, StageBg_TaskZone4Sway }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BOSS)] = { StageBg_InitZone4Boss, StageBg_TaskZone4BossParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_3, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_SPECIAL_AREA)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone5HubStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_1)] = { StageBg_InitZone5, StageBg_TaskZone5Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_2)] = { StageBg_InitZone5, StageBg_TaskZone5Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_3)] = { StageBg_InitZone5, StageBg_TaskZone5Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BOSS)] = { StageBg_InitZone5Boss, StageBg_TaskZone5BossFollow }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_SPECIAL_AREA)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone6HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_1)] = { StageBg_InitZone6, StageBg_TaskZone6Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_2)] = { StageBg_InitZone6, StageBg_TaskZone6Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_3)] = { StageBg_InitZone6, StageBg_TaskZone6Parallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BOSS)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_5, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_SPECIAL_AREA)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_HUB_AREA)] = { StageBg_InitHub, StageBg_TaskZone7HubParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_1)] = { StageBg_InitZone7, StageBg_TaskZone7Act1Regions }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_2)] = { StageBg_InitZone7, StageBg_TaskZone7Act2Regions }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_3)] = { StageBg_InitZone7, StageBg_TaskZone7Act3LowerHalf }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_STAGE_4)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BOSS)] = { StageBg_InitZone7Boss, StageBg_TaskZone7BossParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BONUS_CAPSULE)] = { StageBg_InitBonusCapsule, StageBg_TaskBonusCapsuleStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_6, ACT_SLOT_BONUS_ENEMIES)] = { StageBg_InitBonusEnemies, StageBg_TaskBonusEnemiesParallax }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_PLACEHOLDER)] = { NULL, NULL }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_ALTAR)] = { StageBg_InitAltarEmerald, StageBg_TaskAltarEmeraldStatic }, //
    [LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_EXTRA_STAGE)] = { StageBg_InitNonaggression, StageBg_TaskNonaggressionStatic }, //
};
const u16 kStageBgBonusCapsuleInstructions[] = { TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_JP, TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_EN, TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_DE,
                                  TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_FR, TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_ES, TILEMAP_INSTRUCTIONS_BONUS_CAPSULE_IT };
const u16 kStageBgBonusEnemiesInstructions[] = { TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_JP, TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_EN, TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_DE,
                                  TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_FR, TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_ES, TILEMAP_INSTRUCTIONS_BONUS_ENEMIES_IT };
const s8 kStageBgZone1BandSpeeds[] = { 0x01, 0x01, 0x02, 0x03, 0x03, 0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04,
                                 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };
const s8 kStageBgZone4BandSway[] = { 0x02, 0x02, 0x02, 0x02, 0x02, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0x01, 0x01, 0x01, 0x01, 0x01, 0xFF,
                                 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE };
const s8 kStageBgZone6BandSpeeds[] = { 0x01, 0x02, 0x02, 0x03, 0x03, 0x03, 0x02, 0x02, 0x04, 0x04, 0x04, 0x01, 0x02, 0x02, 0x02, 0x02,
                                 0x01, 0x02, 0x02, 0x03, 0x03, 0x03, 0x02, 0x02, 0x04, 0x04, 0x04, 0x01, 0x02, 0x02, 0x02, 0x02 };
const s8 kStageBgZone7BandModes[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x02, 0x03,
                                 0x03, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };

static const char *StageCamera_StageId(int level)
{
    const char *id = ModLevels_GetId(level);
    return (id != NULL && id[0] != '\0') ? id : ModStageFx_VanillaStageId(level);
}

void StageCamera_ResolveMaxCoords(int level, u16 *outMaxX, u16 *outMaxY)
{
    u16 maxX = 0;
    u16 maxY = 0;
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
    }
    *outMaxX = maxX;
    *outMaxY = maxY;
}

static bool32 StageCamera_SetupStageBgLayer(int level, u32 bgSlot, bool32 isBg1)
{
    const BgPicture *customPic = isBg1 ? ModLevel_ResolveBg1Picture(level) : ModLevel_ResolveBg0Picture(level);
    BgLayerState *bg = &gStageBgLayers[bgSlot];
    u32 bgId = bg->flags & BGLAYER_FLAGS_SLOT_MASK;

    if (customPic != NULL) {
        bg->srcMapTilesX = (u16)((customPic->width + TILE_WIDTH - 1) / TILE_WIDTH);
        bg->srcMapTilesY = (u16)((customPic->height + TILE_WIDTH - 1) / TILE_WIDTH);
        if (!(bg->flags & BGLAYER_SKIP_TILE_UPLOAD)) {
            bg->flags ^= BGLAYER_SKIP_TILE_UPLOAD;
        }
        gBgPictureLayers[bgId].pic = customPic;
        gBgPictureLayers[bgId].frameIdx = 0;
        return TRUE;
    }
    if (level >= 0 && level < LEVEL_ID_COUNT) {
        u16 tmId = isBg1 ? TILEMAP_LEVEL_BG1(level) : TILEMAP_LEVEL_BG0(level);
        if (kTilemapRegistry[tmId] != NULL) {
            bg->mapAssetId = tmId;
            BgLayer_RenderTilemap(bg);
            return TRUE;
        }
    }
    gBgPictureLayers[bgId].pic = NULL;
    gBgPictureLayers[bgId].frameIdx = 0;
    return FALSE;
}

s32 gCameraPlayerMinX = CAMERA_PLAYER_MIN_X_NONE;

void Camera_Setup(s32 level, u8 UNUSED entryIndex)
{
    gCameraPlayerMinX = CAMERA_PLAYER_MIN_X_NONE;
    s16 layer;
    StageBgState *strcC;

    struct CameraState *cam = &gCameraState;
    StageSession *sd = &gStageData;

    VideoConfig_SetInGameplayStage(TRUE);
    gIntroBg0Override = FALSE;
    gParallaxBgMask = 0;
    gUiOverlayBgMask = 0;
    gUiOverlayCenterY = FALSE;
    Background_ResetSubZeroScrollOffsets();
    memset(gExtendedStageMaps, 0, sizeof(gExtendedStageMaps));
    memset(gExtendedStageMapValid, 0, sizeof(gExtendedStageMapValid));

    gDisplayControl = DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_0;
    sd->mapLayerDispCnt = 0x1600;
    if (gStageData.act != ACT_SLOT_BOSS) {
        gParallaxBgMask = (1 << 3);
        if (gStageData.act == ACT_SLOT_BONUS_CAPSULE || gStageData.act == ACT_SLOT_BONUS_ENEMIES) {
            gUiOverlayBgMask = (1 << 0);
            gUiOverlayCenterY = TRUE;
        } else if (level == LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)) {
            gUiOverlayBgMask = (1 << 0);
            gUiOverlayCenterY = FALSE;
        } else if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART && level != LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_EXTRA_STAGE)
                   && level != LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_ALTAR)) {
            gParallaxBgMask |= (1 << 0);
        }
        /* Regular stages (non-boss) */
        gBgControlRegs[1]
            = BGCNT_TXT512x512 | BGCNT_PRIORITY(0) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_FRONT) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
        gBgControlRegs[2]
            = BGCNT_TXT512x512 | BGCNT_PRIORITY(1) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_BACK) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            gBgFillTiles[0] = 0;
            gBgFillRects[0][0] = 0;
            gBgFillRects[0][1] = 0;
            gBgFillRects[0][2] = -1;
            gBgFillRects[0][3] = 0x20;
            gBgFillTiles[1] = 0;
            gBgFillRects[1][0] = 0;
            gBgFillRects[1][1] = 0;
            gBgFillRects[1][2] = -1;
            gBgFillRects[1][3] = 0x20;
            gBgFillTiles[2] = 0;
            gBgFillRects[2][0] = 0;
            gBgFillRects[2][1] = 0;
            gBgFillRects[2][2] = -1;
            gBgFillRects[2][3] = 0x20;
            gBgFillTiles[3] = 0;
            gBgFillRects[3][0] = 0;
            gBgFillRects[3][1] = 0;
            gBgFillRects[3][2] = -1;
            gBgFillRects[3][3] = 0x20;
        }

        gStageBgLayers[0] = kCameraLayerTemplates[3];
        gStageBgLayers[1] = kCameraLayerTemplates[0];
        gStageBgLayers[2] = kCameraLayerTemplates[1];
        gStageBgLayers[3] = kCameraLayerTemplates[2];

        for (layer = 0; layer < 2; layer++) {
            gStageBgLayers[layer + STAGE_BG_SLOT_MAP_HI].mapAssetId = TILEMAP_LEVEL_METATILES_0(level) + layer;
            BgLayer_RenderTilemap(&gStageBgLayers[layer + STAGE_BG_SLOT_MAP_HI]);
        }

        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            ModStageFx_OnStageLoad(level, StageCamera_StageId(level));
            cam->stageBgTask = Tasks_Spawn(Task_StageFxBgScroll, 0, 0x1002U, 0U, NULL);

            if (StageCamera_SetupStageBgLayer(level, STAGE_BG_SLOT_FAR_LO, FALSE)) {
                sd->mapLayerDispCnt |= 0x800;
            }

            if (StageCamera_SetupStageBgLayer(level, STAGE_BG_SLOT_FAR_HI, TRUE)) {
                sd->mapLayerDispCnt |= 0x100;
            }
        } else {
            StageBg_InitSinglePak();
            gStageBgLayers[STAGE_BG_SLOT_FAR_LO].mapAssetId = TILEMAP_LEVEL_BG0(level);
            BgLayer_RenderTilemap(&gStageBgLayers[STAGE_BG_SLOT_FAR_LO]);
            sd->mapLayerDispCnt |= 0x800;
            cam->stageBgTask = Tasks_Spawn(StageBg_TaskSinglePakParallax, sizeof(StageBgState), 0x1002U, 0U, NULL);
            strcC = TASK_PAYLOAD(cam->stageBgTask);
            strcC->x = 0;
            strcC->y = 0;
            strcC->data = 0;
        }
    } else {
        /* Boss Acts */
        // Boss Acts, except for ZONE_LOOP_VAR 7, only render the lower stage-layer,
        // so Boss enemies are able to use the additional hardware BG layer.
        //
        // TODO: It's a bit odd, because ZONE_LOOP_VAR 7 Boss's higher stage-layer is empty.
        switch (gStageData.zone) {
            default: {
                gParallaxBgMask = (1 << 0);
                gStageData.mapLayerDispCnt = 0x1301;
                gBgControlRegs[0]
                    = BGCNT_TXT256x256 | BGCNT_PRIORITY(3) | BGCNT_SCREENBASE(CAM_SCRNBLK_FAR_B) | BGCNT_16COLOR | BGCNT_CHARBASE(2);
                gBgControlRegs[1]
                    = BGCNT_TXT512x512 | BGCNT_PRIORITY(2) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_BACK) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
                gBgControlRegs[2] = BGCNT_TXT256x256 | BGCNT_PRIORITY(1) | BGCNT_SCREENBASE(26) | BGCNT_256COLOR | BGCNT_CHARBASE(1);
                gBgFillTiles[0] = 0;
                gBgFillRects[0][0] = 0;
                gBgFillRects[0][1] = 0;
                gBgFillRects[0][2] = -1;
                gBgFillRects[0][3] = 0x20;
                gBgFillTiles[1] = 0;
                gBgFillRects[1][0] = 0;
                gBgFillRects[1][1] = 0;
                gBgFillRects[1][2] = -1;
                gBgFillRects[1][3] = 0x20;
                gBgFillTiles[2] = 0;
                gBgFillRects[2][0] = 0;
                gBgFillRects[2][1] = 0;
                gBgFillRects[2][2] = -1;
                gBgFillRects[2][3] = 0x20;
                DmaFill32(3, 0, BG_CHAR_ADDR(1), 2 * TILE_SIZE_4BPP);

                gStageBgLayers[0] = kCameraLayerTemplates[2];
                gStageBgLayers[1] = kCameraLayerTemplates[1];
                gStageBgLayers[2] = kCameraLayerTemplates[0];
                gStageBgLayers[2].tileGfx.dstAddr = BG_CHAR_ADDR(1);
                gStageBgLayers[2].vramMap = BG_SCREEN_ADDR(26);
                gStageBgLayers[0].flags = 0x10;
                gStageBgLayers[1].flags = 0x61;
                gStageBgLayers[2].flags = 0x16;
                StageCamera_SetupStageBgLayer(level, 0, FALSE);
                gStageBgLayers[1].mapAssetId = TILEMAP_LEVEL_METATILES_1(level);
                BgLayer_RenderTilemap(&gStageBgLayers[1]);

                gBgScrollShadow[0][0] = 0;
                gBgScrollShadow[0][1] = 0;
                ModStageFx_OnStageLoad(level, StageCamera_StageId(level));
                cam->stageBgTask = Tasks_Spawn(Task_StageFxBgScroll, 0, 0x1002U, 0U, NULL);
            } break;

            case ZONE_INDEX_4: {
                gParallaxBgMask = 0;
                gStageData.mapLayerDispCnt = 0x1200;
                gBgControlRegs[1]
                    = BGCNT_TXT512x512 | BGCNT_PRIORITY(2) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_BACK) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
                gBgFillTiles[0] = 0;
                gBgFillRects[0][0] = 0;
                gBgFillRects[0][1] = 0;
                gBgFillRects[0][2] = -1;
                gBgFillRects[0][3] = 0x20;
                gBgFillTiles[1] = 0;
                gBgFillRects[1][0] = 0;
                gBgFillRects[1][1] = 0;
                gBgFillRects[1][2] = -1;
                gBgFillRects[1][3] = 0x20;
                gBgFillTiles[3] = 0;
                gBgFillRects[3][0] = 0;
                gBgFillRects[3][1] = 0;
                gBgFillRects[3][2] = -1;
                gBgFillRects[3][3] = 0x20;

                gStageBgLayers[STAGE_BG_SLOT_MAP_HI] = kCameraLayerTemplates[1];
                gStageBgLayers[STAGE_BG_SLOT_FAR_LO] = kCameraLayerTemplates[2];
                gStageBgLayers[STAGE_BG_SLOT_MAP_HI].flags = 0x61;
                gStageBgLayers[STAGE_BG_SLOT_MAP_HI].mapAssetId = TILEMAP_LEVEL_METATILES_1(level);
                BgLayer_RenderTilemap(&gStageBgLayers[STAGE_BG_SLOT_MAP_HI]);

                ModStageFx_OnStageLoad(level, StageCamera_StageId(level));

                if (StageCamera_SetupStageBgLayer(level, STAGE_BG_SLOT_FAR_LO, FALSE)) {
                    sd->mapLayerDispCnt |= 0x800;
                }

                cam->stageBgTask = Tasks_Spawn(Task_StageFxBgScroll, 0, 0x1002U, 0U, NULL);

            } break;

            case ZONE_INDEX_6: {
                gParallaxBgMask = (1 << 3);
                gBgControlRegs[1]
                    = BGCNT_TXT512x512 | BGCNT_PRIORITY(0) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_FRONT) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
                gBgControlRegs[2]
                    = BGCNT_TXT512x512 | BGCNT_PRIORITY(1) | BGCNT_SCREENBASE(CAM_SCRNBLK_MAP_BACK) | BGCNT_16COLOR | BGCNT_CHARBASE(0);
                gBgFillTiles[0] = 0;
                gBgFillRects[0][0] = 0;
                gBgFillRects[0][1] = 0;
                gBgFillRects[0][2] = -1;
                gBgFillRects[0][3] = 0x20;
                gBgFillTiles[1] = 0;
                gBgFillRects[1][0] = 0;
                gBgFillRects[1][1] = 0;
                gBgFillRects[1][2] = -1;
                gBgFillRects[1][3] = 0x20;
                gBgFillTiles[2] = 0;
                gBgFillRects[2][0] = 0;
                gBgFillRects[2][1] = 0;
                gBgFillRects[2][2] = -1;
                gBgFillRects[2][3] = 0x20;
                gBgFillTiles[3] = 0;
                gBgFillRects[3][0] = 0;
                gBgFillRects[3][1] = 0;
                gBgFillRects[3][2] = -1;
                gBgFillRects[3][3] = 0x20;

                gStageBgLayers[STAGE_BG_SLOT_FAR_HI] = kCameraLayerTemplates[3];
                gStageBgLayers[STAGE_BG_SLOT_MAP_HI] = kCameraLayerTemplates[0];
                gStageBgLayers[STAGE_BG_SLOT_MAP_LO] = kCameraLayerTemplates[1];
                gStageBgLayers[STAGE_BG_SLOT_FAR_LO] = kCameraLayerTemplates[2];
                for (layer = 0; layer < 2; layer++) {
                    gStageBgLayers[layer + STAGE_BG_SLOT_MAP_HI].mapAssetId = TILEMAP_LEVEL_METATILES_0(level) + layer;
                    BgLayer_RenderTilemap(&gStageBgLayers[layer + STAGE_BG_SLOT_MAP_HI]);
                }

                ModStageFx_OnStageLoad(level, StageCamera_StageId(level));
                cam->stageBgTask = Tasks_Spawn(Task_StageFxBgScroll, 0, 0x1002U, 0U, NULL);

                if (StageCamera_SetupStageBgLayer(level, STAGE_BG_SLOT_FAR_LO, FALSE)) {
                    sd->mapLayerDispCnt |= 0x800;
                }

                StageCamera_SetupStageBgLayer(level, STAGE_BG_SLOT_FAR_HI, TRUE);
            } break;
        }
    }

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        TerrainCollision_SetLevel(level);
    } else {
        gTerrainActiveCollision = &kStageCollisionSinglePak;
    }

    cam->x = gStageData.spawnPosX - DISPLAY_CENTER_X;
    if (cam->x < 0) {
        cam->x = 0;
    }

    cam->y = gStageData.spawnPosY - (DISPLAY_CENTER_Y + 4);
    if (cam->y < 0) {
        cam->y = 0;
    }
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        u16 maxX, maxY;
        StageCamera_ResolveMaxCoords(level, &maxX, &maxY);
        cam->limitBottom = maxY;
        cam->maxX = maxX;
    } else {
        cam->limitBottom = ((DISPLAY_CENTER_Y + 4) << 4);
        cam->maxX = (DISPLAY_CENTER_X << 4);
    }
    cam->qMaxScrollSpeedX = Q(16);
    cam->maxScrollSpeedY = 0xC;
    cam->targetX = cam->x;
    cam->targetY = cam->y;
    cam->deadZoneX = 8;
    cam->easedSpriteOffsetY = 0xFFFC;
    ModStageFx_ApplyCameraDefaults();

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (gStageData.zone == ZONE_INDEX_EXTRA) {
            cam->updateTask = Tasks_Spawn(Camera_TaskExtraAutoScroll, 0U, 0x1000U, 0U, NULL);
        } else if ((gStageData.act == ACT_SLOT_BOSS) && (gStageData.zone == ZONE_INDEX_4 || gStageData.zone == ZONE_INDEX_5)
                   && (gStageData.zone != ZONE_INDEX_6)) {
            cam->updateTask = Tasks_Spawn(Camera_TaskFollowAlways, 0U, 0x1000U, 0U, NULL);
        } else {
            cam->updateTask = Tasks_Spawn(Camera_TaskFollowWhileAlive, 0U, 0x1000U, 0U, NULL);
        }
        if (gStageData.zone == ZONE_INDEX_EXTRA) {
            cam->mapDrawTask = Tasks_Spawn(Camera_TaskShowExtraMapLayer, 0U, 0x1001U, 0U, Camera_OnDestroy);
        } else if ((gStageData.act == ACT_SLOT_BOSS) && (gStageData.zone != ZONE_INDEX_6)) {
            cam->mapDrawTask = Tasks_Spawn(Camera_TaskShowBossMapLayer, 0U, 0x1001U, 0U, Camera_OnDestroy);
        } else {
            cam->mapDrawTask = Tasks_Spawn(Camera_TaskShowMapLayers, 0U, 0x1001U, 0U, Camera_OnDestroy);
        }
    } else {
        cam->updateTask = Tasks_Spawn(Camera_TaskFollowWhileAlive, 0U, 0x1000U, 0U, NULL);
        cam->mapDrawTask = Tasks_Spawn(Camera_TaskShowMapLayers, 0U, 0x1001U, 0U, Camera_OnDestroy);
    }

    Camera_UpdateStageBgTargetTiles();
    ModLoader_FireOnStageLoad((u16)level);
}

void Camera_UpdateStageBgTargetTiles(void)
{
    s32 i;
    u16 tilesX = (u16)((DISPLAY_WIDTH + TILE_WIDTH - 1) / TILE_WIDTH + 2);
    u16 tilesY = (u16)((DISPLAY_HEIGHT + TILE_WIDTH - 1) / TILE_WIDTH + 2);
    if (tilesX > EXTENDED_BG_MAP_TILES_W)
        tilesX = EXTENDED_BG_MAP_TILES_W;
    if (tilesY > EXTENDED_BG_MAP_TILES_H)
        tilesY = EXTENDED_BG_MAP_TILES_H;

    for (i = 0; i < STAGE_BG_SLOT_COUNT; i++) {
        if (gStageBgLayers[i].flags & BGLAYER_FLAG_STAGE_METATILES) {
            gStageBgLayers[i].viewTilesX = tilesX;
            gStageBgLayers[i].viewTilesY = tilesY;
            gStageBgLayers[i].lastScrollX = 32767;
            gStageBgLayers[i].lastScrollY = 32767;
        }
    }
}

void Camera_ResolveViewClamp(s32 minVal, s32 maxVal, s32 viewSpan, s32 levelMax, bool32 centerNarrow, bool32 preEase, s32 *outLo,
                             s32 *outHi)
{
    s32 effMax = (levelMax > 0 && maxVal > levelMax) ? levelMax : maxVal;
    s32 span = effMax - minVal;
    if (span >= viewSpan) {
        s32 hi = effMax - (preEase ? (viewSpan + 1) : viewSpan);
        if (hi < minVal) {
            hi = minVal;
        }
        *outLo = minVal;
        *outHi = hi;
    } else {
        s32 pos;
        if (centerNarrow) {
            s32 sum = minVal + effMax - viewSpan;
            pos = (sum >= 0) ? (sum / 2) : -(((-sum) + 1) / 2);
        } else {
            pos = effMax - viewSpan;
        }
        if (levelMax > 0) {
            s32 lvlHi = levelMax - viewSpan;
            if (lvlHi < 0) {
                lvlHi = 0;
            }
            if (pos > lvlHi) {
                pos = lvlHi;
            }
        }
        if (pos < 0) {
            pos = 0;
        }
        *outLo = pos;
        *outHi = pos;
    }
}

void Camera_FollowLocalPlayer(s16 skipDelta)
{
    if (ModStageFx_UpdateCamera(skipDelta)) {
        return;
    }
    s32 excessDown;
    s32 excessLeft;
    s32 excessUp;
    s32 excessRight;
    s32 unusedStep;
    s32 stepLeft;
    s32 stepUp;
    s32 stepRight;
    s32 stepDown;
    s32 levelMaxX = 0;
    s32 levelMaxY = 0;
    struct CameraState *cam = &gCameraState;
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    s32 newX = cam->x;
    s32 newY = cam->y;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        u16 maxX, maxY;
        StageCamera_ResolveMaxCoords(gStageData.mapId, &maxX, &maxY);
        levelMaxY = maxY;
        if (cam->limitBottom > levelMaxY) {
            cam->limitBottom = levelMaxY;
        }
        levelMaxX = maxX;
        if (cam->maxX > levelMaxX) {
            cam->maxX = levelMaxX;
        }
        if (cam->limitTop > levelMaxY) {
            cam->limitTop = 0;
        }
        if (cam->limitLeft > levelMaxX) {
            cam->limitLeft = 0;
        }
    }
    cam->dx = newX;
    cam->dy = newY;
    cam->lookOffsetX = (p->qLookShiftX >> 4);
    cam->lookOffsetY = (p->qLookShiftY >> 4);

    {
        s32 loCamX1, hiCamX1, loCamY1, hiCamY1;
        Camera_ResolveViewClamp(cam->limitLeft, cam->maxX, (s32)DISPLAY_WIDTH, levelMaxX, TRUE, TRUE, &loCamX1, &hiCamX1);
        Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, levelMaxY, FALSE, TRUE, &loCamY1, &hiCamY1);
        newX = CLAMP(newX, loCamX1, hiCamX1);
        newY = CLAMP(newY, loCamY1, hiCamY1);
    }

    /* What the camera follows: the controlled player, unless a mod set another target
     * (sa3.camera.follow / set_target). The easing below is the same either way. */
    s32 targetX = I(p->qWorldX);
    s32 targetY = I(p->qWorldY);
    s16 targetSpeedX = p->qSpeedAirX;
    bool32 pointTarget = ModCamera_GetTarget(&targetX, &targetY, &targetSpeedX);

    if (cam->followPauseFrames != 0) {
        cam->followPauseFrames--;
    } else {
        if (!(cam->targetLockFlags & 1)) {
            s16 qSpeedX = targetSpeedX;
            cam->targetX = targetX + cam->lookOffsetX - DISPLAY_CENTER_X;
            cam->qLookAheadSpeedX = (qSpeedX + (cam->qLookAheadSpeedX * 15)) >> 4;
            cam->targetX += (cam->qLookAheadSpeedX >> 5);
        }
        if (!(cam->targetLockFlags & 2)) {
            s32 easedOffsetY = cam->easedSpriteOffsetY;
            s32 goalOffsetY = p->spriteOffsetY - 4;
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                goalOffsetY = -goalOffsetY;
            }
            if (pointTarget) {
                goalOffsetY = 0; /* a fixed point has no sprite to centre on */
            }
            if (easedOffsetY != goalOffsetY) {
                if (easedOffsetY < goalOffsetY) {
                    easedOffsetY += 5;
                    if (easedOffsetY > goalOffsetY) {
                        easedOffsetY = goalOffsetY;
                    }
                } else {
                    easedOffsetY -= 5;
                    if (easedOffsetY < goalOffsetY) {
                        easedOffsetY = goalOffsetY;
                    }
                }
                cam->easedSpriteOffsetY = easedOffsetY;
            }
            cam->targetY = targetY + cam->lookOffsetY - DISPLAY_CENTER_Y + cam->targetBiasY + easedOffsetY;
        }

        if (cam->targetX - newX > cam->deadZoneX) {
            excessRight = cam->targetX - newX - cam->deadZoneX;
            stepRight = cam->qMaxScrollSpeedX >> 8;
            if (stepRight > excessRight) {
                stepRight = excessRight;
            }
            newX += stepRight;
        } else if ((cam->targetX - newX) < -cam->deadZoneX) {
            excessLeft = cam->targetX - newX + cam->deadZoneX;
            stepLeft = -I(cam->qMaxScrollSpeedX);
            if (stepLeft < excessLeft) {
                stepLeft = excessLeft;
            }
            newX += stepLeft;
        }
        {
            s32 loCamX, hiCamX;
            Camera_ResolveViewClamp(cam->limitLeft, cam->maxX, (s32)DISPLAY_WIDTH, levelMaxX, TRUE, FALSE, &loCamX, &hiCamX);
            newX = CLAMP(newX, loCamX, hiCamX);
        }

        if (cam->qMaxScrollSpeedX < Q(16)) {
            cam->qMaxScrollSpeedX += Q(0.125);
        }
        {
            const ModCharDef *cdef = ModChar_GetForPlayer(p);
            if ((p->moveState & MOVE_FLAG_IN_AIR) && (!(cdef != NULL && cdef->abilities.canClimb) || (p->identityBits.airActionPhase != 9))) {
                cam->deadZoneY += 4;
                cam->deadZoneY = MIN(cam->deadZoneY, 24);
            } else {
                cam->deadZoneY -= 4;
                cam->deadZoneY = MAX(cam->deadZoneY, 0);
            }
        }

        if ((cam->targetY - newY) > cam->deadZoneY) {
            excessDown = (cam->targetY - newY) - cam->deadZoneY;
            stepDown = cam->maxScrollSpeedY;
            if (stepDown > excessDown) {
                stepDown = excessDown;
            }
            newY += stepDown;
        } else if ((cam->targetY - newY) < -cam->deadZoneY) {
            excessUp = (cam->targetY - newY) + cam->deadZoneY;
            stepUp = -cam->maxScrollSpeedY;
            if (stepUp < excessUp) {
                stepUp = excessUp;
            }
            newY += stepUp;
        }

        {
            s32 loCamY, hiCamY;
            Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, levelMaxY, FALSE, FALSE, &loCamY, &hiCamY);
            newY = CLAMP(newY, loCamY, hiCamY);
        }
    }

    {
        s32 loCamX, hiCamX, loCamY, hiCamY;
        Camera_ResolveViewClamp(cam->limitLeft, cam->maxX, (s32)DISPLAY_WIDTH, levelMaxX, TRUE, FALSE, &loCamX, &hiCamX);
        Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, levelMaxY, FALSE, FALSE, &loCamY, &hiCamY);
        newX = CLAMP(newX, loCamX, hiCamX);
        newY = CLAMP(newY, loCamY, hiCamY);
    }

    newX += cam->rumbleOffsetX;
    newY += cam->shakeOffsetY;
    newX += cam->postClampOffsetX;
    newY += cam->postClampOffsetY;
    cam->x = newX;
    cam->y = newY;

    if (skipDelta == 0) {
        cam->dx -= newX;
        cam->dy -= newY;
    }
}

// TODO: Comparing Camera_FollowLocalPlayer and Camera_FollowLinkedPlayer() could lead to some cleaner code?
//       The latter was derived from the former.
//
// TODO: Gravity checks were removed here, so maybe just Single-Pak mode?
void Camera_FollowLinkedPlayer()
{
    if (ModStageFx_UpdateCameraMultiplayer()) {
        return;
    }
    s32 excessDown;
    s32 excessLeft;
    s32 excessUp;
    s32 excessRight;
    s32 unusedStep;
    s32 stepLeft;
    s32 stepUp;
    s32 stepRight;
    s32 stepDown;
    s32 unusedMaxX = 0;
    s32 unusedMaxY = 0;
    struct CameraState *cam = &gCameraState;
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    s32 newX = cam->x;
    s32 newY = cam->y;
    s32 effMaxLvlX = unusedMaxX;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        u16 maxX, maxY;
        StageCamera_ResolveMaxCoords(gStageData.mapId, &maxX, &maxY);
        unusedMaxX = maxX;
        unusedMaxY = maxY;
        effMaxLvlX = unusedMaxX;
    }
    if (!(cam->targetLockFlags & 1) && effMaxLvlX > 0 && effMaxLvlX < (s32)(0xA50 + DISPLAY_WIDTH)) {
        effMaxLvlX = 0xA50 + (s32)DISPLAY_WIDTH;
    }
    /* While the stage scrolls by itself the camera runs the whole loop, 0 up to 0xA50, whatever the view's width:
     * held to the GBA map's right edge (0xA50 + 240), a wider view stops short of the wrap point each lap. */
    s32 camMaxX = cam->maxX;
    if (!(cam->targetLockFlags & 1) && camMaxX < (s32)(0xA50 + DISPLAY_WIDTH)) {
        camMaxX = 0xA50 + (s32)DISPLAY_WIDTH;
    }

    cam->dx = newX;
    cam->dy = newY;
    cam->lookOffsetX = (p->qLookShiftX >> 4);
    cam->lookOffsetY = (p->qLookShiftY >> 4);

    {
        s32 loCamX1, hiCamX1, loCamY1, hiCamY1;
        Camera_ResolveViewClamp(cam->limitLeft, camMaxX, (s32)DISPLAY_WIDTH, effMaxLvlX, TRUE, TRUE, &loCamX1, &hiCamX1);
        Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, unusedMaxY, FALSE, TRUE, &loCamY1, &hiCamY1);
        if (gStageData.zone == ZONE_INDEX_EXTRA && (s32)DISPLAY_HEIGHT > 240) {
            loCamY1 = (240 - (s32)DISPLAY_HEIGHT) / 2;
            hiCamY1 = loCamY1;
        }
        newX = CLAMP(newX, loCamX1, hiCamX1);
        newY = CLAMP(newY, loCamY1, hiCamY1);
    }

    if (cam->followPauseFrames != 0) {
        cam->followPauseFrames--;
    } else {
        if (!(cam->targetLockFlags & 1)) {
            s32 wrapThresholdX;
            cam->targetX = (gStageData.timer * 4 % 0xA50u) & ~0x3;
            wrapThresholdX = ((gStageData.playerIndex * 4) + 4);
            if ((cam->targetX < wrapThresholdX) && (cam->wrapDeltaX == 0)) {
                cam->wrapDeltaX = -0xA50;
                cam->x = cam->targetX;
                newX = 0;
            } else {
                cam->wrapDeltaX = 0;
            }
        }
        if (!(cam->targetLockFlags & 2)) {
            s32 easedOffsetY = cam->easedSpriteOffsetY;
            s32 goalOffsetY = p->spriteOffsetY - 4;
            if (easedOffsetY != goalOffsetY) {
                if (easedOffsetY < goalOffsetY) {
                    easedOffsetY += 5;
                    if (easedOffsetY > goalOffsetY) {
                        easedOffsetY = goalOffsetY;
                    }
                } else {
                    easedOffsetY -= 5;
                    if (easedOffsetY < goalOffsetY) {
                        easedOffsetY = goalOffsetY;
                    }
                }
                cam->easedSpriteOffsetY = easedOffsetY;
            }
            cam->targetY = I(p->qWorldY) + cam->lookOffsetY - DISPLAY_CENTER_Y + cam->targetBiasY + easedOffsetY;
        }

        if (cam->targetX - cam->x > cam->deadZoneX) {
            excessRight = cam->targetX - cam->x - cam->deadZoneX;
            stepRight = cam->qMaxScrollSpeedX >> 8;
            if (stepRight > excessRight) {
                stepRight = excessRight;
            }
            newX += stepRight;
        } else if ((cam->targetX - cam->x) < -cam->deadZoneX) {
            excessLeft = cam->targetX - cam->x + cam->deadZoneX;
            stepLeft = -I(cam->qMaxScrollSpeedX);
            if (stepLeft < excessLeft) {
                stepLeft = excessLeft;
            }
            newX += stepLeft;
        }
        {
            s32 loCamX, hiCamX;
            Camera_ResolveViewClamp(cam->limitLeft, camMaxX, (s32)DISPLAY_WIDTH, effMaxLvlX, TRUE, FALSE, &loCamX, &hiCamX);
            newX = CLAMP(newX, loCamX, hiCamX);
        }

        if (cam->qMaxScrollSpeedX < Q(16)) {
            cam->qMaxScrollSpeedX += Q(0.125);
        }
        {
            const ModCharDef *cdef = ModChar_GetForPlayer(p);
            if ((p->moveState & MOVE_FLAG_IN_AIR) && (!(cdef != NULL && cdef->abilities.canClimb) || (p->identityBits.airActionPhase != 9))) {
                cam->deadZoneY += 4;
                cam->deadZoneY = MIN(cam->deadZoneY, 24);
            } else {
                cam->deadZoneY -= 4;
                cam->deadZoneY = MAX(cam->deadZoneY, 0);
            }
        }

        if ((cam->targetY - newY) > cam->deadZoneY) {
            excessDown = (cam->targetY - newY) - cam->deadZoneY;
            stepDown = cam->maxScrollSpeedY;
            if (stepDown > excessDown) {
                stepDown = excessDown;
            }
            newY += stepDown;
        } else if ((cam->targetY - newY) < -cam->deadZoneY) {
            excessUp = (cam->targetY - newY) + cam->deadZoneY;
            stepUp = -cam->maxScrollSpeedY;
            if (stepUp < excessUp) {
                stepUp = excessUp;
            }
            newY += stepUp;
        }

        {
            s32 loCamY, hiCamY;
            Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, unusedMaxY, FALSE, FALSE, &loCamY, &hiCamY);
            if (gStageData.zone == ZONE_INDEX_EXTRA && (s32)DISPLAY_HEIGHT > 240) {
                loCamY = (240 - (s32)DISPLAY_HEIGHT) / 2;
                hiCamY = loCamY;
            }
            newY = CLAMP(newY, loCamY, hiCamY);
        }
    }

    {
        s32 loCamX, hiCamX, loCamY, hiCamY;
        Camera_ResolveViewClamp(cam->limitLeft, camMaxX, (s32)DISPLAY_WIDTH, effMaxLvlX, TRUE, FALSE, &loCamX, &hiCamX);
        Camera_ResolveViewClamp(cam->limitTop, cam->limitBottom, (s32)DISPLAY_HEIGHT, unusedMaxY, FALSE, FALSE, &loCamY, &hiCamY);
        if (gStageData.zone == ZONE_INDEX_EXTRA && (s32)DISPLAY_HEIGHT > 240) {
            loCamY = (240 - (s32)DISPLAY_HEIGHT) / 2;
            hiCamY = loCamY;
        }
        newX = CLAMP(newX, loCamX, hiCamX);
        newY = CLAMP(newY, loCamY, hiCamY);
    }

    newX += cam->rumbleOffsetX;
    newY += cam->shakeOffsetY;
    newX += cam->postClampOffsetX;
    newY += cam->postClampOffsetY;
    cam->x = newX;
    cam->y = newY;
}

void Camera_DrawMapLayersAt(u32 x, u32 y)
{
    BgLayerState *bg = &gStageBgLayers[STAGE_BG_SLOT_MAP_HI];
    s32 rx = (s32)x;
    s32 ry = (s32)y;
    u32 sx = (rx < 0) ? 0u : (u32)rx;
    u32 sy = (ry < 0) ? 0u : (u32)ry;
    s16 offX = (rx < 0) ? (s16)rx : 0;
    s16 offY = (ry < 0) ? (s16)ry : 0;

    Background_SetSubZeroScrollOffset(STAGE_BG_SLOT_MAP_HI, offX, offY);
    gBgScrollShadow[STAGE_BG_SLOT_MAP_HI][0] = (s16)((sx & 7u) + offX);
    gBgScrollShadow[STAGE_BG_SLOT_MAP_HI][1] = (s16)((sy & 7u) + offY);
    bg->scrollX = sx;
    bg->scrollY = sy;
    BgLayer_RenderTilemap(bg);
    BgLayer_StreamAnimFrames(bg);

    bg++;
    Background_SetSubZeroScrollOffset(STAGE_BG_SLOT_MAP_LO, offX, offY);
    gBgScrollShadow[STAGE_BG_SLOT_MAP_LO][0] = (s16)((sx & 7u) + offX);
    gBgScrollShadow[STAGE_BG_SLOT_MAP_LO][1] = (s16)((sy & 7u) + offY);
    bg->scrollX = sx;
    bg->scrollY = sy;
    BgLayer_RenderTilemap(bg);
}

void StageBg_InitChaoPlayground(void)
{
    BgLayerState *bg0;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    bg0 = &gStageBgLayers[0];

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = BGCNT_SCREENBASE(29) | BGCNT_CHARBASE(3) | BGCNT_PRIORITY(2);

    bg0->tileGfx.dstAddr = BG_CHAR_ADDR(2);
    bg0->vramMap = BG_SCREEN_ADDR(28);
    DmaFill32(3, 0, BG_SCREEN_ADDR(28), 0x800);
    gStageBgLayers[0].mapAssetId = TILEMAP_CHAO_PLAYGROUND_LANG_0 + gStageData.language;
    gBgControlRegs[0] = BGCNT_SCREENBASE(28) | BGCNT_CHARBASE(2) | BGCNT_PRIORITY(0);
    BgLayer_RenderTilemap(&gStageBgLayers[0]);

    gStageData.mapLayerDispCnt |= 0x100;
}

void StageBg_SetupBonusCapsuleLayers(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(20);
    DmaFill32(3, 0, BG_SCREEN_ADDR(20), 0x800);
    gStageBgLayers[0].viewTilesX = BG_NATIVE_WIDTH / TILE_WIDTH;
    gStageBgLayers[0].viewTilesY = BG_NATIVE_HEIGHT / TILE_WIDTH;
    gBgControlRegs[0] = BGCNT_SCREENBASE(20) | BGCNT_CHARBASE(2) | BGCNT_PRIORITY(0);

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(18);
    gStageBgLayers[3].viewTilesX = 256 / TILE_WIDTH;
    gStageBgLayers[3].viewTilesY = 256 / TILE_WIDTH;
    gBgControlRegs[3] = BGCNT_SCREENBASE(18) | BGCNT_CHARBASE(3) | BGCNT_TXT256x256 | BGCNT_PRIORITY(3);
}

void StageBg_SetupBonusEnemiesLayers(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(20);
    DmaFill32(3, 0, BG_SCREEN_ADDR(20), 0x800);
    gStageBgLayers[0].viewTilesX = BG_NATIVE_WIDTH / TILE_WIDTH;
    gStageBgLayers[0].viewTilesY = 64 / TILE_WIDTH;
    gBgControlRegs[0] = BGCNT_SCREENBASE(20) | BGCNT_CHARBASE(2) | BGCNT_PRIORITY(0);

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(18);
    gStageBgLayers[3].viewTilesX = 256 / TILE_WIDTH;
    gStageBgLayers[3].viewTilesY = 256 / TILE_WIDTH;
    gBgControlRegs[3] = BGCNT_SCREENBASE(18) | BGCNT_CHARBASE(3) | BGCNT_TXT256x256 | BGCNT_PRIORITY(2);
}

void StageBg_InitBonusCapsule(void)
{
    u16 arr[6];
    memcpy(arr, &kStageBgBonusCapsuleInstructions, sizeof(arr));
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gStageBgLayers[0] = kCameraLayerTemplates[3];
    gStageBgLayers[0].mapAssetId = arr[gStageData.language];
    StageBg_SetupBonusCapsuleLayers();
    BgLayer_RenderTilemap(&gStageBgLayers[0]);
}

void StageBg_InitBonusEnemies(void)
{
    u16 arr[6];
    memcpy(arr, &kStageBgBonusEnemiesInstructions, sizeof(arr));
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gStageBgLayers[0] = kCameraLayerTemplates[3];
    gStageBgLayers[0].mapAssetId = arr[gStageData.language];
    StageBg_SetupBonusEnemiesLayers();
    BgLayer_RenderTilemap(&gStageBgLayers[0]);
}

void StageBg_InitHub(void)
{
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(28);
    gBgControlRegs[0] = 0x1C0A;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 32;
    gStageBgLayers[3].flags = 3;
    gBgControlRegs[3] = 0x1D0E;
}

void StageBg_InitZone1(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = 0x1D0E;
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(20);
    gStageBgLayers[0].viewTilesX = 64;
    gStageBgLayers[0].viewTilesY = 64;
    gBgControlRegs[0] = 0x940A;
}

void StageBg_TaskZone1Parallax(void)
{
    s32 unusedA;
    u32 unusedB;

    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = (gCameraState.y >> 9);
    gBgScrollShadow[0][0] = ((u32)(gCameraState.x << 21) >> 23);

    // TODO: Find out which is the expected behavior?
    gBgScrollShadow[0][1] = (gCameraState.y >= 0) ? (gCameraState.y >> 3) : 0;
    gBgScrollShadow[0][1] = gCameraState.y >> 3;

    if (gBgScrollShadow[0][1] < 0) {
        gBgScrollShadow[0][1] = 0;
    }
    if (gBgScrollShadow[0][1] > 0x160) {
        gBgScrollShadow[0][1] = 0x160;
    }

    StageBg_BuildZone1ParallaxLines();
}

void StageBg_BuildZone1ParallaxLines(void)
{
    s16 bgRow;
    s16 line;
    u16 *lineHofs;
    s8 bandSpeeds[0x20];
    s16 scrollY;
    u32 shimmerPhase = (u32)(gStageData.timer & 0x7F) >> 3;
    memcpy(bandSpeeds, kStageBgZone1BandSpeeds, sizeof(bandSpeeds));
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG3HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;
    scrollY = gBgScrollShadow[3][1];

    for (line = 0; line < BG_NATIVE_HEIGHT; line++) {
        bgRow = line + scrollY;
        {
            s32 spIdx = bgRow >> 3;
            if (spIdx < 0)
                spIdx = 0;
            if (spIdx >= (s32)ARRAY_COUNT(bandSpeeds))
                spIdx = (s32)ARRAY_COUNT(bandSpeeds) - 1;
            *lineHofs = (gCameraState.x >> (7 - bandSpeeds[spIdx])) & 0xFF;
        }
        if (bgRow > 0x90) {
            if (!(shimmerPhase & 1)) {
                *lineHofs += 1;
            }
            shimmerPhase = (shimmerPhase + 1) & 0xF;
        } else if (bgRow > 0x80) {
            if (!(shimmerPhase & 2)) {
                *lineHofs += 1;
            }
            shimmerPhase = (shimmerPhase + 1) & 0xF;
        }
        lineHofs++;
    }
}

void StageBg_InitZone2(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(26);
    gStageBgLayers[0].viewTilesX = 30;
    gStageBgLayers[0].viewTilesY = 20;
    gBgControlRegs[0] = 0x1A0E;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(28);
    gStageBgLayers[3].viewTilesX = 30;
    gStageBgLayers[3].viewTilesY = 20;
    gBgControlRegs[3] = 0x1C0A;
}

void StageBg_InitZone3(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(22);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 64;
    gBgControlRegs[3] = 0x960A;
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(28);
    gStageBgLayers[0].viewTilesX = 32;
    gStageBgLayers[0].viewTilesY = 64;
    gBgControlRegs[0] = 0x9C0E;
}

void StageBg_TaskZone3Parallax(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 3) & 0xFF;
    gBgScrollShadow[3][1] = (gCameraState.y >> 3) & 0x1FF;
    gBgScrollShadow[0][0] = (gCameraState.x >> 2) & 0xFF;
    gBgScrollShadow[0][1] = (gCameraState.y >> 2) & 0x1FF;

    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
        StageBg_BuildZone3WaveLines();
    }
}

void StageBg_BuildZone3WaveLines(void)
{
    u32 wrappedPhaseHi;
    u32 nextPhaseHi;
    u32 wavePhase;
    s16 line;
    u16 *lineHofs;

    wavePhase = (((gStageData.timer & 0xFF) >> 3) + (u16)gBgScrollShadow[3][1]) & 0xF;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG3HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;
    for (line = 0; line < BG_NATIVE_HEIGHT; line++) {
        *lineHofs = ((gCameraState.x >> 3) & 0xFF);
        *lineHofs = ((gCameraState.x >> 3) & 0xFF) + (SIN(wavePhase << 6) >> 13);
        nextPhaseHi = (wavePhase + 1);
        nextPhaseHi = (nextPhaseHi << 16);
        wrappedPhaseHi = 0xF0000;
        wrappedPhaseHi &= nextPhaseHi;
        wavePhase = wrappedPhaseHi >> 16;
        lineHofs++;
    }
}

void StageBg_InitZone4(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(28);
    gStageBgLayers[0].viewTilesX = 32;
    gStageBgLayers[0].viewTilesY = 32;
    gBgControlRegs[0] = BGCNT_SCREENBASE(28) | BGCNT_CHARBASE(3) | BGCNT_TXT256x256 | BGCNT_16COLOR | BGCNT_PRIORITY(2);

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(26);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 20;
    gBgControlRegs[3] = BGCNT_SCREENBASE(26) | BGCNT_CHARBASE(2) | BGCNT_TXT256x256 | BGCNT_16COLOR | BGCNT_PRIORITY(2);
}

void StageBg_TaskZone4Sway(void)
{
    s16 unusedA;
    s16 i;
    s32 *data;
    StageBgState *bgState;
    u16 unusedB;

    bgState = TASK_PAYLOAD(gRunningTask);
    if (bgState->data == NULL) {
        data = (s32 *)(bgState->data = EwramHeap_Acquire(STAGE_BG_SCRATCH_WORDS * sizeof(*bgState->data)));

        for (i = 0; i < STAGE_BG_SCRATCH_WORDS; i++) {
            data[i] = 0;
        }
    }
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    bgState->x = (bgState->x + 1) & 0xFF;
    bgState->y = (bgState->y + 1) & 0xFF;
    gBgScrollShadow[0][1] = (gBgScrollShadow[0][1] + 1) & 0xFF;
    StageBg_BuildZone4SwayLines();
}

void StageBg_BuildZone4SwayLines(void)
{
    s8 bandAmplitudes[0x20];
    s16 unusedA;
    s16 i;
    u16 unusedB;
    u16 *lineHofs;
    s16 scrollY;
    s16 bgRow;
    s32 swayAngle = gStageData.timer & 0x3FC;
    memcpy(&bandAmplitudes, &kStageBgZone4BandSway, 0x20);
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG0HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;
    scrollY = gBgScrollShadow[0][1];

    {
        s16 hblankLines = (!(gParallaxBgMask & (1 << 0))) ? (s16)DISPLAY_HEIGHT : BG_NATIVE_HEIGHT;
        for (i = 0; i < hblankLines; i++) {
            bgRow = scrollY + i;
            *lineHofs++ = ((SIN(swayAngle) * bandAmplitudes[(bgRow >> 3) & 0x1F]) >> 9);
        }
    }
}

void StageBg_InitZone5(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(20);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 64;
    gBgControlRegs[3] = 0x940A;

    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(28);
    gStageBgLayers[0].viewTilesX = 32;
    gStageBgLayers[0].viewTilesY = 64;
    gBgControlRegs[0] = 0x9C0E;
}

void StageBg_TaskZone5Parallax(void)
{
    gBgScrollShadow[0][0] = 8;
    gBgScrollShadow[0][1] = gCameraState.y - 800;
    gBgScrollShadow[0][1] = (gBgScrollShadow[0][1] >= 0) ? (gBgScrollShadow[0][1] >> 0x3) : 0;
    if (gBgScrollShadow[0][1] > 288) {
        gBgScrollShadow[0][1] = 288;
    }

    gBgScrollShadow[3][0] = 8;
    gBgScrollShadow[3][1] = gCameraState.y - 800;
    gBgScrollShadow[3][1] = (gBgScrollShadow[3][1] >= 0) ? (gBgScrollShadow[3][1] >> 0x3) : 0;
    if (gBgScrollShadow[3][1] > 288) {
        gBgScrollShadow[3][1] = 288;
    }

    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
        StageBg_BuildZone5WaveLines();
    }
}

void StageBg_BuildZone5WaveLines(void)
{
    s16 bgRow;
    s16 line;
    s16 *lineHofs;
    s16 scrollY;
    s32 timer = (gStageData.timer & 0x1FF) >> 1;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG0HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;
    scrollY = gBgScrollShadow[0][1];

    {
        s16 hblankLines = (!(gParallaxBgMask & (1 << 0))) ? (s16)DISPLAY_HEIGHT : BG_NATIVE_HEIGHT;
        for (line = 0; line < hblankLines; line++) {
            bgRow = (scrollY + line);
            if (bgRow > 112) {
                *lineHofs++ = 8;
            } else {
                s16 sinVal = SIN(((timer + (bgRow * 2)) * 4) & 0x3FF) >> 11;
                *lineHofs++ = sinVal + 8;
            }
        }
    }
}

void StageBg_InitZone5Boss(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(20);
    gStageBgLayers[3].viewTilesX = 64;
    gStageBgLayers[3].viewTilesY = 32;
    gBgControlRegs[3] = 0x540A;
}

void StageBg_ResetZone6Layers(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;

    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(26);
    gBgControlRegs[0] = 0x9A0E;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = 0x1D0A;
}

void StageBg_TaskZone6Parallax(void)
{
    s32 camY;

    gBgScrollShadow[0][0] = (gCameraState.x >> 3) & 0xFF;

    camY = gCameraState.y >> 4;
    if (camY > 0x60) {
        camY = 0x60;
    }

    gBgScrollShadow[0][1] = camY;
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = (gCameraState.y >> 6) & 0xFF;
    BgLayer_StreamAnimFrames(&gStageBgLayers[3]);

    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
        StageBg_BuildZone6DriftLines();
    }
}

void StageBg_BuildZone6DriftLines(void)
{
    s8 bandSpeeds[0x20];
    s16 line;
    u32 timer;
    s16 *lineHofs;
    s32 scrollY0;

    timer = (u32)(gStageData.timer << 0x15) >> 0x16;
    memcpy(&bandSpeeds, &kStageBgZone6BandSpeeds, sizeof(bandSpeeds));
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG3HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;

    // TODO: Fake-match
    for (line = 0, scrollY0 = gBgScrollShadow[3][1]; line < BG_NATIVE_HEIGHT; line++) {
        s16 scrollY = (((scrollY0 + line) << 16) >> 19);
        s32 spIdx = CLAMP(scrollY, 0, (s32)ARRAY_COUNT(bandSpeeds) - 1);
        *lineHofs = (timer * bandSpeeds[spIdx]) & 0xFF;
        lineHofs++;
    }
}

void StageBg_InitZone7(void)
{
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(22);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 64;
    gBgControlRegs[3] = 0x960A;

    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(28);
    gStageBgLayers[0].viewTilesX = 32;
    gStageBgLayers[0].viewTilesY = 64;
    gBgControlRegs[0] = 0x9C0E;
}

void StageBg_TaskZone7Act3LowerHalf(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = ((gCameraState.y >> 10) < 0x60) ? ((u32)gCameraState.y >> 9) : 0x60;
    gBgScrollShadow[3][1] += 256;

    gBgScrollShadow[0][0] = (gCameraState.x >> 5) & 0xFF;
    gBgScrollShadow[0][1] = ((gCameraState.y >> 10) < 0x60) ? (u32)gCameraState.y >> 9 : 0x60;
    gBgScrollShadow[0][1] = gBgScrollShadow[0][1] + 256;
    StageBg_ScrollZone7LowerHalf();
}

//
void StageBg_ScrollZone7LowerHalf(void)
{
    s8 bandModes[0x20];
    s16 line;
    s32 frameClock;
    s32 nearScrollY;
    s16 *lineHofs;
    s16 oldScrollY;

    frameClock = gStageData.timer & 0x7FF;
    memcpy(&bandModes, &kStageBgZone7BandModes, sizeof(bandModes));
    gBgScrollShadow[3][0] = (gCameraState.x >> 4) & 0xFF;
    gBgScrollShadow[3][1] = ((gCameraState.y >> 0xA) < 0x60) ? (u32)gCameraState.y >> 9 : 0x60;
    oldScrollY = gBgScrollShadow[3][1];
    gBgScrollShadow[3][1] += 256;

    gBgScrollShadow[0][0] = (gCameraState.x >> 3) & 0xFF;
    nearScrollY = gCameraState.y >> 9;
    if (nearScrollY > 0x60) {
        nearScrollY = 0x60;
    }
    gBgScrollShadow[0][1] = nearScrollY + 0x100;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG3HOFS;
    gHBlankDmaBytes = 2;
    lineHofs = gHBlankScrollFront;

    for (line = 0; line < BG_NATIVE_HEIGHT; line++) {
        s16 index = (oldScrollY + line);
        s8 val;
        index >>= 3;
        index = CLAMP(index, 0, (s32)ARRAY_COUNT(bandModes) - 1);
        val = bandModes[index];
        if (val == 0) {
            *lineHofs = 0;
        } else if (val == -1) {
            *lineHofs = (gCameraState.x >> 6) & 0xFF;
        } else {
            *lineHofs = (frameClock >> (4 - val)) & 0xFF;
        }

        lineHofs++;
    }
}

void StageBg_ScrollZone7UpperHalf(void)
{
    s16 *lineVofs;

    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = ((gCameraState.y >> 10) < 0x60) ? (u32)gCameraState.y >> 9 : 0x60;
    gBgScrollShadow[0][0] = (gCameraState.x >> 3) & 0xFF;
    gBgScrollShadow[0][1] = (gCameraState.y >> 3) & 0xFF;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG0VOFS;
    gHBlankDmaBytes = 2;
    lineVofs = gHBlankScrollFront;

    {
        s16 line = 0;
        u16 unwrappedVofs = gBgScrollShadow[0][1];
        s32 oldScroll = gBgScrollShadow[0][1];
        s32 wrappedVofs = (oldScroll - 0x100);
        {
            s16 hblankLines = (!(gParallaxBgMask & (1 << 0))) ? (s16)DISPLAY_HEIGHT : BG_NATIVE_HEIGHT;
            for (line = 0; line < hblankLines; line++) {
                s32 bgRow = oldScroll + line;

                if (bgRow >= 0x100) {
                    *lineVofs = wrappedVofs;
                } else {
                    *lineVofs = unwrappedVofs;
                }
                lineVofs++;
            }
        }
    }
}

void StageBg_InitNonaggression(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(27);
    gStageBgLayers[0].viewTilesX = 64;
    gStageBgLayers[0].viewTilesY = 32;
    gBgControlRegs[0] = 0x5B0C;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(1);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 32;
    gBgControlRegs[3] = 0x1D06;
    gStageData.mapLayerDispCnt = 0x1000;
}

void StageBg_InitSinglePak(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;

    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gStageBgLayers[3].viewTilesX = 32;
    gStageBgLayers[3].viewTilesY = 20;

    gBgControlRegs[3] = 0x1D0A;
}

void Camera_DestroyScrollTasks(void)
{
    if (gCameraState.updateTask != NULL) {
        Tasks_Kill(gCameraState.updateTask);
        gCameraState.updateTask = NULL;
    }

    if (gCameraState.mapDrawTask != NULL) {
        Tasks_Kill(gCameraState.mapDrawTask);
        gCameraState.mapDrawTask = NULL;
    }
}

void Camera_OnDestroy(struct TaskNode *t)
{
    s32 bgId;

    gCameraState.updateTask = NULL;
    gCameraState.mapDrawTask = NULL;

    for (bgId = 0; bgId < 4; bgId++) {
        gBgScrollShadow[bgId][0] = 0;
        gBgScrollShadow[bgId][1] = 0;
    }

    gCoreFlags &= ~4;

    ModStageFx_OnStageUnload();
    ModBosses_OnStageUnload();
    ModObjects_OnStageUnload();
    VideoConfig_SetInGameplayStage(FALSE);
}

void StageBg_OnDestroy(struct TaskNode *t)
{
    StageBgState *strc = TASK_PAYLOAD(t);

    if (strc->data != NULL) {
        EwramHeap_Release(strc->data);
    }
}

void StageBg_InitBg1Backdrop(void)
{
    gStageBgLayers[1].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[1].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[1] = 0x1D0E;
}

void StageBg_InitZone4Boss(void)
{
    gStageBgLayers[1].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[1].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[1] = 0x1D0E;
}

void StageBg_InitZone6(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(26);
    gBgControlRegs[0] = 0x9A0E;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = 0x1D0A;
}

void StageBg_InitZone7Boss(void)
{
    gStageBgLayers[0].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[0].vramMap = BG_SCREEN_ADDR(25);
    gStageBgLayers[0].viewTilesX = 512 / TILE_WIDTH;
    gStageBgLayers[0].viewTilesY = 512 / TILE_WIDTH;
    gBgControlRegs[0] = 0x990D;
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = 0x1D0A;
}

void StageBg_TaskBonusCapsuleStatic(void)
{
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
}

void StageBg_TaskBonusEnemiesParallax(void)
{
    gBgScrollShadow[3][0] = 0;

    if (gStageData.zone == 4) {
        gBgScrollShadow[3][1] = (gCameraState.y >> 3) + (gCameraState.y >> 4);
    } else {
        gBgScrollShadow[3][1] = 0;
    }
}

void StageBg_TaskSonicFactoryDrift(void)
{
    gBgScrollShadow[3][0] = ((u16)gBgScrollShadow[3][0] + 1) & 0xFF;
    gBgScrollShadow[3][1] = ((u16)gBgScrollShadow[3][1] - 1) & 0xFF;
}

void StageBg_TaskChaoPlaygroundStatic(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = -0x10;
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
}

void StageBg_TaskZone1HubParallax(void)
{
    s32 unusedValue;

    gBgScrollShadow[3][0] = (gCameraState.x >> 4) & 0xFF;
    gBgScrollShadow[3][1] = gCameraState.y >> 5;
    if (gBgScrollShadow[3][1] < 0) {
        gBgScrollShadow[3][1] = 0;
    }
    if (gBgScrollShadow[3][1] > 0x1F) {
        gBgScrollShadow[3][1] = 0x20;
    }
}

void StageBg_TaskZone2HubParallax(void)
{
    s32 unusedValue;

    gBgScrollShadow[3][0] = (gCameraState.x >> 4) & 0xFF;
    gBgScrollShadow[3][1] = gCameraState.y >> 5;
    if (gBgScrollShadow[3][1] < 0) {
        gBgScrollShadow[3][1] = 0;
    }
    if (gBgScrollShadow[3][1] > 0x1F) {
        gBgScrollShadow[3][1] = 0x20;
    }
}

void StageBg_TaskZone3HubParallax(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 2) & 0xFF;
    gBgScrollShadow[3][1] = gCameraState.y >> 5;
    if (gBgScrollShadow[3][1] < 0) {
        gBgScrollShadow[3][1] = 0;
    }
    if (gBgScrollShadow[3][1] > 0x2F) {
        gBgScrollShadow[3][1] = 0x30;
    }
}

void StageBg_TaskZone4HubParallax(void)
{
    s32 unusedValue;

    gBgScrollShadow[3][0] = (gCameraState.x >> 2) & 0xFF;
    gBgScrollShadow[3][1] = gCameraState.y >> 5;
    if (gBgScrollShadow[3][1] < 0) {
        gBgScrollShadow[3][1] = 0;
    }
    if (gBgScrollShadow[3][1] >= 0x30) {
        gBgScrollShadow[3][1] = 0x30;
    }
}

void StageBg_TaskZone5HubStatic(void)
{
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
}

void StageBg_TaskZone6HubParallax(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = 0;
}

void StageBg_TaskZone7HubParallax(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = 0;
}

void StageBg_ShowZone1NearLayer(void)
{
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gStageData.mapLayerDispCnt |= 0x100;
    StageBg_InitZone1();
    BgLayer_RenderTilemap(&gStageBgLayers[0]);
}

void StageBg_InitZone1Boss(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gStageBgLayers[1].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[1].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[1] = 0x1D0E;
}

void StageBg_TaskZone1BossParallax(void)
{
    gBgScrollShadow[1][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[1][1] = (gCameraState.y >> 9);
}

void StageBg_TaskZone2Parallax(void)
{
    gBgScrollShadow[3][0] = 0;
    gBgScrollShadow[3][1] = 0;
    gBgScrollShadow[0][0] = (gCameraState.x >> 3) & 0xFF;
    gBgScrollShadow[0][1] = 0;
}

void StageBg_ResetBg1Backdrop(void)
{
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gStageBgLayers[1].tileGfx.dstAddr = BG_CHAR_ADDR(3);
    gStageBgLayers[1].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[1] = 0x1D0E;
}

void StageBg_TaskZone4BossParallax(void)
{
    gBgScrollShadow[1][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[1][1] = (gCameraState.y >> 9);
}

void StageBg_TaskZone5BossFollow(void)
{
    s32 camX = gCameraState.x - Q(4.5);
    gBgScrollShadow[3][0] = (((u32)(camX) << 0x17) >> 0x17);
    gBgScrollShadow[3][1] = gCameraState.y & 0xFF;
}

void StageBg_TaskZone7Act1Regions(void)
{
    s32 beyondLastSplit;

    if (gCameraState.x > 0x527) {
        if (gCameraState.x > 0x28FB) {
            if (gCameraState.x > 0x301B) {
                if (gCameraState.x <= 0x3647) {
                    beyondLastSplit = 0;
                } else {
                    beyondLastSplit = 1;
                }
                if (beyondLastSplit != 0) {
                    goto block_6;
                }
                goto block_7;
            }
        block_6:
            StageBg_ScrollZone7LowerHalf();
            return;
        }
    block_7:
        StageBg_ScrollZone7UpperHalf();
        return;
    } else {
        goto block_6;
    }
}

void StageBg_TaskZone7Act2Regions(void)
{
    s32 beyondLastSplit;

    if (gCameraState.x > 0x88F) {
        if (gCameraState.x > 0x2237) {
            if (gCameraState.x > 0x3493) {
                if (gCameraState.x > 0x3EBF) {
                    if (gCameraState.x > 0x439F) {
                        if (gCameraState.x <= 0x505F) {
                            beyondLastSplit = 0;
                        } else {
                            beyondLastSplit = 1;
                        }
                        if (beyondLastSplit != 0) {
                            goto block_8;
                        }
                        goto block_9;
                    }
                    goto block_8;
                }
                goto block_9;
            }
        block_8:
            StageBg_ScrollZone7LowerHalf();
            return;
        }
    block_9:
        StageBg_ScrollZone7UpperHalf();
        return;
    } else {
        goto block_8;
    }
}

void StageBg_TaskZone7BossParallax(void)
{
    gBgScrollShadow[0][0] = gCameraState.x - 840;
    gBgScrollShadow[0][1] = gCameraState.y - 440;
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = (gCameraState.y >> 9);
}

void StageBg_InitAltarEmerald(void)
{
    gStageBgLayers[3].tileGfx.dstAddr = BG_CHAR_ADDR(2);
    gStageBgLayers[3].vramMap = BG_SCREEN_ADDR(29);
    gBgControlRegs[3] = 0x9D0A;
}

void StageBg_TaskAltarEmeraldStatic(void) { }

void StageBg_TaskNonaggressionStatic(void) { }

void StageBg_TaskSinglePakParallax(void)
{
    gBgScrollShadow[3][0] = (gCameraState.x >> 6) & 0xFF;
    gBgScrollShadow[3][1] = gCameraState.y >> 9;
}

void Camera_TaskFollowWhileAlive(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    if ((p->moveState & (MOVE_FLAG_KEEP_CAMERA_ON_DEATH | MOVE_FLAG_DEAD)) != MOVE_FLAG_DEAD) {
        Camera_FollowLocalPlayer(0);
    }
}

void Camera_TaskFollowAlways(void) { Camera_FollowLocalPlayer(0); }

void Camera_TaskExtraAutoScroll(void) { Camera_FollowLinkedPlayer(); }

void Camera_TaskShowMapLayers(void)
{
    gDisplayControl |= gStageData.mapLayerDispCnt;
    Camera_TaskDrawMapLayers();
    gRunningTask->entryFn = Camera_TaskDrawMapLayers;
}

void Camera_TaskDrawMapLayers(void) { Camera_DrawMapLayersAt(gCameraState.x, gCameraState.y); }

void Camera_DrawBossMapLayerAt(s32 camX, s32 camY)
{
    BgLayerState *mapLayer;
    u32 sx = (camX < 0) ? 0u : (u32)camX;
    u32 sy = (camY < 0) ? 0u : (u32)camY;
    s16 offX = (camX < 0) ? (s16)camX : 0;
    s16 offY = (camY < 0) ? (s16)camY : 0;

    mapLayer = &gStageBgLayers[1];
    Background_SetSubZeroScrollOffset(1, offX, offY);
    gBgScrollShadow[1][0] = (s16)((sx & 7u) + offX);
    gBgScrollShadow[1][1] = (s16)((sy & 7u) + offY);
    mapLayer->scrollX = sx;
    mapLayer->scrollY = sy;
    BgLayer_RenderTilemap(mapLayer);
}

void Camera_TaskShowBossMapLayer(void)
{
    gDisplayControl |= gStageData.mapLayerDispCnt;
    Camera_TaskDrawBossMapLayer();
    gRunningTask->entryFn = Camera_TaskDrawBossMapLayer;
}

void Camera_TaskDrawBossMapLayer(void) { Camera_DrawBossMapLayerAt(gCameraState.x, gCameraState.y); }

void Camera_DrawExtraMapLayerAt(s32 camX, s32 camY)
{
    BgLayerState *mapLayer;
    u32 sx = (camX < 0) ? 0u : (u32)camX;
    u32 sy = (camY < 0) ? 0u : (u32)camY;
    s16 offX = (camX < 0) ? (s16)camX : 0;
    s16 offY = (camY < 0) ? (s16)camY : 0;

    mapLayer = &gStageBgLayers[1];
    Background_SetSubZeroScrollOffset(1, offX, offY);
    gBgScrollShadow[1][0] = (s16)((sx & 7u) + offX);
    gBgScrollShadow[1][1] = (s16)((sy & 7u) + offY);
    mapLayer->scrollX = sx;
    mapLayer->scrollY = sy;
    BgLayer_RenderTilemap(mapLayer);
}

void Camera_TaskShowExtraMapLayer(void)
{
    gDisplayControl |= gStageData.mapLayerDispCnt;
    Camera_TaskDrawExtraMapLayer();
    gRunningTask->entryFn = Camera_TaskDrawExtraMapLayer;
}

void Camera_TaskDrawExtraMapLayer(void) { Camera_DrawExtraMapLayerAt(gCameraState.x, gCameraState.y); }
