#include "global.h"
#include "core.h"
#include "trig.h"
#include "lib/m4a/m4a.h"
#include "game/ring_burst.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/rings_manager.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/terrain_collision.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "platform/shared/mod_characters.h"
#include "constants/animations.h"

void RingBurst_TaskSinglePlayer(void);
void RingBurst_TaskMultiplayer(void);
void RingBurst_TaskSinglePak(void);
void RingBurst_OnDestroy(struct TaskNode *t);

void RingBurst_StepNormalGravity(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY);
void RingBurst_StepFlippedGravity(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY);
void RingBurst_DrawParticle(RingBurstContext *ctx, RingBurstParticle *particle, s32 screenX, s32 screenY);
void RingBurst_TryCollect(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY);

// TODO: We might be able to match without these?
static inline s32 RingBurst_GetCameraX() { return gCameraState.x; }
static inline s32 RingBurst_GetCameraY() { return gCameraState.y; }

struct TaskNode *gRingBurstTask = NULL;

void RingBurst_CreateTask(void)
{
    s16 unusedPad;
    struct TaskNode *t;
    struct TaskNode **pt;
    RingBurstContext *ctx;
    SpriteInstance *s;
    u8 *unusedTiles;
    void (*unusedTaskMain)(void);
    RingBurstParticle *particles;

    // NOTE: The way this is written is necesary for matching... might've been a macro?
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
            pt = &gRingBurstTask;
            *pt = t = Tasks_Spawn(RingBurst_TaskSinglePlayer, sizeof(RingBurstContext), 0x2001U, 0U, RingBurst_OnDestroy);
        } else {
            pt = &gRingBurstTask;
            *pt = t = Tasks_Spawn(RingBurst_TaskMultiplayer, sizeof(RingBurstContext), 0x2001U, 0U, RingBurst_OnDestroy);
        }
    } else {
        pt = &gRingBurstTask;
        *pt = t = Tasks_Spawn(RingBurst_TaskSinglePak, sizeof(RingBurstContext), 0x2001U, 0U, RingBurst_OnDestroy);
    }
    ctx = TASK_PAYLOAD(t);
    s = &ctx->s;
    s->x = 0;
    s->y = 0;
    if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
    } else {
    }
    s->oamOrderBits = 0x400;
    s->animId = ANIMATION_RING;
    s->variant = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x20;
    s->frameFlags = 0x41200;
    ctx->checkCeiling = 0;
    ctx->pickupMaxFramesLeft = 0x94;
    ctx->qGravity = 0x12;
    ctx->gravityFlipped = 0;

    particles = &ctx->particles[0];
    DmaFill16(3, 0, particles, sizeof(ctx->particles));
}

