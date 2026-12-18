#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#include "global.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_moves_api.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_enemies.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_worlds.h"
#include "platform/shared/mod_hubs.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_endings.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_rules_api.h"
#include "platform/shared/mod_special_stage.h"
#include "platform/shared/mod_hash.h"

extern void ModCampaign_Reset(void);
#include "platform/shared/mod_player_states.h"

#include "lualib.h"

/*
 * Sandboxed Lua 5.4 runtime shared by every mod.
 * See mod_lua.h for the contract.
 */

#define WATCHDOG_STEP       10000
#define EVENT_NAME_LEN      48

/* The lists here are sized by what loads (LIMITS_PLAN.md Kind A): the Lua mods, the event names
 * and each event's hooks grow while content folders load, up to 65,535 each, and are frozen when
 * the game starts (sa3.on works only while mods load). */

typedef struct {
    char id[128];
    char rootDir[1024];
    int envRef;
    int loadedRef;
    bool8 active;
    ModLuaStats stats; /* since the VM started */
    u64 frameNanos; /* this frame so far */
} LuaMod;

typedef struct {
    int fnRef;
    int mod;
    bool8 disabled;
} LuaHook;

typedef struct {
    char name[EVENT_NAME_LEN];
    GrowList hooks; /* LuaHook, in the order they were added */
    u32 calls; /* hook invocations that returned without error */
} LuaEvent;

static lua_State *sLua = NULL;
static GrowList sLuaMods; /* LuaMod, by Lua mod index */
static NameIndex sLuaModIndex; /* id -> Lua mod index */
static GrowList sEvents; /* LuaEvent */
static NameIndex sEventIndex; /* name -> index in sEvents */
static bool8 sListsReady;
#define sLuaModCount ((int)sLuaMods.count)
#define sEventCount  ((int)sEvents.count)
#define LMOD(i)      (*GROW_LIST_AT(&sLuaMods, LuaMod, (i)))
#define EVENT(i)     (GROW_LIST_AT(&sEvents, LuaEvent, (i)))
#define HOOK(ev, i)  (GROW_LIST_AT(&(ev)->hooks, LuaHook, (i)))
static int sTotalHooks = 0;
static int sSandboxRef = LUA_NOREF;

static int sCurrentMod = -1;
static int sAudioScope = MOD_LUA_SCOPE_NONE;
static int sCallDepth = 0;
static long sInstrCount = 0;
static bool8 sWatchdogTripped = FALSE;
static size_t sLuaMemUsed = 0;

lua_State *ModLua_State(void) { return sLua; }
int ModLua_CurrentMod(void) { return sCurrentMod; }

static const char *LuaModIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sLuaMods.count) ? LMOD(i).id : "";
}

static const char *EventNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sEvents.count) ? EVENT(i)->name : "";
}

/* Kind A: frozen when the game starts (ModLimits_FreezeAll), open again at the next start. */
static void FreezeLuaLists(void)
{
    GrowList_Freeze(&sLuaMods);
    GrowList_Freeze(&sEvents);
    for (u32 e = 0; e < sEvents.count; e++) {
        GrowList_Freeze(&EVENT(e)->hooks);
    }
}

static void UnfreezeLuaLists(void)
{
    sLuaMods.frozen = FALSE;
    sEvents.frozen = FALSE;
    for (u32 e = 0; e < sEvents.count; e++) {
        EVENT(e)->hooks.frozen = FALSE;
    }
}

static void LuaListsInit(void)
{
    if (!sListsReady) {
        GrowList_Init(&sLuaMods, sizeof(LuaMod), GROW_LIST_CEILING, "mods with Lua");
        GrowList_Init(&sEvents, sizeof(LuaEvent), GROW_LIST_CEILING, "event names");
        NameIndex_Init(&sLuaModIndex);
        NameIndex_Init(&sEventIndex);
        ModLimits_RegisterFreeze(FreezeLuaLists, UnfreezeLuaLists);
        sListsReady = TRUE;
    }
}

/* Every event and its hooks go (the registry refs died with the VM, or were released). */
static void ClearLuaLists(void)
{
    for (u32 e = 0; e < sEvents.count; e++) {
        GrowList_Free(&EVENT(e)->hooks);
    }
    GrowList_Clear(&sEvents);
    GrowList_Clear(&sLuaMods);
    NameIndex_Clear(&sEventIndex);
    NameIndex_Clear(&sLuaModIndex);
}

/* ---- audio handlers are not part of the simulation (mod_lua.h) ---- */

int ModLua_EnterAudioScope(int scope)
{
    int before = sAudioScope;
    if (scope > sAudioScope) {
        sAudioScope = scope; /* a condition asked from inside a handler keeps the stricter scope */
    }
    return before;
}

void ModLua_LeaveAudioScope(int before) { sAudioScope = before; }

int ModLua_AudioScope(void) { return sAudioScope; }

static int sApplyingDepth; /* entry scripts running (one mod's script may load another's through a dependency) */
bool32 ModLua_IsApplying(void) { return sApplyingDepth > 0; }

void ModLua_DenyInAudioScope(lua_State *L, const char *what)
{
    if (sAudioScope != MOD_LUA_SCOPE_NONE) {
        luaL_error(L, "%s cannot be used from an audio event handler: sound handlers may not change the game", what);
    }
}
const char *ModLua_CurrentModRoot(void) { return ModLua_ModRoot(sCurrentMod); }

const char *ModLua_ModId(int modIdx)
{
    if (modIdx < 0 || modIdx >= sLuaModCount) {
        return "mod";
    }
    return LMOD(modIdx).id;
}

const char *ModLua_ModRoot(int modIdx)
{
    if (modIdx < 0 || modIdx >= sLuaModCount) {
        return "";
    }
    return LMOD(modIdx).rootDir;
}

static void LogV(int modIdx, int level, const char *fmt, va_list args)
{
    static const char *const kTags[] = { "debug: ", "", "warning: ", "error: " };
    char text[16384]; /* a character's missing fields are one message */
    vsnprintf(text, sizeof(text), fmt, args);
    if (level < MOD_LOG_DEBUG || level > MOD_LOG_ERROR) {
        level = MOD_LOG_INFO;
    }
    fprintf(stderr, "[MOD:%s] %s%s\n", ModLua_ModId(modIdx), kTags[level], text);
    ModConsole_Add(level, ModLua_ModId(modIdx), text);
}

void ModLua_Log(int modIdx, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    LogV(modIdx, MOD_LOG_INFO, fmt, args);
    va_end(args);
}

void ModLua_LogLevel(int modIdx, int level, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    LogV(modIdx, level, fmt, args);
    va_end(args);
}

/* ---------- Per-mod diagnostics ---------- */

static void AccountCall(int modIdx, u64 startNanos, bool32 failed)
{
    if (modIdx >= 0 && modIdx < sLuaModCount && sCallDepth == 0) {
        u64 spent = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - startNanos;
        LuaMod *m = &LMOD(modIdx);
        m->stats.calls++;
        m->stats.nanos += spent;
        m->frameNanos += spent;
        if (failed) {
            m->stats.errors++;
        }
    }
}

bool32 ModLua_GetStats(int modIdx, ModLuaStats *out)
{
    if (modIdx < 0 || modIdx >= sLuaModCount || out == NULL) {
        return FALSE;
    }
    *out = LMOD(modIdx).stats;
    return TRUE;
}

void ModLua_EndFrameStats(void)
{
    for (int i = 0; i < sLuaModCount; i++) {
        LMOD(i).stats.lastFrameNanos = LMOD(i).frameNanos;
        LMOD(i).frameNanos = 0;
    }
}

int ModLua_ModCount(void) { return sLuaModCount; }

bool32 ModLua_IsModActive(int modIdx) { return modIdx >= 0 && modIdx < sLuaModCount && LMOD(modIdx).active; }

int ModLua_FindMod(const char *modId)
{
    int i = (modId != NULL && sListsReady) ? NameIndex_Get(&sLuaModIndex, modId, LuaModIdOf, NULL) : -1;
    return (i >= 0 && LMOD(i).active) ? i : -1;
}

/* ---------- Path safety ---------- */

