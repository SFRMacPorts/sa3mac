/*
 * Sound Test Screen — Thin C Dispatch Shim.
 *
 * All Sound Test UI, live ROM + mod cue playback, marquee scrolling, and BG2 audio meter
 * live in `data/lua/screens/sound_test.lua` via `sa3.screens`.
 */

#include "global.h"
#include "core.h"
#include "flags.h"
#include "game/game.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

void Options_SoundTest(s16 highlitButton, s16 *arg2, u8 *arg3)
{
    VideoConfig_SetInGameplayStage(FALSE);
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    SetDefaultDisplaySettings();
    ModLuaScreens_OpenSimple("sound_test", "standalone", (int)highlitButton, 0x100U, NULL);
    if (arg2 != NULL) {
        *arg2 = 0x7B;
    }
    if (arg3 != NULL) {
        *arg3 = 0;
    }
}
