/*
 * Name Entry Screen — Thin C Dispatch Shim.
 *
 * All Name Entry UI, character grid, HBlank rounded window, and save commitment
 * live in `data/lua/screens/name_entry.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void NameEntry_Create(u8 entryMode)
{
    ModEvent_Screen("name_entry");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("name_entry", (entryMode == 1) ? "options" : "boot", (int)entryMode, 0x101U, NULL);
}