void RingBurst_ScatterFromPlayer(PlayerActor *p, s16 ringCount)
{
    RingBurstContext *ctx;
    RingBurstParticle *particle;
    s32 qVelX;
    s32 qVelY;
    s32 speedShift;
    s32 spawned;
    s32 shiftAmount;
    s32 angleState;
    s32 slot;

    ctx = TASK_PAYLOAD(gRingBurstTask);
    particle = ctx->particles;
    qVelX = 0;
    qVelY = 0;
    if (ringCount == 0) {
        return;
    }
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        if ((&gPlayers[gStageData.playerIndex] == p) || (gStageData.playerIndex == p->identityBits.partnerIndex)) {
            gStageData.ringCount = 0;
        }
    } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        gStageData.ringCount = 0;
    }

    if (PLAY_MODE_IS_LINKED_NO_COOP(ACTIVE_PLAY_MODE)) {
        ringCount = (ringCount > 0x10) ? 0x10 : ringCount;
    } else {
        ringCount = (ringCount > 0x20) ? 0x20 : ringCount;
    }
    {
        /* R8: the player's ring_loss sound; started for any player, as the game does */
        u16 ringLossCue = ModChar_SoundCue(p, MOD_SND_RING_LOSS, SFX_LOST_RINGS);
        if (ringLossCue != 0) {
            m4aSongNumStart(ringLossCue);
        }
    }

    angleState = 0x488;
    ctx->gravityFlipped = BIT_EXTRACT(p->moveState, 16);
    for (slot = 0, spawned = 0; slot < RING_BURST_MAX_PARTICLES; slot++, particle++) {
        if (particle->framesLeft == 0) {
            particle->framesLeft = RING_BURST_LIFETIME_FRAMES;
            particle->layer = (u16)p->layer;
            particle->qWorldX = p->qWorldX;
            particle->qWorldY = p->qWorldY;
            if (angleState >= 0) {
                speedShift = angleState >> 8;
                if (speedShift > 5) {
                    shiftAmount = -speedShift;
                    shiftAmount += 9;
                } else {
                    shiftAmount = speedShift;
                }
                speedShift = shiftAmount;
                qVelX = SIN((0xFF & angleState) * 4) >> speedShift;
                qVelY = COS((0xFF & angleState) * 4) >> speedShift;
                qVelX = qVelX - (qVelX >> 2);
                qVelY = qVelY - (qVelY >> 2);
                angleState = (angleState + 0x10) | 0x80;
            }

            particle->qVelX = qVelX;
            particle->qVelY = qVelY;
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                particle->qVelY = -particle->qVelY;
            }
            angleState = 0 - angleState;
            qVelX = 0 - qVelX;
            particle->phaseFlags = 0;
            if (!(LCG_NEXT_U32() & 0x10000)) {
                particle->phaseFlags = 4;
            }
            particle->phaseFlags |= spawned & 3;
            if (++spawned >= ringCount)
                break;
        }
    }
}

void RingBurst_StepNormalGravity(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY)
{
    s16 qVelY;
    s32 floorDist;
    s32 ceilingDist;
    s32 qGravity;
    s32 qNewY;
    u16 unusedVelBits;

    qGravity = ctx->qGravity;
    qVelY = particle->qVelY;
    if ((s32)qVelY > 0) {
        if (!(7 & particle->phaseFlags)) {
            floorDist = Terrain_MeasureTileDistance(worldY, worldX, (s32)(s16)particle->layer, 8, Terrain_ProbeTileAlongY);
            if (floorDist <= 0) {
                qNewY = particle->qWorldY + (floorDist << 8);
                particle->qWorldY = qNewY;
                particle->qVelY = (particle->qVelY >> 2) - particle->qVelY; // *= -75%
            }
        }
    } else if (((s32)qVelY < 0) && (1 & (u16)ctx->checkCeiling) && !(7 & particle->phaseFlags)) {
        ceilingDist = Terrain_MeasureTileDistance(worldY - 0x10, worldX, (s32)(s16)particle->layer, -8, Terrain_ProbeTileAlongY);
        if (ceilingDist <= 0) {
            qNewY = particle->qWorldY - (ceilingDist << 8);
        block_9:
            particle->qWorldY = qNewY;
            particle->qVelY = (particle->qVelY >> 2) - particle->qVelY; // *= -75%
        }
    }
    particle->qVelY += qGravity;
}

void RingBurst_StepFlippedGravity(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY)
{
    s32 ceilingDist;
    s32 floorDist;
    u16 velBitsUp;
    u16 velBitsDown;
    s32 qGravity = ctx->qGravity;

    if (((s32)particle->qVelY < 0) && !(7 & particle->phaseFlags)) {
        ceilingDist = Terrain_MeasureTileDistance(worldY - 0x10, worldX, (s32)(s16)particle->layer, -8, Terrain_ProbeTileAlongY);
        if (ceilingDist <= 0) {
            particle->qWorldY -= ceilingDist << 8;
            velBitsUp = (u16)particle->qVelY;
            particle->qVelY = ((s32)(velBitsUp << 0x10) >> 0x12) - velBitsUp;
        }
    }
    if ((1 & (u16)ctx->checkCeiling) && ((s32)particle->qVelY > 0) && !(7 & particle->phaseFlags)) {
        floorDist = Terrain_MeasureTileDistance(worldY, worldX, (s32)(s16)particle->layer, 8, Terrain_ProbeTileAlongY);
        if (floorDist <= 0) {
            particle->qWorldY += floorDist << 8;
            velBitsDown = (u16)particle->qVelY;
            particle->qVelY = ((s32)(velBitsDown << 0x10) >> 0x12) - velBitsDown;
        }
    }
    particle->qVelY -= qGravity;
}

