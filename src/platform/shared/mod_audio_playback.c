#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mod_audio_internal.h"

/* ---------- voices and native players (0=bgm, 1=se1, 2=se2, 3=se3) ---------- */

void ModAudioInt_EndVoice(Voice *v)
{
    v->active = FALSE;
    if (v->stream != NULL) {
        ModAudioInt_RetireStreamDecoder(v->stream);
        v->stream = NULL;
    }
}

/* "audio_stop" for a free sound. One on a player is reported by its player. */
void ModAudioInt_VoiceStopEvent(const Voice *v, int reason)
{
    if (!v->quiet) {
        ModAudioInt_QueueEvent(MOD_AUDIO_EV_STOP, v->cue, reason, -1);
    }
}

bool32 ModAudioInt_PlayerSounding(int player)
{
    const NativePlayer *pl;
    const Voice *v;
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return FALSE;
    }
    pl = &gModAudioPlayers[player];
    if (pl->slot < 0 || pl->paused) {
        return FALSE;
    }
    v = ModAudioInt_VoiceOfHandle(pl->voice);
    return v != NULL;
}

int ModAudioInt_CueOfPlayer(int player)
{
    if (player < 0 || player >= NUM_MUSIC_PLAYERS || gModAudioPlayers[player].slot < 0) {
        return -1;
    }
    return (ModAudioInt_VoiceOfHandle(gModAudioPlayers[player].voice) != NULL) ? gModAudioPlayers[player].slot : -1;
}

void ModAudioInt_ClearPlayerSlot(int player)
{
    NativePlayer *pl = &gModAudioPlayers[player];
    pl->slot = -1;
    pl->askedSlot = -1;
    pl->voice = 0;
    pl->paused = FALSE;
    pl->fadeOutStop = FALSE;
    pl->fadeOutPause = FALSE;
    pl->fade = 1.0f;
    pl->fadeStep = 0.0f;
}

void ModAudioInt_StopHosted(int player, float fade)
{
    NativePlayer *pl;
    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return;
    }
    pl = &gModAudioPlayers[player];
    if (fade > 0.0f && ModAudioInt_PlayerSounding(player)) {
        pl->fadeOutStop = TRUE;
        pl->fadeOutPause = FALSE;
        pl->fadeStep = -pl->fade / (fade * 60.0f);
        if (pl->fadeStep < 0.0f) {
            return;
        }
    }
    ModAudioInt_NotePlayerStopped(player);
    ModAudioInt_EndHostedVoices(player);
    ModAudioInt_ClearPlayerSlot(player);
}

/* End over 5 ms (or `fade` seconds); the voice no longer counts as an instance of its cue. */
void ModAudioInt_ReleaseVoice(Voice *v, float fade)
{
    float samples = fade * (float)MOD_AUDIO_OUTPUT_RATE;
    if (!v->active || v->ending) {
        return;
    }
    if (v->host >= 0) {
        ModAudioInt_StopHosted(v->host, fade);
        return;
    }
    ModAudioInt_VoiceStopEvent(v, MOD_AUDIO_REASON_STOP);
    if (v->paused || v->resting || v->delay > 0 || !v->hasGain) {
        ModAudioInt_EndVoice(v); /* nothing of it is sounding: no fade needed */
        return;
    }
    if (samples < (float)STEAL_FADE_SAMPLES) {
        samples = (float)STEAL_FADE_SAMPLES;
    }
    v->ending = TRUE;
    v->fadeStep = -v->fade / samples;
    if (v->fadeStep >= 0.0f) {
        ModAudioInt_EndVoice(v);
    }
}

void ModAudioInt_StopVoicesOfCue(int slot, bool32 atOnce, float fade)
{
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        Voice *v = VOICE(i);
        if (v->active && v->cue == slot) {
            if (v->host >= 0) {
                int host = v->host;
                if (atOnce) {
                    ModAudioInt_NotePlayerStopped(host);
                    v->host = -1;
                    ModAudioInt_EndVoice(v);
                    ModAudioInt_ClearPlayerSlot(host);
                } else {
                    ModAudioInt_StopHosted(host, fade);
                }
            } else if (atOnce) {
                if (!v->ending) {
                    ModAudioInt_VoiceStopEvent(v, MOD_AUDIO_REASON_STOP);
                }
                ModAudioInt_EndVoice(v);
            } else {
                ModAudioInt_ReleaseVoice(v, fade);
            }
        }
    }
}

