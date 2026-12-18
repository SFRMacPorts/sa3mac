#include <stdio.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "game/shared/stage/player.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_hash.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_objects.h"

/*
 * Events the engine reports to mods, plus the parts of the `sa3` API that are about time and
 * about other mods:
 *
 *   sa3.screen()                          current screen name
 *   sa3.after(frames, fn) / sa3.every(frames, fn) / sa3.cancel(handle)
 *   sa3.spawn(fn, ...) / sa3.wait(frames)  coroutine tasks
 *   sa3.export(value) / sa3.import(mod_id)
 *   sa3.mods.list() / get(id) / is_loaded(id) / stats(id)
 *   sa3.console.debug / info / warn / error / toggle / is_open
 */

/* ============================== Engine events ============================== */

static char sScreen[32] = "boot";

const char *ModEvent_CurrentScreen(void) { return sScreen; }

void ModEvent_Screen(const char *name)
{
    if (name == NULL || strcmp(name, sScreen) == 0) {
        return;
    }
    char previous[sizeof(sScreen)];
    snprintf(previous, sizeof(previous), "%s", sScreen);
    snprintf(sScreen, sizeof(sScreen), "%s", name);
    if (ModLua_HasHooks("screen_change")) {
        ModLua_Fire("screen_change", "ss", sScreen, previous);
    }
}

/* Count events: a hook returns false to cancel, a number to replace the count, or nothing. */
static s16 FireCountEvent(const char *event, s16 count, int extra)
{
    int result = count;
    if (ModLua_HasHooks(event)) {
        ModLua_Fire(event, "ii>c", (int)count, extra, &result);
    }
    if (result < 0) {
        result = 0;
    }
    if (result > 999) {
        result = 999;
    }
    return (s16)result;
}

s16 ModEvent_RingGain(s16 count)
{
    s16 result = FireCountEvent("ring_gain", count, (int)gStageData.ringCount);
    if (result > 0) {
        int total = (int)gStageData.ringCount + (int)result;
        ModChar_OnRingGain(&gPlayers[PLAYER_SLOT_A], (int)result, total);
        if (gPlayers[PLAYER_SLOT_B].stateFn != NULL) {
            ModChar_OnRingGain(&gPlayers[PLAYER_SLOT_B], (int)result, total);
        }
    }
    return result;
}

s16 ModEvent_LifeGain(s16 count) { return FireCountEvent("life_gain", count, (int)gStageData.lives); }

void ModEvent_RingLoss(struct PlayerActor *p, int count)
{
    if (ModLua_HasHooks("ring_loss")) {
        ModLua_Fire("ring_loss", "Pi", p, count);
    }
    if (p != NULL) {
        ModChar_OnRingLoss(p, count);
    }
}

void ModEvent_LifeLoss(struct PlayerActor *p)
{
    if (ModLua_HasHooks("life_loss")) {
        ModLua_Fire("life_loss", "Pi", p, (int)gStageData.lives);
    }
}

static bool32 FireCancelablePlayer(const char *event, struct PlayerActor *p, int extra, bool32 hasExtra)
{
    bool32 allow = TRUE;
    if (!ModLua_HasHooks(event)) {
        return TRUE;
    }
    if (hasExtra) {
        if (ModLua_Fire(event, "Pi>b", p, extra, &allow) && !allow) {
            return FALSE;
        }
    } else if (ModLua_Fire(event, "P>b", p, &allow) && !allow) {
        return FALSE;
    }
    return TRUE;
}

bool32 ModEvent_PlayerHurt(struct PlayerActor *p)
{
    if (!FireCancelablePlayer("player_hurt", p, 0, FALSE)) {
        return FALSE;
    }
    if (p != NULL) {
        ModChar_OnHurt(p);
    }
    return TRUE;
}

bool32 ModEvent_PlayerDeath(struct PlayerActor *p)
{
    if (!FireCancelablePlayer("player_death", p, 0, FALSE)) {
        return FALSE;
    }
    if (p != NULL) {
        ModChar_OnDeath(p);
    }
    return TRUE;
}

bool32 ModEvent_ItemBox(struct PlayerActor *p, int item) { return FireCancelablePlayer("item_box", p, item, TRUE); }

