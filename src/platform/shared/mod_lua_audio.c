#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "global.h"
#include "lib/m4a/m4a.h"
#include "lauxlib.h"
#include "lua.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua_audio.h"

/* sa3.audio: the Lua face of the cue registry (mod_audio.c). AUDIO_PLAN.md Section 3.3. */

/* The `when` function of a replacement only answers a question: it may not start, stop,
 * register or replace sounds (and, like every audio handler, not change the game: mod_lua.h). */
static void DenyInCondition(lua_State *L, const char *what)
{
    if (ModLua_AudioScope() == MOD_LUA_SCOPE_AUDIO_CONDITION) {
        luaL_error(L, "%s cannot be used from the `when` function of sa3.audio.replace", what);
    }
}

int ModLuaAudio_CheckCue(lua_State *L, int idx, const char *what)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *name = lua_tostring(L, idx);
        int cue = ModAudio_FindCue(name);
        if (cue == MOD_AUDIO_NO_CUE) {
            return luaL_error(L, "%s: '%s' is not a sound cue", what, name);
        }
        return cue;
    }
    if (lua_type(L, idx) == LUA_TNUMBER) {
        lua_Number n = lua_tonumber(L, idx);
        if (!(n >= 0 && n < (lua_Number)ModAudio_CueCount()) || n != (lua_Number)(int)n || !ModAudio_GetCueInfo((int)n, NULL)) {
            return luaL_error(L, "%s: %f is not a sound cue (cue numbers are 0 to %d)", what, (double)n, ModAudio_CueCount() - 1);
        }
        return (int)n;
    }
    return luaL_error(L, "%s: a sound cue is a name or a number, got %s", what, luaL_typename(L, idx));
}

s32 ModLuaAudio_SoundValue(lua_State *L, int idx, const char *what)
{
    idx = lua_absindex(L, idx);
    if (lua_isnil(L, idx)) {
        return MOD_SOUND_ABSENT;
    }
    if (lua_isboolean(L, idx)) {
        if (lua_toboolean(L, idx)) {
            luaL_error(L, "%s: a sound cue is a name or a number; false means no sound", what);
        }
        return 0;
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        /* a name that is not a cue yet is reserved: the mod may register it later */
        int cue = ModAudio_ReserveCue(lua_tostring(L, idx), ModLua_CurrentMod(), what);
        if (cue == MOD_AUDIO_NO_CUE) {
            luaL_error(L, "%s: '%s' cannot be the name of a sound cue", what, lua_tostring(L, idx));
        }
        return cue;
    }
    return ModLuaAudio_CheckCue(L, idx, what);
}

void ModLuaAudio_SoundField(lua_State *L, int tblIdx, const char *where, const char *field, s32 *slot)
{
    if (tblIdx == 0) {
        return;
    }
    char what[96];
    snprintf(what, sizeof(what), "%s.%s", where, field);
    lua_getfield(L, tblIdx, field);
    s32 v = ModLuaAudio_SoundValue(L, -1, what);
    lua_pop(L, 1);
    if (v != MOD_SOUND_ABSENT) {
        *slot = v;
    }
}

void ModLuaAudio_ReadSoundTable(lua_State *L, int idx, const char *where, ModSoundTable *t, ModLuaSoundOtherFn other, void *ud)
{
    idx = lua_absindex(L, idx);
    if (lua_isnil(L, idx)) {
        return;
    }
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: must be a table of sound entries", where);
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) {
            luaL_error(L, "%s: keys are event names", where);
        }
        const char *name = lua_tostring(L, -2);
        char what[160];
        snprintf(what, sizeof(what), "%s.%s", where, name);
        int ev = ModAudio_FindPlayerEvent(name);
        if (ev == MOD_SND_ANIM_STEP) {
            if (!lua_istable(L, -1)) {
                luaL_error(L, "%s: must be a table { [cue the step plays] = cue or false }", what);
            }
            int animIdx = lua_gettop(L);
            lua_pushnil(L);
            while (lua_next(L, animIdx) != 0) {
                char keyWhat[192];
                snprintf(keyWhat, sizeof(keyWhat), "%s key", what);
                s32 from = ModLuaAudio_SoundValue(L, -2, keyWhat);
                if (from <= 0) {
                    luaL_error(L, "%s: a key is the cue the animation step plays", what);
                }
                s32 to = ModLuaAudio_SoundValue(L, -1, what);
                if (to != MOD_SOUND_ABSENT && !ModSoundTable_SetAnim(t, (u16)from, to)) {
                    luaL_error(L, "%s: at most %d entries", what, MOD_SOUND_ANIM_MAX);
                }
                lua_pop(L, 1);
            }
        } else if (ev >= 0) {
            s32 v = ModLuaAudio_SoundValue(L, -1, what);
            if (v != MOD_SOUND_ABSENT) {
                t->cue[ev] = v;
            }
        } else {
            s32 v = ModLuaAudio_SoundValue(L, -1, what);
            if (other == NULL || !other(L, name, v, ud)) {
                char known[1024];
                size_t n = 0;
                known[0] = '\0';
                for (int i = 0; i < MOD_SND_COUNT && n < sizeof(known); i++) {
                    n += (size_t)snprintf(known + n, sizeof(known) - n, "%s%s", i ? ", " : "", ModAudio_PlayerEventName(i));
                }
                luaL_error(L, "%s: '%s' is not a player sound event (events: %s)", where, name, known);
            }
        }
        lua_pop(L, 1);
    }
}

/* ---------- sa3.audio.cues: name -> number, number -> name, pairs() over every cue ---------- */

