#include <stdio.h>
#include <string.h>

#include "global.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "mod_lua_content_internal.h"

/*
 * Character & pair Lua hook storage/dispatchers, GC-safe character/interaction
 * buffers, and interaction/hook table readers.
 */

/* Each character's Lua hooks, by roster id: a list that follows the roster (LIMITS_PLAN.md Kind A, frozen
 * when the game starts with the rest). */
typedef struct {
    int refs[MOD_CHAR_HOOK_COUNT];
    int mod;
} CharHooks;
static GrowList sCharHooks; /* CharHooks */
static bool8 sCharHooksInit = FALSE;
#define CHAR_HOOKS(i) GROW_LIST_AT(&sCharHooks, CharHooks, (i))

static void FreezeCharHooks(void) { GrowList_Freeze(&sCharHooks); }
static void UnfreezeCharHooks(void) { sCharHooks.frozen = FALSE; }

static const char *const kCharHookNames[MOD_CHAR_HOOK_COUNT] = {
    "on_init",
    "on_update",
    "on_hurt",
    "on_death",
    "on_ring_gain",
    "on_ring_loss",
    "on_stage_clear",
};

const char *ModLuaContent_CharHookName(int hook)
{
    return (hook >= 0 && hook < MOD_CHAR_HOOK_COUNT) ? kCharHookNames[hook] : NULL;
}

void ModLuaContent_ClearCharHooks(void)
{
    if (!sCharHooksInit) {
        GrowList_Init(&sCharHooks, sizeof(CharHooks), GROW_LIST_CEILING, "characters' Lua hooks");
        ModLimits_RegisterFreeze(FreezeCharHooks, UnfreezeCharHooks);
    }
    GrowList_Clear(&sCharHooks); /* the VM is going away: its references with it */
    sCharHooksInit = TRUE;
}

/* The hooks of roster entry rosterId (the list grows to hold it); NULL past the ceiling or once frozen. */
static CharHooks *CharHooksFor(int rosterId, char *err, size_t errSize)
{
    while ((int)sCharHooks.count <= rosterId) {
        CharHooks *h = (CharHooks *)GrowList_Add(&sCharHooks, err, errSize);
        if (h == NULL) {
            return NULL;
        }
        for (int k = 0; k < MOD_CHAR_HOOK_COUNT; k++) {
            h->refs[k] = LUA_NOREF;
        }
        h->mod = -1;
    }
    return CHAR_HOOKS(rosterId);
}

/* Each interaction's Lua hooks (on_pair_init, on_pair_update, tag_action fn), by interaction index. */
typedef struct {
    int refs[3][MOD_PAIR_HOOK_COUNT]; /* 0=shared, 1=as_leader, 2=as_partner */
    int mod;
} PairHooks;
static GrowList sPairHooks; /* PairHooks */
static bool8 sPairHooksInit = FALSE;
#define PAIR_HOOKS(i) GROW_LIST_AT(&sPairHooks, PairHooks, (i))

static void FreezePairHooks(void) { GrowList_Freeze(&sPairHooks); }
static void UnfreezePairHooks(void) { sPairHooks.frozen = FALSE; }

static const char *const kPairHookNames[MOD_PAIR_HOOK_COUNT] = {
    "on_pair_init",
    "on_pair_update",
    "tag_action.ground",
    "tag_action.air",
};

void ModLuaContent_ClearPairHooks(void)
{
    if (!sPairHooksInit) {
        GrowList_Init(&sPairHooks, sizeof(PairHooks), GROW_LIST_CEILING, "interactions' Lua hooks");
        ModLimits_RegisterFreeze(FreezePairHooks, UnfreezePairHooks);
    }
    GrowList_Clear(&sPairHooks);
    sPairHooksInit = TRUE;
}

static PairHooks *PairHooksFor(int interactionIdx)
{
    if (!sPairHooksInit) {
        ModLuaContent_ClearPairHooks();
    }
    while ((int)sPairHooks.count <= interactionIdx) {
        PairHooks *h = (PairHooks *)GrowList_Add(&sPairHooks, NULL, 0);
        if (h == NULL) {
            return NULL;
        }
        for (int r = 0; r < 3; r++) {
            for (int k = 0; k < MOD_PAIR_HOOK_COUNT; k++) {
                h->refs[r][k] = LUA_NOREF;
            }
        }
        h->mod = -1;
    }
    return PAIR_HOOKS(interactionIdx);
}

