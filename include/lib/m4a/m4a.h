#ifndef GUARD_M4A_H
#define GUARD_M4A_H

#include "lib/m4a/m4a_internal.h"

extern struct SoundMixerState gSoundInfo;

extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern struct MP2KPlayerState gMPlayInfo_SE3;

void m4aSoundVSync(void);

void m4aSoundInit(void);
void m4aSoundMain(void);
// Hold everything that is sounding (overlay menu open, game paused) or let it go on.
// While held, the songs and notes that were playing stay silent and keep their place; a song started
// meanwhile (a menu cue) plays normally. Both ends fade over one frame, so nothing clicks.
// The caller keeps calling m4aSoundMain / m4aSoundVSync once per frame while held.
void m4aSoundSetFrozen(bool32 frozen);
bool32 m4aSoundIsFrozen(void);
void m4aSongNumStart(u16);
void m4aSongNumStartOrChange(u16);
void m4aSongNumStartOrContinue(u16);
void m4aSongNumStop(u16 n);
void m4aSongNumContinue(u16 n);
// Starts song `n` on a player the caller chooses instead of the song table's, through the cue
// registry like every other start. `pan` is -64 .. 63 as for m4aMPlayPanpotControl; it is what
// a mod sound that plays instead is panned by. TRUE: the sequencer was given the song for
// `mplayInfo` (the caller goes on to set that player up, as after MPlayStart); FALSE: there is
// nothing for the sequencer to do (cancelled, or a mod sound played instead).
bool32 m4aSongNumStartOn(struct MP2KPlayerState *mplayInfo, u16 n, s8 pan);
// A replaced sample (mod_loader.c) is going away: channels reading from it stop.
void m4aSoundReleaseWave(const void *wave, size_t size);
void m4aMPlayAllStop(void);
void m4aMPlayAllContinue(void);
void m4aMPlayContinue(struct MP2KPlayerState *mplayInfo);
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayFadeOutTemporarily(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayFadeIn(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo);

void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);
void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume);
void m4aMPlayPitchControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s16 pitch);
void m4aMPlayPanpotControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s8 pan);

// "Is the song on this player the one a start of number n began?" What the game used to ask with
// songHeader == gSongTable[n].header; it also holds when a mod sound plays in place of n.
bool32 m4aSongNumIsOn(struct MP2KPlayerState *mplayInfo, u16 n);
#define IS_ACTIVE_SONG(music_player_ID, song_ID) m4aSongNumIsOn(gMPlayTable[music_player_ID].info, (song_ID))
#define MUSIC_PLAYER_BGM                         0
#define MUSIC_PLAYER_SE1                         1
#define MUSIC_PLAYER_SE2                         2
#define MUSIC_PLAYER_SE3                         3

#endif // GUARD_M4A_H
