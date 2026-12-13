#include "global.h"
#include "core.h"

//#include "game/globals.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/music_manager.h"
#include "constants/move_states.h"

#include "lib/m4a/m4a.h"

#include "constants/songs.h"

#define SET_UNK5(v) gMusicManagerState.unk5 = (v);

void Task_StageMusicManager(void);
// static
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

#if 0
ALIGNED(4)
const u16 gLevelSongs[] = {
};

const static u16 sBossSongIndices[] = {
};

#endif // if 0

// (95% regalloc) https://decomp.me/scratch/UtYve
#define MM_PLAYER_1 (gPlayers[gStageData.playerIndex])

void Task_StageMusicManager(void)
{
    // "Which song is on the music player" is asked by number: the answer also holds when a mod
    // sound plays in place of the song (mod_audio.h, ModAudio_SongIsOn).
    bool32 onDrowning = m4aSongNumIsOn(&gMPlayInfo_BGM, MUS_DROWNING);
    bool32 onInvincibility = m4aSongNumIsOn(&gMPlayInfo_BGM, MUS_INVINCIBILITY);
    bool32 on1Up = m4aSongNumIsOn(&gMPlayInfo_BGM, MUS_1_UP);

    if (gMusicManagerState.unk0 == 0) {
        u32 moveState = MM_PLAYER_1.moveState;
        if (!(moveState & MOVESTATE_DEAD)) {
                if (gMusicManagerState.fadeoutSpeed != 0) {
                MusManager_Fadeout(gMusicManagerState.fadeoutSpeed);
                sModHold = FALSE;

                gMusicManagerState.unk0 = 0xFF;
                gMusicManagerState.fadeoutSpeed = 0;
                SET_UNK5(1);
            } else
                if (onDrowning && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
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
                        m4aSongNumStop(MUS_DROWNING);
                    } while (0);
                    gMusicManagerState.unk2 = 0;
                    gMusicManagerState.unk3 = 0;
                    SET_UNK5(1);
                } else if (gMusicManagerState.unk4 != 0) {
                    gMusicManagerState.unk4 = 0;
                    SET_UNK5(1);

                    m4aSongNumStart(MUS_DROWNING);
                } else if (onInvincibility && (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK)
                           && !(gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)
                       && !(MM_PLAYER_1.framesInvincible > 0)
                ) {
                    SET_UNK5(1);
                    m4aSongNumStop(MUS_INVINCIBILITY);
                } else if (!on1Up && !onInvincibility
                       && !(MM_PLAYER_1.framesInvincible <= 0)
                           && (gMusicManagerState.unk2 == 0)) {
                    gMusicManagerState.unk2 = 0;
                    SET_UNK5(1);
                    m4aSongNumStart(MUS_INVINCIBILITY);
                } else if (gMusicManagerState.unk2 != 0) {
                    gMusicManagerState.unk2 = 0;
                    SET_UNK5(1);
                    m4aSongNumStart(MUS_INVINCIBILITY);
                } else if (gMusicManagerState.unk3 != 0) {
                    gMusicManagerState.unk3 = 0;
                    SET_UNK5(1);
                    m4aSongNumStart(MUS_1_UP);
                } else if (gMusicManagerState.unk1) {
                    m4aSongNumStart(gMusicManagerState.song);
                    if (gMusicManagerState.unk1 == 2) {
                        gMusicManagerState.unk5 = 0;
                        MusManager_UpdateBgmParams();
                    }
                    gMusicManagerState.unk1 = 0;
                    MusManager_TempoSettings();

                } else if (((gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_TRACK) == 0)
                           || (gMPlayInfo_BGM.status & MUSICPLAYER_STATUS_PAUSE)) {
                    // if ((gMusicManagerState.unk1 & (0x10 | 0x20 | 0x40 | 0x80)) == 0x20)
                    {
                        m4aSongNumStartOrContinue(gMusicManagerState.song);
                        if (gMusicManagerState.unk5) {
                            gMusicManagerState.unk5 = 0;
                            MusManager_UpdateBgmParams();
                        }
                    }
                    // else
                    {
                        //  MusManager_UpdateBgmParams();
                    }
                } else {
                    MusManager_TempoSettings();
                }
        }
    }
}
#undef MM_PLAYER_1

void CreateStageMusicManager(u16 song)
{
    TaskCreate(Task_StageMusicManager, 0, 0x4000, 0, NULL);
    sModSong = FALSE;
    sModHold = FALSE;

    gMusicManagerState.song = song;
    gMusicManagerState.unk1 = 1;
    gMusicManagerState.unk0 = 0;
    gMusicManagerState.unk2 = 0;
    gMusicManagerState.unk3 = 0;
    gMusicManagerState.unk4 = 0;
    SET_UNK5(0)
    gMusicManagerState.fadeoutSpeed = 0;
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

void sub_80299FC()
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

// static
void MusManager_UpdateBgmParams(void)
{
    struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
    Player *p;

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
    Player *p;
    p = &gPlayers[gStageData.playerIndex];

    if (p->timerSpeedup > 0) {
        // TODO: Probably a macro...
        struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
        m4aMPlayTempoControl(bgmInfo, Q(2.0));
    } else if (p->timerSlowItem > 0) {
        struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
        m4aMPlayTempoControl(bgmInfo, Q(0.5));
    } else {
        struct MP2KPlayerState *bgmInfo = &gMPlayInfo_BGM;
        m4aMPlayTempoControl(bgmInfo, Q(1.0));
    }
}
