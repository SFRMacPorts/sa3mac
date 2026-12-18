#include "mod_lua_moves_internal.h"
#include "mp_link_sync.h"
#include "platform/shared/color_store.h"

/*
 * Step 3D — Companion (CheeseFollower) Registry & Bridge (`sa3.companions`).
 */

#define MT_COMPANION "sa3.Companion"

typedef struct {
    char id[MOD_CHAR_ID_LEN];
    int ownerMod;
    int initRef;
    int updateRef;
    int commandRef;
    int tunablesRef;
    bool8 used;
} LuaCompanion;

typedef struct {
    int compSlot; /* index in sCompanions, or -1 */
} CompanionProxy;

static GrowList sCompanions;
static NameIndex sCompanionIndex;
static bool8 sCompanionReady = FALSE;
static int sCompanionStateRef = LUA_NOREF;
static char sActiveCompanionId[MOD_CHAR_ID_LEN];

#define COMPANION(i) GROW_LIST_AT(&sCompanions, LuaCompanion, (i))

static const char *CompanionIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sCompanions.count) ? COMPANION(i)->id : "";
}

static void FreezeCompanions(void) { GrowList_Freeze(&sCompanions); }
static void UnfreezeCompanions(void) { sCompanions.frozen = FALSE; }

static void CompanionListsInit(void)
{
    if (!sCompanionReady) {
        GrowList_Init(&sCompanions, sizeof(LuaCompanion), GROW_LIST_CEILING, "companions");
        NameIndex_Init(&sCompanionIndex);
        ModLimits_RegisterFreeze(FreezeCompanions, UnfreezeCompanions);
        sCompanionReady = TRUE;
    }
}

static int FindCompanion(const char *id)
{
    if (!sCompanionReady || id == NULL || id[0] == '\0') {
        return -1;
    }
    int slot = NameIndex_Get(&sCompanionIndex, id, CompanionIdOf, NULL);
    return (slot >= 0 && COMPANION(slot)->used) ? slot : -1;
}

static void FreeCompanionRefs(lua_State *L, LuaCompanion *e)
{
    if (L != NULL) {
        if (e->initRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->initRef);
        }
        if (e->updateRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->updateRef);
        }
        if (e->commandRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->commandRef);
        }
        if (e->tunablesRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, e->tunablesRef);
        }
    }
    e->initRef = e->updateRef = e->commandRef = e->tunablesRef = LUA_NOREF;
}

static bool32 CompanionsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    CompanionListsInit();
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "companion definition must be a table");
        return FALSE;
    }
    if (strlen(id) >= MOD_CHAR_ID_LEN) {
        snprintf(err, errSize, "companion id '%s' is too long (max %d)", id, MOD_CHAR_ID_LEN - 1);
        return FALSE;
    }
    lua_getfield(L, defIdx, "update");
    bool32 hasUpdate = lua_isfunction(L, -1);
    lua_pop(L, 1);
    if (!hasUpdate) {
        snprintf(err, errSize, "companion '%s' must define an 'update' function", id);
        return FALSE;
    }

    bool32 ok = TRUE;
    int initRef = ModLuaMovesInt_RefOptionalField(L, defIdx, "init", LUA_TFUNCTION, err, errSize, &ok);
    int updateRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "update", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int commandRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "command", LUA_TFUNCTION, err, errSize, &ok) : LUA_NOREF;
    int tunablesRef = ok ? ModLuaMovesInt_RefOptionalField(L, defIdx, "tunables", LUA_TTABLE, err, errSize, &ok) : LUA_NOREF;
    if (!ok) {
        LuaCompanion tmp;
        tmp.initRef = initRef;
        tmp.updateRef = updateRef;
        tmp.commandRef = commandRef;
        tmp.tunablesRef = tunablesRef;
        FreeCompanionRefs(L, &tmp);
        return FALSE;
    }

    int slot = FindCompanion(id);
    if (slot >= 0) {
        FreeCompanionRefs(L, COMPANION(slot));
    } else {
        char why[160];
        if (GrowList_Add(&sCompanions, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            LuaCompanion tmp;
            tmp.initRef = initRef;
            tmp.updateRef = updateRef;
            tmp.commandRef = commandRef;
            tmp.tunablesRef = tunablesRef;
            FreeCompanionRefs(L, &tmp);
            return FALSE;
        }
        slot = (int)sCompanions.count - 1;
    }

    LuaCompanion *e = COMPANION(slot);
    memset(e, 0, sizeof(*e));
    snprintf(e->id, sizeof(e->id), "%s", id);
    e->ownerMod = ModLua_CurrentMod();
    e->initRef = initRef;
    e->updateRef = updateRef;
    e->commandRef = commandRef;
    e->tunablesRef = tunablesRef;
    e->used = TRUE;
    NameIndex_Put(&sCompanionIndex, e->id, (u32)slot, CompanionIdOf, NULL);
    return TRUE;
}

