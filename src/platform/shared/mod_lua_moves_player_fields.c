#include <stdint.h>
#include "mod_lua_moves_internal.h"
#include "platform/shared/color_store.h"

static PlayerUnk148 *SafeExtraUnk148Ptr(const Player *p)
{
    if (p == NULL || !IS_EXTRA_STAGE(gStageData.currentLevel)) {
        return NULL;
    }
    if ((uintptr_t)p->unk148.ptr < 0x10000U) {
        return NULL;
    }
    return p->unk148.ptr;
}

/*
 * Step 3C4 / 3D — Player Q24.8 / Raw Fields, Scratch8 Proxy & Generic Tag Effect Tasks.
 */

/* ============================== Player scratch8 proxy ============================== */

#define MT_SCRATCH8 "sa3.PlayerScratch8"

typedef struct {
    int playerIndex;
} Scratch8Proxy;

static Player *CheckScratch8(lua_State *L, int idx)
{
    Scratch8Proxy *sp = (Scratch8Proxy *)luaL_checkudata(L, idx, MT_SCRATCH8);
    if (sp->playerIndex < 0 || sp->playerIndex >= (int)ARRAY_COUNT(gPlayers)) {
        luaL_error(L, "invalid player scratch8");
    }
    return &gPlayers[sp->playerIndex];
}

static int Scratch8_Index(lua_State *L)
{
    Player *p = CheckScratch8(L, 1);
    lua_Integer i = luaL_checkinteger(L, 2);
    if (i < 1 || i > (lua_Integer)ARRAY_COUNT(p->unk78)) {
        return luaL_error(L, "scratch8 index %d out of range (1..%d)", (int)i, (int)ARRAY_COUNT(p->unk78));
    }
    lua_pushinteger(L, (lua_Integer)p->unk78[i - 1]);
    return 1;
}

static int Scratch8_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to player.scratch8");
    Player *p = CheckScratch8(L, 1);
    lua_Integer i = luaL_checkinteger(L, 2);
    if (i < 1 || i > (lua_Integer)ARRAY_COUNT(p->unk78)) {
        return luaL_error(L, "scratch8 index %d out of range (1..%d)", (int)i, (int)ARRAY_COUNT(p->unk78));
    }
    p->unk78[i - 1] = (s8)(u32)luaL_checkinteger(L, 3);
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

void ModLuaMovesInt_PushScratch8(lua_State *L, Player *p)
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
    Sprite s;
    Player *p;
    s16 partnerAnim;
    u16 partnerVariant;
} ModTagEffectTask;

static void ModTagEffect_Destructor(Task *t)
{
    ModTagEffectTask *task = TASK_DATA(t);
    if (task->p != NULL && task->p->taskTagAction == t) {
        task->p->taskTagAction = NULL;
    }
}