void RingBurst_DrawParticle(RingBurstContext *ctx, RingBurstParticle *particle, s32 screenX, s32 screenY)
{
    /* the view the player has, with the game's margins (x -7..W+7, y -7..H+7); at 240x160 this is the GBA's
     * 255 and 0xA8 (RING_FIX_PLAN.md 1.2) */
    if (((u32)(screenX + 7) < (u32)DISPLAY_WIDTH + 15) && (screenY > -8) && (screenY < DISPLAY_HEIGHT + 8) && (((u32)particle->framesLeft > 0x1FU) || !(gStageData.timer & 2))) {
        ctx->s.oamFirstSlot = OAM_INDEX_NONE;
        ctx->s.x = screenX;
        ctx->s.y = (s16)screenY;
        SpriteDraw_Emit(&ctx->s);
    }
}

void RingBurst_TryCollect(RingBurstContext *ctx, RingBurstParticle *particle, s32 worldX, s32 worldY)
{
    s32 pickupMaxFrames;
    PlayerActor *p;
    PlayerDrawBlock *bodyInfo;
    s32 unusedDist;
    s32 hitboxTop;
    s32 ringTop;
    s32 unusedRingTop;
    s8 unusedEdge;
    u32 unusedMask;
    s16 pid;
    u8 unusedIndex;
    u8 unusedFlag;

    pickupMaxFrames = (s32)(u16)ctx->pickupMaxFramesLeft;
    for (pid = 0; pid < 2; pid++) {
        p = PLAYER_FROM_SLOT_A(pid);
        bodyInfo = p->bodyDraw;
        if (((p->identityBits.inputSource != 2) || !(gPlayers[p->identityBits.partnerIndex].moveState & MOVE_FLAG_DEAD)) && ((s32)particle->framesLeft <= pickupMaxFrames)
            && ((p->identityBits.animState != PAS_HURT) || (p->hurtGraceFrames == 0)) && !(p->moveState & MOVE_FLAG_DEAD)) {
            Rect16 *hitbox = &bodyInfo->s.hitboxSlots[0].bounds;
            if ((worldX - 8) <= (I(p->qWorldX) + hitbox->xMin)) {
                if ((worldX + 8) < (I(p->qWorldX) + hitbox->xMin)) {
                    if ((worldX - 8) < (I(p->qWorldX) + hitbox->xMin)) {
                        continue;
                    }
                } else {
                    goto block_14;
                }
            }
            if (((I(p->qWorldX) + hitbox->xMin) + (hitbox->xMax - hitbox->xMin)) >= (worldX - 8)) {
            block_14:
                ringTop = worldY - 0x10;
                hitboxTop = ((s32)p->qWorldY >> 8) + hitbox->yMin;
                if (ringTop <= hitboxTop) {
                    if (worldY < hitboxTop) {
                        if (ringTop < hitboxTop) {
                            continue;
                        }
                    } else {
                        goto block_18;
                    }
                }
            block_17:
                if ((s32)(hitboxTop + (hitbox->yMax - hitbox->yMin)) >= ringTop) {
                block_18:
                    Rings_SpawnCollectFx((s16)worldX, (s16)worldY);
                    if ((pid == 0) || ((p->identityBits.inputSource == 2)) || (p->identityBits.inputSource == 5)) {
                        StageStats_AddRings(1);
                    }
                    particle->framesLeft = 1;
                    return;
                }
            }
        }
    }
}

