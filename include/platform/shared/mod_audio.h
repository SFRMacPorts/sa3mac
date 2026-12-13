#ifndef GUARD_MOD_AUDIO_H
#define GUARD_MOD_AUDIO_H

#include "global.h"

struct JsonValue;
struct MP2KPlayerState;
struct MP2KTrack;

/*
 * The cue registry (AUDIO_PLAN.md Section 3.2). Every sound the game can start is a cue with a
 * name and a number. The game's own cues keep the numbers of the song table and get their names
 * from include/constants/songs.h (scripts/gen_song_names.py); a cue without a constant is
 * "rom.<number>", which also works for every other game cue. Cues added by mods get numbers
 * after the game's, assigned when they are registered.
 *
 * Every m4aSongNum* call goes through ModAudio_Route, so anything that starts a sound by number
 * (the game, the menus, Lua) is subject to the registry without a second code path.
 */

typedef enum { MOD_AUDIO_KIND_ROM, MOD_AUDIO_KIND_SAMPLE, MOD_AUDIO_KIND_STREAM, MOD_AUDIO_KIND_SEQUENCE, MOD_AUDIO_KIND_COUNT } ModAudioKind;
typedef enum { MOD_AUDIO_BUS_MUSIC, MOD_AUDIO_BUS_SFX, MOD_AUDIO_BUS_VOICE, MOD_AUDIO_BUS_JINGLE, MOD_AUDIO_BUS_COUNT } ModAudioBus;
typedef enum { MOD_AUDIO_START, MOD_AUDIO_START_OR_CHANGE, MOD_AUDIO_START_OR_CONTINUE, MOD_AUDIO_STOP, MOD_AUDIO_CONTINUE } ModAudioOp;

#define MOD_AUDIO_NO_CUE       (-1)
#define MOD_AUDIO_NO_CONDITION (-1)

/* One line of the generated name table (mod_audio_names.c). */
typedef struct {
    u16 number;
    const char *name;
    char group; /* 'm' music, 'j' jingle, 's' effect, 'v' voice */
    bool8 alias; /* a second name for a cue that already has one */
} ModAudioRomName;

extern const ModAudioRomName gModAudioRomNames[];
extern const int gModAudioRomNameCount;

typedef struct {
    int number;
    const char *name; /* the cue's own name */
    ModAudioKind kind;
    ModAudioBus bus;
    int player; /* game cues: index of the sequencer player (0 BGM, 1-3 SE1-SE3); otherwise -1 */
    int ownerMod; /* Lua mod index of the mod that registered it; -1 for the game's cues */
    int replacedBy; /* the replacement in force (see "replacement" below), or MOD_AUDIO_NO_CUE */
    bool8 replacedWhen; /* that replacement has a condition: it applies only to the starts its `when` accepts */
    const char *replacedByMod; /* id of the mod that made it */
    /* sample and stream cues only */
    const char *file; /* as given to register */
    const char *error; /* why the file could not be loaded (the cue is then silent), or NULL */
    u32 frames, rate;
    int channels;
    float volume, pitchVariance;
    int maxInstances, priority;
    bool8 loops; /* it loops when nothing says otherwise (see "stream cues") */
    u32 loopStart, loopEnd; /* sample frames of the file: [loopStart, loopEnd) repeats */
    int speedUp; /* ModAudioSpeedUp */
    const char *speedCue; /* MOD_AUDIO_SPEED_CUE: the name of the other cue */
} ModAudioCueInfo;

/* Number of cues; valid numbers are 0 .. count-1. The first ModAudio_RomCueCount() are the game's. */
int ModAudio_CueCount(void);
int ModAudio_RomCueCount(void);

/* Name to number: a cue's name, any other name the game has for it, or "rom.<number>".
 * MOD_AUDIO_NO_CUE when there is no such cue. */
int ModAudio_FindCue(const char *name);
/* The same, and also a name that is only reserved so far (see "sample cues" below). */
int ModAudio_FindCueOrReserved(const char *name);
/* Number to name; NULL when the number is not a cue. */
const char *ModAudio_CueName(int number);
/* The same, and also the name of a number that is only reserved so far. */
const char *ModAudio_CueNameOrReserved(int number);
bool32 ModAudio_GetCueInfo(int number, ModAudioCueInfo *out);
/* Other names of a cue, one per call: index 0, 1, ... until NULL. */
const char *ModAudio_CueAlias(int number, int index);

const char *ModAudio_KindName(ModAudioKind kind);
const char *ModAudio_BusName(ModAudioBus bus);
const char *ModAudio_PlayerName(int player);
int ModAudio_FindKind(const char *name); /* -1 when unknown */
int ModAudio_FindBus(const char *name);

