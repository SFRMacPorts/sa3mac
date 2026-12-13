#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "global.h"
#include "constants/songs.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/music_manager.h"
#include "platform/shared/audio/sound_store.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/settings.h"

/* See mod_audio.h. The registry holds no song data: a game cue is only a name, a bus and a line
 * of whatever song table is loaded (gSongTable, gSongCount). A sample cue owns its decoded file. */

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
/* m4a_sound_mixer.c */
void m4aMPlaySeekFrames(struct MP2KPlayerState *player, u32 frames);
bool32 m4aSoundPlayerIsHeld(struct MP2KPlayerState *player);

enum { CUE_GAME, CUE_RESERVED, CUE_LOADED, CUE_FAILED };
enum { ENC_NONE, ENC_WAV, ENC_OGG };

/* The silent song that stands on a sequencer player for a mod sound (mod_audio.h, "stream
 * cues"): one track that waits and jumps back for as long as the sound lasts. */
typedef struct {
    struct MP2KSongHeader header;
    u8 track[2 + sizeof(uintptr_t)]; /* W96, GOTO <track> */
    u8 fine; /* FINE: the track is sent here when the sound has run out */
} Carrier;

typedef struct {
    const char *name; /* points into the generated table, into sRomNumberNames, or is ownName */
    char *ownName; /* mod cues: malloc'd */
    u8 kind;
    u8 bus;
    s8 player;
    u8 state;
    s16 ownerMod;
    s32 lastStarted; /* the cue the last start of this one began; -1 before any (see "replacement" in mod_audio.h) */
    /* sample cues */
    float *pcm; /* interleaved, `channels` per frame */
    u32 frames;
    u32 rate;
    u8 channels;
    u8 maxInstances;
    u8 priority;
    bool8 reported; /* "never registered" has been logged */
    float volume;
    float pitchVariance;
    char *file;
    char *error;
    char *where; /* reserved cues: the field that named it */
    s16 reservedBy;
    /* stream cues: the file as it is, decoded while it plays */
    u8 *enc;
    size_t encSize;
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
    Carrier *carrier; /* made when the cue first goes on a sequencer player; lives until the reset */
    /* sequence cues: the song, built by the sound store's loader */
    SoundStoreSong *song;
} Cue;

/* A stream sound's decoder: one block of its file at a time. */
typedef struct {
    void *vorbis; /* ENC_OGG: the open decoder */
    s32 cue; /* the cue it is open on; -1: none */
    float *buf; /* MOD_AUDIO_STREAM_BLOCK frames */
    u32 bufStart, bufCount; /* the frames it holds */
    u32 cursor; /* the frame the decoder delivers next */
} Reader;

typedef struct {
    bool8 active;
    bool8 loop, paused, held, ending, positional;
    u8 bus, priority;
    u32 serial;
    u32 order;
    s32 cue;
    double pos; /* in source frames */
    float pitch, variance;
    float volume, pan;
    float fade, fadeStep; /* per output sample */
    s32 delay; /* output samples still to wait */
    float x, y;
    float gainL, gainR; /* what the last mixed frame ended on */
    bool8 hasGain;
    bool8 resting; /* paused or held, and already faded to silence */
    u64 played; /* output samples mixed */
    s8 host; /* the sequencer player it is on and follows; -1: a free sound */
    bool8 quiet; /* its end is reported by its player, not by the sound itself */
    s32 src; /* the cue whose file is read now: `cue`, or its speed_up cue */
    Reader reader;
    float cur[2], nxt[2]; /* the two frames being interpolated (stream cues) */
    u32 curIdx, nxtIdx;
    bool8 haveCur, haveNxt;
} Voice;

/* A handle on a game cue: the sequencer plays it, this holds what sa3.audio.play asked for. */
enum { ROM_FREE, ROM_WAITING, ROM_LIVE };
typedef struct {
    u8 state;
    s8 player;
    bool8 loop, paused, positional, stopping;
    bool8 fresh; /* started since the sequencer last ran: its status does not show the song yet */
    s8 bus; /* -1: the cue's own */
    u32 serial;
    s32 cue;
    s32 delayFrames;
    float volume, pan, pitch;
    float fade, fadeStep; /* per frame */
    float x, y;
    u32 frames; /* frames it has sounded */
} RomPlay;

#define MAX_ROM_PLAYS      8
#define HANDLE_ROM_BIT     0x80000000u
#define STEAL_FADE_SAMPLES 240 /* 5 ms */
#define LIMITER_KNEE       0.75f
#define FRAME_SECONDS      (1.0f / 60.0f)

static Cue *sCues;
static int sCueCount;
static int sRomCueCount;
static char (*sRomNumberNames)[12]; /* "rom.<number>" for the cues without a constant */
static bool8 sReady;

static Voice sVoices[MOD_AUDIO_MAX_VOICES];
static RomPlay sRomPlays[MAX_ROM_PLAYS];
static u32 sSerial;
static u32 sOrder;
static u32 sRandom = 0x2545F491u;
static s32 sPlayerCue[NUM_MUSIC_PLAYERS] = { -1, -1, -1, -1 }; /* the cue last started on each player through the registry */
static float sPlayerGain[NUM_MUSIC_PLAYERS] = { 1.0f, 1.0f, 1.0f, 1.0f };
static float sPlayerGainPrev[NUM_MUSIC_PLAYERS] = { 1.0f, 1.0f, 1.0f, 1.0f };
static float sMasterPrev = 1.0f;

/* One replacement (mod_audio.h, "replacement"). */
typedef struct {
    s32 from, to;
    s32 condition; /* MOD_AUDIO_NO_CONDITION, or what the Lua layer gave for a `when` function */
    u32 order; /* when it was made: larger is newer */
    bool8 scripted; /* sa3.audio.replace; otherwise a "song_remaps" entry */
    char *owner; /* mod id */
} Replacement;

static Replacement *sRepl;
static int sReplCount, sReplCap;
static u32 sReplOrder;

/* Events (mod_audio.h, "events"). */
#define MAX_QUEUED_EVENTS 64
static ModAudioEvent sQueue[MAX_QUEUED_EVENTS];
static int sQueueCount;
static ModAudioSource sSource = MOD_AUDIO_SOURCE_GAME;
static bool8 sInPlayHook; /* an audio_play handler is running: what it starts is not reported */
static s32 sHeard[NUM_MUSIC_PLAYERS] = { -1, -1, -1, -1 }; /* the cue each player was sounding when last looked at */
static s32 sMusic = MOD_AUDIO_NO_CUE; /* the cue that counted as the music a frame ago */
static bool8 sLoopNoted[NUM_MUSIC_PLAYERS];

/* The music (mod_audio.h, "stream cues and the music"). */
typedef struct {
    s32 cue; /* what played before the push; MOD_AUDIO_NO_CUE: nothing */
    s32 pushed; /* the cue that was pushed */
    float position;
    bool8 paused;
    s32 own; /* sMusicOwn before the push */
} MusicSaved;
static MusicSaved sMusicStack[MOD_AUDIO_MUSIC_STACK];
static int sMusicDepth;
static float sMusicTempo = 1.0f, sMusicVolume = 1.0f;
static u16 sMusicBaseTempo = 0x100; /* the tempo scale the game last asked for on the music player */
static double sSeqSeconds; /* how much of the sequenced song on the music player has been played */
static bool8 sMusicPaused; /* paused by sa3.audio.music.pause */
static s32 sMusicOwn = MOD_AUDIO_NO_CUE; /* the mod cue sa3.audio.music.play made the music: its starts go on the music player */
static bool8 sSeeking;
static int sOpenStreams;

static const char *const kKindNames[MOD_AUDIO_KIND_COUNT] = { "rom", "sample", "stream", "sequence" };
static const char *const kBusNames[MOD_AUDIO_BUS_COUNT + 1] = { "music", "sfx", "voice", "jingle", "master" };
static const char *const kPlayerNames[NUM_MUSIC_PLAYERS] = { "bgm", "se1", "se2", "se3" };

static void RegisterGameFiles(void);

static void EnsureReady(void)
{
    if (sReady) {
        return;
    }
    sReady = TRUE;
    sRomCueCount = gSongCount;
    sCueCount = sRomCueCount;
    sCues = (Cue *)calloc((size_t)sCueCount, sizeof(Cue));
    sRomNumberNames = calloc((size_t)sCueCount, sizeof(*sRomNumberNames));
    if (sCues == NULL || sRomNumberNames == NULL) {
        fprintf(stderr, "[audio] out of memory for the cue table\n");
        abort();
    }
    for (int i = 0; i < sRomCueCount; i++) {
        Cue *cue = &sCues[i];
        int player = gSongTable[i].ms;
        snprintf(sRomNumberNames[i], sizeof(sRomNumberNames[i]), "rom.%d", i);
        cue->name = sRomNumberNames[i];
        cue->kind = MOD_AUDIO_KIND_ROM;
        cue->state = CUE_GAME;
        cue->player = (s8)((player >= 0 && player < NUM_MUSIC_PLAYERS) ? player : 0);
        cue->bus = (cue->player == 0) ? MOD_AUDIO_BUS_MUSIC : MOD_AUDIO_BUS_SFX;
        cue->ownerMod = -1;
        cue->reservedBy = -1;
        cue->lastStarted = -1;
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        const ModAudioRomName *n = &gModAudioRomNames[i];
        if (n->number >= sRomCueCount || n->alias) {
            continue;
        }
        sCues[n->number].name = n->name;
        switch (n->group) {
            case 'v':
                sCues[n->number].bus = MOD_AUDIO_BUS_VOICE;
                break;
            case 'j':
                sCues[n->number].bus = MOD_AUDIO_BUS_JINGLE;
                break;
            case 'm':
                sCues[n->number].bus = MOD_AUDIO_BUS_MUSIC;
                break;
            default:
                sCues[n->number].bus = MOD_AUDIO_BUS_SFX;
                break;
        }
    }
    RegisterGameFiles();
}

/* A cue that exists for everyone: the game's, or a mod's that was registered (loaded or not). */
static bool32 CueExists(int number) { return number >= 0 && number < sCueCount && sCues[number].state != CUE_RESERVED; }

/* A cue that makes sound when started. */
static bool32 CuePlayable(int number)
{
    return number >= 0 && number < sCueCount && (sCues[number].state == CUE_GAME || sCues[number].state == CUE_LOADED);
}

/* A cue the sequencer plays from a song: one of the game's, or a sequence cue that loaded. */
static bool32 IsSeq(int number)
{
    return number >= 0 && number < sCueCount
           && (sCues[number].state == CUE_GAME || (sCues[number].state == CUE_LOADED && sCues[number].kind == MOD_AUDIO_KIND_SEQUENCE));
}

/* The song of such a cue; NULL for any other. */
static struct MP2KSongHeader *SongOf(int number)
{
    if (number < 0 || number >= sCueCount) {
        return NULL;
    }
    if (sCues[number].state == CUE_GAME) {
        return gSongTable[number].header;
    }
    return (IsSeq(number)) ? SoundStore_SongHeader(sCues[number].song) : NULL;
}

int ModAudio_CueCount(void)
{
    EnsureReady();
    return sCueCount;
}

int ModAudio_RomCueCount(void)
{
    EnsureReady();
    return sRomCueCount;
}

/* Any slot with this name, reserved ones included. */
static int FindSlot(const char *name)
{
    if (strncmp(name, "rom.", 4) == 0 && name[4] >= '0' && name[4] <= '9') {
        /* digits only, no sign, no leading zero except "rom.0" itself */
        const char *d = name + 4;
        long n = 0;
        if (d[0] == '0' && d[1] != '\0') {
            return MOD_AUDIO_NO_CUE;
        }
        for (; *d != '\0'; d++) {
            if (*d < '0' || *d > '9' || n > 100000) {
                return MOD_AUDIO_NO_CUE;
            }
            n = n * 10 + (*d - '0');
        }
        return (n < sRomCueCount) ? (int)n : MOD_AUDIO_NO_CUE;
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (strcmp(gModAudioRomNames[i].name, name) == 0) {
            return (gModAudioRomNames[i].number < sRomCueCount) ? gModAudioRomNames[i].number : MOD_AUDIO_NO_CUE;
        }
    }
    for (int i = sRomCueCount; i < sCueCount; i++) {
        if (sCues[i].name != NULL && strcmp(sCues[i].name, name) == 0) {
            return i;
        }
    }
    return MOD_AUDIO_NO_CUE;
}

int ModAudio_FindCue(const char *name)
{
    int slot;
    EnsureReady();
    if (name == NULL || name[0] == '\0') {
        return MOD_AUDIO_NO_CUE;
    }
    slot = FindSlot(name);
    return CueExists(slot) ? slot : MOD_AUDIO_NO_CUE;
}

int ModAudio_FindCueOrReserved(const char *name)
{
    EnsureReady();
    return (name != NULL && name[0] != '\0') ? FindSlot(name) : MOD_AUDIO_NO_CUE;
}

const char *ModAudio_CueName(int number)
{
    EnsureReady();
    return CueExists(number) ? sCues[number].name : NULL;
}

const char *ModAudio_CueNameOrReserved(int number)
{
    EnsureReady();
    return (number >= 0 && number < sCueCount) ? sCues[number].name : NULL;
}

/* ---------- replacements: the list (applied only by RouteCue below) ---------- */

/* The owner of the replacements made for the game's own sound files (songs.json naming a
 * .wav / .ogg for a number). They come last: anything a mod does goes before them. */
static const char kGameFilesOwner[] = "(game files)";

/* Position in the order replacements are considered: scripted ones newest first, then the
 * "song_remaps" entries oldest first, then the game's own sound files. */
static s64 ReplacementRank(const Replacement *r)
{
    if (r->scripted) {
        return (s64)(0xFFFFFFFFu - r->order);
    }
    return ((strcmp(r->owner, kGameFilesOwner) == 0) ? (s64)0x200000000 : (s64)0x100000000) + (s64)r->order;
}

/* The next replacement of `from` after rank *last (start with -1); NULL when there is none. */
static Replacement *NextReplacement(int from, s64 *last)
{
    Replacement *best = NULL;
    for (int i = 0; i < sReplCount; i++) {
        Replacement *r = &sRepl[i];
        if (r->from == from && ReplacementRank(r) > *last && (best == NULL || ReplacementRank(r) < ReplacementRank(best))) {
            best = r;
        }
    }
    if (best != NULL) {
        *last = ReplacementRank(best);
    }
    return best;
}

/* The first replacement of `number` whose cue can sound; with conditions counted or passed over. */
static const Replacement *ReplacementInForce(int number, bool32 withConditions)
{
    s64 last = -1;
    Replacement *r;
    while ((r = NextReplacement(number, &last)) != NULL) {
        if (CuePlayable(r->to) && (withConditions || r->condition == MOD_AUDIO_NO_CONDITION)) {
            return r;
        }
    }
    return NULL;
}

bool32 ModAudio_GetCueInfo(int number, ModAudioCueInfo *out)
{
    EnsureReady();
    if (!CueExists(number) || sCues[number].name == NULL) {
        return FALSE;
    }
    if (out != NULL) {
        const Cue *cue = &sCues[number];
        memset(out, 0, sizeof(*out));
        out->number = number;
        out->name = cue->name;
        out->kind = (ModAudioKind)cue->kind;
        out->bus = (ModAudioBus)cue->bus;
        out->player = cue->player;
        out->ownerMod = cue->ownerMod;
        out->replacedBy = MOD_AUDIO_NO_CUE;
        {
            const Replacement *r = ReplacementInForce(number, TRUE);
            if (r != NULL) {
                out->replacedBy = r->to;
                out->replacedWhen = (r->condition != MOD_AUDIO_NO_CONDITION);
                out->replacedByMod = r->owner;
            }
        }
        out->file = cue->file;
        out->error = cue->error;
        out->frames = cue->frames;
        out->rate = cue->rate;
        out->channels = cue->channels;
        out->volume = cue->volume;
        out->pitchVariance = cue->pitchVariance;
        out->maxInstances = cue->maxInstances;
        out->priority = cue->priority;
        out->loops = cue->loops;
        out->loopStart = cue->loopStart;
        out->loopEnd = cue->loopEnd;
        out->speedUp = cue->speedUp;
        out->speedCue = cue->speedCue;
    }
    return TRUE;
}

const char *ModAudio_CueAlias(int number, int index)
{
    EnsureReady();
    if (number < 0 || number >= sRomCueCount || index < 0) {
        return NULL;
    }
    /* "rom.<number>" first (unless that is the cue's own name), then the other constants */
    if (sCues[number].name != sRomNumberNames[number]) {
        if (index == 0) {
            return sRomNumberNames[number];
        }
        index--;
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (gModAudioRomNames[i].number == number && gModAudioRomNames[i].alias && index-- == 0) {
            return gModAudioRomNames[i].name;
        }
    }
    return NULL;
}

const char *ModAudio_KindName(ModAudioKind kind) { return ((unsigned)kind < MOD_AUDIO_KIND_COUNT) ? kKindNames[kind] : NULL; }

const char *ModAudio_BusName(ModAudioBus bus) { return ((unsigned)bus <= MOD_AUDIO_BUS_COUNT) ? kBusNames[bus] : NULL; }

const char *ModAudio_PlayerName(int player) { return (player >= 0 && player < NUM_MUSIC_PLAYERS) ? kPlayerNames[player] : NULL; }