bool32 ModLua_IsSafeRelPath(const char *relPath)
{
    if (relPath == NULL || relPath[0] == '\0' || relPath[0] == '/' || strlen(relPath) > 480) {
        return FALSE;
    }
    const char *segStart = relPath;
    for (const char *p = relPath;; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '/' || c == '\0') {
            size_t segLen = (size_t)(p - segStart);
            if (segLen == 0 || (segLen == 1 && segStart[0] == '.') || (segLen == 2 && segStart[0] == '.' && segStart[1] == '.')) {
                return FALSE;
            }
            if (c == '\0') {
                break;
            }
            segStart = p + 1;
        } else if (c < 0x20u || c == 0x7Fu || c == '\\' || c == ':') {
            return FALSE;
        }
    }
    return TRUE;
}

bool32 ModLua_ResolveModPath(int modIdx, const char *relPath, char *outBuf, size_t outSize)
{
    if (modIdx < 0 || modIdx >= sLuaModCount || outBuf == NULL || outSize == 0 || !ModLua_IsSafeRelPath(relPath)) {
        return FALSE;
    }
    int n = snprintf(outBuf, outSize, "%s/%s", LMOD(modIdx).rootDir, relPath);
    return (n > 0 && (size_t)n < outSize);
}

/* ---------- Allocator / watchdog ---------- */

static void *LuaAlloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    (void)ud;
    size_t old = (ptr != NULL) ? osize : 0;
    if (nsize == 0) {
        sLuaMemUsed -= old;
        free(ptr);
        return NULL;
    }
    if (nsize > old && sLuaMemUsed + (nsize - old) > MOD_LUA_MEMORY_CAP_BYTES) {
        return NULL;
    }
    void *np = realloc(ptr, nsize);
    if (np != NULL) {
        sLuaMemUsed = sLuaMemUsed - old + nsize;
    }
    return np;
}

static int LuaPanic(lua_State *L)
{
    const char *msg = lua_tostring(L, -1);
    fprintf(stderr, "[MOD] Lua panic: %s\n", (msg != NULL) ? msg : "(non-string error)");
    return 0;
}

static void WatchdogHook(lua_State *L, lua_Debug *ar)
{
    (void)ar;
    int step = lua_gethookcount(L);
    if (!sWatchdogTripped) {
        if (step != WATCHDOG_STEP) {
            lua_sethook(L, WatchdogHook, LUA_MASKCOUNT, WATCHDOG_STEP);
        }
        sInstrCount += step;
        if (sInstrCount < MOD_LUA_INSTRUCTION_CAP) {
            return;
        }
        sWatchdogTripped = TRUE;
    }
    /* Fire on every instruction from here on, so pcall() inside the mod cannot swallow the abort. */
    lua_sethook(L, WatchdogHook, LUA_MASKCOUNT, 1);
    luaL_error(L, "instruction limit exceeded (%d per callback) - possible infinite loop", MOD_LUA_INSTRUCTION_CAP);
}

static int TracebackHandler(lua_State *L)
{
    const char *msg = lua_tostring(L, 1);
    if (msg == NULL) {
        if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING) {
            msg = lua_tostring(L, -1);
        } else {
            msg = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
        }
    }
    luaL_traceback(L, L, msg, 1);
    return 1;
}

static void EnterCall(lua_State *L)
{
    if (sCallDepth++ == 0) {
        sInstrCount = 0;
        sWatchdogTripped = FALSE;
        lua_sethook(sLua, WatchdogHook, LUA_MASKCOUNT, WATCHDOG_STEP);
    }
    if (L != sLua) {
        lua_sethook(L, WatchdogHook, LUA_MASKCOUNT, sWatchdogTripped ? 1 : WATCHDOG_STEP);
    }
}

bool32 ModLua_PCall(int modIdx, int nargs, int nresults, const char *what)
{
    lua_State *L = sLua;
    if (L == NULL) {
        return FALSE;
    }
    int fnIdx = lua_gettop(L) - nargs;
    lua_pushcfunction(L, TracebackHandler);
    lua_insert(L, fnIdx);

    int prevMod = sCurrentMod;
    sCurrentMod = modIdx;
    EnterCall(L);
    u64 startNanos = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    int status = lua_pcall(L, nargs, nresults, fnIdx);
    sCallDepth--;
    sCurrentMod = prevMod;
    AccountCall(modIdx, startNanos, status != LUA_OK);

    if (status != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s: %s", (what != NULL) ? what : "error", (err != NULL) ? err : "(unknown error)");
        lua_settop(L, fnIdx - 1);
        return FALSE;
    }
    lua_remove(L, fnIdx);
    return TRUE;
}

int ModLua_Resume(int modIdx, lua_State *co, int nargs, int *outResults, const char *what)
{
    int nres = 0;
    if (sLua == NULL || co == NULL) {
        return LUA_ERRRUN;
    }
    int prevMod = sCurrentMod;
    sCurrentMod = modIdx;
    EnterCall(co);
    u64 startNanos = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    int status = lua_resume(co, sLua, nargs, &nres);
    sCallDepth--;
    sCurrentMod = prevMod;
    AccountCall(modIdx, startNanos, status != LUA_OK && status != LUA_YIELD);

    if (status != LUA_OK && status != LUA_YIELD) {
        const char *err = lua_tostring(co, -1);
        luaL_traceback(sLua, co, (err != NULL) ? err : "(unknown error)", 0);
        ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s: %s", (what != NULL) ? what : "coroutine error", lua_tostring(sLua, -1));
        lua_pop(sLua, 1);
        lua_settop(co, 0);
        nres = 0;
    }
    if (outResults != NULL) {
        *outResults = nres;
    }
    return status;
}

/* ---------- Read-only proxies ---------- */

static int Ro_NewIndex(lua_State *L) { return luaL_error(L, "attempt to modify a read-only table"); }

static int Ro_Pairs(lua_State *L)
{
    lua_getglobal(L, "next");
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushnil(L);
    return 3;
}

static int Ro_Len(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)luaL_len(L, lua_upvalueindex(1)));
    return 1;
}

void ModLua_MakeReadOnly(lua_State *L)
{
    /* stack: t */
    lua_newtable(L); /* proxy */
    lua_newtable(L); /* metatable */
    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, Ro_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushvalue(L, -3);
    lua_pushcclosure(L, Ro_Pairs, 1);
    lua_setfield(L, -2, "__pairs");
    lua_pushvalue(L, -3);
    lua_pushcclosure(L, Ro_Len, 1);
    lua_setfield(L, -2, "__len");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "__sa3_ro");
    lua_setmetatable(L, -2);
    lua_remove(L, -2); /* drop t, leave proxy */
}

/* Recursively seals the plain table at the stack top (replaces it with a proxy). */
static void SealTableRecursive(lua_State *L, int depth)
{
    int t = lua_gettop(L);
    if (depth < 6) {
        lua_pushnil(L);
        while (lua_next(L, t) != 0) {
            bool32 plain = FALSE;
            if (lua_istable(L, -1)) {
                if (lua_getmetatable(L, -1)) {
                    lua_pop(L, 1);
                } else {
                    plain = TRUE;
                }
            }
            if (plain) {
                SealTableRecursive(L, depth + 1);
                lua_pushvalue(L, -2); /* key */
                lua_insert(L, -2);
                lua_rawset(L, t);
            } else {
                lua_pop(L, 1);
            }
        }
    }
    ModLua_MakeReadOnly(L);
}

/* ---------- Sandbox base functions ---------- */

static int Sb_Print(lua_State *L)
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
    ModLua_Log(sCurrentMod, "%s", lua_tostring(L, -1));
    return 0;
}

static bool32 IsProtectedTable(lua_State *L, int idx)
{
    bool32 prot = FALSE;
    if (lua_getmetatable(L, idx)) {
        lua_getfield(L, -1, "__sa3_ro");
        prot = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 2);
    }
    return prot;
}

static int Sb_RawSet(lua_State *L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    luaL_checkany(L, 2);
    luaL_checkany(L, 3);
    if (IsProtectedTable(L, 1)) {
        return luaL_error(L, "attempt to modify a read-only table");
    }
    lua_settop(L, 3);
    lua_rawset(L, 1);
    return 1;
}

