#ifndef INC_GAME_SHARED_STAGE_PLAYER_H
#define INC_GAME_SHARED_STAGE_PLAYER_H

#include "sprite.h"
#include "game/shared/stage/camera.h" // CameraPosInt
#include "game/shared/stage/entity.h" // EntitySpawnRef
#include "constants/character_states.h"

typedef enum {
    CHARACTER_SONIC, // 0
    CHARACTER_CREAM, // 1
    CHARACTER_TAILS, // 2
    CHARACTER_KNUCKLES, // 3
    CHARACTER_AMY, // 4
    CHARACTER_TOTAL, // 5
    CHARACTER_VOID = 0xFF,
} PlayableCharacterId;

#define SOLO_TEAM_SIZE    2
#define MULTI_ROSTER_SIZE 4
#define LEAD_PLAYER_ALIVE (!(PLAYER_FROM_SLOT_A(PLAYER_SLOT_A)->moveState & MOVE_FLAG_DEAD))

#define PLAYER_NAME_CAPACITY 6

#define PLAYER_LAYER_ID_FRONT 0
#define PLAYER_LAYER_ID_BACK  1

// Declared beforehand because it's used inside PlayerActor struct
struct PlayerActor;
typedef struct PlayerActor PlayerActor;
typedef void (*PlayerStateFn)(PlayerActor *p);

#define PLAYER_BUFF_NONE              0x00
#define PLAYER_BUFF_SHIELD_BASIC      0x01
#define PLAYER_BUFF_STAR              0x02
#define PLAYER_BUFF_SPEED_SHOES       0x04
#define PLAYER_BUFF_SHIELD_MAGNET     0x08
#define PLAYER_BUFF_SLOWED_MP         0x10
#define PLAYER_ITEM_EFFECT__UNUSED_20 0x20
#define PLAYER_BUFF_CONFUSED          0x40
#define PLAYER_BUFF_WARP              0x80 // The name doesn't seem right...

#define PLAYER_HAS_SHIELD(p) ((p)->itemEffect & (PLAYER_BUFF_SHIELD_MAGNET | PLAYER_BUFF_SHIELD_BASIC))

// Confusion
#define PLAYER_ITEM_EFFECT__UNUSED_40 0x40

// Teleport in SA2... Grinding in SA1?
#define PLAYER_ITEM_EFFECT__UNUSED_80 0x80

#define PLAYER_PLANE_FRONT               0x00
#define PLAYER_PLANE_BACK                0x01
#define PLAYER_PLANE_MASK                0x01
#define PLAYER_LAYER_SKIP_PASSABLE_TILES 0x80

#define PLAYER_SLOT_A 0
#define PLAYER_SLOT_B 1
#define PLAYER_SLOT_C 2
#define PLAYER_SLOT_D 3

// TODO: Rename -> PLAYER_V0 and PLAYER
#define PLAYER_FROM_SLOT_A(index) ((index == PLAYER_SLOT_A) ? &gPlayers[gStageData.playerIndex] : &gPlayers[p->identityBits.partnerIndex])
#define PLAYER_FROM_SLOT_B(index) ((index != PLAYER_SLOT_A) ? &gPlayers[p->identityBits.partnerIndex] : &gPlayers[gStageData.playerIndex])

