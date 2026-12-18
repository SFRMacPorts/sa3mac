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

/* Retained for code_2.c and multiplayer_link_lobby.c until Steps 3F / 6B retire them. */
const PlayableId kCharSelectSlotCharacters[PLAYABLE_COUNT] = {
    (PlayableId)CHARACTER_SONIC,
    (PlayableId)CHARACTER_TAILS,
    (PlayableId)CHARACTER_KNUCKLES,
    (PlayableId)CHARACTER_CREAM,
    (PlayableId)CHARACTER_AMY,
};

const u16 kCharSelectConfirmVoices[PLAYABLE_COUNT] = {
    SFX_VOICE_SONIC_OKAY,
    SFX_VOICE_TAILS_OKAY,
    SFX_VOICE_KNUCKLES_LETS_GO,
    SFX_VOICE_CREAM_HERE_WE_GO,
    SFX_VOICE_AMY_WOOHOO,
};

static const char *CharSelect_ModeName(CharSelectEntryKind createIndex)
{
    switch (createIndex) {
        case CHARSEL_ENTRY_STORY_SOLO:
            return "story";
        case CHARSEL_ENTRY_STORY_COOP:
            return "coop";
        case CHARSEL_ENTRY_VARIANT_2:
            return "mp_2";
        case CHARSEL_ENTRY_TA_RESULTS:
            return "time_attack";
        case CHARSEL_ENTRY_FACTORY:
            return "factory";
        default:
            return "story";
    }
}

void CharSelect_Create(CharSelectEntryKind createIndex)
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
    if (createIndex == CHARSEL_ENTRY_STORY_COOP) {
        u8 playerIndex = gStageData.playerIndex;
        gPlayers[PLAYER_SLOT_A].identityBits.character = CHARACTER_SONIC;
        gPlayers[PLAYER_SLOT_A].identityBits.partnerIndex = PLAYER_SLOT_B;
        gPlayers[PLAYER_SLOT_B].identityBits.character = CHARACTER_TAILS;
        gPlayers[PLAYER_SLOT_B].identityBits.partnerIndex = PLAYER_SLOT_A;
        for (i = 0; i < 2; i++) {
            if (playerIndex == i) {
                gPlayers[i].identityBits.inputSource = 1;
            } else {
                gPlayers[i].identityBits.inputSource = 3;
                gPlayers[i].identityBits.playerIndex = (u8)i;
            }
        }
    } else if (createIndex == CHARSEL_ENTRY_VARIANT_2) {
        u8 playerIndex = gStageData.playerIndex;
        gPlayers[PLAYER_SLOT_A].identityBits.character = CHARACTER_SONIC;
        gPlayers[PLAYER_SLOT_A].identityBits.partnerIndex = PLAYER_SLOT_C;
        gPlayers[PLAYER_SLOT_B].identityBits.character = CHARACTER_SONIC;
        gPlayers[PLAYER_SLOT_B].identityBits.partnerIndex = PLAYER_SLOT_D;
        gPlayers[PLAYER_SLOT_C].identityBits.character = CHARACTER_TAILS;
        gPlayers[PLAYER_SLOT_C].identityBits.partnerIndex = PLAYER_SLOT_A;
        gPlayers[PLAYER_SLOT_D].identityBits.character = CHARACTER_TAILS;
        gPlayers[PLAYER_SLOT_D].identityBits.partnerIndex = PLAYER_SLOT_B;
        for (i = 0; i < MULTI_ROSTER_SIZE; i++) {
            if (playerIndex == i) {
                gPlayers[i].identityBits.inputSource = 1;
            } else {
                gPlayers[i].identityBits.inputSource = 3;
                gPlayers[i].identityBits.playerIndex = (u8)i;
            }
        }
    }
    VideoConfig_SetInGameplayStage(FALSE);

    gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgFillTiles[i] = 0;
        gBgFillRects[i][0] = 0;
        gBgFillRects[i][1] = 0;
        gBgFillRects[i][2] = -1;
        gBgFillRects[i][3] = 0x40;
    }

    m4aMPlayAllStop();
    m4aSongNumStart(BGM_CHARACTER_SELECT);

    gDisplayControl |= DISPCNT_WIN0_ON;
    gWindowRegs[WINREG_WIN0H] = WIN_RANGE(0, DISPLAY_WIDTH);
    gWindowRegs[WINREG_WIN0V] = WIN_RANGE(0, DISPLAY_HEIGHT);
    gWindowRegs[WINREG_WININ] |= 0x3F;
    gWindowRegs[WINREG_WINOUT] |= 0x1F;
    gBlendRegs.ctrlBits = 0x3FFF;
    gBlendRegs.fadeAmount = 0x10;

    ModLuaScreens_OpenSimple("character_select", CharSelect_ModeName(createIndex), (int)createIndex, 0x100U, NULL);
}
