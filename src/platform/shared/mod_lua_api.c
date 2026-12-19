#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "stage_entry.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "constants/zones.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_moves_api.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_enemies.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_worlds.h"
#include "platform/shared/mod_hubs.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_endings.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_rules_api.h"
#include "platform/shared/mod_special_stage.h"

#include "platform/shared/mod_campaign.h"
#include "platform/shared/sprite_store.h"
#include "animation_commands.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/color_store.h"
#include "platform/shared/palette_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/stage_content_store.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/tables_store.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/video_config.h"

/*
 * Core `sa3.*` Lua API.
 *
 * Mods never see C pointers: players, the stage, the camera, saves and the HUD
 * are exposed as small proxy userdata whose fields are validated on every access.
 *
 * Units: positions are world pixels, speeds are pixels per frame (both may be
 * fractional; the engine stores them as 24.8 / 8.8 fixed point).
 */

#define MT_PLAYER "sa3.Player"
#define MT_STAGE  "sa3.Stage"
#define MT_CAMERA "sa3.Camera"
#define MT_HUD    "sa3.Hud"

#define Q8_TO_NUM(q) ((lua_Number)(q) / 256.0)

static s32 NumToQ8(lua_State *L, int idx)
{
    lua_Number n = luaL_checknumber(L, idx);
    if (!(n > -8000000.0 && n < 8000000.0)) {
        luaL_error(L, "value out of range");
    }
    return (s32)lround((double)n * 256.0);
}

static int ClampInt(lua_State *L, int idx, int lo, int hi)
{
    lua_Number n = luaL_checknumber(L, idx);
    if (!(n >= (lua_Number)lo)) {
        return lo;
    }
    if (n > (lua_Number)hi) {
        return hi;
    }
    return (int)n;
}

/* ============================== Player ============================== */

typedef struct {
    int index;
} PlayerProxy;

static PlayerActor *CheckPlayer(lua_State *L, int idx);
struct PlayerActor *ModLuaApi_CheckPlayer(lua_State *L, int idx) { return CheckPlayer(L, idx); }

static PlayerActor *CheckPlayer(lua_State *L, int idx)
{
    PlayerProxy *pp = (PlayerProxy *)luaL_checkudata(L, idx, MT_PLAYER);
    if (pp->index < 0 || pp->index >= (int)ARRAY_COUNT(gPlayers)) {
        luaL_error(L, "invalid player");
    }
    return &gPlayers[pp->index];
}

void ModLuaApi_PushPlayer(lua_State *L, void *player)
{
    PlayerActor *p = (PlayerActor *)player;
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[ARRAY_COUNT(gPlayers)]) {
        lua_pushnil(L);
        return;
    }
    PlayerProxy *pp = (PlayerProxy *)lua_newuserdatauv(L, sizeof(PlayerProxy), 0);
    pp->index = (int)(p - &gPlayers[0]);
    luaL_setmetatable(L, MT_PLAYER);
}

static int Player_Eq(lua_State *L)
{
    PlayerProxy *a = (PlayerProxy *)luaL_testudata(L, 1, MT_PLAYER);
    PlayerProxy *b = (PlayerProxy *)luaL_testudata(L, 2, MT_PLAYER);
    lua_pushboolean(L, (a != NULL && b != NULL && a->index == b->index) ? 1 : 0);
    return 1;
}

static int Player_Bounce(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:bounce");
    PlayerActor *p = CheckPlayer(L, 1);
    lua_Number vy = luaL_optnumber(L, 2, 6.0);
    p->qSpeedAirY = (s16)(-lround(fabs((double)vy) * 256.0));
    p->moveState |= MOVE_FLAG_IN_AIR;
    return 0;
}

static int Player_Launch(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:launch");
    PlayerActor *p = CheckPlayer(L, 1);
    s32 vx = NumToQ8(L, 2);
    s32 vy = NumToQ8(L, 3);
    p->qSpeedAirX = (s16)vx;
    p->qSpeedGround = (s16)vx;
    p->qSpeedAirY = (s16)vy;
    p->moveState |= MOVE_FLAG_IN_AIR;
    return 0;
}

static int Player_GiveRings(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:give_rings");
    (void)CheckPlayer(L, 1);
    int n = (int)luaL_checkinteger(L, 2);
    int rings = (int)gStageData.ringCount + n;
    if (rings < 0) {
        rings = 0;
    }
    if (rings > 999) {
        rings = 999;
    }
    gStageData.ringCount = (u16)rings;
    lua_pushinteger(L, rings);
    return 1;
}

static int Player_HasState(lua_State *L)
{
    PlayerActor *p = CheckPlayer(L, 1);
    lua_Integer mask = luaL_checkinteger(L, 2);
    lua_pushboolean(L, (p->moveState & (u32)mask) != 0);
    return 1;
}

static const luaL_Reg kPlayerMethods[] = {
    { "bounce", Player_Bounce }, { "launch", Player_Launch }, { "give_rings", Player_GiveRings }, { "has_state", Player_HasState },
    { NULL, NULL },
};

static int Player_Index(lua_State *L)
{
    PlayerActor *p = CheckPlayer(L, 1);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "x") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qWorldX));
    } else if (strcmp(k, "y") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qWorldY));
    } else if (strcmp(k, "speed_x") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qSpeedAirX));
    } else if (strcmp(k, "speed_y") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qSpeedAirY));
    } else if (strcmp(k, "ground_speed") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qSpeedGround));
    } else if (strcmp(k, "max_speed") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qTopSpeed));
    } else if (strcmp(k, "accel") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qAcceleration));
    } else if (strcmp(k, "move_state") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveState);
    } else if (strcmp(k, "move_state2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveStateSnapshot);
    } else if (strcmp(k, "facing_left") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_FACING_LEFT) != 0);
    } else if (strcmp(k, "in_air") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_IN_AIR) != 0);
    } else if (strcmp(k, "dead") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_DEAD) != 0);
    } else if (strcmp(k, "character") == 0) {
        lua_pushinteger(L, p->identityBits.character);
    } else if (strcmp(k, "index") == 0) {
        lua_pushinteger(L, (lua_Integer)(p - &gPlayers[0]));
    } else if (strcmp(k, "char_id") == 0) {
        const ModCharDef *info = ModChar_Get(ModChar_GetPlayerChar(p));
        lua_pushstring(L, (info != NULL) ? info->id : "");
    } else if (strcmp(k, "roster_id") == 0) {
        lua_pushinteger(L, ModChar_GetPlayerChar(p));
    } else if (strcmp(k, "partner_index") == 0) {
        lua_pushinteger(L, p->identityBits.partnerIndex);
    } else if (strcmp(k, "is_controlled") == 0) {
        lua_pushboolean(L, (p - &gPlayers[0]) == gStageData.playerIndex);
    } else if (strcmp(k, "layer") == 0) {
        lua_pushinteger(L, p->layer);
    } else if (strcmp(k, "keys") == 0) {
        lua_pushinteger(L, p->heldKeys);
    } else if (strcmp(k, "anim") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.animState);
    } else if (strcmp(k, "anim_id") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.animIndex);
    } else if (strcmp(k, "invulnerable_frames") == 0) {
        lua_pushinteger(L, p->hurtGraceFrames);
    } else if (strcmp(k, "invincible_frames") == 0) {
        lua_pushinteger(L, p->starPowerFrames);
    } else if (strcmp(k, "speed_up_frames") == 0) {
        lua_pushinteger(L, p->speedShoesFrames);
    } else if (strcmp(k, "boosting") == 0) {
        lua_pushboolean(L, p->identityBits.boostEngaged);
    } else {
        if (ModLuaApiExt_PlayerGet(L, p, k)) {
            return 1;
        }
        for (const luaL_Reg *r = kPlayerMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return 1;
            }
        }
        lua_pushnil(L);
    }
    return 1;
}

static int Player_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a player field");
    PlayerActor *p = CheckPlayer(L, 1);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "x") == 0) {
        p->qWorldX = NumToQ8(L, 3);
    } else if (strcmp(k, "y") == 0) {
        p->qWorldY = NumToQ8(L, 3);
    } else if (strcmp(k, "speed_x") == 0) {
        p->qSpeedAirX = (s16)NumToQ8(L, 3);
    } else if (strcmp(k, "speed_y") == 0) {
        p->qSpeedAirY = (s16)NumToQ8(L, 3);
    } else if (strcmp(k, "ground_speed") == 0) {
        p->qSpeedGround = (s16)NumToQ8(L, 3);
    } else if (strcmp(k, "max_speed") == 0) {
        p->qTopSpeed = NumToQ8(L, 3);
    } else if (strcmp(k, "accel") == 0) {
        p->qAcceleration = NumToQ8(L, 3);
    } else if (strcmp(k, "move_state") == 0) {
        p->moveState = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "facing_left") == 0) {
        if (lua_toboolean(L, 3)) {
            p->moveState |= MOVE_FLAG_FACING_LEFT;
        } else {
            p->moveState &= ~MOVE_FLAG_FACING_LEFT;
        }
    } else if (strcmp(k, "layer") == 0) {
        p->layer = (u8)ClampInt(L, 3, 0, 1);
    } else if (strcmp(k, "invulnerable_frames") == 0) {
        p->hurtGraceFrames = (s16)ClampInt(L, 3, 0, 32767);
    } else if (strcmp(k, "invincible_frames") == 0) {
        p->starPowerFrames = (s16)ClampInt(L, 3, 0, 32767);
    } else if (strcmp(k, "speed_up_frames") == 0) {
        p->speedShoesFrames = (s16)ClampInt(L, 3, 0, 32767);
    } else {
        if (!ModLuaApiExt_PlayerSet(L, p, k)) {
            return luaL_error(L, "player field '%s' is read-only or unknown", k);
        }
    }
    return 0;
}

static int Sa3_Player(lua_State *L)
{
    int idx = (int)luaL_optinteger(L, 1, gStageData.playerIndex);
    if (idx < 0 || idx >= (int)ARRAY_COUNT(gPlayers)) {
        lua_pushnil(L);
        return 1;
    }
    ModLuaApi_PushPlayer(L, &gPlayers[idx]);
    return 1;
}

