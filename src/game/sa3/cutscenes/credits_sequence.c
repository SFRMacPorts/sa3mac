#include "global.h"
#include "core.h"
#include "game/game.h"
#include "game/main_menu.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"

#include "lauxlib.h"

/*
 * Endings, Credits & Post-Credits Hint C Shim.
 *
 * All ending cutscenes, pre-credits sequences, staff credits, character showcases,
 * and post-credits / all-emeralds hint screens are implemented in pure Lua under
 * `data/lua/endings/`, `data/lua/credits/`, `data/lua/cutscenes/`, and
 * `data/lua/screens/{ending_pre_credits,ending_sequence,credits_hint,credits}.lua`.
 */

static struct TaskNode *OpenEndingLuaScreen(const char *screenId, u8 mode)
{
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;
    if (L != NULL) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, (lua_Integer)mode);
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, (lua_Integer)mode);
        lua_setfield(L, -2, "mode_id");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return ModLuaScreens_Open(screenId, paramsRef, 0x100U, NULL);
}

void CreditsPreCutscene_Create(u8 param0)
{
    ModEvent_Screen("ending");
    if (OpenEndingLuaScreen("ending_pre_credits", param0) == NULL) {
        MainMenu_Create(0, 0);
    }
}

void CreditsScrollBg_Create(u8 slideIndex)
{
    ModEvent_Screen("ending");
    if (OpenEndingLuaScreen("ending_sequence", slideIndex) == NULL) {
        MainMenu_Create(0, 0);
    }
}

void CreditsEndBg_Create(u8 param0)
{
    ModEvent_Screen("credits_hint");
    if (OpenEndingLuaScreen("credits_hint", param0) == NULL) {
        MainMenu_Create(0, 0);
    }
}
