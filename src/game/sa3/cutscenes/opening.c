#include "global.h"
#include "core.h"
#include "stage_entry.h"
#include "game/save.h"
#include "game/special_stage.h"
#include "game/sa3/cutscenes/opening.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/*
 * Boot Intro C Shim.
 *
 * The entire boot intro sequence (SEGA/Sonic Team logos, 3D affine road,
 * playable character showcase, Eggman button scene, Chaos Control flash, and
 * horizon run) lives in `data/lua/cutscenes/boot_intro.lua`.
 */

static int BootIntro_OnCompleteL(lua_State *L)
{
    (void)L;
    TitleScreen_Relaunch(2U);
    return 0;
}

static int IntroNewGame_OnCompleteL(lua_State *L)
{
    (void)L;
    gLoadedSaveGame.progressFlags |= 1;
    SaveGame_WriteIfChanged();
    StageEntry_WarpToLevel(2, 0);
    return 0;
}

void OpeningRun_Create(s16 state)
{
    bool32 isNewGameFlow = (state == 0 || state == 4 || state == 5);
    lua_State *L = ModLua_State();
    int optsRef = LUA_NOREF;

    ModEvent_Screen("intro");
    VideoConfig_SetInGameplayStage(FALSE);

    if (L != NULL) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, (lua_Integer)state);
        lua_setfield(L, -2, "state");
        lua_pushcfunction(L, isNewGameFlow ? IntroNewGame_OnCompleteL : BootIntro_OnCompleteL);
        lua_setfield(L, -2, "on_complete");
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (!ModCutscenes_PlayFullscreen("boot_intro", optsRef)) {
        if (isNewGameFlow) {
            gLoadedSaveGame.progressFlags |= 1;
            SaveGame_WriteIfChanged();
            StageEntry_WarpToLevel(2, 0);
        } else {
            TitleScreen_Relaunch(2U);
        }
    }
}
