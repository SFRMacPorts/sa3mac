#include <stdlib.h>
#include <string.h>
#include "mod_audio_internal.h"

/* ---------- the music (mod_audio.h, "stream cues and the music") ---------- */

bool32 ModAudio_SongIsOn(int player, int number)
{
    int slot, target;
    ModAudioInt_EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return FALSE;
    }
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0) {
        return FALSE;
    }
    target = ModAudioInt_TargetOf(slot);
    return ModAudioInt_CueOfPlayer(player) == target;
}

int ModAudio_MusicCurrent(void)
{
    ModAudioInt_EnsureReady();
    return ModAudioInt_CueId(ModAudioInt_CueOfPlayer(0));
}

bool32 ModAudio_MusicPaused(void)
{
    ModAudioInt_EnsureReady();
    return ModAudioInt_CueOfPlayer(0) >= 0 && gModAudioPlayers[0].paused;
}

/* The voice on the music player (player 0), or NULL. */
static Voice *MusicVoice(void)
{
    if (ModAudioInt_CueOfPlayer(0) < 0) {
        return NULL;
    }
    return ModAudioInt_VoiceOfHandle(gModAudioPlayers[0].voice);
}

/* Puts cue slot on player 0. restart FALSE: left alone when it is already sounding there. */
static bool32 MusicStart(int slot, bool32 restart)
{
    u16 n = (u16)ModAudioInt_CueId(slot);
    ModAudioRouted routed;
    if (!restart && ModAudioInt_CueOfPlayer(0) == slot && ModAudioInt_PlayerSounding(0)) {
        return TRUE;
    }
    ModAudio_RouteOn(&n, 0, 0.0f, &routed);
    return ModAudioInt_CueOfPlayer(0) >= 0 && ModAudioInt_PlayerSounding(0);
}

static int RomIndexOfSlot(int slot)
{
    const char *name;
    if (slot < 0 || slot >= gModAudioCueCount) {
        return -1;
    }
    name = gModAudioCues[slot].name;
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (!gModAudioRomNames[i].alias && strcmp(name, gModAudioRomNames[i].name) == 0) {
            return gModAudioRomNames[i].number;
        }
    }
    return -1;
}

/* The music player stops for good: its song counts as ended, not as paused. */
static void MusicHalt(float fade)
{
    if (ModAudioInt_CueOfPlayer(0) < 0) {
        return;
    }
    ModAudioInt_StopHosted(0, fade);
}

bool32 ModAudio_MusicPlay(int number, bool32 restart, float fadeIn)
{
    int slot;
    bool32 was;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0 || !ModAudioInt_CueExists(slot)) {
        return FALSE;
    }
    was = (ModAudioInt_CueOfPlayer(0) == slot) && ModAudioInt_PlayerSounding(0);
    gModAudioMusicPaused = FALSE;
    gModAudioMusicDepth = 0; /* what was pushed is given up: this is the music now */
    gModAudioMusicOwn = (gModAudioCues[slot].ownerMod < 0) ? -1 : slot;
    if (MusManager_IsActive()) {
        int romIdx = (gModAudioCues[slot].ownerMod < 0) ? RomIndexOfSlot(slot) : -1;
        MusManager_SetSong((u16)(romIdx >= 0 ? romIdx : ModAudioInt_CueId(slot))); /* the stage comes back to it after a jingle */
        MusManager_SetHeld(FALSE);
    }
    if (!MusicStart(slot, restart)) {
        return FALSE;
    }
    if (fadeIn > 0.0f && (restart || !was)) {
        ModAudio_PlayerImmInit(0);
        ModAudio_PlayerFade(0, fadeIn, TRUE);
    }
    return TRUE;
}

void ModAudio_MusicStop(float fade)
{
    ModAudioInt_EnsureReady();
    gModAudioMusicDepth = 0;
    gModAudioMusicPaused = FALSE;
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* the stage does not start its song again until Play */
    }
    MusicHalt(fade);
}

void ModAudio_MusicPause(void)
{
    ModAudioInt_EnsureReady();
    if (ModAudioInt_CueOfPlayer(0) < 0 || ModAudio_MusicPaused()) {
        return;
    }
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* or the stage would continue it at once */
    }
    ModAudio_PlayerPause(0);
    gModAudioMusicPaused = TRUE;
}