/* ============================== Stage ============================== */

static int Stage_Warp(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.warp");
    int level = (int)luaL_checkinteger(L, 1);
    int warpId = (int)luaL_optinteger(L, 2, 0);
    if (level < 0 || level > 0x7FFF) {
        return luaL_error(L, "invalid level id %d", level);
    }
    StageEntry_WarpToLevel((s16)level, (s16)warpId);
    return 0;
}

static int Stage_LevelId(lua_State *L)
{
    int zone = (int)luaL_checkinteger(L, 1);
    int act = (int)luaL_checkinteger(L, 2);
    lua_pushinteger(L, LEVEL_ID_OF(zone, act));
    return 1;
}

static int Stage_AddLives(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.add_lives");
    lua_Integer delta = luaL_checkinteger(L, 1);
    lua_Integer next = (lua_Integer)gStageData.lives + delta;
    if (next < 0) {
        next = 0;
    } else if (next > 99) {
        next = 99;
    }
    gStageData.lives = (u8)next;
    lua_pushinteger(L, gStageData.lives);
    return 1;
}

static int Stage_AddRings(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.add_rings");
    lua_Integer delta = luaL_checkinteger(L, 1);
    lua_Integer oldRings = (lua_Integer)gStageData.ringCount;
    lua_Integer next = oldRings + delta;
    if (next < 0) {
        next = 0;
    } else if (next > 999) {
        next = 999;
    }
    gStageData.ringCount = (u16)next;
    if (delta > 0 && gStageData.playMode == PLAY_MODE_SOLO && !LEVEL_IS_EXTRA(gStageData.mapId)) {
        lua_Integer extra = (next / 100) - (oldRings / 100);
        if (extra > 0) {
            lua_Integer lives = (lua_Integer)gStageData.lives + extra;
            gStageData.lives = (u8)(lives > 99 ? 99 : lives);
        }
    }
    lua_pushinteger(L, gStageData.ringCount);
    return 1;
}

/* Reads integer crop field `key` from the table at the top of the stack; `required` fields have no default of 0.
 * Positions may be negative (signed 32-bit); sizes are 0 or more. */
static s32 BgLayerOpts_CropField(lua_State *L, const char *key, bool32 required, bool32 isSize)
{
    lua_getfield(L, -1, key);
    lua_Integer v = 0;
    if (lua_isnil(L, -1)) {
        if (required) {
            luaL_error(L, "sa3.stage.set_bg_layer_opts: crop.%s is required", key);
        }
    } else {
        if (!lua_isinteger(L, -1)) {
            luaL_error(L, "sa3.stage.set_bg_layer_opts: crop.%s must be an integer", key);
        }
        v = lua_tointeger(L, -1);
    }
    if (v < (isSize ? 0 : INT32_MIN) || v > INT32_MAX) {
        luaL_error(L, "sa3.stage.set_bg_layer_opts: crop.%s out of range (%s)", key, isSize ? "0..2147483647" : "signed 32-bit");
    }
    lua_pop(L, 1);
    return (s32)v;
}

static int Stage_SetBgLayerOpts(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.set_bg_layer_opts");
    lua_Integer bgId = luaL_checkinteger(L, 1);
    if (bgId < 0 || bgId > 3) {
        return luaL_error(L, "sa3.stage.set_bg_layer_opts: bg_id %d out of range (0..3)", (int)bgId);
    }
    BgPictureRuntimeOpts *rt = &gBgLayerRuntimeOpts[bgId];
    if (lua_isnoneornil(L, 2)) {
        memset(rt, 0, sizeof(*rt));
        return 0;
    }
    luaL_checktype(L, 2, LUA_TTABLE);

    lua_getfield(L, 2, "scale_mode");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TSTRING) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: scale_mode must be a string");
        }
        const char *sm = lua_tostring(L, -1);
        if (strcmp(sm, "gba_stretch") == 0) {
            rt->hasScaleMode = TRUE;
            rt->scaleMode = BG_SCALE_GBA_STRETCH;
        } else if (strcmp(sm, "native") == 0 || strcmp(sm, "pixel_1x") == 0) {
            rt->hasScaleMode = TRUE;
            rt->scaleMode = BG_SCALE_NATIVE;
        } else {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: invalid scale_mode '%s'", sm);
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "wrap_x");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_x must be a boolean");
        }
        rt->hasWrapX = TRUE;
        rt->wrapX = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "wrap_y");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_y must be a boolean");
        }
        rt->hasWrapY = TRUE;
        rt->wrapY = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "wrap_width");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_width must be an integer (0..65535)");
        }
        lua_Number v = lua_tonumber(L, -1);
        if (v < 0.0 || v > 65535.0) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_width out of range (0..65535)");
        }
        rt->hasWrapWidth = TRUE;
        rt->wrapWidth = (u16)llround(v);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "wrap_height");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_height must be an integer (0..65535)");
        }
        lua_Number v = lua_tonumber(L, -1);
        if (v < 0.0 || v > 65535.0) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: wrap_height out of range (0..65535)");
        }
        rt->hasWrapHeight = TRUE;
        rt->wrapHeight = (u16)llround(v);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "scroll_scale_x");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_scale_x must be a number");
        }
        rt->hasScrollScaleX = TRUE;
        rt->scrollScaleX = (f32)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "scroll_scale_y");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_scale_y must be a number");
        }
        rt->hasScrollScaleY = TRUE;
        rt->scrollScaleY = (f32)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "scroll_x");
    if (!lua_isnil(L, -1)) {
        int t = lua_type(L, -1);
        if (t == LUA_TBOOLEAN && !lua_toboolean(L, -1)) {
            rt->hasScrollX = FALSE;
            rt->scrollX = 0;
        } else if (t == LUA_TNUMBER) {
            double v = (double)lua_tonumber(L, -1);
            if (v < -2147483648.0 || v > 2147483647.0) {
                return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_x out of 32-bit signed range");
            }
            rt->hasScrollX = TRUE;
            rt->scrollX = (s32)llround(v);
        } else {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_x must be an integer or false");
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "scroll_y");
    if (!lua_isnil(L, -1)) {
        int t = lua_type(L, -1);
        if (t == LUA_TBOOLEAN && !lua_toboolean(L, -1)) {
            rt->hasScrollY = FALSE;
            rt->scrollY = 0;
        } else if (t == LUA_TNUMBER) {
            double v = (double)lua_tonumber(L, -1);
            if (v < -2147483648.0 || v > 2147483647.0) {
                return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_y out of 32-bit signed range");
            }
            rt->hasScrollY = TRUE;
            rt->scrollY = (s32)llround(v);
        } else {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: scroll_y must be an integer or false");
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "clamp_left_x");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: clamp_left_x must be a boolean");
        }
        rt->clampLeftX = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "crop");
    if (!lua_isnil(L, -1)) {
        int t = lua_type(L, -1);
        if (t == LUA_TBOOLEAN && !lua_toboolean(L, -1)) {
            rt->hasCrop = FALSE;
        } else if (t == LUA_TTABLE) {
            rt->cropX = BgLayerOpts_CropField(L, "x", FALSE, FALSE);
            rt->cropY = BgLayerOpts_CropField(L, "y", FALSE, FALSE);
            rt->cropWidth = BgLayerOpts_CropField(L, "width", TRUE, TRUE);
            rt->cropHeight = BgLayerOpts_CropField(L, "height", TRUE, TRUE);
            rt->hasCrop = TRUE;
        } else {
            return luaL_error(L, "sa3.stage.set_bg_layer_opts: crop must be a table {x, y, width, height} or false");
        }
    }
    lua_pop(L, 1);

    return 0;
}

static int Stage_GetBgLayerOpts(lua_State *L)
{
    lua_Integer bgId = luaL_checkinteger(L, 1);
    if (bgId < 0 || bgId > 3) {
        return luaL_error(L, "sa3.stage.get_bg_layer_opts: bg_id %d out of range (0..3)", (int)bgId);
    }
    const BgPictureRuntimeOpts *rt = &gBgLayerRuntimeOpts[bgId];
    const BgPicture *pic = gBgPictureLayers[bgId].pic;

    u8 scaleMode = rt->hasScaleMode ? rt->scaleMode : ((pic != NULL) ? pic->scaleMode : BG_SCALE_GBA_STRETCH);
    bool32 wrapX = rt->hasWrapX ? (rt->wrapX != 0) : ((pic != NULL) ? (pic->noWrapX == 0) : TRUE);
    bool32 wrapY = rt->hasWrapY ? (rt->wrapY != 0) : ((pic != NULL) ? (pic->noWrapY == 0) : TRUE);
    u16 wrapW = rt->hasWrapWidth ? rt->wrapWidth : ((pic != NULL) ? pic->wrapWidth : 0);
    u16 wrapH = rt->hasWrapHeight ? rt->wrapHeight : ((pic != NULL) ? pic->wrapHeight : 0);
    f32 scrollScaleX = rt->hasScrollScaleX ? rt->scrollScaleX : ((pic != NULL && pic->hasScrollScale) ? pic->scrollScaleX : 1.0f);
    f32 scrollScaleY = rt->hasScrollScaleY ? rt->scrollScaleY : ((pic != NULL && pic->hasScrollScale) ? pic->scrollScaleY : 1.0f);

    lua_createtable(L, 0, 10);
    lua_pushstring(L, (scaleMode == BG_SCALE_NATIVE) ? "native" : "gba_stretch");
    lua_setfield(L, -2, "scale_mode");
    lua_pushboolean(L, wrapX ? 1 : 0);
    lua_setfield(L, -2, "wrap_x");
    lua_pushboolean(L, wrapY ? 1 : 0);
    lua_setfield(L, -2, "wrap_y");
    lua_pushboolean(L, rt->clampLeftX ? 1 : 0);
    lua_setfield(L, -2, "clamp_left_x");
    lua_pushinteger(L, wrapW);
    lua_setfield(L, -2, "wrap_width");
    lua_pushinteger(L, wrapH);
    lua_setfield(L, -2, "wrap_height");
    lua_pushnumber(L, (lua_Number)scrollScaleX);
    lua_setfield(L, -2, "scroll_scale_x");
    lua_pushnumber(L, (lua_Number)scrollScaleY);
    lua_setfield(L, -2, "scroll_scale_y");
    if (rt->hasScrollX) {
        lua_pushinteger(L, rt->scrollX);
        lua_setfield(L, -2, "scroll_x");
    }
    if (rt->hasScrollY) {
        lua_pushinteger(L, rt->scrollY);
        lua_setfield(L, -2, "scroll_y");
    }
    if (rt->hasCrop) {
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, rt->cropX);
        lua_setfield(L, -2, "x");
        lua_pushinteger(L, rt->cropY);
        lua_setfield(L, -2, "y");
        lua_pushinteger(L, rt->cropWidth);
        lua_setfield(L, -2, "width");
        lua_pushinteger(L, rt->cropHeight);
        lua_setfield(L, -2, "height");
        lua_setfield(L, -2, "crop");
    }
    return 1;
}

