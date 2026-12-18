/*
 * Chao Map Screen — Thin C Host.
 *
 * All presentation, scrolling, Chao/Emerald sprite placement, and input
 * live in data/lua/screens/chao_map.lua via sa3.screens.
 */

#include "global.h"
#include "core.h"
#include "stage_entry.h"
#include "lib/m4a/m4a.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

static void Task_ChaoMapLuaBridge(void)
{
    if (ModLuaScreens_IsOpen("chao_map")) {
        return;
    }
    if (!ModLuaScreens_IsOpen("title") && !ModLuaScreens_IsOpen("main_menu")) {
        StageEntry_WarpToLevel(LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_CHAO_GARDEN), 1);
        return;
    }
    Tasks_Kill(gRunningTask);
}

void ChaoMap_Create(void)
{
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;
    u32 emeraldMask = 0;
    int z;

    ModEvent_Screen("chao_map");
    VideoConfig_SetInGameplayStage(FALSE);
    Game_ResetDisplayState();
    MPlayStop(&gMPlayInfo_SE1);
    MPlayStop(&gMPlayInfo_SE2);
    MPlayStop(&gMPlayInfo_SE3);

    for (z = 0; z < COURSE_ZONE_COUNT; z++) {
        if (ModCampaign_HasWorldCollectible(z)) {
            emeraldMask |= (1u << (unsigned)z);
        }
    }

    if (L != NULL) {
        lua_createtable(L, 0, 4);
        lua_pushstring(L, "chao_map");
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, 0);
        lua_setfield(L, -2, "mode_id");
        lua_pushinteger(L, (lua_Integer)gStageData.language);
        lua_setfield(L, -2, "language");
        lua_pushinteger(L, (lua_Integer)emeraldMask);
        lua_setfield(L, -2, "emerald_mask");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (ModLuaScreens_Open("chao_map", paramsRef, 0x100U, NULL) != NULL) {
        Tasks_Spawn(Task_ChaoMapLuaBridge, 0U, 0x101U, 0U, NULL);
    } else {
        StageEntry_WarpToLevel(LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_CHAO_GARDEN), 1);
    }
}