static int FindIn(const char *const *names, int count, const char *name)
{
    for (int i = 0; name != NULL && i < count; i++) {
        if (strcmp(names[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

int ModAudio_FindKind(const char *name) { return FindIn(kKindNames, MOD_AUDIO_KIND_COUNT, name); }

int ModAudio_FindBus(const char *name) { return FindIn(kBusNames, MOD_AUDIO_BUS_COUNT, name); }

static bool32 IsPlayingRaw(int number);

static void DropReplacement(int index)
{
    Replacement gone = sRepl[index];
    sRepl[index] = sRepl[--sReplCount];
    free(gone.owner);
    if (gone.condition != MOD_AUDIO_NO_CONDITION) {
        ModAudioHook_FreeCondition(gone.condition);
    }
}

/* The replacements of `from` changed. What its last start began is remembered only while that
 * still sounds (a stop of `from` must reach it); otherwise the new state of things decides. */
static void ReplacementsChanged(int from)
{
    if (from >= 0 && from < sCueCount && sCues[from].lastStarted >= 0) {
        int last = sCues[from].lastStarted;
        if (last >= sCueCount || !CuePlayable(last) || !IsPlayingRaw(last)) {
            sCues[from].lastStarted = -1;
        }
    }
}

static bool32 AddReplacement(const char *ownerMod, int from, int to, int condition, bool32 scripted)
{
    Replacement *r;
    char *owner;
    EnsureReady();
    if (ownerMod == NULL) {
        ownerMod = "";
    }
    if (from < 0 || from >= sCueCount || to < 0 || to >= sCueCount || from == to) {
        return FALSE;
    }
    if (scripted) {
        /* one per mod and cue: replacing again changes it, and makes it the newest */
        for (int i = sReplCount - 1; i >= 0; i--) {
            if (sRepl[i].scripted && sRepl[i].from == from && strcmp(sRepl[i].owner, ownerMod) == 0) {
                DropReplacement(i);
            }
        }
    }
    if (sReplCount == sReplCap) {
        int cap = (sReplCap > 0) ? sReplCap * 2 : 16;
        Replacement *grown = (Replacement *)realloc(sRepl, (size_t)cap * sizeof(Replacement));
        if (grown == NULL) {
            return FALSE;
        }
        sRepl = grown;
        sReplCap = cap;
    }
    owner = (char *)malloc(strlen(ownerMod) + 1);
    if (owner == NULL) {
        return FALSE;
    }
    strcpy(owner, ownerMod);
    r = &sRepl[sReplCount++];
    r->from = from;
    r->to = to;
    r->condition = condition;
    r->order = ++sReplOrder;
    r->scripted = scripted ? TRUE : FALSE;
    r->owner = owner;
    ReplacementsChanged(from);
    return TRUE;
}

bool32 ModAudio_Replace(const char *ownerMod, int from, int to, int condition) { return AddReplacement(ownerMod, from, to, condition, TRUE); }

bool32 ModAudio_AddRemap(const char *ownerMod, int from, int to) { return AddReplacement(ownerMod, from, to, MOD_AUDIO_NO_CONDITION, FALSE); }

bool32 ModAudio_Restore(const char *ownerMod, int from)
{
    bool32 any = FALSE;
    EnsureReady();
    if (ownerMod == NULL) {
        ownerMod = "";
    }
    for (int i = sReplCount - 1; i >= 0; i--) {
        if (sRepl[i].from == from && strcmp(sRepl[i].owner, ownerMod) == 0) {
            DropReplacement(i);
            any = TRUE;
        }
    }
    if (any) {
        ReplacementsChanged(from);
    }
    return any;
}

int ModAudio_ReplacementCount(void) { return sReplCount; }

int ModAudio_Resolve(int number)
{
    const Replacement *r;
    EnsureReady();
    if (number < 0 || number >= sCueCount) {
        return number;
    }
    r = ReplacementInForce(number, FALSE);
    return (r != NULL) ? r->to : number;
}

/* ---------- events: noted here, reported at the end of ModAudio_BeginFrame ---------- */

static void QueueEvent(int kind, int cue, int reason, int previous)
{
    ModAudioEvent *e;
    if (!ModAudioHook_Listening(kind) || sQueueCount >= MAX_QUEUED_EVENTS) {
        return; /* more than a frame can hold: the rest of this frame's are not reported */
    }
    e = &sQueue[sQueueCount++];
    memset(e, 0, sizeof(*e));
    e->kind = kind;
    e->cue = cue;
    e->requested = cue;
    e->previous = previous;
    e->bus = (cue >= 0 && cue < sCueCount) ? sCues[cue].bus : -1;
    e->reason = reason;
}

ModAudioSource ModAudio_SetSource(ModAudioSource source)
{
    ModAudioSource before = sSource;
    sSource = source;
    return before;
}

/* ---------- buses ---------- */

float ModAudio_BusVolume(int bus) { return (bus >= 0 && bus <= MOD_AUDIO_BUS_COUNT) ? gUserSettings.audioBusVolume[bus] : 1.0f; }

void ModAudio_SetBusVolume(int bus, float volume)
{
    if (bus >= 0 && bus <= MOD_AUDIO_BUS_COUNT && volume == volume) {
        gUserSettings.audioBusVolume[bus] = (volume < 0.0f) ? 0.0f : (volume > 1.0f) ? 1.0f : volume;
    }
}

bool32 ModAudio_BusMuted(int bus) { return (bus >= 0 && bus <= MOD_AUDIO_BUS_COUNT) ? gUserSettings.audioBusMuted[bus] : FALSE; }

void ModAudio_SetBusMuted(int bus, bool32 muted)
{
    if (bus >= 0 && bus <= MOD_AUDIO_BUS_COUNT) {
        gUserSettings.audioBusMuted[bus] = muted ? TRUE : FALSE;
    }
}

static float BusGain(int bus)
{
    if (bus < 0 || bus > MOD_AUDIO_BUS_COUNT) {
        return 1.0f;
    }
    return gUserSettings.audioBusMuted[bus] ? 0.0f : gUserSettings.audioBusVolume[bus];
}

/* ---------- decoding: everything becomes interleaved float, 1 or 2 channels ---------- */

typedef struct {
    float *pcm;
    u32 frames, rate;
    int channels;
} Decoded;

static u32 Le16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 Le32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u32 Be16(const u8 *p) { return ((u32)p[0] << 8) | (u32)p[1]; }
static u32 Be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3]; }

static bool32 OverCap(u64 frames, int channels, size_t budget, char *err, size_t errSize)
{
    u64 bytes = frames * (u64)channels * sizeof(float);
    if (bytes > (u64)budget) {
        snprintf(err, errSize, "too large: %llu bytes decoded, %llu of the mod's %llu are left", (unsigned long long)bytes,
                 (unsigned long long)budget, (unsigned long long)MOD_AUDIO_SAMPLE_CAP_BYTES);
        return TRUE;
    }
    return FALSE;
}

/* One stored sample to float. bits: 8, 16, 24 or 32; isFloat: 32-bit IEEE; 8-bit is unsigned unless signed8. */
static float PcmSample(const u8 *p, int bits, bool32 bigEndian, bool32 isFloat, bool32 signed8)
{
    float v;
    if (bits == 8) {
        v = signed8 ? (float)(s8)p[0] / 128.0f : ((float)p[0] - 128.0f) / 128.0f;
    } else if (bits == 16) {
        v = (float)(s16)(bigEndian ? Be16(p) : Le16(p)) / 32768.0f;
    } else if (bits == 24) {
        u32 u = bigEndian ? (((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2]) : ((u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16));
        s32 s = (s32)(u ^ 0x800000u) - 0x800000;
        v = (float)s / 8388608.0f;
    } else {
        u32 u = bigEndian ? Be32(p) : Le32(p);
        if (isFloat) {
            memcpy(&v, &u, sizeof(v));
            if (!(v == v) || v > 8.0f || v < -8.0f) {
                v = 0.0f;
            }
        } else {
            v = (float)((double)(s32)u / 2147483648.0);
        }
    }
    return v;
}

/* PCM bytes to float. */
static bool32 ConvertPcm(const u8 *src, u64 frames, int channels, int bits, bool32 bigEndian, bool32 isFloat, bool32 signed8, Decoded *out)
{
    size_t count = (size_t)frames * (size_t)channels;
    float *pcm = (float *)malloc(count * sizeof(float));
    if (pcm == NULL) {
        return FALSE;
    }
    for (size_t i = 0; i < count; i++) {
        pcm[i] = PcmSample(src + i * (size_t)(bits / 8), bits, bigEndian, isFloat, signed8);
    }
    out->pcm = pcm;
    out->frames = (u32)frames;
    out->channels = channels;
    return TRUE;
}

typedef struct {
    const u8 *data; /* the first sample */
    u32 frames, rate;
    int channels, bits;
    bool8 isFloat;
} WavInfo;

/* What a .wav holds, without decoding it. */
static bool32 ParseWav(const u8 *d, size_t size, WavInfo *out, char *err, size_t errSize)
{
    const u8 *fmt = NULL, *data = NULL;
    u32 fmtSize = 0, dataSize = 0;
    u32 tag, channels, rate, bits, block;
    size_t at = 12;
    if (size < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) {
        snprintf(err, errSize, "malformed WAV: no RIFF/WAVE header");
        return FALSE;
    }
    while (at + 8 <= size) {
        u32 len = Le32(d + at + 4);
        size_t left = size - at - 8;
        if (memcmp(d + at, "fmt ", 4) == 0 && fmt == NULL) {
            fmt = d + at + 8;
            fmtSize = (len <= left) ? len : (u32)left;
        } else if (memcmp(d + at, "data", 4) == 0 && data == NULL) {
            data = d + at + 8;
            dataSize = (len <= left) ? len : (u32)left; /* a data chunk cut short plays what is there */
        }
        if ((size_t)len > left) {
            break;
        }
        at += 8 + (size_t)len + (len & 1);
    }
    if (fmt == NULL || fmtSize < 16) {
        snprintf(err, errSize, "malformed WAV: no format chunk");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "malformed WAV: no data chunk");
        return FALSE;
    }
    tag = Le16(fmt);
    channels = Le16(fmt + 2);
    rate = Le32(fmt + 4);
    block = Le16(fmt + 12);
    bits = Le16(fmt + 14);
    if (tag == 0xFFFE && fmtSize >= 26) {
        tag = Le16(fmt + 24); /* WAVE_FORMAT_EXTENSIBLE: the first two bytes of the sub-format */
    }
    if (tag != 1 && tag != 3) {
        snprintf(err, errSize, "unsupported WAV: format tag %u (only PCM and 32-bit float)", (unsigned)tag);
        return FALSE;
    }
    if (channels < 1 || channels > 2) {
        snprintf(err, errSize, "unsupported WAV: %u channels (only mono and stereo)", (unsigned)channels);
        return FALSE;
    }
    if ((tag == 1 && bits != 8 && bits != 16 && bits != 24 && bits != 32) || (tag == 3 && bits != 32)) {
        snprintf(err, errSize, "unsupported WAV: %u bits per sample", (unsigned)bits);
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        snprintf(err, errSize, "malformed WAV: sample rate %u", (unsigned)rate);
        return FALSE;
    }
    if (block != channels * (bits / 8)) {
        snprintf(err, errSize, "malformed WAV: block size %u for %u channels of %u bits", (unsigned)block, (unsigned)channels, (unsigned)bits);
        return FALSE;
    }
    if (dataSize / block == 0) {
        snprintf(err, errSize, "malformed WAV: no samples");
        return FALSE;
    }
    out->data = data;
    out->frames = dataSize / block;
    out->rate = rate;
    out->channels = (int)channels;
    out->bits = (int)bits;
    out->isFloat = (tag == 3);
    return TRUE;
}

static bool32 DecodeWav(const u8 *d, size_t size, size_t budget, Decoded *out, char *err, size_t errSize)
{
    WavInfo wav;
    if (!ParseWav(d, size, &wav, err, errSize)) {
        return FALSE;
    }
    if (OverCap(wav.frames, wav.channels, budget, err, errSize)) {
        return FALSE;
    }
    if (!ConvertPcm(wav.data, wav.frames, wav.channels, wav.bits, FALSE, wav.isFloat, FALSE, out)) {
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    out->rate = wav.rate;
    return TRUE;
}

/* 80-bit extended (the sample rate of an AIFF) to a whole number of Hz; 0 when out of range. */
static u32 Extended80(const u8 *p)
{
    int exponent = (int)(((u32)(p[0] & 0x7F) << 8) | p[1]) - 16383;
    u64 mantissa = ((u64)Be32(p + 2) << 32) | Be32(p + 6);
    if (exponent < 0 || exponent > 30) {
        return 0;
    }
    return (u32)(mantissa >> (63 - exponent));
}

static bool32 DecodeAiff(const u8 *d, size_t size, size_t budget, Decoded *out, char *err, size_t errSize)
{
    const u8 *comm = NULL, *ssnd = NULL;
    u32 commSize = 0, ssndSize = 0;
    u32 channels, frames, bits, rate, offset, bytesPer;
    bool32 aifc, littleEndian = FALSE, isFloat = FALSE;
    size_t at = 12;
    if (size < 12 || memcmp(d, "FORM", 4) != 0 || (memcmp(d + 8, "AIFF", 4) != 0 && memcmp(d + 8, "AIFC", 4) != 0)) {
        snprintf(err, errSize, "malformed AIFF: no FORM/AIFF header");
        return FALSE;
    }
    aifc = (memcmp(d + 8, "AIFC", 4) == 0);
    while (at + 8 <= size) {
        u32 len = Be32(d + at + 4);
        size_t left = size - at - 8;
        if (memcmp(d + at, "COMM", 4) == 0 && comm == NULL) {
            comm = d + at + 8;
            commSize = (len <= left) ? len : (u32)left;
        } else if (memcmp(d + at, "SSND", 4) == 0 && ssnd == NULL) {
            ssnd = d + at + 8;
            ssndSize = (len <= left) ? len : (u32)left;
        }
        if ((size_t)len > left) {
            break;
        }
        at += 8 + (size_t)len + (len & 1);
    }
    if (comm == NULL || commSize < 18) {
        snprintf(err, errSize, "malformed AIFF: no COMM chunk");
        return FALSE;
    }
    if (ssnd == NULL || ssndSize < 8) {
        snprintf(err, errSize, "malformed AIFF: no SSND chunk");
        return FALSE;
    }
    channels = Be16(comm);
    frames = Be32(comm + 2);
    bits = Be16(comm + 6);
    rate = Extended80(comm + 8);
    if (aifc) {
        if (commSize < 22) {
            snprintf(err, errSize, "malformed AIFF: AIFC without a compression type");
            return FALSE;
        }
        if (memcmp(comm + 18, "sowt", 4) == 0) {
            littleEndian = TRUE;
        } else if (memcmp(comm + 18, "fl32", 4) == 0 || memcmp(comm + 18, "FL32", 4) == 0) {
            isFloat = TRUE;
        } else if (memcmp(comm + 18, "NONE", 4) != 0) {
            snprintf(err, errSize, "unsupported AIFF: compression '%.4s' (only uncompressed)", (const char *)(comm + 18));
            return FALSE;
        }
    }
    if (channels < 1 || channels > 2) {
        snprintf(err, errSize, "unsupported AIFF: %u channels (only mono and stereo)", (unsigned)channels);
        return FALSE;
    }
    if (bits < 1 || bits > 32 || (isFloat && bits != 32)) {
        snprintf(err, errSize, "unsupported AIFF: %u bits per sample", (unsigned)bits);
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        snprintf(err, errSize, "malformed AIFF: sample rate out of range");
        return FALSE;
    }
    bytesPer = (bits + 7) / 8;
    offset = Be32(ssnd);
    if ((u64)offset + 8 > ssndSize) {
        snprintf(err, errSize, "malformed AIFF: sound data offset past the chunk");
        return FALSE;
    }
    if ((u64)frames * channels * bytesPer > ssndSize - 8 - offset) {
        frames = (ssndSize - 8 - offset) / (channels * bytesPer); /* cut short: play what is there */
    }
    if (frames == 0) {
        snprintf(err, errSize, "malformed AIFF: no samples");
        return FALSE;
    }
    if (OverCap(frames, (int)channels, budget, err, errSize)) {
        return FALSE;
    }
    if (!ConvertPcm(ssnd + 8 + offset, frames, (int)channels, (int)bytesPer * 8, !littleEndian, isFloat, TRUE, out)) {
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    out->rate = rate;
    return TRUE;
}

static bool32 DecodeOgg(const u8 *d, size_t size, size_t budget, Decoded *out, char *err, size_t errSize)
{
    int channels = 0, rate = 0, tooBig = 0, stbError = 0;
    unsigned int frames = 0;
    float *pcm;
    if (size < 4 || memcmp(d, "OggS", 4) != 0) {
        snprintf(err, errSize, "malformed Ogg Vorbis: no OggS header");
        return FALSE;
    }
    if (size > 0x7FFFFFFFu) {
        snprintf(err, errSize, "too large: the file itself is over 2 GB");
        return FALSE;
    }
    pcm = Sa3Vorbis_Decode(d, (int)size, &channels, &rate, &frames, (unsigned long long)(budget / sizeof(float)), &tooBig, &stbError);
    if (pcm == NULL) {
        if (tooBig) {
            OverCap(frames, channels, budget, err, errSize);
        } else {
            snprintf(err, errSize, "malformed Ogg Vorbis: decoder error %d (not a Vorbis stream, damaged, or more than two channels)", stbError);
        }
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        free(pcm);
        snprintf(err, errSize, "malformed Ogg Vorbis: sample rate %d", rate);
        return FALSE;
    }
    out->pcm = pcm;
    out->frames = frames;
    out->rate = (u32)rate;
    out->channels = channels;
    return TRUE;
}

static bool32 HasSuffix(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcasecmp(s + n - m, suffix) == 0;
}

/* `data` is the file (NULL: it was not found); it is not freed here. */
static bool32 DecodeData(const u8 *data, size_t size, const char *file, size_t budget, Decoded *out, char *err, size_t errSize)
{
    bool32 wav = HasSuffix(file, ".wav"), aif = HasSuffix(file, ".aif") || HasSuffix(file, ".aiff"), ogg = HasSuffix(file, ".ogg");
    memset(out, 0, sizeof(*out));
    if (!wav && !aif && !ogg) {
        snprintf(err, errSize, "unsupported format (a sound file is .wav, .aif, .aiff or .ogg)");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "file not found");
        return FALSE;
    }
    return wav ? DecodeWav(data, size, budget, out, err, errSize)
           : aif ? DecodeAiff(data, size, budget, out, err, errSize)
                 : DecodeOgg(data, size, budget, out, err, errSize);
}

static bool32 DecodeFile(const char *path, const char *file, size_t budget, Decoded *out, char *err, size_t errSize)
{
    size_t size = 0;
    bool32 known = HasSuffix(file, ".wav") || HasSuffix(file, ".aif") || HasSuffix(file, ".aiff") || HasSuffix(file, ".ogg");
    u8 *data = (known && path != NULL) ? ModUtil_ReadFile(path, &size) : NULL;
    bool32 ok = DecodeData(data, size, file, budget, out, err, errSize);
    free(data);
    return ok;
}

bool32 ModAudio_DecodeFileMono(const char *path, float **outMono, u32 *outFrames, u32 *outRate, char *err, size_t errSize)
{
    Decoded d;
    *outMono = NULL;
    *outFrames = *outRate = 0;
    if (!DecodeFile(path, path, MOD_AUDIO_SAMPLE_CAP_BYTES, &d, err, errSize)) {
        return FALSE;
    }
    if (d.channels == 2) {
        for (u32 i = 0; i < d.frames; i++) {
            d.pcm[i] = (d.pcm[i * 2] + d.pcm[i * 2 + 1]) * 0.5f;
        }
    }
    *outMono = d.pcm;
    *outFrames = d.frames;
    *outRate = d.rate;
    return TRUE;
}

bool32 ModAudio_DecodeDataMono(const u8 *data, size_t size, const char *file, float **outMono, u32 *outFrames, u32 *outRate, char *err,
                               size_t errSize)
{
    Decoded d;
    *outMono = NULL;
    *outFrames = *outRate = 0;
    if (!DecodeData(data, size, (file != NULL) ? file : "", MOD_AUDIO_SAMPLE_CAP_BYTES, &d, err, errSize)) {
        return FALSE;
    }
    if (d.channels == 2) {
        for (u32 i = 0; i < d.frames; i++) {
            d.pcm[i] = (d.pcm[i * 2] + d.pcm[i * 2 + 1]) * 0.5f;
        }
    }
    *outMono = d.pcm;
    *outFrames = d.frames;
    *outRate = d.rate;
    return TRUE;
}

/* ---------- stream cues: reading the file in blocks ---------- */

static void ReaderClose(Reader *r)
{
    if (r->vorbis != NULL) {
        Sa3Vorbis_Close(r->vorbis);
        r->vorbis = NULL;
    }
    if (r->buf != NULL) {
        free(r->buf);
        r->buf = NULL;
        sOpenStreams--;
    }
    r->cue = -1;
    r->bufCount = 0;
}

/* Makes the block hold the frames from `frame` on. What cannot be read is silence. */
static void ReaderFill(Reader *r, int number, u32 frame)
{
    const Cue *cue = &sCues[number];
    u32 count = (frame < cue->frames) ? cue->frames - frame : 0;
    size_t channels = cue->channels;
    if (count > MOD_AUDIO_STREAM_BLOCK) {
        count = MOD_AUDIO_STREAM_BLOCK;
    }
    if (r->cue != number) {
        if (r->vorbis != NULL) {
            Sa3Vorbis_Close(r->vorbis);
            r->vorbis = NULL;
        }
        r->cue = number;
        r->cursor = 0;
        if (cue->encKind == ENC_OGG) {
            int ch = 0, rate = 0, stbError = 0;
            unsigned int frames = 0;
            r->vorbis = Sa3Vorbis_Open(cue->enc, (int)cue->encSize, &ch, &rate, &frames, &stbError);
        }
    }
    if (r->buf == NULL) {
        r->buf = (float *)malloc((size_t)MOD_AUDIO_STREAM_BLOCK * 2 * sizeof(float));
        if (r->buf == NULL) {
            r->bufCount = 0;
            return;
        }
        sOpenStreams++;
    }
    r->bufStart = frame;
    r->bufCount = count;
    if (count == 0) {
        return;
    }
    if (cue->encKind == ENC_WAV) {
        size_t bytes = (size_t)(cue->wavBits / 8);
        const u8 *p = cue->enc + cue->wavOffset + (size_t)frame * channels * bytes;
        for (size_t i = 0; i < (size_t)count * channels; i++) {
            r->buf[i] = PcmSample(p + i * bytes, cue->wavBits, FALSE, cue->wavFloat, FALSE);
        }
    } else {
        int got = 0;
        if (r->vorbis != NULL && (r->cursor == frame || Sa3Vorbis_Seek(r->vorbis, frame))) {
            got = Sa3Vorbis_Read(r->vorbis, (int)channels, r->buf, (int)count);
        }
        if (got < 0) {
            got = 0;
        }
        memset(r->buf + (size_t)got * channels, 0, ((size_t)count - (size_t)got) * channels * sizeof(float));
    }
    r->cursor = frame + count;
}

/* One frame of a cue's sound, for the voice that plays it. */
static void CueFrame(Voice *v, int number, u32 index, float *out)
{
    const Cue *cue = &sCues[number];
    if (cue->pcm != NULL) {
        if (cue->channels == 2) {
            out[0] = cue->pcm[(size_t)index * 2];
            out[1] = cue->pcm[(size_t)index * 2 + 1];
        } else {
            out[0] = out[1] = cue->pcm[index];
        }
        return;
    }
    if (v->reader.cue != number || v->reader.buf == NULL || index < v->reader.bufStart || index >= v->reader.bufStart + v->reader.bufCount) {
        ReaderFill(&v->reader, number, index);
    }
    if (v->reader.buf == NULL || index < v->reader.bufStart || index >= v->reader.bufStart + v->reader.bufCount) {
        out[0] = out[1] = 0.0f;
    } else if (cue->channels == 2) {
        out[0] = v->reader.buf[(size_t)(index - v->reader.bufStart) * 2];
        out[1] = v->reader.buf[(size_t)(index - v->reader.bufStart) * 2 + 1];
    } else {
        out[0] = out[1] = v->reader.buf[index - v->reader.bufStart];
    }
}

/* The frames at `at` and `next`, each read once and in the order the file is played, so a
 * stream's decoder only ever moves forward except at the loop. */
static void VoiceFrames(Voice *v, int number, u32 at, u32 next, const float **a, const float **b)
{
    if (!v->haveCur || v->curIdx != at) {
        if (v->haveNxt && v->nxtIdx == at) {
            v->cur[0] = v->nxt[0];
            v->cur[1] = v->nxt[1];
        } else {
            CueFrame(v, number, at, v->cur);
        }
        v->curIdx = at;
        v->haveCur = TRUE;
    }
    if (!v->haveNxt || v->nxtIdx != next) {
        if (next == at) {
            v->nxt[0] = v->cur[0];
            v->nxt[1] = v->cur[1];
        } else {
            CueFrame(v, number, next, v->nxt);
        }
        v->nxtIdx = next;
        v->haveNxt = TRUE;
    }
    *a = v->cur;
    *b = v->nxt;
}

int ModAudio_OpenStreamCount(void) { return sOpenStreams; }

/* ---------- voices ---------- */

static struct MP2KPlayerState *PlayerInfo(int player);
static void PendingFrame(void);
static void NoteRomStopped(int player);
static u16 FadeSpeed(float seconds);

static void EndVoice(Voice *v)
{
    v->active = FALSE;
    ReaderClose(&v->reader);
}

/* "audio_stop" for a free sound. One that is on a sequencer player is reported by its player. */
static void VoiceStopEvent(const Voice *v, int reason)
{
    if (!v->quiet) {
        QueueEvent(MOD_AUDIO_EV_STOP, v->cue, reason, MOD_AUDIO_NO_CUE);
    }
}

/* The sequencer player a sound is on is stopped (or faded out); the sound follows it. */
static void StopHosted(int player, float fade)
{
    struct MP2KPlayerState *info = PlayerInfo(player);
    if (fade > 0.0f && (info->status & MUSICPLAYER_STATUS_TRACK) != 0 && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0) {
        MPlayFadeOut(info, FadeSpeed(fade)); /* reported when it has faded, as its end */
    } else {
        NoteRomStopped(player);
        MPlayStop(info);
    }
}

/* End over 5 ms (or `fade` seconds); the voice no longer counts as an instance of its cue. */
static void ReleaseVoice(Voice *v, float fade)
{
    float samples = fade * (float)MOD_AUDIO_OUTPUT_RATE;
    if (!v->active || v->ending) {
        return;
    }
    if (v->host >= 0) {
        StopHosted(v->host, fade);
        return;
    }
    VoiceStopEvent(v, MOD_AUDIO_REASON_STOP);
    if (v->paused || v->resting || v->delay > 0 || !v->hasGain) {
        EndVoice(v); /* nothing of it is sounding: no fade needed */
        return;
    }
    if (samples < (float)STEAL_FADE_SAMPLES) {
        samples = (float)STEAL_FADE_SAMPLES;
    }
    v->ending = TRUE;
    v->fadeStep = -v->fade / samples;
    if (v->fadeStep >= 0.0f) {
        EndVoice(v);
    }
}

static void StopVoicesOfCue(int number, bool32 atOnce, float fade)
{
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active && sVoices[i].cue == number) {
            if (atOnce) {
                if (!sVoices[i].ending) {
                    VoiceStopEvent(&sVoices[i], MOD_AUDIO_REASON_STOP);
                }
                EndVoice(&sVoices[i]);
            } else {
                ReleaseVoice(&sVoices[i], fade);
            }
        }
    }
}

int ModAudio_InstanceCount(int number)
{
    int n = 0;
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        n += (sVoices[i].active && !sVoices[i].ending && sVoices[i].cue == number);
    }
    return n;
}

int ModAudio_VoiceCount(void)
{
    int n = 0;
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        n += (sVoices[i].active && !sVoices[i].ending);
    }
    return n;
}