static const luaL_Reg kStageMethods[] = {
    { "warp", Stage_Warp },
    { "level_id", Stage_LevelId },
    { "add_lives", Stage_AddLives },
    { "add_rings", Stage_AddRings },
    { "set_bg_layer_opts", Stage_SetBgLayerOpts },
    { "get_bg_layer_opts", Stage_GetBgLayerOpts },
    { NULL, NULL },
};

static int Stage_Index(lua_State *L)
{
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "level") == 0) {
        lua_pushinteger(L, gStageData.mapId);
    } else if (strcmp(k, "zone") == 0) {
        lua_pushinteger(L, gStageData.zone);
    } else if (strcmp(k, "act") == 0) {
        lua_pushinteger(L, gStageData.act);
    } else if (strcmp(k, "rings") == 0) {
        lua_pushinteger(L, gStageData.ringCount);
    } else if (strcmp(k, "lives") == 0) {
        lua_pushinteger(L, gStageData.lives);
    } else if (strcmp(k, "timer") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.timer);
    } else if (strcmp(k, "level_timer") == 0) {
        lua_pushinteger(L, gStageData.stageClock);
    } else if (strcmp(k, "flags") == 0) {
        lua_pushinteger(L, gStageData.stageStatusBits);
    } else if (strcmp(k, "game_mode") == 0) {
        lua_pushinteger(L, gStageData.playMode);
    } else if (strcmp(k, "difficulty") == 0) {
        lua_pushinteger(L, gStageData.difficulty);
    } else if (strcmp(k, "player_index") == 0) {
        lua_pushinteger(L, gStageData.playerIndex);
    } else if (strcmp(k, "respawn_x") == 0) {
        lua_pushinteger(L, gStageData.spawnPosX);
    } else if (strcmp(k, "respawn_y") == 0) {
        lua_pushinteger(L, gStageData.spawnPosY);
    } else if (strcmp(k, "in_stage") == 0) {
        lua_pushboolean(L, gInGameplayStage);
    } else if (strcmp(k, "frame") == 0) {
        lua_pushinteger(L, (lua_Integer)gFrameCounter);
    } else {
        if (ModLuaApiExt_StageGet(L, k)) {
            return 1;
        }
        for (const luaL_Reg *r = kStageMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return 1;
            }
        }
        lua_pushnil(L);
    }
    return 1;
}

static int Stage_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to sa3.stage");
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "rings") == 0) {
        gStageData.ringCount = (u16)ClampInt(L, 3, 0, 999);
    } else if (strcmp(k, "lives") == 0) {
        gStageData.lives = (u8)ClampInt(L, 3, 0, 255);
    } else if (strcmp(k, "timer") == 0) {
        gStageData.timer = (u32)ClampInt(L, 3, 0, 0x7FFFFFFF);
    } else if (strcmp(k, "flags") == 0) {
        gStageData.stageStatusBits = (u16)ClampInt(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "respawn_x") == 0) {
        gStageData.spawnPosX = (u16)ClampInt(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "respawn_y") == 0) {
        gStageData.spawnPosY = (u16)ClampInt(L, 3, 0, 0xFFFF);
    } else {
        if (!ModLuaApiExt_StageSet(L, k)) {
            return luaL_error(L, "stage field '%s' is read-only or unknown", k);
        }
    }
    return 0;
}

/* ============================== Camera ============================== */

static int Camera_Index(lua_State *L)
{
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "x") == 0) {
        lua_pushinteger(L, gCameraState.x);
    } else if (strcmp(k, "y") == 0) {
        lua_pushinteger(L, gCameraState.y);
    } else if (strcmp(k, "min_x") == 0) {
        lua_pushinteger(L, gCameraState.limitLeft);
    } else if (strcmp(k, "max_x") == 0) {
        lua_pushinteger(L, gCameraState.maxX);
    } else if (strcmp(k, "min_y") == 0) {
        lua_pushinteger(L, gCameraState.limitTop);
    } else if (strcmp(k, "max_y") == 0) {
        lua_pushinteger(L, gCameraState.limitBottom);
    } else if (strcmp(k, "zoom") == 0) {
        lua_pushnumber(L, (lua_Number)gCameraZoomTarget);
    } else if (strcmp(k, "view_width") == 0) {
        lua_pushinteger(L, gDisplayWidth);
    } else if (strcmp(k, "view_height") == 0) {
        lua_pushinteger(L, gDisplayHeight);
    } else if (strcmp(k, "player_min_x") == 0) {
        if (gCameraPlayerMinX == CAMERA_PLAYER_MIN_X_NONE) {
            lua_pushnil(L);
        } else {
            lua_pushinteger(L, gCameraPlayerMinX);
        }
    } else if (!ModLuaApiExt_CameraGet(L, k)) {
        lua_pushnil(L);
    }
    return 1;
}

static int Camera_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to sa3.camera");
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "x") == 0) {
        gCameraState.x = ClampInt(L, 3, -0x8000, 0xFFFFF);
        gCameraState.targetX = gCameraState.x;
    } else if (strcmp(k, "y") == 0) {
        gCameraState.y = ClampInt(L, 3, -0x8000, 0xFFFFF);
        gCameraState.targetY = gCameraState.y;
    } else if (strcmp(k, "min_x") == 0) {
        gCameraState.limitLeft = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "max_x") == 0) {
        gCameraState.maxX = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "min_y") == 0) {
        gCameraState.limitTop = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "max_y") == 0) {
        gCameraState.limitBottom = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "player_min_x") == 0) {
        gCameraPlayerMinX = lua_isnil(L, 3) ? CAMERA_PLAYER_MIN_X_NONE : ClampInt(L, 3, -0x7FFF, 0xFFFFF);
    } else if (strcmp(k, "zoom") == 0) {
        return luaL_error(L, "camera field 'zoom' is read-only (zoom is the player's setting)");
    } else {
        if (!ModLuaApiExt_CameraSet(L, k)) {
            return luaL_error(L, "camera field '%s' is read-only or unknown", k);
        }
    }
    return 0;
}

/* ============================== Save ============================== */
/* Save proxy (`sa3.save` and `sa3.save_store`) is installed by ModSave_Install (mod_save.c)
 * and backed by the Lua-authoritative runtime in data/lua/save/. */

/* ============================== HUD ============================== */

typedef struct {
    u16 *fb;
    int w;
    int h;
    u32 generation;
} HudProxy;

static u32 sHudGeneration = 1;

void ModLuaApi_PushHud(lua_State *L, u16 *fb, int w, int h)
{
    HudProxy *hp = (HudProxy *)lua_newuserdatauv(L, sizeof(HudProxy), 0);
    hp->fb = fb;
    hp->w = w;
    hp->h = h;
    hp->generation = sHudGeneration;
    luaL_setmetatable(L, MT_HUD);
    ModLuaUi_BeginCanvas(fb, w, h); /* each hook starts with the full surface and no clip */
}

void ModLuaApi_EndHudScope(void) { sHudGeneration++; }

static HudProxy *CheckHud(lua_State *L, int idx)
{
    HudProxy *hp = (HudProxy *)luaL_checkudata(L, idx, MT_HUD);
    if (hp->generation != sHudGeneration || hp->fb == NULL) {
        luaL_error(L, "the hud object is only valid inside the hud_render hook");
    }
    return hp;
}

void ModLuaApi_CheckHudScope(lua_State *L, int idx) { (void)CheckHud(L, idx); }

static int Hud_Eq(lua_State *L)
{
    HudProxy *a = (HudProxy *)luaL_testudata(L, 1, MT_HUD);
    HudProxy *b = (HudProxy *)luaL_testudata(L, 2, MT_HUD);
    lua_pushboolean(L, (a != NULL && b != NULL && a->fb == b->fb && a->generation == b->generation) ? 1 : 0);
    return 1;
}

static int Hud_Rgb(lua_State *L)
{
    /* Usable as hud:rgb(r,g,b), hud.rgb(r,g,b) and sa3.rgb(r,g,b) */
    int first = (lua_type(L, 1) == LUA_TUSERDATA) ? 2 : 1;
    int r = ClampInt(L, first, 0, 255);
    int g = ClampInt(L, first + 1, 0, 255);
    int b = ClampInt(L, first + 2, 0, 255);
    lua_pushinteger(L, UI_DRAW_RGB(r, g, b));
    return 1;
}

static const luaL_Reg kHudMethods[] = {
    { "rgb", Hud_Rgb },
    { NULL, NULL },
};

static int Hud_Index(lua_State *L)
{
    HudProxy *hp = (HudProxy *)luaL_checkudata(L, 1, MT_HUD);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "width") == 0) {
        lua_pushinteger(L, hp->w);
    } else if (strcmp(k, "height") == 0) {
        lua_pushinteger(L, hp->h);
    } else if (strcmp(k, "font_height") == 0) {
        lua_pushinteger(L, UI_DRAW_FONT_HEIGHT);
    } else {
        if (ModLuaUi_HudGet(L, k)) {
            return 1;
        }
        for (const luaL_Reg *r = kHudMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return 1;
            }
        }
        lua_pushnil(L);
    }
    return 1;
}