static bool32 DispatchPairHook(int interactionIdx, int role, int hookKind, PlayerActor *self, PlayerActor *other)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !sPairHooksInit || interactionIdx < 0 || interactionIdx >= (int)sPairHooks.count || role < 0 || role >= 3
        || hookKind < 0 || hookKind >= MOD_PAIR_HOOK_COUNT) {
        return FALSE;
    }
    int ref = PAIR_HOOKS(interactionIdx)->refs[role][hookKind];
    if (ref == LUA_NOREF) {
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, self);
    ModLuaApi_PushPlayer(L, other);
    if (!ModLua_PCall(PAIR_HOOKS(interactionIdx)->mod, 2, 1, kPairHookNames[hookKind])) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        PAIR_HOOKS(interactionIdx)->refs[role][hookKind] = LUA_NOREF;
        ModLua_Log(PAIR_HOOKS(interactionIdx)->mod, "interaction hook '%s' disabled after error", kPairHookNames[hookKind]);
        return FALSE;
    }
    bool32 handled;
    if (hookKind == MOD_PAIR_HOOK_TAG_GROUND || hookKind == MOD_PAIR_HOOK_TAG_AIR) {
        /* A tag_action Lua function that returns nil (or truthy) handled the tag action; explicit false declines. */
        handled = lua_isnil(L, -1) ? TRUE : (lua_toboolean(L, -1) ? TRUE : FALSE);
    } else {
        handled = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    return handled;
}

static bool32 DispatchCharHook(int rosterId, int hook, PlayerActor *p, PlayerActor *partner)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !sCharHooksInit || rosterId < 0 || rosterId >= (int)sCharHooks.count || hook < 0 || hook >= MOD_CHAR_HOOK_COUNT) {
        return FALSE;
    }
    int ref = CHAR_HOOKS(rosterId)->refs[hook];
    if (ref == LUA_NOREF) {
        return FALSE;
    }
    int nargs = 1;
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, p);
    if (partner != NULL) {
        ModLuaApi_PushPlayer(L, partner);
        nargs++;
    }
    if (!ModLua_PCall(CHAR_HOOKS(rosterId)->mod, nargs, 1, kCharHookNames[hook])) {
        /* a failing hook is switched off rather than erroring every frame */
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        CHAR_HOOKS(rosterId)->refs[hook] = LUA_NOREF;
        ModLua_Log(CHAR_HOOKS(rosterId)->mod, "character hook '%s' disabled after error", kCharHookNames[hook]);
        return FALSE;
    }
    bool32 handled = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return handled;
}

static void DispatchCharIntHook(int rosterId, int hook, PlayerActor *p, int argc, int a0, int a1, int a2)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !sCharHooksInit || rosterId < 0 || rosterId >= (int)sCharHooks.count || hook < 0 || hook >= MOD_CHAR_HOOK_COUNT) {
        return;
    }
    int ref = CHAR_HOOKS(rosterId)->refs[hook];
    if (ref == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, p);
    if (argc >= 1) lua_pushinteger(L, a0);
    if (argc >= 2) lua_pushinteger(L, a1);
    if (argc >= 3) lua_pushinteger(L, a2);
    if (!ModLua_PCall(CHAR_HOOKS(rosterId)->mod, 1 + argc, 0, kCharHookNames[hook])) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        CHAR_HOOKS(rosterId)->refs[hook] = LUA_NOREF;
        ModLua_Log(CHAR_HOOKS(rosterId)->mod, "character hook '%s' disabled after error", kCharHookNames[hook]);
    }
}