void ModAudio_MusicResume(void)
{
    ModAudioInt_EnsureReady();
    if (!gModAudioMusicPaused) {
        return;
    }
    gModAudioMusicPaused = FALSE;
    if (ModAudioInt_CueOfPlayer(0) >= 0) {
        ModAudio_PlayerContinue(0);
    }
    if (gModAudioMusicDepth == 0) {
        MusManager_SetHeld(FALSE);
    }
}

float ModAudio_MusicPosition(void)
{
    const Voice *v;
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_CueOfPlayer(0);
    if (slot < 0) {
        return 0.0f;
    }
    v = MusicVoice();
    if (v == NULL || gModAudioCues[slot].rate == 0) {
        return 0.0f;
    }
    if (v->src != slot && v->src >= 0 && v->src < gModAudioCueCount && gModAudioCues[v->src].frames > 0) {
        /* reading its speed_up cue: the same relative place in its own file */
        return (float)(v->pos / (double)gModAudioCues[v->src].frames * (double)gModAudioCues[slot].frames
                       / (double)gModAudioCues[slot].rate);
    }
    return (float)(v->pos / (double)gModAudioCues[slot].rate);
}

bool32 ModAudio_SetMusicPosition(float seconds)
{
    int slot;
    Voice *v;
    const Cue *own;
    double frame;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_CueOfPlayer(0);
    if (slot < 0) {
        return FALSE;
    }
    seconds = ModAudioInt_Clamp(seconds, 0.0f, MOD_AUDIO_SEEK_MAX_SECONDS);
    v = MusicVoice();
    own = &gModAudioCues[slot];
    if (v == NULL || own->frames == 0) {
        return FALSE;
    }
    frame = (double)seconds * (double)own->rate;
    if (frame > (double)(own->frames - 1)) {
        frame = (double)(own->frames - 1);
    }
    if (v->src != slot && v->src >= 0 && v->src < gModAudioCueCount) {
        frame = frame / (double)own->frames * (double)gModAudioCues[v->src].frames;
    }
    v->pos = frame;
    return TRUE;
}

bool32 ModAudio_MusicPush(int number)
{
    MusicSaved *saved;
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (gModAudioMusicDepth >= MOD_AUDIO_MUSIC_STACK || slot < 0 || !ModAudioInt_CueExists(slot)) {
        return FALSE;
    }
    saved = &gModAudioMusicStack[gModAudioMusicDepth];
    saved->cue = ModAudioInt_CueOfPlayer(0);
    saved->position = ModAudio_MusicPosition();
    saved->paused = ModAudio_MusicPaused();
    saved->own = gModAudioMusicOwn;
    if (MusManager_IsActive()) {
        MusManager_SetHeld(TRUE); /* the stage leaves the player alone until Pop */
    }
    gModAudioMusicPaused = FALSE;
    if (gModAudioCues[slot].ownerMod >= 0) {
        gModAudioMusicOwn = slot;
    }
    if (!MusicStart(slot, TRUE)) {
        gModAudioMusicOwn = saved->own;
        if (gModAudioMusicDepth == 0) {
            MusManager_SetHeld(FALSE);
        }
        return FALSE;
    }
    saved->pushed = ModAudioInt_CueOfPlayer(0);
    gModAudioMusicDepth++;
    return TRUE;
}

/* What was the music before the newest push comes back, where it was. */
static void MusicRestore(void)
{
    MusicSaved saved = gModAudioMusicStack[--gModAudioMusicDepth];
    gModAudioMusicPaused = FALSE;
    gModAudioMusicOwn = saved.own;
    if (saved.cue < 0 || saved.cue >= gModAudioCueCount || !ModAudioInt_CuePlayable(saved.cue)) {
        MusicHalt(0.0f);
    } else {
        int own = gModAudioMusicOwn;
        if (gModAudioCues[saved.cue].ownerMod >= 0) {
            gModAudioMusicOwn = saved.cue;
        }
        if (MusicStart(saved.cue, TRUE)) {
            ModAudio_SetMusicPosition(saved.position);
            if (saved.paused) {
                ModAudio_PlayerPause(0);
                gModAudioMusicPaused = TRUE;
            }
        }
        gModAudioMusicOwn = own;
    }
    if (gModAudioMusicDepth == 0 && !gModAudioMusicPaused) {
        MusManager_SetHeld(FALSE);
    }
}

