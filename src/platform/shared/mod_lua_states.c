#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "constants/move_states.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_player_states.h"

#include "lauxlib.h"

#define STATE_SOUND_NAME_LEN   32

/* All vanilla moves (159 in Step 3C4 + 46 tag/companion-lent moves in Step 3D) live in data/lua/moves/. */

/* A Lua move (sa3.moves). Its own lists are sized by what it names (LIMITS_PLAN.md Kind B); the moves
 * themselves are a growable list (Kind A) with a name index, frozen when the game starts. */
typedef struct {
    char name[STATE_SOUND_NAME_LEN];
    s32 cue;
} StateNamedSound;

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
    StateNamedSound *named; /* events the state fires itself (player:sound) */
    int namedCount, namedCap;
    /* Step 3C3: what a character that binds the move fills */
    int *slots;       /* `slots`: animation slots (ModChar_AddSlot) */
    int slotCount;
    int *soundEvents; /* `sound_events`: player sound events (ModAudio_AddPlayerEvent) */
    int soundEventCount;
    int *effects;     /* `effects`: effect slots (ModChar_AddEffect) */
    int effectCount;
    /* Step 3C4: move tunables & attack properties */
    ModTunable *tunables;
    u32 tunableCount;
    bool8 noItemBoxBounce;
    s8 breakTier; /* 1..3 (default 1) */
    bool8 used;
} LuaPlayerState;

static GrowList sStates; /* LuaPlayerState */
static NameIndex sStateIndex;
static bool8 sStatesReady;
#define STATE(i) GROW_LIST_AT(&sStates, LuaPlayerState, (i))
#define STATE_OK(slot) ((slot) >= 0 && (u32)(slot) < sStates.count && STATE(slot)->used)
static u32 sStateGenCounter = 1;
static int sActiveSlot[MULTI_ROSTER_SIZE] = { -1, -1, -1, -1 };
static u32 sActiveGen[MULTI_ROSTER_SIZE] = { 0, 0, 0, 0 };
static bool8 sExiting[MULTI_ROSTER_SIZE];
static bool8 sAirKeepActive[MULTI_ROSTER_SIZE];
static bool8 sAirKeepNoBounce[MULTI_ROSTER_SIZE];
static s8 sAirKeepBreakTier[MULTI_ROSTER_SIZE] = { 1, 1, 1, 1 };

static bool32 IsAirKeepState(const char *id)
{
    return (id != NULL)
           && (strcmp(id, "shared.airborne_keep_anim") == 0 || strcmp(id, "shared.airborne_update") == 0
               || strcmp(id, "shared.airborne_update_no_tag_charge") == 0 || strcmp(id, "tag.jump_hold") == 0);
}

static const char *StateNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sStates.count) ? STATE(i)->id : "";
}

static void FreezeStates(void) { GrowList_Freeze(&sStates); }
static void UnfreezeStates(void) { sStates.frozen = FALSE; }

static void EnsureStates(void)
{
    if (sStatesReady) {
        return;
    }
    sStatesReady = TRUE;
    GrowList_Init(&sStates, sizeof(LuaPlayerState), GROW_LIST_CEILING, "moves made in Lua");
    NameIndex_Init(&sStateIndex);
    ModLimits_RegisterFreeze(FreezeStates, UnfreezeStates);
}

/* Releases what a state's lists hold (its function references are the caller's). */
static void FreeStateLists(LuaPlayerState *st)
{
    ModSoundTable_Free(&st->sounds);
    free(st->named);
    free(st->slots);
    free(st->soundEvents);
    free(st->effects);
    free(st->tunables);
    st->named = NULL;
    st->slots = st->soundEvents = st->effects = NULL;
    st->tunables = NULL;
    st->namedCount = st->namedCap = st->slotCount = st->soundEventCount = st->effectCount = 0;
    st->tunableCount = 0;
}

static int PlayerIdx(const PlayerActor *p)
{
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[MULTI_ROSTER_SIZE]) {
        return -1;
    }
    return (int)(p - &gPlayers[0]);
}

static int FindLuaState(const char *id)
{
    int slot;
    if (id == NULL) {
        return -1;
    }
    EnsureStates();
    slot = (int)NameIndex_Get(&sStateIndex, id, StateNameOf, NULL);
    return STATE_OK(slot) ? slot : -1;
}

static void FallbackToSafeEngineState(PlayerActor *p)
{
    int idx = PlayerIdx(p);
    int prevSlot = (idx >= 0) ? sActiveSlot[idx] : -1;
    if (idx >= 0) {
        sActiveSlot[idx] = -1;
        sActiveGen[idx] = 0;
    }
    const char *safeId = (p->moveState & MOVE_FLAG_IN_AIR) ? "shared.airborne_keep_anim" : "shared.ground";
    int safeSlot = FindLuaState(safeId);
    if (safeSlot >= 0 && safeSlot != prevSlot && ModPlayerState_Enter(p, safeId)) {
        return;
    }
    p->stateFn = NULL;
}

