/*
 * VS Record Screen — Thin C Dispatch Shim.
 *
 * All VS Record presentation, HBlank rounded window, BG1 header render, and rival
 * scrolling live in `data/lua/screens/vs_record.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void CreateVsRecordScreen(void)
{
    ModEvent_Screen("vs_records");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("vs_record", "options", 0, 0x101U, NULL);
}