/* ---------- replacement (AUDIO_PLAN.md R5) ----------
 *
 * A replacement says "when cue A is started, start cue B instead". Either side may be a cue of
 * the game or of a mod. There are two kinds, both owned by the mod that made them (by its id) and
 * both made at start and gone after a reset without that mod (mods apply only at start), when
 * the original plays again:
 *  - scripted: sa3.audio.replace(A, B [, { when = fn }]); taken back with sa3.audio.restore(A).
 *    One per mod and cue (replacing again changes it). With several mods the newest wins; when it
 *    goes the one before it is in force again.
 *  - "song_remaps" in a mod's patches file: no script, no condition. They come after every
 *    scripted replacement; among themselves the first mod to remap a cue keeps it.
 * One step only: a replacement of B is not followed when B plays for A. A replacement whose B
 * cannot sound (a name nobody registered, a file that failed to load, a cue its mod unregistered)
 * is passed over. A condition is asked at every start of A, newest replacement first, and the
 * first one that accepts decides; if it raises an error that replacement is removed.
 *
 * ModAudio_Route is the only place a replacement is applied: every m4aSongNum* function calls
 * it, and ModAudio_Play, ModAudio_StopCue and ModAudio_IsPlaying go through the same code.
 *
 * What the rest means for a cue A that has a replacement:
 *  - A start of A starts B (or A, when no condition accepts). The registry remembers per cue
 *    what its last start began. If a start of A chooses another cue than the start before it
 *    did, what that earlier start began is stopped first, as a song that is started again on
 *    its player is.
 *  - stop, continue and "is it playing" of A (m4aSongNumStop / Continue, the "or change" / "or
 *    continue" forms, sa3.audio.stop, sa3.audio.is_playing) act on what A's last start began.
 *    Before any start of A they act on B when the replacement has no condition, else on A. No
 *    condition is asked for them. So a sound that is still playing when its replacement is
 *    made, changed or taken back plays on and is still reached by a stop of A.
 *  - Starting B itself is not affected, and B counts as playing whoever started it; so
 *    is_playing(A) is also true while B sounds because something else started it.
 *  - sa3.audio.get(A).replaced_by is the name of B for the replacement in force (the first in
 *    the order above whose B can sound), whether or not it has a condition; replaced_when is
 *    true when it has one, replaced_by_mod is the id of the mod that made it. No condition is
 *    asked by get. get(B) says nothing about A.
 *  - A handle from sa3.audio.play(A) is a handle on the sound that started (B's).
 */

/* A scripted replacement. `condition` is a value the Lua layer made for a `when` function
 * (MOD_AUDIO_NO_CONDITION: none); the registry hands it back through ModAudioHook_Condition and
 * gives it up through ModAudioHook_FreeCondition. FALSE: a number is not a cue slot, or from == to. */
bool32 ModAudio_Replace(const char *ownerMod, int from, int to, int condition);
/* Takes back what `ownerMod` did to `from` (its scripted replacement and its song_remaps entry).
 * FALSE when it had none. */
bool32 ModAudio_Restore(const char *ownerMod, int from);
/* One "song_remaps" entry. */
bool32 ModAudio_AddRemap(const char *ownerMod, int from, int to);
int ModAudio_ReplacementCount(void);
/* The cue that a start of `number` begins when no condition is counted (itself when nothing
 * without a condition replaces it). Asks nothing and changes nothing. */
int ModAudio_Resolve(int number);

/* What the sequencer is to act on after a route: a song and the player it is on. */
struct MP2KSongHeader;
typedef struct {
    struct MP2KSongHeader *header;
    int player; /* index in gMPlayTable */
} ModAudioRouted;

/* Called by every m4aSongNum* function before it touches a player. Applies replacements and,
 * for a start, reports "audio_play" (a handler may cancel it or put another cue in its place).
 * TRUE: *number is now the cue whose song the sequencer acts on, `out` that song and its player
 * (for a song of the game: its line of the song table; for a sequence cue: its song and the
 * player chosen for this start, see "sequence cues"). FALSE: there is nothing for the sequencer
 * to do (the number is not a cue, the cue is not a song, or the start was cancelled). */
bool32 ModAudio_Route(u16 *number, ModAudioOp op, ModAudioRouted *out);
/* The same for a start on a sequencer player the caller chose instead of the song table's
 * (the ring sound alternates between two). `pan` (-1 .. 1) is used when a mod cue plays instead. */
bool32 ModAudio_RouteOn(u16 *number, int player, float pan, ModAudioRouted *out);

