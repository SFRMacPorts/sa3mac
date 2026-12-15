#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "global.h"
#include "lauxlib.h"
#include "lua.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"

/* sa3.audio: the Lua face of the cue registry (mod_audio.c). AUDIO_PLAN.md Section 3.3. */

int ModLuaAudio_CheckCue(lua_State *L, int idx, const char *what)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *name = lua_tostring(L, idx);
        int cue = ModAudio_FindCue(name);
        if (cue == MOD_AUDIO_NO_CUE || !Content_Exists(&gContentSounds, name)) {
            return luaL_error(L, "%s: there is no sound cue '%s'", what, name);
        }
        return cue;
    }
    return luaL_error(L, "%s: a sound cue is named by its id (a string), got %s", what, luaL_typename(L, idx));
}

s32 ModLuaAudio_SoundValue(lua_State *L, int idx, const char *what)
{
    idx = lua_absindex(L, idx);
    if (lua_isnil(L, idx)) {
        return MOD_SOUND_ABSENT;
    }
    if (lua_isboolean(L, idx)) {
        if (lua_toboolean(L, idx)) {
            luaL_error(L, "%s: a sound cue is its id; false means no sound", what);
        }
        return 0;
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        /* an id that is not a cue yet is reserved: a later content folder may add it */
        int found = ModAudio_FindCue(lua_tostring(L, idx));
        if (found != MOD_AUDIO_NO_CUE && !Content_Exists(&gContentSounds, lua_tostring(L, idx))) {
            luaL_error(L, "%s: '%s' is not a sound cue's id (that cue's id is '%s')", what, lua_tostring(L, idx),
                       ModAudio_CueName(found) ? ModAudio_CueName(found) : "?");
        }
        int cue = ModAudio_ReserveCue(lua_tostring(L, idx), ModLua_CurrentMod(), what);
        if (cue == MOD_AUDIO_NO_CUE) {
            luaL_error(L, "%s: '%s' cannot be the id of a sound cue", what, lua_tostring(L, idx));
        }
        return cue;
    }
    return luaL_error(L, "%s: a sound cue is its id (a string), or false for no sound; got %s", what, luaL_typename(L, idx));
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
                    luaL_error(L, "%s: at most %d entries", what, (int)GROW_LIST_CEILING);
                }
                lua_pop(L, 1);
            }
        } else if (ev >= 0) {
            s32 v = ModLuaAudio_SoundValue(L, -1, what);
            if (v != MOD_SOUND_ABSENT && !ModSoundTable_Set(t, ev, v)) {
                luaL_error(L, "%s: out of memory", what);
            }
        } else {
            s32 v = ModLuaAudio_SoundValue(L, -1, what);
            if (other == NULL || !other(L, name, v, ud)) {
                char known[2048];
                size_t n = 0;
                known[0] = '\0';
                for (int i = 0; i < ModAudio_PlayerEventCount() && n < sizeof(known); i++) {
                    n += (size_t)snprintf(known + n, sizeof(known) - n, "%s%s", i ? ", " : "", ModAudio_PlayerEventName(i));
                }
                luaL_error(L, "%s: '%s' is not a player sound event (events: %s)", where, name, known);
            }
        }
        lua_pop(L, 1);
    }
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

