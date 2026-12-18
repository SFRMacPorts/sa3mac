#include "mod_lua_moves_internal.h"

/*
 * Step 3D — Partner AI Registry & Bridge (`sa3.partner_ai`).
 */

#define MT_PARTNER_AI "sa3.PartnerAi"

typedef struct {
    char id[MOD_CHAR_ID_LEN];
    int ownerMod;
    int initRef;
    int updateRef;
    int teardownRef;
    int enemyCueRef;
    int targetCueRef;
    int tunablesRef;
    bool8 used;
} LuaPartnerAi;

typedef struct {
    PartnerAiState *ai;
    int aiSlot; /* index in sPartnerAis, or -1 */
} PartnerAiProxy;

static GrowList sPartnerAis;
static NameIndex sPartnerAiIndex;
static bool8 sPartnerAiReady = FALSE;
static int sPartnerAiStateRef = LUA_NOREF;
static char sActivePartnerAiId[MOD_CHAR_ID_LEN];

#define PARTNER_AI(i) GROW_LIST_AT(&sPartnerAis, LuaPartnerAi, (i))

static const char *PartnerAiIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sPartnerAis.count) ? PARTNER_AI(i)->id : "";
}

static void FreezePartnerAis(void) { GrowList_Freeze(&sPartnerAis); }
static void UnfreezePartnerAis(void) { sPartnerAis.frozen = FALSE; }

static void PartnerAiListsInit(void)
{
    if (!sPartnerAiReady) {
        GrowList_Init(&sPartnerAis, sizeof(LuaPartnerAi), GROW_LIST_CEILING, "partner AIs");
        NameIndex_Init(&sPartnerAiIndex);
        ModLimits_RegisterFreeze(FreezePartnerAis, UnfreezePartnerAis);
        sPartnerAiReady = TRUE;
    }
}

static int FindPartnerAi(const char *id)
{
    if (!sPartnerAiReady || id == NULL || id[0] == '\0') {
        return -1;
    }
    int slot = NameIndex_Get(&sPartnerAiIndex, id, PartnerAiIdOf, NULL);
    return (slot >= 0 && PARTNER_AI(slot)->used) ? slot : -1;
}

static void FreePartnerAiRefs(lua_State *L, LuaPartnerAi *e)
{
    if (L != NULL) {
        if (e->initRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->initRef);
        }
        if (e->updateRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->updateRef);
        }
        if (e->teardownRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->teardownRef);
        }
        if (e->enemyCueRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->enemyCueRef);
        }
        if (e->targetCueRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->targetCueRef);
        }
        if (e->tunablesRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->tunablesRef);
        }
    }
    e->initRef = e->updateRef = e->teardownRef = e->enemyCueRef = e->targetCueRef = e->tunablesRef = LUA_NOREF;
}

static bool32 PartnerAiApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    PartnerAiListsInit();
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "partner AI definition must be a table");
        return FALSE;
    }
    if (strlen(id) >= MOD_CHAR_ID_LEN) {
        snprintf(err, errSize, "partner AI id '%s' is too long (max %d)", id, MOD_CHAR_ID_LEN - 1);
        return FALSE;
    }
    lua_getfield(L, defIdx, "update");
    bool32 hasUpdate = lua_isfunction(L, -1);
    lua_pop(L, 1);
    if (!hasUpdate) {
        snprintf(err, errSize, "partner AI '%s' must define an 'update' function", id);
        return FALSE;
    }

    bool32 ok = TRUE;
    int initRef = ModLuaMovesInt_RefOptionalField(L, defIdx, "init", LUA_TFUNCTION, err, errSize, &ok);
    int updateRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "update", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int teardownRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "teardown", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int enemyCueRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "enemy_cue", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int targetCueRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "target_cue", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int tunablesRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "tunables", LUA_TTABLE, err, errSize, &ok) : LUA_NOREF;
    if (!ok) {
        LuaPartnerAi tmp;
        tmp.initRef = initRef;
        tmp.updateRef = updateRef;
        tmp.teardownRef = teardownRef;
        tmp.enemyCueRef = enemyCueRef;
        tmp.targetCueRef = targetCueRef;
        tmp.tunablesRef = tunablesRef;
        FreePartnerAiRefs(L, &tmp);
        return FALSE;
    }

    int slot = FindPartnerAi(id);
    if (slot >= 0) {
        FreePartnerAiRefs(L, PARTNER_AI(slot));
    } else {
        char why[160];
        if (GrowList_Add(&sPartnerAis, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            LuaPartnerAi tmp;
            tmp.initRef = initRef;
            tmp.updateRef = updateRef;
            tmp.teardownRef = teardownRef;
            tmp.enemyCueRef = enemyCueRef;
            tmp.targetCueRef = targetCueRef;
            tmp.tunablesRef = tunablesRef;
            FreePartnerAiRefs(L, &tmp);
            return FALSE;
        }
        slot = (int)sPartnerAis.count - 1;
    }

    LuaPartnerAi *e = PARTNER_AI(slot);
    memset(e, 0, sizeof(*e));
    snprintf(e->id, sizeof(e->id), "%s", id);
    e->ownerMod = ModLua_CurrentMod();
    e->initRef = initRef;
    e->updateRef = updateRef;
    e->teardownRef = teardownRef;
    e->enemyCueRef = enemyCueRef;
    e->targetCueRef = targetCueRef;
    e->tunablesRef = tunablesRef;
    e->used = TRUE;
    NameIndex_Put(&sPartnerAiIndex, e->id, (u32)slot, PartnerAiIdOf, NULL);
    return TRUE;
}

