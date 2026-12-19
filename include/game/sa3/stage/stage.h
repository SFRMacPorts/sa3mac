#ifndef INC_GAME_SA3_STAGE_STAGE_H
#define INC_GAME_SA3_STAGE_STAGE_H

#include "global.h" // for BIT_MASK_OF()
#include "game/shared/stage/player.h" // for PlayerActor type
#include "game/player_controls.h"

// CMS: "CheeseFollower Move State"
#define CHEESE_MOVE_MIRRORED BIT_MASK_OF(0)
#define CMS_ATTACKING        BIT_MASK_OF(1)
#define CMS_FOLLOWING        BIT_MASK_OF(2)
#define CHEESE_MOVE_HIDDEN   BIT_MASK_OF(3)
// Initialized in Cheese_SpawnForCream()
typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s32 qTargetX;
    /* 0x0C */ s32 qTargetY;
    /* 0x10 */ s16 spriteOffsetX;
    /* 0x12 */ s16 spriteOffsetY;
    /* 0x14 */ s16 qMoveSpeed;
    /* 0x16 */ u16 moveState; // see CMS values above!
    /* 0x18 */ u8 action;
    /* 0x19 */ u8 animIndex;
    /* 0x1A */ u8 stateTimer;
    /* 0x1B */ u8 orbitPhase;
    /* 0x1C */ u8 holderFacingLeft;
    /* 0x1D */ u8 holderRotation;
    /* 0x1E */ u8 pad1E[0x2];
    /* 0x20 */ SpriteInstanceHb2 s;
    /* 0x50 */ PlayerActor *player;
    /* 0x54 */ PlayerActor *lenderPlayer;
} CheeseFollower; /* size: 0x58 */

// NOTE: If you want to change this value to something greater than 8,
//       make sure that Entities like ButtonPlatform retrieve the Timer ID
//       through the whole byte, not by the first set bit in me->d.uData[4].
#define STAGE_TIMER_SLOTS 8

// TODO: u16 might not be enough for custom stages?
//       The data would naturally have to be output by a map editor
//       to make use of a bigger-than-u16 range.
// See remarks at player.c::Water_ContainsPoint() function.
typedef struct WaterBox {
    u16 leftEdge, topEdge;
    u16 maxX, bottomEdge;
} WaterBox;

// The various PaletteColor Setting modes selectable in the Title Screen via pressing the R-Button repeatedly.
// Used by StageSession.colorSetting
typedef enum {
    COLOR_MODE_GBA = 0,
    COLOR_MODE_GBA_SP = 1,
    COLOR_MODE_GB_PLAYER = 2,
} StageColorMode;

/*                0x030008A0                */
typedef struct {
    /* 0x00 */ u8 language; // @NOTE: language and difficulty referenced as single u16 before; union?
    /* 0x01 */ u8 difficulty;
    /* 0x02 */ u8 disableTimeLimit;
    /* 0x03 */ u8 playMode; // (0x0: normal, 0x1: Demo, 0x2: ???, 0x3: Time Attack,
                            // x7: multiplayer?)
    /* 0x04 */ u8 stageState;
    /* 0x05 */ u8 vsOutcomes; // This appears to be flag with layout 0b01010101 (see IA goal_ring)
    /* 0x06 */ u8 playerIndex; // Index of the controlled PlayerActor in gPlayers[] | 0x2B
    /* 0x07 */ u8 openingSkippable;
    /* 0x08 */ u8 paletteMode; // TODO: Use enum type with -fshort-enums ?
    /* 0x09 */ u8 zone; // Currently visited ZONE_LOOP_VAR
    /* 0x0A */ u8 act; // Currently visited ACT_LOOP_VAR
    /* 0x0B */ u8 warpId; // Map entrance number index
    /* 0x0C */ u8 nextWarpId;
    /* 0x0D */ u8 specialStageFromMenu;
    /* 0x0E */ u16 mapId; // Map player's currently on
    /* 0x10 */ u16 mapLayerDispCnt; // seems to be a REG_DISPCNT copy?

    /* 0x12 */ u16 nextMapIndex; // Map targeted by teleport (apparently only works with
                                 // level warps?)

    /* 0x14 */ PadBindings padLayout;

    /* 0x1C */ u32 timer;

    /* 0x20 */ u8 hadTimeOver;
    /* 0x21 */ u8 lastCheckpointId;
    /* 0x22 */ u8 pad22[2];
    /* 0x24 */ u32 checkpointTime;

    // Coordinates for start-position and
    // respawn after losing a life
    /* 0x28 */ u16 spawnPosX;
    /* 0x2A */ u16 spawnPosY;

    /* Timers
        The indices for the arrays (which are the bit number for each EnableBits value)
        are retrieved by finding the first bit set in me->d.uData[4].
    */
    /* 0x2C */ u8 platformSlotMask;
    /* 0x2D */ u8 springSlotMask;
    /* 0x2E */ u16 platformCountdowns[STAGE_TIMER_SLOTS];
    /* 0x3E */ u16 springCountdowns[STAGE_TIMER_SLOTS]; // TODO: Check name accuracy
    /* 0x4E */ s16 wheelRaiseLevels[STAGE_TIMER_SLOTS];
    /* 0x5E */ s16 wheelPlatformLevels[STAGE_TIMER_SLOTS];
    /* 0x6E */ s16 wheelDrainSpeeds[STAGE_TIMER_SLOTS];
    /* 0x80 */ WaterBox *waterBoxes; // Pointer to rects containing WaterEffectState in the current stage
    /* 0x84 */ u8 waterBoxCount;
    /* 0x85 */ u8 hudHidden;
    /* 0x86 */ u8 specialKeyVariant;
    /* 0x87 */ u8 actSpKeyTaken; // SP-key-flag of current act | 0x87
    /* 0x88 */ struct TaskNode *bossTask;
    /* 0x8C */ u16 bonusCapsuleScore;
    /* 0x8E */ u8 vsRivalIndex;
    /* 0x8F */ u8 itemBoxClaimed;
    /* 0x90 */ struct TaskNode *taskStageController;
    /* 0x94 */ struct TaskNode *entitiesTask;
    /* 0x98 */ struct TaskNode *cheeseTask; // -> CheeseFollower *, set to NULL in TaskCleanupFn | SinglePakChaoData * in "Scramble for Chao" Singlepak mode!
    /* 0x9C */ struct TaskNode *afterImageTask; // -> AfterImageTrail *
    /* 0xA0 */ struct TaskNode *taskPauseMenu;
    /* 0xA4 */ struct TaskNode *taskStageUi;
    /* 0xA8 */ struct TaskNode *taskVsMosaic; // -> VsMosaicEffect *
    /* 0xAC */ u16 ringCount;
    /* 0xAE */ u16 stageClock; // Timer that constantly increases in a level
    /* 0xB0 */ u16 stageStatusBits;
    /* 0xB2 */ u16 reservedB2;
    /* 0xB4 */ u8 lives;
    /* 0xB5 */ u8 ringCollectFxCount;
    /* 0xB6 */ u8 coopSyncCounter;
    /* 0xB7 */ u8 coopRegroupState;
    /* 0xB8 */ u8 vsWinningTeam;
    /* 0xB9 */ u8 pauseOwnerMask;
    /* 0xBA */ u8 extraZoneIntroShown;
    /* 0xBB */ u8 ringSyncCooldown;
    /* 0xBC */ u8 introObjFlags; // bitfield
    /* 0xBD */ u8 arenaRecheckPending;
    /* 0xBE */ u8 bonusGamesPlayed[7];
    /* 0xC5 */ u8 creditsAsLinkGuest;
} StageSession; /* size: 0xD0 at max, but unclear at this point */

