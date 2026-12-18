#include "global.h"
#include "core.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_lua_screens.h"

/*
 * Thin C task host for the Stage HUD (Step 3F).
 * All SP / Hub / Chao Playground / Co-op / Multi-Pak MP HUD drawing lives in
 * data/lua/screens/hud.lua on sa3.screens, with primitives in mod_lua_screens_3f.c.
 */

TaskNode *StageUiMultiPak_Create(void);

TaskNode *StageUi_Create(void)
{
    const char *mode;

    if (gStageData.act == ACT_SLOT_BONUS_CAPSULE || gStageData.act == ACT_SLOT_BONUS_ENEMIES) {
        return NULL;
    }
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        return StageUiMultiPak_Create();
    }
    mode = (gStageData.mapId == 11) ? "chao" : "stage";
    return ModLuaScreens_OpenSimple("hud", mode, (int)ACTIVE_PLAY_MODE, 0x2100U, NULL);
}

TaskNode *StageUiMultiPak_Create(void)
{
    return ModLuaScreens_OpenSimple("hud", "mp", (int)ACTIVE_PLAY_MODE, 0x2100U, NULL);
}