typedef enum {
    PAS_RESET = -1, // TODO: Better name?
    PAS_IDLE,
    PAS_LOOK_UP,
    PAS_LOOK_DOWN,
    PAS_PUSH = 33, // TODO: remove '='
    PAS_EDGE_FORWARD,
    PAS_EDGE_BACKWARD,
    PAS_ICE_SKATE = 136,
    PAS_SHARED_OMOCHAO_PICK_PICK_UP = 163, // TODO: remove '='
    PAS_SHARED_OMOCHAO_PICK_SQUAT,
    PAS_SHARED_TOTAL,

    PAS_SONIC_SOMERSAULT = PAS_SHARED_TOTAL,

    PAS_SUPER_SONIC_MOVE_0 = 270, // TODO: remove '='
    PAS_SUPER_SONIC_MOVE_1,
    PAS_SUPER_SONIC_MOVE_2,
    PAS_SUPER_SONIC_MOVE_3,
    PAS_SUPER_SONIC_DASH_RIGHT,
    PAS_SUPER_SONIC_DASH_LEFT,
    PAS_SUPER_SONIC_DASH_UP,
    PAS_SUPER_SONIC_DASH_DOWN,
    PAS_SUPER_SONIC_DASH_UP_RIGHT,
    PAS_SUPER_SONIC_DASH_DOWN_RIGHT,
    PAS_SUPER_SONIC_DASH_UP_LEFT,
    PAS_SUPER_SONIC_DASH_DOWN_LEFT,
    PAS_SUPER_SONIC_DASH_END_RIGHT,
    PAS_SUPER_SONIC_DASH_END_LEFT,
    PAS_SUPER_SONIC_DASH_END_UP,
    PAS_SUPER_SONIC_DASH_END_DOWN,
    PAS_SUPER_SONIC_DASH_END_UP_RIGHT,
    PAS_SUPER_SONIC_DASH_END_DOWN_RIGHT,
    PAS_SUPER_SONIC_DASH_END_UP_LEFT,
    PAS_SUPER_SONIC_DASH_END_DOWN_LEFT,
    PAS_SUPER_SONIC_TAG_ACTION_0,
    PAS_SUPER_SONIC_TAG_ACTION_1,
    PAS_SUPER_SONIC_PARALYSED,
    PAS_SUPER_SONIC_TRANSFORMATION_0,
    PAS_SUPER_SONIC_TRANSFORMATION_1,
    PAS_SUPER_SONIC_TRANSFORMATION_2,
    PAS_SUPER_SONIC_TRANSFORMATION_3,
    PAS_SUPER_SONIC_TRANSFORMATION_4,
    PAS_SUPER_SONIC_TRANSFORMATION_5,
    PAS_SUPER_SONIC_TRANSFORMATION_6,
    PAS_NEO_EGGMOBILE_A,
    PAS_NEO_EGGMOBILE_B,
    PAS_NEO_EGGMOBILE_C,
    PAS_NEO_EGGMOBILE_D,
    PAS_NEO_EGGMOBILE_E,
    PAS_NEO_EGGMOBILE_F,
    PAS_NEO_EGGMOBILE_G,
    PAS_NEO_EGGMOBILE_H,

    PAS_TOTAL
} PlayerAnimStateId;

PACKED_UNION(PlayerStateWord, {
    u16 halfword;

    // TODO: This is from old documentation.
    //       Double-check these!
    struct {
        u8 lowNibble : 4;
        u8 midBits : 3; // TODO: name
        u8 topBitOfByte : 1;
        s8 upperByte : 8;
    } parts;
});

// SA3
//
// Pointed to by PlayerActor::bodyDraw and PlayerActor::limbsDraw
typedef struct {
    /* 0x00 */ SpriteAffineParams tf;
    /* 0x0C */ SpriteInstanceHb2 s;
} PlayerDrawBlock; /* size: 0xF0 ? */

typedef struct PlayerTaskData {
    u32 reserved0;
    s16 playerId;
} PlayerTaskData;

// TODO: Could these be the character flags in SA3?
/*
 * On 64-bit targets, keep union members explicitly padded so pointers
 * (PlayerExtraBossEggmobileTiles::tiles, PlayerExtraBossEggmobileSprite::s) do not overlap scalar fields
 * (PlayerExtraBossEggmobileSprite::reserved08/lastAnimState, PlayerExtraBossEggmobile::isAttacking).
 */