static float Clamp(float v, float lo, float hi) { return (v == v) ? ((v < lo) ? lo : (v > hi) ? hi : v) : lo; }

/* The registry's own random numbers (pitch variance): never the game's, so a mod sound cannot
 * change the simulation. */
static float NextRandomUnit(void)
{
    sRandom = sRandom * 1664525u + 1013904223u;
    return (float)(sRandom >> 8) / 16777216.0f; /* 0 .. 1 */
}

/* A sound on a sequencer player gives the player up: it ends as a free sound would (5 ms),
 * without a report of its own. */
static void LetGoOfPlayer(Voice *v)
{
    v->host = -1;
    ReleaseVoice(v, 0.0f);
}

static void EndHostedVoices(int player)
{
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active && sVoices[i].host == player) {
            LetGoOfPlayer(&sVoices[i]);
        }
    }
}

/* host: the sequencer player the sound is put on, -1 for a free sound. */
static u32 StartVoice(int number, const ModAudioPlayOpts *opts, int host)
{
    Cue *cue = &sCues[number];
    Voice *v = NULL;
    /* max_instances: the oldest free instance makes room */
    for (;;) {
        Voice *oldest = NULL;
        int count = 0;
        for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
            Voice *o = &sVoices[i];
            if (o->active && !o->ending && o->cue == number && o->host < 0) {
                count++;
                if (oldest == NULL || o->order < oldest->order) {
                    oldest = o;
                }
            }
        }
        if (host >= 0 || count < cue->maxInstances || oldest == NULL) {
            break;
        }
        ReleaseVoice(oldest, 0.0f);
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES && v == NULL; i++) {
        if (!sVoices[i].active) {
            v = &sVoices[i];
        }
    }
    if (v == NULL) {
        /* every voice is taken: one that is already ending goes first, then the least important */
        Voice *victim = NULL;
        for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
            Voice *o = &sVoices[i];
            if (o->ending) {
                victim = o;
                break;
            }
            if (o->host >= 0) {
                continue; /* the music is never pushed out by another sound */
            }
            if (victim == NULL || o->priority < victim->priority || (o->priority == victim->priority && o->order < victim->order)) {
                victim = o;
            }
        }
        if (victim == NULL || (!victim->ending && host < 0 && victim->priority > cue->priority)) {
            return 0;
        }
        if (!victim->ending) {
            VoiceStopEvent(victim, MOD_AUDIO_REASON_STOP);
        }
        EndVoice(victim);
        v = victim;
    }
    memset(v, 0, sizeof(*v));
    v->reader.cue = -1;
    v->host = (s8)host;
    v->quiet = (host >= 0);
    v->src = number;
    v->active = TRUE;
    v->serial = (++sSerial & ~HANDLE_ROM_BIT);
    if (v->serial == 0) {
        v->serial = (++sSerial & ~HANDLE_ROM_BIT);
    }
    v->order = ++sOrder;
    v->cue = number;
    v->bus = (u8)((opts->bus >= 0 && opts->bus < MOD_AUDIO_BUS_COUNT) ? opts->bus : cue->bus);
    v->priority = cue->priority;
    v->loop = (opts->loop || (cue->loops && !opts->noLoop)) ? TRUE : FALSE;
    v->volume = Clamp(opts->volume, 0.0f, 4.0f);
    v->pan = Clamp(opts->pan, -1.0f, 1.0f);
    v->pitch = Clamp(opts->pitch, 0.25f, 4.0f);
    v->variance = 1.0f;
    if (cue->pitchVariance > 0.0f) {
        v->variance = 1.0f + cue->pitchVariance * (2.0f * NextRandomUnit() - 1.0f);
    }
    v->delay = (s32)(Clamp(opts->delay, 0.0f, 600.0f) * (float)MOD_AUDIO_OUTPUT_RATE + 0.5f);
    v->fade = 1.0f;
    if (opts->fadeIn > 0.0f) {
        v->fade = 0.0f;
        v->fadeStep = 1.0f / (Clamp(opts->fadeIn, 0.0f, 600.0f) * (float)MOD_AUDIO_OUTPUT_RATE);
    }
    v->positional = opts->positional;
    v->x = opts->x;
    v->y = opts->y;
    return v->serial;
}

static Voice *VoiceOfHandle(u32 handle)
{
    if (handle == 0 || (handle & HANDLE_ROM_BIT)) {
        return NULL;
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active && !sVoices[i].ending && sVoices[i].serial == handle) {
            return &sVoices[i];
        }
    }
    return NULL;
}

/* Pan and level of a sound at a world position, from where the camera is now. */
static void Positional(float x, float y, float *pan, float *gain)
{
    float width = (float)DISPLAY_WIDTH;
    float dx = x - ((float)gCamera.x + width * 0.5f);
    float dy = y - ((float)gCamera.y + (float)DISPLAY_HEIGHT * 0.5f);
    float distance = sqrtf(dx * dx + dy * dy);
    *pan = Clamp(dx / (width * 0.5f), -1.0f, 1.0f);
    *gain = Clamp(1.0f - (distance - width * 0.5f) / (width * 1.5f), 0.0f, 1.0f);
}

/* ---------- handles on game cues ---------- */

static struct MP2KPlayerState *PlayerInfo(int player) { return gMPlayTable[player].info; }

static RomPlay *RomOfHandle(u32 handle)
{
    if (handle == 0 || !(handle & HANDLE_ROM_BIT)) {
        return NULL;
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state != ROM_FREE && sRomPlays[i].serial == handle) {
            return &sRomPlays[i];
        }
    }
    return NULL;
}

static bool32 SongSoundingOn(int player, const struct MP2KSongHeader *header)
{
    /* A song that was just started shows no tracks in the status until the sequencer has run
     * once; its first track is marked as starting (the test MPlayStart itself uses). */
    const struct MP2KPlayerState *info = PlayerInfo(player);
    return header != NULL && info->songHeader == header && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0
           && ((info->status & MUSICPLAYER_STATUS_TRACK) != 0 || (info->tracks[0].status & MPT_FLG_EXIST) != 0);
}

/* A song of the game is asked on its own player; a sequence cue on whichever player it is on. */
static bool32 RomSongSounding(int number)
{
    if (sCues[number].state == CUE_GAME) {
        return SongSoundingOn(sCues[number].player, gSongTable[number].header);
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        if (SongSoundingOn(p, SongOf(number))) {
            return TRUE;
        }
    }
    return FALSE;
}

/* The player a sequence cue's song is on now, else the one it goes on by its own number. */
static int SeqPlayerOf(int number)
{
    const struct MP2KSongHeader *header = SongOf(number);
    if (sCues[number].state == CUE_GAME) {
        return sCues[number].player;
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        if (header != NULL && PlayerInfo(p)->songHeader == header) {
            return p;
        }
    }
    return (sCues[number].player >= 0) ? sCues[number].player : 0;
}

/* A player that is making sound, or will once the sequencer has run. */
static bool32 PlayerSounding(int player)
{
    const struct MP2KPlayerState *info = PlayerInfo(player);
    return info->songHeader != NULL && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0
           && ((info->status & MUSICPLAYER_STATUS_TRACK) != 0 || (info->tracks[0].status & MPT_FLG_EXIST) != 0);
}

/* What MPlayStart asks before it lets a song onto a player. */
static bool32 PlayerAccepts(int player, const struct MP2KSongHeader *header)
{
    const struct MP2KPlayerState *info = PlayerInfo(player);
    if (info->lockStatus != ID_NUMBER) {
        return FALSE;
    }
    return !info->checkSongPriority
           || ((!info->songHeader || !(info->tracks[0].status & MPT_FLG_START))
               && ((info->status & MUSICPLAYER_STATUS_TRACK) == 0 || (info->status & MUSICPLAYER_STATUS_PAUSE)))
           || info->priority <= header->priority;
}

static int CueOfPlayer(int player);

/* The silent song of a mod cue (see Carrier); NULL when there is no memory for it. */
static Carrier *CarrierOf(int number)
{
    Cue *cue = &sCues[number];
    if (cue->carrier == NULL) {
        Carrier *c = (Carrier *)calloc(1, sizeof(Carrier));
        uintptr_t back;
        if (c == NULL) {
            return NULL;
        }
        back = (uintptr_t)c->track;
        c->header.trackCount = 1;
        c->header.voicegroup = (sRomCueCount > 0 && gSongTable[0].header != NULL) ? gSongTable[0].header->voicegroup : NULL;
        c->header.part[0] = c->track;
        c->track[0] = 0xB0; /* W96 */
        c->track[1] = 0xB2; /* GOTO */
        for (size_t i = 0; i < sizeof(uintptr_t); i++) {
            c->track[2 + i] = (u8)(back >> (8 * i));
        }
        c->fine = 0xB1; /* FINE */
        cue->carrier = c;
    }
    return cue->carrier;
}

/* The sequencer player a mod cue's silent song is on, or -1. */
static int HostOf(int number)
{
    const Carrier *c = sCues[number].carrier;
    for (int p = 0; c != NULL && p < NUM_MUSIC_PLAYERS; p++) {
        if (PlayerInfo(p)->songHeader == &c->header) {
            return p;
        }
    }
    return -1;
}

/* The sound on a player has run out: its silent song ends at the sequencer's next tick, as a
 * song of the game ends at its FINE. */
static void FinishCarrier(int player, int number)
{
    struct MP2KPlayerState *info = PlayerInfo(player);
    Carrier *c = sCues[number].carrier;
    if (c != NULL && info->songHeader == &c->header) {
        info->tracks[0].cmdPtr = &c->fine;
        info->tracks[0].wait = 0;
    }
}

/* A cue's silent song is taken off every player for good (the cue is going away). */
static void DetachCarrier(int number)
{
    const Carrier *c = sCues[number].carrier;
    for (int p = 0; c != NULL && p < NUM_MUSIC_PLAYERS; p++) {
        struct MP2KPlayerState *info = PlayerInfo(p);
        if (info != NULL && info->songHeader == &c->header) {
            NoteRomStopped(p);
            MPlayStop(info);
            for (int t = 0; t < info->trackCount; t++) {
                info->tracks[t].status = 0;
            }
            info->status = MUSICPLAYER_STATUS_PAUSE;
            info->songHeader = NULL;
            sPlayerCue[p] = -1;
        }
    }
}

/* A sequence cue's song is taken off every player, and its handles let go (it is going away). */
static void DetachSong(int number)
{
    const struct MP2KSongHeader *header = SoundStore_SongHeader(sCues[number].song);
    if (header == NULL) {
        return;
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state != ROM_FREE && sRomPlays[i].cue == number) {
            sRomPlays[i].state = ROM_FREE;
        }
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        struct MP2KPlayerState *info = PlayerInfo(p);
        if (info != NULL && info->songHeader == header) {
            NoteRomStopped(p);
            MPlayStop(info);
            for (int t = 0; t < info->trackCount; t++) {
                info->tracks[t].status = 0;
            }
            info->status = MUSICPLAYER_STATUS_PAUSE;
            info->songHeader = NULL;
            sPlayerCue[p] = -1;
        }
    }
}

/* The song on this player is about to be stopped or pushed out by a call: "audio_stop", reason
 * "stop". The look at the players in ModAudio_BeginFrame then has nothing left to report. */
static void NoteRomStopped(int player)
{
    if (PlayerSounding(player)) {
        int cue = CueOfPlayer(player);
        if (cue != MOD_AUDIO_NO_CUE) {
            QueueEvent(MOD_AUDIO_EV_STOP, cue, MOD_AUDIO_REASON_STOP, MOD_AUDIO_NO_CUE);
        }
        sHeard[player] = -1;
    }
}

/* Pan and pitch of a handle go through the sequencer's own controls. They are cleared when a
 * track starts, so they are set again every frame while the handle asks for something. */
static void RomApplyControls(RomPlay *r, bool32 force)
{
    struct MP2KPlayerState *info = PlayerInfo(r->player);
    float pan = r->pan, gain = 1.0f;
    if (r->positional) {
        Positional(r->x, r->y, &pan, &gain);
    }
    if (force || pan != 0.0f || r->positional) {
        m4aMPlayPanpotControl(info, 0xFFFF, (s8)(pan * 127.0f));
    }
    if (force || r->pitch != 1.0f) {
        float semitones = 12.0f * log2f(r->pitch);
        m4aMPlayPitchControl(info, 0xFFFF, (s16)(semitones * 256.0f));
    }
}

static bool32 RomStartNow(RomPlay *r)
{
    struct MP2KPlayerState *info = PlayerInfo(r->player);
    /* one handle per player: an older one loses its hold */
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (&sRomPlays[i] != r && sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == r->player) {
            sRomPlays[i].state = ROM_FREE;
        }
    }
    if (SongOf(r->cue) == NULL || !PlayerAccepts(r->player, SongOf(r->cue))) {
        r->state = ROM_FREE; /* the player is busy with a song of higher priority */
        return FALSE;
    }
    NoteRomStopped(r->player);
    MPlayStart(info, SongOf(r->cue));
    if (info->songHeader != SongOf(r->cue) || (info->status & MUSICPLAYER_STATUS_PAUSE) != 0) {
        r->state = ROM_FREE;
        return FALSE;
    }
    sPlayerCue[r->player] = r->cue;
    r->state = ROM_LIVE;
    r->fresh = TRUE;
    r->frames = 0;
    return TRUE;
}