static int Cues_Index(lua_State *L)
{
    if (lua_type(L, 2) == LUA_TSTRING) {
        int cue = ModAudio_FindCue(lua_tostring(L, 2));
        if (cue != MOD_AUDIO_NO_CUE) {
            lua_pushinteger(L, cue);
            return 1;
        }
    } else if (lua_isinteger(L, 2)) {
        lua_Integer n = lua_tointeger(L, 2);
        const char *name = (n >= 0 && n < ModAudio_CueCount()) ? ModAudio_CueName((int)n) : NULL;
        if (name != NULL) {
            lua_pushstring(L, name);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int Cues_NewIndex(lua_State *L) { return luaL_error(L, "sa3.audio.cues is read-only; add a cue with sa3.audio.register"); }

/* the number of cues there are (a name that is only reserved is not one yet) */
static int Cues_Len(lua_State *L)
{
    int n = ModAudio_RomCueCount();
    for (int i = n; i < ModAudio_CueCount(); i++) {
        n += ModAudio_GetCueInfo(i, NULL) ? 1 : 0;
    }
    lua_pushinteger(L, n);
    return 1;
}

/* pairs(): the cue's own name and its number, in number order */
static int Cues_Next(lua_State *L)
{
    int next = 0;
    if (lua_type(L, 2) == LUA_TSTRING) {
        int cue = ModAudio_FindCue(lua_tostring(L, 2));
        if (cue == MOD_AUDIO_NO_CUE) {
            return luaL_error(L, "sa3.audio.cues: '%s' is no longer a cue", lua_tostring(L, 2));
        }
        next = cue + 1;
    }
    for (; next < ModAudio_CueCount(); next++) {
        const char *name = ModAudio_CueName(next);
        if (name != NULL) {
            lua_pushstring(L, name);
            lua_pushinteger(L, next);
            return 2;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int Cues_Pairs(lua_State *L)
{
    lua_pushcfunction(L, Cues_Next);
    lua_pushvalue(L, 1);
    lua_pushnil(L);
    return 3;
}

/* Loading or freeing a sound is part of applying a mod: only while its entry script runs at start
 * (LUA_MOD_PLAN 0.0 rule 10). replace / restore and everything that plays stay usable afterwards:
 * they choose among cues that are already loaded. */
static void RequireApplying(lua_State *L, const char *fn, const char *id)
{
    if (!ModLua_IsApplying()) {
        luaL_error(L, "%s: cue '%s': cues are registered and unregistered only while the mods are applied at start (in the entry script)",
                   fn, (id != NULL) ? id : "?");
    }
}

/* ---------- get / list ---------- */

static void PushCueInfo(lua_State *L, const ModAudioCueInfo *info)
{
    lua_createtable(L, 0, 16);
    lua_pushstring(L, info->name);
    lua_setfield(L, -2, "id");
    if (info->kind == MOD_AUDIO_KIND_SAMPLE || info->kind == MOD_AUDIO_KIND_STREAM) {
        lua_pushstring(L, (info->file != NULL) ? info->file : "");
        lua_setfield(L, -2, "file");
        lua_pushboolean(L, info->kind == MOD_AUDIO_KIND_STREAM);
        lua_setfield(L, -2, "stream");
        lua_pushboolean(L, info->loops);
        lua_setfield(L, -2, "loop");
        if (info->speedUp == MOD_AUDIO_SPEED_CUE) {
            lua_createtable(L, 0, 1);
            lua_pushstring(L, (info->speedCue != NULL) ? info->speedCue : "");
            lua_setfield(L, -2, "cue");
        } else {
            lua_pushstring(L, (info->speedUp == MOD_AUDIO_SPEED_TEMPO) ? "tempo" : "none");
        }
        lua_setfield(L, -2, "speed_up");
        lua_pushnumber(L, (lua_Number)info->volume);
        lua_setfield(L, -2, "volume");
        lua_pushnumber(L, (lua_Number)info->pitchVariance);
        lua_setfield(L, -2, "pitch_variance");
        lua_pushinteger(L, info->maxInstances);
        lua_setfield(L, -2, "max_instances");
        lua_pushinteger(L, info->priority);
        lua_setfield(L, -2, "priority");
        if (info->error != NULL) {
            lua_pushstring(L, info->error);
            lua_setfield(L, -2, "error");
        } else {
            lua_pushinteger(L, (lua_Integer)info->frames);
            lua_setfield(L, -2, "frames");
            lua_pushinteger(L, (lua_Integer)info->rate);
            lua_setfield(L, -2, "rate");
            lua_pushinteger(L, info->channels);
            lua_setfield(L, -2, "channels");
            lua_pushnumber(L, (lua_Number)info->frames / (lua_Number)info->rate);
            lua_setfield(L, -2, "duration");
            lua_pushinteger(L, (lua_Integer)info->loopStart);
            lua_setfield(L, -2, "loop_start_samples");
            lua_pushinteger(L, (lua_Integer)info->loopEnd);
            lua_setfield(L, -2, "loop_end_samples");
            lua_pushnumber(L, (lua_Number)info->loopStart / (lua_Number)info->rate);
            lua_setfield(L, -2, "loop_start");
            lua_pushnumber(L, (lua_Number)info->loopEnd / (lua_Number)info->rate);
            lua_setfield(L, -2, "loop_end");
        }
    }
    if (info->kind == MOD_AUDIO_KIND_SEQUENCE) {
        if (info->file != NULL && info->file[0] != '\0') {
            lua_pushstring(L, info->file); /* a song from a table has no file */
            lua_setfield(L, -2, "file");
        }
        lua_pushnumber(L, (lua_Number)info->volume);
        lua_setfield(L, -2, "volume");
        if (info->error != NULL) {
            lua_pushstring(L, info->error);
            lua_setfield(L, -2, "error");
        }
    }
    lua_pushinteger(L, info->number);
    lua_setfield(L, -2, "number");
    lua_pushstring(L, ModAudio_KindName(info->kind));
    lua_setfield(L, -2, "kind");
    lua_pushstring(L, ModAudio_BusName(info->bus));
    lua_setfield(L, -2, "bus");
    if (ModAudio_PlayerName(info->player) != NULL) {
        lua_pushstring(L, ModAudio_PlayerName(info->player));
        lua_setfield(L, -2, "player");
    }
    if (info->ownerMod >= 0 && ModLua_ModId(info->ownerMod) != NULL) {
        lua_pushstring(L, ModLua_ModId(info->ownerMod));
        lua_setfield(L, -2, "mod");
    }
    /* the replacement in force, with or without a condition (mod_audio.h, "replacement") */
    if (info->replacedBy != MOD_AUDIO_NO_CUE && ModAudio_CueName(info->replacedBy) != NULL) {
        lua_pushstring(L, ModAudio_CueName(info->replacedBy));
        lua_setfield(L, -2, "replaced_by");
        lua_pushboolean(L, info->replacedWhen);
        lua_setfield(L, -2, "replaced_when");
        lua_pushstring(L, (info->replacedByMod != NULL) ? info->replacedByMod : "");
        lua_setfield(L, -2, "replaced_by_mod");
    }
    lua_newtable(L);
    for (int i = 0; ModAudio_CueAlias(info->number, i) != NULL; i++) {
        lua_pushstring(L, ModAudio_CueAlias(info->number, i));
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "names");
}

/* sa3.audio.get(cue) -> { id, number, kind, bus, player, mod, replaced_by, replaced_when, replaced_by_mod, names } or nil */
static int Audio_Get(lua_State *L)
{
    ModAudioCueInfo info;
    int cue = MOD_AUDIO_NO_CUE;
    if (lua_type(L, 1) == LUA_TSTRING) {
        cue = ModAudio_FindCue(lua_tostring(L, 1));
    } else if (lua_isinteger(L, 1)) {
        lua_Integer n = lua_tointeger(L, 1);
        cue = (n >= 0 && n < ModAudio_CueCount()) ? (int)n : MOD_AUDIO_NO_CUE;
    } else if (!lua_isnumber(L, 1)) {
        return luaL_error(L, "sa3.audio.get: a sound cue is a name or a number, got %s", luaL_typename(L, 1));
    }
    if (cue == MOD_AUDIO_NO_CUE || !ModAudio_GetCueInfo(cue, &info)) {
        lua_pushnil(L);
        return 1;
    }
    PushCueInfo(L, &info);
    return 1;
}

/* sa3.audio.list{ kind=, bus=, mod= } -> array of cue names in number order. mod = false: only the game's cues. */
static int Audio_List(lua_State *L)
{
    int kind = -1, bus = -1, n = 0;
    const char *mod = NULL;
    bool32 gameOnly = FALSE;
    if (!lua_isnoneornil(L, 1)) {
        luaL_checktype(L, 1, LUA_TTABLE);
        lua_getfield(L, 1, "kind");
        if (!lua_isnil(L, -1)) {
            kind = ModAudio_FindKind(lua_tostring(L, -1));
            if (kind < 0) {
                return luaL_error(L, "sa3.audio.list: kind must be \"rom\", \"sample\", \"stream\" or \"sequence\"");
            }
        }
        lua_getfield(L, 1, "bus");
        if (!lua_isnil(L, -1)) {
            bus = ModAudio_FindBus(lua_tostring(L, -1));
            if (bus < 0) {
                return luaL_error(L, "sa3.audio.list: bus must be \"music\", \"sfx\", \"voice\" or \"jingle\"");
            }
        }
        lua_getfield(L, 1, "mod");
        if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            gameOnly = TRUE;
        } else if (!lua_isnil(L, -1)) {
            mod = luaL_checkstring(L, -1);
        }
        lua_pop(L, 3);
    }
    lua_newtable(L);
    for (int i = 0; i < ModAudio_CueCount(); i++) {
        ModAudioCueInfo info;
        const char *owner;
        if (!ModAudio_GetCueInfo(i, &info) || (kind >= 0 && (int)info.kind != kind) || (bus >= 0 && (int)info.bus != bus)) {
            continue;
        }
        owner = (info.ownerMod >= 0) ? ModLua_ModId(info.ownerMod) : NULL;
        if ((gameOnly && info.ownerMod >= 0) || (mod != NULL && (owner == NULL || strcmp(owner, mod) != 0))) {
            continue;
        }
        lua_pushstring(L, info.name);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

/* ---------- register / unregister ---------- */

static float OptNumberField(lua_State *L, int tbl, const char *fn, const char *field, float fallback, float lo, float hi)
{
    float value = fallback;
    lua_getfield(L, tbl, field);
    if (!lua_isnil(L, -1)) {
        lua_Number n;
        if (lua_type(L, -1) != LUA_TNUMBER) {
            luaL_error(L, "%s: %s must be a number, got %s", fn, field, luaL_typename(L, -1));
        }
        n = lua_tonumber(L, -1);
        if (!(n >= (lua_Number)lo && n <= (lua_Number)hi)) {
            luaL_error(L, "%s: %s must be between %f and %f, got %f", fn, field, (double)lo, (double)hi, (double)n);
        }
        value = (float)n;
    }
    lua_pop(L, 1);
    return value;
}

/* A bus name at the top of the stack (nil keeps the fallback); pops it. */
static int OptBus(lua_State *L, const char *fn, int fallback)
{
    int bus = fallback;
    if (!lua_isnil(L, -1)) {
        bus = (lua_type(L, -1) == LUA_TSTRING) ? ModAudio_FindBus(lua_tostring(L, -1)) : -1;
        if (bus < 0) {
            luaL_error(L, "%s: bus must be \"music\", \"sfx\", \"voice\" or \"jingle\"", fn);
        }
    }
    lua_pop(L, 1);
    return bus;
}

/* A loop point of sa3.audio.register: a number >= 0, or -1 when the field is not there. */
static double OptLoopPoint(lua_State *L, const char *fn, const char *field)
{
    double value = -1.0;
    lua_getfield(L, 2, field);
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) {
            luaL_error(L, "%s: %s must be a number, got %s", fn, field, luaL_typename(L, -1));
        }
        value = (double)lua_tonumber(L, -1);
        if (!(value >= 0.0 && value <= 4294967295.0)) {
            luaL_error(L, "%s: %s must be 0 or more, got %f", fn, field, value);
        }
    }
    lua_pop(L, 1);
    return value;
}

/* ---------- sequence cues (mod_audio.h, "sequence cues") ---------- */

#define SONG_TABLE_DEPTH 8

/* A Lua table of a song as the JSON content a song file has: a table with the keys 1 .. n is a
 * list, one with string keys an object; strings, numbers and booleans are kept as they are.
 * NULL with `err` naming the place when something else is in it. */
static JsonValue *SongTableToJson(lua_State *L, int idx, int depth, char *path, size_t pathSize, char *err, size_t errSize)
{
    size_t keys = 0, length, at = strlen(path);
    JsonValue *out;
    idx = lua_absindex(L, idx);
    if (depth > SONG_TABLE_DEPTH) {
        snprintf(err, errSize, "%s: tables are nested deeper than a song has them", path);
        return NULL;
    }
    length = lua_rawlen(L, idx);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pop(L, 1);
        keys++;
    }
    if (keys != length && length != 0) {
        snprintf(err, errSize, "%s: a table is either a list (keys 1 .. n) or has names as keys, not both", path);
        return NULL;
    }
    out = (keys == length) ? Json_NewArray() : Json_NewObject();
    if (out == NULL) {
        snprintf(err, errSize, "%s: out of memory", path);
        return NULL;
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        JsonValue *item = NULL;
        if (out->type == JSON_ARRAY) {
            snprintf(path + at, pathSize - at, "[%lld]", (long long)lua_tointeger(L, -2));
        } else if (lua_type(L, -2) == LUA_TSTRING) {
            snprintf(path + at, pathSize - at, ".%s", lua_tostring(L, -2));
        } else {
            snprintf(path + at, pathSize - at, "[%s]", luaL_typename(L, -2));
            snprintf(err, errSize, "%s: a key of a song table is a name or a list position", path);
            lua_pop(L, 2);
            Json_Free(out);
            return NULL;
        }
        switch (lua_type(L, -1)) {
            case LUA_TSTRING:
                item = Json_NewString(lua_tostring(L, -1));
                break;
            case LUA_TNUMBER:
                item = Json_NewNumber((double)lua_tonumber(L, -1));
                break;
            case LUA_TBOOLEAN:
                item = Json_NewBool(lua_toboolean(L, -1));
                break;
            case LUA_TTABLE:
                item = SongTableToJson(L, -1, depth + 1, path, pathSize, err, errSize);
                if (item == NULL) {
                    lua_pop(L, 2);
                    Json_Free(out);
                    return NULL;
                }
                break;
            default:
                snprintf(err, errSize, "%s: a song table holds strings, numbers, booleans and tables, not a %s", path, luaL_typename(L, -1));
                lua_pop(L, 2);
                Json_Free(out);
                return NULL;
        }
        if (out->type == JSON_ARRAY) {
            /* lua_next does not go through 1 .. n in order: put each where its key says */
            lua_Integer k = lua_tointeger(L, -2);
            while (out->count < (size_t)k) {
                Json_ArrayAppend(out, Json_NewNull());
            }
            Json_Free(out->items[k - 1]);
            out->items[k - 1] = item;
        } else {
            Json_ObjectSet(out, lua_tostring(L, -2), item);
        }
        path[at] = '\0';
        lua_pop(L, 1);
    }
    return out;
}

static bool32 HasEnding(const char *s, const char *ending)
{
    size_t n = strlen(s), k = strlen(ending);
    return n >= k && strcasecmp(s + n - k, ending) == 0;
}

/* sa3.audio.register(id, { sequence = "path/song.json" | { voices=, tracks=, data=, ... },
 *                          bus=, player = "bgm" | "se1" | "se2" | "se3", volume= }) */
static int RegisterSequence(lua_State *L, const char *id, int mod, const char *modId)
{
    static const char *const fn = "sa3.audio.register";
    static const char *const kNotForSongs[] = { "file", "stream", "loop", "loop_start", "loop_end", "loop_start_samples", "loop_end_samples",
                                                "speed_up", "max_instances", "pitch_variance", "priority" };
    ModAudioCueDef def;
    JsonValue *root = NULL;
    const char *file = NULL, *problem = NULL;
    char err[900] = "";
    int result;
    ModAudio_DefaultCueDef(&def);
    for (size_t i = 0; i < ARRAY_COUNT(kNotForSongs); i++) {
        lua_getfield(L, 2, kNotForSongs[i]);
        if (!lua_isnil(L, -1)) {
            return luaL_error(L,
                              "%s: mod '%s', cue '%s': %s does not go with sequence (a song loops with GOTO, follows the game's tempo by itself and "
                              "has its own \"priority\"; it is one file, the song)",
                              fn, modId, id, kNotForSongs[i]);
        }
        lua_pop(L, 1);
    }
    lua_getfield(L, 2, "bus");
    def.bus = OptBus(L, fn, MOD_AUDIO_BUS_MUSIC);
    def.volume = OptNumberField(L, 2, fn, "volume", def.volume, 0.0f, 4.0f);
    lua_getfield(L, 2, "player");
    if (!lua_isnil(L, -1)) {
        const char *name = (lua_type(L, -1) == LUA_TSTRING) ? lua_tostring(L, -1) : "";
        for (int p = 0; p < 4; p++) {
            if (strcmp(name, ModAudio_PlayerName(p)) == 0) {
                def.player = p;
            }
        }
        if (def.player < 0) {
            return luaL_error(L, "%s: mod '%s', cue '%s': player must be \"bgm\", \"se1\", \"se2\" or \"se3\"", fn, modId, id);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, 2, "sequence"); /* stays on the stack: `file` points into it */
    if (lua_type(L, -1) == LUA_TSTRING) {
        size_t size = 0;
        u8 *data;
        file = lua_tostring(L, -1);
        if (!HasEnding(file, ".json")) {
            problem = "a song is a .json file in the format of the game's songs (audio/sound_store.h); MIDI, tracker formats and .mp3 "
                      "are not taken";
        } else if ((data = ModLoader_ReadModFile(modId, file, &size)) == NULL) {
            problem = "file not found";
        } else {
            char *text = (char *)realloc(data, size + 1);
            if (text == NULL) {
                free(data);
                problem = "out of memory";
            } else {
                text[size] = '\0';
                root = Json_Parse(text);
                free(text);
                if (root == NULL) {
                    problem = "not valid JSON";
                }
            }
        }
    } else if (lua_istable(L, -1)) {
        char path[256] = "sequence";
        root = SongTableToJson(L, -1, 0, path, sizeof(path), err, sizeof(err));
        if (root == NULL) {
            return luaL_error(L, "%s: mod '%s', cue '%s': %s", fn, modId, id, err);
        }
    } else {
        return luaL_error(L, "%s: mod '%s', cue '%s': sequence must be the path of a song file (.json) inside the mod, or the song as a table",
                          fn, modId, id);
    }
    result = ModAudio_RegisterSequence(mod, modId, id, root, file, problem, &def, err, sizeof(err));
    Json_Free(root);
    if (result < 0) {
        return luaL_error(L, "%s", err);
    }
    if (result == 0) {
        lua_pushnil(L);
        lua_pushstring(L, err);
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* sa3.audio.register(id, { file=, stream=, bus=, volume=, pitch_variance=, max_instances=, priority=,
 *                          loop=, loop_start=, loop_end=  (seconds)  or  loop_start_samples=, loop_end_samples=,
 *                          speed_up = "tempo" | "none" | { cue = "other" } })
 * -> true, or nil and a message when the file cannot be used (the cue then exists and is silent).
 * The file is read through the mod loader: from the archive itself when the mod is a .zip. */
static int Audio_Register(lua_State *L)
{
    static const char *const fn = "sa3.audio.register";
    const char *id = luaL_checkstring(L, 1);
    int mod = ModLua_CurrentMod();
    const char *modId = ModLua_ModId(mod);
    const char *file;
    char err[512] = "";
    ModAudioCueDef def;
    double seconds[2], samples[2];
    size_t size = 0;
    u8 *data;
    int result;
    DenyInCondition(L, fn);
    luaL_checktype(L, 2, LUA_TTABLE);
    if (mod < 0 || modId == NULL) {
        return luaL_error(L, "%s: only a mod can register a cue", fn);
    }
    RequireApplying(L, fn, id);
    ModAudio_DefaultCueDef(&def);
    lua_getfield(L, 2, "sequence");
    if (!lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return RegisterSequence(L, id, mod, modId);
    }
    lua_pop(L, 1);
    lua_getfield(L, 2, "stream");
    if (!lua_isnil(L, -1) && !lua_isboolean(L, -1)) {
        return luaL_error(L, "%s: mod '%s', cue '%s': stream must be true or false", fn, modId, id);
    }
    def.stream = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    lua_getfield(L, 2, "file");
    if (lua_type(L, -1) != LUA_TSTRING) {
        return luaL_error(L, "%s: mod '%s', cue '%s': file must be the path of a sound file inside the mod", fn, modId, id);
    }
    file = lua_tostring(L, -1); /* stays on the stack until the end */
    lua_getfield(L, 2, "bus");
    def.bus = OptBus(L, fn, def.stream ? MOD_AUDIO_BUS_MUSIC : def.bus);
    def.volume = OptNumberField(L, 2, fn, "volume", def.volume, 0.0f, 4.0f);
    def.pitchVariance = OptNumberField(L, 2, fn, "pitch_variance", def.pitchVariance, 0.0f, 1.0f);
    def.maxInstances = (int)OptNumberField(L, 2, fn, "max_instances", (float)def.maxInstances, 1.0f, (float)MOD_AUDIO_MAX_VOICES);
    def.priority = (int)OptNumberField(L, 2, fn, "priority", (float)def.priority, 0.0f, 255.0f);
    lua_getfield(L, 2, "loop");
    if (!lua_isnil(L, -1)) {
        if (!lua_isboolean(L, -1)) {
            return luaL_error(L, "%s: mod '%s', cue '%s': loop must be true or false", fn, modId, id);
        }
        def.loop = lua_toboolean(L, -1) ? MOD_AUDIO_LOOP_ON : MOD_AUDIO_LOOP_OFF;
    }
    lua_pop(L, 1);
    seconds[0] = OptLoopPoint(L, fn, "loop_start");
    seconds[1] = OptLoopPoint(L, fn, "loop_end");
    samples[0] = OptLoopPoint(L, fn, "loop_start_samples");
    samples[1] = OptLoopPoint(L, fn, "loop_end_samples");
    if ((seconds[0] >= 0.0 || seconds[1] >= 0.0) && (samples[0] >= 0.0 || samples[1] >= 0.0)) {
        return luaL_error(L, "%s: mod '%s', cue '%s': give the loop points in seconds (loop_start, loop_end) or in sample frames "
                             "(loop_start_samples, loop_end_samples), not both",
                          fn, modId, id);
    }
    if (samples[0] >= 0.0 || samples[1] >= 0.0) {
        def.loopInFrames = TRUE;
        def.loopStart = samples[0];
        def.loopEnd = samples[1];
    } else {
        def.loopStart = seconds[0];
        def.loopEnd = seconds[1];
    }
    lua_getfield(L, 2, "speed_up"); /* stays on the stack: def.speedCue points into it */
    if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "tempo") == 0) {
        def.speedUp = MOD_AUDIO_SPEED_TEMPO;
    } else if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "none") == 0) {
        def.speedUp = MOD_AUDIO_SPEED_NONE;
    } else if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "cue");
        if (lua_type(L, -1) != LUA_TSTRING) {
            return luaL_error(L, "%s: mod '%s', cue '%s': speed_up = { cue = ... } needs the name of a cue", fn, modId, id);
        }
        def.speedUp = MOD_AUDIO_SPEED_CUE;
        def.speedCue = lua_tostring(L, -1);
    } else if (!lua_isnil(L, -1)) {
        return luaL_error(L, "%s: mod '%s', cue '%s': speed_up must be \"tempo\", \"none\" or { cue = \"...\" }", fn, modId, id);
    }
    data = ModLoader_ReadModFile(modId, file, &size);
    result = ModAudio_RegisterData(mod, modId, id, data, size, file, &def, err, sizeof(err));
    if (result < 0) {
        return luaL_error(L, "%s", err);
    }
    if (result == 0) {
        lua_pushnil(L);
        lua_pushstring(L, err);
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* sa3.audio.unregister(id) -> true when the cue was this mod's and is gone */
static int Audio_Unregister(lua_State *L)
{
    int cue = ModAudio_FindCue(luaL_checkstring(L, 1));
    DenyInCondition(L, "sa3.audio.unregister");
    RequireApplying(L, "sa3.audio.unregister", lua_tostring(L, 1));
    lua_pushboolean(L, cue != MOD_AUDIO_NO_CUE && ModAudio_Unregister(ModLua_CurrentMod(), cue));
    return 1;
}

/* ---------- play and handles ---------- */

#define MT_AUDIO_HANDLE "sa3.audio.handle"
#define MT_AUDIO_BUS    "sa3.audio.bus"

typedef struct {
    u32 handle;
    int cue;
} LuaAudioHandle;

static float OptSeconds(lua_State *L, int idx, const char *fn)
{
    lua_Number n = luaL_optnumber(L, idx, 0.0);
    if (!(n >= 0.0 && n <= 600.0)) {
        luaL_error(L, "%s: a fade is 0 to 600 seconds, got %f", fn, (double)n);
    }
    return (float)n;
}

/* sa3.audio.play(cue, { volume=, pan=, pitch=, loop=, bus=, fade_in=, delay=, position={x,y} }) -> handle */
static int Audio_Play(lua_State *L)
{
    static const char *const fn = "sa3.audio.play";
    int cue = ModLuaAudio_CheckCue(L, 1, fn);
    ModAudioPlayOpts opts;
    LuaAudioHandle *h;
    ModAudioSource source;
    DenyInCondition(L, fn);
    ModAudio_DefaultPlayOpts(&opts);
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        opts.volume = OptNumberField(L, 2, fn, "volume", 1.0f, 0.0f, 4.0f);
        opts.pan = OptNumberField(L, 2, fn, "pan", 0.0f, -1.0f, 1.0f);
        opts.pitch = OptNumberField(L, 2, fn, "pitch", 1.0f, 0.25f, 4.0f);
        opts.fadeIn = OptNumberField(L, 2, fn, "fade_in", 0.0f, 0.0f, 600.0f);
        opts.delay = OptNumberField(L, 2, fn, "delay", 0.0f, 0.0f, 600.0f);
        lua_getfield(L, 2, "loop"); /* true: loop; false: once, even a cue that loops by itself; left out: as the cue says */
        opts.loop = lua_toboolean(L, -1) ? TRUE : FALSE;
        opts.noLoop = (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) ? TRUE : FALSE;
        lua_pop(L, 1);
        lua_getfield(L, 2, "bus");
        opts.bus = OptBus(L, fn, -1);
        lua_getfield(L, 2, "position");
        if (!lua_isnil(L, -1)) {
            if (!lua_istable(L, -1)) {
                return luaL_error(L, "%s: position must be { x, y }", fn);
            }
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            if (lua_type(L, -2) != LUA_TNUMBER || lua_type(L, -1) != LUA_TNUMBER) {
                return luaL_error(L, "%s: position must be { x, y }", fn);
            }
            opts.positional = TRUE;
            opts.x = (float)lua_tonumber(L, -2);
            opts.y = (float)lua_tonumber(L, -1);
            lua_pop(L, 2);
        }
        lua_pop(L, 1);
    }
    h = (LuaAudioHandle *)lua_newuserdatauv(L, sizeof(LuaAudioHandle), 0);
    h->cue = cue;
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA); /* "audio_play" reports e.source = "lua" */
    h->handle = ModAudio_Play(cue, &opts);
    ModAudio_SetSource(source);
    luaL_setmetatable(L, MT_AUDIO_HANDLE);
    return 1;
}

static int Handle_Stop(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    DenyInCondition(L, "handle:stop");
    ModAudio_HandleStop(h->handle, OptSeconds(L, 2, "handle:stop"));
    return 0;
}

static int Handle_Pause(lua_State *L)
{
    DenyInCondition(L, "handle:pause");
    ModAudio_HandlePause(((LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE))->handle);
    return 0;
}

static int Handle_Resume(lua_State *L)
{
    DenyInCondition(L, "handle:resume");
    ModAudio_HandleResume(((LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE))->handle);
    return 0;
}

static int HandleParam(const char *key)
{
    return (strcmp(key, "volume") == 0) ? MOD_AUDIO_PARAM_VOLUME
           : (strcmp(key, "pan") == 0)  ? MOD_AUDIO_PARAM_PAN
           : (strcmp(key, "pitch") == 0) ? MOD_AUDIO_PARAM_PITCH
                                         : -1;
}

static int Handle_Index(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    const char *key = luaL_checkstring(L, 2);
    float value = 0.0f;
    if (strcmp(key, "stop") == 0) {
        lua_pushcfunction(L, Handle_Stop);
    } else if (strcmp(key, "pause") == 0) {
        lua_pushcfunction(L, Handle_Pause);
    } else if (strcmp(key, "resume") == 0) {
        lua_pushcfunction(L, Handle_Resume);
    } else if (strcmp(key, "playing") == 0) {
        lua_pushboolean(L, ModAudio_HandlePlaying(h->handle));
    } else if (strcmp(key, "time") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_HandleTime(h->handle));
    } else if (strcmp(key, "cue") == 0) {
        lua_pushstring(L, ModAudio_CueName(h->cue)); /* nil once the cue is gone */
    } else if (HandleParam(key) >= 0) {
        /* a handle that is over reads as silent, centred, unpitched */
        if (!ModAudio_HandleGet(h->handle, HandleParam(key), &value)) {
            value = (HandleParam(key) == MOD_AUDIO_PARAM_PITCH) ? 1.0f : 0.0f;
        }
        lua_pushnumber(L, (lua_Number)value);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Handle_NewIndex(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    const char *key = luaL_checkstring(L, 2);
    int param = HandleParam(key);
    DenyInCondition(L, "a write to a sound handle");
    if (param < 0) {
        return luaL_error(L, "a sound handle has volume, pan and pitch to set; '%s' is not one of them", key);
    }
    ModAudio_HandleSet(h->handle, param, (float)luaL_checknumber(L, 3)); /* clamped; nothing on a handle that is over */
    return 0;
}

/* sa3.audio.stop(cue_or_bus, fade) */
static int Audio_Stop(lua_State *L)
{
    float fade = OptSeconds(L, 2, "sa3.audio.stop");
    DenyInCondition(L, "sa3.audio.stop");
    if (lua_type(L, 1) == LUA_TSTRING) {
        const char *name = lua_tostring(L, 1);
        int bus = (strcmp(name, "master") == 0) ? MOD_AUDIO_BUS_MASTER : ModAudio_FindBus(name);
        if (bus >= 0) {
            ModAudio_StopBus(bus, fade);
            return 0;
        }
    }
    ModAudio_StopCue(ModLuaAudio_CheckCue(L, 1, "sa3.audio.stop"), fade);
    return 0;
}

/* sa3.audio.is_playing(cue) */
static int Audio_IsPlaying(lua_State *L)
{
    lua_pushboolean(L, ModAudio_IsPlaying(ModLuaAudio_CheckCue(L, 1, "sa3.audio.is_playing")));
    return 1;
}

/* sa3.audio.memory([mod_id]) -> { used = bytes, limit = bytes }: the sound memory a mod's cues take
 * (decoded samples, stream files, songs; mod_audio.h "sample cues") against the per-mod cap.
 * Without an argument, this mod's. nil for a mod that is not loaded. */
static int Audio_Memory(lua_State *L)
{
    int mod = lua_isnoneornil(L, 1) ? ModLua_CurrentMod() : ModLua_FindMod(luaL_checkstring(L, 1));
    if (mod < 0) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 2);
    lua_pushinteger(L, (lua_Integer)ModAudio_SampleBytes(mod));
    lua_setfield(L, -2, "used");
    lua_pushinteger(L, (lua_Integer)MOD_AUDIO_SAMPLE_CAP_BYTES);
    lua_setfield(L, -2, "limit");
    return 1;
}

/* ---------- buses: sa3.audio.bus(name), sa3.audio.master ---------- */

static void PushBus(lua_State *L, int bus)
{
    int *ud = (int *)lua_newuserdatauv(L, sizeof(int), 0);
    *ud = bus;
    luaL_setmetatable(L, MT_AUDIO_BUS);
}

static int Audio_Bus(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    int bus = (strcmp(name, "master") == 0) ? MOD_AUDIO_BUS_MASTER : ModAudio_FindBus(name);
    if (bus < 0) {
        return luaL_error(L, "sa3.audio.bus: '%s' is not a bus (\"music\", \"sfx\", \"voice\", \"jingle\" or \"master\")", name);
    }
    PushBus(L, bus);
    return 1;
}

static int Bus_Index(lua_State *L)
{
    int bus = *(int *)luaL_checkudata(L, 1, MT_AUDIO_BUS);
    const char *key = luaL_checkstring(L, 2);
    if (strcmp(key, "volume") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_BusVolume(bus));
    } else if (strcmp(key, "muted") == 0) {
        lua_pushboolean(L, ModAudio_BusMuted(bus));
    } else if (strcmp(key, "name") == 0) {
        lua_pushstring(L, ModAudio_BusName((ModAudioBus)bus));
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* A bus's volume and mute are the player's own settings (options menu, settings.json): a mod reads
 * them and never changes them. To silence its own sounds a mod stops them (sa3.audio.stop,
 * sa3.audio.music.stop) or sets a handle's or the music's volume. */
static int Bus_NewIndex(lua_State *L)
{
    int bus = *(int *)luaL_checkudata(L, 1, MT_AUDIO_BUS);
    const char *key = luaL_checkstring(L, 2);
    return luaL_error(L, "sa3.audio.bus(\"%s\").%s: a bus's volume and mute are the player's settings; mods can read them, not change them",
                      ModAudio_BusName((ModAudioBus)bus), key);
}

/* ---------- the three calls that have always been there: a cue name or number ---------- */

static int Audio_PlaySong(lua_State *L)
{
    u16 cue = (u16)ModLuaAudio_CheckCue(L, 1, "sa3.audio.play_song");
    ModAudioSource source;
    DenyInCondition(L, "sa3.audio.play_song");
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    m4aSongNumStart(cue);
    ModAudio_SetSource(source);
    return 0;
}

static int Audio_StopSong(lua_State *L)
{
    DenyInCondition(L, "sa3.audio.stop_song");
    m4aSongNumStop((u16)ModLuaAudio_CheckCue(L, 1, "sa3.audio.stop_song"));
    return 0;
}

static int Audio_StopAll(lua_State *L)
{
    DenyInCondition(L, "sa3.audio.stop_all");
    m4aMPlayAllStop();
    return 0;
}

/* ---------- sa3.audio.music (mod_audio.h, "stream cues and the music") ---------- */

/* music.play(cue, { fade_in = seconds, restart = bool }) -> true when it is now the music.
 * Without restart = true a cue that already is the music and sounding is left as it is. */
static int Music_Play(lua_State *L)
{
    static const char *const fn = "sa3.audio.music.play";
    int cue = ModLuaAudio_CheckCue(L, 1, fn);
    float fadeIn = 0.0f;
    bool32 restart = FALSE, ok;
    ModAudioSource source;
    DenyInCondition(L, fn);
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        fadeIn = OptNumberField(L, 2, fn, "fade_in", 0.0f, 0.0f, 600.0f);
        lua_getfield(L, 2, "restart");
        restart = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
    }
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    ok = ModAudio_MusicPlay(cue, restart, fadeIn);
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

static int Music_Stop(lua_State *L)
{
    float fade = OptSeconds(L, 1, "sa3.audio.music.stop");
    DenyInCondition(L, "sa3.audio.music.stop");
    ModAudio_MusicStop(fade);
    return 0;
}

/* music.current() -> the name of the cue on the music player (sounding or paused), or nil */
static int Music_Current(lua_State *L)
{
    const char *name = ModAudio_CueName(ModAudio_MusicCurrent());
    if (name != NULL) {
        lua_pushstring(L, name);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Music_Pause(lua_State *L)
{
    DenyInCondition(L, "sa3.audio.music.pause");
    ModAudio_MusicPause();
    return 0;
}

static int Music_Resume(lua_State *L)
{
    DenyInCondition(L, "sa3.audio.music.resume");
    ModAudio_MusicResume();
    return 0;
}

/* music.push(cue) -> true; false when MOD_AUDIO_MUSIC_STACK cues are already pushed or it did not start */
static int Music_Push(lua_State *L)
{
    int cue = ModLuaAudio_CheckCue(L, 1, "sa3.audio.music.push");
    ModAudioSource source;
    bool32 ok;
    DenyInCondition(L, "sa3.audio.music.push");
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    ok = ModAudio_MusicPush(cue);
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

/* music.pop() -> true; false when nothing was pushed */
static int Music_Pop(lua_State *L)
{
    ModAudioSource source;
    bool32 ok;
    DenyInCondition(L, "sa3.audio.music.pop");
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    ok = ModAudio_MusicPop();
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

/* Reads: tempo, volume, position (read / write); speed, paused, depth (read only); the functions. */
static int Music_Index(lua_State *L)
{
    const char *key = lua_tostring(L, 2);
    if (key == NULL) {
        lua_pushnil(L);
    } else if (strcmp(key, "tempo") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_MusicTempo());
    } else if (strcmp(key, "volume") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_MusicVolume());
    } else if (strcmp(key, "position") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_MusicPosition());
    } else if (strcmp(key, "speed") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_MusicSpeed());
    } else if (strcmp(key, "paused") == 0) {
        lua_pushboolean(L, ModAudio_MusicPaused());
    } else if (strcmp(key, "depth") == 0) {
        lua_pushinteger(L, ModAudio_MusicDepth());
    } else {
        lua_pushvalue(L, 2);
        lua_rawget(L, lua_upvalueindex(1)); /* the functions */
    }
    return 1;
}

static int Music_NewIndex(lua_State *L)
{
    const char *key = luaL_checkstring(L, 2);
    lua_Number v;
    DenyInCondition(L, "a write to sa3.audio.music");
    if (strcmp(key, "tempo") != 0 && strcmp(key, "volume") != 0 && strcmp(key, "position") != 0) {
        return luaL_error(L, "sa3.audio.music has tempo, volume and position to set; '%s' is not one of them", key);
    }
    if (lua_type(L, 3) != LUA_TNUMBER) {
        return luaL_error(L, "sa3.audio.music.%s must be a number, got %s", key, luaL_typename(L, 3));
    }
    v = lua_tonumber(L, 3);
    if (strcmp(key, "tempo") == 0) {
        if (!(v >= 0.25 && v <= 4.0)) {
            return luaL_error(L, "sa3.audio.music.tempo is 0.25 to 4, got %f", (double)v);
        }
        ModAudio_SetMusicTempo((float)v);
    } else if (strcmp(key, "volume") == 0) {
        if (!(v >= 0.0 && v <= 4.0)) {
            return luaL_error(L, "sa3.audio.music.volume is 0 to 4, got %f", (double)v);
        }
        ModAudio_SetMusicVolume((float)v);
    } else {
        if (!(v >= 0.0 && v <= (lua_Number)MOD_AUDIO_SEEK_MAX_SECONDS)) {
            return luaL_error(L, "sa3.audio.music.position is 0 to %d seconds, got %f", (int)MOD_AUDIO_SEEK_MAX_SECONDS, (double)v);
        }
        ModAudio_SetMusicPosition((float)v);
    }
    return 0;
}

/* ---------- replace / restore (mod_audio.h, "replacement") ---------- */

/* The `when` functions of the replacements in force. The registry keeps the index. */
#define MAX_CONDITIONS 256
static struct {
    bool8 used;
    int ref;
    int mod;
} sConditions[MAX_CONDITIONS];
static lua_State *sConditionVm; /* the VM the refs belong to */

/* A cue for replace / restore: a number is a cue that exists; a name may also be one that a mod
 * registers later (it is reserved, and silent until then, so the original plays). */
static int ReplaceCueArg(lua_State *L, int idx, const char *fn, bool32 reserve)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *name = lua_tostring(L, idx);
        int cue = reserve ? ModAudio_ReserveCue(name, ModLua_CurrentMod(), fn) : ModAudio_FindCueOrReserved(name);
        if (cue == MOD_AUDIO_NO_CUE && reserve) {
            return luaL_error(L, "%s: '%s' cannot be the name of a sound cue", fn, name);
        }
        return cue;
    }
    return ModLuaAudio_CheckCue(L, idx, fn);
}