/* A loop point of a sound cue's definition: a number >= 0, or -1 when the field is not there. */
static double OptLoopPoint(lua_State *L, int defIdx, const char *fn, const char *field)
{
    double value = -1.0;
    lua_getfield(L, defIdx, field);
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

/* A file a cue's definition names: in the folder that is loading, else (a field another folder
 * wrote, kept by overwrite) in the earlier folders, newest first. */
static u8 *ReadCueFile(const char *modId, const char *file, size_t *size)
{
    u8 *data = ModLoader_ReadModFile(modId, file, size);
    for (int folder = Content_CurrentFolder() - 1; data == NULL && folder >= 0; folder--) {
        data = ModLoader_ReadModFile(Content_FolderName(folder), file, size);
    }
    return data;
}

/* A sound file cue's definition (sa3.audio.add(id, { file=, stream=, bus=, player=, volume=, pitch_variance=, max_instances=, priority=,
 *                          loop=, loop_start=, loop_end=  (seconds)  or  loop_start_samples=, loop_end_samples=,
 *                          speed_up = "tempo" | "stretch" | "none" | { cue = "other" } })
 * -> true, or nil and a message when the file cannot be used (the cue then exists and is silent).
 * The file is read through the mod loader: from the archive itself when the mod is a .zip, or from vanilla/. */
static int RegisterCue(lua_State *L, int defIdx, const char *id, int mod, const char *modId, char *msg, size_t msgSize)
{
    static const char *const fn = "cue";
    const char *file;
    char err[512] = "";
    ModAudioCueDef def;
    double seconds[2], samples[2];
    size_t size = 0;
    u8 *data;
    int result;
    ModAudio_DefaultCueDef(&def);
    lua_getfield(L, defIdx, "stream");
    if (!lua_isnil(L, -1) && !lua_isboolean(L, -1)) {
        return luaL_error(L, "%s '%s': stream must be true or false", fn, id);
    }
    def.stream = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "file");
    if (lua_type(L, -1) != LUA_TSTRING) {
        return luaL_error(L, "%s '%s': file is the path of a sound file in the folder (.wav, .ogg, .aif)", fn, id);
    }
    file = lua_tostring(L, -1); /* stays on the stack until the end */
    lua_getfield(L, defIdx, "bus");
    def.bus = OptBus(L, fn, def.stream ? MOD_AUDIO_BUS_MUSIC : def.bus);
    lua_getfield(L, defIdx, "player");
    if (!lua_isnil(L, -1)) {
        const char *name = (lua_type(L, -1) == LUA_TSTRING) ? lua_tostring(L, -1) : "";
        for (int p = 0; p < 4; p++) {
            if (strcmp(name, ModAudio_PlayerName(p)) == 0) {
                def.player = p;
            }
        }
        if (def.player < 0) {
            return luaL_error(L, "%s '%s': player must be \"bgm\", \"se1\", \"se2\" or \"se3\"", fn, id);
        }
    }
    lua_pop(L, 1);
    def.volume = OptNumberField(L, defIdx, fn, "volume", def.volume, 0.0f, 4.0f);
    def.pitchVariance = OptNumberField(L, defIdx, fn, "pitch_variance", def.pitchVariance, 0.0f, 1.0f);
    def.maxInstances = (int)OptNumberField(L, defIdx, fn, "max_instances", (float)def.maxInstances, 1.0f, (float)MOD_AUDIO_VOICE_CEILING);
    def.priority = (int)OptNumberField(L, defIdx, fn, "priority", (float)def.priority, 0.0f, 255.0f);
    lua_getfield(L, defIdx, "loop");
    if (!lua_isnil(L, -1)) {
        if (!lua_isboolean(L, -1)) {
            return luaL_error(L, "%s '%s': loop must be true or false", fn, id);
        }
        def.loop = lua_toboolean(L, -1) ? MOD_AUDIO_LOOP_ON : MOD_AUDIO_LOOP_OFF;
    }
    lua_pop(L, 1);
    seconds[0] = OptLoopPoint(L, defIdx, fn, "loop_start");
    seconds[1] = OptLoopPoint(L, defIdx, fn, "loop_end");
    samples[0] = OptLoopPoint(L, defIdx, fn, "loop_start_samples");
    samples[1] = OptLoopPoint(L, defIdx, fn, "loop_end_samples");
    if ((seconds[0] >= 0.0 || seconds[1] >= 0.0) && (samples[0] >= 0.0 || samples[1] >= 0.0)) {
        return luaL_error(L, "%s '%s': give the loop points in seconds (loop_start, loop_end) or in sample frames "
                             "(loop_start_samples, loop_end_samples), not both",
                          fn, id);
    }
    if (samples[0] >= 0.0 || samples[1] >= 0.0) {
        def.loopInFrames = TRUE;
        def.loopStart = samples[0];
        def.loopEnd = samples[1];
    } else {
        def.loopStart = seconds[0];
        def.loopEnd = seconds[1];
    }
    lua_getfield(L, defIdx, "speed_up"); /* stays on the stack: def.speedCue points into it */
    if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "tempo") == 0) {
        def.speedUp = MOD_AUDIO_SPEED_TEMPO;
    } else if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "stretch") == 0) {
        def.speedUp = MOD_AUDIO_SPEED_STRETCH;
    } else if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "none") == 0) {
        def.speedUp = MOD_AUDIO_SPEED_NONE;
    } else if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "cue");
        if (lua_type(L, -1) != LUA_TSTRING) {
            return luaL_error(L, "%s '%s': speed_up = { cue = ... } needs the name of a cue", fn, id);
        }
        def.speedUp = MOD_AUDIO_SPEED_CUE;
        def.speedCue = lua_tostring(L, -1);
    } else if (!lua_isnil(L, -1)) {
        return luaL_error(L, "%s '%s': speed_up must be \"tempo\", \"stretch\", \"none\" or { cue = \"...\" }", fn, id);
    }
    data = ReadCueFile(modId, file, &size);
    result = ModAudio_RegisterData(mod, modId, id, data, size, file, &def, err, sizeof(err));
    if (result < 0) {
        return luaL_error(L, "%s", err);
    }
    snprintf(msg, msgSize, "%s", result == 0 ? err : "");
    return result;
}

/* ---------- the sound cue registry (sa3.audio) ---------- */

static const char *FolderId(void) { return Content_FolderName(Content_CurrentFolder()); }

/* The cue's sound from its definition, under `name`: logs a sound that cannot be used (the cue
 * then exists and is silent, as a missing file always left it). */
static void BuildCue(lua_State *L, int defIdx, const char *name, const char *id)
{
    char msg[600];
    int mod = ModLua_CurrentMod();
    if (RegisterCue(L, defIdx, name, mod, FolderId(), msg, sizeof(msg)) == 0) {
        ModLua_LogLevel(mod, MOD_LOG_WARN, "sound cue '%s': %s; it is silent", id, msg);
    }
}