/* ============================== Storage ============================== */
/* Per-mod persistent key/value data in <prefDir>/mod_data/<mod id>.json */

#define STORAGE_MAX_DEPTH 16

typedef struct {
    int tableRef;
    bool8 loaded;
    bool8 dirty;
} ModStorage;

/* By Lua mod index, grown to the mods that use storage; never longer than the list of Lua mods. */
static GrowList sStorage; /* ModStorage */
static bool8 sStorageReady;

/* The mod's storage record (grown to it when `grow`); NULL when it has none. */
static ModStorage *StorageOf(int mod, bool32 grow)
{
    if (!sStorageReady) {
        GrowList_Init(&sStorage, sizeof(ModStorage), GROW_LIST_CEILING, "mods that use storage");
        sStorageReady = TRUE;
    }
    while (grow && mod >= 0 && (u32)mod >= sStorage.count) {
        if (GrowList_Add(&sStorage, NULL, 0) == NULL) {
            return NULL;
        }
    }
    return (mod >= 0) ? (ModStorage *)GrowList_At(&sStorage, (u32)mod) : NULL;
}

static void StoragePath(int modIdx, char *out, size_t outSize)
{
    char dir[1024];
    Platform_BuildPrefFilePath(dir, sizeof(dir), "mod_data");
    Platform_EnsureDir(dir);
    snprintf(out, outSize, "%s/%s.json", dir, ModLua_ModId(modIdx));
}

static void PushJson(lua_State *L, const JsonValue *v, int depth)
{
    if (v == NULL || depth > STORAGE_MAX_DEPTH) {
        lua_pushnil(L);
        return;
    }
    switch (v->type) {
        case JSON_BOOL:
            lua_pushboolean(L, v->boolVal);
            break;
        case JSON_NUMBER:
            if (v->numVal == floor(v->numVal) && fabs(v->numVal) < 9.0e15) {
                lua_pushinteger(L, (lua_Integer)v->numVal);
            } else {
                lua_pushnumber(L, (lua_Number)v->numVal);
            }
            break;
        case JSON_STRING:
            lua_pushstring(L, (v->strVal != NULL) ? v->strVal : "");
            break;
        case JSON_ARRAY:
            lua_createtable(L, (int)v->count, 0);
            for (size_t i = 0; i < v->count; i++) {
                PushJson(L, v->items[i], depth + 1);
                lua_rawseti(L, -2, (lua_Integer)i + 1);
            }
            break;
        case JSON_OBJECT:
            lua_createtable(L, 0, (int)v->count);
            for (size_t i = 0; i < v->count; i++) {
                PushJson(L, v->items[i], depth + 1);
                lua_setfield(L, -2, v->keys[i]);
            }
            break;
        default:
            lua_pushnil(L);
            break;
    }
}

/* Converts the Lua value at idx to JSON; unsupported values (functions, userdata) become null. */
static JsonValue *ToJson(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
        case LUA_TBOOLEAN:
            return Json_NewBool(lua_toboolean(L, idx));
        case LUA_TNUMBER:
            return Json_NewNumber((double)lua_tonumber(L, idx));
        case LUA_TSTRING:
            return Json_NewString(lua_tostring(L, idx));
        case LUA_TTABLE: {
            if (depth > STORAGE_MAX_DEPTH) {
                return Json_NewNull();
            }
            lua_Integer n = (lua_Integer)lua_rawlen(L, idx);
            if (n > 0) {
                JsonValue *arr = Json_NewArray();
                for (lua_Integer i = 1; i <= n; i++) {
                    lua_rawgeti(L, idx, i);
                    Json_ArrayAppend(arr, ToJson(L, -1, depth + 1));
                    lua_pop(L, 1);
                }
                return arr;
            }
            JsonValue *obj = Json_NewObject();
            lua_pushnil(L);
            while (lua_next(L, idx) != 0) {
                if (lua_type(L, -2) == LUA_TSTRING) {
                    Json_ObjectSet(obj, lua_tostring(L, -2), ToJson(L, -1, depth + 1));
                }
                lua_pop(L, 1);
            }
            return obj;
        }
        default:
            return Json_NewNull();
    }
}

/* Pushes the current mod's storage table, loading it from disk on first use. */
static int PushStorageTable(lua_State *L)
{
    int mod = ModLua_CurrentMod();
    if (mod < 0 || mod >= ModLua_ModCount()) {
        return luaL_error(L, "sa3.storage used outside of a mod");
    }
    ModStorage *st = StorageOf(mod, TRUE);
    if (st == NULL) {
        return luaL_error(L, "sa3.storage: out of memory");
    }
    if (!st->loaded) {
        char path[1280];
        StoragePath(mod, path, sizeof(path));
        JsonValue *root = Json_ParseFile(path);
        if (root != NULL && root->type == JSON_OBJECT) {
            PushJson(L, root, 0);
        } else {
            lua_newtable(L);
        }
        Json_Free(root);
        st->tableRef = luaL_ref(L, LUA_REGISTRYINDEX);
        st->loaded = TRUE;
        st->dirty = FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, st->tableRef);
    return mod;
}

static bool32 FlushStorage(lua_State *L, int mod)
{
    ModStorage *st = StorageOf(mod, FALSE);
    if (L == NULL || st == NULL || !st->loaded || !st->dirty) {
        return TRUE;
    }
    char path[1280];
    StoragePath(mod, path, sizeof(path));
    lua_rawgeti(L, LUA_REGISTRYINDEX, st->tableRef);
    JsonValue *root = ToJson(L, -1, 0);
    lua_pop(L, 1);
    if (root != NULL && root->type != JSON_OBJECT) {
        /* An empty table serialises as an object; a pure array is wrapped to keep the file an object. */
        Json_Free(root);
        root = Json_NewObject();
    }
    bool32 ok = (root != NULL) && Json_WriteFile(root, path);
    Json_Free(root);
    if (ok) {
        st->dirty = FALSE;
    }
    return ok;
}

static int Storage_Get(lua_State *L)
{
    const char *key = luaL_checkstring(L, 1);
    lua_settop(L, 2); /* key, default (or nil) */
    PushStorageTable(L);
    lua_getfield(L, -1, key);
    if (lua_isnil(L, -1)) {
        lua_pushvalue(L, 2);
    }
    return 1;
}

static int Storage_Set(lua_State *L)
{
    const char *key = luaL_checkstring(L, 1);
    luaL_checkany(L, 2);
    int t = lua_type(L, 2);
    if (t != LUA_TNIL && t != LUA_TBOOLEAN && t != LUA_TNUMBER && t != LUA_TSTRING && t != LUA_TTABLE) {
        return luaL_error(L, "sa3.storage.set: unsupported value type '%s'", lua_typename(L, t));
    }
    int mod = PushStorageTable(L);
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, key);
    StorageOf(mod, FALSE)->dirty = TRUE; /* PushStorageTable made it */
    return 0;
}

static int Storage_Save(lua_State *L)
{
    int mod = PushStorageTable(L);
    lua_pop(L, 1);
    StorageOf(mod, FALSE)->dirty = TRUE; /* PushStorageTable made it */
    lua_pushboolean(L, FlushStorage(L, mod));
    return 1;
}

JsonValue *ModLuaApi_ToJson(lua_State *L, int idx) { return ToJson(L, idx, 0); }
void ModLuaApi_PushJson(lua_State *L, const JsonValue *v) { PushJson(L, v, 0); }

/* ============================== Audio / video / assets ============================== */

/* sa3.assets.replace(path, file): while content loads, the folder's `file` stands at `path`, as a
 * file at that path in the folder would. A definition file (colors/, sprites/<path>.lua, cues/) replaces
 * the content its path names; any other file (a picture, a palette) is what the game reads there. */
static int Assets_Replace(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.assets.replace");
    const char *path = luaL_checkstring(L, 1);
    const char *rel = luaL_checkstring(L, 2);
    char full[1536], key[256], id[256], err[700];
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    const ContentKind *kind = NULL;
    size_t skip = 0;
    if (!Content_IsLoading()) {
        return luaL_error(L, "sa3.assets.replace: works only while content loads (before the game starts)");
    }
    if (strlen(path) >= 250 || path[0] == '/' || strstr(path, "..") != NULL || dot == NULL || (slash != NULL && dot < slash)) {
        return luaL_error(L, "sa3.assets.replace: '%s' is not a file's path (\"sprites/sonic/idle/1.png\")", path);
    }
    if (!ModLua_ResolveModPath(ModLua_CurrentMod(), rel, full, sizeof(full))) {
        return luaL_error(L, "sa3.assets.replace: '%s' is not a file in the folder", rel);
    }
    if (strncmp(path, "colors/", 7) == 0 && (strcmp(dot, ".pal") == 0 || strcmp(dot, ".gpl") == 0 || strcmp(dot, ".hex") == 0)) {
        kind = &gContentColors;
        skip = 7;
    } else if (strncmp(path, "sprites/", 8) == 0 && strcmp(dot, ".lua") == 0) {
        kind = &gContentAnimations;
        skip = 8;
    } else if (strncmp(path, "cues/", 5) == 0) {
        kind = &gContentSounds;
        skip = 5;
    }
    if (kind != NULL) {
        snprintf(key, sizeof(key), "%.*s", (int)(dot - (path + skip)), path + skip);
        AssetFiles_IdFromPath(key, id, sizeof(id));
        if (kind == &gContentAnimations) {
            JsonValue *def = LuaData_ParseFile(full, err, sizeof(err));
            if (def == NULL) {
                return luaL_error(L, "sa3.assets.replace: %s: %s", rel, err);
            }
            ModLuaApi_PushJson(L, def);
            Json_Free(def);
        } else {
            lua_pushstring(L, rel);
        }
        if (!Content_Replace(L, kind, id, lua_gettop(L), full, err, sizeof(err))) {
            return luaL_error(L, "sa3.assets.replace(\"%s\"): %s", path, err);
        }
        return 0;
    }
    snprintf(key, sizeof(key), "%.*s", (int)(dot - path), path);
    if (!ModLoader_RegisterAssetOverride(key, full)) {
        return luaL_error(L, "sa3.assets.replace(\"%s\"): '%s' cannot be read as that kind of file", path, rel);
    }
    return 0;
}