static void InvokeLuaHook(int slot, int ref, PlayerActor *p, const char *ctx)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !STATE_OK(slot) || ref == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, p);
    ModLua_PCall(STATE(slot)->ownerMod, 1, 0, ctx);
}

static void ExitActiveLuaState(int idx, PlayerActor *p)
{
    int oldSlot = sActiveSlot[idx];
    u32 oldGen = sActiveGen[idx];
    sActiveSlot[idx] = -1;
    sActiveGen[idx] = 0;
    if (sExiting[idx] || !STATE_OK(oldSlot) || STATE(oldSlot)->gen != oldGen) {
        return;
    }
    if (STATE(oldSlot)->onExitRef != LUA_NOREF) {
        sExiting[idx] = TRUE;
        InvokeLuaHook(oldSlot, STATE(oldSlot)->onExitRef, p, "player_state on_exit");
        sExiting[idx] = FALSE;
    }
    if (STATE_OK(oldSlot) && STATE(oldSlot)->loopCue > 0) {
        PlayerSfx_Stop(p, (u16)STATE(oldSlot)->loopCue);
    }
    if (STATE_OK(oldSlot) && STATE(oldSlot)->exitCue > 0) {
        PlayerSfx_Start(p, (u16)STATE(oldSlot)->exitCue);
    }
}

void Player_LuaStateTrampoline(PlayerActor *p)
{
    int idx = PlayerIdx(p);
    if (idx < 0) {
        return;
    }
    int slot = sActiveSlot[idx];
    if (!STATE_OK(slot) || STATE(slot)->gen != sActiveGen[idx]) {
        FallbackToSafeEngineState(p);
        return;
    }
    if (STATE(slot)->loopCue > 0) {
        PlayerSfx_StartOrKeep(p, (u16)STATE(slot)->loopCue);
    }
    if (STATE(slot)->onUpdateRef != LUA_NOREF) {
        InvokeLuaHook(slot, STATE(slot)->onUpdateRef, p, "player_state on_update");
    }
}

static int ActiveLuaSlot(const PlayerActor *p)
{
    int idx = PlayerIdx(p);
    if (idx < 0 || p->stateFn != Player_LuaStateTrampoline) {
        return -1;
    }
    int slot = sActiveSlot[idx];
    if (!STATE_OK(slot) || STATE(slot)->gen != sActiveGen[idx]) {
        return -1;
    }
    return slot;
}

const ModSoundTable *ModPlayerState_ActiveSounds(const PlayerActor *p)
{
    int slot = ActiveLuaSlot(p);
    return (slot >= 0) ? &STATE(slot)->sounds : NULL;
}

s32 ModPlayerState_NamedSound(const PlayerActor *p, const char *name)
{
    int slot = ActiveLuaSlot(p);
    if (slot < 0 || name == NULL) {
        return MOD_SOUND_ABSENT;
    }
    const LuaPlayerState *st = STATE(slot);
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
        if (strcmp(st->named[i].name, name) == 0) {
            return st->named[i].cue;
        }
    }
    return MOD_SOUND_ABSENT;
}

void ModPlayerState_OnCallbackChanged(PlayerActor *p, void (*newCb)(PlayerActor *))
{
    int idx = PlayerIdx(p);
    if (idx < 0) {
        return;
    }
    if (sActiveSlot[idx] >= 0 && newCb != Player_LuaStateTrampoline) {
        sAirKeepActive[idx] = FALSE;
        sAirKeepNoBounce[idx] = FALSE;
        sAirKeepBreakTier[idx] = 1;
        ExitActiveLuaState(idx, p);
    }
}

const char *ModPlayerState_ActiveName(const PlayerActor *p)
{
    if (p == NULL || p->stateFn == NULL) {
        return NULL;
    }
    if (p->stateFn == Player_LuaStateTrampoline) {
        int idx = PlayerIdx(p);
        if (idx >= 0) {
            int slot = sActiveSlot[idx];
            if (STATE_OK(slot) && STATE(slot)->gen == sActiveGen[idx]) {
                return STATE(slot)->id;
            }
        }
        return "lua_state";
    }
    const ModPlayerState *st = ModPlayerState_Of(p->stateFn);
    const char *name = ModPlayerState_Name(st);
    return (name != NULL) ? name : "unknown";
}