static u32 StartRom(int number, const ModAudioPlayOpts *opts, int player)
{
    RomPlay *r = NULL;
    for (int i = 0; i < MAX_ROM_PLAYS && r == NULL; i++) {
        if (sRomPlays[i].state == ROM_FREE) {
            r = &sRomPlays[i];
        }
    }
    if (r == NULL) {
        /* all waiting or live: take the one that was started first */
        r = &sRomPlays[0];
        for (int i = 1; i < MAX_ROM_PLAYS; i++) {
            if ((sRomPlays[i].serial & ~HANDLE_ROM_BIT) < (r->serial & ~HANDLE_ROM_BIT)) {
                r = &sRomPlays[i];
            }
        }
    }
    memset(r, 0, sizeof(*r));
    r->serial = (++sSerial) | HANDLE_ROM_BIT;
    r->cue = number;
    r->player = (s8)player;
    r->bus = (s8)((opts->bus >= 0 && opts->bus < MOD_AUDIO_BUS_COUNT) ? opts->bus : -1);
    r->loop = opts->loop;
    r->volume = Clamp(opts->volume, 0.0f, 4.0f);
    r->pan = Clamp(opts->pan, -1.0f, 1.0f);
    r->pitch = Clamp(opts->pitch, 0.25f, 4.0f);
    r->positional = opts->positional;
    r->x = opts->x;
    r->y = opts->y;
    r->fade = 1.0f;
    if (opts->fadeIn > 0.0f) {
        r->fade = 0.0f;
        r->fadeStep = FRAME_SECONDS / Clamp(opts->fadeIn, FRAME_SECONDS, 600.0f);
    }
    r->delayFrames = (s32)(Clamp(opts->delay, 0.0f, 600.0f) * 60.0f + 0.5f);
    if (r->delayFrames > 0) {
        r->state = ROM_WAITING;
        return r->serial;
    }
    return RomStartNow(r) ? r->serial : 0;
}

/* The cue whose song a player holds: the one last started through the registry when it still
 * matches, else the first cue of the table with that song. */
static int CueOfPlayer(int player)
{
    const struct MP2KPlayerState *info = PlayerInfo(player);
    int cue = sPlayerCue[player];
    if (info->songHeader == NULL) {
        return MOD_AUDIO_NO_CUE;
    }
    if (cue >= 0 && cue < sCueCount && IsSeq(cue) && SongOf(cue) == info->songHeader) {
        return cue; /* a song of the game, or a sequence cue */
    }
    if (cue >= sRomCueCount && cue < sCueCount && sCues[cue].carrier != NULL && &sCues[cue].carrier->header == info->songHeader) {
        return cue; /* a mod sound on the player */
    }
    for (int i = 0; i < sRomCueCount; i++) {
        if (gSongTable[i].header == info->songHeader) {
            sPlayerCue[player] = i;
            return i;
        }
    }
    for (int i = sRomCueCount; i < sCueCount; i++) {
        if ((sCues[i].carrier != NULL && &sCues[i].carrier->header == info->songHeader) || (IsSeq(i) && SongOf(i) == info->songHeader)) {
            sPlayerCue[player] = i;
            return i;
        }
    }
    return MOD_AUDIO_NO_CUE;
}

void ModAudio_NoteSequencerLoop(int player)
{
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || sLoopNoted[player] || sSeeking || !ModAudioHook_Listening(MOD_AUDIO_EV_LOOP)) {
        return;
    }
    if (CueOfPlayer(player) != MOD_AUDIO_NO_CUE && !IsSeq(CueOfPlayer(player))) {
        return; /* the silent song under a mod sound: the sound reports its own loop */
    }
    sLoopNoted[player] = TRUE;
    if (CueOfPlayer(player) != MOD_AUDIO_NO_CUE) {
        QueueEvent(MOD_AUDIO_EV_LOOP, CueOfPlayer(player), 0, MOD_AUDIO_NO_CUE);
    }
}

/* The end of ModAudio_BeginFrame: looks at what the players and the music are doing now, then
 * hands the frame's events to the handlers. What a handler starts or stops is noted for the next
 * frame. */
static void ReportFrameEvents(void)
{
    ModAudioEvent events[MAX_QUEUED_EVENTS];
    int count, music = MOD_AUDIO_NO_CUE;
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        int now = PlayerSounding(p) ? CueOfPlayer(p) : MOD_AUDIO_NO_CUE;
        if (sHeard[p] != MOD_AUDIO_NO_CUE && now != sHeard[p] && sHeard[p] < sCueCount) {
            /* nobody stopped it through the registry: another song took the player, or it is over */
            QueueEvent(MOD_AUDIO_EV_STOP, sHeard[p], (now != MOD_AUDIO_NO_CUE) ? MOD_AUDIO_REASON_STOP : MOD_AUDIO_REASON_END, MOD_AUDIO_NO_CUE);
        }
        sHeard[p] = now;
        sLoopNoted[p] = FALSE;
    }
    if (sHeard[0] != MOD_AUDIO_NO_CUE) {
        music = sHeard[0];
    } else {
        const Voice *newest = NULL;
        for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
            const Voice *v = &sVoices[i];
            if (v->active && !v->ending && !v->paused && v->bus == MOD_AUDIO_BUS_MUSIC && (newest == NULL || v->order > newest->order)) {
                newest = v;
            }
        }
        if (newest != NULL) {
            music = newest->cue;
        }
    }
    if (music != sMusic) {
        QueueEvent(MOD_AUDIO_EV_MUSIC, music, 0, (sMusic < sCueCount) ? sMusic : MOD_AUDIO_NO_CUE);
        sMusic = music;
    }
    count = sQueueCount;
    if (count == 0) {
        return;
    }
    memcpy(events, sQueue, (size_t)count * sizeof(ModAudioEvent));
    sQueueCount = 0;
    for (int i = 0; i < count; i++) {
        ModAudioHook_Notify(&events[i]);
    }
}

static void MusicFrame(void);

void ModAudio_BeginFrame(void)
{
    float handleGain[NUM_MUSIC_PLAYERS] = { 1.0f, 1.0f, 1.0f, 1.0f };
    s8 handleBus[NUM_MUSIC_PLAYERS] = { -1, -1, -1, -1 };
    EnsureReady();
    MusicFrame();
    PendingFrame();
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        RomPlay *r = &sRomPlays[i];
        struct MP2KPlayerState *info;
        if (r->state == ROM_WAITING) {
            if (!r->paused && --r->delayFrames <= 0) {
                RomStartNow(r);
            }
            if (r->state != ROM_LIVE) {
                continue;
            }
        }
        if (r->state != ROM_LIVE) {
            continue;
        }
        info = PlayerInfo(r->player);
        if (SongOf(r->cue) == NULL || info->songHeader != SongOf(r->cue)) {
            r->state = ROM_FREE; /* the player went on to another song */
            continue;
        }
        if (!r->paused) {
            /* The sequencer marks a song that ran out the same way as one that was stopped. A
             * stop through the registry lets go of the handle (ModAudio_Route), so what is seen
             * here is the song's end, or a stop made on the player directly. */
            bool32 over = !r->fresh && ((info->status & MUSICPLAYER_STATUS_PAUSE) != 0 || (info->status & MUSICPLAYER_STATUS_TRACK) == 0);
            r->fresh = FALSE;
            if (over) {
                if (!r->loop || r->stopping) {
                    r->state = ROM_FREE;
                    continue;
                }
                MPlayStart(info, SongOf(r->cue));
                if (info->songHeader != SongOf(r->cue) || (info->status & MUSICPLAYER_STATUS_PAUSE) != 0) {
                    r->state = ROM_FREE;
                    continue;
                }
                r->fresh = TRUE;
                QueueEvent(MOD_AUDIO_EV_LOOP, r->cue, 0, MOD_AUDIO_NO_CUE);
                sHeard[r->player] = r->cue; /* it did not end as far as anyone listening is concerned */
            }
            r->frames++;
            r->fade += r->fadeStep;
            if (r->fade >= 1.0f) {
                r->fade = 1.0f;
                r->fadeStep = 0.0f;
            } else if (r->fade <= 0.0f && r->fadeStep < 0.0f) {
                NoteRomStopped(r->player);
                MPlayStop(info);
                r->state = ROM_FREE;
                handleGain[r->player] = 0.0f; /* this frame still ramps down to silence */
                continue;
            }
            RomApplyControls(r, FALSE);
        }
        {
            float pan = 0.0f, distance = 1.0f;
            if (r->positional) {
                Positional(r->x, r->y, &pan, &distance);
            }
            handleGain[r->player] = r->volume * r->fade * distance;
            handleBus[r->player] = r->bus;
        }
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        int cue = CueOfPlayer(p);
        int bus = (handleBus[p] >= 0) ? handleBus[p] : (cue != MOD_AUDIO_NO_CUE) ? sCues[cue].bus : -1;
        sPlayerGainPrev[p] = sPlayerGain[p];
        sPlayerGain[p] = BusGain(bus) * handleGain[p];
        if (cue != MOD_AUDIO_NO_CUE && sCues[cue].state == CUE_LOADED && sCues[cue].kind == MOD_AUDIO_KIND_SEQUENCE) {
            sPlayerGain[p] *= sCues[cue].volume; /* the volume it was registered with */
        }
    }
    sPlayerGain[0] *= sMusicVolume; /* exactly 1 unless a mod has set sa3.audio.music.volume */
    ReportFrameEvents();
}

void ModAudio_PlayerGain(int player, float *from, float *to)
{
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        *from = *to = 1.0f;
        return;
    }
    *from = sPlayerGainPrev[player];
    *to = sPlayerGain[player];
}

/* ---------- the mix ---------- */

static float SoftLimit(float x)
{
    float a = fabsf(x);
    if (a <= LIMITER_KNEE) {
        return x;
    }
    a = LIMITER_KNEE + (1.0f - LIMITER_KNEE) * tanhf((a - LIMITER_KNEE) / (1.0f - LIMITER_KNEE));
    return (x < 0.0f) ? -a : a;
}

/* The cue a sound on the music player reads while the game's tempo is raised (speed_up = { cue }),
 * or the cue itself when that one is not there. */
static int SpeedCueOf(int number)
{
    Cue *cue = &sCues[number];
    int other = (cue->speedCue != NULL) ? FindSlot(cue->speedCue) : MOD_AUDIO_NO_CUE;
    if (other != MOD_AUDIO_NO_CUE && other != number && sCues[other].state == CUE_LOADED && sCues[other].frames > 0) {
        return other;
    }
    if (!cue->speedReported) {
        cue->speedReported = TRUE;
        fprintf(stderr, "[audio] cue '%s': its speed_up cue '%s' is not a loaded sound; it keeps playing its own file\n", cue->name,
                (cue->speedCue != NULL) ? cue->speedCue : "?");
    }
    return number;
}

/* The sound goes on reading another cue's file, at the same relative position. */
static void SwitchSource(Voice *v, int to)
{
    const Cue *from = &sCues[v->src];
    double relative = (from->frames > 0) ? v->pos / (double)from->frames : 0.0;
    v->pos = relative * (double)sCues[to].frames;
    v->src = to;
    v->haveCur = v->haveNxt = FALSE;
}

void ModAudio_MixVoices(float *stereo, int frames)
{
    bool32 mixed = FALSE;
    float master = BusGain(MOD_AUDIO_BUS_MASTER);
    if (!sReady || frames <= 0) {
        return;
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        Voice *v = &sVoices[i];
        const Cue *cue, *src;
        float targetL, targetR, gL, gR, stepL, stepR, pan, distance = 1.0f, level = 1.0f, speed = 1.0f;
        double step;
        u32 end, loopStart;
        int start = 0;
        bool32 over = FALSE, looped = FALSE;
        if (!v->active) {
            continue;
        }
        cue = &sCues[v->cue];
        if (cue->state != CUE_LOADED || (cue->pcm == NULL && cue->enc == NULL)) {
            if (!v->ending) {
                VoiceStopEvent(v, MOD_AUDIO_REASON_STOP);
            }
            EndVoice(v);
            continue;
        }
        if (v->host >= 0) {
            /* on a sequencer player: the player's song, status, fade level and tempo are the sound's */
            const struct MP2KPlayerState *info = PlayerInfo(v->host);
            const struct MP2KTrack *track = &info->tracks[0];
            bool32 starting = (track->status & MPT_FLG_START) != 0;
            /* a song that has not run yet shows no tracks in the player's status; its first track exists */
            if (cue->carrier == NULL || info->songHeader != &cue->carrier->header
                || ((info->status & MUSICPLAYER_STATUS_TRACK) == 0 && (track->status & MPT_FLG_EXIST) == 0)) {
                LetGoOfPlayer(v); /* another song has the player, or this one was stopped for good */
                if (!v->active) {
                    continue;
                }
            } else {
                v->paused = (info->status & MUSICPLAYER_STATUS_PAUSE) != 0;
                level = starting ? 1.0f : (float)track->volPublic / 64.0f;
                if (v->host == 0) {
                    float game = (float)sMusicBaseTempo / 256.0f;
                    int want = (cue->speedUp == MOD_AUDIO_SPEED_CUE && game > 1.0f) ? SpeedCueOf(v->cue) : v->cue;
                    if (want != v->src) {
                        SwitchSource(v, want);
                    }
                    level *= sMusicVolume;
                    speed = sMusicTempo * ((cue->speedUp == MOD_AUDIO_SPEED_TEMPO) ? game : 1.0f);
                }
            }
        }
        if (v->src < 0 || v->src >= sCueCount || sCues[v->src].state != CUE_LOADED || (sCues[v->src].pcm == NULL && sCues[v->src].enc == NULL)) {
            ReaderClose(&v->reader);
            v->src = v->cue;
            v->haveCur = v->haveNxt = FALSE;
        }
        src = &sCues[v->src];
        if ((v->paused || v->held) && (v->resting || !v->hasGain)) {
            continue;
        }
        if (v->delay > 0 && !v->paused && !v->held) {
            if (v->delay >= frames) {
                v->delay -= frames;
                continue;
            }
            start = v->delay;
            v->delay = 0;
        } else if (v->delay > 0) {
            continue;
        }
        pan = v->pan;
        if (v->positional) {
            Positional(v->x, v->y, &pan, &distance);
        }
        targetL = MOD_AUDIO_VOICE_GAIN * cue->volume * v->volume * BusGain(v->bus) * distance * level;
        targetR = targetL;
        if (pan > 0.0f) {
            targetL *= 1.0f - pan;
        } else {
            targetR *= 1.0f + pan;
        }
        if (v->paused || v->held) {
            targetL = targetR = 0.0f; /* one frame down to silence, then it rests where it is */
        }
        gL = v->hasGain ? v->gainL : targetL;
        gR = v->hasGain ? v->gainR : targetR;
        stepL = (targetL - gL) / (float)(frames - start);
        stepR = (targetR - gR) / (float)(frames - start);
        step = (double)v->pitch * (double)v->variance * (double)speed * (double)src->rate / (double)MOD_AUDIO_OUTPUT_RATE;
        /* a looping sound repeats [loopStart, end); any other plays to the end of the file */
        loopStart = v->loop ? src->loopStart : 0;
        end = (v->loop && src->loopEnd > loopStart && src->loopEnd <= src->frames) ? src->loopEnd : src->frames;
        if (loopStart >= end) {
            loopStart = 0;
        }
        for (int n = start; n < frames; n++) {
            u32 at = (u32)v->pos;
            u32 next;
            float frac = (float)(v->pos - (double)at);
            const float *a, *b;
            if (at >= end) {
                if (!v->loop) {
                    over = TRUE;
                    break;
                }
                v->pos = (double)loopStart; /* put past the loop from outside: it goes on from the loop's start */
                at = loopStart;
                frac = 0.0f;
            }
            next = at + 1;
            if (next >= end) {
                next = v->loop ? loopStart : at; /* the last sample is held for the fraction past it */
            }
            VoiceFrames(v, v->src, at, next, &a, &b);
            stereo[n * 2] += (a[0] + (b[0] - a[0]) * frac) * gL * v->fade;
            stereo[n * 2 + 1] += (a[1] + (b[1] - a[1]) * frac) * gR * v->fade;
            gL += stepL;
            gR += stepR;
            v->played++;
            v->pos += step;
            if (v->pos >= (double)end) {
                if (v->loop) {
                    double length = (double)(end - loopStart);
                    v->pos = (double)loopStart + fmod(v->pos - (double)end, length);
                    looped = TRUE;
                } else {
                    over = TRUE;
                    break;
                }
            }
            if (v->fadeStep != 0.0f) {
                v->fade += v->fadeStep;
                if (v->fade >= 1.0f) {
                    v->fade = 1.0f;
                    v->fadeStep = 0.0f;
                } else if (v->fade <= 0.0f) {
                    EndVoice(v);
                    break;
                }
            }
        }
        if (over) {
            if (!v->ending) {
                VoiceStopEvent(v, MOD_AUDIO_REASON_END);
            }
            if (v->host >= 0) {
                FinishCarrier(v->host, v->cue);
            }
            EndVoice(v);
        } else if (looped && !v->ending) {
            QueueEvent(MOD_AUDIO_EV_LOOP, v->cue, 0, MOD_AUDIO_NO_CUE);
        }
        mixed = TRUE;
        v->gainL = targetL;
        v->gainR = targetR;
        v->hasGain = TRUE;
        v->resting = (v->paused || v->held);
    }
    if (master != 1.0f || sMasterPrev != 1.0f) {
        float g = sMasterPrev, gStep = (master - sMasterPrev) / (float)frames;
        for (int n = 0; n < frames; n++) {
            stereo[n * 2] *= g;
            stereo[n * 2 + 1] *= g;
            g += gStep;
        }
    }
    sMasterPrev = master;
    if (mixed) {
        /* Only while a mod sound is in the sum: the game's own mix is left as it is. */
        for (int n = 0; n < frames * 2; n++) {
            stereo[n] = SoftLimit(stereo[n]);
        }
    }
}

void ModAudio_SetFrozen(bool32 frozen)
{
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active) {
            sVoices[i].held = frozen ? TRUE : FALSE; /* what starts during the hold is not held */
        }
    }
}

/* ---------- play, stop, handles ---------- */

void ModAudio_DefaultPlayOpts(ModAudioPlayOpts *opts)
{
    memset(opts, 0, sizeof(*opts));
    opts->volume = 1.0f;
    opts->pitch = 1.0f;
    opts->bus = -1;
}

static void ReportSilent(int number)
{
    Cue *cue = &sCues[number];
    if (cue->reported || cue->state != CUE_RESERVED) {
        return; /* a cue that failed to load was logged when it failed */
    }
    cue->reported = TRUE;
    fprintf(stderr, "[audio] cue '%s' (named in %s) was started but no mod has registered it; it is silent\n", cue->name,
            (cue->where != NULL) ? cue->where : "a sound field");
}

void ModAudio_HandleStop(u32 handle, float fade)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v != NULL) {
        ReleaseVoice(v, (fade > 0.0f) ? fade : 0.0f);
    } else if (r != NULL) {
        if (r->state == ROM_WAITING || r->paused) {
            if (r->state == ROM_LIVE) {
                NoteRomStopped(r->player);
                MPlayStop(PlayerInfo(r->player));
            }
            r->state = ROM_FREE;
        } else if (fade > 0.0f) {
            r->stopping = TRUE;
            r->fadeStep = -r->fade * FRAME_SECONDS / fade;
            if (r->fadeStep >= 0.0f) {
                NoteRomStopped(r->player);
                MPlayStop(PlayerInfo(r->player));
                r->state = ROM_FREE;
            }
        } else {
            NoteRomStopped(r->player);
            MPlayStop(PlayerInfo(r->player));
            r->state = ROM_FREE;
        }
    }
}