static int CompareStrings(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

static void SetIntField(lua_State *L, const char *key, lua_Integer value)
{
    lua_pushinteger(L, value);
    lua_setfield(L, -2, key);
}

static void PushPair(lua_State *L, const char *key, lua_Integer a, lua_Integer b)
{
    lua_createtable(L, 2, 0);
    lua_pushinteger(L, a);
    lua_rawseti(L, -2, 1);
    lua_pushinteger(L, b);
    lua_rawseti(L, -2, 2);
    lua_setfield(L, -2, key);
}

/* One step of a variant as a table (docs/MODDING_LUA.md section 12): { op = "show", frame, time [, collision] },
 * { op = "colors", colors = name }, { op = "look", look = name }, { op = "hurtbox", box }, { op = "attack", box },
 * { op = "hitboxes", slot (2..15), box } (box: { left, top, right, bottom }, or "none"),
 * { op = "sound", cue }, { op = "move", x, y }, { op = "goto", anim, variant }, { op = "priority",
 * priority }, { op = "order", order }, { op = "loop", back }, { op = "end" }. Returns its words. */
static int PushStep(lua_State *L, const AnimOpRecord *c)
{
    s32 id = c->id;
    int words = SpriteStore_CmdWords(id);
    lua_createtable(L, 0, 4);
    if (id >= 0) {
        const AnimOpHoldFrame *f = (const AnimOpHoldFrame *)c;
        lua_pushstring(L, "show");
        lua_setfield(L, -2, "op");
        SetIntField(L, "frame", f->index);
        SetIntField(L, "time", f->holdFrames);
        return 2;
    }
    switch (id) {
        case ACMD_COLORS: {
            const ColorList *l = Colors_Get((u16)((const ACmd_Colors *)c)->list);
            lua_pushstring(L, "colors");
            lua_setfield(L, -2, "op");
            if (l != NULL) {
                lua_pushstring(L, l->name);
                lua_setfield(L, -2, "colors");
            }
            break;
        }
        case ACMD_LOOK: {
            const Look *k = Look_Get((u16)((const ACmd_Look *)c)->look);
            lua_pushstring(L, "look");
            lua_setfield(L, -2, "op");
            if (k != NULL && k->name[0]) {
                lua_pushstring(L, k->name);
                lua_setfield(L, -2, "look");
            }
            break;
        }
        case -3:
            lua_pushstring(L, "loop");
            lua_setfield(L, -2, "op");
            SetIntField(L, "back", ((const AnimOpRewind *)c)->offset);
            break;
        case -4:
            lua_pushstring(L, "end");
            lua_setfield(L, -2, "op");
            break;
        case -5:
            lua_pushstring(L, "sound");
            lua_setfield(L, -2, "op");
            if (ModAudio_CueName(((const AnimOpPlaySound *)c)->songNumber) != NULL) {
                lua_pushstring(L, ModAudio_CueName(((const AnimOpPlaySound *)c)->songNumber));
                lua_setfield(L, -2, "cue");
            }
            break;
        case -6: {
            const AnimOpAddHitbox *h = (const AnimOpAddHitbox *)c;
            int slot = h->hitbox.index & 0xF;
            lua_pushstring(L, slot == 0 ? "hurtbox" : slot == 1 ? "attack" : "hitboxes");
            lua_setfield(L, -2, "op");
            if (slot >= 2) {
                SetIntField(L, "slot", slot);
            }
            if (h->hitbox.bounds.xMin == h->hitbox.bounds.xMax && h->hitbox.bounds.yMin == h->hitbox.bounds.yMax) {
                lua_pushstring(L, "none");
                lua_setfield(L, -2, "box");
                break;
            }
            lua_createtable(L, 4, 0);
            lua_pushinteger(L, h->hitbox.bounds.xMin);
            lua_rawseti(L, -2, 1);
            lua_pushinteger(L, h->hitbox.bounds.yMin);
            lua_rawseti(L, -2, 2);
            lua_pushinteger(L, h->hitbox.bounds.xMax);
            lua_rawseti(L, -2, 3);
            lua_pushinteger(L, h->hitbox.bounds.yMax);
            lua_rawseti(L, -2, 4);
            lua_setfield(L, -2, "box");
            break;
        }
        case -7:
            lua_pushstring(L, "move");
            lua_setfield(L, -2, "op");
            SetIntField(L, "x", (s16)((const AnimOpShiftSprite *)c)->x);
            SetIntField(L, "y", (s16)((const AnimOpShiftSprite *)c)->y);
            break;
        case -9:
            lua_pushstring(L, "goto");
            lua_setfield(L, -2, "op");
            lua_pushstring(L, SpriteStore_AnimName(((const AnimOpSwitchAnim *)c)->animId));
            lua_setfield(L, -2, "anim");
            SetIntField(L, "variant", ((const AnimOpSwitchAnim *)c)->variant);
            break;
        case -11:
            lua_pushstring(L, "priority");
            lua_setfield(L, -2, "op");
            SetIntField(L, "priority", ((const AnimOpSetLayerPriority *)c)->priority);
            break;
        case -12:
            lua_pushstring(L, "order");
            lua_setfield(L, -2, "op");
            SetIntField(L, "order", ((const AnimOpSetDrawOrder *)c)->drawRank);
            break;
        default:
            lua_pushstring(L, "unused");
            lua_setfield(L, -2, "op");
            SetIntField(L, "id", id);
            break;
    }
    return (words > 0) ? words : 1;
}

/* An animation as the game plays it now: its name, number, colour list, frames (picture file,
 * size, origin) and variants (lists of steps). */
static void PushAnimation(lua_State *L, int number)
{
    SpriteStoreAnim a;
    if (!SpriteStore_GetAnim(number, &a)) {
        return;
    }
    lua_pushstring(L, SpriteStore_AnimName(number));
    lua_setfield(L, -2, "id");
    if (a.colors != COLORS_NONE && Colors_Get(a.colors) != NULL) {
        lua_pushstring(L, Colors_Get(a.colors)->name);
        lua_setfield(L, -2, "colors");
    }
    lua_createtable(L, a.frameCount, 0);
    for (int f = 0; f < a.frameCount; f++) {
        const SpriteFrame *d = &a.frames[f];
        lua_createtable(L, 0, 4);
        if (a.frameFiles != NULL && a.frameFiles[f] != NULL) {
            lua_pushstring(L, a.frameFiles[f]);
            lua_setfield(L, -2, "picture");
        }
        SetIntField(L, "width", d->width);
        SetIntField(L, "height", d->height);
        PushPair(L, "origin", d->originX, d->originY);
        lua_rawseti(L, -2, f + 1);
    }
    lua_setfield(L, -2, "frames");
    lua_createtable(L, a.variantCount, 0);
    for (int v = 0; v < a.variantCount; v++) {
        const AnimOpRecord *c = a.variants[v];
        int n = 0, at = 0;
        lua_newtable(L);
        while (c != NULL) {
            s32 id = c->id;
            int words = PushStep(L, c);
            if (id >= 0) {
                /* the pose's collision box (Step 3C2): { width, height }, or the shape name it gives */
                u16 w, h;
                const char *shape = NULL;
                if (SpriteStore_PoseCollision((u16)number, (u8)v, at + 2, &w, &h, &shape)) {
                    if (shape != NULL) {
                        lua_pushstring(L, shape);
                        lua_setfield(L, -2, "collision");
                    } else {
                        PushPair(L, "collision", w, h);
                    }
                }
            }
            at += words;
            lua_rawseti(L, -2, ++n);
            if (id == -4 || id == -3 || id == -9 || n > 4096) {
                break;
            }
            c = (const AnimOpRecord *)((const s32 *)c + words);
        }
        lua_rawseti(L, -2, v + 1);
    }
    lua_setfield(L, -2, "variants");
}

/* A picture: its size, origin, whether it is full colour; an indexed one's pixels (one byte a
 * pixel, the colour index, row after row from the top) and its own colours ("#rrggbb"); a full-colour
 * one's pixels as four bytes a pixel (r, g, b, a). */
static void PushPicture(lua_State *L, u32 id)
{
    const Picture *p = Picture_Get(id);
    if (p == NULL) {
        return;
    }
    SetIntField(L, "width", p->width);
    SetIntField(L, "height", p->height);
    lua_pushboolean(L, p->fullColor);
    lua_setfield(L, -2, "full_color");
    if (p->fullColor) {
        luaL_Buffer b;
        size_t n = (size_t)p->width * p->height;
        char *out = luaL_buffinitsize(L, &b, n * 4);
        for (size_t i = 0; i < n; i++) {
            u32 c = p->rgba[i];
            out[i * 4 + 0] = (char)(c & 0xFF);
            out[i * 4 + 1] = (char)((c >> 8) & 0xFF);
            out[i * 4 + 2] = (char)((c >> 16) & 0xFF);
            out[i * 4 + 3] = (char)(c >> 24);
        }
        luaL_pushresultsize(&b, n * 4);
    } else {
        lua_pushlstring(L, (const char *)p->pixels, (size_t)p->width * p->height);
    }
    lua_setfield(L, -2, "pixels");
    if (!p->fullColor) {
        lua_createtable(L, p->colorCount, 0);
        for (int i = 0; i < p->colorCount; i++) {
            u32 c = p->palette[i];
            { char hex[8]; snprintf(hex, sizeof(hex), "#%02x%02x%02x", (unsigned)(c & 0xFF), (unsigned)((c >> 8) & 0xFF), (unsigned)((c >> 16) & 0xFF)); lua_pushstring(L, hex); /* (lua_pushfstring has no widths) */ }
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "colors");
        if (p->list != COLORS_NONE && Colors_Get(p->list) != NULL) {
            lua_pushstring(L, Colors_Get(p->list)->name);
            lua_setfield(L, -2, "list");
        }
    }
}

/* A colour list's path: "colors/<name>.pal" for a list of the game's. */
static u16 ColorFileList(const char *path)
{
    char name[COLOR_NAME_MAX];
    size_t n;
    u16 id;
    if (path == NULL || strncmp(path, "colors/", 7) != 0) {
        return COLORS_NONE;
    }
    AssetFiles_IdFromPath(path + 7, name, sizeof(name));
    n = strlen(name);
    if (n > 4 && strcmp(name + n - 4, ".pal") == 0) {
        name[n - 4] = '\0';
    }
    id = Colors_Find(name);
    return (id != COLORS_NONE && id < Colors_GameListCount()) ? id : COLORS_NONE;
}

/* sa3.assets.list([prefix]): the paths of the game's files sa3.assets.get reads, sorted; with a
 * prefix only those that start with it ("sprites/sonic/", "colors/"). */
static int Assets_List(lua_State *L)
{
    const char *prefix = luaL_optstring(L, 1, "");
    size_t prefixLen = strlen(prefix);
    int palettes = PaletteStore_Count(), sprites = SpriteStore_FileCount(), tilemaps = TilemapStore_FileCount(),
        stageFiles = StageContentStore_FileCount(), miscFiles = MiscStore_FileCount(), tableFiles = TablesStore_FileCount(),
        lists = Colors_GameListCount();
    int count = palettes + sprites + tilemaps + stageFiles + miscFiles + tableFiles + lists, n = 0;
    char *names = (char *)malloc((size_t)(lists > 0 ? lists : 1) * (COLOR_NAME_MAX + 12));
    const char **paths = (const char **)malloc((size_t)(count > 0 ? count : 1) * sizeof(const char *));
    if (paths == NULL || names == NULL) {
        free(paths);
        free(names);
        return luaL_error(L, "sa3.assets.list: out of memory");
    }
    for (int i = 0; i < palettes + sprites + tilemaps + stageFiles + miscFiles + tableFiles; i++) {
        const char *path;
        if (i < palettes) {
            path = PaletteStore_Path(i);
        } else if (i < palettes + sprites) {
            path = SpriteStore_FilePath(i - palettes);
        } else if (i < palettes + sprites + tilemaps) {
            path = TilemapStore_FilePath(i - palettes - sprites);
        } else if (i < palettes + sprites + tilemaps + stageFiles) {
            path = StageContentStore_FilePath(i - palettes - sprites - tilemaps);
        } else if (i < palettes + sprites + tilemaps + stageFiles + miscFiles) {
            path = MiscStore_FilePath(i - palettes - sprites - tilemaps - stageFiles);
        } else {
            path = TablesStore_FilePath(i - palettes - sprites - tilemaps - stageFiles - miscFiles);
        }
        if (path != NULL && strncmp(path, prefix, prefixLen) == 0) {
            paths[n++] = path;
        }
    }
    for (int i = 1; i < lists; i++) {
        const ColorList *l = Colors_Get((u16)i);
        char *path = names + (size_t)i * (COLOR_NAME_MAX + 12);
        if (l == NULL || !l->game) {
            continue;
        }
        {
            char file[COLOR_NAME_MAX];
            AssetFiles_PathFromId(l->name, file, sizeof(file));
            snprintf(path, COLOR_NAME_MAX + 12, "colors/%s.pal", file);
        }
        if (strncmp(path, prefix, prefixLen) == 0) {
            paths[n++] = path;
        }
    }
    qsort(paths, (size_t)n, sizeof(const char *), CompareStrings);
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) {
        lua_pushstring(L, paths[i]);
        lua_rawseti(L, -2, i + 1);
    }
    free(paths);
    free(names);
    return 1;
}