/* ---------- events (AUDIO_PLAN.md R5): sa3.on("audio_play" / "audio_stop" / "music_change" / "audio_loop") ----------
 *
 * audio_play is reported from inside the start, before anything sounds, for every start that
 * will begin a sound: every m4aSongNum* start (the "or change" / "or continue" forms only when
 * they start the song rather than leave or resume it, and not when the sequencer player would
 * refuse the song for its priority) and every sa3.audio.play. A start made by an audio_play
 * handler itself is not reported.
 * The other three are noted when they happen and reported once per sound frame, at the end of
 * ModAudio_BeginFrame:
 *  - audio_stop: a sound is over. reason "stop": a stop call reached it, another sound took its
 *    place, or its cue was unregistered. reason "end": it ran out (for a song of the game also: it was
 *    faded out or stopped on its player without a stop of the cue).
 *  - audio_loop: a looping sound started over (a mod sound with loop, a handle with loop on a
 *    game cue, a song of the game whose track jumped back; at most once per player per frame).
 *  - music_change: the cue that counts as the music is another one than a frame ago. The music
 *    is the cue sounding on the game's music player, else the newest mod sound on the music
 *    bus, else nothing (also while the music is paused).
 *
 * Handlers and `when` conditions run on the game thread but are not part of the simulation:
 * while one runs, every sa3 call that changes the game raises an error (mod_lua.c,
 * ModLua_DenyInAudioScope), which costs that handler its hook like any other error.
 */
typedef enum { MOD_AUDIO_SOURCE_GAME, MOD_AUDIO_SOURCE_LUA } ModAudioSource;
typedef enum { MOD_AUDIO_EV_PLAY, MOD_AUDIO_EV_STOP, MOD_AUDIO_EV_MUSIC, MOD_AUDIO_EV_LOOP, MOD_AUDIO_EV_COUNT } ModAudioEventKind;
typedef enum { MOD_AUDIO_REASON_STOP, MOD_AUDIO_REASON_END } ModAudioStopReason;

typedef struct {
    int kind; /* ModAudioEventKind */
    int cue; /* the cue that sounds (play: is about to; music_change: MOD_AUDIO_NO_CUE when there is none) */
    int requested; /* play: the cue that was asked for (differs from `cue` when it is replaced) */
    int previous; /* music_change: the music before, or MOD_AUDIO_NO_CUE */
    int bus; /* the bus the sound is on; -1 when there is no cue */
    int source; /* play: ModAudioSource */
    int reason; /* stop: ModAudioStopReason */
} ModAudioEvent;

#define MOD_AUDIO_HOOK_GO     (-1)
#define MOD_AUDIO_HOOK_CANCEL (-2)

/* Who starts sounds from now on (the Lua layer sets it around its own calls). Returns the value before. */
ModAudioSource ModAudio_SetSource(ModAudioSource source);
/* The sequencer's side (m4a_sound_mixer.c): a track of this player jumped back. */
void ModAudio_NoteSequencerLoop(int player);

/* Implemented by the Lua layer (mod_lua_audio.c). */
bool32 ModAudioHook_Listening(int kind);
/* MOD_AUDIO_HOOK_GO, MOD_AUDIO_HOOK_CANCEL, or the number of the cue to start instead. */
int ModAudioHook_Play(const ModAudioEvent *e);
void ModAudioHook_Notify(const ModAudioEvent *e);
/* 1: the condition accepts this start, 0: it does not, -1: it raised an error. */
int ModAudioHook_Condition(int condition, const ModAudioEvent *e);
void ModAudioHook_FreeCondition(int condition);

/* ---------- sample cues (AUDIO_PLAN.md R4) ----------
 *
 * A mod registers a sound file under a name; the cue gets the next free number after the game's.
 * The file (.wav 8/16/24/32-bit PCM or 32-bit float, .aif / .aiff / AIFC without compression,
 * .ogg Vorbis; mono or stereo, any rate) is decoded whole into memory as 32-bit float. It is
 * read from the mod's folder, or from inside the mod's .zip (ModLoader_ReadModFile).
 *
 * Limits, all checked:
 *  - MOD_AUDIO_SAMPLE_CAP_BYTES of decoded sound per mod (4 bytes per sample per channel);
 *    a file that would go over it is refused with an error that names both numbers.
 *  - MOD_AUDIO_MAX_VOICES mod sounds at once. When all are busy a new sound takes the place of
 *    the one with the lowest priority (the oldest of those) unless that priority is higher than
 *    its own, in which case the new sound does not play.
 *  - max_instances per cue: starting one more ends the oldest instance (over 5 ms).
 *
 * Level: a full-scale sample at volume 1 on a bus at 1 peaks at MOD_AUDIO_VOICE_GAIN in the
 * output. Pan -1 .. 1 is a balance: at 0 both sides are at full level, at -1 the right is silent.
 * A sound with a world position is panned by its horizontal distance from the centre of the
 * screen (one half screen width = full pan) and fades with distance: full level within half a
 * screen width, silent from two screen widths on.
 *
 * A name used in a sound field before it is registered is reserved: it gets its number at once
 * and stays silent until the file is registered under that name.
 */