static int Sb_Load(lua_State *L)
{
    size_t len = 0;
    const char *chunk = luaL_checklstring(L, 1, &len);
    const char *name = luaL_optstring(L, 2, "=(load)");
    if (luaL_loadbufferx(L, chunk, len, name, "t") != LUA_OK) {
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }
    if (!lua_isnoneornil(L, 4)) {
        lua_pushvalue(L, 4);
    } else {
        lua_pushvalue(L, lua_upvalueindex(1));
    }
    if (lua_setupvalue(L, -2, 1) == NULL) {
        lua_pop(L, 1);
    }
    return 1;
}

static int sVanillaEnvRef = LUA_NOREF;
static int sVanillaLoadedRef = LUA_NOREF;
static bool32 VanillaLuaRoot(char *out, size_t outSize);

static int Sb_Require(lua_State *L)
{
    int mod = (int)lua_tointeger(L, lua_upvalueindex(1));
    size_t nameLen = 0;
    const char *name = luaL_checklstring(L, 1, &nameLen);
    bool32 isVanilla = (mod == -1);
    char vanillaRoot[1024];
    const char *rootDir = NULL;
    const char *modId = "vanilla";
    int loadedRef = LUA_NOREF;
    int envRef = LUA_NOREF;

    if (isVanilla) {
        if (sVanillaLoadedRef == LUA_NOREF || sVanillaEnvRef == LUA_NOREF || !VanillaLuaRoot(vanillaRoot, sizeof(vanillaRoot))) {
            return luaL_error(L, "require: vanilla environment not initialized");
        }
        rootDir = vanillaRoot;
        loadedRef = sVanillaLoadedRef;
        envRef = sVanillaEnvRef;
    } else {
        if (mod < 0 || mod >= sLuaModCount) {
            return luaL_error(L, "require: no owning mod");
        }
        rootDir = LMOD(mod).rootDir;
        modId = LMOD(mod).id;
        loadedRef = LMOD(mod).loadedRef; /* the list may grow while the module runs */
        envRef = LMOD(mod).envRef;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, loadedRef);
    int loaded = lua_gettop(L);
    lua_getfield(L, loaded, name);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 1);

    char rel[400];
    if (nameLen == 0 || nameLen >= sizeof(rel) - 16) {
        return luaL_error(L, "require: invalid module name");
    }
    for (size_t i = 0; i < nameLen; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/')) {
            return luaL_error(L, "require: module name '%s' contains forbidden characters", name);
        }
    }
    memcpy(rel, name, nameLen + 1);
    if (nameLen > 4 && strcmp(rel + nameLen - 4, ".lua") == 0) {
        rel[nameLen - 4] = '\0';
    }
    if (strstr(rel, "..") != NULL || rel[0] == '.' || rel[0] == '/') {
        return luaL_error(L, "require: module '%s' escapes the mod directory", name);
    }
    for (char *p = rel; *p != '\0'; p++) {
        if (*p == '.') {
            *p = '/';
        }
    }
    if (isVanilla && strncmp(rel, "data/lua/", 9) == 0) {
        memmove(rel, rel + 9, strlen(rel + 9) + 1);
    }
    if (!ModLua_IsSafeRelPath(rel)) {
        return luaL_error(L, "require: module '%s' escapes the mod directory", name);
    }
    lua_getfield(L, loaded, rel);
    if (!lua_isnil(L, -1)) {
        lua_pushvalue(L, -1);
        lua_setfield(L, loaded, name);
        return 1;
    }
    lua_pop(L, 1);

    static const char *const kSuffixes[2] = { ".lua", "/init.lua" };
    u8 *src = NULL;
    size_t srcSize = 0;
    char relFile[440];
    for (int s = 0; s < 2 && src == NULL; s++) {
        char full[1536];
        snprintf(relFile, sizeof(relFile), "%s%s", rel, kSuffixes[s]);
        snprintf(full, sizeof(full), "%s/%s", rootDir, relFile);
        src = ModUtil_ReadFile(full, &srcSize);
    }
    if (src == NULL) {
        return luaL_error(L, "module '%s' not found in mod '%s'", name, modId);
    }

    char chunkName[640];
    snprintf(chunkName, sizeof(chunkName), "@%s/%s", modId, relFile);
    int status = luaL_loadbufferx(L, (const char *)src, srcSize, chunkName, "t");
    free(src);
    if (status != LUA_OK) {
        return lua_error(L);
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
    lua_setupvalue(L, -2, 1);
    lua_pushstring(L, name);
    lua_call(L, 1, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, loaded, name);
    lua_pushvalue(L, -1);
    lua_setfield(L, loaded, rel);
    return 1;
}

/* ---------- Events ---------- */

/* The event's index in sEvents, or -1. Items move when sEvents grows: keep the index, not a pointer. */
static int FindEventIndex(const char *name)
{
    return (sListsReady && name != NULL) ? NameIndex_Get(&sEventIndex, name, EventNameOf, NULL) : -1;
}

static LuaEvent *FindEvent(const char *name)
{
    int e = FindEventIndex(name);
    return (e >= 0) ? EVENT(e) : NULL;
}

/* Adds the function at the stack top as a hook of the current mod (pops it); FALSE with err. */
static bool32 AddHook(const char *event, char *err, size_t errLen)
{
    lua_State *L = sLua;
    char listErr[200];
    if (L == NULL || sCurrentMod < 0 || !lua_isfunction(L, -1)) {
        if (L != NULL) {
            lua_pop(L, 1);
        }
        snprintf(err, errLen, "no mod is running");
        return FALSE;
    }
    int e = FindEventIndex(event);
    if (e < 0) {
        LuaEvent *ev = (strlen(event) < EVENT_NAME_LEN) ? (LuaEvent *)GrowList_Add(&sEvents, listErr, sizeof(listErr)) : NULL;
        if (ev == NULL) {
            lua_pop(L, 1);
            snprintf(err, errLen, "%s", (strlen(event) < EVENT_NAME_LEN) ? listErr : "the event name is too long");
            return FALSE;
        }
        snprintf(ev->name, sizeof(ev->name), "%s", event);
        GrowList_Init(&ev->hooks, sizeof(LuaHook), GROW_LIST_CEILING, "hooks on one event");
        e = sEventCount - 1;
        NameIndex_Put(&sEventIndex, ev->name, (u32)e, EventNameOf, NULL);
    }
    LuaHook *h = (LuaHook *)GrowList_Add(&EVENT(e)->hooks, listErr, sizeof(listErr));
    if (h == NULL) {
        lua_pop(L, 1);
        snprintf(err, errLen, "%s", listErr);
        return FALSE;
    }
    h->fnRef = luaL_ref(L, LUA_REGISTRYINDEX);
    h->mod = sCurrentMod;
    h->disabled = FALSE;
    sTotalHooks++;
    return TRUE;
}

bool32 ModLua_AddHook(const char *event)
{
    char err[200];
    return AddHook(event, err, sizeof(err));
}

bool32 ModLua_AnyHooks(void) { return (sLua != NULL && sTotalHooks > 0); }

u32 ModLua_EventCallCount(const char *event)
{
    LuaEvent *ev = (sLua != NULL) ? FindEvent(event) : NULL;
    return (ev != NULL) ? ev->calls : 0;
}

bool32 ModLua_HasHooks(const char *event)
{
    if (sLua == NULL || sTotalHooks == 0) {
        return FALSE;
    }
    LuaEvent *ev = FindEvent(event);
    if (ev == NULL) {
        return FALSE;
    }
    for (u32 i = 0; i < ev->hooks.count; i++) {
        int hMod = HOOK(ev, i)->mod;
        if (!HOOK(ev, i)->disabled && hMod >= 0 && hMod < sLuaModCount && LMOD(hMod).active) {
            return TRUE;
        }
    }
    return FALSE;
}

