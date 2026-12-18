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

void LanguageSelect_Open(s16 highlitButton, s16 *valuePtr, u8 *activeFlagPtr)
{
    (void)highlitButton;
    (void)activeFlagPtr;
    if (valuePtr == NULL) {
        VideoConfig_SetInGameplayStage(FALSE);
        Game_ResetDisplayState();
        ModLuaScreens_OpenSimple("language_select", "boot", 0, 0x100U, NULL);
    } else {
        ModLuaScreens_OpenSimple("language_select", "options_sub", (int)(*valuePtr), 0x100U, NULL);
    }
}