/* sa3.assets.get(path): one of the game's files as the game uses it now (after the mods that
 * replace it), or nil when path names none; mod = id of the mod whose file it is (nil: the
 * game's). A palette: { kind = "palette", colors = { 15-bit colours } }. A colour list
 * ("colors/<path>.pal"): { kind = "colors", id, colors = { "#rrggbb", ... } }. An animation
 * ("sprites/<path>.lua"): { kind = "animation", id, colors, frames, variants }. A pose
 * ("sprites/<path>/<n>.png"): { kind = "picture", width, height, full_color, pixels, colors, list }. */
static int Assets_Get(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    int index = PaletteStore_Find(path);
    int count = 0;
    const char *modId = NULL;
    const u16 *colors = (index >= 0) ? PaletteStore_Colors(index, &count, &modId) : NULL;
    u16 list = ColorFileList(path);
    if (list != COLORS_NONE) {
        const ColorList *l = Colors_Get(list);
        lua_createtable(L, 0, 5);
        {
            char file[COLOR_NAME_MAX];
            AssetFiles_PathFromId(l->name, file, sizeof(file));
            lua_pushfstring(L, "colors/%s.pal", file);
        }
        lua_setfield(L, -2, "path");
        lua_pushstring(L, "colors");
        lua_setfield(L, -2, "kind");
        lua_pushstring(L, l->name);
        lua_setfield(L, -2, "id");
        lua_createtable(L, l->count, 0);
        for (int i = 0; i < l->count; i++) {
            u32 c = l->rgba[i];
            { char hex[8]; snprintf(hex, sizeof(hex), "#%02x%02x%02x", (unsigned)(c & 0xFF), (unsigned)((c >> 8) & 0xFF), (unsigned)((c >> 16) & 0xFF)); lua_pushstring(L, hex); /* (lua_pushfstring has no widths) */ }
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "colors");
        if (l->modId[0]) {
            lua_pushstring(L, l->modId);
            lua_setfield(L, -2, "mod");
        }
        return 1;
    }
    if (colors == NULL) {
        int file = SpriteStore_FindFile(path);
        u32 picture;
        if (file < 0) {
            int tf = TilemapStore_Find(path);
            TilemapFileInfo info;
            if (tf < 0 || !TilemapStore_Get(tf, &info)) {
                int sf = StageContentStore_Find(path);
                StageContentFileInfo sinfo;
                if (sf < 0 || !StageContentStore_Get(sf, &sinfo)) {
                    int mf = MiscStore_Find(path);
                    MiscFileInfo minfo;
                    if (mf < 0 || !MiscStore_Get(mf, &minfo)) {
                        int tbf = TablesStore_Find(path);
                        TablesFileInfo tbinfo;
                        if (tbf < 0 || !TablesStore_Get(tbf, &tbinfo)) {
                            lua_pushnil(L);
                            return 1;
                        }
                        lua_createtable(L, 0, 6);
                        lua_pushstring(L, tbinfo.path);
                        lua_setfield(L, -2, "path");
                        if (tbinfo.modId != NULL) {
                            lua_pushstring(L, tbinfo.modId);
                            lua_setfield(L, -2, "mod");
                        }
                        SetIntField(L, "tables", tbinfo.tableCount);
                        SetIntField(L, "size", tbinfo.byteSize);
                        switch (tbinfo.kind) {
                            case TABLES_FILE_BUNDLE:
                                lua_pushstring(L, "tables");
                                lua_setfield(L, -2, "kind");
                                break;
                            case TABLES_FILE_CREDITS:
                                lua_pushstring(L, "credits");
                                lua_setfield(L, -2, "kind");
                                break;
                            case TABLES_FILE_NOTIF_FONT:
                                lua_pushstring(L, "notification_font");
                                lua_setfield(L, -2, "kind");
                                break;
                            case TABLES_FILE_NOTIF_STRINGS:
                                lua_pushstring(L, "notification_strings");
                                lua_setfield(L, -2, "kind");
                                break;
                        }
                        return 1;
                    }
                    lua_createtable(L, 0, 8);
                    lua_pushstring(L, minfo.path);
                    lua_setfield(L, -2, "path");
                    if (minfo.modId != NULL) {
                        lua_pushstring(L, minfo.modId);
                        lua_setfield(L, -2, "mod");
                    }
                    SetIntField(L, "size", minfo.byteSize);
                    switch (minfo.kind) {
                        case MISC_FILE_DEBUG_ASCII:
                            lua_pushstring(L, "debug_ascii");
                            lua_setfield(L, -2, "kind");
                            break;
                        case MISC_FILE_DEMO:
                            lua_pushstring(L, "demo");
                            lua_setfield(L, -2, "kind");
                            SetIntField(L, "frames", minfo.frameCount);
                            break;
                        case MISC_FILE_SPECIAL_STAGE_COURSE:
                            lua_pushstring(L, "special_stage_course");
                            lua_setfield(L, -2, "kind");
                            SetIntField(L, "objects", minfo.objectCount);
                            break;
                        case MISC_FILE_SPECIAL_STAGE_HUD:
                            lua_pushstring(L, "special_stage_hud");
                            lua_setfield(L, -2, "kind");
                            break;
                        case MISC_FILE_BONUS_CAPSULE:
                            lua_pushstring(L, "bonus_capsule");
                            lua_setfield(L, -2, "kind");
                            break;
                        case MISC_FILE_PLAYER_TILE_INFO:
                            lua_pushstring(L, "player_tile_info");
                            lua_setfield(L, -2, "kind");
                            break;
                        case MISC_FILE_CHAR_SELECT_PAL:
                            lua_pushstring(L, "palette");
                            lua_setfield(L, -2, "kind");
                            lua_createtable(L, minfo.colorCount, 0);
                            for (int ci = 0; ci < minfo.colorCount; ci++) {
                                lua_pushinteger(L, minfo.colors[ci]);
                                lua_rawseti(L, -2, ci + 1);
                            }
                            lua_setfield(L, -2, "colors");
                            break;
                    }
                    return 1;
                }
                lua_createtable(L, 0, 8);
                lua_pushstring(L, sinfo.path);
                lua_setfield(L, -2, "path");
                if (sinfo.modId != NULL) {
                    lua_pushstring(L, sinfo.modId);
                    lua_setfield(L, -2, "mod");
                }
                if (sinfo.kind == STAGE_CONTENT_FILE_ENTITIES) {
                    lua_pushstring(L, "stage_entities");
                    lua_setfield(L, -2, "kind");
                    SetIntField(L, "regions_x", sinfo.regionsX);
                    SetIntField(L, "regions_y", sinfo.regionsY);
                    SetIntField(L, "interactables", sinfo.interactableCount);
                    SetIntField(L, "enemies", sinfo.enemyCount);
                    SetIntField(L, "itemboxes", sinfo.itemboxCount);
                    SetIntField(L, "rings", sinfo.ringCount);
                    lua_pushboolean(L, sinfo.singlepak);
                    lua_setfield(L, -2, "singlepak");
                } else {
                    lua_pushstring(L, "stage_contents");
                    lua_setfield(L, -2, "kind");
                    SetIntField(L, "levels", sinfo.levelCount);
                }
                return 1;
            }
            lua_createtable(L, 0, 8);
            lua_pushstring(L, info.path);
            lua_setfield(L, -2, "path");
            if (info.modId != NULL) {
                lua_pushstring(L, info.modId);
                lua_setfield(L, -2, "mod");
            }
            switch (info.kind) {
                case TILEMAP_FILE_STAGE_PAL:
                case TILEMAP_FILE_BG_PAL:
                case TILEMAP_FILE_TILEMAP_PAL:
                    lua_pushstring(L, "palette");
                    lua_setfield(L, -2, "kind");
                    lua_createtable(L, info.colorCount, 0);
                    for (int i = 0; i < info.colorCount; i++) {
                        lua_pushinteger(L, info.colors[i]);
                        lua_rawseti(L, -2, i + 1);
                    }
                    lua_setfield(L, -2, "colors");
                    break;
                case TILEMAP_FILE_BG_PICTURE:
                    lua_pushstring(L, "bg_picture");
                    lua_setfield(L, -2, "kind");
                    SetIntField(L, "width", info.width);
                    SetIntField(L, "height", info.height);
                    if (info.pixels != NULL) {
                        lua_pushlstring(L, (const char *)info.pixels, (size_t)info.width * (size_t)info.height);
                        lua_setfield(L, -2, "pixels");
                    }
                    break;
                case TILEMAP_FILE_STAGE_TILES:
                case TILEMAP_FILE_TILEMAP_TILES:
                    lua_pushstring(L, "tileset");
                    lua_setfield(L, -2, "kind");
                    SetIntField(L, "bpp", info.bpp);
                    SetIntField(L, "size", info.tilesSize);
                    if (info.tiles != NULL) {
                        lua_pushlstring(L, (const char *)info.tiles, info.tilesSize);
                        lua_setfield(L, -2, "tiles");
                    }
                    break;
                case TILEMAP_FILE_STAGE_MAP:
                case TILEMAP_FILE_TILEMAP_MAP:
                    lua_pushstring(L, "tilemap");
                    lua_setfield(L, -2, "kind");
                    SetIntField(L, "width", info.mapWidth);
                    SetIntField(L, "height", info.mapHeight);
                    lua_pushboolean(L, info.isStage);
                    lua_setfield(L, -2, "is_stage");
                    lua_pushboolean(L, info.isAffine);
                    lua_setfield(L, -2, "affine");
                    break;
            }
            return 1;
        }
        lua_createtable(L, 0, 8);
        lua_pushstring(L, SpriteStore_FilePath(file));
        lua_setfield(L, -2, "path");
        picture = SpriteStore_FilePicture(file);
        if (picture != PICTURE_NONE) {
            lua_pushstring(L, "picture");
            lua_setfield(L, -2, "kind");
            PushPicture(L, picture);
        } else {
            lua_pushstring(L, "animation");
            lua_setfield(L, -2, "kind");
            PushAnimation(L, SpriteStore_FileAnim(file));
        }
        {
            const char *mod = (picture != PICTURE_NONE) ? SpriteStore_FileMod(file) : SpriteStore_AnimMod(SpriteStore_FileAnim(file));
            if (mod != NULL) {
                lua_pushstring(L, mod);
                lua_setfield(L, -2, "mod");
            }
        }
        return 1;
    }
    lua_createtable(L, 0, 4);
    lua_pushstring(L, PaletteStore_Path(index));
    lua_setfield(L, -2, "path");
    lua_pushstring(L, "palette");
    lua_setfield(L, -2, "kind");
    lua_createtable(L, count, 0);
    for (int i = 0; i < count; i++) {
        lua_pushinteger(L, colors[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "colors");
    if (modId != NULL) {
        lua_pushstring(L, modId);
        lua_setfield(L, -2, "mod");
    }
    return 1;
}

/* ============================== Install ============================== */

static void NewProxyType(lua_State *L, const char *name, lua_CFunction index, lua_CFunction newindex, lua_CFunction eq)
{
    luaL_newmetatable(L, name);
    lua_pushcfunction(L, index);
    lua_setfield(L, -2, "__index");
    if (newindex != NULL) {
        lua_pushcfunction(L, newindex);
        lua_setfield(L, -2, "__newindex");
    }
    if (eq != NULL) {
        lua_pushcfunction(L, eq);
        lua_setfield(L, -2, "__eq");
    }
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
}

static void SetInt(lua_State *L, const char *name, lua_Integer v)
{
    lua_pushinteger(L, v);
    lua_setfield(L, -2, name);
}

/* ============================== Emeralds & Collectibles ============================== */

static int Emeralds_Has(lua_State *L)
{
    if (lua_type(L, 1) == LUA_TSTRING) {
        const char *key = lua_tostring(L, 1);
        lua_pushboolean(L, ModCampaign_HasCollectibleByKey(NULL, key) ? 1 : 0);
        return 1;
    }
    lua_Integer idx = luaL_checkinteger(L, 1);
    lua_pushboolean(L, ModCampaign_HasCollectible(NULL, (int)idx) ? 1 : 0);
    return 1;
}

static int Emeralds_Collect(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.emeralds.collect");
    if (lua_type(L, 1) == LUA_TSTRING) {
        const char *key = lua_tostring(L, 1);
        lua_pushboolean(L, ModCampaign_CollectCollectibleByKey(NULL, key) ? 1 : 0);
        return 1;
    }
    lua_Integer idx = luaL_checkinteger(L, 1);
    lua_pushboolean(L, ModCampaign_CollectCollectible(NULL, (int)idx) ? 1 : 0);
    return 1;
}

static int Emeralds_Count(lua_State *L)
{
    lua_pushinteger(L, ModCampaign_CountCollectibles(NULL));
    return 1;
}

static int Emeralds_Total(lua_State *L)
{
    lua_pushinteger(L, ModCampaign_CollectibleTotal(NULL));
    return 1;
}

static int Emeralds_Mask(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)ModCampaign_CollectibleMask(NULL));
    return 1;
}

