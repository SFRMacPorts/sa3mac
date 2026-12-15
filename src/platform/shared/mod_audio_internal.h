#ifndef GUARD_PLATFORM_SHARED_MOD_AUDIO_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_AUDIO_INTERNAL_H

#include <stdatomic.h>
#include <stddef.h>
#include "global.h"
#include "constants/songs.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/music_manager.h"
#include "platform/platform.h"
#include "platform/shared/audio/sound_frame.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/settings.h"

/* ext/stb/sa3_vorbis.c */
float *Sa3Vorbis_Decode(const unsigned char *data, int len, int *channels, int *rate, unsigned int *frames, unsigned long long maxSamples,
                        int *tooBig, int *stbError);
void *Sa3Vorbis_Open(const unsigned char *data, int len, int *channels, int *rate, unsigned int *frames, int *stbError);
int Sa3Vorbis_Seek(void *v, unsigned int frame);
int Sa3Vorbis_Read(void *v, int channels, float *out, int frames);
void Sa3Vorbis_Close(void *v);

/* game/shared/stage/music_manager.c */
bool32 MusManager_IsActive(void);
void MusManager_SetSong(u16 song);
bool32 MusManager_IsHeld(void);
void MusManager_SetHeld(bool32 held);
void MusManager_RestoreSong(void);

enum { CUE_RESERVED, CUE_LOADED, CUE_FAILED };
enum { ENC_NONE = SOUND_ENC_NONE, ENC_WAV = SOUND_ENC_WAV, ENC_OGG = SOUND_ENC_OGG };
#define NUM_MUSIC_PLAYERS       4
#define HANDLE_INDEX(h)         ((u32)(h) & 0xFFFFu)
#define HANDLE_CHECK_LAST       0x7FFFu
#define STEAL_FADE_SAMPLES      240 /* 5 ms */
#define LIMITER_KNEE            0.75f
#define FRAME_SECONDS           (1.0f / 60.0f)
#define MAX_ROM_SONG_INDEX      1024
#define MOD_PCM16_INV_SCALE     (1.0f / 32768.0f)
#define SOUND_STREAM_SLOT_FRAMES (MOD_AUDIO_STREAM_BLOCK / SOUND_STREAM_SLOTS)

typedef struct {
    const char *name; /* owns ownName */
    char *ownName; /* malloc'd */
    u8 kind;
    u8 bus;
    s8 player;
    u8 state;
    s16 ownerMod;
    bool8 disabled; /* sa3.audio.disable: a start of it begins nothing */
    bool8 bootReserved; /* reserved before first mod load (e.g. SpriteStore_Init) */
    s32 lastStarted; /* internal cue slot index the last start of this cue began, or -1 */
    /* sample cues */
    s16 *pcm16; /* interleaved, `pcmChannels` per frame */
    u32 frames;
    u32 rate;
    u8 channels; /* original file channel count (1 or 2; reported by ModAudio_GetCueInfo) */
    u8 pcmChannels; /* stored pcm16 channel count (1 when stereo L==R folded, else channels) */
    u16 maxInstances; /* 1 .. MOD_AUDIO_VOICE_CEILING */
    u8 priority;
    bool8 reported; /* "never registered" has been logged */
    float volume;
    float pitchVariance;
    char *file;
    char *error;
    char *where; /* reserved cues: the field that named it */
    s16 reservedBy;
    /* stream cues (and vanilla in-RAM .ogg sample cues): encoded file, decoded while it plays */
    u8 *enc; /* non-NULL when held in RAM; NULL when encLazy is TRUE */
    size_t encSize;
    char *encModId; /* source folder/mod id for lazy ModLoader_ReadModFile reload, or NULL */
    bool8 encLazy; /* TRUE: unloaded at rest; StreamDecoder_Open loads into dec->ownedEnc */
    u8 encKind; /* ENC_* */
    u8 wavBits; /* ENC_WAV: how the data chunk is stored */
    bool8 wavFloat;
    u32 wavOffset; /* of the first sample in enc */
    /* sample and stream cues */
    bool8 loops; /* loops when a play does not say */
    u32 loopStart, loopEnd; /* [loopStart, loopEnd) in frames */
    u8 speedUp; /* ModAudioSpeedUp */
    bool8 speedReported; /* "the other cue is not there" has been logged */
    char *speedCue;
} Cue;