int ModAudio_InstanceCount(int number)
{
    int slot = ModAudioInt_SlotOfCue(number);
    int n = 0;
    if (slot < 0) {
        return 0;
    }
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        n += (VOICE(i)->active && !VOICE(i)->ending && VOICE(i)->cue == slot);
    }
    return n;
}

int ModAudio_VoiceCount(void)
{
    int n = 0;
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        n += (VOICE(i)->active && !VOICE(i)->ending);
    }
    return n;
}

/* The registry's own random numbers (pitch variance): never the game's, so a mod sound cannot
 * change the simulation. */
static float NextRandomUnit(void)
{
    gModAudioRandom = gModAudioRandom * 1664525u + 1013904223u;
    return (float)(gModAudioRandom >> 8) / 16777216.0f; /* 0 .. 1 */
}

/* A sound on a sequencer player gives the player up: it ends as a free sound would (5 ms),
 * without a report of its own. */
void ModAudioInt_LetGoOfPlayer(Voice *v)
{
    v->host = -1;
    ModAudioInt_ReleaseVoice(v, 0.0f);
}

void ModAudioInt_EndHostedVoices(int player)
{
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        if (VOICE(i)->active && VOICE(i)->host == player) {
            ModAudioInt_LetGoOfPlayer(VOICE(i));
        }
    }
}

/* host: the sequencer player the sound is put on, -1 for a free sound. */
static u32 StartVoice(int number, const ModAudioPlayOpts *opts, int host)
{
    Cue *cue = &gModAudioCues[number];
    Voice *v = NULL;
    u32 index = 0;
    u16 check;
    /* max_instances: the oldest free instance makes room */
    for (;;) {
        Voice *oldest = NULL;
        int count = 0;
        for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
            Voice *o = VOICE(i);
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
        ModAudioInt_ReleaseVoice(oldest, 0.0f);
    }
    for (u32 i = 0; i < gModAudioVoiceList.count && v == NULL; i++) {
        if (!VOICE(i)->active && !VOICE(i)->retired) {
            v = VOICE(i);
            index = i;
        }
    }
    if (v == NULL) {
        /* every voice is taken: the list grows (LIMITS_PLAN.md Kind C) */
        ModAudioInt_EnsureLists();
        v = (Voice *)ModAudioInt_NewPoolEntry(&gModAudioVoiceList, sizeof(Voice), &index);
    }
    if (v == NULL) {
        /* at the ceiling (MOD_AUDIO_VOICE_CEILING): one that is already ending goes first, then the
         * least important */
        Voice *victim = NULL;
        for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
            Voice *o = VOICE(i);
            if (o->retired) {
                continue;
            }
            if (o->ending) {
                victim = o;
                index = i;
                break;
            }
            if (o->host >= 0) {
                continue; /* the music is never pushed out by another sound */
            }
            if (victim == NULL || o->priority < victim->priority || (o->priority == victim->priority && o->order < victim->order)) {
                victim = o;
                index = i;
            }
        }
        if (victim == NULL || (!victim->ending && host < 0 && victim->priority > cue->priority)) {
            return 0;
        }
        if (!victim->ending) {
            ModAudioInt_VoiceStopEvent(victim, MOD_AUDIO_REASON_STOP);
        }
        ModAudioInt_EndVoice(victim);
        v = victim;
    }
    check = (u16)(v->check + 1);
    memset(v, 0, sizeof(*v));
    v->check = check;
    v->retired = (check == HANDLE_CHECK_LAST); /* its last check number: never used again after this */
    v->host = (s8)host;
    v->quiet = (host >= 0);
    v->src = number;
    v->stream = ModAudioInt_StreamDecoderOpenForVoice(cue);
    v->active = TRUE;
    v->serial = ((u32)check << 16) | index;
    v->order = ++gModAudioOrder;
    v->cue = number;
    v->bus = (u8)((opts->bus >= 0 && opts->bus < MOD_AUDIO_BUS_COUNT) ? opts->bus : cue->bus);
    v->priority = cue->priority;
    v->loop = (opts->loop || (cue->loops && !opts->noLoop)) ? TRUE : FALSE;
    v->volume = ModAudioInt_Clamp(opts->volume, 0.0f, 4.0f);
    v->pan = ModAudioInt_Clamp(opts->pan, -1.0f, 1.0f);
    v->pitch = ModAudioInt_Clamp(opts->pitch, 0.25f, 4.0f);
    v->variance = 1.0f;
    if (cue->pitchVariance > 0.0f) {
        v->variance = 1.0f + cue->pitchVariance * (2.0f * NextRandomUnit() - 1.0f);
    }
    v->delay = (s32)(ModAudioInt_Clamp(opts->delay, 0.0f, 600.0f) * (float)MOD_AUDIO_OUTPUT_RATE + 0.5f);
    v->fade = 1.0f;
    if (opts->fadeIn > 0.0f) {
        v->fade = 0.0f;
        v->fadeStep = 1.0f / (ModAudioInt_Clamp(opts->fadeIn, 0.0f, 600.0f) * (float)MOD_AUDIO_OUTPUT_RATE);
    }
    v->positional = opts->positional;
    v->ambient = opts->ambient;
    v->x = opts->x;
    v->y = opts->y;
    v->minDist = (opts->minDist > 0.0f && opts->minDist == opts->minDist) ? opts->minDist : 0.0f;
    v->maxDist = (opts->maxDist > 0.0f && opts->maxDist == opts->maxDist) ? opts->maxDist : 0.0f;
    return v->serial;
}

