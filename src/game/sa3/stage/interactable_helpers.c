/*
 * Minimal shared engine/physics helpers retained after retiring all C interactable
 * and itembox entity implementations to Lua ("vanilla is the first mod").
 */

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "mp_link_sync.h"

#include "game/game_over.h"
#include "game/shared/rings_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/sa3/stage/stage.h"

#include "game/interactables/bonus_game_enemies.h"
#include "game/interactables/bonus_game_ui.h"
#include "game/interactables/ice_launcher.h"
#include "game/interactables/ramp.h"

#include "constants/animations.h"
#include "constants/anim_sizes.h"
#include "constants/move_states.h"
#include "constants/songs.h"

#include "lauxlib.h"
#include "platform/shared/mod_objects.h"

/* ---------------- Spring physics tables (used by player.c) ---------------- */

const ALIGNED(4) u8 kSpringLaunchSpeeds[] = { 120, 144, 168, 192, 216, 240, 255, 120 };

// NOTE: Mirrored along the x-axis,
//       because CameraState coordinates are from top-left, not bottom-left
const s16 kSpringLaunchVectors[10][2] = {
    { +Q(HEADING_UNIT_X(90)), -Q(HEADING_UNIT_Y(90)) },
    { +Q(HEADING_UNIT_X(270)), -Q(HEADING_UNIT_Y(270)) },
    { +Q(HEADING_UNIT_X(0)), -Q(HEADING_UNIT_Y(0)) },
    { +Q(HEADING_UNIT_X(180)), -Q(HEADING_UNIT_Y(180)) },
    { +Q(HEADING_UNIT_X(45)), -Q(HEADING_UNIT_Y(45)) },
    { +Q(HEADING_UNIT_X(315)), -Q(HEADING_UNIT_Y(315)) },
    { +Q(HEADING_UNIT_X(135)), -Q(HEADING_UNIT_Y(135)) },
    { +Q(HEADING_UNIT_X(225)), -Q(HEADING_UNIT_Y(225)) },
    { +Q(HEADING_UNIT_X(45)), -Q(HEADING_UNIT_Y(45)) },
    { +Q(HEADING_UNIT_X(135)), -Q(HEADING_UNIT_Y(135)) },
};

/* ---------------- Ramp facing helper (used by player.c & mod_lua_moves_player.c) ---------------- */

u8 Ramp_GetRideDirection(PlayerActor *p)
{
    if (!(p->moveState & MOVE_FLAG_ON_ENTITY) || (p->touchedSprite == NULL) || (p->touchedSprite->animId != ANIMATION_RAMP)
        || (p->touchedSprite->variant > 1)) {
        return 0;
    } else if (p->identityBits.stateStep <= 1) {
        return 1;
    } else if (p->touchedSprite->frameFlags & FRAME_BIT_FIELD(X_FLIP, 1)) {
        if (p->qSpeedGround > 0) {
            return 1;
        } else {
            return 2;
        }
    } else {
        if (p->qSpeedGround >= 0) {
            return 2;
        } else {
            return 1;
        }
    }
}

/* ---------------- IceShiverShard particle (spawned by player.c after ice launcher) ---------------- */

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 qVelX;
    /* 0x0A */ s16 qVelY;
    /* 0x0C */ u16 qGravity;
    /* 0x0E */ u8 framesLeft;
    /* 0x0F */ u8 pad0F;
    /* 0x10 */ SpriteInstance s;
} IceShiverShard;

static void IceShiver_TaskFlyOut(void)
{
    IceShiverShard *shiver = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &shiver->s;

    if (--shiver->framesLeft == 0) {
        Tasks_Kill(gRunningTask);
        return;
    }

    shiver->qWorldX += shiver->qVelX;
    shiver->qVelY += shiver->qGravity;
    shiver->qWorldY += shiver->qVelY;

    s->x = I(shiver->qWorldX) - gCameraState.x;
    s->y = I(shiver->qWorldY) - gCameraState.y;

    if (shiver->framesLeft & 0x1) {
        SpriteDraw_Emit(s);
    }
}

static void IceShiver_OnDestroy(struct TaskNode *t)
{
    (void)t;
}