void ModAudio_HandlePause(u32 handle)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v != NULL && v->host >= 0) {
        MPlayStop(PlayerInfo(v->host)); /* on a player: the player is paused, the sound with it */
    } else if (v != NULL) {
        v->paused = TRUE;
    } else if (r != NULL && !r->paused) {
        r->paused = TRUE;
        if (r->state == ROM_LIVE) {
            MPlayStop(PlayerInfo(r->player));
        }
    }
}

void ModAudio_HandleResume(u32 handle)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v != NULL && v->host >= 0) {
        MPlayContinue(PlayerInfo(v->host));
    } else if (v != NULL) {
        v->paused = FALSE;
    } else if (r != NULL && r->paused) {
        r->paused = FALSE;
        if (r->state == ROM_LIVE) {
            struct MP2KPlayerState *info = PlayerInfo(r->player);
            if (SongOf(r->cue) != NULL && info->songHeader == SongOf(r->cue)) {
                MPlayContinue(info);
            } else {
                r->state = ROM_FREE;
            }
        }
    }
}

bool32 ModAudio_HandlePlaying(u32 handle)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v != NULL) {
        return (v->host >= 0) ? PlayerSounding(v->host) : !v->paused;
    }
    if (r != NULL) {
        if (r->paused || r->stopping) {
            return FALSE;
        }
        return r->state == ROM_WAITING || r->fresh || RomSongSounding(r->cue);
    }
    return FALSE;
}

float ModAudio_HandleTime(u32 handle)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v != NULL) {
        return (float)((double)v->played / (double)MOD_AUDIO_OUTPUT_RATE);
    }
    return (r != NULL && r->state == ROM_LIVE) ? (float)r->frames * FRAME_SECONDS : 0.0f;
}

bool32 ModAudio_HandleGet(u32 handle, int param, float *out)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if (v == NULL && r == NULL) {
        return FALSE;
    }
    switch (param) {
        case MOD_AUDIO_PARAM_VOLUME:
            *out = (v != NULL) ? v->volume : r->volume;
            return TRUE;
        case MOD_AUDIO_PARAM_PAN:
            *out = (v != NULL) ? v->pan : r->pan;
            return TRUE;
        case MOD_AUDIO_PARAM_PITCH:
            *out = (v != NULL) ? v->pitch : r->pitch;
            return TRUE;
    }
    return FALSE;
}

bool32 ModAudio_HandleSet(u32 handle, int param, float value)
{
    Voice *v = VoiceOfHandle(handle);
    RomPlay *r = RomOfHandle(handle);
    if ((v == NULL && r == NULL) || value != value) {
        return FALSE;
    }
    switch (param) {
        case MOD_AUDIO_PARAM_VOLUME:
            value = Clamp(value, 0.0f, 4.0f);
            if (v != NULL) {
                v->volume = value;
            } else {
                r->volume = value;
            }
            return TRUE;
        case MOD_AUDIO_PARAM_PAN:
            value = Clamp(value, -1.0f, 1.0f);
            if (v != NULL) {
                v->pan = value;
            } else {
                r->pan = value;
                if (r->state == ROM_LIVE) {
                    RomApplyControls(r, TRUE);
                }
            }
            return TRUE;
        case MOD_AUDIO_PARAM_PITCH:
            value = Clamp(value, 0.25f, 4.0f);
            if (v != NULL) {
                v->pitch = value;
            } else {
                r->pitch = value;
                if (r->state == ROM_LIVE) {
                    RomApplyControls(r, TRUE);
                }
            }
            return TRUE;
    }
    return FALSE;
}

/* The sequencer fades in 16 steps, one every `speed` frames. */
static u16 FadeSpeed(float seconds)
{
    float speed = seconds * 60.0f / 16.0f + 0.5f;
    return (u16)((speed < 1.0f) ? 1 : (speed > 255.0f) ? 255 : (int)speed);
}

/* Stops a song of the game wherever it plays: on its own player, and on any other it was put on
 * (ModAudio_RouteOn), except `keepPlayer` (-1: none). */
static void StopRomCue(int number, float fade, int keepPlayer)
{
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state == ROM_WAITING && sRomPlays[i].cue == number) {
            sRomPlays[i].state = ROM_FREE;
        }
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        struct MP2KPlayerState *info = PlayerInfo(p);
        if (p == keepPlayer || SongOf(number) == NULL || info->songHeader != SongOf(number)) {
            continue;
        }
        if (fade > 0.0f && (info->status & MUSICPLAYER_STATUS_TRACK) != 0 && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0) {
            MPlayFadeOut(info, FadeSpeed(fade)); /* reported when it has faded, as its end */
        } else {
            if (CueOfPlayer(p) == number) {
                NoteRomStopped(p);
            }
            MPlayStop(info);
        }
    }
}

static bool32 IsPlayingRaw(int number)
{
    if (IsSeq(number)) {
        return RomSongSounding(number);
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        const Voice *v = &sVoices[i];
        if (!v->active || v->ending || v->cue != number) {
            continue;
        }
        if (v->host >= 0) {
            /* on a sequencer player: it sounds while its silent song does */
            if (HostOf(number) == v->host && PlayerSounding(v->host)) {
                return TRUE;
            }
        } else if (!v->paused) {
            return TRUE;
        }
    }
    return FALSE;
}

/* ---------- routing: the one place a replacement is applied ---------- */

/* The sequencer player a start of `target` (a mod cue) for `asked` puts the sound on, or -1 for
 * a free sound (mod_audio.h, "stream cues": where a mod sound plays). */
static int HostFor(int asked, int target, int onPlayer, bool32 viaPlay)
{
    int player;
    if (viaPlay || IsSeq(target)) {
        return -1; /* a song (the game's or a sequence cue) is played by the sequencer itself */
    }
    player = (onPlayer >= 0) ? onPlayer : (sCues[asked].state == CUE_GAME) ? sCues[asked].player : (asked == sMusicOwn) ? 0 : sCues[target].player;
    return (player == 0 && sCues[target].state == CUE_LOADED && CarrierOf(target) != NULL) ? 0 : -1;
}

/* The sequencer player a start of `target`, a song (the game's or a sequence cue), for `asked`
 * uses (mod_audio.h, "sequence cues"). */
static int PlayerFor(int asked, int target, int onPlayer)
{
    if (onPlayer >= 0) {
        return onPlayer;
    }
    if (sCues[target].state == CUE_GAME) {
        return sCues[target].player;
    }
    if (asked != target && asked >= 0 && asked < sCueCount && sCues[asked].state == CUE_GAME) {
        return sCues[asked].player; /* in place of a cue of the game: where that one would be */
    }
    if (asked == sMusicOwn || target == sMusicOwn) {
        return 0;
    }
    return (sCues[target].player >= 0) ? sCues[target].player : 0;
}

/* What stop, continue and "is it playing" of a cue act on: what its last start began, and
 * before any start the cue that replaces it without a condition (mod_audio.h, "replacement"). */
static int TargetOf(int number)
{
    int last = sCues[number].lastStarted;
    if (last >= 0 && last < sCueCount && CueExists(last)) {
        return last;
    }
    return ModAudio_Resolve(number);
}

/* The cue a start of `asked` begins: the first replacement in order whose cue can sound and
 * whose condition (if it has one) accepts this start, else `asked` itself. */
static int ChooseForStart(int asked, ModAudioEvent *ev)
{
    s64 last = -1;
    Replacement *r;
    while ((r = NextReplacement(asked, &last)) != NULL) {
        int to = r->to, result;
        u32 order = r->order;
        if (!CuePlayable(to)) {
            continue;
        }
        if (r->condition == MOD_AUDIO_NO_CONDITION) {
            return to;
        }
        ev->cue = to;
        ev->bus = sCues[to].bus;
        result = ModAudioHook_Condition(r->condition, ev);
        /* the list may have changed under the call: nothing of `r` is used from here on */
        if (asked >= sCueCount) {
            return MOD_AUDIO_NO_CUE;
        }
        if (result < 0) {
            for (int i = 0; i < sReplCount; i++) {
                if (sRepl[i].order == order) {
                    fprintf(stderr, "[audio] mod '%s': the condition of its replacement of '%s' failed; the replacement is removed\n",
                            sRepl[i].owner, sCues[asked].name);
                    DropReplacement(i);
                    break;
                }
            }
            continue;
        }
        if (result > 0 && CuePlayable(to)) {
            return to;
        }
    }
    return asked;
}

/* Would this call begin the cue (rather than leave it playing, resume it, or be refused)?
 * host: for a mod cue, the sequencer player it would go on (HostFor). */
static bool32 WouldStart(int asked, int number, ModAudioOp op, int onPlayer, int host)
{
    if (!CuePlayable(number)) {
        return FALSE;
    }
    if (IsSeq(number) || host >= 0) {
        int player = (host >= 0) ? host : PlayerFor(asked, number, onPlayer);
        const struct MP2KPlayerState *info = PlayerInfo(player);
        const struct MP2KSongHeader *header = (host >= 0) ? &sCues[number].carrier->header : SongOf(number);
        bool32 start = TRUE;
        if (op == MOD_AUDIO_START_OR_CHANGE) {
            start = info->songHeader != header || (info->status & MUSICPLAYER_STATUS_TRACK) == 0 || (info->status & MUSICPLAYER_STATUS_PAUSE) != 0;
        } else if (op == MOD_AUDIO_START_OR_CONTINUE) {
            start = info->songHeader != header || (info->status & MUSICPLAYER_STATUS_TRACK) == 0;
        }
        return start && PlayerAccepts(player, header);
    }
    if (op == MOD_AUDIO_START) {
        return TRUE;
    }
    if (op == MOD_AUDIO_START_OR_CONTINUE) {
        for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
            if (sVoices[i].active && !sVoices[i].ending && sVoices[i].cue == number && sVoices[i].paused) {
                return FALSE;
            }
        }
    }
    return !IsPlayingRaw(number);
}

/* A mod sound is put on a sequencer player: its silent song is started there as a song of the
 * game would be, and the sound follows it. */
static u32 StartOnPlayer(int number, const ModAudioPlayOpts *opts, int player)
{
    struct MP2KPlayerState *info = PlayerInfo(player);
    Carrier *c = CarrierOf(number);
    u32 handle;
    if (c == NULL) {
        return StartVoice(number, opts, -1);
    }
    NoteRomStopped(player); /* whatever sounds there now is pushed out */
    EndHostedVoices(player);
    MPlayStart(info, &c->header);
    if (info->songHeader != &c->header || (info->status & MUSICPLAYER_STATUS_PAUSE) != 0) {
        return 0; /* the player refused it */
    }
    sPlayerCue[player] = number;
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == player) {
            sRomPlays[i].state = ROM_FREE; /* a handle on the song that was there */
        }
    }
    handle = StartVoice(number, opts, player);
    if (handle == 0) {
        FinishCarrier(player, number);
    }
    return handle;
}

/* Every start, stop and continue of a cue by number: the m4aSongNum* functions (viaPlay FALSE;
 * TRUE is returned when the sequencer is to act on *outNumber) and ModAudio_Play (viaPlay TRUE;
 * the handle is in *outHandle). onPlayer: the sequencer player the caller will use for a song
 * of the game, -1 for the song table's. opts: how a sound that is started here is played. */
static bool32 RouteCue(int asked, ModAudioOp op, int onPlayer, const ModAudioPlayOpts *opts, bool32 viaPlay, u16 *outNumber, u32 *outHandle,
                       ModAudioRouted *outRouted)
{
    bool32 isStart = (op == MOD_AUDIO_START || op == MOD_AUDIO_START_OR_CHANGE || op == MOD_AUDIO_START_OR_CONTINUE);
    bool32 starts = FALSE;
    int target, host;
    EnsureReady();
    if (asked < 0 || asked >= sCueCount) {
        return FALSE; /* not a cue: a number from a script or a stale field; nothing plays */
    }
    target = TargetOf(asked);
    if (op == MOD_AUDIO_START || (isStart && WouldStart(asked, target, op, onPlayer, HostFor(asked, target, onPlayer, viaPlay)))
        || (isStart && !CuePlayable(target))) {
        ModAudioEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = MOD_AUDIO_EV_PLAY;
        ev.requested = asked;
        ev.previous = MOD_AUDIO_NO_CUE;
        ev.source = sSource;
        target = ChooseForStart(asked, &ev);
        if (target == MOD_AUDIO_NO_CUE) {
            return FALSE;
        }
        if (!CuePlayable(target)) {
            ReportSilent(target);
            return FALSE;
        }
        starts = WouldStart(asked, target, op, onPlayer, HostFor(asked, target, onPlayer, viaPlay));
        if (starts && !sInPlayHook && ModAudioHook_Listening(MOD_AUDIO_EV_PLAY)) {
            int answer;
            ev.cue = target;
            ev.bus = (opts != NULL && opts->bus >= 0 && opts->bus < MOD_AUDIO_BUS_COUNT) ? opts->bus : sCues[target].bus;
            sInPlayHook = TRUE;
            answer = ModAudioHook_Play(&ev);
            sInPlayHook = FALSE;
            if (answer == MOD_AUDIO_HOOK_CANCEL || asked >= sCueCount) {
                return FALSE;
            }
            if (answer >= 0 && answer != target && CuePlayable(answer)) {
                /* put in its place by a handler: no replacement of it is followed, and it is not reported again */
                target = answer;
                starts = WouldStart(asked, target, op, onPlayer, HostFor(asked, target, onPlayer, viaPlay));
            }
            if (!CuePlayable(target)) {
                return FALSE; /* the handler took the cue away */
            }
        }
        if (starts) {
            int before = sCues[asked].lastStarted;
            if (before >= 0 && before != target && before < sCueCount && CuePlayable(before)) {
                /* this start chose another cue than the one before it: that one stops, as a song
                 * started again on its player would */
                if (IsSeq(before)) {
                    int keep = (IsSeq(target) && !viaPlay) ? PlayerFor(asked, target, onPlayer) : -1;
                    StopRomCue(before, 0.0f, keep); /* the player the new song goes on is left to MPlayStart */
                } else {
                    StopVoicesOfCue(before, FALSE, 0.0f);
                }
            }
            sCues[asked].lastStarted = target;
        }
    }
    if (IsSeq(target)) {
        int player = PlayerFor(asked, target, onPlayer);
        if (sCues[target].state != CUE_GAME && onPlayer < 0 && (op == MOD_AUDIO_STOP || op == MOD_AUDIO_CONTINUE)) {
            player = SeqPlayerOf(target); /* a sequence cue is stopped and continued where it is */
        }
        if (viaPlay) {
            *outHandle = StartRom(target, opts, player);
            return FALSE;
        }
        if (isStart) {
            if (starts) {
                NoteRomStopped(player); /* whatever sounds there now is pushed out */
            }
            sPlayerCue[player] = target;
            /* a start of the same cue from elsewhere takes it out of a handle's hands */
            for (int i = 0; i < MAX_ROM_PLAYS; i++) {
                if (sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == player && sRomPlays[i].cue == target && op == MOD_AUDIO_START) {
                    sRomPlays[i].state = ROM_FREE;
                }
            }
        }
        if (op == MOD_AUDIO_STOP) {
            /* a stop of the cue ends a handle's hold on it (a looping handle would start it again) */
            for (int i = 0; i < MAX_ROM_PLAYS; i++) {
                if (sRomPlays[i].state != ROM_FREE && sRomPlays[i].cue == target) {
                    sRomPlays[i].state = ROM_FREE;
                }
            }
            if (PlayerInfo(player)->songHeader == SongOf(target)) {
                NoteRomStopped(player);
            }
        }
        *outNumber = (u16)target;
        outRouted->header = SongOf(target);
        outRouted->player = player;
        return TRUE;
    }
    if (sCues[target].state != CUE_LOADED) {
        if (isStart) {
            ReportSilent(target);
        }
        return FALSE;
    }
    host = HostFor(asked, target, onPlayer, viaPlay);
    switch (op) {
        case MOD_AUDIO_START:
            if (host < 0) {
                *outHandle = StartVoice(target, opts, -1);
            } else if (starts) {
                *outHandle = StartOnPlayer(target, opts, host);
            }
            break;
        case MOD_AUDIO_START_OR_CHANGE:
            if (starts && host >= 0) {
                *outHandle = StartOnPlayer(target, opts, host);
            } else if (starts) {
                StopVoicesOfCue(target, TRUE, 0.0f); /* paused ones: a song that was paused starts over */
                *outHandle = StartVoice(target, opts, -1);
            }
            break;
        case MOD_AUDIO_START_OR_CONTINUE:
        case MOD_AUDIO_CONTINUE:
            for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
                if (sVoices[i].active && !sVoices[i].ending && sVoices[i].cue == target && sVoices[i].paused && sVoices[i].host < 0) {
                    sVoices[i].paused = FALSE;
                }
            }
            if (starts && host >= 0) {
                *outHandle = StartOnPlayer(target, opts, host);
            } else if (starts) {
                *outHandle = StartVoice(target, opts, -1);
            } else if (HostOf(target) >= 0) {
                MPlayContinue(PlayerInfo(HostOf(target))); /* on a player: its paused silent song goes on, and the sound with it */
            }
            break;
        case MOD_AUDIO_STOP:
            StopVoicesOfCue(target, FALSE, 0.0f); /* one on a player stops its player */
            break;
    }
    return FALSE;
}

u32 ModAudio_Play(int number, const ModAudioPlayOpts *opts)
{
    ModAudioPlayOpts defaults;
    u16 unused = 0;
    u32 handle = 0;
    if (opts == NULL) {
        ModAudio_DefaultPlayOpts(&defaults);
        opts = &defaults;
    }
    ModAudioRouted routed;
    RouteCue(number, MOD_AUDIO_START, -1, opts, TRUE, &unused, &handle, &routed);
    return handle;
}

bool32 ModAudio_Route(u16 *number, ModAudioOp op, ModAudioRouted *out)
{
    ModAudioPlayOpts opts;
    u32 unused = 0;
    ModAudio_DefaultPlayOpts(&opts);
    return RouteCue(*number, op, -1, &opts, FALSE, number, &unused, out);
}

bool32 ModAudio_RouteOn(u16 *number, int player, float pan, ModAudioRouted *out)
{
    ModAudioPlayOpts opts;
    u32 unused = 0;
    ModAudio_DefaultPlayOpts(&opts);
    opts.pan = pan;
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return FALSE;
    }
    return RouteCue(*number, MOD_AUDIO_START, player, &opts, FALSE, number, &unused, out);
}

void ModAudio_StopCue(int number, float fade)
{
    EnsureReady();
    if (number < 0 || number >= sCueCount) {
        return;
    }
    number = TargetOf(number);
    if (IsSeq(number)) {
        StopRomCue(number, fade, -1);
    } else {
        StopVoicesOfCue(number, FALSE, (fade > 0.0f) ? fade : 0.0f);
    }
}