static bool32 SoundsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    int from;
    (void)file;
    if (lua_type(L, defIdx) == LUA_TSTRING) {
        /* a sound file of the folder (cues/<id as a path>.wav): its own definition */
        lua_createtable(L, 0, 1);
        lua_pushvalue(L, defIdx);
        lua_setfield(L, -2, "file");
        defIdx = lua_gettop(L);
    }
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a sound cue is a table { file = ..., bus = ... } or { same_as = cue }");
        return FALSE;
    }
    lua_getfield(L, defIdx, "same_as");
    if (!lua_isnil(L, -1)) {
        int to;
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            snprintf(err, errSize, "same_as is the id of the cue that plays in its place");
            return FALSE;
        }
        if (mode == CONTENT_ADD) {
            lua_pop(L, 1);
            snprintf(err, errSize, "same_as makes a cue play another in its place: replace or overwrite a cue with it");
            return FALSE;
        }
        from = ModAudio_FindCue(id);
        to = (int)ModLuaAudio_SoundValue(L, -1, "same_as");
        lua_pop(L, 1);
        if (to == from) {
            snprintf(err, errSize, "a cue cannot play itself in its place");
            return FALSE;
        }
        ModAudio_Restore(FolderId(), from);
        return ModAudio_Replace(FolderId(), from, to);
    }
    lua_pop(L, 1);
    if (mode == CONTENT_ADD) {
        BuildCue(L, defIdx, id, id);
        return TRUE;
    }
    from = ModAudio_FindCue(id);
    lua_getfield(L, defIdx, "file");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "a sound cue needs a file or same_as");
        return FALSE;
    }
    lua_pop(L, 1);
    {
        /* the new sound is a cue of its own, which plays wherever this one is started */
        char hidden[160];
        int to;
        snprintf(hidden, sizeof(hidden), "%s@%s", id, FolderId());
        BuildCue(L, defIdx, hidden, id);
        to = ModAudio_FindCueOrReserved(hidden);
        ModAudio_Restore(FolderId(), from);
        if (to == MOD_AUDIO_NO_CUE || !ModAudio_Replace(FolderId(), from, to)) {
            snprintf(err, errSize, "out of memory");
            return FALSE;
        }
    }
    return TRUE;
}

static void SoundsDisable(const char *id)
{
    int cue = ModAudio_FindCue(id), plays = ModAudio_Resolve(cue);
    const char *name = ModAudio_CueName(plays);
    size_t n = strlen(id);
    if (plays != cue && name != NULL && strncmp(name, id, n) == 0 && name[n] == '@') {
        ModAudio_Disable(plays); /* its new sound from replace or overwrite goes with it */
    }
    ModAudio_Disable(cue);
}

/* A song of the game's: its bus and player. */
static bool32 SoundsPushDef(lua_State *L, const char *id)
{
    ModAudioCueInfo info;
    int cue = ModAudio_FindCue(id);
    if (cue == MOD_AUDIO_NO_CUE || !ModAudio_GetCueInfo(cue, &info)) {
        return FALSE;
    }
    lua_createtable(L, 0, 2);
    lua_pushstring(L, ModAudio_BusName(info.bus));
    lua_setfield(L, -2, "bus");
    if (ModAudio_PlayerName(info.player) != NULL) {
        lua_pushstring(L, ModAudio_PlayerName(info.player));
        lua_setfield(L, -2, "player");
    }
    return TRUE;
}

