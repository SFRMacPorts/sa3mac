#include "mod_lua_moves_internal.h"

/*
 * Step 3D — Companion (Cheese) Registry & Bridge (`sa3.companions`).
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

static Cheese *CheckCompanionData(lua_State *L, int idx)
{
    (void)luaL_checkudata(L, idx, MT_COMPANION);
    if (gStageData.taskCheese == NULL) {
        luaL_error(L, "companion task is no longer active");
    }
    return (Cheese *)TASK_DATA(gStageData.taskCheese);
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
    Cheese *c = CheckCompanionData(L, 1);
    const char *animName = luaL_checkstring(L, 2);
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    s16 animId = (s16)SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "companion:set_anim: unknown animation '%s'", animName);
    }
    Sprite2 *s = &c->s;
    s->anim = (AnimId)animId;
    s->variant = variant;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->prevVariant = -1;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
    return 0;
}

static int Companion_UpdateSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:update_sprite");
    Cheese *c = CheckCompanionData(L, 1);
    UpdateSpriteAnimation((Sprite *)&c->s);
    lua_pushboolean(L, (c->s.frameFlags & 0x4000) != 0);
    return 1;
}

static int Companion_DrawSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:draw_sprite");
    Cheese *c = CheckCompanionData(L, 1);
    if (!(c->moveState & CMS_INVISIBLE)) {
        c->s.x = (s16)(I(c->qWorldX) - gCamera.x + c->unk10);
        c->s.y = (s16)(I(c->qWorldY) - gCamera.y + c->unk12);
        DisplaySprite((Sprite *)&c->s);
    }
    return 0;
}

static int Companion_UpdateAndDraw(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:update_and_draw");
    Cheese *c = CheckCompanionData(L, 1);
    Player *player = c->player;
    Sprite2 *s = &c->s;
    if (player == NULL || player->charFlags.someIndex == 5) {
        lua_pushboolean(L, 0);
        return 1;
    }
    s->x = (s16)(I(c->qWorldX) - gCamera.x + c->unk10);
    s->y = (s16)(I(c->qWorldY) - gCamera.y + c->unk12);
    if (player->spriteInfoBody != NULL) {
        s->oamFlags = (u16)(player->spriteInfoBody->s.oamFlags + SPRITE_OAM_ORDER(1));
        s->frameFlags &= ~0x3000u;
        s->frameFlags |= (player->spriteInfoBody->s.frameFlags & 0x3000u);
    }
    if (c->unk19 > 0xCu) {
        s->frameFlags |= MOVESTATE_40000;
    } else {
        s->frameFlags &= ~MOVESTATE_40000;
    }
    if (c->moveState & CMS_FACING_LEFT) {
        SPRITE_FLAG_CLEAR(s, X_FLIP);
    } else {
        SPRITE_FLAG_SET(s, X_FLIP);
    }
    if (player->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        SPRITE_FLAG_SET(s, Y_FLIP);
    } else {
        SPRITE_FLAG_CLEAR(s, Y_FLIP);
    }
    UpdateSpriteAnimation((Sprite *)s);
    if (!(c->moveState & CMS_INVISIBLE)) {
        DisplaySprite((Sprite *)s);
    }
    lua_pushboolean(L, (s->frameFlags & 0x4000) != 0);
    return 1;
}

static int Companion_HitboxesClear(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:hitboxes_clear");
    Cheese *c = CheckCompanionData(L, 1);
    c->s.hitboxes[0].index = -1;
    c->s.hitboxes[1].index = -1;
    return 0;
}

static int Companion_Destroy(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "companion:destroy");
    (void)luaL_checkudata(L, 1, MT_COMPANION);
    if (gStageData.taskCheese != NULL) {
        TaskDestroy(gStageData.taskCheese);
        gStageData.taskCheese = NULL;
    }
    return 0;
}

static int Companion_Index(lua_State *L)
{
    CompanionProxy *cp = (CompanionProxy *)luaL_checkudata(L, 1, MT_COMPANION);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, gStageData.taskCheese != NULL);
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
    Cheese *c = CheckCompanionData(L, 1);
    if (strcmp(k, "x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldX);
    } else if (strcmp(k, "y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldY);
    } else if (strcmp(k, "target_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldX2);
    } else if (strcmp(k, "target_y_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->qWorldY2);
    } else if (strcmp(k, "offset_x") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk10);
    } else if (strcmp(k, "offset_y") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk12);
    } else if (strcmp(k, "speed_q") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk14);
    } else if (strcmp(k, "move_state") == 0) {
        lua_pushinteger(L, (lua_Integer)c->moveState);
    } else if (strcmp(k, "facing_left") == 0) {
        lua_pushboolean(L, (c->moveState & CMS_FACING_LEFT) != 0);
    } else if (strcmp(k, "attacking") == 0) {
        lua_pushboolean(L, (c->moveState & CMS_2) != 0);
    } else if (strcmp(k, "invisible") == 0) {
        lua_pushboolean(L, (c->moveState & CMS_INVISIBLE) != 0);
    } else if (strcmp(k, "cmd") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk18);
    } else if (strcmp(k, "anim_idx") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk19);
    } else if (strcmp(k, "timer") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk1A);
    } else if (strcmp(k, "phase") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk1B);
    } else if (strcmp(k, "owner_facing") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk1C);
    } else if (strcmp(k, "owner_angle") == 0) {
        lua_pushinteger(L, (lua_Integer)c->unk1D);
    } else if (strcmp(k, "owner") == 0) {
        if (c->player != NULL) {
            ModLuaApi_PushPlayer(L, c->player);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "lent_from") == 0) {
        if (c->unk54 != NULL) {
            ModLuaApi_PushPlayer(L, c->unk54);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "anim_done") == 0) {
        lua_pushboolean(L, (c->s.frameFlags & 0x4000) != 0);
    } else if (strcmp(k, "frame_flags") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.frameFlags);
    } else if (strcmp(k, "oam_flags") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.oamFlags);
    } else if (strcmp(k, "anim_speed") == 0) {
        lua_pushinteger(L, (lua_Integer)c->s.animSpeed);
    } else if (strcmp(k, "sprite_anim") == 0) {
        lua_pushstring(L, SpriteStore_AnimName(c->s.anim));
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
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Companion_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to companion");
    Cheese *c = CheckCompanionData(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "x_q") == 0) {
        c->qWorldX = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "y_q") == 0) {
        c->qWorldY = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_x_q") == 0) {
        c->qWorldX2 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "target_y_q") == 0) {
        c->qWorldY2 = (s32)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_x") == 0) {
        c->unk10 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "offset_y") == 0) {
        c->unk12 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "speed_q") == 0) {
        c->unk14 = (s16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "move_state") == 0) {
        c->moveState = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "facing_left") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CMS_FACING_LEFT;
        } else {
            c->moveState &= (u16)~CMS_FACING_LEFT;
        }
    } else if (strcmp(k, "attacking") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CMS_2;
        } else {
            c->moveState &= (u16)~CMS_2;
        }
    } else if (strcmp(k, "invisible") == 0) {
        if (lua_toboolean(L, 3)) {
            c->moveState |= CMS_INVISIBLE;
        } else {
            c->moveState &= (u16)~CMS_INVISIBLE;
        }
    } else if (strcmp(k, "cmd") == 0) {
        c->unk18 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_idx") == 0) {
        c->unk19 = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "timer") == 0) {
        c->unk1A = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "phase") == 0) {
        c->unk1B = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner_facing") == 0) {
        c->unk1C = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner_angle") == 0) {
        c->unk1D = (u8)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "owner") == 0) {
        c->player = lua_isnil(L, 3) ? NULL : ModLuaApi_CheckPlayer(L, 3);
    } else if (strcmp(k, "lent_from") == 0) {
        c->unk54 = lua_isnil(L, 3) ? NULL : ModLuaApi_CheckPlayer(L, 3);
    } else if (strcmp(k, "anim_done") == 0) {
        if (lua_toboolean(L, 3)) {
            c->s.frameFlags |= 0x4000u;
        } else {
            c->s.frameFlags &= ~0x4000u;
        }
    } else if (strcmp(k, "frame_flags") == 0) {
        c->s.frameFlags = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "oam_flags") == 0) {
        c->s.oamFlags = (u16)(u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "anim_speed") == 0) {
        c->s.animSpeed = (u8)(u32)luaL_checkinteger(L, 3);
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

bool32 ModCompanion_DispatchInit(const char *id, struct Player *owner)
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

bool32 ModCompanion_DispatchCommand(const char *id, s16 cmd, struct Player *p)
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
