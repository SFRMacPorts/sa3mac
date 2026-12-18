#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_H

/*
 * Embedded, sandboxed Lua 5.4 mod runtime.
 *
 * One VM for the whole game; every mod runs inside its own _ENV whose
 * metatable falls back to a shared read-only sandbox table. All calls into
 * mod code go through ModLua_PCall (traceback + instruction watchdog), so a
 * broken mod logs "[MOD:<id>]" and loses only its failing hook.
 *
 * This header pulls in lua.h and is meant for the mod_* runtime modules only.
 * Engine code should use the plain-C dispatchers in mod_loader.h.
 */

#include <stddef.h>

#include "lua.h"
#include "lauxlib.h"

#include "gba/types.h"

#define SA3_LUA_API_VERSION      2
#define MOD_LUA_INSTRUCTION_CAP  2000000
#define MOD_LUA_MEMORY_CAP_BYTES ((size_t)512 * 1024 * 1024)

/* ---- VM lifecycle ---- */
bool32 ModLua_Init(void);
void ModLua_Shutdown(void);
lua_State *ModLua_State(void);

/* ---- Mods ---- */
/*
 * The loader (Section 0.0 rule 13, Step L1). A content folder's definition files - colors/, looks/,
 * sprites/, cues/, moves/, characters/, in that order - are each added under the id their path
 * gives, or replace what an earlier folder has under that id; then the folder's main.lua runs.
 * ModLua_LoadVanilla loads the game's own folder (data/lua/; the game's files are read by their
 * stores), first, before every mod. ModLua_LoadFolder loads a mod's folder in a fresh environment
 * and returns its Lua mod index, or -1 when a file failed (each failure is in the console).
 */
bool32 ModLua_LoadVanilla(void);
int ModLua_LoadFolder(const char *modId, const char *rootDir);
/* The path of a file of the game's own folder (data/lua/<rel>); FALSE when the folder is not found. */
bool32 ModLua_VanillaPath(const char *rel, char *out, size_t outSize);
int ModLua_CurrentMod(void);
/* TRUE while a mod's entry script runs: the mods are being applied at start (Reset Game). */
bool32 ModLua_IsApplying(void);
const char *ModLua_CurrentModRoot(void);
const char *ModLua_ModId(int modIdx);
const char *ModLua_ModRoot(int modIdx);
/* Resolves a mod-relative path (rejecting escapes) to a real file path. */
bool32 ModLua_ResolveModPath(int modIdx, const char *relPath, char *outBuf, size_t outSize);
bool32 ModLua_IsSafeRelPath(const char *relPath);

/* ---- Calls ---- */
/* Stack on entry: fn, arg1..argN. On success leaves nresults values and returns TRUE.
 * On failure logs "[MOD:<id>] <what>: <traceback>", leaves nothing and returns FALSE. */
bool32 ModLua_PCall(int modIdx, int nargs, int nresults, const char *what);
/* Resumes a coroutine under the same watchdog. Returns LUA_OK / LUA_YIELD / error code
 * (error is logged and popped). *outResults receives the number of values on co's stack. */
int ModLua_Resume(int modIdx, lua_State *co, int nargs, int *outResults, const char *what);
void ModLua_Log(int modIdx, const char *fmt, ...);
/* level: MOD_LOG_* from mod_events.h; ModLua_Log is MOD_LOG_INFO. */
void ModLua_LogLevel(int modIdx, int level, const char *fmt, ...);
/* Per-mod diagnostics since the VM started. */
typedef struct {
    u32 calls; /* protected calls into the mod (hooks, timers, callbacks) */
    u32 errors; /* of those, how many failed */
    u64 nanos; /* wall time spent inside them */
    u64 lastFrameNanos; /* time spent during the previous game frame */
} ModLuaStats;
bool32 ModLua_GetStats(int modIdx, ModLuaStats *out);
void ModLua_EndFrameStats(void);
int ModLua_ModCount(void);
bool32 ModLua_IsModActive(int modIdx);
int ModLua_FindMod(const char *modId);

/* ---- Events (sa3.on) ---- */
/*
 * sig: argument types, optionally followed by '>' and one result type.
 *   i = int, n = double, b = bool, s = const char *, P = PlayerActor * (proxy),
 *   R = registry ref (int), H = HUD context (u16 *fb, int w, int h -> 3 varargs),
 *   S = SaveProfile * (proxy, valid only during the hook)
 * Result types: i (int *), n (double *), b (bool32 *), s (char *buf, size_t n),
 *   c (int *count: false -> 0, true -> unchanged, number -> replaced),
 *   V (no argument: the value is left on top of the Lua stack for the caller to read and pop).
 * With a result, dispatch stops at the first hook returning non-nil and
 * the function returns TRUE.
 */