Voice *ModAudioInt_VoiceOfHandle(u32 handle)
{
    Voice *v;
    if (handle == 0 || HANDLE_INDEX(handle) >= gModAudioVoiceList.count) {
        return NULL;
    }
    v = VOICE(HANDLE_INDEX(handle));
    /* the check number: a handle to a sound that is over is refused, never taken for a later one */
    return (v->active && !v->ending && v->serial == handle) ? v : NULL;
}

/* Pan and level of a sound at a world position, from where the camera is now. */
void ModAudioInt_Positional(const Voice *v, float *pan, float *gain)
{
    float width = (float)DISPLAY_WIDTH;
    float dx = v->x - ((float)gCameraState.x + width * 0.5f);
    float dy = v->y - ((float)gCameraState.y + (float)DISPLAY_HEIGHT * 0.5f);
    float distance = sqrtf(dx * dx + dy * dy);
    float minD = (v->minDist > 0.0f) ? v->minDist : (width * 0.5f);
    float maxD = (v->maxDist > minD) ? v->maxDist : ((v->minDist > 0.0f) ? (v->minDist * 4.0f) : (width * 2.0f));
    *pan = ModAudioInt_Clamp(dx / (width * 0.5f), -1.0f, 1.0f);
    *gain = ModAudioInt_Clamp(1.0f - (distance - minD) / (maxD - minD), 0.0f, 1.0f);
}

/* The sound on this player is about to be stopped or pushed out by a call: "audio_stop", reason "stop". */
void ModAudioInt_NotePlayerStopped(int player)
{
    if (ModAudioInt_PlayerSounding(player)) {
        int slot = ModAudioInt_CueOfPlayer(player);
        if (slot >= 0) {
            ModAudioInt_QueueEvent(MOD_AUDIO_EV_STOP, slot, MOD_AUDIO_REASON_STOP, -1);
        }
        gModAudioHeard[player] = -1;
    }
}

/* The end of ModAudio_BeginFrame: looks at what the players and the music are doing now, then
 * hands the frame's events to the handlers. */