void ModAudio_StopBus(int bus, float fade)
{
    EnsureReady();
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active && (bus == MOD_AUDIO_BUS_MASTER || sVoices[i].bus == bus)) {
            ReleaseVoice(&sVoices[i], (fade > 0.0f) ? fade : 0.0f);
        }
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        int cue = CueOfPlayer(p);
        int cueBus = (cue != MOD_AUDIO_NO_CUE) ? sCues[cue].bus : -1;
        for (int i = 0; i < MAX_ROM_PLAYS; i++) {
            if (sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == p && sRomPlays[i].bus >= 0) {
                cueBus = sRomPlays[i].bus;
            }
        }
        if (cue != MOD_AUDIO_NO_CUE && IsSeq(cue) && (bus == MOD_AUDIO_BUS_MASTER || cueBus == bus)) {
            StopRomCue(cue, fade, -1); /* a mod sound on a player was stopped with the voices above */
        }
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        RomPlay *r = &sRomPlays[i];
        if (r->state == ROM_WAITING && (bus == MOD_AUDIO_BUS_MASTER || ((r->bus >= 0) ? r->bus : sCues[r->cue].bus) == bus)) {
            r->state = ROM_FREE;
        }
    }
}

bool32 ModAudio_IsPlaying(int number)
{
    EnsureReady();
    if (number < 0 || number >= sCueCount) {
        return FALSE;
    }
    return IsPlayingRaw(TargetOf(number));
}

void ModAudio_StopAllVoices(void)
{
    if (!sReady) {
        return;
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].host < 0) {
            ReleaseVoice(&sVoices[i], 0.0f); /* one on a player is paused with its player and goes on with it */
        }
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        sRomPlays[i].state = ROM_FREE; /* the players themselves are stopped by the caller */
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        NoteRomStopped(p);
    }
}

/* ---------- the music (mod_audio.h, "stream cues and the music") ---------- */

bool32 ModAudio_SongIsOn(int player, int number)
{
    const struct MP2KPlayerState *info;
    int target;
    EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || number < 0 || number >= sCueCount) {
        return FALSE;
    }
    info = PlayerInfo(player);
    target = TargetOf(number);
    if (IsSeq(target)) {
        return info->songHeader == SongOf(target);
    }
    return sCues[target].carrier != NULL && info->songHeader == &sCues[target].carrier->header;
}

u16 ModAudio_TempoControl(struct MP2KPlayerState *info, u16 tempo)
{
    float scaled;
    if (info != gMPlayTable[0].info) {
        return tempo;
    }
    if (!sSeeking) {
        sMusicBaseTempo = tempo;
    }
    if (sMusicTempo == 1.0f || sSeeking) {
        return tempo; /* no mod has set a tempo: the game's number, untouched */
    }
    scaled = (float)tempo * sMusicTempo + 0.5f;
    return (u16)((scaled < 1.0f) ? 1 : (scaled > 4096.0f) ? 4096 : (int)scaled);
}

void ModAudio_NotePlayerStart(struct MP2KPlayerState *info)
{
    if (info == gMPlayTable[0].info) {
        sSeqSeconds = 0.0;
    }
}

int ModAudio_MusicCurrent(void)
{
    const struct MP2KPlayerState *info;
    EnsureReady();
    info = PlayerInfo(0);
    if (info->songHeader == NULL || ((info->status & MUSICPLAYER_STATUS_TRACK) == 0 && (info->tracks[0].status & MPT_FLG_EXIST) == 0)) {
        return MOD_AUDIO_NO_CUE; /* nothing, or a song that has ended or was stopped for good */
    }
    return CueOfPlayer(0);
}

bool32 ModAudio_MusicPaused(void) { return ModAudio_MusicCurrent() != MOD_AUDIO_NO_CUE && (PlayerInfo(0)->status & MUSICPLAYER_STATUS_PAUSE) != 0; }

/* The sound a mod cue has on the music player, or NULL. */
static Voice *MusicVoice(void)
{
    int cue = ModAudio_MusicCurrent();
    if (cue == MOD_AUDIO_NO_CUE || IsSeq(cue)) {
        return NULL;
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        if (sVoices[i].active && !sVoices[i].ending && sVoices[i].host == 0 && sVoices[i].cue == cue) {
            return &sVoices[i];
        }
    }
    return NULL;
}

/* Puts a cue on the music player. restart FALSE: left alone when it is the music and sounding. */
static bool32 MusicStart(int number, bool32 restart)
{
    struct MP2KPlayerState *info = PlayerInfo(0);
    u16 n = (u16)number;
    ModAudioRouted routed;
    if (!restart && ModAudio_SongIsOn(0, number) && PlayerSounding(0)) {
        return TRUE;
    }
    if (ModAudio_RouteOn(&n, 0, 0.0f, &routed)) {
        MPlayStart(info, routed.header);
        return info->songHeader == routed.header;
    }
    return ModAudio_SongIsOn(0, number) && PlayerSounding(0);
}

/* The music player stops for good: its song counts as ended, not as paused. */
static void MusicHalt(float fade)
{
    struct MP2KPlayerState *info = PlayerInfo(0);
    if (ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE) {
        return;
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == 0) {
            sRomPlays[i].state = ROM_FREE; /* a looping handle would start it again */
        }
    }
    if (fade > 0.0f && PlayerSounding(0) && (info->tracks[0].status & MPT_FLG_START) == 0) {
        MPlayFadeOut(info, FadeSpeed(fade)); /* reported when it has faded, as its end */
        return;
    }
    NoteRomStopped(0);
    MPlayStop(info);
    for (int t = 0; t < info->trackCount; t++) {
        info->tracks[t].status = 0;
    }
    info->status = MUSICPLAYER_STATUS_PAUSE;
}

bool32 ModAudio_MusicPlay(int number, bool32 restart, float fadeIn)
{
    struct MP2KPlayerState *info;
    bool32 was;
    EnsureReady();
    if (number < 0 || number >= sCueCount || !CueExists(number)) {
        return FALSE;
    }
    info = PlayerInfo(0);
    was = ModAudio_SongIsOn(0, number) && PlayerSounding(0);
    sMusicPaused = FALSE;
    sMusicDepth = 0; /* what was pushed is given up: this is the music now */
    sMusicOwn = (sCues[number].state == CUE_GAME) ? MOD_AUDIO_NO_CUE : number;
    if (MusManager_IsActive()) {
        MusManager_SetSong((u16)number); /* the stage comes back to it after a jingle */
        MusManager_SetHeld(FALSE);
    }
    if (!MusicStart(number, restart)) {
        return FALSE;
    }
    if (fadeIn > 0.0f && (restart || !was)) {
        /* as the game fades its music in (the stage's music manager) */
        m4aMPlayImmInit(info);
        m4aMPlayVolumeControl(info, 0xFFFF, 4);
        m4aMPlayFadeIn(info, FadeSpeed(fadeIn));
    }
    return TRUE;
}

void ModAudio_MusicStop(float fade)
{
    EnsureReady();
    sMusicDepth = 0;
    sMusicPaused = FALSE;
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* the stage does not start its song again until Play */
    }
    MusicHalt(fade);
}

void ModAudio_MusicPause(void)
{
    EnsureReady();
    if (ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE || ModAudio_MusicPaused()) {
        return;
    }
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* or the stage would continue it at once */
    }
    MPlayStop(PlayerInfo(0));
    sMusicPaused = TRUE;
}

void ModAudio_MusicResume(void)
{
    EnsureReady();
    if (!sMusicPaused) {
        return;
    }
    sMusicPaused = FALSE;
    if (ModAudio_MusicCurrent() != MOD_AUDIO_NO_CUE) {
        MPlayContinue(PlayerInfo(0));
    }
    if (sMusicDepth == 0) {
        MusManager_SetHeld(FALSE);
    }
}

float ModAudio_MusicPosition(void)
{
    const Voice *v;
    int cue;
    EnsureReady();
    cue = ModAudio_MusicCurrent();
    if (cue == MOD_AUDIO_NO_CUE) {
        return 0.0f;
    }
    if (IsSeq(cue)) {
        return (float)sSeqSeconds; /* a song: the game's or a sequence cue */
    }
    v = MusicVoice();
    if (v == NULL || sCues[cue].rate == 0) {
        return 0.0f;
    }
    if (v->src != cue && v->src >= 0 && v->src < sCueCount && sCues[v->src].frames > 0) {
        /* reading its speed_up cue: the same relative place in its own file */
        return (float)(v->pos / (double)sCues[v->src].frames * (double)sCues[cue].frames / (double)sCues[cue].rate);
    }
    return (float)(v->pos / (double)sCues[cue].rate);
}

bool32 ModAudio_SetMusicPosition(float seconds)
{
    struct MP2KPlayerState *info;
    int cue;
    EnsureReady();
    cue = ModAudio_MusicCurrent();
    if (cue == MOD_AUDIO_NO_CUE) {
        return FALSE;
    }
    seconds = Clamp(seconds, 0.0f, MOD_AUDIO_SEEK_MAX_SECONDS);
    info = PlayerInfo(0);
    if (!IsSeq(cue)) {
        Voice *v = MusicVoice();
        const Cue *own = &sCues[cue];
        double frame;
        if (v == NULL || own->frames == 0) {
            return FALSE;
        }
        frame = (double)seconds * (double)own->rate;
        if (frame > (double)(own->frames - 1)) {
            frame = (double)(own->frames - 1);
        }
        if (v->src != cue && v->src >= 0 && v->src < sCueCount) {
            frame = frame / (double)own->frames * (double)sCues[v->src].frames;
        }
        v->pos = frame;
        v->haveCur = v->haveNxt = FALSE;
        return TRUE;
    }
    {
        /* a song of the game: from its start, silently, up to that point */
        bool32 paused = (info->status & MUSICPLAYER_STATUS_PAUSE) != 0;
        u16 base = sMusicBaseTempo;
        u32 frames = (u32)((double)seconds * 60.0 + 0.5);
        sSeeking = TRUE;
        m4aMPlaySeekFrames(info, frames);
        sSeeking = FALSE;
        sSeqSeconds = (double)frames / 60.0;
        m4aMPlayTempoControl(info, base);
        if (paused && (info->status & MUSICPLAYER_STATUS_TRACK) != 0) {
            info->status |= MUSICPLAYER_STATUS_PAUSE;
        }
        for (int i = 0; i < MAX_ROM_PLAYS; i++) {
            if (sRomPlays[i].state == ROM_LIVE && sRomPlays[i].player == 0) {
                sRomPlays[i].fresh = TRUE; /* its song was started over underneath it */
            }
        }
    }
    return TRUE;
}

bool32 ModAudio_MusicPush(int number)
{
    MusicSaved *saved;
    EnsureReady();
    if (sMusicDepth >= MOD_AUDIO_MUSIC_STACK || number < 0 || number >= sCueCount || !CueExists(number)) {
        return FALSE;
    }
    saved = &sMusicStack[sMusicDepth];
    saved->cue = ModAudio_MusicCurrent();
    saved->position = ModAudio_MusicPosition();
    saved->paused = ModAudio_MusicPaused();
    saved->own = sMusicOwn;
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* the stage leaves the player alone until Pop */
    }
    sMusicPaused = FALSE;
    if (sCues[number].state != CUE_GAME) {
        sMusicOwn = number;
    }
    if (!MusicStart(number, TRUE)) {
        sMusicOwn = saved->own;
        if (sMusicDepth == 0) {
            MusManager_SetHeld(FALSE);
        }
        return FALSE;
    }
    saved->pushed = ModAudio_MusicCurrent();
    sMusicDepth++;
    return TRUE;
}

/* What was the music before the newest push comes back, where it was. */
static void MusicRestore(void)
{
    MusicSaved saved = sMusicStack[--sMusicDepth];
    sMusicPaused = FALSE;
    sMusicOwn = saved.own;
    if (saved.cue == MOD_AUDIO_NO_CUE || saved.cue >= sCueCount || !CuePlayable(saved.cue)) {
        MusicHalt(0.0f);
    } else {
        int own = sMusicOwn;
        if (sCues[saved.cue].state != CUE_GAME) {
            sMusicOwn = saved.cue; /* so that it goes on the music player whatever kind it is */
        }
        if (MusicStart(saved.cue, TRUE)) {
            ModAudio_SetMusicPosition(saved.position);
            if (saved.paused) {
                MPlayStop(PlayerInfo(0));
                sMusicPaused = TRUE;
            }
        }
        sMusicOwn = own;
    }
    if (sMusicDepth == 0 && !sMusicPaused) {
        MusManager_SetHeld(FALSE);
    }
}

bool32 ModAudio_MusicPop(void)
{
    EnsureReady();
    if (sMusicDepth == 0) {
        return FALSE;
    }
    MusicRestore();
    return TRUE;
}

int ModAudio_MusicDepth(void) { return sMusicDepth; }

float ModAudio_MusicTempo(void) { return sMusicTempo; }

void ModAudio_SetMusicTempo(float factor)
{
    EnsureReady();
    sMusicTempo = Clamp(factor, 0.25f, 4.0f);
    m4aMPlayTempoControl(PlayerInfo(0), sMusicBaseTempo); /* the game's own tempo again, times the new factor */
}

float ModAudio_MusicSpeed(void) { return (float)sMusicBaseTempo / 256.0f * sMusicTempo; }

float ModAudio_MusicVolume(void) { return sMusicVolume; }

void ModAudio_SetMusicVolume(float factor) { sMusicVolume = Clamp(factor, 0.0f, 4.0f); }

/* Once a frame, before the sequencer runs. */
static void MusicFrame(void)
{
    struct MP2KPlayerState *info = PlayerInfo(0);
    int cue = ModAudio_MusicCurrent();
    if (cue != MOD_AUDIO_NO_CUE && IsSeq(cue) && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0 && !m4aSoundPlayerIsHeld(info)) {
        sSeqSeconds += (double)info->tempoScale / 256.0 / 60.0; /* in the song's own time: a raised tempo gets through it faster */
    }
    if (sMusicPaused && (cue == MOD_AUDIO_NO_CUE || (info->status & MUSICPLAYER_STATUS_PAUSE) == 0)) {
        /* the game went on with the player, or put another song on it */
        sMusicPaused = FALSE;
        if (sMusicDepth == 0) {
            MusManager_SetHeld(FALSE);
        }
    }
    if (sMusicDepth > 0) {
        int pushed = sMusicStack[sMusicDepth - 1].pushed;
        if (cue == MOD_AUDIO_NO_CUE) {
            /* the pushed cue has run out: that is its end, whatever takes the player next */
            if (sHeard[0] != MOD_AUDIO_NO_CUE && sHeard[0] < sCueCount) {
                QueueEvent(MOD_AUDIO_EV_STOP, sHeard[0], MOD_AUDIO_REASON_END, MOD_AUDIO_NO_CUE);
                sHeard[0] = MOD_AUDIO_NO_CUE;
            }
            MusicRestore();
        } else if (cue != pushed) {
            /* the game put another song on the player: nothing is brought back over it */
            sMusicDepth = 0;
            if (!sMusicPaused) {
                MusManager_SetHeld(FALSE);
            }
        }
    }
}

/* ---------- the four sequencer players (mod_audio.h, "sa3.audio.player") ---------- */

static struct MP2KPlayerState *PlayerOrNull(int player)
{
    EnsureReady();
    return (player >= 0 && player < NUM_MUSIC_PLAYERS) ? PlayerInfo(player) : NULL;
}

/* The first track of the song on the player: what the per-track controls read back from. */
static const struct MP2KTrack *FirstTrack(const struct MP2KPlayerState *info)
{
    for (int t = 0; info->songHeader != NULL && t < info->trackCount; t++) {
        if (info->tracks[t].status & MPT_FLG_EXIST) {
            return &info->tracks[t];
        }
    }
    return NULL;
}

/* What sa3.audio.player set on a song before its first tick: the sequencer puts every track's
 * controls back to their defaults on that tick (ModAudio_TrackStarted puts these on again). */
enum { PENDING_VOLUME = 1, PENDING_PAN = 2, PENDING_PITCH = 4 };
static struct {
    u8 what;
    u8 volume; /* volPublic */
    s8 pan;
    s16 pitch;
} sPlayerPending[NUM_MUSIC_PLAYERS];

static bool32 PlayerStarting(const struct MP2KPlayerState *info)
{
    for (int t = 0; info->songHeader != NULL && t < info->trackCount; t++) {
        if ((info->tracks[t].status & (MPT_FLG_EXIST | MPT_FLG_START)) == (MPT_FLG_EXIST | MPT_FLG_START)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void SetPending(int player, const struct MP2KPlayerState *info, u8 what, u8 volume, s8 pan, s16 pitch)
{
    if (!PlayerStarting(info)) {
        return;
    }
    sPlayerPending[player].what |= what;
    if (what & PENDING_VOLUME) {
        sPlayerPending[player].volume = volume;
    }
    if (what & PENDING_PAN) {
        sPlayerPending[player].pan = pan;
    }
    if (what & PENDING_PITCH) {
        sPlayerPending[player].pitch = pitch;
    }
}

void ModAudio_TrackStarted(struct MP2KPlayerState *player, struct MP2KTrack *track)
{
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        if (sPlayerPending[p].what != 0 && gMPlayTable[p].info == player) {
            if (sPlayerPending[p].what & PENDING_VOLUME) {
                track->volPublic = sPlayerPending[p].volume;
                track->status |= MPT_FLG_VOLCHG;
            }
            if (sPlayerPending[p].what & PENDING_PAN) {
                track->panPublic = sPlayerPending[p].pan;
                track->status |= MPT_FLG_VOLCHG;
            }
            if (sPlayerPending[p].what & PENDING_PITCH) {
                track->keyShiftPublic = (s8)(sPlayerPending[p].pitch >> 8);
                track->pitchPublic = (u8)sPlayerPending[p].pitch;
                track->status |= MPT_FLG_PITCHG;
            }
        }
    }
}

/* Once the song has ticked, what was pending is on its tracks. */
static void PendingFrame(void)
{
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        if (sPlayerPending[p].what != 0 && !PlayerStarting(PlayerInfo(p))) {
            sPlayerPending[p].what = 0;
        }
    }
}

bool32 ModAudio_GetPlayer(int player, ModAudioPlayerState *out)
{
    const struct MP2KPlayerState *info = PlayerOrNull(player);
    const struct MP2KTrack *track;
    bool32 on;
    if (info == NULL) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    on = info->songHeader != NULL && ((info->status & MUSICPLAYER_STATUS_TRACK) != 0 || (info->tracks[0].status & MPT_FLG_EXIST) != 0);
    out->cue = on ? CueOfPlayer(player) : MOD_AUDIO_NO_CUE;
    out->paused = on && (info->status & MUSICPLAYER_STATUS_PAUSE) != 0;
    out->playing = on && !out->paused;
    out->tempo = (float)info->tempoScale / 256.0f;
    out->bpm = on ? info->tempoRawBPM : 0;
    out->tracks = on ? info->songHeader->trackCount : 0;
    out->priority = on ? info->songHeader->priority : 0;
    track = on ? FirstTrack(info) : NULL;
    out->volume = 1.0f;
    out->pan = 0.0f;
    out->pitch = 0.0f;
    if (track != NULL && (track->status & MPT_FLG_START) == 0) {
        out->volume = (float)track->volPublic / 64.0f;
        out->pan = Clamp((float)track->panPublic / 64.0f, -1.0f, 1.0f);
        out->pitch = (float)track->keyShiftPublic + (float)track->pitchPublic / 256.0f;
    } else if (track != NULL) {
        /* the song has not ticked yet: its tracks start at the defaults, and at what a script set since */
        u8 what = sPlayerPending[player].what;
        out->volume = (what & PENDING_VOLUME) ? (float)sPlayerPending[player].volume / 64.0f : 1.0f;
        out->pan = (what & PENDING_PAN) ? Clamp((float)sPlayerPending[player].pan / 64.0f, -1.0f, 1.0f) : 0.0f;
        out->pitch = (what & PENDING_PITCH) ? (float)sPlayerPending[player].pitch / 256.0f : 0.0f;
    }
    return TRUE;
}

void ModAudio_PlayerPause(int player)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL) {
        MPlayStop(info); /* the game's own pause: continue goes on from here */
    }
}