/* info(id).sound: what plays when the cue starts, as the mixer has it. */
static void SoundsFacts(lua_State *L, const char *id, int infoIdx)
{
    ModAudioCueInfo info;
    int cue = ModAudio_FindCue(id), plays;
    if (cue == MOD_AUDIO_NO_CUE) {
        return;
    }
    plays = ModAudio_IsDisabled(cue) ? cue : ModAudio_Resolve(cue);
    if (!ModAudio_GetCueInfo(plays, &info)) {
        return;
    }
    lua_createtable(L, 0, 16);
    if (plays != cue && strchr(info.name, '@') == NULL) {
        lua_pushstring(L, info.name); /* same_as: another cue plays in its place */
        lua_setfield(L, -2, "plays");
    }
    if (info.kind == MOD_AUDIO_KIND_SAMPLE || info.kind == MOD_AUDIO_KIND_STREAM) {
        lua_pushstring(L, (info.file != NULL) ? info.file : "");
        lua_setfield(L, -2, "file");
        lua_pushboolean(L, info.kind == MOD_AUDIO_KIND_STREAM);
        lua_setfield(L, -2, "stream");
        lua_pushboolean(L, info.loops);
        lua_setfield(L, -2, "loop");
        if (info.speedUp == MOD_AUDIO_SPEED_CUE) {
            lua_createtable(L, 0, 1);
            lua_pushstring(L, (info.speedCue != NULL) ? info.speedCue : "");
            lua_setfield(L, -2, "cue");
        } else if (info.speedUp == MOD_AUDIO_SPEED_STRETCH) {
            lua_pushstring(L, "stretch");
        } else {
            lua_pushstring(L, (info.speedUp == MOD_AUDIO_SPEED_TEMPO) ? "tempo" : "none");
        }
        lua_setfield(L, -2, "speed_up");
        lua_pushnumber(L, (lua_Number)info.volume);
        lua_setfield(L, -2, "volume");
        lua_pushnumber(L, (lua_Number)info.pitchVariance);
        lua_setfield(L, -2, "pitch_variance");
        lua_pushinteger(L, info.maxInstances);
        lua_setfield(L, -2, "max_instances");
        lua_pushinteger(L, info.priority);
        lua_setfield(L, -2, "priority");
        if (info.error != NULL) {
            lua_pushstring(L, info.error);
            lua_setfield(L, -2, "error");
        } else {
            lua_pushinteger(L, (lua_Integer)info.frames);
            lua_setfield(L, -2, "frames");
            lua_pushinteger(L, (lua_Integer)info.rate);
            lua_setfield(L, -2, "rate");
            lua_pushinteger(L, info.channels);
            lua_setfield(L, -2, "channels");
            lua_pushnumber(L, (lua_Number)info.frames / (lua_Number)info.rate);
            lua_setfield(L, -2, "duration");
            lua_pushinteger(L, (lua_Integer)info.loopStart);
            lua_setfield(L, -2, "loop_start_samples");
            lua_pushinteger(L, (lua_Integer)info.loopEnd);
            lua_setfield(L, -2, "loop_end_samples");
            lua_pushnumber(L, (lua_Number)info.loopStart / (lua_Number)info.rate);
            lua_setfield(L, -2, "loop_start");
            lua_pushnumber(L, (lua_Number)info.loopEnd / (lua_Number)info.rate);
            lua_setfield(L, -2, "loop_end");
        }
    }
    lua_pushstring(L, ModAudio_KindName(info.kind));
    lua_setfield(L, -2, "kind");
    lua_pushstring(L, ModAudio_BusName(info.bus));
    lua_setfield(L, -2, "bus");
    if (ModAudio_PlayerName(info.player) != NULL) {
        lua_pushstring(L, ModAudio_PlayerName(info.player));
        lua_setfield(L, -2, "player");
    }
    lua_pushboolean(L, ModAudio_IsDisabled(cue) || !ModAudio_CuePlayable(plays));
    lua_setfield(L, -2, "silent");
    lua_setfield(L, infoIdx, "sound");
}

const ContentKind gContentSounds = { "audio", "sound cue", SoundsApply, SoundsDisable, SoundsPushDef, NULL, FALSE, FALSE, SoundsFacts };

/* Vanilla cues register directly from vanilla/cues/ in ModLua_LoadVanilla(). */
void ModLuaAudio_RecordGame(void) {}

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

