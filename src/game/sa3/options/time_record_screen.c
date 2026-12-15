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

void CreateTimeRecordScreen(u8 arg0)
{
    const char *mode = (arg0 == 2 || arg0 == 4) ? "boss" : "act";
    ModEvent_Screen("time_records");
    VideoConfig_SetInGameplayStage(FALSE);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    ModLuaScreens_OpenSimple("time_record", mode, (int)arg0, 0x101U, NULL);
}

/* Legacy table symbols referenced by data_portable.c (gUnknown_080D8B4C). */
void sub_809508C(void) { }
void sub_809514C(void) { }
void sub_80951B0(void) { }