bool32 ModLua_Fire(const char *event, const char *sig, ...)
{
    lua_State *L = sLua;
    if (L == NULL || sTotalHooks == 0) {
        return FALSE;
    }
    int evIdx = FindEventIndex(event);
    if (evIdx < 0 || EVENT(evIdx)->hooks.count == 0) {
        return FALSE;
    }
    if (sig == NULL) {
        sig = "";
    }
    const char *resSig = strchr(sig, '>');
    bool32 aggregateBoolOr = (resSig != NULL && resSig[1] == 'b' && strcmp(event, "boot_save") == 0);
    bool32 anyBoolResult = FALSE;
    bool32 anyBoolOr = FALSE;
    bool32 *boolOrOut = NULL;
    int count = (int)EVENT(evIdx)->hooks.count; /* hooks added during dispatch run next time */

    for (int i = 0; i < count; i++) {
        /* a hook may add events or hooks while content loads, which moves the lists: the event and
         * the hook are found again by index after each call */
        LuaHook hook = *HOOK(EVENT(evIdx), i);
        const LuaHook *h = &hook;
        if (h->disabled || h->mod < 0 || h->mod >= sLuaModCount || !LMOD(h->mod).active) {
            continue;
        }
        int base = lua_gettop(L);
        va_list ap;
        va_start(ap, sig);
        lua_rawgeti(L, LUA_REGISTRYINDEX, h->fnRef);
        int nargs = 0;
        for (const char *s = sig; *s != '\0' && *s != '>'; s++) {
            switch (*s) {
                case 'i':
                    lua_pushinteger(L, (lua_Integer)va_arg(ap, int));
                    break;
                case 'n':
                    lua_pushnumber(L, (lua_Number)va_arg(ap, double));
                    break;
                case 'b':
                    lua_pushboolean(L, va_arg(ap, int));
                    break;
                case 's': {
                    const char *str = va_arg(ap, const char *);
                    if (str != NULL) {
                        lua_pushstring(L, str);
                    } else {
                        lua_pushnil(L);
                    }
                    break;
                }
                case 'P':
                    ModLuaApi_PushPlayer(L, va_arg(ap, void *));
                    break;
                case 'S':
                    ModSave_PushSaveHandle(L, (SaveProfile *)va_arg(ap, void *));
                    break;
                case 'R':
                    lua_rawgeti(L, LUA_REGISTRYINDEX, va_arg(ap, int));
                    break;
                case 'H': {
                    u16 *fb = va_arg(ap, u16 *);
                    int w = va_arg(ap, int);
                    int hgt = va_arg(ap, int);
                    ModLuaApi_PushHud(L, fb, w, hgt);
                    break;
                }
                default:
                    lua_pushnil(L);
                    break;
            }
            nargs++;
        }

        bool32 ok = ModLua_PCall(h->mod, nargs, (resSig != NULL) ? 1 : 0, event);
        if (!ok) {
            HOOK(EVENT(evIdx), i)->disabled = TRUE;
            ModLua_Log(h->mod, "'%s' hook disabled after error", event);
            va_end(ap);
            lua_settop(L, base);
            continue;
        }
        EVENT(evIdx)->calls++;
        if (resSig != NULL && !lua_isnil(L, -1)) {
            switch (resSig[1]) {
                case 'i': {
                    int *out = va_arg(ap, int *);
                    if (out != NULL) {
                        *out = (int)(lua_isboolean(L, -1) ? lua_toboolean(L, -1) : lua_tonumber(L, -1));
                    }
                    break;
                }
                case 'c': { /* a count a hook may veto (false -> 0), keep (true) or replace (number) */
                    int *out = va_arg(ap, int *);
                    if (out != NULL) {
                        if (!lua_isboolean(L, -1)) {
                            *out = (int)lua_tonumber(L, -1);
                        } else if (!lua_toboolean(L, -1)) {
                            *out = 0;
                        }
                    }
                    break;
                }
                case 'n': {
                    double *out = va_arg(ap, double *);
                    if (out != NULL) {
                        *out = (double)lua_tonumber(L, -1);
                    }
                    break;
                }
                case 'b': {
                    bool32 *out = va_arg(ap, bool32 *);
                    bool32 val = lua_toboolean(L, -1) ? TRUE : FALSE;
                    if (aggregateBoolOr) {
                        anyBoolResult = TRUE;
                        if (val) {
                            anyBoolOr = TRUE;
                        }
                        if (out != NULL) {
                            boolOrOut = out;
                        }
                    } else if (out != NULL) {
                        *out = val;
                    }
                    break;
                }
                case 's': {
                    char *out = va_arg(ap, char *);
                    size_t outSize = va_arg(ap, size_t);
                    const char *str = lua_tostring(L, -1);
                    if (out != NULL && outSize > 0) {
                        snprintf(out, outSize, "%s", (str != NULL) ? str : "");
                    }
                    break;
                }
                case 'V': /* the caller reads the value itself: it is left on top of the stack */
                    va_end(ap);
                    lua_settop(L, base + 1);
                    return TRUE;
                default:
                    break;
            }
            va_end(ap);
            lua_settop(L, base);
            if (aggregateBoolOr) {
                continue;
            }
            return TRUE;
        }
        va_end(ap);
        lua_settop(L, base);
    }
    if (aggregateBoolOr && anyBoolResult) {
        if (boolOrOut != NULL) {
            *boolOrOut = anyBoolOr;
        }
        return TRUE;
    }
    return FALSE;
}

static void RemoveHooksOfMod(int modIdx, bool32 fireShutdown)
{
    lua_State *L = sLua;
    if (L == NULL) {
        return;
    }
    if (fireShutdown) {
        int e = FindEventIndex("shutdown");
        int count = (e >= 0) ? (int)EVENT(e)->hooks.count : 0;
        for (int i = 0; i < count; i++) {
            LuaHook hook = *HOOK(EVENT(e), i); /* the lists may move during the call */
            if (hook.mod == modIdx && !hook.disabled) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, hook.fnRef);
                ModLua_PCall(modIdx, 0, 0, "shutdown");
            }
        }
    }
    for (int e = 0; e < sEventCount; e++) {
        LuaEvent *ev = EVENT(e);
        u32 out = 0;
        for (u32 i = 0; i < ev->hooks.count; i++) {
            if (HOOK(ev, i)->mod == modIdx) {
                luaL_unref(L, LUA_REGISTRYINDEX, HOOK(ev, i)->fnRef);
                sTotalHooks--;
            } else {
                *HOOK(ev, out++) = *HOOK(ev, i);
            }
        }
        while (ev->hooks.count > out) {
            GrowList_Pop(&ev->hooks);
        }
    }
}

/* ---------- sa3 core ---------- */

static int Sa3_On(lua_State *L)
{
    const char *event = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (sCurrentMod < 0) {
        return luaL_error(L, "sa3.on called outside of a mod");
    }
    if (strlen(event) >= EVENT_NAME_LEN) {
        return luaL_error(L, "sa3.on: event name too long");
    }
    if (ModLimits_Frozen()) {
        /* mods apply only at start (LUA_MOD_PLAN.md 0.0 rule 10): the hook lists are frozen with the
         * rest of the loaded content when the game starts */
        return luaL_error(L, "sa3.on('%s'): hooks are registered only while mods load (in the main script, before the game "
                             "starts)", event);
    }
    lua_pushvalue(L, 2);
    char err[200];
    if (!AddHook(event, err, sizeof(err))) {
        return luaL_error(L, "sa3.on('%s'): %s", event, err);
    }
    return 0;
}

static int Sa3_ModId(lua_State *L)
{
    lua_pushstring(L, ModLua_ModId(sCurrentMod));
    return 1;
}

/* ---------- VM lifecycle ---------- */

static void CopyGlobal(lua_State *L, int sandbox, const char *name)
{
    lua_getglobal(L, name);
    lua_setfield(L, sandbox, name);
}

static void CopyLibReadOnly(lua_State *L, int sandbox, const char *name)
{
    lua_getglobal(L, name);
    if (lua_istable(L, -1)) {
        ModLua_MakeReadOnly(L);
    }
    lua_setfield(L, sandbox, name);
}

