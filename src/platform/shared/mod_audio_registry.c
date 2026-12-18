#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mod_audio_internal.h"

/* ---------- the Sound Test ---------- */

/* A mod's own cue; not the new sound a folder gave a cue by replace / overwrite ("<id>@<folder>"),
 * which plays under that cue's id. */
static bool32 ListedInSoundTest(int slot)
{
    return gModAudioCues[slot].state == CUE_LOADED && gModAudioCues[slot].ownerMod >= 0 && strchr(gModAudioCues[slot].name, '@') == NULL;
}

int ModAudio_ModCueCount(void)
{
    int n = 0;
    ModAudioInt_EnsureReady();
    for (int i = 0; i < gModAudioCueCount; i++) {
        n += ListedInSoundTest(i);
    }
    return n;
}

int ModAudio_ModCueAt(int index)
{
    ModAudioInt_EnsureReady();
    for (int i = 0; i < gModAudioCueCount && index >= 0; i++) {
        if (ListedInSoundTest(i) && index-- == 0) {
            return ModAudioInt_CueId(i);
        }
    }
    return MOD_AUDIO_NO_CUE;
}

bool32 ModAudio_ModSoundPlaying(int number) { return ModAudio_IsPlaying(number); }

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
    for (int i = 0; i < gModAudioCueCount; i++) {
        if (gModAudioCues[i].ownerMod != modIdx) {
            continue;
        }
        if (gModAudioCues[i].pcm16 != NULL) {
            /* Keep logical 4-byte/sample cap accounting matching MOD_AUDIO_SAMPLE_CAP_BYTES and audio.memory(). */
            bytes += (size_t)gModAudioCues[i].frames * gModAudioCues[i].channels * sizeof(float);
        } else if (gModAudioCues[i].enc != NULL || gModAudioCues[i].encLazy) {
            bytes += gModAudioCues[i].encSize; /* a stream (or in-RAM .ogg): the file itself */
        }
    }
    return bytes;
}

