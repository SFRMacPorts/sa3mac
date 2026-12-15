#include "global.h"
#include "core.h"

#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/music_manager.h"
#include "constants/move_states.h"

#include "lib/m4a/m4a.h"
#include "platform/shared/mod_audio.h"

#define SET_UNK5(v) gMusicManagerState.unk5 = (v);

void Task_StageMusicManager(void);
void MusManager_UpdateBgmParams(void);
void MusManager_Fadeout(u16 fadeoutSpeed);
void MusManager_TempoSettings(void);

MusicManagerState ALIGNED(8) gMusicManagerState = { 0 };

// sa3.audio.music (mod_audio.h): a mod can make another cue the stage's song, and can keep the
// manager from starting the stage's song (unk0, the hold the game itself uses at act clear and
// game over). Both are forgotten as soon as the game sets the song or the hold itself.
static bool8 sModSong; // gMusicManagerState.song was set by a mod; sStageSong is the game's
static bool8 sModHold; // unk0 was set by a mod
static u16 sStageSong;

bool32 MusManager_IsActive(void)
{
    struct Task *t = gTaskPtrs[0];
    while (TASK_IS_NOT_NULL(t)) {
        if (t->main == Task_StageMusicManager) {
            return TRUE;
        }
        t = (struct Task *)TASK_PTR(t->next);
    }
    return FALSE;
}

void MusManager_SetSong(u16 song)
{
    if (!sModSong) {
        sStageSong = gMusicManagerState.song;
        sModSong = TRUE;
    }
    gMusicManagerState.song = song;
}

void MusManager_RestoreSong(void)
{
    if (sModSong) {
        gMusicManagerState.song = sStageSong;
        sModSong = FALSE;
    }
}

bool32 MusManager_IsHeld(void) { return gMusicManagerState.unk0 != 0; }

void MusManager_SetHeld(bool32 held)
{
    if (held) {
        if (gMusicManagerState.unk0 == 0) {
            gMusicManagerState.unk0 = 0xFF;
            sModHold = TRUE;
        }
    } else if (sModHold) {
        gMusicManagerState.unk0 = 0;
        sModHold = FALSE;
    }
}

#define MM_PLAYER_1 (gPlayers[gStageData.playerIndex])

