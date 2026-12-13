#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "constants/move_states.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_player_states.h"

#include "lauxlib.h"

#define MAX_LUA_PLAYER_STATES 128
#define MAX_STATE_NAMED_SOUNDS 16
#define STATE_SOUND_NAME_LEN   32

/* Engine state functions used by named vanilla moves & safe fallback. */
extern void Player_8005380(Player *p);
extern void Player_8006424(Player *p);
extern void Player_8007620(Player *p);
extern void Player_8009780(Player *p);
extern void Player_800DAF4(Player *p);
extern void sub_800C87C(Player *p);
extern void sub_800C910(Player *p);
extern void sub_8019B4C(Player *p);
extern void sub_8019FF8(Player *p);
extern void sub_801A05C(Player *p);
extern void sub_801A0C0(Player *p);
extern void Player_Sonic_TrickUp(Player *p);
extern void Player_Sonic_BoundAttack(Player *p);
extern void sub_801A46C(Player *p);
extern void sub_801A9EC(Player *p);
extern void sub_801AA54(Player *p);
extern void sub_801AAEC(Player *p);
extern void sub_801AB10(Player *p);
extern void sub_801AB34(Player *p);
extern void sub_801AB58(Player *p);
extern void sub_801AB7C(Player *p);
extern void sub_801ABA0(Player *p);
extern void sub_801ADF4(Player *p);
extern void sub_801AE70(Player *p);
extern void sub_801BCCC(Player *p);
extern void sub_801BD1C(Player *p);
extern void sub_801BD84(Player *p);
extern void sub_801BDD8(Player *p);
extern void sub_801BEA0(Player *p);
extern void sub_801BF08(Player *p);
extern void sub_801BF6C(Player *p);
extern void sub_801C2D8(Player *p);
extern void sub_801C348(Player *p);
extern void sub_801D7B0(Player *p);
extern void sub_801D804(Player *p);
extern void sub_801D84C(Player *p);
extern void sub_801D8A8(Player *p);
extern void sub_801D950(Player *p);
extern void sub_801DDF4(Player *p);
extern void sub_801E038(Player *p);
extern void sub_801E69C(Player *p);
extern void sub_801E6F4(Player *p);
extern void sub_801E758(Player *p);
extern void sub_801E7BC(Player *p);
extern void sub_801E828(Player *p);
extern void sub_801E888(Player *p);
extern void sub_801E8E0(Player *p);

typedef struct {
    const char *id;
    PlayerCallback fn;
    bool8 runImmediate;
    bool8 checkHomingTarget;
} VanillaMoveEntry;