typedef struct {
    bool8 active;
    bool8 loop, paused, held, ending, positional, ambient;
    u8 bus, priority;
    u16 check; /* the slot's check number for its current sound (handles, see HANDLE_*) */
    bool8 retired; /* its check numbers are used up: the slot is never used again */
    u32 serial; /* the handle of its current sound */
    u32 order;
    s32 cue; /* internal slot index */
    double pos; /* in source frames */
    float pitch, variance;
    float volume, pan;
    float fade, fadeStep; /* per output sample */
    s32 delay; /* output samples still to wait */
    float x, y;
    float minDist, maxDist; /* positional attenuation range in pixels (0 = screen-relative default) */
    float gainL, gainR; /* what the last mixed frame ended on */
    bool8 hasGain;
    bool8 resting; /* paused or held, and already faded to silence */
    u64 played; /* output samples mixed */
    s8 host; /* native player slot (0..3) it is hosted on; -1: a free sound */
    bool8 quiet; /* its end is reported by its player, not by the sound itself */
    bool8 loopWrapped; /* wrapped at loopEnd; blends post-loopEnd tail into [loopStart, loopStart + xfade) */
    s32 src; /* internal slot index whose file is read now: `cue`, or its speed_up cue */
    ModStreamDecoder *stream; /* heap-allocated on game thread at start/switch; retired on end/switch */
} Voice;

/* Native player slots (0=bgm, 1=se1, 2=se2, 3=se3). */
typedef struct {
    int slot; /* active cue slot, or -1 */
    int askedSlot; /* original requested cue slot, or -1 */
    u32 voice; /* hosted Voice serial, or 0 */
    bool8 paused;
    bool8 fadeOutStop;
    bool8 fadeOutPause;
    float volume;
    float pan;
    float pitchSemis;
    u16 rawTempo; /* 0x100 = 1.0x */
    float fade;
    float fadeStep; /* per 60 Hz frame */
} NativePlayer;

/* One replacement (mod_audio.h, "replacement"). `from` and `to` store internal cue slot indices. */
typedef struct {
    s32 from, to;
    u32 order; /* when it was made: larger is newer */
    char *owner; /* content folder id */
} Replacement;

/* The music (mod_audio.h, "stream cues and the music"). */
typedef struct {
    s32 cue; /* internal slot index before the push; -1: nothing */
    s32 pushed; /* internal slot index that was pushed */
    float position;
    bool8 paused;
    s32 own; /* sMusicOwn before the push */
} MusicSaved;

typedef struct {
    float *pcm;
    u32 frames, rate;
    int channels;
} AudioDecoded;

typedef struct {
    s16 *pcm16;
    u32 frames, rate;
    int channels; /* original file channel count (1 or 2) */
    int pcmChannels; /* stored channel count (1 if stereo L==R folded, else channels) */
} AudioDecoded16;

extern Cue *gModAudioCues;
extern int gModAudioCueCount;
extern int gModAudioVanillaCueCount;
extern int gModAudioBootReservedEnd;
extern bool8 gModAudioReady;
extern bool8 gModAudioFrozen;
extern _Atomic u16 gModAudioSoundTestMeterAtomic;

extern SoundFrameQueue gModAudioFrameQueue;
extern bool8 gModAudioFrameQueueReady;
extern SoundFrameBlock gModAudioSyncBlock;
extern ModStreamDecoder **gModAudioPendingRetired;
extern u32 gModAudioPendingRetiredCount;
extern u32 gModAudioPendingRetiredCap;
extern float gModAudioPlaybackSpeedOverride;

extern GrowList gModAudioVoiceList;
#define VOICE(i) (*GROW_LIST_AT(&gModAudioVoiceList, Voice *, (i)))
extern NativePlayer gModAudioPlayers[NUM_MUSIC_PLAYERS];
extern u32 gModAudioOrder;
extern u32 gModAudioRandom;
extern float gModAudioMasterPrev;

extern Replacement *gModAudioRepl;
extern int gModAudioReplCount;
extern int gModAudioReplCap;
extern u32 gModAudioReplOrder;

extern GrowList gModAudioQueue;
extern bool8 gModAudioListsReady;

extern ModAudioSource gModAudioSource;
extern bool8 gModAudioInPlayHook;
extern s32 gModAudioHeard[NUM_MUSIC_PLAYERS];
extern s32 gModAudioMusic;
extern bool8 gModAudioLoopNoted[NUM_MUSIC_PLAYERS];