typedef struct PlayerExtraBossSuperSonic {
    s16 chargeFrames;
    s16 tagPowerFrames;
    u8 dashDir;
    u8 tagRecoilFrames;
    u8 dashFrame;
    u8 outOfLives;
    u8 *padTiles;
    s16 paralysisTimer;
    u8 reserved0A;
    u8 bufferedTrick;
    s16 boostEngageDelay;
} PlayerExtraBossSuperSonic;
typedef struct PlayerExtraBossEggmobile {
    s16 paralysisTimer;
    u8 mashStep;
    u8 reserved03;
    u8 reserved04;
    u8 reserved05;
    u8 reserved06;
    u8 reserved07;
    u8 *padTiles;
    u8 isAttacking;
    u8 reserved09;
    u8 reserved0A;
    u8 reserved0B;
    s16 reserved0C;
} PlayerExtraBossEggmobile;
typedef struct PlayerExtraBossEggmobileTiles {
    s16 reserved00;
    u8 reserved02;
    u8 reserved03;
    u8 pad4[4];
    u8 *tiles;
    u8 reserved08;
    u8 reserved09;
    u8 reserved0A;
    u8 reserved0B;
    s16 reserved0C;
} PlayerExtraBossEggmobileTiles;
typedef struct PlayerExtraBossEggmobileSprite {
    u8 reserved00[0x4];
    u8 pad4[4];
    u8 *tiles_alias;
    u16 reserved08;
    s16 lastAnimState;
    u16 padC;
    SpriteInstance s;
} PlayerExtraBossEggmobileSprite;
typedef union PlayerExtraBossState {
    PlayerExtraBossSuperSonic superSonic;
    PlayerExtraBossEggmobile eggmobile;
    PlayerExtraBossEggmobileTiles eggmobileTiles;
    PlayerExtraBossEggmobileSprite eggmobileSprite;
} PlayerExtraBossState;

/* The collision box of a player (Step 3C2; CHARACTER_LUA_PLAN Step 3C2 item 4). The box in force is
 * PlayerActor.spriteOffsetX/Y (half sizes); this says what it is: the shape the current move asked for, whether
 * a pose's own box overrides it, and a box waiting for room. Shapes are indices into the player's
 * character's ModCharDef.shapes (-1: a plain size, no shape). */
typedef struct PlayerBox {
    s32 moveShape;  /* the shape the move set (-1: a plain size moveW x moveH) */
    s32 shape;      /* the shape of the box in force (-1: a plain size) */
    u8 from;        /* PlayerBoxFrom (mod_characters.h) of the box in force */
    bool8 waiting;  /* a box asked for does not fit yet: wait* */
    u16 moveW, moveH; /* the move's box, whole pixels */
    s32 waitShape;
    u8 waitFrom;
    u8 waitAnchor;
    u8 unused;
    u16 waitW, waitH;
    /* the move (ModPlayerState_ActiveName) that asked for the move's box through Lua (player:set_collision);
     * NULL when a game move set it. When the player leaves that move, the standing shape comes back. */
    const char *setIn;
} PlayerBox;

struct PlayerActor {
    // Code (Character Movement) to be executed
    PlayerStateFn stateFn; // 0x00

    /* v4-values:
        0x00000001: Facing left
        0x00000004: In Air
        0x00000006: Jumping (-> 0x7 = Jumping & face left)
    */
    /* 0x04 */ u32 moveState;
    /* 0x08 */ u32 moveStateSnapshot; // TODO: More specific name!

    u32 teamAbilities; // Bitfield

    /* 0x10 */ s32 qWorldX;
    /* 0x14 */ s32 qWorldY;

    // Speed values.
    // Horizontal Speed has 2 values [Air/Ground]
    // (used for speeding up after hitting the ground)
    // Vertical speed only has one
    // (Since no acceleration happens after touching the ground or a platform)
    s16 qSpeedAirX; // 0x18
    s16 qSpeedAirY; // 0x1A
    s16 qSpeedGround; // 0x1C

    u16 heldKeys; // 0x1E
    u16 newKeys; // 0x20
    u16 ignoredKeyInput;

    /* The collision box in force: its half width and half height in pixels (Step 3C2: 16 bits, sides up to
     * 1024 px). Set only through the box functions of player.c (Player_SetShape ...); see `box`. */
    s16 spriteOffsetX;
    s16 spriteOffsetY;
    /* 0x26 */ u8 rotation; // rotation? - old comment: maybe a bitfield (upper 2 bits is 1 value)
    /* 0x27 */ u8 layer;