void ModAudioInt_ReportFrameEvents(void)
{
    ModAudioEvent *events;
    int count, music = -1;
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        int now = ModAudioInt_PlayerSounding(p) ? ModAudioInt_CueOfPlayer(p) : -1;
        if (gModAudioHeard[p] >= 0 && now != gModAudioHeard[p] && gModAudioHeard[p] < gModAudioCueCount) {
            /* nobody stopped it through the registry: another song took the player, or it is over */
            ModAudioInt_QueueEvent(MOD_AUDIO_EV_STOP, gModAudioHeard[p], (now >= 0) ? MOD_AUDIO_REASON_STOP : MOD_AUDIO_REASON_END, -1);
        }
        gModAudioHeard[p] = now;
        gModAudioLoopNoted[p] = FALSE;
    }
    if (gModAudioHeard[0] >= 0) {
        music = gModAudioHeard[0];
    } else {
        const Voice *newest = NULL;
        for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
            const Voice *v = VOICE(i);
            if (v->active && !v->ending && !v->paused && v->bus == MOD_AUDIO_BUS_MUSIC && (newest == NULL || v->order > newest->order)) {
                newest = v;
            }
        }
        if (newest != NULL) {
            music = newest->cue;
        }
    }
    if (music != gModAudioMusic) {
        ModAudioInt_QueueEvent(MOD_AUDIO_EV_MUSIC, music, 0, (gModAudioMusic >= 0 && gModAudioMusic < gModAudioCueCount) ? gModAudioMusic : -1);
        gModAudioMusic = music;
    }
    count = (int)gModAudioQueue.count;
    if (count == 0) {
        return;
    }
    /* what a handler starts or stops goes into the queue for the next frame */
    events = (ModAudioEvent *)malloc((size_t)count * sizeof(ModAudioEvent));
    if (events == NULL) {
        GrowList_Clear(&gModAudioQueue);
        return;
    }
    memcpy(events, gModAudioQueue.items, (size_t)count * sizeof(ModAudioEvent));
    GrowList_Clear(&gModAudioQueue);
    for (int i = 0; i < count; i++) {
        ModAudioHook_Notify(&events[i]);
    }
    free(events);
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
    Cue *cue = &gModAudioCues[number];
    if (cue->reported || cue->state != CUE_RESERVED) {
        return; /* a cue that failed to load was logged when it failed */
    }
    cue->reported = TRUE;
    fprintf(stderr, "[audio] cue '%s' (named in %s) was started but no mod has registered it; it is silent\n", cue->name,
            (cue->where != NULL) ? cue->where : "a sound field");
}

void ModAudio_HandleStop(u32 handle, float fade)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v != NULL) {
        ModAudioInt_ReleaseVoice(v, (fade > 0.0f) ? fade : 0.0f);
    }
}

void ModAudio_HandlePause(u32 handle)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v != NULL && v->host >= 0) {
        gModAudioPlayers[v->host].paused = TRUE;
    } else if (v != NULL) {
        v->paused = TRUE;
    }
}

void ModAudio_HandleResume(u32 handle)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v != NULL && v->host >= 0) {
        gModAudioPlayers[v->host].paused = FALSE;
    } else if (v != NULL) {
        v->paused = FALSE;
    }
}

bool32 ModAudio_HandlePlaying(u32 handle)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v != NULL) {
        return (v->host >= 0) ? ModAudioInt_PlayerSounding(v->host) : !v->paused;
    }
    return FALSE;
}

float ModAudio_HandleTime(u32 handle)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v != NULL) {
        return (float)((double)v->played / (double)MOD_AUDIO_OUTPUT_RATE);
    }
    return 0.0f;
}

bool32 ModAudio_HandleGet(u32 handle, int param, float *out)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v == NULL) {
        return FALSE;
    }
    switch (param) {
        case MOD_AUDIO_PARAM_VOLUME:
            *out = v->volume;
            return TRUE;
        case MOD_AUDIO_PARAM_PAN:
            *out = v->pan;
            return TRUE;
        case MOD_AUDIO_PARAM_PITCH:
            *out = v->pitch;
            return TRUE;
    }
    return FALSE;
}

bool32 ModAudio_HandleSet(u32 handle, int param, float value)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v == NULL || value != value) {
        return FALSE;
    }
    switch (param) {
        case MOD_AUDIO_PARAM_VOLUME:
            v->volume = ModAudioInt_Clamp(value, 0.0f, 4.0f);
            return TRUE;
        case MOD_AUDIO_PARAM_PAN:
            v->pan = ModAudioInt_Clamp(value, -1.0f, 1.0f);
            return TRUE;
        case MOD_AUDIO_PARAM_PITCH:
            v->pitch = ModAudioInt_Clamp(value, 0.25f, 4.0f);
            return TRUE;
    }
    return FALSE;
}

bool32 ModAudio_HandleSetPosition(u32 handle, float x, float y)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v == NULL || x != x || y != y) {
        return FALSE;
    }
    v->positional = TRUE;
    v->x = x;
    v->y = y;
    return TRUE;
}

