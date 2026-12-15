/*
 * Character Select Screen — Thin C Host (Step 3E).
 *
 * All presentation, roster wheel, lock/disable enforcement, team preview, and
 * voice playback live in data/lua/screens/character_select.lua via sa3.screens.
 */

#include "global.h"
#include "core.h"
#include "flags.h"
#include "constants/characters.h"
#include "constants/songs.h"
#include "game/sa3/character_select.h"
#include "game/sa3/stage/stage.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

/* Retained for code_2.c and sio_debug_code_maybe.c until Steps 3F / 6B retire them. */
const ECharacters gCharSelect_DisplayOrder[NUM_CHARACTERS] = {
    (ECharacters)SONIC,
    (ECharacters)TAILS,
    (ECharacters)KNUCKLES,
    (ECharacters)CREAM,
    (ECharacters)AMY,
};

const u16 gCharacterSelectedVoices[NUM_CHARACTERS] = {
    VOICE__SONIC__OKAY,
    VOICE__TAILS__OKAY,
    VOICE__KNUCKLES__LETS_GO,
    VOICE__CREAM__HERE_WE_GO,
    VOICE__AMY__WOOHOO,
};

static const char *CharSelect_ModeName(ECharSelectCreateIndex createIndex)
{
    switch (createIndex) {
        case CSCI_STORY_SINGLE:
            return "story";
        case CSCI_STORY_COOP:
            return "coop";
        case CSCI_2:
            return "mp_2";
        case CSCI_TIME_ATTACK_RESULTS:
            return "time_attack";
        case CSCI_SONIC_FACTORY:
            return "factory";
        default:
            return "story";
    }
}

void CreateCharacterSelect(ECharSelectCreateIndex createIndex)
{
    int i;

    ModEvent_Screen("character_select");
    {
        u8 priorPlayerIdx = (u8)(gStageData.playerIndex & 1);
        u8 priorPartnerIdx = (u8)((priorPlayerIdx + 1) & 1);
        int priorP1 = ModChar_GetPlayerChar(&gPlayers[priorPlayerIdx]);
        int priorP2 = ModChar_GetPlayerChar(&gPlayers[priorPartnerIdx]);
        ModLuaScreens_SavePriorTeam(priorP1, priorP2);
    }
    ModChar_ClearPlayerChars();
    if (createIndex == CSCI_STORY_COOP) {
        u8 playerIndex = gStageData.playerIndex;
        gPlayers[PLAYER_1].charFlags.character = SONIC;
        gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
        gPlayers[PLAYER_2].charFlags.character = TAILS;
        gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
        for (i = 0; i < 2; i++) {
            if (playerIndex == i) {
                gPlayers[i].charFlags.someIndex = 1;
            } else {
                gPlayers[i].charFlags.someIndex = 3;
                gPlayers[i].charFlags.playerIndex = (u8)i;
            }
        }
    } else if (createIndex == CSCI_2) {
        u8 playerIndex = gStageData.playerIndex;
        gPlayers[PLAYER_1].charFlags.character = SONIC;
        gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_3;
        gPlayers[PLAYER_2].charFlags.character = SONIC;
        gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_4;
        gPlayers[PLAYER_3].charFlags.character = TAILS;
        gPlayers[PLAYER_3].charFlags.partnerIndex = PLAYER_1;
        gPlayers[PLAYER_4].charFlags.character = TAILS;
        gPlayers[PLAYER_4].charFlags.partnerIndex = PLAYER_2;
        for (i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
            if (playerIndex == i) {
                gPlayers[i].charFlags.someIndex = 1;
            } else {
                gPlayers[i].charFlags.someIndex = 3;
                gPlayers[i].charFlags.playerIndex = (u8)i;
            }
        }
    }
    VideoConfig_SetInGameplayStage(FALSE);

    gDispCnt = DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgSprites_Unknown1[i] = 0;
        gBgSprites_Unknown2[i][0] = 0;
        gBgSprites_Unknown2[i][1] = 0;
        gBgSprites_Unknown2[i][2] = -1;
        gBgSprites_Unknown2[i][3] = 0x40;
    }

    m4aMPlayAllStop();
    m4aSongNumStart(MUS_CHARACTER_SELECT);

    gDispCnt |= DISPCNT_WIN0_ON;
    gWinRegs[WINREG_WIN0H] = WIN_RANGE(0, DISPLAY_WIDTH);
    gWinRegs[WINREG_WIN0V] = WIN_RANGE(0, DISPLAY_HEIGHT);
    gWinRegs[WINREG_WININ] |= 0x3F;
    gWinRegs[WINREG_WINOUT] |= 0x1F;
    gBldRegs.bldCnt = 0x3FFF;
    gBldRegs.bldY = 0x10;

    ModLuaScreens_OpenSimple("character_select", CharSelect_ModeName(createIndex), (int)createIndex, 0x100U, NULL);
}