static const VanillaMoveEntry kVanillaMoves[] = {
    /* Sonic */
    { "sonic.air_dash", sub_8019B4C, TRUE, TRUE },
    { "sonic.somersault", sub_8019FF8, FALSE, FALSE },
    { "sonic.skid_attack", sub_8019FF8, FALSE, FALSE },
    { "sonic.skid_attack_strong", sub_801A05C, FALSE, FALSE },
    { "sonic.air_attack", sub_801A0C0, FALSE, FALSE },
    { "sonic.trick_up", Player_Sonic_TrickUp, FALSE, FALSE },
    { "sonic.trick_neutral", sub_8019C24, FALSE, FALSE },
    { "sonic.bound_attack", Player_Sonic_BoundAttack, FALSE, FALSE },
    /* Cream */
    { "cream.fly", sub_801ABA0, FALSE, FALSE },
    { "cream.umbrella_glide", sub_801A9EC, FALSE, FALSE },
    { "cream.cheese_attack", sub_801AA54, FALSE, FALSE },
    { "cream.cheese_attack_alt", sub_801AAEC, FALSE, FALSE },
    { "cream.cheese_attack_variant_c", sub_801AB10, FALSE, FALSE },
    { "cream.cheese_attack_air", sub_801AB34, FALSE, FALSE },
    { "cream.cheese_attack_air_alt", sub_801AB58, FALSE, FALSE },
    { "cream.cheese_attack_air_variant_c", sub_801AB7C, FALSE, FALSE },
    { "cream.trick_down", sub_801A46C, FALSE, FALSE },
    { "cream.trick_forward", Player_80074B8, FALSE, FALSE },
    { "cream.trick_up", sub_801A3DC, FALSE, FALSE },
    { "tails.trick_up", sub_801A3DC, FALSE, FALSE },
    { "tails.trick_forward", Player_80074B8, FALSE, FALSE },
    /* the R-button up trick; distinct from "sonic.trick_up" (attack + up, Player_Sonic_TrickUp) */
    { "sonic.air_trick_up", Player_8007368, FALSE, FALSE },
    { "amy.air_trick_up", Player_8007368, FALSE, FALSE },
    { "amy.trick_neutral", sub_8019C24, FALSE, FALSE },
    /* Tails */
    { "tails.fly", sub_801BDD8, FALSE, FALSE },
    { "tails.hover", sub_801ADF4, FALSE, FALSE },
    { "tails.high_fly", sub_801BEA0, TRUE, TRUE },
    { "tails.attack_fly", sub_801BF08, FALSE, FALSE },
    { "tails.swim", sub_801BF6C, FALSE, FALSE },
    { "tails.swim_dash", sub_801AE70, FALSE, FALSE },
    { "tails.tail_swipe", sub_801BCCC, FALSE, FALSE },
    { "tails.tail_spin", sub_801BD1C, FALSE, FALSE },
    { "tails.air_attack", sub_801BD84, FALSE, FALSE },
    /* Knuckles */
    { "knuckles.glide", sub_801D8A8, FALSE, FALSE },
    { "knuckles.swim", sub_801D950, FALSE, FALSE },
    { "knuckles.knucklehead", sub_801C348, FALSE, FALSE },
    { "knuckles.rising_punch", sub_801C2D8, FALSE, FALSE },
    { "knuckles.punch", sub_801D7B0, FALSE, FALSE },
    { "knuckles.uppercut", sub_801D804, FALSE, FALSE },
    { "knuckles.drill_claw", sub_801D84C, FALSE, FALSE },
    { "knuckles.climb", sub_801DDF4, FALSE, FALSE },
    /* Amy */
    { "amy.hammer_attack", sub_801E69C, FALSE, FALSE },
    { "amy.hammer_jump", sub_801E888, FALSE, FALSE },
    { "amy.hammer_attack_air", sub_801E6F4, FALSE, FALSE },
    { "amy.hammer_spin_air", sub_801E758, FALSE, FALSE },
    { "amy.hammer_dive", sub_801E7BC, FALSE, FALSE },
    { "amy.air_dash", sub_801E038, FALSE, FALSE },
    { "amy.air_hang_jump", sub_801E828, FALSE, FALSE },
    { "amy.float_fall", sub_801E8E0, FALSE, FALSE },
    /* Shared */
    { "shared.air_spin", Player_8006424, FALSE, FALSE },
    { "shared.homing_attack", Player_8007620, TRUE, FALSE },
    { "shared.tag_attack", Player_8009780, FALSE, FALSE },
    { "shared.cheese_lent_ground", sub_800C87C, FALSE, FALSE },
    { "shared.cheese_lent_air", sub_800C910, FALSE, FALSE },
};

typedef struct {
    char id[64];
    int ownerMod;
    u32 gen;
    int onEnterRef;
    int onUpdateRef;
    int onExitRef;
    /* R8: the state's `sounds` table, read once at register */
    ModSoundTable sounds; /* engine events while the state is active; wins over pair and character */
    s32 enterCue;         /* started when the state is entered */
    s32 exitCue;          /* started when it is left */
    s32 loopCue;          /* kept going while it is active, stopped when it is left */
    char namedName[MAX_STATE_NAMED_SOUNDS][STATE_SOUND_NAME_LEN];
    s32 namedCue[MAX_STATE_NAMED_SOUNDS]; /* events the state fires itself (player:play_sound) */
    int namedCount;
    bool8 used;
} LuaPlayerState;

static LuaPlayerState sLuaStates[MAX_LUA_PLAYER_STATES];
static u32 sStateGenCounter = 1;
static int sActiveSlot[NUM_MULTI_PLAYER_CHARS] = { -1, -1, -1, -1 };
static u32 sActiveGen[NUM_MULTI_PLAYER_CHARS] = { 0, 0, 0, 0 };
static bool8 sExiting[NUM_MULTI_PLAYER_CHARS];

static int PlayerIdx(const Player *p)
{
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[NUM_MULTI_PLAYER_CHARS]) {
        return -1;
    }
    return (int)(p - &gPlayers[0]);
}