bool32 ModAudio_HandleGetPosition(u32 handle, float *outX, float *outY)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v == NULL || !v->positional) {
        return FALSE;
    }
    if (outX != NULL) {
        *outX = v->x;
    }
    if (outY != NULL) {
        *outY = v->y;
    }
    return TRUE;
}

bool32 ModAudio_HandleSetRange(u32 handle, float minDist, float maxDist)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    if (v == NULL || minDist != minDist || maxDist != maxDist) {
        return FALSE;
    }
    v->minDist = (minDist > 0.0f) ? minDist : 0.0f;
    v->maxDist = (maxDist > 0.0f) ? maxDist : 0.0f;
    return TRUE;
}

bool32 ModAudio_HandleGetSpatial(u32 handle, float *outPan, float *outGain)
{
    Voice *v = ModAudioInt_VoiceOfHandle(handle);
    float pan = 0.0f, gain = 1.0f;
    if (v == NULL) {
        return FALSE;
    }
    if (v->positional) {
        ModAudioInt_Positional(v, &pan, &gain);
    } else {
        pan = v->pan;
        gain = 1.0f;
    }
    if (outPan != NULL) {
        *outPan = pan;
    }
    if (outGain != NULL) {
        *outGain = gain;
    }
    return TRUE;
}

u32 ModAudio_PlayAmbientLoop(int number, const ModAudioPlayOpts *opts)
{
    ModAudioPlayOpts local;
    if (opts != NULL) {
        local = *opts;
    } else {
        ModAudio_DefaultPlayOpts(&local);
    }
    local.ambient = TRUE;
    if (!local.noLoop) {
        local.loop = TRUE;
    }
    return ModAudio_Play(number, &local);
}

void ModAudio_StopStageLoops(float fade)
{
    ModAudioInt_EnsureReady();
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        Voice *v = VOICE(i);
        if (v->active && !v->ending && v->ambient) {
            ModAudioInt_ReleaseVoice(v, (fade > 0.0f) ? fade : 0.0f);
        }
    }
}

int ModAudio_StageLoopCount(void)
{
    int n = 0;
    if (!gModAudioReady) {
        return 0;
    }
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        const Voice *v = VOICE(i);
        if (v->active && !v->ending && v->ambient) {
            n++;
        }
    }
    return n;
}

bool32 ModAudioInt_IsPlayingRaw(int slot)
{
    if (slot < 0 || slot >= gModAudioCueCount) {
        return FALSE;
    }
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        const Voice *v = VOICE(i);
        if (!v->active || v->ending || v->cue != slot) {
            continue;
        }
        if (v->host >= 0) {
            if (ModAudioInt_PlayerSounding(v->host) && gModAudioPlayers[v->host].slot == slot) {
                return TRUE;
            }
        } else if (!v->paused) {
            return TRUE;
        }
    }
    return FALSE;
}

/* ---------- routing: the one place a replacement is applied ---------- */

static int PlayerFor(int askedSlot, int targetSlot, int onPlayer)
{
    if (onPlayer >= 0 && onPlayer < NUM_MUSIC_PLAYERS) {
        return onPlayer;
    }
    if (askedSlot == gModAudioMusicOwn || targetSlot == gModAudioMusicOwn) {
        return 0;
    }
    if (askedSlot != targetSlot && askedSlot >= 0 && askedSlot < gModAudioCueCount && gModAudioCues[askedSlot].ownerMod < 0
        && gModAudioCues[askedSlot].player >= 0) {
        return gModAudioCues[askedSlot].player;
    }
    return (gModAudioCues[targetSlot].player >= 0 && gModAudioCues[targetSlot].player < NUM_MUSIC_PLAYERS)
               ? gModAudioCues[targetSlot].player
               : 2;
}

static int HostFor(int askedSlot, int targetSlot, int onPlayer, bool32 viaPlay)
{
    int p;
    if (viaPlay) {
        return -1; /* sa3.audio.play starts a free polyphonic voice */
    }
    p = PlayerFor(askedSlot, targetSlot, onPlayer);
    if (gModAudioCues[targetSlot].ownerMod >= 0 && gModAudioCues[targetSlot].kind == MOD_AUDIO_KIND_SAMPLE && p != 0) {
        return -1; /* a mod sample SFX (or mod sample in place of an SFX) is a free polyphonic voice */
    }
    return p;
}

