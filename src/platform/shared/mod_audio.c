#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mod_audio_internal.h"

/* See mod_audio.h. Unified 48 kHz float audio engine: vanilla and mod cues alike load via
 * ModAudio_RegisterData (.ogg, .wav, .aif) into dynamic cue slots starting at MOD_AUDIO_CUE_BASE. */

Cue *gModAudioCues;
int gModAudioCueCount;
int gModAudioVanillaCueCount;
int gModAudioBootReservedEnd;
bool8 gModAudioReady;
bool8 gModAudioFrozen;
_Atomic u16 gModAudioSoundTestMeterAtomic;

SoundFrameQueue gModAudioFrameQueue;
bool8 gModAudioFrameQueueReady;
SoundFrameBlock gModAudioSyncBlock;
ModStreamDecoder **gModAudioPendingRetired;
u32 gModAudioPendingRetiredCount;
u32 gModAudioPendingRetiredCap;
float gModAudioPlaybackSpeedOverride; /* 0.0f = use Platform_AudioSpeedScale() */

static const char *sRomNameByIdx[MAX_ROM_SONG_INDEX];
static bool8 sRomMapReady;

/* The sounds playing: a list of slots that grows with what plays up to MOD_AUDIO_VOICE_CEILING. */
GrowList gModAudioVoiceList; /* Voice * */
NativePlayer gModAudioPlayers[NUM_MUSIC_PLAYERS];
u32 gModAudioOrder;
u32 gModAudioRandom = 0x2545F491u;
float gModAudioMasterPrev = 1.0f;

Replacement *gModAudioRepl;
int gModAudioReplCount;
int gModAudioReplCap;
u32 gModAudioReplOrder;

/* Events (mod_audio.h, "events"): this frame's, in a list that grows (Kind C) up to 65,535. */
GrowList gModAudioQueue; /* ModAudioEvent */
bool8 gModAudioListsReady;

ModAudioSource gModAudioSource = MOD_AUDIO_SOURCE_GAME;
bool8 gModAudioInPlayHook; /* an audio_play handler is running: what it starts is not reported */
s32 gModAudioHeard[NUM_MUSIC_PLAYERS] = { -1, -1, -1, -1 }; /* the cue each player was sounding when last looked at */
s32 gModAudioMusic = -1; /* internal slot index that counted as the music a frame ago */
bool8 gModAudioLoopNoted[NUM_MUSIC_PLAYERS];

MusicSaved gModAudioMusicStack[MOD_AUDIO_MUSIC_STACK];
int gModAudioMusicDepth;
float gModAudioMusicTempo = 1.0f;
float gModAudioMusicVolume = 1.0f;
bool8 gModAudioMusicPaused; /* paused by sa3.audio.music.pause */
s32 gModAudioMusicOwn = -1; /* internal slot index that sa3.audio.music.play made the music */
int gModAudioOpenStreams;

static const char *const kKindNames[MOD_AUDIO_KIND_COUNT] = { "sample", "stream" };
static const char *const kBusNames[MOD_AUDIO_BUS_COUNT + 1] = { "music", "sfx", "voice", "jingle", "master" };
static const char *const kPlayerNames[NUM_MUSIC_PLAYERS] = { "bgm", "se1", "se2", "se3" };

char *ModAudioInt_CopyString(const char *s)
{
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy != NULL) {
        memcpy(copy, s, n);
    }
    return copy;
}

float ModAudioInt_Clamp(float v, float lo, float hi) { return (v == v) ? ((v < lo) ? lo : (v > hi) ? hi : v) : lo; }

void ModAudioInt_InitPlayers(void)
{
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        gModAudioPlayers[p].slot = -1;
        gModAudioPlayers[p].askedSlot = -1;
        gModAudioPlayers[p].voice = 0;
        gModAudioPlayers[p].paused = FALSE;
        gModAudioPlayers[p].fadeOutStop = FALSE;
        gModAudioPlayers[p].fadeOutPause = FALSE;
        gModAudioPlayers[p].volume = 1.0f;
        gModAudioPlayers[p].pan = 0.0f;
        gModAudioPlayers[p].pitchSemis = 0.0f;
        gModAudioPlayers[p].rawTempo = 0x100;
        gModAudioPlayers[p].fade = 1.0f;
        gModAudioPlayers[p].fadeStep = 0.0f;
    }
}