void ModLuaContent_BindPairHooks(lua_State *L, int tblIdx, int interactionIdx, int roleCode, int ownerMod)
{
    PairHooks *ph = PairHooksFor(interactionIdx);
    if (ph == NULL) {
        return;
    }
    ph->mod = ownerMod;
    for (int h = 0; h < 2; h++) {
        const char *k = (h == 0) ? "on_pair_init" : "on_pair_update";
        int hk = (h == 0) ? MOD_PAIR_HOOK_INIT : MOD_PAIR_HOOK_UPDATE;
        lua_getfield(L, tblIdx, k);
        if (ph->refs[roleCode][hk] != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, ph->refs[roleCode][hk]);
            ph->refs[roleCode][hk] = LUA_NOREF;
        }
        if (lua_isfunction(L, -1)) {
            ph->refs[roleCode][hk] = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            lua_pop(L, 1);
        }
    }
    lua_getfield(L, tblIdx, "tag_action");
    if (lua_istable(L, -1)) {
        int tIdx = lua_gettop(L);
        for (int a = 0; a < 2; a++) {
            const char *k = (a == 0) ? "ground" : "air";
            int hk = (a == 0) ? MOD_PAIR_HOOK_TAG_GROUND : MOD_PAIR_HOOK_TAG_AIR;
            lua_getfield(L, tIdx, k);
            if (ph->refs[roleCode][hk] != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, ph->refs[roleCode][hk]);
                ph->refs[roleCode][hk] = LUA_NOREF;
            }
            if (lua_isfunction(L, -1)) {
                ph->refs[roleCode][hk] = luaL_ref(L, LUA_REGISTRYINDEX);
            } else {
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 1);
    ModChar_SetPairHookDispatcher(DispatchPairHook);
}

/* ---- buffers an error (luaL_error) cannot leak ----
 * A character's definition and its interactions are read into Lua userdata whose __gc frees the lists
 * they own: an error part-way leaves them to the collector. */

#define MT_CHAR_DEF   "sa3.character_def_buffer"
#define MT_INTER_READ "sa3.interaction_buffer"

static int CharDefGc(lua_State *L)
{
    ModChar_FreeDef((ModCharDef *)lua_touserdata(L, 1));
    return 0;
}

/* A new definition with the defaults, on top of the stack. */
ModCharDef *ModLuaContent_NewOwnedDef(lua_State *L)
{
    ModCharDef *def = (ModCharDef *)lua_newuserdatauv(L, sizeof(ModCharDef), 0);
    memset(def, 0, sizeof(*def));
    if (luaL_newmetatable(L, MT_CHAR_DEF)) {
        lua_pushcfunction(L, CharDefGc);
        lua_setfield(L, -2, "__gc");
    }
    lua_setmetatable(L, -2);
    ModChar_InitDefaultDef(def, NULL);
    return def;
}

/* ---- interactions (Step 3C3 sounds + Step 3D full team-up schema) ---- */

static const char *const kAbilityBitNames[24] = {
    "boost",               /* bit 0:  0x000001 */
    "spin_dash",           /* bit 1:  0x000002 */
    "amy_leap",            /* bit 2:  0x000004 */
    "attack_ground_v1",    /* bit 3:  0x000008 */
    "attack_ground_v2",    /* bit 4:  0x000010 */
    "attack_ground_down",  /* bit 5:  0x000020 */
    "spin_roll",           /* bit 6:  0x000040 */
    "jump_air_v1",         /* bit 7:  0x000080 */
    "jump_air_v2",         /* bit 8:  0x000100 */
    "fly_boost",           /* bit 9:  0x000200 */
    "glide_homing",        /* bit 10: 0x000400 */
    "glide_v1",            /* bit 11: 0x000800 */
    "glide_v2",            /* bit 12: 0x001000 */
    "hammer_bounce",       /* bit 13: 0x002000 */
    "attack_air_v1",       /* bit 14: 0x004000 */
    "attack_air_v2",       /* bit 15: 0x008000 */
    "attack_air_up",       /* bit 16: 0x010000 */
    "attack_air_down",     /* bit 17: 0x020000 */
    "cream_boost",         /* bit 18: 0x040000 */
    "water_float_cream",   /* bit 19: 0x080000 */
    "water_float_knuckles",/* bit 20: 0x100000 */
    "underwater_swim",     /* bit 21: 0x200000 */
    "underwater_swim_alt", /* bit 22: 0x400000 */
    "air_trick",           /* bit 23: 0x800000 */
};