int ModAudioInt_TargetOf(int slot)
{
    int last = gModAudioCues[slot].lastStarted;
    if (last >= 0 && last < gModAudioCueCount && ModAudioInt_CueExists(last)) {
        return last;
    }
    {
        const Replacement *r = ModAudioInt_ReplacementInForce(slot);
        return (r != NULL) ? r->to : slot;
    }
}

static int ChooseForStart(int askedSlot)
{
    const Replacement *r;
    if (askedSlot < 0 || askedSlot >= gModAudioCueCount) {
        return -1;
    }
    if (gModAudioCues[askedSlot].disabled) {
        return askedSlot; /* disabled: silent, whatever replaces it */
    }
    r = ModAudioInt_ReplacementInForce(askedSlot);
    return (r != NULL) ? r->to : askedSlot;
}

static bool32 PlayerAccepts(int player, int slot)
{
    /* All 4 GBA SA3 m4a players have checkSongPriority == 0 (gMPlayTable[0..3].unk_A == 0),
     * so any new song/SFX replaces the current song on its player unconditionally.
     * Cue priority is still used for voice-ceiling stealing in StartVoice(). */
    (void)player;
    (void)slot;
    return TRUE;
}

static bool32 WouldStart(int askedSlot, int targetSlot, ModAudioOp op, int onPlayer, int host)
{
    if (!ModAudioInt_CuePlayable(targetSlot)) {
        return FALSE;
    }
    if (host >= 0) {
        const NativePlayer *pl = &gModAudioPlayers[host];
        bool32 same = (pl->slot == targetSlot && ModAudioInt_VoiceOfHandle(pl->voice) != NULL);
        bool32 start = TRUE;
        (void)askedSlot;
        (void)onPlayer;
        if (op == MOD_AUDIO_START_OR_CHANGE) {
            start = !same || pl->paused;
        } else if (op == MOD_AUDIO_START_OR_CONTINUE) {
            start = !same;
        }
        return start && PlayerAccepts(host, targetSlot);
    }
    if (op == MOD_AUDIO_START) {
        return TRUE;
    }
    if (op == MOD_AUDIO_START_OR_CONTINUE) {
        for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
            if (VOICE(i)->active && !VOICE(i)->ending && VOICE(i)->cue == targetSlot && VOICE(i)->paused) {
                return FALSE;
            }
        }
    }
    return !ModAudioInt_IsPlayingRaw(targetSlot);
}

static u32 StartOnPlayer(int slot, const ModAudioPlayOpts *opts, int player, int askedSlot)
{
    NativePlayer *pl = &gModAudioPlayers[player];
    ModAudioPlayOpts hostedOpts;
    u32 handle;
    if (!PlayerAccepts(player, slot)) {
        return 0;
    }
    ModAudioInt_NotePlayerStopped(player);
    ModAudioInt_EndHostedVoices(player);
    pl->slot = slot;
    pl->askedSlot = askedSlot;
    pl->paused = FALSE;
    pl->fadeOutStop = FALSE;
    pl->fadeOutPause = FALSE;
    pl->volume = 1.0f;
    pl->pan = (opts != NULL) ? ModAudioInt_Clamp(opts->pan, -1.0f, 1.0f) : 0.0f;
    pl->pitchSemis = 0.0f;
    pl->rawTempo = 0x100;
    pl->fade = 1.0f;
    pl->fadeStep = 0.0f;
    if (opts != NULL) {
        hostedOpts = *opts;
    } else {
        ModAudio_DefaultPlayOpts(&hostedOpts);
    }
    hostedOpts.pan = 0.0f; /* hosted voices receive pan from pl->pan so subsequent PanpotControl overwrites cleanly */
    handle = StartVoice(slot, &hostedOpts, player);
    if (handle == 0) {
        ModAudioInt_ClearPlayerSlot(player);
        return 0;
    }
    pl->voice = handle;
    return handle;
}

