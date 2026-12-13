#ifndef GUARD_PLATFORM_SHARED_AUDIO_SOUND_STORE_H
#define GUARD_PLATFORM_SHARED_AUDIO_SOUND_STORE_H

#include <stddef.h>

#include "gba/types.h"
#include "platform/shared/json_lite.h"

struct WaveData;
struct MP2KSongHeader;

/*
 * The game's sound, held in RAM and built at start from files, never compiled in:
 *
 *   <assets>/sound/samples/sample_NNN.wav   every sampled instrument and effect
 *   <assets>/sound/samples.json             per sample: exact pitch value, loop, trailing bytes
 *   <assets>/sound/voices.json              the instrument table
 *   <assets>/sound/songs/NNN_name.json      one song: the sequencer's commands as text
 *   <assets>/sound/songs.json               the song table (sound number -> file, player)
 *
 * <assets>/sound is looked for in the working directory, beside the program and beside its
 * .app; the environment variable SA3_SOUND_DIR names another folder with the same files.
 * <assets> is extracted/assets, written by scripts/extract_assets.py (scripts/extractors/sound.py
 * describes each file). SoundStore_Init fills gSongTable, gSongCount and gMPlayTable; the
 * sequencer and the cue registry (mod_audio.c) see only those.
 *
 * What can be edited, taking effect at the next start:
 *  - a sample's .wav: any .wav / .aif / .ogg the cue registry can decode. A file that is still
 *    8-bit mono of the listed size is taken byte for byte with the listed pitch and loop; any
 *    other is brought to 8-bit mono at its own rate, looping from "loop_start" scaled to that
 *    rate when "loop" is true. "file" in samples.json may name another file.
 *  - voices.json and any song file.
 *  - "file" of a song in songs.json may name a .wav or .ogg instead of a song file: the game's
 *    number then plays that sound through the cue registry (mod_audio.h). For a number of the
 *    music player ("player": 0) the file is a stream cue played on the music player itself, so
 *    the game's fades, tempo changes, stops and "is it playing" apply to it; the row may add
 *    "loop": true and "loop_start" / "loop_end" in seconds (default: played once, start to
 *    end). For any other number it is a sample cue.
 *
 * A song file: "voices" is the index in voices.json of the song's first instrument, "tracks" the
 * label each track starts at, "data" the commands in order. ":name" is a label. Commands:
 *   W<ticks>                       wait (a tick count the sequencer has: 1..24, 28, 30, 32, ...)
 *   N<ticks> [key [velocity [extra ticks]]]   a note; left-out values repeat the last ones
 *   TIE [key [velocity]] / EOT [key]          a held note and its end
 *   VOICE n, VOL n, PAN n, BEND n, BENDR n, LFOS n, LFODL n, MOD n, MODT n, TUNE n,
 *   KEYSH n, TEMPO n (beats per minute / 2), PRIO n
 *   GOTO label, PATT label, PEND, REPT count label, FINE
 *   MEMACC op address value [label], PORT register value, XCMD 4..11 value
 * Optional: "priority", "reverb", "block_count" (as the header of a song of the game has them).
 * Every label is unique; a jump names a label of the same song.
 *
 * A song's own instruments. "voices" may instead be a list: the song's own instrument table,
 * VOICE n picks entry n (1 to 128 entries). Each entry is either
 *   { "voice": k }                one of the game's instruments (entry k of voices.json) as it is,
 * or an instrument in the format of voices.json ("type", "key", "length", "pan", "adsr",
 * "sample" / "wave" / "param", and for key splits and drum kits "voices" / "keysplit"), where
 *   "sample"     names one of the song's own "samples" (below), else a sample of samples.json
 *   "wave"       is an index in the song's own "waves" (lists of 16 numbers, as in voices.json)
 *   "keysplit"   is an index in the song's own "keysplit" (numbers 0 .. 127, as in voices.json)
 *   "voices"     (types 64 and 128) is an index in this same list.
 * "samples": the song's own sampled instruments, each
 *   { "name": "...", "file": "x.wav" | "x.ogg" | "x.aif", "loop": false, "loop_start": 0,
 *     "key": 60, "pitch": <exact pitch value> }
 * The file is decoded and brought to 8-bit mono at its own rate, as the sequencer plays it. It
 * sounds at its own rate on key "key" (default 60, C4) and an octave higher every 12 keys up;
 * "pitch" (the exact value samples.json has) replaces "key". "loop_start" is a sample frame of
 * the file; with "loop" the sample repeats from there to its end. "file" is a path inside the
 * mod for a mod's song, and in the sound folder for a song of the game.
 *
 * The same loader (SoundStore_BuildSong) makes the game's songs and the songs mods register
 * (sa3.audio.register with `sequence`, mod_audio.h "sequence cues"), from a file or from the
 * same content given as a Lua table. A song that cannot be built is refused with a message that
 * names the file, the place in it (data[i] with the command, tracks[i], samples[i], voices[i])
 * and what is wrong.
 */

/* FALSE with a message on stderr when the files are missing or not valid. */
bool32 SoundStore_Init(void);
void SoundStore_Shutdown(void);

/* The samples, in the order of samples.json. */
int SoundStore_SampleCount(void);
const char *SoundStore_SampleName(int index); /* "sample_012" */
struct WaveData *SoundStore_Sample(int index);
int SoundStore_SampleIndex(const struct WaveData *wave); /* -1: not one of the store's */

/* The songs whose "file" is a sound file: the game's number, the file's path and the row's
 * "loop" / "loop_start" / "loop_end" (seconds; -1 when left out). `loop` may be NULL. */
int SoundStore_AudioFileCount(void);
bool32 SoundStore_AudioFile(int index, int *number, const char **path, bool32 *loop, double *loopStart, double *loopEnd);

/* ---------- one song, built by the store's loader ---------- */

typedef struct SoundStoreSong SoundStoreSong;
/* Reads a file a song names (its own samples). Returns malloc'd bytes (the loader frees them),
 * NULL when there is no such file. */
typedef u8 *(*SoundStoreReadFn)(void *ctx, const char *file, size_t *size);

/* Builds a song from its content (a parsed song file, or the same made from a Lua table).
 * `where` names it in messages. `budget`: the most bytes it may take (its samples, its commands,
 * its instruments). NULL with `err` set ("<where>, data[3] \"N7 300\": is not a command of the
 * sequencer ...") when it cannot be built. */
SoundStoreSong *SoundStore_BuildSong(const JsonValue *root, const char *where, SoundStoreReadFn read, void *ctx, size_t budget, char *err,
                                     size_t errSize);
/* Frees it. No player may still hold its header; a note still reading one of its samples is cut off. */
void SoundStore_FreeSong(SoundStoreSong *song);
struct MP2KSongHeader *SoundStore_SongHeader(const SoundStoreSong *song);
size_t SoundStore_SongBytes(const SoundStoreSong *song);
int SoundStore_SongSampleCount(const SoundStoreSong *song);
int SoundStore_VoiceCount(void); /* entries of voices.json */

#endif // GUARD_PLATFORM_SHARED_AUDIO_SOUND_STORE_H