void IceShiver_Spawn(s16 param0, s16 param1, s16 param2, u16 param3, u8 param4)
{
    struct TaskNode *t = Tasks_Spawn(IceShiver_TaskFlyOut, sizeof(IceShiverShard), 0x2100, 0, IceShiver_OnDestroy);
    IceShiverShard *ice = TASK_PAYLOAD(t);
    SpriteInstance *s = &ice->s;

    ice->framesLeft = param4;
    ice->qGravity = 32;

    ice->qVelX = ((COS(param3 & TRIG_INDEX_MASK) * param2) >> 14);
    ice->qVelY = ((SIN(param3 & TRIG_INDEX_MASK) * param2) >> 14);

    s->animId = ANIMATION_ICE_SHIVER;
    s->variant = 0;
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(8);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->hitboxSlots[0].index = HITBOX_SLOT_EMPTY;
    s->frameFlags = 0;

    ice->qWorldX = Q(param0);
    ice->qWorldY = Q(param1);
    SpriteAnim_Step(s);
}

/* ---------------- BonusFlowerEntity particle (spawned by badnik_common.c) ---------------- */

typedef struct {
    /* 0x00 */ SpriteInstance s;
    /* 0x28 */ s32 qVelY;
    /* 0x2C */ s32 qPosY;
    /* 0x30 */ s16 worldX;
    /* 0x32 */ s16 worldY;
    /* 0x34 */ u8 gravityFlipped;
} BonusFlowerEntity;