void ModAudioInt_EnsureLists(void)
{
    if (gModAudioListsReady) {
        return;
    }
    gModAudioListsReady = TRUE;
    ModAudioInt_InitPlayers();
    GrowList_Init(&gModAudioVoiceList, sizeof(Voice *), MOD_AUDIO_VOICE_CEILING, "mod sounds playing at once");
    GrowList_Init(&gModAudioQueue, sizeof(ModAudioEvent), GROW_LIST_CEILING, "sound events in one frame");
}

/* A new slot (zero-filled) at the end of a list of slots; NULL at the ceiling or out of memory. */
void *ModAudioInt_NewPoolEntry(GrowList *l, size_t size, u32 *index)
{
    void **at;
    void *item = calloc(1, size);
    if (item == NULL) {
        return NULL;
    }
    at = (void **)GrowList_Add(l, NULL, 0);
    if (at == NULL) {
        free(item);
        return NULL;
    }
    *at = item;
    *index = l->count - 1;
    return item;
}

static void EnsureRomMap(void)
{
    if (sRomMapReady) {
        return;
    }
    sRomMapReady = TRUE;
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        const ModAudioRomName *n = &gModAudioRomNames[i];
        if (!n->alias && n->number < MAX_ROM_SONG_INDEX && sRomNameByIdx[n->number] == NULL) {
            sRomNameByIdx[n->number] = n->name;
        }
    }
}

const char *ModAudio_RomIndexCueName(u16 romIdx)
{
    EnsureRomMap();
    return (romIdx < MAX_ROM_SONG_INDEX) ? sRomNameByIdx[romIdx] : NULL;
}

void ModAudioInt_EnsureFrameQueue(void)
{
    ModAudioInt_EnsureStretchHann();
    if (gModAudioFrameQueueReady) {
        return;
    }
    SoundFrameQueue_Init(&gModAudioFrameQueue);
    memset(&gModAudioSyncBlock, 0, sizeof(gModAudioSyncBlock));
    atomic_init(&gModAudioSoundTestMeterAtomic, 0);
    gModAudioFrameQueueReady = TRUE;
}

void ModAudioInt_EnsureReady(void)
{
    ModAudioInt_EnsureLists();
    EnsureRomMap();
    ModAudioInt_EnsureFrameQueue();
    if (gModAudioReady) {
        return;
    }
    gModAudioReady = TRUE;
}

/* A cue that exists for everyone (registered/loaded/failed, not mere forward-reserved). */
bool32 ModAudioInt_CueExists(int slot) { return slot >= 0 && slot < gModAudioCueCount && gModAudioCues[slot].state != CUE_RESERVED; }

/* A cue that makes sound when started. */
bool32 ModAudioInt_CuePlayable(int slot)
{
    return slot >= 0 && slot < gModAudioCueCount && gModAudioCues[slot].state == CUE_LOADED && !gModAudioCues[slot].disabled;
}

/* A cue whose backing sample PCM or stream data (in-RAM or lazy-loadable) is available. */
bool32 ModAudioInt_CueHasAudio(const Cue *cue)
{
    return cue != NULL && (cue->pcm16 != NULL || (cue->encKind != ENC_NONE && (cue->enc != NULL || cue->encLazy)));
}

int ModAudioInt_CueId(int slot) { return (slot >= 0 && slot < gModAudioCueCount) ? (MOD_AUDIO_CUE_BASE + slot) : MOD_AUDIO_NO_CUE; }

int ModAudioInt_SlotOfCue(int number)
{
    if (number >= MOD_AUDIO_CUE_BASE) {
        int slot = number - MOD_AUDIO_CUE_BASE;
        return (slot >= 0 && slot < gModAudioCueCount) ? slot : -1;
    }
    if (number >= 0 && number < MAX_ROM_SONG_INDEX) {
        const char *name = ModAudio_RomIndexCueName((u16)number);
        return (name != NULL) ? ModAudioInt_FindSlot(name) : -1;
    }
    return -1;
}

int ModAudio_CueCount(void)
{
    ModAudioInt_EnsureReady();
    return gModAudioCueCount;
}

int ModAudio_RomCueCount(void)
{
    ModAudioInt_EnsureReady();
    return gModAudioVanillaCueCount;
}

int ModAudio_FindCueByRomIndex(u16 romIdx)
{
    const char *name;
    ModAudioInt_EnsureReady();
    name = ModAudio_RomIndexCueName(romIdx);
    return (name != NULL) ? ModAudio_FindCue(name) : MOD_AUDIO_NO_CUE;
}