const ContentKind gContentCompanions = { "companions", "companion", CompanionsApply, NULL, NULL, NULL, FALSE, FALSE, NULL };

static const char *CompanionCmdName(s16 cmd)
{
    switch (cmd) {
        case 0:
            return "follow";
        case 1:
            return "return";
        case 4:
            return "hurt";
        case 5:
            return "attack_return";
        case 6:
            return "lend";
        case 7:
            return "lend_air";
        case 9:
            return "attack";
        case 10:
            return "attack_air";
        case 12:
            return "tag_hold";
        case 13:
            return "trick_attack";
        default:
            return NULL;
    }
}

static CheeseFollower *CheckCompanionData(lua_State *L, int idx)
{
    (void)luaL_checkudata(L, idx, MT_COMPANION);
    if (gStageData.cheeseTask == NULL) {
        luaL_error(L, "companion task is no longer active");
    }
    return (CheeseFollower *)TASK_PAYLOAD(gStageData.cheeseTask);
}

static void EnsureCompanionStateTable(lua_State *L)
{
    if (sCompanionStateRef == LUA_NOREF) {
        lua_newtable(L);
        sCompanionStateRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
}

static int Companion_SetAnim(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:set_anim");
    CheeseFollower *c = CheckCompanionData(L, 1);
    const char *animName = luaL_checkstring(L, 2);
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    s16 animId = (s16)SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "companion:set_anim: unknown animation '%s'", animName);
    }
    SpriteInstanceHb2 *s = &c->s;
    s->animId = (AnimIndex)animId;
    s->variant = variant;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->lastVariantId = -1;
    s->hitboxSlots[0].index = -1;
    s->hitboxSlots[1].index = -1;
    return 0;
}

static int Companion_UpdateSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:update_sprite");
    CheeseFollower *c = CheckCompanionData(L, 1);
    SpriteAnim_Step((SpriteInstance *)&c->s);
    lua_pushboolean(L, (c->s.frameFlags & 0x4000) != 0);
    return 1;
}

static int Companion_DrawSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:draw_sprite");
    CheeseFollower *c = CheckCompanionData(L, 1);
    if (!(c->moveState & CHEESE_MOVE_HIDDEN)) {
        c->s.x = (s16)(I(c->qWorldX) - gCameraState.x + c->spriteOffsetX);
        c->s.y = (s16)(I(c->qWorldY) - gCameraState.y + c->spriteOffsetY);
        SpriteDraw_Emit((SpriteInstance *)&c->s);
    }
    return 0;
}

static int Companion_UpdateAndDraw(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:update_and_draw");
    CheeseFollower *c = CheckCompanionData(L, 1);
    PlayerActor *player = c->player;
    SpriteInstanceHb2 *s = &c->s;
    if (player == NULL || player->identityBits.inputSource == 5) {
        lua_pushboolean(L, 0);
        return 1;
    }
    s->x = (s16)(I(c->qWorldX) - gCameraState.x + c->spriteOffsetX);
    s->y = (s16)(I(c->qWorldY) - gCameraState.y + c->spriteOffsetY);
    if (player->bodyDraw != NULL) {
        s->oamOrderBits = (u16)(player->bodyDraw->s.oamOrderBits + SPRITE_OAM_ORDER_BITS(1));
        s->frameFlags &= ~0x3000u;
        s->frameFlags |= (player->bodyDraw->s.frameFlags & 0x3000u);
    }
    if (c->animIndex > 0xCu) {
        if (player->bodyDraw != NULL) {
            s->colors = player->bodyDraw->s.colors;
            s->look = player->bodyDraw->s.look;
            s->underwaterColors = player->bodyDraw->s.underwaterColors;
            s->underwaterLook = player->bodyDraw->s.underwaterLook;
        }
        s->frameFlags |= MOVE_FLAG_SPECIAL_LOCOMOTION;
    } else {
        s->colors = COLORS_NONE;
        s->look = LOOK_NONE;
        s->underwaterColors = COLORS_NONE;
        s->underwaterLook = LOOK_NONE;
        s->frameFlags &= ~MOVE_FLAG_SPECIAL_LOCOMOTION;
    }
    if (c->moveState & CHEESE_MOVE_MIRRORED) {
        FRAME_BIT_LOWER(s, X_FLIP);
    } else {
        FRAME_BIT_RAISE(s, X_FLIP);
    }
    if (player->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        FRAME_BIT_RAISE(s, Y_FLIP);
    } else {
        FRAME_BIT_LOWER(s, Y_FLIP);
    }
    SpriteAnim_Step((SpriteInstance *)s);
    if (!(c->moveState & CHEESE_MOVE_HIDDEN)) {
        SpriteDraw_Emit((SpriteInstance *)s);
    }
    lua_pushboolean(L, (s->frameFlags & 0x4000) != 0);
    return 1;
}