void ModEvent_EnemyDefeated(int worldX, int worldY, struct PlayerActor *p)
{
    ModObjects_NotifyEnemyDefeated(worldX, worldY, p);
    if (ModLua_HasHooks("enemy_defeated")) {
        ModLua_Fire("enemy_defeated", "iiP", worldX, worldY, p);
    }
}

void ModEvent_Checkpoint(struct PlayerActor *p, int worldX, int worldY)
{
    if (ModLua_HasHooks("checkpoint")) {
        ModLua_Fire("checkpoint", "Pii", p, worldX, worldY);
    }
}

void ModEvent_Pause(bool32 paused)
{
    /* called every frame with the engine's pause flag; only a change is an event */
    static bool8 sPaused = FALSE;
    if ((paused != 0) == (sPaused != 0)) {
        return;
    }
    sPaused = paused ? TRUE : FALSE;
    const char *event = paused ? "pause" : "unpause";
    if (ModLua_HasHooks(event)) {
        ModLua_Fire(event, "");
    }
}

void ModEvent_StageClear(void)
{
    int level = (int)gStageData.mapId;
    int timer = (int)gStageData.stageClock;
    int rings = (int)gStageData.ringCount;
    if (ModLua_HasHooks("stage_clear")) {
        ModLua_Fire("stage_clear", "iii", level, timer, rings);
    }
    ModChar_OnStageClear(&gPlayers[PLAYER_SLOT_A], level, timer, rings);
    if (gPlayers[PLAYER_SLOT_B].stateFn != NULL) {
        ModChar_OnStageClear(&gPlayers[PLAYER_SLOT_B], level, timer, rings);
    }
}

const ModPlayerState *ModPlayerState_Find(const char *name)
{
    for (int i = 0; i < gModPlayerStateCount; i++) {
        const ModPlayerState *st = &gModPlayerStates[i];
        if (strcmp(st->symbol, name) == 0 || (st->alias != NULL && strcmp(st->alias, name) == 0)) {
            return st;
        }
    }
    return NULL;
}

const ModPlayerState *ModPlayerState_Of(void (*fn)(struct PlayerActor *))
{
    for (int i = 0; fn != NULL && i < gModPlayerStateCount; i++) {
        if (gModPlayerStates[i].fn == fn) {
            return &gModPlayerStates[i];
        }
    }
    return NULL;
}

const char *ModPlayerState_Name(const ModPlayerState *state) { return (state == NULL) ? NULL : (state->alias != NULL) ? state->alias : state->symbol; }

static char sLastStateName[MULTI_ROSTER_SIZE][64];

void ModEvent_PlayerStateTick(struct PlayerActor *p)
{
    int idx = (int)(p - &gPlayers[0]);
    if (idx < 0 || idx >= (int)ARRAY_COUNT(sLastStateName)) {
        return;
    }
    ModPlayerState_OnCallbackChanged(p, p->stateFn);
    const char *newName = ModPlayerState_ActiveName(p);
    const char *cmpName = (newName != NULL) ? newName : "";
    if (strcmp(sLastStateName[idx], cmpName) == 0) {
        return;
    }
    char oldBuf[64];
    snprintf(oldBuf, sizeof(oldBuf), "%s", sLastStateName[idx]);
    snprintf(sLastStateName[idx], sizeof(sLastStateName[idx]), "%s", cmpName);
    if (ModLua_HasHooks("player_state_change")) {
        const char *oldArg = (oldBuf[0] != '\0') ? oldBuf : NULL;
        ModLua_Fire("player_state_change", "Pss", p, newName, oldArg);
    }
}

static bool8 sBossDefeated = FALSE;

void ModEvent_StageLoaded(void)
{
    sBossDefeated = FALSE;
    memset(sLastStateName, 0, sizeof(sLastStateName));
}

void ModEvent_BossDefeated(void)
{
    if (sBossDefeated) {
        return;
    }
    sBossDefeated = TRUE;
    if (ModLua_HasHooks("boss_defeated")) {
        ModLua_Fire("boss_defeated", "i", (int)gStageData.mapId);
    }
}

void ModEvent_BossHit(int hitsLeft)
{
    if (ModLua_HasHooks("boss_hit")) {
        ModLua_Fire("boss_hit", "ii", hitsLeft, (int)gStageData.mapId);
    }
    if (hitsLeft == 0) {
        ModEvent_BossDefeated();
    }
}

