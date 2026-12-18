/*
 * Title Screen — Thin C Host.
 *
 * All presentation, fade/emblem-zoom/shake/announcer state machine,
 * Press Start blinking, copyright sprite, and mod menu_entries support
 * live in data/lua/screens/title.lua via sa3.screens.
 */

#include "global.h"
#include "core.h"
#include "flags.h"
#include "game/game.h"
#include "game/sa3/title_screen.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

extern void Game_StartDemo(void);
extern void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color);

static int TitleHost_LaunchDemo(lua_State *L)
{
    (void)L;
    Game_StartDemo();
    return 0;
}

static int TitleHost_OnDestroy(lua_State *L)
{
    (void)L;
    gStageData.paletteMode = COLOR_MODE_GBA;
    gCoreFlags &= ~(FLAGS_PALETTE_FILTER_BG | FLAGS_PALETTE_FILTER_OBJ);
    return 0;
}

void TitleScreen_Create(u8 fadeMode)
{
    lua_State *L = ModLua_State();
    const char *mode = (fadeMode == TITLE_FADE_SLOW_IN) ? "fadein" : ((fadeMode == TITLE_FADE_NONE) ? "nofade" : "default");
    int paramsRef = LUA_NOREF;
    int i;

    ModEvent_Screen("title");
    VideoConfig_SetInGameplayStage(FALSE);

    gDisplayControl = DISPCNT_MODE_1 | DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgFillTiles[i] = 0;
        gBgFillRects[i][0] = 0;
        gBgFillRects[i][1] = 0;
        gBgFillRects[i][2] = -1;
        gBgFillRects[i][3] = 0x20;
    }

    if (L != NULL) {
        lua_createtable(L, 0, 4);
        lua_pushstring(L, mode);
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, (lua_Integer)fadeMode);
        lua_setfield(L, -2, "mode_id");
        lua_pushcfunction(L, TitleHost_LaunchDemo);
        lua_setfield(L, -2, "_launch_demo");
        lua_pushcfunction(L, TitleHost_OnDestroy);
        lua_setfield(L, -2, "_on_destroy");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    ModLuaScreens_Open("title", paramsRef, 0x100U, NULL);
}

static void TitleEntry_Unknown(void) { TitleScreen_Create(TFM_FAST_FADE); }
static void TitleEntry_NoFade(void) { TitleScreen_Create(TITLE_FADE_NONE); }
static void TitleEntry_FadeIn(void) { TitleScreen_Create(TITLE_FADE_SLOW_IN); }

void TitleScreen_Relaunch(u8 param0)
{
    if (param0 == TFM_FAST_FADE) {
        SceneSwitch_ResetToCallback(TitleEntry_Unknown, 0);
    } else if (param0 == TITLE_FADE_SLOW_IN) {
        SceneSwitch_ResetToCallback(TitleEntry_FadeIn, 0);
    } else {
        SceneSwitch_ResetToCallback(TitleEntry_NoFade, 0);
    }
}