bool32 ModAudio_MusicPop(void)
{
    ModAudioInt_EnsureReady();
    if (gModAudioMusicDepth == 0) {
        return FALSE;
    }
    MusicRestore();
    return TRUE;
}

int ModAudio_MusicDepth(void) { return gModAudioMusicDepth; }

float ModAudio_MusicTempo(void) { return gModAudioMusicTempo; }

void ModAudio_SetMusicTempo(float factor)
{
    ModAudioInt_EnsureReady();
    gModAudioMusicTempo = ModAudioInt_Clamp(factor, 0.25f, 4.0f);
}

float ModAudio_MusicSpeed(void) { return (float)gModAudioPlayers[0].rawTempo / 256.0f * gModAudioMusicTempo; }

float ModAudio_MusicVolume(void) { return gModAudioMusicVolume; }

void ModAudio_SetMusicVolume(float factor) { gModAudioMusicVolume = ModAudioInt_Clamp(factor, 0.0f, 4.0f); }

/* Once a frame, after hosted voices have been validated. */
void ModAudioInt_MusicFrame(void)
{
    int slot = ModAudioInt_CueOfPlayer(0);
    if (gModAudioMusicPaused && (slot < 0 || !gModAudioPlayers[0].paused)) {
        gModAudioMusicPaused = FALSE;
        if (gModAudioMusicDepth == 0) {
            MusManager_SetHeld(FALSE);
        }
    }
    if (gModAudioMusicDepth > 0) {
        int pushed = gModAudioMusicStack[gModAudioMusicDepth - 1].pushed;
        if (slot < 0) {
            if (gModAudioHeard[0] >= 0 && gModAudioHeard[0] < gModAudioCueCount) {
                ModAudioInt_QueueEvent(MOD_AUDIO_EV_STOP, gModAudioHeard[0], MOD_AUDIO_REASON_END, -1);
                gModAudioHeard[0] = -1;
            }
            MusicRestore();
        } else if (slot != pushed) {
            gModAudioMusicDepth = 0;
            if (!gModAudioMusicPaused) {
                MusManager_SetHeld(FALSE);
            }
        }
    }
}

/* ---------- the four native players (0 bgm, 1 se1, 2 se2, 3 se3) ---------- */

bool32 ModAudio_GetPlayer(int player, ModAudioPlayerState *out)
{
    const NativePlayer *pl;
    int slot;
    ModAudioInt_EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || out == NULL) {
        return FALSE;
    }
    pl = &gModAudioPlayers[player];
    slot = ModAudioInt_CueOfPlayer(player);
    memset(out, 0, sizeof(*out));
    out->cue = ModAudioInt_CueId(slot);
    out->paused = (slot >= 0) && pl->paused;
    out->playing = (slot >= 0) && !pl->paused;
    out->tempo = (float)pl->rawTempo / 256.0f;
    out->bpm = (slot >= 0) ? 120 : 0;
    out->volume = pl->volume * pl->fade;
    out->pan = pl->pan;
    out->pitch = pl->pitchSemis;
    out->tracks = (slot >= 0) ? 1 : 0;
    out->priority = (slot >= 0) ? gModAudioCues[slot].priority : 0;
    return TRUE;
}

void ModAudio_PlayerPause(int player)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && gModAudioPlayers[player].slot >= 0) {
        gModAudioPlayers[player].paused = TRUE;
    }
}

void ModAudio_PlayerContinue(int player)
{
    NativePlayer *pl;
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && gModAudioPlayers[player].slot >= 0) {
        pl = &gModAudioPlayers[player];
        if (pl->fadeOutPause || pl->fadeStep < 0.0f) {
            pl->fadeStep = 0.0f;
            pl->fade = 1.0f;
        }
        pl->paused = FALSE;
        pl->fadeOutStop = FALSE;
        pl->fadeOutPause = FALSE;
    }
}

void ModAudio_PlayerStop(int player)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && gModAudioPlayers[player].slot >= 0) {
        ModAudioInt_NotePlayerStopped(player);
        ModAudioInt_EndHostedVoices(player);
        ModAudioInt_ClearPlayerSlot(player);
    }
}

void ModAudio_PlayerAllStop(void)
{
    ModAudioInt_EnsureReady();
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        ModAudio_PlayerStop(p);
    }
}