void ModEvent_StageExit(void)
{
    if (ModLua_HasHooks("stage_exit")) {
        ModLua_Fire("stage_exit", "i", (int)gStageData.mapId);
    }
}

/* ============================== Timers and tasks ============================== */

/* Timers and tasks change during play (LIMITS_PLAN.md Kind C): the list grows with what scripts
 * start, up to 65,535 waiting at once. The id a script gets is a handle (index plus check number):
 * once the timer has fired or been cancelled its id is refused, even when its slot is reused. */

typedef struct {
    int mod;
    int ref; /* registry ref: the function, or the coroutine thread */
    u32 due; /* sTick value at which it runs next */
    u32 interval; /* 0 = one shot */
    bool8 isTask; /* a coroutine started with sa3.spawn */
} Timer;

static GrowList sTimers; /* Timer, by handle */
static bool8 sTimersReady;
static u32 sTick = 0;

static void TimersInit(void)
{
    if (!sTimersReady) {
        GrowList_Init(&sTimers, sizeof(Timer), GROW_LIST_CEILING, "timers and tasks waiting");
        sTimersReady = TRUE;
    }
}

/* A new timer of the current mod; raises a Lua error past the ceiling. Items move when the list
 * grows: keep the handle, not the pointer, across anything that runs Lua. */
static GrowHandle AllocTimer(lua_State *L, const char *what)
{
    char err[200];
    void *item = NULL;
    TimersInit();
    GrowHandle h = GrowList_AddHandle(&sTimers, &item, err, sizeof(err));
    if (h == GROW_HANDLE_NONE || item == NULL) {
        luaL_error(L, "%s: %s", what, err);
        return GROW_HANDLE_NONE;
    }
    memset(item, 0, sizeof(Timer));
    ((Timer *)item)->mod = ModLua_CurrentMod();
    ((Timer *)item)->ref = LUA_NOREF;
    return h;
}

static Timer *TimerOf(GrowHandle h) { return sTimersReady ? (Timer *)GrowList_FromHandle(&sTimers, h) : NULL; }

static void FreeTimer(lua_State *L, GrowHandle h)
{
    Timer *t = TimerOf(h);
    if (t != NULL) {
        luaL_unref(L, LUA_REGISTRYINDEX, t->ref);
        GrowList_ReleaseHandle(&sTimers, h);
    }
}

static int CheckFrames(lua_State *L, int idx)
{
    lua_Integer frames = luaL_checkinteger(L, idx);
    luaL_argcheck(L, frames >= 1 && frames <= 60 * 60 * 60, idx, "frames must be between 1 and 216000");
    return (int)frames;
}