void ModAudio_PlayerContinue(int player)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL && info->songHeader != NULL) {
        MPlayContinue(info);
    }
}

void ModAudio_PlayerStop(int player)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info == NULL || info->songHeader == NULL) {
        return;
    }
    for (int i = 0; i < MAX_ROM_PLAYS; i++) {
        if (sRomPlays[i].state != ROM_FREE && sRomPlays[i].player == player) {
            sRomPlays[i].state = ROM_FREE; /* a looping handle would start it again */
        }
    }
    NoteRomStopped(player);
    MPlayStop(info);
    for (int t = 0; t < info->trackCount; t++) {
        info->tracks[t].status = 0; /* for good: it counts as ended, not as paused */
    }
    info->status = MUSICPLAYER_STATUS_PAUSE;
}

void ModAudio_PlayerFade(int player, float seconds, bool32 fadeIn)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info == NULL || info->songHeader == NULL) {
        return;
    }
    if (fadeIn) {
        m4aMPlayImmInit(info);
        m4aMPlayVolumeControl(info, 0xFFFF, 4);
        m4aMPlayFadeIn(info, FadeSpeed(seconds));
    } else if (PlayerSounding(player)) {
        MPlayFadeOut(info, FadeSpeed(seconds)); /* reported as its end when it has faded */
    }
}

void ModAudio_PlayerSetTempo(int player, float factor)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL && factor == factor) {
        float scaled = Clamp(factor, 0.25f, 4.0f) * 256.0f + 0.5f;
        m4aMPlayTempoControl(info, (u16)scaled); /* on bgm the music's own tempo factor applies on top */
    }
}

void ModAudio_PlayerSetVolume(int player, float volume)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL && volume == volume) {
        u16 v = (u16)(Clamp(volume, 0.0f, 1.0f) * 256.0f + 0.5f);
        m4aMPlayVolumeControl(info, 0xFFFF, v);
        SetPending(player, info, PENDING_VOLUME, (u8)(v / 4), 0, 0);
    }
}

void ModAudio_PlayerSetPan(int player, float pan)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL && pan == pan) {
        float v = Clamp(pan, -1.0f, 1.0f) * 64.0f; /* the sequencer's pan: -64 .. 63 */
        int n = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);
        m4aMPlayPanpotControl(info, 0xFFFF, (s8)((n > 63) ? 63 : n));
        SetPending(player, info, PENDING_PAN, 0, (s8)((n > 63) ? 63 : n), 0);
    }
}

void ModAudio_PlayerSetPitch(int player, float semitones)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    if (info != NULL && semitones == semitones) {
        float v = Clamp(semitones, -127.0f, 127.0f) * 256.0f;
        s16 pitch = (s16)(v < 0.0f ? v - 0.5f : v + 0.5f);
        m4aMPlayPitchControl(info, 0xFFFF, pitch);
        SetPending(player, info, PENDING_PITCH, 0, 0, pitch);
    }
}

bool32 ModAudio_PlayerPlay(int player, int number)
{
    struct MP2KPlayerState *info = PlayerOrNull(player);
    EnsureReady();
    if (info == NULL || number < 0 || number >= sCueCount) {
        return FALSE;
    }
    return m4aSongNumStartOn(info, (u16)number, 0) ? TRUE : ModAudio_IsPlaying(number);
}

/* ---------- the Sound Test ---------- */

static bool32 ListedInSoundTest(int number) { return sCues[number].state == CUE_LOADED && sCues[number].ownerMod >= 0; }

int ModAudio_ModCueCount(void)
{
    int n = 0;
    EnsureReady();
    for (int i = sRomCueCount; i < sCueCount; i++) {
        n += ListedInSoundTest(i);
    }
    return n;
}

int ModAudio_ModCueAt(int index)
{
    EnsureReady();
    for (int i = sRomCueCount; i < sCueCount && index >= 0; i++) {
        if (ListedInSoundTest(i) && index-- == 0) {
            return i;
        }
    }
    return MOD_AUDIO_NO_CUE;
}

bool32 ModAudio_ModSoundPlaying(int number)
{
    int target;
    EnsureReady();
    if (number < 0 || number >= sCueCount) {
        return FALSE;
    }
    target = TargetOf(number);
    return sCues[target].state != CUE_GAME && IsPlayingRaw(target);
}

/* ---------- registering ---------- */

void ModAudio_DefaultCueDef(ModAudioCueDef *def)
{
    def->bus = MOD_AUDIO_BUS_SFX;
    def->volume = 1.0f;
    def->pitchVariance = 0.0f;
    def->maxInstances = 4;
    def->priority = 64;
    def->stream = FALSE;
    def->loop = MOD_AUDIO_LOOP_DEFAULT;
    def->loopStart = def->loopEnd = -1.0;
    def->loopInFrames = FALSE;
    def->speedUp = -1;
    def->speedCue = NULL;
    def->player = -1;
}

size_t ModAudio_SampleBytes(int modIdx)
{
    size_t bytes = 0;
    for (int i = sRomCueCount; i < sCueCount; i++) {
        if (sCues[i].ownerMod == modIdx && sCues[i].pcm != NULL) {
            bytes += (size_t)sCues[i].frames * sCues[i].channels * sizeof(float);
        }
        if (sCues[i].ownerMod == modIdx && sCues[i].enc != NULL) {
            bytes += sCues[i].encSize; /* a stream: the file itself */
        }
        if (sCues[i].ownerMod == modIdx && sCues[i].song != NULL) {
            bytes += SoundStore_SongBytes(sCues[i].song); /* a sequence: its commands, instruments and samples */
        }
    }
    return bytes;
}

static char *CopyString(const char *s)
{
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy != NULL) {
        memcpy(copy, s, n);
    }
    return copy;
}

/* A name a mod may give a cue: not empty, no control characters, and not one of the game's forms. */
static bool32 NameIsUsable(const char *name)
{
    size_t n = (name != NULL) ? strlen(name) : 0;
    if (n == 0 || n > 95 || strncmp(name, "rom.", 4) == 0) {
        return FALSE;
    }
    for (size_t i = 0; i < n; i++) {
        if ((unsigned char)name[i] < 0x21 || (unsigned char)name[i] > 0x7E) {
            return FALSE;
        }
    }
    return !(name[0] >= '0' && name[0] <= '9'); /* a name is never a number */
}

static int NewSlot(const char *name)
{
    Cue *grown;
    Cue *cue;
    if (sCueCount >= 0xFFFF) {
        return MOD_AUDIO_NO_CUE; /* cue numbers travel as u16 */
    }
    grown = (Cue *)realloc(sCues, (size_t)(sCueCount + 1) * sizeof(Cue));
    if (grown == NULL) {
        return MOD_AUDIO_NO_CUE;
    }
    sCues = grown;
    cue = &sCues[sCueCount];
    memset(cue, 0, sizeof(*cue));
    cue->ownName = CopyString(name);
    if (cue->ownName == NULL) {
        return MOD_AUDIO_NO_CUE;
    }
    cue->name = cue->ownName;
    cue->kind = MOD_AUDIO_KIND_SAMPLE;
    cue->state = CUE_RESERVED;
    cue->bus = MOD_AUDIO_BUS_SFX;
    cue->player = -1;
    cue->ownerMod = -1;
    cue->reservedBy = -1;
    cue->lastStarted = -1;
    cue->maxInstances = 4;
    cue->priority = 64;
    cue->volume = 1.0f;
    return sCueCount++;
}

/* Back to a reserved name: no sound, no file, no owner. */
static void ClearSample(int number)
{
    Cue *cue = &sCues[number];
    StopVoicesOfCue(number, TRUE, 0.0f);
    DetachCarrier(number); /* its player, if it is on one, is stopped; the game starts what it wants there */
    DetachSong(number); /* the same for a sequence cue's song */
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        Voice *v = &sVoices[i];
        if (v->active && v->src == number) {
            ReaderClose(&v->reader); /* another cue's sound was reading this file (speed_up): back to its own */
            v->src = v->cue;
            v->haveCur = v->haveNxt = FALSE;
        }
    }
    if (MusManager_IsActive() && gMusicManagerState.song == number) {
        MusManager_RestoreSong(); /* it was the stage's song by sa3.audio.music.play: the stage's own comes back */
    }
    if (sMusicOwn == number) {
        sMusicOwn = MOD_AUDIO_NO_CUE;
    }
    free(cue->pcm);
    free(cue->enc);
    free(cue->file);
    free(cue->error);
    free(cue->speedCue);
    SoundStore_FreeSong(cue->song); /* a note still on one of its samples is cut off */
    cue->song = NULL;
    cue->pcm = NULL;
    cue->enc = NULL;
    cue->encSize = 0;
    cue->encKind = ENC_NONE;
    cue->file = NULL;
    cue->error = NULL;
    cue->speedCue = NULL;
    cue->speedUp = MOD_AUDIO_SPEED_NONE;
    cue->speedReported = FALSE;
    cue->loops = FALSE;
    cue->loopStart = cue->loopEnd = 0;
    cue->frames = 0;
    cue->rate = 0;
    cue->channels = 0;
    cue->kind = MOD_AUDIO_KIND_SAMPLE;
    cue->player = -1;
    cue->state = CUE_RESERVED;
    cue->ownerMod = -1;
    cue->reported = FALSE;
}

int ModAudio_ReserveCue(const char *name, int modIdx, const char *where)
{
    int slot;
    EnsureReady();
    if (name == NULL || name[0] == '\0') {
        return MOD_AUDIO_NO_CUE;
    }
    slot = FindSlot(name);
    if (slot != MOD_AUDIO_NO_CUE) {
        return slot;
    }
    if (!NameIsUsable(name)) {
        return MOD_AUDIO_NO_CUE;
    }
    slot = NewSlot(name);
    if (slot != MOD_AUDIO_NO_CUE) {
        sCues[slot].reservedBy = (s16)modIdx;
        sCues[slot].where = (where != NULL) ? CopyString(where) : NULL;
    }
    return slot;
}

void ModAudio_ReportReserved(int modIdx, const char *modId)
{
    EnsureReady();
    for (int i = sRomCueCount; i < sCueCount; i++) {
        Cue *cue = &sCues[i];
        if (cue->state == CUE_RESERVED && cue->reservedBy == modIdx && cue->where != NULL && !cue->reported) {
            cue->reported = TRUE;
            fprintf(stderr, "[audio] mod '%s': %s names the sound cue '%s', which is not registered; it is silent until it is\n",
                    (modId != NULL) ? modId : "?", cue->where, cue->name);
        }
    }
}

/* A stream cue keeps the file and reads what it holds: length, rate, channels. `data` is taken
 * over when TRUE is returned. */
static bool32 LoadStream(Cue *cue, u8 *data, size_t size, const char *file, size_t budget, char *err, size_t errSize)
{
    bool32 wav = HasSuffix(file, ".wav"), ogg = HasSuffix(file, ".ogg");
    if (!wav && !ogg) {
        snprintf(err, errSize, "unsupported format (a stream is .ogg or .wav)");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "file not found");
        return FALSE;
    }
    if (size > budget) {
        snprintf(err, errSize, "too large: the file is %llu bytes, %llu of the mod's %llu are left", (unsigned long long)size,
                 (unsigned long long)budget, (unsigned long long)MOD_AUDIO_SAMPLE_CAP_BYTES);
        return FALSE;
    }
    if (wav) {
        WavInfo info;
        if (!ParseWav(data, size, &info, err, errSize)) {
            return FALSE;
        }
        cue->encKind = ENC_WAV;
        cue->wavBits = (u8)info.bits;
        cue->wavFloat = info.isFloat;
        cue->wavOffset = (u32)(info.data - data);
        cue->frames = info.frames;
        cue->rate = info.rate;
        cue->channels = (u8)info.channels;
    } else {
        int channels = 0, rate = 0, stbError = 0;
        unsigned int frames = 0;
        void *vorbis;
        if (size < 4 || memcmp(data, "OggS", 4) != 0) {
            snprintf(err, errSize, "malformed Ogg Vorbis: no OggS header");
            return FALSE;
        }
        if (size > 0x7FFFFFFFu) {
            snprintf(err, errSize, "too large: the file itself is over 2 GB");
            return FALSE;
        }
        vorbis = Sa3Vorbis_Open(data, (int)size, &channels, &rate, &frames, &stbError);
        if (vorbis == NULL) {
            snprintf(err, errSize, "malformed Ogg Vorbis: decoder error %d (not a Vorbis stream, damaged, no length, or more than two channels)",
                     stbError);
            return FALSE;
        }
        Sa3Vorbis_Close(vorbis);
        if (rate < 1000 || rate > 384000) {
            snprintf(err, errSize, "malformed Ogg Vorbis: sample rate %d", rate);
            return FALSE;
        }
        cue->encKind = ENC_OGG;
        cue->frames = frames;
        cue->rate = (u32)rate;
        cue->channels = (u8)channels;
    }
    cue->enc = data;
    cue->encSize = size;
    return TRUE;
}

/* The cue a mod registers under `name`: a new number, or its own earlier registration (cleared),
 * or a reserved name. -1 with `err` set when the name cannot be the mod's. */
static int TakeSlot(int modIdx, const char *modId, const char *name, char *err, size_t errSize)
{
    int slot;
    slot = FindSlot(name);
    if (slot != MOD_AUDIO_NO_CUE && sCues[slot].state == CUE_GAME) {
        snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': that is a cue of the game (use sa3.audio.replace to change it)", modId,
                 name);
        return -1;
    }
    if (slot != MOD_AUDIO_NO_CUE && sCues[slot].state != CUE_RESERVED && sCues[slot].ownerMod < 0 && modIdx >= 0) {
        snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': the game's own sound files use that name (use sa3.audio.replace to change it)",
                 modId, name);
        return -1;
    }
    if (slot != MOD_AUDIO_NO_CUE && sCues[slot].state != CUE_RESERVED && sCues[slot].ownerMod != modIdx) {
        snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': another mod has registered that name", modId, name);
        return -1;
    }
    if (slot == MOD_AUDIO_NO_CUE && !NameIsUsable(name)) {
        snprintf(err, errSize,
                 "sa3.audio.register: mod '%s', cue '%s': not a usable name (1 to 95 printable characters, no spaces, not a number, not \"rom.…\")",
                 modId, name);
        return -1;
    }
    if (slot == MOD_AUDIO_NO_CUE) {
        slot = NewSlot(name);
        if (slot == MOD_AUDIO_NO_CUE) {
            snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': no cue number is left", modId, name);
            return -1;
        }
    } else {
        ClearSample(slot); /* registering again replaces the file */
    }
    return slot;
}

int ModAudio_RegisterData(int modIdx, const char *modId, const char *name, u8 *data, size_t size, const char *file, const ModAudioCueDef *def,
                          char *err, size_t errSize)
{
    char reason[256] = "";
    Decoded decoded;
    size_t used, budget;
    Cue *cue;
    int slot;
    bool32 loaded;
    EnsureReady();
    if (modId == NULL) {
        modId = "?";
    }
    if (name == NULL) {
        name = "";
    }
    if (file == NULL) {
        file = "";
    }
    slot = TakeSlot(modIdx, modId, name, err, errSize);
    if (slot < 0) {
        free(data);
        return -1;
    }
    used = ModAudio_SampleBytes(modIdx);
    budget = (used < MOD_AUDIO_SAMPLE_CAP_BYTES) ? MOD_AUDIO_SAMPLE_CAP_BYTES - used : 0;
    cue = &sCues[slot];
    memset(&decoded, 0, sizeof(decoded));
    if (def->stream) {
        loaded = LoadStream(cue, data, size, file, budget, reason, sizeof(reason));
        if (!loaded) {
            free(data);
        }
    } else {
        loaded = DecodeData(data, size, file, budget, &decoded, reason, sizeof(reason));
        free(data);
        if (loaded) {
            cue->pcm = decoded.pcm;
            cue->frames = decoded.frames;
            cue->rate = decoded.rate;
            cue->channels = (u8)decoded.channels;
        }
    }
    cue->kind = def->stream ? MOD_AUDIO_KIND_STREAM : MOD_AUDIO_KIND_SAMPLE;
    cue->player = (s8)(def->stream ? 0 : -1); /* a stream started by its own number goes on the music player */
    cue->ownerMod = (s16)modIdx;
    cue->bus = (u8)((def->bus >= 0 && def->bus < MOD_AUDIO_BUS_COUNT) ? def->bus : MOD_AUDIO_BUS_SFX);
    cue->volume = Clamp(def->volume, 0.0f, 4.0f);
    cue->pitchVariance = Clamp(def->pitchVariance, 0.0f, 1.0f);
    cue->maxInstances = (u8)((def->maxInstances < 1) ? 1 : (def->maxInstances > MOD_AUDIO_MAX_VOICES) ? MOD_AUDIO_MAX_VOICES : def->maxInstances);
    cue->priority = (u8)((def->priority < 0) ? 0 : (def->priority > 255) ? 255 : def->priority);
    cue->file = CopyString(file);
    cue->loops = (def->loop == MOD_AUDIO_LOOP_DEFAULT) ? def->stream : (def->loop != MOD_AUDIO_LOOP_OFF);
    cue->speedUp = (u8)((def->speedUp < 0) ? (def->stream ? MOD_AUDIO_SPEED_TEMPO : MOD_AUDIO_SPEED_NONE) : def->speedUp);
    cue->speedCue = (cue->speedUp == MOD_AUDIO_SPEED_CUE && def->speedCue != NULL) ? CopyString(def->speedCue) : NULL;
    cue->loopStart = 0;
    cue->loopEnd = cue->frames;
    if (loaded && (def->loopStart >= 0.0 || def->loopEnd >= 0.0)) {
        /* seconds or sample frames of the file; the end may be given a frame past the last one */
        double scale = def->loopInFrames ? 1.0 : (double)cue->rate;
        double from = (def->loopStart >= 0.0) ? floor(def->loopStart * scale + 0.5) : 0.0;
        double to = (def->loopEnd >= 0.0) ? floor(def->loopEnd * scale + 0.5) : (double)cue->frames;
        if (!def->loopInFrames && to == (double)cue->frames + 1.0) {
            to = (double)cue->frames;
        }
        if (!(from < to) || to > (double)cue->frames) {
            snprintf(reason, sizeof(reason), "bad loop points: loop_start is sample frame %.0f and loop_end %.0f in a file of %u (%.3f s at %u Hz)",
                     from, to, (unsigned)cue->frames, (double)cue->frames / (double)cue->rate, (unsigned)cue->rate);
            loaded = FALSE;
            free(cue->pcm);
            free(cue->enc);
            cue->pcm = NULL;
            cue->enc = NULL;
            cue->encSize = 0;
            cue->frames = cue->rate = 0;
            cue->channels = 0;
        } else {
            cue->loopStart = (u32)from;
            cue->loopEnd = (u32)to;
        }
    }
    if (!loaded) {
        snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': %s: %s", modId, name, file, reason);
        cue->state = CUE_FAILED;
        cue->error = CopyString(reason);
        fprintf(stderr, "[audio] %s; the cue is silent\n", err);
        return 0;
    }
    cue->state = CUE_LOADED;
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    return 1;
}

