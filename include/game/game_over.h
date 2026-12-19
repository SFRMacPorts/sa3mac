#ifndef INC_GAME_GAME_OVER_H
#define INC_GAME_GAME_OVER_H

#include "global.h"

// The module name is very probably different, because it covers more than the Game Over screen.

void StageController_TaskVsResolveWinner(void); // Installed as taskStageController->entryFn by mp_link_sync when a VS round ends

void StageController_WarpToZoneAct1(u8 zone);
void StageController_DestroyPlayersAndCamera(void);
void StageController_NoopA(void);
void StageController_NoopB(void);
void StageController_NoopC(void);
void StageStats_AddLivesSilently(u16 param0);
void StageAudio_PlaySong(u16 song);
void StageAudio_PlaySongOrContinue(u16 song);
void StageAudio_StopSong(u16 song); // StopSong?

#endif // INC_GAME_GAME_OVER_H