static int AddTimer(lua_State *L, bool32 repeat)
{
    const char *what = repeat ? "sa3.every" : "sa3.after";
    ModLua_DenyInAudioScope(L, what);
    int frames = CheckFrames(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (ModLua_CurrentMod() < 0) {
        return luaL_error(L, "timers can only be created by a mod");
    }
    GrowHandle h = AllocTimer(L, what);
    lua_pushvalue(L, 2);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    Timer *t = TimerOf(h);
    t->ref = ref;
    t->due = sTick + (u32)frames;
    t->interval = repeat ? (u32)frames : 0;
    lua_pushinteger(L, (lua_Integer)h);
    return 1;
}

static int Sa3_After(lua_State *L) { return AddTimer(L, FALSE); }

static int Sa3_Every(lua_State *L) { return AddTimer(L, TRUE); }

static int Sa3_Cancel(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.cancel");
    lua_Integer id = luaL_checkinteger(L, 1);
    Timer *t = (id > 0 && id <= (lua_Integer)0xFFFFFFFFu) ? TimerOf((GrowHandle)id) : NULL;
    /* a mod can only cancel what it created; a fired or cancelled timer's id is refused */
    if (t != NULL && t->mod == ModLua_CurrentMod()) {
        FreeTimer(L, (GrowHandle)id);
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    return 1;
}

/* Runs a task until it yields or ends. Returns FALSE when the task is over (or was cancelled while
 * it ran). */
static bool32 ResumeTask(lua_State *L, GrowHandle h, int nargs)
{
    Timer *t = TimerOf(h);
    if (t == NULL) {
        return FALSE;
    }
    int mod = t->mod;
    lua_rawgeti(L, LUA_REGISTRYINDEX, t->ref);
    lua_State *co = lua_tothread(L, -1);
    lua_pop(L, 1);
    int nres = 0;
    int status = ModLua_Resume(mod, co, nargs, &nres, "task");
    if (status != LUA_YIELD) {
        return FALSE;
    }
    /* sa3.wait(frames) yields the frame count; a bare coroutine.yield() waits one frame */
    lua_Integer frames = (nres >= 1 && lua_isinteger(co, -1)) ? lua_tointeger(co, -1) : 1;
    lua_pop(co, nres);
    if (frames < 1) {
        frames = 1;
    }
    t = TimerOf(h); /* the task may have started timers (the list moved) or cancelled itself */
    if (t == NULL) {
        return FALSE;
    }
    t->due = sTick + (u32)frames;
    return TRUE;
}

static int Sa3_Spawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.spawn");
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (ModLua_CurrentMod() < 0) {
        return luaL_error(L, "tasks can only be started by a mod");
    }
    int nargs = lua_gettop(L) - 1;
    GrowHandle h = AllocTimer(L, "sa3.spawn");
    lua_State *co = lua_newthread(L);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    Timer *t = TimerOf(h);
    t->ref = ref;
    t->isTask = TRUE;
    lua_pushvalue(L, 1);
    for (int i = 0; i < nargs; i++) {
        lua_pushvalue(L, 2 + i);
    }
    lua_xmove(L, co, nargs + 1);
    if (!ResumeTask(L, h, nargs)) {
        FreeTimer(L, h);
    }
    lua_pushinteger(L, (lua_Integer)h);
    return 1;
}

static int Sa3_Wait(lua_State *L)
{
    int frames = (lua_gettop(L) >= 1) ? CheckFrames(L, 1) : 1;
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "sa3.wait can only be used inside a task started with sa3.spawn");
    }
    lua_pushinteger(L, frames);
    return lua_yield(L, 1);
}

void ModEvents_Tick(void)
{
    lua_State *L = ModLua_State();
    ModLua_EndFrameStats();
    sTick++;
    if (L == NULL || !sTimersReady) {
        return;
    }
    /* timers started while these run are not due before the next frame (frames >= 1) */
    u32 n = sTimers.count;
    for (u32 i = 0; i < n; i++) {
        if (!GrowList_IsLive(&sTimers, i)) {
            continue;
        }
        GrowHandle h = GrowList_HandleOf(&sTimers, i);
        Timer *t = TimerOf(h);
        if (t == NULL || (s32)(sTick - t->due) < 0) {
            continue;
        }
        if (t->isTask) {
            if (!ResumeTask(L, h, 0)) {
                FreeTimer(L, h); /* nothing when it cancelled itself */
            }
            continue;
        }
        int mod = t->mod;
        lua_rawgeti(L, LUA_REGISTRYINDEX, t->ref);
        bool32 ok = ModLua_PCall(mod, 0, 0, "timer");
        t = TimerOf(h); /* found again: the call may have moved the list or cancelled this timer */
        if (t == NULL) {
            continue;
        }
        if (!ok || t->interval == 0) {
            FreeTimer(L, h); /* a failing repeating timer is stopped, like a failing hook */
        } else {
            t->due = sTick + t->interval;
        }
    }
}

/* ============================== Mod-to-mod ============================== */

/* What each mod exported, by Lua mod index (0 = nothing); never longer than the list of Lua mods. */
static GrowList sExportRefs; /* int */
static bool8 sExportsReady;

static int *ExportOf(int modIdx, bool32 grow)
{
    if (!sExportsReady) {
        GrowList_Init(&sExportRefs, sizeof(int), GROW_LIST_CEILING, "mods that export");
        sExportsReady = TRUE;
    }
    while (grow && modIdx >= 0 && (u32)modIdx >= sExportRefs.count) {
        if (GrowList_Add(&sExportRefs, NULL, 0) == NULL) {
            return NULL;
        }
    }
    return (modIdx >= 0) ? (int *)GrowList_At(&sExportRefs, (u32)modIdx) : NULL;
}