const ContentKind gContentPartnerAi = { "partner_ai", "partner AI", PartnerAiApply, NULL, NULL, NULL, FALSE, FALSE, NULL };

static PartnerAiProxy *CheckPartnerAi(lua_State *L, int idx)
{
    PartnerAiProxy *pp = (PartnerAiProxy *)luaL_checkudata(L, idx, MT_PARTNER_AI);
    if (pp->ai == NULL) {
        luaL_error(L, "invalid partner AI handle");
    }
    return pp;
}

static void EnsurePartnerAiStateTable(lua_State *L)
{
    if (sPartnerAiStateRef == LUA_NOREF) {
        lua_newtable(L);
        sPartnerAiStateRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
}

static int PartnerAi_PushInput(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "ai:push_input");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    u16 keys = (u16)(u32)luaL_checkinteger(L, 2);
    PartnerAiController *s = &ai->controller;
    s->pressedKeys = keys & (u16)~s->keyHistory[s->keyHistoryHead];
    s->keyHistoryHead = (u8)((s->keyHistoryHead + 1u) & 0x7Fu);
    s->keyHistory[s->keyHistoryHead] = keys;
    return 0;
}

static int PartnerAi_SetInput(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "ai:set_input");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    u16 keys = (u16)(u32)luaL_checkinteger(L, 2);
    PartnerAiController *s = &ai->controller;
    s->pressedKeys = keys & (u16)~s->keyHistory[s->keyHistoryHead];
    s->keyHistory[s->keyHistoryHead] = keys;
    return 0;
}

static int PartnerAi_ResetStruct(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "ai:reset_struct");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    memset(ai, 0, sizeof(*ai));
    ai->plannerMode = 1;
    ai->targetingEnabled = 1;
    ai->controller.goalDistSq = -1;
    ai->controller.targetDistSq = -1;
    for (int i = 0; i < 32; i++) {
        ai->trail.points[i].layer = (u8)-1;
    }
    return 0;
}

static int PartnerAi_HistoryClear(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "ai:history_clear");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    memset(&ai->trail, 0, sizeof(ai->trail));
    for (int i = 0; i < 32; i++) {
        ai->trail.points[i].layer = (u8)-1;
    }
    ai->trail.nextIndex = 0;
    return 0;
}

static int PartnerAi_HistoryPush(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "ai:history_push");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    PlayerActor *leader = ModLuaApi_CheckPlayer(L, 2);
    PartnerAiTrail *h = &ai->trail;
    s16 idx = h->nextIndex;
    if (idx < 0 || idx >= 32) {
        idx = 0;
    }
    PartnerAiTrailPoint *slot = &h->points[idx];
    slot->qWorldX = leader->qWorldX;
    slot->qWorldY = leader->qWorldY;
    slot->qSpeedAirX = leader->qSpeedAirX;
    slot->qSpeedAirY = leader->qSpeedAirY;
    slot->qSpeedGround = leader->qSpeedGround;
    slot->groundAngle = leader->rotation;
    slot->reserved13 = 0;
    slot->layer = leader->layer;
    h->nextIndex = (s16)((idx + 1) & 31);
    return 0;
}

