/*
 * Multiplayer Character Select Screen — Thin C Host (Step 3E).
 *
 * Bridges CharSelectLinkData to data/lua/screens/character_select_mp.lua via sa3.screens.
 */

#include "global.h"
#include "core.h"
#include "constants/songs.h"
#include "game/sa3/character_select.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

typedef struct {
    CharSelectLinkData *strcEC;
} MpCharSelectBridge;

static void Task_MpCharSelectBridge(void)
{
    MpCharSelectBridge *b = TASK_PAYLOAD(gRunningTask);
    if (!ModLuaScreens_IsOpen("character_select_mp")) {
        if (b != NULL && b->strcEC != NULL) {
            b->strcEC->displayIndex = (u8)gPlayers[PLAYER_SLOT_A].identityBits.character;
            b->strcEC->readyFlag = 0;
        }
        Tasks_Kill(gRunningTask);
    }
}

void CharSelectMp_Create(CharSelectLinkData *linkData)
{
    int initialState = 0;

    ModEvent_Screen("character_select_mp");
    ModChar_ClearPlayerChars();
    VideoConfig_SetInGameplayStage(FALSE);

    gDisplayControl = DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;

    if (linkData != NULL) {
        linkData->readyFlag = 1;
        initialState = (int)linkData->linkPhase;
    }

    m4aMPlayAllStop();
    m4aSongNumStart(BGM_CHARACTER_SELECT);

    ModLuaScreens_OpenSimple("character_select_mp", "multiplayer", initialState, 0x100U, linkData);
    if (linkData != NULL) {
        struct TaskNode *bt = Tasks_Spawn(Task_MpCharSelectBridge, sizeof(MpCharSelectBridge), 0x101U, 0U, NULL);
        if (bt != NULL) {
            MpCharSelectBridge *b = TASK_PAYLOAD(bt);
            b->strcEC = linkData;
        }
    }
}