static int FindAbilityBitName(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < 24; i++) {
        if (strcmp(kAbilityBitNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

static const char *const kPairMoveNames[MOD_PAIR_MOVE_COUNT] = {
    "jump_air",
    "underwater_action",
    "underwater_action_alt",
    "attack_ground",
    "attack_ground_down",
    "attack_air",
    "attack_air_up",
    "attack_air_down",
    "trick_up",
    "trick_side",
    "trick_neutral",
    "trick_down",
    "tag_ground",
    "tag_air",
    "rail_action",
};

static int FindPairMoveCtx(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < MOD_PAIR_MOVE_COUNT; i++) {
        if (strcmp(kPairMoveNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

typedef struct {
    char other[MOD_CHAR_ID_LEN];
    ModCharInteractionRole shared, leader, partner;
} InteractionRead;

typedef struct {
    int cap;
    InteractionRead reads[];
} InteractionReads;

static int InteractionReadsGc(lua_State *L)
{
    InteractionReads *b = (InteractionReads *)lua_touserdata(L, 1);
    for (int i = 0; i < b->cap; i++) {
        ModChar_FreeInteractionRole(&b->reads[i].shared);
        ModChar_FreeInteractionRole(&b->reads[i].leader);
        ModChar_FreeInteractionRole(&b->reads[i].partner);
    }
    b->cap = 0;
    return 0;
}

static void ReadAbilityBits(lua_State *L, int idx, const char *where, u32 *outBits, bool8 *outHas)
{
    idx = lua_absindex(L, idx);
    if (lua_isnil(L, idx)) {
        return;
    }
    if (lua_isinteger(L, idx)) {
        *outBits = (u32)lua_tointeger(L, idx);
        *outHas = TRUE;
        return;
    }
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: a list of ability flag names (e.g. { \"boost\", \"spin_dash\", \"spin_roll\" }), a map of { flag = true }, or an integer bitmask",
                   where);
    }
    u32 bits = 0;
    lua_Integer seq = (lua_Integer)lua_rawlen(L, idx);
    for (lua_Integer i = 1; i <= seq; i++) {
        lua_rawgeti(L, idx, i);
        if (lua_type(L, -1) != LUA_TSTRING) {
            luaL_error(L, "%s[%d]: an ability flag name (a string)", where, (int)i);
        }
        const char *flag = lua_tostring(L, -1);
        int bit = FindAbilityBitName(flag);
        if (bit < 0) {
            luaL_error(L, "%s[%d]: unknown ability flag '%s'", where, (int)i, flag);
        }
        bits |= (1u << bit);
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        if (lua_isinteger(L, -2) && lua_tointeger(L, -2) >= 1 && lua_tointeger(L, -2) <= seq) {
            lua_pop(L, 1);
            continue;
        }
        if (lua_type(L, -2) != LUA_TSTRING) {
            luaL_error(L, "%s: ability flag keys must be strings", where);
        }
        const char *flag = lua_tostring(L, -2);
        int bit = FindAbilityBitName(flag);
        if (bit < 0) {
            luaL_error(L, "%s.%s: unknown ability flag '%s'", where, flag, flag);
        }
        if (!lua_isboolean(L, -1)) {
            luaL_error(L, "%s.%s: true or false", where, flag);
        }
        if (lua_toboolean(L, -1)) {
            bits |= (1u << bit);
        }
        lua_pop(L, 1);
    }
    *outBits = bits;
    *outHas = TRUE;
}

static void ReadRoleFields(lua_State *L, int idx, const char *where, ModCharInteractionRole *out, bool32 isTopEntry)
{
    static const char *const kRoleFields[] = {
        "sounds", "animations", "moves", "tag_action", "ability_bits", "team_type",
        "team_name", "team_description", "team_banner", "partner_ai", "on_pair_init", "on_pair_update",
    };
    static const char *const kEntryFields[] = {
        "sounds", "animations", "moves", "tag_action", "ability_bits", "team_type",
        "team_name", "team_description", "team_banner", "partner_ai", "on_pair_init", "on_pair_update",
        "as_leader", "as_partner",
    };
    char what[256];
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: a table", where);
    }
    if (isTopEntry) {
        ModLuaContent_CheckKeys(L, idx, where, kEntryFields, (int)ARRAY_COUNT(kEntryFields),
                                "sounds, animations, moves, tag_action, ability_bits, team_type, team_name, team_description, "
                                "team_banner, partner_ai, on_pair_init, on_pair_update, as_leader, as_partner");
    } else {
        ModLuaContent_CheckKeys(L, idx, where, kRoleFields, (int)ARRAY_COUNT(kRoleFields),
                                "sounds, animations, moves, tag_action, ability_bits, team_type, team_name, team_description, "
                                "team_banner, partner_ai, on_pair_init, on_pair_update");
    }

    /* sounds */
    lua_getfield(L, idx, "sounds");
    snprintf(what, sizeof(what), "%s.sounds", where);
    ModLuaAudio_ReadSoundTable(L, lua_gettop(L), what, &out->sounds, NULL, NULL);
    lua_pop(L, 1);

    /* animations (validated here; resolved to anim IDs in ModLuaContent_ResolveCharacters) */
    lua_getfield(L, idx, "animations");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s.animations: a table { [slot] = \"anim_id\" | { \"anim_id\", variant } }", where);
        }
        int aIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, aIdx) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING) {
                luaL_error(L, "%s.animations: keys must be animation slot names", where);
            }
            snprintf(what, sizeof(what), "%s.animations.%s", where, lua_tostring(L, -2));
            ModLuaContent_CheckSlotName(L, lua_tostring(L, -2), what);
            ModLuaContent_CheckAnimRefShape(L, -1, what, FALSE);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* moves */
    lua_getfield(L, idx, "moves");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s.moves: a table { [context] = \"move_id\" | false }", where);
        }
        int mIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, mIdx) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING) {
                luaL_error(L, "%s.moves: keys must be move context names", where);
            }
            const char *ctxName = lua_tostring(L, -2);
            int ctx = FindPairMoveCtx(ctxName);
            if (ctx < 0) {
                luaL_error(L,
                           "%s.moves: '%s' is not a move context (contexts: jump_air, underwater_action, underwater_action_alt, "
                           "attack_ground, attack_ground_down, attack_air, attack_air_up, attack_air_down, trick_up, trick_side, "
                           "trick_neutral, trick_down, tag_ground, tag_air, rail_action)",
                           where, ctxName);
            }
            snprintf(what, sizeof(what), "%s.moves.%s", where, ctxName);
            ModLuaContent_ReadMoveId(L, -1, what, out->moves[ctx]);
            out->hasMove[ctx] = TRUE;
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* tag_action */
    lua_getfield(L, idx, "tag_action");
    if (!lua_isnil(L, -1)) {
        static const char *const kTagKeys[] = { "ground", "air" };
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s.tag_action: a table { ground = \"move_id\" | fn | false, air = \"move_id\" | fn | false }", where);
        }
        int tIdx = lua_gettop(L);
        snprintf(what, sizeof(what), "%s.tag_action", where);
        ModLuaContent_CheckKeys(L, tIdx, what, kTagKeys, 2, "ground, air");
        for (int a = 0; a < 2; a++) {
            const char *k = (a == 0) ? "ground" : "air";
            lua_getfield(L, tIdx, k);
            if (!lua_isnil(L, -1)) {
                char *dst = (a == 0) ? out->tagGroundMove : out->tagAirMove;
                bool8 *has = (a == 0) ? &out->hasTagGround : &out->hasTagAir;
                bool8 *isFn = (a == 0) ? &out->tagGroundIsFn : &out->tagAirIsFn;
                int hookBit = (a == 0) ? MOD_PAIR_HOOK_TAG_GROUND : MOD_PAIR_HOOK_TAG_AIR;
                dst[0] = '\0';
                *isFn = FALSE;
                *has = TRUE;
                if (lua_isfunction(L, -1)) {
                    *isFn = TRUE;
                    out->hookMask |= (u8)(1u << hookBit);
                } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                    /* explicit false: none */
                } else if (lua_type(L, -1) == LUA_TSTRING) {
                    if (strlen(lua_tostring(L, -1)) >= MOD_CHAR_MOVE_ID_LEN) {
                        luaL_error(L, "%s.tag_action.%s: a move's id is at most %d characters", where, k, MOD_CHAR_MOVE_ID_LEN - 1);
                    }
                    snprintf(dst, MOD_CHAR_MOVE_ID_LEN, "%s", lua_tostring(L, -1));
                } else {
                    luaL_error(L, "%s.tag_action.%s: a move id string, a function(leader, partner), or false", where, k);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* ability_bits */
    lua_getfield(L, idx, "ability_bits");
    snprintf(what, sizeof(what), "%s.ability_bits", where);
    ReadAbilityBits(L, lua_gettop(L), what, &out->abilityBits, &out->hasAbilityBits);
    lua_pop(L, 1);

    /* team_type */
    lua_getfield(L, idx, "team_type");
    if (!lua_isnil(L, -1)) {
        if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            out->teamType = MOD_TEAM_TYPE_NONE;
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            const char *tt = lua_tostring(L, -1);
            if (strcmp(tt, "speed") == 0 || strcmp(tt, "normal") == 0) {
                out->teamType = MOD_TEAM_TYPE_SPEED;
            } else if (strcmp(tt, "power") == 0) {
                out->teamType = MOD_TEAM_TYPE_POWER;
            } else if (strcmp(tt, "fly") == 0) {
                out->teamType = MOD_TEAM_TYPE_FLY;
            } else if (strcmp(tt, "none") == 0) {
                out->teamType = MOD_TEAM_TYPE_NONE;
            } else {
                luaL_error(L, "%s.team_type: '%s' is not a team type (\"speed\", \"power\", \"fly\", \"normal\", \"none\", or false)",
                           where, tt);
            }
        } else {
            luaL_error(L, "%s.team_type: \"speed\", \"power\", \"fly\", \"normal\", \"none\", or false", where);
        }
    }
    lua_pop(L, 1);

    /* team_name */
    lua_getfield(L, idx, "team_name");
    if (!lua_isnil(L, -1)) {
        out->hasTeamName = TRUE;
        snprintf(what, sizeof(what), "%s.team_name", where);
        ModLuaContent_ReadLangTextField(L, -1, what, out->teamName, sizeof(out->teamName), &out->teamNameByLang,
                                        &out->teamNameByLangCount, TRUE, 128);
    }
    lua_pop(L, 1);

    /* team_description */
    lua_getfield(L, idx, "team_description");
    if (!lua_isnil(L, -1)) {
        out->hasTeamDescription = TRUE;
        snprintf(what, sizeof(what), "%s.team_description", where);
        ModLuaContent_ReadLangTextField(L, -1, what, out->teamDescription, sizeof(out->teamDescription), &out->teamDescByLang,
                                        &out->teamDescByLangCount, TRUE, 256);
    }
    lua_pop(L, 1);

    /* team_banner */
    lua_getfield(L, idx, "team_banner");
    if (!lua_isnil(L, -1)) {
        out->hasTeamBanner = TRUE;
        snprintf(what, sizeof(what), "%s.team_banner", where);
        if (ModLuaContent_IsLocaleAnimMap(L, -1)) {
            ModLuaContent_CheckLocaleAnimMapShape(L, -1, what, TRUE);
        } else {
            ModLuaContent_CheckOptAnimRefOrNamedShape(L, -1, what, TRUE);
        }
    }
    lua_pop(L, 1);

    /* partner_ai */
    lua_getfield(L, idx, "partner_ai");
    if (!lua_isnil(L, -1)) {
        out->hasPartnerAi = TRUE;
        out->partnerAi[0] = '\0';
        if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            /* none */
        } else if (lua_type(L, -1) == LUA_TSTRING && lua_rawlen(L, -1) > 0 && lua_rawlen(L, -1) < MOD_CHAR_ID_LEN) {
            snprintf(out->partnerAi, sizeof(out->partnerAi), "%s", lua_tostring(L, -1));
        } else {
            luaL_error(L, "%s.partner_ai: a partner AI id string (1 to %d characters), or false", where, MOD_CHAR_ID_LEN - 1);
        }
    }
    lua_pop(L, 1);

    /* on_pair_init / on_pair_update */
    for (int h = 0; h < 2; h++) {
        const char *k = (h == 0) ? "on_pair_init" : "on_pair_update";
        int bit = (h == 0) ? MOD_PAIR_HOOK_INIT : MOD_PAIR_HOOK_UPDATE;
        lua_getfield(L, idx, k);
        if (lua_isfunction(L, -1)) {
            out->hookMask |= (u8)(1u << bit);
        } else if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
            luaL_error(L, "%s.%s: a function(self, partner), or false", where, k);
        }
        lua_pop(L, 1);
    }
}