bool32 ModLua_Init(void)
{
    if (sLua != NULL) {
        return TRUE;
    }
    LuaListsInit();
    sLuaMemUsed = 0;
    lua_State *L = lua_newstate(LuaAlloc, NULL);
    if (L == NULL) {
        return FALSE;
    }
    sLua = L;
    lua_atpanic(L, LuaPanic);
    ClearLuaLists();
    sTotalHooks = 0;
    sCurrentMod = -1;
    sCallDepth = 0;

    /* Only whitelisted libraries are ever opened: no io, debug or package. */
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
    luaL_requiref(L, LUA_OSLIBNAME, luaopen_os, 0);
    int osLib = lua_gettop(L);

    /* string.dump is useless without binary chunks; lock the string metatable so
     * mods cannot reach (and patch) the real string table through getmetatable(""). */
    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_pushliteral(L, "");
    if (lua_getmetatable(L, -1)) {
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    lua_newtable(L);
    int sandbox = lua_gettop(L);
    static const char *const kBase[] = { "assert", "error",    "ipairs",   "next",         "pairs",        "pcall",  "select",
                                         "tonumber", "tostring", "type",     "rawequal",     "rawget",       "rawlen", "xpcall",
                                         "setmetatable", "getmetatable", "_VERSION" };
    for (size_t i = 0; i < ARRAY_COUNT(kBase); i++) {
        CopyGlobal(L, sandbox, kBase[i]);
    }
    lua_pushcfunction(L, Sb_Print);
    lua_setfield(L, sandbox, "print");
    lua_pushcfunction(L, Sb_RawSet);
    lua_setfield(L, sandbox, "rawset");
    lua_getglobal(L, LUA_TABLIBNAME);
    lua_getfield(L, -1, "unpack");
    lua_setfield(L, sandbox, "unpack");
    lua_pop(L, 1);

    CopyLibReadOnly(L, sandbox, LUA_TABLIBNAME);
    CopyLibReadOnly(L, sandbox, LUA_STRLIBNAME);
    CopyLibReadOnly(L, sandbox, LUA_MATHLIBNAME);
    CopyLibReadOnly(L, sandbox, LUA_UTF8LIBNAME);
    CopyLibReadOnly(L, sandbox, LUA_COLIBNAME);

    /* Safe os subset */
    lua_newtable(L);
    static const char *const kOs[] = { "clock", "time", "difftime", "date" };
    for (size_t i = 0; i < ARRAY_COUNT(kOs); i++) {
        lua_getfield(L, osLib, kOs[i]);
        lua_setfield(L, -2, kOs[i]);
    }
    ModLua_MakeReadOnly(L);
    lua_setfield(L, sandbox, "os");

    /* sa3 API table */
    lua_newtable(L);
    lua_pushcfunction(L, Sa3_On);
    lua_setfield(L, -2, "on");
    lua_pushcfunction(L, Sb_Print);
    lua_setfield(L, -2, "log");
    lua_pushcfunction(L, Sa3_ModId);
    lua_setfield(L, -2, "mod_id");
    lua_pushinteger(L, SA3_LUA_API_VERSION);
    lua_setfield(L, -2, "api_version");
    ModLuaApi_Install(L);
    SealTableRecursive(L, 0);
    lua_setfield(L, sandbox, "sa3");

    lua_pushvalue(L, sandbox);
    sSandboxRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_settop(L, 0);

    /* The real os library must not stay reachable by name. */
    lua_pushnil(L);
    lua_setglobal(L, LUA_OSLIBNAME);

    return TRUE;
}

void ModLua_Shutdown(void)
{
    if (sLua == NULL) {
        return;
    }
    for (int i = sLuaModCount - 1; i >= 0; i--) {
        if (LMOD(i).active) {
            RemoveHooksOfMod(i, TRUE);
            LMOD(i).active = FALSE;
        }
    }
    ModLuaApi_Reset();
    ModLuaMoves_Reset();
    ModLuaScreens_Reset();
    ModLevels_Reset();
    ModStageFx_Reset();
    ModObjects_Reset();
    ModEnemies_Reset();
    ModBosses_Reset();
    ModWorlds_Reset();
    ModHubs_Reset();
    ModCutscenes_Reset();
    ModCampaign_Reset();
    ModEndings_Reset();
    ModSave_Reset();
    ModRulesApi_Reset();
    ModSpecialStage_Reset();
    ModHash_Reset();
    lua_close(sLua);
    sLua = NULL;
    ClearLuaLists();
    sTotalHooks = 0;
    sCurrentMod = -1;
    sAudioScope = MOD_LUA_SCOPE_NONE;
    sCallDepth = 0;
    sSandboxRef = LUA_NOREF;
    sVanillaEnvRef = LUA_NOREF;
    sVanillaLoadedRef = LUA_NOREF;
}

/* ---------- the loader: one content folder ---------- */

/* The kinds of definition files, in the order a folder's are read: a later kind may name an
 * earlier one's content (an animation its colour list, a character its animations). */
static const struct {
    const char *dir;
    const ContentKind *kind;
    const char *sa3Registry; /* when kind == NULL: register into sa3.<sa3Registry> via add/replace */
    const char *const exts[4]; /* .lua: a Lua definition file; the others: media files that are one */
} kDefinitionDirs[] = {
    { "colors", &gContentColors, NULL, { ".lua", ".pal", ".gpl", ".hex" } },
    { "looks", &gContentLooks, NULL, { ".lua" } },
    { "sprites", &gContentAnimations, NULL, { ".lua" } },
    { "cues", &gContentSounds, NULL, { ".lua", ".wav", ".ogg", ".aif" } },
    { "moves", &gContentMoves, NULL, { ".lua" } },
    { "partner_ai", &gContentPartnerAi, NULL, { ".lua" } },
    { "companions", &gContentCompanions, NULL, { ".lua" } },
    { "characters", &gContentCharacters, NULL, { ".lua" } },
    { "screens", &gContentScreens, NULL, { ".lua" } },
    { "objects", &gContentObjects, NULL, { ".lua" } },
    { "enemies", &gContentEnemies, NULL, { ".lua" } },
    { "worlds", &gContentWorlds, NULL, { ".lua" } },
    { "hubs", &gContentHubs, NULL, { ".lua" } },
    { "cutscenes", &gContentCutscenes, NULL, { ".lua" } },
    { "campaigns", &gContentCampaigns, NULL, { ".lua" } },
    { "credits", &gContentCredits, NULL, { ".lua" } },
    { "endings", &gContentEndings, NULL, { ".lua" } },
    { "special_stages", NULL, "special_stage", { ".lua" } },
    { "bonus_games", NULL, "bonus_games", { ".lua" } },
    { "mp_modes", NULL, "mp_modes", { ".lua" } },
};

typedef struct {
    char rel[512]; /* "characters/sonic.lua" */
} DefFile;

static int CmpDefFiles(const void *a, const void *b) { return strcmp(((const DefFile *)a)->rel, ((const DefFile *)b)->rel); }

static void ScanDefinitionDir(const char *root, const char *relDir, DefFile **files, int *count, int *cap, int depth)
{
    char full[1536];
    DIR *dir;
    struct dirent *ent;
    if (depth > 16) {
        return;
    }
    snprintf(full, sizeof(full), "%s/%s", root, relDir);
    dir = opendir(full);
    if (dir == NULL) {
        return;
    }
    while ((ent = readdir(dir)) != NULL) {
        char rel[512], path[1536];
        struct stat st;
        if (ent->d_name[0] == '.') {
            continue;
        }
        snprintf(rel, sizeof(rel), "%s/%s", relDir, ent->d_name);
        snprintf(path, sizeof(path), "%s/%s", root, rel);
        if (stat(path, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            ScanDefinitionDir(root, rel, files, count, cap, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            if (*count == *cap) {
                *cap = *cap ? *cap * 2 : 64;
                *files = (DefFile *)realloc(*files, sizeof(DefFile) * (size_t)*cap);
            }
            snprintf((*files)[(*count)++].rel, sizeof(DefFile), "%s", rel);
        }
    }
    closedir(dir);
}

typedef struct {
    const ContentKind *kind;
    const char *sa3Registry;
    const char *id;
    const char *file;     /* the full path */
    const char *rel;      /* the path inside the folder */
    bool32 lua;
    int env;              /* registry ref of the folder's environment */
    char err[16384];      /* a character's missing fields are one message */
    bool32 ok;
} DefLoad;

static int CmpStrPtr(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Runs one definition file (protected): a .lua file returns its table; a media file is its own
 * definition. The content is added under the id its path gives, or replaces what an earlier folder
 * has under that id. For moves/, a file returning { [id] = def, ... } with no top-level on_update
 * registers every move in the bundle under its key id (sorted for deterministic load order). */
static int LoadDefinitionFile(lua_State *L)
{
    DefLoad *d = (DefLoad *)lua_touserdata(L, 1);
    char id[256], where[700];
    const char *slash = strchr(d->rel, '/');
    const char *dot = strrchr(d->rel, '.');
    char path[512];
    snprintf(path, sizeof(path), "%.*s", (int)(dot - (slash + 1)), slash + 1);
    AssetFiles_IdFromPath(path, id, sizeof(id));
    snprintf(where, sizeof(where), "%s", d->rel);
    if (d->lua) {
        size_t size = 0;
        u8 *src = ModUtil_ReadFile(d->file, &size);
        char chunk[700];
        if (src == NULL) {
            return luaL_error(L, "%s: cannot read the file", where);
        }
        snprintf(chunk, sizeof(chunk), "@%s/%s", Content_FolderName(Content_CurrentFolder()), d->rel);
        if (luaL_loadbufferx(L, (const char *)src, size, chunk, "t") != LUA_OK) {
            free(src);
            return lua_error(L);
        }
        free(src);
        lua_rawgeti(L, LUA_REGISTRYINDEX, d->env);
        lua_setupvalue(L, -2, 1);
        lua_call(L, 0, 1);
        if (!lua_istable(L, -1)) {
            return luaL_error(L, "%s: a definition file returns a table (return { ... })", where);
        }
        if (d->kind == &gContentMoves) {
            int tblIdx = lua_gettop(L);
            bool32 singleMove = FALSE;
            static const char *const kSingleKeys[] = { "on_update", "on_enter", "on_exit", "engine" };
            for (size_t k = 0; k < ARRAY_COUNT(kSingleKeys) && !singleMove; k++) {
                lua_getfield(L, tblIdx, kSingleKeys[k]);
                singleMove = !lua_isnil(L, -1);
                lua_pop(L, 1);
            }
            if (!singleMove) {
                const char **keys = NULL;
                int keyCount = 0, keyCap = 0;
                lua_pushnil(L);
                while (lua_next(L, tblIdx) != 0) {
                    if (lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1)) {
                        free(keys);
                        lua_pop(L, 2);
                        return luaL_error(L,
                                          "%s: a move bundle maps move ids to move tables ({ [\"id\"] = { on_update = ... } })",
                                          where);
                    }
                    if (keyCount == keyCap) {
                        int newCap = keyCap ? keyCap * 2 : 16;
                        const char **grown = (const char **)realloc(keys, sizeof(const char *) * (size_t)newCap);
                        if (grown == NULL) {
                            free(keys);
                            lua_pop(L, 2);
                            return luaL_error(L, "%s: out of memory reading move bundle", where);
                        }
                        keys = grown;
                        keyCap = newCap;
                    }
                    keys[keyCount++] = lua_tostring(L, -2);
                    lua_pop(L, 1);
                }
                if (keyCount > 0) {
                    qsort(keys, (size_t)keyCount, sizeof(const char *), CmpStrPtr);
                    for (int i = 0; i < keyCount; i++) {
                        const char *moveId = keys[i];
                        lua_getfield(L, tblIdx, moveId);
                        d->ok = Content_Exists(d->kind, moveId)
                                    ? Content_Replace(L, d->kind, moveId, lua_gettop(L), d->file, d->err, sizeof(d->err))
                                    : Content_Add(L, d->kind, moveId, lua_gettop(L), d->file, d->err, sizeof(d->err));
                        lua_pop(L, 1);
                        if (!d->ok) {
                            snprintf(id, sizeof(id), "%s", moveId);
                            free(keys);
                            return luaL_error(L, "%s: %s '%s': %s", where, d->kind->what, id, d->err);
                        }
                    }
                    free(keys);
                    return 0;
                }
                free(keys);
            }
        }
    } else {
        lua_pushstring(L, d->rel); /* a media file: its path in the folder */
    }
    if (d->kind == NULL && d->sa3Registry != NULL) {
        int tblIdx = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, sSandboxRef);
        lua_getfield(L, -1, "sa3");
        lua_getfield(L, -1, d->sa3Registry);
        if (!lua_istable(L, -1) && !lua_isuserdata(L, -1)) {
            return luaL_error(L, "%s: registry sa3.%s is unavailable", where, d->sa3Registry);
        }
        int regIdx = lua_gettop(L);
        bool32 exists = FALSE;
        lua_getfield(L, regIdx, "info");
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            lua_getfield(L, regIdx, "get");
        }
        if (lua_isfunction(L, -1)) {
            lua_pushstring(L, id);
            lua_call(L, 1, 1);
            exists = !lua_isnil(L, -1);
            lua_pop(L, 1);
        } else {
            lua_pop(L, 1);
        }
        const char *verb = exists ? "replace" : "add";
        lua_getfield(L, regIdx, verb);
        if (!lua_isfunction(L, -1)) {
            return luaL_error(L, "%s: registry sa3.%s missing %s()", where, d->sa3Registry, verb);
        }
        lua_pushstring(L, id);
        lua_pushvalue(L, tblIdx);
        lua_call(L, 2, 0);
        d->ok = TRUE;
        return 0;
    }
    d->ok = Content_Exists(d->kind, id) ? Content_Replace(L, d->kind, id, lua_gettop(L), d->file, d->err, sizeof(d->err))
                                        : Content_Add(L, d->kind, id, lua_gettop(L), d->file, d->err, sizeof(d->err));
    if (!d->ok) {
        return luaL_error(L, "%s: %s '%s': %s", where, d->kind->what, id, d->err);
    }
    return 0;
}

/* Every definition file of the folder at `root`, kind by kind. Errors are reported; the folder's
 * other files still load. Returns the number of files that failed. */
static int LoadDefinitionFiles(int modIdx, const char *root, int envRef)
{
    lua_State *L = sLua;
    int failed = 0;
    for (size_t k = 0; k < ARRAY_COUNT(kDefinitionDirs); k++) {
        if (modIdx < 0 && (kDefinitionDirs[k].kind == &gContentColors || kDefinitionDirs[k].kind == &gContentAnimations)) {
            continue; /* vanilla colors/ and sprites/ are already loaded by ColorStore/SpriteStore & recorded by ModLuaContent_RecordGame */
        }
        DefFile *files = NULL;
        int count = 0, cap = 0;
        ScanDefinitionDir(root, kDefinitionDirs[k].dir, &files, &count, &cap, 0);
        qsort(files, (size_t)count, sizeof(DefFile), CmpDefFiles);
        for (int i = 0; i < count; i++) {
            DefLoad d;
            char full[1536];
            const char *ext = strrchr(files[i].rel, '.');
            bool32 known = FALSE;
            for (int e = 0; e < 4 && kDefinitionDirs[k].exts[e] != NULL && ext != NULL; e++) {
                known |= strcasecmp(ext, kDefinitionDirs[k].exts[e]) == 0;
            }
            if (!known) {
                continue; /* a picture or another file the definitions name */
            }
            if (strcasecmp(ext, ".lua") != 0) {
                size_t stemLen = (size_t)(ext - files[i].rel);
                bool32 hasLuaSibling = FALSE;
                for (int j = 0; j < count; j++) {
                    const char *otherExt = strrchr(files[j].rel, '.');
                    if (otherExt != NULL && (size_t)(otherExt - files[j].rel) == stemLen &&
                        strcasecmp(otherExt, ".lua") == 0 &&
                        strncmp(files[j].rel, files[i].rel, stemLen) == 0) {
                        hasLuaSibling = TRUE;
                        break;
                    }
                }
                if (hasLuaSibling) {
                    continue; /* the sibling .lua registers this cue with its metadata */
                }
            }
            memset(&d, 0, sizeof(d));
            snprintf(full, sizeof(full), "%s/%s", root, files[i].rel);
            d.kind = kDefinitionDirs[k].kind;
            d.sa3Registry = kDefinitionDirs[k].sa3Registry;
            d.file = full;
            d.rel = files[i].rel;
            d.lua = strcasecmp(ext, ".lua") == 0;
            d.env = envRef;
            lua_pushcfunction(L, LoadDefinitionFile);
            lua_pushlightuserdata(L, &d);
            sApplyingDepth++;
            if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
                const char *msg = lua_tostring(L, -1) ? lua_tostring(L, -1) : "error";
                if (strstr(msg, files[i].rel) != NULL) {
                    ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s", msg);
                } else {
                    ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s: %s", files[i].rel, msg);
                }
                lua_pop(L, 1);
                failed++;
            }
            sApplyingDepth--;
        }
        free(files);
    }
    return failed;
}