    struct {
        u8 sensorRotationA;
        u8 sensorRotationB;
        /* 0x2A */ u16 character;    // CHARACTER_SONIC..CHARACTER_AMY or the Lua roster id (0..65534; LIMITS_PLAN.md Kind D)
        /*      */ u8 playerIndex : 4; // NOTE: Basically only set in Character Select and then completely unused. SA3 uses
                                       // gStageData.playerIndex instead everywhere.

        u8 partnerIndex : 2; // Index of the partner in gPlayers[] | 0x2B
        u8 inputSource : 3;
        u8 reserved2BBit5 : 1;
        u8 forceAnimRestart : 1;
        u8 boostEngaged : 1;

        u8 reserved2CBit0 : 1; // 0x2C
        u8 slideZoneContact : 1; // 0x2C
        u8 launchedIntoAir : 1;
        u8 reserved2CBit3 : 1;
        u8 reserved2CBit4 : 1;
        u8 reserved2CBit5 : 1;
        u8 hideLimbsOnce : 1; // 0x2C
        u8 pad2C : 1; // 0x2C

        /* 0x2D */ u8 grindRailId : 4;
        /* 0x2D */ u8 ringSpeedTier : 4; // The more rings to have, the faster you accelerate.

        // PlayerStateWord state0;    // 0x2E-0x2F
        u8 stateStep : 4;
        u8 stateMode : 3; // TODO: name
        u8 stateExtraBit : 1;
        u8 airActionPhase : 8;

        // NOTE: In rotating_handle.c:RotatingHandle_TaskSpin anim0 is divided by 86
        // TODO: Find meaning of that value!
        /* 0x30 */ PlayerAnimStateId animState; // Animation state of the character (PAS_* id; Lua characters map it to a sprite slot)
        /* 0x32 */ s16 prevAnimState; // Previous value of animState.
        /* 0x34 */ AnimIndex animIndex; // 0x34 | Animation index into the character sprite set

        // TODO: Rename state1 -> anim2Pattern
        u16 animPattern; // 0x36-0x37
    } identityBits;

    s32 qTagJoinX;
    s32 qTagJoinY;
    s16 tagInputElapsed;
    s16 tagChargeElapsed;
    s16 tagJoinTimer;
    s16 qSpinRevSpeed; // 0x46
    s16 ringCollectBlocked;
    s16 hurtGraceFrames; // 0x4A
    s16 starPowerFrames; // 0x4C

    /* Not sure whether this is of type charFlags or not, but between @ _80006AE and
       _8000718 Game_RecordTimeAttackResult() takes the lower nybble of the v4E, containing the partner's
       charId
        --- UPDATE: This seems to be a frame counter of some sort?
                    If it's > 0 input is ignored if the character is on the ground and
                    tries to move left or right.
    */
    s16 controlLockTimer;

    s16 boostGauge; // 0x50

    s16 idleLookTimer; // 0x52 | counter until idle-animation
                           // or camera-movement when looking up/down (starts at 0x28)

    /* 0x54 */ s16 cheeseLendTimer;

    s8 airLeft;
    s8 airTickTimer;
    u8 reserved58;
    u8 reserved59;
    u8 dustSpawnCounter; // TODO: might be an s8 ?
    u8 sfxTimer;
    u8 goalPoseDelay;
    u8 pad5D;
    s16 speedShoesFrames; // Timer countdown, while player has the Speed Shoes.
    s16 slowItemFrames; // The "Slow" item is used in Multiplayer. Music will slow down in SP if this timer is set, but its effects can only
                       // be felt in MP.
    s16 timerConfusion;
    u16 reserved64;
    s16 timerInvisibility;
    u8 reserved68;
    u8 reserved69;
    u8 reserved6A[0x2];

    /* 0x6C */ SpriteInstance *touchedSprite; // set when interacting with some interactables