static int PartnerAi_HistoryGet(lua_State *L)
{
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    lua_Integer i = luaL_checkinteger(L, 2);
    if (i < 1 || i > 32) {
        return luaL_argerror(L, 2, "history index must be 1..32");
    }
    const PartnerAiTrailPoint *slot = &ai->trail.points[i - 1];
    lua_pushinteger(L, (lua_Integer)slot->qWorldX);
    lua_pushinteger(L, (lua_Integer)slot->qWorldY);
    lua_pushinteger(L, (lua_Integer)slot->qSpeedAirX);
    lua_pushinteger(L, (lua_Integer)slot->qSpeedAirY);
    lua_pushinteger(L, (lua_Integer)slot->qSpeedGround);
    lua_pushinteger(L, (lua_Integer)slot->groundAngle);
    lua_pushinteger(L, (lua_Integer)(s8)slot->layer);
    return 7;
}

static int PartnerAi_Index(lua_State *L)
{
    PartnerAiProxy *pp = CheckPartnerAi(L, 1);
    PartnerAiState *ai = pp->ai;
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "state") == 0) {
        EnsurePartnerAiStateTable(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, sPartnerAiStateRef);
    } else if (strcmp(k, "tunables") == 0) {
        if (pp->aiSlot >= 0 && pp->aiSlot < (int)sPartnerAis.count && PARTNER_AI(pp->aiSlot)->tunablesRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, PARTNER_AI(pp->aiSlot)->tunablesRef);
        } else {
            lua_newtable(L);
        }
    } else if (strcmp(k, "mode") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->plannerMode);
    } else if (strcmp(k, "offset_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->qFollowOffsetX);
    } else if (strcmp(k, "offset_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->qFollowOffsetY);
    } else if (strcmp(k, "frame_count") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->frameCounter);
    } else if (strcmp(k, "stuck_frames") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->farFromLeaderFrames);
    } else if (strcmp(k, "enemy_cue_flag") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->targetingEnabled);
    } else if (strcmp(k, "activity_timer") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->leaderActiveFrames);
    } else if (strcmp(k, "hurt_cooldown") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->hurtCooldown);
    } else if (strcmp(k, "target_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.qTargetX);
    } else if (strcmp(k, "target_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.qTargetY);
    } else if (strcmp(k, "target_dist_sq") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.targetDistSq);
    } else if (strcmp(k, "keys") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.keyHistory[ai->controller.keyHistoryHead]);
    } else if (strcmp(k, "keys_pressed") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.pressedKeys);
    } else if (strcmp(k, "input_index") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->controller.keyHistoryHead);
    } else if (strcmp(k, "history_index") == 0) {
        lua_pushinteger(L, (lua_Integer)ai->trail.nextIndex);
    } else if (strcmp(k, "push_input") == 0) {
        lua_pushcfunction(L, PartnerAi_PushInput);
    } else if (strcmp(k, "set_input") == 0) {
        lua_pushcfunction(L, PartnerAi_SetInput);
    } else if (strcmp(k, "reset_struct") == 0) {
        lua_pushcfunction(L, PartnerAi_ResetStruct);
    } else if (strcmp(k, "history_clear") == 0) {
        lua_pushcfunction(L, PartnerAi_HistoryClear);
    } else if (strcmp(k, "history_push") == 0) {
        lua_pushcfunction(L, PartnerAi_HistoryPush);
    } else if (strcmp(k, "history_get") == 0) {
        lua_pushcfunction(L, PartnerAi_HistoryGet);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int PartnerAi_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to partner AI");
    PartnerAiState *ai = CheckPartnerAi(L, 1)->ai;
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "mode") == 0) {
        ai->plannerMode = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_x_q") == 0) {
        ai->qFollowOffsetX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_y_q") == 0) {
        ai->qFollowOffsetY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "frame_count") == 0) {
        ai->frameCounter = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "stuck_frames") == 0) {
        ai->farFromLeaderFrames = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "enemy_cue_flag") == 0) {
        ai->targetingEnabled = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "activity_timer") == 0) {
        ai->leaderActiveFrames = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "hurt_cooldown") == 0) {
        ai->hurtCooldown = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_x_q") == 0) {
        ai->controller.qTargetX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_y_q") == 0) {
        ai->controller.qTargetY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_dist_sq") == 0) {
        ai->controller.targetDistSq = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "keys") == 0) {
        ai->controller.keyHistory[ai->controller.keyHistoryHead] = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "keys_pressed") == 0) {
        ai->controller.pressedKeys = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "input_index") == 0) {
        ai->controller.keyHistoryHead = (u8)((u32)luaL_checkinteger(L, 3) & 0x7Fu);
    } else if (strcmp(k, "history_index") == 0) {
        ai->trail.nextIndex = (s16)((u32)luaL_checkinteger(L, 3) & 31u);
    } else {
        return luaL_error(L, "partner AI field '%s' is read-only or unknown", k);
    }
    return 0;
}

