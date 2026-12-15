#ifndef GUARD_MOD_LUA_AUDIO_H
#define GUARD_MOD_LUA_AUDIO_H

#include "lua.h"
#include "gba/types.h"

/* sa3.audio (mod_lua_audio.c). Called with the plain `sa3` table on top of the stack. */
void ModLuaAudio_Install(lua_State *L);
/* Records the game's songs as the vanilla folder's sound cues (sa3.audio). */
void ModLuaAudio_RecordGame(void);

/* The cue whose id is the string at idx. Raises a Lua error that starts with `what` when it is
 * not a string or names no cue. */
int ModLuaAudio_CheckCue(lua_State *L, int idx, const char *what);

/* A sound entry (R8): the value at idx. nil is MOD_SOUND_ABSENT, false is explicit silence (0),
 * otherwise a cue's id; an id that is no cue yet is reserved: a later content folder may add it.
 * `what` names the entry in errors ("voices.hurt"). */
s32 ModLuaAudio_SoundValue(lua_State *L, int idx, const char *what);

/* A sound field of a definition table: when the field is set, *slot becomes its entry (see
 * ModLuaAudio_SoundValue); nil leaves *slot as it is. `where` names the table ("voices"). */
void ModLuaAudio_SoundField(lua_State *L, int tblIdx, const char *where, const char *field, s32 *slot);

/* A `sounds` table (R8) at idx into t: keys are the event names of MOD_PLAYER_SOUND_EVENTS
 * (mod_audio.h), "anim_step" a table keyed by the cue the step plays. Entries it names overwrite
 * t's. Any other key is passed to `other` (Lua player states: enter, exit, loop and their own
 * named events) with its entry; without `other`, or when `other` returns 0, it is an error. */
struct ModSoundTable;
typedef int (*ModLuaSoundOtherFn)(lua_State *L, const char *name, s32 cue, void *ud);
void ModLuaAudio_ReadSoundTable(lua_State *L, int idx, const char *where, struct ModSoundTable *t, ModLuaSoundOtherFn other,
                                void *ud);

#endif
