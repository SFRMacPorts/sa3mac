/*
 * Thin compatibility wrapper mapping legacy GBA m4aSound* / m4aSongNum* / m4aMPlay* / MPlayStop
 * calls to the unified 48 kHz audio engine in mod_audio.c.
 */
#include <string.h>

#include "global.h"
#include "lib/m4a/m4a.h"
#include "platform/platform.h"
#include "platform/shared/mod_audio.h"

struct MP2KPlayerState gMPlayInfo_BGM;
struct MP2KPlayerState gMPlayInfo_SE1;
struct MP2KPlayerState gMPlayInfo_SE2;
struct MP2KPlayerState gMPlayInfo_SE3;

struct MusicPlayer gMPlayTable[NUM_MUSIC_PLAYERS] = {
    { &gMPlayInfo_BGM },
    { &gMPlayInfo_SE1 },
    { &gMPlayInfo_SE2 },
    { &gMPlayInfo_SE3 },
};

static bool32 sSoundVSyncOff = FALSE;

static int PlayerIndex(const struct MP2KPlayerState *mplayInfo)
{
    if (mplayInfo == &gMPlayInfo_BGM) {
        return MUSIC_PLAYER_BGM;
    }
    if (mplayInfo == &gMPlayInfo_SE1) {
        return MUSIC_PLAYER_SE1;
    }
    if (mplayInfo == &gMPlayInfo_SE2) {
        return MUSIC_PLAYER_SE2;
    }
    if (mplayInfo == &gMPlayInfo_SE3) {
        return MUSIC_PLAYER_SE3;
    }
    return -1;
}

static void SyncPlayerStatus(int player)
{
    bool32 hasTrack = FALSE;
    bool32 paused = TRUE;
    u32 status = 0;

    if (player < 0 || player >= NUM_MUSIC_PLAYERS) {
        return;
    }
    ModAudio_PlayerSyncStatus(player, &hasTrack, &paused);
    if (hasTrack) {
        status |= MUSICPLAYER_STATUS_TRACK;
    }
    if (paused) {
        status |= MUSICPLAYER_STATUS_PAUSE;
    }
    gMPlayTable[player].info->status = status;
}

static void SyncAllPlayerStatuses(void)
{
    for (int i = 0; i < NUM_MUSIC_PLAYERS; i++) {
        SyncPlayerStatus(i);
    }
}

void m4aSoundInit(void)
{
    sSoundVSyncOff = FALSE;
    SyncAllPlayerStatuses();
}

void m4aSoundMode(u32 mode) { (void)mode; }

void m4aSoundVSyncOn(void) { sSoundVSyncOff = FALSE; }

void m4aSoundVSyncOff(void) { sSoundVSyncOff = TRUE; }

void m4aSoundMain(void)
{
    if (sSoundVSyncOff) {
        return;
    }
    ModAudio_BeginFrame();
    SyncAllPlayerStatuses();
}

void m4aSoundVSync(void)
{
    ModAudio_SubmitFrame(sSoundVSyncOff);
}

void m4aSoundSetFrozen(bool32 frozen) { ModAudio_SetFrozen(frozen); }

bool32 m4aSoundIsFrozen(void) { return ModAudio_IsFrozen(); }

void m4aSongNumStart(u16 n)
{
    ModAudio_Route(&n, MOD_AUDIO_START, NULL);
    SyncAllPlayerStatuses();
}

void m4aSongNumStartOrChange(u16 n)
{
    ModAudio_Route(&n, MOD_AUDIO_START_OR_CHANGE, NULL);
    SyncAllPlayerStatuses();
}

void m4aSongNumStartOrContinue(u16 n)
{
    ModAudio_Route(&n, MOD_AUDIO_START_OR_CONTINUE, NULL);
    SyncAllPlayerStatuses();
}

void m4aSongNumStop(u16 n)
{
    ModAudio_Route(&n, MOD_AUDIO_STOP, NULL);
    SyncAllPlayerStatuses();
}

void m4aSongNumContinue(u16 n)
{
    ModAudio_Route(&n, MOD_AUDIO_CONTINUE, NULL);
    SyncAllPlayerStatuses();
}

bool32 m4aSongNumStartOn(struct MP2KPlayerState *mplayInfo, u16 n, s8 pan)
{
    int p = PlayerIndex(mplayInfo);
    ModAudioRouted rt;
    bool32 ok;
    if (p < 0) {
        return FALSE;
    }
    memset(&rt, 0, sizeof(rt));
    ok = ModAudio_RouteOn(&n, p, (float)pan / 64.0f, &rt);
    SyncAllPlayerStatuses();
    return ok && rt.hosted;
}

bool32 m4aSongNumIsOn(struct MP2KPlayerState *mplayInfo, u16 n)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return FALSE;
    }
    return ModAudio_SongIsOn(p, n);
}

void MPlayStop(struct MP2KPlayerState *mplayInfo)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return;
    }
    ModAudio_PlayerPause(p);
    SyncPlayerStatus(p);
}

void m4aMPlayAllStop(void)
{
    ModAudio_PlayerAllStop();
    ModAudio_StopAllVoices();
    SyncAllPlayerStatuses();
}

void m4aMPlayAllContinue(void)
{
    ModAudio_PlayerAllContinue();
    SyncAllPlayerStatuses();
}

void m4aMPlayContinue(struct MP2KPlayerState *mplayInfo)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return;
    }
    ModAudio_PlayerContinue(p);
    SyncPlayerStatus(p);
}

void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return;
    }
    ModAudio_PlayerFade(p, (float)speed * 16.0f / 60.0f, FALSE);
    SyncPlayerStatus(p);
}

void m4aMPlayFadeOutTemporarily(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return;
    }
    ModAudio_PlayerFadeOutTemp(p, (float)speed * 16.0f / 60.0f);
    SyncPlayerStatus(p);
}

void m4aMPlayFadeIn(struct MP2KPlayerState *mplayInfo, u16 speed)
{
    int p = PlayerIndex(mplayInfo);
    if (p < 0) {
        return;
    }
    ModAudio_PlayerFade(p, (float)speed * 16.0f / 60.0f, TRUE);
    SyncPlayerStatus(p);
}

void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo)
{
    int p = PlayerIndex(mplayInfo);
    if (p >= 0) {
        ModAudio_PlayerImmInit(p);
    }
}

void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo)
{
    int p = PlayerIndex(mplayInfo);
    if (p >= 0) {
        ModAudio_PlayerSetTempoRaw(p, tempo);
    }
}

void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume)
{
    int p = PlayerIndex(mplayInfo);
    (void)trackBits;
    if (p >= 0) {
        ModAudio_PlayerSetVolume(p, (float)volume / 256.0f);
    }
}

void m4aMPlayPitchControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s16 pitch)
{
    int p = PlayerIndex(mplayInfo);
    (void)trackBits;
    if (p >= 0) {
        ModAudio_PlayerSetPitch(p, (float)pitch / 256.0f);
    }
}

void m4aMPlayPanpotControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s8 pan)
{
    int p = PlayerIndex(mplayInfo);
    (void)trackBits;
    if (p >= 0) {
        ModAudio_PlayerSetPan(p, (float)pan / 64.0f);
    }
}
