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

extern void LaunchDemoPlay(void);
extern void sub_8001D58(VoidFn voidFn, u16 color);

static int TitleHost_LaunchDemo(lua_State *L)
{
    (void)L;
    LaunchDemoPlay();
    return 0;
}

static int TitleHost_OnDestroy(lua_State *L)
{
    (void)L;
    gStageData.colorSetting = CS_GBA;
    gFlags &= ~(FLAGS_10000 | FLAGS_20000);
    return 0;
}

void CreateTitleScreen(u8 fadeMode)
{
    lua_State *L = ModLua_State();
    const char *mode = (fadeMode == TFM_FADEIN) ? "fadein" : ((fadeMode == TFM_NO_FADE) ? "nofade" : "default");
    int paramsRef = LUA_NOREF;
    int i;

    ModEvent_Screen("title");
    VideoConfig_SetInGameplayStage(FALSE);

    gDispCnt = DISPCNT_MODE_1 | DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgSprites_Unknown1[i] = 0;
        gBgSprites_Unknown2[i][0] = 0;
        gBgSprites_Unknown2[i][1] = 0;
        gBgSprites_Unknown2[i][2] = -1;
        gBgSprites_Unknown2[i][3] = 0x20;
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

static void TitleEntry_Unknown(void) { CreateTitleScreen(TFM_UNKNOWN); }
static void TitleEntry_NoFade(void) { CreateTitleScreen(TFM_NO_FADE); }
static void TitleEntry_FadeIn(void) { CreateTitleScreen(TFM_FADEIN); }

void sub_808ADF0(u8 param0)
{
    if (param0 == TFM_UNKNOWN) {
        sub_8001D58(TitleEntry_Unknown, 0);
    } else if (param0 == TFM_FADEIN) {
        sub_8001D58(TitleEntry_FadeIn, 0);
    } else {
        sub_8001D58(TitleEntry_NoFade, 0);
    }
}
