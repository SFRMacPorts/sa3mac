#include <stdint.h>
#include "mod_lua_moves_internal.h"
#include "platform/shared/color_store.h"

static PlayerExtraBossState *SafeExtraBossState(const PlayerActor *p)
{
    if (p == NULL || !LEVEL_IS_EXTRA(gStageData.mapId)) {
        return NULL;
    }
    if ((uintptr_t)p->moveScratch.bossData < 0x10000U) {
        return NULL;
    }
    return p->moveScratch.bossData;
}

/*
 * Step 3C4 / 3D — Player Q24.8 / Raw Fields, Scratch8 Proxy & Generic Tag Effect Tasks.
 */

/* ============================== Player scratch8 proxy ============================== */

#define MT_SCRATCH8 "sa3.PlayerScratch8"

typedef struct {
    int playerIndex;
} Scratch8Proxy;

static PlayerActor *CheckScratch8(lua_State *L, int idx)
{
    Scratch8Proxy *sp = (Scratch8Proxy *)luaL_checkudata(L, idx, MT_SCRATCH8);
    if (sp->playerIndex < 0 || sp->playerIndex >= (int)ARRAY_COUNT(gPlayers)) {
        luaL_error(L, "invalid player scratch8");
    }
    return &gPlayers[sp->playerIndex];
}

static int Scratch8_Index(lua_State *L)
{
    PlayerActor *p = CheckScratch8(L, 1);
    lua_Integer i = luaL_checkinteger(L, 2);
    if (i < 1 || i > (lua_Integer)ARRAY_COUNT(p->rollJumpDelay)) {
        return luaL_error(L, "scratch8 index %d out of range (1..%d)", (int)i, (int)ARRAY_COUNT(p->rollJumpDelay));
    }
    lua_pushinteger(L, (lua_Integer)p->rollJumpDelay[i - 1]);
    return 1;
}

static int Scratch8_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to player.scratch8");
    PlayerActor *p = CheckScratch8(L, 1);
    lua_Integer i = luaL_checkinteger(L, 2);
    if (i < 1 || i > (lua_Integer)ARRAY_COUNT(p->rollJumpDelay)) {
        return luaL_error(L, "scratch8 index %d out of range (1..%d)", (int)i, (int)ARRAY_COUNT(p->rollJumpDelay));
    }
    p->rollJumpDelay[i - 1] = (s8)(u32)luaL_checkinteger(L, 3);
    return 0;
}

static int Scratch8_Len(lua_State *L)
{
    (void)CheckScratch8(L, 1);
    lua_pushinteger(L, 16);
    return 1;
}

static int Scratch8_Eq(lua_State *L)
{
    Scratch8Proxy *a = (Scratch8Proxy *)luaL_testudata(L, 1, MT_SCRATCH8);
    Scratch8Proxy *b = (Scratch8Proxy *)luaL_testudata(L, 2, MT_SCRATCH8);
    lua_pushboolean(L, (a != NULL && b != NULL && a->playerIndex == b->playerIndex) ? 1 : 0);
    return 1;
}

void ModLuaMovesInt_PushScratch8(lua_State *L, PlayerActor *p)
{
    Scratch8Proxy *sp = (Scratch8Proxy *)lua_newuserdatauv(L, sizeof(Scratch8Proxy), 0);
    sp->playerIndex = (int)(p - &gPlayers[0]);
    luaL_setmetatable(L, MT_SCRATCH8);
}