    s32 qAnchorX;
    s32 qAnchorY;
    s8 rollJumpDelay[0x10];
    s32 qMaxSpeed;

    // x8C and v90 are speed-related
    s32 qTopSpeed; // max speed?
    s32 qAcceleration; // acceleration?

    s32 qBrakeDeceleration;

    u8 pad98; // is this a union?
    u8 reserved99; // is this a union?
    u8 reserved9A; // is this a union?
    u8 pad9B; // is this a union?

    /* 0x9C */ s16 qLookShiftX;
    /* 0x9E */ s16 qLookShiftY;

    /* 0xA0 */ s16 qSpriteScaleX;
    /* 0xA2 */ s16 qSpriteScaleY;

    u8 gimmickArg;
    u8 padA5[0x3];

    // Maybe vA8 -> vC2 are signed?
    u32 qHomingTargetX;
    u32 qHomingTargetY;
    u32 qFrontTargetX;
    u32 qFrontTargetY;
    u32 homingTargetDistSq;
    u32 frontTargetDistSq;
    u16 homingTargetAngle;
    u16 reservedC2;

    struct TaskNode *coreTasks[0x03]; // -> (PlayerTaskData *)
    struct TaskNode *tagChargeTask;
    struct TaskNode *taskTagGatheredFx;
    struct TaskNode *taskWaterRunFx; // taskEffect?
    struct TaskNode *taskItemStatusFx;

    PlayerDrawBlock *bodyDraw;
    PlayerDrawBlock *limbsDraw;
    u16 limbCount;

    PointS16 teleportDest;
    u8 teleportDestFlags;
    s32 qTagJoinStartY;
    u16 paletteColors[16];
    SpriteInstance sprShield;

    u8 shieldFlags;
    u8 displayedShield;

    u16 *replayBufStart;
    u16 *replayCursor;

    union {
        PlayerExtraBossState *bossData;
        u8 scratchBytes[4];
        s16 scratchHalves[2];
    } moveScratch;
    union {
        u8 scratchBytes[4];
        s16 scratchHalves[2];
    } moveScratch2;

    PlayerBox box; /* Step 3C2: what the collision box in force (spriteOffsetX/Y) is and where it comes from */
};

extern PlayerActor gPlayers[MULTI_ROSTER_SIZE];

struct PartnerAiController;
typedef u16 (*PartnerAiInputFn)(struct PartnerAiController *strc, PlayerActor *partner, PlayerActor *p);
typedef bool32 (*PartnerAiConditionFn)(struct PartnerAiController *strc, PlayerActor *partner, PlayerActor *p);
typedef struct PartnerAiController {
    /* 0x000 */ u8 actionId;
    /* 0x001 */ u8 pad01;
    /* 0x002 */ s16 actionFramesLeft;
    /* 0x004 */ s32 qPartnerX;
    /* 0x008 */ s32 qPartnerY;
    /* 0x00C */ s32 qGoalX;
    /* 0x010 */ s32 qGoalY;
    /* 0x014 */ s32 qGoalDX;
    /* 0x018 */ s32 qGoalDY;
    /* 0x01C */ s32 goalDistSq;
    /* 0x020 */ s32 goalAngle;
    /* 0x024 */ s32 qLeaderX;
    /* 0x028 */ s32 qLeaderY;
    /* 0x02C */ s32 qTargetX;
    /* 0x030 */ s32 qTargetY;
    /* 0x034 */ s32 targetDistSq;
    /* 0x038 */ u8 pad38[0x6];
    /* 0x03E */ s16 phaseFramesLeft;
    /* 0x040 */ u16 pressedKeys;
    /* 0x042 */ u16 keyHistory[128];
    /* 0x142 */ u8 keyHistoryHead; // index of .inputBuffer[128]
    /* 0x143 */ u8 pad143[0x1];
    /* 0x144 */ PartnerAiInputFn inputFn;
} PartnerAiController; /* 0x148 */