int ModAudio_RegisterSample(int modIdx, const char *modId, const char *name, const char *path, const char *file, const ModAudioCueDef *def,
                            char *err, size_t errSize)
{
    /* the file is only read when its name says it is a sound file */
    const char *shown = (file != NULL) ? file : "";
    bool32 known = HasSuffix(shown, ".wav") || HasSuffix(shown, ".aif") || HasSuffix(shown, ".aiff") || HasSuffix(shown, ".ogg");
    size_t size = 0;
    u8 *data = (known && path != NULL) ? ModUtil_ReadFile(path, &size) : NULL;
    return ModAudio_RegisterData(modIdx, modId, name, data, size, file, def, err, errSize);
}

/* A file a mod's song names (its own samples), read like every file of the mod: from its folder
 * or from inside its .zip. */
static u8 *ReadModSongFile(void *ctx, const char *file, size_t *size) { return ModLoader_ReadModFile((const char *)ctx, file, size); }

int ModAudio_RegisterSequence(int modIdx, const char *modId, const char *name, const JsonValue *song, const char *file, const char *problem,
                              const ModAudioCueDef *def, char *err, size_t errSize)
{
    static const u8 kPlayerOfBus[MOD_AUDIO_BUS_COUNT] = { 0, 2, 3, 0 }; /* music bgm, sfx se2, voice se3, jingle bgm */
    char reason[700] = "";
    size_t used, budget;
    Cue *cue;
    int slot;
    EnsureReady();
    if (modId == NULL) {
        modId = "?";
    }
    if (name == NULL) {
        name = "";
    }
    slot = TakeSlot(modIdx, modId, name, err, errSize);
    if (slot < 0) {
        return -1;
    }
    used = ModAudio_SampleBytes(modIdx);
    budget = (used < MOD_AUDIO_SAMPLE_CAP_BYTES) ? MOD_AUDIO_SAMPLE_CAP_BYTES - used : 0;
    cue = &sCues[slot];
    if (problem != NULL) {
        snprintf(reason, sizeof(reason), "%s: %s", (file != NULL) ? file : "the song", problem);
    } else {
        /* the store's own loader: the same one that builds the game's songs */
        cue->song = SoundStore_BuildSong(song, (file != NULL) ? file : "the song's table", ReadModSongFile, (void *)modId, budget, reason,
                                         sizeof(reason));
    }
    cue->kind = MOD_AUDIO_KIND_SEQUENCE;
    cue->ownerMod = (s16)modIdx;
    cue->bus = (u8)((def->bus >= 0 && def->bus < MOD_AUDIO_BUS_COUNT) ? def->bus : MOD_AUDIO_BUS_MUSIC);
    cue->player = (s8)((def->player >= 0 && def->player < NUM_MUSIC_PLAYERS) ? def->player : kPlayerOfBus[cue->bus]);
    cue->volume = Clamp(def->volume, 0.0f, 4.0f);
    cue->maxInstances = 1;
    cue->file = CopyString((file != NULL) ? file : "");
    if (cue->song == NULL) {
        snprintf(err, errSize, "sa3.audio.register: mod '%s', cue '%s': %s", modId, name, (reason[0] != '\0') ? reason : "the song cannot be built");
        cue->state = CUE_FAILED;
        cue->error = CopyString((reason[0] != '\0') ? reason : "the song cannot be built");
        fprintf(stderr, "[audio] %s; the cue is silent\n", err);
        return 0;
    }
    cue->state = CUE_LOADED;
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    return 1;
}

/* The numbers whose "file" in the game's songs.json is a sound file (sound_store.h): each gets
 * a sample cue "file.<name of the number>" on the number's bus, and the number plays it. */
static void RegisterGameFiles(void)
{
    for (int i = 0; i < SoundStore_AudioFileCount(); i++) {
        ModAudioCueDef def;
        const char *path = NULL;
        char name[128], err[512];
        int number = 0, slot;
        bool32 loop = FALSE;
        double loopStart = -1.0, loopEnd = -1.0;
        if (!SoundStore_AudioFile(i, &number, &path, &loop, &loopStart, &loopEnd) || number < 0 || number >= sRomCueCount) {
            continue;
        }
        ModAudio_DefaultCueDef(&def);
        def.bus = sCues[number].bus;
        /* a number of the music player: a stream cue, played on that player (it follows the tempo
         * as the song it stands for did); any other: a sample cue */
        def.stream = (sCues[number].player == 0);
        def.loop = loop ? MOD_AUDIO_LOOP_ON : MOD_AUDIO_LOOP_OFF;
        def.loopStart = loopStart;
        def.loopEnd = loopEnd;
        snprintf(name, sizeof(name), "file.%s", sCues[number].name);
        if (ModAudio_RegisterSample(-1, "the game's sound files", name, path, path, &def, err, sizeof(err)) < 0) {
            fprintf(stderr, "[audio] %s\n", err);
            continue;
        }
        slot = FindSlot(name);
        if (slot != MOD_AUDIO_NO_CUE) {
            AddReplacement(kGameFilesOwner, number, slot, MOD_AUDIO_NO_CONDITION, FALSE);
        }
    }
}

bool32 ModAudio_Unregister(int modIdx, int number)
{
    EnsureReady();
    if (number < sRomCueCount || number >= sCueCount || sCues[number].state == CUE_RESERVED || sCues[number].ownerMod != modIdx) {
        return FALSE;
    }
    ClearSample(number);
    return TRUE;
}

void ModAudio_Reset(void)
{
    if (!sReady) {
        return;
    }
    for (int i = 0; i < MOD_AUDIO_MAX_VOICES; i++) {
        EndVoice(&sVoices[i]); /* closes its decoder */
    }
    memset(sVoices, 0, sizeof(sVoices));
    memset(sPlayerPending, 0, sizeof(sPlayerPending));
    memset(sRomPlays, 0, sizeof(sRomPlays));
    for (int i = sRomCueCount; i < sCueCount; i++) {
        DetachCarrier(i); /* no player keeps a song that is about to be freed */
        DetachSong(i);
        if (MusManager_IsActive() && gMusicManagerState.song == i) {
            MusManager_RestoreSong();
        }
        SoundStore_FreeSong(sCues[i].song);
        free(sCues[i].carrier);
        free(sCues[i].pcm);
        free(sCues[i].enc);
        free(sCues[i].speedCue);
        free(sCues[i].file);
        free(sCues[i].error);
        free(sCues[i].where);
        free(sCues[i].ownName);
    }
    sMusicDepth = 0;
    sMusicPaused = FALSE;
    sMusicOwn = MOD_AUDIO_NO_CUE;
    MusManager_SetHeld(FALSE); /* a hold a mod put on the stage's music */
    sMusicVolume = 1.0f;
    if (sMusicTempo != 1.0f) {
        sMusicTempo = 1.0f;
        if (PlayerInfo(0) != NULL) {
            m4aMPlayTempoControl(PlayerInfo(0), sMusicBaseTempo);
        }
    }
    sCueCount = sRomCueCount;
    for (int i = 0; i < sCueCount; i++) {
        sCues[i].lastStarted = -1;
    }
    while (sReplCount > 0) {
        DropReplacement(sReplCount - 1);
    }
    sReplOrder = 0;
    sQueueCount = 0; /* nobody is left to hear them */
    sSource = MOD_AUDIO_SOURCE_GAME;
    sInPlayHook = FALSE;
    sRandom = 0x2545F491u;
    RegisterGameFiles();
}

/* ---------- HEADLESS_TEST_AUDIOAPI: the registry on its own ---------- */

/* ---------- player sound events (R8) ---------- */

static const char *const kPlayerSoundEventNames[MOD_SND_COUNT] = {
#define MOD_PLAYER_SOUND_NAME(e, name) name,
    MOD_PLAYER_SOUND_EVENTS(MOD_PLAYER_SOUND_NAME)
#undef MOD_PLAYER_SOUND_NAME
};

const char *ModAudio_PlayerEventName(int event)
{
    return (event >= 0 && event < MOD_SND_COUNT) ? kPlayerSoundEventNames[event] : NULL;
}

int ModAudio_FindPlayerEvent(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < MOD_SND_COUNT; i++) {
        if (strcmp(kPlayerSoundEventNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

void ModSoundTable_Clear(ModSoundTable *t)
{
    if (t == NULL) {
        return;
    }
    for (int i = 0; i < MOD_SND_COUNT; i++) {
        t->cue[i] = MOD_SOUND_ABSENT;
    }
    memset(t->animFrom, 0, sizeof(t->animFrom));
    for (int i = 0; i < MOD_SOUND_ANIM_MAX; i++) {
        t->animTo[i] = MOD_SOUND_ABSENT;
    }
    t->animCount = 0;
}

s32 ModSoundTable_Get(const ModSoundTable *t, int event, u16 animCue)
{
    if (t == NULL || event < 0 || event >= MOD_SND_COUNT) {
        return MOD_SOUND_ABSENT;
    }
    if (event == MOD_SND_ANIM_STEP) {
        for (int i = 0; i < t->animCount; i++) {
            if (t->animFrom[i] == animCue) {
                return t->animTo[i];
            }
        }
        return MOD_SOUND_ABSENT;
    }
    return t->cue[event];
}

bool32 ModSoundTable_SetAnim(ModSoundTable *t, u16 animCue, s32 cue)
{
    for (int i = 0; i < t->animCount; i++) {
        if (t->animFrom[i] == animCue) {
            t->animTo[i] = cue;
            return TRUE;
        }
    }
    if (t->animCount >= MOD_SOUND_ANIM_MAX) {
        return FALSE;
    }
    t->animFrom[t->animCount] = animCue;
    t->animTo[t->animCount] = cue;
    t->animCount++;
    return TRUE;
}

bool32 ModSoundTable_Merge(ModSoundTable *dst, const ModSoundTable *src)
{
    bool32 ok = TRUE;
    for (int i = 0; i < MOD_SND_COUNT; i++) {
        if (src->cue[i] != MOD_SOUND_ABSENT) {
            dst->cue[i] = src->cue[i];
        }
    }
    for (int i = 0; i < src->animCount; i++) {
        if (src->animTo[i] != MOD_SOUND_ABSENT && !ModSoundTable_SetAnim(dst, src->animFrom[i], src->animTo[i])) {
            ok = FALSE;
        }
    }
    return ok;
}

bool32 ModAudio_SelfTest(void)
{
    int fails = 0;
    int named = 0;
    ModAudioRouted rt;
#define EXPECT(cond, ...)                                                                                                                  \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOAPI] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            fails++;                                                                                                                       \
        }                                                                                                                                  \
    } while (0)

    EnsureReady();
    EXPECT(sRomCueCount == 829, "the song table has %d entries, expected 829", sRomCueCount);
    EXPECT(sCueCount == sRomCueCount, "%d cues with no mod loaded, expected %d", sCueCount, sRomCueCount);
    for (int i = 0; i < sRomCueCount && fails < 20; i++) {
        char byNumber[16];
        const char *name = ModAudio_CueName(i);
        ModAudioCueInfo info;
        u16 routed = (u16)i;
        snprintf(byNumber, sizeof(byNumber), "rom.%d", i);
        EXPECT(name != NULL && name[0] != '\0', "cue %d has no name", i);
        if (name == NULL) {
            continue;
        }
        named += strncmp(name, "rom.", 4) != 0;
        EXPECT(ModAudio_FindCue(name) == i, "'%s' resolves to %d, expected %d", name, ModAudio_FindCue(name), i);
        EXPECT(ModAudio_FindCue(byNumber) == i, "'%s' resolves to %d", byNumber, ModAudio_FindCue(byNumber));
        EXPECT(ModAudio_GetCueInfo(i, &info) && info.number == i && info.kind == MOD_AUDIO_KIND_ROM && info.ownerMod == -1
                   && info.player == gSongTable[i].ms && info.name == name,
               "cue %d: wrong description", i);
        EXPECT(ModAudio_Resolve(i) == i, "cue %d is replaced by %d with nothing asking for it", i, ModAudio_Resolve(i));
        EXPECT(ModAudio_Route(&routed, MOD_AUDIO_START, &rt) && routed == i && rt.header == gSongTable[i].header && rt.player == gSongTable[i].ms,
               "cue %d is routed to %d (player %d)", i, routed, rt.player);
        for (int k = 0; ModAudio_CueAlias(i, k) != NULL; k++) {
            EXPECT(ModAudio_FindCue(ModAudio_CueAlias(i, k)) == i, "other name '%s' of cue %d does not resolve to it", ModAudio_CueAlias(i, k),
                   i);
        }
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        EXPECT(ModAudio_FindCue(gModAudioRomNames[i].name) == gModAudioRomNames[i].number, "'%s' does not resolve to %d",
               gModAudioRomNames[i].name, gModAudioRomNames[i].number);
    }
    EXPECT(named >= 300, "only %d cues have a name from songs.h", named);
    EXPECT(ModAudio_FindCue("se.ring_old") == SE_RING_OLD, "se.ring_old is %d", ModAudio_FindCue("se.ring_old"));
    EXPECT(ModAudio_FindCue("mus.route_99.act_1") == MUS_ROUTE_99__ACT_1, "mus.route_99.act_1 is %d", ModAudio_FindCue("mus.route_99.act_1"));
    EXPECT(ModAudio_FindCue("voice.sonic.whoa") == VOICE__SONIC__WHOA, "voice.sonic.whoa is %d", ModAudio_FindCue("voice.sonic.whoa"));
    {
        static const char *const kBad[] = { "", "rom.", "rom.829", "rom.-1", "rom.01", "rom.1x", "se.no_such_cue", "SE_RING_OLD", "ring", "rom.99999999999" };
        ModAudioCueInfo info;
        u16 outside = 829, far = 0xFFFF;
        for (unsigned i = 0; i < sizeof(kBad) / sizeof(kBad[0]); i++) {
            EXPECT(ModAudio_FindCue(kBad[i]) == MOD_AUDIO_NO_CUE, "'%s' resolves to cue %d", kBad[i], ModAudio_FindCue(kBad[i]));
        }
        EXPECT(ModAudio_FindCue(NULL) == MOD_AUDIO_NO_CUE, "NULL resolves to a cue");
        EXPECT(ModAudio_CueName(829) == NULL && ModAudio_CueName(-1) == NULL, "a number outside the table has a name");
        EXPECT(!ModAudio_GetCueInfo(829, &info), "cue 829 is described");
        EXPECT(!ModAudio_Route(&outside, MOD_AUDIO_START, &rt) && !ModAudio_Route(&far, MOD_AUDIO_STOP, &rt), "a number outside the table is routed");
        /* and the sequencer is not asked to read past its table */
        m4aSongNumStart(829);
        m4aSongNumStartOrChange(0xFFFF);
        m4aSongNumStartOrContinue(5000);
        m4aSongNumStop(829);
        m4aSongNumContinue(0xFFFF);
    }
    {
        ModAudioCueInfo info;
        EXPECT(ModAudio_GetCueInfo(SE_RING_OLD, &info) && info.bus == MOD_AUDIO_BUS_SFX && info.player != 0, "se.ring_old: bus %d player %d",
               (int)info.bus, info.player);
        EXPECT(ModAudio_GetCueInfo(MUS_ROUTE_99__ACT_1, &info) && info.bus == MOD_AUDIO_BUS_MUSIC && info.player == 0,
               "mus.route_99.act_1: bus %d player %d", (int)info.bus, info.player);
        EXPECT(ModAudio_GetCueInfo(VOICE__SONIC__WHOA, &info) && info.bus == MOD_AUDIO_BUS_VOICE, "voice.sonic.whoa: bus %d", (int)info.bus);
        EXPECT(ModAudio_GetCueInfo(MUS_1_UP, &info) && info.bus == MOD_AUDIO_BUS_JINGLE, "mus.1_up: bus %d", (int)info.bus);
    }
    {
        /* replacement: one step, ownership, order, both directions of the song functions, undone cleanly */
        ModAudioCueInfo info;
        u16 n = SE_RING_OLD;
        for (int i = 0; i < sRomCueCount; i++) {
            sCues[i].lastStarted = -1; /* the routing above was not followed by a start */
        }
        EXPECT(ModAudio_Replace("a", SE_RING_OLD, SE_JUMP, MOD_AUDIO_NO_CONDITION) && ModAudio_Resolve(SE_RING_OLD) == SE_JUMP, "replacement not applied");
        EXPECT(ModAudio_Replace("a", SE_JUMP, SE_SELECT, MOD_AUDIO_NO_CONDITION) && ModAudio_Resolve(SE_RING_OLD) == SE_JUMP,
               "replacement followed a second step");
        EXPECT(ModAudio_Route(&n, MOD_AUDIO_STOP, &rt) && n == SE_JUMP, "stop is not routed to the replacing cue");
        n = SE_RING_OLD;
        EXPECT(ModAudio_Route(&n, MOD_AUDIO_START, &rt) && n == SE_JUMP, "start is not routed to the replacing cue");
        EXPECT(!ModAudio_Replace("a", SE_RING_OLD, 829, MOD_AUDIO_NO_CONDITION) && !ModAudio_Replace("a", -1, SE_RING_OLD, MOD_AUDIO_NO_CONDITION)
                   && !ModAudio_Replace("a", SE_SELECT, SE_SELECT, MOD_AUDIO_NO_CONDITION),
               "replacement with a number outside the table, or of a cue by itself");
        EXPECT(ModAudio_GetCueInfo(SE_RING_OLD, &info) && info.replacedBy == SE_JUMP && !info.replacedWhen && info.replacedByMod != NULL
                   && strcmp(info.replacedByMod, "a") == 0,
               "the description of a replaced cue does not name its replacement");
        EXPECT(ModAudio_GetCueInfo(SE_SELECT, &info) && info.replacedBy == MOD_AUDIO_NO_CUE && info.replacedByMod == NULL,
               "a cue that replaces another is described as replaced");
        /* a remap comes after every scripted replacement; a newer mod's script wins over an older one's */
        EXPECT(ModAudio_AddRemap("c", SE_RING_OLD, SE_SELECT) && ModAudio_Resolve(SE_RING_OLD) == SE_JUMP, "a song_remaps entry won over a script");
        EXPECT(ModAudio_Replace("b", SE_RING_OLD, SE_SPRING, MOD_AUDIO_NO_CONDITION) && ModAudio_Resolve(SE_RING_OLD) == SE_SPRING,
               "the newest scripted replacement is not in force");
        EXPECT(ModAudio_Replace("a", SE_RING_OLD, SE_JUMP, MOD_AUDIO_NO_CONDITION) && ModAudio_Resolve(SE_RING_OLD) == SE_JUMP && ModAudio_ReplacementCount() == 4,
               "replacing again did not change the mod's one replacement (%d in all)", ModAudio_ReplacementCount());
        EXPECT(!ModAudio_Restore("nobody", SE_RING_OLD) && ModAudio_Restore("a", SE_RING_OLD) && ModAudio_Resolve(SE_RING_OLD) == SE_SPRING,
               "restore did not bring back the replacement before it");
        EXPECT(ModAudio_Resolve(SE_JUMP) == SE_SELECT, "restoring one cue touched another");
        EXPECT(ModAudio_Restore("b", SE_RING_OLD), "restore of b's replacement");
        EXPECT(ModAudio_Resolve(SE_RING_OLD) == SE_SELECT, "with the scripts gone the song_remaps entry is not in force");
        EXPECT(ModAudio_Restore("c", SE_RING_OLD) && ModAudio_Restore("a", SE_JUMP), "restore of the song_remaps entry and of a's last replacement");
        EXPECT(ModAudio_Resolve(SE_RING_OLD) == SE_RING_OLD && ModAudio_Resolve(SE_JUMP) == SE_JUMP && ModAudio_ReplacementCount() == 0,
               "replacements not cleared");
        for (int i = 0; i < sRomCueCount; i++) {
            sCues[i].lastStarted = -1;
        }
    }
#undef EXPECT
    return fails == 0;
}