static void ParsePlayOpts(lua_State *L, int idx, const char *fn, ModAudioPlayOpts *opts)
{
    if (lua_isnoneornil(L, idx)) {
        return;
    }
    luaL_checktype(L, idx, LUA_TTABLE);
    opts->volume = OptNumberField(L, idx, fn, "volume", opts->volume, 0.0f, 4.0f);
    opts->pan = OptNumberField(L, idx, fn, "pan", opts->pan, -1.0f, 1.0f);
    opts->pitch = OptNumberField(L, idx, fn, "pitch", opts->pitch, 0.25f, 4.0f);
    opts->fadeIn = OptNumberField(L, idx, fn, "fade_in", opts->fadeIn, 0.0f, 600.0f);
    opts->delay = OptNumberField(L, idx, fn, "delay", opts->delay, 0.0f, 600.0f);
    opts->minDist = OptNumberField(L, idx, fn, "min_distance", opts->minDist, 0.0f, 65535.0f);
    opts->maxDist = OptNumberField(L, idx, fn, "max_distance", opts->maxDist, 0.0f, 65535.0f);
    lua_getfield(L, idx, "loop"); /* true: loop; false: once, even a cue that loops by itself; left out: as the cue says */
    if (!lua_isnil(L, -1)) {
        opts->loop = lua_toboolean(L, -1) ? TRUE : FALSE;
        opts->noLoop = (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    lua_getfield(L, idx, "ambient");
    if (!lua_isnil(L, -1)) {
        opts->ambient = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    lua_getfield(L, idx, "bus");
    opts->bus = OptBus(L, fn, opts->bus);
    lua_getfield(L, idx, "position");
    if (!lua_isnil(L, -1)) {
        lua_Number px, py;
        int ok = 0;
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s: position must be { x, y } or { x = ..., y = ... }", fn);
        }
        lua_rawgeti(L, -1, 1);
        lua_rawgeti(L, -2, 2);
        if (lua_type(L, -2) == LUA_TNUMBER && lua_type(L, -1) == LUA_TNUMBER) {
            px = lua_tonumber(L, -2);
            py = lua_tonumber(L, -1);
            ok = 1;
        }
        lua_pop(L, 2);
        if (!ok) {
            lua_getfield(L, -1, "x");
            lua_getfield(L, -2, "y");
            if (lua_type(L, -2) == LUA_TNUMBER && lua_type(L, -1) == LUA_TNUMBER) {
                px = lua_tonumber(L, -2);
                py = lua_tonumber(L, -1);
                ok = 1;
            }
            lua_pop(L, 2);
        }
        if (!ok) {
            luaL_error(L, "%s: position must be { x, y } or { x = ..., y = ... }", fn);
        }
        opts->positional = TRUE;
        opts->x = (float)px;
        opts->y = (float)py;
    }
    lua_pop(L, 1);
}

/* sa3.audio.play(cue, { volume=, pan=, pitch=, loop=, bus=, fade_in=, delay=, position={x,y}, min_distance=, max_distance=, ambient= }) -> handle */
static int Audio_Play(lua_State *L)
{
    static const char *const fn = "sa3.audio.play";
    int cue = ModLuaAudio_CheckCue(L, 1, fn);
    ModAudioPlayOpts opts;
    LuaAudioHandle *h;
    ModAudioSource source;
    ModAudio_DefaultPlayOpts(&opts);
    ParsePlayOpts(L, 2, fn, &opts);
    h = (LuaAudioHandle *)lua_newuserdatauv(L, sizeof(LuaAudioHandle), 0);
    h->cue = cue;
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA); /* "audio_play" reports e.source = "lua" */
    h->handle = ModAudio_Play(cue, &opts);
    ModAudio_SetSource(source);
    luaL_setmetatable(L, MT_AUDIO_HANDLE);
    return 1;
}

/* sa3.audio.play_ambient(cue [, opts]) -> handle (stage-scoped ambient loop) */
static int Audio_PlayAmbient(lua_State *L)
{
    static const char *const fn = "sa3.audio.play_ambient";
    int cue = ModLuaAudio_CheckCue(L, 1, fn);
    ModAudioPlayOpts opts;
    LuaAudioHandle *h;
    ModAudioSource source;
    ModAudio_DefaultPlayOpts(&opts);
    opts.ambient = TRUE;
    opts.loop = TRUE;
    ParsePlayOpts(L, 2, fn, &opts);
    h = (LuaAudioHandle *)lua_newuserdatauv(L, sizeof(LuaAudioHandle), 0);
    h->cue = cue;
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    h->handle = ModAudio_PlayAmbientLoop(cue, &opts);
    ModAudio_SetSource(source);
    luaL_setmetatable(L, MT_AUDIO_HANDLE);
    return 1;
}

/* sa3.audio.play_positional(cue, x, y [, opts]) -> handle (stage-scoped positional loop) */
static int Audio_PlayPositional(lua_State *L)
{
    static const char *const fn = "sa3.audio.play_positional";
    int cue = ModLuaAudio_CheckCue(L, 1, fn);
    float x = (float)luaL_checknumber(L, 2);
    float y = (float)luaL_checknumber(L, 3);
    ModAudioPlayOpts opts;
    LuaAudioHandle *h;
    ModAudioSource source;
    ModAudio_DefaultPlayOpts(&opts);
    opts.positional = TRUE;
    opts.ambient = TRUE;
    opts.loop = TRUE;
    opts.x = x;
    opts.y = y;
    ParsePlayOpts(L, 4, fn, &opts);
    h = (LuaAudioHandle *)lua_newuserdatauv(L, sizeof(LuaAudioHandle), 0);
    h->cue = cue;
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    h->handle = ModAudio_PlayAmbientLoop(cue, &opts);
    ModAudio_SetSource(source);
    luaL_setmetatable(L, MT_AUDIO_HANDLE);
    return 1;
}

/* sa3.audio.stop_stage_loops([fade]) */
static int Audio_StopStageLoops(lua_State *L)
{
    ModAudio_StopStageLoops(OptSeconds(L, 1, "sa3.audio.stop_stage_loops"));
    return 0;
}

/* sa3.audio.stage_loop_count() -> integer */
static int Audio_StageLoopCount(lua_State *L)
{
    lua_pushinteger(L, ModAudio_StageLoopCount());
    return 1;
}

static int Handle_Stop(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    ModAudio_HandleStop(h->handle, OptSeconds(L, 2, "handle:stop"));
    return 0;
}

static int Handle_Pause(lua_State *L)
{
    ModAudio_HandlePause(((LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE))->handle);
    return 0;
}

static int Handle_Resume(lua_State *L)
{
    ModAudio_HandleResume(((LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE))->handle);
    return 0;
}

static int Handle_SetPosition(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    float x = (float)luaL_checknumber(L, 2);
    float y = (float)luaL_checknumber(L, 3);
    ModAudio_HandleSetPosition(h->handle, x, y);
    return 0;
}

static int Handle_GetPosition(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    float x = 0.0f, y = 0.0f;
    if (!ModAudio_HandleGetPosition(h->handle, &x, &y)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)x);
    lua_pushnumber(L, (lua_Number)y);
    return 2;
}