void ModAudio_PlayerAllContinue(void)
{
    ModAudioInt_EnsureReady();
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        ModAudio_PlayerContinue(p);
    }
}

void ModAudio_PlayerFade(int player, float seconds, bool32 fadeIn)
{
    NativePlayer *pl;
    ModAudioInt_EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || gModAudioPlayers[player].slot < 0) {
        return;
    }
    pl = &gModAudioPlayers[player];
    if (fadeIn) {
        pl->paused = FALSE;
        pl->fadeOutStop = FALSE;
        pl->fadeOutPause = FALSE;
        pl->volume = 1.0f;
        if (seconds <= 0.0f) {
            pl->fade = 1.0f;
            pl->fadeStep = 0.0f;
        } else {
            pl->fade = 0.0f;
            pl->fadeStep = 1.0f / (seconds * 60.0f);
        }
    } else if (ModAudioInt_PlayerSounding(player)) {
        ModAudioInt_StopHosted(player, seconds);
    }
}

void ModAudio_PlayerFadeOutTemp(int player, float seconds)
{
    NativePlayer *pl;
    ModAudioInt_EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || !ModAudioInt_PlayerSounding(player)) {
        return;
    }
    pl = &gModAudioPlayers[player];
    if (seconds <= 0.0f) {
        pl->fade = 0.0f;
        pl->fadeStep = 0.0f;
        pl->paused = TRUE;
        pl->fadeOutPause = FALSE;
        return;
    }
    pl->fadeOutPause = TRUE;
    pl->fadeOutStop = FALSE;
    pl->fadeStep = -pl->fade / (seconds * 60.0f);
}

void ModAudio_PlayerImmInit(int player)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && gModAudioPlayers[player].slot >= 0) {
        /* Matches GBA m4aMPlayImmInit: commit track state without muting playback
         * (rings_manager.c calls m4aMPlayImmInit without m4aMPlayFadeIn). */
        gModAudioPlayers[player].fadeStep = 0.0f;
        gModAudioPlayers[player].paused = FALSE;
    }
}

void ModAudio_PlayerSetTempo(int player, float factor)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && factor == factor) {
        float clamped = ModAudioInt_Clamp(factor, 0.25f, 4.0f);
        gModAudioPlayers[player].rawTempo = (u16)(clamped * 256.0f + 0.5f);
    }
}

void ModAudio_PlayerSetTempoRaw(int player, u16 tempoQ8)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS) {
        u16 q8 = (tempoQ8 == 0) ? 1 : tempoQ8;
        gModAudioPlayers[player].rawTempo = q8;
    }
}

void ModAudio_PlayerSetVolume(int player, float volume)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && volume == volume) {
        gModAudioPlayers[player].volume = ModAudioInt_Clamp(volume, 0.0f, 1.0f);
    }
}

void ModAudio_PlayerSetPan(int player, float pan)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && pan == pan) {
        gModAudioPlayers[player].pan = ModAudioInt_Clamp(pan, -1.0f, 1.0f);
    }
}

void ModAudio_PlayerSetPitch(int player, float semitones)
{
    ModAudioInt_EnsureReady();
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && semitones == semitones) {
        gModAudioPlayers[player].pitchSemis = ModAudioInt_Clamp(semitones, -127.0f, 127.0f);
    }
}

bool32 ModAudio_PlayerPlay(int player, int number)
{
    u16 n = (u16)number;
    ModAudioRouted rt;
    ModAudioInt_EnsureReady();
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return FALSE;
    }
    return ModAudio_RouteOn(&n, player, 0.0f, &rt);
}

void ModAudio_PlayerSyncStatus(int player, bool32 *outHasTrack, bool32 *outPaused)
{
    bool32 hasTrack = FALSE;
    bool32 paused = TRUE;
    if (player >= 0 && player < NUM_MUSIC_PLAYERS && gModAudioPlayers[player].slot >= 0
        && ModAudioInt_VoiceOfHandle(gModAudioPlayers[player].voice) != NULL) {
        hasTrack = TRUE;
        paused = gModAudioPlayers[player].paused;
    }
    if (outHasTrack != NULL) {
        *outHasTrack = hasTrack;
    }
    if (outPaused != NULL) {
        *outPaused = paused;
    }
}

/* ---------- Stage music, boss music, and jingle cue routing (Step 4C) ---------- */