#define MOD_AUDIO_SAMPLE_CAP_BYTES ((size_t)64 * 1024 * 1024)
#define MOD_AUDIO_MAX_VOICES       32
#define MOD_AUDIO_VOICE_GAIN       0.25f
#define MOD_AUDIO_BUS_MASTER       MOD_AUDIO_BUS_COUNT /* index of the master in the bus functions */
#define MOD_AUDIO_OUTPUT_RATE      48000

typedef enum { MOD_AUDIO_SPEED_NONE, MOD_AUDIO_SPEED_TEMPO, MOD_AUDIO_SPEED_CUE } ModAudioSpeedUp;
enum { MOD_AUDIO_LOOP_DEFAULT = -1, MOD_AUDIO_LOOP_OFF, MOD_AUDIO_LOOP_ON };

typedef struct {
    int bus;
    float volume; /* 0 .. 4 */
    float pitchVariance; /* 0 .. 1: each play is pitched by a factor in [1 - v, 1 + v] */
    int maxInstances; /* 1 .. MOD_AUDIO_MAX_VOICES */
    int priority; /* 0 .. 255, higher is more important */
    /* see "stream cues" */
    bool8 stream;
    int loop; /* MOD_AUDIO_LOOP_DEFAULT: a stream loops, a sample does not */
    double loopStart, loopEnd; /* negative: not given (the start / the end of the file) */
    bool8 loopInFrames; /* loopStart / loopEnd are sample frames of the file; otherwise seconds */
    int speedUp; /* ModAudioSpeedUp, or -1: "tempo" for a stream, "none" for a sample */
    const char *speedCue; /* MOD_AUDIO_SPEED_CUE: the cue to switch to (it may be registered later) */
    int player; /* sequence cues: the sequencer player it is on when started by its own number;
                   -1: by the bus (music and jingle: bgm, sfx: se2, voice: se3) */
} ModAudioCueDef;

/* Any file a sample cue can be made from (.wav, .aif, .aiff, .ogg), whole, as one channel of
 * float (-1 .. 1; two channels are averaged). The caller frees *outMono. */
bool32 ModAudio_DecodeFileMono(const char *path, float **outMono, u32 *outFrames, u32 *outRate, char *err, size_t errSize);
/* The same from the file's bytes (not taken over); `file` is its name, whose ending says the
 * format. NULL data: "file not found". */
bool32 ModAudio_DecodeDataMono(const u8 *data, size_t size, const char *file, float **outMono, u32 *outFrames, u32 *outRate, char *err,
                               size_t errSize);
void ModAudio_DefaultCueDef(ModAudioCueDef *def);
/* path: the real file; file: the name the mod gave (for messages and sa3.audio.get).
 * 1: loaded. 0: the cue exists but is silent, `err` says why (also logged once).
 * -1: refused, nothing changed (the name is a game cue or another mod's), `err` says why. */
int ModAudio_RegisterSample(int modIdx, const char *modId, const char *name, const char *path, const char *file, const ModAudioCueDef *def,
                            char *err, size_t errSize);
/* The same from the file's bytes, which the registry takes over and frees (NULL: "file not
 * found"). This is how a mod's sound files arrive: read by ModLoader_ReadModFile, from the
 * mod's folder or from inside its .zip. With def->stream the cue is a stream cue. */
int ModAudio_RegisterData(int modIdx, const char *modId, const char *name, u8 *data, size_t size, const char *file, const ModAudioCueDef *def,
                          char *err, size_t errSize);
/* ---------- sequence cues (AUDIO_PLAN.md R7) ----------
 *
 * A sequence cue is a song the game's own sequencer plays: a song in the song-file format of the
 * game's songs (audio/sound_store.h), from a file of the mod (a parsed .json) or from the same
 * content given as a Lua table. It is built by the sound store's own loader
 * (SoundStore_BuildSong): there is no second parser. Its instruments are the game's ("voices": an
 * index of voices.json), or its own list, whose entries are game instruments ({ "voice": k }) or
 * instruments in the format of voices.json whose "sample" may name a .wav / .ogg / .aif of the
 * mod (the song's "samples"). Those files are read through ModLoader_ReadModFile, so from the
 * mod's .zip too. The song's bytes (commands, instruments, its samples as 8-bit) count towards
 * the mod's MOD_AUDIO_SAMPLE_CAP_BYTES.
 *
 * It plays like a song of the game, on a sequencer player, and everything that works on a song
 * of the game works on it: tempo (speed shoes, sa3.audio.music.tempo) changes how fast it runs,
 * not its pitch; fades, pause, stop and continue, m4aMPlayAllStop, the overlay's hold, priority
 * ("priority" of the song against the player's), "is it playing", sa3.audio.music.position and
 * seeking (as for a song of the game), audio_loop when a track jumps back. Its handles are like
 * handles on a game cue (volume, pan, pitch through the sequencer's controls).
 *
 * The player it goes on: when it is started for a cue of the game (a replacement), that cue's
 * player; started by sa3.audio.music.play / push, or as the music the stage restores, the music
 * player; on a player the caller names (m4aSongNumStartOn), that one; otherwise its own
 * (ModAudioCueDef.player).
 *
 * A song that cannot be built leaves the cue registered and silent, with the loader's message
 * (the file, the place in it and what is wrong) as its error, logged once, like a sample whose
 * file is broken.
 */
