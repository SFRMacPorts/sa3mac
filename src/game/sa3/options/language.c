/*
 * Language Select Screen — Thin C Dispatch Shim.
 *
 * Boot language select and custom/modded language selection live in
 * `data/lua/screens/language_select.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "game/game.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void Options_Language(s16 highlitButton, s16 *arg2, u8 *arg3)
{
    (void)highlitButton;
    (void)arg3;
    if (arg2 == NULL) {
        VideoConfig_SetInGameplayStage(FALSE);
        SetDefaultDisplaySettings();
        ModLuaScreens_OpenSimple("language_select", "boot", 0, 0x100U, NULL);
    } else {
        ModLuaScreens_OpenSimple("language_select", "options_sub", (int)(*arg2), 0x100U, NULL);
    }
}
