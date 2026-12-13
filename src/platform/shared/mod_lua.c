#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "global.h"
#include <SDL.h>
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_player_states.h"

#include "lualib.h"

/*
 * Sandboxed Lua 5.4 runtime shared by every mod.
 * See mod_lua.h for the contract.
 */

#define WATCHDOG_STEP       10000
#define MAX_LUA_EVENTS      128
#define MAX_HOOKS_PER_EVENT 64
#define EVENT_NAME_LEN      48

typedef struct {
    char id[128];
    char rootDir[1024];
    int envRef;
    int loadedRef;
    bool8 active;
} LuaMod;

typedef struct {
    int fnRef;
    int mod;
    bool8 disabled;
} LuaHook;

typedef struct {
    char name[EVENT_NAME_LEN];
    LuaHook hooks[MAX_HOOKS_PER_EVENT];
    int count;
    u32 calls; /* hook invocations that returned without error */
} LuaEvent;

static lua_State *sLua = NULL;
static LuaMod sLuaMods[MOD_LUA_MAX_MODS];
static int sLuaModCount = 0;
static LuaEvent *sEvents = NULL;
static int sEventCount = 0;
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
        luaL_error(L, "%s cannot be used from %s: sound handlers may not change the game", what,
                   (sAudioScope == MOD_LUA_SCOPE_AUDIO_CONDITION) ? "the `when` function of sa3.audio.replace" : "an audio event handler");
    }
}
const char *ModLua_CurrentModRoot(void) { return ModLua_ModRoot(sCurrentMod); }

const char *ModLua_ModId(int modIdx)
{
    if (modIdx < 0 || modIdx >= sLuaModCount) {
        return "mod";
    }
    return sLuaMods[modIdx].id;
}

const char *ModLua_ModRoot(int modIdx)
{
    if (modIdx < 0 || modIdx >= sLuaModCount) {
        return "";
    }
    return sLuaMods[modIdx].rootDir;
}