/* song: the song's content; file: the mod's file it came from, NULL for a Lua table. problem:
 * why there is no content (the file is missing or not valid JSON), else NULL. Returns as
 * ModAudio_RegisterData does (1 loaded, 0 registered and silent with `err`, -1 refused). Used:
 * def->bus (default music), def->player, def->volume (a factor on the player's output while the
 * song is on it). */
int ModAudio_RegisterSequence(int modIdx, const char *modId, const char *name, const struct JsonValue *song, const char *file,
                              const char *problem, const ModAudioCueDef *def, char *err, size_t errSize);

/* Only the mod that registered it. Its sounds stop; the name stays reserved (silent). */
bool32 ModAudio_Unregister(int modIdx, int number);
/* The number of `name`, reserving it when it is not a cue yet. `where` names the field for the
 * message that is logged if the cue is still missing when it matters. MOD_AUDIO_NO_CUE: bad name. */
int ModAudio_ReserveCue(const char *name, int modIdx, const char *where);
/* Logs, once per cue, every name `modIdx` reserved that is still not registered (-1: by no mod). */
void ModAudio_ReportReserved(int modIdx, const char *modId);
void ModAudio_Reset(void); /* every mod cue and every replacement goes; the cue count is the game's again */
size_t ModAudio_SampleBytes(int modIdx);

typedef struct {
    float volume; /* 0 .. 4 */
    float pan; /* -1 .. 1 */
    float pitch; /* 0.25 .. 4, 1 = as recorded */
    bool8 loop; /* TRUE: loop. FALSE: as the cue says, unless noLoop */
    bool8 noLoop; /* play once even if the cue loops by itself */
    int bus; /* -1: the cue's own */
    float fadeIn; /* seconds */
    float delay; /* seconds */
    bool8 positional;
    float x, y; /* world position in pixels */
} ModAudioPlayOpts;

enum { MOD_AUDIO_PARAM_VOLUME, MOD_AUDIO_PARAM_PAN, MOD_AUDIO_PARAM_PITCH };

void ModAudio_DefaultPlayOpts(ModAudioPlayOpts *opts);
/* Any cue. Returns a handle; 0 when nothing was started (the cue is silent, or every voice is
 * taken by more important sounds, or the game's player refused the song). */
u32 ModAudio_Play(int number, const ModAudioPlayOpts *opts);
void ModAudio_HandleStop(u32 handle, float fade);
void ModAudio_HandlePause(u32 handle);
void ModAudio_HandleResume(u32 handle);
bool32 ModAudio_HandlePlaying(u32 handle); /* started (or waiting out its delay) and not paused or over */
float ModAudio_HandleTime(u32 handle); /* seconds it has sounded; 0 for a handle that is over */
bool32 ModAudio_HandleGet(u32 handle, int param, float *out);
bool32 ModAudio_HandleSet(u32 handle, int param, float value);
void ModAudio_StopCue(int number, float fade);
void ModAudio_StopBus(int bus, float fade); /* MOD_AUDIO_BUS_MASTER: everything */
bool32 ModAudio_IsPlaying(int number);
void ModAudio_StopAllVoices(void); /* free mod sounds only (one on a player stops with its player); called by m4aMPlayAllStop */
int ModAudio_VoiceCount(void);
int ModAudio_InstanceCount(int number);

/* Buses. The state is the user's setting (gUserSettings.audioBusVolume / audioBusMuted). */
float ModAudio_BusVolume(int bus);
void ModAudio_SetBusVolume(int bus, float volume); /* clamped to 0 .. 1 */
bool32 ModAudio_BusMuted(int bus);
void ModAudio_SetBusMuted(int bus, bool32 muted);

/* The mixer's side (m4a_sound_mixer.c). With no mod sound playing, no handle on a game cue and
 * every bus at its default these change nothing: every gain is exactly 1 and nothing is added. */
void ModAudio_BeginFrame(void); /* once per SoundMain, before the players run; reports the frame's events last */
void ModAudio_PlayerGain(int player, float *from, float *to); /* over this frame */
void ModAudio_MixVoices(float *stereo, int frames); /* m4aSoundVSync: adds the mod sounds, master, limiter */
void ModAudio_SetFrozen(bool32 frozen); /* m4aSoundSetFrozen: what plays now is held */
/* The sequencer has just set up a track of a song that starts (its controls back at their
 * defaults): a volume, pan or pitch that sa3.audio.player set on the song before this first tick
 * is put on the track again. Nothing happens unless a script set one. */
void ModAudio_TrackStarted(struct MP2KPlayerState *player, struct MP2KTrack *track);