static void ClearExport(lua_State *L, int modIdx)
{
    int *ref = ExportOf(modIdx, FALSE);
    if (ref != NULL && *ref != LUA_NOREF && *ref != 0) {
        luaL_unref(L, LUA_REGISTRYINDEX, *ref);
    }
    if (ref != NULL) {
        *ref = 0;
    }
}

static int Sa3_Export(lua_State *L)
{
    int mod = ModLua_CurrentMod();
    luaL_checkany(L, 1);
    if (mod < 0) {
        return luaL_error(L, "sa3.export called outside of a mod");
    }
    ClearExport(L, mod);
    lua_pushvalue(L, 1);
    if (lua_istable(L, -1)) {
        ModLua_MakeReadOnly(L); /* importers get a read-only view */
    }
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    int *slot = ExportOf(mod, TRUE);
    if (slot == NULL) {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        return luaL_error(L, "sa3.export: out of memory");
    }
    *slot = ref;
    return 0;
}

static int Sa3_Import(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int mod = ModLua_FindMod(id);
    if (mod < 0) {
        lua_pushnil(L);
        lua_pushfstring(L, "mod '%s' is not loaded", id);
        return 2;
    }
    int *ref = ExportOf(mod, FALSE);
    if (ref == NULL || *ref == LUA_NOREF || *ref == 0) {
        lua_pushnil(L);
        lua_pushfstring(L, "mod '%s' has not exported anything (it may load after this mod)", id);
        return 2;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, *ref);
    return 1;
}

static const ModInfo *FindModInfo(const char *id)
{
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *info = ModLoader_GetMod(i);
        if (info != NULL && strcmp(info->id, id) == 0) {
            return info;
        }
    }
    return NULL;
}

#define MT_MOD_INFO "sa3.ModInfo"

static int ModInfo_Index(lua_State *L)
{
    const char *key = (lua_type(L, 2) == LUA_TSTRING) ? lua_tostring(L, 2) : NULL;
    const char *id;
    const char *hash;

    if (key == NULL || strcmp(key, "hash") != 0) {
        return 0;
    }
    lua_pushliteral(L, "id");
    lua_rawget(L, 1);
    id = (lua_type(L, -1) == LUA_TSTRING) ? lua_tostring(L, -1) : NULL;
    hash = (id != NULL && id[0] != '\0') ? ModHash_GetModHash(id) : NULL;
    lua_pop(L, 1);
    if (hash == NULL) {
        return 0;
    }
    /* Cache onto the Lua table so repeated `.hash` reads don't re-enter C. */
    lua_pushliteral(L, "hash");
    lua_pushstring(L, hash);
    lua_rawset(L, 1);
    lua_pushstring(L, hash);
    return 1;
}

static void PushModInfo(lua_State *L, const ModInfo *info, int order)
{
    lua_newtable(L);
    lua_pushstring(L, info->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, info->name);
    lua_setfield(L, -2, "name");
    lua_pushstring(L, info->version);
    lua_setfield(L, -2, "version");
    lua_pushstring(L, info->author);
    lua_setfield(L, -2, "author");
    lua_pushstring(L, info->description);
    lua_setfield(L, -2, "description");
    lua_pushinteger(L, info->apiVersion);
    lua_setfield(L, -2, "api_version");
    lua_pushboolean(L, info->enabled);
    lua_setfield(L, -2, "enabled");
    lua_pushboolean(L, info->enabled && info->loadedOk);
    lua_setfield(L, -2, "loaded");
    lua_pushboolean(L, ModLua_FindMod(info->id) >= 0);
    lua_setfield(L, -2, "has_script");
    lua_pushinteger(L, order);
    lua_setfield(L, -2, "order"); /* 1 = loaded first */
    lua_newtable(L);
    for (int i = 0; i < (int)info->dependencies.count; i++) {
        lua_pushstring(L, ModInfo_Dependency(&info->dependencies, i));
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "dependencies");
    if (luaL_newmetatable(L, MT_MOD_INFO)) {
        lua_pushcfunction(L, ModInfo_Index);
        lua_setfield(L, -2, "__index");
    }
    lua_setmetatable(L, -2);
}

static int Mods_List(lua_State *L)
{
    lua_newtable(L);
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *info = ModLoader_GetMod(i);
        if (info != NULL) {
            PushModInfo(L, info, i + 1);
            lua_rawseti(L, -2, i + 1);
        }
    }
    return 1;
}