static void LogV(int modIdx, int level, const char *fmt, va_list args)
{
    static const char *const kTags[] = { "debug: ", "", "warning: ", "error: " };
    char text[1024];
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

static ModLuaStats sStats[MOD_LUA_MAX_MODS];
static u64 sFrameNanos[MOD_LUA_MAX_MODS];

static void AccountCall(int modIdx, u64 startNanos, bool32 failed)
{
    if (modIdx >= 0 && modIdx < MOD_LUA_MAX_MODS && sCallDepth == 0) {
        u64 spent = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - startNanos;
        sStats[modIdx].calls++;
        sStats[modIdx].nanos += spent;
        sFrameNanos[modIdx] += spent;
        if (failed) {
            sStats[modIdx].errors++;
        }
    }
}

bool32 ModLua_GetStats(int modIdx, ModLuaStats *out)
{
    if (modIdx < 0 || modIdx >= sLuaModCount || out == NULL) {
        return FALSE;
    }
    *out = sStats[modIdx];
    return TRUE;
}

void ModLua_EndFrameStats(void)
{
    for (int i = 0; i < MOD_LUA_MAX_MODS; i++) {
        sStats[i].lastFrameNanos = sFrameNanos[i];
        sFrameNanos[i] = 0;
    }
}

int ModLua_ModCount(void) { return sLuaModCount; }

bool32 ModLua_IsModActive(int modIdx) { return modIdx >= 0 && modIdx < sLuaModCount && sLuaMods[modIdx].active; }

int ModLua_FindMod(const char *modId)
{
    for (int i = 0; modId != NULL && i < sLuaModCount; i++) {
        if (sLuaMods[i].active && strcmp(sLuaMods[i].id, modId) == 0) {
            return i;
        }
    }
    return -1;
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
    int n = snprintf(outBuf, outSize, "%s/%s", sLuaMods[modIdx].rootDir, relPath);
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

static int Sb_Require(lua_State *L)
{
    int mod = (int)lua_tointeger(L, lua_upvalueindex(1));
    size_t nameLen = 0;
    const char *name = luaL_checklstring(L, 1, &nameLen);
    if (mod < 0 || mod >= sLuaModCount) {
        return luaL_error(L, "require: no owning mod");
    }
    LuaMod *m = &sLuaMods[mod];

    lua_rawgeti(L, LUA_REGISTRYINDEX, m->loadedRef);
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
    if (!ModLua_IsSafeRelPath(rel)) {
        return luaL_error(L, "require: module '%s' escapes the mod directory", name);
    }

    static const char *const kSuffixes[2] = { ".lua", "/init.lua" };
    u8 *src = NULL;
    size_t srcSize = 0;
    char relFile[440];
    for (int s = 0; s < 2 && src == NULL; s++) {
        char full[1536];
        snprintf(relFile, sizeof(relFile), "%s%s", rel, kSuffixes[s]);
        snprintf(full, sizeof(full), "%s/%s", m->rootDir, relFile);
        src = ModUtil_ReadFile(full, &srcSize);
    }
    if (src == NULL) {
        return luaL_error(L, "module '%s' not found in mod '%s'", name, m->id);
    }

    char chunkName[640];
    snprintf(chunkName, sizeof(chunkName), "@%s/%s", m->id, relFile);
    int status = luaL_loadbufferx(L, (const char *)src, srcSize, chunkName, "t");
    free(src);
    if (status != LUA_OK) {
        return lua_error(L);
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, m->envRef);
    lua_setupvalue(L, -2, 1);
    lua_pushstring(L, name);
    lua_call(L, 1, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, loaded, name);
    return 1;
}

/* ---------- Events ---------- */

static LuaEvent *FindEvent(const char *name, bool32 create)
{
    for (int i = 0; i < sEventCount; i++) {
        if (strcmp(sEvents[i].name, name) == 0) {
            return &sEvents[i];
        }
    }
    if (!create || sEventCount >= MAX_LUA_EVENTS || strlen(name) >= EVENT_NAME_LEN) {
        return NULL;
    }
    LuaEvent *ev = &sEvents[sEventCount++];
    memset(ev, 0, sizeof(*ev));
    snprintf(ev->name, sizeof(ev->name), "%s", name);
    return ev;
}

bool32 ModLua_AddHook(const char *event)
{
    lua_State *L = sLua;
    if (L == NULL || sCurrentMod < 0 || !lua_isfunction(L, -1)) {
        if (L != NULL) {
            lua_pop(L, 1);
        }
        return FALSE;
    }
    LuaEvent *ev = FindEvent(event, TRUE);
    if (ev == NULL || ev->count >= MAX_HOOKS_PER_EVENT) {
        lua_pop(L, 1);
        return FALSE;
    }
    LuaHook *h = &ev->hooks[ev->count++];
    h->fnRef = luaL_ref(L, LUA_REGISTRYINDEX);
    h->mod = sCurrentMod;
    h->disabled = FALSE;
    sTotalHooks++;
    return TRUE;
}

bool32 ModLua_AnyHooks(void) { return (sLua != NULL && sTotalHooks > 0); }

u32 ModLua_EventCallCount(const char *event)
{
    LuaEvent *ev = (sLua != NULL) ? FindEvent(event, FALSE) : NULL;
    return (ev != NULL) ? ev->calls : 0;
}

bool32 ModLua_HasHooks(const char *event)
{
    if (sLua == NULL || sTotalHooks == 0) {
        return FALSE;
    }
    LuaEvent *ev = FindEvent(event, FALSE);
    if (ev == NULL) {
        return FALSE;
    }
    for (int i = 0; i < ev->count; i++) {
        if (!ev->hooks[i].disabled && sLuaMods[ev->hooks[i].mod].active) {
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
    LuaEvent *ev = FindEvent(event, FALSE);
    if (ev == NULL || ev->count == 0) {
        return FALSE;
    }
    if (sig == NULL) {
        sig = "";
    }
    const char *resSig = strchr(sig, '>');
    int count = ev->count; /* hooks added during dispatch run next time */

    for (int i = 0; i < count; i++) {
        LuaHook *h = &ev->hooks[i];
        if (h->disabled || !sLuaMods[h->mod].active) {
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
                    ModLuaApi_PushSave(L, va_arg(ap, void *));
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
            h->disabled = TRUE;
            ModLua_Log(h->mod, "'%s' hook disabled after error", event);
            va_end(ap);
            lua_settop(L, base);
            continue;
        }
        ev->calls++;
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
                    if (out != NULL) {
                        *out = lua_toboolean(L, -1) ? TRUE : FALSE;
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
            return TRUE;
        }
        va_end(ap);
        lua_settop(L, base);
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
        LuaEvent *ev = FindEvent("shutdown", FALSE);
        if (ev != NULL) {
            for (int i = 0; i < ev->count; i++) {
                if (ev->hooks[i].mod == modIdx && !ev->hooks[i].disabled) {
                    lua_rawgeti(L, LUA_REGISTRYINDEX, ev->hooks[i].fnRef);
                    ModLua_PCall(modIdx, 0, 0, "shutdown");
                }
            }
        }
    }
    for (int e = 0; e < sEventCount; e++) {
        LuaEvent *ev = &sEvents[e];
        int out = 0;
        for (int i = 0; i < ev->count; i++) {
            if (ev->hooks[i].mod == modIdx) {
                luaL_unref(L, LUA_REGISTRYINDEX, ev->hooks[i].fnRef);
                sTotalHooks--;
            } else {
                ev->hooks[out++] = ev->hooks[i];
            }
        }
        ev->count = out;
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
    lua_pushvalue(L, 2);
    if (!ModLua_AddHook(event)) {
        return luaL_error(L, "sa3.on: too many hooks for event '%s'", event);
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
    if (sEvents == NULL) {
        sEvents = (LuaEvent *)calloc(MAX_LUA_EVENTS, sizeof(LuaEvent));
        if (sEvents == NULL) {
            return FALSE;
        }
    }
    sLuaMemUsed = 0;
    lua_State *L = lua_newstate(LuaAlloc, NULL);
    if (L == NULL) {
        return FALSE;
    }
    sLua = L;
    lua_atpanic(L, LuaPanic);
    sLuaModCount = 0;
    sEventCount = 0;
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

    static const char *const kBuiltinCharScripts[] = {
        "data/lua/characters/sonic.lua",
        "data/lua/characters/cream.lua",
        "data/lua/characters/tails.lua",
        "data/lua/characters/knuckles.lua",
        "data/lua/characters/amy.lua",
    };
    for (size_t i = 0; i < ARRAY_COUNT(kBuiltinCharScripts); i++) {
        const char *rel = kBuiltinCharScripts[i];
        size_t srcSize = 0;
        u8 *src = ModUtil_ReadFile(rel, &srcSize);
        if (src == NULL) {
            char *basePath = SDL_GetBasePath();
            if (basePath != NULL) {
                char alt[1536];
                snprintf(alt, sizeof(alt), "%s%s", basePath, rel);
                src = ModUtil_ReadFile(alt, &srcSize);
                if (src == NULL) {
                    snprintf(alt, sizeof(alt), "%s../../../%s", basePath, rel);
                    src = ModUtil_ReadFile(alt, &srcSize);
                }
                SDL_free(basePath);
            }
        }
        if (src == NULL) {
            fprintf(stderr, "[MOD] Built-in script '%s' not found\n", rel);
            continue;
        }
        char chunkName[256];
        snprintf(chunkName, sizeof(chunkName), "@%s", rel);
        int status = luaL_loadbufferx(L, (const char *)src, srcSize, chunkName, "t");
        free(src);
        if (status != LUA_OK) {
            fprintf(stderr, "[MOD] Built-in '%s' load error: %s\n", rel, lua_tostring(L, -1));
            lua_settop(L, 0);
            continue;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, sSandboxRef);
        lua_setupvalue(L, -2, 1);
        if (!ModLua_PCall(-1, 0, 0, rel)) {
            fprintf(stderr, "[MOD] Built-in '%s' runtime error\n", rel);
        }
        lua_settop(L, 0);
    }
    return TRUE;
}

void ModLua_Shutdown(void)
{
    if (sLua == NULL) {
        return;
    }
    for (int i = sLuaModCount - 1; i >= 0; i--) {
        if (sLuaMods[i].active) {
            RemoveHooksOfMod(i, TRUE);
            sLuaMods[i].active = FALSE;
        }
    }
    ModLuaApi_Reset();
    lua_close(sLua);
    sLua = NULL;
    sLuaModCount = 0;
    sEventCount = 0;
    sTotalHooks = 0;
    sCurrentMod = -1;
    sAudioScope = MOD_LUA_SCOPE_NONE;
    sCallDepth = 0;
    sSandboxRef = LUA_NOREF;
}

int ModLua_LoadMod(const char *modId, const char *rootDir, const char *entryRel)
{
    lua_State *L = sLua;
    if (L == NULL || modId == NULL || rootDir == NULL || entryRel == NULL) {
        return -1;
    }
    if (sLuaModCount >= MOD_LUA_MAX_MODS) {
        fprintf(stderr, "[MOD] Too many Lua mods; skipping '%s'\n", modId);
        return -1;
    }
    if (!ModLua_IsSafeRelPath(entryRel)) {
        fprintf(stderr, "[MOD:%s] entry '%s' escapes the mod directory\n", modId, entryRel);
        return -1;
    }

    char full[1536];
    snprintf(full, sizeof(full), "%s/%s", rootDir, entryRel);
    size_t srcSize = 0;
    u8 *src = ModUtil_ReadFile(full, &srcSize);
    if (src == NULL) {
        fprintf(stderr, "[MOD:%s] entry script '%s' not found\n", modId, entryRel);
        return -1;
    }

    int modIdx = sLuaModCount++;
    LuaMod *m = &sLuaMods[modIdx];
    memset(m, 0, sizeof(*m));
    snprintf(m->id, sizeof(m->id), "%s", modId);
    snprintf(m->rootDir, sizeof(m->rootDir), "%s", rootDir);
    m->active = TRUE;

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

    char chunkName[640];
    snprintf(chunkName, sizeof(chunkName), "@%s/%s", modId, entryRel);
    int status = luaL_loadbufferx(L, (const char *)src, srcSize, chunkName, "t");
    free(src);
    bool32 ok = FALSE;
    if (status != LUA_OK) {
        ModLua_Log(modIdx, "load error: %s", lua_tostring(L, -1));
    } else {
        int prevMod = sCurrentMod;
        sCurrentMod = modIdx;
        lua_pushvalue(L, env);
        lua_setupvalue(L, -2, 1);
        sApplyingDepth++;
        ok = ModLua_PCall(modIdx, 0, 0, "entry script error");
        sApplyingDepth--;
        sCurrentMod = prevMod;
        ModAudio_ReportReserved(modIdx, modId); /* sound fields naming a cue the script never registered */
    }
    lua_settop(L, env - 1);

    if (!ok) {
        RemoveHooksOfMod(modIdx, FALSE);
        m->active = FALSE;
        return -1;
    }
    return modIdx;
}