typedef struct PartnerAiTrailPoint {
    s32 qWorldX;
    s32 qWorldY;
    s32 qSpeedAirX;
    s32 qSpeedAirY;
    s16 qSpeedGround;
    u8 groundAngle;
    u8 reserved13;
    u8 layer; // TODO: Not sure if s8 or u8 type!
} PartnerAiTrailPoint; /* 0x18 */

typedef struct PartnerAiTrail {
    /* 0x000 */ PartnerAiTrailPoint points[32];
    /* 0x300 */ s16 nextIndex;
} PartnerAiTrail;

typedef struct PartnerAiState {
    /* 0x008 */ s32 plannerMode;
    /* 0x004 */ u8 reserved04[0x4];
    /* 0x008 */ s16 qFollowOffsetX;
    /* 0x00A */ s16 qFollowOffsetY;
    /* 0x00C */ s32 frameCounter;
    /* 0x010 */ s32 farFromLeaderFrames;
    /* 0x014 */ s16 targetingEnabled;
    /* 0x016 */ s16 leaderActiveFrames;
    /* 0x018 */ s16 hurtCooldown;
    /* 0x01C */ PartnerAiController controller;
    /* 0x164 */ PartnerAiTrail trail;
} PartnerAiState; /* 0x468 */
extern PartnerAiState gPartnerAiState;

typedef struct PartnerAiAction {
    PartnerAiInputFn getInput;
    PartnerAiConditionFn canStart;
    u8 priority;
} PartnerAiAction;

void Player_SetupSlot(s16 playerId);
bool16 Water_ContainsPoint(CameraPosInt worldX, CameraPosInt worldY, s16 *outYPos);
extern s16 Player_TryJump(PlayerActor *p);
void Player_InflictDamage(PlayerActor *p);
void DemoPlay_LoadInputTape(PlayerActor *p, s16 zoneIndex);
bool32 EntitiesManager_IsPlayerOutOfLocalPlay(PlayerActor *p); // Player_Hurt ?
bool32 EntitiesManager_IsPlayerIntangible(PlayerActor *p);
void Player_DestroyTasks(s16 playerId);
void PlayerMp_RequestCharacterSelect(void);
void Player_ReboundFromEnemyHit(PlayerActor *p);
void Player_OfferEnemyTarget(s32 qWorldX, s32 qWorldY);
void Player_OfferCheeseFetchTarget(s32 qWorldX, s32 qWorldY);

bool32 Player_CheckAttackHitboxOverlap(SpriteInstance *s, s32 offsetX, s32 offsetY, s16 hbIndex, PlayerActor *p);
void PlayerExtraBoss_TakeHit(PlayerActor *p, u8 hitKind);
s32 Player_ProbeTerrainAtAngle(u8, PlayerActor *p);

extern bool32 Player_HitboxOverlapsSprite(SpriteInstance *s, s32 worldX, s32 worldY, s16 p3, PlayerActor *p, s16 playerHbIndex);
// TerrainCollisionData - 'p5' might be hitbox ID?
extern u32 Player_GetSpriteHitboxContact(SpriteInstance *s, s32 worldX, s32 worldY, s16 spriteHbIndex, PlayerActor *p, s16 playerHbIndex, u8 allowRisingLanding);
u32 Player_CollideSolidSprite(SpriteInstance *s, s32 worldX, s32 worldY, PlayerActor *p, u8 allowRisingLanding); // collision
bool32 Player_CalcHitboxContact(SpriteInstance *s, s16 hbIndex, s32 worldX, s32 worldY, Rect16 *param4, PlayerActor *p, u8 allowRisingLanding);
bool32 Player_HurtOnSpriteHitbox(SpriteInstance *s, s32 worldX, s32 worldY, s16 hbIndex, PlayerActor *p);
bool32 Player_AttackHitboxOverlapsSprite(SpriteInstance *s, s32 param1, s32 param2, s16 param3, PlayerActor *p);

void PlayerCollision_DetachFromSprite(SpriteInstance *s, PlayerActor *p);

#endif // INC_GAME_SHARED_STAGE_PLAYER_H