static int PartnerAi_Eq(lua_State *L)
{
    PartnerAiProxy *a = (PartnerAiProxy *)luaL_testudata(L, 1, MT_PARTNER_AI);
    PartnerAiProxy *b = (PartnerAiProxy *)luaL_testudata(L, 2, MT_PARTNER_AI);
    lua_pushboolean(L, (a != NULL && b != NULL && a->ai == b->ai && a->aiSlot == b->aiSlot) ? 1 : 0);
    return 1;
}

static void PushPartnerAi(lua_State *L, PartnerAiState *ai, int aiSlot)
{
    PartnerAiProxy *pp = (PartnerAiProxy *)lua_newuserdatauv(L, sizeof(PartnerAiProxy), 0);
    pp->ai = ai;
    pp->aiSlot = aiSlot;
    luaL_setmetatable(L, MT_PARTNER_AI);
}

static int ResolvePartnerAiSlot(struct PlayerActor *partner, struct PlayerActor *leader)
{
    const char *id = NULL;
    if (partner != NULL && leader != NULL) {
        id = ModChar_GetPartnerAI(ModChar_GetPlayerChar(leader), ModChar_GetPlayerChar(partner));
        if (id != NULL && id[0] != '\0') {
            snprintf(sActivePartnerAiId, sizeof(sActivePartnerAiId), "%s", id);
        } else {
            sActivePartnerAiId[0] = '\0';
        }
    } else if (sActivePartnerAiId[0] != '\0') {
        id = sActivePartnerAiId;
    }
    if (id == NULL || id[0] == '\0' || Content_IsDisabled(&gContentPartnerAi, id)) {
        return -1;
    }
    return FindPartnerAi(id);
}

bool32 ModPartnerAi_HasLua(const char *id)
{
    return (id != NULL && id[0] != '\0' && !Content_IsDisabled(&gContentPartnerAi, id) && FindPartnerAi(id) >= 0);
}

bool32 ModPartnerAi_DispatchInit(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader)
{
    lua_State *L = ModLua_State();
    if (L == NULL || ai == NULL) {
        return FALSE;
    }
    if (sPartnerAiStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sPartnerAiStateRef);
        sPartnerAiStateRef = LUA_NOREF;
    }
    int slot = ResolvePartnerAiSlot(partner, leader);
    if (slot < 0) {
        return FALSE;
    }
    EnsurePartnerAiStateTable(L);
    LuaPartnerAi *e = PARTNER_AI(slot);
    if (e->initRef == LUA_NOREF) {
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->initRef);
    PushPartnerAi(L, ai, slot);
    int nargs = 1;
    if (partner != NULL) {
        ModLuaApi_PushPlayer(L, partner);
        nargs++;
        if (leader != NULL) {
            ModLuaApi_PushPlayer(L, leader);
            nargs++;
        }
    }
    ModLua_PCall(e->ownerMod, nargs, 0, "partner_ai.init");
    lua_settop(L, base);
    return TRUE;
}