static void ModTagEffect_ReleaseUpdate(void)
{
    ModTagEffectTask *task = TASK_DATA(gCurTask);
    Sprite *s = &task->s;
    Player *p = task->p;

    if (p == NULL || (s->frameFlags & 0x4000)) {
        if (p != NULL && p->taskTagAction == gCurTask) {
            p->taskTagAction = NULL;
        }
        TaskDestroy(gCurTask);
        return;
    }
    if (p->moveState & MOVESTATE_FACING_LEFT) {
        SPRITE_FLAG_CLEAR(s, X_FLIP);
    } else {
        SPRITE_FLAG_SET(s, X_FLIP);
    }
    s->x = I(p->qWorldX) - gCamera.x;
    s->y = I(p->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

static void ModTagEffect_PartnerFollowUpdate(void)
{
    ModTagEffectTask *task = TASK_DATA(gCurTask);
    Sprite *s = &task->s;
    Player *p = task->p;
    if (p == NULL) {
        TaskDestroy(gCurTask);
        return;
    }
    Player *partner = &gPlayers[p->charFlags.partnerIndex];
    if (p->moveState & MOVESTATE_DEAD) {
        ModTagEffect_Advance(p);
        return;
    }
    s->x = I(partner->qWorldX) - gCamera.x;
    s->y = I(partner->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

static void ModTagEffect_ChargeUpdate(void)
{
    ModTagEffectTask *task = TASK_DATA(gCurTask);
    Sprite *s = &task->s;
    Player *p = task->p;
    if (p == NULL) {
        TaskDestroy(gCurTask);
        return;
    }
    if (p->moveState & MOVESTATE_DEAD) {
        ModTagEffect_Advance(p);
        return;
    }
    if (s->frameFlags & 0x4000) {
        gCurTask->main = ModTagEffect_PartnerFollowUpdate;
        s->frameFlags = 0x1000;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x600;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;
        s->anim = task->partnerAnim;
        s->variant = task->partnerVariant;
    } else {
        if (p->moveState & MOVESTATE_FACING_LEFT) {
            SPRITE_FLAG_CLEAR(s, X_FLIP);
        } else {
            SPRITE_FLAG_SET(s, X_FLIP);
        }
        s->x = I(p->qWorldX) - gCamera.x;
        s->y = I(p->qWorldY) - gCamera.y;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
    }
}

void ModTagEffect_Spawn(struct Player *p, int partnerVariant)
{
    if (p == NULL || p->taskTagAction != NULL) {
        return;
    }
    p->taskTagAction = TaskCreate(ModTagEffect_ChargeUpdate, sizeof(ModTagEffectTask), 0x3100U, 0U, ModTagEffect_Destructor);
    ModTagEffectTask *task = TASK_DATA(p->taskTagAction);
    memset(task, 0, sizeof(*task));
    task->p = p;
    task->partnerAnim = 0x53D;
    if (partnerVariant < 0) {
        const Player *partner = &gPlayers[p->charFlags.partnerIndex];
        const ModCharDef *pdef = ModChar_GetForPlayer(partner);
        task->partnerVariant = (pdef != NULL && pdef->abilities.canFly) ? 1u : 0u;
    } else {
        task->partnerVariant = (u16)partnerVariant;
    }
    Sprite *s = &task->s;
    s->frameFlags = 0x1000;
    s->anim = ANIM_TAG_ACTION_CHARGE;
    s->x = 0;
    s->y = 0;
    s->oamFlags = SPRITE_OAM_ORDER(15);
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->hitboxes[0].index = -1;
}

void ModTagEffect_Advance(struct Player *p)
{
    if (p == NULL || p->taskTagAction == NULL) {
        return;
    }
    if (p->taskTagAction->dtor == ModTagEffect_Destructor && p->taskTagAction->main != ModTagEffect_ReleaseUpdate) {
        extern int ModSprite_VariantCount(int animId);
        ModTagEffectTask *task = TASK_DATA(p->taskTagAction);
        int vcount = ModSprite_VariantCount(task->s.anim);
        if (task->s.anim == ANIM_TAG_ACTION_CHARGE && vcount > 0 && (int)task->s.variant + 1 < vcount) {
            task->s.variant++;
            p->taskTagAction->main = ModTagEffect_ReleaseUpdate;
        } else {
            TaskDestroy(p->taskTagAction);
            p->taskTagAction = NULL;
        }
    }
}

void ModTagEffect_Clear(struct Player *p)
{
    if (p != NULL && p->taskTagAction != NULL) {
        TaskDestroy(p->taskTagAction);
        p->taskTagAction = NULL;
    }
}

static void ModTagAura_Destructor(Task *t)
{
    ModTagEffectTask *task = TASK_DATA(t);
    if (task->p != NULL) {
        if (task->p->spriteInfoBody != NULL) {
            task->p->spriteInfoBody->s.colors = COLORS_NONE;
        }
        if (task->p->unkD4 == t) {
            task->p->unkD4 = NULL;
        }
    }
}

static void ModTagAura_ApplyFrame(Player *p, Sprite *s)
{
    if (s->anim >= 0) {
        s->x = I(p->qWorldX) - gCamera.x;
        s->y = I(p->qWorldY) - gCamera.y;
        UpdateSpriteAnimation(s);
        if (p->spriteInfoBody != NULL) {
            p->spriteInfoBody->s.colors = s->animColors;
        }
        DisplaySprite(s);
    }
}

static void ModTagAura_Update(void)
{
    ModTagEffectTask *task = TASK_DATA(gCurTask);
    Sprite *s = &task->s;
    Player *p = task->p;
    if (p == NULL) {
        TaskDestroy(gCurTask);
        return;
    }
    if (p->moveState & MOVESTATE_DEAD) {
        ModTagEffect_Advance(p);
        if (!(p->moveState & MOVESTATE_1000000)) {
            if (p->unkD4 == gCurTask) {
                p->unkD4 = NULL;
            }
            TaskDestroy(gCurTask);
        }
        return;
    }
    if (!(p->moveState & MOVESTATE_1000000)) {
        if (p->unkD4 == gCurTask) {
            p->unkD4 = NULL;
        }
        TaskDestroy(gCurTask);
        return;
    }
    ModTagAura_ApplyFrame(p, s);
}

void ModLuaMovesInt_TagAuraSpawn(Player *p)
{
    if (p->unkD4 == NULL) {
        /* Run before Task_8005068 (0x3010+id) so s->animColors applies on the same frame. */
        p->unkD4 = TaskCreate(ModTagAura_Update, sizeof(ModTagEffectTask), 0x3008U, 0U, ModTagAura_Destructor);
        ModTagEffectTask *task = TASK_DATA(p->unkD4);
        memset(task, 0, sizeof(*task));
        task->p = p;
        s16 tagAnim = -1;
        u16 tagVar = 0;
        ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_TAG, &tagAnim, &tagVar);
        Sprite *s = &task->s;
        s->frameFlags = 0x80000;
        s->anim = tagAnim;
        s->variant = tagVar;
        s->oamFlags = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;
        if (gCurTask != NULL && (gNextTask == NULL || gNextTask->priority > 0x3008U) && !(p->moveState & MOVESTATE_DEAD)
            && (p->moveState & MOVESTATE_1000000)) {
            ModTagAura_ApplyFrame(p, s);
        }
    }
}

void ModLuaMovesInt_TagAuraClear(Player *p)
{
    if (p->unkD4 != NULL) {
        TaskDestroy(p->unkD4);
        p->unkD4 = NULL;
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

bool32 ModLuaMoves_PlayerGet(lua_State *L, struct Player *p, const char *k)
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
        lua_pushinteger(L, (lua_Integer)p->unkC);
    } else if (strcmp(k, "angle") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk26);
    } else if (strcmp(k, "half_width") == 0) {
        lua_pushinteger(L, (lua_Integer)p->spriteOffsetX);
    } else if (strcmp(k, "half_height") == 0) {
        lua_pushinteger(L, (lua_Integer)p->spriteOffsetY);
    } else if (strcmp(k, "anim_state") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.anim0);
    } else if (strcmp(k, "anim_prev") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.anim1);
    } else if (strcmp(k, "anim_step") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.state1);
    } else if (strcmp(k, "anim_done") == 0) {
        lua_pushboolean(L, p->spriteInfoBody != NULL && (p->spriteInfoBody->s.frameFlags & 0x4000) != 0);
    } else if (strcmp(k, "max_speed_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk8C);
    } else if (strcmp(k, "accel_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk90);
    } else if (strcmp(k, "decel_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk94);
    } else if (strcmp(k, "speed_cap_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk88);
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
        lua_pushinteger(L, (lua_Integer)p->unk4E);
    } else if (strcmp(k, "boost_counter") == 0) {
        lua_pushinteger(L, (lua_Integer)p->boostEffectCounter);
    } else if (strcmp(k, "cam_offset_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qCamOffsetX);
    } else if (strcmp(k, "cam_offset_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qCamOffsetY);
    } else if (strcmp(k, "spindash_q") == 0) {
        lua_pushinteger(L, (lua_Integer)p->Spindash_Velocity);
    } else if (strcmp(k, "items") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk13C);
    } else if (strcmp(k, "items2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk13D);
    } else if (strcmp(k, "tag_delay") == 0) {
        lua_pushinteger(L, (lua_Integer)p->timeSinceTagActionDelay);
    } else if (strcmp(k, "tag_charge") == 0) {
        lua_pushinteger(L, (lua_Integer)p->timeSinceTagActionCharge);
    } else if (strcmp(k, "flag0") == 0) {
        lua_pushboolean(L, p->charFlags.someFlag0 != 0);
    } else if (strcmp(k, "flag1") == 0) {
        lua_pushboolean(L, p->charFlags.someFlag1 != 0);
    } else if (strcmp(k, "flag_2c04") == 0) {
        lua_pushboolean(L, p->charFlags.unk2C_04 != 0);
    } else if (strcmp(k, "sub_count") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.state0_subCount);
    } else if (strcmp(k, "flags_2d") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.unk2D_0);
    } else if (strcmp(k, "flags_61") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.SA2_LABEL(unk61));
    } else if (strcmp(k, "b99") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk99);
    } else if (strcmp(k, "b9a") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk9A);
    } else if (strcmp(k, "b5a") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk5A);
    } else if (strcmp(k, "b5b") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk5B);
    } else if (strcmp(k, "cheese_lent") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk54);
    } else if (strcmp(k, "air_timer_a") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk56);
    } else if (strcmp(k, "air_timer_b") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk57);
    } else if (strcmp(k, "homing_target") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkB8);
    } else if (strcmp(k, "homing_angle") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkC0);
    } else if (strcmp(k, "homing_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->unkB0);
    } else if (strcmp(k, "homing_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->unkB4);
    } else if (strcmp(k, "homing_dist") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkBC);
    } else if (strcmp(k, "has_attack_companion") == 0) {
        lua_pushboolean(L, ModChar_HasAttackCompanion(p) != 0);
    } else if (strcmp(k, "some_index") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.someIndex);
    } else if (strcmp(k, "q_unk38") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qUnk38);
    } else if (strcmp(k, "q_unk3c") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qUnk3C);
    } else if (strcmp(k, "q_unk70") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qUnk70);
    } else if (strcmp(k, "q_unk74") == 0) {
        lua_pushinteger(L, (lua_Integer)p->qUnk74);
    } else if (strcmp(k, "unk44") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk44);
    } else if (strcmp(k, "unk48") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk48);
    } else if (strcmp(k, "unk58") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk58);
    } else if (strcmp(k, "unk59") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk59);
    } else if (strcmp(k, "unk5c") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk5C);
    } else if (strcmp(k, "unk5d") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk5D);
    } else if (strcmp(k, "unk62") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk62);
    } else if (strcmp(k, "unk64") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk64);
    } else if (strcmp(k, "unk66") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk66);
    } else if (strcmp(k, "unk68") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk68);
    } else if (strcmp(k, "unk69") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk69);
    } else if (strcmp(k, "unk98") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk98);
    } else if (strcmp(k, "unk9b") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk9B);
    } else if (strcmp(k, "unk_a0") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkA0);
    } else if (strcmp(k, "unk_a2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkA2);
    } else if (strcmp(k, "unk_a4") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unkA4);
    } else if (strcmp(k, "unk_a8") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->unkA8);
    } else if (strcmp(k, "unk_ac") == 0) {
        lua_pushinteger(L, (lua_Integer)(s32)p->unkAC);
    } else if (strcmp(k, "unk148_a_unk0") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->a.unk0 : 0);
    } else if (strcmp(k, "unk148_a_unk2") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->a.unk2 : 0);
    } else if (strcmp(k, "unk148_a_unk7") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->a.unk7 : 0);
    } else if (strcmp(k, "unk148_a_unk8") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->a.unk8 : 0);
    } else if (strcmp(k, "unk148_a_unkc") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->a.unkC : 0);
    } else if (strcmp(k, "unk148_b_unk8") == 0) {
        const PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        lua_pushinteger(L, u != NULL ? (lua_Integer)u->b.unk8 : 0);
    } else if (strcmp(k, "scratch8") == 0) {
        ModLuaMovesInt_PushScratch8(L, p);
    } else if (strcmp(k, "move_u8_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_u8[0]);
    } else if (strcmp(k, "move_u8_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_u8[1]);
    } else if (strcmp(k, "move_u8_3") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_u8[2]);
    } else if (strcmp(k, "move_u8_4") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_u8[3]);
    } else if (strcmp(k, "move_s16_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_s16[0]);
    } else if (strcmp(k, "move_s16_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk148.arr_s16[1]);
    } else if (strcmp(k, "move2_u8_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_u8[0]);
    } else if (strcmp(k, "move2_u8_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_u8[1]);
    } else if (strcmp(k, "move2_u8_3") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_u8[2]);
    } else if (strcmp(k, "move2_u8_4") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_u8[3]);
    } else if (strcmp(k, "move2_s16_1") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_s16[0]);
    } else if (strcmp(k, "move2_s16_2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->unk14C.arr_s16[1]);
    } else {
        return ModLuaMovesInt_PushPlayerMethod(L, k);
    }
    return TRUE;
}

bool32 ModLuaMoves_PlayerSet(lua_State *L, struct Player *p, const char *k)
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
        p->unk26 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_prev") == 0) {
        p->charFlags.anim1 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_step") == 0) {
        p->charFlags.state1 = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_done") == 0) {
        if (p->spriteInfoBody != NULL) {
            if (lua_toboolean(L, 3)) {
                p->spriteInfoBody->s.frameFlags |= 0x4000;
            } else {
                p->spriteInfoBody->s.frameFlags &= ~0x4000;
            }
        }
    } else if (strcmp(k, "max_speed_q") == 0) {
        p->unk8C = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "accel_q") == 0) {
        p->unk90 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "decel_q") == 0) {
        p->unk94 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_cap_q") == 0) {
        p->unk88 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "idle_frames") == 0) {
        p->idleAndCamCounter = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "wall_lock_frames") == 0) {
        p->unk4E = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "boost_counter") == 0) {
        p->boostEffectCounter = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cam_offset_x_q") == 0) {
        p->qCamOffsetX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cam_offset_y_q") == 0) {
        p->qCamOffsetY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "spindash_q") == 0) {
        p->Spindash_Velocity = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "items") == 0) {
        p->unk13C = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "items2") == 0) {
        p->unk13D = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_delay") == 0) {
        p->timeSinceTagActionDelay = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "tag_charge") == 0) {
        p->timeSinceTagActionCharge = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "flag0") == 0) {
        p->charFlags.someFlag0 = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "flag1") == 0) {
        p->charFlags.someFlag1 = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "flag_2c04") == 0) {
        p->charFlags.unk2C_04 = ReadFlagArg(L, 3) ? 1 : 0;
    } else if (strcmp(k, "sub_count") == 0) {
        p->charFlags.state0_subCount = (u8)((u32)luaL_checkinteger(L, 3) & 0xF);
    } else if (strcmp(k, "flags_2d") == 0) {
        p->charFlags.unk2D_0 = (u8)((u32)luaL_checkinteger(L, 3) & 0xF);
    } else if (strcmp(k, "flags_61") == 0) {
        p->charFlags.SA2_LABEL(unk61) = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "b99") == 0) {
        p->unk99 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "b9a") == 0) {
        p->unk9A = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "b5a") == 0) {
        p->unk5A = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "b5b") == 0) {
        p->unk5B = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "cheese_lent") == 0) {
        p->unk54 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "air_timer_a") == 0) {
        p->unk56 = (s8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "air_timer_b") == 0) {
        p->unk57 = (s8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_target") == 0) {
        p->unkB8 = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_angle") == 0) {
        p->unkC0 = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_x_q") == 0) {
        p->unkB0 = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_y_q") == 0) {
        p->unkB4 = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "homing_dist") == 0) {
        p->unkBC = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "q_unk38") == 0) {
        p->qUnk38 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "q_unk3c") == 0) {
        p->qUnk3C = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "q_unk70") == 0) {
        p->qUnk70 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "q_unk74") == 0) {
        p->qUnk74 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk44") == 0) {
        p->unk44 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk48") == 0) {
        p->unk48 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk58") == 0) {
        p->unk58 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk59") == 0) {
        p->unk59 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk5c") == 0) {
        p->unk5C = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk5d") == 0) {
        p->unk5D = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk62") == 0) {
        p->unk62 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk64") == 0) {
        p->unk64 = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk66") == 0) {
        p->unk66 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk68") == 0) {
        p->unk68 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk69") == 0) {
        p->unk69 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk98") == 0) {
        p->unk98 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk9b") == 0) {
        p->unk9B = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk_a0") == 0) {
        p->unkA0 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk_a2") == 0) {
        p->unkA2 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk_a4") == 0) {
        p->unkA4 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk_a8") == 0) {
        p->unkA8 = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk_ac") == 0) {
        p->unkAC = (u32)(s32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "unk148_a_unk0") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->a.unk0 = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "unk148_a_unk2") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->a.unk2 = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "unk148_a_unk7") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->a.unk7 = (u8)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "unk148_a_unk8") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->a.unk8 = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "unk148_a_unkc") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->a.unkC = (s16)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "unk148_b_unk8") == 0) {
        PlayerUnk148 *u = SafeExtraUnk148Ptr(p);
        if (u != NULL) {
            u->b.unk8 = (u8)(u32)luaL_checkinteger(L, 3);
        }
    } else if (strcmp(k, "move_u8_1") == 0) {
        p->unk148.arr_u8[0] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_2") == 0) {
        p->unk148.arr_u8[1] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_3") == 0) {
        p->unk148.arr_u8[2] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_u8_4") == 0) {
        p->unk148.arr_u8[3] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_s16_1") == 0) {
        p->unk148.arr_s16[0] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_s16_2") == 0) {
        p->unk148.arr_s16[1] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_1") == 0) {
        p->unk14C.arr_u8[0] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_2") == 0) {
        p->unk14C.arr_u8[1] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_3") == 0) {
        p->unk14C.arr_u8[2] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_u8_4") == 0) {
        p->unk14C.arr_u8[3] = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_s16_1") == 0) {
        p->unk14C.arr_s16[0] = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move2_s16_2") == 0) {
        p->unk14C.arr_s16[1] = (s16)(u32)luaL_checkinteger(L, 3);
    } else {
        return FALSE;
    }
    return TRUE;
}