/* ---------- animations from pictures alone (Step 3C3 item 5) ---------- */

/* Game frames each pose of an animation made from pictures alone is shown (10 poses a second). */
#define PICTURE_ANIMATION_TIME 6

typedef struct {
    char name[256];
    long number;
} PoseFile;

static int CmpPoses(const void *a, const void *b)
{
    long x = ((const PoseFile *)a)->number, y = ((const PoseFile *)b)->number;
    return (x > y) - (x < y);
}

/* "12.png" -> 12; -1 when the name is not a number and ".png". */
static long PoseNumber(const char *name)
{
    long n = 0;
    const char *c = name;
    if (!isdigit((unsigned char)*c)) {
        return -1;
    }
    while (isdigit((unsigned char)*c)) {
        n = n * 10 + (*c++ - '0');
        if (n > 1000000) {
            return -1;
        }
    }
    return (strcasecmp(c, ".png") == 0) ? n : -1;
}

typedef struct {
    const char *id;
    const char *dir;  /* "sprites/author/hero/spin" */
    const char *file; /* the full path of the folder */
    PoseFile *poses;
    int count;
    char err[700];
    bool32 ok;
} PictureAnimLoad;

static int AddPictureAnimation(lua_State *L)
{
    PictureAnimLoad *d = (PictureAnimLoad *)lua_touserdata(L, 1);
    lua_createtable(L, 0, 2);
    lua_pushinteger(L, PICTURE_ANIMATION_TIME);
    lua_setfield(L, -2, "time");
    lua_createtable(L, d->count, 0);
    for (int i = 0; i < d->count; i++) {
        lua_createtable(L, 0, 1);
        lua_pushstring(L, d->poses[i].name);
        lua_setfield(L, -2, "picture");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "frames");
    d->ok = Content_Add(L, &gContentAnimations, d->id, lua_gettop(L), d->file, d->err, sizeof(d->err));
    return 0;
}