static const VanillaMoveEntry *FindVanillaMove(const char *id)
{
    if (id == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kVanillaMoves); i++) {
        if (strcmp(kVanillaMoves[i].id, id) == 0) {
            return &kVanillaMoves[i];
        }
    }
    return NULL;
}

static int FindLuaState(const char *id)
{
    if (id == NULL) {
        return -1;
    }
    for (int i = 0; i < MAX_LUA_PLAYER_STATES; i++) {
        if (sLuaStates[i].used && strcmp(sLuaStates[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

static void FallbackToSafeEngineState(Player *p)
{
    int idx = PlayerIdx(p);
    if (idx >= 0) {
        sActiveSlot[idx] = -1;
        sActiveGen[idx] = 0;
    }
    p->callback = (p->moveState & MOVESTATE_IN_AIR) ? Player_800DAF4 : Player_8005380;
}

static void InvokeLuaHook(int slot, int ref, Player *p, const char *ctx)
{
    lua_State *L = ModLua_State();
    if (L == NULL || slot < 0 || slot >= MAX_LUA_PLAYER_STATES || !sLuaStates[slot].used || ref == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, p);
    ModLua_PCall(sLuaStates[slot].ownerMod, 1, 0, ctx);
}

static void ExitActiveLuaState(int idx, Player *p)
{
    int oldSlot = sActiveSlot[idx];
    u32 oldGen = sActiveGen[idx];
    sActiveSlot[idx] = -1;
    sActiveGen[idx] = 0;
    if (sExiting[idx] || oldSlot < 0 || oldSlot >= MAX_LUA_PLAYER_STATES || !sLuaStates[oldSlot].used || sLuaStates[oldSlot].gen != oldGen) {
        return;
    }
    if (sLuaStates[oldSlot].onExitRef != LUA_NOREF) {
        sExiting[idx] = TRUE;
        InvokeLuaHook(oldSlot, sLuaStates[oldSlot].onExitRef, p, "player_state on_exit");
        sExiting[idx] = FALSE;
    }
    if (sLuaStates[oldSlot].used && sLuaStates[oldSlot].loopCue > 0) {
        Player_StopSong(p, (u16)sLuaStates[oldSlot].loopCue);
    }
    if (sLuaStates[oldSlot].used && sLuaStates[oldSlot].exitCue > 0) {
        Player_PlaySong(p, (u16)sLuaStates[oldSlot].exitCue);
    }
}

void Player_LuaStateTrampoline(Player *p)
{
    int idx = PlayerIdx(p);
    if (idx < 0) {
        return;
    }
    int slot = sActiveSlot[idx];
    if (slot < 0 || slot >= MAX_LUA_PLAYER_STATES || !sLuaStates[slot].used || sLuaStates[slot].gen != sActiveGen[idx]) {
        FallbackToSafeEngineState(p);
        return;
    }
    if (sLuaStates[slot].loopCue > 0) {
        Player_PlayOrContinueSong(p, (u16)sLuaStates[slot].loopCue);
    }
    if (sLuaStates[slot].onUpdateRef != LUA_NOREF) {
        InvokeLuaHook(slot, sLuaStates[slot].onUpdateRef, p, "player_state on_update");
    }
}

static int ActiveLuaSlot(const Player *p)
{
    int idx = PlayerIdx(p);
    if (idx < 0 || p->callback != Player_LuaStateTrampoline) {
        return -1;
    }
    int slot = sActiveSlot[idx];
    if (slot < 0 || slot >= MAX_LUA_PLAYER_STATES || !sLuaStates[slot].used || sLuaStates[slot].gen != sActiveGen[idx]) {
        return -1;
    }
    return slot;
}

const ModSoundTable *ModPlayerState_ActiveSounds(const Player *p)
{
    int slot = ActiveLuaSlot(p);
    return (slot >= 0) ? &sLuaStates[slot].sounds : NULL;
}

s32 ModPlayerState_NamedSound(const Player *p, const char *name)
{
    int slot = ActiveLuaSlot(p);
    if (slot < 0 || name == NULL) {
        return MOD_SOUND_ABSENT;
    }
    const LuaPlayerState *st = &sLuaStates[slot];
    if (strcmp(name, "enter") == 0) {
        return st->enterCue;
    }
    if (strcmp(name, "exit") == 0) {
        return st->exitCue;
    }
    if (strcmp(name, "loop") == 0) {
        return st->loopCue;
    }
    for (int i = 0; i < st->namedCount; i++) {
        if (strcmp(st->namedName[i], name) == 0) {
            return st->namedCue[i];
        }
    }
    return MOD_SOUND_ABSENT;
}

void ModPlayerState_OnCallbackChanged(Player *p, void (*newCb)(Player *))
{
    int idx = PlayerIdx(p);
    if (idx < 0) {
        return;
    }
    if (sActiveSlot[idx] >= 0 && newCb != Player_LuaStateTrampoline) {
        ExitActiveLuaState(idx, p);
    }
}

const char *ModPlayerState_ActiveName(const Player *p)
{
    if (p == NULL || p->callback == NULL) {
        return NULL;
    }
    if (p->callback == Player_LuaStateTrampoline) {
        int idx = PlayerIdx(p);
        if (idx >= 0) {
            int slot = sActiveSlot[idx];
            if (slot >= 0 && slot < MAX_LUA_PLAYER_STATES && sLuaStates[slot].used && sLuaStates[slot].gen == sActiveGen[idx]) {
                return sLuaStates[slot].id;
            }
        }
        return "lua_state";
    }
    const ModPlayerState *st = ModPlayerState_Of(p->callback);
    const char *name = ModPlayerState_Name(st);
    return (name != NULL) ? name : "unknown";
}

bool32 ModPlayerState_CanResolve(const char *nameOrMoveId)
{
    if (nameOrMoveId == NULL || nameOrMoveId[0] == '\0') {
        return FALSE;
    }
    if (FindLuaState(nameOrMoveId) >= 0) {
        return TRUE;
    }
    if (FindVanillaMove(nameOrMoveId) != NULL) {
        return TRUE;
    }
    return ModPlayerState_Find(nameOrMoveId) != NULL;
}

bool32 ModPlayerState_Enter(Player *p, const char *nameOrMoveId)
{
    if (p == NULL || nameOrMoveId == NULL || nameOrMoveId[0] == '\0') {
        return FALSE;
    }

    int slot = FindLuaState(nameOrMoveId);
    if (slot >= 0) {
        int idx = PlayerIdx(p);
        if (idx < 0) {
            return FALSE;
        }
        if (sActiveSlot[idx] >= 0) {
            ExitActiveLuaState(idx, p);
        }
        sActiveSlot[idx] = slot;
        sActiveGen[idx] = sLuaStates[slot].gen;
        p->callback = Player_LuaStateTrampoline;
        if (sLuaStates[slot].enterCue > 0) {
            Player_PlaySong(p, (u16)sLuaStates[slot].enterCue);
        }
        if (sLuaStates[slot].loopCue > 0) {
            Player_PlayOrContinueSong(p, (u16)sLuaStates[slot].loopCue);
        }
        InvokeLuaHook(slot, sLuaStates[slot].onEnterRef, p, "player_state on_enter");
        return TRUE;
    }

    const VanillaMoveEntry *mv = FindVanillaMove(nameOrMoveId);
    if (mv != NULL) {
        PlayerCallback fn = (mv->checkHomingTarget && p->unkB8 != (u32)-1) ? Player_8007620 : mv->fn;
        SetPlayerCallback(p, fn);
        if (mv->runImmediate) {
            fn(p);
        }
        return TRUE;
    }

    const ModPlayerState *st = ModPlayerState_Find(nameOrMoveId);
    if (st != NULL && st->fn != NULL) {
        SetPlayerCallback(p, st->fn);
        return TRUE;
    }

    return FALSE;
}

static void FreeLuaStateSlot(lua_State *L, int slot)
{
    LuaPlayerState *st = &sLuaStates[slot];
    for (int i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
        if (sActiveSlot[i] == slot && sActiveGen[i] == st->gen) {
            FallbackToSafeEngineState(&gPlayers[i]);
        }
    }
    if (L != NULL) {
        if (st->onEnterRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onEnterRef);
        if (st->onUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onUpdateRef);
        if (st->onExitRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onExitRef);
    }
    memset(st, 0, sizeof(*st));
    st->onEnterRef = LUA_NOREF;
    st->onUpdateRef = LUA_NOREF;
    st->onExitRef = LUA_NOREF;
}

void ModPlayerState_Reset(void)
{
    for (int i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
        if (sActiveSlot[i] >= 0 || gPlayers[i].callback == Player_LuaStateTrampoline) {
            FallbackToSafeEngineState(&gPlayers[i]);
        }
        sActiveSlot[i] = -1;
        sActiveGen[i] = 0;
        sExiting[i] = FALSE;
    }
    for (int i = 0; i < MAX_LUA_PLAYER_STATES; i++) {
        sLuaStates[i].used = FALSE;
        sLuaStates[i].onEnterRef = LUA_NOREF;
        sLuaStates[i].onUpdateRef = LUA_NOREF;
        sLuaStates[i].onExitRef = LUA_NOREF;
    }
}

/* ============================== Lua bindings ============================== */

static int RefOptFn(lua_State *L, int tblIdx, const char *field)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return LUA_NOREF;
    }
    if (!lua_isfunction(L, -1)) {
        luaL_error(L, "sa3.player_states.register: '%s' must be a function", field);
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

/* `sounds` keys that are not engine events: enter, exit, loop and the state's own events. */
static int ReadStateOtherSound(lua_State *L, const char *name, s32 cue, void *ud)
{
    LuaPlayerState *st = (LuaPlayerState *)ud;
    if (cue == MOD_SOUND_ABSENT) {
        return 1;
    }
    if (strcmp(name, "enter") == 0) {
        st->enterCue = cue;
    } else if (strcmp(name, "exit") == 0) {
        st->exitCue = cue;
    } else if (strcmp(name, "loop") == 0) {
        st->loopCue = cue;
    } else {
        if (name[0] == '\0' || strlen(name) >= STATE_SOUND_NAME_LEN) {
            luaL_error(L, "sa3.player_states.register: sounds.%s: an event name is 1 to %d characters", name, STATE_SOUND_NAME_LEN - 1);
        }
        if (st->namedCount >= MAX_STATE_NAMED_SOUNDS) {
            luaL_error(L, "sa3.player_states.register: sounds: at most %d named events", MAX_STATE_NAMED_SOUNDS);
        }
        snprintf(st->namedName[st->namedCount], STATE_SOUND_NAME_LEN, "%s", name);
        st->namedCue[st->namedCount] = cue;
        st->namedCount++;
    }
    return 1;
}

static int PlayerStates_Register(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.player_states.register");
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    int curMod = ModLua_CurrentMod();
    if (curMod < 0) {
        return luaL_error(L, "sa3.player_states.register: not inside a mod (no current mod)");
    }
    if (id[0] == '\0' || strlen(id) >= sizeof(sLuaStates[0].id)) {
        return luaL_error(L, "sa3.player_states.register: invalid state id");
    }
    if (FindVanillaMove(id) != NULL || ModPlayerState_Find(id) != NULL) {
        return luaL_error(L, "sa3.player_states.register: '%s' collides with a built-in engine state or move", id);
    }

    int existing = FindLuaState(id);
    if (existing >= 0) {
        if (sLuaStates[existing].ownerMod != curMod) {
            return luaL_error(L, "sa3.player_states.register: '%s' is already registered by another mod", id);
        }
        FreeLuaStateSlot(L, existing);
    }

    int slot = -1;
    for (int i = 0; i < MAX_LUA_PLAYER_STATES; i++) {
        if (!sLuaStates[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return luaL_error(L, "sa3.player_states.register: maximum Lua state count (%d) reached", MAX_LUA_PLAYER_STATES);
    }

    LuaPlayerState *st = &sLuaStates[slot];
    memset(st, 0, sizeof(*st));
    snprintf(st->id, sizeof(st->id), "%s", id);
    st->ownerMod = curMod;
    st->gen = ++sStateGenCounter;
    /* the sounds first: an error in them leaves no function reference behind */
    ModSoundTable_Clear(&st->sounds);
    st->enterCue = MOD_SOUND_ABSENT;
    st->exitCue = MOD_SOUND_ABSENT;
    st->loopCue = MOD_SOUND_ABSENT;
    st->namedCount = 0;
    lua_getfield(L, 2, "sounds");
    ModLuaAudio_ReadSoundTable(L, lua_gettop(L), "sa3.player_states.register: sounds", &st->sounds, ReadStateOtherSound, st);
    lua_pop(L, 1);
    st->onEnterRef = RefOptFn(L, 2, "on_enter");
    st->onUpdateRef = RefOptFn(L, 2, "on_update");
    st->onExitRef = RefOptFn(L, 2, "on_exit");
    st->used = TRUE;

    lua_pushstring(L, st->id);
    return 1;
}

static int PlayerStates_Unregister(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.player_states.unregister");
    const char *id = luaL_checkstring(L, 1);
    int slot = FindLuaState(id);
    if (slot < 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (sLuaStates[slot].ownerMod != ModLua_CurrentMod() && ModLua_CurrentMod() >= 0) {
        return luaL_error(L, "sa3.player_states.unregister: cannot remove state owned by another mod");
    }
    FreeLuaStateSlot(L, slot);
    lua_pushboolean(L, 1);
    return 1;
}

static int PlayerStates_Get(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int slot = FindLuaState(id);
    if (slot >= 0) {
        lua_createtable(L, 0, 5);
        lua_pushstring(L, sLuaStates[slot].id);
        lua_setfield(L, -2, "id");
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "custom");
        lua_pushboolean(L, sLuaStates[slot].onEnterRef != LUA_NOREF);
        lua_setfield(L, -2, "has_enter");
        lua_pushboolean(L, sLuaStates[slot].onUpdateRef != LUA_NOREF);
        lua_setfield(L, -2, "has_update");
        lua_pushboolean(L, sLuaStates[slot].onExitRef != LUA_NOREF);
        lua_setfield(L, -2, "has_exit");
        return 1;
    }
    const VanillaMoveEntry *mv = FindVanillaMove(id);
    if (mv != NULL) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, mv->id);
        lua_setfield(L, -2, "id");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "custom");
        const ModPlayerState *st = ModPlayerState_Find(ModPlayerState_Name(ModPlayerState_Of(mv->fn)));
        lua_pushstring(L, (st != NULL && ModPlayerState_Name(st) != NULL) ? ModPlayerState_Name(st) : "");
        lua_setfield(L, -2, "state");
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

static int PlayerStates_Moves(lua_State *L)
{
    lua_createtable(L, (int)ARRAY_COUNT(kVanillaMoves), 0);
    for (size_t i = 0; i < ARRAY_COUNT(kVanillaMoves); i++) {
        lua_pushstring(L, kVanillaMoves[i].id);
        lua_rawseti(L, -2, (int)i + 1);
    }
    return 1;
}

static int PlayerStates_List(lua_State *L)
{
    lua_newtable(L);
    int idx = 1;
    for (int i = 0; i < MAX_LUA_PLAYER_STATES; i++) {
        if (sLuaStates[i].used) {
            lua_pushstring(L, sLuaStates[i].id);
            lua_rawseti(L, -2, idx++);
        }
    }
    return 1;
}

static int PlayerStates_Call(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.player_states.call");
    return ModLuaApiExt_PlayerStates(L);
}

static int PlayerStates_ReadOnlyErr(lua_State *L)
{
    return luaL_error(L, "attempt to modify read-only table 'sa3.player_states'");
}

void ModLuaStates_Install(lua_State *L)
{
    for (int i = 0; i < MAX_LUA_PLAYER_STATES; i++) {
        sLuaStates[i].used = FALSE;
        sLuaStates[i].onEnterRef = LUA_NOREF;
        sLuaStates[i].onUpdateRef = LUA_NOREF;
        sLuaStates[i].onExitRef = LUA_NOREF;
    }
    for (int i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
        sActiveSlot[i] = -1;
        sActiveGen[i] = 0;
        sExiting[i] = FALSE;
    }

    static const luaL_Reg kFuncs[] = {
        { "register", PlayerStates_Register },
        { "unregister", PlayerStates_Unregister },
        { "get", PlayerStates_Get },
        { "list", PlayerStates_List },
        { "moves", PlayerStates_Moves },
        { NULL, NULL },
    };
    luaL_newlib(L, kFuncs);

    lua_createtable(L, 0, 3);
    lua_pushcfunction(L, PlayerStates_Call);
    lua_setfield(L, -2, "__call");
    lua_pushcfunction(L, PlayerStates_ReadOnlyErr);
    lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);

    lua_setfield(L, -2, "player_states");
}
