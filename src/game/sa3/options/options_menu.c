/*
 * Options Menu Screen — Thin C Dispatch Shim.
 *
 * All presentation, row scrolling, HBlank alpha gradient, and slide-in sub-panels
 * (PlayerActor Data, Difficulty, Time Limit, Language, Button Config, Display, Mods,
 * Sound Test, Delete Save Data) live in `data/lua/screens/options.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void OptionsMenu_Create(u16 entryMode)
{
    ModEvent_Screen("options");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("options", (entryMode == 0) ? "default" : "submenu", (int)entryMode, 0x100U, NULL);
    gStageData.playerIndex = PLAYER_SLOT_A;
}

/* Legacy table symbols referenced by data_portable.c (kOptionsMenuItemHandlers). */
void OptionsMenu_HandlePlayerDataItem(void) { }
void OptionsMenu_HandleHorizontalValueItem(void) { }
void OptionsMenu_HandleLanguageItem(void) { }
void OptionsMenu_HandleVerticalValueItem(void) { }
void OptionsMenu_WaitForSubScreenExit(void) { }
void OptionsMenu_HandleDeleteSaveItem(void) { }
