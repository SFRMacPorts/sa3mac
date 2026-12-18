/* General module of stub of functions that have not been decompiled */

#include "global.h"
#include "core.h"
#include "mp_link_sync.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "constants/songs.h"

u8 gLinkLobbyPeerCharacters[4] = { 0 };
u32 gLinkSessionPlayerIds[4] = { 0 };
u16 gLinkSessionHandshakePayloads[4][6] = { 0 };
u8 gMpLinkSyncEventQueue[8][5] = { 0 };

void *ewram_end = 0;
void *iwram_end = 0;
char gNumMusicPlayers = 4;
int gMaxLines = 0;

u8 gMultiBootAssetBlock[0xA000] = {};
u8 gEntitiesManagerDecompBuf[0x2000] = {};
ScreenFadeState gGameOverFade = {};
u8 gVsRivalWinTally[4][4] = { 0 };
MpLinkSession gMpLinkSyncSession = {};
PlayerActor gPlayers[4] = { 0 };
u8 gBonusGameDefeatedCount = 0;
StageSession gStageData = {};
SaveProfile gLoadedSaveGame = {};
SaveProfile gSaveGameShadow = {};
SaveSectorImage gSaveSectorData = {};
u8 sGBPInterruptState = 0;

void Stop() { }

void /* 0x080C7558 */ SoundBiasReset() { }
void /* 0x080C7560 */ SoundBiasSet() { }

typedef struct PlayerFxAfterImageFrame {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u32 moveState;
    /* 0x10 */ s16 animId;
    /* 0x12 */ s16 rotation;
    /* 0x14 */ s8 variantId;
    /* 0x15 */ s8 playbackRate;
} PlayerFxAfterImageFrame; /* size: 0x18 */
typedef struct PlayerFxAfterImageHistory {
    PlayerFxAfterImageFrame frames[8];
    PlayerActor *owner;
    u8 index;
} PlayerFxAfterImageHistory;

PlayerFxAfterImageHistory gPlayerAfterImageHistory = {};
PlayerDrawBlock gPlayerBodyDrawBlocks[4] = {};
