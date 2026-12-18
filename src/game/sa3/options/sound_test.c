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

void SoundTest_Open(s16 highlitButton, s16 *selectionPtr, u8 *activeFlag)
{
    VideoConfig_SetInGameplayStage(FALSE);
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    Game_ResetDisplayState();
    ModLuaScreens_OpenSimple("sound_test", "standalone", (int)highlitButton, 0x100U, NULL);
    if (selectionPtr != NULL) {
        *selectionPtr = 0x7B;
    }
    if (activeFlag != NULL) {
        *activeFlag = 0;
    }
}