/* A name a cue may have: not empty, printable non-whitespace ASCII, not starting with a digit. */
static bool32 NameIsUsable(const char *name)
{
    size_t n = (name != NULL) ? strlen(name) : 0;
    if (n == 0 || n > 95) {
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
    if (MOD_AUDIO_CUE_BASE + gModAudioCueCount >= 0xFFFF) {
        return -1; /* cue IDs travel as u16 */
    }
    grown = (Cue *)realloc(gModAudioCues, (size_t)(gModAudioCueCount + 1) * sizeof(Cue));
    if (grown == NULL) {
        return -1;
    }
    gModAudioCues = grown;
    cue = &gModAudioCues[gModAudioCueCount];
    memset(cue, 0, sizeof(*cue));
    cue->ownName = ModAudioInt_CopyString(name);
    if (cue->ownName == NULL) {
        return -1;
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
    return gModAudioCueCount++;
}

/* Back to a reserved name: no sound, no file, no owner. */
void ModAudioInt_ClearSampleLocked(int slot)
{
    Cue *cue = &gModAudioCues[slot];
    bool32 wasVanilla = (cue->state != CUE_RESERVED && cue->ownerMod < 0);
    ModAudioInt_StopVoicesOfCue(slot, TRUE, 0.0f);
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        Voice *v = VOICE(i);
        if (v->active && v->src == slot) {
            if (v->stream != NULL) {
                ModAudioInt_RetireStreamDecoder(v->stream);
                v->stream = NULL;
            }
            v->src = v->cue;
            if (v->cue >= 0 && v->cue < gModAudioCueCount && gModAudioCues[v->cue].state == CUE_LOADED) {
                v->stream = ModAudioInt_StreamDecoderOpenForVoice(&gModAudioCues[v->cue]);
            }
        }
    }
    if (MusManager_IsActive() && gMusManagerRequests.song == (u16)ModAudioInt_CueId(slot)) {
        MusManager_RestoreSong();
    }
    if (gModAudioMusicOwn == slot) {
        gModAudioMusicOwn = -1;
    }
    if (wasVanilla && gModAudioVanillaCueCount > 0) {
        gModAudioVanillaCueCount--;
    }
    if (gModAudioPendingRetiredCount > 0 || gModAudioSyncBlock.retiredCount > 0) {
        ModAudio_FlushQueueLocked();
    }
    free(cue->pcm16);
    free(cue->enc);
    free(cue->encModId);
    free(cue->file);
    free(cue->error);
    free(cue->speedCue);
    cue->pcm16 = NULL;
    cue->pcmChannels = 0;
    cue->enc = NULL;
    cue->encModId = NULL;
    cue->encLazy = FALSE;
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
    cue->disabled = FALSE;
}

static void ClearSample(int slot)
{
    bool32 lockAudio = Platform_AudioThreadActive();
    if (lockAudio) {
        Platform_LockAudio();
        ModAudio_FlushQueueLocked();
    }
    ModAudioInt_ClearSampleLocked(slot);
    if (lockAudio) {
        ModAudio_FlushQueueLocked();
        Platform_UnlockAudio();
    }
}

int ModAudio_ReserveCue(const char *name, int modIdx, const char *where)
{
    int slot;
    ModAudioInt_EnsureReady();
    if (name == NULL || name[0] == '\0') {
        return MOD_AUDIO_NO_CUE;
    }
    slot = ModAudioInt_FindSlot(name);
    if (slot >= 0) {
        return ModAudioInt_CueId(slot);
    }
    if (!NameIsUsable(name)) {
        return MOD_AUDIO_NO_CUE;
    }
    slot = NewSlot(name);
    if (slot < 0) {
        return MOD_AUDIO_NO_CUE;
    }
    gModAudioCues[slot].reservedBy = (s16)modIdx;
    gModAudioCues[slot].where = (where != NULL) ? ModAudioInt_CopyString(where) : NULL;
    if (modIdx < 0 && gModAudioVanillaCueCount == 0 && gModAudioCueCount == slot + 1) {
        gModAudioCues[slot].bootReserved = TRUE;
        gModAudioBootReservedEnd = gModAudioCueCount;
    }
    return ModAudioInt_CueId(slot);
}

void ModAudio_ReportReserved(int modIdx, const char *modId)
{
    ModAudioInt_EnsureReady();
    for (int i = 0; i < gModAudioCueCount; i++) {
        Cue *cue = &gModAudioCues[i];
        if (cue->state == CUE_RESERVED && cue->reservedBy == modIdx && cue->where != NULL && !cue->reported) {
            cue->reported = TRUE;
            fprintf(stderr, "[audio] mod '%s': %s names the sound cue '%s', which no content folder adds; it is silent\n",
                    (modId != NULL) ? modId : "?", cue->where, cue->name);
        }
    }
}

/* The cue a folder adds under `name`: a new slot, its own earlier one (cleared), or a reserved name. */
static int TakeSlot(int modIdx, const char *modId, const char *name, char *err, size_t errSize)
{
    int slot = ModAudioInt_FindSlot(name);
    if (slot >= 0 && gModAudioCues[slot].state != CUE_RESERVED && gModAudioCues[slot].ownerMod < 0 && modIdx >= 0) {
        snprintf(err, errSize, "%s: cue '%s': that is a cue of the game (sa3.audio.replace or overwrite changes it)", modId,
                 name);
        return -1;
    }
    if (slot >= 0 && gModAudioCues[slot].state != CUE_RESERVED && gModAudioCues[slot].ownerMod != modIdx) {
        snprintf(err, errSize, "%s: cue '%s': another folder has added that cue", modId, name);
        return -1;
    }
    if (slot < 0 && !NameIsUsable(name)) {
        snprintf(err, errSize,
                 "%s: cue '%s': not a usable name (1 to 95 printable characters, no spaces, not starting with a digit)",
                 modId, name);
        return -1;
    }
    if (slot < 0) {
        slot = NewSlot(name);
        if (slot < 0) {
            snprintf(err, errSize, "%s: cue '%s': no cue number is left", modId, name);
            return -1;
        }
    } else {
        ClearSample(slot); /* adding again replaces the file */
    }
    return slot;
}

static bool32 RelPathIsSafe(const char *rel)
{
    const char *p;
    if (rel == NULL || rel[0] == '\0' || rel[0] == '/' || rel[0] == '\\') {
        return FALSE;
    }
    for (p = rel; *p != '\0'; p++) {
        if (p[0] == '.' && p[1] == '.' && (p == rel || p[-1] == '/' || p[-1] == '\\')
            && (p[2] == '\0' || p[2] == '/' || p[2] == '\\')) {
            return FALSE;
        }
    }
    return TRUE;
}

/* Resolve the reloadable folder/mod id for ModLoader_ReadModFile(sourceId, file, &size), or FALSE
 * when the stream was supplied from an in-memory buffer with no backing file on disk. */
static bool32 ResolveLazyStreamSource(int modIdx, const char *modId, const char *file, char *outSourceId, size_t outCap)
{
    char fullPath[1536];
    if (!RelPathIsSafe(file) || modId == NULL || modId[0] == '\0' || outSourceId == NULL || outCap == 0) {
        return FALSE;
    }
    if (modIdx < 0) {
        char vanillaDir[1024];
        if (strcmp(modId, "vanilla") != 0) {
            return FALSE; /* synthetic in-memory test cue (e.g. AUDIOTHREAD) */
        }
        Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
        if (vanillaDir[0] == '\0') {
            return FALSE;
        }
        snprintf(fullPath, sizeof(fullPath), "%s/%s", vanillaDir, file);
        if (!Platform_FileExists(fullPath)) {
            return FALSE;
        }
        snprintf(outSourceId, outCap, "%s", "vanilla");
        return TRUE;
    }
    /* Mod cue: mirror mod_lua_audio.c ReadCueFile() order (current mod, earlier enabled mods, vanilla). */
    {
        int count = ModLoader_GetModCount();
        int myIdx = -1;
        for (int i = 0; i < count; i++) {
            const ModInfo *m = ModLoader_GetMod(i);
            if (m != NULL && strcmp(m->id, modId) == 0) {
                myIdx = i;
                break;
            }
        }
        if (myIdx < 0) {
            return FALSE;
        }
        for (int i = myIdx; i >= 0; i--) {
            const ModInfo *m = ModLoader_GetMod(i);
            if (m == NULL || (i != myIdx && !m->enabled) || m->dirPath[0] == '\0') {
                continue;
            }
            snprintf(fullPath, sizeof(fullPath), "%s/%s", m->dirPath, file);
            if (Platform_FileExists(fullPath)) {
                if (m->isZip && (m->archivePath[0] == '\0' || !Platform_FileExists(m->archivePath))) {
                    return FALSE;
                }
                snprintf(outSourceId, outCap, "%s", m->id);
                return TRUE;
            }
        }
        {
            char vanillaDir[1024];
            Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
            if (vanillaDir[0] != '\0') {
                snprintf(fullPath, sizeof(fullPath), "%s/%s", vanillaDir, file);
                if (Platform_FileExists(fullPath)) {
                    snprintf(outSourceId, outCap, "%s", "vanilla");
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

int ModAudio_RegisterData(int modIdx, const char *modId, const char *name, u8 *data, size_t size, const char *file, const ModAudioCueDef *def,
                          char *err, size_t errSize)
{
    static const s8 kDefaultPlayerOfBus[MOD_AUDIO_BUS_COUNT] = { 0, 2, 3, 0 }; /* music: bgm, sfx: se2, voice: se3, jingle: bgm */
    char reason[256] = "";
    AudioDecoded16 decoded;
    size_t used, budget;
    Cue *cue;
    int slot;
    bool32 loaded;
    ModAudioInt_EnsureReady();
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
    if (modIdx < 0) {
        budget = (size_t)-1; /* vanilla has no per-mod cap */
    } else {
        used = ModAudio_SampleBytes(modIdx);
        budget = (used < MOD_AUDIO_SAMPLE_CAP_BYTES) ? MOD_AUDIO_SAMPLE_CAP_BYTES - used : 0;
    }
    cue = &gModAudioCues[slot];
    memset(&decoded, 0, sizeof(decoded));
    if (def->stream || (modIdx < 0 && ModAudioInt_HasSuffix(file, ".ogg"))) {
        /* Stream cues (unloaded to lazy disk/archive reload below) and vanilla looping SFX .ogg cues
         * (kept compact in RAM as compressed Vorbis, zero disk I/O at trigger time). */
        loaded = ModAudioInt_LoadStream(cue, data, size, file, budget, reason, sizeof(reason));
        if (!loaded) {
            free(data);
        }
    } else {
        loaded = ModAudioInt_DecodeDataToPcm16(data, size, file, budget, &decoded, reason, sizeof(reason));
        free(data);
        if (loaded) {
            cue->pcm16 = decoded.pcm16;
            cue->frames = decoded.frames;
            cue->rate = decoded.rate;
            cue->channels = (u8)decoded.channels;
            cue->pcmChannels = (u8)decoded.pcmChannels;
        }
    }
    cue->kind = def->stream ? MOD_AUDIO_KIND_STREAM : MOD_AUDIO_KIND_SAMPLE;
    cue->bus = (u8)((def->bus >= 0 && def->bus < MOD_AUDIO_BUS_COUNT) ? def->bus : MOD_AUDIO_BUS_SFX);
    cue->player = (s8)((def->player >= 0 && def->player < NUM_MUSIC_PLAYERS) ? def->player : kDefaultPlayerOfBus[cue->bus]);
    cue->ownerMod = (s16)modIdx;
    if (modIdx < 0) {
        gModAudioVanillaCueCount++;
    }
    cue->volume = ModAudioInt_Clamp(def->volume, 0.0f, 4.0f);
    cue->pitchVariance = ModAudioInt_Clamp(def->pitchVariance, 0.0f, 1.0f);
    cue->maxInstances = (u16)((def->maxInstances < 1) ? 1 : (def->maxInstances > MOD_AUDIO_VOICE_CEILING) ? MOD_AUDIO_VOICE_CEILING
                                                                                                         : def->maxInstances);
    cue->priority = (u8)((def->priority < 0) ? 0 : (def->priority > 255) ? 255 : def->priority);
    cue->file = ModAudioInt_CopyString(file);
    cue->loops = (def->loop == MOD_AUDIO_LOOP_DEFAULT) ? def->stream : (def->loop != MOD_AUDIO_LOOP_OFF);
    cue->speedUp = (u8)((def->speedUp < 0) ? (def->stream ? MOD_AUDIO_SPEED_TEMPO : MOD_AUDIO_SPEED_NONE) : def->speedUp);
    cue->speedCue = (cue->speedUp == MOD_AUDIO_SPEED_CUE && def->speedCue != NULL) ? ModAudioInt_CopyString(def->speedCue) : NULL;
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
            free(cue->pcm16);
            free(cue->enc);
            free(cue->encModId);
            cue->pcm16 = NULL;
            cue->pcmChannels = 0;
            cue->enc = NULL;
            cue->encModId = NULL;
            cue->encLazy = FALSE;
            cue->encSize = 0;
            cue->encKind = ENC_NONE;
            cue->frames = cue->rate = 0;
            cue->channels = 0;
        } else {
            cue->loopStart = (u32)from;
            cue->loopEnd = (u32)to;
        }
    }
    if (!loaded) {
        snprintf(err, errSize, "%s: cue '%s': %s: %s", modId, name, file, reason);
        cue->state = CUE_FAILED;
        cue->error = ModAudioInt_CopyString(reason);
        fprintf(stderr, "[audio] %s; the cue is silent\n", err);
        return 0;
    }
    if (def->stream && cue->enc != NULL) {
        char lazySource[128];
        if (ResolveLazyStreamSource(modIdx, modId, file, lazySource, sizeof(lazySource))) {
            char *copy = ModAudioInt_CopyString(lazySource);
            if (copy != NULL) {
                free(cue->enc);
                cue->enc = NULL;
                cue->encModId = copy;
                cue->encLazy = TRUE;
            }
        }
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
    const char *shown = (file != NULL) ? file : "";
    bool32 known = ModAudioInt_HasSuffix(shown, ".wav") || ModAudioInt_HasSuffix(shown, ".aif")
                   || ModAudioInt_HasSuffix(shown, ".aiff") || ModAudioInt_HasSuffix(shown, ".ogg");
    size_t size = 0;
    u8 *data = (known && path != NULL) ? ModUtil_ReadFile(path, &size) : NULL;
    return ModAudio_RegisterData(modIdx, modId, name, data, size, file, def, err, errSize);
}

bool32 ModAudio_Unregister(int modIdx, int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0 || gModAudioCues[slot].state == CUE_RESERVED || gModAudioCues[slot].ownerMod != modIdx || modIdx < 0) {
        return FALSE;
    }
    ClearSample(slot);
    return TRUE;
}

/* ---------- player sound events (R8) ---------- */

static const char *const kPlayerSoundEventNames[MOD_SND_COUNT] = {
#define MOD_PLAYER_SOUND_NAME(e, name) name,
    MOD_PLAYER_SOUND_EVENTS(MOD_PLAYER_SOUND_NAME)
#undef MOD_PLAYER_SOUND_NAME
};

/* The moves' own events (MOD_SND_COUNT and up), with the moves that named each (LIMITS_PLAN.md Kind A:
 * a growable list and a name index, frozen when the game starts). */
typedef struct {
    char name[MOD_SND_NAME_LEN];
    char (*moves)[64]; /* the moves that named it, in order */
    u32 moveCount, moveCap;
} AddedSoundEvent;

static GrowList sAddedEvents; /* AddedSoundEvent */
static NameIndex sEventIndex; /* every event's name: the engine's and the moves' */
static bool8 sEventsReady;

static const char *EventNameOf(void *ud, u32 i)
{
    (void)ud;
    return ModAudio_PlayerEventName((int)i);
}

static void FreezePlayerEvents(void) { GrowList_Freeze(&sAddedEvents); }
static void UnfreezePlayerEvents(void) { sAddedEvents.frozen = FALSE; }

static void EnsurePlayerEvents(void)
{
    if (sEventsReady) {
        return;
    }
    sEventsReady = TRUE;
    GrowList_Init(&sAddedEvents, sizeof(AddedSoundEvent), GROW_LIST_CEILING - MOD_SND_COUNT, "player sound events");
    NameIndex_Init(&sEventIndex);
    for (int i = 0; i < MOD_SND_COUNT; i++) {
        NameIndex_Put(&sEventIndex, kPlayerSoundEventNames[i], (u32)i, EventNameOf, NULL);
    }
    ModLimits_RegisterFreeze(FreezePlayerEvents, UnfreezePlayerEvents);
}

static AddedSoundEvent *AddedEvent(int event)
{
    return (AddedSoundEvent *)GrowList_At(&sAddedEvents, (u32)(event - MOD_SND_COUNT));
}

int ModAudio_PlayerEventCount(void) { return MOD_SND_COUNT + (int)sAddedEvents.count; }

const char *ModAudio_PlayerEventName(int event)
{
    if (event >= 0 && event < MOD_SND_COUNT) {
        return kPlayerSoundEventNames[event];
    }
    if (event >= MOD_SND_COUNT && event < ModAudio_PlayerEventCount()) {
        return AddedEvent(event)->name;
    }
    return NULL;
}

int ModAudio_FindPlayerEvent(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    EnsurePlayerEvents();
    return (int)NameIndex_Get(&sEventIndex, name, EventNameOf, NULL);
}

int ModAudio_AddPlayerEvent(const char *name, const char *moveId, char *err, size_t errSize)
{
    size_t len = (name != NULL) ? strlen(name) : 0;
    int ev;
    AddedSoundEvent *a;
    EnsurePlayerEvents();
    if (len == 0 || len >= MOD_SND_NAME_LEN) {
        snprintf(err, errSize, "a sound event's name is 1 to %d characters", MOD_SND_NAME_LEN - 1);
        return -1;
    }
    for (size_t i = 0; i < len; i++) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) {
            snprintf(err, errSize, "'%s': a sound event's name is made of lower-case letters, digits, '_' and '.'", name);
            return -1;
        }
    }
    if (strcmp(name, "enter") == 0 || strcmp(name, "exit") == 0 || strcmp(name, "loop") == 0) {
        snprintf(err, errSize, "'%s' is one of a move's own sounds (enter, exit, loop), not an event a character fills", name);
        return -1;
    }
    ev = ModAudio_FindPlayerEvent(name);
    if (ev >= 0 && ev < MOD_SND_COUNT) {
        snprintf(err, errSize, "'%s' is one of the engine's sound events: every character names it already", name);
        return -1;
    }
    if (ev < 0) {
        char why[160];
        a = (AddedSoundEvent *)GrowList_Add(&sAddedEvents, why, sizeof(why));
        if (a == NULL) {
            snprintf(err, errSize, "'%s': %s", name, why);
            return -1;
        }
        snprintf(a->name, MOD_SND_NAME_LEN, "%s", name);
        ev = MOD_SND_COUNT + (int)sAddedEvents.count - 1;
        NameIndex_Put(&sEventIndex, a->name, (u32)ev, EventNameOf, NULL);
    }
    a = AddedEvent(ev);
    if (moveId != NULL && !ModAudio_PlayerEventOfMove(ev, moveId)) {
        if (a->moveCount == a->moveCap) {
            u32 cap = a->moveCap ? a->moveCap * 2 : 2;
            char(*moves)[64] = realloc(a->moves, sizeof(*moves) * cap);
            if (moves == NULL) {
                snprintf(err, errSize, "'%s': out of memory", name);
                return -1;
            }
            a->moves = moves;
            a->moveCap = cap;
        }
        snprintf(a->moves[a->moveCount++], sizeof(a->moves[0]), "%s", moveId);
    }
    return ev;
}

bool32 ModAudio_PlayerEventOfMove(int event, const char *moveId)
{
    const AddedSoundEvent *a;
    if (moveId == NULL || event < MOD_SND_COUNT || event >= ModAudio_PlayerEventCount()) {
        return FALSE;
    }
    a = AddedEvent(event);
    for (u32 i = 0; i < a->moveCount; i++) {
        if (strcmp(a->moves[i], moveId) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

const char *ModAudio_PlayerEventMove(int event)
{
    if (event < MOD_SND_COUNT || event >= ModAudio_PlayerEventCount() || AddedEvent(event)->moveCount == 0) {
        return NULL;
    }
    return AddedEvent(event)->moves[0];
}

void ModAudio_ResetPlayerEvents(void)
{
    EnsurePlayerEvents();
    for (u32 i = 0; i < sAddedEvents.count; i++) {
        free(GROW_LIST_AT(&sAddedEvents, AddedSoundEvent, i)->moves);
    }
    GrowList_Clear(&sAddedEvents);
    NameIndex_Clear(&sEventIndex);
    for (int i = 0; i < MOD_SND_COUNT; i++) {
        NameIndex_Put(&sEventIndex, kPlayerSoundEventNames[i], (u32)i, EventNameOf, NULL);
    }
}

/* ---------- one level's sound entries (ModSoundTable) ---------- */

void ModSoundTable_Clear(ModSoundTable *t)
{
    if (t != NULL) {
        memset(t, 0, sizeof(*t));
    }
}

void ModSoundTable_Free(ModSoundTable *t)
{
    if (t != NULL) {
        free(t->cue);
        free(t->anim);
        memset(t, 0, sizeof(*t));
    }
}

/* Room for events 0 .. n-1 (the new ones absent). */
static bool32 TableGrow(ModSoundTable *t, u32 n)
{
    s32 *cue;
    if (n <= t->cueCount) {
        return TRUE;
    }
    cue = (s32 *)realloc(t->cue, sizeof(s32) * n);
    if (cue == NULL) {
        return FALSE;
    }
    for (u32 i = t->cueCount; i < n; i++) {
        cue[i] = MOD_SOUND_ABSENT;
    }
    t->cue = cue;
    t->cueCount = n;
    return TRUE;
}

bool32 ModSoundTable_Copy(ModSoundTable *dst, const ModSoundTable *src)
{
    if (dst == NULL || dst == src) {
        return TRUE;
    }
    ModSoundTable_Free(dst);
    if (src == NULL) {
        return TRUE;
    }
    if (src->cueCount > 0) {
        dst->cue = (s32 *)malloc(sizeof(s32) * src->cueCount);
        if (dst->cue == NULL) {
            return FALSE;
        }
        memcpy(dst->cue, src->cue, sizeof(s32) * src->cueCount);
        dst->cueCount = src->cueCount;
    }
    if (src->animCount > 0) {
        dst->anim = (ModSoundAnim *)malloc(sizeof(ModSoundAnim) * src->animCount);
        if (dst->anim == NULL) {
            ModSoundTable_Free(dst);
            return FALSE;
        }
        memcpy(dst->anim, src->anim, sizeof(ModSoundAnim) * src->animCount);
        dst->animCount = dst->animCap = src->animCount;
    }
    return TRUE;
}

bool32 ModSoundTable_Equal(const ModSoundTable *a, const ModSoundTable *b)
{
    u32 maxCues;
    if (a == b) {
        return TRUE;
    }
    if (a == NULL || b == NULL) {
        return FALSE;
    }
    maxCues = (a->cueCount > b->cueCount) ? a->cueCount : b->cueCount;
    for (u32 e = 0; e < maxCues; e++) {
        if ((int)e == MOD_SND_ANIM_STEP) {
            continue;
        }
        if (ModSoundTable_Get(a, (int)e, 0) != ModSoundTable_Get(b, (int)e, 0)) {
            return FALSE;
        }
    }
    if (a->animCount != b->animCount) {
        return FALSE;
    }
    for (u32 i = 0; i < a->animCount; i++) {
        if (ModSoundTable_Get(b, MOD_SND_ANIM_STEP, a->anim[i].from) != a->anim[i].to) {
            return FALSE;
        }
    }
    return TRUE;
}

s32 ModSoundTable_Get(const ModSoundTable *t, int event, u16 animCue)
{
    if (t == NULL || event < 0) {
        return MOD_SOUND_ABSENT;
    }
    if (event == MOD_SND_ANIM_STEP) {
        for (u32 i = 0; i < t->animCount; i++) {
            if (t->anim[i].from == animCue) {
                return t->anim[i].to;
            }
        }
        return MOD_SOUND_ABSENT;
    }
    return ((u32)event < t->cueCount) ? t->cue[event] : MOD_SOUND_ABSENT;
}

bool32 ModSoundTable_Set(ModSoundTable *t, int event, s32 cue)
{
    if (t == NULL || event < 0 || event == MOD_SND_ANIM_STEP || event >= ModAudio_PlayerEventCount()) {
        return FALSE;
    }
    if (!TableGrow(t, (u32)event + 1)) {
        return FALSE;
    }
    t->cue[event] = cue;
    return TRUE;
}

bool32 ModSoundTable_SetAnim(ModSoundTable *t, u16 animCue, s32 cue)
{
    for (u32 i = 0; i < t->animCount; i++) {
        if (t->anim[i].from == animCue) {
            t->anim[i].to = cue;
            return TRUE;
        }
    }
    if (t->animCount >= GROW_LIST_CEILING) {
        return FALSE;
    }
    if (t->animCount == t->animCap) {
        u32 cap = t->animCap ? t->animCap * 2 : 4;
        ModSoundAnim *anim = (ModSoundAnim *)realloc(t->anim, sizeof(ModSoundAnim) * cap);
        if (anim == NULL) {
            return FALSE;
        }
        t->anim = anim;
        t->animCap = cap;
    }
    t->anim[t->animCount].from = animCue;
    t->anim[t->animCount].to = cue;
    t->animCount++;
    return TRUE;
}

bool32 ModSoundTable_Merge(ModSoundTable *dst, const ModSoundTable *src)
{
    bool32 ok = TRUE;
    for (u32 i = 0; i < src->cueCount; i++) {
        if (src->cue[i] != MOD_SOUND_ABSENT && !ModSoundTable_Set(dst, (int)i, src->cue[i])) {
            ok = FALSE;
        }
    }
    for (u32 i = 0; i < src->animCount; i++) {
        if (src->anim[i].to != MOD_SOUND_ABSENT && !ModSoundTable_SetAnim(dst, src->anim[i].from, src->anim[i].to)) {
            ok = FALSE;
        }
    }
    return ok;
}

void ModSoundTable_Fit(ModSoundTable *t)
{
    /* `cue` already holds exactly the events up to the highest one set (an event past it is absent):
     * what exists, and no more. The anim_step list is trimmed to its entries. */
    if (t == NULL) {
        return;
    }
    if (t->animCount == 0) {
        free(t->anim);
        t->anim = NULL;
        t->animCap = 0;
    } else if (t->animCap > t->animCount) {
        ModSoundAnim *anim = (ModSoundAnim *)realloc(t->anim, sizeof(ModSoundAnim) * t->animCount);
        if (anim != NULL) {
            t->anim = anim;
            t->animCap = t->animCount;
        }
    }
}
