#ifndef INC_GAME_SHARED_STAGE_MUSIC_MANAGER_H
#define INC_GAME_SHARED_STAGE_MUSIC_MANAGER_H

#include "global.h"

void MusManager_StartStageTask(u16 song);
void CreateStageMusicManagerCue(int cue);
void MusManager_RequestSong(u16 songId);
void MusManager_RequestSongFadeIn(u16 songId);
void MusManager_StopAndSuspend(void);
void MusManager_ResumeWithSong(u16 songId);

// SA12: game/globals.h
typedef struct MusManagerRequests {
    u8 suspended;
    u8 songStartRequest;
    u8 invincibilityMusicRequest;
    u8 oneUpJingleRequest;
    u8 drowningMusicRequest;
    u8 fadeInOnResume;
    u16 fadeRequestSpeed;
    u16 song;
} MusManagerRequests; /* size: 0xC */

extern MusManagerRequests gMusManagerRequests;

#endif // INC_GAME_SHARED_STAGE_MUSIC_MANAGER_H