void ModLuaMovesInt_RegisterScratch8(lua_State *L)
{
    luaL_newmetatable(L, MT_SCRATCH8);
    lua_pushcfunction(L, Scratch8_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, Scratch8_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, Scratch8_Len);
    lua_setfield(L, -2, "__len");
    lua_pushcfunction(L, Scratch8_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
}

/* ============================== Generic Tag Effect Task (Step 3D) ============================== */

typedef struct {
    SpriteInstance s;
    HitboxSlot extraHitboxes[15];
    PlayerActor *p;
    s16 partnerAnim;
    u16 partnerVariant;
} ModTagEffectTask;

static void ModTagEffect_Destructor(TaskNode *t)
{
    ModTagEffectTask *task = TASK_PAYLOAD(t);
    if (task->p != NULL && task->p->tagChargeTask == t) {
        task->p->tagChargeTask = NULL;
    }
}

static void ModTagEffect_ReleaseUpdate(void)
{
    ModTagEffectTask *task = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &task->s;
    PlayerActor *p = task->p;

    if (p == NULL || (s->frameFlags & 0x4000)) {
        if (p != NULL && p->tagChargeTask == gRunningTask) {
            p->tagChargeTask = NULL;
        }
        Tasks_Kill(gRunningTask);
        return;
    }
    if (p->moveState & MOVE_FLAG_FACING_LEFT) {
        FRAME_BIT_LOWER(s, X_FLIP);
    } else {
        FRAME_BIT_RAISE(s, X_FLIP);
    }
    s->x = I(p->qWorldX) - gCameraState.x;
    s->y = I(p->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

static void ModTagEffect_PartnerFollowUpdate(void)
{
    ModTagEffectTask *task = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &task->s;
    PlayerActor *p = task->p;
    if (p == NULL) {
        Tasks_Kill(gRunningTask);
        return;
    }
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    if (p->moveState & MOVE_FLAG_DEAD) {
        ModTagEffect_Advance(p);
        return;
    }
    s->x = I(partner->qWorldX) - gCameraState.x;
    s->y = I(partner->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

static void ModTagEffect_ChargeUpdate(void)
{
    ModTagEffectTask *task = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &task->s;
    PlayerActor *p = task->p;
    if (p == NULL) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (p->moveState & MOVE_FLAG_DEAD) {
        ModTagEffect_Advance(p);
        return;
    }
    if (s->frameFlags & 0x4000) {
        gRunningTask->entryFn = ModTagEffect_PartnerFollowUpdate;
        s->frameFlags = 0x1000;
        s->x = 0;
        s->y = 0;
        s->oamOrderBits = 0x600;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;
        s->animId = task->partnerAnim;
        s->variant = task->partnerVariant;
    } else {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            FRAME_BIT_LOWER(s, X_FLIP);
        } else {
            FRAME_BIT_RAISE(s, X_FLIP);
        }
        s->x = I(p->qWorldX) - gCameraState.x;
        s->y = I(p->qWorldY) - gCameraState.y;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }
}

void ModTagEffect_Spawn(struct PlayerActor *p, int partnerVariant)
{
    if (p == NULL || p->tagChargeTask != NULL) {
        return;
    }
    p->tagChargeTask = Tasks_Spawn(ModTagEffect_ChargeUpdate, sizeof(ModTagEffectTask), 0x3100U, 0U, ModTagEffect_Destructor);
    ModTagEffectTask *task = TASK_PAYLOAD(p->tagChargeTask);
    memset(task, 0, sizeof(*task));
    task->p = p;
    task->partnerAnim = 0x53D;
    if (partnerVariant < 0) {
        const PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
        const ModCharDef *pdef = ModChar_GetForPlayer(partner);
        task->partnerVariant = (pdef != NULL && pdef->abilities.canFly) ? 1u : 0u;
    } else {
        task->partnerVariant = (u16)partnerVariant;
    }
    SpriteInstance *s = &task->s;
    s->frameFlags = 0x1000;
    s->animId = ANIMATION_TAG_ACTION_CHARGE;
    s->x = 0;
    s->y = 0;
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(15);
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->hitboxSlots[0].index = -1;
}

void ModTagEffect_Advance(struct PlayerActor *p)
{
    if (p == NULL || p->tagChargeTask == NULL) {
        return;
    }
    if (p->tagChargeTask->cleanupFn == ModTagEffect_Destructor && p->tagChargeTask->entryFn != ModTagEffect_ReleaseUpdate) {
        extern int ModSprite_VariantCount(int animId);
        ModTagEffectTask *task = TASK_PAYLOAD(p->tagChargeTask);
        int vcount = ModSprite_VariantCount(task->s.animId);
        if (task->s.animId == ANIMATION_TAG_ACTION_CHARGE && vcount > 0 && (int)task->s.variant + 1 < vcount) {
            task->s.variant++;
            p->tagChargeTask->entryFn = ModTagEffect_ReleaseUpdate;
        } else {
            Tasks_Kill(p->tagChargeTask);
            p->tagChargeTask = NULL;
        }
    }
}

void ModTagEffect_Clear(struct PlayerActor *p)
{
    if (p != NULL && p->tagChargeTask != NULL) {
        Tasks_Kill(p->tagChargeTask);
        p->tagChargeTask = NULL;
    }
}

static void ModTagAura_Destructor(TaskNode *t)
{
    ModTagEffectTask *task = TASK_PAYLOAD(t);
    if (task->p != NULL) {
        if (task->p->bodyDraw != NULL) {
            task->p->bodyDraw->s.colors = COLORS_NONE;
        }
        if (task->p->taskTagGatheredFx == t) {
            task->p->taskTagGatheredFx = NULL;
        }
    }
}

static void ModTagAura_ApplyFrame(PlayerActor *p, SpriteInstance *s)
{
    if (s->animId >= 0) {
        s->x = I(p->qWorldX) - gCameraState.x;
        s->y = I(p->qWorldY) - gCameraState.y;
        SpriteAnim_Step(s);
        if (p->bodyDraw != NULL) {
            p->bodyDraw->s.colors = s->animColors;
        }
        SpriteDraw_Emit(s);
    }
}

static void ModTagAura_Update(void)
{
    ModTagEffectTask *task = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &task->s;
    PlayerActor *p = task->p;
    if (p == NULL) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (p->moveState & MOVE_FLAG_DEAD) {
        ModTagEffect_Advance(p);
        if (!(p->moveState & MOVE_FLAG_TAG_SUMMONED)) {
            if (p->taskTagGatheredFx == gRunningTask) {
                p->taskTagGatheredFx = NULL;
            }
            Tasks_Kill(gRunningTask);
        }
        return;
    }
    if (!(p->moveState & MOVE_FLAG_TAG_SUMMONED)) {
        if (p->taskTagGatheredFx == gRunningTask) {
            p->taskTagGatheredFx = NULL;
        }
        Tasks_Kill(gRunningTask);
        return;
    }
    ModTagAura_ApplyFrame(p, s);
}

void ModLuaMovesInt_TagAuraSpawn(PlayerActor *p)
{
    if (p->taskTagGatheredFx == NULL) {
        /* Run before PlayerAnim_TaskDisplay (0x3010+id) so s->animColors applies on the same frame. */
        p->taskTagGatheredFx = Tasks_Spawn(ModTagAura_Update, sizeof(ModTagEffectTask), 0x3008U, 0U, ModTagAura_Destructor);
        ModTagEffectTask *task = TASK_PAYLOAD(p->taskTagGatheredFx);
        memset(task, 0, sizeof(*task));
        task->p = p;
        s16 tagAnim = -1;
        u16 tagVar = 0;
        ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_TAG, &tagAnim, &tagVar);
        SpriteInstance *s = &task->s;
        s->frameFlags = 0x80000;
        s->animId = tagAnim;
        s->variant = tagVar;
        s->oamOrderBits = 0;
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;
        if (gRunningTask != NULL && (gTaskIterNext == NULL || gTaskIterNext->priority > 0x3008U) && !(p->moveState & MOVE_FLAG_DEAD)
            && (p->moveState & MOVE_FLAG_TAG_SUMMONED)) {
            ModTagAura_ApplyFrame(p, s);
        }
    }
}

void ModLuaMovesInt_TagAuraClear(PlayerActor *p)
{
    if (p->taskTagGatheredFx != NULL) {
        Tasks_Kill(p->taskTagGatheredFx);
        p->taskTagGatheredFx = NULL;
    }
}

/* ============================== Player Q24.8 / Raw Fields ============================== */

static bool32 ReadFlagArg(lua_State *L, int idx)
{
    if (lua_isboolean(L, idx)) {
        return lua_toboolean(L, idx) != 0;
    }
    return luaL_checkinteger(L, idx) != 0;
}

bool32 ModLuaMoves_PlayerGet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qWorldX);
    } else if (strcmp(k, "y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qWorldY);
    } else if (strcmp(k, "speed_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpeedAirX);
    } else if (strcmp(k, "speed_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpeedAirY);
    } else if (strcmp(k, "ground_speed_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpeedGround);
    } else if (strcmp(k, "ability_bits") == 0) {
        lua_pushinteger(L, (lua_Integer)p->teamAbilities);
    } else if (strcmp(k, "angle") == 0) {
        lua_pushinteger(L, (lua_Integer)p->rotation);
    } else if (strcmp(k, "half_width") == 0) {
        lua_pushinteger(L, (lua_Integer)p->spriteOffsetX);
    } else if (strcmp(k, "half_height") == 0) {
        lua_pushinteger(L, (lua_Integer)p->spriteOffsetY);
    } else if (strcmp(k, "anim_state") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.animState);
    } else if (strcmp(k, "anim_prev") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.prevAnimState);
    } else if (strcmp(k, "anim_step") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.animPattern);
    } else if (strcmp(k, "anim_done") == 0) {
        lua_pushboolean(L, p->bodyDraw != NULL && (p->bodyDraw->s.frameFlags & 0x4000) != 0);
    } else if (strcmp(k, "max_speed_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qTopSpeed);
    } else if (strcmp(k, "accel_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qAcceleration);
    } else if (strcmp(k, "decel_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qBrakeDeceleration);
    } else if (strcmp(k, "speed_cap_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qMaxSpeed);
    } else if (strcmp(k, "air_accel_q") == 0) {
        s32 v = 0;
        ModChar_ApplyAirAccel(p, &v);
        lua_pushinteger(L, (lua_Integer)v);
    } else if (strcmp(k, "friction_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ModChar_Friction(p));
    } else if (strcmp(k, "roll_friction_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ModChar_RollFriction(p));
    } else if (strcmp(k, "spindash_initial_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)(ModChar_SpindashInitial(p) * 256.0f));
    } else if (strcmp(k, "spindash_tap_boost_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)(ModChar_SpindashTapBoost(p) * 256.0f));
    } else if (strcmp(k, "spindash_max_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)(ModChar_SpindashMax(p) * 256.0f));
    } else if (strcmp(k, "knockback_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ModChar_KnockbackX(ModChar_GetPlayerChar(p)));
    } else if (strcmp(k, "knockback_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ModChar_KnockbackY(ModChar_GetPlayerChar(p)));
    } else if (strcmp(k, "wall_lock_frames") == 0) {
        lua_pushinteger(L, (lua_Integer)p->controlLockTimer);
    } else if (strcmp(k, "boost_counter") == 0) {
        lua_pushinteger(L, (lua_Integer)p->boostGauge);
    } else if (strcmp(k, "cam_offset_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qLookShiftX);
    } else if (strcmp(k, "cam_offset_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qLookShiftY);
    } else if (strcmp(k, "spindash_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpinRevSpeed);
    } else if (strcmp(k, "items") == 0) {
        lua_pushinteger(L, (lua_Integer)p->shieldFlags);
    } else if (strcmp(k, "items2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->displayedShield);
    } else if (strcmp(k, "tag_delay") == 0) {
        lua_pushinteger(L, (lua_Integer)p->tagInputElapsed);
    } else if (strcmp(k, "tag_charge") == 0) {
        lua_pushinteger(L, (lua_Integer)p->tagChargeElapsed);
    } else if (strcmp(k, "reserved_2b_bit5") == 0) {
        lua_pushboolean(L, p->identityBits.reserved2BBit5 != 0);
    } else if (strcmp(k, "force_anim_restart") == 0) {
        lua_pushboolean(L, p->identityBits.forceAnimRestart != 0);
    } else if (strcmp(k, "launched_into_air") == 0) {
        lua_pushboolean(L, p->identityBits.launchedIntoAir != 0);
    } else if (strcmp(k, "state_step") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.stateStep);
    } else if (strcmp(k, "grind_rail_id") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.grindRailId);
    } else if (strcmp(k, "air_action_phase") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.airActionPhase);
    } else if (strcmp(k, "reserved_99") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved99);
    } else if (strcmp(k, "reserved_9a") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved9A);
    } else if (strcmp(k, "dust_spawn_counter") == 0) {
        lua_pushinteger(L, (lua_Integer)p->dustSpawnCounter);
    } else if (strcmp(k, "sfx_timer") == 0) {
        lua_pushinteger(L, (lua_Integer)p->sfxTimer);
    } else if (strcmp(k, "cheese_lent") == 0) {
        lua_pushinteger(L, (lua_Integer)p->cheeseLendTimer);
    } else if (strcmp(k, "air_timer_a") == 0) {
        lua_pushinteger(L, (lua_Integer)p->airLeft);
    } else if (strcmp(k, "air_timer_b") == 0) {
        lua_pushinteger(L, (lua_Integer)p->airTickTimer);
    } else if (strcmp(k, "homing_target") == 0) {
        lua_pushinteger(L, (lua_Integer)p->homingTargetDistSq);
    } else if (strcmp(k, "homing_angle") == 0) {
        lua_pushinteger(L, (lua_Integer)p->homingTargetAngle);
    } else if (strcmp(k, "homing_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->qFrontTargetX);
    } else if (strcmp(k, "homing_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->qFrontTargetY);
    } else if (strcmp(k, "homing_dist") == 0) {
        lua_pushinteger(L, (lua_Integer)p->frontTargetDistSq);
    } else if (strcmp(k, "has_attack_companion") == 0) {
        lua_pushboolean(L, ModChar_HasAttackCompanion(p) != 0);
    } else if (strcmp(k, "input_source") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.inputSource);
    } else if (strcmp(k, "tag_join_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qTagJoinX);
    } else if (strcmp(k, "tag_join_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qTagJoinY);
    } else if (strcmp(k, "anchor_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qAnchorX);
    } else if (strcmp(k, "anchor_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qAnchorY);
    } else if (strcmp(k, "tag_join_timer") == 0) {
        lua_pushinteger(L, (lua_Integer)p->tagJoinTimer);
    } else if (strcmp(k, "ring_collect_blocked") == 0) {
        lua_pushinteger(L, (lua_Integer)p->ringCollectBlocked);
    } else if (strcmp(k, "reserved_58") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved58);
    } else if (strcmp(k, "reserved_59") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved59);
    } else if (strcmp(k, "goal_pose_delay") == 0) {
        lua_pushinteger(L, (lua_Integer)p->goalPoseDelay);
    } else if (strcmp(k, "pad_5d") == 0) {
        lua_pushinteger(L, (lua_Integer)p->pad5D);
    } else if (strcmp(k, "timer_confusion") == 0) {
        lua_pushinteger(L, (lua_Integer)p->timerConfusion);
    } else if (strcmp(k, "reserved_64") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved64);
    } else if (strcmp(k, "timer_invisibility") == 0) {
        lua_pushinteger(L, (lua_Integer)p->timerInvisibility);
    } else if (strcmp(k, "reserved_68") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved68);
    } else if (strcmp(k, "reserved_69") == 0) {
        lua_pushinteger(L, (lua_Integer)p->reserved69);
    } else if (strcmp(k, "pad_98") == 0) {
        lua_pushinteger(L, (lua_Integer)p->pad98);
    } else if (strcmp(k, "pad_9b") == 0) {
        lua_pushinteger(L, (lua_Integer)p->pad9B);
    } else if (strcmp(k, "sprite_scale_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpriteScaleX);
    } else if (strcmp(k, "sprite_scale_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qSpriteScaleY);
    } else if (strcmp(k, "gimmick_arg") == 0) {
        lua_pushinteger(L, (lua_Integer)p->gimmickArg);
    } else if (strcmp(k, "homing_target_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->qHomingTargetX);
    } else if (strcmp(k, "homing_target_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->qHomingTargetY);
    } else if (strcmp(k, "super_sonic_charge_frames") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->superSonic.chargeFrames : 0);
    } else if (strcmp(k, "super_sonic_tag_power_frames") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->superSonic.tagPowerFrames : 0);
    } else if (strcmp(k, "super_sonic_out_of_lives") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->superSonic.outOfLives : 0);
    } else if (strcmp(k, "super_sonic_paralysis_timer") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->superSonic.paralysisTimer : 0);
    } else if (strcmp(k, "super_sonic_boost_engage_delay") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->superSonic.boostEngageDelay : 0);
    } else if (strcmp(k, "eggmobile_is_attacking") == 0) {
        const PlayerExtraBossState *u = SafeExtraBossState(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->eggmobile.isAttacking : 0);
    } else if (strcmp(k, "scratch8") == 0) {
        ModLuaMovesInt_PushScratch8(L, p);
    } else if (strcmp(k, "move_u8_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchBytes[0]);
    } else if (strcmp(k, "move_u8_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchBytes[1]);
    } else if (strcmp(k, "move_u8_3") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchBytes[2]);
    } else if (strcmp(k, "move_u8_4") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchBytes[3]);
    } else if (strcmp(k, "move_s16_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchHalves[0]);
    } else if (strcmp(k, "move_s16_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch.scratchHalves[1]);
    } else if (strcmp(k, "move2_u8_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchBytes[0]);
    } else if (strcmp(k, "move2_u8_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchBytes[1]);
    } else if (strcmp(k, "move2_u8_3") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchBytes[2]);
    } else if (strcmp(k, "move2_u8_4") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchBytes[3]);
    } else if (strcmp(k, "move2_s16_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchHalves[0]);
    } else if (strcmp(k, "move2_s16_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveScratch2.scratchHalves[1]);
    } else {
        return ModLuaMovesInt_PushPlayerMethod(L, k);
    }
    return TRUE;
}

bool32 ModLuaMoves_PlayerSet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "x_q") == 0) {
        p->qWorldX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "y_q") == 0) {
        p->qWorldY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_x_q") == 0) {
        p->qSpeedAirX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_y_q") == 0) {
        p->qSpeedAirY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "ground_speed_q") == 0) {
        p->qSpeedGround = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "angle") == 0) {
        p->rotation = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_prev") == 0) {
        p->identityBits.prevAnimState = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_step") == 0) {
        p->identityBits.animPattern = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_done") == 0) {
        if (p->bodyDraw != NULL) {
            if (lua_toboolean(L, 3)) {
                p->bodyDraw->s.frameFlags |= 0x4000;
            } else {
                p->bodyDraw->s.frameFlags &= ~0x4000;
            }
        }
    } else if (strcmp(k, "max_speed_q") == 0) {
        p->qTopSpeed = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "accel_q") == 0) {
        p->qAcceleration = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "decel_q") == 0) {
        p->qBrakeDeceleration = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_cap_q") == 0) {
        p->qMaxSpeed = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "idle_frames") == 0) {
        p->idleLookTimer = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "wall_lock_frames") == 0) {
        p->controlLockTimer = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "boost_counter") == 0) {
        p->boostGauge = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cam_offset_x_q") == 0) {
        p->qLookShiftX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cam_offset_y_q") == 0) {
        p->qLookShiftY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "spindash_q") == 0) {
        p->qSpinRevSpeed = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "items") == 0) {
        p->shieldFlags = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "items2") == 0) {
        p->displayedShield = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_delay") == 0) {
        p->tagInputElapsed = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_charge") == 0) {
        p->tagChargeElapsed = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_2b_bit5") == 0) {
        p->identityBits.reserved2BBit5 = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "force_anim_restart") == 0) {
        p->identityBits.forceAnimRestart = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "launched_into_air") == 0) {
        p->identityBits.launchedIntoAir = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "state_step") == 0) {
        p->identityBits.stateStep = (u8)((u32)luaL_checkinteger(L, 3) & 0xF);
    } else if (strcmp(k, "grind_rail_id") == 0) {
        p->identityBits.grindRailId = (u8)((u32)luaL_checkinteger(L, 3) & 0xF);
    } else if (strcmp(k, "air_action_phase") == 0) {
        p->identityBits.airActionPhase = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_99") == 0) {
        p->reserved99 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_9a") == 0) {
        p->reserved9A = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "dust_spawn_counter") == 0) {
        p->dustSpawnCounter = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "sfx_timer") == 0) {
        p->sfxTimer = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cheese_lent") == 0) {
        p->cheeseLendTimer = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "air_timer_a") == 0) {
        p->airLeft = (s8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "air_timer_b") == 0) {
        p->airTickTimer = (s8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_target") == 0) {
        p->homingTargetDistSq = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_angle") == 0) {
        p->homingTargetAngle = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_x_q") == 0) {
        p->qFrontTargetX = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_y_q") == 0) {
        p->qFrontTargetY = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_dist") == 0) {
        p->frontTargetDistSq = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_join_x_q") == 0) {
        p->qTagJoinX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_join_y_q") == 0) {
        p->qTagJoinY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anchor_x_q") == 0) {
        p->qAnchorX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anchor_y_q") == 0) {
        p->qAnchorY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_join_timer") == 0) {
        p->tagJoinTimer = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "ring_collect_blocked") == 0) {
        p->ringCollectBlocked = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_58") == 0) {
        p->reserved58 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_59") == 0) {
        p->reserved59 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "goal_pose_delay") == 0) {
        p->goalPoseDelay = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "pad_5d") == 0) {
        p->pad5D = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "timer_confusion") == 0) {
        p->timerConfusion = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_64") == 0) {
        p->reserved64 = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "timer_invisibility") == 0) {
        p->timerInvisibility = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_68") == 0) {
        p->reserved68 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "reserved_69") == 0) {
        p->reserved69 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "pad_98") == 0) {
        p->pad98 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "pad_9b") == 0) {
        p->pad9B = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "sprite_scale_x_q") == 0) {
        p->qSpriteScaleX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "sprite_scale_y_q") == 0) {
        p->qSpriteScaleY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "gimmick_arg") == 0) {
        p->gimmickArg = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_target_x_q") == 0) {
        p->qHomingTargetX = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_target_y_q") == 0) {
        p->qHomingTargetY = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "super_sonic_charge_frames") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->superSonic.chargeFrames = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "super_sonic_tag_power_frames") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->superSonic.tagPowerFrames = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "super_sonic_out_of_lives") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->superSonic.outOfLives = (u8)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "super_sonic_paralysis_timer") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->superSonic.paralysisTimer = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "super_sonic_boost_engage_delay") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->superSonic.boostEngageDelay = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "eggmobile_is_attacking") == 0) {
        PlayerExtraBossState *u = SafeExtraBossState(p);
        if (u != NULL) {
            u->eggmobile.isAttacking = (u8)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "move_u8_1") == 0) {
        p->moveScratch.scratchBytes[0] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_2") == 0) {
        p->moveScratch.scratchBytes[1] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_3") == 0) {
        p->moveScratch.scratchBytes[2] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_4") == 0) {
        p->moveScratch.scratchBytes[3] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_s16_1") == 0) {
        p->moveScratch.scratchHalves[0] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_s16_2") == 0) {
        p->moveScratch.scratchHalves[1] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_1") == 0) {
        p->moveScratch2.scratchBytes[0] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_2") == 0) {
        p->moveScratch2.scratchBytes[1] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_3") == 0) {
        p->moveScratch2.scratchBytes[2] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_4") == 0) {
        p->moveScratch2.scratchBytes[3] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_s16_1") == 0) {
        p->moveScratch2.scratchHalves[0] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_s16_2") == 0) {
        p->moveScratch2.scratchHalves[1] = (s16)(u32)luaL_checkinteger(L, 3);
    } else {
        return FALSE;
    }
    return TRUE;
}