static int Emeralds_All(lua_State *L)
{
    lua_pushboolean(L, ModCampaign_HasAllCollectibles(NULL) ? 1 : 0);
    return 1;
}

static int Emeralds_Namespace(lua_State *L)
{
    const char *ns = ModCampaign_ActiveCollectibleNamespace();
    if (ns == NULL || ns[0] == '\0') {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, ns);
    }
    return 1;
}

static int Emeralds_List(lua_State *L)
{
    ModCampaign_PushCollectibleItemsLua(L, NULL, TRUE);
    return 1;
}

static const luaL_Reg kEmeralds[] = {
    { "has", Emeralds_Has },
    { "collect", Emeralds_Collect },
    { "count", Emeralds_Count },
    { "total", Emeralds_Total },
    { "mask", Emeralds_Mask },
    { "all", Emeralds_All },
    { "namespace", Emeralds_Namespace },
    { "list", Emeralds_List },
    { NULL, NULL },
};

/* sa3.collectibles.collect(kind, world_or_key [, index_or_delta]) -> boolean */
static int Collectibles_Collect(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.collectibles.collect");
    const char *kind = luaL_checkstring(L, 1);
    if (strcmp(kind, "chao") == 0) {
        const char *worldId = luaL_optstring(L, 2, "");
        char fallback[16];
        if (worldId[0] == '\0' && gStageData.zone < COURSE_ZONE_COUNT) {
            snprintf(fallback, sizeof(fallback), "%d", (int)gStageData.zone);
            worldId = fallback;
        }
        int chaoIdx = (int)luaL_optinteger(L, 3, 0);
        lua_pushboolean(L, ModSave_CollectItem("chao", worldId, chaoIdx) ? 1 : 0);
        return 1;
    }
    if (strcmp(kind, "special_key") == 0) {
        const char *worldId = luaL_optstring(L, 2, "");
        char fallback[16];
        if (worldId[0] == '\0' && gStageData.zone < COURSE_ZONE_COUNT) {
            snprintf(fallback, sizeof(fallback), "%d", (int)gStageData.zone);
            worldId = fallback;
        }
        int delta = (int)luaL_optinteger(L, 3, 1);
        gStageData.actSpKeyTaken = 1;
        lua_pushboolean(L, ModSave_CollectItem("special_key", worldId, delta) ? 1 : 0);
        return 1;
    }
    if (ModCampaign_GetActiveCollectibleSet(kind) != NULL
        || (ModCampaign_GetActive() == NULL
            && (strcmp(kind, "sa3.emeralds") == 0 || strcmp(kind, "chaos_emeralds") == 0 || strcmp(kind, "emerald") == 0))) {
        if (lua_type(L, 2) == LUA_TSTRING) {
            lua_pushboolean(L, ModCampaign_CollectCollectibleByKey(kind, lua_tostring(L, 2)) ? 1 : 0);
        } else {
            lua_pushboolean(L, ModCampaign_CollectCollectible(kind, (int)luaL_checkinteger(L, 2)) ? 1 : 0);
        }
        return 1;
    }
    const char *key = luaL_optstring(L, 2, "default");
    int arg3 = (int)luaL_optinteger(L, 3, 0);
    lua_pushboolean(L, ModSave_CollectItem(kind, key, arg3) ? 1 : 0);
    return 1;
}