static int Mods_Get(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *info = ModLoader_GetMod(i);
        if (info != NULL && strcmp(info->id, id) == 0) {
            PushModInfo(L, info, i + 1);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int Mods_IsLoaded(lua_State *L)
{
    const ModInfo *info = FindModInfo(luaL_checkstring(L, 1));
    lua_pushboolean(L, info != NULL && info->enabled && info->loadedOk);
    return 1;
}

static int Mods_Stats(lua_State *L)
{
    const char *id = luaL_optstring(L, 1, ModLua_ModId(ModLua_CurrentMod()));
    ModLuaStats stats;
    if (!ModLua_GetStats(ModLua_FindMod(id), &stats)) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    lua_pushinteger(L, stats.calls);
    lua_setfield(L, -2, "calls");
    lua_pushinteger(L, stats.errors);
    lua_setfield(L, -2, "errors");
    lua_pushnumber(L, (lua_Number)stats.nanos / 1e6);
    lua_setfield(L, -2, "total_ms");
    lua_pushnumber(L, (lua_Number)stats.lastFrameNanos / 1e6);
    lua_setfield(L, -2, "last_frame_ms");
    return 1;
}

/* ============================== Console / screen ============================== */

static int ConsoleLog(lua_State *L, int level)
{
    int n = lua_gettop(L);
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    for (int i = 1; i <= n; i++) {
        if (i > 1) {
            luaL_addchar(&b, '\t');
        }
        luaL_tolstring(L, i, NULL);
        luaL_addvalue(&b);
    }
    luaL_pushresult(&b);
    ModLua_LogLevel(ModLua_CurrentMod(), level, "%s", lua_tostring(L, -1));
    return 0;
}

static int Console_Debug(lua_State *L) { return ConsoleLog(L, MOD_LOG_DEBUG); }
static int Console_Info(lua_State *L) { return ConsoleLog(L, MOD_LOG_INFO); }
static int Console_Warn(lua_State *L) { return ConsoleLog(L, MOD_LOG_WARN); }
static int Console_Error(lua_State *L) { return ConsoleLog(L, MOD_LOG_ERROR); }

static int Console_Toggle(lua_State *L)
{
    (void)L;
    ModConsole_Toggle();
    return 0;
}

static int Console_IsOpen(lua_State *L)
{
    lua_pushboolean(L, ModConsole_IsOpen());
    return 1;
}

static int Sa3_Screen(lua_State *L)
{
    lua_pushstring(L, sScreen);
    return 1;
}

/* ============================== Install / lifecycle ============================== */

void ModLuaEvents_Install(lua_State *L)
{
    static const luaL_Reg kTop[] = {
        { "screen", Sa3_Screen }, { "after", Sa3_After },   { "every", Sa3_Every },   { "cancel", Sa3_Cancel },
        { "spawn", Sa3_Spawn },   { "wait", Sa3_Wait },     { "export", Sa3_Export }, { "import", Sa3_Import },
        { NULL, NULL },
    };
    luaL_setfuncs(L, kTop, 0);
    ModLuaStates_Install(L);

    static const luaL_Reg kMods[] = {
        { "list", Mods_List }, { "get", Mods_Get }, { "is_loaded", Mods_IsLoaded }, { "stats", Mods_Stats }, { NULL, NULL },
    };
    luaL_newlib(L, kMods);
    lua_setfield(L, -2, "mods");

    static const luaL_Reg kConsole[] = {
        { "debug", Console_Debug },   { "info", Console_Info },       { "warn", Console_Warn },
        { "error", Console_Error },   { "toggle", Console_Toggle },   { "is_open", Console_IsOpen },
        { NULL, NULL },
    };
    luaL_newlib(L, kConsole);
    lua_setfield(L, -2, "console");

    ExportOf(-1, FALSE);
    GrowList_Clear(&sExportRefs); /* the VM is new: nothing exported yet */
}

void ModLuaEvents_Reset(void)
{
    /* the VM is gone (or about to be): registry refs died with it */
    if (sTimersReady) {
        GrowList_Clear(&sTimers); /* the handles given out before are refused from now on */
    }
    ExportOf(-1, FALSE);
    GrowList_Clear(&sExportRefs);
    ModConsole_Clear();
}