bool32 ModLua_Fire(const char *event, const char *sig, ...);
bool32 ModLua_HasHooks(const char *event);
bool32 ModLua_AnyHooks(void);
/* Number of hook invocations of an event that completed without error since the VM started. */
u32 ModLua_EventCallCount(const char *event);
/* Adds the function at the stack top as a hook of the current mod (pops it). Works only while mods
 * load: the event and hook lists grow with what loads (up to 65,535 each) and are frozen when the
 * game starts (sa3.on after that is an error). */
bool32 ModLua_AddHook(const char *event);

/* ---- Audio handlers ----
 * Handlers of the audio events ("audio_play", "audio_stop", "music_change", "audio_loop") and the
 * `when` function of sa3.audio.replace run because a sound started or ended, which also happens
 * while the game is paused or the overlay menu is open. They must not be able to change the
 * simulation, so while one runs (and whatever it calls, other mods' exported functions included)
 * every sa3 function that writes game state raises a Lua error: player, camera, stage and save
 * writes, sprites and characters, player states, input capture and injection, video and asset
 * overrides, and the timers and coroutines that would run such a write later. Each of those
 * functions starts with ModLua_DenyInAudioScope. The error is an ordinary handler error: that
 * hook is disabled, nothing else. Reading is always allowed. */
enum { MOD_LUA_SCOPE_NONE, MOD_LUA_SCOPE_AUDIO_EVENT };
int ModLua_EnterAudioScope(int scope); /* returns what to hand to ModLua_LeaveAudioScope */
void ModLua_LeaveAudioScope(int before);
int ModLua_AudioScope(void);
void ModLua_DenyInAudioScope(lua_State *L, const char *what);

/* ---- Sandbox helpers for API modules ---- */
/* Wraps the table at the top of the stack in a read-only proxy (replaces it). */
void ModLua_MakeReadOnly(lua_State *L);
/* Called once per VM while the plain `sa3` table is on the stack top, before it is sealed. */
void ModLuaApi_Install(lua_State *L);
/* Called on VM teardown / mod reload so API modules can drop runtime state. */
void ModLuaApi_Reset(void);
/* Pushes a Player proxy (or nil for NULL). */
void ModLuaApi_PushPlayer(lua_State *L, void *player);
void ModLuaApi_PushHud(lua_State *L, u16 *fb, int w, int h);
/* Invalidate hook-scoped hud proxies once dispatch is over. */
void ModLuaApi_EndHudScope(void);
/* Writes a mod's sa3.storage data to disk if it changed. */
/* Converts a Lua value to JSON (caller frees); functions / userdata become null. */
struct JsonValue *ModLuaApi_ToJson(lua_State *L, int idx);
void ModLuaApi_PushJson(lua_State *L, const struct JsonValue *v);

/* Content registries (mod_lua_content.c): sa3.sprites, sa3.characters. */
/* Events, timers, mod-to-mod and diagnostics (mod_lua_events.c). */
void ModLuaEvents_Install(lua_State *L);
void ModLuaEvents_Reset(void);
/* UI drawing beyond the basic hud calls (mod_lua_ui.c). */
void ModLuaUi_Install(lua_State *L);
void ModLuaUi_Reset(void);
void ModLuaUi_BeginCanvas(u16 *fb, int w, int h);
bool32 ModLuaUi_HudGet(lua_State *L, const char *k);
/* Core_PollInput(): returns the keys the game should see (none while a mod has captured input). */
u16 ModInput_Process(u16 keys);
bool32 ModInput_IsCaptured(void);

void ModLuaContent_Install(lua_State *L);
void ModLuaContent_Reset(void);
/* Records the game's animations and colour lists, read by their stores, as the vanilla folder's. */
void ModLuaContent_RecordGame(void);
/* Once every content folder has loaded: each character's animations, effects, ui pictures, colour
 * lists and looks, found by the ids its definition names (Step 3C3). */
void ModLuaContent_ResolveCharacters(void);

#endif // GUARD_PLATFORM_SHARED_MOD_LUA_H