bool32 ModPlayerState_IsActive(const PlayerActor *p, const char *id)
{
    if (p == NULL || p->stateFn == NULL || id == NULL || id[0] == '\0') {
        return FALSE;
    }
    if (p->stateFn == Player_LuaStateTrampoline) {
        int slot = ActiveLuaSlot(p);
        return (slot >= 0 && strcmp(STATE(slot)->id, id) == 0);
    }
    const ModPlayerState *st = ModPlayerState_Of(p->stateFn);
    if (st != NULL) {
        if (st->alias != NULL && strcmp(st->alias, id) == 0) {
            return TRUE;
        }
        if (st->symbol != NULL && strcmp(st->symbol, id) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static const ModTunable *FindStateTunable(const LuaPlayerState *st, const char *key)
{
    if (st == NULL || st->tunables == NULL || key == NULL || key[0] == '\0') {
        return NULL;
    }
    for (u32 i = 0; i < st->tunableCount; i++) {
        if (strcmp(st->tunables[i].key, key) == 0) {
            return &st->tunables[i];
        }
    }
    return NULL;
}

const ModTunable *ModPlayerState_GetTunable(const PlayerActor *p, const char *path)
{
    const ModCharDef *c;
    const ModTunable *t;
    int activeSlot;
    const char *activeId = NULL;

    if (p == NULL || path == NULL || path[0] == '\0') {
        return NULL;
    }

    activeSlot = ActiveLuaSlot(p);
    if (activeSlot >= 0) {
        activeId = STATE(activeSlot)->id;
    } else {
        activeId = ModPlayerState_ActiveName(p);
    }

    c = ModChar_GetForPlayer(p);
    if (c != NULL && c->tunings != NULL) {
        if (activeId != NULL && activeId[0] != '\0') {
            char full[MOD_TUNABLE_KEY_LEN];
            int n = snprintf(full, sizeof(full), "%s.%s", activeId, path);
            if (n > 0 && (size_t)n < sizeof(full)) {
                t = ModChar_FindTunable(c, full);
                if (t != NULL) {
                    return t;
                }
            }
        }
        t = ModChar_FindTunable(c, path);
        if (t != NULL) {
            return t;
        }
    }

    if (activeSlot >= 0) {
        t = FindStateTunable(STATE(activeSlot), path);
        if (t != NULL) {
            return t;
        }
    }

    /* Full path lookup: split "move.id.key" at '.' from right to left */
    for (const char *dot = strrchr(path, '.'); dot != NULL; ) {
        size_t idLen = (size_t)(dot - path);
        if (idLen > 0 && idLen < sizeof(((LuaPlayerState *)NULL)->id)) {
            char moveId[64];
            int slot;
            memcpy(moveId, path, idLen);
            moveId[idLen] = '\0';
            slot = FindLuaState(moveId);
            if (slot >= 0) {
                t = FindStateTunable(STATE(slot), dot + 1);
                if (t != NULL) {
                    return t;
                }
            }
        }
        /* Scan left for an earlier '.' */
        const char *prev = NULL;
        for (const char *q = path; q < dot; q++) {
            if (*q == '.') {
                prev = q;
            }
        }
        dot = prev;
    }

    return NULL;
}

bool32 ModPlayerState_PushTunable(lua_State *L, const PlayerActor *p, const char *path)
{
    const ModTunable *t = ModPlayerState_GetTunable(p, path);
    if (L == NULL || t == NULL) {
        return FALSE;
    }
    switch (t->type) {
        case MOD_TUNABLE_INT:
            lua_pushinteger(L, (lua_Integer)t->intVal);
            return TRUE;
        case MOD_TUNABLE_FLOAT:
            lua_pushnumber(L, (lua_Number)t->floatVal);
            return TRUE;
        case MOD_TUNABLE_BOOL:
            lua_pushboolean(L, t->boolVal ? 1 : 0);
            return TRUE;
        default:
            return FALSE;
    }
}

bool32 ModPlayerState_NoItemBoxBounce(const PlayerActor *p)
{
    int slot;
    if (p == NULL) {
        return FALSE;
    }
    if (p->identityBits.inputSource != 3) {
        slot = ActiveLuaSlot(p);
        if (slot >= 0) {
            const LuaPlayerState *st = STATE(slot);
            int idx = PlayerIdx(p);
            if (strcmp(st->id, "shared.tag_attack") == 0 || strcmp(st->id, "shared.tag_attack_update") == 0) {
                int ch = ModChar_GetPlayerChar(p);
                if (ch == CHARACTER_SONIC || ch == CHARACTER_KNUCKLES || ch == CHARACTER_AMY) {
                    return TRUE;
                }
                if (p->bodyDraw != NULL) {
                    const SpriteInstanceHb2 *s = &p->bodyDraw->s;
                    if ((s->animId == 42 || s->animId == 531 || s->animId == 689) && s->variant == 0) {
                        return TRUE;
                    }
                }
                return FALSE;
            }
            if (strcmp(st->id, "tails.attack_fly_update") == 0
                && ModChar_StateSlot(p->identityBits.animState) == MOD_SLOT_FLY_EXHAUSTED) {
                return FALSE;
            }
            if (idx >= 0 && sAirKeepActive[idx] && IsAirKeepState(st->id)) {
                return (st->noItemBoxBounce || sAirKeepNoBounce[idx]) ? TRUE : FALSE;
            }
            return st->noItemBoxBounce;
        }
    }
    /* Remote MP / C-state fallback (preserves vanilla GBA parity). */
    if (p->bodyDraw != NULL) {
        const SpriteInstanceHb2 *s = &p->bodyDraw->s;
        if ((s->animId == 570 && s->variant == 1) || (s->animId == 363 && s->variant == 0)
            || (s->animId == 38 && s->variant == 0) || (s->animId == 37 && s->variant == 0)
            || (s->animId == 42 && s->variant == 0) || (s->animId == 531 && s->variant == 0)
            || (s->animId == 689 && s->variant == 0)) {
            return TRUE;
        }
    }
    if (p->identityBits.animState == PAS_AMY_SLIDE_ATTACK || p->identityBits.animState == PAS_KNUCKLES_UPPERCUT || p->identityBits.animState == PAS_TAILS_ATTACK_FLY) {
        return TRUE;
    }
    return FALSE;
}

s16 ModPlayerState_BreakTier(const PlayerActor *p)
{
    int slot;
    if (p == NULL) {
        return 1;
    }
    if (p->identityBits.inputSource != 3) {
        slot = ActiveLuaSlot(p);
        if (slot >= 0) {
            const LuaPlayerState *st = STATE(slot);
            int idx = PlayerIdx(p);
            if (st->breakTier > 1) {
                return (s16)st->breakTier;
            }
            /* sonic.skid_attack_strong shares update/slide states with sonic.somersault; distinguish by slot */
            if ((strcmp(st->id, "sonic.skid_attack_update") == 0 || strcmp(st->id, "sonic.skid_attack_slide") == 0)
                && ModChar_StateSlot(p->identityBits.animState) == MOD_SLOT_ATK_NEUTRAL_B) {
                return 2;
            }
            if (idx >= 0 && sAirKeepActive[idx] && IsAirKeepState(st->id) && sAirKeepBreakTier[idx] > 1) {
                return (s16)sAirKeepBreakTier[idx];
            }
            return (st->breakTier > 0) ? (s16)st->breakTier : 1;
        }
    }
    /* Remote MP / C-state fallback (preserves vanilla GBA parity). */
    if (p->identityBits.inputSource != 3) {
        switch ((u32)p->identityBits.animState) {
            case PAS_SONIC_SOMERSAULT_FAST:
            case PAS_SONIC_HAMMER_ATTACK:
            case PAS_CREAM_HAMMER_ATTACK:
            case PAS_TAILS_HAMMER_ATTACK:
            case PAS_KNUCKLES_HAMMER_ATTACK:
            case PAS_AMY_HAMMER_ATTACK:
            case PAS_AMY_AIR_HAMMER_SWING:
                return 2;
            case PAS_KNUCKLES_PUNCH:
            case PAS_KNUCKLES_UPPERCUT:
            case PAS_KNUCKLES_DRILL_CLAW:
            case PAS_AMY_BIG_HAMMER_ATTACK:
                return 3;
        }
    } else {
        switch ((u32)p->identityBits.animIndex) {
            case 526:
            case 527:
            case 570:
            case 690:
                return 3;
            case 42:
            case 205:
            case 368:
            case 531:
            case 689:
            case 695:
                return 2;
            case 38:
                if (p->identityBits.animPattern != 2) {
                    return 2;
                }
                break;
        }
    }
    if (p->identityBits.animState == PAS_TAILS_ATTACK_FLY && p->identityBits.animPattern == 1) {
        return 2;
    }
    return 1;
}

bool32 ModPlayerState_CanResolve(const char *nameOrMoveId)
{
    if (nameOrMoveId == NULL || nameOrMoveId[0] == '\0' || Content_IsDisabled(&gContentMoves, nameOrMoveId)) {
        return FALSE;
    }
    if (FindLuaState(nameOrMoveId) >= 0) {
        return TRUE;
    }
    return ModPlayerState_Find(nameOrMoveId) != NULL;
}

bool32 ModPlayerState_Enter(PlayerActor *p, const char *nameOrMoveId)
{
    if (p == NULL || nameOrMoveId == NULL || nameOrMoveId[0] == '\0' || Content_IsDisabled(&gContentMoves, nameOrMoveId)) {
        return FALSE;
    }

    int slot = FindLuaState(nameOrMoveId);
    if (slot >= 0) {
        int idx = PlayerIdx(p);
        if (idx < 0) {
            return FALSE;
        }
        if (strcmp(nameOrMoveId, "shared.airborne_keep_anim") == 0) {
            if (ActiveLuaSlot(p) >= 0) {
                sAirKeepNoBounce[idx] = ModPlayerState_NoItemBoxBounce(p) ? TRUE : FALSE;
                sAirKeepBreakTier[idx] = (s8)ModPlayerState_BreakTier(p);
                sAirKeepActive[idx] = TRUE;
            } else {
                sAirKeepActive[idx] = FALSE;
                sAirKeepNoBounce[idx] = FALSE;
                sAirKeepBreakTier[idx] = 1;
            }
        } else if (sAirKeepActive[idx] && IsAirKeepState(nameOrMoveId)
                   && (sActiveSlot[idx] >= 0 && STATE_OK(sActiveSlot[idx])
                       && IsAirKeepState(STATE(sActiveSlot[idx])->id))) {
            /* Preserve captured attack flags across shared.airborne_keep_anim -> airborne_update/tag.jump_hold. */
        } else {
            sAirKeepActive[idx] = FALSE;
            sAirKeepNoBounce[idx] = FALSE;
            sAirKeepBreakTier[idx] = 1;
        }
        if (sActiveSlot[idx] >= 0) {
            ExitActiveLuaState(idx, p);
        }
        sActiveSlot[idx] = slot;
        sActiveGen[idx] = STATE(slot)->gen;
        p->stateFn = Player_LuaStateTrampoline;
        if (STATE(slot)->enterCue > 0) {
            PlayerSfx_Start(p, (u16)STATE(slot)->enterCue);
        }
        if (STATE(slot)->loopCue > 0) {
            PlayerSfx_StartOrKeep(p, (u16)STATE(slot)->loopCue);
        }
        InvokeLuaHook(slot, STATE(slot)->onEnterRef, p, "player_state on_enter");
        return TRUE;
    }

    const ModPlayerState *st = ModPlayerState_Find(nameOrMoveId);
    if (st != NULL && st->fn != NULL) {
        PlayerState_AssignHandler(p, st->fn);
        return TRUE;
    }

    return FALSE;
}

static void FreeLuaStateSlot(lua_State *L, int slot)
{
    LuaPlayerState *st = STATE(slot);
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        if (sActiveSlot[i] == slot && sActiveGen[i] == st->gen) {
            FallbackToSafeEngineState(&gPlayers[i]);
        }
    }
    if (L != NULL) {
        if (st->onEnterRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onEnterRef);
        if (st->onUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onUpdateRef);
        if (st->onExitRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, st->onExitRef);
    }
    FreeStateLists(st);
    memset(st, 0, sizeof(*st));
    st->onEnterRef = LUA_NOREF;
    st->onUpdateRef = LUA_NOREF;
    st->onExitRef = LUA_NOREF;
}

/* Every move goes (the VM's references go with the VM). */
static void ClearStates(void)
{
    EnsureStates();
    for (u32 i = 0; i < sStates.count; i++) {
        FreeStateLists(STATE(i));
    }
    GrowList_Clear(&sStates);
    NameIndex_Clear(&sStateIndex);
}

void ModPlayerState_Reset(void)
{
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        if (sActiveSlot[i] >= 0 || gPlayers[i].stateFn == Player_LuaStateTrampoline) {
            gPlayers[i].stateFn = NULL;
        }
        sActiveSlot[i] = -1;
        sActiveGen[i] = 0;
        sExiting[i] = FALSE;
        sAirKeepActive[i] = FALSE;
        sAirKeepNoBounce[i] = FALSE;
        sAirKeepBreakTier[i] = 1;
    }
    ClearStates();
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
        luaL_error(L, "%s: a move's %s is a function(player)", field, field);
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
            luaL_error(L, "sounds.%s: an event name is 1 to %d characters", name, STATE_SOUND_NAME_LEN - 1);
        }
        if (st->namedCount >= (int)GROW_LIST_CEILING) {
            luaL_error(L, "sounds: at most %d named events", (int)GROW_LIST_CEILING);
        }
        if (st->namedCount == st->namedCap) {
            int cap = st->namedCap ? st->namedCap * 2 : 4;
            StateNamedSound *named = (StateNamedSound *)realloc(st->named, sizeof(StateNamedSound) * (size_t)cap);
            if (named == NULL) {
                luaL_error(L, "sounds.%s: out of memory", name);
            }
            st->named = named;
            st->namedCap = cap;
        }
        snprintf(st->named[st->namedCount].name, STATE_SOUND_NAME_LEN, "%s", name);
        st->named[st->namedCount].cue = cue;
        st->namedCount++;
    }
    return 1;
}