/* interactions = { anyone = { ... }, [other id] = { ... as_leader = { ... }, as_partner = { ... } } }:
 * read whole into a buffer (an error leaves the character's entries as they were); with apply,
 * they then become the character's entries. CharsApply reads them once before the character is
 * defined (an error refuses it) and once after. */
void ModLuaContent_ReadInteractions(lua_State *L, int iIdx, const char *selfId, bool32 apply)
{
    InteractionReads *buf;
    InteractionRead *reads;
    int count = 0, cap = 0;
    char err[300];
    lua_pushnil(L);
    while (lua_next(L, iIdx) != 0) {
        cap++;
        lua_pop(L, 1);
    }
    /* zero-filled: every table empty, so the __gc frees whatever an error leaves half read */
    buf = (InteractionReads *)lua_newuserdatauv(L, sizeof(InteractionReads) + sizeof(InteractionRead) * (size_t)cap, 0);
    memset(buf, 0, sizeof(InteractionReads) + sizeof(InteractionRead) * (size_t)cap);
    buf->cap = cap;
    reads = buf->reads;
    for (int i = 0; i < cap; i++) {
        ModChar_InitInteractionRole(&reads[i].shared);
        ModChar_InitInteractionRole(&reads[i].leader);
        ModChar_InitInteractionRole(&reads[i].partner);
    }
    if (luaL_newmetatable(L, MT_INTER_READ)) {
        lua_pushcfunction(L, InteractionReadsGc);
        lua_setfield(L, -2, "__gc");
    }
    lua_setmetatable(L, -2);
    lua_pushnil(L);
    while (lua_next(L, iIdx) != 0) {
        char where[160];
        int e = lua_gettop(L);
        InteractionRead *r = &reads[(count < cap) ? count : 0];
        if (lua_type(L, -2) != LUA_TSTRING || lua_tostring(L, -2)[0] == '\0' || strlen(lua_tostring(L, -2)) >= MOD_CHAR_ID_LEN) {
            luaL_error(L, "interactions: its keys are other characters' ids, and anyone");
        }
        snprintf(where, sizeof(where), "interactions.%s", lua_tostring(L, -2));
        if (count >= cap) {
            luaL_error(L, "interactions: the table changed while it was read");
        }
        snprintf(r->other, sizeof(r->other), "%s", lua_tostring(L, -2));
        ReadRoleFields(L, e, where, &r->shared, TRUE);
        lua_getfield(L, e, "as_leader");
        if (!lua_isnil(L, -1)) {
            char what[200];
            snprintf(what, sizeof(what), "%s.as_leader", where);
            ReadRoleFields(L, lua_gettop(L), what, &r->leader, FALSE);
        }
        lua_pop(L, 1);
        lua_getfield(L, e, "as_partner");
        if (!lua_isnil(L, -1)) {
            char what[200];
            snprintf(what, sizeof(what), "%s.as_partner", where);
            ReadRoleFields(L, lua_gettop(L), what, &r->partner, FALSE);
        }
        lua_pop(L, 1);
        count++;
        lua_pop(L, 1);
    }
    if (!apply) {
        lua_pop(L, 1); /* the buffer (its __gc frees the tables) */
        return;
    }
    ModChar_ClearInteractions(selfId);
    for (int i = 0; i < count; i++) {
        if (ModChar_SetInteractionFull(selfId, reads[i].other, &reads[i].shared, &reads[i].leader, &reads[i].partner, err,
                                       sizeof(err))
            < 0) {
            luaL_error(L, "interactions.%s: %s", reads[i].other, err);
        }
    }
    lua_pop(L, 1); /* the buffer */
}