/* Any internal slot with this name (primary or alias in gModAudioRomNames), reserved included; -1 if none. */
int ModAudioInt_FindSlot(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < gModAudioCueCount; i++) {
        if (gModAudioCues[i].name != NULL && strcmp(gModAudioCues[i].name, name) == 0) {
            return i;
        }
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (gModAudioRomNames[i].alias && strcmp(gModAudioRomNames[i].name, name) == 0) {
            const char *primary = ModAudio_RomIndexCueName(gModAudioRomNames[i].number);
            if (primary != NULL) {
                for (int s = 0; s < gModAudioCueCount; s++) {
                    if (gModAudioCues[s].name != NULL && strcmp(gModAudioCues[s].name, primary) == 0) {
                        return s;
                    }
                }
            }
            return -1;
        }
    }
    return -1;
}

int ModAudio_FindCue(const char *name)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_FindSlot(name);
    return ModAudioInt_CueExists(slot) ? ModAudioInt_CueId(slot) : MOD_AUDIO_NO_CUE;
}

int ModAudio_FindCueOrReserved(const char *name)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_FindSlot(name);
    return (slot >= 0) ? ModAudioInt_CueId(slot) : MOD_AUDIO_NO_CUE;
}

const char *ModAudio_CueName(int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    return ModAudioInt_CueExists(slot) ? gModAudioCues[slot].name : NULL;
}

const char *ModAudio_CueNameOrReserved(int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    return (slot >= 0) ? gModAudioCues[slot].name : NULL;
}

/* ---------- replacements: the list (applied only by RouteCue) ---------- */

/* Position in the order replacements are considered: the newest first. */
static s64 ReplacementRank(const Replacement *r) { return (s64)(0xFFFFFFFFu - r->order); }

/* The next replacement of `from` after rank *last (start with -1); NULL when there is none. */
static Replacement *NextReplacement(int from, s64 *last)
{
    Replacement *best = NULL;
    for (int i = 0; i < gModAudioReplCount; i++) {
        Replacement *r = &gModAudioRepl[i];
        if (r->from == from && ReplacementRank(r) > *last && (best == NULL || ReplacementRank(r) < ReplacementRank(best))) {
            best = r;
        }
    }
    if (best != NULL) {
        *last = ReplacementRank(best);
    }
    return best;
}

/* The first replacement of `number` whose cue can sound. */
const Replacement *ModAudioInt_ReplacementInForce(int number)
{
    s64 last = -1;
    Replacement *r;
    while ((r = NextReplacement(number, &last)) != NULL) {
        if (ModAudioInt_CuePlayable(r->to)) {
            return r;
        }
    }
    return NULL;
}

