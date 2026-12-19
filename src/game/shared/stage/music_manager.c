#include "global.h"
#include "core.h"

#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/music_manager.h"
#include "constants/move_states.h"

#include "lib/m4a/m4a.h"
#include "platform/shared/mod_audio.h"

#define SET_FADE_IN_ON_RESUME(v) gMusManagerRequests.fadeInOnResume = (v);

void MusManager_TaskServeRequests(void);
void MusManager_ResetBgmFadeIn(void);
void MusManager_FadeBgmTemporarily(u16 fadeoutSpeed);
void MusManager_ApplyItemTempo(void);

MusManagerRequests ALIGNED(8) gMusManagerRequests = { 0 };

// sa3.audio.music (mod_audio.h): a mod can make another cue the stage's song, and can keep the
// manager from starting the stage's song (suspended, the hold the game itself uses at act clear and
// game over). Both are forgotten as soon as the game sets the song or the hold itself.
static bool8 sModSong; // gMusManagerRequests.song was set by a mod; sStageSong is the game's
static bool8 sModHold; // suspended was set by a mod
static u16 sStageSong;

bool32 MusManager_IsActive(void)
{
    struct TaskNode *t = gTaskSlotOrder[0];
    while (TASK_REF_IS_SET(t)) {
        if (t->entryFn == MusManager_TaskServeRequests) {
            return TRUE;
        }
        t = (struct TaskNode *)TASK_REF_TO_ADDR(t->nextLink);
    }
    return FALSE;
}

void MusManager_SetSong(u16 song)
{
    if (!sModSong) {
        sStageSong = gMusManagerRequests.song;
        sModSong = TRUE;
    }
    gMusManagerRequests.song = song;
}

void MusManager_RestoreSong(void)
{
    if (sModSong) {
        gMusManagerRequests.song = sStageSong;
        sModSong = FALSE;
    }
}

bool32 MusManager_IsHeld(void) { return gMusManagerRequests.suspended != 0; }

void MusManager_SetHeld(bool32 held)
{
    if (held) {
        if (gMusManagerRequests.suspended == 0) {
            gMusManagerRequests.suspended = 0xFF;
            sModHold = TRUE;
        }
    } else if (sModHold) {
        gMusManagerRequests.suspended = 0;
        sModHold = FALSE;
    }
}

#define MUSIC_LEAD_PLAYER (gPlayers[gStageData.playerIndex])

void MusManager_TaskServeRequests(void)
{
    /* All stage jingles resolve through the cue registry (stage overrides or default cues). */
    int drowningCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_DROWNING);
    int invincibilityCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_INVINCIBILITY);
    int oneUpCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_1_UP);

    bool32 onDrowning = (drowningCue > 0) && ModAudio_SongIsOn(0, drowningCue);
    bool32 onInvincibility = (invincibilityCue > 0) && ModAudio_SongIsOn(0, invincibilityCue);
    bool32 on1Up = (oneUpCue > 0) && ModAudio_SongIsOn(0, oneUpCue);

    if (gMusManagerRequests.suspended == 0) {
        u32 moveState = MUSIC_LEAD_PLAYER.moveState;
        if (!(moveState & MOVE_FLAG_DEAD)) {
            if (gMusManagerRequests.fadeRequestSpeed != 0) {
                MusManager_FadeBgmTemporarily(gMusManagerRequests.fadeRequestSpeed);
                sModHold = FALSE;

                gMusManagerRequests.suspended = 0xFF;
                gMusManagerRequests.fadeRequestSpeed = 0;
                SET_FADE_IN_ON_RESUME(1);
            } else if (onDrowning && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
                       && !(gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)) {
                do {
                    if (moveState & MOVE_FLAG_UNDERWATER) {
                        if (MUSIC_LEAD_PLAYER.airLeft != 14) {
                            break;
                        }
                        if (MUSIC_LEAD_PLAYER.airTickTimer != 60) {
                            break;
                        }
                    }
                    if (drowningCue > 0) {
                        m4aSongNumStop((u16)drowningCue);
                    }
                } while (0);
                gMusManagerRequests.invincibilityMusicRequest = 0;
                gMusManagerRequests.oneUpJingleRequest = 0;
                SET_FADE_IN_ON_RESUME(1);
            } else if (gMusManagerRequests.drowningMusicRequest != 0) {
                gMusManagerRequests.drowningMusicRequest = 0;
                SET_FADE_IN_ON_RESUME(1);

                if (drowningCue > 0) {
                    m4aSongNumStart((u16)drowningCue);
                }
            } else if (onInvincibility && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
                       && !(gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)
                       && !(MUSIC_LEAD_PLAYER.starPowerFrames > 0)) {
                SET_FADE_IN_ON_RESUME(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStop((u16)invincibilityCue);
                }
            } else if (!on1Up && !onInvincibility
                       && !(MUSIC_LEAD_PLAYER.starPowerFrames <= 0)
                       && (gMusManagerRequests.invincibilityMusicRequest == 0)) {
                gMusManagerRequests.invincibilityMusicRequest = 0;
                SET_FADE_IN_ON_RESUME(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStart((u16)invincibilityCue);
                }
            } else if (gMusManagerRequests.invincibilityMusicRequest != 0) {
                gMusManagerRequests.invincibilityMusicRequest = 0;
                SET_FADE_IN_ON_RESUME(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStart((u16)invincibilityCue);
                }
            } else if (gMusManagerRequests.oneUpJingleRequest != 0) {
                gMusManagerRequests.oneUpJingleRequest = 0;
                SET_FADE_IN_ON_RESUME(1);
                if (oneUpCue > 0) {
                    m4aSongNumStart((u16)oneUpCue);
                }
            } else if (gMusManagerRequests.songStartRequest) {
                if (gMusManagerRequests.song != 0) {
                    m4aSongNumStart(gMusManagerRequests.song);
                }
                if (gMusManagerRequests.songStartRequest == 2) {
                    gMusManagerRequests.fadeInOnResume = 0;
                    MusManager_ResetBgmFadeIn();
                }
                gMusManagerRequests.songStartRequest = 0;
                MusManager_ApplyItemTempo();
            } else if (((gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK) == 0)
                       || (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)) {
                if (gMusManagerRequests.song != 0) {
                    m4aSongNumStartOrContinue(gMusManagerRequests.song);
                    if (gMusManagerRequests.fadeInOnResume) {
                        gMusManagerRequests.fadeInOnResume = 0;
                        MusManager_ResetBgmFadeIn();
                    }
                }
            } else {
                MusManager_ApplyItemTempo();
            }
        }
    }
}
#undef MUSIC_LEAD_PLAYER