typedef struct {
    char *stageId;
    ModAudioStageCues cues;
} StageCueEntry;

static const char *const kStageJingleNames[MOD_STAGE_JINGLE_COUNT] = {
    "drowning",
    "invincibility",
    "one_up",
    "act_clear",
    "act_clear_gold",
    "boss_clear",
    "boss_clear_gold",
};

static const char *const kStageJingleDefaultCues[MOD_STAGE_JINGLE_COUNT] = {
    "mus.drowning",
    "mus.invincibility",
    "mus.1_up",
    "mus.stage_clear",
    "mus.stage_clear_gold",
    "mus.boss_clear",
    "mus.boss_clear_gold",
};

static StageCueEntry *sStageCues;
static int sStageCueCount;
static int sStageCueCap;
static char *sActiveStageId;
static ModAudioStageCues sActiveStageCues;
static bool8 sActiveStageCuesInit;

static void EnsureActiveStageCues(void)
{
    if (!sActiveStageCuesInit) {
        ModAudio_DefaultStageCues(&sActiveStageCues);
        sActiveStageCuesInit = TRUE;
    }
}

void ModAudio_DefaultStageCues(ModAudioStageCues *cues)
{
    if (cues == NULL) {
        return;
    }
    cues->music = MOD_AUDIO_NO_CUE;
    cues->bossMusic = MOD_AUDIO_NO_CUE;
    cues->bossPinchMusic = MOD_AUDIO_NO_CUE;
    for (int i = 0; i < MOD_STAGE_JINGLE_COUNT; i++) {
        cues->jingles[i] = MOD_AUDIO_NO_CUE;
    }
}

void ModAudioInt_ResetStageCues(void)
{
    for (int i = 0; i < sStageCueCount; i++) {
        free(sStageCues[i].stageId);
    }
    free(sStageCues);
    sStageCues = NULL;
    sStageCueCount = 0;
    sStageCueCap = 0;
    free(sActiveStageId);
    sActiveStageId = NULL;
    ModAudio_DefaultStageCues(&sActiveStageCues);
    sActiveStageCuesInit = TRUE;
}

static StageCueEntry *FindStageCueEntry(const char *stageId)
{
    if (stageId == NULL || stageId[0] == '\0') {
        return NULL;
    }
    for (int i = 0; i < sStageCueCount; i++) {
        if (sStageCues[i].stageId != NULL && strcmp(sStageCues[i].stageId, stageId) == 0) {
            return &sStageCues[i];
        }
    }
    return NULL;
}

static void MergeStageCues(ModAudioStageCues *dst, const ModAudioStageCues *src)
{
    if (src->music != MOD_AUDIO_NO_CUE) {
        dst->music = src->music;
    }
    if (src->bossMusic != MOD_AUDIO_NO_CUE) {
        dst->bossMusic = src->bossMusic;
    }
    if (src->bossPinchMusic != MOD_AUDIO_NO_CUE) {
        dst->bossPinchMusic = src->bossPinchMusic;
    }
    for (int i = 0; i < MOD_STAGE_JINGLE_COUNT; i++) {
        if (src->jingles[i] != MOD_AUDIO_NO_CUE) {
            dst->jingles[i] = src->jingles[i];
        }
    }
}

bool32 ModAudio_SetStageCues(const char *stageId, const ModAudioStageCues *cues)
{
    StageCueEntry *entry;
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    if (stageId == NULL || stageId[0] == '\0' || cues == NULL) {
        return FALSE;
    }
    entry = FindStageCueEntry(stageId);
    if (entry == NULL) {
        char *copy;
        if (sStageCueCount == sStageCueCap) {
            int cap = (sStageCueCap > 0) ? sStageCueCap * 2 : 16;
            StageCueEntry *grown = (StageCueEntry *)realloc(sStageCues, (size_t)cap * sizeof(StageCueEntry));
            if (grown == NULL) {
                return FALSE;
            }
            sStageCues = grown;
            sStageCueCap = cap;
        }
        copy = ModAudioInt_CopyString(stageId);
        if (copy == NULL) {
            return FALSE;
        }
        entry = &sStageCues[sStageCueCount++];
        entry->stageId = copy;
        ModAudio_DefaultStageCues(&entry->cues);
    }
    MergeStageCues(&entry->cues, cues);
    if (sActiveStageId != NULL && strcmp(sActiveStageId, stageId) == 0) {
        sActiveStageCues = entry->cues;
    }
    return TRUE;
}