static int Companion_HitboxesClear(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:hitboxes_clear");
    CheeseFollower *c = CheckCompanionData(L, 1);
    c->s.hitboxSlots[0].index = -1;
    c->s.hitboxSlots[1].index = -1;
    return 0;
}

static int Companion_Destroy(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:destroy");
    (void)luaL_checkudata(L, 1, MT_COMPANION);
    if (gStageData.cheeseTask != NULL) {
        Tasks_Kill(gStageData.cheeseTask);
        gStageData.cheeseTask = NULL;
    }
    return 0;
}

static int Companion_SendMpOwner(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:send_mp_owner");
    CheckCompanionData(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
        int idx = (int)(p - &gPlayers[0]);
        if (idx >= 0 && idx < 4 && idx == gStageData.playerIndex) {
            MpSync_QueueOpponentChoiceEvent((u8)idx);
        }
    }
    return 0;
}

static int Companion_Index(lua_State *L)
{
    CompanionProxy *cp = (CompanionProxy *)luaL_checkudata(L, 1, MT_COMPANION);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, gStageData.cheeseTask != NULL);
        return 1;
    }
    if (strcmp(k, "state") == 0) {
        EnsureCompanionStateTable(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, sCompanionStateRef);
        return 1;
    }
    if (strcmp(k, "tunables") == 0) {
        int slot = cp->compSlot;
        if (slot < 0 && sActiveCompanionId[0] != '\0') {
            slot = FindCompanion(sActiveCompanionId);
        }
        if (slot >= 0 && slot < (int)sCompanions.count && COMPANION(slot)->tunablesRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, COMPANION(slot)->tunablesRef);
        } else {
            lua_newtable(L);
        }
        return 1;
    }
    CheeseFollower *c = CheckCompanionData(L, 1);
    if (strcmp(k, "x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldX);
    } else if (strcmp(k, "y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldY);
    } else if (strcmp(k, "target_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qTargetX);
    } else if (strcmp(k, "target_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qTargetY);
    } else if (strcmp(k, "offset_x") == 0) {
        lua_pushinteger(L, (lua_Integer)c->spriteOffsetX);
    } else if (strcmp(k, "offset_y") == 0) {
        lua_pushinteger(L, (lua_Integer)c->spriteOffsetY);
    } else if (strcmp(k, "speed_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qMoveSpeed);
    } else if (strcmp(k, "move_state") == 0) {
        lua_pushinteger(L, (lua_Integer)c->moveState);
    } else if (strcmp(k, "facing_left") == 0) {
        lua_pushboolean(L, (c->moveState & CHEESE_MOVE_MIRRORED) != 0);
    } else if (strcmp(k, "attacking") == 0) {
        lua_pushboolean(L, (c->moveState & CMS_ATTACKING) != 0);
    } else if (strcmp(k, "invisible") == 0) {
        lua_pushboolean(L, (c->moveState & CHEESE_MOVE_HIDDEN) != 0);
    } else if (strcmp(k, "cmd") == 0) {
        lua_pushinteger(L, (lua_Integer)c->action);
    } else if (strcmp(k, "anim_idx") == 0) {
        lua_pushinteger(L, (lua_Integer)c->animIndex);
    } else if (strcmp(k, "timer") == 0) {
        lua_pushinteger(L, (lua_Integer)c->stateTimer);
    } else if (strcmp(k, "phase") == 0) {
        lua_pushinteger(L, (lua_Integer)c->orbitPhase);
    } else if (strcmp(k, "owner_facing") == 0) {
        lua_pushinteger(L, (lua_Integer)c->holderFacingLeft);
    } else if (strcmp(k, "owner_angle") == 0) {
        lua_pushinteger(L, (lua_Integer)c->holderRotation);
    } else if (strcmp(k, "owner") == 0) {
        if (c->player != NULL) {
            ModLuaApi_PushPlayer(L, c->player);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "lent_from") == 0) {
        if (c->lenderPlayer != NULL) {
            ModLuaApi_PushPlayer(L, c->lenderPlayer);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "anim_done") == 0) {
        lua_pushboolean(L, (c->s.frameFlags & 0x4000) != 0);
    } else if (strcmp(k, "frame_flags") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.frameFlags);
    } else if (strcmp(k, "oam_flags") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.oamOrderBits);
    } else if (strcmp(k, "anim_speed") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.playbackRate);
    } else if (strcmp(k, "sprite_anim") == 0) {
        lua_pushstring(L, SpriteStore_AnimName(c->s.animId));
    } else if (strcmp(k, "sprite_variant") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.variant);
    } else if (strcmp(k, "set_anim") == 0) {
        lua_pushcfunction(L, Companion_SetAnim);
    } else if (strcmp(k, "update_and_draw") == 0) {
        lua_pushcfunction(L, Companion_UpdateAndDraw);
    } else if (strcmp(k, "update_sprite") == 0) {
        lua_pushcfunction(L, Companion_UpdateSprite);
    } else if (strcmp(k, "draw_sprite") == 0) {
        lua_pushcfunction(L, Companion_DrawSprite);
    } else if (strcmp(k, "hitboxes_clear") == 0) {
        lua_pushcfunction(L, Companion_HitboxesClear);
    } else if (strcmp(k, "destroy") == 0) {
        lua_pushcfunction(L, Companion_Destroy);
    } else if (strcmp(k, "send_mp_owner") == 0) {
        lua_pushcfunction(L, Companion_SendMpOwner);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Companion_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to companion");
    CheeseFollower *c = CheckCompanionData(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "x_q") == 0) {
        c->qWorldX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "y_q") == 0) {
        c->qWorldY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_x_q") == 0) {
        c->qTargetX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_y_q") == 0) {
        c->qTargetY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_x") == 0) {
        c->spriteOffsetX = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_y") == 0) {
        c->spriteOffsetY = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_q") == 0) {
        c->qMoveSpeed = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_state") == 0) {
        c->moveState = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "facing_left") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CHEESE_MOVE_MIRRORED;
        } else {
            c->moveState &= (u16)~CHEESE_MOVE_MIRRORED;
        }
    } else if (strcmp(k, "attacking") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CMS_ATTACKING;
        } else {
            c->moveState &= (u16)~CMS_ATTACKING;
        }
    } else if (strcmp(k, "invisible") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CHEESE_MOVE_HIDDEN;
        } else {
            c->moveState &= (u16)~CHEESE_MOVE_HIDDEN;
        }
    } else if (strcmp(k, "cmd") == 0) {
        c->action = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_idx") == 0) {
        c->animIndex = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "timer") == 0) {
        c->stateTimer = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "phase") == 0) {
        c->orbitPhase = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner_facing") == 0) {
        c->holderFacingLeft = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner_angle") == 0) {
        c->holderRotation = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner") == 0) {
        c->player = lua_isnil(L, 3) ? NULL : ModLuaApi_CheckPlayer(L, 3);
    } else if (strcmp(k, "lent_from") == 0) {
        c->lenderPlayer = lua_isnil(L, 3) ? NULL : ModLuaApi_CheckPlayer(L, 3);
    } else if (strcmp(k, "anim_done") == 0) {
        if (lua_toboolean(L, 3)) {
            c->s.frameFlags |= 0x4000u;
        } else {
            c->s.frameFlags &= ~0x4000u;
        }
    } else if (strcmp(k, "frame_flags") == 0) {
        c->s.frameFlags = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "oam_flags") == 0) {
        c->s.oamOrderBits = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_speed") == 0) {
        c->s.playbackRate = (u8)(u32)luaL_checkinteger(L, 3);
    } else {
        return luaL_error(L, "companion field '%s' is read-only or unknown", k);
    }
    return 0;
}

