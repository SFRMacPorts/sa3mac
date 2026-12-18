/*
 * Shared stage/entity helpers retained from badnik_common.c for external callers
 * (src/game/sa3/itembox.c, special_key.c, blue_red_button.c, and mod_enemies.c).
 * Legacy enemy-only collision helpers moved into src/platform/shared/mod_enemies.c.
 */

#include "global.h"
#include "core.h"
#include "trig.h"
#include "game/ring_burst.h" // gRingBurstTask
#include "lib/m4a/m4a.h"
#include "game/badnik_common.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/interactables/bonus_game_enemies.h"
#include "constants/animations.h"
#include "constants/songs.h"
#include "constants/move_states.h"

typedef struct BadnikRingDrop {
    /* 0x00 */ u8 reserved00;
    /* 0x02 */ u16 regionX;
    /* 0x04 */ u16 regionY;
    /* 0x08 */ s32 qWorldX;
    /* 0x0C */ s32 qWorldY;
    /* 0x10 */ PlayerActor *p;
} BadnikRingDrop;

typedef struct BadnikExplosion {
    /* 0x00 */ u8 pad00[0x4];
    /* 0x04 */ u8 noReward;
    /* 0x05 */ u8 rewardSpawned;
    /* 0x06 */ u16 regionX;
    /* 0x08 */ u16 regionY;
    /* 0x0A */ s16 reserved0A;
    /* 0x0C */ s32 qWorldX;
    /* 0x10 */ s32 qWorldY;
    /* 0x14 */ PlayerActor *p;
    /* 0x18 */ SpriteInstance s;
    HitboxSlot extraHitboxes[15];
} BadnikExplosion;

static void BadnikRingDrop_TaskSpawn(void);
static void BadnikExplosion_InitSprite(BadnikExplosion *explosion);
static void BadnikExplosion_TaskAnimate(void);
static void BadnikRingDrop_OnDestroy(struct TaskNode *t);
bool32 Badnik_IsInActiveRange(s32 worldX, s32 worldY, s32 spriteX, s32 spriteY);
static AnimStepResult BadnikExplosion_UpdateSprite(BadnikExplosion *explosion);
static void BadnikExplosion_OnDestroy(struct TaskNode *t);

static inline void BadnikRingDrop_CreateInline(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, PlayerActor *p)
{
    if (p != 0) {
        BadnikRingDrop *drop = TASK_PAYLOAD(Tasks_Spawn(BadnikRingDrop_TaskSpawn, sizeof(BadnikRingDrop), 0x4040U, 0U, BadnikRingDrop_OnDestroy));
        drop->reserved00 = 0;
        drop->p = p;
        drop->qWorldX = qWorldX;
        drop->qWorldY = qWorldY;
        drop->regionX = regionX;
        drop->regionY = regionY;
    }
}

static void BadnikRingDrop_TaskSpawn(void)
{
    s32 speedShift;
    s32 shiftAmount;
    PlayerActor *p;
    u8 i;
    s32 qLaunchVelY = 0;
    RingBurstContext *burst = TASK_PAYLOAD(gRingBurstTask);
    RingBurstParticle *particle = &burst->particles[0];
    BadnikRingDrop *drop = TASK_PAYLOAD(gRunningTask);
    s32 angleState = 0x478;
    u8 slotIndex = 0;

    for (i = 0; i < 32; i++, particle++) {
        if (particle->framesLeft != 0) {
            if (i == 0x1F) {
                slotIndex = 0;
                break;
            }
        } else {
            slotIndex = i;
            break;
        }
    }
    burst->gravityFlipped = ((drop->p->moveState >> 16) & 0x1);
    p = drop->p;

    if (p->layer > 1U) {
        particle->layer = 1;
    } else {
        particle->layer = p->layer;
    }

    particle->framesLeft = 0xB4U;
    particle->qWorldX = Q(WORLD_FROM_REGION_PX(I(drop->qWorldX), drop->regionX));
    particle->qWorldY = Q(WORLD_FROM_REGION_PX(I(drop->qWorldY), drop->regionY));

    if (angleState >= 0) {
        speedShift = I(angleState);
        if (speedShift > 5) {
            shiftAmount = (-speedShift) + 9;
        } else {
            shiftAmount = speedShift;
        }
        qLaunchVelY = COS((0xFF & angleState) * 4) >> shiftAmount;
        qLaunchVelY = qLaunchVelY - (qLaunchVelY >> 1);
    }

    particle->qVelX = 0;
    particle->qVelY = qLaunchVelY;
    if (drop->p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        particle->qVelY = -particle->qVelY;
    }

    particle->phaseFlags = slotIndex % 4u;
    Tasks_Kill(gRunningTask);
}