/*
 * The folder's sprites/ after its definition files and its main.lua: a folder of poses (1.png,
 * 2.png, ...) with no animation file beside it, whose id no animation has, is an animation that
 * plays its poses in order and goes round again, PICTURE_ANIMATION_TIME game frames each; its id is
 * its path (sprites/author/hero/spin/ -> "author.hero.spin"; a character's own animations are at
 * sprites/<character id as a path>/). A folder of poses whose id an animation has holds that
 * animation's pictures (one of the game's poses at its path changes that pose). Any other file in
 * sprites/ is reported: it cannot be read as an animation or a pose.
 */
static void LoadPictureAnimations(int modIdx, const char *root)
{
    lua_State *L = sLua;
    DefFile *files = NULL;
    int count = 0, cap = 0;
    bool8 *done;
    ScanDefinitionDir(root, "sprites", &files, &count, &cap, 0);
    qsort(files, (size_t)count, sizeof(DefFile), CmpDefFiles);
    done = (bool8 *)calloc((size_t)count + 1, sizeof(bool8));
    for (int i = 0; i < count; i++) {
        const char *rel = files[i].rel;
        const char *slash = strrchr(rel, '/');
        const char *ext = strrchr(rel, '.');
        char dir[512], beside[520], path[512], id[256];
        int dirLen, n = 0;
        bool32 defined = FALSE, bad = FALSE;
        PoseFile *poses;
        if (done[i]) {
            continue;
        }
        done[i] = TRUE;
        if (ext != NULL && strcasecmp(ext, ".lua") == 0) {
            continue;
        }
        if (modIdx < 0 && (strcmp(rel, "sprites/index.json") == 0 || strcmp(rel, "sprites/rows.json") == 0)) {
            continue; /* vanilla extractor manifests live alongside sprites/ */
        }
        if (ext == NULL || strcasecmp(ext, ".png") != 0) {
            ModLua_LogLevel(modIdx, MOD_LOG_ERROR,
                            "%s: cannot be read as an animation or a pose (sprites/ holds <animation>.lua files and the "
                            "animations' poses, <animation>/<n>.png)",
                            rel);
            continue;
        }
        dirLen = (int)(slash - rel);
        snprintf(dir, sizeof(dir), "%.*s", dirLen, rel);
        if (strcmp(dir, "sprites") == 0) {
            ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s: a pose is in its animation's folder (sprites/<animation id as a path>/<n>.png)", rel);
            continue;
        }
        /* the pictures of this folder (not of the folders inside it) */
        poses = (PoseFile *)calloc((size_t)count, sizeof(PoseFile));
        for (int k = i; k < count; k++) {
            const char *r = files[k].rel;
            if (strncmp(r, dir, (size_t)dirLen) != 0 || r[dirLen] != '/' || strchr(r + dirLen + 1, '/') != NULL) {
                continue;
            }
            const char *e = strrchr(r, '.');
            if (k != i && (e == NULL || strcasecmp(e, ".png") != 0)) {
                continue; /* reported on its own */
            }
            done[k] = TRUE;
            snprintf(poses[n].name, sizeof(poses[n].name), "%s", r + dirLen + 1);
            poses[n].number = PoseNumber(poses[n].name);
            n++;
        }
        snprintf(beside, sizeof(beside), "%s.lua", dir);
        for (int k = 0; k < count && !defined; k++) {
            defined = strcmp(files[k].rel, beside) == 0;
        }
        snprintf(path, sizeof(path), "%s", dir + strlen("sprites/"));
        AssetFiles_IdFromPath(path, id, sizeof(id));
        if (defined || Content_Exists(&gContentAnimations, id)) {
            /* the pictures of an animation (or poses of the game's at their paths) */
            free(poses);
            continue;
        }
        for (int k = 0; k < n; k++) {
            if (poses[k].number < 0) {
                ModLua_LogLevel(modIdx, MOD_LOG_ERROR,
                                "%s/%s: the animation '%s' is made from its pictures alone, so its poses are numbered (1.png, 2.png, "
                                "...); an animation file %s.lua can name others",
                                dir, poses[k].name, id, dir);
                bad = TRUE;
            }
        }
        if (n > 0 && !bad) {
            PictureAnimLoad d;
            char full[1536];
            qsort(poses, (size_t)n, sizeof(PoseFile), CmpPoses);
            memset(&d, 0, sizeof(d));
            snprintf(full, sizeof(full), "%s/%s", root, dir);
            d.id = id;
            d.dir = dir;
            d.file = full;
            d.poses = poses;
            d.count = n;
            lua_pushcfunction(L, AddPictureAnimation);
            lua_pushlightuserdata(L, &d);
            sApplyingDepth++;
            if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
                snprintf(d.err, sizeof(d.err), "%s", lua_tostring(L, -1) ? lua_tostring(L, -1) : "error");
                lua_pop(L, 1);
            }
            sApplyingDepth--;
            if (!d.ok) {
                ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "%s/: the animation '%s' from its pictures: %s", dir, id, d.err);
            }
        }
        free(poses);
    }
    free(done);
    free(files);
}

/* The folder of the game's own Lua (vanilla/), found via Platform_GetVanillaDir. */
static bool32 VanillaLuaRoot(char *out, size_t outSize)
{
    struct stat st;
    Platform_GetVanillaDir(out, outSize);
    return (out[0] != '\0' && stat(out, &st) == 0 && S_ISDIR(st.st_mode));
}