bool32 ModAudio_GetStageCues(const char *stageId, ModAudioStageCues *out)
{
    StageCueEntry *entry;
    ModAudioInt_EnsureReady();
    entry = FindStageCueEntry(stageId);
    if (entry == NULL) {
        return FALSE;
    }
    if (out != NULL) {
        *out = entry->cues;
    }
    return TRUE;
}

void ModAudio_SetActiveStage(const char *stageId)
{
    StageCueEntry *entry;
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    free(sActiveStageId);
    sActiveStageId = (stageId != NULL && stageId[0] != '\0') ? ModAudioInt_CopyString(stageId) : NULL;
    ModAudio_DefaultStageCues(&sActiveStageCues);
    entry = FindStageCueEntry(sActiveStageId);
    if (entry != NULL) {
        sActiveStageCues = entry->cues;
    }
}

void ModAudio_SetActiveStageCues(const ModAudioStageCues *cues)
{
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    if (cues == NULL) {
        ModAudio_DefaultStageCues(&sActiveStageCues);
        return;
    }
    sActiveStageCues = *cues;
}

void ModAudio_ClearActiveStage(void)
{
    free(sActiveStageId);
    sActiveStageId = NULL;
    ModAudio_DefaultStageCues(&sActiveStageCues);
    sActiveStageCuesInit = TRUE;
}

const char *ModAudio_ActiveStage(void)
{
    return sActiveStageId;
}

int ModAudio_StageMusicCue(void)
{
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    return sActiveStageCues.music;
}

int ModAudio_StageBossMusicCue(bool32 pinch)
{
    int cue;
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    cue = pinch ? sActiveStageCues.bossPinchMusic : sActiveStageCues.bossMusic;
    if (cue != MOD_AUDIO_NO_CUE) {
        return cue;
    }
    if (pinch && sActiveStageCues.bossMusic != MOD_AUDIO_NO_CUE) {
        return sActiveStageCues.bossMusic;
    }
    return ModAudio_FindCue(pinch ? "mus.vs.boss_pinch" : "mus.vs.boss");
}

int ModAudio_StageJingleCue(ModAudioStageJingle jingle)
{
    int cue;
    ModAudioInt_EnsureReady();
    EnsureActiveStageCues();
    if ((unsigned)jingle >= MOD_STAGE_JINGLE_COUNT) {
        return MOD_AUDIO_NO_CUE;
    }
    cue = sActiveStageCues.jingles[jingle];
    if (cue != MOD_AUDIO_NO_CUE) {
        return cue;
    }
    return ModAudio_FindCue(kStageJingleDefaultCues[jingle]);
}

const char *ModAudio_StageJingleName(ModAudioStageJingle jingle)
{
    return ((unsigned)jingle < MOD_STAGE_JINGLE_COUNT) ? kStageJingleNames[jingle] : NULL;
}

int ModAudio_FindStageJingle(const char *name)
{
    for (int i = 0; name != NULL && i < MOD_STAGE_JINGLE_COUNT; i++) {
        if (strcmp(kStageJingleNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

bool32 ModAudio_PlayStageBossMusic(bool32 pinch)
{
    int cue = ModAudio_StageBossMusicCue(pinch);
    if (cue == 0) {
        ModAudio_MusicStop(0.0f);
        return TRUE;
    }
    if (cue == MOD_AUDIO_NO_CUE) {
        return FALSE;
    }
    return ModAudio_MusicPlay(cue, TRUE, 0.0f);
}

bool32 ModAudio_PlayStageJingle(ModAudioStageJingle jingle)
{
    int cue = ModAudio_StageJingleCue(jingle);
    u16 n;
    if (cue == 0) {
        return TRUE; /* explicit silence */
    }
    if (cue == MOD_AUDIO_NO_CUE) {
        return FALSE;
    }
    if (jingle == MOD_STAGE_JINGLE_1_UP || jingle == MOD_STAGE_JINGLE_INVINCIBILITY || jingle == MOD_STAGE_JINGLE_DROWNING) {
        return ModAudio_MusicPush(cue);
    }
    n = (u16)cue;
    return ModAudio_Route(&n, MOD_AUDIO_START, NULL);
}