void RingBurst_UpdateSinglePlayerFlipped(void)
{
    RingBurstParticle *particle;
    s32 screenX;
    s32 unusedWorldY;
    s32 worldY;
    s32 unusedWorldX;
    s32 worldX;
    s32 screenY;
    s32 slot;
    u16 prevPhaseFlags;
    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);

    particle = ctx->particles;
    SpriteAnim_Step(&ctx->s);

    for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); particle++, slot++) {
        if (particle->framesLeft != 0) {
            particle->qWorldX += particle->qVelX;
            particle->qWorldY += particle->qVelY;
            worldX = I(particle->qWorldX);
            worldY = I(particle->qWorldY);
            screenX = worldX - RingBurst_GetCameraX();
            screenY = worldY - RingBurst_GetCameraY();
            RingBurst_TryCollect(ctx, particle, worldX, worldY);
            RingBurst_StepFlippedGravity(ctx, particle, worldX, worldY);
            RingBurst_DrawParticle(ctx, particle, screenX, screenY);
            prevPhaseFlags = particle->phaseFlags;
            particle->phaseFlags = (particle->phaseFlags & ~3) | ((particle->phaseFlags + 1) & 3);
            particle->framesLeft -= 1;
        }
    }
}

void RingBurst_UpdateSinglePlayerNormal()
{
    RingBurstParticle *particle;
    s32 screenX;
    s32 unusedWorldY;
    s32 worldY;
    s32 unusedWorldX;
    s32 worldX;
    s32 screenY;
    s32 slot;
    u16 prevPhaseFlags;

    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);

    particle = ctx->particles;
    SpriteAnim_Step(&ctx->s);

    for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); slot++, particle++) {
        if (particle->framesLeft != 0) {
            particle->qWorldX += particle->qVelX;
            particle->qWorldY += particle->qVelY;
            worldX = I(particle->qWorldX);
            worldY = I(particle->qWorldY);
            screenX = worldX - RingBurst_GetCameraX();
            screenY = worldY - RingBurst_GetCameraY();
            RingBurst_TryCollect(ctx, particle, worldX, worldY);
            RingBurst_StepNormalGravity(ctx, particle, worldX, worldY);
            RingBurst_DrawParticle(ctx, particle, screenX, screenY);
            prevPhaseFlags = particle->phaseFlags;
            particle->phaseFlags = (particle->phaseFlags & ~3) | ((particle->phaseFlags + 1) & 3);
            particle->framesLeft -= 1;
        }
    }
}

void RingBurst_UpdateMultiplayerFlipped()
{
    RingBurstParticle *particle;
    s32 screenX;
    s32 unusedWorldY;
    s32 worldY;
    s32 unusedWorldX;
    s32 worldX;
    s32 screenY;
    s32 slot;
    u16 prevPhaseFlags;
    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);

    particle = ctx->particles;
    SpriteAnim_Step(&ctx->s);

    for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); particle++, slot++) {
        if (particle->framesLeft != 0) {
            particle->qWorldX += particle->qVelX;
            particle->qWorldY += particle->qVelY;
            worldX = I(particle->qWorldX);
            worldY = I(particle->qWorldY);
            screenX = worldX - RingBurst_GetCameraX();
            screenY = worldY - RingBurst_GetCameraY();
            RingBurst_TryCollect(ctx, particle, worldX, worldY);
            RingBurst_StepFlippedGravity(ctx, particle, worldX, worldY);
            RingBurst_DrawParticle(ctx, particle, screenX, screenY);
            prevPhaseFlags = particle->phaseFlags;
            particle->phaseFlags = (particle->phaseFlags & ~3) | ((particle->phaseFlags + 1) & 3);
            particle->framesLeft -= 1;
        }
    }
}