/* ---------- the move registry (sa3.moves) ---------- */

static const char *const kMoveFields[] = {
    "on_enter", "on_update", "on_exit", "sounds", "slots", "sound_events", "effects", "shapes",
    "tunables", "no_itembox_bounce", "break_tier",
};

static bool32 ReadTunablesRec(lua_State *L, int tblIdx, const char *prefix, ModTunable **out, u32 *outCount, u32 *outCap, int depth,
                              char *err, size_t errSize)
{
    if (depth > 8) {
        snprintf(err, errSize, "tunables: nested too deeply (max depth 8)");
        return FALSE;
    }
    tblIdx = lua_absindex(L, tblIdx);
    lua_pushnil(L);
    while (lua_next(L, tblIdx) != 0) {
        char path[MOD_TUNABLE_KEY_LEN];
        int n;
        if (lua_type(L, -2) != LUA_TSTRING) {
            lua_pop(L, 2);
            snprintf(err, errSize, "tunables: keys must be strings");
            return FALSE;
        }
        const char *k = lua_tostring(L, -2);
        n = (prefix[0] != '\0') ? snprintf(path, sizeof(path), "%s.%s", prefix, k) : snprintf(path, sizeof(path), "%s", k);
        if (n <= 0 || (size_t)n >= sizeof(path)) {
            lua_pop(L, 2);
            snprintf(err, errSize, "tunables.%s: key path is at most %d characters", k, MOD_TUNABLE_KEY_LEN - 1);
            return FALSE;
        }
        if (lua_istable(L, -1)) {
            if (!ReadTunablesRec(L, lua_gettop(L), path, out, outCount, outCap, depth + 1, err, errSize)) {
                lua_pop(L, 2);
                return FALSE;
            }
        } else if (lua_type(L, -1) == LUA_TNUMBER || lua_type(L, -1) == LUA_TBOOLEAN) {
            if (*outCount >= GROW_LIST_CEILING) {
                lua_pop(L, 2);
                snprintf(err, errSize, "tunables: at most %d entries", (int)GROW_LIST_CEILING);
                return FALSE;
            }
            if (*outCount == *outCap) {
                u32 newCap = *outCap ? (*outCap * 2) : 8;
                ModTunable *grown = (ModTunable *)realloc(*out, sizeof(ModTunable) * (size_t)newCap);
                if (grown == NULL) {
                    lua_pop(L, 2);
                    snprintf(err, errSize, "tunables: out of memory");
                    return FALSE;
                }
                *out = grown;
                *outCap = newCap;
            }
            ModTunable *t = &(*out)[(*outCount)++];
            memset(t, 0, sizeof(*t));
            snprintf(t->key, sizeof(t->key), "%s", path);
            if (lua_type(L, -1) == LUA_TBOOLEAN) {
                t->type = MOD_TUNABLE_BOOL;
                t->boolVal = lua_toboolean(L, -1) ? TRUE : FALSE;
            } else if (lua_isinteger(L, -1)) {
                t->type = MOD_TUNABLE_INT;
                t->intVal = (s64)lua_tointeger(L, -1);
                t->floatVal = (double)t->intVal;
            } else {
                t->type = MOD_TUNABLE_FLOAT;
                t->floatVal = (double)lua_tonumber(L, -1);
            }
        } else {
            lua_pop(L, 2);
            snprintf(err, errSize, "tunables.%s: value must be a number, boolean, or table", path);
            return FALSE;
        }
        lua_pop(L, 1);
    }
    return TRUE;
}