extern StageSession gStageData;

typedef struct AfterImageTrail {
    /* 0x00 */ SpriteAffineParams tf;
    /* 0x0C */ SpriteInstanceHb2 s;
    /* 0x3C */ u8 historyLag;
} AfterImageTrail;

typedef struct VsMosaicEffect {
    /* 0x00 */ u16 framesLeft;
    /* 0x02 */ u8 mosaicLevel;
    /* 0x03 */ u8 itemCode;
} VsMosaicEffect;

typedef enum {
    ACT_KIND_ACT1 = 0x01,
    ACT_KIND_ACT2 = 0x02,
    ACT_KIND_ACT3 = 0x04,
    ACT_KIND_BOSS = 0x08,
    ACT_KIND_CAPSULE_GAME = 0x10,
    ACT_KIND_ENEMY_GAME = 0x20,
    ACT_TYPE_SPECIAL_STAGE = 0x40,
    ACT_TYPE_UNUSED_80 = 0x80,
} StageActKind;

#define STAGE_STATE_INTRO      1 // title card / start sequence; players wait
#define STAGE_STATE_WAIT_START 2 // intro over, waiting for link partners / bonus countdown
#define STAGE_STATE_PLAYING    3 // normal play; level clock runs, START pauses
#define STAGE_STATE_FROZEN     4 // play suspended by an event (Omochao, Chao, special spring)
#define STAGE_STATE_FINISHED   5 // goal reached / VS time up; clock stopped, players on autopilot
#define STAGE_STATE_RESULTS    6 // results tally / stage outro
#define STAGE_STATE_GAME_OVER  7 // game over sequence
#define STAGE_STATE_WARPING    8 // leaving the stage through a ring / UFO / warp
#define STAGE_STATE_CUTSCENE   9 // scripted scene; joypad ignored
#define INTRO_OBJ_TRANSLUCENT  0x1 // introObjFlags: draw players/Cheese/checkpoints semi-transparent
#define INTRO_OBJ_HIDDEN       0x2 // introObjFlags: do not draw players/Cheese/checkpoints
#define BONUS_PLAYED_CAPSULE   0x1 // bonusGamesPlayed[zone]: capsule bonus game entered
#define BONUS_PLAYED_ENEMIES   0x2 // bonusGamesPlayed[zone]: enemies bonus game entered
#define VS_WINNER_TEAM_P1      0 // vsWinningTeam: players 1 and 3 won
#define VS_WINNER_TEAM_P2      1 // vsWinningTeam: players 2 and 4 won
#define VS_WINNER_DRAW         2 // vsWinningTeam: draw

#endif // INC_GAME_SA3_STAGE_STAGE_H