/* ---- hooks ---- */

void ModLuaContent_ReadHooks(lua_State *L, int defIdx, ModCharDef *def)
{
    def->hookMask = 0;
    for (int h = 0; h < MOD_CHAR_HOOK_COUNT; h++) {
        lua_getfield(L, defIdx, kCharHookNames[h]);
        if (lua_isfunction(L, -1)) {
            def->hookMask |= (u16)(1u << h);
        } else if (!lua_isnil(L, -1)) {
            luaL_error(L, "%s must be a function", kCharHookNames[h]);
        }
        lua_pop(L, 1);
    }
}

void ModLuaContent_ApplyCharHooks(lua_State *L, int defIdx, int rosterId)
{
    CharHooks *hooks;
    char err[160];
    if (!sCharHooksInit) {
        ModLuaContent_ClearCharHooks();
    }
    hooks = CharHooksFor(rosterId, err, sizeof(err));
    if (hooks == NULL) {
        luaL_error(L, "the character's hooks: %s", err);
        return;
    }
    hooks->mod = ModLua_CurrentMod();
    for (int h = 0; h < MOD_CHAR_HOOK_COUNT; h++) {
        lua_getfield(L, defIdx, kCharHookNames[h]);
        if (hooks->refs[h] != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, hooks->refs[h]);
            hooks->refs[h] = LUA_NOREF;
        }
        if (lua_isfunction(L, -1)) {
            hooks->refs[h] = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            lua_pop(L, 1);
        }
    }
    ModChar_SetHookDispatcher(DispatchCharHook);
    ModChar_SetIntHookDispatcher(DispatchCharIntHook);
}
