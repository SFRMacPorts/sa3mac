#include "global.h"
#include "core.h"
#include "stage_entry.h"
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
 *   - `data/lua/cutscenes/new_game_opening.lua` (NewGameOpening_Create, NewGameOpeningEnding_Create)
 *   - `data/lua/cutscenes/unlock_knuckles.lua`  (NewGameOpeningArrivalA_Create)
 *   - `data/lua/cutscenes/unlock_cream.lua`     (NewGameOpeningArrivalB_Create)
 *   - `data/lua/cutscenes/unlock_amy.lua`       (NewGameOpeningArrivalC_Create)
 */

extern void Game_RecordVsResult(void);
extern void LinkInit_DisableMultiSio(void);

static int NewGameOpening_OnCompleteL(lua_State *L)
{
    (void)L;
    gLoadedSaveGame.progressFlags |= 1;
    SaveGame_WriteIfChanged();
    StageEntry_WarpToLevel(2, 0);
    return 0;
}

static int SaveReset_OnCompleteL(lua_State *L)
{
    (void)L;
    LinkInit_DisableMultiSio();
    TitleScreen_Relaunch(1U);
    return 0;
}

static int UnlockRescue_OnCompleteL(lua_State *L)
{
    (void)L;
    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();
    StageEntry_WarpToLevel(LEVEL_ID_OF(gStageData.zone, ACT_SLOT_HUB_AREA), gStageData.act - 2);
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
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        StageEntry_WarpToLevel(LEVEL_ID_OF(gStageData.zone, ACT_SLOT_HUB_AREA), gStageData.act - 2);
    }
}

void NewGameOpening_Create(void)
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
        gLoadedSaveGame.progressFlags |= 1;
        SaveGame_WriteIfChanged();
        StageEntry_WarpToLevel(2, 0);
    }
}

void NewGameOpeningEnding_Create(void)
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
        Game_RecordVsResult();
        SaveGame_WriteIfChanged();
        LinkInit_DisableMultiSio();
        TitleScreen_Relaunch(1U);
    }
}

void NewGameOpeningArrivalA_Create(void) { LaunchInStageRescue("unlock_knuckles"); }

void NewGameOpeningArrivalB_Create(void) { LaunchInStageRescue("unlock_cream"); }

void NewGameOpeningArrivalC_Create(void) { LaunchInStageRescue("unlock_amy"); }
