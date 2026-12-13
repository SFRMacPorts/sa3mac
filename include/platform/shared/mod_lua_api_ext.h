#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_API_EXT_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_API_EXT_H

/* Extended fields / methods of the sa3 proxies (mod_lua_api_ext.c), called by mod_lua_api.c
 * for any key its own tables do not know. Get: pushes one value and returns TRUE, or returns
 * FALSE with nothing pushed. Set: the new value is at stack index 3. */

#include "lua.h"
#include "gba/types.h"

struct Player;
struct SaveGame_; /* opaque SaveGame * */

struct Player *ModLuaApi_CheckPlayer(lua_State *L, int idx);
void *ModLuaApi_CheckSave(lua_State *L, int idx);

int ModLuaApiExt_PlayerStates(lua_State *L);
bool32 ModLuaApiExt_PlayerGet(lua_State *L, struct Player *p, const char *k);
bool32 ModLuaApiExt_PlayerSet(lua_State *L, struct Player *p, const char *k);
bool32 ModLuaApiExt_StageGet(lua_State *L, const char *k);
bool32 ModLuaApiExt_StageSet(lua_State *L, const char *k);
bool32 ModLuaApiExt_CameraGet(lua_State *L, const char *k);
bool32 ModLuaApiExt_CameraSet(lua_State *L, const char *k);
bool32 ModLuaApiExt_SaveGet(lua_State *L, struct SaveGame_ *save, const char *k);
bool32 ModLuaApiExt_SaveSet(lua_State *L, struct SaveGame_ *save, const char *k);

void ModLuaApiExt_Reset(void);

#endif // GUARD_PLATFORM_SHARED_MOD_LUA_API_EXT_H