bool32 ModAudio_GetCueInfo(int number, ModAudioCueInfo *out)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (!ModAudioInt_CueExists(slot) || gModAudioCues[slot].name == NULL) {
        return FALSE;
    }
    if (out != NULL) {
        const Cue *cue = &gModAudioCues[slot];
        memset(out, 0, sizeof(*out));
        out->number = ModAudioInt_CueId(slot);
        out->name = cue->name;
        out->kind = (ModAudioKind)cue->kind;
        out->bus = (ModAudioBus)cue->bus;
        out->player = cue->player;
        out->ownerMod = cue->ownerMod;
        out->replacedBy = MOD_AUDIO_NO_CUE;
        {
            const Replacement *r = ModAudioInt_ReplacementInForce(slot);
            if (r != NULL) {
                out->replacedBy = ModAudioInt_CueId(r->to);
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
    int slot;
    const char *cname;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (!ModAudioInt_CueExists(slot) || index < 0) {
        return NULL;
    }
    cname = gModAudioCues[slot].name;
    if (cname == NULL) {
        return NULL;
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (gModAudioRomNames[i].alias) {
            const char *primary = ModAudio_RomIndexCueName(gModAudioRomNames[i].number);
            if (primary != NULL && strcmp(primary, cname) == 0 && index-- == 0) {
                return gModAudioRomNames[i].name;
            }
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

void ModAudioInt_DropReplacement(int index)
{
    Replacement gone = gModAudioRepl[index];
    gModAudioRepl[index] = gModAudioRepl[--gModAudioReplCount];
    free(gone.owner);
}

/* The replacements of `from` changed. What its last start began is remembered only while that
 * still sounds (a stop of `from` must reach it); otherwise the new state of things decides. */
static void ReplacementsChanged(int from)
{
    if (from >= 0 && from < gModAudioCueCount && gModAudioCues[from].lastStarted >= 0) {
        int last = gModAudioCues[from].lastStarted;
        if (last >= gModAudioCueCount || !ModAudioInt_CuePlayable(last) || !ModAudioInt_IsPlayingRaw(last)) {
            gModAudioCues[from].lastStarted = -1;
        }
    }
}

static bool32 AddReplacement(const char *ownerMod, int from, int to)
{
    Replacement *r;
    char *owner;
    ModAudioInt_EnsureReady();
    if (ownerMod == NULL) {
        ownerMod = "";
    }
    if (from < 0 || from >= gModAudioCueCount || to < 0 || to >= gModAudioCueCount || from == to) {
        return FALSE;
    }
    /* one per owner and cue: replacing again changes it, and makes it the newest */
    for (int i = gModAudioReplCount - 1; i >= 0; i--) {
        if (gModAudioRepl[i].from == from && strcmp(gModAudioRepl[i].owner, ownerMod) == 0) {
            ModAudioInt_DropReplacement(i);
        }
    }
    if (gModAudioReplCount == gModAudioReplCap) {
        int cap = (gModAudioReplCap > 0) ? gModAudioReplCap * 2 : 16;
        Replacement *grown = (Replacement *)realloc(gModAudioRepl, (size_t)cap * sizeof(Replacement));
        if (grown == NULL) {
            return FALSE;
        }
        gModAudioRepl = grown;
        gModAudioReplCap = cap;
    }
    owner = (char *)malloc(strlen(ownerMod) + 1);
    if (owner == NULL) {
        return FALSE;
    }
    strcpy(owner, ownerMod);
    r = &gModAudioRepl[gModAudioReplCount++];
    r->from = from;
    r->to = to;
    r->order = ++gModAudioReplOrder;
    r->owner = owner;
    ReplacementsChanged(from);
    return TRUE;
}

bool32 ModAudio_Replace(const char *ownerMod, int from, int to)
{
    ModAudioInt_EnsureReady();
    return AddReplacement(ownerMod, ModAudioInt_SlotOfCue(from), ModAudioInt_SlotOfCue(to));
}

bool32 ModAudio_Restore(const char *ownerMod, int from)
{
    bool32 any = FALSE;
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(from);
    if (slot < 0) {
        return FALSE;
    }
    if (ownerMod == NULL) {
        ownerMod = "";
    }
    for (int i = gModAudioReplCount - 1; i >= 0; i--) {
        if (gModAudioRepl[i].from == slot && strcmp(gModAudioRepl[i].owner, ownerMod) == 0) {
            ModAudioInt_DropReplacement(i);
            any = TRUE;
        }
    }
    if (any) {
        ReplacementsChanged(slot);
    }
    return any;
}

int ModAudio_ReplacementCount(void) { return gModAudioReplCount; }

void ModAudio_Disable(int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot >= 0 && slot < gModAudioCueCount) {
        bool32 lockAudio = Platform_AudioThreadActive();
        if (lockAudio) {
            Platform_LockAudio();
            ModAudio_FlushQueueLocked();
        }
        ModAudioInt_StopVoicesOfCue(slot, TRUE, 0.0f);
        for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
            Voice *v = VOICE(i);
            if (v->active && v->src == slot) {
                if (v->stream != NULL) {
                    ModAudioInt_RetireStreamDecoder(v->stream);
                    v->stream = NULL;
                }
                v->src = v->cue;
                if (v->cue >= 0 && v->cue < gModAudioCueCount && gModAudioCues[v->cue].state == CUE_LOADED
                    && !gModAudioCues[v->cue].disabled) {
                    v->stream = ModAudioInt_StreamDecoderOpenForVoice(&gModAudioCues[v->cue]);
                }
            }
        }
        ModAudio_FlushQueueLocked();
        free(gModAudioCues[slot].pcm16);
        free(gModAudioCues[slot].enc);
        free(gModAudioCues[slot].encModId);
        gModAudioCues[slot].pcm16 = NULL;
        gModAudioCues[slot].pcmChannels = 0;
        gModAudioCues[slot].enc = NULL;
        gModAudioCues[slot].encModId = NULL;
        gModAudioCues[slot].encLazy = FALSE;
        gModAudioCues[slot].encSize = 0;
        gModAudioCues[slot].encKind = ENC_NONE;
        gModAudioCues[slot].disabled = TRUE;
        ReplacementsChanged(slot);
        if (lockAudio) {
            Platform_UnlockAudio();
        }
    }
}

bool32 ModAudio_IsDisabled(int number)
{
    int slot = ModAudioInt_SlotOfCue(number);
    return slot >= 0 && slot < gModAudioCueCount && gModAudioCues[slot].disabled;
}

bool32 ModAudio_CuePlayable(int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    return ModAudioInt_CuePlayable(slot);
}

int ModAudio_Resolve(int number)
{
    const Replacement *r;
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0 || slot >= gModAudioCueCount) {
        return number;
    }
    r = ModAudioInt_ReplacementInForce(slot);
    return (r != NULL) ? ModAudioInt_CueId(r->to) : ModAudioInt_CueId(slot);
}

/* ---------- events: noted here, reported at the end of ModAudio_BeginFrame ---------- */

void ModAudioInt_QueueEvent(int kind, int slot, int reason, int previousSlot)
{
    ModAudioEvent *e;
    if (!ModAudioHook_Listening(kind)) {
        return;
    }
    ModAudioInt_EnsureLists();
    e = (ModAudioEvent *)GrowList_Add(&gModAudioQueue, NULL, 0);
    if (e == NULL) {
        return; /* 65,535 in one frame (or out of memory): the rest of this frame's are not reported */
    }
    e->kind = kind;
    e->cue = ModAudioInt_CueId(slot);
    e->requested = e->cue;
    e->previous = ModAudioInt_CueId(previousSlot);
    e->bus = (slot >= 0 && slot < gModAudioCueCount) ? gModAudioCues[slot].bus : -1;
    e->reason = reason;
}

ModAudioSource ModAudio_SetSource(ModAudioSource source)
{
    ModAudioSource before = gModAudioSource;
    gModAudioSource = source;
    return before;
}

void ModAudio_BeginFrame(void)
{
    ModAudioInt_EnsureReady();
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        NativePlayer *pl = &gModAudioPlayers[p];
        Voice *v;
        if (pl->slot < 0) {
            continue;
        }
        v = ModAudioInt_VoiceOfHandle(pl->voice);
        if (v == NULL) {
            ModAudioInt_ClearPlayerSlot(p);
            continue;
        }
        if (!v->held && pl->fadeStep != 0.0f) {
            pl->fade += pl->fadeStep;
            if (pl->fadeStep > 0.0f && pl->fade >= 1.0f) {
                pl->fade = 1.0f;
                pl->fadeStep = 0.0f;
            } else if (pl->fadeStep < 0.0f && pl->fade <= 0.0f) {
                pl->fade = 0.0f;
                pl->fadeStep = 0.0f;
                if (pl->fadeOutPause) {
                    pl->paused = TRUE;
                    pl->fadeOutPause = FALSE;
                } else {
                    ModAudioInt_EndHostedVoices(p);
                    ModAudioInt_ClearPlayerSlot(p);
                    continue;
                }
            }
        }
        v->paused = pl->paused;
    }
    ModAudioInt_MusicFrame();
    ModAudioInt_ReportFrameEvents();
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

float ModAudioInt_BusGain(int bus)
{
    if (bus < 0 || bus > MOD_AUDIO_BUS_COUNT) {
        return 1.0f;
    }
    return gUserSettings.audioBusMuted[bus] ? 0.0f : gUserSettings.audioBusVolume[bus];
}

void ModAudio_SetFrozen(bool32 frozen)
{
    gModAudioFrozen = frozen ? TRUE : FALSE;
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        if (VOICE(i)->active) {
            VOICE(i)->held = gModAudioFrozen; /* what starts during the hold is not held */
        }
    }
}

bool32 ModAudio_IsFrozen(void) { return gModAudioFrozen; }

u16 ModAudio_SoundTestMeter(void)
{
    return atomic_load_explicit(&gModAudioSoundTestMeterAtomic, memory_order_relaxed);
}

void ModAudio_Reset(void)
{
    if (!gModAudioReady) {
        return;
    }
    Platform_LockAudio();
    ModAudio_FlushQueueLocked();
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        Voice *v = VOICE(i);
        v->active = FALSE;
        if (v->stream != NULL) {
            ModAudioInt_StreamDecoderFree(v->stream);
            v->stream = NULL;
        }
    }
    gModAudioOpenStreams = 0;
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        free(VOICE(i));
    }
    GrowList_Free(&gModAudioVoiceList);
    GrowList_Init(&gModAudioVoiceList, sizeof(Voice *), MOD_AUDIO_VOICE_CEILING, "mod sounds playing at once");
    ModAudioInt_InitPlayers();
    for (int i = 0; i < NUM_MUSIC_PLAYERS; i++) {
        gModAudioHeard[i] = -1;
        gModAudioLoopNoted[i] = FALSE;
    }
    gModAudioMusic = -1;
    for (int i = 0; i < gModAudioCueCount; i++) {
        ModAudioInt_ClearSampleLocked(i);
        if (!gModAudioCues[i].bootReserved) {
            free(gModAudioCues[i].where);
            free(gModAudioCues[i].ownName);
            gModAudioCues[i].where = NULL;
            gModAudioCues[i].ownName = NULL;
            gModAudioCues[i].name = NULL;
        } else {
            gModAudioCues[i].reservedBy = -1;
            gModAudioCues[i].lastStarted = -1;
        }
    }
    ModAudio_FlushQueueLocked();
    for (u32 i = 0; i < SOUND_QUEUE_CAP; i++) {
        free(gModAudioFrameQueue.slots[i].cmds);
        free(gModAudioFrameQueue.slots[i].retired);
        gModAudioFrameQueue.slots[i].cmds = NULL;
        gModAudioFrameQueue.slots[i].cmdCap = 0;
        gModAudioFrameQueue.slots[i].retired = NULL;
        gModAudioFrameQueue.slots[i].retiredCap = 0;
    }
    free(gModAudioSyncBlock.cmds);
    free(gModAudioSyncBlock.retired);
    memset(&gModAudioSyncBlock, 0, sizeof(gModAudioSyncBlock));
    free(gModAudioPendingRetired);
    gModAudioPendingRetired = NULL;
    gModAudioPendingRetiredCount = 0;
    gModAudioPendingRetiredCap = 0;
    gModAudioMusicDepth = 0;
    gModAudioMusicPaused = FALSE;
    gModAudioMusicOwn = -1;
    MusManager_SetHeld(FALSE);
    gModAudioMusicTempo = 1.0f;
    gModAudioMusicVolume = 1.0f;
    gModAudioCueCount = gModAudioBootReservedEnd;
    if (gModAudioCueCount == 0) {
        free(gModAudioCues);
        gModAudioCues = NULL;
    }
    gModAudioVanillaCueCount = 0;
    while (gModAudioReplCount > 0) {
        ModAudioInt_DropReplacement(gModAudioReplCount - 1);
    }
    gModAudioReplOrder = 0;
    GrowList_Clear(&gModAudioQueue); /* nobody is left to hear them */
    gModAudioSource = MOD_AUDIO_SOURCE_GAME;
    gModAudioInPlayHook = FALSE;
    gModAudioFrozen = FALSE;
    atomic_store_explicit(&gModAudioSoundTestMeterAtomic, 0, memory_order_relaxed);
    gModAudioMasterPrev = 1.0f;
    gModAudioPlaybackSpeedOverride = 0.0f;
    gModAudioRandom = 0x2545F491u;
    ModAudioInt_ResetStageCues();
    Platform_UnlockAudio();
}