static void Task_BonusFlower_Settled(void)
{
    s32 res = 0;
    BonusFlowerEntity *flower = TASK_PAYLOAD(gRunningTask);
    s8 r3;
    SpriteInstance *s = &flower->s;

    if (flower->gravityFlipped == 0) {
        FRAME_BIT_LOWER(s, Y_FLIP);
        res = +Terrain_MeasureTileDistance(I(flower->qPosY), flower->worldX, 1, +8, Terrain_ProbeTileAlongY);
    } else {
        FRAME_BIT_RAISE(s, Y_FLIP);
        res = -Terrain_MeasureTileDistance(I(flower->qPosY), flower->worldX, 1, -8, Terrain_ProbeTileAlongY);
    }

    if (ABS(res) > 1) {
        flower->qPosY += Q(res);
        r3 = 0;
    } else {
        r3 = (s8)res;
    }

    s->x = flower->worldX - gCameraState.x;
    s->y = (I(flower->qPosY) - gCameraState.y) + r3;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

static void BonusFlower_TaskFall(void)
{
    s32 r3 = 0;
    BonusFlowerEntity *flower = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &flower->s;
    s32 checkY;

    if (flower->gravityFlipped == 0) {
        flower->qVelY += Q(0.1875);
        flower->qPosY += flower->qVelY;
        FRAME_BIT_LOWER(s, Y_FLIP);

        checkY = Q(flower->worldY + 16);
        if (flower->qPosY >= checkY) {
            r3 = Terrain_MeasureTileDistance(I(flower->qPosY), flower->worldX, 1, +8, Terrain_ProbeTileAlongY);
        }
    } else {
        flower->qVelY -= Q(0.1875);
        flower->qPosY += flower->qVelY;
        FRAME_BIT_RAISE(s, Y_FLIP);

        checkY = Q(flower->worldY - 16);
        if (flower->qPosY <= checkY) {
            r3 = Terrain_MeasureTileDistance(I(flower->qPosY), flower->worldX, 1, -8, Terrain_ProbeTileAlongY);
        }
    }

    if (r3 < 0) {
        flower->qPosY += Q(r3 + 2);
        flower->qVelY = 0;
        s->variant = 1;
        s->lastVariantId = -1;
        StageAudio_PlaySong(SFX_BONUS_DEFEATED_ENEMY);
        gRunningTask->entryFn = Task_BonusFlower_Settled;
    }

    s->x = flower->worldX - gCameraState.x;
    s->y = I(flower->qPosY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

static void BonusFlower_OnDestroy(struct TaskNode *t)
{
    (void)t;
}

void BonusFlower_Create(s16 worldX, s16 worldY, s32 UNUSED character)
{
    struct TaskNode *t = Tasks_Spawn(BonusFlower_TaskFall, sizeof(BonusFlowerEntity), 0x2100, 0, BonusFlower_OnDestroy);
    BonusFlowerEntity *flower = TASK_PAYLOAD(t);
    PlayerActor *p = &gPlayers[gStageData.playerIndex];

    flower->worldX = worldX;
    flower->worldY = worldY;
    flower->qPosY = Q(worldY);

    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        flower->gravityFlipped = 1;
        flower->qVelY = +Q(3);
    } else {
        flower->gravityFlipped = 0;
        flower->qVelY = -Q(3);
    }
    StageAudio_PlaySong(SFX_POOF);

    flower->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(22);
    flower->s.animId = ANIMATION_BONUS_UI_FLOWER;
    flower->s.variant = 0;
    flower->s.qFrameTimer = Q(0);
    flower->s.lastVariantId = -1;
    flower->s.playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    flower->s.x = I(flower->worldX);
    flower->s.y = I(flower->worldY);
    flower->s.frameFlags = FRAME_BIT_FIELD(PRIORITY, 1);

    if (!(p->moveState & MOVE_FLAG_IGNORE_INPUT)) {
        gBonusGameDefeatedCount++;
    }
}

/* ---------------- ItemBox_GiveItem (used by mod_lua_api_ext.c) ---------------- */

extern void StageStats_AddLives(u16 count);
extern void PlayerMp_StartTeleport(PlayerActor *);
extern void PlayerFx_ShowMpItemStatusIcon(PlayerActor *);
extern void PlayerFx_SpawnRingGainEffect(PlayerActor *);
extern void MpSync_QueueTeleportReadyReset(void);
extern void MpSync_QueueRingGainEvent(u16, u16);
extern void MpSync_QueueSlowItemEvent(u16, u16);
extern void MpSync_QueueSpeedupItemEvent(u16, u16);
extern void MpSync_QueueConfusionItemEvent(u16, u16);
extern void MpSync_QueueLivesSyncEvent(void);

static const u8 sItemBoxRingAmountTable[16] = {
    1, 5, 10, 30, 50,
    1, 5, 10, 30, 50,
    1, 5, 10, 30, 50,
    1,
};

void ItemBox_GiveItem(PlayerActor *p, u8 kind)
{
    PlayerActor *player;
    PlayerActor *partner;
    s16 var_r1_2;
    u8 pid;
    s16 var_r6;
    s16 rings;

    if ((p == NULL) || (p->moveState & MOVE_FLAG_DEAD)) {
        return;
    }

    switch (kind) {
        case 0:
            StageStats_AddLives(1);
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
                MpSync_QueueLivesSyncEvent();
            }
            break;
        case 6:
            p->shieldFlags &= ~0x20;
            p->shieldFlags |= 0x10;
            break;
        case 7:
            p->shieldFlags &= ~0x10;
            p->shieldFlags |= 0x20;
            break;
        case 5:
            p->starPowerFrames = 0x4B0;
            p->shieldFlags |= 0x40;
            break;
        case 4:
            p->speedShoesFrames = 0x4B0;
            p->slowItemFrames = 0;
            p->timerConfusion = 0;
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < MULTI_ROSTER_SIZE; var_r6++) {
                    if (&gPlayers[var_r6] == p) {
                        break;
                    }
                }
                MpSync_QueueSpeedupItemEvent(var_r6, 0);
            }
            break;
        case 2:
            StageStats_AddRings(10);
            StageAudio_PlaySong(SFX_RING_OLD_2);
            break;
        case 15:
            gMpLinkSyncSession.teleportSeenMask = 0;
            gMpLinkSyncSession.teleportFlagBits = 0;
            MpSync_QueueTeleportReadyReset();
            player = &gPlayers[0];
            for (pid = 0; pid < 4; pid++) {
                player = &gPlayers[pid];
                if (&gPlayers[pid] == p) {
                    break;
                }
            }
            if (BIT_EXTRACT(gMpLinkSyncSession.teleportFlagBits, (pid + 4))) {
                if (!(player->moveState & MOVE_FLAG_TAG_SUMMONED)) {
                    PlayerMp_StartTeleport(p);
                }
            }
            break;
        case 11:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if ((&gPlayers[var_r6] != p) && (var_r6 != p->identityBits.partnerIndex)) {
                    player = &gPlayers[var_r6];
                    player->timerConfusion = 600;
                    player->slowItemFrames = 0;
                    player->speedShoesFrames = 0;
                    PlayerFx_ShowMpItemStatusIcon(player);
                }
            }
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueConfusionItemEvent(var_r6, 0);
            break;
        case 12:
            p->timerConfusion = 600;
            p->slowItemFrames = 0;
            p->speedShoesFrames = 0;
            PlayerFx_ShowMpItemStatusIcon(p);
            partner = &gPlayers[p->identityBits.partnerIndex];
            partner->timerConfusion = 600;
            partner->slowItemFrames = 0;
            partner->speedShoesFrames = 0;
            PlayerFx_ShowMpItemStatusIcon(partner);
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueConfusionItemEvent(var_r6, 1);
            break;
        case 13:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if ((&gPlayers[var_r6] != p) && (var_r6 != p->identityBits.partnerIndex)) {
                    player = &gPlayers[var_r6];
                    player->slowItemFrames = 600;
                    player->timerConfusion = 0;
                    player->speedShoesFrames = 0;
                    PlayerFx_ShowMpItemStatusIcon(player);
                }
            }
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueSlowItemEvent(var_r6, 0);
            break;
        case 14:
            p->slowItemFrames = 600;
            p->timerConfusion = 0;
            p->speedShoesFrames = 0;
            PlayerFx_ShowMpItemStatusIcon(p);
            partner = &gPlayers[p->identityBits.partnerIndex];
            partner->slowItemFrames = 600;
            partner->timerConfusion = 0;
            partner->speedShoesFrames = 0;
            PlayerFx_ShowMpItemStatusIcon(partner);
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueSlowItemEvent(var_r6, 1);
            break;
        case 10:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueSpeedupItemEvent(var_r6, 1);
            break;
        case 1:
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < 4; var_r6++) {
                    PlayerActor *pl = &gPlayers[var_r6];
                    if (pl == p) {
                        PlayerFx_SpawnRingGainEffect(pl);
                        break;
                    }
                }
                MpSync_QueueRingGainEvent(1 & var_r6, 5);
                for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                    if ((var_r1_2 & 1) == (1 & var_r6)) {
                        PlayerFx_SpawnRingGainEffect(&gPlayers[var_r1_2]);
                    }
                }
            }
            StageStats_AddRings(5);
            StageAudio_PlaySong(SFX_RING_OLD_2);
            break;
        case 8:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueRingGainEvent(~var_r6 & 1, 5);
            for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                if ((var_r1_2 & 1) != (var_r6 & 1)) {
                    PlayerFx_SpawnRingGainEffect(&gPlayers[var_r1_2]);
                }
            }
            break;
        case 3:
            if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL) {
                rings = 10;
            } else {
                rings = sItemBoxRingAmountTable[LCG_NEXT_U32() % ARRAY_COUNT(sItemBoxRingAmountTable)];
            }
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < 4; var_r6++) {
                    if (&gPlayers[var_r6] == p) {
                        break;
                    }
                }
                MpSync_QueueRingGainEvent(var_r6 & 1, (u16)rings);
                for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                    if ((var_r1_2 & 1) == (var_r6 & 1)) {
                        PlayerFx_SpawnRingGainEffect(&gPlayers[var_r1_2]);
                    }
                }
            }
            StageStats_AddRings(rings);
            StageAudio_PlaySong(SFX_RING_OLD_2);
            break;
        case 9:
            rings = sItemBoxRingAmountTable[LCG_NEXT_U32() % ARRAY_COUNT(sItemBoxRingAmountTable)];
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            MpSync_QueueRingGainEvent(~var_r6 & 1, (u16)rings);
            for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                if ((var_r1_2 & 1) != (var_r6 & 1)) {
                    PlayerFx_SpawnRingGainEffect(&gPlayers[var_r1_2]);
                }
            }
            StageAudio_PlaySong(SFX_RING_OLD_2);
            break;
        default:
            break;
    }
}

/* ---------------- GoalRingImpl_Create forwarder (referenced by data_portable.c) ---------------- */

struct TaskNode *GoalRingImpl_Create(u8 *param0, s32 worldX, s32 worldY)
{
    (void)param0;
    return ModObjects_Spawn("goal_ring", (f32)worldX, (f32)worldY, LUA_NOREF, NULL, 0, 0, 0);
}