/* ---------- stream cues and the music (AUDIO_PLAN.md R6) ----------
 *
 * A stream cue (register with stream = true) is an .ogg (Vorbis) or .wav that is not decoded
 * when it is registered: the file itself is held in memory and decoded in blocks of
 * MOD_AUDIO_STREAM_BLOCK sample frames on the game thread while it plays. The file's bytes count
 * towards the mod's MOD_AUDIO_SAMPLE_CAP_BYTES. .aif is not accepted for a stream.
 *
 * Loop: [loopStart, loopEnd) in sample frames of the file repeats, exactly: the frame after
 * loopEnd - 1 is loopStart. Given in seconds or in frames; left out, they are the start and the
 * end of the file. A stream loops unless it is registered with loop = false; a sample cue does
 * not loop unless registered with loop = true or played with loop = true. Loop points that are
 * out of order, past the end of the file or less than one frame apart fail the registration
 * (the cue exists and is silent; the error names both points and the length).
 *
 * Where a mod sound plays:
 *  - sa3.audio.play: a free sound of its own (any number at once, see "sample cues").
 *  - Started as a song (m4aSongNum*, a sound field, a replacement, sa3.audio.music.play) for the
 *    game's music player: ON the music player. The registry puts a silent song of its own on the
 *    player (one per cue) and the sound follows that player, so everything the game does to its
 *    music applies without the game knowing: stop and continue, m4aMPlayAllStop / Continue,
 *    m4aMPlayFadeOut / FadeOutTemporarily / FadeIn, m4aMPlayVolumeControl, m4aMPlayTempoControl,
 *    the overlay's hold, another song taking the player, and "is this song playing" (the
 *    player's song and status). When the sound runs out the song ends as a song of the game
 *    does. One such sound per player. It is on the music player when the number that was
 *    started is a song of that player (a replaced music or jingle cue), when the cue started by
 *    its own number is a stream cue, and for sa3.audio.music.play; a sample cue started by its
 *    own number, and any mod cue in place of a sound effect, is a free sound as before.
 *  - A song of the game whose "file" is a sound file (sound_store.h) is such a cue too.
 *
 * speed_up, for a sound on the music player when the game changes the music's tempo (speed
 * shoes: 2, the slow item: 0.5): "tempo" plays the file faster or slower by that factor (the
 * pitch moves with it); "none" leaves it alone; a cue switches to that other cue at the same
 * relative position (position / length) while the game's tempo is above 1, and back the same
 * way. The other cue must be a loaded sample or stream cue when the switch is due, else the
 * sound stays on its own file (logged once). Below 1 a cue-mode sound is left alone.
 *
 * The music: the cue on the game's music player (a song of the game or a mod sound on it).
 * ModAudio_Music* is sa3.audio.music.*; with the stage's music manager running, Play makes the
 * cue the stage's song (so it comes back after a jingle) and Stop, Pause and Push keep the
 * manager from starting the stage's song again until Play, Resume or Pop.
 *  - Tempo: a factor of the mod's (0.25 .. 4, 1 by default) on top of whatever tempo the game
 *    sets; it is applied to a sequenced song's tempo and to the speed of a mod sound on the
 *    player (whatever its speed_up).
 *  - Volume: a factor (0 .. 4, 1 by default) on the music player's output and a mod sound on it.
 *  - Position, in seconds. A mod sound: the place in its file. A song of the game: how much of
 *    it has been played at the song's own tempo (it keeps counting through loops). Setting it on
 *    a mod sound moves the read position (clamped to the file). Setting it on a song of the game
 *    starts the song again and runs the sequencer silently up to that point: tempo, volumes,
 *    instruments and loops are as they would be, notes that began before the point do not sound.
 *    At most MOD_AUDIO_SEEK_MAX_SECONDS.
 *  - Push starts a cue and remembers the music and its position (MOD_AUDIO_MUSIC_STACK deep);
 *    Pop, or the pushed cue running out, brings it back at that position.
 * Tempo and volume go back to 1 and the stack is emptied when the mods are reloaded.
 */
#define MOD_AUDIO_STREAM_BLOCK     4096
#define MOD_AUDIO_MUSIC_STACK      8
#define MOD_AUDIO_SEEK_MAX_SECONDS 3600.0f

/* TRUE when the song on `player` is what a start of cue `number` began (or would begin): the
 * question the game asks with "songHeader == gSongTable[n].header". */
bool32 ModAudio_SongIsOn(int player, int number);
/* The sequencer's side (m4a.c). TempoControl: m4aMPlayTempoControl and MPlayStart hand in the
 * tempo scale the game asks for and use what comes back (the same number unless a mod has set a
 * music tempo and the player is the music player). */
struct MP2KPlayerState;
u16 ModAudio_TempoControl(struct MP2KPlayerState *info, u16 tempo);
void ModAudio_NotePlayerStart(struct MP2KPlayerState *info);