void CreateStageMusicManagerCue(int cue)
{
    int stageCue = ModAudio_StageMusicCue();
    u16 resolved = 0;
    bool32 silent = FALSE;

    if (cue == 0) {
        silent = TRUE;
    } else if (cue >= MOD_AUDIO_CUE_BASE) {
        resolved = (u16)cue;
    } else if (stageCue == 0) {
        silent = TRUE;
    } else if (stageCue >= MOD_AUDIO_CUE_BASE) {
        resolved = (u16)stageCue;
    } else if (cue > 0) {
        resolved = (u16)cue;
    }

    Tasks_Spawn(MusManager_TaskServeRequests, 0, 0x4000, 0, NULL);
    sModSong = FALSE;
    sModHold = FALSE;

    gMusManagerRequests.song = resolved;
    gMusManagerRequests.songStartRequest = silent ? 0 : 1;
    gMusManagerRequests.suspended = silent ? 0xFF : 0;
    gMusManagerRequests.invincibilityMusicRequest = 0;
    gMusManagerRequests.oneUpJingleRequest = 0;
    gMusManagerRequests.drowningMusicRequest = 0;
    SET_FADE_IN_ON_RESUME(0)
    gMusManagerRequests.fadeRequestSpeed = 0;
}

void MusManager_StartStageTask(u16 song)
{
    int stageCue = ModAudio_StageMusicCue();
    if (stageCue == 0) {
        CreateStageMusicManagerCue(0);
    } else if (stageCue >= MOD_AUDIO_CUE_BASE) {
        CreateStageMusicManagerCue(stageCue);
    } else {
        CreateStageMusicManagerCue((int)song);
    }
}

void MusManager_RequestSong(u16 song)
{
    sModSong = FALSE;
    sModHold = FALSE;
    gMusManagerRequests.suspended = 0;
    gMusManagerRequests.song = song;
    gMusManagerRequests.songStartRequest = 1;
}

void MusManager_RequestSongFadeIn(u16 song)
{
    sModSong = FALSE;
    sModHold = FALSE;
    gMusManagerRequests.suspended = 0;
    gMusManagerRequests.song = song;
    gMusManagerRequests.songStartRequest = 2;
}

void MusManager_StopAndSuspend(void)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
    MPlayStop(bgmInfo);
    sModHold = FALSE; // the game's own hold now
    gMusManagerRequests.suspended = (u8)-1;
}

void MusManager_ResumeWithSong(u16 song)
{
    m4aSongNumStartOrContinue(song);
    sModHold = FALSE;
    gMusManagerRequests.suspended = 0;
}

void MusManager_ResetBgmFadeIn(void)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    m4aMPlayImmInit(bgmInfo);
    m4aMPlayVolumeControl(bgmInfo, 0xFF, 4);
    m4aMPlayFadeIn(bgmInfo, 4);

    MusManager_ApplyItemTempo();
}

void MusManager_FadeBgmTemporarily(u16 fadeoutSpeed)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    m4aMPlayFadeOutTemporarily(bgmInfo, fadeoutSpeed / 16);

    MusManager_ApplyItemTempo();
}

void MusManager_ApplyItemTempo(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    if (p->speedShoesFrames > 0) {
        m4aMPlayTempoControl(bgmInfo, Q(2.0));
    } else if (p->slowItemFrames > 0) {
        m4aMPlayTempoControl(bgmInfo, Q(0.5));
    } else {
        m4aMPlayTempoControl(bgmInfo, Q(1.0));
    }
}