bool32 ModPartnerAi_DispatchUpdate(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, u16 *outKeys)
{
    lua_State *L = ModLua_State();
    if (L == NULL || ai == NULL || partner == NULL || leader == NULL) {
        return FALSE;
    }
    int slot = ResolvePartnerAiSlot(partner, leader);
    if (slot < 0) {
        return FALSE;
    }
    LuaPartnerAi *e = PARTNER_AI(slot);
    if (e->updateRef == LUA_NOREF) {
        return FALSE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->updateRef);
    PushPartnerAi(L, ai, slot);
    ModLuaApi_PushPlayer(L, partner);
    ModLuaApi_PushPlayer(L, leader);
    if (ModLua_PCall(e->ownerMod, 3, 1, "partner_ai.update")) {
        if (outKeys != NULL) {
            if (lua_isinteger(L, -1)) {
                *outKeys = (u16)(u32)lua_tointeger(L, -1);
            } else {
                *outKeys = ai->controller.keyHistory[ai->controller.keyHistoryHead];
            }
        }
    } else if (outKeys != NULL) {
        *outKeys = 0;
    }
    lua_settop(L, base);
    return TRUE;
}

void ModPartnerAi_DispatchTeardown(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return;
    }
    int slot = ResolvePartnerAiSlot(partner, leader);
    if (slot >= 0 && ai != NULL) {
        LuaPartnerAi *e = PARTNER_AI(slot);
        if (e->teardownRef != LUA_NOREF) {
            int base = lua_gettop(L);
            lua_rawgeti(L, LUA_REGISTRYINDEX, e->teardownRef);
            PushPartnerAi(L, ai, slot);
            ModLua_PCall(e->ownerMod, 1, 0, "partner_ai.teardown");
            lua_settop(L, base);
        }
    }
    if (sPartnerAiStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sPartnerAiStateRef);
        sPartnerAiStateRef = LUA_NOREF;
    }
    sActivePartnerAiId[0] = '\0';
}

bool32 ModPartnerAi_DispatchEnemyCue(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, bool32 *outRes)
{
    lua_State *L = ModLua_State();
    if (L == NULL || ai == NULL) {
        return FALSE;
    }
    int slot = ResolvePartnerAiSlot(partner, leader);
    if (slot < 0) {
        return FALSE;
    }
    LuaPartnerAi *e = PARTNER_AI(slot);
    if (e->enemyCueRef == LUA_NOREF) {
        if (outRes != NULL) {
            *outRes = (ai->targetingEnabled != 0);
        }
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->enemyCueRef);
    PushPartnerAi(L, ai, slot);
    if (ModLua_PCall(e->ownerMod, 1, 1, "partner_ai.enemy_cue")) {
        if (outRes != NULL) {
            *outRes = lua_toboolean(L, -1) ? TRUE : FALSE;
        }
    } else if (outRes != NULL) {
        *outRes = FALSE;
    }
    lua_settop(L, base);
    return TRUE;
}

bool32 ModPartnerAi_DispatchTargetCue(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, s32 xQ, s32 yQ)
{
    lua_State *L = ModLua_State();
    if (L == NULL || ai == NULL || partner == NULL) {
        return FALSE;
    }
    int slot = ResolvePartnerAiSlot(partner, leader);
    if (slot < 0) {
        return FALSE;
    }
    LuaPartnerAi *e = PARTNER_AI(slot);
    if (e->targetCueRef == LUA_NOREF) {
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->targetCueRef);
    PushPartnerAi(L, ai, slot);
    ModLuaApi_PushPlayer(L, partner);
    lua_pushinteger(L, (lua_Integer)xQ);
    lua_pushinteger(L, (lua_Integer)yQ);
    ModLua_PCall(e->ownerMod, 4, 0, "partner_ai.target_cue");
    lua_settop(L, base);
    return TRUE;
}

void ModLuaMovesInt_PartnerAiInstall(lua_State *L)
{
    PartnerAiListsInit();

    luaL_newmetatable(L, MT_PARTNER_AI);
    lua_pushcfunction(L, PartnerAi_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, PartnerAi_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, PartnerAi_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentPartnerAi);
    lua_setfield(L, -2, "partner_ai");
}

void ModLuaMovesInt_PartnerAiReset(lua_State *L)
{
    if (sPartnerAiReady) {
        for (u32 i = 0; i < sPartnerAis.count; i++) {
            FreePartnerAiRefs(L, PARTNER_AI(i));
        }
        GrowList_Clear(&sPartnerAis);
        NameIndex_Clear(&sPartnerAiIndex);
    }
    if (L != NULL && sPartnerAiStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sPartnerAiStateRef);
    }
    sPartnerAiStateRef = LUA_NOREF;
    sActivePartnerAiId[0] = '\0';
}