static int Companion_Eq(lua_State *L)
{
    CompanionProxy *a = (CompanionProxy *)luaL_testudata(L, 1, MT_COMPANION);
    CompanionProxy *b = (CompanionProxy *)luaL_testudata(L, 2, MT_COMPANION);
    lua_pushboolean(L, (a != NULL && b != NULL && a->compSlot == b->compSlot) ? 1 : 0);
    return 1;
}

static void PushCompanionWithSlot(lua_State *L, int slot)
{
    CompanionProxy *cp = (CompanionProxy *)lua_newuserdatauv(L, sizeof(CompanionProxy), 0);
    cp->compSlot = slot;
    luaL_setmetatable(L, MT_COMPANION);
}

void ModLuaMovesInt_PushCompanion(lua_State *L)
{
    PushCompanionWithSlot(L, -1);
}

bool32 ModCompanion_HasLua(const char *id)
{
    return (id != NULL && id[0] != '\0' && !Content_IsDisabled(&gContentCompanions, id) && FindCompanion(id) >= 0);
}

bool32 ModCompanion_DispatchInit(const char *id, struct PlayerActor *owner)
{
    lua_State *L = ModLua_State();
    if (L == NULL || id == NULL || !ModCompanion_HasLua(id)) {
        return FALSE;
    }
    int slot = FindCompanion(id);
    if (slot < 0) {
        return FALSE;
    }
    snprintf(sActiveCompanionId, sizeof(sActiveCompanionId), "%s", id);
    if (sCompanionStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sCompanionStateRef);
        sCompanionStateRef = LUA_NOREF;
    }
    EnsureCompanionStateTable(L);
    LuaCompanion *e = COMPANION(slot);
    if (e->initRef == LUA_NOREF) {
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->initRef);
    PushCompanionWithSlot(L, slot);
    int nargs = 1;
    if (owner != NULL) {
        ModLuaApi_PushPlayer(L, owner);
        nargs++;
    }
    ModLua_PCall(e->ownerMod, nargs, 0, "companion.init");
    lua_settop(L, base);
    return TRUE;
}