static bool32 RouteCue(int askedSlot, ModAudioOp op, int onPlayer, const ModAudioPlayOpts *opts, bool32 viaPlay, u16 *outNumber, u32 *outHandle,
                       ModAudioRouted *outRouted)
{
    bool32 isStart = (op == MOD_AUDIO_START || op == MOD_AUDIO_START_OR_CHANGE || op == MOD_AUDIO_START_OR_CONTINUE);
    bool32 starts = FALSE;
    int targetSlot, host;
    ModAudioInt_EnsureReady();
    if (askedSlot < 0 || askedSlot >= gModAudioCueCount) {
        return FALSE;
    }
    targetSlot = ModAudioInt_TargetOf(askedSlot);
    if (op == MOD_AUDIO_START
        || (isStart && WouldStart(askedSlot, targetSlot, op, onPlayer, HostFor(askedSlot, targetSlot, onPlayer, viaPlay)))
        || (isStart && !ModAudioInt_CuePlayable(targetSlot))) {
        ModAudioEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = MOD_AUDIO_EV_PLAY;
        ev.requested = ModAudioInt_CueId(askedSlot);
        ev.previous = MOD_AUDIO_NO_CUE;
        ev.source = gModAudioSource;
        targetSlot = ChooseForStart(askedSlot);
        if (targetSlot < 0) {
            return FALSE;
        }
        if (!ModAudioInt_CuePlayable(targetSlot)) {
            ReportSilent(targetSlot);
            return FALSE;
        }
        starts = WouldStart(askedSlot, targetSlot, op, onPlayer, HostFor(askedSlot, targetSlot, onPlayer, viaPlay));
        if (starts && !gModAudioInPlayHook && ModAudioHook_Listening(MOD_AUDIO_EV_PLAY)) {
            int answer;
            ev.cue = ModAudioInt_CueId(targetSlot);
            ev.bus = (opts != NULL && opts->bus >= 0 && opts->bus < MOD_AUDIO_BUS_COUNT) ? opts->bus : gModAudioCues[targetSlot].bus;
            gModAudioInPlayHook = TRUE;
            answer = ModAudioHook_Play(&ev);
            gModAudioInPlayHook = FALSE;
            if (answer == MOD_AUDIO_HOOK_CANCEL || askedSlot >= gModAudioCueCount) {
                return FALSE;
            }
            if (answer >= 0) {
                int ansSlot = ModAudioInt_SlotOfCue(answer);
                if (ansSlot >= 0 && ansSlot != targetSlot && ModAudioInt_CuePlayable(ansSlot)) {
                    targetSlot = ansSlot;
                    starts = WouldStart(askedSlot, targetSlot, op, onPlayer, HostFor(askedSlot, targetSlot, onPlayer, viaPlay));
                }
            }
            if (!ModAudioInt_CuePlayable(targetSlot)) {
                return FALSE;
            }
        }
        if (starts) {
            int before = gModAudioCues[askedSlot].lastStarted;
            if (before >= 0 && before != targetSlot && before < gModAudioCueCount && ModAudioInt_CuePlayable(before)) {
                ModAudioInt_StopVoicesOfCue(before, FALSE, 0.0f);
            }
            gModAudioCues[askedSlot].lastStarted = targetSlot;
        }
    }
    if (gModAudioCues[targetSlot].state != CUE_LOADED) {
        if (isStart) {
            ReportSilent(targetSlot);
        }
        return FALSE;
    }
    host = HostFor(askedSlot, targetSlot, onPlayer, viaPlay);
    if (outNumber != NULL) {
        *outNumber = (u16)ModAudioInt_CueId(targetSlot);
    }
    if (outRouted != NULL) {
        outRouted->cue = ModAudioInt_CueId(targetSlot);
        outRouted->player = (host >= 0) ? host : PlayerFor(askedSlot, targetSlot, onPlayer);
        outRouted->hosted = (host >= 0) ? TRUE : FALSE;
    }
    switch (op) {
        case MOD_AUDIO_START:
            if (host < 0) {
                *outHandle = StartVoice(targetSlot, opts, -1);
            } else if (starts) {
                *outHandle = StartOnPlayer(targetSlot, opts, host, askedSlot);
            }
            return (*outHandle != 0);
        case MOD_AUDIO_START_OR_CHANGE:
            if (starts && host >= 0) {
                *outHandle = StartOnPlayer(targetSlot, opts, host, askedSlot);
                return (*outHandle != 0);
            } else if (starts) {
                ModAudioInt_StopVoicesOfCue(targetSlot, TRUE, 0.0f);
                *outHandle = StartVoice(targetSlot, opts, -1);
                return (*outHandle != 0);
            }
            return (host >= 0 && gModAudioPlayers[host].slot == targetSlot);
        case MOD_AUDIO_START_OR_CONTINUE:
        case MOD_AUDIO_CONTINUE:
            for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
                if (VOICE(i)->active && !VOICE(i)->ending && VOICE(i)->cue == targetSlot && VOICE(i)->paused && VOICE(i)->host < 0) {
                    VOICE(i)->paused = FALSE;
                }
            }
            if (starts && host >= 0) {
                *outHandle = StartOnPlayer(targetSlot, opts, host, askedSlot);
                return (*outHandle != 0);
            } else if (starts) {
                *outHandle = StartVoice(targetSlot, opts, -1);
                return (*outHandle != 0);
            } else {
                for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
                    if (gModAudioPlayers[p].slot == targetSlot && ModAudioInt_VoiceOfHandle(gModAudioPlayers[p].voice) != NULL) {
                        gModAudioPlayers[p].paused = FALSE;
                        return TRUE;
                    }
                }
            }
            return FALSE;
        case MOD_AUDIO_STOP:
            ModAudioInt_StopVoicesOfCue(targetSlot, FALSE, 0.0f);
            return TRUE;
    }
    return FALSE;
}

