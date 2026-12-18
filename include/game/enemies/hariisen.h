#ifndef INC_GAME_ENEMIES_HARIISEN_H
#define INC_GAME_ENEMIES_HARIISEN_H

#include "game/shared/stage/entity.h"
#include "game/badnik_common.h" // for BadnikHitContext

#define HARIISEN_VERT_NEEDLE_COUNT 2
#define HARIISEN_DIAG_NEEDLE_COUNT 4

typedef struct HariisenState {
    /* 0x00 */ EntityPlacement *mapEntity;
    /* 0x04 */ u8 id;
    /* 0x05 */ u8 entityXKey;
    /* 0x06 */ u16 region[2];
    /* 0x10 */ u16 stateTimer;
    /* 0x10 */ u16 flashState[2];
    /* 0x10 */ u16 vertNeedleProgress[HARIISEN_VERT_NEEDLE_COUNT];
    /* 0x14 */ u16 diagNeedleProgress[HARIISEN_DIAG_NEEDLE_COUNT];
    /* 0x1C */ PointS32 qSpawnPos;
    /* 0x24 */ PointS32 qPos;
    /* 0x2C */ PointS32 qVertNeedleOffsets[HARIISEN_VERT_NEEDLE_COUNT];
    /* 0x3C */ PointS32 qDiagNeedleOffsets[HARIISEN_DIAG_NEEDLE_COUNT];
    /* 0x5C */ SpriteInstanceHb2 s;
    /* 0x8C */ SpriteInstanceHb2 sprVertNeedle;
    /* 0xBC */ SpriteInstanceHb2 sprDiagNeedle;
} HariisenState; /* 0xEC */

typedef struct HariisenNeedles {
    /* 0x00 */ u8 vertNeedleActive[HARIISEN_VERT_NEEDLE_COUNT];
    /* 0x00 */ u8 diagNeedleActive[HARIISEN_DIAG_NEEDLE_COUNT];
    /* 0x06 */ u16 region[2];
    /* 0x10 */ u16 pad0A;
    /* 0x10 */ s32 vertNeedleProgress[HARIISEN_VERT_NEEDLE_COUNT];
    /* 0x14 */ s32 diagNeedleProgress[HARIISEN_DIAG_NEEDLE_COUNT];
    /* 0x24 */ PointS32 qPos;
    /* 0x2C */ PointS32 qVertNeedleOffsets[HARIISEN_VERT_NEEDLE_COUNT];
    /* 0x3C */ PointS32 qDiagNeedleOffsets[HARIISEN_DIAG_NEEDLE_COUNT];
    /* 0x5C */ SpriteInstanceHb2 s;
    /* 0x8C */ SpriteInstanceHb2 sprDiagNeedle;
} HariisenNeedles; /* 0xBC */

typedef struct HariisenNeedleLaunch {
    PointS32 qPos;
    PointS16 region;
    u16 *needleProgress[2];
} HariisenNeedleLaunch;

void Hariisen_TaskIdle();
void Hariisen_InitSprites(HariisenState *enemy);
void Hariisen_TaskInflate(void);
void Hariisen_TaskRegrowNeedles(void);
bool32 Hariisen_IsPlayerNearby(HariisenState *enemy);
bool32 Hariisen_UpdateFlashPalette(HariisenState *enemy);
bool32 Hariisen_CheckNeedleContact(HariisenState *enemy);
void HariisenNeedle_InitSprites(HariisenNeedles *enemy);
AnimStepResult Hariisen_UpdateNeedleSprites(HariisenState *enemy);
void Hariisen_TaskShoot(void);
AnimStepResult Hariisen_UpdateBodySprite(HariisenState *enemy);
void Hariisen_OnDestroy(TaskNode *);
bool32 Hariisen_ExtendNeedles(HariisenState *enemy, u8 inflating);
bool32 HariisenNeedle_MoveOutward(HariisenNeedles *proj);
bool32 Hariisen_CheckDefeatOrDespawn(HariisenState *enemy);
bool32 Hariisen_CheckPlayerContact(HariisenState *enemy, BadnikHitContext *hitCtx);
void HariisenNeedle_Create(HariisenNeedleLaunch launch);

void HariisenNeedle_TaskFly(void);
void HariisenNeedle_OnDestroy(struct TaskNode *t);

extern const TileLoadEntryAnimFirst kHariisenSprites[5];
/* read from extracted/assets at start (palette_store.c) */
extern u16 kHariisenPalette[16];
extern u16 kHariisenFlashPalette[16];
extern const u16 kHariisenVertNeedleAngles[2];
extern const u16 kHariisenDiagNeedleAngles[4];
extern const u8 kHariisenFlashIntervals[12];

#endif // INC_GAME_ENEMIES_HARIISEN_H