static int Handle_SetRange(lua_State *L)
{
    LuaAudioHandle *h = (LuaAudioHandle *)luaL_checkudata(L, 1, MT_AUDIO_HANDLE);
    float minD = (float)luaL_checknumber(L, 2);
    float maxD = (float)luaL_checknumber(L, 3);
    if (minD < 0.0f || maxD < 0.0f) {
        return luaL_error(L, "handle:set_range: distances must be >= 0");
    }
    ModAudio_HandleSetRange(h->handle, minD, maxD);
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
    } else if (strcmp(key, "set_position") == 0) {
        lua_pushcfunction(L, Handle_SetPosition);
    } else if (strcmp(key, "get_position") == 0) {
        lua_pushcfunction(L, Handle_GetPosition);
    } else if (strcmp(key, "set_range") == 0) {
        lua_pushcfunction(L, Handle_SetRange);
    } else if (strcmp(key, "playing") == 0) {
        lua_pushboolean(L, ModAudio_HandlePlaying(h->handle));
    } else if (strcmp(key, "time") == 0) {
        lua_pushnumber(L, (lua_Number)ModAudio_HandleTime(h->handle));
    } else if (strcmp(key, "cue") == 0) {
        lua_pushstring(L, ModAudio_CueName(h->cue)); /* nil once the cue is gone */
    } else if (strcmp(key, "positional") == 0) {
        lua_pushboolean(L, ModAudio_HandleGetPosition(h->handle, NULL, NULL));
    } else if (strcmp(key, "x") == 0 || strcmp(key, "y") == 0) {
        float px = 0.0f, py = 0.0f;
        if (ModAudio_HandleGetPosition(h->handle, &px, &py)) {
            lua_pushnumber(L, (lua_Number)(key[0] == 'x' ? px : py));
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(key, "spatial_pan") == 0 || strcmp(key, "spatial_gain") == 0) {
        float spPan = 0.0f, spGain = 0.0f;
        if (ModAudio_HandleGetSpatial(h->handle, &spPan, &spGain)) {
            lua_pushnumber(L, (lua_Number)(strcmp(key, "spatial_pan") == 0 ? spPan : spGain));
        } else {
            lua_pushnumber(L, 0.0);
        }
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
    int param;
    if (strcmp(key, "x") == 0 || strcmp(key, "y") == 0) {
        float px = 0.0f, py = 0.0f;
        float val = (float)luaL_checknumber(L, 3);
        ModAudio_HandleGetPosition(h->handle, &px, &py);
        if (key[0] == 'x') {
            px = val;
        } else {
            py = val;
        }
        ModAudio_HandleSetPosition(h->handle, px, py);
        return 0;
    }
    param = HandleParam(key);
    if (param < 0) {
        return luaL_error(L, "a sound handle has volume, pan and pitch (plus x and y) to set; '%s' is not one of them", key);
    }
    ModAudio_HandleSet(h->handle, param, (float)luaL_checknumber(L, 3)); /* clamped; nothing on a handle that is over */
    return 0;
}

/* sa3.audio.stop(cue_or_bus, fade) */
static int Audio_Stop(lua_State *L)
{
    float fade = OptSeconds(L, 2, "sa3.audio.stop");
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
    source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    ModAudio_Route(&cue, MOD_AUDIO_START, NULL);
    ModAudio_SetSource(source);
    return 0;
}

static int Audio_StopSong(lua_State *L)
{
    u16 cue = (u16)ModLuaAudio_CheckCue(L, 1, "sa3.audio.stop_song");
    ModAudio_Route(&cue, MOD_AUDIO_STOP, NULL);
    return 0;
}

static int Audio_StopAll(lua_State *L)
{
    (void)L;
    ModAudio_PlayerAllStop();
    ModAudio_StopAllVoices();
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
    ModAudio_MusicPause();
    return 0;
}

static int Music_Resume(lua_State *L)
{
    ModAudio_MusicResume();
    return 0;
}

/* music.push(cue) -> true; false when MOD_AUDIO_MUSIC_STACK cues are already pushed or it did not start */
static int Music_Push(lua_State *L)
{
    int cue = ModLuaAudio_CheckCue(L, 1, "sa3.audio.music.push");
    ModAudioSource source;
    bool32 ok;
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

/* ---------- events (mod_audio.h, "events") ---------- */

static const char *const kEventNames[MOD_AUDIO_EV_COUNT] = { "audio_play", "audio_stop", "music_change", "audio_loop" };

bool32 ModAudioHook_Listening(int kind) { return kind >= 0 && kind < MOD_AUDIO_EV_COUNT && ModLua_HasHooks(kEventNames[kind]); }

static void SetCueField(lua_State *L, int cue, const char *field)
{
    const char *name = ModAudio_CueName(cue);
    if (name != NULL) {
        lua_pushstring(L, name);
        lua_setfield(L, -2, field);
    }
}

static void PushEvent(lua_State *L, const ModAudioEvent *e)
{
    lua_createtable(L, 0, 6);
    SetCueField(L, e->cue, "cue");
    if (e->bus >= 0 && ModAudio_BusName((ModAudioBus)e->bus) != NULL) {
        lua_pushstring(L, ModAudio_BusName((ModAudioBus)e->bus));
        lua_setfield(L, -2, "bus");
    }
    switch (e->kind) {
        case MOD_AUDIO_EV_PLAY:
            lua_pushstring(L, (e->source == MOD_AUDIO_SOURCE_LUA) ? "lua" : "game");
            lua_setfield(L, -2, "source");
            SetCueField(L, e->requested, "requested");
            break;
        case MOD_AUDIO_EV_STOP:
            lua_pushstring(L, (e->reason == MOD_AUDIO_REASON_END) ? "end" : "stop");
            lua_setfield(L, -2, "reason");
            break;
        case MOD_AUDIO_EV_MUSIC:
            SetCueField(L, e->previous, "previous");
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
            if (lua_type(L, -1) == LUA_TSTRING && Content_Exists(&gContentSounds, lua_tostring(L, -1))) {
                cue = ModAudio_FindCue(lua_tostring(L, -1));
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

/* ---------- sa3.audio.stage: stage music, boss music & jingle cue routing (Step 4C) ---------- */

static void PushStageCueOrSilence(lua_State *L, int cue)
{
    if (cue == 0) {
        lua_pushboolean(L, 0);
    } else if (cue >= MOD_AUDIO_CUE_BASE) {
        const char *name = ModAudio_CueNameOrReserved(cue);
        if (name != NULL) {
            lua_pushstring(L, name);
        } else {
            lua_pushnil(L);
        }
    } else {
        lua_pushnil(L);
    }
}

static void ReadStageCueField(lua_State *L, int tblIdx, const char *where, const char *field, int *slot)
{
    s32 v = MOD_SOUND_ABSENT;
    ModLuaAudio_SoundField(L, tblIdx, where, field, &v);
    if (v != MOD_SOUND_ABSENT) {
        *slot = (int)v;
    }
}

/* sa3.audio.stage.set_cues(stage_id, { music=, boss_music=, boss_pinch_music=, drowning=, invincibility=,
 *                                      one_up=, act_clear=, act_clear_gold=, boss_clear=, boss_clear_gold= }) */
static int StageAudio_SetCues(lua_State *L)
{
    static const char *const fn = "sa3.audio.stage.set_cues";
    const char *stageId = luaL_checkstring(L, 1);
    ModAudioStageCues cues;
    if (stageId[0] == '\0') {
        return luaL_error(L, "%s: stage_id must not be empty", fn);
    }
    luaL_checktype(L, 2, LUA_TTABLE);
    ModAudio_DefaultStageCues(&cues);
    ReadStageCueField(L, 2, fn, "music", &cues.music);
    ReadStageCueField(L, 2, fn, "boss_music", &cues.bossMusic);
    ReadStageCueField(L, 2, fn, "boss_pinch_music", &cues.bossPinchMusic);
    for (int i = 0; i < MOD_STAGE_JINGLE_COUNT; i++) {
        ReadStageCueField(L, 2, fn, ModAudio_StageJingleName((ModAudioStageJingle)i), &cues.jingles[i]);
    }
    if (!ModAudio_SetStageCues(stageId, &cues)) {
        return luaL_error(L, "%s: failed to store stage cues for '%s'", fn, stageId);
    }
    return 0;
}

/* sa3.audio.stage.get_cues(stage_id) -> table or nil */
static int StageAudio_GetCues(lua_State *L)
{
    const char *stageId = luaL_checkstring(L, 1);
    ModAudioStageCues cues;
    if (!ModAudio_GetStageCues(stageId, &cues)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 3 + MOD_STAGE_JINGLE_COUNT);
    if (cues.music != MOD_AUDIO_NO_CUE) {
        PushStageCueOrSilence(L, cues.music);
        lua_setfield(L, -2, "music");
    }
    if (cues.bossMusic != MOD_AUDIO_NO_CUE) {
        PushStageCueOrSilence(L, cues.bossMusic);
        lua_setfield(L, -2, "boss_music");
    }
    if (cues.bossPinchMusic != MOD_AUDIO_NO_CUE) {
        PushStageCueOrSilence(L, cues.bossPinchMusic);
        lua_setfield(L, -2, "boss_pinch_music");
    }
    for (int i = 0; i < MOD_STAGE_JINGLE_COUNT; i++) {
        if (cues.jingles[i] != MOD_AUDIO_NO_CUE) {
            PushStageCueOrSilence(L, cues.jingles[i]);
            lua_setfield(L, -2, ModAudio_StageJingleName((ModAudioStageJingle)i));
        }
    }
    return 1;
}

/* sa3.audio.stage.set_active(stage_id or nil) */
static int StageAudio_SetActive(lua_State *L)
{
    if (lua_isnoneornil(L, 1)) {
        ModAudio_ClearActiveStage();
    } else {
        ModAudio_SetActiveStage(luaL_checkstring(L, 1));
    }
    return 0;
}

/* sa3.audio.stage.active() -> string or nil */
static int StageAudio_Active(lua_State *L)
{
    const char *id = ModAudio_ActiveStage();
    if (id != NULL) {
        lua_pushstring(L, id);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* sa3.audio.stage.music() -> cue name, false (silence), or nil */
static int StageAudio_Music(lua_State *L)
{
    PushStageCueOrSilence(L, ModAudio_StageMusicCue());
    return 1;
}

/* sa3.audio.stage.boss_music([pinch]) -> cue name, false (silence), or nil */
static int StageAudio_BossMusic(lua_State *L)
{
    bool32 pinch = lua_toboolean(L, 1) ? TRUE : FALSE;
    PushStageCueOrSilence(L, ModAudio_StageBossMusicCue(pinch));
    return 1;
}

static ModAudioStageJingle CheckStageJingle(lua_State *L, int idx, const char *fn)
{
    const char *name = luaL_checkstring(L, idx);
    int j = ModAudio_FindStageJingle(name);
    if (j < 0) {
        luaL_error(L, "%s: '%s' is not a stage jingle (\"drowning\", \"invincibility\", \"one_up\", \"act_clear\", \"act_clear_gold\", \"boss_clear\", \"boss_clear_gold\")",
                   fn, name);
    }
    return (ModAudioStageJingle)j;
}

/* sa3.audio.stage.jingle(name) -> cue name, false (silence), or nil */
static int StageAudio_Jingle(lua_State *L)
{
    ModAudioStageJingle j = CheckStageJingle(L, 1, "sa3.audio.stage.jingle");
    PushStageCueOrSilence(L, ModAudio_StageJingleCue(j));
    return 1;
}

/* sa3.audio.stage.play_boss_music([pinch]) -> bool */
static int StageAudio_PlayBossMusic(lua_State *L)
{
    bool32 pinch = lua_toboolean(L, 1) ? TRUE : FALSE;
    ModAudioSource source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    bool32 ok = ModAudio_PlayStageBossMusic(pinch);
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

/* sa3.audio.stage.play_jingle(name) -> bool */
static int StageAudio_PlayJingle(lua_State *L)
{
    ModAudioStageJingle j = CheckStageJingle(L, 1, "sa3.audio.stage.play_jingle");
    ModAudioSource source = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    bool32 ok = ModAudio_PlayStageJingle(j);
    ModAudio_SetSource(source);
    lua_pushboolean(L, ok);
    return 1;
}

static int Handle_Eq(lua_State *L)
{
    LuaAudioHandle *a = (LuaAudioHandle *)luaL_testudata(L, 1, MT_AUDIO_HANDLE);
    LuaAudioHandle *b = (LuaAudioHandle *)luaL_testudata(L, 2, MT_AUDIO_HANDLE);
    lua_pushboolean(L, (a != NULL && b != NULL && a->handle == b->handle && a->cue == b->cue) ? 1 : 0);
    return 1;
}

static int Bus_Eq(lua_State *L)
{
    int *a = (int *)luaL_testudata(L, 1, MT_AUDIO_BUS);
    int *b = (int *)luaL_testudata(L, 2, MT_AUDIO_BUS);
    lua_pushboolean(L, (a != NULL && b != NULL && *a == *b) ? 1 : 0);
    return 1;
}

void ModLuaAudio_Install(lua_State *L)
{
    static const luaL_Reg kAudio[] = {
        { "play_song", Audio_PlaySong },
        { "stop_song", Audio_StopSong },
        { "stop_all", Audio_StopAll },
        { "play", Audio_Play },
        { "play_ambient", Audio_PlayAmbient },
        { "play_positional", Audio_PlayPositional },
        { "stop_stage_loops", Audio_StopStageLoops },
        { "stage_loop_count", Audio_StageLoopCount },
        { "stop", Audio_Stop },
        { "is_playing", Audio_IsPlaying },
        { "bus", Audio_Bus },
        { "memory", Audio_Memory },
        { NULL, NULL },
    };
    static const luaL_Reg kStageAudio[] = {
        { "set_cues", StageAudio_SetCues },
        { "get_cues", StageAudio_GetCues },
        { "set_active", StageAudio_SetActive },
        { "active", StageAudio_Active },
        { "music", StageAudio_Music },
        { "boss_music", StageAudio_BossMusic },
        { "jingle", StageAudio_Jingle },
        { "play_boss_music", StageAudio_PlayBossMusic },
        { "play_jingle", StageAudio_PlayJingle },
        { NULL, NULL },
    };
    static const luaL_Reg kHandleMeta[] = { { "__index", Handle_Index }, { "__newindex", Handle_NewIndex }, { "__eq", Handle_Eq }, { NULL, NULL } };
    static const luaL_Reg kBusMeta[] = { { "__index", Bus_Index }, { "__newindex", Bus_NewIndex }, { "__eq", Bus_Eq }, { NULL, NULL } };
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
    luaL_newlib(L, kAudio);
    Content_InstallVerbs(L, -1, &gContentSounds);
    PushBus(L, MOD_AUDIO_BUS_MASTER);
    lua_setfield(L, -2, "master");
    luaL_newlib(L, kStageAudio);
    lua_setfield(L, -2, "stage");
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
