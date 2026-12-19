#include <stdlib.h>
#include "global.h"
#include "platform/shared/color_store.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/mod_loader.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "mp_link_sync.h"
#include "palette_filter.h"
#include "game/main_menu.h"
#include "malloc_ewram.h"
#include "lib/m4a/m4a.h"
#include "game/stage_clear_results.h"
#include "game/game_over.h"
#include "game/sa3/character_select.h"
#include "game/interactables/ice_launcher.h"
#include "game/interactables/ramp.h"
#include "game/parameters/player.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/anim_commands.h" // for ANIMATION_CMD_PALETTE
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_moves_api.h"

typedef enum PlayerRingSpeedTier {
    RING_TIER_BASE,
    RING_TIER_OVER_10,
    RING_TIER_OVER_49,
    RING_TIER_OVER_99,
    RING_TIER_OVER_149,

    RING_TIER_TOTAL
} PlayerRingSpeedTier;

void StageController_DestroyPlayersAndCamera(void);
void PlayerControl_TaskUpdate(void); // -> PlayerTaskData
void Player_ReadLocalPadInput();
void Player_TrackHomingTargetAhead(PlayerActor *p, s32 qWorldX, s32 qWorldY);
void PlayerAnim_TaskDisplay(void); // -> PlayerTaskData
void PlayerControl_TaskStorePrevMoveState(void); // -> PlayerTaskData
void Player_TrackCheeseTarget(PlayerActor *p, s32 qWorldX, s32 qWorldY);
void Player_TrackHomingTargetAround(PlayerActor *p, s32 qWorldX, s32 qWorldY);
void Player_AccelerateOnGround(PlayerActor *, u16);
s8 Player_BrakeOnGround(PlayerActor *p, s32 unused);
u8 Player_ApplyGroundFriction(PlayerActor *p);
s8 Player_StartMovingFromRest(PlayerActor *p);
void Player_ApplyJumpImpulse(PlayerActor *p, s32 param1);
void PlayerAnim_InitBodySprite(s16 playerId);
void PlayerAnim_InitLimbsSprite(s16 playerId);
void Player_ResetForSpawn(PlayerActor *p);
bool16 Player_TryCrouchJumpMove(PlayerActor *p);
void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color);
void GameOver_Create();
extern void StageEntry_RespawnPlayers(void);
void PlayerControl_OnDestroy(struct TaskNode *t);

void PlayerFxSuperCharge_TaskAdvanceLevel(void);
void PlayerFxSuperTagCharge_OnDestroy(struct TaskNode *t);
void PlayerFxSpindashDust_Task(void);
void PlayerAmyHearts_TaskHammer(void);
void PlayerAmyHearts_TaskTagAir(void);
void PlayerAmyHearts_TaskAirAttack(void);
void PlayerFxWorldSprite_Task(void);
void PlayerFxDrownCountdown_Task(void);
void PlayerAmyHearts_TaskAirPiko(void);
void PlayerAmyHearts_TaskDownAttack(void);
void PlayerAmyHearts_TaskTrick(void);
void PlayerFxDebuffIndicator_Task(void);
void PlayerFxTagPartnerPalette_Task(void);
void PlayerFxAfterImages_TaskFollow();
void PlayerFxAfterImages_ClearPoses();
u16 SpriteAnim_UploadFirstPalette(u16 animId);
void PlayerFxAfterImages_SpawnTrail(PlayerActor *p);
void PlayerFxAfterImages_OnDestroy(TaskNode *t);
void PlayerAmyHearts_OnDestroy(TaskNode *t);
void PlayerAmyHeartsAirPiko_OnDestroy(TaskNode *t);
void PlayerFxWaterSplash_Task(void);

void PlayerFxSpindashDust_OnDestroy(struct TaskNode *t);
void PlayerFxBrakeDust_OnDestroy(struct TaskNode *t);
void PlayerFxGrindSparks_OnDestroy(struct TaskNode *t);
void PlayerFxWaterSplash_OnDestroy(struct TaskNode *t);
void PlayerFxWaterRun_OnDestroy(struct TaskNode *t);
void PlayerFxDebuffIndicator_OnDestroy(struct TaskNode *t);
void PlayerFxDrownCountdown_OnDestroy(struct TaskNode *t);
void PlayerFxForcedSlide_OnDestroy(TaskNode *t);
void PlayerFxSlideDust_OnDestroy(struct TaskNode *t);
void PlayerFxBoundEcho_OnDestroy(struct TaskNode *t);
void PlayerAmyHearts_OnDestroy(struct TaskNode *t);
void PlayerAmyHeartsAirAttack_OnDestroy(struct TaskNode *t);
void PlayerAmyHeartsTagAir_OnDestroy(struct TaskNode *t);

void PlayerAnim_UpdateBodyAnim(PlayerActor *p, PlayerDrawBlock *spriteInfoBody);
void PlayerAnim_RenderBody(s16 playerID);
void PlayerAnim_RenderLimbs(s16 playerID);
bool16 Player_TryCrouchOrRoll(PlayerActor *p);
bool16 PlayerTag_CancelChargeOnSlope(PlayerActor *p);
s16 Player_EnforceStageBounds(PlayerActor *p);
bool32 Player_TryGroundAttack(PlayerActor *p);
bool16 Player_TryLookUp(PlayerActor *p);
bool32 Player_TryAirAction(PlayerActor *p);
extern void PlayerFxRingCollect_Task(void);
void PlayerFxWaterRun_Task(void);
void PlayerFxSparkleBurst_Task(void);
void PlayerFxBoundEcho_Task(void);
void PlayerFxKnucklesFloat_Task(void);
void PlayerFxKnucklesFloat_OnDestroy(struct TaskNode *t);
void PlayerFxForcedSlide_Task(void);
void ChaoMap_Create();
void MpSync_BuildSendPacket(PlayerActor *p);
void MpSync_ApplyRemotePlayerPacket(s16);
void MpSync_QueueSetLivesEvent(u8);
void MpSync_QueuePartnerDeathEvent(void);


extern void StageController_EnterResults(void);
extern void MpSync_QueueTeleportGoEvent(void);
extern void RingWarp_Create(s16 param0);
extern void RingWarp_CreateFactory(void);

bool32 Player_CheckBodyHitboxOverlap(SpriteInstance *s, s32 offsetX, s32 offsetY, s16 hbIndex, PlayerActor *p);

typedef struct {
    AnimIndex animId;
    u16 variant;
} PlayerShieldAnimEntry;

typedef struct PlayerTagSuperChargeFx {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 reserved08;
    /* 0x0A */ u16 chargeLevel;
    /* 0x0C */ u8 pad0C[0x4];
    /* 0x10 */ PlayerActor *p;
    /* 0x14 */ SpriteInstance s;
} PlayerTagSuperChargeFx; /* size: 0x3C */

typedef struct PlayerFxWorldSprite {
    /* 0x00 */ SpriteInstance s;
    /* 0x28 */ s16 worldX;
    /* 0x2A */ s16 worldY;
} PlayerFxWorldSprite; /* 0x2C */

typedef struct PlayerFxOwnedSprite {
    /* 0x00 */ SpriteInstance s;
    /* 0x28 */ PlayerActor *p;
} PlayerFxOwnedSprite; /* 0x2C */

// NOTE/TODO: It's possible every single PlayerFxOwnedSpriteParam task creates its own version
//            of the struct, with different layouts.
typedef struct PlayerFxOwnedSpriteParam {
    /* 0x00 */ SpriteInstance s;
    /* 0x28 */ PlayerActor *p;
    /* 0x2C */ s16 effectParam;
} PlayerFxOwnedSpriteParam; /* 0x30 */

typedef struct PlayerFxDrownCountdown {
    /* 0x00 */ SpriteInstance s;
    /* 0x2C */ s16 elapsedFrames;
    /* 0x28 */ PlayerActor *p;
} PlayerFxDrownCountdown; /* 0x30 */

typedef struct PlayerSonicBoundEchoFx {
    /* 0x00 */ SpriteInstance s;
    /* 0x28 */ PlayerActor *p;
    /* 0x2C */ s8 echoPhase;
    /* 0x2D */ s8 historyIndex;
    /* 0x2E */ s16 posHistory[8][2];
} PlayerSonicBoundEchoFx;

typedef struct PlayerAmyHeartSprite {
    SpriteInstance s;
    u8 active;
    u8 pad29[0x1];
    s16 worldX;
    s16 worldY;
    u8 pad2E[0x2];
} PlayerAmyHeartSprite;

typedef struct PlayerAmyHeartsFx {
    /* 0x00 */ u8 *vram; /* unused: was sprite video memory */
    /* 0x04 */ s16 frameCounter;
    /* 0x06 */ s16 startFacingLeft;
    /* 0x08 */ PlayerActor *p;
    /* 0x0C */ PlayerAmyHeartSprite sprites[4];
    /* 0xA8 */
} PlayerAmyHeartsFx;

typedef struct PlayerFxSparkleBurst {
    /* 0x00 */ void *vram; /* unused: was sprite video memory */
    /* 0x04 */ SpriteInstance sprLeadSparkle;
    /* 0x2C */ SpriteInstance sprSmallSparkle;
    /* 0x54 */ PointS16 extraScreenPos[10];
    /* 0x7C */ s16 originWorldX;
    /* 0x7E */ s16 originWorldY;
    /* 0x84 */ s16 particleOffsets[12][2];
    /* 0xB4 */ s16 particleVelocities[12][2];
} PlayerFxSparkleBurst;

typedef struct PlayerFxAfterImageFrame {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u32 moveState;
    /* 0x10 */ s16 animId;
    /* 0x12 */ s16 rotation;
    /* 0x14 */ s8 variantId;
    /* 0x15 */ s8 playbackRate;
} PlayerFxAfterImageFrame; /* size: 0x18 */
typedef struct PlayerFxAfterImageHistory {
    PlayerFxAfterImageFrame frames[8];
    PlayerActor *owner;
    u8 index;
} PlayerFxAfterImageHistory;

extern PlayerFxAfterImageHistory gPlayerAfterImageHistory;

extern u16 kGameMedalTimeThresholds[][2];
extern u8 kSpringLaunchSpeeds[];
extern s16 kSpringLaunchVectors[][2];

extern const s16 kPlayerRingSpeedAccel[RING_TIER_TOTAL][2];
extern const s16 kPlayerRingSpeedBoostThresholds[RING_TIER_TOTAL];
extern u16 kCameraMapLimits[][2];
extern PointS16 *kStageRespawnPointsByLevel[];

static PlayerDrawBlock *sPlayerLimbs[MULTI_ROSTER_SIZE];
extern PlayerDrawBlock gPlayerBodyDrawBlocks[4];

extern PlayerShieldAnimEntry kPlayerShieldTileLoads[];
extern u16 kPlayerFxDrownCountdownSprites[][3];
extern u16 kCheeseSpriteAnimPairs[][2];
PartnerAiState gPartnerAiState;

static inline void PlayerSfx_StopIfOnWater(PlayerActor *p, u16 song)
{
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (p->moveState & MOVE_FLAG_ON_WATER_SURFACE) {
            PlayerSfx_Stop(p, song);
        }
    }
}

static inline void PlayerBoost_TickEngageDelay(PlayerActor *p)
{
    if (p->moveScratch.bossData->superSonic.boostEngageDelay != 0) {
        p->moveScratch.bossData->superSonic.boostEngageDelay -= 1;
    } else {
        PlayerBoost_Activate(p);
    }
}

static inline void PlayerTag_CancelChargeBeforeAction(PlayerActor *p)
{
    PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
    ModTagEffect_Advance(p);
    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGING) {
        p->tagChargeElapsed = 0;
        p->moveState &= ~MOVE_FLAG_TAG_ACTION_CHARGING;
    }

    if (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState) {
        p->moveState &= ~MOVE_FLAG_TAG_ACTION_CHARGED;
        partner->qWorldX = p->qWorldX;
        partner->qWorldY = p->qWorldY;
        partner->moveState &= ((u32)~MOVE_FLAG_TAG_SUMMONED);
    }
}

static void Player_ShowSlot(PlayerActor *p, int slot);
static void Player_8017D18From(PlayerActor *p, const PlayerActor *hammer);
static void PlayerAmy_SpawnHeartsFrom(PlayerActor *p, const PlayerActor *hammer);

static void Player_InvokeTagAction(PlayerActor *p)
{
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    bool32 inAir = (p->moveState & MOVE_FLAG_IN_AIR) != 0;
    int leaderId = ModChar_GetPlayerChar(p);
    int partnerId = ModChar_GetPlayerChar(partner);
    if (ModChar_PairTagActionIsFn(leaderId, partnerId, inAir)) {
        ModChar_InvokePairTagActionFn(p, partner, inAir);
    } else {
        const char *moveId = ModChar_GetPairTagAction(leaderId, partnerId, inAir);
        if (moveId != NULL && moveId[0] != '\0') {
            ModPlayerState_Enter(p, moveId);
        }
    }
}

void Player_SetupSlot(s16 playerId)
{
    PlayerActor *player;
    PlayerActor *partner;
    PlayerTaskData *taskData;
    TaskNode *t;
    TaskNode *unusedTaskA;
    TaskNode *unusedTaskB;
    s16 unusedIndex;
    u16 unusedValueA;
    u16 unusedValueB;
    u16 unusedValueC;

    player = &gPlayers[playerId];
    partner = &gPlayers[player->identityBits.partnerIndex];

    player->coreTasks[0] = Tasks_Spawn(PlayerControl_TaskUpdate, sizeof(PlayerTaskData), playerId + 0x3000, 0U, PlayerControl_OnDestroy);
    taskData = TASK_PAYLOAD(player->coreTasks[0]);
    taskData->playerId = playerId;
    taskData->reserved0 = 0;

    player->coreTasks[1] = Tasks_Spawn(PlayerAnim_TaskDisplay, sizeof(PlayerTaskData), playerId + 0x3010, 0U, NULL);
    taskData = TASK_PAYLOAD(player->coreTasks[1]);
    taskData->playerId = playerId;
    taskData->reserved0 = 0;

    player->coreTasks[2] = Tasks_Spawn(PlayerControl_TaskStorePrevMoveState, sizeof(PlayerTaskData), playerId + 0x3020, 0U, NULL);
    taskData = TASK_PAYLOAD(player->coreTasks[2]);
    taskData->playerId = playerId;
    taskData->reserved0 = 0;

    Player_ResetForSpawn(player);
    player->teamAbilities = ModChar_GetPairAbilityFlags(ModChar_GetPlayerChar(player), ModChar_GetPlayerChar(partner));

    if ((gStageData.zone != 8) && (player->stateFn != Player_EnterSpawnWait)) {
        ModPlayerState_Enter(player, "shared.ground");
    }

    PlayerAnim_InitBodySprite(playerId);
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        PlayerAnim_InitLimbsSprite(playerId);
        if (playerId == gStageData.playerIndex) {
            if (gStageData.mapId != 72) {
                PlayerFxAfterImages_SpawnTrail(player);
            } else {
                PlayerFxAfterImages_SpawnTrail(&gPlayers[PLAYER_SLOT_A]);
            }
        }

        Cheese_SpawnForCream(player);
        if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE) && playerId == PLAYER_SLOT_B) {
            ModPartnerAi_DispatchInit(&gPartnerAiState, player, partner);
        }

        if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
            PlayerShield_SetupSprite(player);
        }
    }
}

/* ---------- Terrain test points of a box larger than the original's (Step 3C2 item 5) ----------
 * The original tests each side of the box at one or two points: the floor and ceiling 2 px beyond the two
 * ends of the bottom and top, a wall at the middle of a side (or at its two ends). Those are laid out for
 * boxes up to 12 x 28 px, and a box that size keeps exactly them (the same calls, in the same order). A
 * longer side gets points between, never more than PLAYER_TEST_GAP apart, so it cannot straddle a gap or
 * pass through a wall, pillar or slope narrower than itself. Engine-wide numbers, not a character's size: */
#define PLAYER_TEST_GAP     8  /* the most two test points along a side of a large box are apart */
#define PLAYER_PLAIN_HALF_W 6  /* the original's points cover a box up to 12 px wide ... */
#define PLAYER_PLAIN_HALF_H 14 /* ... and 28 px tall */
#define PLAYER_STEP_DEPTH   14 /* how far above the feet a floor is stepped onto (Player_SnapToSurface) */

static void Player_UpdateBoxInForce(PlayerActor *p);
static bool32 Player_MoveShape(PlayerActor *p, int builtinShape, int anchor);
static void Player_ResetBox(PlayerActor *p);

/* How far above the feet a floor may be and still be stepped onto: the original's 14 px, and for a box wider
 * than the original's half its width + 8, so a 45-degree slope under its far corner is still floor (that is
 * 14 for the original's 12 px). */
static s32 PlayerBox_StepDepthFor(s32 halfAcross) { return MAX(PLAYER_STEP_DEPTH, halfAcross + 8); }
static s32 PlayerBox_StepDepth(const PlayerActor *p) { return PlayerBox_StepDepthFor(p->spriteOffsetX); }

/* The points from a toward b along a side (a excluded; b included when withEnd), no more than PLAYER_TEST_GAP
 * apart: each result nearer than *dist replaces it (and *angle). TRUE when one did. */
static bool32 PlayerBox_TestBetween(s32 at, s32 a, s32 b, s32 layer, s32 dir, s32 *dist, u8 *angle, TerrainTileAngleProbeFn fn, bool32 withEnd)
{
    s32 span = b - a;
    s32 n = (ABS(span) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP;
    bool32 nearer = FALSE;
    for (s32 i = 1; i < n + (withEnd ? 1 : 0); i++) {
        u8 ang = 0;
        s32 d = Terrain_ScanSurfaceDistance(at, a + span * i / n, layer, dir, &ang, fn);
        if (d < *dist) {
            *dist = d;
            if (angle != NULL) {
                *angle = ang;
            }
            nearer = TRUE;
        }
    }
    return nearer;
}

/* The points between the two ends of a side the original tests (ends at a and b, results already in
 * *dist / *angle) when the side is longer than the original's (`longer`). */
static bool32 PlayerBox_TestPair(bool32 longer, s32 at, s32 a, s32 b, s32 layer, s32 dir, s32 *dist, u8 *angle, TerrainTileAngleProbeFn fn)
{
    return longer && PlayerBox_TestBetween(at, a, b, layer, dir, dist, angle, fn, FALSE);
}

/* The distance to the surface from `at` (scanning toward dir), followed past the ~3 tiles one probe sees:
 * a probe deep in terrain reads only "at least so deep", so a floor deeper than that under a wide box (whose
 * step depth is more) is measured again from where the first reading ends. Stops once past -limit. */
static s32 PlayerBox_SurfaceDist(s32 at, s32 along, s32 layer, s32 dir, TerrainTileAngleProbeFn fn, s32 limit)
{
    s32 sgn = (dir > 0) ? 1 : -1;
    s32 total = 0;
    for (s32 guard = 0; guard < 64; guard++) {
        s32 d = Terrain_ScanSurfaceDistance(at + sgn * total, along, layer, dir, NULL, fn);
        total += d;
        if (d >= 0 || total < -limit) {
            break;
        }
    }
    return total;
}

/* For a box whose step depth is more than one probe can measure: the true depth of the highest floor under
 * the bottom side (points a..b, no more than PLAYER_TEST_GAP apart, ends included). */
static s32 PlayerBox_DeepStep(s32 at, s32 a, s32 b, s32 layer, s32 dir, TerrainTileAngleProbeFn fn, s32 limit)
{
    s32 span = b - a;
    s32 n = MAX(1, (ABS(span) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP);
    s32 best = 0x7FFF;
    for (s32 i = 0; i <= n; i++) {
        best = MIN(best, PlayerBox_SurfaceDist(at, a + span * i / n, layer, dir, fn, limit));
    }
    return best;
}

/* A test at the middle of a side (the original's one point, at `along`): for a side longer than the
 * original's (half its length `half`; `halfAcross` the box's other half size), also points no more than
 * PLAYER_TEST_GAP apart from the middle toward each end, stopping the step depth short of each end (the floor
 * and ceiling tests cover the ends, and a slope under a corner is floor, not a wall). The nearest result. */
static s32 PlayerBox_TestSide(s32 half, s32 halfAcross, s32 at, s32 along, s32 layer, s32 dir, u8 *angle, TerrainTileAngleProbeFn fn)
{
    s32 d = Terrain_ScanSurfaceDistance(at, along, layer, dir, angle, fn);
    s32 reach = half - PlayerBox_StepDepthFor(halfAcross);
    if (reach > 0) {
        PlayerBox_TestBetween(at, along, along - reach, layer, dir, &d, angle, fn, TRUE);
        PlayerBox_TestBetween(at, along, along + reach, layer, dir, &d, angle, fn, TRUE);
    }
    return d;
}

/* A wall test on the ground (Player_ProbeTerrainAtAngle) for a box taller than the original's: as PlayerBox_TestSide,
 * and also up to the top end of the side (the end away from the floor, `upSign` -1 or +1 along `along`;
 * 0 when the floor is not across this side), since on the ground no ceiling test covers the top: a tall
 * box walks into a ceiling lower than its top instead of under it. The bottom end still stops the step
 * depth short, so floors and slopes are stepped onto as before. */
static s32 PlayerBox_GroundSide(const PlayerActor *p, s32 at, s32 along, s32 dir, s32 upSign, TerrainTileAngleProbeFn fn)
{
    s32 half = p->spriteOffsetY;
    s32 d = PlayerBox_TestSide(half, p->spriteOffsetX, at, along, p->layer, dir, NULL, fn);
    if (upSign != 0 && half > PLAYER_PLAIN_HALF_H) {
        s32 reach = half - PlayerBox_StepDepthFor(p->spriteOffsetX);
        PlayerBox_TestBetween(at, along + upSign * MAX(reach, 0), along + upSign * half, p->layer, dir, &d, NULL, fn, TRUE);
    }
    return d;
}

/* A wall test at the middle of the player's left or right side, and one at the middle of its top or bottom. */
static s32 PlayerBox_WallTest(const PlayerActor *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_TestSide(p->spriteOffsetY, p->spriteOffsetX, at, along, layer, dir, angle, Terrain_ProbeTileAngleAlongX);
}
s32 PlayerPhys_WallTest(const PlayerActor *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_WallTest(p, at, along, layer, dir, angle);
}
static s32 PlayerBox_EndTest(const PlayerActor *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_TestSide(p->spriteOffsetX, p->spriteOffsetY, at, along, layer, dir, angle, Terrain_ProbeTileAngleAlongY);
}

void Player_ShiftForHalfHeightChange(PlayerActor *p, s32 spriteOffsetY)
{
    s32 roundedAngle;
    u8 surfaceAngle;

    if (p->spriteOffsetY != spriteOffsetY) {
        surfaceAngle = p->rotation;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            surfaceAngle += 0x40;
            surfaceAngle = -surfaceAngle;
            surfaceAngle = surfaceAngle - 0x40;
        }

        roundedAngle = surfaceAngle + 0x20;
        if (roundedAngle > 0) {
            if (surfaceAngle != 0) {
                roundedAngle -= 1;
                surfaceAngle = (u8)roundedAngle;
            } else {
                surfaceAngle = 0x20;
            }
        } else if (surfaceAngle != 0) {
            surfaceAngle = roundedAngle;
        } else {
            surfaceAngle = 0x1F;
        }

        switch (surfaceAngle >> 6) {
            case 0:
                p->qWorldY -= Q(spriteOffsetY - p->spriteOffsetY);
                return;
            case 2:
                p->qWorldY += Q(spriteOffsetY - p->spriteOffsetY);
                return;
            case 1:
                p->qWorldX += Q(spriteOffsetY - p->spriteOffsetY);
                break;
            case 3:
                p->qWorldX -= Q(spriteOffsetY - p->spriteOffsetY);
                break;
        }
    }
}

void Player_ResetTargetCandidates(void)
{
    PlayerActor *p = &gPlayers[PLAYER_SLOT_A];
    s16 i;

    for (i = 0; i < 4; i++, p++) {
        if ((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 4)) {
            p->qHomingTargetX = -1;
            p->qHomingTargetY = -1;
            p->qFrontTargetX = -1;
            p->qFrontTargetY = -1;
            p->homingTargetDistSq = -1;
            p->frontTargetDistSq = -1;
            p->homingTargetAngle |= 0xFFFF;
            p->reservedC2 |= 0xFFFF;
        }
    }
}

void Player_OfferTarget(s32 qTargetX, s32 qTargetY)
{
    PlayerActor *player;
    s16 i;

    player = gPlayers;
    for (i = 0; i < 4; i++, player++) {
        if ((player->identityBits.inputSource == 1) || (player->identityBits.inputSource == 4)) {
            if (ModChar_CanHomingScan(player)) {
                Player_TrackHomingTargetAhead(player, qTargetX, qTargetY);
            } else if (ModChar_CanGlideTargetScan(player)) {
                Player_TrackHomingTargetAround(player, qTargetX, qTargetY);
            }
            Player_TrackCheeseTarget(player, qTargetX, qTargetY);
        }
    }
}

void Player_ReboundFromEnemyHit(PlayerActor *p)
{
    p->moveState |= MOVE_FLAG_ATTACK_REBOUND;

    if (gStageData.act == 7) {
        if (p->moveState & MOVE_FLAG_IN_AIR) {
            p->qSpeedAirX = 0;

            if (gStageData.zone == ZONE_INDEX_2) {
                p->qSpeedAirY = 0;
            } else {
                p->qSpeedAirY = -Q(3);
            }
            Player_EnterSpinFall(p);
        }
    } else if (((p->moveState & MOVE_FLAGS_JUMPING) == MOVE_FLAGS_JUMPING) || (p->identityBits.animState == PAS_AMY_AIR_HAMMER_SWING) || (p->identityBits.animState == PAS_AMY_AIR_HAMMER_BOUNCE)) {
        p->qSpeedAirX >>= 1;

        if (p->qSpeedAirY >= 0) {
            p->qSpeedAirY = -Q(3);
        }

        Player_EnterSpinFall(p);
        PlayerBoost_Cancel(p);
    }
}

void PlayerMp_TaskAwaitCharacterSelect(void)
{
    s16 i;

    for (i = 0; i < 4; i++) {
        PlayerActor *p = &gPlayers[i];
        s32 magic = 0x68FC;

        if (((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 3))) {
            union LinkPacketBlock *sioData = &gLinkSioInbox[i];
            if (sioData->handshake.packetId != magic) {
                return;
            }
        }
    }

    StageController_DestroyPlayersAndCamera();

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();

    CharSelect_Create(CHARSEL_ENTRY_FACTORY);
}

void PlayerControl_TaskUpdate(void)
{
    PlayerActor *p;
    PlayerActor *partner;
    u16 prevInput;
    u16 demoInput;
    u16 prevAiInput;

    PlayerTaskData *strc = TASK_PAYLOAD(gRunningTask);

    p = &gPlayers[strc->playerId];

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        Player_UpdateRingSpeedFactor(p);
        Player_UpdateBoostMode(p);
    }

    Player_UpdateSpeedLimits(p);
    PlayerAnim_UpdateRunSpeedTier(p);
    ModLoader_FireOnPlayerUpdate(p);
    switch (p->identityBits.inputSource - 1) {
        case 0:
            Player_ReadLocalPadInput();

            if (gStageData.mapId == 11) {
                if (SELECT_BUTTON & p->newKeys) {
                    StageController_DestroyPlayersAndCamera();
                    TASKS_DESTROY_EVERY();
                    BG_UPDATE_QUEUE_STALL();
                    gBgSpriteListCount = 0;
                    VRAM_COPY_QUEUE_STALL();
                    ChaoMap_Create();
                    return;
                }
            }
            break;
        case 1:
        case 4:
            partner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);

            if (MOVE_FLAG_TAG_SUMMONED & p->moveState) {
                if (p->tagJoinTimer > 30) {
                    s32 qX;
                    if (FRAME_BIT_GET(&partner->bodyDraw->s, X_FLIP)) {
                        qX = partner->qWorldX + Q(10);
                    } else {
                        qX = partner->qWorldX - Q(10);
                    }
                    p->qWorldX = qX;
                    p->qWorldY = partner->qWorldY;

                    if (partner->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                        p->moveState |= MOVE_FLAG_GRAVITY_FLIPPED;
                    } else {
                        p->moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
                    }
                }

                p->heldKeys = 0;
                p->newKeys = 0;
                break;
            } else {
                if (p->identityBits.inputSource == 5) {
                    return;
                }

                if (ACTIVE_PLAY_MODE != PLAY_MODE_ATTRACT_DEMO && ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
                    if (p->identityBits.partnerIndex != gStageData.playerIndex) {
                        p->identityBits.inputSource = 5;
                        return;
                    }
                }

                prevAiInput = p->heldKeys;
                if ((gStageData.stageState != STAGE_STATE_CUTSCENE) && (gStageData.stageState != STAGE_STATE_FROZEN)) {
                    if (MOVE_FLAG_TAG_PAIRED & p->moveState) {
                        p->heldKeys = partner->heldKeys;
                        p->newKeys = partner->newKeys;
                    } else {
                        if (gStageData.zone != 8) {
                            u16 aiKeys = 0;
                            ModPartnerAi_DispatchUpdate(&gPartnerAiState, p, partner, &aiKeys);
                            p->heldKeys = aiKeys;
                        } else {
                            p->heldKeys = 0;

                            if (p->qWorldY < partner->qWorldY - Q(32)) {
                                p->heldKeys |= DPAD_DOWN;
                            } else if (p->qWorldY > partner->qWorldY + Q(32)) {
                                p->heldKeys |= DPAD_UP;
                            }

                            if (p->qWorldX < partner->qWorldX - Q(32)) {
                                p->heldKeys |= DPAD_RIGHT;
                            } else if (p->qWorldX > partner->qWorldX + Q(32)) {
                                p->heldKeys |= DPAD_LEFT;
                            }
                        }

                        p->newKeys = (prevAiInput ^ p->heldKeys) & p->heldKeys;
                    }
                }
            }
            break;
        case 2:
            MpSync_ApplyRemotePlayerPacket((s16)strc->playerId);
            partner = &gPlayers[p->identityBits.partnerIndex];

            if (MOVE_FLAG_TAG_ACTION_CHARGED & partner->moveState) {
                if (!(partner->moveState & MOVE_FLAG_DEAD)) {
                    s32 qX = partner->qWorldX;
                    p->qWorldX = qX;

                    if (partner->moveState & MOVE_FLAG_FACING_LEFT) {
                        p->qWorldX = qX - Q(10);
                        p->qWorldY = partner->qWorldY;
                    } else {
                        p->qWorldX = qX + Q(10);
                        p->qWorldY = partner->qWorldY;
                    }
                }
            }
            break;
        case 3:
            demoInput = *p->replayCursor;
            p->replayCursor++;

            if (p->moveState & MOVE_FLAG_IGNORE_INPUT) {
                p->heldKeys = 0;
                p->newKeys = 0;
            } else {
                prevInput = p->heldKeys;
                p->heldKeys = demoInput;
                p->newKeys = p->heldKeys & ~prevInput;
            }
            break;

        default:
            return;
    }

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        Player_UpdateWaterContact(p);
        if (gStageData.zone != 8) {
            if ((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 4)) {
                if (!(p->moveState & MOVE_FLAG_OBJECT_CONTROLLED)) {
                    ModEvent_PlayerStateTick(p);
                    p->stateFn(p);
                }
                if (gStageData.stageState == STAGE_STATE_PLAYING) {
                    if ((u32)PLAY_MODE_IS_LINKED_NO_COOP(ACTIVE_PLAY_MODE)) {
                        PlayerMp_CollideWithPlayers(p);
                    }
                }
            }
        } else if (!(p->moveState & MOVE_FLAG_OBJECT_CONTROLLED)) {
            ModEvent_PlayerStateTick(p);
            p->stateFn(p);
        }

        if (gStageData.stageState == STAGE_STATE_PLAYING) {
            if (!(p->moveState & MOVE_FLAG_DEAD)) {
                if (MOVE_FLAG_TAG_ACTION_CHARGING & p->moveState) {
                    ModTagEffect_Spawn(p, -1);
                    if (++p->tagChargeElapsed == TAG_ACTION_PARTNER_LAUNCH_FRAME) {
                        PlayerActor *partner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);
                        if (!(partner->moveState & MOVE_FLAG_DEAD) || ((partner->identityBits.inputSource) == 2)) {
                            partner->tagJoinTimer = 0;
                            partner->moveState = (partner->moveState & ~(MOVE_FLAG_ON_ENTITY | MOVE_FLAG_DEAD | MOVE_FLAG_OBJECT_CONTROLLED))
                                | MOVE_FLAG_TAG_SUMMONED;
                            partner->touchedSprite = NULL;
                            Player_EnterStateNow(partner, "tag.partner_approach");
                            if (gStageData.arenaRecheckPending == 0) {
                                gStageData.arenaRecheckPending = 1;
                            } else if ((partner->identityBits.inputSource) == 1) {
                                u16 map = gStageData.mapId;
                                gCameraState.limitLeft = 0;
                                gCameraState.limitTop = 0;
                                gCameraState.maxX = kCameraMapLimits[map][0];
                                gCameraState.limitBottom = kCameraMapLimits[map][1];
                            }
                        }
                    }
                } else if (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState) {
                    PlayerActor *partner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);
                    ModTagEffect_Advance(p);
                    p->tagChargeElapsed = 0;

                    if (partner->moveState & MOVE_FLAG_DEAD) {
                        PlayerTag_AbortCharge(p);
                        PlayerTag_AbortCharge(partner);
                    }
                } else {
                    if (MOVE_FLAG_TAG_SUMMONED & p->moveState) {
                        PlayerActor *partner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);
                        PlayerTag_AbortCharge(p);
                        PlayerTag_StartPartnerPaletteFx(p);
                        p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                        p->touchedSprite = NULL;
                        p->tagChargeElapsed = 0;

                        if (partner->moveState & MOVE_FLAG_DEAD) {
                            PlayerTag_AbortCharge(p);
                            PlayerTag_AbortCharge(partner);
                        }
                    } else {
                        ModTagEffect_Clear(p);
                        p->tagChargeElapsed = 0;
                    }
                }
            }
        }

        if (p->moveState & MOVE_FLAG_EXITING_ACT) {
            if ((p->goalPoseDelay != 0) && (--p->goalPoseDelay == 0)) {
                if (gStageData.act == 7) {
                    Player_EnterGoalRunOffRight(p);
                    return;
                }
                Player_EnterGoalVictoryPose(p);
                return;
            }
        }
    } else {
        if (p->identityBits.inputSource == 1) {
            if (!(p->moveState & MOVE_FLAG_OBJECT_CONTROLLED)) {
                ModEvent_PlayerStateTick(p);
                p->stateFn(p);
            }
            PlayerMp_CollideWithPlayers(p);
        }
    }
}

// TODO: Fake-match!
void Player_ReadLocalPadInput(void)
{
    PlayerActor *p;
    u32 frameTimer;
    s32 rotationThenInput;
    u16 prevInput;
    u8 rotatedDpad;
    u32 input;

    PlayerTaskData *strc = TASK_PAYLOAD(gRunningTask);

    p = &gPlayers[strc->playerId];

    if (gStageData.stageState != STAGE_STATE_CUTSCENE) {
        if (p->moveState & MOVE_FLAG_IGNORE_INPUT) {
            p->heldKeys = 0;
            p->newKeys = 0;
            p->ignoredKeyInput = gHeldKeys;
        } else {
            if (p->ignoredKeyInput) {
                prevInput = p->ignoredKeyInput;
                p->ignoredKeyInput = 0;
            } else {
                prevInput = p->heldKeys;
            }
            input = gHeldKeys;
            p->heldKeys = input;
            if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) && (p->timerConfusion != 0)) {
                u32 dpadAny;
                u32 dpad;
                dpadAny = DPAD_ANY;
                dpad = (input & dpadAny) >> 4;

                frameTimer = ((gStageData.timer));
                rotationThenInput = frameTimer >> 6;
                rotationThenInput = rotationThenInput % 4u;
                if (rotationThenInput == 0) {
                    rotationThenInput = 1;
                }

                rotatedDpad = dpad << rotationThenInput;
                p->heldKeys = (rotatedDpad | (rotatedDpad >> 4));
                rotationThenInput = ((u16) ~(DPAD_ANY)&input);
                rotationThenInput |= (((rotatedDpad | (rotatedDpad >> 4)) << 4) & DPAD_ANY);
                p->heldKeys = rotationThenInput;
            }

            p->newKeys = (prevInput ^ p->heldKeys) & p->heldKeys;
        }
    }
}

void Player_TrackHomingTargetAhead(PlayerActor *p, s32 qWorldX, s32 qWorldY)
{
    s32 qPlayerX, qPlayerY;
    s32 dx, dy;
    s32 squaredDistance;
    s32 maxSquaredDistance;
    s16 angle;
    PlayerActor *partner;

    partner = &gPlayers[p->identityBits.partnerIndex];
    if (ModChar_HasAttackCompanion(partner)) {
        qPlayerX = p->qWorldX;
        qPlayerY = p->qWorldY;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            if (qPlayerY >= qWorldY) {
                if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                    if (qPlayerX > qWorldX) {
                        return;
                    }
                } else if (qPlayerX < qWorldX) {
                    return;
                }
            } else {
                return;
            }
        } else {
            if (qPlayerY <= qWorldY) {
                if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                    if (qPlayerX < qWorldX) {
                        return;
                    }
                } else if (qPlayerX > qWorldX) {
                    return;
                }
            } else {
                return;
            }
        }
        qPlayerX = p->qWorldX; // duplicate assignment for matching
        dx = I(qWorldX - qPlayerX);
        dy = I(qWorldY - qPlayerY);

        maxSquaredDistance = SQUARED(80);
        squaredDistance = SQUARED(dx) + SQUARED(dy);
        if ((maxSquaredDistance >= squaredDistance) && (p->homingTargetDistSq >= squaredDistance)) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                dy = -dy;
            }
            angle = Sprite_CalcVectorAngle(dy, dx);
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                angle = TRIG_WRAP_ANGLE((s32)TRIG_STEPS_PER_TURN - angle);
            }
            p->qHomingTargetX = qWorldX;
            p->qHomingTargetY = qWorldY;
            p->homingTargetDistSq = squaredDistance;
            p->homingTargetAngle = angle;
        }
    }
}

void Player_DestroyTasks(s16 playerId)
{
    PlayerActor *p;
    bool32 hadTasks;

    if (playerId < 0 || playerId >= MULTI_ROSTER_SIZE) {
        return;
    }

    p = &gPlayers[playerId];
    hadTasks = (p->coreTasks[0] != NULL || p->coreTasks[1] != NULL || p->coreTasks[2] != NULL);
    if (p->coreTasks[0] != NULL) {
        Tasks_Kill(p->coreTasks[0]);
        p->coreTasks[0] = NULL;
    }
    if (p->coreTasks[1] != NULL) {
        Tasks_Kill(p->coreTasks[1]);
        p->coreTasks[1] = NULL;
    }
    if (p->coreTasks[2] != NULL) {
        Tasks_Kill(p->coreTasks[2]);
        p->coreTasks[2] = NULL;
    }

    p->tagChargeTask = NULL;
    p->taskTagGatheredFx = 0;
    p->taskWaterRunFx = 0;
    p->taskItemStatusFx = 0;

    if (hadTasks && playerId != PLAYER_SLOT_A) {
        ModPartnerAi_DispatchTeardown(&gPartnerAiState, p, &gPlayers[p->identityBits.partnerIndex]);
    }
}

void PlayerControl_OnDestroy(TaskNode *t)
{
    PlayerTaskData *taskData = TASK_PAYLOAD(t);
    if (taskData != NULL && taskData->playerId >= 0 && taskData->playerId < MULTI_ROSTER_SIZE) {
        free(sPlayerLimbs[taskData->playerId]);
        sPlayerLimbs[taskData->playerId] = NULL;
        gPlayers[taskData->playerId].limbsDraw = NULL;
        gPlayers[taskData->playerId].limbCount = 0;
    }
}

void PlayerMp_RequestCharacterSelect(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    gLinkSioOutbox.handshake.packetId = 0x68FC;
    p->coreTasks[0]->entryFn = PlayerMp_TaskAwaitCharacterSelect;
}

void Player_OfferEnemyTarget(s32 x, s32 y)
{
    PlayerActor *p;
    s16 i;

    p = &gPlayers[PLAYER_SLOT_A];
    for (i = 0; i < 4; i++, p++) {
        bool32 cueOk = FALSE;
        if (((p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 5))
            && ModPartnerAi_DispatchEnemyCue(&gPartnerAiState, p, &gPlayers[p->identityBits.partnerIndex], &cueOk) && cueOk) {
            ModPartnerAi_DispatchTargetCue(&gPartnerAiState, p, &gPlayers[p->identityBits.partnerIndex], x, y);
        }
    }
    Player_OfferTarget(x, y);
}

void Player_OfferCheeseFetchTarget(s32 qWorldX, s32 qWorldY)
{
    PlayerActor *p;
    s16 i;

    p = &gPlayers[PLAYER_SLOT_A];
    for (i = 0; i < 4; i++, p++) {
        if ((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 4)) {
            Player_TrackCheeseTarget(p, qWorldX, qWorldY);
        }
    }
}

// Result:
// TRUE     : In water
// FALSE    : Not in water
// *outYPos : WaterEffectState's upper y-position
// TODO: WaterBox contains u16 values.
//       It is unlikely to cause problems, because maps would have to be huge,
//       but we may have to account for that.
//       Even so, the original Water_ContainsPoint() code taking s16 coords leads to
//       ranges effectively only being half as big as they could be,
//       because of signed vs. unsigned checks of the same integer width.
bool16 Water_ContainsPoint(CameraPosInt worldX, CameraPosInt worldY, s16 *outYPos)
{
    // TODO: waterRange type: (WaterBox *)
    u16 *waterRange;
    s16 i;
    s32 max;
    s16 rangeCount;

    rangeCount = gStageData.waterBoxCount;
    if (rangeCount == 0) {
        return FALSE;
    }

    waterRange = (u16 *)gStageData.waterBoxes;
    for (i = 0; i < rangeCount; i++, waterRange += 4) {
        if ((waterRange[0] < worldX) && (waterRange[2] > worldX)) {
            if (outYPos != NULL) {
                *outYPos = waterRange[1];
            }

            if ((waterRange[1] < worldY) && (waterRange[3] > worldY)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

bool32 PlayerSfx_Start(PlayerActor *p, u16 song)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStart(song);
        return TRUE;
    }
    return FALSE;
}

s32 PlayerSfx_StartOrKeep(PlayerActor *p, u16 song)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStartOrContinue(song);
        return TRUE;
    }
    return FALSE;
}

void PlayerSfx_Stop(PlayerActor *p, u16 song)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStop(song);
    }
}

bool32 Player_PlayEvent(PlayerActor *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    return (cue != 0) ? PlayerSfx_Start(p, cue) : FALSE;
}

bool32 Player_PlayOrContinueEvent(PlayerActor *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    return (cue != 0) ? (bool32)PlayerSfx_StartOrKeep(p, cue) : FALSE;
}

void Player_StopEvent(PlayerActor *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    if (cue != 0) {
        PlayerSfx_Stop(p, cue);
    }
}

/* R8: the player touched the ground from the air (the game plays nothing here). Several of the
   landing paths can run in one frame; the event starts once per frame. */
void Player_LandEvent(PlayerActor *p)
{
    static u32 sLandFrame[MULTI_ROSTER_SIZE];
    int idx = (int)(p - &gPlayers[0]);
    if (idx < 0 || idx >= MULTI_ROSTER_SIZE || sLandFrame[idx] == gFrameCounter + 1) {
        return;
    }
    sLandFrame[idx] = gFrameCounter + 1;
    Player_PlayEvent(p, MOD_SND_LAND, 0);
}

#include "platform/shared/misc_store.h"
#include "game/game.h"

extern const void *kDemoPlayRecordings[];
void DemoPlay_LoadInputTape(PlayerActor *p, s16 zoneIndex)
{
    const s32 BUFFER_SIZE = 0x1000;
    const void *demoInput = kDemoPlayRecordings[zoneIndex];
    size_t demoBytes = MiscStore_GetDemoSize(zoneIndex);
    void *inputBuffer = EwramHeap_Acquire(BUFFER_SIZE);
    CpuFill16(0, inputBuffer, BUFFER_SIZE);
    if (demoInput != NULL && demoBytes > 0) {
        if (demoBytes > (size_t)BUFFER_SIZE) {
            demoBytes = (size_t)BUFFER_SIZE;
        }
        memcpy(inputBuffer, demoInput, demoBytes);
    }

    p->replayBufStart = p->replayCursor = inputBuffer;
}

// // DemoPlay_LoadInputTape gets called on demo creation, but DemoPlay_ReleaseInputTape is not called when it is done.
void DemoPlay_ReleaseInputTape(PlayerActor *p)
{
    u16 *inputBuffer = p->replayBufStart;

    if (inputBuffer) {
        EwramHeap_Release(inputBuffer);
    }

    p->replayBufStart = NULL;
    p->replayCursor = NULL;
}

void Player_ReadDemoInput(PlayerActor *p)
{
    u16 prevInput;
    u16 newInput;
    u16 *cursor;

    cursor = p->replayCursor;
    newInput = *p->replayCursor;
    p->replayCursor = cursor += 1;

    if (p->moveState & MOVE_FLAG_IGNORE_INPUT) {
        p->heldKeys = 0;
        p->newKeys = 0;
    } else {
        prevInput = p->heldKeys;
        p->heldKeys = newInput;
        p->newKeys = newInput & ~prevInput;
    }
}

void PlayerFlight_StopLoopSfx(PlayerActor *p)
{
    /* the character's own fly entry (nothing when it has none) */
    Player_StopEvent(p, MOD_SND_FLY, 0);
}

void PlayerAnim_TaskDisplay(void)
{
    PlayerTaskData *ctrl = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p = &gPlayers[ctrl->playerId];

    if (p->identityBits.inputSource != 5) {
        PlayerAnim_UpdateBodyAnim(p, p->bodyDraw);
        PlayerAnim_RenderBody(ctrl->playerId);
        Player_UpdateBoxInForce(p); /* the shown pose's own collision box, or the move's (Step 3C2) */
        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            PlayerAnim_RenderLimbs(ctrl->playerId);
        }
        Player_TickStatusTimers(p);
        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            PlayerFx_UpdateShieldOverlay(p);
        }
    }
}

void PlayerControl_TaskStorePrevMoveState(void)
{
    PlayerTaskData *ctrl = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p;

    p = &gPlayers[ctrl->playerId];
    p->moveStateSnapshot = p->moveState;

    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
        if (p->identityBits.inputSource == 1) {
            MpSync_BuildSendPacket(p);
        }
    }
}

void Player_TrackCheeseTarget(PlayerActor *p, s32 qWorldX, s32 qWorldY)
{
    s32 dy;
    s32 dx;
    s32 distance;
    s32 max;
    s16 angle;
    s32 qPlayerWorldX = p->qWorldX;
    s32 qPlayerWorldY = p->qWorldY;

    dx = I(qWorldX - qPlayerWorldX);
    dy = I(qWorldY - qPlayerWorldY);
    max = SQUARED(120);
    distance = SQUARED(dx) + SQUARED(dy);
    if ((max >= distance) && (p->frontTargetDistSq >= distance)) {
        angle = Sprite_CalcVectorAngle(dy, dx);

        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            if ((angle <= 256) || (angle >= 768))
                return;
        } else {
            if ((angle >= 256) && (angle <= 768))
                return;
        }

        p->qFrontTargetX = qWorldX;
        p->qFrontTargetY = qWorldY;
        p->frontTargetDistSq = distance;
        p->reservedC2 = angle;
    }
}

void Player_TrackHomingTargetAround(PlayerActor *p, s32 qWorldX, s32 qWorldY)
{
    s32 dy;
    s32 dx;
    s32 distance;
    s32 max;
    s16 angle;
    s32 qPlayerWorldX = p->qWorldX;
    s32 qPlayerWorldY = p->qWorldY;

    dx = I(qWorldX - qPlayerWorldX);
    dy = I(qWorldY - qPlayerWorldY);
    max = SQUARED(120);
    distance = SQUARED(dx) + SQUARED(dy);

    if ((max >= distance) && (p->frontTargetDistSq >= distance)) {
        angle = Sprite_CalcVectorAngle(dy, dx);

        p->qHomingTargetX = qWorldX;
        p->qHomingTargetY = qWorldY;
        p->homingTargetDistSq = distance;
        p->homingTargetAngle = angle;
    }
}

void Player_EnterSpawnWait(PlayerActor *p)
{
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IGNORE_INPUT;

    if (gStageData.act == 2) {
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= MOVE_FLAGS_JUMPING;
        Player_ResizeToCurledHitbox(p);
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    } else {
        Player_ResizeToStandingHitbox(p);
        p->identityBits.animState = PAS_IDLE;
    }

    p->stateFn = PlayerState_SpawnWait;
    PlayerState_SpawnWait(p);
}

void PlayerState_SpawnWait(PlayerActor *p)
{
    s16 *unusedPtr;
    s16 unusedValue;
    u32 unusedFlags;
    void (*unusedCallback)(PlayerActor * p);

    if (!Player_EnforceStageBounds(p)) {
        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            Player_HandleGroundRunInput(p);
            Player_ApplySlopeGravity(p);
            Player_GroundSpeedToVelocity(p);
            Player_MoveByVelocity(p);
            Player_KeepGroundedOrFall(p);
        } else {
            PlayerAnim_UpdateJumpPhase(p);
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
        }
        if ((gStageData.stageState == STAGE_STATE_INTRO) || (gStageData.stageState == STAGE_STATE_WARPING) || (gStageData.stageState == STAGE_STATE_WAIT_START)) {
            p->stateFn = PlayerState_SpawnWait;
        } else {
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                p->hurtGraceFrames = 120;
            } else {
                p->hurtGraceFrames = 0;
            }

            p->moveState &= ~MOVE_FLAG_IGNORE_INPUT;
            if (p->moveState & MOVE_FLAG_IN_AIR) {
                p->stateFn = Player_EnterSpinFall;
            } else {
                ModPlayerState_Enter(p, "shared.ground");
            }
        }
    }
}





void PlayerTag_EnterBoostWalk(PlayerActor *p)
{
    if (p->moveState & MOVE_FLAG_IN_AIR) {
        p->rotation = 0;
    }

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    Player_ResizeToStandingHitbox(p);

    p->moveState |= (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED);
    p->identityBits.animState = PAS_RUN;

    p->dustSpawnCounter = 0;
    p->idleLookTimer = 30;
    p->identityBits.grindRailId = 0;
    Player_EnterStateNow(p, "shared.run_update");
}

void PlayerTag_StateBoostWalkTimed(PlayerActor *p)
{
    if (!PlayerTag_HandleChargeInput(p) && !Player_TryCrouchOrRoll(p) && !Player_TryGroundAttack(p)) {
        Player_HandleGroundRunInput(p);

        if (!Player_TryJump(p)) {
            Player_ApplySlopeGravity(p);
            if (!Player_EnforceStageBounds(p)) {
                Player_GroundSpeedToVelocity(p);
                Player_MoveByVelocity(p);
                Player_KeepGroundedOrFall(p);
                Player_SlipOnSteepSlope(p);

                if (--p->idleLookTimer == 0) {
                    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED);
                    Player_EnterStateNow(p, "shared.run");
                }
            }
        }
    }
}

void Player_HandleGroundRunInput(PlayerActor *p)
{
    s16 unusedValue;
    s16 anim;
    s16 pushAnim;
    s8 unusedSigned;
    s8 moveAnim;


    moveAnim = -1;
    if ((p->controlLockTimer == 0) && (DPAD_SIDEWAYS & p->heldKeys) != 0) {
        if (p->qSpeedGround > 0) {
            if (DPAD_RIGHT & p->heldKeys) {
                Player_AccelerateOnGround(p, 0);
            } else {
                moveAnim = Player_BrakeOnGround(p, 0);
            }
        } else if (p->qSpeedGround < 0) {
            if (DPAD_LEFT & p->heldKeys) {
                Player_AccelerateOnGround(p, 1);
            } else {
                moveAnim = Player_BrakeOnGround(p, 1);
            }
        } else {
            moveAnim = Player_StartMovingFromRest(p);
        }
    } else {
        moveAnim = Player_ApplyGroundFriction(p);
    }
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState) {
            if (p->identityBits.stateStep > 3U) {
                p->qSpeedGround = Q(7);
                if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                    p->qSpeedGround = -p->qSpeedGround;
                }
                p->identityBits.stateStep = 3;
            }

            switch (moveAnim) {
                case 16:
                case 17:
                    moveAnim = 0x12;
                    break;
                case 0:
                    moveAnim = 3;
                    break;
                case 8:
                    moveAnim = 9;
                    break;
            }
        }

        if (moveAnim != -1) {
            p->identityBits.animState = moveAnim;
        }
    }
    Player_CollideGroundWalls(p);
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if ((((MOVE_FLAG_PUSHING | MOVE_FLAG_IN_AIR) & p->moveState) == MOVE_FLAG_PUSHING) && !((p->rotation + 0x20) & 0xC0)) {
            if (((DPAD_RIGHT & p->heldKeys) && !(DPAD_RIGHT & p->newKeys))
                || ((DPAD_LEFT & p->heldKeys) && !(DPAD_LEFT & p->newKeys))) {
                if (!(MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState)) {
                    pushAnim = 0x21;
                    p->identityBits.animState = pushAnim;
                }
            } else {
                pushAnim = 0;
                p->identityBits.animState = pushAnim;
            }
        } else {
            anim = p->identityBits.animState;
            if ((anim != PAS_IDLE) && (anim != PAS_BRAKE_FAST) && (anim != PAS_BRAKE) && (anim != PAS_TAG_ACTION_IDLE) && (anim != PAS_TAG_ACTION_TURN) && (anim != PAS_TAG_ACTION_BRAKE_TURN) && (anim != PAS_TAG_ACTION_BRAKE)) {
                if (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState) {
                    p->identityBits.animState = PAS_TAG_ACTION_RUN;
                } else {
                    p->identityBits.animState = PAS_RUN;
                }
            }
        }
        if (p->moveStateSnapshot & 0x40) {
            p->moveState = (~MOVE_FLAG_PUSHING) & p->moveState;
        }
    }
}

// TODO: Fake-match!
void Player_AccelerateOnGround(PlayerActor *p, u16 toLeft)
{
    s16 dirSpeed;
    s32 toLeftShifted;
    s32 leftFlag;
    s32 accel;

    accel = p->qAcceleration;
    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->identityBits.animState = PAS_TAG_ACTION_RUN;
    } else {
        p->identityBits.animState = PAS_RUN;
    }

    toLeftShifted = toLeft << 0x10;
    leftFlag = toLeftShifted;
    if (leftFlag == 0) {
        dirSpeed = +p->qSpeedGround;
    } else {
        dirSpeed = -p->qSpeedGround;
    }

    if (dirSpeed < p->qTopSpeed) {
        dirSpeed += accel;
        if (dirSpeed > p->qTopSpeed) {
            dirSpeed = (u16)p->qTopSpeed;
        }
    } else {
        p->boostGauge += accel;
    }
    if (leftFlag == 0) {
        p->qSpeedGround = +dirSpeed;
        p->moveState &= ~MOVE_FLAG_FACING_LEFT;
    } else {
        p->qSpeedGround = -dirSpeed;
        p->moveState |= MOVE_FLAG_FACING_LEFT;
    }
}

s8 Player_BrakeOnGround(PlayerActor *p, s32 unused)
{
    s16 unusedValueA;
    s16 unusedValueB;
    s32 unusedWide;
    u16 curAnim;
    u16 unusedAnim;
    s16 brakedSpeed;
    u8 result;
    void (*unusedCallback)(PlayerActor * p);
    s16 qSpeed;

    result = 0xFF;
    qSpeed = ABS(p->qSpeedGround);
    brakedSpeed = qSpeed - p->qBrakeDeceleration;
    curAnim = p->identityBits.animState;
    if (curAnim >= PAS_BRAKE && curAnim <= PAS_TAG_ACTION_BRAKE) {
        result = (u8)curAnim;
    } else {
        if (brakedSpeed >= 512) {
            if (p->identityBits.stateStep > 3U) {
                result = 0x11;
            } else {
                if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
                    result = 0x12;
                } else {
                    result = 0x10;
                }
            }

            Player_PlayOrContinueEvent(p, MOD_SND_SKID, SFX_STOPPING);
        }
    }

    if (brakedSpeed > 0 && brakedSpeed < 512) {
        if ((((p->qSpeedGround < 0)) && (MOVE_FLAG_FACING_LEFT & p->moveState)) || ((p->qSpeedGround > 0) && !(MOVE_FLAG_FACING_LEFT & p->moveState))) {
            if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) && (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState)) {
                ModPlayerState_Enter(p, "tag.skid_turn_around");
            } else {
                ModPlayerState_Enter(p, "shared.skid_turn_around");
            }
        }
    }
    if (p->qSpeedGround < 0) {
        brakedSpeed = -brakedSpeed;
    }
    p->qSpeedGround = (s16)brakedSpeed;

    return result;
}

u8 Player_ApplyGroundFriction(PlayerActor *p)
{
    s16 qSpeed;

    if ((p->qSpeedGround == 0) && !((p->rotation + 0x20) & 0xC0)) {
        return 0U;
    }

    qSpeed = ABS(p->qSpeedGround);

    qSpeed -= ModChar_Friction(p); /* physics.friction */
    if (qSpeed < 0) {
        if (((p->rotation + 0x20) & 0xC0) == 0) {
            p->qSpeedGround = 0;
            p->idleLookTimer = 360;
            return 0U;
        }
    }

    if (p->qSpeedGround < 0) {
        qSpeed = -qSpeed;
    }
    p->qSpeedGround = qSpeed;
    return 8U;
}

s8 Player_StartMovingFromRest(PlayerActor *p)
{
    s8 result;
    s32 accel;
    u32 unusedFlags;
    void (*unusedCallback)(PlayerActor * p);

    accel = p->qAcceleration;
    if ((MOVE_FLAG_FACING_LEFT & p->moveState) != ((DPAD_RIGHT & p->heldKeys) >> 4)) {
        if (MOVE_FLAG_FACING_LEFT & p->moveState) {
            p->qSpeedGround = p->qSpeedGround - accel;
        } else {
            p->qSpeedGround = p->qSpeedGround + accel;
        }
        result = 8;

        Player_ResizeToStandingHitbox(p);
    } else {
        if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
            ModPlayerState_Enter(p, "tag.skid_turn_around");
        } else {
            ModPlayerState_Enter(p, "shared.skid_turn_around");
        }

        result = 8;
    }

    return result;
}

void Player_EnterGoalReached(PlayerActor *p)
{
    u32 unusedFlags;
    u8 *unusedPtr;
    u32 airborneFlag = ((-((s32)p->moveState & MOVE_FLAG_IN_AIR)) >> 31) & 4;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~MOVE_FLAG_OBJECT_CONTROLLED;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_EXITING_ACT);
    p->moveState |= airborneFlag;
    p->goalPoseDelay = 0x78;
    gStageData.stageState = STAGE_STATE_FINISHED;
    Player_ResizeToStandingHitbox(p);
    p->identityBits.grindRailId = 0;
    PlayerTag_AbortCharge(p);
    PlayerTag_AbortCharge(PLAYER_FROM_SLOT_A(PLAYER_SLOT_B));
    PlayerBoost_Cancel(p);
    p->moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
    p->stateFn = PlayerState_GoalAutoWalk;
    PlayerState_GoalAutoWalk(p);
}

void PlayerState_GoalAutoWalk(PlayerActor *p)
{
    s32 minScreenX;
    s32 maxScreenX;
    s16 screenX = I(p->qWorldX) - gCameraState.x;

    if ((uintptr_t)p < (uintptr_t)PLAYER_FROM_SLOT_A(PLAYER_SLOT_B)) {
        maxScreenX = (s32)DISPLAY_CENTER_X + 30;
        minScreenX = (s32)DISPLAY_CENTER_X + 10;
    } else {
        maxScreenX = (s32)DISPLAY_CENTER_X - 10;
        minScreenX = (s32)DISPLAY_CENTER_X - 30;
    }

    if ((s32)screenX < minScreenX) {
        p->newKeys = DPAD_RIGHT;
        p->heldKeys = DPAD_RIGHT;
    } else if ((s32)screenX > maxScreenX) {
        p->heldKeys = DPAD_LEFT;
        p->newKeys = DPAD_LEFT;
    } else {
        p->heldKeys = 0;
        p->newKeys = 0;
        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            if (p->qSpeedGround == 0) {
                p->identityBits.animState = PAS_IDLE;
            }
        }
    }
    if ((Player_EnforceStageBounds(p) << 0x10) == 0) {
        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            Player_HandleGroundRunInput(p);
            Player_ApplySlopeGravity(p);
            Player_GroundSpeedToVelocity(p);
            Player_MoveByVelocity(p);
            Player_KeepGroundedOrFall(p);
            p->identityBits.animState = PAS_RUN;
        } else {
            Player_ApplyAirSteering(p);
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            p->identityBits.animState = PAS_FALL;
            if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
                p->identityBits.animState = PAS_RUN;
                PlayerFlight_StopLoopSfx(p);
            }
        }
        p->stateFn = PlayerState_GoalAutoWalk;
    }
}

void Player_EnterGoalReachedRemote(PlayerActor *p)
{
    u32 unusedFlags;
    u8 *unusedPtr;
    u32 airborneFlag = ((-((s32)p->moveState & MOVE_FLAG_IN_AIR)) >> 31) & 4;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~MOVE_FLAG_OBJECT_CONTROLLED;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_EXITING_ACT);
    p->moveState |= airborneFlag;
    PlayerTag_AbortCharge(p);
    PlayerTag_AbortCharge(PLAYER_FROM_SLOT_A(PLAYER_SLOT_B));
    PlayerBoost_Cancel(p);
    p->moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
    gStageData.stageState = STAGE_STATE_FINISHED;
    p->goalPoseDelay = 0x78;
    Player_ResizeToStandingHitbox(p);
    p->stateFn = PlayerState_GoalCoast;
    PlayerState_GoalCoast(p);
}

void Player_EnterGoalVictoryPose(PlayerActor *p)
{
    s16 *unusedPtrA;
    s16 unusedValue;
    u8 *unusedPtrB;
    u8 recordActIndex;
    s32 resultBits;
    u32 gameMode;
    u16 time;
    StageSession *pStageData;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    PlayerTag_AbortCharge(p);
    PlayerTag_AbortCharge(PLAYER_FROM_SLOT_A(PLAYER_SLOT_B));
    PlayerBoost_Cancel(p);
    p->moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
    p->shieldFlags = 0;
    p->displayedShield = 0;
    p->moveState &= ~MOVE_FLAG_ON_ENTITY;
    p->touchedSprite = NULL;
    p->qLookShiftY = -0x320;
    if (p->identityBits.inputSource == 2) {
        PlayerActor *mainPlayer = &gPlayers[p->identityBits.partnerIndex];
        s32 targetX = I(mainPlayer->qWorldX) - 40;
        s32 minX = gCameraState.x + 16;
        s32 targetY;
        s32 footY;
        s32 deltaL;
        s32 deltaR;
        s32 floorDelta;

        Player_ResizeToStandingHitbox(p);
        p->moveState &= ~MOVE_FLAG_IN_AIR;
        if (targetX < minX) {
            targetX = minX;
        }
        p->qWorldX = Q(targetX);
        p->layer = mainPlayer->layer;
        targetY = I(mainPlayer->qWorldY) + mainPlayer->spriteOffsetY - p->spriteOffsetY;
        footY = targetY + p->spriteOffsetY;
        deltaL = Terrain_ScanSurfaceDistanceFar(footY, targetX - 2 - p->spriteOffsetX, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY);
        deltaR = Terrain_ScanSurfaceDistanceFar(footY, targetX + 2 + p->spriteOffsetX, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY);
        floorDelta = (deltaL < deltaR) ? deltaL : deltaR;
        if (p->spriteOffsetX > PLAYER_PLAIN_HALF_W) {
            /* a bottom wider than the original's: the points between the feet too (Step 3C2 item 5) */
            s32 a = targetX - 2 - p->spriteOffsetX, span = 2 * (2 + p->spriteOffsetX);
            s32 n = (span + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP;
            for (s32 i = 1; i < n; i++) {
                s32 d = Terrain_ScanSurfaceDistanceFar(footY, a + span * i / n, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY);
                floorDelta = MIN(floorDelta, d);
            }
        }
        if (floorDelta > -40 && floorDelta < 40) {
            targetY += floorDelta;
        }
        p->qWorldY = Q(targetY);
    }

    gameMode = ACTIVE_PLAY_MODE;
    if (gameMode == GAME_MODE_MP_MULTI_PACK) {
        resultBits = gStageData.vsOutcomes;
        resultBits >>= (gStageData.playerIndex * 2);
        resultBits &= 3;
        if (resultBits == 0) {
            p->identityBits.animState = PAS_STAGE_CLEAR_GOLD;
        } else {
            p->identityBits.animState = gameMode;
        }
    } else if ((gStageData.stageClock <= kGameMedalTimeThresholds[gStageData.mapId][0]) && (gStageData.hadTimeOver == 0)) {
        p->identityBits.animState = PAS_STAGE_CLEAR_GOLD;
        Player_PlayEvent(p, MOD_SND_VOICE_VICTORY_GOLD, 0);
    } else {
        p->identityBits.animState = PAS_STAGE_CLEAR;
        Player_PlayEvent(p, MOD_SND_VOICE_VICTORY, 0);
    }

    if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) && ModChar_HasAttackCompanion(p)) {
        if ((ACTIVE_PLAY_MODE != GAME_MODE_MP_MULTI_PACK) || (p->identityBits.animState == PAS_STAGE_CLEAR_GOLD)) {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
            if (p->identityBits.animState == PAS_STAGE_CLEAR) {
                Cheese_RequestAction(6U, p);
            } else {
                Cheese_RequestAction(7U, p);
            }
        }
    }
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        p->idleLookTimer = 30;
        p->stateFn = PlayerState_GoalVictoryPose;
        PlayerState_GoalVictoryPose(p);
        return;
    }
    MusManager_StopAndSuspend();
    if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL || ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
        u8 zone = gStageData.zone;
        if (gStageData.act == 7) {
            recordActIndex = 3;
        } else {
            recordActIndex = gStageData.act - 3;
        }

        if (ACTIVE_SAVE_PTR->bestTimes.entries[zone][recordActIndex][0].time > gStageData.stageClock) {
            StageAudio_PlaySong(BGM_TIME_ATTACK_CLEAR_2);
        } else {
            StageAudio_PlaySong(BGM_TIME_ATTACK_CLEAR_1);
        }
    } else if (gStageData.zone == 7) {
        StageAudio_PlaySong(BGM_FINAL_CLEAR);
    } else {
        u8 map = gStageData.mapId;
        if ((gStageData.stageClock <= kGameMedalTimeThresholds[map][0]) && (gStageData.hadTimeOver == 0)) {
            StageAudio_PlaySong(BGM_STAGE_CLEAR_GOLD);
        } else {
            StageAudio_PlaySong(BGM_STAGE_CLEAR);
        }
    }
    p->idleLookTimer = 30;
    p->stateFn = PlayerState_GoalVictoryPose;
    PlayerState_GoalVictoryPose(p);
}

void Player_EnterGoalRunOffRight(PlayerActor *p)
{
    u32 unusedFlags;
    u8 *unusedPtr;
    u32 airborneFlag;
    PlayerTag_AbortCharge(p);
    airborneFlag = ((-((s32)p->moveState & MOVE_FLAG_IN_AIR)) >> 31) & 4;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_EXITING_ACT);
    p->moveState |= airborneFlag;
    p->moveState &= ~MOVE_FLAG_FACING_LEFT;
    gStageData.stageState = STAGE_STATE_FINISHED;
    Player_ResizeToStandingHitbox(p);
    p->stateFn = PlayerState_GoalRunOffRight;
    PlayerState_GoalRunOffRight(p);
}

void PlayerState_GoalRunOffRight(PlayerActor *p)
{
    p->heldKeys = DPAD_RIGHT;
    p->newKeys = DPAD_RIGHT;

    if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
        Player_HandleGroundRunInput(p);
        Player_ApplySlopeGravity(p);
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_KeepGroundedOrFall(p);
    } else {
        Player_ApplyAirSteering(p);
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        p->identityBits.animState = PAS_FALL;

        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            p->identityBits.animState = PAS_RUN;
            PlayerFlight_StopLoopSfx(p);
        }
    }

    p->stateFn = PlayerState_GoalRunOffRight;
}



void Player_ApplyJumpImpulse(PlayerActor *p, s32 jumpSpeed)
{
    PlayerDrawBlock *playerSprite;
    u8 launchAngle;

    jumpSpeed = ModLoader_ScaleJumpImpulse(jumpSpeed);
    jumpSpeed = ModChar_ScaleJumpImpulse(p, jumpSpeed);
    launchAngle = p->rotation - 0x40;
    p->qSpeedAirX += I(jumpSpeed * (COS_AS_Q8(launchAngle * 4)));
    p->qSpeedAirY += I(jumpSpeed * (SIN_AS_Q8(launchAngle * 4)));
    p->identityBits.launchedIntoAir = 0;
    Player_PlayOrContinueEvent(p, MOD_SND_JUMP, SFX_JUMP);

    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
}





void PlayerGimmick_JumpOffGrindRail(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    u8 v;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IN_AIR;
    Player_SetStandingHitbox(p);
    p->identityBits.animState = PAS_LAUNCH_FORWARD;
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->rotation - 0x40;
    p->qSpeedAirX += ((COS_AS_Q8(v * 4) * 39) >> 3);
    p->qSpeedAirY += ((SIN_AS_Q8(v * 4) * 39) >> 3);

    p->identityBits.launchedIntoAir = 1;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void PlayerGimmick_JumpOffGrindRailWithAmy(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    u8 v;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IN_AIR;
    Player_SetStandingHitbox(p);
    p->identityBits.animState = PAS_SONIC_GRIND_WITH_AMY_EXIT;
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->rotation - 0x40;
    p->qSpeedAirX += ((COS_AS_Q8(v * 4) * 39) >> 3);
    p->qSpeedAirY += ((SIN_AS_Q8(v * 4) * 39) >> 3);

    p->identityBits.launchedIntoAir = 1;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void PlayerGimmick_LaunchFromIceSlide(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    u32 unusedFlags;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_IN_AIR;
    Player_SetStandingHitbox(p);
    p->identityBits.launchedIntoAir = 1;

    p->identityBits.animState = PAS_LAUNCH_FORWARD;
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->qSpeedAirX < Q(0.00)) {
        p->qSpeedAirX = -Q(5);
    } else {
        p->qSpeedAirX = +Q(5);
    }
    p->qSpeedAirY = -Q(7);

    p->qWorldX += p->qSpeedAirX;
    p->qWorldY += p->qSpeedAirY;

    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_EnterForcedSpinJump(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    s32 jumpSpeed;
    u32 unusedFlags;
    u8 *unusedPtr;
    u8 v;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAGS_JUMPING;
    Player_SetCurledHitbox(p);

    if (ABS(p->qSpeedAirX) < 0x140) {
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    } else {
        p->identityBits.animState = PAS_SPIN_JUMP_FAST;
    }

    if (p->moveState & MOVE_FLAG_UNDERWATER) {
        jumpSpeed = 0x2A0;
    } else {
        jumpSpeed = 0x4E0;
    }

    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->rotation - 0x40;
    p->qSpeedAirX += ((COS_AS_Q8(v * 4) * jumpSpeed) >> 8);
    p->qSpeedAirY += ((SIN_AS_Q8(v * 4) * jumpSpeed) >> 8);
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_EnterItemBoxRebound(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    s32 jumpSpeed;
    u32 unusedFlags;
    u8 *unusedPtr;
    u8 v;
    s32 qSpeed;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAGS_JUMPING;
    Player_SetCurledHitbox(p);

    if (ABS(p->qSpeedAirX) < 0x140) {
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    } else {
        p->identityBits.animState = PAS_SPIN_JUMP_FAST;
    }

    if (p->moveState & MOVE_FLAG_UNDERWATER) {
        jumpSpeed = 0x2A0;
    } else {
        jumpSpeed = 0x4E0;
    }

    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->rotation - 0x40;
    p->qSpeedAirX += ((COS_AS_Q8(v * 4) * jumpSpeed) >> 8);
    p->qSpeedAirY += ((SIN_AS_Q8(v * 4) * jumpSpeed) >> 8);
    p->qSpeedAirY >>= 2;
    p->qSpeedAirY += p->qSpeedAirY >> 2;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_EnterSpinAirborne(PlayerActor *p)
{
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAGS_JUMPING;
    Player_ResizeToCurledHitbox(p);

    if (ABS(p->qSpeedAirX) < Q(1.25)) {
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    } else {
        p->identityBits.animState = PAS_SPIN_JUMP_FAST;
    }

    {
        PlayerDrawBlock *playerSprite = p->bodyDraw;
        playerSprite->s.frameFlags &= ~0x4000;
    }

    Player_EnterStateNow(p, "shared.airborne_update_no_tag_charge");
}

void Player_EnterSurfaceLaunchUp(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    s32 jumpSpeed;
    u32 unusedFlags;
    u8 *unusedPtr;
    u8 v;
    s32 qSpeed;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~MOVE_FLAG_ON_ENTITY;
    p->moveState |= MOVE_FLAG_IN_AIR;
    Player_ResizeToStandingHitbox(p);

    p->identityBits.animState = PAS_JUMP;

    if (p->moveState & MOVE_FLAG_UNDERWATER) {
        jumpSpeed = 0x2A0;
    } else {
        jumpSpeed = 0x4E0;
    }

    v = p->rotation - 0x40;
    p->qSpeedAirX += ((COS_AS_Q8(v * 4) * jumpSpeed) >> 8);
    p->qSpeedAirY += ((SIN_AS_Q8(v * 4) * jumpSpeed) >> 8);
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    Player_EnterStateNow(p, "shared.launched_air_update");
}


void PlayerGimmick_JumpInWaterfall(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    s32 jumpSpeed;
    u32 unusedFlags;
    u8 *unusedPtr;
    u8 v;
    s32 qSpeed;
    s32 theta;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~MOVE_FLAG_ON_ENTITY;
    p->moveState |= MOVE_FLAG_IN_AIR;
    Player_ResizeToStandingHitbox(p);

    p->identityBits.animState = PAS_ROLL;

    theta = 768;
    jumpSpeed = 0x4E0;
    p->qSpeedAirX += ((COS_AS_Q8(theta) * jumpSpeed) >> 8);
    p->qSpeedAirY += ((SIN_AS_Q8(theta) * jumpSpeed) >> 8);
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    p->stateFn = PlayerGimmick_StateWaterfallAirborne;
    PlayerGimmick_StateWaterfallAirborne(p);
}

void PlayerGimmick_EnterBouncyBarLaunch(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;
    s32 unusedSpeedC;
    s32 unusedJumpSpeed;
    s32 tagChargedFlag;
    u8 v;

    tagChargedFlag = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT);

    p->moveState |= (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_IN_AIR);
    p->moveState |= tagChargedFlag;

    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;
    p->idleLookTimer = 0xa;

    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->identityBits.animState = PAS_JUMP;
        p->stateFn = PlayerGimmick_StateBouncyBarRise;
        PlayerGimmick_StateBouncyBarRise(p);
    }
}

void PlayerGimmick_StateBouncyBarRise(PlayerActor *p)
{
    if (!PlayerTag_HandleChargeInput(p)) {
        if ((p->identityBits.animPattern == 0) && ((s32)p->qSpeedAirY >= 0)) {
            p->identityBits.animPattern = 1;
        } else if (p->identityBits.animPattern == 1) {
            if (0x4000 & p->bodyDraw->s.frameFlags) {
                p->bodyDraw->s.frameFlags &= ~0x4000;
                p->identityBits.animPattern = 2;
            }
        }
        Player_ApplyAirSteering(p);

        if (!Player_EnforceStageBounds(p)) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);

            if (--p->idleLookTimer == 0) {
                p->stateFn = Player_EnterLaunchUp;
            }
        }
    }
}


void Player_EnterLaunchUp(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s32 tagChargedFlag;
    u8 v;

    tagChargedFlag = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT);

    p->moveState |= (MOVE_FLAG_IN_AIR);
    p->moveState |= tagChargedFlag;

    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->identityBits.animState = PAS_JUMP;
        Player_EnterStateNow(p, "shared.launched_air_update");
    }
}

void Player_EnterLaunchDiagonal(PlayerActor *p)
{
    PlayerDrawBlock *playerSprite;
    s32 tagChargedFlag;
    u8 v;

    tagChargedFlag = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT);

    p->moveState |= (MOVE_FLAG_IN_AIR);
    p->moveState |= tagChargedFlag;

    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        s32 qSpeed = p->qSpeedAirY;
        p->qSpeedAirY = -qSpeed;
    }

    p->identityBits.launchedIntoAir = 1;
    p->identityBits.animPattern = 0;
    playerSprite = p->bodyDraw;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->identityBits.animState = PAS_LAUNCH_FORWARD;
        Player_EnterStateNow(p, "shared.launched_airborne_update");
    }
}

void PlayerGimmick_EnterDashRingSideways(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IN_AIR;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_SPECIAL_LOCOMOTION);
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_LAUNCH_DASH;
    p->identityBits.animPattern = 0;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}

void PlayerGimmick_EnterDashRingUp(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IN_AIR;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_SPECIAL_LOCOMOTION);
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_JUMP;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_EnterDashRingDown(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState |= MOVE_FLAG_IN_AIR;
    p->moveState |= (MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_SPECIAL_LOCOMOTION);
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_FALL;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}

void PlayerGimmick_EnterCapsuleSwitchBounce(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT);
    p->moveState |= MOVE_FLAG_IN_AIR;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->identityBits.animState = PAS_CAPSULE_BOUNCE;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}



















// TODO: Fake-match!






typedef struct { u8 lowNibble : 4; u8 highNibble : 4; } PlayerMpTeleportNibbles;

// (90.44%) https://decomp.me/scratch/FrTJ0
void PlayerMp_StateTeleportAwaitSync(PlayerActor *p)
{
    s32 targetId;
    u32 newMoveState;
    u8 slot;
    s32 selfId;
    s32 lowNibble;
    s32 gravityBit;

    if (++p->idleLookTimer > 0x1F) {
        p->qLookShiftY = 0;
        newMoveState = (p->moveState & ~((MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_PUSHING))) | MOVE_FLAG_IN_AIR;
        p->moveState = newMoveState;
        if (newMoveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
        return;
    }
    if (gMpLinkSyncSession.connectedMask != gMpLinkSyncSession.teleportSeenMask) {
        return;
    }

    for (slot = 0; slot < 4; slot++) {
        if (p == &gPlayers[slot]) {
            selfId = slot;
            break;
        }
    }

    targetId = (2 & selfId) | (1 & ~(selfId & 1));
    if (!((gMpLinkSyncSession.connectedMask >> targetId) & 1)) {
        targetId &= 1;
    }
    if ((gMpLinkSyncSession.teleportSeenMask >> targetId) & 1) {
        if (((gMpLinkSyncSession.teleportFlagBits >> (targetId + 4)) & 1) && ((gMpLinkSyncSession.teleportFlagBits >> (selfId + 4)) & 1)) {
            u8 val;
            p->teleportDest.x = I(gPlayers[targetId].qWorldX);
            p->teleportDest.y = I(gPlayers[targetId].qWorldY);
            val = BIT_EXTRACT(gMpLinkSyncSession.teleportFlagBits, targetId);
            p->teleportDestFlags = (p->teleportDestFlags & -0x10) | val;
            gravityBit = ((gPlayers[targetId].moveState >> 16) & 0x1) << 4;
            lowNibble = p->teleportDestFlags & 0xF;
        } else {
            u8 ownLayer;
            p->teleportDest.x = I(p->qWorldX);
            p->teleportDest.y = I(p->qWorldY);
            ownLayer = p->layer;
            ((PlayerMpTeleportNibbles *)&p->teleportDestFlags)->lowNibble = ownLayer;
            gravityBit = ((p->moveState >> 16) & 0x1) << 4;
            lowNibble = p->teleportDestFlags & 0xF;
        }
        p->teleportDestFlags = (s8)(lowNibble | gravityBit);
    }
    p->idleLookTimer = 0;
    p->stateFn = PlayerMp_StateTeleportCountdown;
}

void PlayerMp_TeleportToDestination(PlayerActor *p)
{
    p->qWorldX = Q((u16)p->teleportDest.x);
    p->qWorldY = Q((u16)p->teleportDest.y);
    p->layer = (u8)((u32)(p->teleportDestFlags << 0x1C) >> 0x1C);

    if (0xF0 & p->teleportDestFlags) {
        p->moveState |= MOVE_FLAG_GRAVITY_FLIPPED;
    } else {
        p->moveState &= ~MOVE_FLAG_GRAVITY_FLIPPED;
    }

    p->hurtGraceFrames = DURATION_FRAMES(0, 2);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    p->qLookShiftY = 0;
    gMpLinkSyncSession.teleportSeenMask = 0;
    gMpLinkSyncSession.teleportFlagBits = 0;

    if (&gPlayers[gStageData.playerIndex] == p) {
        gCameraState.x = I(p->qWorldX) - DISPLAY_CENTER_X;
        gCameraState.targetX = gCameraState.x;
        gCameraState.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCameraState.targetY = gCameraState.y;
    }
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
}



void PlayerDeath_EnterDying(PlayerActor *p)
{
    PlayerActor *partner;

    if (!ModEvent_PlayerDeath(p)) {
        return; /* a mod cancelled the death */
    }
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;

    p->moveState &= ~(MOVE_FLAG_ON_ENTITY | MOVE_FLAG_FACING_LEFT);
    p->moveState &= ((u32)~MOVE_FLAG_OBJECT_CONTROLLED);
    p->moveState |= MOVE_FLAG_DEAD;
    Player_SetStandingHitbox(p);
    p->identityBits.animState = PAS_DEATH;
    p->shieldFlags = 0;
    p->displayedShield = 0;
    p->starPowerFrames = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qLookShiftY = 0;
    p->hurtGraceFrames = DURATION_FRAMES(0, 2);

    PlayerTag_AbortCharge(p);
    p->moveState &= ~MOVE_FLAG_TAG_PAIRED;
    Player_PlayEvent(p, MOD_SND_DEATH, SFX_HIT_WITH_NO_RINGS);
    Player_PlayEvent(p, MOD_SND_VOICE_DEATH, 0);
    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
        if (p->identityBits.inputSource == 1) {
            partner = &gPlayers[p->identityBits.partnerIndex];
            if (!(partner->moveState & MOVE_FLAG_DEAD)) {
                Player_StartDeathWithLeader(partner);
            }
            MpSync_QueuePartnerDeathEvent();
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
                MpSync_QueueSetLivesEvent(gStageData.lives);
            }
        }
    }
    Player_EnterStateNow(p, "shared.death_update");
}

#define PLAYER_RESET_FOR_RESPAWN(_player)                                                                                                       \
    (_player)->moveState = MOVE_FLAG_IGNORE_INPUT;                                                                                         \
    (_player)->qWorldX = Q(gStageData.spawnPosX);                                                                                           \
    (_player)->qWorldY = Q(gStageData.spawnPosY);                                                                                           \
    (_player)->qSpeedAirX = 0;                                                                                                             \
    (_player)->qSpeedAirY = 0;                                                                                                             \
    (_player)->qSpeedGround = 0;                                                                                                           \
    (_player)->identityBits.boostEngaged = 0;                                                                                                \
    (_player)->boostGauge = 0;                                                                                                     \
    (_player)->layer = PLAYER_LAYER_ID_BACK;                                                                                                  \
    (_player)->tagInputElapsed = 0;                                                                                                \
    (_player)->tagChargeElapsed = 0;                                                                                               \
    (_player)->tagJoinTimer = 0;                                                                                                                  \
    (_player)->qSpinRevSpeed = 0;                                                                                                      \
    (_player)->ringCollectBlocked = 0;                                                                                                                  \
    (_player)->hurtGraceFrames = 0;                                                                                                     \
    (_player)->starPowerFrames = 0;                                                                                                       \
    (_player)->controlLockTimer = 0;                                                                                                                  \
    (_player)->boostGauge = 0;                                                                                                     \
    (_player)->idleLookTimer = 0;                                                                                                      \
    (_player)->cheeseLendTimer = 0;                                                                                                                  \
    (_player)->reserved59 = 0;                                                                                                                  \
    (_player)->dustSpawnCounter = 0;                                                                                                                  \
    (_player)->sfxTimer = 0;                                                                                                                  \
    (_player)->speedShoesFrames = 0;                                                                                                           \
    (_player)->slowItemFrames = 0;                                                                                                          \
    (_player)->timerConfusion = 0;                                                                                                                  \
    (_player)->reserved64 = 0;                                                                                                                  \
    (_player)->timerInvisibility = 0;                                                                                                                  \
    (_player)->reserved68 = 0;

void PlayerPhys_MpDeathSync(void)
{
    MpSync_QueuePartnerDeathEvent();
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        MpSync_QueueSetLivesEvent(gStageData.lives);
    }
}

void PlayerPhys_PlayerDeathDone(PlayerActor *p)
{
    PlayerActor *partner;
    u32 temp_r0;

    partner = &gPlayers[p->identityBits.partnerIndex];
    if (p->identityBits.inputSource == 2) {
        if (((s32)partner->hurtGraceFrames > 0) && (ACTIVE_PLAY_MODE == PLAY_MODE_SOLO)) {
            return;
        }
        if ((ACTIVE_PLAY_MODE == PLAY_MODE_SOLO) && (gStageData.lives == 0) && (partner->moveState & MOVE_FLAG_DEAD)) {
            return;
        }
        p->qSpeedGround = 0;
        p->qSpeedAirY = 0;
        p->qSpeedAirX = 0;
        p->qWorldX = partner->qWorldX;
        p->qWorldY = partner->qWorldY;
        p->layer = partner->layer;
        p->hurtGraceFrames = 0x78;
        p->airLeft = 0xE;
        p->airTickTimer = 0x3C;
        temp_r0 = p->moveState & ~MOVE_FLAG_DEAD;
        p->moveState = temp_r0;
        p->moveState = (temp_r0 & ~MOVE_FLAG_GRAVITY_FLIPPED) | (partner->moveState & MOVE_FLAG_GRAVITY_FLIPPED);
        ModPlayerState_Enter(p, "shared.ground");
        return;
    }

    if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL) {
        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        MainMenu_Create(0, 2);
        return;
    }

    if (ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        MainMenu_Create(0, 3);
        return;
    }

    if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
        if (gStageData.lives == 0) {
            if (gStageData.act != 9) {
                GameOver_Create();
            }
            goto block_22;
        } else if (gStageData.act == 9) {
        block_22:
            p->stateFn = PlayerState_Halted;
            return;
        }
        gStageData.lives--;
            ModEvent_LifeLoss(p);
        if (((u32)gStageData.zone < 7) && ((u32)gStageData.act > 2U) && ((u32)gStageData.act < 7)) {
            gStageData.actSpKeyTaken = 0;
        }
        partner = &gPlayers[p->identityBits.partnerIndex];
        if (partner->identityBits.inputSource == 2) {
            partner->hurtGraceFrames = 0;
        }
        SceneSwitch_ResetToCallback(&StageEntry_RespawnPlayers, 0);
        return;
    }
    if (gStageData.stageState == STAGE_STATE_FINISHED) {
        p->hurtGraceFrames = DURATION_FRAMES(0, 0.5);
        return;
    }

    PLAYER_RESET_FOR_RESPAWN(p);
    p->airLeft = 14;
    p->airTickTimer = 60;

    gStageData.arenaRecheckPending = 1;
    p->stateFn = Player_EnterSpawnWait;
    if (p->identityBits.inputSource == 1) {
        gStageData.ringCount = 1;
    }
    gStageData.ringSyncCooldown = 7;
    MPlayStop(&gMPlayInfo_SE1);
    MPlayStop(&gMPlayInfo_SE2);
    MPlayStop(&gMPlayInfo_SE3);
    partner = &gPlayers[p->identityBits.partnerIndex];
    if (partner->identityBits.inputSource == 2) {
        PLAYER_RESET_FOR_RESPAWN(partner);
        p->airLeft = 14; // TODO: Should these not be set to partner->?
        p->airTickTimer = 60;
        partner->stateFn = Player_EnterSpawnWait;
    }
    gCameraState.x = gCameraState.targetX = gStageData.spawnPosX - DISPLAY_CENTER_X;
    gCameraState.y = gCameraState.targetY = gStageData.spawnPosY - DISPLAY_CENTER_Y;
}


void Player_StartDeathWithLeader(PlayerActor *p)
{
    PlayerActor *partner;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    PlayerTag_AbortCharge(p);

    p->moveState &= ((u32)~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_TAG_PAIRED));
    p->moveState &= ~(MOVE_FLAG_ON_ENTITY | MOVE_FLAG_FACING_LEFT);
    p->moveState |= MOVE_FLAG_DEAD;
    p->identityBits.animState = PAS_DIED_WITH_PARTNER;
    p->shieldFlags = 0;
    p->displayedShield = 0;
    p->starPowerFrames = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;

    if ((gStageData.stageClock == (COURSE_TIME_LIMIT - 1)) && (gStageData.disableTimeLimit == 0)) {
        // TODO: You get longer invulnerability when you reached the max timer?
        p->hurtGraceFrames = DURATION_FRAMES(0, 10);
    } else {
        p->hurtGraceFrames = DURATION_FRAMES(0, 2);
    }

    Player_EnterStateNow(p, "shared.partner_death_update");
}

void PlayerPhys_PartnerDeathDone(PlayerActor *p)
{
    if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL || ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        MainMenu_Create(0, 2);
        return;
    }

    if (ACTIVE_PLAY_MODE != GAME_MODE_MP_MULTI_PACK) {
        if ((gStageData.lives == 0) && (gStageData.act != 9)) {
            GameOver_Create();
            p->stateFn = PlayerState_Halted;
            return;
        } else {
            gStageData.lives--;
            ModEvent_LifeLoss(p);
            SceneSwitch_ResetToCallback(StageEntry_RespawnPlayers, 0);
            return;
        }
    }

    MPlayStop(&gMPlayInfo_SE1);
    MPlayStop(&gMPlayInfo_SE2);
    MPlayStop(&gMPlayInfo_SE3);

    if (p->identityBits.inputSource == 1) {
        gStageData.ringCount = 1;
    }

    gStageData.ringSyncCooldown = 7;

    PLAYER_RESET_FOR_RESPAWN(p);

    p->airLeft = 14;
    p->airTickTimer = 60;
    gStageData.arenaRecheckPending = 1;

    p->stateFn = Player_EnterSpawnWait;

    gCameraState.x = gStageData.spawnPosX;
    gCameraState.y = gStageData.spawnPosY;
}



void Player_FreezeInHitPose(PlayerActor *p)
{
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    PlayerTag_AbortCharge(p);
    p->moveState &= ~MOVE_FLAG_TAG_PAIRED;
    if (p->identityBits.animState != PAS_HURT) {
        p->identityBits.animState = PAS_HURT;
    }
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    p->stateFn = PlayerState_HeldByObject;
}

void PlayerGimmick_StartGrinding(PlayerActor *p)
{
    PlayerActor *partner;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState = (p->moveState & ~MOVE_FLAGS_JUMPING) | MOVE_FLAG_GRINDING;
    Player_ResizeToStandingHitbox(p);

    partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
    (void)partner;
    {
        s16 grindAnim;
        if (ModChar_PlayerSlot(p, MOD_SLOT_GRINDING_NEUTRAL, &grindAnim, NULL)
            && ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_2, grindAnim)) {
            p->identityBits.animState = PAS_SONIC_GRIND_WITH_AMY;
        } else {
            p->identityBits.animState = (PlayerAnimStateId)ModChar_PlayerSlotState(p, MOD_SLOT_GRINDING_NEUTRAL);
        }
    }

    if (p->qSpeedAirX > -Q(1) && p->qSpeedAirX < +Q(1)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedGround = -Q(1);
        } else {
            p->qSpeedGround = +Q(1);
        }
    } else {
        p->qSpeedGround = p->qSpeedAirX;
    }

    p->layer = PLAYER_LAYER_ID_FRONT;
    p->identityBits.grindRailId = p->gimmickArg;
    p->identityBits.launchedIntoAir = 0;
    p->dustSpawnCounter = 0;
    PlayerSfx_Start(p, SFX_GRINDING);
    p->stateFn = PlayerGimmick_StateGrinding;
    PlayerGimmick_StateGrinding(p);
}

void PlayerGimmick_StateGrinding(PlayerActor *p)
{
    s8 dir;

    if (p->moveState & MOVE_FLAG_IN_AIR) {
        PlayerSfx_Stop(p, SFX_GRINDING);
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    } else {
        Player_ApplyGrindSlopeAndInput(p);
        if (Player_EnforceStageBounds(p)) {
            return;
        }
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_GrindBounceOffWall(p);
        dir = +1;
        if (p->qSpeedGround < 0) {
            dir = -1;
        }
        if (dir < 0) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        }

        if (Player_TryJump(p) != 0) {
            p->moveState &= ~MOVE_FLAG_GRINDING;
            PlayerSfx_Stop(p, SFX_GRINDING);
            p->layer = PLAYER_LAYER_ID_BACK;
            p->identityBits.reserved2CBit0 = 0;
            return;
        } else {
            PlayerFx_UpdateGrindSparks(p);
            Player_KeepGroundedOrFall(p);
            if ((p->qSpeedGround == 0) && (p->rotation == 0)) {
                p->layer = PLAYER_LAYER_ID_BACK;
                p->identityBits.reserved2CBit0 = 0;
                PlayerSfx_Stop(p, SFX_GRINDING);
                p->moveState &= ~MOVE_FLAG_GRINDING;
                Player_SetStandingHitbox(p);
                p->identityBits.animState = PAS_FALL;
                ModPlayerState_Enter(p, "shared.airborne_keep_anim");
                return;
            }
        }
    }

    PlayerTag_HandleChargeInput(p);
    if (MOVE_FLAG_GRINDING & p->moveState) {
        if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
            p->layer = PLAYER_LAYER_ID_BACK;
            PlayerSfx_Stop(p, SFX_GRINDING);
            p->moveState &= ~MOVE_FLAG_GRINDING;
            p->moveState |= MOVE_FLAG_IN_AIR;
            ModPlayerState_Enter(p, "tag.jump_hold");
        }
    }

    p->identityBits.reserved2CBit0 = 0;
}

void PlayerGimmick_SpringLaunchFast(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u32 curMoveState;

    PlayerGimmick_ApplySpringVelocity(p);
    curMoveState = p->moveState;
    if (curMoveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (curMoveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        bodySprite = p->bodyDraw;
        bodySprite->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.animState = PAS_LAUNCH_FORWARD;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");
    if ((PlayerTag_HandleChargeInput(p) << 0x10) == 0) {
        PlayerAnim_UpdateJumpPhase(p);
        Player_ApplyAirSteering(p);
        if ((Player_EnforceStageBounds(p) << 0x10) == 0) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);
        }
    }
}

void PlayerGimmick_SpringLaunchDownward(PlayerActor *p)
{
    PlayerGimmick_ApplySpringVelocity(p);
    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        p->bodyDraw->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.animState = PAS_FALL;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");
    if ((PlayerTag_HandleChargeInput(p) << 0x10) == 0) {
        PlayerAnim_UpdateJumpPhase(p);
        Player_ApplyAirSteering(p);
        if ((Player_EnforceStageBounds(p) << 0x10) == 0) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);
        }
    }
}

void PlayerGimmick_SpringLaunchFastHammerBoost(PlayerActor *p)
{
    PlayerGimmick_ApplySpringVelocity(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->identityBits.animState = PAS_LAUNCH_FORWARD;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");

    if (!PlayerTag_HandleChargeInput(p)) {
        PlayerAnim_UpdateJumpPhase(p);
        Player_ApplyAirSteering(p);
        if (!Player_EnforceStageBounds(p)) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);
        }
    }
}

void PlayerGimmick_SpringLaunchDownwardHammerBoost(PlayerActor *p)
{
    PlayerGimmick_ApplySpringVelocity(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->identityBits.animState = PAS_FALL;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");

    if (!PlayerTag_HandleChargeInput(p)) {
        PlayerAnim_UpdateJumpPhase(p);
        Player_ApplyAirSteering(p);
        if (!Player_EnforceStageBounds(p)) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);
        }
    }
}

void PlayerGimmick_ApplySpringVelocity(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    s16 qSpeedFactorX;
    s32 powerIndex;
    s16 qSpeedFactorY;
    u32 moveState;
    u32 direction;
    u8 springParams;

    springParams = p->gimmickArg;
    direction = springParams >> 4;
    powerIndex = 0xF & springParams;
    moveState = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT);
    p->moveState |= MOVE_FLAG_IN_AIR;
    p->moveState |= moveState;
    qSpeedFactorX = kSpringLaunchVectors[direction][0];
    qSpeedFactorY = kSpringLaunchVectors[direction][1];

    if (MOVE_FLAG_GRAVITY_FLIPPED & p->moveState) {
        qSpeedFactorY = -qSpeedFactorY;
    }

    if (qSpeedFactorX != 0) {
        p->qSpeedAirX = (qSpeedFactorX * kSpringLaunchSpeeds[powerIndex]) >> 4;
        if (p->qSpeedAirX < 0) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        } else if (p->qSpeedAirX > 0) {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        }
    }

    if (qSpeedFactorY != 0) {
        p->qSpeedAirY = (qSpeedFactorY * kSpringLaunchSpeeds[powerIndex]) >> 4;
    }
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->identityBits.launchedIntoAir = 1;
    p->identityBits.animPattern = 0;
    p->identityBits.grindRailId = 0;
}

void PlayerGimmick_StartSpringRise(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    s16 qSpeedFactorX;
    s32 unusedPowerIndex;
    s16 qSpeedFactorY;
    u32 moveState;
    u32 unusedDirIndex;
    u8 unusedSpringParams;

    moveState = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_ON_ENTITY);
    p->touchedSprite = NULL;
    p->moveState |= MOVE_FLAG_IN_AIR;
    p->moveState |= moveState;
    Player_ResizeToStandingHitbox(p);

    p->identityBits.grindRailId = 0;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState &= ~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING);
        p->moveState |= MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        p->bodyDraw->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
    } else {
        p->identityBits.animState = PAS_JUMP;
        p->identityBits.animPattern = 0;
        Player_EnterStateNow(p, "shared.launched_air_update");
    }
}

void PlayerGimmick_LaunchFromRamp(PlayerActor *p, s16 qAddSpeedX, s16 qAddSpeedY)
{
    PlayerDrawBlock **bodySpritePtr;
    PlayerDrawBlock *bodySprite;
    PlayerDrawBlock *chargedBodySprite;
    u32 moveState;
    u32 curMoveState;
    u8 *unusedPtr;

    moveState = p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED;
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_ON_ENTITY);
    p->touchedSprite = NULL;
    p->moveState |= (MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
    p->moveState |= moveState;
    bodySpritePtr = &p->bodyDraw;
    bodySprite = *bodySpritePtr;
    bodySprite->s.frameFlags &= ~0x4000;
    p->qSpeedAirX += qAddSpeedX;
    p->qSpeedAirY = qAddSpeedY - ModChar_ScaleJumpImpulse(p, Q(4.875)); /* launch pads throw by the jump impulse */
    PlayerSfx_Start(p, SFX_LAUNCH_PAD);
    curMoveState = p->moveState;
    if (curMoveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (curMoveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        chargedBodySprite = *bodySpritePtr;
        chargedBodySprite->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.launchedIntoAir = 1;
    p->identityBits.animState = PAS_LAUNCH_DASH;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_JumpOffLiftHandle(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState = (p->moveState | MOVE_FLAGS_JUMPING) & ~MOVE_FLAG_OBJECT_CONTROLLED;
    Player_ResizeToCurledHitbox(p);
    p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    ModPlayerState_Enter(p, "shared.airborne_update");
    if ((PlayerTag_HandleChargeInput(p) << 0x10) == 0) {
        PlayerAnim_UpdateJumpPhase(p);
        Player_ApplyAirSteering(p);
        if ((Player_EnforceStageBounds(p) << 0x10) == 0) {
            Player_ApplyGravity(p);
            Player_MoveByVelocity(p);
            Player_LevelAirRotation(p);
            Player_AirCollideTerrain(p);
            Player_LandOnObjectIfStanding(p);
        }
    }
}

void PlayerGimmick_GrabLiftHandle(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState = (p->moveState & ~MOVE_FLAGS_JUMPING) | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_OBJECT_CONTROLLED);
    Player_ResizeToCurledHitbox(p);
    p->identityBits.animState = PAS_HANG_HANDLE;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->stateFn = PlayerState_Halted;
    PlayerState_Halted(p);
}

void PlayerGimmick_EnterCorkscrew(PlayerActor *p)
{
    PlayerDrawBlock *unusedBodySprite;
    u8 *unusedPtrA;
    u8 *unusedPtrB;
    u32 moveState = p->moveState & MOVE_FLAG_SPINNING;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState = (p->moveState & ~(MOVE_FLAG_PUSHING | MOVE_FLAG_IN_AIR)) | moveState;

    if (!(p->moveState & MOVE_FLAG_SPINNING)) {
        p->identityBits.animState = PAS_CORKSCREW_RUN;
    }
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->stateFn = PlayerGimmick_StateCorkscrew;
    PlayerGimmick_StateCorkscrew(p);
}

void PlayerGimmick_StateCorkscrew(PlayerActor *p)
{
    u16 theta;
    s32 isLeftOfStart;
    s16 distThenFrame;
    s32 cosValue;
    s32 cosValueB;
    s32 v;

    if (p->qWorldX < p->qAnchorX) {
        distThenFrame = I(p->qAnchorX - p->qWorldX);
        isLeftOfStart = 1;
    } else {
        distThenFrame = I(p->qWorldX - p->qAnchorX);
        isLeftOfStart = 0;
    }

    if (ABS(p->qSpeedGround) < Q(4)) {
        if (!(p->moveState & MOVE_FLAG_SPINNING)) {
            ModPlayerState_Enter(p, "shared.ground");
        } else {
            p->stateFn = Player_EnterSpinFall;
        }

        return;
    }

    Player_HandleGroundRunInput(p);

    if (!Player_TryJump(p)) {
        Player_MoveByVelocity(p);
        p->qSpeedAirX = p->qSpeedGround;
        theta = ((((distThenFrame << 16) >> 6) + 0x1000) / 288);
        cosValue = COS(theta & 0x3FF);
        cosValueB = (0x26 - p->spriteOffsetY);
        v = cosValue;
        v *= cosValueB;
        v >>= 6;
        v -= Q(35);
        p->qWorldY = p->qAnchorY + v;

        if (!(p->moveState & MOVE_FLAG_SPINNING)) {
            p->identityBits.animState = PAS_CORKSCREW_RUN;
            Player_ShowSlot(p, MOD_SLOT_CORKSCREW_RUN_2);
            distThenFrame = ((unsigned)((theta & 0x3FF) * 11) >> 10);
            if (isLeftOfStart == 0) {
                p->identityBits.animPattern = 00 + distThenFrame;
            } else {
                p->identityBits.animPattern = 10 - distThenFrame;
            }
        } else {
            p->identityBits.animState = PAS_ROLL;
        }
    }
}

void PlayerGimmick_GrabBungeeCord(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToStandingHitbox(p);
    p->moveState = (p->moveState & ~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_SPINNING)) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_BUNGEE_CORD;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = Q(5);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->stateFn = PlayerGimmick_StateBungeeCord;
    PlayerGimmick_StateBungeeCord(p);
}

void PlayerGimmick_StateBungeeCord(PlayerActor *p)
{
    if (p->qSpeedAirY <= -Q(10)) {
        p->identityBits.launchedIntoAir = 1;
        p->stateFn = Player_EnterLaunchUp;
        p->moveState &= ~MOVE_FLAG_ON_ENTITY;
        p->touchedSprite = NULL;
        PlayerSfx_Start(p, SFX_BUNGEE_CORD);
    } else {
        if (p->qSpeedAirY > 0) {
            p->qSpeedAirY -= 24;
        } else if (p->qSpeedAirY > -Q(10)) {
            p->qSpeedAirY -= 80;
        }

        if (!Player_EnforceStageBounds(p)) {
            Player_MoveByVelocity(p);

            if ((p->qSpeedAirY > 0) && Player_TryJump(p)) {
                p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                p->touchedSprite = NULL;
            }
        }
    }
}

void PlayerGimmick_GrabWaggleCoil(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToStandingHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING))) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_COIL_LAUNCH;
    p->identityBits.animPattern = 0;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = Q(0);
    p->qSpeedAirY = Q(0);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->stateFn = PlayerGimmick_StateWaggleCoil;
    PlayerGimmick_StateWaggleCoil(p);
}

void PlayerGimmick_StateWaggleCoil(PlayerActor *p)
{
    if (p->bodyDraw->s.frameFlags & 0x4000) {
        p->qSpeedAirX = Q(3.5);
        p->qSpeedAirY = -Q(6);

        if (MOVE_FLAG_FACING_LEFT & p->moveState) {
            p->qWorldX += Q(20);
        } else {
            p->qSpeedAirX = -p->qSpeedAirX;
            p->qWorldX -= Q(20);
        }
        p->qWorldY -= Q(20);
        p->moveState = MOVE_FLAG_IN_AIR | (~((MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_ON_ENTITY)) & p->moveState);
        p->touchedSprite = NULL;
        p->identityBits.animPattern = 1;
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    }
}

void PlayerGimmick_GrabPole(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToStandingHitbox(p);
    p->moveState = (p->moveState & 0xFDFFFFD1);
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_POLE_SLIDE;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = Q(0);
    p->qSpeedAirY = Q(1);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    PlayerSfx_Start(p, SFX_POLE_SLIDE);
    p->stateFn = PlayerGimmick_StatePoleSlide;
    PlayerGimmick_StatePoleSlide(p);
}

void PlayerGimmick_StatePoleSlide(PlayerActor *p)
{
    s32 dir;

    Player_MoveByVelocity(p);
    if (Player_TryJump(p)) {
        PlayerSfx_Stop(p, SFX_POLE_SLIDE);

        if (DPAD_LEFT & p->heldKeys) {
            dir = 0;
        } else {
            dir = 1;
        }

        p->qSpeedAirX = Q(3);
        if (dir == 0) {
            p->qSpeedAirX = -p->qSpeedAirX;
        }

        p->qWorldX += p->qSpeedAirX * 2;
        p->qSpeedAirY = -Q(1);
        p->moveState |= MOVE_FLAG_IN_AIR;
        p->stateFn = Player_EnterSpinFall;
    }
}

void PlayerGimmick_StartBarSpinSlideRight(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_SetStandingHitbox(p);
    p->moveState = (p->moveState & 0xFDFFFFD1) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_SPIN_HANG;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;

    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = -Q(1);
    } else {
        p->qSpeedAirX = +Q(1);
    }

    p->qSpeedAirY = Q(0);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    PlayerSfx_Start(p, SFX_BAR_SLIDE);
    p->stateFn = PlayerGimmick_StateBarSpinSlideRight;
    PlayerGimmick_StateBarSpinSlideRight(p);
}

void PlayerGimmick_StateBarSpinSlideRight(PlayerActor *p)
{
    u8 tempUnk26;

    p->rotation += 8;
    p->identityBits.animPattern = p->rotation / 26U;
    tempUnk26 = p->rotation;
    p->rotation = 0;
    Player_MoveByVelocity(p);
    if (Player_TryJump(p)) {
        PlayerSfx_Stop(p, SFX_BAR_SLIDE);
        p->qSpeedAirX = 0;
        if (tempUnk26 & 0x80) {
            p->qSpeedAirY = +Q(7);
        } else {
            p->qSpeedAirY = -Q(7);
        }

        if (MOVE_FLAG_GRAVITY_FLIPPED & p->moveState) {
            p->qWorldY -= (p->qSpeedAirY * 2);
        } else {
            p->qWorldY += (p->qSpeedAirY * 2);
        }

        p->moveState = MOVE_FLAG_IN_AIR | ((~MOVE_FLAG_NO_PLAYER_BUMP) & p->moveState);
        p->stateFn = Player_EnterSpinFall;
        return;
    } else {
        Player_AirCollideTerrain(p);
        p->rotation = tempUnk26;
    }
}

void PlayerGimmick_StartBarSpinSlideLeft(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;

    Player_SetStandingHitbox(p);
    p->moveState &= ~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->moveState |= MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_SPIN_HANG;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~FRAME_BIT_MASK_ANIM_OVER;
    p->rotation = 0;
    p->qSpeedGround = 0;

    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = -Q(1);
    } else {
        p->qSpeedAirX = +Q(1);
    }

    p->qSpeedAirY = Q(0);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    PlayerSfx_Start(p, SFX_BAR_SLIDE);
    p->stateFn = PlayerGimmick_StateBarSpinSlideLeft;
    PlayerGimmick_StateBarSpinSlideLeft(p);
}

void PlayerGimmick_StateBarSpinSlideLeft(PlayerActor *p)
{
    u8 tempUnk26;

    p->rotation += 8;
    p->identityBits.animPattern = 9 - (p->rotation / 26U);
    tempUnk26 = p->rotation;
    p->rotation = 0;
    Player_MoveByVelocity(p);
    if (Player_TryJump(p)) {
        PlayerSfx_Stop(p, SFX_BAR_SLIDE);
        p->qSpeedAirX = 0;
        if (tempUnk26 & 0x80) {
            p->qSpeedAirY = +0x700;
        } else {
            p->qSpeedAirY = -0x700;
        }

        if (MOVE_FLAG_GRAVITY_FLIPPED & p->moveState) {
            p->qWorldY = p->qWorldY - (p->qSpeedAirY * 2);
        } else {
            p->qWorldY = p->qWorldY + (p->qSpeedAirY * 2);
        }

        p->moveState = MOVE_FLAG_IN_AIR | (~MOVE_FLAG_NO_PLAYER_BUMP & p->moveState);
        p->stateFn = Player_EnterSpinFall;
        return;
    } else {
        Player_AirCollideTerrain(p);
        p->rotation = tempUnk26;
    }
}

void PlayerGimmick_StartBarSpin(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    u8 tempUnk26 = p->rotation;
    p->rotation = 0;
    Player_ResizeToStandingHitbox(p);
    p->moveState = (p->moveState & 0xFDFFFFD1) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_SPIN_HANG;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->qSpeedGround = 0;

    p->qSpeedAirX = Q(0);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->rotation = tempUnk26;
    PlayerSfx_Start(p, SFX_BAR_SPIN);
    p->stateFn = PlayerGimmick_StateBarSpin;
    PlayerGimmick_StateBarSpin(p);
}

void PlayerGimmick_StateBarSpin(PlayerActor *p)
{
    PlayerDrawBlock *unusedSpriteA;
    PlayerDrawBlock *unusedSpriteB;
    PlayerDrawBlock *unusedSpriteC;
    PlayerDrawBlock *unusedSpriteD;
    PlayerDrawBlock *unusedSpriteE;
    PlayerDrawBlock **unusedSpritePtrA;
    PlayerDrawBlock **unusedSpritePtrB;
    PlayerDrawBlock **unusedSpritePtrC;
    s16 *unusedCounterPtr;
    s32 unusedValueA;
    s32 unusedValueB;
    u32 unusedFlags;
    u8 tempUnk26;
    s32 unusedValueC;

    p->rotation += 8;
    p->idleLookTimer += 8;

    p->identityBits.animPattern = (0x80 & p->rotation) ? (((p->rotation - 128) / 26) + 5) : (((p->rotation + 000) / 26) + 0);

    tempUnk26 = p->rotation;
    p->rotation = 0;
    p->qWorldY = p->qAnchorY + COS_AS_Q8(tempUnk26 * 4) * 24;

    if (p->idleLookTimer > 0x180) {
        p->qSpeedAirX = 0;

        if (tempUnk26 & 0x80) {
            p->qSpeedAirY -= Q(8);
        } else {
            p->qSpeedAirY += Q(3);
        }

        p->qWorldY += p->qSpeedAirY * 2;
        p->bodyDraw->s.frameFlags &= 0xFFFFCFFF;
        p->bodyDraw->s.frameFlags |= 0x1000;
        p->moveState |= MOVE_FLAG_IN_AIR;
        p->stateFn = Player_EnterSpinFall;
        PlayerSfx_Stop(p, SFX_BAR_SPIN);
        return;
    }
    if (0x80 & tempUnk26) {
        p->bodyDraw->s.frameFlags &= 0xFFFFCFFF;
        p->bodyDraw->s.frameFlags |= 0x2000;
    } else {
        p->bodyDraw->s.frameFlags &= 0xFFFFCFFF;
        p->bodyDraw->s.frameFlags |= 0x1000;
    }
    Player_AirCollideTerrain(p);
    p->rotation = tempUnk26;
}

void PlayerGimmick_EnterWaterCannon(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToCurledHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY | MOVE_FLAG_NO_AIR_CONTROL))) | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAGS_JUMPING);
    p->identityBits.animState = PAS_ROLL;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleLookTimer = 0x3C;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->moveState |= MOVE_FLAG_NO_PLAYER_BUMP;
    p->stateFn = PlayerGimmick_StateWaterCannonLoad;
    PlayerGimmick_StateWaterCannonLoad(p);
}

void PlayerGimmick_StateWaterCannonLoad(PlayerActor *p)
{
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX;
    qTargetY = p->qAnchorY - Q(24);

    if (p->qWorldX > qTargetX) {
        p->qWorldX -= Q(1);
    }

    if (p->qWorldX < qTargetX) {
        p->qWorldX += Q(1);
    }

    if (p->qWorldY > qTargetY) {
        p->qWorldY -= Q(1);
    }

    if (p->qWorldY < qTargetY) {
        p->qWorldY += Q(1);
    }

    p->identityBits.hideLimbsOnce = 1;
    if (--p->idleLookTimer == 0) {
        p->qSpeedAirX = +Q(0);
        p->qSpeedAirY = -Q(11);
        p->moveState &= ~MOVE_FLAG_NO_PLAYER_BUMP;
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
        p->stateFn = Player_EnterCurledBounce;
    }
}

void PlayerGimmick_EnterSpecialSpringLaunch(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_IGNORE_INPUT;
    p->moveState |= (MOVE_FLAG_EXITING_ACT | MOVE_FLAG_IN_AIR);
    p->qSpeedAirX = +Q(0);
    p->qSpeedAirY = -Q(5);
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_JUMP;
    p->identityBits.animPattern = 0;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->idleLookTimer = 0;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    gCameraState.limitLeft = gCameraState.x;
    gCameraState.maxX = gCameraState.x + DISPLAY_WIDTH;
    gCameraState.limitTop = gCameraState.y;
    gCameraState.limitBottom = gCameraState.y + DISPLAY_HEIGHT;
    p->stateFn = PlayerGimmick_StateSpecialSpringFlight;
    PlayerGimmick_StateSpecialSpringFlight(p);
}

void PlayerGimmick_StateSpecialSpringFlight(PlayerActor *p)
{
    Player_MoveByVelocity(p);

    // TODO: Macro!
    if (((gCameraState.x - 32) > I(p->qWorldX)) || ((gCameraState.x + (DISPLAY_WIDTH + 32)) < I(p->qWorldX)) || (((gCameraState.y - 32) > I(p->qWorldY)))
        || (((gCameraState.y + (DISPLAY_HEIGHT + 32)) < I(p->qWorldY)))) {
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->qSpeedGround = 0;
        p->idleLookTimer++;
    }

    if (p->idleLookTimer > 89) {
        SpecialStageEntry_Create(p->identityBits.character);
        p->stateFn = PlayerState_AwaitStageExit;
    }
}

// Used by Special Spring, ACT_LOOP_VAR Ring and Final ZONE_LOOP_VAR Ring.
void PlayerGimmick_EnterWarpRing(PlayerActor *p)
{
    s16 *unusedCounterPtr;
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_IGNORE_INPUT;
    p->moveState |= MOVE_FLAG_INVISIBLE;
    p->moveState |= MOVE_FLAG_EXITING_ACT | MOVE_FLAG_IN_AIR;
    PlayerTag_AbortCharge(p);
    PlayerBoost_Cancel(p);
    gStageData.stageState = STAGE_STATE_WARPING;
    p->identityBits.animState = PAS_SPIN_DASH;
    p->idleLookTimer = 90;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    if (gStageData.playerIndex != 0) {
        p->idleLookTimer += 30;
    }
    PlayerFx_SpawnWarpRingBurst(p);
    gCameraState.limitLeft = gCameraState.x;
    gCameraState.maxX = gCameraState.x + DISPLAY_WIDTH;
    gCameraState.limitTop = gCameraState.y;
    gCameraState.limitBottom = gCameraState.y + DISPLAY_HEIGHT;
    PlayerFlight_StopLoopSfx(p);
    p->stateFn = PlayerGimmick_StateActRingWarp;
    PlayerGimmick_StateActRingWarp(p);
}

void PlayerGimmick_EnterFactoryRingWarp(PlayerActor *p)
{
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_IGNORE_INPUT;
    p->moveState |= MOVE_FLAG_INVISIBLE;
    p->moveState |= MOVE_FLAG_EXITING_ACT | MOVE_FLAG_IN_AIR;
    gStageData.stageState = STAGE_STATE_WARPING;
    PlayerTag_AbortCharge(p);
    PlayerBoost_Cancel(p);
    gCameraState.limitLeft = gCameraState.x;
    gCameraState.maxX = gCameraState.x + DISPLAY_WIDTH;
    gCameraState.limitTop = gCameraState.y;
    gCameraState.limitBottom = gCameraState.y + DISPLAY_HEIGHT;
    p->identityBits.animState = PAS_SPIN_DASH;
    p->idleLookTimer = 90;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    PlayerFx_SpawnWarpRingBurst(p);
    PlayerFlight_StopLoopSfx(p);
    p->stateFn = PlayerGimmick_StateFactoryRingWarp;
    PlayerGimmick_StateFactoryRingWarp(p);
}

void PlayerGimmick_EnterBonusUfoWarp(PlayerActor *p)
{
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    PlayerTag_AbortCharge(p);
    p->moveState |= MOVE_FLAG_IGNORE_INPUT;
    p->moveState |= MOVE_FLAG_EXITING_ACT | MOVE_FLAG_IN_AIR;
    p->idleLookTimer = 90;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->identityBits.animState = PAS_ROLL;
    p->stateFn = PlayerGimmick_StateBonusUfoWarp;
    PlayerGimmick_StateBonusUfoWarp(p);
}

void PlayerGimmick_InitSuctionIntake(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToCurledHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAGS_JUMPING);
    p->identityBits.animState = PAS_ROLL;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->idleLookTimer = 0x3C;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
}

void PlayerGimmick_StateSuctionTravel(PlayerActor *p)
{
    u8 *unusedPtr;

    if (p->moveState & MOVE_FLAG_IN_AIR) {
        p->qWorldX += p->qSpeedAirX;
        p->qWorldY += p->qSpeedAirY;
        Player_LandOnFloorOrCeiling(p);
        Player_AirCollideTerrain(p);
        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            p->identityBits.animState = PAS_ROLL;
            p->stateFn = PlayerGimmick_StateSuctionTravel;
        }
    } else {
        p->qSpeedGround = Q(12);
        p->qSpeedAirX = FIXED_MUL_8(p->qSpeedGround, COS_AS_Q8(p->rotation * 4));
        p->qSpeedAirY = Q(0);
        p->qSpeedAirY = FIXED_MUL_8(p->qSpeedGround, SIN_AS_Q8(p->rotation * 4));
        PlayerGimmick_SuctionTravelPushOutOfWall(p);
        p->qWorldX += p->qSpeedAirX;
        p->qWorldY += p->qSpeedAirY;
        Player_FollowGroundChecked(p);
    }
}

void PlayerGimmick_SuctionTravelPushOutOfWall(PlayerActor *p)
{
    s32 quadrant;
    s32 qWallDist;
    s32 qNewX;
    s32 probeAngleOffset;
    u8 probeAngle;

    probeAngleOffset = 0x40;
    if ((s32)p->qSpeedGround >= 0) {
        probeAngleOffset = 0xC0;
    }
    probeAngle = p->rotation + probeAngleOffset;
    qWallDist = Q(Player_ProbeTerrainAtAngle(probeAngle, p));
    if (qWallDist <= 0) {
        quadrant = (s32)((probeAngle + 0x20) & 0xC0) >> 6;
        switch (quadrant) {
            case 0:
                p->qWorldY += qWallDist;
                p->qSpeedAirY = (s16)quadrant;
                return;
            case 1:
                qNewX = p->qWorldX - qWallDist;
                p->qWorldX = qNewX;
                p->qSpeedAirX = 0;
                break;
            case 2:
                p->qWorldY -= qWallDist;
                p->qSpeedAirY = 0;
                return;
            case 3:
                qNewX = p->qWorldX + qWallDist;
                p->qWorldX = qNewX;
                p->qSpeedAirX = 0;
                break;
        }
    }
}

void PlayerGimmick_StateSuctionExitApproach(PlayerActor *p)
{
    s32 qSomeX;
    s32 qSomeY;

    qSomeX = p->qAnchorX;
    qSomeY = p->qAnchorY;
    if (p->qWorldX > qSomeX) {
        p->qWorldX -= Q(5);
        if (p->qWorldX < qSomeX) {
            p->qWorldX = qSomeX;
            goto block_3;
        }
    } else {
    block_3:
        if (p->qWorldX < qSomeX) {
            p->qWorldX += Q(5);
            if (p->qWorldX > qSomeX) {
                p->qWorldX = qSomeX;
            }
        }
    }

    if (p->qWorldY > qSomeY) {
        p->qWorldY -= Q(5);

        if (p->qWorldY < qSomeY) {
            p->qWorldY = qSomeY;
            goto block_9;
        }
    } else {
    block_9:
        if (p->qWorldY < qSomeY) {
            p->qWorldY += Q(5);
            if (p->qWorldY > qSomeY) {
                p->qWorldY = qSomeY;
            }
        }
    }

    if (--p->idleLookTimer == 0) {
        StageAudio_PlaySong(SFX_SUCTION_EXIT);
        p->idleLookTimer = 0xA;
        p->qWorldX = qSomeX;
        p->qWorldY = qSomeY;
        p->stateFn = PlayerGimmick_StateSuctionShotFly;
        PlayerGimmick_StateSuctionShotFly(p);
    }
}

void PlayerGimmick_MountWheelClockwise(PlayerActor *p)
{
    u32 unusedMoveState;
    u8 *unusedPtr;

    p->moveState &= ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAGS_JUMPING));
    Player_ResizeToStandingHitbox(p);
    p->identityBits.animState = PAS_CART_RIDE;
    gPlayers[p->identityBits.partnerIndex].moveState &= ~MOVE_FLAG_TAG_PAIRED;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->stateFn = PlayerGimmick_StateWheelClockwise;
    PlayerGimmick_StateWheelClockwise(p);
}

void PlayerGimmick_StateWheelClockwise(PlayerActor *p)
{
    u16 unusedSinValue;
    u16 unusedCosValue;
    u8 angle;

    angle = p->rotation;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        angle = (u8)((u32)(((0 - angle) << 0x18) + 0x80000000) >> 0x18);
    }
    if ((Player_TryJump(p) << 0x10) != 0) {
        p->qWorldX = p->qAnchorX + (SIN_AS_Q8(angle * 4) << 6);
        p->qWorldY = p->qAnchorY - (COS_AS_Q8(angle * 4) << 6);
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= MOVE_FLAG_IN_AIR;
        return;
    }

    if (DPAD_LEFT & p->heldKeys) {
        p->identityBits.animState = PAS_RUN;
        p->qSpeedGround = -Q(3);
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        }
    } else if (DPAD_RIGHT & p->heldKeys) {
        angle += 4;
        p->identityBits.animState = PAS_RUN;
        p->qSpeedGround = +Q(6);
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        }
    } else {
        angle += 2;
        p->qSpeedGround = Q(0);
        p->identityBits.animState = PAS_CART_RIDE;
    }
    p->qWorldX = p->qAnchorX + (0x34 * SIN_AS_Q8(angle * 4));
    p->qWorldY = p->qAnchorY - (0x34 * COS_AS_Q8(angle * 4));
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        angle = (u8)((u32)(((0 - angle) << 0x18) + 0x80000000) >> 0x18);
    }
    p->rotation = angle & 0xFE;
}

void PlayerGimmick_MountWheelCounterClockwise(PlayerActor *p)
{
    u32 unusedMoveState;
    u8 *unusedPtr;

    p->moveState &= ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAGS_JUMPING));
    Player_ResizeToStandingHitbox(p);
    p->identityBits.animState = PAS_CART_RIDE;
    gPlayers[p->identityBits.partnerIndex].moveState &= ~MOVE_FLAG_TAG_PAIRED;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->stateFn = PlayerGimmick_StateWheelCounterClockwise;
    PlayerGimmick_StateWheelCounterClockwise(p);
}

void PlayerGimmick_StateWheelCounterClockwise(PlayerActor *p)
{
    u16 unusedSinValue;
    u16 unusedCosValue;
    u8 angle;

    angle = p->rotation;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        angle = (u8)((u32)(((0 - angle) << 0x18) + 0x80000000) >> 0x18);
    }
    if ((Player_TryJump(p) << 0x10) != 0) {
        p->qWorldX = p->qAnchorX + (SIN_AS_Q8(angle * 4) << 6);
        p->qWorldY = p->qAnchorY - (COS_AS_Q8(angle * 4) << 6);
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= MOVE_FLAG_IN_AIR;
        return;
    }

    if (DPAD_LEFT & p->heldKeys) {
        angle -= 4;
        p->identityBits.animState = PAS_RUN;
        p->qSpeedGround = -Q(6);
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        }
    } else if (DPAD_RIGHT & p->heldKeys) {
        p->identityBits.animState = PAS_RUN;
        p->qSpeedGround = +Q(3);
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        }
    } else {
        angle -= 2;
        p->qSpeedGround = Q(0);
        p->identityBits.animState = PAS_CART_RIDE;
    }
    p->qWorldX = p->qAnchorX + (0x34 * SIN_AS_Q8(angle * 4));
    p->qWorldY = p->qAnchorY - (0x34 * COS_AS_Q8(angle * 4));
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        angle = (u8)((u32)(((0 - angle) << 0x18) + 0x80000000) >> 0x18);
    }
    p->rotation = angle & 0xFE;
}

void PlayerGimmick_InitMazeEntry(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;

    Player_ResizeToCurledHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAGS_JUMPING);
    p->identityBits.animState = PAS_ROLL;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleLookTimer = DURATION_FRAMES(0, 5);
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
}

void PlayerGimmick_StateMazeEntryVertical(PlayerActor *p)
{
    s16 unusedSpeed;

    PlayerGimmick_MazeStepTowardNode(p);
    if (0x20 & p->idleLookTimer) {
        p->qSpeedAirY = -0x800;
    } else {
        p->qSpeedAirY = +0x800;
    }

    p->identityBits.hideLimbsOnce = 1;
    if ((p->idleLookTimer == 0) || (p->newKeys & gStageData.padLayout.keyJump)) {
        PlayerSfx_Start(p, SFX_MAZE_TRANSIT);

        p->qWorldX = p->qAnchorX;
        p->qWorldY = p->qAnchorY;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        p->stateFn = PlayerGimmick_StateMazeTravel;
        PlayerGimmick_StateMazeTravel(p);
    }
}

void PlayerGimmick_StateMazeCornerTurn(PlayerActor *p)
{
    s16 unusedSpeed;
    s16 *unusedCounterPtr;
    s32 qPosX;
    s32 qPosXStepped;
    s32 qPosY;
    s32 qPosYStepped;
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX;
    qTargetY = p->qAnchorY;
    PlayerTag_AbortCharge(p);
    qPosX = p->qWorldX;
    if (qPosX > qTargetX) {
        p->qWorldX = qPosX + 0xFFFFFE00;
    }
    qPosXStepped = p->qWorldX;
    if (qPosXStepped < qTargetX) {
        p->qWorldX = qPosXStepped + Q(2);
    }
    qPosY = p->qWorldY;
    if (qPosY > qTargetY) {
        p->qWorldY = qPosY - Q(2);
    }
    qPosYStepped = p->qWorldY;
    if (qPosYStepped < qTargetY) {
        p->qWorldY = qPosYStepped + Q(2);
    }

    if (--p->idleLookTimer == 0) {
        PlayerSfx_Start(p, SFX_MAZE_TRANSIT);
        p->qWorldX = p->qAnchorX + p->qSpeedAirX;
        p->qWorldY = p->qAnchorY + p->qSpeedAirY;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        p->stateFn = PlayerGimmick_StateMazeTravel;
        PlayerGimmick_StateMazeTravel(p);
    }
}

void PlayerGimmick_StateMazeExitApproach(PlayerActor *p)
{
    s16 *unusedCounterPtr;
    s32 unusedPosA;
    s32 unusedPosB;
    s32 unusedPosC;
    s32 unusedPosD;
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX;
    qTargetY = p->qAnchorY;
    PlayerTag_AbortCharge(p);

    if (p->qWorldX > qTargetX) {
        p->qWorldX -= Q(2);
    }

    if (p->qWorldX < qTargetX) {
        p->qWorldX += Q(2);
    }

    if (p->qWorldY > qTargetY) {
        p->qWorldY -= Q(2);
    }

    if (p->qWorldY < qTargetY) {
        p->qWorldY += Q(2);
    }

    p->idleLookTimer--;
    p->identityBits.hideLimbsOnce = 1;

    if (p->idleLookTimer == 0) {
        p->idleLookTimer = 30;
        p->qWorldX = p->qAnchorX;
        p->qWorldY = p->qAnchorY;
        p->stateFn = PlayerGimmick_StateMazeExitPop;
        PlayerGimmick_StateMazeExitPop(p);
    }
}

void PlayerGimmick_StateMazeExitPop(PlayerActor *p)
{
    p->identityBits.hideLimbsOnce = 1;
    if (--p->idleLookTimer == 0) {
        PlayerSfx_Start(p, SFX_MAZE_TRANSIT);

        if (p->qSpeedAirX > Q(0)) {
            p->qWorldX += Q(28);
        } else if (p->qSpeedAirX < Q(0)) {
            p->qWorldX -= Q(28);
        } else {
            if (p->qSpeedAirY > Q(0)) {
                p->qWorldY += Q(32);
            } else if (p->qSpeedAirY < Q(0)) {
                p->qWorldY -= Q(32);
            }
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        if (p->qSpeedAirX == Q(0)) {
            p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
        } else {
            p->identityBits.animState = PAS_SPIN_JUMP_FAST;
        }

        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        p->moveState = (p->moveState & ~(MOVE_FLAG_PUSHING | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_NO_PLAYER_BUMP)) | MOVE_FLAG_IN_AIR;
        if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
    }
}

void PlayerGimmick_StateRideUfoPlatform(PlayerActor *p)
{
    u16 unusedKeys;
    u32 unusedMoveStateA;
    u32 unusedMoveStateB;

    Player_HandleGroundRunInput(p);
    Player_SlipOnSteepSlope(p);
    p->stateFn = PlayerGimmick_StateRideUfoPlatform;
    if (Player_TryJump(p)) {
        p->moveState &= ~MOVE_FLAG_ON_ENTITY;
        p->qWorldY -= Q(8);
        PlayerSfx_Stop(p, SFX_UFO_PLATFORM);
        return;
    }

    if (DPAD_SIDEWAYS & p->heldKeys) {
        if (DPAD_LEFT & p->heldKeys) {
            if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
                p->moveState |= MOVE_FLAG_FACING_LEFT;
                return;
            }
        }
        if (DPAD_RIGHT & p->heldKeys) {
            if (MOVE_FLAG_FACING_LEFT & p->moveState) {
                p->moveState &= ~MOVE_FLAG_FACING_LEFT;
            }
        }
    }
}

void PlayerIceLauncher_EnterLaunch(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtr;

    Player_ResizeToCurledHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAGS_JUMPING);
    p->identityBits.animState = PAS_ROLL;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleLookTimer = 30;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->stateFn = PlayerGimmick_StateIceLauncherLoad;
}

// TODO: Fake-match
void PlayerGimmick_StateIceLauncherLoad(PlayerActor *p)
{
    s16 unusedSpeed;
    s16 launchKind;
    s16 unusedValue;
    s16 unusedSpeedB;
    s16 *unusedCounterPtr;
    s32 unusedPosA;
    s32 unusedPosB;
    s32 unusedPosC;
    s32 unusedPosD;
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX & 0xFFFFFF00;
    qTargetY = p->qAnchorY;

    if (p->qWorldX > qTargetX) {
        p->qWorldX += 0xFFFFFE00;
    }

    if (p->qWorldX < qTargetX) {
        p->qWorldX += 0x200;
    }

    if (p->qWorldY > qTargetY) {
        p->qWorldY = p->qWorldY + 0xFFFFFE00;
    }

    if (p->qWorldY < qTargetY) {
        p->qWorldY = p->qWorldY + 0x200;
    }
    if (--p->idleLookTimer == 0) {
        launchKind = (p->qAnchorX & 3);
        p->qWorldX = qTargetX;
        p->qWorldY = qTargetY;
        p->qSpeedGround = 0;

        if ((p->qAnchorX & 3) == 0) {
            p->qSpeedAirX = 0;
            p->qSpeedAirY = -Q(12);
        } else {
            p->qSpeedAirX = Q(8);
            if ((p->qAnchorX & 3) == 2) {
                p->qSpeedAirX = -p->qSpeedAirX;
            }
            p->qSpeedAirY = -0xB00;
        }

        p->idleLookTimer = 30;
        p->identityBits.animState = PAS_ICE_LAUNCHER_FROZEN;
        StageAudio_PlaySong(SFX_ICE_LAUNCHER_LOAD);
        p->stateFn = PlayerGimmick_StateIceLauncherFlight;
        PlayerGimmick_StateIceLauncherFlight(p);
    }
}

void PlayerIceLauncher_ResolveLanding(PlayerActor *p)
{
    if (!Player_EnforceStageBounds(p)) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);

        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            p->qSpeedAirX >>= 1;
            p->qSpeedAirY = -Q(3);
            p->stateFn = Player_EnterSpinFall;
            IceShiver_Spawn(I(p->qWorldX) - 8, I(p->qWorldY) + 0, 0x200, 0x2C4U, 0x1E);
            IceShiver_Spawn(I(p->qWorldX) + 0, I(p->qWorldY) + 0, 0x200, 0x314U, 0x1E);
            IceShiver_Spawn(I(p->qWorldX) + 8, I(p->qWorldY) + 0, 0x200, 0x33CU, 0x1E);
        }
    }
}

void PlayerGimmick_HangFromFerrisWheel(PlayerActor *p)
{
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    Player_ResizeToStandingHitbox(p);
    p->moveState |= MOVE_FLAG_NO_PLAYER_BUMP;
    p->moveState &= ~MOVE_FLAG_ON_ENTITY;
    p->touchedSprite = NULL;
    p->identityBits.animState = PAS_FERRIS_WHEEL_HANG;
    p->bodyDraw->s.frameFlags &= ~0x4000;
    PlayerTag_AbortCharge(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->stateFn = PlayerGimmick_StateFerrisWheelHang;
    PlayerGimmick_StateFerrisWheelHang(p);
}

void PlayerGimmick_ReboundFromBreakableWall(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    s16 unusedSpeedA;
    s16 unusedSpeedB;

    PlayerTag_AbortCharge(p);
    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = +0x200;
    } else if (p->qSpeedAirX > 0) {
        p->qSpeedAirX = -0x200;
    }
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | MOVE_FLAGS_JUMPING;
    Player_SetCurledHitbox(p);
    p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->stateFn = PlayerState_CurledBounce;
    PlayerState_CurledBounce(p);
}

void PlayerGimmick_StartBreathingAirBubble(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    PlayerBoost_Cancel(p);
    PlayerTag_AbortCharge(p);
    Player_ResizeToStandingHitbox(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.animState = PAS_BREATHE_AIR_BUBBLE;
    p->stateFn = PlayerState_BreatheAirBubble;
    PlayerState_BreatheAirBubble(p);
}

void PlayerGimmick_LaunchFromTrampoline(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    PlayerDrawBlock *chargedBodySprite;
    PlayerDrawBlock **bodySpritePtr;
    u32 unusedMoveState;
    void *unusedCharFlagsPtr;

    p->moveState = (p->moveState & 0xE5FFFFF5) | MOVE_FLAG_IN_AIR;
    unusedCharFlagsPtr = p + 0x2C;
    p->identityBits.launchedIntoAir = 1;
    p->identityBits.animPattern = 0;
    p->identityBits.grindRailId = 0;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        s32 qSpeedAirY = p->qSpeedAirY;
        p->qSpeedAirY = -qSpeedAirY;
    }
    bodySpritePtr = &p->bodyDraw;
    bodySprite = *bodySpritePtr;
    bodySprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        chargedBodySprite = *bodySpritePtr;
        chargedBodySprite->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.animState = PAS_JUMP;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_EnterForcedSlide(PlayerActor *p)
{
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState &= ~MOVE_FLAGS_JUMPING;
    Player_ResizeToStandingHitbox(p);
    p->identityBits.animState = PAS_SLOPE_SLIDE;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    PlayerBoost_Cancel(p);
    PlayerTag_AbortCharge(p);
    PlayerFx_SpawnSlideSpray(p);
    p->stateFn = PlayerGimmick_StateForcedSlide;
    PlayerGimmick_StateForcedSlide(p);
}

void PlayerGimmick_StateForcedSlide(PlayerActor *p)
{
    s32 qSlopeAccel = (SIN_AS_Q8(p->rotation * 4) * 0xF) >> 6;

    if (p->qSpeedGround == 0) {
        p->qSpeedGround = p->qSpeedGround + qSlopeAccel;
    } else if (p->qSpeedGround > 0) {
        if (qSlopeAccel <= 0) {
            p->qSpeedGround >>= 1;
        }
    } else if (qSlopeAccel >= 0) {
        p->qSpeedGround >>= 1;
    }
    p->qSpeedGround += qSlopeAccel;

    if (ABS(p->qSpeedGround) < Q(1)) {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            p->qSpeedGround = -Q(1);
        } else {
            p->qSpeedGround = +Q(1);
        }
    }
    if (!Player_EnforceStageBounds(p)) {
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_CollideGroundWalls(p);
        if (Player_TryJump(p)) {
            p->moveState |= MOVE_FLAG_IN_AIR;
            return;
        }
        Player_KeepGroundedOrFall(p);
        Player_SlipOnSteepSlope(p);

        if ((p->identityBits.slideZoneContact == 0) || (p->moveState & MOVE_FLAG_IN_AIR)) {
            Player_EnterUncontrolledFall(p);
        }
        p->identityBits.slideZoneContact = 0;
    }
}

void PlayerGimmick_GrabRocketHandle(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedPtrA;
    u8 *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_OBJECT_CONTROLLED;
    p->identityBits.animState = PAS_HANG_HANDLE;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    bodySprite = p->bodyDraw;
    p->stateFn = PlayerState_HeldByObject;
}

void PlayerGimmick_GrabBouncyBar(PlayerActor *p)
{
    u8 *unusedPtrA;
    void *unusedPtrB;

    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);
    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->identityBits.animState = PAS_HANG_HANDLE;
    p->identityBits.launchedIntoAir = 1;
    PlayerTag_AbortCharge(p);
    p->moveState |= MOVE_FLAG_NO_PLAYER_BUMP;
    Player_ResizeToStandingHitbox(p);
    p->stateFn = PlayerGimmick_StateBouncyBarHold;
    PlayerGimmick_StateBouncyBarHold(p);
}






void Player_TryStartAirTrick(PlayerActor *p)
{
    if (ModChar_CanAirTrick(p) && (p->moveState & MOVE_FLAG_IN_AIR) && (p->teamAbilities & 0x800000)) {
        const char *mv = ModChar_SelectAirTrick(p);
        /* the same direction test ModChar_SelectAirTrick makes */
        int trickEvent = (p->heldKeys & DPAD_UP) ? MOD_SND_TRICK_UP : (p->heldKeys & DPAD_DOWN) ? MOD_SND_TRICK_DOWN : MOD_SND_TRICK_NEUTRAL;
        Player_PlayEvent(p, MOD_SND_VOICE_TRICK, 0);
        Player_PlayEvent(p, trickEvent, 0);
        if (mv != NULL) {
            ModPlayerState_Enter(p, mv);
        }
    }
}
















// TODO: Fake-match!








void PlayerFx_UpdateBrakeDust(PlayerActor *p)
{
    s32 unusedValue;
    u8 *unusedBytePtr;
    u8 unusedByte;

    if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART)
        && (((p->identityBits.inputSource == 1)) || (p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 4))
        && ((u32)(u16)((u16)p->identityBits.animState - PAS_BRAKE) <= 2U)) {
        s32 dustTimer, dustPhase;
        dustTimer = p->dustSpawnCounter = (p->dustSpawnCounter + 1) % 16u;
        dustPhase = 3;
        dustPhase &= dustTimer;
        if (dustPhase == 3) {
            PlayerFx_SpawnBrakeDust(p);
        }
    }
}

void PlayerFx_UpdateGrindSparks(PlayerActor *p)
{
    s32 sparkPhase, timerCopy;
    s32 unusedValue;
    u8 sparkTimer;
    u8 *sparkTimerPtr;

    if (((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 4)) && (p->moveState & MOVE_FLAG_GRINDING)) {
        sparkTimerPtr = &p->dustSpawnCounter;
        sparkTimer = (*sparkTimerPtr + 1) & 0xF;
        *sparkTimerPtr = sparkTimer;
        if (p->identityBits.animState == PAS_SONIC_GRIND_WITH_AMY || p->identityBits.animState == PAS_SONIC_GRIND_WITH_AMY_ALT) {
            sparkPhase = 7;
            timerCopy = sparkTimer;
            sparkPhase &= timerCopy;
            if (sparkPhase == 7) {
                PlayerFx_SpawnGrindSparksAlt(p);
            }
        } else {
            sparkPhase = 7;
            timerCopy = sparkTimer;
            sparkPhase &= timerCopy;
            if (sparkPhase == 7) {
                PlayerFx_SpawnGrindSparks(p);
            }
        }
    }
}

void PlayerState_AssignHandler(PlayerActor *p, void (*callback)(PlayerActor *))
{
    ModPlayerState_OnCallbackChanged(p, callback);
    p->stateFn = callback;
}

void Player_ClearTransientState(PlayerActor *p)
{
    PlayerDrawBlock *unusedBodySprite;
    u32 unusedMaskA;
    u32 unusedMaskB;
    u32 unusedMaskC;
    u8 *unusedBytePtr;

    // NOTE: This only matches without call to PlayerSfx_StopIfOnWater().
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (p->moveState & MOVE_FLAG_ON_WATER_SURFACE) {
            PlayerSfx_Stop(p, SFX_PLAYER_LOOP_STOP);
        }
    }

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
}

void PlayerState_GoalCoast(PlayerActor *p)
{
    if (!(MOVE_FLAG_OBJECT_CONTROLLED & p->moveState)) {
        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            Player_HandleGroundRunInput(p);
            Player_ApplySlopeGravity(p);
            Player_GroundSpeedToVelocity(p);
            Player_MoveByVelocity(p);
            Player_KeepGroundedOrFall(p);
            return;
        }
        Player_ApplyAirSteering(p);
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);

        if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            p->identityBits.animState = PAS_RUN;
        }
    }
}

void PlayerState_GoalVictoryPose(PlayerActor *p)
{
    if (p->idleLookTimer != -1) {
        p->idleLookTimer--;
    }
    if ((p->idleLookTimer == 0) && (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE))) {
        StageController_EnterResults();
    }
}

void PlayerGimmick_LeaveGrindRail(PlayerActor *p)
{
    p->moveState &= ~MOVE_FLAG_GRINDING;
    p->layer = PLAYER_LAYER_ID_BACK;
    PlayerSfx_Stop(p, SFX_GRINDING);

    p->identityBits.grindRailId = 0;
    Player_EnterStateNow(p, "shared.ground");
}

void PlayerGimmick_LaunchOffGrindRailEnd(PlayerActor *p)
{
    p->moveState &= ~MOVE_FLAG_GRINDING;
    p->layer = PLAYER_LAYER_ID_BACK;
    PlayerSfx_Stop(p, SFX_GRINDING);

    if ((u32)(u16)((u16)p->identityBits.animState - PAS_SONIC_GRIND_WITH_AMY) <= 1U) {
        PlayerGimmick_JumpOffGrindRailWithAmy(p);
        return;
    }
    PlayerGimmick_JumpOffGrindRail(p);
}




void Player_EnterSpinFall(PlayerActor *p)
{
    s16 unusedAbsA;
    s16 unusedAbsB;

    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_PUSHING))) | MOVE_FLAGS_JUMPING;

    if (ABS(p->qSpeedAirX) < Q(1.25)) {
        p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    } else {
        p->identityBits.animState = PAS_SPIN_JUMP_FAST;
    }

    Player_SetCurledHitbox(p);
    Player_EnterStateNow(p, "shared.airborne_update");
}

void PlayerGimmick_EnterPandaCart(PlayerActor *p)
{
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_SPINNING))) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->identityBits.animState = PAS_PANDA_CART_RIDE;
    PlayerTag_AbortCharge(p);
    PlayerBoost_Cancel(p);
    PlayerSfx_Start(p, SFX_PANDA_CART);
    p->stateFn = PlayerGimmick_StatePandaCart;
    PlayerGimmick_StatePandaCart(p);
}

void PlayerGimmick_EnterMinecart(PlayerActor *p)
{
    u8 *unusedBytePtr;

    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_SPINNING))) | MOVE_FLAG_NO_PLAYER_BUMP;
    PlayerTag_AbortCharge(p);
    PlayerBoost_Cancel(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    p->identityBits.animState = PAS_CART_RIDE;
    PlayerSfx_Start(p, SFX_MINECART_ROLL);
    p->stateFn = PlayerGimmick_StateMinecart;
    PlayerGimmick_StateMinecart(p);
}

void PlayerGimmick_StateMinecart(PlayerActor *p)
{
    if ((Player_TryJump(p) << 0x10) != 0) {
        PlayerSfx_Stop(p, SFX_MINECART_ROLL);
        return;
    }

    PlayerSfx_StartOrKeep(p, SFX_MINECART_ROLL);
    if (!(p->moveState & MOVE_FLAG_ON_ENTITY)) {
        p->rotation = 0;
        p->qSpeedGround = Q(0);
        p->qSpeedAirX = Q(0);
        p->qSpeedAirY = Q(0);
        p->qWorldY -= Q(32);
        p->stateFn = Player_EnterForcedSpinJump;
        PlayerSfx_Stop(p, SFX_MINECART_ROLL);
    }
}

void PlayerGimmick_StatePandaCart(PlayerActor *p)
{
    u8 unusedByte;

    if ((Player_TryJump(p) << 0x10) != 0) {
        PlayerSfx_Stop(p, SFX_PANDA_CART);
        return;
    }

    if (!(p->moveState & MOVE_FLAG_ON_ENTITY)) {
        p->rotation = 0;
        p->qSpeedGround = Q(0);
        p->qSpeedAirX = Q(0);
        p->qSpeedAirY = Q(0);
        p->qWorldY -= Q(32);
        p->stateFn = Player_EnterForcedSpinJump;
        PlayerSfx_Stop(p, SFX_PANDA_CART);
    }
}

void PlayerGimmick_EnterMazeAimVertical(PlayerActor *p)
{
    PlayerGimmick_InitMazeEntry(p);
    p->stateFn = PlayerGimmick_StateMazeEntryVertical;
    PlayerGimmick_StateMazeEntryVertical(p);
}

void PlayerGimmick_EnterMazeAimHorizontal(PlayerActor *p)
{
    PlayerGimmick_InitMazeEntry(p);
    p->stateFn = PlayerGimmick_StateMazeAimHorizontal;
    PlayerGimmick_StateMazeAimHorizontal(p);
}

void PlayerGimmick_StateMazeAimHorizontal(PlayerActor *p)
{
    s16 unusedSpeed;

    PlayerGimmick_MazeStepTowardNode(p);
    if (0x20 & (u16)p->idleLookTimer) {
        p->qSpeedAirX = -0x800;
    } else {
        p->qSpeedAirX = +0x800;
    }

    p->identityBits.hideLimbsOnce = 1;
    if ((p->idleLookTimer == 0) || (p->newKeys & gStageData.padLayout.keyJump)) {
        PlayerSfx_Start(p, SFX_MAZE_TRANSIT);
        p->qWorldX = p->qAnchorX;
        p->qWorldY = p->qAnchorY;
        p->stateFn = PlayerGimmick_StateMazeTravel;
        PlayerGimmick_StateMazeTravel(p);
    }
}

void PlayerGimmick_EnterMazeCorner(PlayerActor *p)
{
    p->idleLookTimer = 10;
    p->stateFn = PlayerGimmick_StateMazeCornerTurn;
    PlayerGimmick_StateMazeCornerTurn(p);
}

void PlayerGimmick_StateMazeTravel(PlayerActor *p)
{
    s16 unusedScreenPos;
    s32 unusedValue;
    s16 screenX, screenY;

    p->qWorldX += p->qSpeedAirX;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        p->qWorldY = p->qWorldY - p->qSpeedAirY;
    } else {
        p->qWorldY = p->qWorldY + p->qSpeedAirY;
    }

    screenX = I(p->qWorldX) - gCameraState.x;
    screenY = I(p->qWorldY) - gCameraState.y;

    if ((screenX < -127) || (screenX > (DISPLAY_WIDTH + 127)) || (((s32)screenY <= -128)) || ((s32)screenY >= DISPLAY_HEIGHT + 128)) {
        Player_EnterStateNow(p, "shared.ground");
    }
}

void PlayerGimmick_EnterMazeExit(PlayerActor *p)
{
    p->idleLookTimer = 30;
    p->stateFn = PlayerGimmick_StateMazeExitApproach;
    PlayerGimmick_StateMazeExitApproach(p);
}

void PlayerGimmick_EnterUfoPlatform(PlayerActor *p)
{
    u8 *unusedBytePtr;

    Player_ResizeToStandingHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAGS_JUMPING))) | MOVE_FLAG_NO_PLAYER_BUMP;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->rotation = 0;
    p->identityBits.animState = PAS_RUN;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
    PlayerTag_AbortCharge(p);
    p->stateFn = PlayerGimmick_StateRideUfoPlatform;
    PlayerGimmick_StateRideUfoPlatform(p);
}

void PlayerGimmick_StateIceLauncherFlight(PlayerActor *p)
{
    if (!Player_EnforceStageBounds(p)) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);

        if (--p->idleLookTimer == 0) {
            p->stateFn = PlayerIceLauncher_ResolveLanding;
        }
    }
}



void PlayerState_Halted(PlayerActor *p) { }




void Player_ApplyFlightPhysics(PlayerActor *p)
{
    p->qAcceleration >>= 1;
    Player_ApplyAirSteering(p);
    Player_MoveByVelocity(p);
    Player_LevelAirRotation(p);
    Player_AirCollideTerrain(p);
    Player_LandOnObjectIfStanding(p);
    Player_EnforceStageBounds(p);
}









void PlayerGimmick_EnterSuctionDashUp(PlayerActor *p)
{
    PlayerGimmick_InitSuctionIntake(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = -0xC00;
    p->stateFn = PlayerGimmick_StateSuctionDashAlign;
    PlayerGimmick_StateSuctionDashAlign(p);
}

void PlayerGimmick_EnterSuctionDashDown(PlayerActor *p)
{
    PlayerGimmick_InitSuctionIntake(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0xC00;
    p->stateFn = PlayerGimmick_StateSuctionDashAlign;
    PlayerGimmick_StateSuctionDashAlign(p);
}

void PlayerGimmick_EnterSuctionDashLeft(PlayerActor *p)
{
    PlayerGimmick_InitSuctionIntake(p);
    p->qSpeedAirX = -0xC00;
    p->qSpeedAirY = -0x80;
    p->stateFn = PlayerGimmick_StateSuctionDashAlign;
    PlayerGimmick_StateSuctionDashAlign(p);
}

void PlayerGimmick_EnterSuctionDashRight(PlayerActor *p)
{
    PlayerGimmick_InitSuctionIntake(p);
    p->qSpeedAirX = 0xC00;
    p->qSpeedAirY = 0x80;
    p->stateFn = PlayerGimmick_StateSuctionDashAlign;
    PlayerGimmick_StateSuctionDashAlign(p);
}

void PlayerGimmick_StateSuctionDashAlign(PlayerActor *p)
{
    s16 *unusedCounterPtr;
    s16 unusedCounter;
    s32 qPosX;
    s32 qPosXStepped;
    s32 qPosY;
    s32 qPosYStepped;
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX;
    qTargetY = p->qAnchorY;
    qPosX = p->qWorldX;
    if (qPosX > qTargetX) {
        p->qWorldX = qPosX + 0xFFFFFE00;
    }
    qPosXStepped = p->qWorldX;
    if (qPosXStepped < qTargetX) {
        p->qWorldX = qPosXStepped + 0x200;
    }
    qPosY = p->qWorldY;
    if (qPosY > qTargetY) {
        p->qWorldY = qPosY + 0xFFFFFE00;
    }
    qPosYStepped = p->qWorldY;
    if (qPosYStepped < qTargetY) {
        p->qWorldY = qPosYStepped + 0x200;
    }

    if (--p->idleLookTimer == 0) {
        StageAudio_StopSong(SFX_SUCTION);
        StageAudio_PlaySong(SFX_SUCTION_EXIT);
        p->qWorldX = qTargetX;
        p->qWorldY = qTargetY;
        p->stateFn = PlayerGimmick_StateSuctionTravel;
        PlayerGimmick_StateSuctionTravel(p);
    }
}

void PlayerGimmick_EnterSuctionShotUp(PlayerActor *p)
{
    PlayerGimmick_PrepareSuctionShot(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = -0xA00;
    p->stateFn = PlayerGimmick_StateSuctionExitApproach;
    PlayerGimmick_StateSuctionExitApproach(p);
}

void PlayerGimmick_EnterSuctionShotDown(PlayerActor *p)
{
    PlayerGimmick_PrepareSuctionShot(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0xA00;
    p->stateFn = PlayerGimmick_StateSuctionExitApproach;
    PlayerGimmick_StateSuctionExitApproach(p);
}

void PlayerGimmick_EnterSuctionShotLeft(PlayerActor *p)
{
    PlayerGimmick_PrepareSuctionShot(p);
    p->qSpeedAirX = -0xA00;
    p->qSpeedAirY = 0;
    p->stateFn = PlayerGimmick_StateSuctionExitApproach;
    PlayerGimmick_StateSuctionExitApproach(p);
}

void PlayerGimmick_EnterSuctionShotRight(PlayerActor *p)
{
    PlayerGimmick_PrepareSuctionShot(p);
    p->qSpeedAirX = 0xA00;
    p->qSpeedAirY = 0;
    p->stateFn = PlayerGimmick_StateSuctionExitApproach;
    PlayerGimmick_StateSuctionExitApproach(p);
}

void PlayerGimmick_PrepareSuctionShot(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u8 *unusedBytePtr;

    Player_ResizeToCurledHitbox(p);
    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | MOVE_FLAGS_JUMPING;
    p->identityBits.animState = PAS_ROLL;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->idleLookTimer = 30;
    p->identityBits.grindRailId = 0;
    p->identityBits.launchedIntoAir = 0;
}

void PlayerGimmick_StateSuctionShotFly(PlayerActor *p)
{
    u32 newMoveState;

    p->qWorldX += p->qSpeedAirX;
    p->qWorldY += p->qSpeedAirY;

    if (--p->idleLookTimer == 0) {
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        newMoveState = (p->moveState & ((u32)~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_PUSHING))) | MOVE_FLAG_IN_AIR;
        p->moveState = newMoveState;
        if (newMoveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
    }
}

void PlayerGimmick_StateFerrisWheelHang(PlayerActor *p) { }

void PlayerGimmick_EnterIceSlideRight(PlayerActor *p)
{
    p->moveState &= ~MOVE_FLAG_FACING_LEFT;
    p->qSpeedGround = 0x300;
    PlayerGimmick_StartForcedSlide(p);
}

void PlayerGimmick_EnterIceSlideLeft(PlayerActor *p)
{
    p->moveState |= MOVE_FLAG_FACING_LEFT;
    p->qSpeedGround = -0x300;
    PlayerGimmick_StartForcedSlide(p);
}

void PlayerGimmick_StateIceSlide(PlayerActor *p)
{
    s16 unusedAbsA;
    s16 unusedAbsB;

    if (ABS(p->qSpeedGround) < Q(3)) {
        if ((s32)p->qSpeedGround < 0) {
            p->qSpeedGround = -Q(3);
        } else {
            p->qSpeedGround = +Q(3);
        }
    }
    Player_ApplySlopeGravity(p);
    if (!Player_EnforceStageBounds(p)) {
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_KeepGroundedOrFall(p);
        Player_SlipOnSteepSlope(p);
        if (p->stateFn != PlayerGimmick_StateIceSlide) {
            PlayerSfx_Stop(p, SFX_PANDA_CART);
        }
    }
}

void Player_EnterCurledBounce(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;

    p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY))) | MOVE_FLAGS_JUMPING;
    Player_SetCurledHitbox(p);
    p->identityBits.animState = PAS_SPIN_JUMP_SLOW;
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    p->rotation = 0;
    p->qSpeedGround = 0;
    p->stateFn = PlayerState_CurledBounce;
    PlayerState_CurledBounce(p);
}

void PlayerState_CurledBounce(PlayerActor *p)
{
    PlayerAnim_UpdateJumpPhase(p);
    if ((Player_EnforceStageBounds(p) << 0x10) == 0) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);
        if ((s32)p->qSpeedAirY >= 0) {
            p->identityBits.animState = PAS_FALL;
            Player_SetStandingHitbox(p);
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        }
    }
}

void Player_UnreferencedNoOp(void) { }









void PlayerGimmick_EnterSpringPlatformLaunch(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u32 prevMoveState;

    PlayerGimmick_ApplySpringVelocity(p);
    prevMoveState = p->moveState;
    if (prevMoveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (prevMoveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        bodySprite = p->bodyDraw;
        bodySprite->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.animState = PAS_JUMP;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_EnterSpringLaunch(PlayerActor *p)
{
    PlayerDrawBlock *bodySprite;
    u32 unusedMoveState;

    PlayerGimmick_ApplySpringVelocity(p);
    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & ((u32)~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_SPINNING))) | MOVE_FLAG_TAG_ACTION_CHARGED;
        p->identityBits.animState = PAS_TAG_ACTION_JUMP;
        Player_ResizeToStandingHitbox(p);
        bodySprite = p->bodyDraw;
        bodySprite->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->identityBits.animState = PAS_JUMP;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_EnterSpringLaunchBoosted(PlayerActor *p)
{
    PlayerGimmick_ApplySpringVelocity(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->identityBits.animState = PAS_JUMP;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void PlayerGimmick_StateBouncyBarHold(PlayerActor *p) { }

void PlayerGimmick_StateActRingWarp(PlayerActor *p)
{
    if (--p->idleLookTimer <= 0) {
        if (p->identityBits.inputSource == 1) {
            RingWarp_Create(gStageData.nextMapIndex);
        }
        p->stateFn = PlayerState_AwaitStageExit;
    }
}

void PlayerGimmick_StateFactoryRingWarp(PlayerActor *p)
{
    if (--p->idleLookTimer <= 0) {
        RingWarp_CreateFactory();
        p->stateFn = PlayerState_AwaitStageExit;
    }
}

void PlayerGimmick_StateBonusUfoWarp(PlayerActor *p)
{
    p->identityBits.hideLimbsOnce = 1;
    if (--p->idleLookTimer == 0) {
        RingWarp_Create((s16)p->gimmickArg);
        p->stateFn = PlayerState_AwaitStageExit;
    }
}

void PlayerState_AwaitStageExit(PlayerActor *p) { p->identityBits.hideLimbsOnce = 1; }

void PlayerState_HeldByObject(PlayerActor *p) { }

void PlayerGimmick_StateWaterfallAirborne(PlayerActor *p)
{
    PlayerTag_AbortCharge(p);
    Player_ApplyAirSteering(p);
    if (!Player_EnforceStageBounds(p)) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);
    }
}

void Player_EnterScriptedRunRight(PlayerActor *p)
{
    p->identityBits.animState = PAS_RUN;
    p->qWorldY = Q(177);
    PlayerTag_AbortCharge(p);
    p->moveState &= ~MOVE_FLAG_TAG_PAIRED;
    p->moveState &= ~MOVE_FLAG_IN_AIR;
    p->stateFn = PlayerState_ScriptedRunRight;
    PlayerState_ScriptedRunRight(p);
}

void PlayerState_ScriptedRunRight(PlayerActor *p)
{
    p->qSpeedGround = Q(3);
    Player_GroundSpeedToVelocity(p);
    Player_MoveByVelocity(p);
    Player_KeepGroundedOrFall(p);
    Player_SlipOnSteepSlope(p);

    if (I(p->qWorldX) > Q(6.421875)) {
        p->identityBits.animState = PAS_LOOK_UP;
        p->qSpeedGround = 0;
        p->stateFn = PlayerState_ScriptedWalkDone;
    }
}

void PlayerState_BreatheAirBubble(PlayerActor *p)
{
    if (!Player_EnforceStageBounds(p)) {
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_KeepGroundedOrFall(p);
        Player_SlipOnSteepSlope(p);
        if (p->bodyDraw->s.frameFlags & 0x4000) {
            ModPlayerState_Enter(p, "shared.ground");
        }
    }
}

void Player_EnterUncontrolledFall(PlayerActor *p)
{
    PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP);

    p->moveState &= ~(MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_RESERVED_BIT21
                      | MOVE_FLAG_NO_WALL_COLLISION | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_GRINDING | MOVE_FLAG_ATTACK_ACTION | MOVE_FLAG_ATTACK_REBOUND | MOVE_FLAG_AIR_TURN_LOCKED
                      | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_RESERVED_BIT10 | MOVE_FLAG_PUSHING | MOVE_FLAG_SPINDASH_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAGS_JUMPING);
    p->identityBits.reserved2BBit5 = 0;
    p->identityBits.airActionPhase = 0;
    p->reserved99 = 0;
    p->reserved9A = 0;
    p->qLookShiftY = 0;
    p->moveState |= MOVE_FLAG_IN_AIR;
    PlayerBoost_Cancel(p);
    p->stateFn = PlayerState_UncontrolledFall;
    PlayerState_UncontrolledFall(p);
}

void PlayerState_UncontrolledFall(PlayerActor *p)
{
    if (!Player_EnforceStageBounds(p)) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);
    }
}

void PlayerGimmick_EnterOmochaoPickUp(PlayerActor *p)
{
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_SHARED_OMOCHAO_PICK_PICK_UP;
    p->stateFn = PlayerGimmick_StateOmochaoHold;
    PlayerGimmick_StateOmochaoHold(p);
}

void PlayerGimmick_EnterOmochaoSitDown(PlayerActor *p)
{
    p->identityBits.animState = PAS_SHARED_OMOCHAO_PICK_SQUAT;
    p->stateFn = PlayerGimmick_StateOmochaoHold;
    PlayerGimmick_StateOmochaoHold(p);
}

void PlayerGimmick_StateOmochaoHold(PlayerActor *p) { }

void PlayerMp_StartTeleport(PlayerActor *p)
{
    p->hurtGraceFrames = DURATION_FRAMES(0, 1);
    PlayerTag_AbortCharge(p);
    p->idleLookTimer = 0;
    p->stateFn = PlayerMp_StateTeleportAwaitSync;
    PlayerMp_StateTeleportAwaitSync(p);
}

void PlayerMp_StateTeleportCountdown(PlayerActor *p)
{
    if (((p->idleLookTimer & 7) == 0) && (p->identityBits.inputSource == 1)) {
        MpSync_QueueTeleportGoEvent();
    }

    if (++p->idleLookTimer > 0x1F) {
        p->qLookShiftY = 0;
        PlayerMp_TeleportToDestination(p);
    }
}





void Player_UpdateAirMotion(PlayerActor *p)
{
    Player_ApplyAirSteering(p);

    if (!Player_EnforceStageBounds(p)) {
        Player_ApplyGravity(p);
        Player_MoveByVelocity(p);
        Player_LevelAirRotation(p);
        Player_AirCollideTerrain(p);
        Player_LandOnObjectIfStanding(p);
    }
}




void Player_EnterAirTrickUpSonicAmy(PlayerActor *p) { ModPlayerState_Enter(p, "sonic.air_trick_up"); }

void Player_EnterAirTrickUpCreamTails(PlayerActor *p) { ModPlayerState_Enter(p, "cream.trick_up"); }

void Player_EnterAirTrickDownSonic(PlayerActor *p) { ModPlayerState_Enter(p, "sonic.bound_attack"); }

void Player_EnterAirTrickDownCreamTails(PlayerActor *p) { ModPlayerState_Enter(p, "cream.trick_down"); }

void Player_EnterAirTrickDownAmy(PlayerActor *p) { ModPlayerState_Enter(p, "amy.hammer_dive"); }

void Player_EnterAirTrickForwardSonicAmy(PlayerActor *p) { ModPlayerState_Enter(p, "sonic.trick_neutral"); }

void Player_EnterAirTrickForwardCreamTails(PlayerActor *p) { ModPlayerState_Enter(p, "cream.trick_forward"); }

void Player_LandOnFloorOrCeiling(PlayerActor *p)
{
    if (p->qSpeedAirY >= 0) {
        Player_TryLandOnFloor(p);
        Player_TryLandOnCeiling(p);
        return;
    }
    Player_TryLandOnCeiling(p);
    Player_TryLandOnFloor(p);
}

void Player_TryLandOnFloor(PlayerActor *p)
{
    u8 hitAngle[4];
    u32 farDist;
    s32 floorDist;

    floorDist = Player_ProbeFloorOrCeiling(1U, p, hitAngle, &farDist);
    if (floorDist <= 0) {
        if (p->moveState & MOVE_FLAG_IN_AIR) {
            Player_LandEvent(p);
        }
        p->moveState &= ~(MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
        p->qWorldY += floorDist << 8;
        p->rotation = hitAngle[0];
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
}

void Player_TryLandOnCeiling(PlayerActor *p)
{
    u8 hitAngle[4];
    u32 farDist;
    s32 ceilingDist;

    ceilingDist = Player_ProbeFloorOrCeiling(0U, p, hitAngle, &farDist);
    if (ceilingDist <= 0) {
        if (p->moveState & MOVE_FLAG_IN_AIR) {
            Player_LandEvent(p);
        }
        p->moveState &= ~(MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
        p->qWorldY += ceilingDist << 8;
        p->rotation = hitAngle[0];
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
}

void PlayerGimmick_MazeStepTowardNode(PlayerActor *p)
{
    s32 qTargetX;
    s32 qTargetY;

    qTargetX = p->qAnchorX;
    qTargetY = p->qAnchorY;

    PlayerTag_AbortCharge(p);
    if (p->qWorldX > qTargetX) {
        p->qWorldX -= Q(2);
    }
    if (p->qWorldX < qTargetX) {
        p->qWorldX += Q(2);
    }
    if (p->qWorldY > qTargetY) {
        p->qWorldY -= Q(2);
    }
    if (p->qWorldY < qTargetY) {
        p->qWorldY += Q(2);
    }
    p->idleLookTimer--;
}

void PlayerGimmick_StartForcedSlide(PlayerActor *p)
{
    PlayerDrawBlock *bodyInfo;

    Player_ResizeToCurledHitbox(p);
    p->moveState &= ~(MOVE_FLAG_TAG_PAIRED | MOVE_FLAG_ON_ENTITY);
    p->moveState |= MOVE_FLAG_SPINNING;
    PlayerTag_AbortCharge(p);
    p->identityBits.animState = PAS_ICE_SKATE;
    bodyInfo = p->bodyDraw;
    bodyInfo->s.frameFlags &= ~0x4000;
    p->identityBits.grindRailId = 0;
    PlayerSfx_Start(p, SFX_PANDA_CART);
    p->stateFn = PlayerGimmick_StateIceSlide;
    PlayerGimmick_StateIceSlide(p);
}

void PlayerState_ScriptedWalkDone(PlayerActor *p) { }

void PlayerSuperSonic_StateSpawn(PlayerActor *p)
{
    s16 *unusedPtr;
    PlayerExtraBossState *sonicData;

    sonicData = p->moveScratch.bossData;
    Player_ClearTransientState(p);
    gStageData.ringCount = 50;
    p->identityBits.animState = PAS_SUPER_SONIC_MOVE_0;
    p->identityBits.character = CHARACTER_SONIC;
    p->starPowerFrames = 0;
    p->hurtGraceFrames = 0;
    sonicData->superSonic.bufferedTrick = 0;
    sonicData->superSonic.outOfLives = 0;
    sonicData->superSonic.boostEngageDelay = 0;
    p->qWorldX = Q(gCameraState.x);
    p->qWorldY = Q(gCameraState.y + 104);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->moveScratch2.scratchBytes[0] = 0;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateWaitForStart);
    PlayerSuperSonic_StateWaitForStart(p);
}

void PlayerSuperSonic_EnterFlying(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    u8 *unusedPtr;
    u16 keyInput;

    sonicData = p->moveScratch.bossData;
    Player_ClearTransientState(p);
    p->identityBits.animState = PAS_SUPER_SONIC_MOVE_0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->rotation = 0;
    p->ringCollectBlocked = 0;
    if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != 0)) {
        PlayerState_AssignHandler(p, PlayerSuperSonic_StateFlyingRemote);
        PlayerExtraBoss_FollowCameraWrap(p);
        PlayerExtraBoss_MoveWithScroll(p);
        PlayerExtraBoss_ClampToScreen(p);

        PlayerBoost_TickEngageDelay(p);

        if (p->identityBits.animPattern == 0) {
            p->identityBits.animState = PAS_SUPER_SONIC_MOVE_3;
        } else {
            p->identityBits.animState = PAS_RESET;
        }
    } else {
        keyInput = p->heldKeys & gStageData.padLayout.keyTrick;
        if (keyInput != 0) {
            keyInput = A_BUTTON;
        }
        sonicData->superSonic.bufferedTrick = keyInput;
        PlayerState_AssignHandler(p, PlayerSuperSonic_StateFlying);
        PlayerSuperSonic_StateFlying(p);
    }
}

const PlayerAnimStateId kPlayerSuperSonicDashAnims[8] = {
    PAS_SUPER_SONIC_DASH_RIGHT, PAS_SUPER_SONIC_DASH_DOWN_RIGHT,  PAS_SUPER_SONIC_DASH_DOWN, PAS_SUPER_SONIC_DASH_DOWN_LEFT,
    PAS_SUPER_SONIC_DASH_LEFT, PAS_SUPER_SONIC_DASH_UP_LEFT, PAS_SUPER_SONIC_DASH_UP, PAS_SUPER_SONIC_DASH_UP_RIGHT,
};

const PlayerAnimStateId kPlayerSuperSonicDashEndAnims[8] = {
    PAS_SUPER_SONIC_DASH_END_RIGHT, PAS_SUPER_SONIC_DASH_END_DOWN_RIGHT, PAS_SUPER_SONIC_DASH_END_DOWN, PAS_SUPER_SONIC_DASH_END_DOWN_LEFT,
    PAS_SUPER_SONIC_DASH_END_LEFT, PAS_SUPER_SONIC_DASH_END_UP_LEFT, PAS_SUPER_SONIC_DASH_END_UP, PAS_SUPER_SONIC_DASH_END_UP_RIGHT,
};

// NOTE(Jace):
// It seems like the diagonal values are LOWER than they should be to me.
// From the axis-aligned values we can infer dash accelerations should be 8.00.
// That means, in the diagonal it should be ~5.65685 per axis (or: sin(+/- 45 deg|135 deg) * 8.0)
//
// sin(45 deg) * 8  = ~5.65685
// 0.65685 * 256 = ~168.155 (so the fraction should be 168 (0xA8))
//
// But the fraction they chose is 153 (0x99).
// 153 / 256 = ~0.59765625
// 168 / 256 =  0.65625
//
// A delta of ~9%!
//
// I might be missing something here,
// but it seems like they made diagonal movement lower than it should have been.
// Whether or not it was an error or on purpose, I don't know.

#if !PATCH_SUPER_SONIC_DASH_DIAGONAL
#define SUPER_DASH_SPEED_STRAIGHT Q(8.0)
#define SUPER_DASH_SPEED_SLANTED Q(5.59765625)
#else
#define SUPER_DASH_SPEED_STRAIGHT Q(8.0)
#define SUPER_DASH_SPEED_SLANTED Q(5.65685424)
#endif

const s16 kPlayerSuperDashVectors[8][2] = {
    { +SUPER_DASH_SPEED_STRAIGHT, +0 }, //
    { +SUPER_DASH_SPEED_SLANTED, +SUPER_DASH_SPEED_SLANTED }, //
    { +0, +SUPER_DASH_SPEED_STRAIGHT }, //
    { -SUPER_DASH_SPEED_SLANTED, +SUPER_DASH_SPEED_SLANTED }, //
    { -SUPER_DASH_SPEED_STRAIGHT, +0 }, //
    { -SUPER_DASH_SPEED_SLANTED, -SUPER_DASH_SPEED_SLANTED }, //
    { +0, -SUPER_DASH_SPEED_STRAIGHT }, //
    { +SUPER_DASH_SPEED_SLANTED, -SUPER_DASH_SPEED_SLANTED }, //
};

void PlayerSuperSonic_StartDash(PlayerActor *p)
{
    PlayerExtraBossState *sonicData = p->moveScratch.bossData;

    p->identityBits.animState = kPlayerSuperSonicDashAnims[sonicData->superSonic.dashDir];
    p->qSpeedAirX = kPlayerSuperDashVectors[sonicData->superSonic.dashDir][0];
    p->qSpeedAirY = kPlayerSuperDashVectors[sonicData->superSonic.dashDir][1];
    sonicData->superSonic.dashFrame = 0;
    p->moveScratch2.scratchBytes[0] |= 1;
    PlayerBoost_Cancel(p);
    m4aSongNumStart(SFX_AIR_DASH);
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateDash);
    PlayerSuperSonic_StateDash(p);
}

void PlayerSuperSonic_StateDash(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    s16 qSpeedX;
    s16 unusedHalf;
    s32 unusedSpeedX;
    s32 unusedValue;
    u8 *unusedFlagsPtr;
    u8 unusedByte;

    sonicData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrapFast(p);
    PlayerExtraBoss_MoveWithFastScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    unusedSpeedX = p->qSpeedAirX;
    qSpeedX = p->qSpeedAirX;
    if (qSpeedX != 0) {
        if ((s32)qSpeedX < 0) {
            p->qSpeedAirX += 0x64;
            if (p->qSpeedAirX >= 0) {
                p->qSpeedAirX = 0;
            }
        } else {
            p->qSpeedAirX -= 0x64;
            if (p->qSpeedAirX <= 0) {
                p->qSpeedAirX = 0;
            }
        }
    }

    if (p->qSpeedAirY != 0) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY += 0x64;
            if (p->qSpeedAirY >= 0) {
                p->qSpeedAirY = 0;
            }
        } else {
            p->qSpeedAirY -= 0x64;
            if (p->qSpeedAirY <= 0) {
                p->qSpeedAirY = 0;
            }
        }
    }

    sonicData->superSonic.dashFrame += 1;
    switch (sonicData->superSonic.dashFrame) {
        case 8:
            p->identityBits.animState = kPlayerSuperSonicDashEndAnims[sonicData->superSonic.dashDir];
            return;
        case 20:
            sonicData->superSonic.dashFrame = 0;
            sonicData->superSonic.boostEngageDelay = 8;
            p->moveScratch2.scratchBytes[0] &= 0xFE;
            PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
            return;
    }
}

void PlayerSuperSonic_StateTagCharge(PlayerActor *p)
{
    PlayerExtraBossState *unusedData;
    PlayerExtraBossState *sonicData;
    s16 unusedHalf;
    s16 unusedHalf2;
    s32 releaseNow;
    u16 unusedHalf3;
    u16 unusedHalf4;

    releaseNow = 0;
    sonicData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_ApplyChargeFlightInput(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);

    PlayerBoost_TickEngageDelay(p);

    if (p->heldKeys & gStageData.padLayout.keyTrick) {
        if (++sonicData->superSonic.chargeFrames > 480) {
            sonicData->superSonic.chargeFrames--;
        }
        goto block_13;
    } else {
        if (sonicData->superSonic.chargeFrames < 120) {
            sonicData->superSonic.tagPowerFrames = 0;
            PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
        } else {
            if (sonicData->superSonic.chargeFrames <= 0xEF) {
                sonicData->superSonic.tagPowerFrames = 60;
                goto block_14;
            } else if (sonicData->superSonic.chargeFrames < 0x168) {
                sonicData->superSonic.tagPowerFrames = 0x78;
                goto block_14;
            } else {
                sonicData->superSonic.tagPowerFrames = 0xF0;
                releaseNow = 1;
            }
        }
    }
block_13:
    if (releaseNow != 0) {
    block_14:
        PlayerState_AssignHandler(p, PlayerSuperSonic_StartTagRelease);
    }
}

void PlayerSuperSonic_StateTagRelease(PlayerActor *p)
{
    PlayerExtraBossState *unusedData;
    PlayerExtraBossState *sonicData;
    u8 unusedByte;

    sonicData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX = (u16)p->qSpeedAirX + 0x20;
    }
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);

    PlayerBoost_TickEngageDelay(p);

    if (--sonicData->superSonic.tagRecoilFrames == 0) {
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
    }
}

void PlayerSuperSonic_StateHurt(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    u8 *rotationPtr;
    u8 *bossFlags;

    rotationPtr = &p->rotation;
    *rotationPtr -= 0x10;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    sonicData = p->moveScratch.bossData;
    if ((s16)sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay -= 1;
    } else {
        PlayerBoost_Activate(p);
    }
    if ((s32)p->hurtGraceFrames <= 0x3C) {
        bossFlags = &p->moveScratch2.scratchBytes[0];
        *bossFlags &= 0xFD;
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
    }
}

void PlayerSuperSonic_StateParalysed(PlayerActor *p)
{
    PlayerExtraBossState *unusedData;
    PlayerExtraBossState *sonicData;
    s32 timerDrain;
    u16 unusedHalf;
    u8 *unusedFlagsPtr;

    sonicData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrapFast(p);
    PlayerExtraBoss_MoveWithFastScroll(p);
    PlayerExtraBoss_ClampToScreen(p);

    PlayerBoost_TickEngageDelay(p);

    if (sonicData->superSonic.paralysisTimer == 0) {
        p->moveScratch2.scratchBytes[0] &= 0xF7;
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
        return;
    }
    timerDrain = 1;
    if ((DPAD_ANY | gStageData.padLayout.keyJump | gStageData.padLayout.attack) & p->newKeys) {
        timerDrain = 5;
    }

    sonicData->superSonic.paralysisTimer -= timerDrain;
    if (sonicData->superSonic.paralysisTimer <= 0) {
        sonicData->superSonic.paralysisTimer = 0U;
    }
}

void PlayerSuperSonic_StartDashRebound(PlayerActor *p)
{
    PlayerExtraBossState *sonicData = p->moveScratch.bossData;

    if (p->qSpeedAirX != 0) {
        s32 qSpeedAirY = -kPlayerSuperDashVectors[sonicData->superSonic.dashDir][0];
        p->qSpeedAirX = qSpeedAirY;
    }
    if (p->qSpeedAirY != 0) {
        s32 qSpeedAirY = kPlayerSuperDashVectors[sonicData->superSonic.dashDir][1];
        p->qSpeedAirY = -qSpeedAirY;
    }

    p->moveScratch2.scratchBytes[0] &= ~1;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateDashRebound);
    PlayerSuperSonic_StateDashRebound(p);
}

void PlayerSuperSonic_StateDashRebound(PlayerActor *p)
{
    PlayerExtraBossState *sonicData = p->moveScratch.bossData;

    PlayerExtraBoss_FollowCameraWrap(p);

    if (p->qSpeedAirX != 0) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX += 0x64;
            if (p->qSpeedAirX >= 0) {
                p->qSpeedAirX = 0;
            }
        } else {
            p->qSpeedAirX -= 0x64;
            if (p->qSpeedAirX <= 0) {
                p->qSpeedAirX = 0;
            }
        }
    }

    if (p->qSpeedAirY != 0) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY += 0x64;
            if (p->qSpeedAirY >= 0) {
                p->qSpeedAirY = 0;
            }
        } else {
            p->qSpeedAirY -= 0x64;
            if (p->qSpeedAirY <= 0) {
                p->qSpeedAirY = 0;
            }
        }
    }

    if (p->qSpeedAirX == 0 && p->qSpeedAirY == 0) {
        sonicData->superSonic.boostEngageDelay = 8;
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
    }

    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
}

void PlayerEggman_StateSpawn(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    s16 *unusedPtr;

    eggmanData = p->moveScratch.bossData;
    Player_ClearTransientState(p);
    p->identityBits.animState = PAS_NEO_EGGMOBILE_A;
    p->identityBits.character = CHARACTER_TAILS;
    p->starPowerFrames = 0;
    p->hurtGraceFrames = 0;
    p->qWorldX = Q(gCameraState.x);
    p->qWorldY = Q(gCameraState.y + 104);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    eggmanData->superSonic.chargeFrames = 0;
    p->moveScratch2.scratchBytes[0] = 0;
    PlayerState_AssignHandler(p, PlayerEggman_StateWaitForStart);
    PlayerEggman_StateWaitForStart(p);
}

void PlayerEggman_StateTagCharge(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    s32 heldButtons;
    u32 isHolding;
    u8 chargeLevel;

    chargeLevel = 0;
    isHolding = 0;
    sonicData = gPlayers->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_ApplyChargeFlightInput(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != 0)) {
        heldButtons = (gStageData.padLayout.keyJump | gStageData.padLayout.attack | gStageData.padLayout.keyTrick) & p->heldKeys;
        isHolding = (u32)((0 - heldButtons) | heldButtons) >> 0x1F;
    } else if ((gStageData.padLayout.keyJump | gStageData.padLayout.attack) & p->heldKeys) {
        isHolding = 1;
    }
    if (isHolding != 0) {
        if (++sonicData->superSonic.chargeFrames > 0x01E0) {
            sonicData->superSonic.chargeFrames--;
        }
    } else if (sonicData->superSonic.chargeFrames < 0x78) {
        sonicData->superSonic.tagPowerFrames = (s16)isHolding;
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    } else if (sonicData->superSonic.chargeFrames < 0xF0) {
        sonicData->superSonic.tagPowerFrames = 0x3C;
        chargeLevel = 2;
    } else if (sonicData->superSonic.chargeFrames < 0x168) {
        sonicData->superSonic.tagPowerFrames = 0x78;
        chargeLevel = 3;
    } else {
        sonicData->superSonic.tagPowerFrames = 0xF0;
        chargeLevel = 4;
    }
    if (chargeLevel != 0) {
        p->rotation = chargeLevel;
        PlayerState_AssignHandler(p, PlayerEggman_StartRam);
    }
    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StateTagChargeRemote(PlayerActor *p)
{
    s16 chargePowers[4] = { 60, 120, 240, 0 };
    PlayerExtraBossState *sonicData = gPlayers->moveScratch.bossData;
    PlayerExtraBossState *eggmanData = p->moveScratch.bossData;

    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);

    switch (p->rotation) {
        case 2:
        case 3:
        case 4:
            sonicData->superSonic.tagPowerFrames = chargePowers[p->rotation - 2];
            eggmanData->eggmobile.isAttacking = 1;
            m4aSongNumStart(SFX_EGGMAN_RAM);
            PlayerState_AssignHandler(p, PlayerEggman_StateRamRemote);
            break;
        case 0:
            PlayerState_AssignHandler(p, PlayerEggman_StateFlyingRemote);
            break;
        case 1:
            if (++sonicData->superSonic.chargeFrames > 0x01E0) {
                sonicData->superSonic.chargeFrames--;
            }
            break;
    }
    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StartParalysis(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    u8 *unusedFlagsPtr;

    eggmanData = p->moveScratch.bossData;
    p->identityBits.animState = PAS_NEO_EGGMOBILE_H;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    if (eggmanData->eggmobile.paralysisTimer == 0) {
        eggmanData->eggmobile.paralysisTimer = 240;
        eggmanData->eggmobile.mashStep = 0;
        m4aSongNumStart(SFX_PLAYER_PARALYZED);
    }

    p->moveScratch2.scratchBytes[0] |= 8;
    PlayerState_AssignHandler(p, PlayerEggman_StateParalysed);
    PlayerEggman_StateParalysed(p);
}

void PlayerEggman_StateParalysed(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    s16 unusedHalf;
    u16 unusedHalf2;
    s16 timerDrain;
    u8 *bossFlags;

    eggmanData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrapFast(p);
    PlayerExtraBoss_MoveWithFastScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    if (eggmanData->superSonic.chargeFrames == 0) {
        bossFlags = &p->moveScratch2.scratchBytes[0];
        *bossFlags &= 0xF7;
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    } else {
        timerDrain = 1;
        if (DPAD_LEFT & p->heldKeys) {
            if (eggmanData->eggmobile.mashStep == 0) {
                eggmanData->eggmobile.mashStep += 1;
            }
        } else if ((DPAD_RIGHT & p->heldKeys) && (eggmanData->eggmobile.mashStep == 1)) {
            eggmanData->eggmobile.mashStep += 1;
        }
        if (eggmanData->eggmobile.mashStep == 2) {
            timerDrain += 2;
            eggmanData->eggmobile.mashStep = 0;
        }

        eggmanData->eggmobile.paralysisTimer -= timerDrain;
        if (eggmanData->eggmobile.paralysisTimer <= 0) {
            eggmanData->eggmobile.paralysisTimer = 0;
        }
    }
    PlayerEggman_UpdateSprite(p);
}

/* The GBA's 160-px screen only moves between y 0 and 80 of the 240-px extra stage, so its screen clamp keeps the
 * fight between world y 8 and 240. A taller view centres the whole level and shows more above and below it;
 * keep Super Sonic and Eggman inside the same band, where the boss's attacks reach. */
static void PlayerExtraBoss_ClampToLevelHeight(PlayerActor *p)
{
    u16 maxX, maxY;
    StageCamera_ResolveMaxCoords(gStageData.mapId, &maxX, &maxY);
    if (I(p->qWorldY) < 8) {
        p->qWorldY = Q(8);
    } else if (maxY > 0 && I(p->qWorldY) > (s32)maxY) {
        p->qWorldY = Q((s32)maxY);
    }
}

void PlayerExtraBoss_ClampToScreen(PlayerActor *p)
{
    s16 screenX;
    s16 screenY;
    s16 unusedHalf;
    s32 qWrappedX;
    s32 qPosX;
    s32 clampedX;
    s16 relX;

    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        if ((gStageData.playerIndex == 0) && (p->identityBits.character != CHARACTER_SONIC)) {
            p->qWorldX += 0x1000;
            return;
        }
        if ((gStageData.playerIndex != 1) || (p->identityBits.character != CHARACTER_SONIC)) {
            goto block_6;
        }
    } else {
    block_6:
        qPosX = p->qWorldX;
        relX = (qPosX >> 8) - gCameraState.x;
        if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
            s32 wrapThresh = MAX(0x1E0, (s32)DISPLAY_WIDTH + 240);
            if (ABS(relX) > wrapThresh) {
                qWrappedX = qPosX + 0xFFF5B000;
                p->qWorldX = qWrappedX;
                relX = (qWrappedX >> 8) - gCameraState.x;
            }
        }
        screenX = (s16)relX;
        if ((s32)screenX <= 7) {
            clampedX = gCameraState.x + 8;
            goto block_15;
        }
        if ((s32)screenX > (s32)DISPLAY_WIDTH - 8) {
            clampedX = gCameraState.x + DISPLAY_WIDTH - 8;
        block_15:
            p->qWorldX = clampedX << 8;
        }
        screenY = ((s32)p->qWorldY >> 8) - gCameraState.y;
        if ((s32)screenY <= 7) {
            p->qWorldY = Q(gCameraState.y + 8);
        } else if ((s32)screenY > (s32)DISPLAY_HEIGHT) {
            p->qWorldY = Q(gCameraState.y + DISPLAY_HEIGHT);
        }
        PlayerExtraBoss_ClampToLevelHeight(p);
    }
}

void PlayerExtraBoss_ClampToScreenAxis(PlayerActor *p, u8 axis)
{
    s16 screenPos;
    if ((ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP)
        || (((gStageData.playerIndex != PLAYER_SLOT_A) || (p->identityBits.character == CHARACTER_SONIC))
            && ((gStageData.playerIndex != PLAYER_SLOT_B) || (p->identityBits.character != CHARACTER_SONIC)))) {
        if (axis == 0) {
            screenPos = (p->qWorldX >> 8) - gCameraState.x;
            if (screenPos <= 7) {
                p->qWorldX = Q(gCameraState.x + 8);
            } else if (screenPos > DISPLAY_WIDTH) {
                p->qWorldX = Q(gCameraState.x + DISPLAY_WIDTH);
            }
        } else {
            screenPos = (p->qWorldY >> 8) - gCameraState.y;
            if (screenPos <= 7) {
                p->qWorldY = Q(gCameraState.y + 8);
            } else if (screenPos > DISPLAY_HEIGHT) {
                p->qWorldY = Q(gCameraState.y + DISPLAY_HEIGHT);
            }
            PlayerExtraBoss_ClampToLevelHeight(p);
        }
    }
}

void PlayerExtraBoss_ApplyFlightInput(PlayerActor *p)
{
    s32 qSpeedY;
    s32 unusedSlot1;
    s32 unusedSlot2;
    s32 unusedSlot3;
    s32 unusedSlot4;
    s32 unusedSlot5;
    s32 unusedSlot6;
    s32 unusedSlot7;
    s16 unusedSlot8;
    u16 unusedSlot9;
    u16 unusedSlot10;
    u16 unusedSlot11;
    s16 unusedSlot12;
    s16 unusedSlot13;
    s16 unusedSlot14;
    s16 unusedSlot15;
    bool32 playerNotSonic = (p->identityBits.character == CHARACTER_SONIC) ? FALSE : TRUE;

    if (DPAD_UP & p->heldKeys) {
        p->qSpeedAirY -= 0x40;
    } else if (DPAD_DOWN & p->heldKeys) {
        p->qSpeedAirY += 0x40;
    } else {
        if (p->qSpeedAirY != 0) {
            if (p->qSpeedAirY < 0) {
                p->qSpeedAirY += 0x10;
            } else {
                p->qSpeedAirY -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirY) < 0x40) {
            p->qSpeedAirY = 0;
        }
    }

    if (ABS(p->qSpeedAirY) > Q(2)) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = -Q(2);
        } else {
            p->qSpeedAirY = +Q(2);
        }
    }

    if (DPAD_LEFT & p->heldKeys) {
        p->qSpeedAirX -= Q(0.25);
    } else if (DPAD_RIGHT & p->heldKeys) {
        p->qSpeedAirX += Q(0.25);
    } else {
        if (p->qSpeedAirX != 0) {
            if (p->qSpeedAirX < 0) {
                p->qSpeedAirX += 0x10;
            } else {
                p->qSpeedAirX -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirX) < 0x40) {
            p->qSpeedAirX = 0;
        }
    }

    if (ABS(p->qSpeedAirX) > Q(2)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(2);
        } else {
            p->qSpeedAirX = +Q(2);
        }
    }
    qSpeedY = (s16)p->qSpeedAirY;
    if ((s32)qSpeedY < 0) {
        p->identityBits.animState = (!playerNotSonic) ? PAS_SUPER_SONIC_MOVE_1 : PAS_NEO_EGGMOBILE_B;
    } else if ((s32)qSpeedY > 0) {
        p->identityBits.animState = (!playerNotSonic) ? PAS_SUPER_SONIC_MOVE_2 : PAS_NEO_EGGMOBILE_C;
    } else {
        p->identityBits.animState = (!playerNotSonic) ? PAS_SUPER_SONIC_MOVE_0 : PAS_NEO_EGGMOBILE_A;
    }
}

void PlayerExtraBoss_ApplyChargeFlightInput(PlayerActor *p)
{
    if (DPAD_UP & p->heldKeys) {
        p->qSpeedAirY -= Q(0.25);
    } else if (DPAD_DOWN & p->heldKeys) {
        p->qSpeedAirY += Q(0.25);
    } else {
        if (p->qSpeedAirY != 0) {
            if (p->qSpeedAirY < 0) {
                p->qSpeedAirY += 0x10;
            } else {
                p->qSpeedAirY -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirY) < Q(0.25)) {
            p->qSpeedAirY = 0;
        }
    }

    if (ABS(p->qSpeedAirY) > Q(1.5)) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = -Q(1.5);
        } else {
            p->qSpeedAirY = +Q(1.5);
        }
    }

    if (DPAD_LEFT & p->heldKeys) {
        p->qSpeedAirX -= Q(0.25);
    } else if (DPAD_RIGHT & p->heldKeys) {
        p->qSpeedAirX += Q(0.25);
    } else {
        if (p->qSpeedAirX != 0) {
            if (p->qSpeedAirX < 0) {
                p->qSpeedAirX += 0x10;
            } else {
                p->qSpeedAirX -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirX) <= 0x3F) {
            p->qSpeedAirX = 0;
        }
    }

    if (ABS(p->qSpeedAirX) > Q(1.5)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(1.5);
        } else {
            p->qSpeedAirX = +Q(1.5);
        }
    }
}

void PlayerExtraBoss_CheckTagChargeInput(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    if (p->identityBits.character == CHARACTER_SONIC) {
        sonicData = p->moveScratch.bossData;
        if (ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) {
            if ((p->newKeys & gStageData.padLayout.keyTrick) || (sonicData->superSonic.bufferedTrick != 0)) {
                sonicData->superSonic.bufferedTrick = 0;
                PlayerState_AssignHandler(p, PlayerSuperSonic_StartTagCharge);
            }
        } else {
            sonicData->superSonic.bufferedTrick = 0;
        }
    } else if (ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) {
        if (gPlayers->identityBits.animState == PAS_SUPER_SONIC_TAG_ACTION_0) {
            PlayerState_AssignHandler(p, PlayerEggman_StartTagAssist);
        }
    } else if ((gStageData.padLayout.keyJump | gStageData.padLayout.attack | gStageData.padLayout.keyTrick) & p->newKeys) {
        PlayerState_AssignHandler(p, PlayerEggman_StartTagCharge);
    }
}

void PlayerSuperSonic_CheckDashInput(PlayerActor *p)
{
    u8 dashDir = 0;
    PlayerExtraBossState *sonicData = p->moveScratch.bossData;

    if (!(p->heldKeys & gStageData.padLayout.keyTrick)
        && ((gStageData.padLayout.keyJump | gStageData.padLayout.attack) & p->newKeys)) {
        if (DPAD_UP & p->heldKeys) {
            dashDir = 6;
            if (DPAD_LEFT & p->heldKeys) {
                dashDir = 5;
            } else if (DPAD_RIGHT & p->heldKeys) {
                dashDir = 7;
            }
        } else if (DPAD_DOWN & p->heldKeys) {
            dashDir = 2;
            if (DPAD_LEFT & p->heldKeys) {
                dashDir = 3;
            } else if (DPAD_RIGHT & p->heldKeys) {
                dashDir = 1;
            }
        } else if (DPAD_LEFT & p->heldKeys) {
            dashDir = 4;
        }
        sonicData->superSonic.dashDir = dashDir;
        PlayerState_AssignHandler(p, PlayerSuperSonic_StartDash);
    }
}

void PlayerFxSuperTagCharge_Create(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    SpriteInstance *s;
    struct TaskNode *t;
    PlayerTagSuperChargeFx *chargeFx;

    eggmanData = p->moveScratch.bossData;
    t = Tasks_Spawn(PlayerFxSuperCharge_TaskAdvanceLevel, sizeof(PlayerTagSuperChargeFx), 0x2100U, 0U, PlayerFxSuperTagCharge_OnDestroy);

    chargeFx = TASK_PAYLOAD(t);
    chargeFx->p = p;
    chargeFx->reserved08 = 1;
    chargeFx->chargeLevel = 0;
    chargeFx->qWorldX = p->qWorldX;
    chargeFx->qWorldY = p->qWorldY;

    s = &chargeFx->s;
    s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGING;
    s->variant = 0;
    s->oamOrderBits = 0x2C0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    s->frameFlags = 0x1000;
    s->x = I(chargeFx->qWorldX) - gCameraState.x;
    s->y = I(chargeFx->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
}

void PlayerFxSuperCharge_TaskAdvanceLevel(void)
{
    PlayerActor *p0 = &gPlayers[PLAYER_SLOT_A];
    PlayerExtraBossState *sonicData = p0->moveScratch.bossData;
    PlayerTagSuperChargeFx *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;
    PlayerActor *p;

    switch (strc->chargeLevel) {
        case 0x0:
            if (sonicData->superSonic.chargeFrames >= 70) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGING;
                s->variant = 1;
                strc->chargeLevel = 10;
            }
            break;
        case 10:
            if (sonicData->superSonic.chargeFrames >= 120) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGED;
                s->variant = 0;
                strc->chargeLevel = 11;
            }
            break;
        case 11:
            if (sonicData->superSonic.chargeFrames >= 180) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGED;
                s->variant = 1;
                strc->chargeLevel = 20;
            }
            break;
        case 20:
            if (sonicData->superSonic.chargeFrames >= 240) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGED;
                s->variant = 2;
                strc->chargeLevel = 21;
            }
            break;
        case 21:
            if (sonicData->superSonic.chargeFrames >= 300) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGED;
                s->variant = 3;
                strc->chargeLevel = 100;
            }
            break;
        case 100:
            if (sonicData->superSonic.chargeFrames >= 360) {
                s->animId = ANIMATION_SUPER_TAG_ACTION_CHARGED;
                s->variant = 4;
                strc->chargeLevel = 200;
            }
            break;
    }

    p = strc->p;
    strc->qWorldX = p->qWorldX;
    strc->qWorldY = p->qWorldY;

    if (ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) {
        if (p0->identityBits.animState != PAS_SUPER_SONIC_TAG_ACTION_0) {
            Tasks_Kill(gRunningTask);
            return;
        }
    } else if (gStageData.playerIndex == 0) {
        if (p->rotation != 1) {
            Tasks_Kill(gRunningTask);
            return;
        }
    } else if (!((gStageData.padLayout.keyJump | gStageData.padLayout.attack | gStageData.padLayout.keyTrick) & p->heldKeys)
               || (0xA & p->moveScratch2.scratchBytes[0])) {
        Tasks_Kill(gRunningTask);
        return;
    }

    s->x = I(strc->qWorldX) - gCameraState.x;
    s->y = I(strc->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

bool32 Player_CheckBodyHitboxOverlap(SpriteInstance *s, s32 offsetX, s32 offsetY, s16 hbIndex, PlayerActor *p)
{
    SpriteInstanceHb2 *sprite = &p->bodyDraw->s;

    if (!(p->moveState & MOVE_FLAG_DEAD)) {
        if ((s->hitboxSlots[hbIndex].index != -1) && (sprite->hitboxSlots[0].index != -1)) {
            if (DBOX_OVERLAP(offsetX, offsetY, s->hitboxSlots[hbIndex].bounds, I(p->qWorldX) + gCameraState.wrapDeltaX, I(p->qWorldY),
                             sprite->hitboxSlots[0].bounds)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

bool32 Player_CheckAttackHitboxOverlap(SpriteInstance *s, s32 offsetX, s32 offsetY, s16 hbIndex, PlayerActor *p)
{
    SpriteInstanceHb2 *sprite = &p->bodyDraw->s;

    if (!(p->moveState & MOVE_FLAG_DEAD)) {
        if ((s->hitboxSlots[hbIndex].index != -1) && (sprite->hitboxSlots[1].index != -1)) {
            if (DBOX_OVERLAP(offsetX, offsetY, s->hitboxSlots[hbIndex].bounds, I(p->qWorldX) + gCameraState.wrapDeltaX, I(p->qWorldY),
                             sprite->hitboxSlots[1].bounds)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

void PlayerExtraBoss_TakeHit(PlayerActor *p, u8 hitKind)
{
    if (p->hurtGraceFrames <= 0) {
        p->ringCollectBlocked = 1;
        if (p->identityBits.character == CHARACTER_SONIC) {
            PlayerExtraBossState *sonicData = p->moveScratch.bossData;
            if (hitKind == 1) {
                if (8 & p->moveScratch2.scratchBytes[0]) {
                    sonicData->superSonic.paralysisTimer = 0;
                    return;
                }
                p->hurtGraceFrames = 120;

                PlayerState_AssignHandler(p, PlayerSuperSonic_StartHurt);
            } else {
                PlayerState_AssignHandler(p, PlayerSuperSonic_StartParalysis);
            }
        } else {
            PlayerExtraBossState *eggmanData = p->moveScratch.bossData;
            PlayerExtraBossSuperSonic *eggmanFields = &eggmanData->superSonic;

            if (hitKind == 1) {
                if (8 & p->moveScratch2.scratchBytes[0]) {
                    eggmanFields->chargeFrames = 0;
                    return;
                }
                p->hurtGraceFrames = 120;
                PlayerState_AssignHandler(p, PlayerEggman_StartHurt);
                return;
            } else {
                PlayerState_AssignHandler(p, PlayerEggman_StartParalysis);
            }
        }
    }
}

void PlayerEggman_UpdateSprite(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    s16 unusedHalf;
    SpriteInstance *s;
    s32 unusedWord;
    s32 hidden;
    s8 newVariant;

    eggmanData = p->moveScratch.bossData;
    s = &eggmanData->eggmobileSprite.s;
    hidden = 0;
    if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == PLAYER_SLOT_A)) {
        switch (p->identityBits.animPattern) {
            case 0:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 0;
                break;
            case 2:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 9;
                break;
            case 3:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 0xA;
                break;
            case 1:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 1;
                break;
            case 4:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 0xB;
                break;
            case 5:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 0xC;
                break;
        }
    } else if (p->identityBits.animState != eggmanData->eggmobileSprite.lastAnimState) {
        switch ((u32)p->identityBits.animState) {
            case PAS_NEO_EGGMOBILE_A:
                s->animId = ANIMATION_EGGMAN_SIDE;
                s->variant = 0;
                break;
            case PAS_NEO_EGGMOBILE_B:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 9;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_C:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 0xA;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_D:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 1;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_E:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 0xB;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_F:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 2;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_G:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 0xC;
                s->variant = newVariant;
                break;
            case PAS_NEO_EGGMOBILE_H:
                s->animId = ANIMATION_EGGMAN_SIDE;
                newVariant = 6;
                s->variant = newVariant;
                break;
        }
        eggmanData->eggmobileSprite.lastAnimState = p->identityBits.animState;
    }

    s->x = (I(p->qWorldX) - gCameraState.x);
    s->y = (I(p->qWorldY) - gCameraState.y);

    if (gStageData.stageState == STAGE_STATE_INTRO) {
        if (gStageData.introObjFlags & INTRO_OBJ_TRANSLUCENT) {
            s->frameFlags |= FRAME_BIT_FIELD(OBJ_MODE, 1);
        } else {
            s->frameFlags &= ~FRAME_BIT_FIELD(OBJ_MODE, 1);
        }

        if (INTRO_OBJ_HIDDEN & gStageData.introObjFlags) {
            hidden = 1;
        }
    } else {
        s->frameFlags &= ~0x80;
    }
    SpriteAnim_Step(s);
    if (hidden == 0) {
        SpriteDraw_Emit(s);
    }
}

void PlayerExtraBoss_StartDeath(PlayerActor *p)
{
    s16 *unusedPtr;
    s16 *unusedPtr2;
    s16 unusedHalf;
    s16 unusedHalf2;
    s16 unusedHalf3;
    u32 unusedWord;

    if (p->identityBits.character == CHARACTER_SONIC) {
        Player_ClearTransientState(p);
        p->moveState &= ~(MOVE_FLAG_ON_ENTITY | MOVE_FLAG_FACING_LEFT);
        p->moveState |= MOVE_FLAG_DEAD;
        p->identityBits.animState = PAS_DEATH;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = (p->moveState & MOVE_FLAG_UNDERWATER) ? -Q(ModChar_DeathImpulse(p, TRUE)) : -Q(ModChar_DeathImpulse(p, FALSE));

        p->hurtGraceFrames = DURATION_FRAMES(0, 2);
        p->ringCollectBlocked = 1;
        Player_PlayEvent(p, MOD_SND_DEATH, SFX_HIT_WITH_NO_RINGS);
        Player_PlayEvent(p, MOD_SND_VOICE_DEATH, 0);
        PlayerBoost_Cancel(p);
        PlayerState_AssignHandler(p, PlayerSuperSonic_StateDying);
        PlayerSuperSonic_StateDying(p);
    } else {
        p->moveState |= MOVE_FLAG_DEAD;
        if ((gStageData.stageClock == (COURSE_TIME_LIMIT - 1)) && (gStageData.disableTimeLimit == 0)) {
            p->hurtGraceFrames = DURATION_FRAMES(0, 10);
        } else {
            p->hurtGraceFrames = DURATION_FRAMES(0, 2);
        }
        p->ringCollectBlocked = 1;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        PlayerState_AssignHandler(p, PlayerEggman_StateDying);
        PlayerEggman_StateDying(p);
    }
    gStageData.ringCount = 0;
}

void PlayerSuperSonic_StateDying(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    s32 qBaseX;
    s32 qWrapShift;
    s32 qScrollX;
    u8 prevLives;

    sonicData = p->moveScratch.bossData;
    if (gCameraState.wrapDeltaX != 0) {
        qBaseX = p->qWorldX + Q(gCameraState.wrapDeltaX) + Q(4.5);
        qWrapShift = 0;
        p->qWorldX = qBaseX + qWrapShift;
    } else {
        if (gCameraState.x == 0) {
            p->qWorldX -= 896;
        }
        qWrapShift = Q(gCameraState.wrapDeltaX);
        qBaseX = p->qWorldX;
        p->qWorldX = qBaseX + qWrapShift;
    }

    qScrollX = Q(3.5);
    if (p->identityBits.inputSource != 0x3) {
        if (gStageData.stageState != STAGE_STATE_PLAYING) {
            qScrollX = 0;
        }
        p->qWorldX += p->qSpeedAirX + qScrollX;
        p->qWorldY += p->qSpeedAirY;
    }
    Player_ApplyGravity(p);
    PlayerExtraBoss_ClampToScreenAxis(p, 0);

    if (p->hurtGraceFrames <= 0) {
        if (gStageData.lives == 0) {
            GameOver_Create();
            PlayerState_AssignHandler(p, PlayerState_Halted);
            sonicData->superSonic.outOfLives = 1;
        } else {
            gStageData.lives--;
            ModEvent_LifeLoss(p);
            SceneSwitch_ResetToCallback(&StageEntry_RespawnPlayers, 0);
        }
    }
}

void PlayerEggman_StateDying(PlayerActor *p)
{
    s32 qShiftedX;
    s32 qPrevWorldX;
    s32 unusedWord;

    qPrevWorldX = p->qWorldX;
    qShiftedX = qPrevWorldX - Q(1);
    p->qWorldX -= Q(1);

    if (gCameraState.wrapDeltaX != 0) {
        p->qWorldX = qShiftedX + Q(gCameraState.wrapDeltaX) + Q(4.5);
    } else {
        if (gCameraState.x == 0) {
            p->qWorldX = qPrevWorldX - Q(4.5);
        }
        p->qWorldX = p->qWorldX + Q(gCameraState.wrapDeltaX);
    }

    PlayerEggman_UpdateSprite(p);
}

void PlayerSuperSonic_StateWaitForStart(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    sonicData = p->moveScratch.bossData;
    if (sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay--;
    } else {
        PlayerBoost_Activate(p);
    }
    if (gStageData.stageState == STAGE_STATE_PLAYING) {
        gStageData.timer = 8;
        p->moveState &= ~MOVE_FLAG_IGNORE_INPUT;
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
    }
}

void PlayerSuperSonic_StateFlying(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_ApplyFlightInput(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    sonicData = p->moveScratch.bossData;
    if (sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay--;
    } else {
        PlayerBoost_Activate(p);
    }
    PlayerExtraBoss_CheckTagChargeInput(p);
    PlayerSuperSonic_CheckDashInput(p);
}

void PlayerEggman_StateWaitForStart(PlayerActor *p)
{
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    PlayerEggman_UpdateSprite(p);
    if (gStageData.stageState == STAGE_STATE_PLAYING) {
        p->moveState &= ~MOVE_FLAG_IGNORE_INPUT;
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    }
}

void PlayerEggman_EnterFlying(PlayerActor *p)
{
    Player_ClearTransientState(p);
    p->identityBits.animState = PAS_NEO_EGGMOBILE_A;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->rotation = 0;
    p->ringCollectBlocked = 0;

    if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == PLAYER_SLOT_A)) {
        PlayerState_AssignHandler(p, PlayerEggman_StateFlyingRemote);
        PlayerEggman_StateFlyingRemote(p);
        return;
    }
    PlayerState_AssignHandler(p, PlayerEggman_StateFlying);
    PlayerEggman_StateFlying(p);
}

void PlayerEggman_StateFlying(PlayerActor *p)
{
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_ApplyFlightInput(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    PlayerExtraBoss_CheckTagChargeInput(p);
    PlayerEggman_UpdateSprite(p);
}

void PlayerSuperSonic_StartTagCharge(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    sonicData = p->moveScratch.bossData;
    p->identityBits.animState = PAS_SUPER_SONIC_TAG_ACTION_0;
    sonicData->superSonic.chargeFrames = 0;
    sonicData->superSonic.tagPowerFrames = 0;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateTagCharge);
    PlayerSuperSonic_StateTagCharge(p);
}

void PlayerSuperSonic_StartTagRelease(PlayerActor *p)
{
    PlayerExtraBossState *sonicData = p->moveScratch.bossData;

    p->identityBits.animState = PAS_SUPER_SONIC_TAG_ACTION_1;
    p->qSpeedAirX = -0x200;
    p->qSpeedAirY = 0;
    sonicData->superSonic.tagRecoilFrames = 0x14;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateTagRelease);
    PlayerSuperSonic_StateTagRelease(p);
}

void PlayerEggman_StartTagAssist(PlayerActor *p)
{
    p->moveScratch.bossData->eggmobile.isAttacking = 0;
    p->moveScratch2.scratchBytes[0] |= 4;
    PlayerFxSuperTagCharge_Create(p);
    PlayerState_AssignHandler(p, PlayerEggman_StateTagAssist);
    PlayerEggman_StateTagAssist(p);
}

// TODO: Remove gotos!
void PlayerEggman_StateTagAssist(PlayerActor *p)
{
    p->qWorldX = gPlayers->qWorldX + Q(48);
    p->qWorldY = gPlayers->qWorldY;

    if (gPlayers->identityBits.animState == PAS_SUPER_SONIC_TAG_ACTION_0) {
        goto lbl;
    } else if (gPlayers->identityBits.animState > PAS_SUPER_SONIC_TAG_ACTION_0) {
        if (gPlayers->identityBits.animState == PAS_SUPER_SONIC_TAG_ACTION_1) {
            PlayerState_AssignHandler(p, PlayerEggman_StartRam);
            goto lbl;
        }
    }

    p->moveScratch2.scratchBytes[0] &= 0xFB;
    PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);

lbl:

    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StartRam(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData = p->moveScratch.bossData;

    p->identityBits.animState = PAS_NEO_EGGMOBILE_E;
    eggmanData->eggmobile.isAttacking = 1;
    p->qSpeedAirX = Q(8);
    p->qSpeedAirY = 0;
    m4aSongNumStart(SFX_EGGMAN_RAM);
    PlayerState_AssignHandler(p, PlayerEggman_StateRam);
    PlayerEggman_StateRam(p);
}

void PlayerEggman_StateRam(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    s16 unusedHalf;
    u8 *unusedFlagsPtr;

    eggmanData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX -= Q(0.25);
    } else {
        // NOTE: union variant b might not  be correct!
        eggmanData->eggmobile.isAttacking = 0;
        p->moveScratch2.scratchBytes[0] &= 0xFB;
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    }
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StartBounceBack(PlayerActor *p)
{
    u8 *unusedFlagsPtr;

    p->moveScratch.bossData->eggmobile.isAttacking = 0;
    p->moveScratch2.scratchBytes[0] &= 0xFB;
    p->qSpeedAirX = -0x800;
    p->qSpeedAirY = 0;
    PlayerState_AssignHandler(p, PlayerEggman_StateBounceBack);
    PlayerEggman_StateBounceBack(p);
}

void PlayerEggman_StateBounceBack(PlayerActor *p)
{
    PlayerExtraBoss_FollowCameraWrap(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX += Q(0.5);
    } else {
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    }
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    PlayerEggman_UpdateSprite(p);
}

void PlayerSuperSonic_StartHurt(PlayerActor *p)
{
    u8 *unusedFlagsPtr;

    p->identityBits.animState = PAS_SUPER_SONIC_MOVE_3;
    p->qSpeedAirX = -0x400;
    p->qSpeedAirY = 0;
    m4aSongNumStart(SFX_PLAYER_PARALYZED);
    p->moveScratch2.scratchBytes[0] |= 2;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateHurt);
    PlayerSuperSonic_StateHurt(p);
}

void PlayerSuperSonic_StartParalysis(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    u8 *unusedFlagsPtr;

    sonicData = p->moveScratch.bossData;
    p->identityBits.animState = PAS_SUPER_SONIC_PARALYSED;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    sonicData->superSonic.paralysisTimer = 0xF0;
    sonicData->superSonic.reserved0A = 0;
    m4aSongNumStart(SFX_PLAYER_PARALYZED);
    p->moveScratch2.scratchBytes[0] |= 8;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateParalysed);
    PlayerSuperSonic_StateParalysed(p);
}

void PlayerExtraBoss_EnterBounceBack(PlayerActor *p)
{
    if (p->identityBits.character == CHARACTER_SONIC) {
        PlayerState_AssignHandler(p, PlayerSuperSonic_StartBounceBack);
        return;
    }
    PlayerState_AssignHandler(p, PlayerEggman_StartBounceBack);
}

void PlayerSuperSonic_EnterDashRebound(PlayerActor *p) { PlayerState_AssignHandler(p, PlayerSuperSonic_StartDashRebound); }

void PlayerSuperSonic_StartBounceBack(PlayerActor *p)
{
    u8 *unusedFlagsPtr;

    p->moveScratch2.scratchBytes[0] &= 0xFE;
    p->qSpeedAirX = -0x800;
    p->qSpeedAirY = 0;
    PlayerState_AssignHandler(p, PlayerSuperSonic_StateBounceBack);
    PlayerSuperSonic_StateBounceBack(p);
}

void PlayerSuperSonic_StateBounceBack(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    PlayerExtraBoss_FollowCameraWrap(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX += Q(0.5);
    } else {
        PlayerState_AssignHandler(p, PlayerSuperSonic_EnterFlying);
    }
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    sonicData = p->moveScratch.bossData;
    if (sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay--;
        return;
    }
    PlayerBoost_Activate(p);
}

void PlayerEggman_StartHurt(PlayerActor *p)
{
    u8 *unusedFlagsPtr;

    p->identityBits.animState = PAS_NEO_EGGMOBILE_F;
    p->qSpeedAirX = -0x400;
    p->qSpeedAirY = 0;
    m4aSongNumStart(SFX_PLAYER_PARALYZED);
    p->moveScratch2.scratchBytes[0] |= 2;
    PlayerState_AssignHandler(p, PlayerEggman_StateHurt);
    PlayerEggman_StateHurt(p);
}

void PlayerEggman_StateHurt(PlayerActor *p)
{
    u8 *unusedPtr;
    u8 *unusedFlagsPtr;

    p->rotation -= 0x10;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    if ((s32)p->hurtGraceFrames <= 0x3C) {
        p->moveScratch2.scratchBytes[0] &= 0xFD;
        PlayerState_AssignHandler(p, PlayerEggman_EnterFlying);
    }
    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StartTagCharge(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    sonicData = gPlayers->moveScratch.bossData;
    p->rotation = 1;
    sonicData->superSonic.chargeFrames = 0;
    sonicData->superSonic.tagPowerFrames = 0;
    PlayerFxSuperTagCharge_Create(p);
    PlayerState_AssignHandler(p, PlayerEggman_StateTagCharge);
    PlayerEggman_StateTagCharge(p);
}

void PlayerExtraBoss_FollowCameraWrap(PlayerActor *p)
{
    s32 qWorldX;

    if (gCameraState.wrapDeltaX != 0) {
        qWorldX = p->qWorldX + Q(gCameraState.wrapDeltaX);
        p->qWorldX = qWorldX + Q(4.5);
    } else {
        if (gCameraState.x == 0) {
            p->qWorldX -= Q(3.5);
        }

        p->qWorldX += Q(gCameraState.wrapDeltaX);
    }
}

void PlayerExtraBoss_FollowCameraWrapFast(PlayerActor *p)
{
    s32 qWorldX;

    if (gCameraState.wrapDeltaX != 0) {
        qWorldX = p->qWorldX + Q(gCameraState.wrapDeltaX);
        p->qWorldX = qWorldX + Q(4.0);
    } else {
        if (gCameraState.x == 0) {
            p->qWorldX -= Q(4.0);
        }

        p->qWorldX += Q(gCameraState.wrapDeltaX);
    }
}

void PlayerExtraBoss_MoveWithScroll(PlayerActor *p)
{
    s32 qScrollX;

    qScrollX = Q(3.5);
    if (p->identityBits.inputSource != 3) {
        if (gStageData.stageState != STAGE_STATE_PLAYING) {
            qScrollX = 0;
        }
        p->qWorldX += p->qSpeedAirX + qScrollX;
        p->qWorldY += p->qSpeedAirY;
    }
}

void PlayerExtraBoss_MoveWithFastScroll(PlayerActor *p)
{
    s32 qScrollX;

    qScrollX = Q(4.0);
    if (p->identityBits.inputSource != 3) {
        if (gStageData.stageState != STAGE_STATE_PLAYING) {
            qScrollX = 0;
        }
        p->qWorldX += p->qSpeedAirX + qScrollX;
        p->qWorldY += p->qSpeedAirY;
    }
}

void PlayerSuperSonic_TickBoostResume(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;

    sonicData = p->moveScratch.bossData;
    if ((s16)sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay -= 1;
        return;
    }
    PlayerBoost_Activate(p);
}

void PlayerFxSuperTagCharge_OnDestroy(TaskNode *t) { }

void PlayerSuperSonic_StateFlyingRemote(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    s16 unusedHalf;

    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    sonicData = p->moveScratch.bossData;
    if (sonicData->superSonic.boostEngageDelay != 0) {
        sonicData->superSonic.boostEngageDelay--;
    } else {
        PlayerBoost_Activate(p);
    }

    if (p->identityBits.animPattern == 0) {
        p->identityBits.animState = PAS_SUPER_SONIC_MOVE_3;
    } else {
        p->identityBits.animState = PAS_RESET;
    }
}

void PlayerEggman_StateFlyingRemote(PlayerActor *p)
{
    PlayerExtraBossState *sonicData;
    PlayerExtraBossState *eggmanData;

    sonicData = gPlayers->moveScratch.bossData;
    eggmanData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    if (p->rotation != 0) {
        eggmanData->eggmobile.isAttacking = 0;
        sonicData->superSonic.chargeFrames = 0;
        sonicData->superSonic.tagPowerFrames = 0;
        PlayerFxSuperTagCharge_Create(p);
        PlayerState_AssignHandler(p, PlayerEggman_StateTagChargeRemote);
    }
    PlayerEggman_UpdateSprite(p);
}

void PlayerEggman_StateRamRemote(PlayerActor *p)
{
    PlayerExtraBossState *eggmanData;
    u8 remoteTagState;

    eggmanData = p->moveScratch.bossData;
    PlayerExtraBoss_FollowCameraWrap(p);
    PlayerExtraBoss_MoveWithScroll(p);
    PlayerExtraBoss_ClampToScreen(p);
    remoteTagState = p->rotation;
    if (remoteTagState == 0) {
        eggmanData->eggmobile.isAttacking = remoteTagState;
        PlayerState_AssignHandler(p, PlayerEggman_StateFlyingRemote);
    }
    PlayerEggman_UpdateSprite(p);
}

static void PlayerPhys_ApplyEvent(PlayerActor *p, PlayerPhysEvent ev)
{
    switch (ev) {
        case PLAYER_PHYS_EV_LAND:
            ModPlayerState_Enter(p, "shared.ground");
            break;
        case PLAYER_PHYS_EV_LAND_TAG_CHARGED:
            ModPlayerState_Enter(p, "tag.hold_walk");
            break;
        case PLAYER_PHYS_EV_LAND_ROLLING:
            ModPlayerState_Enter(p, "shared.spin_roll");
            break;
        case PLAYER_PHYS_EV_LEFT_GROUND:
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
            break;
        case PLAYER_PHYS_EV_WATER_FLOAT:
            ModPlayerState_Enter(p, "knuckles.water_float");
            break;
        case PLAYER_PHYS_EV_WATER_FLOAT_ALT:
            ModPlayerState_Enter(p, "cream.water_float_enter");
            break;
        case PLAYER_PHYS_EV_GLIDE_DROP:
            ModPlayerState_Enter(p, "knuckles.glide_drop");
            break;
        case PLAYER_PHYS_EV_NONE:
        default:
            break;
    }
}

static PlayerPhysEvent PlayerPhys_Air0x80000(PlayerActor *p);

s32 PlayerPhys_Sensor(s16 direction, PlayerActor *p, u8 *outAngle, u32 *outFarDist, PlayerPhysEvent *outEvent)
{
    u8 scratchAngle;
    u32 scratchFarDist;
    s32 dist;
    u16 dirIndex;
    u16 probeDir;
    s32 angleValue;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if (outEvent != NULL) {
        *outEvent = PLAYER_PHYS_EV_NONE;
    }
    dirIndex = direction;
    if (outAngle == NULL) {
        outAngle = &scratchAngle;
    }
    if (outFarDist == NULL) {
        outFarDist = &scratchFarDist;
    }
    if ((dirIndex != 2) && PlayerPhys_CheckWaterSurface(p, &ev)) {
        *outAngle = 0;
        *outFarDist = 0;
        p->qSpeedGround = p->qSpeedAirX;

        if (outEvent != NULL) {
            *outEvent = (p->moveState & MOVE_FLAG_SPINNING) ? PLAYER_PHYS_EV_LAND_ROLLING : PLAYER_PHYS_EV_LAND;
        }
        return 0;
    }
    if (outEvent != NULL && ev != PLAYER_PHYS_EV_NONE) {
        *outEvent = ev;
    }
    switch (dirIndex) {
        case 0:
            probeDir = 0;
            dist = Player_ProbeTerrainRaw(probeDir, p, outAngle, outFarDist);
            break;
        case 1:
            probeDir = 1;
            dist = Player_ProbeTerrainRaw(probeDir, p, outAngle, outFarDist);
            break;
        case 2:
            probeDir = 2;
            dist = Player_ProbeTerrainRaw(probeDir, p, outAngle, outFarDist);
            break;
        case 3:
            probeDir = 3;
            dist = Player_ProbeTerrainRaw(probeDir, p, outAngle, outFarDist);
            break;
        default:
            return 0;
    }

    angleValue = *outAngle;
    if (1 & angleValue) {
        *outAngle = 0;
    } else if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        s32 v = (0 - 128) - angleValue;
        *outAngle = v;
    }
    return dist;
}

s32 Player_ProbeTerrain(s16 direction, PlayerActor *p, u8 *outAngle, u32 *outFarDist)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    s32 res = PlayerPhys_Sensor(direction, p, outAngle, outFarDist, &ev);
    PlayerPhys_ApplyEvent(p, ev);
    return res;
}

s32 Player_ProbeTerrainRaw(u16 direction, PlayerActor *p, u8 *outAngle, u32 *outFarDist)
{
    u8 scratchAngle;
    u8 angleA;
    u8 angleB;
    u32 scratchFarDist;
    s32 unusedWord;
    s32 nearDist;
    s32 distA;
    s32 distB;
    s16 worldX;
    s16 worldY;
    u32 scanLayer;
    /* Step 3C2 item 5: the side tested, for the points between its two ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    u32 bLayer = 0;
    bool32 bLonger = FALSE;
    TerrainTileAngleProbeFn bFn = Terrain_ProbeTileAngleAlongX;

    if (outAngle == NULL) {
        outAngle = &scratchAngle;
    }
    if (outFarDist == NULL) {
        outFarDist = &scratchFarDist;
    }
    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    switch (direction) {
        case 0: {
            s32 px, px2, py, py2;
            s32 tempX = worldX - 2;
            px = tempX - p->spriteOffsetX;
            py = worldY - p->spriteOffsetY;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distA = Terrain_ScanSurfaceDistance(px, py, scanLayer, -8, &angleA, Terrain_ProbeTileAngleAlongX);

            px2 = tempX - p->spriteOffsetX;
            py2 = worldY + p->spriteOffsetY;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distB = Terrain_ScanSurfaceDistance(px2, py2, scanLayer, -8, &angleB, Terrain_ProbeTileAngleAlongX);
            bLonger = p->spriteOffsetY > PLAYER_PLAIN_HALF_H, bAt = px, bA = py, bB = py2, bLayer = scanLayer, bDir = -8;
            bFn = Terrain_ProbeTileAngleAlongX;
            break;
        }
        case 1: {
            s32 py, px, py2, px2;
            s32 tempX = worldX + 2;
            px = tempX + p->spriteOffsetX;
            py = worldY - p->spriteOffsetY;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distA = Terrain_ScanSurfaceDistance(px, py, scanLayer, +8, &angleA, Terrain_ProbeTileAngleAlongX);

            px2 = tempX + p->spriteOffsetX;
            py2 = worldY + p->spriteOffsetY;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distB = Terrain_ScanSurfaceDistance(px2, py2, scanLayer, +8, &angleB, Terrain_ProbeTileAngleAlongX);
            bLonger = p->spriteOffsetY > PLAYER_PLAIN_HALF_H, bAt = px, bA = py, bB = py2, bLayer = scanLayer, bDir = +8;
            bFn = Terrain_ProbeTileAngleAlongX;
            break;
        }
        case 2: {
            s32 py, px, py2, px2;
            py = worldY - p->spriteOffsetY;
            px = (worldX - 2);
            px -= p->spriteOffsetX;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distA = Terrain_ScanSurfaceDistance(py, px, scanLayer, -8, &angleA, Terrain_ProbeTileAngleAlongY);

            py2 = worldY - p->spriteOffsetY;
            px2 = worldX + 2;
            px2 += p->spriteOffsetX;
            scanLayer = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                scanLayer |= 0x80;
            }
            distB = Terrain_ScanSurfaceDistance(py2, px2, scanLayer, -8, &angleB, Terrain_ProbeTileAngleAlongY);
            bLonger = p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt = py, bA = px, bB = px2, bLayer = scanLayer, bDir = -8;
            bFn = Terrain_ProbeTileAngleAlongY;
            break;
        }
        case 3: {
            s32 py, px, py2, px2;
            py = worldY + p->spriteOffsetY;
            px = (worldX - 2);
            px -= p->spriteOffsetX;
            scanLayer = p->layer;
            if (p->qSpeedAirY < 0) {
                scanLayer |= 0x80;
            }
            distA = Terrain_ScanSurfaceDistance(py, px, scanLayer, +8, &angleA, Terrain_ProbeTileAngleAlongY);

            py2 = worldY + p->spriteOffsetY;
            px2 = worldX + 2;
            px2 += p->spriteOffsetX;
            scanLayer = p->layer;
            if (p->qSpeedAirY < 0) {
                scanLayer |= 0x80;
            }

            distB = Terrain_ScanSurfaceDistance(py2, px2, scanLayer, +8, &angleB, Terrain_ProbeTileAngleAlongY);
            bLonger = p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt = py, bA = px, bB = px2, bLayer = scanLayer, bDir = +8;
            bFn = Terrain_ProbeTileAngleAlongY;
            break;
        }
    }
    if (distA < distB) {
        nearDist = distA;
        *outAngle = angleA;
        *outFarDist = distB;
    } else {
        nearDist = distB;
        *outAngle = angleB;
        *outFarDist = distA;
    }
    {
        /* a side longer than the original's: the nearest of the points between its ends, the farther end as the other */
        s32 best = nearDist;
        u8 ang = *outAngle;
        if (PlayerBox_TestPair(bLonger, bAt, bA, bB, (s32)bLayer, bDir, &best, &ang, bFn)) {
            *outAngle = ang;
            *outFarDist = MAX(distA, distB);
            nearDist = best;
        }
    }
    return nearDist;
}

// NOTE: Basically identical to Player_ForceFollowGround()!
s16 Player_FollowGround(PlayerActor *p)
{
    s32 surfaceMode;
    u8 unusedByte;
    s8 angle = 0;

    if (MOVE_FLAG_ON_ENTITY & p->moveState) {
        p->identityBits.sensorRotationB = 0;
        p->identityBits.sensorRotationA = 0;
    } else {
        angle = p->rotation;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            angle = ((s32)(0 - ((angle << 0x18) + 0x40000000)) >> 0x18) - 0x40;
        }

        if (angle + 0x20 > 0) {
            if (angle <= 0) {
                angle += 0x20;
            } else {
                angle += 0x1F;
            }
        } else if (angle > 0) {
            angle += 0x20;
        } else {
            angle += 0x1F;
        }

        switch ((u8)angle >> 6) {
            case 0:
                surfaceMode = 0;
                break;
            case 1:
                surfaceMode = 2;
                break;
            case 2:
                surfaceMode = 1;
                break;
            case 3:
                surfaceMode = 3;
                break;
            default:
                goto ret0;
        }

        return Player_SnapToSurface(surfaceMode, p);
    }
    {
    ret0:
        return 0;
    }
}

// NOTE: Basically identical to Player_FollowGround()!
s16 Player_ForceFollowGround(PlayerActor *p)
{
    s32 surfaceMode;
    u8 unusedByte;
    s8 angle = 0;

    if (MOVE_FLAG_ON_ENTITY & p->moveState) {
        p->identityBits.sensorRotationB = 0;
        p->identityBits.sensorRotationA = 0;
    } else {
        angle = p->rotation;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            angle = ((s32)(0 - ((angle << 0x18) + 0x40000000)) >> 0x18) - 0x40;
        }

        if (angle + 0x20 > 0) {
            if (angle <= 0) {
                angle += 0x20;
            } else {
                angle += 0x1F;
            }
        } else if (angle > 0) {
            angle += 0x20;
        } else {
            angle += 0x1F;
        }

        switch ((u8)angle >> 6) {
            case 0:
                surfaceMode = 0;
                break;
            case 1:
                surfaceMode = 2;
                break;
            case 2:
                surfaceMode = 1;
                break;
            case 3:
                surfaceMode = 3;
                break;
            default:
                goto ret0;
        }

        return Player_ForceSnapToSurface(surfaceMode, p);
    }
    {
    ret0:
        return 0;
    }
}

u16 PlayerPhys_CheckWaterSurface(PlayerActor *p, PlayerPhysEvent *outEvent)
{
    s16 sp00;
    s16 temp_r6;
    u32 mask;

    if (outEvent != NULL) {
        *outEvent = PLAYER_PHYS_EV_NONE;
    }
    if (gCameraState.waterVisible == 0) {
        return 0U;
    }
    temp_r6 = I(p->qWorldY);
    Water_ContainsPoint(I(p->qWorldX), (p->spriteOffsetY + I(p->qWorldY)), &sp00);
    mask = ~3;
    temp_r6 = (u16)temp_r6 & mask;
    sp00 = (sp00 - p->spriteOffsetY) & mask;
    if ((temp_r6 == sp00) && (p->qSpeedAirY >= 0)) {
        if ((u8)(p->rotation + 24) <= 48) {
            if ((!(p->moveState & MOVE_FLAG_IN_AIR) && (ABS(p->qSpeedGround) >= Q(4)))
                || ((p->moveState & MOVE_FLAG_IN_AIR) && ((ABS(p->qSpeedAirX) >= Q(4)) && (ABS(p->qSpeedAirY) <= Q(1.5))))) {
                Player_SnapToSurface(0, p);
                if (p->qWorldY >= Q(sp00)) {
                    if (!(p->moveState & MOVE_FLAG_ON_WATER_SURFACE)) {
                        p->moveState = p->moveState | MOVE_FLAG_ON_WATER_SURFACE;
                        PlayerFx_StartWaterRunSpray(p);
                        PlayerSfx_Start(p, SFX_PLAYER_LOOP_STOP);
                    }
                    PlayerSfx_StartOrKeep(p, SFX_PLAYER_LOOP_STOP);
                    p->qWorldY = Q(sp00);
                    p->rotation = 0;
                    p->moveState &= ~MOVE_FLAG_IN_AIR;
                    return 1U;
                }
                if (p->moveState & MOVE_FLAG_ON_WATER_SURFACE) {
                    PlayerSfx_Stop(p, SFX_PLAYER_LOOP_STOP);
                }

                p->moveState &= ~MOVE_FLAG_ON_WATER_SURFACE;
                return 0;
            }
        }
    }

    if ((temp_r6 >= sp00) && (temp_r6 <= (sp00 + 8)) && ((0x180000 & p->teamAbilities) != 0)) {
        if (p->moveState & MOVE_FLAG_IN_AIR) {
            if (outEvent != NULL) {
                *outEvent = (p->teamAbilities & 0x80000) ? PLAYER_PHYS_EV_WATER_FLOAT_ALT : PLAYER_PHYS_EV_WATER_FLOAT;
            }
        }
        PlayerSfx_Stop(p, SFX_PLAYER_LOOP_STOP);
        p->moveState |= MOVE_FLAG_ON_WATER_SURFACE;
        p->moveState &= ~MOVE_FLAG_IN_AIR;
        return 0U;
    } else {
        if (MOVE_FLAG_ON_WATER_SURFACE & p->moveState) {
            p->moveState &= ~MOVE_FLAG_ON_WATER_SURFACE;
            PlayerSfx_Stop(p, SFX_PLAYER_LOOP_STOP);
        }

        return 0U;
    }
}

u16 Player_TryRunOnWater(PlayerActor *p)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    u16 res = PlayerPhys_CheckWaterSurface(p, &ev);
    PlayerPhys_ApplyEvent(p, ev);
    return res;
}

s16 Player_SnapToSurface(s16 surfaceMode, PlayerActor *p)
{
    s32 qPosX;
    s32 qPosY;
    s32 scanLayer;
    s32 distA;
    s32 qSpeed;
    s32 snapLimit;
    s32 nearDist;
    s32 distB;
    u8 hitAngle;
    u8 newAngle;
    s32 scanPos;
    s32 crossPos;
    s32 pixelX;
    s32 pixelY;
    qPosX = p->qWorldX;
    qPosY = p->qWorldY;
    scanLayer = (s32)p->layer;
    nearDist = +2;
    /* Step 3C2 item 5: the bottom tested (feet pair), for the points between its ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    TerrainTileAngleProbeFn bFn = Terrain_ProbeTileAngleAlongY;
    switch (surfaceMode) {
        case 0:
            pixelY = I(qPosY);
            scanPos = pixelY + p->spriteOffsetY;
            pixelX = I(qPosX);
            crossPos = pixelX - 2;
            crossPos -= p->spriteOffsetX;
            distA = Terrain_ScanSurfaceDistance(scanPos, crossPos, scanLayer, 8, &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongY);
            distB = Terrain_ScanSurfaceDistance(pixelY + p->spriteOffsetY, (pixelX += 2) + p->spriteOffsetX, scanLayer, 8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongY);
            bAt = scanPos, bA = crossPos, bB = pixelX + p->spriteOffsetX, bDir = 8, bFn = Terrain_ProbeTileAngleAlongY;
            break;

        case 1:
            distA = Terrain_ScanSurfaceDistance(I(qPosY) - p->spriteOffsetY, ((+(I(qPosX) & 0xFFFFFFFFFFFFFFFF)) + 2) + p->spriteOffsetX, scanLayer, -8,
                                          &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongY);
            distB = Terrain_ScanSurfaceDistance(I(qPosY) - p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(qPosX), scanLayer, -8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongY);
            bAt = I(qPosY) - p->spriteOffsetY, bA = I(qPosX) + 2 + p->spriteOffsetX, bB = I(qPosX) - 2 - p->spriteOffsetX, bDir = -8;
            bFn = Terrain_ProbeTileAngleAlongY;
            break;

        case 2:
            distA = Terrain_ScanSurfaceDistance(I(qPosX) - p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(qPosY), scanLayer, -8, &p->identityBits.sensorRotationA,
                                          Terrain_ProbeTileAngleAlongX);
            distB = Terrain_ScanSurfaceDistance(I(qPosX) - p->spriteOffsetY, (nearDist + I(qPosY)) + p->spriteOffsetX, scanLayer, -8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongX);
            bAt = I(qPosX) - p->spriteOffsetY, bA = I(qPosY) - 2 - p->spriteOffsetX, bB = I(qPosY) + 2 + p->spriteOffsetX, bDir = -8;
            bFn = Terrain_ProbeTileAngleAlongX;
            break;

        case 3:
            distA = Terrain_ScanSurfaceDistance(I(qPosX) + p->spriteOffsetY, (nearDist + I(qPosY)) + p->spriteOffsetX, scanLayer, 8, &p->identityBits.sensorRotationA,
                                          Terrain_ProbeTileAngleAlongX);
            distB = Terrain_ScanSurfaceDistance(I(qPosX) + p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(qPosY), scanLayer, 8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongX);
            bAt = I(qPosX) + p->spriteOffsetY, bA = I(qPosY) + 2 + p->spriteOffsetX, bB = I(qPosY) - 2 - p->spriteOffsetX, bDir = 8;
            bFn = Terrain_ProbeTileAngleAlongX;
            break;

        default:
            return 0;
    }

    {
        /* a bottom wider than the original's: a nearer point between the feet takes the first foot's place */
        s32 best = MIN(distA, distB);
        u8 ang = p->identityBits.sensorRotationA;
        if (PlayerBox_TestPair(p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt, bA, bB, scanLayer, bDir, &best, &ang, bFn)) {
            distA = best;
            p->identityBits.sensorRotationA = ang;
        }
    }
    nearDist = distB;
    if (nearDist > distA) {
        nearDist = distA;
    }
    if (nearDist < -PLAYER_STEP_DEPTH && PlayerBox_StepDepth(p) > PLAYER_STEP_DEPTH) {
        /* deeper than one probe measures (a wall's face reads as "at least ~20 px"): measure it, so a wide
         * box steps only onto a floor within its step depth and never climbs a wall */
        nearDist = PlayerBox_DeepStep(bAt, bA, bB, scanLayer, bDir, bFn, PlayerBox_StepDepth(p));
    }
    if (nearDist != 0) {
        if (nearDist < 0) {
            if (nearDist >= -PlayerBox_StepDepth(p)) {
                switch (surfaceMode) {
                    case 0:
                        qPosY += Q(nearDist);
                        break;

                    case 1:
                        qPosY -= Q(nearDist);
                        break;

                    case 2:
                        qPosX -= Q(nearDist);
                        break;

                    case 3:
                        qPosX += Q(nearDist);
                        break;
                }

            } else {
                return 0;
            }
        } else {
            if (!(surfaceMode & 2)) {
                qSpeed = p->qSpeedAirX;
            } else {
                qSpeed = p->qSpeedAirY;
            }
            snapLimit = I(ABS(qSpeed)) + 3;
            if (snapLimit > 11) {
                snapLimit = 11;
            }
            if (nearDist <= snapLimit) {
                switch (surfaceMode) {
                    case 0:
                        qPosY += Q(nearDist);
                        break;

                    case 1:
                        qPosY -= Q(nearDist);
                        break;

                    case 2:
                        qPosX -= Q(nearDist);
                        break;

                    case 3:
                        qPosX += Q(nearDist);
                        break;
                }

            } else {
                return 1;
            }
        }
    }
block_43:
    if (distA < distB) {
        hitAngle = p->identityBits.sensorRotationA;
    } else {
        hitAngle = p->identityBits.sensorRotationB;
    }

    newAngle = hitAngle;
    if (!(((s16)surfaceMode) & 2)) {
        p->qWorldY = qPosY;
    } else {
        p->qWorldX = qPosX;
    }
    if (!(1 & newAngle)) {
        p->rotation = newAngle;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newAngle = p->rotation;
            newAngle = ((u32)(0 - ((newAngle + 0x40) << 0x18))) >> 0x18;
            p->rotation = newAngle - 0x40;
        }
    }
    return 0;
}

s16 Player_ForceSnapToSurface(s16 surfaceMode, PlayerActor *p)
{
    s32 unusedMode;
    s32 qPosX;
    s32 qPosY;
    s32 distA;
    s32 nearDist;
    s32 distB;
    u8 scanLayer;
    u8 newAngle;
    u8 hitAngle;

    qPosX = p->qWorldX;
    qPosY = p->qWorldY;
    scanLayer = p->layer;
    unusedMode = (u16)surfaceMode;
    /* Step 3C2 item 5: the bottom tested (feet pair), for the points between its ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    TerrainTileAngleProbeFn bFn = Terrain_ProbeTileAngleAlongY;
    switch (surfaceMode) {
        case 0: {
            s32 isp10 = I(qPosY);
            s32 a = isp10 + p->spriteOffsetY;
            s32 ispC = I(qPosX);
            s32 b = ispC - 2;
            b -= p->spriteOffsetX;
            distA = Terrain_ScanSurfaceDistance(a, b, scanLayer, +8, &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongY);
            distB = Terrain_ScanSurfaceDistance(isp10 + p->spriteOffsetY, (ispC += 2) + p->spriteOffsetX, scanLayer, +8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongY);
            bAt = a, bA = b, bB = ispC + p->spriteOffsetX, bDir = +8, bFn = Terrain_ProbeTileAngleAlongY;
        } break;
        case 1: {
            s32 isp10 = I(qPosY);
            s32 a = isp10 - p->spriteOffsetY;
            s32 ispC = I(qPosX);
            s32 b = ispC + 2;
            b += p->spriteOffsetX;
            distA = Terrain_ScanSurfaceDistance(a, b, scanLayer, -8, &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongY);
            distB = Terrain_ScanSurfaceDistance(isp10 - p->spriteOffsetY, (ispC -= 2) - p->spriteOffsetX, scanLayer, -8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongY);
            bAt = a, bA = b, bB = ispC - p->spriteOffsetX, bDir = -8, bFn = Terrain_ProbeTileAngleAlongY;
        } break;
        case 2: {
            s32 ispC = I(qPosX);
            s32 a = ispC - p->spriteOffsetY;
            s32 isp10 = I(qPosY);
            s32 b = isp10 - 2;
            b -= p->spriteOffsetX;
            distA = Terrain_ScanSurfaceDistance(a, b, scanLayer, -8, &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongX);
            distB = Terrain_ScanSurfaceDistance(ispC - p->spriteOffsetY, (isp10 += 2) + p->spriteOffsetX, scanLayer, -8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongX);
            bAt = a, bA = b, bB = isp10 + p->spriteOffsetX, bDir = -8, bFn = Terrain_ProbeTileAngleAlongX;
        } break;
        case 3: {
            s32 ispC = I(qPosX);
            s32 a = ispC + p->spriteOffsetY;
            s32 isp10 = I(qPosY);
            s32 b = isp10 + 2;
            b += p->spriteOffsetX;
            distA = Terrain_ScanSurfaceDistance(a, b, scanLayer, +8, &p->identityBits.sensorRotationA, Terrain_ProbeTileAngleAlongX);
            distB = Terrain_ScanSurfaceDistance(ispC + p->spriteOffsetY, (isp10 -= 2) - p->spriteOffsetX, scanLayer, +8, &p->identityBits.sensorRotationB,
                                            Terrain_ProbeTileAngleAlongX);
            bAt = a, bA = b, bB = isp10 - p->spriteOffsetX, bDir = +8, bFn = Terrain_ProbeTileAngleAlongX;
        } break;
    }

    {
        /* a bottom wider than the original's: a nearer point between the feet takes the first foot's place */
        s32 best = MIN(distA, distB);
        u8 ang = p->identityBits.sensorRotationA;
        if (PlayerBox_TestPair(p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt, bA, bB, scanLayer, bDir, &best, &ang, bFn)) {
            distA = best;
            p->identityBits.sensorRotationA = ang;
        }
    }
    nearDist = distB;

    if (nearDist > distA) {
        nearDist = distA;
    }
    if (nearDist != 0) {
        switch (surfaceMode) {
            case 0:
                qPosY += Q(nearDist);
                break;
            case 1:
                qPosY -= Q(nearDist);
                break;
            case 2:
                qPosX -= Q(nearDist);
                break;
            case 3:
                qPosX += Q(nearDist);
                break;
        }
    }

    if (distA < distB) {
        hitAngle = p->identityBits.sensorRotationA;
    } else {
        hitAngle = p->identityBits.sensorRotationB;
    }
    newAngle = hitAngle;

    if (!(surfaceMode & 2)) {
        p->qWorldY = qPosY;
    } else {
        p->qWorldX = qPosX;
    }
    if (!(1 & newAngle)) {
        p->rotation = newAngle;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newAngle = p->rotation;
            newAngle = ((u32)(0 - ((newAngle + 0x40) << 0x18)) >> 0x18);
            p->rotation = newAngle - 0x40;
        }
    }
    return 0;
}

// TODO: Fake-match
s32 Player_ProbeTerrainAtAngle(u8 dirAngle, PlayerActor *p)
{
    s32 worldY;
    s32 worldX;
    s32 shiftedAngle;
    s32 signedAngle;
    u8 val;

    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    p->identityBits.sensorRotationB = dirAngle;
    signedAngle = (s8)dirAngle;
    p->identityBits.sensorRotationA = signedAngle;
    shiftedAngle = ((dirAngle + 0x20) << 24);
    if (((shiftedAngle > 0) && (signedAngle > 0)) || ((shiftedAngle <= 0) && (signedAngle <= 0))) {
        shiftedAngle = ((dirAngle + 0x1F) << 24);
    }
    val = (u32)shiftedAngle >> 24;

    {
        /* which way the floor is (the quadrant of the player's angle, mirrored as the caller mirrors arg0
         * for switched gravity): 0 +y, 1 -x, 2 -y, 3 +x; the top of the box is the other way */
        u8 down = p->rotation;
        s32 upX = 0, upY = 0;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            down += 0x40;
            down = (u8)-down;
            down -= 0x40;
        }
        switch ((u8)(down + 0x20) >> 6) {
            case 0:
                upY = -1;
                break;
            case 1:
                upX = +1;
                break;
            case 2:
                upY = +1;
                break;
            default:
                upX = -1;
                break;
        }

        switch ((s32)(val >> 6)) {
            case 0: {
                s32 p0 = +2 + worldY;
                return PlayerBox_GroundSide(p, p0 + p->spriteOffsetX, worldX, +8, upX, Terrain_ProbeTileAngleAlongY);
            } break;

            case 2: {
                s32 p0 = -2 + worldY;
                return PlayerBox_GroundSide(p, p0 - p->spriteOffsetX, worldX, -8, upX, Terrain_ProbeTileAngleAlongY);
            } break;

            case 1: {
                s32 p0 = -2 + worldX;
                return PlayerBox_GroundSide(p, p0 - p->spriteOffsetX, worldY, -8, upY, Terrain_ProbeTileAngleAlongX);
            } break;

            case 3: {
                s32 p0 = worldX + 2;
                return PlayerBox_GroundSide(p, p0 + p->spriteOffsetX, worldY, +8, upY, Terrain_ProbeTileAngleAlongX);
            } break;
            default:
                return 0;
        }
    }
}

static PlayerPhysEvent PlayerPhys_AirDown(PlayerActor *p)
{
    s8 hitAngle;
    u32 farDist;
    u32 *farDistPtr;
    s32 slopeBit;
    s32 scratchValue;
    s32 leftDist;
    s32 floorDist;
    s32 probeDown;
    s32 dist;
    u8 landAngle;
    s32 scanValue;
    s32 rightX;
    s32 baseLayer;
    u8 leftLayer;
    u8 rightLayer;
    s32 worldX, worldY;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    baseLayer = p->layer;
    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);
    leftLayer = baseLayer;
    if (p->qSpeedAirY < Q(3)) {
        leftLayer = 0x80;
        leftLayer |= baseLayer;
    }
    leftDist = PlayerBox_WallTest(p, worldX, worldY, leftLayer, -8, NULL);
    dist = leftDist;
    if (dist <= 0) {
        p->qWorldX -= Q(dist);
        p->qSpeedAirX = 0;
    }
    scanValue = I(p->qWorldX);
    scanValue += 3;
    scratchValue = p->spriteOffsetX;
    rightX = scanValue + scratchValue;
    worldY = I(p->qWorldY);
    rightLayer = baseLayer;
    if ((s32)p->qSpeedAirY < Q(3)) {
        rightLayer |= 0x80;
    }
    scanValue = PlayerBox_WallTest(p, rightX, worldY, (s32)rightLayer, 8, NULL);
    dist = scanValue;
    if (dist <= 0) {
        p->qWorldX += Q(dist);
        p->qSpeedAirX = 0;
    }
    farDistPtr = &farDist;
    probeDown = 1;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        probeDown = 0;
    }
    if (probeDown == 0) {
        floorDist = PlayerPhys_Sensor(2, p, (u8 *)&hitAngle, farDistPtr, &ev);
    } else {
        floorDist = PlayerPhys_Sensor(3, p, (u8 *)&hitAngle, farDistPtr, &ev);
    }
    dist = floorDist;
    if (dist < 0) {
        p->rotation = hitAngle;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            dist = -dist;
        }
        p->qWorldY += dist << 8;
        ev = PlayerPhys_LandFromAir(p);
        landAngle = hitAngle;
        if ((landAngle + 0x20) & 0x40) {
            p->qSpeedAirX = 0;
            if ((s32)p->qSpeedAirY > Q(11.8125)) {
                p->qSpeedAirY = Q(11.8125);
            }
            goto block_22;
        }
        slopeBit = (landAngle + 0x10) & 0x20;
        if (slopeBit == 0) {
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        } else {
            p->qSpeedAirY >>= 1;
        block_22:
            scratchValue = ABS(p->qSpeedAirY);
            p->qSpeedGround = scratchValue;
            if (hitAngle < 0) {
                p->qSpeedGround = -scratchValue;
            }
        }
    }
    return ev;
}

void Player_AirCollideMovingDown(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirDown(p)); }

static PlayerPhysEvent PlayerPhys_AirUp(PlayerActor *p)
{
    u8 hitAngle;
    u32 farDist;
    u32 *farDistPtr;
    s32 verticalOnly;
    s32 ceilingDist;
    s32 dist;
    u8 landAngle;
    u32 layer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    u32 leftLayer;
    u32 rightLayer;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    verticalOnly = p->moveState & MOVE_FLAG_NO_WALL_COLLISION;
    if (verticalOnly != 0) {
        return PlayerPhys_Air0x80000(p);
    }

    {
        s32 tmp = I(p->qWorldX);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(p->qWorldY);
    leftLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        leftLayer = 0x80 | layer;
    }
    dist = PlayerBox_WallTest(p, worldX, worldY, leftLayer, -8, NULL);
    if (dist <= 0) {
        p->qWorldX -= Q(dist);
        p->qSpeedAirX = Q(0);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    rightLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        rightLayer |= 0x80;
    }
    dist = PlayerBox_WallTest(p, worldX2, worldY2, rightLayer, 8, NULL);
    if (dist <= 0) {
        p->qWorldX += Q(dist);
        p->qSpeedAirX = Q(0);
    }
    farDistPtr = &farDist;
    if (!(p->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
        ceilingDist = PlayerPhys_Sensor(2, p, &hitAngle, farDistPtr, &ev);
    } else {
        ceilingDist = PlayerPhys_Sensor(3, p, &hitAngle, farDistPtr, &ev);
    }
    dist = ceilingDist;
    if (dist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            dist = 0 - dist;
        }
        p->qWorldY -= dist << 8;
        landAngle = hitAngle;
        if (((landAngle + 0x20) & 0x40) && ((s32)((s8)hitAngle - 0x40) > 0)) {
            p->rotation = landAngle;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedGround = ABS(p->qSpeedAirY);
            return ev;
        }
        p->qSpeedAirY = 0;
    }
    return ev;
}

void Player_AirCollideMovingUp(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirUp(p)); }

static PlayerPhysEvent PlayerPhys_AirLeft(PlayerActor *p)
{
    u8 hitAngle;
    u32 farDist;
    u32 *farDistPtr;
    s32 ceilingDist;
    s32 floorDist;
    s32 dist;
    s32 probeDown;
    s32 floorGap;
    u32 layer;
    u32 scanLayer;
    u32 moveState;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    moveState = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED;
    if (moveState != 0) {
        s32 x;
        {
            s32 tmp = I(p->qWorldX);
            tmp -= 3;
            x = tmp - p->spriteOffsetX;
        }
        dist = PlayerBox_WallTest(p, x, I(p->qWorldY), layer, -8, NULL);
    } else {
        s32 x;
        s32 y;
        {
            s32 tmp = I(p->qWorldX);
            tmp -= 3;
            x = tmp - p->spriteOffsetX;
        }
        y = I(p->qWorldY);
        scanLayer = layer;
        if (p->qSpeedAirY < Q(3)) {
            scanLayer |= 0x80;
        }
        dist = PlayerBox_WallTest(p, x, y, scanLayer, -8, NULL);
    }
    if (dist <= 0) {
        p->qWorldX -= Q(dist);
        p->qSpeedAirX = 0;
        p->qSpeedGround = p->qSpeedAirY;
    }

    if ((moveState = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED), farDistPtr = &farDist, moveState == 0) {
        ceilingDist = PlayerPhys_Sensor(2, p, &hitAngle, farDistPtr, &ev);
    } else {
        ceilingDist = PlayerPhys_Sensor(3, p, &hitAngle, farDistPtr, &ev);
    }
    dist = ceilingDist;
    if (dist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            dist = -dist;
        }
        p->qWorldY -= Q(dist);
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        PlayerPhysEvent ev2 = PLAYER_PHYS_EV_NONE;
        u32 *farDistPtr2 = &farDist;
        probeDown = 1;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            probeDown = 0;
        }
        if (probeDown == 0) {
            floorDist = PlayerPhys_Sensor(2, p, &hitAngle, farDistPtr2, &ev2);
        } else {
            floorDist = PlayerPhys_Sensor(3, p, &hitAngle, farDistPtr2, &ev2);
        }
        if (ev2 != PLAYER_PHYS_EV_NONE) {
            ev = ev2;
        }
        floorGap = floorDist;
        if (floorGap <= 0) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                floorGap = 0 - floorGap;
            }
            p->qWorldY += floorGap << 8;
            p->rotation = hitAngle;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        }
    }
    return ev;
}

void Player_AirCollideMovingLeft(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirLeft(p)); }

static PlayerPhysEvent PlayerPhys_AirRight(PlayerActor *p)
{
    u8 hitAngle;
    u32 farDist;
    u32 *farDistPtr;
    s32 ceilingDist;
    s32 floorDist;
    s32 dist;
    s32 probeDown;
    s32 floorGap;
    u32 layer;
    u32 scanLayer;
    u32 moveState;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    moveState = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED;
    if (moveState != 0) {
        s32 x;
        {
            s32 tmp = I(p->qWorldX);
            tmp += 3;
            x = tmp + p->spriteOffsetX;
        }
        dist = PlayerBox_WallTest(p, x, I(p->qWorldY), layer, +8, NULL);
    } else {
        s32 x;
        s32 y;
        {
            s32 tmp = I(p->qWorldX);
            tmp += 3;
            x = tmp + p->spriteOffsetX;
        }
        y = I(p->qWorldY);
        scanLayer = layer;
        if (p->qSpeedAirY < Q(3)) {
            scanLayer |= 0x80;
        }
        dist = PlayerBox_WallTest(p, x, y, scanLayer, +8, NULL);
    }
    if (dist <= 0) {
        p->qWorldX += Q(dist);
        p->qSpeedAirX = 0;
        p->qSpeedGround = p->qSpeedAirY;
    }

    if ((moveState = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED), farDistPtr = &farDist, moveState == 0) {
        ceilingDist = PlayerPhys_Sensor(2, p, &hitAngle, farDistPtr, &ev);
    } else {
        ceilingDist = PlayerPhys_Sensor(3, p, &hitAngle, farDistPtr, &ev);
    }
    dist = ceilingDist;
    if (dist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            dist = -dist;
        }
        p->qWorldY -= Q(dist);
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        PlayerPhysEvent ev2 = PLAYER_PHYS_EV_NONE;
        u32 *farDistPtr2 = &farDist;
        probeDown = 1;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            probeDown = 0;
        }
        if (probeDown == 0) {
            floorDist = PlayerPhys_Sensor(2, p, &hitAngle, farDistPtr2, &ev2);
        } else {
            floorDist = PlayerPhys_Sensor(3, p, &hitAngle, farDistPtr2, &ev2);
        }
        if (ev2 != PLAYER_PHYS_EV_NONE) {
            ev = ev2;
        }
        floorGap = floorDist;
        if (floorGap <= 0) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                floorGap = 0 - floorGap;
            }
            p->qWorldY += floorGap << 8;
            p->rotation = hitAngle;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        }
    }
    return ev;
}

void Player_AirCollideMovingRight(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirRight(p)); }

s32 Player_ProbeCrushCeiling(PlayerActor *p)
{
    s32 qSavedX;
    s32 qSavedY;
    s32 qSavedSpeedX;
    s32 qSavedSpeedY;
    s32 res;
    u32 layer = p->layer;
    u32 leftScanLayer;
    u32 rightScanLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    qSavedX = p->qWorldX;
    qSavedY = p->qWorldY;
    qSavedSpeedX = p->qSpeedAirX;
    qSavedSpeedY = p->qSpeedAirY;
    {
        s32 tmp = I(qSavedX);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(qSavedY);
    leftScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        leftScanLayer = 0x80 | layer;
    }
    res = PlayerBox_WallTest(p, worldX, worldY, leftScanLayer, -8, NULL);
    if (res <= 0) {
        p->qWorldX -= Q(res);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    rightScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        rightScanLayer |= 0x80;
    }
    res = PlayerBox_WallTest(p, worldX2, worldY2, rightScanLayer, 8, NULL);
    if (res <= 0) {
        p->qWorldX += Q(res);
    }
    if (!(p->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
        res = Player_ProbeTerrain(2, p, NULL, NULL);
    } else {
        res = Player_ProbeTerrain(3, p, NULL, NULL);
    }
    p->qWorldX = qSavedX;
    p->qWorldY = qSavedY;
    p->qSpeedAirX = qSavedSpeedX;
    p->qSpeedAirY = qSavedSpeedY;
    return res;
}

s32 Player_ProbeCrushFloor(PlayerActor *p)
{
    s32 qSavedX;
    s32 qSavedY;
    s32 qSavedSpeedX;
    s32 qSavedSpeedY;
    s32 res;
    u32 layer = p->layer;
    u32 leftScanLayer;
    u32 rightScanLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 isUpright;

    qSavedX = p->qWorldX;
    qSavedY = p->qWorldY;
    qSavedSpeedX = p->qSpeedAirX;
    qSavedSpeedY = p->qSpeedAirY;
    {
        s32 tmp = I(qSavedX);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(qSavedY);
    leftScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        leftScanLayer = 0x80 | layer;
    }
    res = PlayerBox_WallTest(p, worldX, worldY, leftScanLayer, -8, NULL);
    if (res <= 0) {
        p->qWorldX -= Q(res);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    rightScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        rightScanLayer |= 0x80;
    }
    res = PlayerBox_WallTest(p, worldX2, worldY2, rightScanLayer, 8, NULL);
    if (res <= 0) {
        p->qWorldX += Q(res);
    }

    isUpright = TRUE;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        isUpright = FALSE;
    }
    if (!isUpright) {
        res = Player_ProbeTerrain(2, p, NULL, NULL);
    } else {
        isUpright = FALSE;
        res = Player_ProbeTerrain(3, p, NULL, NULL);
    }
    p->qWorldX = qSavedX;
    p->qWorldY = qSavedY;
    p->qSpeedAirX = qSavedSpeedX;
    p->qSpeedAirY = qSavedSpeedY;
    return res;
}

s32 Player_ProbeCrushLeftWall(PlayerActor *p)
{
    s32 qSavedX;
    s32 qSavedY;
    s32 qSavedSpeedX;
    s32 qSavedSpeedY;
    s32 res;
    u32 layer = p->layer;
    u32 upScanLayer;
    u32 downScanLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    qSavedX = p->qWorldX;
    qSavedY = p->qWorldY;
    qSavedSpeedX = p->qSpeedAirX;
    qSavedSpeedY = p->qSpeedAirY;

    {
        s32 tmp = I(qSavedY);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetY;
    }
    worldY = I(qSavedX);
    upScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        upScanLayer = 0x80 | layer;
    }
    res = PlayerBox_EndTest(p, worldX, worldY, upScanLayer, -8, NULL);
    if (res <= 0) {
        p->qWorldY -= Q(res);
    }

    {
        s32 tmp = I(p->qWorldY);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetY;
    }
    worldY2 = I(p->qWorldX);
    downScanLayer = layer;
    if (p->qSpeedAirY < Q(0)) {
        downScanLayer |= 0x80;
    }
    res = PlayerBox_EndTest(p, worldX2, worldY2, downScanLayer, 8, NULL);
    if (res <= 0) {
        p->qWorldY += Q(res);
    }

    res = Player_ProbeTerrain(0, p, NULL, NULL);
    p->qWorldX = qSavedX;
    p->qWorldY = qSavedY;
    p->qSpeedAirX = qSavedSpeedX;
    p->qSpeedAirY = qSavedSpeedY;
    return res;
}

s32 Player_ProbeCrushRightWall(PlayerActor *p)
{
    s32 qSavedX;
    s32 qSavedY;
    s32 qSavedSpeedX;
    s32 qSavedSpeedY;
    s32 res;
    u32 layer = p->layer;
    u32 upScanLayer;
    u32 downScanLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    qSavedX = p->qWorldX;
    qSavedY = p->qWorldY;
    qSavedSpeedX = p->qSpeedAirX;
    qSavedSpeedY = p->qSpeedAirY;

    {
        s32 tmp = I(qSavedY);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetY;
    }
    worldY = I(qSavedX);
    upScanLayer = layer;
    if (p->qSpeedAirY < Q(3)) {
        upScanLayer = 0x80 | layer;
    }
    res = PlayerBox_EndTest(p, worldX, worldY, upScanLayer, -8, NULL);
    if (res <= 0) {
        p->qWorldY -= Q(res);
    }

    {
        s32 tmp = I(p->qWorldY);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetY;
    }
    worldY2 = I(p->qWorldX);
    downScanLayer = layer;
    if (p->qSpeedAirY < Q(0)) {
        downScanLayer |= 0x80;
    }
    res = PlayerBox_EndTest(p, worldX2, worldY2, downScanLayer, 8, NULL);
    if (res <= 0) {
        p->qWorldY += Q(res);
    }

    res = Player_ProbeTerrain(1, p, NULL, NULL);
    p->qWorldX = qSavedX;
    p->qWorldY = qSavedY;
    p->qSpeedAirX = qSavedSpeedX;
    p->qSpeedAirY = qSavedSpeedY;
    return res;
}

// NOTE: Fake-match!
void Player_FlightCollideTerrain(PlayerActor *p)
{
    s16 qSpeedAirX = p->qSpeedAirX;
    s16 qSpeedAirY = p->qSpeedAirY;
    u16 zero = 0;

    if (p->moveState & MOVE_FLAG_ON_ENTITY) {
        p->moveScratch.scratchBytes[2] &= ~0x4;
        p->identityBits.sensorRotationB = zero;
        p->identityBits.sensorRotationA = zero;
        return;
    }

    zero = ArcTan2(qSpeedAirX, qSpeedAirY) >> 8;
    zero = zero;
    zero = ((zero - 0x20) & 0xC0);
    zero = zero >> 6;

    switch (zero) {
        case 0:
            Player_FlightCollideDescending(p);
            return;
        case 1:
            Player_FlightCollideLeftward(p);
            return;
        case 2:
            Player_FlightCollideAscending(p);
            return;
        case 3:
            Player_FlightCollideRightward(p);
            return;
    }
}

// NOTE: Fake-match!
void Player_FlightCollideDescending(PlayerActor *p)
{
    u8 surfaceAngle;
    u32 otherSensorDist;
    u32 *pSpC;
    s32 floorProbe;
    s32 isUpright;
    s32 floorDist;
    u8 probeLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 worldX3, worldY3;
    s32 scanDist;
    s32 off;
    u32 baseLayer = p->layer;

    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);

    probeLayer = baseLayer;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        probeLayer = 0x80;
        probeLayer |= baseLayer;
    }
    scanDist = PlayerBox_WallTest(p, worldX, worldY, (s32)probeLayer, -8, NULL);
    off = scanDist;
    if (off <= 0) {
        scanDist = Q(off);
        p->qWorldX -= scanDist;
        if ((s32)p->qSpeedAirX < 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    worldX2 = I(p->qWorldX);
    worldX2 += 3;
    worldX3 = worldX2 + p->spriteOffsetX;
    worldY3 = I(p->qWorldY);

    probeLayer = baseLayer;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        probeLayer |= 0x80;
    }
    scanDist = PlayerBox_WallTest(p, worldX3, worldY3, probeLayer, 8, NULL);
    off = scanDist;
    if (off <= 0) {
        scanDist = Q(off);
        p->qWorldX += scanDist;
        if (p->qSpeedAirX > 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }
    pSpC = &otherSensorDist;
    isUpright = 1;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        isUpright = 0;
    }
    if (isUpright == 0) {
        floorProbe = Player_ProbeTerrain(2, p, (u8 *)&surfaceAngle, pSpC);
    } else {
        floorProbe = Player_ProbeTerrain(3, p, (u8 *)&surfaceAngle, pSpC);
    }
    floorDist = floorProbe;
    if (floorDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            floorDist = 0 - floorDist;
        }
        p->qWorldY += floorDist << 8;
        p->rotation = surfaceAngle;
        p->qSpeedAirY = 0;
        p->moveScratch.scratchBytes[2] &= ~0x4;
    }
}

// NOTE: Fake-match!
void Player_FlightCollideAscending(PlayerActor *p)
{
    u8 surfaceAngle;
    u32 otherSensorDist;
    u32 *pSpC;
    s32 ceilingProbe;
    s32 unusedUpright;
    s32 ceilingDist;
    u8 probeLayer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 worldX3, worldY3;
    s32 scanDist;
    s32 off;
    u32 baseLayer = p->layer;

    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);

    probeLayer = baseLayer;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        probeLayer = 0x80;
        probeLayer |= baseLayer;
    }
    scanDist = PlayerBox_WallTest(p, worldX, worldY, (s32)probeLayer, -8, NULL);
    off = scanDist;
    if (off <= 0) {
        scanDist = Q(off);
        p->qWorldX -= scanDist;
        if ((s32)p->qSpeedAirX < 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    worldX2 = I(p->qWorldX);
    worldX2 += 3;
    worldX3 = worldX2 + p->spriteOffsetX;
    worldY3 = I(p->qWorldY);

    probeLayer = baseLayer;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        probeLayer |= 0x80;
    }
    scanDist = PlayerBox_WallTest(p, worldX3, worldY3, probeLayer, 8, NULL);
    off = scanDist;
    if (off <= 0) {
        scanDist = Q(off);
        p->qWorldX += scanDist;
        if (p->qSpeedAirX > 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }
    pSpC = &otherSensorDist;

    if (!(p->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
        ceilingProbe = Player_ProbeTerrain(2, p, &surfaceAngle, pSpC);
    } else {
        ceilingProbe = Player_ProbeTerrain(3, p, &surfaceAngle, pSpC);
    }
    ceilingDist = ceilingProbe;
    if (ceilingDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            ceilingDist = -ceilingDist;
        }
        p->qWorldY -= Q(ceilingDist);
        p->qSpeedAirY = 0;
    }
}

// NOTE: Fake-match!
void Player_FlightCollideLeftward(PlayerActor *p)
{
    u8 surfaceAngle;
    u32 otherSensorDist;
    u32 *pSpC, *pSpC2;
    s32 ceilingProbe;
    s32 floorProbe;
    s32 ceilingDist;
    s32 isUpright;
    s32 floorDist;
    u8 probeLayer;
    u8 *pLayer;
    s32 worldX, worldY;
    u32 mask;
    s32 scanDist;
    s32 res;

    pLayer = &p->layer;
    worldX = -2 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);
    probeLayer = *pLayer;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        probeLayer |= 0x80;
    }
    scanDist = PlayerBox_WallTest(p, worldX, worldY, probeLayer, -8, NULL);
    res = scanDist;
    if (res <= 0) {
        scanDist = Q(res);
        p->qWorldX -= scanDist;
        if ((s32)p->qSpeedAirX < 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    mask = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED;
    pSpC = &otherSensorDist;

    if (!mask) {
        ceilingProbe = Player_ProbeTerrain(2, p, &surfaceAngle, pSpC);
    } else {
        ceilingProbe = Player_ProbeTerrain(3, p, &surfaceAngle, pSpC);
    }
    ceilingDist = ceilingProbe;
    if (ceilingDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            ceilingDist = 0 - ceilingDist;
        }
        p->qWorldY -= ceilingDist << 8;
        if ((s32)p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if ((s32)p->qSpeedAirY >= 0) {
        pSpC2 = &otherSensorDist;
        isUpright = 1;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            isUpright = 0;
        }
        if (isUpright == 0) {
            floorProbe = Player_ProbeTerrain(2, p, &surfaceAngle, pSpC2);
        } else {
            floorProbe = Player_ProbeTerrain(3, p, &surfaceAngle, pSpC2);
        }
        floorDist = floorProbe;
        if (floorDist <= 0) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                floorDist = 0 - floorDist;
            }
            p->qWorldY += floorDist << 8;
            p->rotation = surfaceAngle;
            p->qSpeedAirY = 0;
            p->moveScratch.scratchBytes[2] &= 0xFB;
        }
    }
}

void Player_FlightCollideRightward(PlayerActor *p)
{
    u8 surfaceAngle;
    u32 otherSensorDist;
    u32 *pSpC, *pSpC2;
    s32 ceilingProbe;
    s32 floorProbe;
    s32 ceilingDist;
    s32 isUpright;
    s32 floorDist;
    u8 probeLayer;
    u8 *pLayer;
    s32 worldX, worldY;
    s32 worldX2;
    u32 mask;
    s32 scanDist;
    s32 res;

    pLayer = &p->layer;
    worldX = I(p->qWorldX) + 2;
    worldX2 = worldX + p->spriteOffsetX;
    worldY = I(p->qWorldY);
    probeLayer = *pLayer;
    if (p->qSpeedAirY < Q(3)) {
        probeLayer |= 0x80;
    }
    scanDist = PlayerBox_WallTest(p, worldX2, worldY, probeLayer, +8, NULL);
    res = scanDist;
    if (res <= 0) {
        scanDist = Q(res);
        p->qWorldX += scanDist;
        if (p->qSpeedAirX > 0) {
            p->moveScratch.scratchBytes[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    mask = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED;
    pSpC = &otherSensorDist;

    if (!mask) {
        ceilingProbe = Player_ProbeTerrain(2, p, &surfaceAngle, pSpC);
    } else {
        ceilingProbe = Player_ProbeTerrain(3, p, &surfaceAngle, pSpC);
    }
    ceilingDist = ceilingProbe;
    if (ceilingDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            ceilingDist = 0 - ceilingDist;
        }
        p->qWorldY -= ceilingDist << 8;
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        pSpC2 = &otherSensorDist;
        isUpright = 1;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            isUpright = 0;
        }
        if (isUpright == 0) {
            floorProbe = Player_ProbeTerrain(2, p, &surfaceAngle, pSpC2);
        } else {
            floorProbe = Player_ProbeTerrain(3, p, &surfaceAngle, pSpC2);
        }
        floorDist = floorProbe;
        if (floorDist <= 0) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                floorDist = 0 - floorDist;
            }
            p->qWorldY += floorDist << 8;
            p->rotation = surfaceAngle;
            p->qSpeedAirY = 0;
            p->moveScratch.scratchBytes[2] &= 0xFB;
        }
    }
}

void Player_RestoreStandingFromAir(PlayerActor *p)
{
    s32 worldY;

    if (p->moveState & MOVE_FLAG_IN_AIR) {
        Player_LandEvent(p);
    }

    if (!(MOVE_FLAG_SPINNING & p->moveState)) {
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
    } else {
        /* uncurling: the feet stay where they were, by the character's own standing height */
        s32 oldHalfH = p->spriteOffsetY;
        p->moveState &= ~MOVE_FLAG_SPINNING;
        p->identityBits.animState = PAS_IDLE;
        if (Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE)) {
            worldY = oldHalfH - p->spriteOffsetY;
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                worldY = -worldY;
            }
            if ((s8)(p->rotation + 0x40) <= 0) {
                worldY = -worldY;
            }
            p->qWorldY += Q(worldY);
        }
    }
    p->moveState &= ~(MOVE_FLAG_PUSHING | MOVE_FLAG_IN_AIR | MOVE_FLAG_SPINNING);
    p->identityBits.airActionPhase = 0;

    if (p->identityBits.animState > 230) {
        p->identityBits.animState = PAS_IDLE;
    }
}

PlayerPhysEvent PlayerPhys_LandFloor(PlayerActor *p)
{
    u8 surfaceAngle;
    u32 otherSensorDist;
    u32 *pSp4;
    s32 floorProbe;
    s32 isUpright;
    s32 floorDist;
    u32 curMoveState;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    pSp4 = &otherSensorDist;
    isUpright = 1;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        isUpright = 0;
    }
    if (isUpright == 0) {
        floorProbe = PlayerPhys_Sensor(2, p, &surfaceAngle, pSp4, &ev);
    } else {
        floorProbe = PlayerPhys_Sensor(3, p, &surfaceAngle, pSp4, &ev);
    }
    floorDist = floorProbe;
    if (floorDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            floorDist = 0 - floorDist;
        }
        p->qWorldY += floorDist << 8;
        p->rotation = surfaceAngle;
        ev = (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;
        curMoveState = p->moveState;
        if (MOVE_FLAG_IN_AIR & curMoveState) {
            Player_LandEvent(p);
        }
        if (MOVE_FLAG_SPINNING & curMoveState) {
            p->moveState = curMoveState & ~MOVE_FLAG_SPINNING;
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
        } else {
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
        }
        p->moveState &= ~(MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
    return ev;
}

void Player_AirLandOnFloor(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandFloor(p)); }

PlayerPhysEvent PlayerPhys_LandCeiling(PlayerActor *p)
{
    s8 surfaceAngle;
    u32 otherSensorDist;
    s32 ceilingProbe;
    s32 ceilingDist;
    u32 curMoveState;
    u32 *pSp4 = &otherSensorDist;
    u8 stateMode;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if (!(p->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
        ceilingProbe = PlayerPhys_Sensor(2, p, (u8 *)&surfaceAngle, pSp4, &ev);
    } else {
        ceilingProbe = PlayerPhys_Sensor(3, p, (u8 *)&surfaceAngle, pSp4, &ev);
    }
    ceilingDist = ceilingProbe;
    if (ceilingDist <= 0) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            ceilingDist = -ceilingDist;
        }
        p->qWorldY -= ceilingDist << 8;
        p->rotation = surfaceAngle;
        ev = (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;
        curMoveState = p->moveState;
        if (MOVE_FLAG_IN_AIR & curMoveState) {
            Player_LandEvent(p);
        }
        if (MOVE_FLAG_SPINNING & curMoveState) {
            p->moveState = curMoveState & ~MOVE_FLAG_SPINNING;
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
        } else {
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
        }
        p->moveState &= ~(MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
        p->qSpeedGround = ABS(p->qSpeedAirY);
        if (surfaceAngle >= 0) {
            p->qSpeedGround = -p->qSpeedGround;
        }

        stateMode = p->identityBits.stateMode;
        switch (stateMode) {
            case 0:
                break;
            case 1:
                p->moveState &= ~MOVE_FLAG_FACING_LEFT;
                break;
            case 2:
                p->moveState |= MOVE_FLAG_FACING_LEFT;
                break;
            case 3:
                p->moveState ^= MOVE_FLAG_FACING_LEFT;
                break;
        }
        if (p->identityBits.stateExtraBit) {
            p->moveState ^= MOVE_FLAG_FACING_LEFT;
            p->qSpeedGround = 0 - (u16)p->qSpeedGround;
        }
    }
    return ev;
}

void Player_AirLandOnCeiling(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandCeiling(p)); }

s32 Player_ProbeFloorOrCeiling(s32 probeFloor, PlayerActor *p, u8 *outAngle, u32 *outOtherDist)
{
    s32 result;
    u16 useFloorSensor;

    useFloorSensor = probeFloor;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        useFloorSensor = (useFloorSensor ^ 1) & 1;
    }

    if (useFloorSensor == 0) {
        result = Player_ProbeTerrain(2, p, outAngle, outOtherDist);
    } else {
        result = Player_ProbeTerrain(3, p, outAngle, outOtherDist);
    }

    return result;
}

s32 Player_ProbeTerrainTowardAngle(u8 angle, PlayerActor *p)
{
    s16 probeDir;
    s32 quadrant;
    s32 dist;
    u8 angleCopy;

    angleCopy = angle;
    dist = 0;
    p->identityBits.sensorRotationB = angleCopy;
    p->identityBits.sensorRotationA = angleCopy;
    quadrant = (s32)((angleCopy + 0x20) & 0xC0) >> 6;
    switch (quadrant) { /* irregular */
        case 0:
            probeDir = 3;
        block_11:
            dist = Player_ProbeTerrain(probeDir, p, NULL, NULL);
            break;
        case 1:
            probeDir = 0;
            dist = Player_ProbeTerrain(probeDir, p, NULL, NULL);
            break;
        case 2:
            probeDir = 2;
            dist = Player_ProbeTerrain(probeDir, p, NULL, NULL);
            break;
        case 3:
            probeDir = 1;
            dist = Player_ProbeTerrain(probeDir, p, NULL, NULL);
            break;
    }
    return dist;
}

s16 Player_FollowGroundChecked(PlayerActor *p) { return Player_FollowGround(p); }

PlayerPhysEvent PlayerPhys_CollideGround(PlayerActor *p)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    if ((PlayerPhys_CheckWaterSurface(p, &ev) << 0x10) == 0) {
        if ((Player_FollowGround(p) << 0x10) != 0) {
            p->moveState |= MOVE_FLAG_IN_AIR;
            return PLAYER_PHYS_EV_LEFT_GROUND;
        }
        p->identityBits.launchedIntoAir = 0;
        p->moveState &= ~MOVE_FLAG_IN_AIR;
    }
    return ev;
}

void Player_KeepGroundedOrFall(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_CollideGround(p)); }

void Player_ForceFollowGroundUnchecked(PlayerActor *p) { Player_ForceFollowGround(p); }

PlayerPhysEvent PlayerPhys_LandFromAir(PlayerActor *p)
{
    PlayerPhysEvent ev;
    if (p->moveState & MOVE_FLAG_IN_AIR) {
        Player_LandEvent(p);
    }
    ev = (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;

    if (MOVE_FLAG_SPINNING & p->moveState) {
        p->moveState &= ~MOVE_FLAG_SPINNING;
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
    } else {
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
    }
    p->moveState &= ~(MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_IN_AIR);
    return ev;
}

void Player_EnterGroundState(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandFromAir(p)); }

/* ---------- The collision box (Step 3C2 item 4) ----------
 * PlayerActor.spriteOffsetX/Y are the half sizes of the box in force; PlayerActor.box says what it is. A move asks for
 * a shape by name from the player's own character (never a size; nothing in C holds a character's size);
 * a pose whose animation step gives a box (SpriteStore_PoseCollision) overrides the move's shape while it
 * shows. The game's own moves (the shape functions below, until Step 3C4 makes them Lua) change the box at
 * once, as the original does, so the five characters collide exactly as before; a box asked for by Lua
 * (Player_SetShape / Player_SetBoxSize) or by a pose waits while terrain would be inside it. */

/* The floor quadrant Player_ShiftForHalfHeightChange resizes along: 0 floor below, 1 floor at the left, 2 floor above, 3 at the right. */
static s32 Player_BoxQuadrant(const PlayerActor *p)
{
    s32 var_r0;
    u8 var_r2 = p->rotation;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        var_r2 += 0x40;
        var_r2 = -var_r2;
        var_r2 = var_r2 - 0x40;
    }
    var_r0 = var_r2 + 0x20;
    if (var_r0 > 0) {
        if (var_r2 != 0) {
            var_r0 -= 1;
            var_r2 = (u8)var_r0;
        } else {
            var_r2 = 0x20;
        }
    } else if (var_r2 != 0) {
        var_r2 = var_r0;
    } else {
        var_r2 = 0x1F;
    }
    return var_r2 >> 6;
}

/* Puts a w x h box in force now. FEET keeps the feet where they are (Player_ShiftForHalfHeightChange, along the floor normal of
 * any gravity direction and slope quadrant); CENTRE keeps the position; RULE is FEET on the ground and
 * CENTRE in the air. */
static void Player_PutBox(PlayerActor *p, u16 w, u16 h, int anchor)
{
    s32 hw = CLAMP((w + 1) / 2, MOD_CHAR_SHAPE_SIZE_MIN / 2, MOD_CHAR_SHAPE_SIZE_MAX / 2);
    s32 hh = CLAMP((h + 1) / 2, MOD_CHAR_SHAPE_SIZE_MIN / 2, MOD_CHAR_SHAPE_SIZE_MAX / 2);
    if (anchor == PLAYER_BOX_ANCHOR_RULE) {
        anchor = (p->moveState & MOVE_FLAG_IN_AIR) ? PLAYER_BOX_ANCHOR_CENTRE : PLAYER_BOX_ANCHOR_FEET;
    }
    if (anchor == PLAYER_BOX_ANCHOR_FEET) {
        Player_ShiftForHalfHeightChange(p, hh);
    }
    p->spriteOffsetX = hw;
    p->spriteOffsetY = hh;
}

/* The box's edges in world pixels; quadrants 1 and 3 turn it (the floor tests on walls do, Player_SnapToSurface). */
typedef struct {
    s32 l, t, r, b;
} PlayerBoxEdges;
static void Player_BoxEdges(const PlayerActor *p, s32 q, PlayerBoxEdges *e)
{
    s32 x = I(p->qWorldX), y = I(p->qWorldY);
    s32 ex = (q & 1) ? p->spriteOffsetY : p->spriteOffsetX;
    s32 ey = (q & 1) ? p->spriteOffsetX : p->spriteOffsetY;
    e->l = x - ex;
    e->r = x + ex;
    e->t = y - ey;
    e->b = y + ey;
}

/* No terrain between a side's old place `from` and its new place `to` (scanY: a top or bottom side, moving
 * in y), tested at points from a to b along it no more than PLAYER_TEST_GAP apart. */
static bool32 Player_SideClear(bool32 scanY, s32 from, s32 to, s32 a, s32 b, u32 layer)
{
    s32 dir = (to > from) ? 1 : -1;
    s32 len = ABS(to - from);
    s32 n = MAX(1, (ABS(b - a) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP);
    TerrainTileAngleProbeFn fn = scanY ? Terrain_ProbeTileAngleAlongY : Terrain_ProbeTileAngleAlongX;
    for (s32 i = 0; i <= n; i++) {
        s32 along = a + (b - a) * i / n;
        for (s32 done = 0; done < len; done += PLAYER_TEST_GAP) {
            s32 d = Terrain_ScanSurfaceDistance(from + dir * done, along, layer, dir * 8, NULL, fn);
            if (d < MIN(PLAYER_TEST_GAP, len - done)) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/* Would the w x h box (put in force with anchor) have terrain inside it where the box in force has none?
 * Each side that moves out is tested between its old and new place; the sides along the floor stop
 * PlayerBox_StepDepth short of the feet (a slope under a corner is floor, not something in the way). */
static bool32 Player_BoxFits(PlayerActor *p, u16 w, u16 h, int anchor)
{
    PlayerBoxEdges o, n;
    s32 q = (p->moveState & MOVE_FLAG_IN_AIR) ? ((p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) ? 2 : 0) : Player_BoxQuadrant(p);
    s32 saveX = p->qWorldX, saveY = p->qWorldY, saveHW = p->spriteOffsetX, saveHH = p->spriteOffsetY;
    s32 depth;
    u32 layer = p->layer;
    bool32 fits = TRUE;

    Player_BoxEdges(p, q, &o);
    Player_PutBox(p, w, h, anchor);
    Player_BoxEdges(p, q, &n);
    depth = PlayerBox_StepDepth(p);
    p->qWorldX = saveX;
    p->qWorldY = saveY;
    p->spriteOffsetX = saveHW;
    p->spriteOffsetY = saveHH;

    /* the sides across the floor are tested whole; the two that rise from it stop short of the feet */
    {
        s32 a = n.l, b = n.r; /* along the top and bottom */
        if (q == 1) {
            a = MIN(n.r, n.l + depth);
        } else if (q == 3) {
            b = MAX(n.l, n.r - depth);
        }
        if (fits && n.t < o.t) {
            fits = Player_SideClear(TRUE, o.t, n.t, a, b, layer);
        }
        if (fits && n.b > o.b) {
            fits = Player_SideClear(TRUE, o.b, n.b, a, b, layer);
        }
    }
    {
        s32 a = n.t, b = n.b; /* along the left and right */
        if (q == 0) {
            b = MAX(n.t, n.b - depth);
        } else if (q == 2) {
            a = MIN(n.b, n.t + depth);
        }
        if (fits && n.l < o.l) {
            fits = Player_SideClear(FALSE, o.l, n.l, a, b, layer);
        }
        if (fits && n.r > o.r) {
            fits = Player_SideClear(FALSE, o.r, n.r, a, b, layer);
        }
    }
    return fits;
}

/* Puts the box in force, or, when it would have terrain inside, keeps the old one and lets it wait. */
static bool32 Player_TryBox(PlayerActor *p, u16 w, u16 h, s32 shape, u8 from, int anchor)
{
    if (!Player_BoxFits(p, w, h, anchor)) {
        p->box.waiting = TRUE;
        p->box.waitShape = shape;
        p->box.waitFrom = from;
        p->box.waitAnchor = (u8)anchor;
        p->box.waitW = w;
        p->box.waitH = h;
        return FALSE;
    }
    Player_PutBox(p, w, h, anchor);
    p->box.shape = shape;
    p->box.from = from;
    p->box.waiting = FALSE;
    return TRUE;
}

/* The box the shown pose gives (its animation step's, or the animation's), resolved against the player's own
 * character when it names a shape; FALSE when the pose gives none (the game's poses never do). */
static bool32 Player_PoseBox(const PlayerActor *p, u16 *w, u16 *h, s32 *shape)
{
    const char *name = NULL;
    const SpriteInstanceHb2 *s;
    if (p->bodyDraw == NULL) {
        return FALSE;
    }
    s = &p->bodyDraw->s;
    if (!SpriteStore_PoseCollision(s->animId, s->variant, s->scriptPos, w, h, &name)) {
        return FALSE;
    }
    *shape = -1;
    if (name != NULL) {
        const ModCharDef *def = ModChar_GetForPlayer(p);
        int idx = (def != NULL) ? ModChar_FindShape(def, name) : -1;
        if (idx < 0) {
            /* the character showing it has no such shape: no pose box (the move's stays), said once */
            static s32 sLogged[MULTI_ROSTER_SIZE] = { -1, -1, -1, -1 };
            s32 pi = (s32)(p - gPlayers);
            if (pi >= 0 && pi < MULTI_ROSTER_SIZE && sLogged[pi] != (s32)s->animId) {
                sLogged[pi] = (s32)s->animId;
                ModLua_Log((def != NULL) ? def->ownerMod : -1, "collision: %s shows %s, whose pose names the shape \"%s\", which %s has not",
                           (def != NULL) ? def->id : "?", SpriteStore_AnimName(s->animId), name, (def != NULL) ? def->id : "it");
            }
            return FALSE;
        }
        *w = def->shapes[idx].w;
        *h = def->shapes[idx].h;
        *shape = (s32)idx;
    }
    return TRUE;
}

/* The move asks for a box (shape -1: a plain size). From the game's own moves (now = TRUE) it is put in force
 * at once, as in the original; else it waits for room. A pose with its own box keeps that box in force.
 * TRUE when the box in force is now the move's. */
static bool32 Player_MoveBox(PlayerActor *p, s32 shape, u16 w, u16 h, int anchor, bool32 now)
{
    u16 pw, ph;
    s32 ps;
    p->box.setIn = now ? NULL : ModPlayerState_ActiveName(p);
    p->box.moveShape = shape;
    p->box.moveW = w;
    p->box.moveH = h;
    if (Player_PoseBox(p, &pw, &ph, &ps)) {
        return FALSE;
    }
    if (now) {
        Player_PutBox(p, w, h, anchor);
        p->box.shape = shape;
        p->box.from = PLAYER_BOX_FROM_MOVE;
        p->box.waiting = FALSE;
        return TRUE;
    }
    return Player_TryBox(p, w, h, shape, PLAYER_BOX_FROM_MOVE, anchor);
}

/* A game move asks for one of the built-in shapes (MOD_SHAPE_*) of the player's own character. FALSE (the box
 * stays) when the character has no such shape or a pose's own box is in force. */
static bool32 Player_MoveShape(PlayerActor *p, int builtinShape, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(builtinShape)) : -1;
    if (idx < 0) {
        return FALSE;
    }
    return Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, TRUE);
}

bool32 PlayerPhys_MoveShape(PlayerActor *p, const char *shapeName, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL && shapeName != NULL) ? ModChar_FindShape(def, shapeName) : -1;
    if (idx < 0) {
        return FALSE;
    }
    return Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, TRUE);
}

/* Every frame after the pose is shown: the pose's own box, else the move's, is put in force when it fits. */
static void Player_UpdateBoxInForce(PlayerActor *p)
{
    u16 w, h;
    s32 shape;
    u8 from = PLAYER_BOX_FROM_POSE;
    int anchor = PLAYER_BOX_ANCHOR_RULE;

    if (p->box.setIn != NULL && p->box.setIn != ModPlayerState_ActiveName(p)) {
        /* the Lua move that set the box has ended: the standing shape again (it waits for room like any box
         * Lua asked for; the game's own moves set theirs as they always did) */
        const ModCharDef *def = ModChar_GetForPlayer(p);
        int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(MOD_SHAPE_STANDING)) : -1;
        p->box.setIn = NULL;
        if (idx >= 0) {
            p->box.moveShape = (s32)idx;
            p->box.moveW = def->shapes[idx].w;
            p->box.moveH = def->shapes[idx].h;
            if (p->box.from == PLAYER_BOX_FROM_MOVE) {
                p->box.waiting = TRUE; /* not in force yet: put in force below when it fits */
                p->box.waitFrom = PLAYER_BOX_FROM_MOVE;
                p->box.waitShape = (s32)idx;
                p->box.waitW = p->box.moveW;
                p->box.waitH = p->box.moveH;
                p->box.waitAnchor = PLAYER_BOX_ANCHOR_RULE;
            }
        }
    }
    if (!Player_PoseBox(p, &w, &h, &shape)) {
        if (p->box.from == PLAYER_BOX_FROM_MOVE && !p->box.waiting) {
            return; /* the move's box is in force (the game's five, always) */
        }
        from = PLAYER_BOX_FROM_MOVE;
        w = p->box.moveW;
        h = p->box.moveH;
        shape = p->box.moveShape;
        if (w == 0 || h == 0) {
            return;
        }
    }
    if (w == 2 * p->spriteOffsetX && h == 2 * p->spriteOffsetY) {
        p->box.shape = shape;
        p->box.from = from;
        p->box.waiting = FALSE;
        return;
    }
    if (p->box.waiting && p->box.waitFrom == from && p->box.waitW == w && p->box.waitH == h) {
        anchor = p->box.waitAnchor;
    }
    Player_TryBox(p, w, h, shape, from, anchor);
}

bool32 Player_SetShape(PlayerActor *p, const char *shape, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL && shape != NULL) ? ModChar_FindShape(def, shape) : -1;
    if (idx < 0) {
        return FALSE;
    }
    Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, FALSE);
    return TRUE;
}

bool32 Player_SetBoxSize(PlayerActor *p, u16 w, u16 h, int anchor)
{
    if (w < MOD_CHAR_SHAPE_SIZE_MIN || w > MOD_CHAR_SHAPE_SIZE_MAX || h < MOD_CHAR_SHAPE_SIZE_MIN || h > MOD_CHAR_SHAPE_SIZE_MAX) {
        return FALSE;
    }
    w = (u16)((w + 1) & ~1);
    h = (u16)((h + 1) & ~1);
    Player_MoveBox(p, -1, w, h, anchor, FALSE);
    return TRUE;
}

void Player_GetBox(const PlayerActor *p, u16 *w, u16 *h, int *shapeIdx, int *from, bool32 *waiting, u16 *ww, u16 *wh)
{
    if (w != NULL) {
        *w = (u16)(2 * p->spriteOffsetX);
    }
    if (h != NULL) {
        *h = (u16)(2 * p->spriteOffsetY);
    }
    if (shapeIdx != NULL) {
        *shapeIdx = p->box.shape;
    }
    if (from != NULL) {
        *from = p->box.from;
    }
    if (waiting != NULL) {
        *waiting = p->box.waiting;
    }
    if (ww != NULL) {
        *ww = p->box.waiting ? p->box.waitW : 0;
    }
    if (wh != NULL) {
        *wh = p->box.waiting ? p->box.waitH : 0;
    }
}

/* At the start of a stage: the character's standing shape, the move's box, nothing waiting. */
static void Player_ResetBox(PlayerActor *p)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(MOD_SHAPE_STANDING)) : -1;
    memset(&p->box, 0, sizeof(p->box));
    p->box.moveShape = -1;
    p->box.shape = -1;
    p->box.waitShape = -1;
    p->box.from = PLAYER_BOX_FROM_MOVE;
    if (idx >= 0) {
        p->box.moveShape = (s32)idx;
        p->box.shape = (s32)idx;
        p->box.moveW = def->shapes[idx].w;
        p->box.moveH = def->shapes[idx].h;
        Player_PutBox(p, p->box.moveW, p->box.moveH, PLAYER_BOX_ANCHOR_CENTRE);
    }
}

/* The shape functions the game's moves call (feet kept / centre kept). */
void Player_ResizeToStandingHitbox(PlayerActor *p) { Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET); }

void Player_ResizeToCurledHitbox(PlayerActor *p) { Player_MoveShape(p, MOD_SHAPE_CURLED, PLAYER_BOX_ANCHOR_FEET); }

void Player_SetStandingHitbox(PlayerActor *p) { Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE); }

void Player_SetCurledHitbox(PlayerActor *p) { Player_MoveShape(p, MOD_SHAPE_CURLED, PLAYER_BOX_ANCHOR_CENTRE); }

void Player_FollowGroundNoResult(PlayerActor *p) { Player_FollowGround(p); }

void PlayerAnim_InitBodySprite(s16 playerId)
{
    PlayerActor *p;
    PlayerDrawBlock *playerSprite;
    SpriteInstanceHb2 *s;
    u8 priority;

    p = &gPlayers[playerId];
    playerSprite = p->bodyDraw;
    s = &playerSprite->s;

    if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
        if (playerId == 0) {
        } else {
        }
    } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        switch (playerId) {
            case 0:
                break;
            case 1:
                break;
            case 2:
                break;
            case 3:
                break;
        }
    } else {
    }

    s->frameFlags = FRAME_BIT_FIELD(PRIORITY, 1);
    s->frameFlags |= playerId | FRAME_BIT_FIELD(ROT_SCALE_ENABLE, 1);
    s->animId = p->identityBits.animIndex;
    s->x = I(p->qWorldX);
    s->y = I(p->qWorldY);

    if (gStageData.playerIndex == playerId) {
        priority = 16;
    } else {
        priority = 17 + playerId;
    }

    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(priority);
    s->qFrameTimer = 0;
    s->lastAnimId = 0xFFFF;
    s->variant = p->identityBits.animPattern;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    s->hitboxSlots[1].index = -1;
    playerSprite->tf.rotation = 0;
    playerSprite->tf.qScaleX = Q(1);
    playerSprite->tf.qScaleY = Q(1);
    playerSprite->tf.x = 0;
    playerSprite->tf.y = 0;
    /* the character's look and underwater colours (its Lua definition's looks / colors) */
    s->look = ModChar_Look(p->identityBits.character, MOD_CHAR_LOOK_NORMAL);
    s->underwaterColors = COLORS_NONE;
    s->underwaterLook = ModChar_Look(p->identityBits.character, MOD_CHAR_LOOK_UNDERWATER);
}

/* Safe OAM affine matrix slot for a player's limb (Step 3G).
 * Slots 0..3 are player bodies; slot 10 is marun.c. Preserve vanilla slots 4 (Cream) and 5 (Tails)
 * for the first instance so TOUR OAM hashes remain byte-identical. */
static u8 Player_LimbAffineSlot(s16 playerIndex, u16 limbIdx)
{
    static const u8 kSafeSlots[] = {
        4,  5,  6,  7,  8,  9,  11, 12, 13, 14, 15, 16, 17, 18,
        19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    };
    if (limbIdx == 0 && playerIndex >= 0 && playerIndex < MULTI_ROSTER_SIZE) {
        const PlayerActor *p = &gPlayers[playerIndex];
        if (p->identityBits.character == CHARACTER_CREAM && (playerIndex == 0 || gPlayers[0].identityBits.character != CHARACTER_CREAM)) {
            return 4;
        }
        if (p->identityBits.character == CHARACTER_TAILS && (playerIndex == 0 || gPlayers[0].identityBits.character != CHARACTER_TAILS)) {
            return 5;
        }
    }
    {
        u32 idx = 2u + (u32)(playerIndex & 3) * 6u + (u32)limbIdx;
        return kSafeSlots[idx % ARRAY_COUNT(kSafeSlots)];
    }
}

static void Player_EnsureLimbSprites(s32 pid)
{
    PlayerActor *p;
    if (pid < 0 || pid >= MULTI_ROSTER_SIZE) {
        return;
    }
    p = &gPlayers[pid];
    free(sPlayerLimbs[pid]);
    sPlayerLimbs[pid] = NULL;
    p->limbsDraw = NULL;
    p->limbCount = 0;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        const ModCharDef *def = ModChar_GetForPlayer(p);
        if (def != NULL && def->limbCount > 0 && def->limbs != NULL) {
            u32 count = def->limbCount;
            if (count > 0xFFFFu) {
                count = 0xFFFFu;
            }
            sPlayerLimbs[pid] = (PlayerDrawBlock *)calloc(count, sizeof(PlayerDrawBlock));
            if (sPlayerLimbs[pid] != NULL) {
                p->limbsDraw = sPlayerLimbs[pid];
                p->limbCount = (u16)count;
            }
        }
    }
}

void PlayerAnim_InitLimbsSprite(s16 playerIndex)
{
    PlayerActor *p = &gPlayers[playerIndex];
    const ModCharDef *def;
    u8 basePrio;
    u16 i;

    Player_EnsureLimbSprites(playerIndex);
    if (p->limbsDraw == NULL || p->limbCount == 0) {
        return; /* this character has no limb sprites */
    }
    def = ModChar_GetForPlayer(p);
    if (def == NULL || def->limbs == NULL) {
        return;
    }

    if (gStageData.playerIndex == playerIndex) {
        basePrio = 16;
    } else {
        basePrio = (u8)(17 + playerIndex);
    }

    for (i = 0; i < p->limbCount && i < def->limbCount; i++) {
        PlayerDrawBlock *psi = &p->limbsDraw[i];
        SpriteInstanceHb2 *s = &psi->s;
        const ModCharLimbDef *limb = &def->limbs[i];
        s32 prio = (s32)basePrio + (s32)limb->oamOrderOffset;
        if (prio < 0) {
            prio = 0;
        } else if (prio > 31) {
            prio = 31;
        }

        s->animId = (limb->anim.anim >= 0) ? (AnimIndex)limb->anim.anim : 0;
        s->variant = (u8)limb->anim.variant;
        s->frameFlags = FRAME_BIT_FIELD(ROT_SCALE, Player_LimbAffineSlot(playerIndex, i))
                        | MOVE_FLAG_ON_WATER_SURFACE | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_ON_ENTITY;
        s->x = I(p->qWorldX);
        s->y = I(p->qWorldY);
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS(prio);
        s->look = ModChar_Look(p->identityBits.character, MOD_CHAR_LOOK_NORMAL);
        s->underwaterColors = COLORS_NONE;
        s->underwaterLook = ModChar_Look(p->identityBits.character, MOD_CHAR_LOOK_UNDERWATER);
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;
        s->hitboxSlots[1].index = -1;

        psi->tf.rotation = 0;
        psi->tf.qScaleX = Q(1);
        psi->tf.qScaleY = Q(1);
        psi->tf.x = 0;
        psi->tf.y = 0;
    }
}

/* Shows a slot of the player's own character (anim2 only; the caller sets state1). An unfilled slot
 * keeps what is shown. */
static void Player_ShowSlot(PlayerActor *p, int slot)
{
    s16 anim;
    if (ModChar_PlayerSlot(p, slot, &anim, NULL)) {
        p->identityBits.animIndex = anim;
    }
}

void PlayerAnim_UpdateBodyAnim(PlayerActor *p, PlayerDrawBlock *spriteInfoBody)
{
    PlayerActor *partner;
    SpriteInstanceHb2 *s;
    s32 attachMode;
    u16 unusedAnim;
    u32 unusedValue;
    s16 slotAnim;
    u16 slotVariant;

    s = &spriteInfoBody->s;
    if (p->identityBits.animState != PAS_RESET) {
        /* the animation state shows a slot of the player's own character (Step 3C3);
         * during the stage intro (Player_EnterSpawnWait / PlayerState_SpawnWait / stageState in {1,2,8}), keep the character's base pose until gameplay starts */
        int animSlot = ModChar_StateSlot(p->identityBits.animState);
        /* Defer partner idle/run overrides by 1 frame until shared.ground / shared.run execute their
         * on_update into shared.stand_idle / shared.run_update (matching GBA's deferred callback). */
        bool32 deferPairSlot = ((animSlot == MOD_SLOT_IDLE) && ModPlayerState_IsActive(p, "shared.ground"))
                               || ((animSlot == MOD_SLOT_RUN) && ModPlayerState_IsActive(p, "shared.run"));
        bool32 usePairSlot = (p->stateFn != PlayerState_SpawnWait) && (p->stateFn != Player_EnterSpawnWait)
                             && (gStageData.stageState != STAGE_STATE_INTRO) && (gStageData.stageState != STAGE_STATE_WAIT_START) && (gStageData.stageState != STAGE_STATE_WARPING)
                             && !deferPairSlot;
        bool32 filled = usePairSlot
                            ? ModChar_PlayerSlot(p, animSlot, &slotAnim, &slotVariant)
                            : ModChar_SlotAnim(ModChar_GetPlayerChar(p), animSlot, &slotAnim, &slotVariant);
        if (p->identityBits.animState != p->identityBits.prevAnimState) {
            if (filled && !ModChar_StateCodeSetsAnim(p->identityBits.animState)) {
                p->identityBits.animIndex = slotAnim;
                p->identityBits.animPattern = slotVariant;
            }
            s->playbackRate = 0x10;
        }

        switch ((u32)p->identityBits.animState) {
            case PAS_RUN:
            case PAS_AMY_RUN_WITH_SONIC:
            case PAS_TAG_ACTION_RUN:
                if (filled) {
                    p->identityBits.animIndex = slotAnim;
                }
                p->identityBits.animPattern = (p->identityBits.animState == PAS_RUN && !ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->identityBits.animIndex))
                                          ? p->identityBits.stateStep
                                          : MIN(((p->identityBits.animState == PAS_AMY_RUN_WITH_SONIC) || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->identityBits.animIndex))
                                                    ? 4
                                                    : 3,
                                                p->identityBits.stateStep);
                PlayerAnim_ScaleRunAnimSpeed(p, s);
                break;
            default:
                if ((p->identityBits.animState < PAS_SHARED_TOTAL) && (p->identityBits.animState != PAS_RESET) && filled) {
                    p->identityBits.animIndex = slotAnim;
                }
                break;
        }
    }
    if (p->identityBits.inputSource == 3) {
        if (ModChar_IsSlotAnim(p, MOD_SLOT_RUN, p->identityBits.animIndex)
            || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->identityBits.animIndex)
            || ModChar_IsSlotAnim(p, MOD_SLOT_TAG_ACTION_RUN, p->identityBits.animIndex)) {
            PlayerAnim_ScaleRunAnimSpeed(p, s);
        } else {
            s->playbackRate = 0x10;
        }
    }
    {
        /* What the sprite shows: the state machine's choice, unless player:play or a mod overrides it.
         * The player's own animation state (anim2 / state1) is left alone, so gameplay is unaffected. */
        AnimIndex showAnim = p->identityBits.animIndex;
        u16 showVariant = (u8)p->identityBits.animPattern;
        ModChar_ApplyPlay(p, s, &showAnim, &showVariant);
        {
            /* the override's variant is 8-bit (mod_events.h); it replaces the choice only when active */
            u8 overrideVariant = (u8)showVariant;
            AnimIndex before = showAnim;
            ModPlayer_AnimOverride(p, &showAnim, &overrideVariant);
            if (showAnim != before || overrideVariant != (u8)showVariant) {
                showVariant = overrideVariant;
            }
        }
    if ((p->identityBits.forceAnimRestart) || (s->animId != showAnim) || (s->variant != showVariant)) {
        p->identityBits.forceAnimRestart = 0;
        s->animId = showAnim;
        s->variant = showVariant;
        s->lastVariantId = -1;
        s->hitboxSlots[0].index = -1;
        s->hitboxSlots[1].index = -1;
    }
    }
    PlayerAnim_StopLoopSfxOnAnimExit(p);
    attachMode = 0;
    partner = &gPlayers[p->identityBits.partnerIndex];
    if (partner->identityBits.inputSource != 5) {
        /* hanging from a flying partner, riding a gliding one: each side's own slots */
        if ((ModChar_IsSlotAnim(p, MOD_SLOT_HANGING, s->animId) || ModChar_IsSlotAnim(p, MOD_SLOT_HANGING_TURN, s->animId))
            && (ModChar_IsSlotAnim(partner, MOD_SLOT_FLY, partner->identityBits.animIndex)
                || ModChar_IsSlotAnim(partner, MOD_SLOT_FLY_TURN, partner->identityBits.animIndex)
                || ModChar_IsSlotAnim(partner, MOD_SLOT_FLY_EXHAUSTED, partner->identityBits.animIndex))) {
            attachMode = 1;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_GLIDING_ATOP, s->animId) && ModChar_IsSlotAnim(partner, MOD_SLOT_GLIDE, partner->identityBits.animIndex)) {
            attachMode = 1;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_GLIDING_ATOP_TURN, s->animId)
            && ModChar_IsSlotAnim(partner, MOD_SLOT_GLIDE_TURN, partner->identityBits.animIndex)) {
            attachMode = 2;
        }

        if ((MOVE_FLAG_TAG_SUMMONED & p->moveState) && (gPlayers[p->identityBits.partnerIndex].moveState & MOVE_FLAG_TAG_ACTION_CHARGED)) {
            attachMode = 3;
        }
        if (attachMode != 0) {
            PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
            p->qWorldX = partner->qWorldX;
            p->qWorldY = partner->qWorldY;
            p->moveState |= (p->moveState & ~MOVE_FLAG_FACING_LEFT) | (partner->moveState & MOVE_FLAG_FACING_LEFT);
            if (attachMode == 2) {
                p->identityBits.animPattern = partner->identityBits.animPattern;
                s->variant = (u8)partner->identityBits.animPattern;
            }
            if (attachMode == 3) {
                if (partner->moveState & MOVE_FLAG_FACING_LEFT) {
                    p->qWorldX -= Q(10);
                } else {
                    p->qWorldX += Q(10);
                }
            }
        }
    }
    p->identityBits.prevAnimState = (s16)(u16)p->identityBits.animState;
}

void PlayerAnim_UpdateJumpPhase(PlayerActor *p)
{
    SpriteInstanceHb2 *s;
    s32 tagGroundDist;
    s32 gravityFlipped;
    s32 spinGroundDist;
    u16 animState;
    u16 variant;
    u16 anim2;

    s = &p->bodyDraw->s;
    animState = p->identityBits.animState;
    anim2 = p->identityBits.animIndex;
    variant = p->identityBits.animPattern;
    if (p->identityBits.animState == PAS_SPIN_JUMP_SLOW || p->identityBits.animState == PAS_SPIN_JUMP_FAST) {
        if ((variant == 0) && (s->frameFlags & 0x4000) && (ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_A, anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_B, anim2))) {
            p->identityBits.animPattern = 1;
            p->moveState |= MOVE_FLAG_SPINNING;
            Player_SetCurledHitbox(p);
            return;
        }
        if ((s32)p->qSpeedAirY <= 0) {
            return;
        }
        if (variant != 1) {
            return;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_A, anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_B, anim2)) {
            gravityFlipped = p->moveState & MOVE_FLAG_GRAVITY_FLIPPED;
            if (gravityFlipped != 0) {
                spinGroundDist
                    = Terrain_ScanSurfaceDistanceFar(I(p->qWorldY) - p->spriteOffsetY, I(p->qWorldX), p->layer, -8, NULL, Terrain_ProbeTileAngleAlongY);
            } else {
                spinGroundDist
                    = Terrain_ScanSurfaceDistanceFar(I(p->qWorldY) + p->spriteOffsetY, I(p->qWorldX), p->layer, +8, NULL, Terrain_ProbeTileAngleAlongY);
            }
            if (spinGroundDist <= 32) {
                p->identityBits.animPattern = 2;
                return;
            }
        }
    } else if ((p->identityBits.animState == PAS_TAG_ACTION_JUMP) && ((s32)p->qSpeedAirY > 0)) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            tagGroundDist = Terrain_ScanSurfaceDistanceFar(I(p->qWorldY) - p->spriteOffsetY, I(p->qWorldX), p->layer, -8, NULL, Terrain_ProbeTileAngleAlongY);
        } else {
            tagGroundDist = Terrain_ScanSurfaceDistanceFar(I(p->qWorldY) + p->spriteOffsetY, I(p->qWorldX), p->layer, +8, NULL, Terrain_ProbeTileAngleAlongY);
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_JUMP_TAG_ACTION, anim2) && (variant == 0)) {
            p->identityBits.animPattern = 1;
            return;
        }
        if ((p->identityBits.animPattern == 1) && ModChar_IsSlotAnim(p, MOD_SLOT_JUMP_TAG_ACTION, anim2) && (s->frameFlags & 0x4000)) {
            p->identityBits.animPattern = 2;
            return;
        }
        if (tagGroundDist <= 0x20) {
            if (!(p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED)) {
                Player_ShowSlot(p, MOD_SLOT_LANDING_TAG_ACTION);
                p->identityBits.animPattern = 0;
            }
        }
    }
}

void PlayerAnim_RenderBody(s16 playerId)
{
    PlayerActor *p;
    SpriteInstance *s;
    s8 display;
    bool32 transform;
    SpriteAffineParams *tf;
    s16 camX, camY;
    s32 moveState;
    bool32 playerDead;

    p = &gPlayers[playerId];
    s = (SpriteInstance *)&p->bodyDraw->s;
    tf = &p->bodyDraw->tf;
    camX = gCameraState.x;
    camY = gCameraState.y;
    transform = FALSE;
    s->x = I(p->qWorldX) - camX;
    s->y = I(p->qWorldY) - camY;
    tf->x = I(p->qWorldX) - camX;
    tf->y = I(p->qWorldY) - camY;
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        if (gStageData.playerIndex != playerId) {
            FRAME_BIT_RAISE(s, MOSAIC);
        } else {
            FRAME_BIT_LOWER(s, MOSAIC);
        }
    }
    if (p->identityBits.inputSource == 3) {
        /* a linked player: the same slots as the states below (run, grinding, hanging_2, idle_3, run_2,
         * grinding_2, super_sonic_move_3) */
        s16 anim = p->identityBits.animIndex;
        s16 superAnim;
        u16 superVariant;
        if (ModChar_IsSlotAnim(p, MOD_SLOT_RUN, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_NEUTRAL, anim)
            || ModChar_IsSlotAnim(p, MOD_SLOT_HANGING_2, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_IDLE_3, anim)
            || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_2, anim)) {
            transform = TRUE;
        } else if (ModChar_PlayerSlot(p, MOD_SLOT_SUPER_SONIC_MOVE_3, &superAnim, &superVariant) && (anim == superAnim)
                   && (p->identityBits.animPattern == superVariant)) {
            transform = TRUE;
        }
    } else if ((p->identityBits.animState == PAS_RUN) || (p->identityBits.animState == PAS_GRIND) || (p->identityBits.animState == PAS_FERRIS_WHEEL_HANG) || (p->identityBits.animState == PAS_CART_RIDE)
               || (p->identityBits.animState == PAS_AMY_RUN_WITH_SONIC) || (p->identityBits.animState == PAS_SONIC_GRIND_WITH_AMY) || (p->identityBits.animState == PAS_SONIC_GRIND_WITH_AMY_ALT)
               || (p->identityBits.animState == PAS_SUPER_SONIC_MOVE_3)) {
        transform = TRUE;
    }

    if (transform) {
        s32 qScaleX, qScaleY;
        tf->rotation = p->rotation * 4;
        s->frameFlags &= ~(FRAME_BIT_MASK_X_FLIP | FRAME_BIT_MASK_Y_FLIP);
        FRAME_BIT_LOWER(s, ROT_SCALE);
        s->frameFlags |= (playerId | FRAME_BIT_MASK_ROT_SCALE_ENABLE);
        if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
            tf->qScaleX = Q(-1);
        } else {
            tf->qScaleX = Q(+1);
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            tf->qScaleX = Q(0) - (u16)tf->qScaleX;
        }
        if (tf->qScaleX < Q(0)) {
            tf->x--;
        }
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            tf->qScaleY = Q(1);
            tf->rotation = (-(tf->rotation + DEGREES_TO_TRIG_IDX(90)) - DEGREES_TO_TRIG_IDX(90));
            tf->rotation = TRIG_WRAP_ANGLE(tf->rotation);
        } else {
            tf->qScaleY = Q(1);
        }
        qScaleX = FIXED_MUL_8(tf->qScaleX, p->qSpriteScaleX);
        qScaleY = FIXED_MUL_8(tf->qScaleY, p->qSpriteScaleY);
        tf->qScaleX = qScaleX;
        tf->qScaleY = qScaleY;
        FRAME_BIT_LOWER(s, PRIORITY);
        if ((p->identityBits.animState != PAS_GRIND) && (p->identityBits.animState != PAS_SONIC_GRIND_WITH_AMY) && (p->identityBits.animState != PAS_SONIC_GRIND_WITH_AMY_ALT)) {
            FRAME_BIT_ASSIGN(s, PRIORITY, 1);
        }
        SpriteAnim_Step(s);
        /* borrowed hurt/attack boxes and poses follow the collision box (Step 3C2 item 7; nothing for the five) */
        SpriteStore_FollowCollision(p);
        SpriteXform_Apply(s, tf);
    } else {
        tf->rotation = 0;
        s->frameFlags &= ~(FRAME_BIT_MASK_ROT_SCALE | FRAME_BIT_MASK_ROT_SCALE_ENABLE);

        if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
            FRAME_BIT_RAISE(s, X_FLIP);
        } else {
            FRAME_BIT_LOWER(s, X_FLIP);
            s->x++;
        }
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            FRAME_BIT_RAISE(s, Y_FLIP);
        } else {
            FRAME_BIT_LOWER(s, Y_FLIP);
        }

        if (p->identityBits.animState == PAS_DEATH) {
            FRAME_BIT_LOWER(s, PRIORITY);
        } else if (!ModChar_IsSlotAnim(p, MOD_SLOT_BARREL_HANG, p->identityBits.animIndex)) {
            FRAME_BIT_LOWER(s, PRIORITY);
            FRAME_BIT_ASSIGN(s, PRIORITY, 1);
        }
        SpriteAnim_Step(s);
        SpriteStore_FollowCollision(p);
    }
    display = TRUE;
    playerDead = p->moveState & MOVE_FLAG_DEAD;
    moveState = p->moveState;
    if (!playerDead) {
        if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) || (gStageData.stageClock != 0)) {
            if (moveState & MOVE_FLAG_INVISIBLE) {
                display = FALSE;
            } else {
                moveState = p->moveState;
                if (!(moveState & MOVE_FLAG_EXITING_ACT)) {
                    if ((p->hurtGraceFrames != 0) && (gStageData.timer & 2)) {
                        display = FALSE;
                    }

                    if (p->timerInvisibility != 0) {
                        if ((p != &gPlayers[gStageData.playerIndex]) || (gStageData.timer & 2)) {
                            display = FALSE;
                        }
                    }
                }
                if (gStageData.stageState == STAGE_STATE_FINISHED) {
                    display = TRUE;
                }
            }
        }
    }

    if (display) {
        SpriteDraw_Emit(s);
    }

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if ((((playerId == gStageData.playerIndex)) && (gStageData.zone != 8)) || ((gStageData.zone == 8) && (playerId == 0))) {
            PlayerFxAfterImages_RecordPose(p);
        }
    }
}

void PlayerAnim_RenderLimbs(s16 playerID)
{
    PlayerActor *p = &gPlayers[playerID];
    const ModCharDef *def;
    s16 camX, camY;
    u16 anim2;
    u16 state;
    u16 i;

    if (p->limbsDraw == NULL || p->limbCount == 0) {
        return; /* this character has no limb sprites */
    }
    def = ModChar_GetForPlayer(p);
    if (def == NULL || def->limbs == NULL) {
        return;
    }
    if (p->moveState & MOVE_FLAG_TAG_SUMMONED) {
        return;
    }
    if (p->identityBits.hideLimbsOnce) {
        p->identityBits.hideLimbsOnce = 0;
        return;
    }

    camX = gCameraState.x;
    camY = gCameraState.y;
    anim2 = p->identityBits.animIndex;
    state = p->identityBits.animPattern;

    for (i = 0; i < p->limbCount && i < def->limbCount; i++) {
        const ModCharLimbDef *limb = &def->limbs[i];
        PlayerDrawBlock *psi = &p->limbsDraw[i];
        SpriteInstance *s = (SpriteInstance *)&psi->s;
        SpriteAffineParams *tf = &psi->tf;
        bool32 visible = limb->showAlways;
        s16 offX, offY;

        if (limb->anim.anim < 0) {
            continue;
        }
        if (!visible && limb->showOn != NULL) {
            u32 c;
            for (c = 0; c < limb->showOnCount; c++) {
                if (ModChar_IsSlotAnim(p, limb->showOn[c].slot, anim2)
                    && (limb->showOn[c].state < 0 || (s32)state == (s32)limb->showOn[c].state)) {
                    visible = TRUE;
                    break;
                }
            }
        }
        if (!visible) {
            continue;
        }

        offX = limb->offsetX;
        offY = limb->offsetY;
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            offX = (s16)-offX;
        }
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            offY = (s16)-offY;
        }

        tf->x = (s16)(I(p->qWorldX) - camX + offX);
        tf->y = (s16)(I(p->qWorldY) - camY + offY);
        s->playbackRate = (p->moveState & MOVE_FLAG_UNDERWATER) ? 8 : 0x10;

        if (limb->follow == MOD_LIMB_FOLLOW_FIXED && p->qSpriteScaleX == Q(1) && p->qSpriteScaleY == Q(1)) {
            tf->rotation = 0;
            FRAME_BIT_LOWER(s, ROT_SCALE);
            s->frameFlags &= ~FRAME_BIT_MASK_ROT_SCALE_ENABLE;
            if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                s->frameFlags |= FRAME_BIT_MASK_X_FLIP;
            } else {
                s->frameFlags &= ~FRAME_BIT_MASK_X_FLIP;
            }
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
            } else {
                s->frameFlags &= ~FRAME_BIT_MASK_Y_FLIP;
            }
            s->x = tf->x;
            s->y = tf->y;
            SpriteAnim_Step(s);
        } else {
            s32 qScaleX, qScaleY;
            u8 affineSlot = Player_LimbAffineSlot(playerID, i);

            if (limb->follow == MOD_LIMB_FOLLOW_GROUND_ANGLE) {
                u8 theta = p->rotation;
                p->moveScratch2.scratchBytes[0] = theta;
                tf->rotation = theta * 4;
            } else if (limb->follow == MOD_LIMB_FOLLOW_VELOCITY) {
                u8 theta;
                s32 qSpeedAirX = p->qSpeedAirX;
                s32 qSpeedAirY = p->qSpeedAirY;
                if ((qSpeedAirX != 0) || (qSpeedAirY != 0)) {
                    theta = (u8)((ArcTan2(qSpeedAirX, qSpeedAirY) >> 8) + (DEGREES_TO_TRIG_IDX(90) / 4));
                } else if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                    theta = (u8)(DEGREES_TO_TRIG_IDX(-90) / 4);
                } else {
                    theta = (u8)(DEGREES_TO_TRIG_IDX(+90) / 4);
                }
                p->moveScratch.scratchBytes[1] = theta;
                tf->rotation = theta * 4;
            } else {
                tf->rotation = 0;
            }

            FRAME_BIT_LOWER(s, ROT_SCALE);
            s->frameFlags |= FRAME_BIT_FIELD(ROT_SCALE, affineSlot) | FRAME_BIT_MASK_ROT_SCALE_ENABLE;

            if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
                tf->qScaleX = Q(-1);
            } else {
                tf->qScaleX = Q(+1);
            }

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                tf->qScaleX = -tf->qScaleX;
            }
            if (tf->qScaleX < Q(0)) {
                tf->x--;
            }
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                tf->qScaleY = Q(1);
                tf->rotation = (-(tf->rotation + DEGREES_TO_TRIG_IDX(90)) - DEGREES_TO_TRIG_IDX(90));
                tf->rotation = TRIG_WRAP_ANGLE(tf->rotation);
            } else {
                tf->qScaleY = Q(1);
            }
            qScaleX = FIXED_MUL_8(tf->qScaleX, p->qSpriteScaleX);
            qScaleY = FIXED_MUL_8(tf->qScaleY, p->qSpriteScaleY);
            tf->qScaleX = qScaleX;
            tf->qScaleY = qScaleY;
            SpriteAnim_Step(s);
            SpriteXform_Apply(s, tf);
        }

        if (!(p->moveState & MOVE_FLAG_DEAD)) {
            if (p->moveState & MOVE_FLAG_INVISIBLE) {
                continue;
            }
            if ((p->hurtGraceFrames != 0) && (gStageData.timer & 2)) {
                continue;
            }
        }
        SpriteDraw_Emit(s);
    }
}

extern const s16 kPlayerMpSinglePakSpawnPoints[4][2]; // TODO: const data order
void PlayerSpawn_ApplyStartPoint(s32 levelIndex, s32 pid)
{
    PlayerActor *p;
    u8 warpId;

    p = &gPlayers[pid];
    warpId = gStageData.warpId;
    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE) || ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        gStageData.spawnPosX = kStageRespawnPointsByLevel[levelIndex][warpId].x;
        gStageData.spawnPosY = kStageRespawnPointsByLevel[levelIndex][warpId].y;
    } else {
        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            gStageData.spawnPosX = kStageRespawnPointsByLevel[levelIndex][warpId].x;
            gStageData.spawnPosY = kStageRespawnPointsByLevel[levelIndex][warpId].y;
        } else {
            s16 singlePakSpawns[4][2]; // TODO: const data order
            memcpy(singlePakSpawns, kPlayerMpSinglePakSpawnPoints, sizeof(singlePakSpawns));
            if (gStageData.playerIndex == pid) {
                gStageData.spawnPosX = singlePakSpawns[warpId][0];
                gStageData.spawnPosY = singlePakSpawns[warpId][1];
            }
        }
    }
    gStageData.checkpointTime = 0;
    gStageData.hadTimeOver = 0;
    p->qSpeedGround = 0;
    if ((ACTIVE_PLAY_MODE == GAME_MODE_CREDITS_DEMO) && (pid == 0)) {
        switch (levelIndex) {
            case 13:
            case 24:
            case 35:
            case 45:
            case 55:
                p->qSpeedGround = 0;
                break;
        }
    }
    p->qWorldX = -1;
    p->qWorldY = -1;
    p->bodyDraw = &gPlayerBodyDrawBlocks[pid];
    Player_EnsureLimbSprites(pid);
}

void Player_ResetForSpawn(PlayerActor *p)
{
    s32 wordsLeft;
    s32 *cursor;
    void (*callback)(PlayerActor *);

    p->qWorldX = Q(gStageData.spawnPosX);
    p->qWorldY = Q(gStageData.spawnPosY);
    if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) && (gStageData.zone == 8)) {
        if (p == &gPlayers[PLAYER_SLOT_A]) {
            callback = PlayerSuperSonic_StateSpawn;
        } else {
            callback = PlayerEggman_StateSpawn;
        }
        p->stateFn = callback;
    } else {
        p->stateFn = Player_EnterSpawnWait;
    }
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->moveState = MOVE_FLAG_IGNORE_INPUT;
    if (((gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_CHAO_GARDEN)) && (gStageData.warpId == 0))
        || ((gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_FACTORY)) && (gStageData.warpId == 1))) {
        p->moveState |= MOVE_FLAG_FACING_LEFT;
    }

    Player_ResetBox(p); /* a player starts in its character's standing shape */
    p->layer = PLAYER_LAYER_ID_BACK;
    p->qMaxSpeed = Q(9.5);
    p->qTopSpeed = Q(7.5);
    p->qAcceleration = 8;
    p->qBrakeDeceleration = 0x40;
    p->identityBits.animState = PAS_IDLE;
    p->identityBits.prevAnimState = PAS_RESET;
    p->identityBits.animIndex = -1;
    p->identityBits.animPattern = -1;
    p->tagInputElapsed = 0;
    p->tagChargeElapsed = 0;
    p->tagJoinTimer = 0;
    p->qSpinRevSpeed = 0;
    p->ringCollectBlocked = 0;
    p->hurtGraceFrames = 0;
    p->starPowerFrames = 0;
    p->controlLockTimer = 0;
    p->idleLookTimer = DURATION_FRAMES(0, 6);
    p->cheeseLendTimer = 0;
    p->reserved58 = 0x3C;
    p->reserved59 = 0xA;
    p->airLeft = 0xE;
    p->airTickTimer = 0x3C;
    p->boostGauge = 0;
    p->speedShoesFrames = 0;
    p->dustSpawnCounter = 0;
    p->sfxTimer = 0;
    p->goalPoseDelay = 0;
    p->qSpriteScaleX = 0x100;
    p->qSpriteScaleY = 0x100;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        Player_UpdateRingSpeedFactor(p);
    }

    memset(p->rollJumpDelay, 0, sizeof(p->rollJumpDelay));
    p->rollJumpDelay[0] = 0x7F;
}

void PlayerAnim_StopLoopSfxOnAnimExit(PlayerActor *p)
{
    PlayerActor *partner;
    s16 prevAnimFlyA;
    s16 curAnimFlyA;
    s16 prevAnimGrind;
    s16 curAnimGrind;
    s16 prevAnimFlyB;
    s16 curAnimFlyB;
    u16 prevAnimFlyABits;
    u16 curAnimFlyABits;
    u16 unusedPrevAnimBits;
    u16 curAnimFlyBBits;

    partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
    if ((p->identityBits.prevAnimState == PAS_TAILS_TAIL_SPIN) && (p->identityBits.animState != PAS_TAILS_TAIL_SPIN)) {
        PlayerSfx_Stop(p, SFX_TAIL_SPIN_LOOP);
    }
    if ((p->identityBits.prevAnimState == PAS_HANG_FROM_PARTNER) && ((p->identityBits.animState != PAS_HANG_FROM_PARTNER) || (partner->identityBits.animState == PAS_TAILS_FLY_TIRED))) {
        PlayerSfx_Stop(p, SFX_TAILS_FLYING);
    }
    prevAnimFlyABits = (u16)p->identityBits.prevAnimState;
    if (((u32)(u16)(prevAnimFlyABits - PAS_TAILS_FLY) <= 1U) || (prevAnimFlyA = (s16)prevAnimFlyABits, (prevAnimFlyA == 0xD1)) || (prevAnimFlyA == 0xD2) || (prevAnimFlyA == 0xD5)
        || (prevAnimFlyA == 0xD4)) {
        curAnimFlyABits = (u16)p->identityBits.animState;
        if ((u32)(u16)(curAnimFlyABits - PAS_TAILS_FLY) > 1U) {
            curAnimFlyA = (s16)curAnimFlyABits;
            if (curAnimFlyA != 0xD1) {
                if ((curAnimFlyA != 0xD2) && (curAnimFlyA != 0xD5) && (curAnimFlyA != 0xD4)) {
                    Player_StopEvent(p, MOD_SND_FLY, SFX_TAILS_FLYING);
                }
            }
        }
    }
    prevAnimGrind = p->identityBits.prevAnimState;
    if ((prevAnimGrind == PAS_GRIND) || (prevAnimGrind == PAS_SONIC_GRIND_WITH_AMY) || (prevAnimGrind == PAS_SONIC_GRIND_WITH_AMY_ALT)) {
        curAnimGrind = p->identityBits.animState;
        if ((curAnimGrind != PAS_GRIND) && (curAnimGrind != PAS_SONIC_GRIND_WITH_AMY) && (curAnimGrind != PAS_SONIC_GRIND_WITH_AMY_ALT)) {
            PlayerSfx_Stop(p, SFX_GRINDING);
        }
    }
    unusedPrevAnimBits = (u16)p->identityBits.prevAnimState;
    if (((u32)(u16)(p->identityBits.prevAnimState - PAS_TAILS_SWIM) <= 1U) || (prevAnimFlyB = (s16)p->identityBits.prevAnimState, (prevAnimFlyB == PAS_TAILS_SWIM_DASH))
        || (prevAnimFlyB == PAS_TAILS_SWIM_DASH_TURN)) {
        curAnimFlyBBits = (u16)p->identityBits.animState;
        if (curAnimFlyBBits != PAS_TAILS_SWIM && curAnimFlyBBits != PAS_TAILS_SWIM_TURN) {
            curAnimFlyB = (s16)curAnimFlyBBits;
            if (curAnimFlyB != 0xD9) {
                if (curAnimFlyB != 0xDA) {
                    PlayerSfx_Stop(p, SFX_TAILS_SWIM_LOOP);
                }
            }
        }
    }
    if (((u32)(u16)((u16)p->identityBits.prevAnimState - PAS_CREAM_FLY) <= 1U) && ((u32)(u16)((u16)p->identityBits.animState - PAS_CREAM_FLY) > 1U)) {
        Player_StopEvent(p, MOD_SND_FLY, SFX_CREAM_FLYING);
    }
    if ((p->identityBits.prevAnimState == PAS_AMY_SPIN_DASH) && (p->identityBits.animState != PAS_AMY_SPIN_DASH)) {
        PlayerSfx_Stop(p, SFX_AMY_SPINDASH_CHARGE);
    }
}


// TODO: const data order
const s16 kPlayerMpSinglePakSpawnPoints[4][2] = {
    { 0x14A, 0x351 },
    { 0x640, 0x411 },
    { 0x0F0, 0x261 },
    { 0x4B8, 0x141 },
};

void PlayerAnim_ScaleRunAnimSpeed(PlayerActor *p, SpriteInstanceHb2 *s)
{
    s32 speed;

    speed = p->qSpeedGround;
    speed = (speed >> 5) + (speed >> 6);
    speed = ABS(speed);
    if (speed >= 8) {
        if (speed > SPRITE_PLAYBACK_RATE(8)) {
            speed = SPRITE_PLAYBACK_RATE(8);
        }
    } else {
        speed = 8;
    }
    s->playbackRate = speed;
}

void Player_UpdateRingSpeedFactor(PlayerActor *p)
{
    u16 rings = gStageData.ringCount;

    if (p->teamAbilities & 1) {
        if (rings > 149) {
            p->identityBits.ringSpeedTier = RING_TIER_OVER_149;
        } else if (rings > 99) {
            p->identityBits.ringSpeedTier = RING_TIER_OVER_99;
        } else if (rings > 49) {
            p->identityBits.ringSpeedTier = RING_TIER_OVER_49;
        } else if (rings > 10) {
            p->identityBits.ringSpeedTier = RING_TIER_OVER_10;
        } else {
            p->identityBits.ringSpeedTier = RING_TIER_BASE;
        }
    } else {
        p->identityBits.ringSpeedTier = 0;
    }
}

void Player_UpdateSpeedLimits(PlayerActor *p)
{
    u8 ringSpeedFactor = p->identityBits.ringSpeedTier;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if ((p->identityBits.boostEngaged) && (p->teamAbilities & 1) && !(MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState)) {
            p->qTopSpeed = Q(10);
            p->qMaxSpeed = Q(12);
        } else if (p->moveState & MOVE_FLAG_SPINNING) {
            p->qTopSpeed = Q(10);
            p->qMaxSpeed = Q(12);
        } else {
            p->qTopSpeed = Q(7.5);
            p->qMaxSpeed = Q(9.5);
        }

        p->qAcceleration = kPlayerRingSpeedAccel[ringSpeedFactor][0];
        p->qBrakeDeceleration = kPlayerRingSpeedAccel[ringSpeedFactor][1];

        if (p->speedShoesFrames != 0) {
            p->qAcceleration *= 2;
            p->qBrakeDeceleration *= 2;
        } else if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) && (p->slowItemFrames != 0)) {
            p->qTopSpeed >>= 2;
            p->qMaxSpeed >>= 2;
            p->qAcceleration >>= 1;
            p->qBrakeDeceleration >>= 1;
        }
    } else {
        p->qTopSpeed = Q(7.5);
        p->qMaxSpeed = Q(9.5);
        p->qAcceleration = 0xC;
        p->qBrakeDeceleration = 0x40;
    }
    ModChar_ApplyPhysics(p);
    ModLoader_ApplySpeedPatch(p);
}

void Player_UpdateBoostMode(PlayerActor *p)
{
    if (p->teamAbilities & 1) {
        if (p->identityBits.boostEngaged) {
            if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
                p->boostGauge = kPlayerRingSpeedBoostThresholds[p->identityBits.ringSpeedTier];
                if (ABS(p->qSpeedGround) < Q(4.75)) {
                    PlayerBoost_Cancel(p);
                }
            }
        } else if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
            if (ABS(p->qSpeedGround) >= p->qTopSpeed) {
                s16 boostEffectCounter = p->boostGauge;
                s16 newCounter = kPlayerRingSpeedBoostThresholds[p->identityBits.ringSpeedTier];
                if (boostEffectCounter >= newCounter) {
                    PlayerBoost_Activate(p);

                    if (p->identityBits.inputSource == 1) {
                        gCameraState.qMaxScrollSpeedX = Q(4);
                        PlayerSfx_Start(p, SFX_CHAR_BOOST);
                    }
                }
            } else {
                p->boostGauge = 0;
            }
        } else {
        block_14:
            p->boostGauge = 0;
        }
    }
}

void PlayerAnim_UpdateRunSpeedTier(PlayerActor *p)
{
    s32 qSpeedGround = ABS(p->qSpeedGround);

    if (qSpeedGround <= Q(1.25)) {
        p->identityBits.stateStep = 0;
    } else if (qSpeedGround <= Q(2.5)) {
        p->identityBits.stateStep = 1;
    } else if (qSpeedGround <= Q(4)) {
        p->identityBits.stateStep = 2;
    } else if ((qSpeedGround <= Q(7)) || (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED)) {
        p->identityBits.stateStep = 3;
    } else if (qSpeedGround <= Q(9)) {
        p->identityBits.stateStep = 4;
    } else {
        p->identityBits.stateStep = 5;
    }
}

void Player_TakeDamage(PlayerActor *p)
{
    u16 rings;

    if (!(gStageData.stageState == STAGE_STATE_FINISHED || gStageData.stageState == STAGE_STATE_RESULTS) && ((p->hurtGraceFrames <= 0)) && (p->starPowerFrames <= 0)) {
        if (!ModEvent_PlayerHurt(p)) {
            return; /* a mod cancelled the hit */
        }
        if (p->moveState & MOVE_FLAG_GRINDING) {
            p->layer = PLAYER_LAYER_ID_BACK;
            PlayerSfx_Stop(p, SFX_GRINDING);
            p->moveState &= ~MOVE_FLAG_GRINDING;
        }

        p->qLookShiftY = 0;

        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            PlayerBoost_Cancel(p);

            if ((p->identityBits.inputSource != 2) && (gStageData.act != ACT_SLOT_SPECIAL_AREA && gStageData.act != ACT_SLOT_WORLD_MAP)
                && (gStageData.act != ACT_SLOT_BONUS_CAPSULE) && (gStageData.act != ACT_SLOT_BONUS_ENEMIES)) {
                if (0x30 & p->shieldFlags) {
                    p->shieldFlags &= 0xCF;
                } else if (gStageData.ringCount == 0) {
                    Player_EnterStateNow(p, "shared.death");
                    return;
                } else if (p->identityBits.inputSource == 1) {
                    rings = gStageData.ringCount;
                    gStageData.ringCount = 0;
                    RingBurst_ScatterFromPlayer(p, rings);
                    ModEvent_RingLoss(p, rings);
                    if ((PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) && (p->identityBits.inputSource == 1)) {
                        MpSync_QueueRingScatterEvent(rings, gStageData.ringCount);
                    }
                }
            }
        }

        p->moveState &= ~MOVE_FLAG_ON_ENTITY;
        p->touchedSprite = NULL;
        ModPlayerState_Enter(p, "shared.hurt_knockback");
        p->hurtGraceFrames = 120;
    }
}

void Player_TickStatusTimers(PlayerActor *p)
{
    if (gStageData.stageState == STAGE_STATE_PLAYING) {
        if (p->identityBits.animState != PAS_HURT) {
            if (p->hurtGraceFrames > 0) {
                p->hurtGraceFrames--;
            }
        }

        if (p->starPowerFrames > 0) {
            if (--p->starPowerFrames == 0) {
                p->shieldFlags &= 0xBF;
            }
        }

        if (p->speedShoesFrames > 0) {
            p->speedShoesFrames--;
        }

        if (p->slowItemFrames > 0) {
            p->slowItemFrames--;
        }

        if (p->timerConfusion > 0) {
            p->timerConfusion--;
        }

        if (p->timerInvisibility > 0) {
            p->timerInvisibility--;
        }
    }
}

void Player_UpdateDrowning(PlayerActor *p)
{
    u8 unusedCount;

    if (p->identityBits.inputSource == 1) {
        bool32 shouldDrown = FALSE;
        // asm("mov r5, #0" : "=r"(var_r5));

        if ((gStageData.stageState == STAGE_STATE_PLAYING) && !(p->teamAbilities & 0x40000) && !(p->moveState & MOVE_FLAG_DEAD)) {
            if ((p->airTickTimer == 0) || (--p->airTickTimer == 0)) {
                if (p->airLeft == 0) {
                    shouldDrown = TRUE;
                    goto yeet;
                } else {
                    p->airLeft -= 1;
                    p->airTickTimer = 120;
                    PlayerFx_SpawnDrownCountdown(p, p->airLeft);
                }
            }

            if (shouldDrown) {
            yeet:
                asm("" ::"r"(shouldDrown));
                PlayerSfx_Start(p, SFX_DROWNING_WARNING);
                PlayerDeath_EnterDying(p);
            }
        }
    }
}

void Player_GroundSpeedToVelocity(PlayerActor *p)
{
    u8 *pGroundAngle;
    u8 groundAngle;
    s32 unusedMaxSpeed;
    u8 unusedAngle;
    s32 *pMaxGroundSpeed = &p->qMaxSpeed;
    s32 qSpeed;

    if (p->qSpeedGround > (s16)p->qMaxSpeed) {
        p->qSpeedGround = +p->qMaxSpeed;
    } else if (p->qSpeedGround < -(s16)p->qMaxSpeed) {
        p->qSpeedGround = -p->qMaxSpeed;
    }

    qSpeed = p->qSpeedGround;
    pGroundAngle = &p->rotation;

    p->qSpeedAirX = FIXED_MUL_8(COS_AS_Q8((groundAngle = *pGroundAngle) * 4), qSpeed);

    if (!(p->moveState & MOVE_FLAG_IN_AIR)) {
        p->qSpeedAirY = 0;
    }

    p->qSpeedAirY += FIXED_MUL_8(SIN_AS_Q8(groundAngle * 4), qSpeed);
}

s16 Player_TryJump(PlayerActor *p)
{
    u32 abilityFlags;
    u8 rampContact;
    u8 groundAngle;
    void (*callback)(PlayerActor *);

    groundAngle = p->rotation;
    if (p->newKeys & gStageData.padLayout.keyJump) {
        rampContact = Ramp_GetRideDirection(p);
        if (rampContact != 2) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                groundAngle = ((u32)(0 - ((groundAngle + 0x40) << 0x18)) >> 0x18);
                groundAngle = groundAngle - 0x40;
            }
            if (Player_ProbeTerrainTowardAngle((u8)(groundAngle + 0x80), p) > 3) {
                if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
                        if (rampContact != 0) {
                            p->qWorldY -= Q(2);
                        }
                        ModPlayerState_Enter(p, "tag.hold_jump");
                    } else {
                        abilityFlags = p->teamAbilities;
                        if (0x40 & abilityFlags) {
                            if (rampContact != 0) {
                                p->qWorldY -= Q(2);
                            }
                            ModPlayerState_Enter(p, "shared.jump");
                        } else if (((abilityFlags & 6) == 4) && (DPAD_DOWN & p->heldKeys)) {
                            ModPlayerState_Enter(p, "amy.leap");
                        } else {
                            if (rampContact != 0) {
                                p->qWorldY -= Q(2);
                            }
                            ModPlayerState_Enter(p, "shared.jump_no_spin");
                        }
                    }
                } else {
                    if (rampContact != 0) {
                        p->qWorldY -= Q(2);
                    }
                    ModPlayerState_Enter(p, "shared.jump");
                }

                if (MOVE_FLAG_ON_ENTITY & p->moveState) {
                    p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                    p->touchedSprite = NULL;
                }
                return TRUE;
            }
        }
    }

    return FALSE;
}

void Player_ApplyAirSteering(PlayerActor *p)
{
    s32 forMatching;
    s32 airAccel;
    s32 topSpeed;
    s16 qSpeed;


    ModChar_ApplyAirAccel(p, &forMatching);
    airAccel = forMatching;

    topSpeed = p->qTopSpeed;
    if (p->identityBits.animState != PAS_HURT) {
        if (!(MOVE_FLAG_NO_AIR_CONTROL & p->moveState)) {
            qSpeed = p->qSpeedAirX;
            if (DPAD_LEFT & p->heldKeys) {
                if (!(MOVE_FLAG_AIR_TURN_LOCKED & p->moveState)) {
                    p->moveState |= MOVE_FLAG_FACING_LEFT;
                }

                qSpeed -= airAccel;
                if (qSpeed < -topSpeed) {
                    qSpeed += airAccel;
                    if (qSpeed > -topSpeed) {
                        qSpeed = -topSpeed;
                    }
                }
            } else if (DPAD_RIGHT & p->heldKeys) {
                if (!(MOVE_FLAG_AIR_TURN_LOCKED & p->moveState)) {
                    p->moveState &= ~MOVE_FLAG_FACING_LEFT;
                }
                qSpeed += airAccel;
                if (qSpeed > topSpeed) {
                    qSpeed -= airAccel;
                    if (qSpeed < topSpeed) {
                        qSpeed = topSpeed;
                    }
                }
            }
            p->qSpeedAirX = (s16)qSpeed;
        }
    }
}

PlayerPhysEvent PlayerPhys_CollideAir(PlayerActor *p)
{
    s16 qSpeedX;
    s16 qSpeedY;
    u8 heading;

    qSpeedY = (u16)p->qSpeedAirY;
    heading = (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) ? 0x80 : 0;
    qSpeedX = p->qSpeedAirX;
    if ((qSpeedX != 0) || (qSpeedY != 0)) {
        heading = ArcTan2(qSpeedX, (s16)qSpeedY) >> 0x8;
    }
    heading = ((heading - 0x20) & ~0x3F);
    switch (heading >> 6) {
        case 0:
            return PlayerPhys_AirDown(p);
        case 2:
            return PlayerPhys_AirUp(p);
        case 1:
            return PlayerPhys_AirLeft(p);
        case 3:
            return PlayerPhys_AirRight(p);
    }
    return PLAYER_PHYS_EV_NONE;
}

void Player_AirCollideTerrain(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_CollideAir(p)); }

bool16 Player_TryCrouchOrRoll(PlayerActor *p)
{
    if ((DPAD_ANY & p->heldKeys) == DPAD_DOWN) {
        if ((p->qSpeedGround == 0) && !((p->rotation + 0x20) & 0xC0) && !(p->moveState & (MOVE_FLAG_GRINDING | MOVE_FLAGS_JUMPING))) {
            ModPlayerState_Enter(p, "shared.crouch");
            return TRUE;
        }

        if (p->qSpeedGround <= -Q(0.5) || p->qSpeedGround >= +Q(0.5)) {
            if (!((MOVE_FLAG_GRINDING | MOVE_FLAGS_JUMPING) & p->moveState) && ((p->teamAbilities & 6) == 2)
                && !(p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED)) {
                ModPlayerState_Enter(p, "shared.spin_roll");
                Player_PlayEvent(p, MOD_SND_SPIN, SFX_SPIN_ATTACK);

                return TRUE;
            }
        }
    }

    return FALSE;
}


s16 PlayerTag_HandleChargeInput(PlayerActor *p)
{
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        return FALSE;
    }
    if (gStageData.mapId == 1) {
        return FALSE;
    }
    if (gStageData.mapId == 11) {
        return FALSE;
    }

    if (p->heldKeys & gStageData.padLayout.keyTrick) {
        if (MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState) {
            return TRUE;
        }

        if (p->tagInputElapsed < TAG_ACTION_INPUT_WINDOW) {
            p->tagInputElapsed++;
        } else {
            if (!(p->moveState & MOVE_FLAG_TAG_ACTION_CHARGING)) {
                Player_PlayEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
            }
            p->moveState |= MOVE_FLAG_TAG_ACTION_CHARGING;

            if (p->tagChargeElapsed == TAG_ACTION_CHARGE_DURATION) {
                PlayerBoost_Cancel(p);
                ModTagEffect_Advance(p);

                if ((p->moveState & (MOVE_FLAG_ON_ENTITY | MOVE_FLAG_IN_AIR)) == MOVE_FLAG_IN_AIR) {
                    ModPlayerState_Enter(p, "tag.jump_hold");
                } else {
                    ModPlayerState_Enter(p, "tag.hold_walk");
                }

                Player_StopEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
                Player_PlayEvent(p, MOD_SND_TAG_CHARGED, SFX_TAG_ACTION_CHARGED);
                p->moveState &= ~(MOVE_FLAG_TAG_ACTION_CHARGING | MOVE_FLAG_NO_AIR_CONTROL | MOVE_FLAG_SPINNING);
                p->moveState |= MOVE_FLAG_TAG_ACTION_CHARGED;
                p->tagChargeElapsed = 0;
                return TRUE;
            }
        }
    } else {
        if ((p->teamAbilities & 0x800000) && (p->identityBits.launchedIntoAir) && (p->tagInputElapsed != 0)
            && (p->tagInputElapsed < TAG_ACTION_INPUT_WINDOW)) {
            p->identityBits.launchedIntoAir = 0;
            p->tagInputElapsed = 0;
            Player_TryStartAirTrick(p);
        } else {
            p->tagInputElapsed = 0;

            if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
                PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
                Player_InvokeTagAction(p);
                partner->moveState &= ~(MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_TAG_SUMMONED);
                p->moveState &= ~(MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_TAG_SUMMONED);
                ModTagEffect_Clear(p);
                Player_StopEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
            } else {
                if (p->tagChargeElapsed != 0) {
                    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
                }
                ModTagEffect_Advance(p);
                p->moveState &= ~MOVE_FLAG_TAG_ACTION_CHARGING;
            }
            p->tagChargeElapsed = 0;
        }
    }

    return FALSE;
}

bool16 PlayerTag_CancelChargeOnSlope(PlayerActor *p)
{
    PlayerActor *partner;

    if ((p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) && ((p->rotation + 0x20) & 0xC0)) {
        switch ((u32)p->identityBits.animState) {
            case PAS_RUN:
            case PAS_TAG_ACTION_RUN:
                p->identityBits.animState = PAS_RUN;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case PAS_TAG_ACTION_BRAKE:
                p->identityBits.animState = PAS_BRAKE;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case PAS_IDLE:
            case PAS_TAG_ACTION_IDLE:
            case PAS_TAG_ACTION_TURN:
                p->identityBits.animState = PAS_IDLE;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case PAS_TAG_ACTION_JUMP:
                if (p->teamAbilities & 0x40) {
                    p->identityBits.animState = PAS_SPIN_JUMP_FAST;
                } else {
                    p->identityBits.animState = PAS_JUMP;
                }

                ModPlayerState_Enter(p, "shared.airborne_keep_anim");
                break;
        }
        partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
        partner->moveState &= ~(MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_TAG_SUMMONED);
        p->moveState &= ~(MOVE_FLAG_TAG_ACTION_CHARGED | MOVE_FLAG_TAG_SUMMONED);
    }

    return 0;
}

void Player_CollideGroundWalls(PlayerActor *p)
{
    s32 quadrant;
    s32 qWallDist;
    s32 qNewWorldX;
    s32 hitWall;
    s8 probeOffset;
    u8 probeAngle;
    s16 i;

    hitWall = 0;
    for (i = 0; i < 2; i++) {
        probeOffset = 0x40;
        if (p->qSpeedGround != 0) {
            if (p->qSpeedGround > 0) {
                probeOffset = 0xC0;
            }
        } else if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
            probeOffset = -0x40;
        }

        if (i != 0) {
            if (ABS(p->qSpeedGround) <= Q(3)) {
                probeOffset += 0x80;
            } else {
                continue;
            }
        }

        probeAngle = p->rotation;
        probeAngle += probeOffset;
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            probeAngle += 0x40;
            probeAngle = ((-(probeAngle << 0x18)) >> 0x18);
            probeAngle -= 0x40;
        }
        qWallDist = Q(Player_ProbeTerrainAtAngle(probeAngle, p));

        if (qWallDist <= 0) {
            hitWall = 1;
            quadrant = (s32)((probeAngle + 0x20) & 0xC0) >> 6;
            switch (quadrant) {
                case 0:
                    p->qWorldY += qWallDist;
                    p->rotation = (u8)quadrant;
                    if (i == 0) {
                        p->qSpeedAirY = 0;
                        p->qSpeedGround = 0;
                    }
                    break;
                case 1:
                    qNewWorldX = p->qWorldX - qWallDist;
                    goto block_28;
                case 2:
                    p->qWorldY -= qWallDist;
                    p->rotation = 0;
                    if (i == 0) {
                        p->qSpeedAirY = 0;
                        p->qSpeedAirX = 0;
                        p->qSpeedGround = 0;
                    }
                    p->moveState |= MOVE_FLAG_IN_AIR;
                    break;
                case 3:
                    qNewWorldX = p->qWorldX + qWallDist;
                block_28:
                    p->qWorldX = qNewWorldX;
                    if (i == 0) {
                        if (!(MOVE_FLAG_TAG_ACTION_CHARGED & p->moveState)) {
                            p->moveState |= MOVE_FLAG_PUSHING;
                        }
                        p->qSpeedAirX = 0;
                        p->qSpeedGround = 0;
                    }
                    break;
            }
        }
    }

    if (hitWall != 0) {
        p->reserved99 = 0;
        p->reserved9A = 0;
    }
}

void Player_GrindBounceOffWall(PlayerActor *p)
{
    u8 savedSensorAngles[2];
    s32 quadrant;
    s32 qWallDist;
    s32 unusedValue;
    s32 probeOffset;
    struct _anonymous *unusedStrc;
    u8 probeAngle;
    u8 *unusedPtrA;
    u8 *unusedPtrB;
    s32 qSpeedGround;
    s32 qSpeedX;
    s32 qSpeedY;

    probeOffset = 0x40;
    if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
        probeOffset = 0xC0;
    }
    probeAngle = p->rotation + probeOffset;
    savedSensorAngles[0] = p->identityBits.sensorRotationA;
    savedSensorAngles[1] = p->identityBits.sensorRotationB;
    qWallDist = Q(Player_ProbeTerrainAtAngle(probeAngle, p));
    p->identityBits.sensorRotationA = savedSensorAngles[0];
    p->identityBits.sensorRotationB = savedSensorAngles[1];
    if (qWallDist <= 0) {
        quadrant = (s32)((probeAngle + 0x20) & 0xC0) >> 6;
        switch (quadrant) {
            case 0:
                p->qWorldY += qWallDist;
                qSpeedY = p->qSpeedAirY;
                p->qSpeedAirY = -qSpeedY;
                break;
            case 1:
                p->qWorldX -= qWallDist;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
            case 2:
                p->qWorldY -= qWallDist;
                qSpeedY = p->qSpeedAirY;
                p->qSpeedAirY = -qSpeedY;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
            case 3:
                p->qWorldX += qWallDist;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
        }
        qSpeedGround = p->qSpeedGround;
        p->qSpeedGround = -qSpeedGround;
        p->reserved99 = 0;
        p->reserved9A = 0;
    }
}

s16 Player_EnforceStageBounds(PlayerActor *p)
{
    s16 result;
    s32 qWorldX;
    s32 qWorldY;
    s32 camUnk10, camUnk14;
    s32 prevX, prevY;
    s32 leftBound;
    struct CameraState *cam = &gCameraState;

    qWorldX = p->qWorldX;
    qWorldY = p->qWorldY;
    result = 0;

    if (p->moveState & MOVE_FLAG_DEAD) {
        return TRUE;
    }

    if ((Player_HasFallenIntoPit(p) << 0x10) != 0) {
        p->moveState |= MOVE_FLAG_DEAD;
        if (p->moveState & MOVE_FLAG_UNDERWATER) {
            p->qSpeedAirY = -0x2A0;
        } else {
            p->qSpeedAirY = -0x4E0;
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            qWorldY = Q(cam->limitTop);
        } else {
            qWorldY = Q(cam->limitBottom) - 1;
        }
        Player_EnterStateNow(p, "shared.death");
        result = 1;
    }

    camUnk10 = cam->limitTop;
    camUnk14 = cam->limitBottom;
    prevX = qWorldX;
    prevY = qWorldY;

    leftBound = (gCameraPlayerMinX > cam->limitLeft) ? gCameraPlayerMinX : cam->limitLeft;
    qWorldX = CLAMP_TO_S32(qWorldX, Q(leftBound + 12), Q(cam->maxX) - Q(11) - 1);
    qWorldY = CLAMP_TO_S32(qWorldY, Q(camUnk10), Q(camUnk14) - 1);

    if (qWorldX != prevX) {
        p->qSpeedAirX = 0;
        p->qSpeedGround = 0;
    }
    if (qWorldY != prevY) {
        p->qSpeedAirY = 0;
        p->qSpeedGround = 0;
    }
    p->qWorldX = qWorldX;
    p->qWorldY = qWorldY;

    return result;
}

void Player_ApplySlopeGravity(PlayerActor *p)
{
    s32 sinValue;
    s32 shiftedAngle;
    s32 qSpeed;


    shiftedAngle = (p->rotation + 0x60) & 0xFF;
    if (shiftedAngle < (u8)-0x40) {
        if (!(p->moveState & MOVE_FLAG_SPINNING)) {
            qSpeed = (SIN_AS_Q8(p->rotation * 4) * 3) >> 5;
            qSpeed = ModChar_ScaleSlopeFactor(p, qSpeed);
            if (p->qSpeedGround != 0) {
                p->qSpeedGround += qSpeed;
            }
        } else {
            if (p->qSpeedGround != 0) {
                sinValue = SIN_AS_Q8(p->rotation * 4) * 60;
                qSpeed = I(sinValue);

                if (p->qSpeedGround > 0) {
                    if (qSpeed <= 0) {
                        qSpeed = I(sinValue) >> 2;
                    }
                } else if (qSpeed >= 0) {
                    qSpeed = I(sinValue) >> 2;
                }

                qSpeed = ModChar_ScaleSlopeFactor(p, qSpeed);
                p->qSpeedGround += qSpeed;
            }
        }
    }
}

void Player_ApplyGrindSlopeAndInput(PlayerActor *p)
{
    p->qSpeedGround += ((SIN_AS_Q8(p->rotation * 4) * 5) >> 5);

    if (DPAD_LEFT & p->heldKeys) {
        if (p->qSpeedGround < 0 || p->qSpeedGround > Q(1)) {
            p->qSpeedGround -= Q(8. / 256.);
        }
    } else if (DPAD_RIGHT & p->heldKeys) {
        if ((p->qSpeedGround + Q(1)) < Q(0) || (p->qSpeedGround + Q(1)) > Q(1)) {
            p->qSpeedGround += Q(8. / 256.);
        }
    }
}

void Player_CheckLedgeBalance(PlayerActor *p)
{
    u8 leftFloorAngle, rightFloorAngle;
    s16 unusedValue;
    s32 worldX;
    s32 worldY;
    s32 rightFloorDist;
    s32 leftFloorDist;
    s8 *unusedPtrA;
    s8 *unusedPtrB;
    s8 *unusedPtrC;
    u8 worldX_2;
    u8 unusedByte;
    u8 *unusedPtrD;
    u8 *unusedPtrE;
    void (*unusedCallback)(PlayerActor *);

    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        return;
    }

    if (ABS(p->qSpeedGround) >= Q(0.5)) {
        return;
    }

    if (Terrain_ScanSurfaceDistance(worldY + p->spriteOffsetY, worldX, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY) < 9) {
        return;
    }
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        {
            s32 y = worldY - p->spriteOffsetY;
            s32 v = worldX - 2;
            leftFloorDist = Terrain_ScanSurfaceDistance(y, v - p->spriteOffsetX, p->layer, -8, &leftFloorAngle, Terrain_ProbeTileAngleAlongY);
        }
        {
            s32 y = worldY - p->spriteOffsetY;
            s32 v = worldX + 2;
            rightFloorDist = Terrain_ScanSurfaceDistance(y, v + p->spriteOffsetX, p->layer, -8, &rightFloorAngle, Terrain_ProbeTileAngleAlongY);
        }
    } else {
        {
            s32 y = worldY + p->spriteOffsetY;
            s32 v = worldX - 2;
            leftFloorDist = Terrain_ScanSurfaceDistance(y, v - p->spriteOffsetX, p->layer, 8, &leftFloorAngle, Terrain_ProbeTileAngleAlongY);
        }
        {
            s32 y = worldY + p->spriteOffsetY;
            s32 v = worldX + 2;
            rightFloorDist = Terrain_ScanSurfaceDistance(y, v + p->spriteOffsetX, p->layer, 8, &rightFloorAngle, Terrain_ProbeTileAngleAlongY);
        }
    }
    if ((leftFloorDist > 8) && (rightFloorDist == 0) && ((rightFloorAngle == 0xFF) || (rightFloorAngle == 1) || (rightFloorAngle == 0x7F) || (rightFloorAngle == 0x81))) {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            ModPlayerState_Enter(p, "shared.edge_balance_forward");
        } else {
            ModPlayerState_Enter(p, "shared.edge_balance_backward");
        }
    } else if ((leftFloorDist == 0) && (rightFloorDist > 8) && ((leftFloorAngle == 0xFF) || (leftFloorAngle == 1) || (leftFloorAngle == 0x7F) || (leftFloorAngle == 0x81))) {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            ModPlayerState_Enter(p, "shared.edge_balance_backward");
        } else {
            ModPlayerState_Enter(p, "shared.edge_balance_forward");
        }
    }
}

void Player_UpdateWaterContact(PlayerActor *p)
{
    u16 waterSurfaceY;
    s32 crossedSurface;
    s8 *unusedPtr;
    u32 unusedFlagsA;
    u32 unusedFlagsB;

    crossedSurface = 0;
    if ((Water_ContainsPoint(I(p->qWorldX), I(p->qWorldY), (s16 *)&waterSurfaceY) << 0x10) != 0) {
        if (!(p->moveState & MOVE_FLAG_UNDERWATER)) {
            crossedSurface = 1;
            p->qSpeedAirX >>= 2;
            p->qSpeedAirY >>= 2;
        }
        p->moveState |= MOVE_FLAG_UNDERWATER;
    } else {
        if (MOVE_FLAG_UNDERWATER & p->moveState) {
            crossedSurface = 1;
        }
        p->moveState &= ~MOVE_FLAG_UNDERWATER;
        p->airLeft = 0xE;
        p->airTickTimer = 0x78;
    }
    if ((crossedSurface != 0) && (gStageData.stageState == STAGE_STATE_PLAYING) && !(p->moveState & MOVE_FLAG_DEAD)) {
        PlayerFx_SpawnWaterSplash(p, waterSurfaceY);
        PlayerSfx_Start(p, SFX_WATER_SPLASH);
    }
    Player_UpdateDrowning(p);
}

s32 Player_UpdateSurfaceFloat(PlayerActor *p)
{
    s16 waterSurfaceY;
    s32 unusedValue;
    s32 inputResult;
    u16 unusedSpeedA;
    u16 zeroSpeed;
    u16 unusedSpeedB;
    u32 unusedFlagsA;
    u32 unusedFlagsB;

    inputResult = 0;
    Water_ContainsPoint(I(p->qWorldX), I(p->qWorldY) + p->spriteOffsetY, &waterSurfaceY);
    if ((p->qWorldY > Q(waterSurfaceY)) || (p->qSpeedAirY > 0)) {
        p->qSpeedAirY -= Q(16. / 256.);
    } else {
        p->qWorldY = Q(waterSurfaceY);
        p->qSpeedAirY = 0;
    }

    if (DPAD_RIGHT & p->heldKeys) {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
            zeroSpeed = 0;
            p->qSpeedAirX = zeroSpeed;
            inputResult = 3;
        } else if (p->qSpeedAirX < +Q(1)) {
            p->qSpeedAirX += 8;
            inputResult = 1;
        } else {
            inputResult = 1;
        }
    } else if (DPAD_LEFT & p->heldKeys) {
        if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
            p->qSpeedAirX = 0;
            inputResult = 3;
        } else {
            if (p->qSpeedAirX > -Q(1)) {
                p->qSpeedAirX -= Q(8. / 256.);
            }

            inputResult = 1;
        }
    } else if (DPAD_UP & p->heldKeys) {
        p->qSpeedAirX >>= 1;
        if (p->qSpeedAirY != 0) {
            p->qSpeedAirY -= Q(32. / 256.);
        }
        inputResult = 2;
    } else if (DPAD_DOWN & p->heldKeys) {
        inputResult = 4;
    } else {
        p->qSpeedAirX >>= 1;
    }

    Player_AirCollideTerrain(p);
    p->moveState &= ~MOVE_FLAG_PUSHING;
    return inputResult;
}

bool32 Player_TryGroundAttack(PlayerActor *p)
{
    const char *mv;

    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        return 0;
    }
    /* original: (s32)((p->rotation + 0x40) << 0x18) <= 0, i.e. no ground attack on walls/ceilings */
    if ((s8)(p->rotation + 0x40) <= 0) {
        return 0;
    }
    if (!(p->newKeys & gStageData.padLayout.attack)) {
        return 0;
    }

    mv = ModChar_SelectGroundAttack(p);
    if (mv == NULL) {
        return 0;
    }
    PlayerTag_CancelChargeBeforeAction(p);
    if (!ModPlayerState_Enter(p, mv)) {
        return 0;
    }
    if (strcmp(mv, "shared.cheese_lent_ground") == 0) {
        Cheese_RequestAction(0xD, p);
    }
    return 1;
}

void PlayerMp_CollideWithPlayers(PlayerActor *p)
{
    s16 dx;
    s16 dy;
    s16 i;
    s32 param2;

    PlayerActor *partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
    if ((p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 5)) {
        return;
    }
    if (gStageData.stageState != STAGE_STATE_PLAYING) {
        return;
    }
    if (p->hurtGraceFrames != 0) {
        return;
    }
    if (p->moveState & MOVE_FLAG_TAG_SUMMONED) {
        return;
    }

    for (i = 0; i < 4; i++) {
        PlayerActor *playerLoop = &gPlayers[i];
        if (playerLoop == p) {
            continue;
        }

        if (playerLoop->identityBits.inputSource == 5) {
            continue;
        }
        if (playerLoop->identityBits.inputSource == 2) {
            continue;
        }

        if (MOVE_FLAG_TAG_SUMMONED & playerLoop->moveState) {
            continue;
        }
        if (p->moveState & MOVE_FLAG_NO_PLAYER_BUMP) {
            continue;
        }
        if (playerLoop->moveState & MOVE_FLAG_NO_PLAYER_BUMP) {
            continue;
        }
        dx = I(p->qWorldX - playerLoop->qWorldX);
        dy = I(p->qWorldY - playerLoop->qWorldY);
        if (ABS(dx) > 0x40) {
            continue;
        }
        if (ABS(dy) > 0x40) {
            continue;
        }
        if ((param2 = Player_CalcPlayerContact(playerLoop, 1, p, 1))) {
            if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                PlayerMp_BounceOffPlayer(p, param2);
                break;
            } else if (p->identityBits.animState != PAS_SPIN_DASH) {
                if (playerLoop->identityBits.animState == PAS_SPIN_DASH) {
                    PlayerMp_BounceOffPlayer(p, param2);
                    playerLoop->hurtGraceFrames = 120;

                    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
                        if ((gStageData.vsRivalIndex == i) || (gStageData.vsRivalIndex == gStageData.playerIndex)) {
                            MpSync_QueueOpponentChoiceEvent(gStageData.playerIndex);
                            SinglePakChao_AttachToPlayer(p);
                        }
                    }
                    break;
                } else {
                    PlayerMp_BounceOffPlayer(p, param2);
                    break;
                }
            } else if (playerLoop->identityBits.animState != PAS_SPIN_DASH) {
                Player_TakeDamage(p);
                if ((gStageData.vsRivalIndex == i) || (gStageData.vsRivalIndex == gStageData.playerIndex)) {
                    MpSync_QueueOpponentChoiceEvent(i);
                    SinglePakChao_AttachToPlayer(playerLoop);
                }
                break;
            } else {
                PlayerMp_BounceOffPlayer(p, param2);
                break;
            }
        } else if ((param2 = Player_CalcPlayerContact(playerLoop, 1, p, 0))) {
            if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                if (playerLoop != partner) {
                    Player_TakeDamage(p);
                } else {
                    PlayerMp_BounceOffPlayer(p, param2);
                }
            } else {
                Player_TakeDamage(p);
                if ((gStageData.vsRivalIndex == i) || (gStageData.vsRivalIndex == gStageData.playerIndex)) {
                    MpSync_QueueOpponentChoiceEvent(i);
                    SinglePakChao_AttachToPlayer(playerLoop);
                }
            }

            break;
        } else if ((param2 = Player_CalcPlayerContact(playerLoop, 0, p, 1))) {
            PlayerMp_BounceOffPlayer(p, param2);
            playerLoop->hurtGraceFrames = 120;
            if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
                if ((gStageData.vsRivalIndex == i) || (gStageData.vsRivalIndex == gStageData.playerIndex)) {
                    MpSync_QueueOpponentChoiceEvent(gStageData.playerIndex);
                    SinglePakChao_AttachToPlayer(p);
                }
            }

            break;
        } else if ((param2 = Player_CalcPlayerContact(playerLoop, 0, p, 0))) {
            PlayerMp_BounceOffPlayer(p, param2);
            break;
        }
    }
}

void PlayerMp_BounceOffPlayer(PlayerActor *p, u32 hitFlags)
{
    s16 *unusedInvulnPtr;

    unusedInvulnPtr = &p->hurtGraceFrames;
    p->hurtGraceFrames = 4;
    if (0xC0000 & hitFlags) {
        s16 kbX = ModChar_KnockbackX(p->identityBits.character);
        if (0x40000 & hitFlags) {
            p->qSpeedAirX = +kbX;
        } else {
            p->qSpeedAirX = -kbX;
        }
    }
    if (!(0x20000 & hitFlags)) {
        p->qSpeedAirY = -ModChar_KnockbackY(p->identityBits.character);
    } else {
        p->qSpeedAirY = 0;
    }
    if (p->moveState & MOVE_FLAG_GRINDING) {
        p->layer = 1;
        PlayerSfx_Stop(p, SFX_GRINDING);
        p->moveState &= ~MOVE_FLAG_GRINDING;
    }

    if (ModChar_LandResets(p, p->identityBits.animState)) {
        p->identityBits.animState = PAS_FALL;
    } else if (p->identityBits.animState == PAS_POLE_SLIDE) {
        p->identityBits.animState = PAS_FALL;
    }
done:
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
}

s32 PlayerMp_IsInFreeState(PlayerActor *p)
{
    s16 i;

    if ((ACTIVE_PLAY_MODE != GAME_MODE_MP_MULTI_PACK) || (gStageData.stageState != STAGE_STATE_PLAYING)
        || (p->moveState & (MOVE_FLAG_MP_NOT_READY | MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT))
        || (gCameraState.maxX != kCameraMapLimits[gStageData.mapId][0])
        || (gCameraState.limitBottom != kCameraMapLimits[gStageData.mapId][1])) {
        return FALSE;
    } else {
        PlayerStateFn callbacks[] = { Player_EnterGoalReached,
                                       PlayerState_GoalAutoWalk,
                                       Player_EnterGoalReachedRemote,
                                       PlayerState_GoalCoast,
                                       Player_EnterGoalVictoryPose,
                                       PlayerState_GoalVictoryPose,
                                       Player_EnterGoalRunOffRight,
                                       PlayerState_GoalRunOffRight,
                                       PlayerGimmick_GrabLiftHandle,
                                       PlayerState_Halted,
                                       Player_StartDeathWithLeader,
                                       PlayerGimmick_EnterWaterCannon,
                                       PlayerGimmick_StateWaterCannonLoad,
                                       PlayerGimmick_EnterSuctionDashUp,
                                       PlayerGimmick_EnterSuctionDashDown,
                                       PlayerGimmick_EnterSuctionDashLeft,
                                       PlayerGimmick_EnterSuctionDashRight,
                                       PlayerGimmick_InitSuctionIntake,
                                       PlayerGimmick_StateSuctionDashAlign,
                                       PlayerGimmick_StateSuctionTravel,
                                       PlayerGimmick_EnterSuctionShotUp,
                                       PlayerGimmick_EnterSuctionShotDown,
                                       PlayerGimmick_EnterSuctionShotLeft,
                                       PlayerGimmick_EnterSuctionShotRight,
                                       PlayerGimmick_StateSuctionExitApproach,
                                       PlayerGimmick_StateSuctionShotFly,
                                       PlayerGimmick_EnterOmochaoPickUp,
                                       PlayerGimmick_EnterOmochaoSitDown,
                                       PlayerGimmick_StateOmochaoHold,
                                       PlayerGimmick_EnterMazeAimVertical,
                                       PlayerGimmick_EnterMazeAimHorizontal,
                                       PlayerGimmick_StateMazeEntryVertical,
                                       PlayerGimmick_StateMazeAimHorizontal,
                                       PlayerGimmick_EnterMazeCorner,
                                       PlayerGimmick_StateMazeCornerTurn,
                                       PlayerGimmick_StateMazeTravel,
                                       PlayerGimmick_EnterMazeExit,
                                       PlayerGimmick_StateMazeExitApproach,
                                       PlayerGimmick_StateMazeExitPop,
                                       PlayerIceLauncher_EnterLaunch,
                                       PlayerGimmick_StateIceLauncherLoad,
                                       PlayerGimmick_StateIceLauncherFlight,
                                       PlayerIceLauncher_ResolveLanding,
                                       PlayerGimmick_StateRideUfoPlatform,
                                       PlayerGimmick_StateBouncyBarHold,
                                       PlayerGimmick_StateIceSlide,
                                       PlayerGimmick_EnterPandaCart,
                                       PlayerGimmick_StatePandaCart,
                                       PlayerGimmick_EnterMinecart,
                                       PlayerGimmick_StateMinecart,
                                       NULL };

        if (ModPlayerState_IsActive(p, "shared.death") || ModPlayerState_IsActive(p, "shared.death_update")
            || ModPlayerState_IsActive(p, "shared.partner_death_update")) {
            return FALSE;
        }
        for (i = 0; callbacks[i] != NULL; i++) {
            if (p->stateFn == callbacks[i]) {
                return FALSE;
            }
        }
    }

    return TRUE;
}

bool32 Player_TryAirAttack(PlayerActor *p)
{
    if (p->newKeys & gStageData.padLayout.attack) {
        const char *mv = ModChar_SelectAirAttack(p);
        if (mv == NULL) {
            return 0;
        }
        PlayerTag_CancelChargeBeforeAction(p);
        if (!ModPlayerState_Enter(p, mv)) {
            return 0;
        }
        if (strcmp(mv, "shared.cheese_lent_air") == 0) {
            Cheese_RequestAction(0xD, p);
        }
        return 1;
    }

    return 0;
}

bool32 Player_TryAirJumpAbility(PlayerActor *p)
{
    const char *mv;

    if (!(p->newKeys & gStageData.padLayout.keyJump)) {
        return 0;
    }
    mv = ModChar_SelectAirJump(p);
    if (mv == NULL) {
        /* Cream, Knuckles and Amy drop a tag-action charge on any air jump press,
         * even when their current variant has no air action */
        if (ModChar_JumpAirCancelsTagCharge(p)) {
            PlayerTag_CancelChargeBeforeAction(p);
        }
        return 0;
    }
    PlayerTag_CancelChargeBeforeAction(p);
    if (!ModPlayerState_Enter(p, mv)) {
        return 0;
    }
    return 1;
}

void Player_InhaleAirBubble(PlayerActor *p)
{
    PlayerState_AssignHandler(p, PlayerGimmick_StartBreathingAirBubble);
    PlayerSfx_Start(p, SFX_AIR_BUBBLE_BREATH);
    p->airLeft = 14;
    p->airTickTimer = 120;
}

void Player_MoveByVelocity(PlayerActor *p)
{
    p->qWorldX += p->qSpeedAirX;

    if ((p->moveState ^ p->moveStateSnapshot) & MOVE_FLAG_GRAVITY_FLIPPED) {
        p->qSpeedAirY = -p->qSpeedAirY;
    }

    // TODO/BUG(Jace):
    // From what I understand, this check only properly works
    // if p->qSpeedAirY is positive, because the check was not done on an absolute value.
    p->qSpeedAirY = MIN(p->qSpeedAirY, Q(15));

    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        p->qWorldY -= p->qSpeedAirY;
    } else {
        p->qWorldY += p->qSpeedAirY;
    }
}

bool16 Player_TryCrouchJumpMove(PlayerActor *p)
{
    if ((p->identityBits.animState != PAS_LOOK_DOWN) || !(p->newKeys & gStageData.padLayout.keyJump)) {
        return FALSE;
    }

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        switch (p->teamAbilities & 6) {
            case 2:
                ModPlayerState_Enter(p, "shared.spin_dash_charge");
                break;
            case 4:
                ModPlayerState_Enter(p, "amy.leap");
                break;
            case 6:
                ModPlayerState_Enter(p, "amy.spin_dash_charge");
                break;
            default:
                return FALSE;
        }
    } else {
        ModPlayerState_Enter(p, "shared.spin_dash_charge");
    }

    return TRUE;
}

void Player_SlipOnSteepSlope(PlayerActor *p)
{
    if (p->controlLockTimer != 0) {
        p->controlLockTimer--;
    } else if ((p->rotation + 0x20) & 0xC0) {
        if (ABS(p->qSpeedGround) < Q(1.875)) {
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
            p->controlLockTimer = 30;
        }
    }
}

void Player_ApplyGravity(PlayerActor *p)
{
    ModChar_ApplyGravity(p);
}

static PlayerPhysEvent PlayerPhys_Air0x80000(PlayerActor *arg0)
{
    PlayerPhysEvent ev1, ev2;
    if (arg0->qSpeedAirY >= 0) {
        ev1 = PlayerPhys_LandFloor(arg0);
        ev2 = PlayerPhys_LandCeiling(arg0);
    } else {
        ev1 = PlayerPhys_LandCeiling(arg0);
        ev2 = PlayerPhys_LandFloor(arg0);
    }

    if (!(MOVE_FLAG_IN_AIR & arg0->moveState)) {
        arg0->moveState = arg0->moveState & ((u32)~MOVE_FLAG_NO_WALL_COLLISION);
    }
    return (ev2 != PLAYER_PHYS_EV_NONE) ? ev2 : ev1;
}

void Player_AirCollideFloorAndCeiling(PlayerActor *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_Air0x80000(p)); }

void Player_LevelAirRotation(PlayerActor *p)
{
    s32 angle;

    angle = (s8)p->rotation;
    if (angle < 0) {
        angle += 2;
        if (angle > 0) {
            angle = 0;
        }
    } else if (angle > 0) {
        angle -= 2;
        if (angle < 0) {
            angle = 0;
        }
    }
    p->rotation = angle;
}

bool16 Player_TryLookUp(PlayerActor *p)
{
    if ((DPAD_ANY & p->heldKeys) == DPAD_UP) {
        if ((p->qSpeedGround == 0) && !((p->rotation + 0x20) & 0xC0) && !(p->moveState & (MOVE_FLAG_GRINDING | MOVE_FLAGS_JUMPING))) {
            ModPlayerState_Enter(p, "shared.look_up");
            return 1;
        }
    }
    return 0;
}

// TODO: Implementation of PlayerTag_CancelChargeBeforeAction() ?
//       Unlikely, because it's called a lot, instead of not getting called ever.
void PlayerTag_AbortCharge(PlayerActor *p)
{
    PlayerActor *partner;
    u32 curMoveState;

    partner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
    ModTagEffect_Advance(p);
    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SFX_TAG_ACTION_CHARGING);
    if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGING) {
        p->tagChargeElapsed = 0;
        p->moveState &= ~MOVE_FLAG_TAG_ACTION_CHARGING;
    }
    curMoveState = p->moveState;
    if (MOVE_FLAG_TAG_ACTION_CHARGED & curMoveState) {
        p->moveState = curMoveState & ~MOVE_FLAG_TAG_ACTION_CHARGED;
        partner->qWorldX = p->qWorldX;
        partner->qWorldY = p->qWorldY;
        partner->moveState &= ((u32)~MOVE_FLAG_TAG_SUMMONED);
    }
}

u32 Player_HasFallenIntoPit(PlayerActor *p)
{
    struct CameraState *cam = &gCameraState;
    s32 qWorldY = p->qWorldY;

    if ((p == &gPlayers[gStageData.playerIndex]) || (gStageData.stageState != STAGE_STATE_INTRO)) {
        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            if (qWorldY <= Q(cam->limitTop)) {
                return 1U;
            }
            return 0U;
        }
        if (qWorldY < (Q(cam->limitBottom) - 1)) {
            return 0U;
        }
        return 1U;
    }
    return 0U;
}

void Player_LandOnObjectIfStanding(PlayerActor *p)
{
    if (((MOVE_FLAG_ON_ENTITY | MOVE_FLAG_IN_AIR) & p->moveState) == MOVE_FLAG_ON_ENTITY) {
        Player_LandEvent(p); /* landed on an object, from an air state */
        if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) && (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED)) {
            ModPlayerState_Enter(p, "tag.hold_walk");
        } else {
            ModPlayerState_Enter(p, "shared.ground");
        }
        p->qSpeedGround = p->qSpeedAirX;
        p->rotation = 0;
    }
}

bool32 Player_TryAirAction(PlayerActor *p)
{
    s32 moveState;

    if ((ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) || (moveState = p->moveState, (p->moveState & MOVE_FLAG_ATTACK_ACTION))
        || (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) || (!Player_TryAirAttack(p) && !Player_TryAirJumpAbility(p))) {
        return 0;
    }
    return 1;
}

void PlayerFx_SpawnSpindashDust(PlayerActor *p)
{
    PlayerFxOwnedSpriteParam *strc;
    SpriteInstance *s;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxSpindashDust_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3100U, 0U, PlayerFxSpindashDust_OnDestroy));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
        s->frameFlags |= 0x400;
        s->frameFlags |= 0x1000;
    }
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        s->frameFlags |= 0x800;
    }
    s->animId = 0x533;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
}

void PlayerFx_SpawnBrakeDust(PlayerActor *p)
{
    s16 unusedValue;
    PlayerFxWorldSprite *strc;
    SpriteInstance *s;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxWorldSprite_Task, sizeof(PlayerFxWorldSprite), 0x3100U, 0U, PlayerFxBrakeDust_OnDestroy));
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->animId = 0x534;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->worldX = I(p->qWorldX);
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        strc->worldY = I(p->qWorldY) - p->spriteOffsetY;
    } else {
        strc->worldY = I(p->qWorldY) + p->spriteOffsetY;
    }
}

void PlayerFx_SpawnGrindSparks(PlayerActor *p)
{
    PlayerFxWorldSprite *strc;
    SpriteInstance *s;
    SpriteInstanceHb2 *s2;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxWorldSprite_Task, sizeof(PlayerFxWorldSprite), 0x3100U, 0U, PlayerFxGrindSparks_OnDestroy));
    s = &strc->s;
    s->frameFlags = p->bodyDraw->s.frameFlags & 0x3000;
    if (p->qSpeedGround > 0) {
        s->frameFlags |= 0x400;
    }
    s->animId = ANIMATION_GRINDING;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = p->bodyDraw->s.oamOrderBits + 0x40;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->worldX = I(p->qWorldX);
    strc->worldY = I(p->qWorldY) + p->spriteOffsetY;
}

void PlayerFx_SpawnGrindSparksAlt(PlayerActor *p)
{
    PlayerFxWorldSprite *strc;
    SpriteInstance *s;
    SpriteInstanceHb2 *s2;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxWorldSprite_Task, sizeof(PlayerFxWorldSprite), 0x3100U, 0U, PlayerFxGrindSparks_OnDestroy));
    s = &strc->s;
    s->frameFlags = p->bodyDraw->s.frameFlags & 0x3000;
    if (p->qSpeedGround > 0) {
        s->frameFlags |= 0x400;
    }
    s->animId = ANIMATION_GRIND_SPARKS_ALT;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = p->bodyDraw->s.oamOrderBits + 0x40;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->worldX = I(p->qWorldX);
    strc->worldY = I(p->qWorldY) + p->spriteOffsetY;
}

void PlayerFx_SpawnWaterSplash(PlayerActor *p, s16 newY)
{
    s16 unusedValue;
    PlayerFxWorldSprite *strc;
    SpriteInstance *s;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxWaterSplash_Task, sizeof(PlayerFxWorldSprite), 0x3100U, 0U, PlayerFxWaterSplash_OnDestroy));
    s = &strc->s;
    s->frameFlags = 0x0000;
    s->animId = 0x3CB;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;

    strc->worldX = I(p->qWorldX);
    strc->worldY = newY;
}

void PlayerFx_StartWaterRunSpray(PlayerActor *p)
{
    PlayerFxOwnedSpriteParam *strc;
    SpriteInstance *s;

    if (p->taskWaterRunFx == 0) {
        p->taskWaterRunFx = Tasks_Spawn(PlayerFxWaterRun_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3100U, 0U, PlayerFxWaterRun_OnDestroy);
        strc = TASK_PAYLOAD(p->taskWaterRunFx);
        strc->p = p;
        strc->effectParam = I(p->qWorldY);
        s = &strc->s;
        s->frameFlags = 0x1000;
        if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
            s->frameFlags |= 0x400;
            s->frameFlags |= 0x1000;
        }
        s->animId = ANIMATION_WATER_RUNNING_PARTICLES;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->variant = 0;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerFx_SpawnWarpRingBurst(PlayerActor *p)
{
    SpriteInstance *s;
    s16 unusedS16;
    s16 particle;
    s32 unusedS32A;
    s32 unusedS32B;
    u16 unusedU16;
    PlayerFxSparkleBurst *strc;
    u16 theta;
    void **unusedVramPtr;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxSparkleBurst_Task, sizeof(PlayerFxSparkleBurst), 0x3100U, 0U, PlayerFxSpindashDust_OnDestroy));
    strc->originWorldX = I(p->qWorldX);
    strc->originWorldY = I(p->qWorldY);
    s = &strc->sprLeadSparkle;
    s->frameFlags = 0x1000;
    s->animId = ANIMATION_FACTORY_RING;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = 0xFFFF;
    s->variant = 1;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
    strc->particleOffsets[0][0] = 0;
    strc->particleOffsets[0][1] = 0;
    strc->particleVelocities[0][0] = 0;
    strc->particleVelocities[0][1] = 0;
    s = &strc->sprSmallSparkle;
    s->frameFlags = 0x1000;
    s->animId = ANIMATION_FACTORY_RING;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 2;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
    theta = Sprite_CalcVectorAngle(p->qSpeedAirY >> 6, p->qSpeedAirX >> 6);

    for (particle = 1; particle < (s32)ARRAY_COUNT(strc->particleOffsets); particle++) {
        particle = particle;
        strc->particleOffsets[particle][0] = 0;
        strc->particleOffsets[particle][1] = 0;
        if (theta > 0x3FF) {
            /* Sprite_CalcVectorAngle gives -1 for a zero speed (always, for the two warp-ring states that call this): the GBA then
             * reads ROM past kTrigSineSamples, COS 2818 at 0x082D4AB2 and SIN 0 at 0x082D48B2. The port uses those values
             * without the read, so the piece moves as on the GBA. */
#define WARP_SPARKLE_NO_DIRECTION_COS 2818
#define WARP_SPARKLE_NO_DIRECTION_SIN 0
            strc->particleVelocities[particle][0] = WARP_SPARKLE_NO_DIRECTION_COS >> ((particle >> 2) + 8);
            strc->particleVelocities[particle][1] = WARP_SPARKLE_NO_DIRECTION_SIN >> ((particle >> 2) + 8);
        } else {
            strc->particleVelocities[particle][0] = COS(theta) >> ((particle >> 2) + 8);
            strc->particleVelocities[particle][1] = SIN(theta) >> ((particle >> 2) + 8);
        }
        theta = (theta + 0xE0) % 1024u & 0x3FF; // NOTE/TODO: Match without double "% 1024u & 0x3FF" expr.
    }
}

void PlayerShield_SetupSprite(PlayerActor *p)
{
    SpriteInstance *s;

    if ((gStageData.act != 7) && (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE))) {
        if (p == gPlayers) {
        } else {
        }

        s = &p->sprShield;
        s->frameFlags = 0x1000;
        s->animId = kPlayerShieldTileLoads[0].animId;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->variant = kPlayerShieldTileLoads[0].variant;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;

        p->shieldFlags = 0;
        p->displayedShield = 0;
    }
}

// TODO: Match without gotos!
void PlayerFx_UpdateShieldOverlay(PlayerActor *p)
{
    PlayerDrawBlock **unusedInfoPtr;
    u8 blinkCounter;
    bool32 shouldRender;
    u8 overlayKind;
    SpriteInstance *s;

    shouldRender = FALSE;
    if (PLAY_MODE_IS_LINKED_NO_COOP(ACTIVE_PLAY_MODE)) {
        return;
    }
    if (gStageData.stageState == STAGE_STATE_FINISHED || gStageData.stageState == STAGE_STATE_RESULTS) {
        return;
    }
    if (gStageData.hudHidden) {
        p->displayedShield = 0;
        return;
    }
    if (gStageData.act == 7) {
        return;
    }

    overlayKind = 0x40 & p->shieldFlags;
    if (overlayKind == 0) {
        overlayKind = 0x20 & p->shieldFlags;
        if (overlayKind == 0) {
            overlayKind = 0x10 & p->shieldFlags;
            if ((overlayKind == 0) && (p->teamAbilities & 0x40000) && ((p->moveState & (MOVE_FLAG_DEAD | MOVE_FLAG_UNDERWATER)) == MOVE_FLAG_UNDERWATER)) {
                overlayKind = 0x80;
            }
        }
    }

    blinkCounter = (0xF & p->shieldFlags);
    blinkCounter++;
    p->shieldFlags = (0xF0 & p->shieldFlags) | (blinkCounter & 0xF);

    if (overlayKind == 0) {
        p->shieldFlags = 0;
        p->displayedShield = 0;
        return;
    }

    s = &p->sprShield;
    if (p->displayedShield != overlayKind) {
        switch (overlayKind) {
            case 0x40:
                s->animId = kPlayerShieldTileLoads[2].animId;
                s->variant = kPlayerShieldTileLoads[2].variant;
                s->lastAnimId = -1;
                s->lastVariantId = -1;
                p->displayedShield = overlayKind;
                break;
            case 0x20:
                s->animId = kPlayerShieldTileLoads[1].animId;
                s->variant = kPlayerShieldTileLoads[1].variant;
                PlayerSfx_Start(p, SFX_SHIELD_ACTIVATE);
                s->lastAnimId = -1;
                s->lastVariantId = -1;
                p->displayedShield = overlayKind;
                break;
            case 0x10:
                s->animId = kPlayerShieldTileLoads[0].animId;
                s->variant = kPlayerShieldTileLoads[0].variant;
                PlayerSfx_Start(p, SFX_SHIELD_ACTIVATE);
                s->lastAnimId = -1;
                s->lastVariantId = -1;
                p->displayedShield = overlayKind;
                break;
            case 0x80:
                s->animId = kPlayerShieldTileLoads[3].animId;
                s->variant = kPlayerShieldTileLoads[3].variant;
                PlayerSfx_Start(p, SFX_SHIELD_ACTIVATE);
                s->lastAnimId = -1;
                s->lastVariantId = -1;
                p->displayedShield = overlayKind;
                break;
            default:
                return;
        }
    }
    {
        s->x = I(p->qWorldX) - gCameraState.x;
        s->y = I(p->qWorldY) - gCameraState.y;
        s->oamOrderBits = ((u16)p->bodyDraw->s.oamOrderBits - 0x40);
        s->frameFlags = (s->frameFlags & 0xFFFFCFFF);
        s->frameFlags = (p->bodyDraw->s.frameFlags & 0x3000);
        SpriteAnim_Step((SpriteInstance *)s);
        if (p == gPlayers) {
            if (blinkCounter & 2) {
                shouldRender = TRUE;
            }
        } else if (!(blinkCounter & 2)) {
            shouldRender = TRUE;
        }
        if (gStageData.stageState == STAGE_STATE_INTRO) {
            if (gStageData.introObjFlags & INTRO_OBJ_TRANSLUCENT) {
                s->frameFlags |= 0x80;
            } else {
                s->frameFlags &= ~0x80;
            }
            if (!(MOVE_FLAG_SPINNING & gStageData.introObjFlags)) {
                goto shouldRenderCheck;
            } else {
                return;
            }
        } else {
            s->frameFlags &= ~0x80;
        }
    shouldRenderCheck:

        if (shouldRender != 0) {
            SpriteDraw_Emit(s);
        }
    }
}

void PlayerFx_SpawnDrownCountdown(PlayerActor *p, s16 secondsLeft)
{
    SpriteInstance *s;
    PlayerFxDrownCountdown *strc;

    if (secondsLeft < 6) {
        if ((secondsLeft == 5) && (&gPlayers[gStageData.playerIndex] == p)) {
            gMusManagerRequests.drowningMusicRequest = 0x10;
        }
        strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxDrownCountdown_Task, sizeof(PlayerFxDrownCountdown), 0x3100U, 0U, PlayerFxDrownCountdown_OnDestroy));
        strc->p = p;
        strc->elapsedFrames = 0;
        s = &strc->s;
        s->frameFlags = 0;
        s->animId = kPlayerFxDrownCountdownSprites[secondsLeft][0];
        s->variant = kPlayerFxDrownCountdownSprites[secondsLeft][1];
        s->x = I(p->qWorldX) - gCameraState.x;
        s->y = I(p->qWorldY) - gCameraState.y - 16;
        s->oamOrderBits = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
    }
}

void PlayerFx_SpawnSlideSpray(PlayerActor *p)
{
    s16 unusedValue;
    PlayerFxOwnedSpriteParam *fx;
    SpriteInstance *s;

    fx = TASK_PAYLOAD(Tasks_Spawn(PlayerFxForcedSlide_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3100U, 0U, PlayerFxForcedSlide_OnDestroy));
    fx->p = p;
    s = &fx->s;
    if (gStageData.zone == 6) {
        s->animId = 0x3E8;
        s->variant = 0;
    } else {
        s->animId = 0x3CA;
        s->variant = 0;
    }
    s->frameFlags = 0x1000;
    if (p->moveState & MOVE_FLAG_FACING_LEFT) {
        s->frameFlags = 0x400;
        s->frameFlags |= 0x1000;
    }
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    PlayerSfx_Start(p, SFX_SLIDE_SPRAY);
}

void PlayerFx_ShowMpItemStatusIcon(PlayerActor *p)
{
    TaskNode *unusedTask;
    s32 unusedValue;
    PlayerFxOwnedSpriteParam *fx;
    SpriteInstance *s;

    if ((p->identityBits.inputSource != 0) && (p->identityBits.inputSource != 5)) {
        if (p->taskItemStatusFx == NULL) {
            p->taskItemStatusFx = Tasks_Spawn(PlayerFxDebuffIndicator_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3100U, 0U, PlayerFxDebuffIndicator_OnDestroy);
            fx = TASK_PAYLOAD(p->taskItemStatusFx);
            fx->p = p;
            s = &fx->s;
            s->frameFlags = 0x1000;
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
                s->frameFlags |= 0x1000;
            }
            s->animId = 0x5E3;
            s->x = 0;
            s->y = 0;
            s->oamOrderBits = 0;
            s->qFrameTimer = 0;
            s->lastAnimId = -1;
            s->variant = 0;
            s->lastVariantId = -1;
            s->playbackRate = 0x10;
            s->hitboxSlots[0].index = -1;
        }
    }
}

void PlayerFx_SpawnRingGainEffect(PlayerActor *p)
{
    PlayerFxOwnedSpriteParam *strc;
    SpriteInstance *s;

    if ((p->identityBits.inputSource != 0) && (p->identityBits.inputSource != 5)) {
        strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxRingCollect_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3100U, 0U, NULL));
        strc->p = p;
        strc->effectParam = 30;
        s = &strc->s;
        if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
        } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        }
        s->oamOrderBits = 0x280;
        s->animId = ANIMATION_RING;
        s->variant = 0;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->frameFlags = 0xC1200;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerFx_SpawnSlideDust(PlayerActor *p)
{
    s16 unusedValue;
    PlayerFxWorldSprite *strc;
    SpriteInstance *s;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxWorldSprite_Task, sizeof(PlayerFxWorldSprite), 0x3100U, 0U, PlayerFxSlideDust_OnDestroy));
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->animId = ANIMATION_SMALL_DUST_PARTICLE;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(0.5);
    s->hitboxSlots[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->worldX = I(p->qWorldX);
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        strc->worldY = I(p->qWorldY) - p->spriteOffsetY;
    } else {
        strc->worldY = I(p->qWorldY) + p->spriteOffsetY;
    }
}

void PlayerFxSonicAirAttack_Task(void);
void PlayerFxSonicAirAttack_OnDestroy(struct TaskNode *t);

void PlayerFx_SpawnSonicAirAttackOverlay(PlayerActor *p)
{
    s16 unusedValue;
    PlayerFxOwnedSprite *strc;
    SpriteInstance *s;

    s16 effectAnim;
    u16 effectVariant;

    /* the character's "air_attack" effect (Sonic's) */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_AIR_ATTACK, &effectAnim, &effectVariant)) {
        return;
    }
    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxSonicAirAttack_Task, sizeof(PlayerFxOwnedSprite), 0x3100U, 0U, PlayerFxSonicAirAttack_OnDestroy));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
        s->frameFlags |= 0x400;
    }
    s->animId = effectAnim;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = effectVariant;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->hitboxSlots[0].index = -1;
}

void PlayerSonic_SpawnBoundEcho(PlayerActor *p)
{
    struct TaskNode *t;
    PlayerSonicBoundEchoFx *strc;
    SpriteInstance *s;
    s16 i;

    s16 effectAnim;
    u16 effectVariant;

    /* the character's "bound_attack" effect (Sonic's trail) */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_BOUND_ATTACK, &effectAnim, &effectVariant)) {
        return;
    }
    t = Tasks_Spawn(PlayerFxBoundEcho_Task, sizeof(PlayerSonicBoundEchoFx), 0x3100U, 0U, PlayerFxBoundEcho_OnDestroy);
    strc = TASK_PAYLOAD(t);
    strc->p = p;
    strc->s.frameFlags = 0x1000;
    strc->s.animId = effectAnim;
    strc->s.x = 0;
    strc->s.y = 0;
    strc->s.oamOrderBits = 0x600;
    strc->s.qFrameTimer = 0;
    strc->s.lastAnimId = 0xFFFF;
    strc->s.variant = effectVariant;
    strc->s.lastVariantId = -1;
    strc->s.playbackRate = 0x10;
    strc->s.hitboxSlots[0].index = -1;
    strc->echoPhase = 0;
    strc->historyIndex = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(strc->posHistory); i++) {
        strc->posHistory[i][0] = I(p->qWorldX);
        strc->posHistory[i][1] = I(p->qWorldY);
    }
}

void PlayerKnuckles_SpawnWaterFloatFx(PlayerActor *p)
{
    s16 unusedValue;
    PlayerFxOwnedSprite *strc;
    SpriteInstance *s;

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerFxKnucklesFloat_Task, sizeof(PlayerFxOwnedSprite), 0x3100U, 0U, PlayerFxKnucklesFloat_OnDestroy));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->animId = ANIMATION_KNUCKLES_WATER_FLOAT_FX;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = 0x3C0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
}

void PlayerAmy_SpawnHammerHearts(PlayerActor *p) { Player_8017D18From(p, p); }

/* hearts at p, in the "hearts" effect of the player swinging the hammer (p itself, or the partner
 * launching p with the tag action) */
static void Player_8017D18From(PlayerActor *p, const PlayerActor *hammer)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the hammer swinger's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(hammer), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskHammer, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHearts_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerAmy_SpawnTagAirHearts(PlayerActor *p) { PlayerAmy_SpawnHeartsFrom(p, p); }

/* hearts at p, in the "hearts" effect of the player swinging the hammer (p itself, or the partner
 * launching p with the tag action) */
static void PlayerAmy_SpawnHeartsFrom(PlayerActor *p, const PlayerActor *hammer)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the hammer swinger's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(hammer), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskTagAir, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHeartsTagAir_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerAmy_SpawnAirAttackHearts(PlayerActor *p)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskAirAttack, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHeartsAirAttack_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;
    strc->startFacingLeft = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerAmy_SpawnAirPikoHearts(PlayerActor *p)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskAirPiko, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHeartsAirPiko_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;
    strc->startFacingLeft = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerAmy_SpawnDownAttackHearts(PlayerActor *p)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskDownAttack, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHearts_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}

void PlayerAmy_SpawnTrickHearts(PlayerActor *p)
{
    PlayerAmyHeartsFx *strc;
    SpriteInstance *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_PAYLOAD(Tasks_Spawn(PlayerAmyHearts_TaskTrick, sizeof(PlayerAmyHeartsFx), 0x3100U, 0U, PlayerAmyHeartsAirPiko_OnDestroy));
    strc->p = p;
    strc->frameCounter = 0;
    strc->startFacingLeft = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].active = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->animId = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x500;
        s->qFrameTimer = 0;
        s->lastAnimId = 0xFFFF;
        s->variant = heartVariant;
        s->lastVariantId = -1;
        s->playbackRate = 0x10;
        s->hitboxSlots[0].index = -1;
    }
}


static void TaskDestructor_8019628(struct TaskNode *t);

static void TagAura_ApplyFrame(PlayerActor *p, SpriteInstance *s)
{
    if (s->animId != (AnimIndex)-1) {
        SpriteAnim_Step(s);
        if (p->bodyDraw != NULL) {
            p->bodyDraw->s.colors = s->animColors;
        }
        SpriteDraw_Emit(s);
    }
}

void PlayerTag_StartPartnerPaletteFx(PlayerActor *p)
{
    PlayerFxOwnedSpriteParam *strc;
    SpriteInstance *s;
    s16 i;

    if (p->taskTagGatheredFx == NULL) {
        for (i = 0; i < 4; i++) {
            if (p == &gPlayers[i]) {
                break;
            }
        }

        /* Run between PlayerControl_TaskUpdate (0x3000+id) and PlayerAnim_TaskDisplay (0x3010+id) so s->animColors
         * updates p->spriteInfoBody->s.colors before PlayerAnim_RenderBody calls SpriteDraw_Emit. */
        p->taskTagGatheredFx = Tasks_Spawn(PlayerFxTagPartnerPalette_Task, sizeof(PlayerFxOwnedSpriteParam), 0x3008U, 0U, TaskDestructor_8019628);
        strc = TASK_PAYLOAD(p->taskTagGatheredFx);
        s = &strc->s;
        strc->p = p;
        /* the character's "tag" effect; without one the task runs and shows nothing */
        s16 tagAnim = -1;
        u16 tagVar = 0;
        ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_TAG, &tagAnim, &tagVar);
        s->frameFlags = 0x80000;
        s->animId = tagAnim;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->variant = tagVar;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;

        p->taskTagGatheredFx->entryFn = PlayerFxTagPartnerPalette_Task;
        if (gRunningTask != NULL && (gTaskIterNext == NULL || gTaskIterNext->priority > 0x3008U) && !(MOVE_FLAG_DEAD & p->moveState)
            && (MOVE_FLAG_TAG_SUMMONED & p->moveState)) {
            TagAura_ApplyFrame(p, s);
        }
    }
}

void PlayerFxSpindashDust_Task(void)
{
    PlayerActor *p;
    s16 unusedA;
    s16 unusedB;
    s16 unusedC;
    u16 unusedD;
    s32 velocity;

    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(gRunningTask);

    p = strc->p;
    if (((p->identityBits.animState != PAS_SPIN_DASH) && (p->identityBits.animState != PAS_AMY_SPIN_DASH)) || (p->moveState & MOVE_FLAG_EXITING_ACT)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    velocity = p->qSpinRevSpeed;
    if (velocity < Q(1)) {
        strc->s.animId = 0x532;
        strc->s.variant = 0;
    } else {
        strc->s.animId = 0x533;
        strc->s.variant = 0;
    }

    strc->s.x = I(p->qWorldX) - gCameraState.x;
    strc->s.y = I(p->qWorldY) - gCameraState.y;

    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        strc->s.y -= 9;
    } else {
        strc->s.y += 9;
    }

    SpriteAnim_Step(&strc->s);
    SpriteDraw_Emit(&strc->s);
}

void PlayerFxWaterRun_Task(void)
{
    PlayerActor *p;
    SpriteInstance *s;
    struct TaskNode **t = &gRunningTask;
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(*t);

    s = &strc->s;
    ;
    p = strc->p;
    if ((((MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_ON_WATER_SURFACE) & p->moveState) != MOVE_FLAG_ON_WATER_SURFACE) || ((s16)I(p->qWorldY) < (strc->effectParam - 8)) || ((s16)I(p->qWorldY) > (strc->effectParam + 8))) {
        PlayerSfx_Stop(p, SFX_PLAYER_LOOP_STOP);
        p->taskWaterRunFx = NULL;
        Tasks_Kill(*t);
        return;
    }

    if (p->moveState & MOVE_FLAG_FACING_LEFT) {
        s->x = I(p->qWorldX) - gCameraState.x;
        s->frameFlags |= 0x400;
    } else {
        s->x = I(p->qWorldX) - gCameraState.x;
        s->frameFlags &= ~0x400;
    }

    s->y = I(p->qWorldY) - gCameraState.y + p->spriteOffsetY + 2;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void PlayerFxSparkleBurst_Task(void)
{
    SpriteInstance *s;
    s16 i;
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(gRunningTask);

    for (i = 0; i < (s32)ARRAY_COUNT(strc->particleOffsets); i++) {
        strc->particleOffsets[i][0] += strc->particleVelocities[i][0];
        strc->particleOffsets[i][1] += strc->particleVelocities[i][1];
    }

    s = &strc->sprLeadSparkle;
    s->x = (strc->originWorldX - gCameraState.x) + (strc->particleOffsets[0][0] >> 4);
    s->y = (strc->originWorldY - gCameraState.y) + (strc->particleOffsets[0][1] >> 4);
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    s = &strc->sprSmallSparkle;
    s->x = (strc->originWorldX - gCameraState.x) + (strc->particleOffsets[1][0] >> 4);
    s->y = (strc->originWorldY - gCameraState.y) + (strc->particleOffsets[1][1] >> 4);
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    for (i = 0; i < (s32)ARRAY_COUNT(strc->extraScreenPos); i++) {
        PointS16 *pos = &strc->extraScreenPos[i];
        s16 i2 = i;
        i2 += 2;
        pos->x = (strc->originWorldX - gCameraState.x) + (strc->particleOffsets[i2][0] >> 4);
        pos->y = (strc->originWorldY - gCameraState.y) + (strc->particleOffsets[i2][1] >> 4);
    }

    SpriteDraw_EmitAtOffsets(s, strc->extraScreenPos, ARRAY_COUNT(strc->extraScreenPos));
}

/* For check RINGS (sdl2.c): the speeds and offsets of the one warp-ring sparkle burst running now.
 * FALSE when none, or more than one, is running. */
bool32 Test_GetWarpSparkle(s16 speeds[12][2], s16 offsets[12][2])
{
    PlayerFxSparkleBurst *found = NULL;
    for (int i = 0; i < TASK_SLOT_LIMIT; i++) {
        struct TaskNode *t = &gTaskSlots[i];
        if (t->entryFn == PlayerFxSparkleBurst_Task && t->prevSibling != NULL && t->nextLink != NULL && t->data != NULL) {
            if (found != NULL) {
                return FALSE;
            }
            found = TASK_PAYLOAD(t);
        }
    }
    if (found == NULL) {
        return FALSE;
    }
    memcpy(speeds, found->particleVelocities, sizeof(found->particleVelocities));
    memcpy(offsets, found->particleOffsets, sizeof(found->particleOffsets));
    return TRUE;
}

void PlayerFxDrownCountdown_Task(void)
{
    PlayerFxDrownCountdown *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;
    PlayerActor *p = strc->p;

    if (++strc->elapsedFrames > 0x27) {
        Tasks_Kill(gRunningTask);
        return;
    }

    s->x = I(p->qWorldX) - gCameraState.x;
    s->y = I(p->qWorldY) - gCameraState.y - 16 - (strc->elapsedFrames >> 1);
    SpriteDraw_Emit(s);
}

void PlayerFxBoundEcho_Task(void)
{
    u8 sp[] = { 7, 3, 5, 1 };
    s32 index, index0;
    PlayerSonicBoundEchoFx *strc;
    SpriteInstance *s;
    PlayerActor *p;

    strc = TASK_PAYLOAD(gRunningTask);
    s = &strc->s;
    p = strc->p;
    strc->echoPhase = (u8)((strc->echoPhase + 1) & 3);

    if ((p->identityBits.animState != PAS_SONIC_TRICK_DOWN) || ((u32)p->identityBits.animPattern > 1U)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->historyIndex = (u8)((strc->historyIndex + 1) & 7);
    strc->posHistory[strc->historyIndex][0] = I(p->qWorldX);
    strc->posHistory[strc->historyIndex][1] = I(p->qWorldY);

    if ((p->identityBits.animPattern == 1) && (p->qSpeedAirY >= 0)) {
        index0 = sp[strc->echoPhase] - 8;
        index = ((u8)strc->historyIndex - index0) & 7;
        s->x = strc->posHistory[index][0] - gCameraState.x;
        s->y = strc->posHistory[index][1] - gCameraState.y;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }
}

void PlayerFxKnucklesFloat_Task(void)
{
    PlayerFxOwnedSprite *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;
    PlayerActor *p = strc->p;

    if (p->identityBits.animState != (ANIMATION_CREAM_IDLE + 77) && p->identityBits.animState != (ANIMATION_CREAM_IDLE + 78)
        && p->identityBits.animState != (ANIMATION_CREAM_IDLE + 79) && p->identityBits.animState != (ANIMATION_CREAM_IDLE + 80)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    s->x = I(p->qWorldX) - gCameraState.x;
    s->y = I(p->qWorldY) - gCameraState.y;

    if (p->moveState & MOVE_FLAG_FACING_LEFT) {
        s->frameFlags &= ~0x400;
    } else {
        s->frameFlags |= 0x400;
    }

    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

// TODO: const data order
const s8 kPlayerAmyHammerHeartOffsets[][2] = { { +18, -20 }, { +00, -24 }, { -16, -14 }, { -24, +00 } };
const s8 kPlayerAmyTagAirHeartOffsets[][2] = { { -19, +21 }, { -23, +12 }, { -23, +05 }, { -23, -05 } };
const s8 kPlayerAmyAirHeartOffsets[][2] = { { -16, -14 }, { -22, +00 }, { -16, +14 }, { +00, +22 } };
const s8 kPlayerAmyTrickHeartOffsets[][2] = { { -26, -02 }, { -02, +8 }, { +25, -2 }, { +16, -6 } };
const s8 kPlayerFxRingCollectDirections[][2] = { { +5, +0 }, { -5, +0 }, { +0, +5 }, { +0, -5 }, { +4, +4 }, { +4, -4 }, { -4, +4 }, { -4, -4 } };

void PlayerAmyHearts_TaskHammer()
{
    PlayerActor *p;
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 animState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);

    p = strc->p;
    animState = p->identityBits.animState;
    if ((animState != PAS_AMY_HAMMER_ATTACK) && (animState != PAS_AMY_TAG_HAMMER_SWING)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if ((strc->frameCounter >= 9 && strc->frameCounter < 16) && (strc->frameCounter & 1)) {
        spriteIndex = (strc->frameCounter - 9) >> 1;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            newHeart->worldX += kPlayerAmyHammerHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyHammerHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyHammerHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyHammerHeartOffsets[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}

void PlayerAmyHearts_TaskDownAttack()
{
    PlayerActor *p;
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 animState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);

    p = strc->p;
    animState = p->identityBits.animState;
    if ((animState != PAS_AMY_HAMMER_JUMP)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if ((strc->frameCounter >= 3 && strc->frameCounter < 10) && (strc->frameCounter & 1)) {
        spriteIndex = (strc->frameCounter - 3) >> 1;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            newHeart->worldX += kPlayerAmyHammerHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyHammerHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyHammerHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyHammerHeartOffsets[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}

void PlayerAmyHearts_TaskTagAir()
{
    PlayerActor *p;
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 unusedAnimState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);

    p = strc->p;
    if (p->identityBits.animState != PAS_AMY_TAG_HAMMER_SWING_AIR) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if ((strc->frameCounter >= 17 && strc->frameCounter < 24) && (strc->frameCounter & 1)) {
        spriteIndex = (strc->frameCounter - 17) >> 1;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            newHeart->worldX += kPlayerAmyTagAirHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyTagAirHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyTagAirHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyTagAirHeartOffsets[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}

void PlayerAmyHearts_TaskAirAttack()
{
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 unusedAnimState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p = strc->p;

    if ((p->identityBits.animState != PAS_AMY_AIR_HAMMER_SWING)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if ((strc->frameCounter >= 9 && strc->frameCounter < 16) && (strc->frameCounter & 1)) {
        spriteIndex = (strc->frameCounter - 9) >> 1;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (strc->startFacingLeft) {
            newHeart->worldX += kPlayerAmyAirHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyAirHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyAirHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyAirHeartOffsets[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}

void PlayerAmyHearts_TaskAirPiko()
{
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 unusedAnimState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p = strc->p;

    if ((p->identityBits.animState != PAS_AMY_AIR_HAMMER_BOUNCE)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if ((strc->frameCounter >= 13 && strc->frameCounter < 20) && (strc->frameCounter & 1)) {
        spriteIndex = (strc->frameCounter - 13) >> 1;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (strc->startFacingLeft) {
            newHeart->worldX += kPlayerAmyAirHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyAirHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyAirHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyAirHeartOffsets[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}

void PlayerAmyHearts_TaskTrick()
{
    PlayerAmyHeartSprite *newHeart;
    PlayerAmyHeartSprite *heart;
    s16 spriteIndex;
    s16 unusedAnimState;
    s16 i;
    u32 unusedPrevCounter;
    PlayerAmyHeartsFx *strc = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p = strc->p;
    PlayerDrawBlock *psiBody = p->bodyDraw;

    if ((psiBody->s.animId == 0x2F7 && psiBody->s.variant == 2)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    if ((p->identityBits.animState != PAS_AMY_TRICK_DOWN && p->identityBits.animState != PAS_AMY_TRICK_SIDE)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    strc->frameCounter++;
    if (strc->frameCounter > 9 && (strc->frameCounter & 4)) {
        s16 spriteIndex = ((u32)(strc->frameCounter - 10) & 0xF) >> 2;
        newHeart = &strc->sprites[spriteIndex];
        newHeart->active = 1;
        newHeart->worldX = I(p->qWorldX);
        newHeart->worldY = I(p->qWorldY);

        if (strc->startFacingLeft) {
            newHeart->worldX += kPlayerAmyTrickHeartOffsets[spriteIndex][0];
        } else {
            newHeart->worldX -= kPlayerAmyTrickHeartOffsets[spriteIndex][0];
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            newHeart->worldY -= kPlayerAmyTrickHeartOffsets[spriteIndex][1];
        } else {
            newHeart->worldY += kPlayerAmyTrickHeartOffsets[spriteIndex][1];
        }

        newHeart->s.lastAnimId = -1;
        newHeart->s.lastVariantId = -1;
        newHeart->s.frameFlags &= ~0x4000;
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        heart = &strc->sprites[i];
        if (heart->active != 0) {
            SpriteInstance *s = &heart->s;

            s->x = heart->worldX - gCameraState.x;
            s->y = heart->worldY - gCameraState.y;

            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);

            if (s->frameFlags & 0x4000) {
                heart->active = 0;
            }
        }
    }
}




void PlayerFxDebuffIndicator_Task(void)
{
    SpriteInstance *s;
    s32 unusedA;
    u32 unusedB;
    PlayerActor *p;
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(gRunningTask);

    s = &strc->s;
    p = strc->p;

    if (p->slowItemFrames == 0 && p->timerConfusion == 0) {
        p->taskItemStatusFx = NULL;
        Tasks_Kill(gRunningTask);
        return;
    }

    s->x = I(p->qWorldX) - gCameraState.x;
    s->y = I(p->qWorldY) - gCameraState.y;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        s->frameFlags |= 0x800;
    } else {
        s->frameFlags &= ~0x800;
    }
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void PlayerFxRingCollect_Task(void)
{
    s8 directions[8][2];
    PlayerActor *p;
    SpriteInstance *s;
    s16 i;
    s16 framesLeft;
    PlayerFxOwnedSpriteParam *strc;

    memcpy(directions, kPlayerFxRingCollectDirections, sizeof(directions));
    strc = TASK_PAYLOAD(gRunningTask);
    s = &strc->s;
    p = strc->p;
    if (--strc->effectParam == 0) {
        StageAudio_PlaySong(SFX_RING_OLD_2);
        Tasks_Kill(gRunningTask);
        return;
    }
    framesLeft = strc->effectParam;
    SpriteAnim_Step(s);

    for (i = 0; i < 4; i++) {
        s32 idx = i + ((1 & framesLeft) * 4);
        s32 x = directions[idx][0] * framesLeft;
        s32 y = directions[idx][1] * framesLeft;
        s32 bx = I(p->qWorldX) - gCameraState.x;
        s32 by;

        s->x = I((s16)(x * 64)) + bx;
        by = I(p->qWorldY) - gCameraState.y;
        s->y = I((s16)(y * 64)) + by + 8;
        SpriteDraw_Emit(s);
    }
}

void PlayerFxSpindashDust_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxBrakeDust_OnDestroy(TaskNode *t)
{
    PlayerFxWorldSprite *strc = TASK_PAYLOAD(t);
}

void PlayerFxGrindSparks_OnDestroy(TaskNode *t)
{
    PlayerFxWorldSprite *strc = TASK_PAYLOAD(t);
}

void PlayerFxWaterSplash_OnDestroy(TaskNode *t)
{
    PlayerFxWorldSprite *strc = TASK_PAYLOAD(t);
}

void PlayerFxWaterRun_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanA_OnDestroy(TaskNode *t)
{
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(t);
}

void PlayerFxDebuffIndicator_OnDestroy(TaskNode *t)
{
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(t);
}




void PlayerFxDrownCountdown_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxForcedSlide_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanB_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxSlideDust_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanC_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanD_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxSonicAirAttack_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanE_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxBoundEcho_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxKnucklesFloat_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerAmyHearts_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerAmyHeartsAirAttack_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerAmyHeartsAirPiko_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanF_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerAmyHeartsTagAir_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxOrphanG_OnDestroy(TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

void PlayerFxWorldSprite_Task(void)
{
    PlayerFxWorldSprite *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;

    if (FRAME_BIT_GET(s, ANIM_OVER)) {
        Tasks_Kill(gRunningTask);
        return;
    }
    s->x = strc->worldX - gCameraState.x;
    s->y = strc->worldY - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void PlayerFxWaterSplash_Task(void)
{
    PlayerFxWorldSprite *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;

    if (FRAME_BIT_GET(s, ANIM_OVER)) {
        Tasks_Kill(gRunningTask);
        return;
    }
    s->x = strc->worldX - gCameraState.x;
    s->y = strc->worldY - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void PlayerFxSonicAirAttack_Task(void)
{
    PlayerFxOwnedSprite *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;
    PlayerActor *p = strc->p;

    if (FRAME_BIT_GET(s, ANIM_OVER) || (p->identityBits.animState != PAS_SONIC_AIR_ATTACK)) {
        Tasks_Kill(gRunningTask);
        return;
    }
    s->x = I(p->qWorldX) - gCameraState.x;
    s->y = I(p->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

static void TaskDestructor_8019628(struct TaskNode *t)
{
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(t);
    PlayerActor *p = strc->p;

    if (p != NULL) {
        if (p->bodyDraw != NULL) {
            p->bodyDraw->s.colors = COLORS_NONE;
        }
        if (p->taskTagGatheredFx == t) {
            p->taskTagGatheredFx = NULL;
        }
    }
}

void PlayerFxTagPartnerPalette_Task(void)
{
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;
    PlayerActor *p = strc->p;

    if (MOVE_FLAG_DEAD & p->moveState) {
        ModTagEffect_Advance(p);
    } else {
        if (!(MOVE_FLAG_TAG_SUMMONED & p->moveState)) {
            if (p->bodyDraw != NULL) {
                p->bodyDraw->s.colors = COLORS_NONE;
            }
            Tasks_Kill(p->taskTagGatheredFx);
            p->taskTagGatheredFx = NULL;
            return;
        }
        TagAura_ApplyFrame(p, s);
    }
}

void PlayerFxForcedSlide_Task(void)
{
    PlayerActor *player;
    PlayerFxOwnedSpriteParam *strc = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &strc->s;

    player = strc->p;
    if (player->stateFn != PlayerGimmick_StateForcedSlide) {
        PlayerSfx_Stop(player, SFX_SLIDE_SPRAY);
        Tasks_Kill(gRunningTask);
        return;
    }
    PlayerSfx_StartOrKeep(player, SFX_SLIDE_SPRAY);
    s->x = ((s32)player->qWorldX >> 8) - gCameraState.x;
    s->y = ((s32)player->qWorldY >> 8) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void PlayerFxOrphanH_OnDestroy(struct TaskNode *t)
{
    PlayerFxSparkleBurst *strc = TASK_PAYLOAD(t);
}

const s16 kPlayerRingSpeedAccel[RING_TIER_TOTAL][2] = {
    { 8, Q(0.25) }, { 12, Q(0.25) }, { 14, Q(0.25) }, { 16, Q(0.25) }, { 18, Q(0.25) },
};
const s16 kPlayerRingSpeedBoostThresholds[RING_TIER_TOTAL] = {
    Q(8.00), Q(7.96875), Q(6.5625), Q(5.625), Q(4.21875),
};

void PlayerFxAfterImages_SpawnTrail(PlayerActor *p)
{
    AfterImageTrail *strc;
    u32 unusedValue;
    SpriteInstanceHb2 *s;
    SpriteAffineParams *tf;

    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        gStageData.afterImageTask = NULL;
    } else if (((gStageData.zone == ZONE_INDEX_EXTRA) || (&gPlayers[gStageData.playerIndex] == p))) {
        if ((gStageData.zone != ZONE_INDEX_EXTRA) || (p == &gPlayers[PLAYER_SLOT_A])) {
            if (gStageData.afterImageTask == NULL) {
                gStageData.afterImageTask = Tasks_Spawn(PlayerFxAfterImages_TaskFollow, sizeof(AfterImageTrail), 0x4000U, 0U, PlayerFxAfterImages_OnDestroy);
                strc = TASK_PAYLOAD(gStageData.afterImageTask);
                s = &strc->s;
                if ((PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE))) {
                } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                }
                s->frameFlags = 0x2000;
                s->animId = p->identityBits.animIndex; /* each afterimage frame sets its own (PlayerFxAfterImages_TaskFollow) */
                s->x = 0;
                s->y = 0;
                s->oamOrderBits = 0x480;
                s->qFrameTimer = 0;
                s->lastAnimId = -1;
                s->variant = 0;
                s->lastVariantId = -1;
                s->playbackRate = 0x10;
                s->hitboxSlots[0].index = -1;
                s->hitboxSlots[1].index = -1;
                tf = &strc->tf;
                tf->rotation = 0;
                tf->qScaleX = Q(1);
                tf->qScaleY = Q(1);
                tf->x = 0;
                tf->y = 0;
                strc->historyLag = 2;

                if (gStageData.zone != ZONE_INDEX_EXTRA) {
                    /* the character's own palette (its idle slot's); the afterimage look is set below */
                    s16 paletteAnim = 0;
                    ModChar_PlayerSlot(p, MOD_SLOT_IDLE, &paletteAnim, NULL);
                    s->colors = SpriteAnim_UploadFirstPalette((u16)paletteAnim);
                } else {
                    s->colors = SpriteAnim_UploadFirstPalette(ANIMATION_PALETTE_SUPER_SONIC_AFTER_IMAGE);
                }
                {
                    /* a mod's poses of the character are not in this list: they take its afterimage look */
                    const ModCharDef *c = ModChar_Get(p->identityBits.character);
                    if (c != NULL) {
                        Colors_SetState(s->colors, c->colors.gameNormal, c->colors.looks[MOD_CHAR_LOOK_AFTERIMAGE]);
                    }
                }

                gPlayerAfterImageHistory.owner = p;
                gPlayerAfterImageHistory.index = 0;
                PlayerFxAfterImages_ClearPoses();
            }
        }
    }
}

void PlayerFxAfterImages_RecordPose(PlayerActor *p)
{
    PlayerDrawBlock *psiBody;
    SpriteAffineParams *tf;
    PlayerFxAfterImageFrame *pose;
    SpriteInstanceHb2 *s;

    pose = &gPlayerAfterImageHistory.frames[gPlayerAfterImageHistory.index];
    psiBody = p->bodyDraw;
    tf = &psiBody->tf;
    s = &psiBody->s;
    gPlayerAfterImageHistory.index = (u8)((gPlayerAfterImageHistory.index + 1) & 7);
    pose->qWorldX = p->qWorldX;
    pose->qWorldY = p->qWorldY;
    pose->frameFlags = s->frameFlags;
    pose->moveState = p->moveState;
    pose->animId = p->identityBits.animIndex;
    pose->rotation = tf->rotation;
    pose->variantId = p->identityBits.animPattern;
    pose->playbackRate = s->playbackRate;
}

void PlayerFxAfterImages_TaskFollow(void)
{
    PlayerFxAfterImageFrame *subStrc;
    AfterImageTrail *afterImgs = TASK_PAYLOAD(gRunningTask);
    SpriteInstanceHb2 *s;
    u32 unkVal;

    if (!gPlayerAfterImageHistory.owner->identityBits.boostEngaged) {
        return;
    }
    if (gStageData.hudHidden) {
        return;
    }
    if ((gStageData.zone == ZONE_INDEX_EXTRA) && (gPlayers[PLAYER_SLOT_A].moveState & MOVE_FLAG_DEAD)) {
        return;
    }

    subStrc = &gPlayerAfterImageHistory.frames[((gPlayerAfterImageHistory.index + 8 - afterImgs->historyLag) % 8u & 6)];
    if (afterImgs->historyLag == 6) {
        afterImgs->historyLag = 2;
    } else {
        afterImgs->historyLag += 2;
    }

    s = &afterImgs->s;
    s->animId = subStrc->animId;
    s->variant = subStrc->variantId;
    s->playbackRate = subStrc->playbackRate;
    s->frameFlags = subStrc->frameFlags | 0x40000;
    s->x = I(subStrc->qWorldX) - gCameraState.x;
    s->y = I(subStrc->qWorldY) - gCameraState.y;
    afterImgs->tf.rotation = (u16)subStrc->rotation;
    afterImgs->tf.x = s->x;
    afterImgs->tf.y = s->y;
    SpriteAnim_Step((SpriteInstance *)s);

    if (0x20 & s->frameFlags) {
        s->frameFlags = s->frameFlags & ~0x1F;
        s->frameFlags |= (u8)(gAffineSlotNext++ | 0x20);
        if (subStrc->moveState & 1) {
            afterImgs->tf.qScaleX = +Q(1);
        } else {
            afterImgs->tf.qScaleX = -Q(1);
        }

        if (subStrc->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            afterImgs->tf.qScaleX = -afterImgs->tf.qScaleX;
        }
        SpriteXform_Apply((SpriteInstance *)s, &afterImgs->tf);
    } else {
        s->frameFlags &= ~0x3F;
        if (subStrc->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            FRAME_BIT_RAISE(s, Y_FLIP);
        } else {
            FRAME_BIT_LOWER(s, Y_FLIP);
        }
    }
    if (gStageData.stageState == STAGE_STATE_INTRO) {
        if (gStageData.introObjFlags & INTRO_OBJ_TRANSLUCENT) {
            s->frameFlags |= 0x80;
        } else {
            s->frameFlags &= ~0x80;
        }
        if (INTRO_OBJ_HIDDEN & gStageData.introObjFlags) {
            unkVal = 0;
        }
    } else {
        s->frameFlags &= ~0x80;
        unkVal = 1;
    }
    if (unkVal != 0) {
        SpriteDraw_Emit((SpriteInstance *)s);
    }
}

void PlayerBoost_Activate(PlayerActor *p) { p->identityBits.boostEngaged = TRUE; }

void PlayerBoost_Cancel(PlayerActor *p)
{
    p->identityBits.boostEngaged = FALSE;
    p->boostGauge = 0;
}

void PlayerFxAfterImages_OnDestroy(struct TaskNode *t) { }

void PlayerFxAfterImages_ClearPoses(void)
{
    PlayerFxAfterImageFrame *pose = &gPlayerAfterImageHistory.frames[0];
    s16 i;

    for (i = 0; i < (s32)ARRAY_COUNT(gPlayerAfterImageHistory.frames); i++, pose++) {
        pose->qWorldX = 0;
        pose->qWorldY = 0;
        pose->frameFlags = 0;
        pose->moveState = 0;
        pose->animId = 0;
        pose->rotation = 0;
        pose->variantId = 0;
        pose->playbackRate = 0x10;
    }
}

/* The colour list an animation starts in (its first "colors" step; COLORS_NONE: its pictures' own). */
u16 SpriteAnim_UploadFirstPalette(u16 animId)
{
    SpriteStoreAnim a;
    if (!SpriteStore_GetAnim(animId, &a)) {
        return COLORS_NONE;
    }
    return a.colors;
}




































void PlayerCream_EnterGroundCheeseAttack(PlayerActor *p, u16 variant)
{
    PlayerDrawBlock *bodySprite;
    s16 unusedSpeed;

    Player_ClearTransientState(p);
    bodySprite = p->bodyDraw;
    bodySprite->s.frameFlags &= ~0x4000;
    Player_ResizeToStandingHitbox(p);

    if (variant == 1) {
        if (p->qSpeedGround == 0) {
            p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK_WITH_SONIC;
        } else {
            p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK_WITH_SONIC_MOVING;
        }
    } else if (p->qSpeedGround == 0) {
        p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK;
    } else {
        p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK_MOVING;
    }

    Player_EnterStateNow(p, "shared.standing_attack_update");
}

void PlayerCream_EnterAirCheeseAttack(PlayerActor *p, u16 variant)
{
    Player_ClearTransientState(p);
    p->bodyDraw->s.frameFlags &= ~0x4000;
    Player_ResizeToStandingHitbox(p);
    p->moveState |= MOVE_FLAG_IN_AIR;

    if (variant == 1) {
        p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK_AIR_WITH_SONIC;
    } else {
        p->identityBits.animState = PAS_CREAM_CHEESE_ATTACK_AIR;
    }

    Player_EnterStateNow(p, "shared.airborne_keep_anim");
}



void PlayerCream_StartWaterFloatLookUp(PlayerActor *p)
{
    p->identityBits.animState = PAS_CREAM_WATER_FLOAT_LOOK_UP;
    p->qSpeedGround = 0;
    p->qLookShiftY = 0;
    p->idleLookTimer = 0x28;
    Player_EnterStateNow(p, "cream.water_float_look_up");
}



















void PlayerTails_UpdateDashSwimControl(PlayerActor *p)
{
    if (p->identityBits.animState == PAS_TAILS_SWIM_DASH_TURN) {
        if (p->bodyDraw->s.frameFlags & 0x4000) {
            if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                p->moveState = p->moveState & ~MOVE_FLAG_FACING_LEFT;
            } else {
                p->moveState = p->moveState | MOVE_FLAG_FACING_LEFT;
            }
            p->identityBits.animState = PAS_TAILS_SWIM_DASH;
        }
    } else {
        if (DPAD_LEFT & p->heldKeys) {
            if (!(p->moveState & MOVE_FLAG_FACING_LEFT)) {
                p->identityBits.animState = PAS_TAILS_SWIM_DASH_TURN;
            }
            p->qSpeedAirX -= 0x20;
        } else if (DPAD_RIGHT & p->heldKeys) {
            if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                p->identityBits.animState = PAS_TAILS_SWIM_DASH_TURN;
            }
            p->qSpeedAirX += 0x20;
        }
    }
    if (ABS(p->qSpeedAirX) < 8) {
        p->qSpeedAirX = 0;
    } else if (ABS(p->qSpeedAirX) > Q(3)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(3);
        } else {
            p->qSpeedAirX = +Q(3);
        }
    } else {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX += 8;
        } else {
            p->qSpeedAirX -= 8;
        }
    }
    if ((p->moveScratch2.scratchHalves[0] != 0) && (p->newKeys & gStageData.padLayout.attack)) {
        p->moveScratch.scratchBytes[3] = 0x3C;
        p->identityBits.animState = PAS_TAILS_SWIM_DASH;
        Player_ShowSlot(p, MOD_SLOT_SWIM_DASH);
        p->identityBits.animPattern = 1;
        PlayerSfx_Start(p, SFX_TAILS_SWIM_LOOP);
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            p->qSpeedAirX = -Q(3);
        } else {
            p->qSpeedAirX = +Q(3);
        }
    }

    p->qSpeedAirY = (p->qSpeedAirY < Q(0.5)) ? (p->qSpeedAirY + 24) : (p->qSpeedAirY - 24);

    if (gCameraState.targetBiasY > 0) {
        gCameraState.targetBiasY -= 2;
    } else if (gCameraState.targetBiasY < 0) {
        gCameraState.targetBiasY += 4;
    }
}






void PlayerTag_StartTailsCarryFlight(PlayerActor *p)
{
    u32 curMoveState;

    curMoveState = p->moveState;
    if (MOVE_FLAG_SPINNING & curMoveState) {
        p->moveState = curMoveState & ~MOVE_FLAG_SPINNING;
        Player_SetStandingHitbox(p);
    }
    p->moveScratch2.scratchHalves[0] = 0x186;
    p->identityBits.airActionPhase = 1;
    p->qSpeedAirY = 0;
    p->identityBits.animState = PAS_TAILS_FLY;
    PlayerBoost_Cancel(p);
    p->moveState = (p->moveState | (MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_SPECIAL_LOCOMOTION | MOVE_FLAG_IN_AIR)) & ~MOVE_FLAG_NO_AIR_CONTROL;
    ModPlayerState_Enter(p, "tails.fly_update");
}





/* Dead Knuckles/Tails C movement callbacks moved to Lua; PlayerPhys_GlideCheck kept for Lua bridge. */
PlayerPhysEvent PlayerPhys_GlideCheck(PlayerActor *p)
{
    u32 sp8;
    s32 temp_r0;
    s32 qWorldX, qWorldY;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if ((s32)((p->moveScratch.scratchBytes[0] + 0x40) << 0x18) <= 0) {
        p->moveState |= MOVE_FLAG_FACING_LEFT;
        temp_r0 = PlayerPhys_Sensor(0, p, NULL, &sp8, &ev);
        if (temp_r0 != (s32)sp8) {
            return PLAYER_PHYS_EV_GLIDE_DROP;
        }
        if (temp_r0 == 0) {
            return ev;
        }

        if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
            qWorldY = I(p->qWorldY);
            qWorldY -= 1;
            qWorldY -= p->spriteOffsetY;
            qWorldX = I(p->qWorldX);
            qWorldX -= 1;
            qWorldX -= p->spriteOffsetX;
            if (Terrain_ScanSurfaceDistance(qWorldY, qWorldX, p->layer, -8, NULL, Terrain_ProbeTileAngleAlongY) >= 0) {
                goto blk0;
            } else {
                goto blk;
            }
        } else {
            s32 qWorldX2, qWorldY2;
            qWorldY2 = I(p->qWorldY);
            qWorldY2 += 1;
            qWorldY2 += p->spriteOffsetY;
            qWorldX2 = I(p->qWorldX);
            qWorldX2 -= 1;
            qWorldX2 -= p->spriteOffsetX;
            if (Terrain_ScanSurfaceDistance(qWorldY2, qWorldX2, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY) >= 0) {
            blk0:
                p->qWorldX -= Q(temp_r0);
            } else {
                goto blk;
            }
        }
    } else {
        p->moveState &= ~MOVE_FLAG_FACING_LEFT;

        temp_r0 = PlayerPhys_Sensor(1, p, NULL, &sp8, &ev);
        if (temp_r0 == (s32)sp8) {
            if (temp_r0 != 0) {
                if (!(p->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
                    s32 qWorldX2, qWorldY2;
                    qWorldY2 = I(p->qWorldY);
                    qWorldY2 += 1;
                    qWorldY2 += p->spriteOffsetY;
                    qWorldX2 = I(p->qWorldX);
                    qWorldX2 += 1;
                    qWorldX2 += p->spriteOffsetX;
                    if (Terrain_ScanSurfaceDistance(qWorldY2, qWorldX2, p->layer, 8, NULL, Terrain_ProbeTileAngleAlongY) < 0) {
                    blk:
                        return PLAYER_PHYS_EV_GLIDE_DROP;
                    } else {
                        p->qWorldX += Q(temp_r0);
                    }
                } else {
                    p->qWorldX += Q(temp_r0);
                }
            }
        } else {
            goto blk;
        }
    }
    return ev;
}






























void Cheese_RequestAction(s16 requestedAction, PlayerActor *p)
{
    if ((gStageData.cheeseTask != NULL) && (p != NULL)) {
        ModCompanion_DispatchCommand(NULL, requestedAction, p);
    }
}


static void Task_CheeseLuaUpdate(void)
{
    ModCompanion_DispatchUpdate(NULL);
}































// TODO: Fake-match!


void Cheese_SpawnForCream(PlayerActor *p)
{
    const char *compId = ModChar_GetPlayerCompanion(p);
    if ((gStageData.cheeseTask == NULL) && ModCompanion_HasLua(compId)) {
        CheeseFollower *cheese;
        gStageData.cheeseTask = Tasks_Spawn(Task_CheeseLuaUpdate, sizeof(CheeseFollower), 0x3010U, 0U, Cheese_OnDestroy);
        cheese = TASK_PAYLOAD(gStageData.cheeseTask);
        memset(cheese, 0, sizeof(*cheese));
        cheese->qWorldX = p->qWorldX;
        cheese->qWorldY = p->qWorldY;
        cheese->player = p;
        cheese->lenderPlayer = NULL;
        ModCompanion_DispatchInit(compId, p);
    }
}

void Cheese_OnDestroy(TaskNode *t)
{
    (void)t;
    ModCompanion_OnTaskDestroy();
    gStageData.cheeseTask = NULL;
}











bool32 Player_HitboxOverlapsSprite(SpriteInstance *s, s32 worldX, s32 worldY, s16 hbIndex, PlayerActor *p, s16 playerHbIndex)
{
    s16 playerBox[4];
    PlayerDrawBlock *psiBody;
    SpriteInstanceHb2 *sprPlayer;
    s32 playerWorldX, playerWorldY;

    psiBody = p->bodyDraw;
    sprPlayer = &psiBody->s;
    if (p->moveState & MOVE_FLAG_DEAD) {
        return 0U;
    }

    if (s->hitboxSlots[hbIndex].index == -1) {
        return 0U;
    }

    if (psiBody->s.hitboxSlots[playerHbIndex].index == -1) {
        return 0U;
    }

    if (playerHbIndex == 0) {
        playerBox[0] = -p->spriteOffsetX;
        playerBox[1] = -p->spriteOffsetY;
        playerBox[2] = +p->spriteOffsetX;
        playerBox[3] = +p->spriteOffsetY;
    } else {
        playerBox[0] = sprPlayer->hitboxSlots[playerHbIndex].bounds.xMin;
        playerBox[1] = sprPlayer->hitboxSlots[playerHbIndex].bounds.yMin;
        playerBox[2] = sprPlayer->hitboxSlots[playerHbIndex].bounds.xMax;
        playerBox[3] = sprPlayer->hitboxSlots[playerHbIndex].bounds.yMax;
    }

    playerWorldX = I(p->qWorldX);
    playerWorldY = I(p->qWorldY);
    {
        int hangSlot = ModChar_StateSlot((int)p->identityBits.animState);
        if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                playerWorldY -= 32;
            } else {
                playerWorldY += 32;
            }
        }
    }

    if (DBOX_OVERLAP(worldX, worldY, s->hitboxSlots[hbIndex].bounds, playerWorldX, playerWorldY,
                     ((Rect16) { playerBox[0], playerBox[1], playerBox[2], playerBox[3] }))) {
        return TRUE;
    }

    return FALSE;
}

u32 Player_GetSpriteHitboxContact(SpriteInstance *s, s32 worldX, s32 worldY, s16 spriteHbIndex, PlayerActor *p, s16 playerHbIndex, u8 allowRisingLanding)
{
    s16 playerBox[4];
    SpriteInstanceHb2 *sprBody = &p->bodyDraw->s;

    if ((p->moveState & MOVE_FLAG_DEAD) || (s->hitboxSlots[spriteHbIndex].index == -1) || (p->bodyDraw->s.hitboxSlots[playerHbIndex].index == -1)) {
        return 0U;
    }

    if (playerHbIndex == 0) {
        playerBox[0] = -p->spriteOffsetX;
        playerBox[1] = -p->spriteOffsetY;
        playerBox[2] = +p->spriteOffsetX;
        playerBox[3] = +p->spriteOffsetY;
    } else {
        playerBox[0] = sprBody->hitboxSlots[playerHbIndex].bounds.xMin;
        playerBox[1] = sprBody->hitboxSlots[playerHbIndex].bounds.yMin;
        playerBox[2] = sprBody->hitboxSlots[playerHbIndex].bounds.xMax;
        playerBox[3] = sprBody->hitboxSlots[playerHbIndex].bounds.yMax;
    }

    return Player_CalcHitboxContact(s, spriteHbIndex, worldX, worldY, (Rect16 *)&playerBox, p, allowRisingLanding);
}

u32 Player_CollideSolidSprite(SpriteInstance *s, s32 worldX, s32 worldY, PlayerActor *p, u8 allowRisingLanding)
{
    s16 playerBox[4] = { -p->spriteOffsetX, -p->spriteOffsetY, +p->spriteOffsetX, +p->spriteOffsetY };
    s8 unusedByte;
    s32 wasStanding;
    u32 contact;
    u32 unusedFlags;

    wasStanding = 0;
    if ((s->hitboxSlots[0].index == -1) || (MOVE_FLAG_DEAD & p->moveState)) {
        return 0U;
    }
    if ((MOVE_FLAG_ON_ENTITY & p->moveState) && (p->touchedSprite == s)) {
        wasStanding = 1;
        p->moveState &= ~MOVE_FLAG_ON_ENTITY;
        p->moveState |= MOVE_FLAG_IN_AIR;
    }

    if (p->identityBits.animState == PAS_TAILS_FLY || p->identityBits.animState == PAS_TAILS_FLY_TURN || p->identityBits.animState == PAS_TAILS_FLY_TIRED || (p->identityBits.animState == PAS_CREAM_FLY)
        || (p->identityBits.animState == PAS_CREAM_FLY_TURN) || (p->identityBits.animState == PAS_CREAM_FLY_TIRED)) {
        allowRisingLanding = 1;
    }

    contact = Player_CalcHitboxContact(s, 0, worldX, worldY, (Rect16 *)&playerBox, p, allowRisingLanding);
    if (contact != 0) {
        if (0x10000 & contact) {
            p->moveState |= MOVE_FLAG_ON_ENTITY;
            p->moveState &= ~MOVE_FLAG_IN_AIR;
            p->touchedSprite = s;
            if ((wasStanding == 0) && (s == NULL)) {
                p->qSpeedGround = p->qSpeedAirX;
            }
        }
    } else if (wasStanding != 0) {
        if (!(MOVE_FLAG_ON_ENTITY & p->moveState)) {
            p->moveState &= ~MOVE_FLAG_PUSHING;
            p->moveState |= MOVE_FLAG_IN_AIR;
            p->touchedSprite = 0;
        }
    }
    return contact;
}

u32 Player_CalcHitboxContact(SpriteInstance *s, s16 hbIndex, s32 worldX, s32 worldY, Rect16 *playerBox, PlayerActor *p, u8 allowRisingLanding)
{
    s32 pushYBiased;
    s32 pushX;
    s32 midX;
    s32 midY;
    s32 playerX = I(p->qWorldX);
    s32 playerY = I(p->qWorldY);
    u32 contact = 0;
    {
        int hangSlot = ModChar_StateSlot((int)p->identityBits.animState);
        if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                playerY -= 32;
            } else {
                playerY += 32;
            }
        }
    }
    if (DBOX_OVERLAP(worldX, worldY, s->hitboxSlots[hbIndex].bounds, playerX, playerY, (*playerBox))) {
        s32 centerX = ((s->hitboxSlots[hbIndex].bounds.xMin + s->hitboxSlots[hbIndex].bounds.xMax) >> 1) + worldX;
        midY = worldY + ((s->hitboxSlots[hbIndex].bounds.yMin + s->hitboxSlots[hbIndex].bounds.yMax) >> 1);
        if (centerX <= playerX) {
            pushX = (worldX + s->hitboxSlots[hbIndex].bounds.xMax) - (playerBox->xMin + playerX);
            contact |= 0x40000;
        } else {
            pushX = (worldX + s->hitboxSlots[hbIndex].bounds.xMin) - (playerBox->xMax + playerX);
            contact |= 0x80000;
        }
        if (midY > playerY) {
            midY = (worldY + s->hitboxSlots[hbIndex].bounds.yMin) - (playerY + playerBox->yMax);
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                pushYBiased = MIN(midY - 2, 0);
                contact |= 0x20000;
            } else {
                pushYBiased = MIN(midY + 5, 0);
                contact |= 0x10000;
            }
        } else {
            midY = (worldY + s->hitboxSlots[hbIndex].bounds.yMax) - (playerY + playerBox->yMin);
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                pushYBiased = MAX(midY - 5, 0);
                contact |= 0x10000;
            } else {
                pushYBiased = MAX(midY + 2, 0);
                contact |= 0x20000;
            }
        }
        if (ABS(pushX) < ABS(pushYBiased)) {
            contact &= 0xC0000;
        } else {
            contact &= 0x30000;
            if (contact & 0x10000) {
                if ((p->qSpeedAirY < 0) && (allowRisingLanding == 0)) {
                    return 0;
                }
                if ((!(p->moveState & MOVE_FLAG_IN_AIR)) && ((p->rotation + 0x20) & 0x40)) {
                    p->qSpeedGround = 0;
                }
            }
        }
        contact |= ((pushX << 8) & 0xFF00) | (midY & 0xFF);
        if (contact & 0xC0000) {
            if (!(contact & 0xFF00)) {
                contact &= 0xFFF300FF;
            }
        } else {
            contact &= 0xFFFF00FF;
        }
        if (!(contact & 0x30000)) {
            contact &= 0xFFFFFF00;
        }
    }

    return contact;
}

bool32 Player_HurtOnSpriteHitbox(SpriteInstance *s, s32 worldX, s32 worldY, s16 hbIndex, PlayerActor *p)
{
    PlayerDrawBlock *psiBody = p->bodyDraw; // r7
    SpriteInstanceHb2 *sprBody = &psiBody->s;
    s16 playerBox[4] = { -p->spriteOffsetX, -p->spriteOffsetY, +p->spriteOffsetX, +p->spriteOffsetY };
    s16 playerWorldX;
    s16 playerWorldY;

    if (EntitiesManager_IsPlayerOutOfLocalPlay(p) == 0) {
        if ((s->hitboxSlots[hbIndex].index != -1) && (sprBody->hitboxSlots[0].index != -1)) {
            playerWorldX = I(p->qWorldX);
            playerWorldY = I(p->qWorldY);
            {
                int hangSlot = ModChar_StateSlot((int)p->identityBits.animState);
                if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
                    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                        playerWorldY -= 32;
                    } else {
                        playerWorldY += 32;
                    }
                }
            }

            if (DBOX_OVERLAP(worldX, worldY, s->hitboxSlots[hbIndex].bounds, playerWorldX, playerWorldY,
                             ((Rect16) { playerBox[0], playerBox[1], playerBox[2], playerBox[3] }))) {
                Player_TakeDamage(p);
                return 1U;
            }
        }
    }

    return FALSE;
}

bool32 Player_AttackHitboxOverlapsSprite(SpriteInstance *s, s32 worldX, s32 worldY, s16 hbIndex, PlayerActor *p)
{
    PlayerDrawBlock *psiBody = p->bodyDraw; // r7
    SpriteInstanceHb2 *sprBody = &psiBody->s;
    s32 playerWorldX;
    s32 playerWorldY;

    if (!(p->moveState & MOVE_FLAG_DEAD)) {
        if ((s->hitboxSlots[hbIndex].index != -1) && (sprBody->hitboxSlots[1].index != -1)) {
            if (DBOX_OVERLAP(worldX, worldY, s->hitboxSlots[hbIndex].bounds, I(p->qWorldX), I(p->qWorldY), sprBody->hitboxSlots[1].bounds)) {
                return 1U;
            }
        }
    }

    return FALSE;
}

bool32 Player_HitboxesOverlapPlayer(PlayerActor *playerA, s16 hbIndexA, PlayerActor *playerB, s16 hbIndexB)
{
    s16 boxB[4];
    s16 boxA[4];
    PlayerDrawBlock *psiBodyA;
    PlayerDrawBlock *psiBodyB;
    SpriteInstanceHb2 *sprBodyA;
    SpriteInstanceHb2 *sprBodyB;

    psiBodyB = playerB->bodyDraw;
    sprBodyB = &psiBodyB->s;
    psiBodyA = playerA->bodyDraw;
    sprBodyA = &psiBodyA->s;
    if (playerB->moveState & MOVE_FLAG_DEAD) {
        return FALSE;
    }
    if (sprBodyA->hitboxSlots[hbIndexA].index == -1) {
        return FALSE;
    }

    if (psiBodyB->s.hitboxSlots[hbIndexB].index == -1) {
        return FALSE;
    }

    if (hbIndexB == 0) {
        boxB[0] = -playerB->spriteOffsetX;
        boxB[1] = -playerB->spriteOffsetY;
        boxB[2] = +playerB->spriteOffsetX;
        boxB[3] = +playerB->spriteOffsetY;
    } else {
        boxB[0] = sprBodyB->hitboxSlots[hbIndexB].bounds.xMin;
        boxB[1] = sprBodyB->hitboxSlots[hbIndexB].bounds.yMin;
        boxB[2] = sprBodyB->hitboxSlots[hbIndexB].bounds.xMax;
        boxB[3] = sprBodyB->hitboxSlots[hbIndexB].bounds.yMax;
    }

    if (hbIndexA == 0) {
        boxA[0] = -playerA->spriteOffsetX;
        boxA[1] = -playerA->spriteOffsetY;
        boxA[2] = +playerA->spriteOffsetX;
        boxA[3] = +playerA->spriteOffsetY;
    } else {
        boxA[0] = sprBodyA->hitboxSlots[hbIndexA].bounds.xMin;
        boxA[1] = sprBodyA->hitboxSlots[hbIndexA].bounds.yMin;
        boxA[2] = sprBodyA->hitboxSlots[hbIndexA].bounds.xMax;
        boxA[3] = sprBodyA->hitboxSlots[hbIndexA].bounds.yMax;
    }

    if (DBOX_OVERLAP(I(playerA->qWorldX), I(playerA->qWorldY), ((Rect16) { boxA[0], boxA[1], boxA[2], boxA[3] }), I(playerB->qWorldX),
                     I(playerB->qWorldY), ((Rect16) { boxB[0], boxB[1], boxB[2], boxB[3] }))) {
        return TRUE;
    }

    return FALSE;
}

s32 Player_CalcPlayerContact(PlayerActor *playerA, s16 hbIndexA, PlayerActor *playerB, s16 hbIndexB)
{
    s16 rectB[4];
    s16 rectA[4];
    SpriteInstanceHb2 *sprBodyA;
    SpriteInstanceHb2 *sprBodyB;
    s32 playerAWorldX;
    s32 playerBWorldX;
    s32 playerAWorldY;
    s32 playerBWorldY;
    s32 sideFlag;
    s32 dy;
    s32 dx;
    s32 result;
    s32 byteMaskFF00;

    sprBodyB = &playerB->bodyDraw->s;
    sprBodyA = &playerA->bodyDraw->s;
    result = 0;

    if (playerB->moveState & MOVE_FLAG_DEAD) {
        return result;
    }
    if (sprBodyA->hitboxSlots[hbIndexA].index == -1) {
        return result;
    }

    if (sprBodyB->hitboxSlots[hbIndexB].index == -1) {
        return result;
    }

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (hbIndexB == 0) {
            rectB[0] = -playerB->spriteOffsetX;
            rectB[1] = -playerB->spriteOffsetY;
            rectB[2] = +playerB->spriteOffsetX;
            rectB[3] = +playerB->spriteOffsetY;
        } else {
            rectB[0] = sprBodyB->hitboxSlots[hbIndexB].bounds.xMin;
            rectB[1] = sprBodyB->hitboxSlots[hbIndexB].bounds.yMin;
            rectB[2] = sprBodyB->hitboxSlots[hbIndexB].bounds.xMax;
            rectB[3] = sprBodyB->hitboxSlots[hbIndexB].bounds.yMax;
        }

        if (hbIndexA != 0) {
            rectA[0] = sprBodyA->hitboxSlots[hbIndexA].bounds.xMin;
            rectA[1] = sprBodyA->hitboxSlots[hbIndexA].bounds.yMin;
            rectA[2] = sprBodyA->hitboxSlots[hbIndexA].bounds.xMax;
            rectA[3] = sprBodyA->hitboxSlots[hbIndexA].bounds.yMax;
        } else {
            rectA[0] = -playerA->spriteOffsetX;
            rectA[1] = -playerA->spriteOffsetY;
            rectA[2] = +playerA->spriteOffsetX;
            rectA[3] = +playerA->spriteOffsetY;
        }
    } else {
        rectB[0] = -playerB->spriteOffsetX;
        rectB[1] = -playerB->spriteOffsetY;
        rectB[2] = +playerB->spriteOffsetX;
        rectB[3] = +playerB->spriteOffsetY;

        rectA[0] = -playerA->spriteOffsetX;
        rectA[1] = -playerA->spriteOffsetY;
        rectA[2] = +playerA->spriteOffsetX;
        rectA[3] = +playerA->spriteOffsetY;
    }

    playerBWorldX = I(playerB->qWorldX);
    playerBWorldY = I(playerB->qWorldY);
    playerAWorldX = I(playerA->qWorldX);
    playerAWorldY = I(playerA->qWorldY);

    if (DBOX_OVERLAP(playerAWorldX, playerAWorldY, ((Rect16) { rectA[0], rectA[1], rectA[2], rectA[3] }), playerBWorldX, playerBWorldY,
                     ((Rect16) { rectB[0], rectB[1], rectB[2], rectB[3] }))) {
        s32 middleX = playerAWorldX + ((rectA[0] + rectA[2]) >> 1);
        s32 middleY = playerAWorldY + ((rectA[1] + rectA[3]) >> 1);
        if ((middleX) <= playerBWorldX) {
            dx = (playerAWorldX + rectA[2]) - (playerBWorldX + rectB[0]);
            sideFlag = 0x40000;
        } else {
            dx = (playerAWorldX + rectA[0]) - (playerBWorldX + rectB[2]);
            sideFlag = 0x80000;
        }
        result |= sideFlag;

        if (middleY > playerBWorldY) {
            dy = (rectA[1] + playerAWorldY) - (rectB[3] + playerBWorldY);
            if ((playerB->moveState & MOVE_FLAG_GRAVITY_FLIPPED)) {
                result = result | 0x20000;
            } else {
                result = result | 0x10000;
            }
        } else {
            dy = (rectA[3] + playerAWorldY) - (rectB[1] + playerBWorldY);
            if (playerB->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                result = result | 0x10000;
            } else {
                result = result | 0x20000;
            }
        }

        if (ABS(dx) < ABS(dy)) {
            result = (result & 0xC0000) | (((dx << 8) & (byteMaskFF00 = 0xFF00)) | (dy & 0xFF));
        } else {
            result = (result & 0x30000) | (((dx << 8) & (byteMaskFF00 = 0xFF00)) | (dy & 0xFF));
        }

        if (0xC0000 & result) {
            sideFlag = result;
            sideFlag &= byteMaskFF00;
            if (!(sideFlag)) {
                result &= 0xFFF300FF;
            }
        } else {
            result &= 0xFFFF00FF;
        }
        if (0x30000 & result) {
            if (!(0xFF & result)) {
                result &= 0xFFFCFF00;
            }
        } else {
            result &= 0xFFFFFF00;
        }
    }
    return result;
}

void PlayerCollision_DetachFromSprite(SpriteInstance *s, PlayerActor *p)
{
    if (s->hitboxSlots[0].index != HITBOX_SLOT_EMPTY) {
        if (!(MOVE_FLAG_DEAD & p->moveState)) {
            if ((MOVE_FLAG_ON_ENTITY & p->moveState) && (p->touchedSprite == s)) {
                p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                p->moveState |= MOVE_FLAG_IN_AIR;
                p->touchedSprite = NULL;
            }
        }
    }
}

void Player_InflictDamage(PlayerActor *p) { Player_TakeDamage(p); }