/* ---------- HEADLESS_TEST_AUDIOAPI: the registry on its own ---------- */

bool32 ModAudio_SelfTest(void)
{
    int fails = 0;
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

    ModAudioInt_EnsureReady();
    EXPECT(gModAudioRomNameCount >= 300, "only %d ROM names in table", gModAudioRomNameCount);
    EXPECT(ModAudio_RomIndexCueName(SFX_RING_OLD) != NULL && strcmp(ModAudio_RomIndexCueName(SFX_RING_OLD), "se.ring_old") == 0,
           "se.ring_old ROM index mismatch");
    EXPECT(ModAudio_RomIndexCueName(612) != NULL && strcmp(ModAudio_RomIndexCueName(612), "unnamed.cue_612") == 0,
           "song 612 ROM index mismatch");
    {
        static const char *const kBad[] = { "", "rom.", "rom.829", "rom.-1", "rom.01", "se.no_such_cue", "SE_RING_OLD", "ring" };
        ModAudioCueInfo info;
        u16 far = 0xFFFF;
        for (unsigned i = 0; i < sizeof(kBad) / sizeof(kBad[0]); i++) {
            EXPECT(ModAudio_FindCue(kBad[i]) == MOD_AUDIO_NO_CUE, "'%s' resolves to cue %d", kBad[i], ModAudio_FindCue(kBad[i]));
        }
        EXPECT(ModAudio_FindCue(NULL) == MOD_AUDIO_NO_CUE, "NULL resolves to a cue");
        EXPECT(ModAudio_CueName(0xFFFF) == NULL && ModAudio_CueName(-1) == NULL, "out-of-range cue has a name");
        EXPECT(!ModAudio_GetCueInfo(0xFFFF, &info), "out-of-range cue is described");
        EXPECT(!ModAudio_Route(&far, MOD_AUDIO_STOP, &rt), "out-of-range cue is routed");
    }
    if (gModAudioCueCount > 0) {
        int ring = ModAudio_FindCue("se.ring_old");
        int jump = ModAudio_FindCue("se.jump");
        int sel = ModAudio_FindCue("se.select");
        int spring = ModAudio_FindCue("se.spring");
        int r99 = ModAudio_FindCue("mus.route_99.act_1");
        int whoa = ModAudio_FindCue("voice.sonic.whoa");
        int oneUp = ModAudio_FindCue("mus.1_up");
        int extralife = ModAudio_FindCue("mus.extralife");
        ModAudioCueInfo info;
        EXPECT(ring >= MOD_AUDIO_CUE_BASE && jump >= MOD_AUDIO_CUE_BASE && sel >= MOD_AUDIO_CUE_BASE && spring >= MOD_AUDIO_CUE_BASE,
               "vanilla SFX cues missing (%d,%d,%d,%d)", ring, jump, sel, spring);
        EXPECT(extralife == oneUp && oneUp >= MOD_AUDIO_CUE_BASE, "alias mus.extralife (%d) != mus.1_up (%d)", extralife, oneUp);
        EXPECT(ModAudio_FindCueByRomIndex(SFX_RING_OLD) == ring, "FindCueByRomIndex(SE_RING_OLD) mismatch");
        EXPECT(ModAudio_GetCueInfo(ring, &info) && info.bus == MOD_AUDIO_BUS_SFX && info.player != 0, "se.ring_old: bus %d player %d",
               (int)info.bus, info.player);
        EXPECT(ModAudio_GetCueInfo(r99, &info) && info.bus == MOD_AUDIO_BUS_MUSIC && info.player == 0,
               "mus.route_99.act_1: bus %d player %d", (int)info.bus, info.player);
        EXPECT(ModAudio_GetCueInfo(whoa, &info) && info.bus == MOD_AUDIO_BUS_VOICE, "voice.sonic.whoa: bus %d", (int)info.bus);
        EXPECT(ModAudio_GetCueInfo(oneUp, &info) && info.bus == MOD_AUDIO_BUS_JINGLE, "mus.1_up: bus %d", (int)info.bus);
        EXPECT(ModAudio_Replace("a", ring, jump) && ModAudio_Resolve(ring) == jump, "replacement not applied");
        EXPECT(ModAudio_Replace("a", jump, sel) && ModAudio_Resolve(ring) == jump, "replacement followed a second step");
        {
            u16 n = (u16)ring;
            EXPECT(ModAudio_Route(&n, MOD_AUDIO_STOP, &rt) && n == (u16)jump, "stop not routed to replacing cue");
        }
        EXPECT(ModAudio_GetCueInfo(ring, &info) && info.replacedBy == jump && info.replacedByMod != NULL && strcmp(info.replacedByMod, "a") == 0,
               "replaced cue description wrong");
        EXPECT(ModAudio_Replace("b", ring, spring) && ModAudio_Resolve(ring) == spring, "newest replacement not in force");
        EXPECT(!ModAudio_Restore("nobody", ring) && ModAudio_Restore("a", ring) && ModAudio_Resolve(ring) == spring,
               "restore ordering broken");
        EXPECT(ModAudio_Restore("b", ring) && ModAudio_Restore("a", jump), "final restore failed");
        EXPECT(ModAudio_Resolve(ring) == ring && ModAudio_Resolve(jump) == jump && ModAudio_ReplacementCount() == 0,
               "replacements not cleared");
        for (int i = 0; i < gModAudioCueCount; i++) {
            gModAudioCues[i].lastStarted = -1;
        }
    }
#undef EXPECT
    return fails == 0;
}