/* sa3.audio.replace(cue, other [, { when = function(ctx) return true or false end }]) -> true
 * From now on a start of `cue` starts `other`, for every use the game or a mod makes of it.
 * With `when`, only the starts it returns true for; ctx is what "audio_play" gets (cue, id, bus,
 * source, requested, requested_id). Replacing the same cue again changes this mod's replacement. */
static int Audio_Replace(lua_State *L)
{
    static const char *const fn = "sa3.audio.replace";
    int mod = ModLua_CurrentMod();
    const char *modId = ModLua_ModId(mod);
    int from, to, condition = MOD_AUDIO_NO_CONDITION;
    DenyInCondition(L, fn);
    if (mod < 0 || modId == NULL) {
        return luaL_error(L, "%s: only a mod can replace a cue", fn);
    }
    from = ReplaceCueArg(L, 1, fn, TRUE);
    to = ReplaceCueArg(L, 2, fn, TRUE);
    if (from == to) {
        return luaL_error(L, "%s: '%s' cannot replace itself (sa3.audio.restore takes a replacement back)", fn, lua_tostring(L, 1));
    }
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_getfield(L, 3, "when");
        if (!lua_isnil(L, -1)) {
            if (!lua_isfunction(L, -1)) {
                return luaL_error(L, "%s: when must be a function, got %s", fn, luaL_typename(L, -1));
            }
            for (int i = 0; i < MAX_CONDITIONS && condition == MOD_AUDIO_NO_CONDITION; i++) {
                if (!sConditions[i].used) {
                    condition = i;
                }
            }
            if (condition == MOD_AUDIO_NO_CONDITION) {
                return luaL_error(L, "%s: too many replacements with a condition (%d at most)", fn, MAX_CONDITIONS);
            }
            lua_pushvalue(L, -1);
            lua_xmove(L, ModLua_State(), 1); /* L may be a coroutine: the registry ref is made on the main state */
            sConditions[condition].ref = luaL_ref(ModLua_State(), LUA_REGISTRYINDEX);
            sConditions[condition].mod = mod;
            sConditions[condition].used = TRUE;
        }
        lua_pop(L, 1);
    }
    if (!ModAudio_Replace(modId, from, to, condition)) {
        if (condition != MOD_AUDIO_NO_CONDITION) {
            ModAudioHook_FreeCondition(condition);
        }
        return luaL_error(L, "%s: out of memory", fn);
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* sa3.audio.restore(cue) -> true when this mod had replaced it (by script or by song_remaps).
 * Another mod's replacement of the same cue is not touched. */
static int Audio_Restore(lua_State *L)
{
    static const char *const fn = "sa3.audio.restore";
    const char *modId = ModLua_ModId(ModLua_CurrentMod());
    int cue;
    DenyInCondition(L, fn);
    cue = ReplaceCueArg(L, 1, fn, FALSE);
    lua_pushboolean(L, modId != NULL && cue != MOD_AUDIO_NO_CUE && ModAudio_Restore(modId, cue));
    return 1;
}

void ModAudioHook_FreeCondition(int condition)
{
    if (condition < 0 || condition >= MAX_CONDITIONS || !sConditions[condition].used) {
        return;
    }
    if (ModLua_State() != NULL && ModLua_State() == sConditionVm) {
        luaL_unref(ModLua_State(), LUA_REGISTRYINDEX, sConditions[condition].ref);
    }
    sConditions[condition].used = FALSE;
}

/* ---------- events: sa3.on("audio_play" / "audio_stop" / "music_change" / "audio_loop") ----------
 *
 * Each handler gets one read-only table:
 *   audio_play    e.cue, e.id (name and number of the cue that is about to sound), e.bus,
 *                 e.source ("game": the game or a menu started it; "lua": sa3.audio.play or
 *                 play_song), e.requested, e.requested_id (the cue that was asked for; differs
 *                 from e.cue when it is replaced).
 *                 Return false: the sound does not start. Return a cue (name or number): that
 *                 one starts instead, as it is (no replacement of it is followed). Return true:
 *                 it starts as it is. Any of these ends the round; nil lets the next handler see it.
 *   audio_stop    e.cue, e.id, e.bus, e.reason ("stop" or "end")
 *   audio_loop    e.cue, e.id, e.bus
 *   music_change  e.cue, e.id (nil when there is no music now), e.bus, e.previous, e.previous_id
 * A handler that raises an error loses that hook only. Handlers cannot change the game (mod_lua.h).
 */

static const char *const kEventNames[MOD_AUDIO_EV_COUNT] = { "audio_play", "audio_stop", "music_change", "audio_loop" };

bool32 ModAudioHook_Listening(int kind) { return kind >= 0 && kind < MOD_AUDIO_EV_COUNT && ModLua_HasHooks(kEventNames[kind]); }

static void SetCueFields(lua_State *L, int cue, const char *nameField, const char *numberField)
{
    const char *name = ModAudio_CueName(cue);
    if (name != NULL) {
        lua_pushstring(L, name);
        lua_setfield(L, -2, nameField);
        lua_pushinteger(L, cue);
        lua_setfield(L, -2, numberField);
    }
}

static void PushEvent(lua_State *L, const ModAudioEvent *e)
{
    lua_createtable(L, 0, 6);
    SetCueFields(L, e->cue, "cue", "id");
    if (e->bus >= 0 && ModAudio_BusName((ModAudioBus)e->bus) != NULL) {
        lua_pushstring(L, ModAudio_BusName((ModAudioBus)e->bus));
        lua_setfield(L, -2, "bus");
    }
    switch (e->kind) {
        case MOD_AUDIO_EV_PLAY:
            lua_pushstring(L, (e->source == MOD_AUDIO_SOURCE_LUA) ? "lua" : "game");
            lua_setfield(L, -2, "source");
            SetCueFields(L, e->requested, "requested", "requested_id");
            break;
        case MOD_AUDIO_EV_STOP:
            lua_pushstring(L, (e->reason == MOD_AUDIO_REASON_END) ? "end" : "stop");
            lua_setfield(L, -2, "reason");
            break;
        case MOD_AUDIO_EV_MUSIC:
            SetCueFields(L, e->previous, "previous", "previous_id");
            break;
        default:
            break;
    }
    ModLua_MakeReadOnly(L);
}

int ModAudioHook_Play(const ModAudioEvent *e)
{
    lua_State *L = ModLua_State();
    int result = MOD_AUDIO_HOOK_GO, ref, scope;
    if (L == NULL) {
        return result;
    }
    PushEvent(L, e);
    ref = luaL_ref(L, LUA_REGISTRYINDEX);
    scope = ModLua_EnterAudioScope(MOD_LUA_SCOPE_AUDIO_EVENT);
    if (ModLua_Fire("audio_play", "R>V", ref)) {
        int cue = MOD_AUDIO_NO_CUE;
        if (lua_isboolean(L, -1)) {
            result = lua_toboolean(L, -1) ? MOD_AUDIO_HOOK_GO : MOD_AUDIO_HOOK_CANCEL;
        } else {
            if (lua_type(L, -1) == LUA_TSTRING) {
                cue = ModAudio_FindCue(lua_tostring(L, -1));
            } else if (lua_isinteger(L, -1) && lua_tointeger(L, -1) >= 0 && lua_tointeger(L, -1) < ModAudio_CueCount()
                       && ModAudio_GetCueInfo((int)lua_tointeger(L, -1), NULL)) {
                cue = (int)lua_tointeger(L, -1);
            }
            if (cue != MOD_AUDIO_NO_CUE) {
                result = cue;
            } else {
                fprintf(stderr,
                        "[audio] an \"audio_play\" handler returned %s for '%s', which is not false, true or a sound cue; the sound plays as it is\n",
                        (lua_type(L, -1) == LUA_TSTRING || lua_type(L, -1) == LUA_TNUMBER) ? lua_tostring(L, -1) : luaL_typename(L, -1),
                        (ModAudio_CueName(e->cue) != NULL) ? ModAudio_CueName(e->cue) : "?");
            }
        }
        lua_pop(L, 1);
    }
    ModLua_LeaveAudioScope(scope);
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
    return result;
}

void ModAudioHook_Notify(const ModAudioEvent *e)
{
    lua_State *L = ModLua_State();
    int ref, scope;
    if (L == NULL || e->kind < 0 || e->kind >= MOD_AUDIO_EV_COUNT || !ModLua_HasHooks(kEventNames[e->kind])) {
        return;
    }
    PushEvent(L, e);
    ref = luaL_ref(L, LUA_REGISTRYINDEX);
    scope = ModLua_EnterAudioScope(MOD_LUA_SCOPE_AUDIO_EVENT);
    ModLua_Fire(kEventNames[e->kind], "R", ref);
    ModLua_LeaveAudioScope(scope);
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
}

int ModAudioHook_Condition(int condition, const ModAudioEvent *e)
{
    lua_State *L = ModLua_State();
    int scope, result;
    bool32 ok;
    if (L == NULL || L != sConditionVm || condition < 0 || condition >= MAX_CONDITIONS || !sConditions[condition].used) {
        return -1;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, sConditions[condition].ref);
    PushEvent(L, e);
    scope = ModLua_EnterAudioScope(MOD_LUA_SCOPE_AUDIO_CONDITION);
    ok = ModLua_PCall(sConditions[condition].mod, 1, 1, "sa3.audio.replace: when");
    ModLua_LeaveAudioScope(scope);
    if (!ok) {
        return -1;
    }
    result = lua_toboolean(L, -1) ? 1 : 0;
    lua_pop(L, 1);
    return result;
}

/* ---------- sa3.audio.player (mod_audio.h, "the four sequencer players") ---------- */

#define MT_AUDIO_PLAYER "sa3.audio.player"

static int CheckPlayer(lua_State *L, int idx) { return *(int *)luaL_checkudata(L, idx, MT_AUDIO_PLAYER); }

static float PlayerSeconds(lua_State *L, int idx, const char *fn)
{
    lua_Number n = luaL_checknumber(L, idx);
    if (!(n >= 0.0 && n <= 600.0)) {
        luaL_error(L, "%s: a fade is 0 to 600 seconds, got %f", fn, (double)n);
    }
    return (float)n;
}

static int Player_Stop(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    DenyInCondition(L, "player:stop");
    ModAudio_PlayerStop(player);
    return 0;
}

static int Player_Pause(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    DenyInCondition(L, "player:pause");
    ModAudio_PlayerPause(player);
    return 0;
}

static int Player_Resume(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    DenyInCondition(L, "player:resume");
    ModAudio_PlayerContinue(player);
    return 0;
}

static int Player_FadeOut(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    float seconds = PlayerSeconds(L, 2, "player:fade_out");
    DenyInCondition(L, "player:fade_out");
    ModAudio_PlayerFade(player, seconds, FALSE);
    return 0;
}

static int Player_FadeIn(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    float seconds = PlayerSeconds(L, 2, "player:fade_in");
    DenyInCondition(L, "player:fade_in");
    ModAudio_PlayerFade(player, seconds, TRUE);
    return 0;
}

/* player:play(cue) -> true when something started */
static int Player_Play(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    int cue = ModLuaAudio_CheckCue(L, 2, "player:play");
    ModAudioSource source;
    bool32 ok;
    DenyInCondition(L, "player:play");
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    ok = ModAudio_PlayerPlay(player, cue);
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

/* Reads: name, song, playing, paused, tempo, bpm, volume, pan, pitch, tracks, priority; the methods. */
static int Player_Index(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    const char *key = lua_tostring(L, 2);
    ModAudioPlayerState st;
    if (key == NULL || !ModAudio_GetPlayer(player, &st)) {
        lua_pushnil(L);
    } else if (strcmp(key, "name") == 0) {
        lua_pushstring(L, ModAudio_PlayerName(player));
    } else if (strcmp(key, "song") == 0) {
        const char *name = ModAudio_CueName(st.cue);
        if (name != NULL) {
            lua_pushstring(L, name);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(key, "playing") == 0) {
        lua_pushboolean(L, st.playing);
    } else if (strcmp(key, "paused") == 0) {
        lua_pushboolean(L, st.paused);
    } else if (strcmp(key, "tempo") == 0) {
        lua_pushnumber(L, (lua_Number)st.tempo);
    } else if (strcmp(key, "bpm") == 0) {
        lua_pushinteger(L, st.bpm);
    } else if (strcmp(key, "volume") == 0) {
        lua_pushnumber(L, (lua_Number)st.volume);
    } else if (strcmp(key, "pan") == 0) {
        lua_pushnumber(L, (lua_Number)st.pan);
    } else if (strcmp(key, "pitch") == 0) {
        lua_pushnumber(L, (lua_Number)st.pitch);
    } else if (strcmp(key, "tracks") == 0) {
        lua_pushinteger(L, st.tracks);
    } else if (strcmp(key, "priority") == 0) {
        lua_pushinteger(L, st.priority);
    } else {
        lua_pushvalue(L, 2);
        lua_rawget(L, lua_upvalueindex(1)); /* the methods */
    }
    return 1;
}

/* Writes: tempo (0.25 .. 4), volume (0 .. 1), pan (-1 .. 1), pitch (semitones, -127 .. 127), paused. */
static int Player_NewIndex(lua_State *L)
{
    int player = CheckPlayer(L, 1);
    const char *key = luaL_checkstring(L, 2);
    lua_Number v;
    DenyInCondition(L, "a write to sa3.audio.player");
    if (strcmp(key, "paused") == 0) {
        if (!lua_isboolean(L, 3)) {
            return luaL_error(L, "sa3.audio.player(\"%s\").paused must be true or false", ModAudio_PlayerName(player));
        }
        if (lua_toboolean(L, 3)) {
            ModAudio_PlayerPause(player);
        } else {
            ModAudio_PlayerContinue(player);
        }
        return 0;
    }
    if (strcmp(key, "tempo") != 0 && strcmp(key, "volume") != 0 && strcmp(key, "pan") != 0 && strcmp(key, "pitch") != 0) {
        return luaL_error(L, "sa3.audio.player has tempo, volume, pan, pitch and paused to set; '%s' is not one of them", key);
    }
    if (lua_type(L, 3) != LUA_TNUMBER) {
        return luaL_error(L, "sa3.audio.player(\"%s\").%s must be a number, got %s", ModAudio_PlayerName(player), key, luaL_typename(L, 3));
    }
    v = lua_tonumber(L, 3);
    if (strcmp(key, "tempo") == 0) {
        if (!(v >= 0.25 && v <= 4.0)) {
            return luaL_error(L, "sa3.audio.player(...).tempo is 0.25 to 4, got %f", (double)v);
        }
        ModAudio_PlayerSetTempo(player, (float)v);
    } else if (strcmp(key, "volume") == 0) {
        if (!(v >= 0.0 && v <= 1.0)) {
            return luaL_error(L, "sa3.audio.player(...).volume is 0 to 1, got %f", (double)v);
        }
        ModAudio_PlayerSetVolume(player, (float)v);
    } else if (strcmp(key, "pan") == 0) {
        if (!(v >= -1.0 && v <= 1.0)) {
            return luaL_error(L, "sa3.audio.player(...).pan is -1 to 1, got %f", (double)v);
        }
        ModAudio_PlayerSetPan(player, (float)v);
    } else {
        if (!(v >= -127.0 && v <= 127.0)) {
            return luaL_error(L, "sa3.audio.player(...).pitch is -127 to 127 semitones, got %f", (double)v);
        }
        ModAudio_PlayerSetPitch(player, (float)v);
    }
    return 0;
}

/* sa3.audio.player("bgm" | "se1" | "se2" | "se3") -> the player */
static int Audio_Player(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    for (int p = 0; p < 4; p++) {
        if (strcmp(name, ModAudio_PlayerName(p)) == 0) {
            int *slot = (int *)lua_newuserdatauv(L, sizeof(int), 0);
            *slot = p;
            luaL_setmetatable(L, MT_AUDIO_PLAYER);
            return 1;
        }
    }
    return luaL_error(L, "sa3.audio.player: '%s' is not a player of the sequencer (\"bgm\", \"se1\", \"se2\", \"se3\")", name);
}

void ModLuaAudio_Install(lua_State *L)
{
    static const luaL_Reg kAudio[] = {
        { "play_song", Audio_PlaySong }, { "stop_song", Audio_StopSong }, { "stop_all", Audio_StopAll },
        { "get", Audio_Get },            { "list", Audio_List },          { "register", Audio_Register },
        { "unregister", Audio_Unregister }, { "play", Audio_Play },       { "stop", Audio_Stop },
        { "is_playing", Audio_IsPlaying }, { "bus", Audio_Bus },          { "replace", Audio_Replace },
        { "restore", Audio_Restore },    { "player", Audio_Player },      { "memory", Audio_Memory },
        { NULL, NULL },
    };
    /* a new VM: the conditions of the one before went with it */
    memset(sConditions, 0, sizeof(sConditions));
    sConditionVm = L;
    static const luaL_Reg kHandleMeta[] = { { "__index", Handle_Index }, { "__newindex", Handle_NewIndex }, { NULL, NULL } };
    static const luaL_Reg kBusMeta[] = { { "__index", Bus_Index }, { "__newindex", Bus_NewIndex }, { NULL, NULL } };
    luaL_newmetatable(L, MT_AUDIO_HANDLE);
    luaL_setfuncs(L, kHandleMeta, 0);
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newmetatable(L, MT_AUDIO_BUS);
    luaL_setfuncs(L, kBusMeta, 0);
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    {
        static const luaL_Reg kPlayerMethods[] = {
            { "stop", Player_Stop }, { "pause", Player_Pause }, { "resume", Player_Resume }, { "fade_out", Player_FadeOut },
            { "fade_in", Player_FadeIn }, { "play", Player_Play }, { NULL, NULL },
        };
        luaL_newmetatable(L, MT_AUDIO_PLAYER);
        luaL_newlib(L, kPlayerMethods);
        lua_pushcclosure(L, Player_Index, 1);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, Player_NewIndex);
        lua_setfield(L, -2, "__newindex");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
        lua_pop(L, 1);
    }
    static const luaL_Reg kCuesMeta[] = {
        { "__index", Cues_Index }, { "__newindex", Cues_NewIndex }, { "__len", Cues_Len }, { "__pairs", Cues_Pairs }, { NULL, NULL },
    };
    luaL_newlib(L, kAudio);
    lua_newtable(L); /* sa3.audio.cues */
    luaL_newlib(L, kCuesMeta);
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
    lua_setfield(L, -2, "cues");
    PushBus(L, MOD_AUDIO_BUS_MASTER);
    lua_setfield(L, -2, "master");
    {
        /* sa3.audio.music: an empty table whose reads and writes go through its metatable */
        static const luaL_Reg kMusic[] = {
            { "play", Music_Play },     { "stop", Music_Stop }, { "current", Music_Current }, { "pause", Music_Pause },
            { "resume", Music_Resume }, { "push", Music_Push }, { "pop", Music_Pop },         { NULL, NULL },
        };
        lua_newtable(L);
        lua_createtable(L, 0, 3);
        luaL_newlib(L, kMusic);
        lua_pushcclosure(L, Music_Index, 1);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, Music_NewIndex);
        lua_setfield(L, -2, "__newindex");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
        lua_setmetatable(L, -2);
        lua_setfield(L, -2, "music");
    }
    lua_setfield(L, -2, "audio");
}