/* `slots` / `sound_events` / `effects` / `shapes`: a list of names, read into *out (malloc'd, exactly
 * as long as the list; NULL for none; the caller frees it). FALSE with err (nothing to free). */
static bool32 ReadMoveNames(lua_State *L, int defIdx, const char *field, const char *moveId, int **out, int *outCount, char *err,
                            size_t errSize)
{
    bool32 ok = TRUE;
    lua_Integer n;
    *out = NULL;
    *outCount = 0;
    lua_getfield(L, defIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "%s: a list of names { \"wave\", ... }", field);
        return FALSE;
    }
    n = (lua_Integer)lua_rawlen(L, -1);
    if (n > (lua_Integer)GROW_LIST_CEILING) {
        lua_pop(L, 1);
        snprintf(err, errSize, "%s: at most %d names", field, (int)GROW_LIST_CEILING);
        return FALSE;
    }
    if (n > 0) {
        *out = (int *)malloc(sizeof(int) * (size_t)n);
        if (*out == NULL) {
            lua_pop(L, 1);
            snprintf(err, errSize, "%s: out of memory", field);
            return FALSE;
        }
    }
    for (lua_Integer i = 1; ok && i <= n; i++) {
        const char *name;
        int index;
        lua_rawgeti(L, -1, i);
        if (lua_type(L, -1) != LUA_TSTRING) {
            snprintf(err, errSize, "%s[%d]: a name (a string)", field, (int)i);
            ok = FALSE;
        } else {
            name = lua_tostring(L, -1);
            if (strcmp(field, "slots") == 0) {
                index = ModChar_AddSlot(name);
                if (index < 0) {
                    snprintf(err, errSize, "slots[%d]: '%s' cannot be a slot (a slot's name is lower-case letters, digits and '_', up to "
                                           "%d characters, and there are at most %d slots)",
                             (int)i, name, MOD_CHAR_SLOT_NAME_LEN - 1, (int)GROW_LIST_CEILING);
                    ok = FALSE;
                }
            } else if (strcmp(field, "shapes") == 0) {
                /* a collision shape the move asks the character doing it for (player:set_collision("crawl")) */
                index = ModChar_AddShapeName(name);
                if (index < 0) {
                    snprintf(err, errSize, "shapes[%d]: '%s' cannot be a shape name (a name of lower-case letters, digits and '_', "
                                           "at most %d characters; at most %d shape names)",
                             (int)i, name, MOD_CHAR_SHAPE_NAME_LEN - 1, (int)GROW_LIST_CEILING);
                    ok = FALSE;
                }
            } else if (strcmp(field, "effects") == 0) {
                index = ModChar_AddEffect(name);
                if (index < 0) {
                    snprintf(err, errSize, "effects[%d]: '%s' cannot be an effect slot (a name of lower-case letters, digits and '_', "
                                           "at most %d effects)",
                             (int)i, name, (int)GROW_LIST_CEILING);
                    ok = FALSE;
                }
            } else {
                char why[200];
                index = ModAudio_AddPlayerEvent(name, moveId, why, sizeof(why));
                if (index < 0) {
                    snprintf(err, errSize, "sound_events[%d]: %s", (int)i, why);
                    ok = FALSE;
                }
            }
            if (ok) {
                (*out)[(*outCount)++] = index;
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    if (!ok) {
        free(*out);
        *out = NULL;
        *outCount = 0;
    }
    return ok;
}

static bool32 MovesApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    int slot = -1, existing;
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a move is a table { on_enter =, on_update =, on_exit =, sounds = }");
        return FALSE;
    }
    lua_getfield(L, defIdx, "engine");
    if (!lua_isnil(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "'%s' is one of the engine's moves (C code until Step 3C4): replace it with a whole move", id);
        return FALSE;
    }
    lua_pop(L, 1);
    lua_pushnil(L);
    while (lua_next(L, defIdx) != 0) {
        bool32 known = FALSE;
        for (size_t k = 0; k < ARRAY_COUNT(kMoveFields); k++) {
            known |= lua_type(L, -2) == LUA_TSTRING && strcmp(lua_tostring(L, -2), kMoveFields[k]) == 0;
        }
        if (!known) {
            snprintf(err, errSize, "'%s' is not a field of a move (on_enter, on_update, on_exit, sounds, slots, sound_events, effects, "
                                   "shapes, tunables, no_itembox_bounce, break_tier)",
                     lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "?");
            lua_pop(L, 2);
            return FALSE;
        }
        lua_pop(L, 1);
    }
    if (strlen(id) >= sizeof(((LuaPlayerState *)NULL)->id)) {
        snprintf(err, errSize, "a move's id is at most %d characters", (int)sizeof(((LuaPlayerState *)NULL)->id) - 1);
        return FALSE;
    }
    lua_getfield(L, defIdx, "on_update");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "a move needs on_update, the function that runs it every frame");
        return FALSE;
    }
    lua_pop(L, 1);
    if (mode == CONTENT_ADD && ModPlayerState_Find(id) != NULL) {
        snprintf(err, errSize, "'%s' is the name of one of the engine's player states", id);
        return FALSE;
    }
    /* optional Step 3C4 fields: tunables, no_itembox_bounce, break_tier */
    ModTunable *moveTunables = NULL;
    u32 moveTunableCount = 0, moveTunableCap = 0;
    bool8 noItemBoxBounce = FALSE;
    s8 breakTier = 1;
    lua_getfield(L, defIdx, "tunables");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            snprintf(err, errSize, "tunables: a table of named default values");
            return FALSE;
        }
        if (!ReadTunablesRec(L, lua_gettop(L), "", &moveTunables, &moveTunableCount, &moveTunableCap, 0, err, errSize)) {
            lua_pop(L, 1);
            free(moveTunables);
            return FALSE;
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "no_itembox_bounce");
    if (!lua_isnil(L, -1)) {
        if (!lua_isboolean(L, -1)) {
            lua_pop(L, 1);
            free(moveTunables);
            snprintf(err, errSize, "no_itembox_bounce: true or false");
            return FALSE;
        }
        noItemBoxBounce = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "break_tier");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 1 || lua_tointeger(L, -1) > 3) {
            lua_pop(L, 1);
            free(moveTunables);
            snprintf(err, errSize, "break_tier: an integer 1..3");
            return FALSE;
        }
        breakTier = (s8)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    /* its own slots and sound events first: the sounds below may give its own events a cue */
    int *moveSlots = NULL, *moveEvents = NULL, *moveEffects = NULL, *moveShapes = NULL;
    int moveSlotCount = 0, moveEventCount = 0, moveEffectCount = 0, moveShapeCount = 0;
    LuaPlayerState *st;
    if (!ReadMoveNames(L, defIdx, "slots", id, &moveSlots, &moveSlotCount, err, errSize)
        || !ReadMoveNames(L, defIdx, "sound_events", id, &moveEvents, &moveEventCount, err, errSize)
        || !ReadMoveNames(L, defIdx, "effects", id, &moveEffects, &moveEffectCount, err, errSize)
        || !ReadMoveNames(L, defIdx, "shapes", id, &moveShapes, &moveShapeCount, err, errSize)) {
        free(moveSlots);
        free(moveEvents);
        free(moveEffects);
        free(moveShapes);
        free(moveTunables);
        return FALSE;
    }
    {
        /* every character that binds the move has these shapes in its `collision` */
        const char **shapeNames = (moveShapeCount > 0) ? (const char **)malloc(sizeof(char *) * (size_t)moveShapeCount) : NULL;
        int named = 0;
        for (int i = 0; shapeNames != NULL && i < moveShapeCount; i++) {
            shapeNames[named++] = ModChar_ShapeName(moveShapes[i]);
        }
        ModChar_SetMoveShapes(id, shapeNames, named);
        free(shapeNames);
        free(moveShapes);
    }
    /* every character that binds the move fills these slots */
    ModChar_SetMoveSlots(id, moveSlots, moveSlotCount);
    EnsureStates();
    existing = FindLuaState(id);
    if (existing < 0) {
        /* an entry an earlier, failed definition of this id left (it is in the index, not used) */
        existing = (int)NameIndex_Get(&sStateIndex, id, StateNameOf, NULL);
    }
    if (existing >= 0) {
        FreeLuaStateSlot(L, existing);
        slot = existing;
    } else {
        char why[160];
        if (GrowList_Add(&sStates, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            free(moveSlots);
            free(moveEvents);
            free(moveEffects);
            free(moveTunables);
            return FALSE;
        }
        slot = (int)sStates.count - 1;
    }

    st = STATE(slot);
    memset(st, 0, sizeof(*st));
    st->onEnterRef = st->onUpdateRef = st->onExitRef = LUA_NOREF;
    /* the move's lists are its own from here (freed with it) */
    st->slots = moveSlots;
    st->slotCount = moveSlotCount;
    st->soundEvents = moveEvents;
    st->soundEventCount = moveEventCount;
    st->effects = moveEffects;
    st->effectCount = moveEffectCount;
    st->tunables = moveTunables;
    st->tunableCount = moveTunableCount;
    st->noItemBoxBounce = noItemBoxBounce;
    st->breakTier = breakTier;
    snprintf(st->id, sizeof(st->id), "%s", id);
    NameIndex_Put(&sStateIndex, st->id, (u32)slot, StateNameOf, NULL);
    st->ownerMod = ModLua_CurrentMod();
    st->gen = ++sStateGenCounter;
    /* the sounds first: an error in them leaves no function reference behind */
    ModSoundTable_Clear(&st->sounds);
    st->enterCue = MOD_SOUND_ABSENT;
    st->exitCue = MOD_SOUND_ABSENT;
    st->loopCue = MOD_SOUND_ABSENT;
    lua_getfield(L, defIdx, "sounds");
    ModLuaAudio_ReadSoundTable(L, lua_gettop(L), "sounds", &st->sounds, ReadStateOtherSound, st);
    lua_pop(L, 1);
    st->onEnterRef = RefOptFn(L, defIdx, "on_enter");
    st->onUpdateRef = RefOptFn(L, defIdx, "on_update");
    st->onExitRef = RefOptFn(L, defIdx, "on_exit");
    st->used = TRUE;
    return TRUE;
}