u32 ModAudio_Play(int number, const ModAudioPlayOpts *opts)
{
    ModAudioPlayOpts defaults;
    u16 unused = 0;
    u32 handle = 0;
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0) {
        return 0;
    }
    if (opts == NULL) {
        ModAudio_DefaultPlayOpts(&defaults);
        opts = &defaults;
    }
    RouteCue(slot, MOD_AUDIO_START, -1, opts, TRUE, &unused, &handle, NULL);
    return handle;
}

bool32 ModAudio_Route(u16 *number, ModAudioOp op, ModAudioRouted *out)
{
    ModAudioPlayOpts opts;
    u32 unused = 0;
    int slot;
    ModAudioInt_EnsureReady();
    if (number == NULL) {
        return FALSE;
    }
    slot = ModAudioInt_SlotOfCue(*number);
    if (slot < 0) {
        return FALSE;
    }
    ModAudio_DefaultPlayOpts(&opts);
    return RouteCue(slot, op, -1, &opts, FALSE, number, &unused, out);
}

bool32 ModAudio_RouteOn(u16 *number, int player, float pan, ModAudioRouted *out)
{
    ModAudioPlayOpts opts;
    u32 unused = 0;
    int slot;
    ModAudioInt_EnsureReady();
    if (number == NULL || player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return FALSE;
    }
    slot = ModAudioInt_SlotOfCue(*number);
    if (slot < 0) {
        return FALSE;
    }
    ModAudio_DefaultPlayOpts(&opts);
    opts.pan = pan;
    return RouteCue(slot, MOD_AUDIO_START, player, &opts, FALSE, number, &unused, out);
}

void ModAudio_StopCue(int number, float fade)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0 || slot >= gModAudioCueCount) {
        return;
    }
    slot = ModAudioInt_TargetOf(slot);
    ModAudioInt_StopVoicesOfCue(slot, FALSE, (fade > 0.0f) ? fade : 0.0f);
}

void ModAudio_StopBus(int bus, float fade)
{
    ModAudioInt_EnsureReady();
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        if (VOICE(i)->active && (bus == MOD_AUDIO_BUS_MASTER || VOICE(i)->bus == bus)) {
            ModAudioInt_ReleaseVoice(VOICE(i), (fade > 0.0f) ? fade : 0.0f);
        }
    }
}

bool32 ModAudio_IsPlaying(int number)
{
    int slot;
    ModAudioInt_EnsureReady();
    slot = ModAudioInt_SlotOfCue(number);
    if (slot < 0 || slot >= gModAudioCueCount) {
        return FALSE;
    }
    return ModAudioInt_IsPlayingRaw(ModAudioInt_TargetOf(slot));
}

void ModAudio_StopAllVoices(void)
{
    if (!gModAudioReady) {
        return;
    }
    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        if (VOICE(i)->host < 0) {
            ModAudioInt_ReleaseVoice(VOICE(i), 0.0f);
        }
    }
}