bool32 ModCompanion_DispatchUpdate(const char *id)
{
    lua_State *L = ModLua_State();
    const char *useId = (id != NULL && id[0] != '\0') ? id : sActiveCompanionId;
    if (L == NULL || useId[0] == '\0' || !ModCompanion_HasLua(useId)) {
        return FALSE;
    }
    int slot = FindCompanion(useId);
    if (slot < 0) {
        return FALSE;
    }
    LuaCompanion *e = COMPANION(slot);
    if (e->updateRef == LUA_NOREF) {
        return FALSE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->updateRef);
    PushCompanionWithSlot(L, slot);
    ModLua_PCall(e->ownerMod, 1, 0, "companion.update");
    lua_settop(L, base);
    return TRUE;
}

bool32 ModCompanion_DispatchCommand(const char *id, s16 cmd, struct PlayerActor *p)
{
    lua_State *L = ModLua_State();
    const char *useId = (id != NULL && id[0] != '\0') ? id : sActiveCompanionId;
    if (L == NULL || useId[0] == '\0' || !ModCompanion_HasLua(useId)) {
        return FALSE;
    }
    int slot = FindCompanion(useId);
    if (slot < 0) {
        return FALSE;
    }
    LuaCompanion *e = COMPANION(slot);
    if (e->commandRef == LUA_NOREF) {
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->commandRef);
    PushCompanionWithSlot(L, slot);
    lua_pushinteger(L, (lua_Integer)cmd);
    if (p != NULL) {
        ModLuaApi_PushPlayer(L, p);
    } else {
        lua_pushnil(L);
    }
    const char *cmdName = CompanionCmdName(cmd);
    if (cmdName != NULL) {
        lua_pushstring(L, cmdName);
    } else {
        lua_pushnil(L);
    }
    ModLua_PCall(e->ownerMod, 4, 0, "companion.command");
    lua_settop(L, base);
    return TRUE;
}

void ModCompanion_OnTaskDestroy(void)
{
    lua_State *L = ModLua_State();
    if (L != NULL && sCompanionStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sCompanionStateRef);
    }
    sCompanionStateRef = LUA_NOREF;
    sActiveCompanionId[0] = '\0';
}

void ModLuaMovesInt_CompanionInstall(lua_State *L)
{
    CompanionListsInit();

    luaL_newmetatable(L, MT_COMPANION);
    lua_pushcfunction(L, Companion_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, Companion_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, Companion_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentCompanions);
    lua_setfield(L, -2, "companions");
}

void ModLuaMovesInt_CompanionReset(lua_State *L)
{
    if (sCompanionReady) {
        for (u32 i = 0; i < sCompanions.count; i++) {
            FreeCompanionRefs(L, COMPANION(i));
        }
        GrowList_Clear(&sCompanions);
        NameIndex_Clear(&sCompanionIndex);
    }
    if (L != NULL && sCompanionStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sCompanionStateRef);
    }
    sCompanionStateRef = LUA_NOREF;
    sActiveCompanionId[0] = '\0';
}