bool32 ModAudio_MusicPlay(int number, bool32 restart, float fadeIn);
void ModAudio_MusicStop(float fade);
int ModAudio_MusicCurrent(void); /* the cue on the music player, sounding or paused; MOD_AUDIO_NO_CUE */
bool32 ModAudio_MusicPaused(void);
void ModAudio_MusicPause(void);
void ModAudio_MusicResume(void);
bool32 ModAudio_MusicPush(int number); /* FALSE: the stack is full */
bool32 ModAudio_MusicPop(void); /* FALSE: nothing was pushed */
int ModAudio_MusicDepth(void);
float ModAudio_MusicTempo(void);
void ModAudio_SetMusicTempo(float factor); /* back to 1 at the reset */
float ModAudio_MusicSpeed(void); /* the game's tempo times the mod's */
float ModAudio_MusicVolume(void);
void ModAudio_SetMusicVolume(float factor); /* back to 1 at the reset */
float ModAudio_MusicPosition(void);
bool32 ModAudio_SetMusicPosition(float seconds); /* FALSE: there is no music */

/* ---------- the four sequencer players (sa3.audio.player) ----------
 *
 * Low-level access to a player of the sequencer: 0 bgm, 1 se1, 2 se2, 3 se3. Volume, pan and
 * pitch are the sequencer's own per-track controls (what the game uses for its fades): they act
 * on the song on the player now, a song started there later begins without them, and a fade
 * takes over the volume. Tempo is the player's tempo scale, the control the game itself sets
 * (speed shoes); a song started there begins at 1 again; on bgm, sa3.audio.music.tempo applies on
 * top of it. Pause and continue are the game's own (MPlayStop / MPlayContinue); stop ends the
 * song for good. Play starts a cue on this player, as m4aSongNumStartOn does (a game cue or a
 * sequence cue on this player; another mod cue as a free sound, see "stream cues").
 */
typedef struct {
    int cue; /* the cue whose song is on it (sounding or paused), MOD_AUDIO_NO_CUE: none */
    bool8 playing; /* a song is on it and not paused */
    bool8 paused;
    float tempo; /* tempo scale, 1 = as the song says */
    int bpm; /* the song's own tempo now, beats per minute */
    float volume; /* 0 .. 1, fades included */
    float pan; /* -1 .. 1 */
    float pitch; /* semitones */
    int tracks; /* tracks of the song on it */
    int priority; /* of the song on it */
} ModAudioPlayerState;

bool32 ModAudio_GetPlayer(int player, ModAudioPlayerState *out);
void ModAudio_PlayerPause(int player);
void ModAudio_PlayerContinue(int player);
void ModAudio_PlayerStop(int player);
void ModAudio_PlayerFade(int player, float seconds, bool32 fadeIn); /* out: then it is stopped */
void ModAudio_PlayerSetTempo(int player, float factor); /* 0.25 .. 4 */
void ModAudio_PlayerSetVolume(int player, float volume); /* 0 .. 1 */
void ModAudio_PlayerSetPan(int player, float pan); /* -1 .. 1 */
void ModAudio_PlayerSetPitch(int player, float semitones); /* -127 .. 127 */
bool32 ModAudio_PlayerPlay(int player, int number); /* FALSE: nothing started */

/* The Sound Test: the cues of mods, in number order, after the game's entries. */
int ModAudio_ModCueCount(void);
int ModAudio_ModCueAt(int index); /* MOD_AUDIO_NO_CUE past the end */
/* A mod sound started for this cue is still sounding (the Sound Test's own silence test only
 * sees the sequencer's output). */
bool32 ModAudio_ModSoundPlaying(int number);
/* Decoders that are open now (one per stream sound that is playing or paused). */
int ModAudio_OpenStreamCount(void);

/* ---------- Player sound events (R8) ----------
 *
 * Every sound the engine starts on behalf of a player is one of these events. The engine asks
 * ModChar_SoundCue(player, event, gameCue) (mod_characters.h) for the cue, which looks in order at
 *   1. the player's active Lua state: its `sounds` table (sa3.player_states.register),
 *   2. the pair (leader, partner): sa3.characters.register_interaction / inline `interactions`,
 *      exact pair, then (leader, "*"), then ("*", partner), then ("*", "*"),
 *   3. the character's own entry (`sounds`, and the older `voices`, `abilities.fly_sound`,
 *      `abilities.trick_down_followup_sound` fields, which write the same entries),
 *   4. gameCue, the cue the game itself plays there (0: the game plays nothing there).
 * An entry is a cue (a game cue, or a mod's sample, stream or sequence cue); 0 / false is explicit
 * silence and ends the search; an absent entry falls through. The answer is then started like
 * any cue, so `replace` and the audio_play hook still apply. Resolved once per start.
 *
 * The name is what mods write in a `sounds` table. "anim_step" is keyed by the cue the animation
 * step plays: sounds = { anim_step = { ["se.xxx"] = "my.cue" | false } }.
 */
