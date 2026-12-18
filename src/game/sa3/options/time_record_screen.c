/*
 * Time Record Screen — Thin C Dispatch Shim.
 *
 * All Time Attack & Boss Time Attack record display, HBlank rank slides, and stage
 * selection live in `data/lua/screens/time_record.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void TimeRecord_Create(u8 entryMode)
{
    const char *mode = (entryMode == 2 || entryMode == 4) ? "boss" : "act";
    ModEvent_Screen("time_records");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("time_record", mode, (int)entryMode, 0x101U, NULL);
}

/* Legacy table symbols referenced by data_portable.c (kTimeRecordEntryTasks). */
void TimeRecord_TaskFadeInTitle(void) { }
void TimeRecord_TaskInitActList(void) { }
void TimeRecord_TaskInitBossList(void) { }
