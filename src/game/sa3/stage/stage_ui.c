#include "global.h"
#include "core.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_lua_screens.h"

/*
 * Thin C task host for the Stage HUD (Step 3F).
 * All SP / Hub / Chao Playground / Co-op / Multi-Pak MP HUD drawing lives in
 * data/lua/screens/hud.lua on sa3.screens, with primitives in mod_lua_screens_3f.c.
 */

Task *sub_8021EE8(void);

Task *sub_80215A0(void)
{
    const char *mode;

    if (gStageData.act == ACT_BONUS_CAPSULE || gStageData.act == ACT_BONUS_ENEMIES) {
        return NULL;
    }
    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        return sub_8021EE8();
    }
    mode = (gStageData.currentLevel == 11) ? "chao" : "stage";
    return ModLuaScreens_OpenSimple("hud", mode, (int)CURRENT_GAME_MODE, 0x2100U, NULL);
}

Task *sub_8021EE8(void)
{
    return ModLuaScreens_OpenSimple("hud", "mp", (int)CURRENT_GAME_MODE, 0x2100U, NULL);
}