extern MusicSaved gModAudioMusicStack[MOD_AUDIO_MUSIC_STACK];
extern int gModAudioMusicDepth;
extern float gModAudioMusicTempo;
extern float gModAudioMusicVolume;
extern bool8 gModAudioMusicPaused;
extern s32 gModAudioMusicOwn;
extern int gModAudioOpenStreams;

/* Core / queries / events (mod_audio.c) */
void ModAudioInt_InitPlayers(void);
void ModAudioInt_EnsureLists(void);
void *ModAudioInt_NewPoolEntry(GrowList *l, size_t size, u32 *index);
void ModAudioInt_EnsureFrameQueue(void);
void ModAudioInt_EnsureReady(void);
bool32 ModAudioInt_CueExists(int slot);
bool32 ModAudioInt_CuePlayable(int slot);
bool32 ModAudioInt_CueHasAudio(const Cue *cue);
int ModAudioInt_CueId(int slot);
int ModAudioInt_FindSlot(const char *name);
int ModAudioInt_SlotOfCue(int number);
const Replacement *ModAudioInt_ReplacementInForce(int number);
void ModAudioInt_DropReplacement(int index);
void ModAudioInt_QueueEvent(int kind, int slot, int reason, int previousSlot);
float ModAudioInt_BusGain(int bus);
char *ModAudioInt_CopyString(const char *s);
float ModAudioInt_Clamp(float v, float lo, float hi);

/* Decoding & stream cache (mod_audio_decode.c) */
bool32 ModAudioInt_HasSuffix(const char *s, const char *suffix);
bool32 ModAudioInt_DecodeDataToPcm16(const u8 *data, size_t size, const char *file, size_t budget, AudioDecoded16 *out, char *err,
                                     size_t errSize);
bool32 ModAudioInt_LoadStream(Cue *cue, u8 *data, size_t size, const char *file, size_t budget, char *err, size_t errSize);
ModStreamDecoder *ModAudioInt_StreamDecoderOpenForVoice(const Cue *cue);
void ModAudioInt_StreamDecoderFree(ModStreamDecoder *dec);
void ModAudioInt_RetireStreamDecoder(ModStreamDecoder *dec);
void ModAudioInt_ReclaimBlockRetired(SoundFrameBlock *blk);
void ModAudioInt_AttachPendingRetired(SoundFrameBlock *blk);
void ModAudioInt_StreamSample(ModStreamDecoder *dec, u32 index, float *out);
void ModAudioInt_StreamFrames(ModStreamDecoder *dec, u32 at, u32 next, const float **a, const float **b);

/* Mix / WSOLA (mod_audio_mix.c) */
void ModAudioInt_EnsureStretchHann(void);
void ModAudioInt_SwitchSource(Voice *v, int to);

/* Voices / handles / routing (mod_audio_playback.c) */
void ModAudioInt_EndVoice(Voice *v);
void ModAudioInt_VoiceStopEvent(const Voice *v, int reason);
bool32 ModAudioInt_PlayerSounding(int player);
int ModAudioInt_CueOfPlayer(int player);
void ModAudioInt_ClearPlayerSlot(int player);
void ModAudioInt_StopHosted(int player, float fade);
void ModAudioInt_ReleaseVoice(Voice *v, float fade);
void ModAudioInt_StopVoicesOfCue(int slot, bool32 atOnce, float fade);
void ModAudioInt_LetGoOfPlayer(Voice *v);
void ModAudioInt_EndHostedVoices(int player);
Voice *ModAudioInt_VoiceOfHandle(u32 handle);
void ModAudioInt_Positional(const Voice *v, float *pan, float *gain);
void ModAudioInt_NotePlayerStopped(int player);
bool32 ModAudioInt_IsPlayingRaw(int slot);
int ModAudioInt_TargetOf(int slot);
void ModAudioInt_ReportFrameEvents(void);

/* Music stack & stage cues (mod_audio_music.c) */
void ModAudioInt_MusicFrame(void);
void ModAudioInt_ResetStageCues(void);

/* Cue registry (mod_audio_registry.c) */
void ModAudioInt_ClearSampleLocked(int slot);

#endif /* GUARD_PLATFORM_SHARED_MOD_AUDIO_INTERNAL_H */