bool32 ModLua_VanillaPath(const char *rel, char *out, size_t outSize)
{
    char root[1024];
    if (!VanillaLuaRoot(root, sizeof(root))) {
        return FALSE;
    }
    snprintf(out, outSize, "%s/%s", root, rel);
    return TRUE;
}

/* Runs <root>/main.lua, if the folder has one, in the folder's environment. */
static bool32 RunMainLua(int modIdx, const char *modName, const char *root, int envRef)
{
    lua_State *L = sLua;
    char full[1536], chunkName[640];
    size_t srcSize = 0;
    u8 *src;
    bool32 ok;
    int prevMod = sCurrentMod;
    snprintf(full, sizeof(full), "%s/main.lua", root);
    src = ModUtil_ReadFile(full, &srcSize);
    if (src == NULL) {
        return TRUE;
    }
    snprintf(chunkName, sizeof(chunkName), "@%s/main.lua", modName);
    if (luaL_loadbufferx(L, (const char *)src, srcSize, chunkName, "t") != LUA_OK) {
        free(src);
        ModLua_LogLevel(modIdx, MOD_LOG_ERROR, "load error: %s", lua_tostring(L, -1));
        lua_pop(L, 1);
        return FALSE;
    }
    free(src);
    sCurrentMod = modIdx;
    lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
    lua_setupvalue(L, -2, 1);
    sApplyingDepth++;
    ok = ModLua_PCall(modIdx, 0, 0, "main.lua error");
    sApplyingDepth--;
    sCurrentMod = prevMod;
    return ok;
}

static bool32 RunVanillaScript(const char *root, const char *relPath, int envRef)
{
    lua_State *L = sLua;
    char path[1536];
    u8 *src;
    size_t size;
    char chunk[280];
    int status;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/%s", root, relPath);
    src = ModUtil_ReadFile(path, &size);
    if (src == NULL) {
        return TRUE; /* optional script not present */
    }
    snprintf(chunk, sizeof(chunk), "@vanilla/%s", relPath);
    status = luaL_loadbufferx(L, (const char *)src, size, chunk, "t");
    free(src);
    if (status != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        fprintf(stderr, "[MOD] vanilla/%s: %s\n", relPath, msg ? msg : "syntax error");
        ModConsole_Add(MOD_LOG_ERROR, "vanilla", msg ? msg : "syntax error");
        lua_pop(L, 1);
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
    lua_setupvalue(L, -2, 1);
    sApplyingDepth++;
    ok = ModLua_PCall(-1, 0, 0, relPath);
    sApplyingDepth--;
    return ok;
}

bool32 ModLua_LoadVanilla(void)
{
    lua_State *L = sLua;
    char root[1536];
    int failed;
    if (L == NULL) {
        return FALSE;
    }
    if (!VanillaLuaRoot(root, sizeof(root))) {
        fprintf(stderr, "[MOD] the game's Lua (data/lua) was not found\n");
        return FALSE;
    }
    /* Vanilla environment with sandboxed require() rooted at data/lua/. */
    if (sVanillaEnvRef == LUA_NOREF) {
        lua_newtable(L);
        int env = lua_gettop(L);
        lua_pushvalue(L, env);
        lua_setfield(L, env, "_G");
        lua_pushinteger(L, -1);
        lua_pushcclosure(L, Sb_Require, 1);
        lua_setfield(L, env, "require");
        lua_pushvalue(L, env);
        lua_pushcclosure(L, Sb_Load, 1);
        lua_setfield(L, env, "load");
        lua_newtable(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, sSandboxRef);
        lua_setfield(L, -2, "__index");
        lua_setmetatable(L, env);
        sVanillaEnvRef = luaL_ref(L, LUA_REGISTRYINDEX);
        lua_newtable(L);
        sVanillaLoadedRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    sCurrentMod = -1;
    failed = 0;
    if (!ModSave_LoadRuntime(L, root, sVanillaEnvRef)) {
        failed++;
    }
    failed += LoadDefinitionFiles(-1, root, sVanillaEnvRef);
    if (!RunVanillaScript(root, "stage_fx/init.lua", sVanillaEnvRef)) {
        failed++;
    }
    if (!RunVanillaScript(root, "camera.lua", sVanillaEnvRef)) {
        failed++;
    }
    {
        static const char *const kVanillaBosses[] = {
            "bosses/eggman_escape.lua",
            "bosses/gemerl.lua",
            "bosses/boss_1.lua",
            "bosses/boss_2.lua",
            "bosses/boss_3.lua",
            "bosses/boss_4.lua",
            "bosses/boss_5.lua",
            "bosses/boss_6.lua",
            "bosses/boss_7.lua",
            "bosses/boss_final.lua",
            "bosses/boss_extra.lua",
        };
        for (size_t i = 0; i < ARRAY_COUNT(kVanillaBosses); i++) {
            if (!RunVanillaScript(root, kVanillaBosses[i], sVanillaEnvRef)) {
                failed++;
            }
        }
    }
    if (!RunMainLua(-1, "vanilla", root, sVanillaEnvRef)) {
        failed++;
    }
    lua_settop(L, 0);
    return failed == 0;
}

int ModLua_LoadFolder(const char *modId, const char *rootDir)
{
    lua_State *L = sLua;
    int modIdx, failed, prevMod;
    if (L == NULL || modId == NULL || rootDir == NULL) {
        return -1;
    }
    char err[200];
    LuaMod *m = (LuaMod *)GrowList_Add(&sLuaMods, err, sizeof(err));
    if (m == NULL) {
        char msg[1400];
        snprintf(msg, sizeof(msg), "%s: the mod is left out: %s", rootDir, err);
        fprintf(stderr, "[MOD] %s: %s\n", modId, msg);
        ModConsole_Add(MOD_LOG_ERROR, modId, msg);
        return -1;
    }
    modIdx = sLuaModCount - 1;
    snprintf(m->id, sizeof(m->id), "%s", modId);
    snprintf(m->rootDir, sizeof(m->rootDir), "%s", rootDir);
    m->active = TRUE;
    NameIndex_Put(&sLuaModIndex, m->id, (u32)modIdx, LuaModIdOf, NULL);

    /* Per-mod environment: writes stay local, reads fall back to the shared sandbox. */
    lua_newtable(L);
    int env = lua_gettop(L);
    lua_pushvalue(L, env);
    lua_setfield(L, env, "_G");
    lua_pushinteger(L, modIdx);
    lua_pushcclosure(L, Sb_Require, 1);
    lua_setfield(L, env, "require");
    lua_pushvalue(L, env);
    lua_pushcclosure(L, Sb_Load, 1);
    lua_setfield(L, env, "load");
    lua_newtable(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, sSandboxRef);
    lua_setfield(L, -2, "__index");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, env);
    lua_pushvalue(L, env);
    m->envRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_newtable(L);
    m->loadedRef = luaL_ref(L, LUA_REGISTRYINDEX);
    m = NULL; /* the list may grow while the folder loads (a dependency's folder): LMOD(modIdx) from here */
    lua_settop(L, env - 1);

    prevMod = sCurrentMod;
    sCurrentMod = modIdx;
    /* a definition file that is refused is an error in the console and leaves out only what it
     * defines (what was there before it stays); the folder stays on. Its main.lua failing turns
     * the folder off. */
    (void)LoadDefinitionFiles(modIdx, rootDir, LMOD(modIdx).envRef);
    sCurrentMod = prevMod;
    failed = RunMainLua(modIdx, modId, rootDir, LMOD(modIdx).envRef) ? 0 : 1;
    if (failed == 0) {
        /* folders of poses that no animation has yet: animations from their pictures alone */
        sCurrentMod = modIdx;
        LoadPictureAnimations(modIdx, rootDir);
        sCurrentMod = prevMod;
    }
    lua_settop(L, env - 1);

    if (failed > 0) {
        RemoveHooksOfMod(modIdx, FALSE);
        LMOD(modIdx).active = FALSE;
        return -1;
    }
    return modIdx;
}