static void BadnikExplosion_InitSprite(BadnikExplosion *explosion)
{
    SpriteInstance *s = &explosion->s;
    s->animId = ANIMATION_ITEM_BOX_CLOUD_EFFECT;
    s->variant = 0;
    s->lastVariantId = -1;
    s->x = I(explosion->qWorldX) - gCameraState.x;
    s->y = I(explosion->qWorldY) - gCameraState.y;
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(18);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
}

static void BadnikExplosion_TaskAnimate(void)
{
    BadnikExplosion *explosion = TASK_PAYLOAD(gRunningTask);
    s16 worldX = I(explosion->qWorldX);
    s16 worldY = I(explosion->qWorldY);
    s16 qWorldX = WORLD_FROM_REGION_PX(worldX, explosion->regionX);
    s16 qWorldY = WORLD_FROM_REGION_PX(worldY, explosion->regionY);

    if ((gStageData.act != 7) && (gStageData.act != 9) && (explosion->noReward == 0 && explosion->rewardSpawned == 0)) {
        u16 regionX = *((vu16 *)&explosion->regionX);
        u16 regionY = *((vu16 *)&explosion->regionY);

        if (explosion->p != NULL) {
            BadnikRingDrop_CreateInline(explosion->qWorldX, explosion->qWorldY, regionX, regionY, explosion->p);
        }

        explosion->rewardSpawned = 1;
    } else if ((gStageData.act == 9) && (explosion->noReward == 0 && explosion->rewardSpawned == 0)) {
        BonusFlower_Create(qWorldX, qWorldY, explosion->p->identityBits.character);
        explosion->rewardSpawned = 1;
    }

    if (BadnikExplosion_UpdateSprite(explosion) == ANIM_STEP_FINISHED) {
        Tasks_Kill(gRunningTask);
    }
}

bool32 Badnik_IsHitByCheese(SpriteInstance *s)
{
    u16 absWidth0;
    u16 absHeight0;
    u16 absWidth1;
    u16 absHeight1;
    CheeseFollower *cheese;
    bool32 result;
    SpriteInstanceHb2 *sprCheese;

    cheese = TASK_PAYLOAD(gStageData.cheeseTask);
    sprCheese = &cheese->s;
    result = 0;
    if (!(CMS_ATTACKING & cheese->moveState)) {
        return FALSE;
    }

    absWidth0 = ABS(s->hitboxSlots[0].bounds.xMin - s->hitboxSlots[0].bounds.xMax);
    absHeight0 = ABS(s->hitboxSlots[0].bounds.yMin - s->hitboxSlots[0].bounds.yMax);
    absWidth1 = ABS(sprCheese->hitboxSlots[1].bounds.xMin - sprCheese->hitboxSlots[1].bounds.xMax);
    absHeight1 = ABS(sprCheese->hitboxSlots[1].bounds.yMin - sprCheese->hitboxSlots[1].bounds.yMax);

    if ((absWidth0 != 0) || (absHeight0 != 0)) {
        if (((s->x <= sprCheese->x && (s->x + absWidth0) >= sprCheese->x)
             || (s->x >= sprCheese->x && (sprCheese->x + absWidth1) >= s->x))
            && ((s->y <= sprCheese->y && (s->y + absHeight0) >= sprCheese->y)
                || (s->y >= sprCheese->y && (sprCheese->y + absHeight1) >= s->y))) {
            result = 1;
        }
    }
    return result;
}

PlayerActor *Badnik_GetPlayer(u8 pid)
{
    PlayerActor *p = NULL;

    if (pid == PLAYER_SLOT_A) {
        p = PLAYER_FROM_SLOT_A(pid);
    } else {
        p = PLAYER_FROM_SLOT_A(PLAYER_SLOT_A);
        if (p->identityBits.inputSource == 1) {
            p = &gPlayers[p->identityBits.partnerIndex];
        }
    }
    return p;
}