#define MOD_PLAYER_SOUND_EVENTS(X)                                                                                \
    X(VOICE_HURT, "voice.hurt")                   /* voice when a hit with no rings kills */                    \
    X(VOICE_DEATH, "voice.death")                 /* voice on any other death */                                \
    X(VOICE_TRICK, "voice.trick")                 /* voice when an air trick starts */                          \
    X(VOICE_VICTORY, "voice.victory")             /* voice at the act-clear pose */                             \
    X(VOICE_VICTORY_GOLD, "voice.victory_gold")   /* the same, after a top-rank clear */                        \
    X(VOICE_SELECT, "voice.select")               /* character select: picked (Step 3E plays it) */             \
    X(VOICE_ANNOUNCER_1, "voice.announcer_1")     /* character select: name as leader (Step 3E) */              \
    X(VOICE_ANNOUNCER_2, "voice.announcer_2")     /* character select: name as partner (Step 3E) */             \
    X(FLY, "fly")                                 /* flying (Tails, Cream fly moves), kept going while flying */ \
    X(TRICK_DOWN_FOLLOWUP, "trick_down_followup") /* the trick-down follow-up state starts */                   \
    X(JUMP, "jump")                               /* every jump the player makes */                             \
    X(SPIN, "spin")                               /* rolling starts (down while running) */                     \
    X(SPINDASH_CHARGE, "spindash_charge")         /* spin dash starts and each charge tap */                    \
    X(SPINDASH_RELEASE, "spindash_release")       /* spin dash released */                                      \
    X(SKID, "skid")                               /* braking skid */                                            \
    X(LAND, "land")                               /* landing on the ground (the game plays nothing) */          \
    X(HURT, "hurt")                               /* hit with rings (the game plays nothing besides ring_loss) */ \
    X(RING_LOSS, "ring_loss")                     /* the rings scatter after a hit */                           \
    X(DEATH, "death")                             /* the death sound */                                         \
    X(TRICK_UP, "trick_up")                       /* air trick up starts (the game plays only voice.trick) */   \
    X(TRICK_DOWN, "trick_down")                   /* air trick down starts */                                   \
    X(TRICK_NEUTRAL, "trick_neutral")             /* air trick forward / neutral starts */                      \
    X(TAG_GROUND, "tag_ground")                   /* tag action on the ground starts (game: nothing) */         \
    X(TAG_AIR, "tag_air")                         /* tag action in the air starts (game: nothing) */            \
    X(TAG_CHARGING, "tag_charging")               /* tag action charging */                                     \
    X(TAG_CHARGED, "tag_charged")                 /* tag action fully charged */                                \
    X(ANIM_STEP, "anim_step")                     /* a step of one of the player's animations plays a cue */

typedef enum {
#define MOD_PLAYER_SOUND_ENUM(e, name) MOD_SND_##e,
    MOD_PLAYER_SOUND_EVENTS(MOD_PLAYER_SOUND_ENUM)
#undef MOD_PLAYER_SOUND_ENUM
    MOD_SND_COUNT
} ModPlayerSoundEvent;

const char *ModAudio_PlayerEventName(int event); /* NULL when out of range */
int ModAudio_FindPlayerEvent(const char *name); /* -1 when there is no such event */

/* One level's entries (a character, one side of a pair, a Lua state). */
#define MOD_SOUND_ABSENT    (-1) /* not set here: look at the next level */
#define MOD_SOUND_ANIM_MAX  32
typedef struct ModSoundTable {
    s32 cue[MOD_SND_COUNT]; /* MOD_SOUND_ABSENT, 0 = silence, else the cue */
    u16 animFrom[MOD_SOUND_ANIM_MAX]; /* anim_step: the cue the step plays ... */
    s32 animTo[MOD_SOUND_ANIM_MAX];   /* ... and what plays instead (0 = silence) */
    u8 animCount;
} ModSoundTable;

void ModSoundTable_Clear(ModSoundTable *t); /* everything absent */
/* The entry for event (for MOD_SND_ANIM_STEP, the one for animCue): MOD_SOUND_ABSENT, 0 or a cue. */
s32 ModSoundTable_Get(const ModSoundTable *t, int event, u16 animCue);
/* Copies every entry src sets over dst (later wins); FALSE if the anim_step list is full. */
bool32 ModSoundTable_Merge(ModSoundTable *dst, const ModSoundTable *src);
bool32 ModSoundTable_SetAnim(ModSoundTable *t, u16 animCue, s32 cue); /* FALSE: list full */

/* HEADLESS_TEST_AUDIOAPI=1 (check AUDIOAPI): the part of the check that needs no mod. */
bool32 ModAudio_SelfTest(void);

#endif