int ModPlayerState_MoveEffects(const char *moveId, const int **out)
{
    int slot = FindLuaState(moveId);
    *out = (slot >= 0) ? STATE(slot)->effects : NULL;
    return (slot >= 0) ? STATE(slot)->effectCount : 0;
}

int ModPlayerState_MoveSoundEvents(const char *moveId, const int **out)
{
    int slot = FindLuaState(moveId);
    *out = (slot >= 0) ? STATE(slot)->soundEvents : NULL;
    return (slot >= 0) ? STATE(slot)->soundEventCount : 0;
}

/* After every folder has loaded: each move's sound table holds exactly what it sets. */
void ModLuaStates_FitAfterLoad(void)
{
    for (u32 i = 0; i < sStates.count; i++) {
        ModSoundTable_Fit(&STATE(i)->sounds);
    }
}

const ContentKind gContentMoves = { "moves", "move", MovesApply, NULL, NULL, NULL, FALSE, FALSE, NULL };

/* No engine C moves remain (all vanilla moves are loaded from data/lua/moves/). */
void ModLuaStates_RecordGame(void) { }

static int PlayerStates_Moves(lua_State *L)
{
    lua_newtable(L);
    return 1;
}

static int PlayerStates_Call(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.moves");
    return ModLuaApiExt_PlayerStates(L);
}

static int PlayerStates_ReadOnlyErr(lua_State *L)
{
    return luaL_error(L, "sa3.moves cannot be written to; sa3.moves.add makes a move");
}

void ModLuaStates_Install(lua_State *L)
{
    ClearStates();
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        sActiveSlot[i] = -1;
        sActiveGen[i] = 0;
        sExiting[i] = FALSE;
        sAirKeepActive[i] = FALSE;
        sAirKeepNoBounce[i] = FALSE;
        sAirKeepBreakTier[i] = 1;
    }

    static const luaL_Reg kFuncs[] = {
        { "moves", PlayerStates_Moves },
        { NULL, NULL },
    };
    luaL_newlib(L, kFuncs);
    Content_InstallVerbs(L, -1, &gContentMoves);

    lua_createtable(L, 0, 3);
    lua_pushcfunction(L, PlayerStates_Call);
    lua_setfield(L, -2, "__call");
    lua_pushcfunction(L, PlayerStates_ReadOnlyErr);
    lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);

    lua_setfield(L, -2, "moves");
}
