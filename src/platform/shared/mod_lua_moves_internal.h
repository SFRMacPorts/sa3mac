#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_INTERNAL_H

#include <limits.h>
#include <math.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "trig.h"
#include "constants/animations.h"
#include "constants/move_states.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/interactables/ramp.h"
#include "game/shared/stage/terrain_collision.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_lua_moves_api.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/video_config.h"

/* Core shared helpers (mod_lua_moves_api.c) */
void ModLuaMovesInt_PushPhysEvent(lua_State *L, PlayerPhysEvent ev);
u16 ModLuaMovesInt_ButtonMaskForName(lua_State *L, int idx);
int ModLuaMovesInt_RefOptionalField(lua_State *L, int tblIdx, const char *field, int expectedType, char *err, size_t errSize,
                                    bool32 *ok);

/* Player move methods (mod_lua_moves_player.c) */
bool32 ModLuaMovesInt_PushPlayerMethod(lua_State *L, const char *k);

/* Player Q24.8 fields, scratch8 proxy & tag effect tasks (mod_lua_moves_player_fields.c) */
void ModLuaMovesInt_PushScratch8(lua_State *L, PlayerActor *p);
void ModLuaMovesInt_RegisterScratch8(lua_State *L);
void ModLuaMovesInt_TagAuraSpawn(PlayerActor *p);
void ModLuaMovesInt_TagAuraClear(PlayerActor *p);

/* Partner AI registry & bridge (mod_lua_moves_partner_ai.c) */
void ModLuaMovesInt_PartnerAiInstall(lua_State *L);
void ModLuaMovesInt_PartnerAiReset(lua_State *L);

/* Companion registry & bridge (mod_lua_moves_companion.c) */
void ModLuaMovesInt_CompanionInstall(lua_State *L);
void ModLuaMovesInt_CompanionReset(lua_State *L);
void ModLuaMovesInt_PushCompanion(lua_State *L);

#endif /* GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_INTERNAL_H */
