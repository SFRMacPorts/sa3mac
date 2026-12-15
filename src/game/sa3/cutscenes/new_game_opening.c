#include "global.h"
#include "core.h"
#include "code_0_1.h"
#include "game/save.h"
#include "game/special_stage.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/*
 * New Game Opening, Save-Reset Notice, and Character Rescue C Shim.
 *
 * All cutscene logic lives in Lua:
 *   - `data/lua/cutscenes/new_game_opening.lua` (CreateNewGamesaveOpening, sub_80AD9E4)
 *   - `data/lua/cutscenes/unlock_knuckles.lua`  (sub_80AE770)
 *   - `data/lua/cutscenes/unlock_cream.lua`     (CreateUnkTask9C)
 *   - `data/lua/cutscenes/unlock_amy.lua`       (sub_80AE174)
 */

extern void sub_8000804(void);
extern void sub_80C621C(void);

static int NewGameOpening_OnCompleteL(lua_State *L)
{
    (void)L;
    gLoadedSaveGame.unk34 |= 1;
    sub_8001E58();
    WarpToMap(2, 0);
    return 0;
}

static int SaveReset_OnCompleteL(lua_State *L)
{
    (void)L;
    sub_80C621C();
    sub_808ADF0(1U);
    return 0;
}

static int UnlockRescue_OnCompleteL(lua_State *L)
{
    (void)L;
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    WarpToMap(LEVEL_INDEX(gStageData.zone, ACT_HUB), gStageData.act - 2);
    return 0;
}

static void LaunchInStageRescue(const char *cutsceneId)
{
    lua_State *L = ModLua_State();
    int optsRef = LUA_NOREF;

    if (L != NULL) {
        lua_createtable(L, 0, 4);
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "in_stage_rescue");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "lock_input");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "pause_stage");
        lua_pushcfunction(L, UnlockRescue_OnCompleteL);
        lua_setfield(L, -2, "on_complete");
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (!ModCutscenes_PlayInStage(cutsceneId, optsRef)) {
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        WarpToMap(LEVEL_INDEX(gStageData.zone, ACT_HUB), gStageData.act - 2);
    }
}

void CreateNewGamesaveOpening(void)
{
    lua_State *L = ModLua_State();
    int optsRef = LUA_NOREF;

    ModEvent_Screen("new_game_opening");
    VideoConfig_SetInGameplayStage(FALSE);

    if (L != NULL) {
        lua_createtable(L, 0, 1);
        lua_pushcfunction(L, NewGameOpening_OnCompleteL);
        lua_setfield(L, -2, "on_complete");
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (!ModCutscenes_PlayFullscreen("new_game_opening", optsRef)) {
        gLoadedSaveGame.unk34 |= 1;
        sub_8001E58();
        WarpToMap(2, 0);
    }
}

void sub_80AD9E4(void)
{
    lua_State *L = ModLua_State();
    int optsRef = LUA_NOREF;

    VideoConfig_SetInGameplayStage(FALSE);

    if (L != NULL) {
        lua_createtable(L, 0, 2);
        lua_pushstring(L, "save_reset");
        lua_setfield(L, -2, "mode");
        lua_pushcfunction(L, SaveReset_OnCompleteL);
        lua_setfield(L, -2, "on_complete");
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (!ModCutscenes_PlayFullscreen("new_game_opening", optsRef)) {
        sub_8000804();
        sub_8001E58();
        sub_80C621C();
        sub_808ADF0(1U);
    }
}

void sub_80AE770(void) { LaunchInStageRescue("unlock_knuckles"); }

void CreateUnkTask9C(void) { LaunchInStageRescue("unlock_cream"); }

void sub_80AE174(void) { LaunchInStageRescue("unlock_amy"); }