/* sa3.collectibles.has(namespace, index_or_key [, sub_index]) -> boolean */
static int Collectibles_Has(lua_State *L)
{
    const char *ns = luaL_checkstring(L, 1);
    if (ModCampaign_GetActiveCollectibleSet(ns) != NULL
        || (ModCampaign_GetActive() == NULL
            && (strcmp(ns, "sa3.emeralds") == 0 || strcmp(ns, "chaos_emeralds") == 0 || strcmp(ns, "emerald") == 0))) {
        if (lua_type(L, 2) == LUA_TSTRING) {
            lua_pushboolean(L, ModCampaign_HasCollectibleByKey(ns, lua_tostring(L, 2)) ? 1 : 0);
        } else {
            lua_pushboolean(L, ModCampaign_HasCollectible(ns, (int)luaL_checkinteger(L, 2)) ? 1 : 0);
        }
        return 1;
    }
    if (strcmp(ns, "chao") == 0) {
        const char *worldId = luaL_optstring(L, 2, "");
        char fallback[16];
        if (worldId[0] == '\0' && gStageData.zone < COURSE_ZONE_COUNT) {
            snprintf(fallback, sizeof(fallback), "%d", (int)gStageData.zone);
            worldId = fallback;
        }
        bool32 hasSub = !lua_isnoneornil(L, 3);
        int subIdx = hasSub ? (int)luaL_checkinteger(L, 3) : 0;
        lua_pushboolean(L, ModSave_HasItem("chao", worldId, subIdx, hasSub) ? 1 : 0);
        return 1;
    }
    const char *key = luaL_tolstring(L, 2, NULL);
    bool32 has = ModSave_HasItem(ns, key ? key : "", 0, FALSE);
    lua_pop(L, 1);
    lua_pushboolean(L, has ? 1 : 0);
    return 1;
}

void ModLuaApi_Install(lua_State *L)
{
    /* stack top: the plain `sa3` table */
    NewProxyType(L, MT_PLAYER, Player_Index, Player_NewIndex, Player_Eq);
    NewProxyType(L, MT_STAGE, Stage_Index, Stage_NewIndex, NULL);
    NewProxyType(L, MT_CAMERA, Camera_Index, Camera_NewIndex, NULL);
    NewProxyType(L, MT_HUD, Hud_Index, NULL, Hud_Eq);

    lua_pushcfunction(L, Sa3_Player);
    lua_setfield(L, -2, "player");
    lua_pushcfunction(L, Hud_Rgb);
    lua_setfield(L, -2, "rgb");

    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, MT_STAGE);
    lua_setfield(L, -2, "stage");
    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, MT_CAMERA);
    lua_setfield(L, -2, "camera");
    ModSave_Install(L); /* installs unified `sa3.save` and `sa3.save_store` */

    ModLuaUi_Install(L); /* sa3.ui and sa3.input */

    static const luaL_Reg kStorage[] = { { "get", Storage_Get }, { "set", Storage_Set }, { "save", Storage_Save }, { NULL, NULL } };
    luaL_newlib(L, kStorage);
    lua_setfield(L, -2, "storage");

    ModLuaAudio_Install(L); /* sa3.audio */

    static const luaL_Reg kAssets[] = { { "replace", Assets_Replace }, { "list", Assets_List }, { "get", Assets_Get }, { NULL, NULL } };
    luaL_newlib(L, kAssets);
    lua_setfield(L, -2, "assets");

    lua_newtable(L);
    SetInt(L, "BUTTON_A", A_BUTTON);
    SetInt(L, "BUTTON_B", B_BUTTON);
    SetInt(L, "BUTTON_SELECT", SELECT_BUTTON);
    SetInt(L, "BUTTON_START", START_BUTTON);
    SetInt(L, "BUTTON_RIGHT", DPAD_RIGHT);
    SetInt(L, "BUTTON_LEFT", DPAD_LEFT);
    SetInt(L, "BUTTON_UP", DPAD_UP);
    SetInt(L, "BUTTON_DOWN", DPAD_DOWN);
    SetInt(L, "BUTTON_R", R_BUTTON);
    SetInt(L, "BUTTON_L", L_BUTTON);
    SetInt(L, "CHARACTER_SONIC", PLAYABLE_SONIC);
    SetInt(L, "CHARACTER_CREAM", PLAYABLE_CREAM);
    SetInt(L, "CHARACTER_TAILS", PLAYABLE_TAILS);
    SetInt(L, "CHARACTER_KNUCKLES", PLAYABLE_KNUCKLES);
    SetInt(L, "CHARACTER_AMY", PLAYABLE_AMY);
    SetInt(L, "NUM_CHARACTERS", PLAYABLE_COUNT);
    SetInt(L, "MOVESTATE_FACING_LEFT", MOVE_FLAG_FACING_LEFT);
    SetInt(L, "MOVESTATE_IN_AIR", MOVE_FLAG_IN_AIR);
    SetInt(L, "MOVESTATE_JUMPING", MOVE_FLAGS_JUMPING);
    SetInt(L, "MOVESTATE_DEAD", MOVE_FLAG_DEAD);
    SetInt(L, "MOVESTATE_GRAVITY_SWITCHED", MOVE_FLAG_GRAVITY_FLIPPED);
    SetInt(L, "MOVESTATE_GRINDING", MOVE_FLAG_GRINDING);
    SetInt(L, "MOVESTATE_IGNORE_INPUT", MOVE_FLAG_IGNORE_INPUT);
    SetInt(L, "MOVESTATE_TAG_ACTION_CHARGING", MOVE_FLAG_TAG_ACTION_CHARGING);
    SetInt(L, "MOVESTATE_TAG_ACTION_CHARGED", MOVE_FLAG_TAG_ACTION_CHARGED);
    /* item box kinds: "item_box" event and player:give_item */
    SetInt(L, "ITEM_ONE_UP", 0);
    SetInt(L, "ITEM_RINGS_5", 1);
    SetInt(L, "ITEM_RINGS_10", 2);
    SetInt(L, "ITEM_RINGS_RANDOM", 3);
    SetInt(L, "ITEM_SPEED_UP", 4);
    SetInt(L, "ITEM_INVINCIBILITY", 5);
    SetInt(L, "ITEM_SHIELD", 6);
    SetInt(L, "ITEM_MAGNET_SHIELD", 7);
    SetInt(L, "ZONE_1", ZONE_INDEX_0);
    SetInt(L, "ZONE_2", ZONE_INDEX_1);
    SetInt(L, "ZONE_3", ZONE_INDEX_2);
    SetInt(L, "ZONE_4", ZONE_INDEX_3);
    SetInt(L, "ZONE_5", ZONE_INDEX_4);
    SetInt(L, "ZONE_6", ZONE_INDEX_5);
    SetInt(L, "ZONE_7", ZONE_INDEX_6);
    SetInt(L, "ZONE_FINAL", ZONE_INDEX_FINALE);
    SetInt(L, "ZONE_EXTRA", ZONE_INDEX_EXTRA);
    SetInt(L, "ACT_HUB", ACT_SLOT_HUB_AREA);
    SetInt(L, "ACT_1", ACT_SLOT_STAGE_1);
    SetInt(L, "ACT_2", ACT_SLOT_STAGE_2);
    SetInt(L, "ACT_3", ACT_SLOT_STAGE_3);
    SetInt(L, "ACT_BOSS", ACT_SLOT_BOSS);
    SetInt(L, "ACT_BONUS_CAPSULE", ACT_SLOT_BONUS_CAPSULE);
    SetInt(L, "ACT_BONUS_ENEMIES", ACT_SLOT_BONUS_ENEMIES);
    SetInt(L, "NUM_COURSE_ZONES", COURSE_ZONE_COUNT);
    SetInt(L, "CHAO_ALL", CHAO_FOUND_MASK_FULL);
    SetInt(L, "EMERALDS_ALL", EMERALD_FOUND_MASK_FULL);
    SetInt(L, "MAX_PLAYERS", (lua_Integer)ARRAY_COUNT(gPlayers));
    lua_setfield(L, -2, "constants");

    Content_PushNone(L); /* sa3.none: overwrite removes the field it is given for */
    lua_setfield(L, -2, "none");

    ModLuaEvents_Install(L);
    ModLuaContent_Install(L);
    ModLuaMoves_Install(L);
    ModLevels_Install(L);
    ModStageFx_Install(L);
    ModObjects_Install(L);
    ModEnemies_Install(L);
    ModBosses_Install(L);
    ModWorlds_Install(L);
    ModHubs_Install(L);
    ModCutscenes_Install(L);
    ModCampaign_Install(L);
    ModEndings_Install(L);
    ModRulesApi_Install(L);
    ModSpecialStage_Install(L);

    /* Expose `sa3.emeralds` and attach `collect` / `has` runtime helpers to `sa3.collectibles`. */
    luaL_newlib(L, kEmeralds);
    lua_setfield(L, -2, "emeralds");

    lua_getfield(L, -1, "collectibles");
    if (lua_istable(L, -1)) {
        lua_pushcfunction(L, Collectibles_Collect);
        lua_setfield(L, -2, "collect");
        lua_pushcfunction(L, Collectibles_Has);
        lua_setfield(L, -2, "has");
    }
    lua_pop(L, 1);
}

void ModLuaApi_Reset(void)
{
    lua_State *L = ModLua_State();
    for (int i = 0; i < (int)sStorage.count; i++) {
        FlushStorage(L, i);
    }
    if (sStorageReady) {
        GrowList_Clear(&sStorage);
    }
    sHudGeneration++;
    ModLuaEvents_Reset();
    ModLuaUi_Reset();
    ModLuaApiExt_Reset();
    ModLuaContent_Reset();
}