void Task_StageMusicManager(void)
{
    /* All stage jingles resolve through the cue registry (stage overrides or default cues). */
    int drowningCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_DROWNING);
    int invincibilityCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_INVINCIBILITY);
    int oneUpCue = ModAudio_StageJingleCue(MOD_STAGE_JINGLE_1_UP);

    bool32 onDrowning = (drowningCue > 0) && ModAudio_SongIsOn(0, drowningCue);
    bool32 onInvincibility = (invincibilityCue > 0) && ModAudio_SongIsOn(0, invincibilityCue);
    bool32 on1Up = (oneUpCue > 0) && ModAudio_SongIsOn(0, oneUpCue);

    if (gMusicManagerState.unk0 == 0) {
        u32 moveState = MM_PLAYER_1.moveState;
        if (!(moveState & MOVESTATE_DEAD)) {
            if (gMusicManagerState.fadeoutSpeed != 0) {
                MusManager_Fadeout(gMusicManagerState.fadeoutSpeed);
                sModHold = FALSE;

                gMusicManagerState.unk0 = 0xFF;
                gMusicManagerState.fadeoutSpeed = 0;
                SET_UNK5(1);
            } else if (onDrowning && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
                       && !(gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)) {
                do {
                    if (moveState & MOVESTATE_80) {
                        if (MM_PLAYER_1.unk56 != 14) {
                            break;
                        }
                        if (MM_PLAYER_1.unk57 != 60) {
                            break;
                        }
                    }
                    if (drowningCue > 0) {
                        m4aSongNumStop((u16)drowningCue);
                    }
                } while (0);
                gMusicManagerState.unk2 = 0;
                gMusicManagerState.unk3 = 0;
                SET_UNK5(1);
            } else if (gMusicManagerState.unk4 != 0) {
                gMusicManagerState.unk4 = 0;
                SET_UNK5(1);

                if (drowningCue > 0) {
                    m4aSongNumStart((u16)drowningCue);
                }
            } else if (onInvincibility && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
                       && !(gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)
                       && !(MM_PLAYER_1.framesInvincible > 0)) {
                SET_UNK5(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStop((u16)invincibilityCue);
                }
            } else if (!on1Up && !onInvincibility
                       && !(MM_PLAYER_1.framesInvincible <= 0)
                       && (gMusicManagerState.unk2 == 0)) {
                gMusicManagerState.unk2 = 0;
                SET_UNK5(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStart((u16)invincibilityCue);
                }
            } else if (gMusicManagerState.unk2 != 0) {
                gMusicManagerState.unk2 = 0;
                SET_UNK5(1);
                if (invincibilityCue > 0) {
                    m4aSongNumStart((u16)invincibilityCue);
                }
            } else if (gMusicManagerState.unk3 != 0) {
                gMusicManagerState.unk3 = 0;
                SET_UNK5(1);
                if (oneUpCue > 0) {
                    m4aSongNumStart((u16)oneUpCue);
                }
            } else if (gMusicManagerState.unk1) {
                if (gMusicManagerState.song != 0) {
                    m4aSongNumStart(gMusicManagerState.song);
                }
                if (gMusicManagerState.unk1 == 2) {
                    gMusicManagerState.unk5 = 0;
                    MusManager_UpdateBgmParams();
                }
                gMusicManagerState.unk1 = 0;
                MusManager_TempoSettings();
            } else if (((gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK) == 0)
                       || (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)) {
                if (gMusicManagerState.song != 0) {
                    m4aSongNumStartOrContinue(gMusicManagerState.song);
                    if (gMusicManagerState.unk5) {
                        gMusicManagerState.unk5 = 0;
                        MusManager_UpdateBgmParams();
                    }
                }
            } else {
                MusManager_TempoSettings();
            }
        }
    }
}
#undef MM_PLAYER_1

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

    TaskCreate(Task_StageMusicManager, 0, 0x4000, 0, NULL);
    sModSong = FALSE;
    sModHold = FALSE;

    gMusicManagerState.song = resolved;
    gMusicManagerState.unk1 = silent ? 0 : 1;
    gMusicManagerState.unk0 = silent ? 0xFF : 0;
    gMusicManagerState.unk2 = 0;
    gMusicManagerState.unk3 = 0;
    gMusicManagerState.unk4 = 0;
    SET_UNK5(0)
    gMusicManagerState.fadeoutSpeed = 0;
}

void CreateStageMusicManager(u16 song)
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

void sub_80299D4(u16 song)
{
    sModSong = FALSE;
    sModHold = FALSE;
    gMusicManagerState.unk0 = 0;
    gMusicManagerState.song = song;
    gMusicManagerState.unk1 = 1;
}

void sub_80299E8(u16 song)
{
    sModSong = FALSE;
    sModHold = FALSE;
    gMusicManagerState.unk0 = 0;
    gMusicManagerState.song = song;
    gMusicManagerState.unk1 = 2;
}

void sub_80299FC(void)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
    MPlayStop(bgmInfo);
    sModHold = FALSE; // the game's own hold now
    gMusicManagerState.unk0 = (u8)-1;
}

void sub_8029A18(u16 song)
{
    m4aSongNumStartOrContinue(song);
    sModHold = FALSE;
    gMusicManagerState.unk0 = 0;
}

void MusManager_UpdateBgmParams(void)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    m4aMPlayImmInit(bgmInfo);
    m4aMPlayVolumeControl(bgmInfo, 0xFF, 4);
    m4aMPlayFadeIn(bgmInfo, 4);

    MusManager_TempoSettings();
}

void MusManager_Fadeout(u16 fadeoutSpeed)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    m4aMPlayFadeOutTemporarily(bgmInfo, fadeoutSpeed / 16);

    MusManager_TempoSettings();
}

void MusManager_TempoSettings(void)
{
    Player *p = &gPlayers[gStageData.playerIndex];
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;

    if (p->timerSpeedup > 0) {
        m4aMPlayTempoControl(bgmInfo, Q(2.0));
    } else if (p->timerSlowItem > 0) {
        m4aMPlayTempoControl(bgmInfo, Q(0.5));
    } else {
        m4aMPlayTempoControl(bgmInfo, Q(1.0));
    }
}
