/*
 * Options Menu Screen — Thin C Dispatch Shim.
 *
 * All presentation, row scrolling, HBlank alpha gradient, and slide-in sub-panels
 * (Player Data, Difficulty, Time Limit, Language, Button Config, Display, Mods,
 * Sound Test, Delete Save Data) live in `data/lua/screens/options.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void CreateOptions(u16 arg0)
{
    ModEvent_Screen("options");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("options", (arg0 == 0) ? "default" : "submenu", (int)arg0, 0x100U, NULL);
    gStageData.playerIndex = PLAYER_1;
}

/* Legacy table symbols referenced by data_portable.c (gUnknown_080D6E38). */
void sub_808C390(void) { }
void sub_808C424(void) { }
void sub_808C514(void) { }
void sub_808C5D4(void) { }
void sub_808CE88(void) { }
void sub_808C704(void) { }
