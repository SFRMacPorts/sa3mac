/* General module of stub of functions that have not been decompiled */

#include "global.h"
#include "core.h"
#include "multi_sio_stuff.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "constants/songs.h"

u8 gUnknown_030010AC[4] = { 0 };
u32 gUnknown_0300106C[4] = { 0 };
u16 gUnknown_0300107C[4][6] = { 0 };
u8 gUnknown_03001CC0[8][5] = { 0 };

void *ewram_end = 0;
void *iwram_end = 0;
char gNumMusicPlayers = 4;
int gMaxLines = 0;

u8 gUnknown_02035000[0xA000] = {};
u8 gUnknown_0203F000[0x1000] = {};
ScreenFade gUnknown_030010C0 = {};
u8 gUnknown_03000970[4][4] = { 0 };
Struct_03001060 gUnknown_03001060 = {};
Player gPlayers[4] = { 0 };
u8 gUnknown_03001D00 = 0;
StageData gStageData = {};
SaveGame gLoadedSaveGame = {};
SaveGame gUnknown_03000980 = {};
SaveSectorData gSaveSectorData = {};
u8 sGBPInterruptState = 0;

void Stop() { }

void /* 0x080C7558 */ SoundBiasReset() { }
void /* 0x080C7560 */ SoundBiasSet() { }

typedef struct SomeSubStruct_3001BF0 {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u32 moveState;
    /* 0x10 */ s16 anim2;
    /* 0x12 */ s16 rotation;
    /* 0x14 */ s8 state1;
    /* 0x15 */ s8 animSpeed;
} SomeSubStruct_3001BF0; /* size: 0x18 */
typedef struct Strc_03001BF0 {
    SomeSubStruct_3001BF0 unk0[8];
    Player *unkC0;
    u8 index;
} Strc_03001BF0;

Strc_03001BF0 gUnknown_03001BF0 = {};
PlayerSpriteInfo gUnknown_030010D0 = {};
PlayerSpriteInfo gUnknown_0300110C = {};
PlayerSpriteInfo gUnknown_03001B00[4] = {};
