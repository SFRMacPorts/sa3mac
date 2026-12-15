#ifndef GUARD_STAGE_MUSIC_MANAGER_H
#define GUARD_STAGE_MUSIC_MANAGER_H

#include "global.h"

void CreateStageMusicManager(u16 song);
void CreateStageMusicManagerCue(int cue);
void sub_80299D4(u16 songId);
void sub_80299E8(u16 songId);
void sub_80299FC(void);
void sub_8029A18(u16 songId);

// SA12: game/globals.h
typedef struct MusicManagerState {
    u8 unk0;
    u8 unk1;
    u8 unk2;
    u8 unk3;
    u8 unk4;
    u8 unk5;
    u16 fadeoutSpeed;
    u16 song;
} MusicManagerState; /* size: 0xC */

extern MusicManagerState gMusicManagerState;

#endif // GUARD_STAGE_MUSIC_MANAGER_H