void RingBurst_UpdateMultiplayerNormal(void)
{
    RingBurstParticle *particle;
    s32 screenX;
    s32 unusedWorldY;
    s32 worldY;
    s32 unusedWorldX;
    s32 worldX;
    s32 screenY;
    s32 slot;
    u16 prevPhaseFlags;
    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);

    particle = ctx->particles;
    SpriteAnim_Step(&ctx->s);

    for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); particle++, slot++) {
        if (particle->framesLeft != 0) {
            particle->qWorldX += particle->qVelX;
            particle->qWorldY += particle->qVelY;
            worldX = I(particle->qWorldX);
            worldY = I(particle->qWorldY);
            screenX = worldX - RingBurst_GetCameraX();
            screenY = worldY - RingBurst_GetCameraY();
            RingBurst_TryCollect(ctx, particle, worldX, worldY);
            RingBurst_StepNormalGravity(ctx, particle, worldX, worldY);
            RingBurst_DrawParticle(ctx, particle, screenX, screenY);
            prevPhaseFlags = particle->phaseFlags;
            particle->phaseFlags = (particle->phaseFlags & ~3) | ((particle->phaseFlags + 1) & 3);
            particle->framesLeft -= 1;
        }
    }
}

void RingBurst_UpdateSinglePak()
{
    s32 screenX;
    s32 worldY;
    s32 worldX;
    s32 screenY;
    s32 slot;
    u16 prevPhaseFlags;

    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);
    RingBurstParticle *particle = ctx->particles;

    SpriteAnim_Step(&ctx->s);

    for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); particle++, slot++) {
        if (particle->framesLeft != 0) {
            particle->qWorldX += particle->qVelX;
            particle->qWorldY += particle->qVelY;
            worldX = I(particle->qWorldX);
            worldY = I(particle->qWorldY);
            screenX = worldX - RingBurst_GetCameraX();
            screenY = worldY - RingBurst_GetCameraY();
            RingBurst_TryCollect(ctx, particle, worldX, worldY);
            RingBurst_StepNormalGravity(ctx, particle, worldX, worldY);
            RingBurst_DrawParticle(ctx, particle, screenX, screenY);
            prevPhaseFlags = particle->phaseFlags;
            particle->phaseFlags = (particle->phaseFlags & ~3) | ((particle->phaseFlags + 1) & 3);
            particle->framesLeft -= 1;
        }
    }
}

void RingBurst_DestroyTask(void)
{
    Tasks_Kill(gRingBurstTask);
    gRingBurstTask = NULL;
}

void RingBurst_ShiftParticles(u16 dx, u16 dy)
{
    RingBurstParticle *particle;
    s32 slot;

    if (gRingBurstTask != NULL) {
        RingBurstContext *ctx = TASK_PAYLOAD(gRingBurstTask);
        particle = ctx->particles;
        for (slot = 0; slot < (s32)ARRAY_COUNT(ctx->particles); slot++, particle++) {
            if (particle->framesLeft != 0) {
                particle->qWorldX += (s32)(dx << 0x10) >> 8;
                particle->qWorldY += (s32)(dy << 0x10) >> 8;
            }
        }
    }
}

void RingBurst_TaskSinglePlayer(void)
{
    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);

    if (ctx->gravityFlipped != 0) {
        RingBurst_UpdateSinglePlayerFlipped();
        return;
    }
    RingBurst_UpdateSinglePlayerNormal();
}

void RingBurst_TaskMultiplayer()
{
    RingBurstContext *ctx = TASK_PAYLOAD(gRunningTask);
    if (ctx->gravityFlipped != 0) {
        RingBurst_UpdateMultiplayerFlipped();
        return;
    }
    RingBurst_UpdateMultiplayerNormal();
}

void RingBurst_TaskSinglePak(void) { RingBurst_UpdateSinglePak(); }

void RingBurst_OnDestroy(TaskNode *task) { gRingBurstTask = NULL; }

void RingBurst_NoOp(void) { }