void Badnik_SnapToFloor(PointS32 *qPos, PointS32 *qLinkedPos, u16 region[2], s8 *lastFloorDist)
{
    s8 floorDist = 0;

    s32 worldX = I(qPos->x);
    s32 worldY = I(qPos->y);

    if (region != NULL) {
        worldX += WORLD_FROM_REGION_PX(0, region[0]);
        worldY += WORLD_FROM_REGION_PX(0, region[1]);
    }

    floorDist = Terrain_MeasureTileDistanceAngle(worldY, worldX, 1, 8, NULL, Terrain_ProbeTileAngleAlongY);
    if ((*lastFloorDist != 1) || (floorDist != -1) || ((s8)Terrain_MeasureTileDistanceAngle(worldY - 1, worldX, 1, 8, NULL, Terrain_ProbeTileAngleAlongY) != 1)) {
        *lastFloorDist = floorDist;
        qPos->y += Q(floorDist);

        if (qLinkedPos != NULL) {
            qLinkedPos->y += Q(floorDist);
        }
    }
}

void Badnik_SnapToCeiling(PointS32 *qPos, PointS32 *qLinkedPos, u16 region[2], s8 *lastCeilDist)
{
    s8 ceilDist = 0;

    s32 worldX = I(qPos->x);
    s32 worldY = I(qPos->y);

    if (region != NULL) {
        worldX += WORLD_FROM_REGION_PX(0, region[0]);
        worldY += WORLD_FROM_REGION_PX(0, region[1]);
    }

    ceilDist = Terrain_MeasureTileDistanceAngle(worldY, worldX, 1, -8, NULL, Terrain_ProbeTileAngleAlongY);
    if ((*lastCeilDist != 1) || (ceilDist != -1) || ((s8)Terrain_MeasureTileDistanceAngle(worldY + 1, worldX, 1, -8, NULL, Terrain_ProbeTileAngleAlongY) != 1)) {
        *lastCeilDist = ceilDist;
        qPos->y -= Q(ceilDist);

        if (qLinkedPos != NULL) {
            qLinkedPos->y -= Q(ceilDist);
        }
    }
}

void BadnikExplosion_Create(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, u8 noReward, PlayerActor *p)
{
    BadnikExplosion *explosion = TASK_PAYLOAD(Tasks_Spawn(BadnikExplosion_TaskAnimate, sizeof(BadnikExplosion), 0x4040U, 0U, BadnikExplosion_OnDestroy));
    explosion->reserved0A = 60;
    explosion->qWorldX = qWorldX;
    explosion->qWorldY = qWorldY;
    explosion->regionX = regionX;
    explosion->regionY = regionY;
    explosion->p = p;
    explosion->noReward = noReward;
    explosion->rewardSpawned = 0;
    BadnikExplosion_InitSprite(explosion);
    if (noReward == 0) {
        m4aSongNumStart(SFX_POOF);
    }
}

void BadnikRingDrop_Create(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, PlayerActor *p)
{
    if (p != 0) {
        BadnikRingDrop *drop = TASK_PAYLOAD(Tasks_Spawn(BadnikRingDrop_TaskSpawn, sizeof(BadnikRingDrop), 0x4040U, 0U, BadnikRingDrop_OnDestroy));
        drop->reserved00 = 0;
        drop->p = p;
        drop->qWorldX = qWorldX;
        drop->qWorldY = qWorldY;
        drop->regionX = regionX;
        drop->regionY = regionY;
    }
}

static void BadnikRingDrop_OnDestroy(TaskNode *t) { }

bool32 Badnik_IsInActiveRange(s32 worldX, s32 worldY, s32 spriteX, s32 spriteY)
{
    worldX -= gCameraState.x;
    worldY -= gCameraState.y;

    // TODO: Cam-range macro
    if ((((u32)(worldX + (STAGE_REGION_PX / 2)) > (DISPLAY_WIDTH + 256)) || ((s32)(worldY + (STAGE_REGION_PX / 2)) < 0)
         || (worldY > (DISPLAY_HEIGHT + 128)))
        && (((u32)(spriteX + (STAGE_REGION_PX / 2)) > (DISPLAY_WIDTH + 256)) || ((s32)(spriteY + (STAGE_REGION_PX / 2)) < 0)
            || ((s32)spriteY > (DISPLAY_HEIGHT + 128)))) {
        return FALSE;
    }
    return TRUE;
}

static AnimStepResult BadnikExplosion_UpdateSprite(BadnikExplosion *explosion)
{
    SpriteInstance *s;
    s32 acmdRes;

    s = &explosion->s;
    s->x = WORLD_FROM_REGION_PX(I(explosion->qWorldX), explosion->regionX) - gCameraState.x;
    s->y = WORLD_FROM_REGION_PX(I(explosion->qWorldY), explosion->regionY) - gCameraState.y;
    acmdRes = SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
    return acmdRes;
}

static void BadnikExplosion_OnDestroy(TaskNode *t) { }
