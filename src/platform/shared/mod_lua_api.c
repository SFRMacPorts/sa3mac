#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "code_0_1.h"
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
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_audio.h"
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
#define MT_SAVE   "sa3.Save"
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

static Player *CheckPlayer(lua_State *L, int idx);
struct Player *ModLuaApi_CheckPlayer(lua_State *L, int idx) { return CheckPlayer(L, idx); }

static Player *CheckPlayer(lua_State *L, int idx)
{
    PlayerProxy *pp = (PlayerProxy *)luaL_checkudata(L, idx, MT_PLAYER);
    if (pp->index < 0 || pp->index >= (int)ARRAY_COUNT(gPlayers)) {
        luaL_error(L, "invalid player");
    }
    return &gPlayers[pp->index];
}

void ModLuaApi_PushPlayer(lua_State *L, void *player)
{
    Player *p = (Player *)player;
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[ARRAY_COUNT(gPlayers)]) {
        lua_pushnil(L);
        return;
    }
    PlayerProxy *pp = (PlayerProxy *)lua_newuserdatauv(L, sizeof(PlayerProxy), 0);
    pp->index = (int)(p - &gPlayers[0]);
    luaL_setmetatable(L, MT_PLAYER);
}

static int Player_Bounce(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:bounce");
    Player *p = CheckPlayer(L, 1);
    lua_Number vy = luaL_optnumber(L, 2, 6.0);
    p->qSpeedAirY = (s16)(-lround(fabs((double)vy) * 256.0));
    p->moveState |= MOVESTATE_IN_AIR;
    return 0;
}

static int Player_Launch(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:launch");
    Player *p = CheckPlayer(L, 1);
    s32 vx = NumToQ8(L, 2);
    s32 vy = NumToQ8(L, 3);
    p->qSpeedAirX = (s16)vx;
    p->qSpeedGround = (s16)vx;
    p->qSpeedAirY = (s16)vy;
    p->moveState |= MOVESTATE_IN_AIR;
    return 0;
}

static int Player_GiveRings(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:give_rings");
    (void)CheckPlayer(L, 1);
    int n = (int)luaL_checkinteger(L, 2);
    int rings = (int)gStageData.rings + n;
    if (rings < 0) {
        rings = 0;
    }
    if (rings > 999) {
        rings = 999;
    }
    gStageData.rings = (u16)rings;
    lua_pushinteger(L, rings);
    return 1;
}

static int Player_HasState(lua_State *L)
{
    Player *p = CheckPlayer(L, 1);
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
    Player *p = CheckPlayer(L, 1);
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
        lua_pushnumber(L, Q8_TO_NUM(p->unk8C));
    } else if (strcmp(k, "accel") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->unk90));
    } else if (strcmp(k, "move_state") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveState);
    } else if (strcmp(k, "move_state2") == 0) {
        lua_pushinteger(L, (lua_Integer)p->moveState2);
    } else if (strcmp(k, "facing_left") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_FACING_LEFT) != 0);
    } else if (strcmp(k, "in_air") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_IN_AIR) != 0);
    } else if (strcmp(k, "dead") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_DEAD) != 0);
    } else if (strcmp(k, "character") == 0) {
        lua_pushinteger(L, p->charFlags.character);
    } else if (strcmp(k, "index") == 0) {
        lua_pushinteger(L, (lua_Integer)(p - &gPlayers[0]));
    } else if (strcmp(k, "char_id") == 0) {
        const ModCharDef *info = ModChar_Get(ModChar_GetPlayerChar(p));
        lua_pushstring(L, (info != NULL) ? info->id : "");
    } else if (strcmp(k, "roster_id") == 0) {
        lua_pushinteger(L, ModChar_GetPlayerChar(p));
    } else if (strcmp(k, "partner_index") == 0) {
        lua_pushinteger(L, p->charFlags.partnerIndex);
    } else if (strcmp(k, "is_controlled") == 0) {
        lua_pushboolean(L, (p - &gPlayers[0]) == gStageData.playerIndex);
    } else if (strcmp(k, "layer") == 0) {
        lua_pushinteger(L, p->layer);
    } else if (strcmp(k, "keys") == 0) {
        lua_pushinteger(L, p->keyInput);
    } else if (strcmp(k, "anim") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.anim0);
    } else if (strcmp(k, "anim_id") == 0) {
        lua_pushinteger(L, (lua_Integer)p->charFlags.anim2);
    } else if (strcmp(k, "invulnerable_frames") == 0) {
        lua_pushinteger(L, p->framesInvulnerable);
    } else if (strcmp(k, "invincible_frames") == 0) {
        lua_pushinteger(L, p->framesInvincible);
    } else if (strcmp(k, "speed_up_frames") == 0) {
        lua_pushinteger(L, p->timerSpeedup);
    } else if (strcmp(k, "boosting") == 0) {
        lua_pushboolean(L, p->charFlags.boostIsActive);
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
    Player *p = CheckPlayer(L, 1);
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
        p->unk8C = NumToQ8(L, 3);
    } else if (strcmp(k, "accel") == 0) {
        p->unk90 = NumToQ8(L, 3);
    } else if (strcmp(k, "move_state") == 0) {
        p->moveState = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "facing_left") == 0) {
        if (lua_toboolean(L, 3)) {
            p->moveState |= MOVESTATE_FACING_LEFT;
        } else {
            p->moveState &= ~MOVESTATE_FACING_LEFT;
        }
    } else if (strcmp(k, "layer") == 0) {
        p->layer = (u8)ClampInt(L, 3, 0, 1);
    } else if (strcmp(k, "invulnerable_frames") == 0) {
        p->framesInvulnerable = (s16)ClampInt(L, 3, 0, 32767);
    } else if (strcmp(k, "invincible_frames") == 0) {
        p->framesInvincible = (s16)ClampInt(L, 3, 0, 32767);
    } else if (strcmp(k, "speed_up_frames") == 0) {
        p->timerSpeedup = (s16)ClampInt(L, 3, 0, 32767);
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
    WarpToMap((s16)level, (s16)warpId);
    return 0;
}

static int Stage_LevelId(lua_State *L)
{
    int zone = (int)luaL_checkinteger(L, 1);
    int act = (int)luaL_checkinteger(L, 2);
    lua_pushinteger(L, LEVEL_INDEX(zone, act));
    return 1;
}

static const luaL_Reg kStageMethods[] = {
    { "warp", Stage_Warp },
    { "level_id", Stage_LevelId },
    { NULL, NULL },
};

static int Stage_Index(lua_State *L)
{
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "level") == 0) {
        lua_pushinteger(L, gStageData.currentLevel);
    } else if (strcmp(k, "zone") == 0) {
        lua_pushinteger(L, gStageData.zone);
    } else if (strcmp(k, "act") == 0) {
        lua_pushinteger(L, gStageData.act);
    } else if (strcmp(k, "rings") == 0) {
        lua_pushinteger(L, gStageData.rings);
    } else if (strcmp(k, "lives") == 0) {
        lua_pushinteger(L, gStageData.lives);
    } else if (strcmp(k, "timer") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.timer);
    } else if (strcmp(k, "level_timer") == 0) {
        lua_pushinteger(L, gStageData.levelTimer);
    } else if (strcmp(k, "flags") == 0) {
        lua_pushinteger(L, gStageData.stageFlags);
    } else if (strcmp(k, "game_mode") == 0) {
        lua_pushinteger(L, gStageData.gameMode);
    } else if (strcmp(k, "difficulty") == 0) {
        lua_pushinteger(L, gStageData.difficulty);
    } else if (strcmp(k, "player_index") == 0) {
        lua_pushinteger(L, gStageData.playerIndex);
    } else if (strcmp(k, "respawn_x") == 0) {
        lua_pushinteger(L, gStageData.respawnX);
    } else if (strcmp(k, "respawn_y") == 0) {
        lua_pushinteger(L, gStageData.respawnY);
    } else if (strcmp(k, "in_stage") == 0) {
        lua_pushboolean(L, gInGameplayStage);
    } else if (strcmp(k, "frame") == 0) {
        lua_pushinteger(L, (lua_Integer)gFrameCount);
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
        gStageData.rings = (u16)ClampInt(L, 3, 0, 999);
    } else if (strcmp(k, "lives") == 0) {
        gStageData.lives = (u8)ClampInt(L, 3, 0, 255);
    } else if (strcmp(k, "timer") == 0) {
        gStageData.timer = (u32)ClampInt(L, 3, 0, 0x7FFFFFFF);
    } else if (strcmp(k, "flags") == 0) {
        gStageData.stageFlags = (u16)ClampInt(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "respawn_x") == 0) {
        gStageData.respawnX = (u16)ClampInt(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "respawn_y") == 0) {
        gStageData.respawnY = (u16)ClampInt(L, 3, 0, 0xFFFF);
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
        lua_pushinteger(L, gCamera.x);
    } else if (strcmp(k, "y") == 0) {
        lua_pushinteger(L, gCamera.y);
    } else if (strcmp(k, "min_x") == 0) {
        lua_pushinteger(L, gCamera.minX);
    } else if (strcmp(k, "max_x") == 0) {
        lua_pushinteger(L, gCamera.maxX);
    } else if (strcmp(k, "min_y") == 0) {
        lua_pushinteger(L, gCamera.minY);
    } else if (strcmp(k, "max_y") == 0) {
        lua_pushinteger(L, gCamera.maxY);
    } else if (strcmp(k, "zoom") == 0) {
        lua_pushnumber(L, (lua_Number)gCameraZoomTarget);
    } else if (strcmp(k, "view_width") == 0) {
        lua_pushinteger(L, gDisplayWidth);
    } else if (strcmp(k, "view_height") == 0) {
        lua_pushinteger(L, gDisplayHeight);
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
        gCamera.x = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "y") == 0) {
        gCamera.y = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "min_x") == 0) {
        gCamera.minX = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "max_x") == 0) {
        gCamera.maxX = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "min_y") == 0) {
        gCamera.minY = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "max_y") == 0) {
        gCamera.maxY = ClampInt(L, 3, -0x8000, 0xFFFFF);
    } else if (strcmp(k, "zoom") == 0) {
        lua_Number z = luaL_checknumber(L, 3);
        if (!(z >= 0.25 && z <= 4.0)) {
            return luaL_error(L, "camera zoom must be between 0.25 and 4");
        }
        VideoConfig_SetCameraZoom((f32)z);
    } else {
        if (!ModLuaApiExt_CameraSet(L, k)) {
            return luaL_error(L, "camera field '%s' is read-only or unknown", k);
        }
    }
    return 0;
}

/* ============================== Save ============================== */

typedef struct {
    SaveGame *save; /* NULL = the loaded save */
    u32 generation; /* hook-scoped proxies die when the hook returns */
} SaveProxy;

static u32 sSaveGeneration = 1;

static SaveGame *CheckSave(lua_State *L, int idx)
{
    SaveProxy *sp = (SaveProxy *)luaL_checkudata(L, idx, MT_SAVE);
    if (sp->save == NULL) {
        return &gLoadedSaveGame;
    }
    if (sp->generation != sSaveGeneration) {
        luaL_error(L, "this save object is only valid inside the hook that received it; use sa3.save instead");
    }
    return sp->save;
}

void *ModLuaApi_CheckSave(lua_State *L, int idx) { return CheckSave(L, idx); }

void ModLuaApi_PushSave(lua_State *L, void *save)
{
    SaveProxy *sp = (SaveProxy *)lua_newuserdatauv(L, sizeof(SaveProxy), 0);
    sp->save = (save == (void *)&gLoadedSaveGame) ? NULL : (SaveGame *)save;
    sp->generation = sSaveGeneration;
    luaL_setmetatable(L, MT_SAVE);
}

void ModLuaApi_EndSaveScope(void) { sSaveGeneration++; }

static int CheckZone(lua_State *L, int idx, int count)
{
    int zone = (int)luaL_checkinteger(L, idx);
    if (zone < 0 || zone >= count) {
        luaL_error(L, "zone index %d out of range (0..%d)", zone, count - 1);
    }
    return zone;
}

static int Save_GetChao(lua_State *L)
{
    SaveGame *s = CheckSave(L, 1);
    lua_pushinteger(L, s->chaoCount[CheckZone(L, 2, NUM_COURSE_ZONES)]);
    return 1;
}

static int Save_SetChao(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_chao");
    SaveGame *s = CheckSave(L, 1);
    s->chaoCount[CheckZone(L, 2, NUM_COURSE_ZONES)] = (u16)ClampInt(L, 3, 0, CHAO_COLLECTED_ALL);
    return 0;
}

static int Save_GetSpecialKeys(lua_State *L)
{
    SaveGame *s = CheckSave(L, 1);
    lua_pushinteger(L, s->specialKeys[CheckZone(L, 2, NUM_COURSE_ZONES)]);
    return 1;
}

static int Save_SetSpecialKeys(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_special_keys");
    SaveGame *s = CheckSave(L, 1);
    s->specialKeys[CheckZone(L, 2, NUM_COURSE_ZONES)] = (u8)ClampInt(L, 3, 0, 255);
    return 0;
}

static int Save_GetStageBits(lua_State *L)
{
    SaveGame *s = CheckSave(L, 1);
    lua_pushinteger(L, s->unlockedStages[CheckZone(L, 2, (int)ARRAY_COUNT(s->unlockedStages))]);
    return 1;
}

static int Save_SetStageBits(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_stage_bits");
    SaveGame *s = CheckSave(L, 1);
    s->unlockedStages[CheckZone(L, 2, (int)ARRAY_COUNT(s->unlockedStages))] = (u8)ClampInt(L, 3, 0, 255);
    return 0;
}

static int Save_GetMedals(lua_State *L)
{
    SaveGame *s = CheckSave(L, 1);
    int zone = CheckZone(L, 2, (int)ARRAY_COUNT(s->collectedMedals));
    int act = CheckZone(L, 3, (int)ARRAY_COUNT(s->collectedMedals[0]));
    lua_pushinteger(L, s->collectedMedals[zone][act]);
    return 1;
}

static int Save_SetMedals(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_medals");
    SaveGame *s = CheckSave(L, 1);
    int zone = CheckZone(L, 2, (int)ARRAY_COUNT(s->collectedMedals));
    int act = CheckZone(L, 3, (int)ARRAY_COUNT(s->collectedMedals[0]));
    s->collectedMedals[zone][act] = (u8)ClampInt(L, 4, 0, 7);
    return 0;
}

static int Save_Complete(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:complete");
    ModLoader_CompleteSaveKeepingIdentity(CheckSave(L, 1));
    return 0;
}

/* Validates the loaded save and writes it to the save file (src/code_0_0.c) */
extern s32 sub_8001FD4(void);

static int Save_Write(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:write");
    SaveGame *s = CheckSave(L, 1);
    if (s != &gLoadedSaveGame) {
        return luaL_error(L, "only the loaded save (sa3.save) can be written");
    }
    lua_pushboolean(L, sub_8001FD4() >= 0);
    return 1;
}

static const luaL_Reg kSaveMethods[] = {
    { "get_chao", Save_GetChao },
    { "set_chao", Save_SetChao },
    { "get_special_keys", Save_GetSpecialKeys },
    { "set_special_keys", Save_SetSpecialKeys },
    { "get_stage_bits", Save_GetStageBits },
    { "set_stage_bits", Save_SetStageBits },
    { "get_medals", Save_GetMedals },
    { "set_medals", Save_SetMedals },
    { "complete", Save_Complete },
    { "write", Save_Write },
    { NULL, NULL },
};

static int Save_Index(lua_State *L)
{
    SaveGame *s = CheckSave(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "unlocked_characters") == 0) {
        lua_pushinteger(L, s->unlockedCharacters);
    } else if (strcmp(k, "unlocked_zones") == 0) {
        lua_pushinteger(L, s->unlockedZones);
    } else if (strcmp(k, "continue_zone") == 0) {
        lua_pushinteger(L, s->continueZone);
    } else if (strcmp(k, "collected_emeralds") == 0) {
        lua_pushinteger(L, s->collectedEmeralds);
    } else if (strcmp(k, "unlock_flags") == 0) {
        lua_pushinteger(L, s->unlockFlags);
    } else if (strcmp(k, "lives") == 0) {
        lua_pushinteger(L, s->unk36);
    } else if (strcmp(k, "difficulty") == 0) {
        lua_pushinteger(L, s->difficulty);
    } else if (strcmp(k, "language") == 0) {
        lua_pushinteger(L, s->language);
    } else if (strcmp(k, "time_limit_disabled") == 0) {
        lua_pushboolean(L, s->disableTimeLimit);
    } else {
        if (ModLuaApiExt_SaveGet(L, (struct SaveGame_ *)s, k)) {
            return 1;
        }
        for (const luaL_Reg *r = kSaveMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return 1;
            }
        }
        lua_pushnil(L);
    }
    return 1;
}

static int Save_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a save field");
    SaveGame *s = CheckSave(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "unlocked_characters") == 0) {
        s->unlockedCharacters = (u8)ClampInt(L, 3, 0, 255);
    } else if (strcmp(k, "unlocked_zones") == 0) {
        s->unlockedZones = (u8)ClampInt(L, 3, 1, 9);
    } else if (strcmp(k, "continue_zone") == 0) {
        s->continueZone = (u8)ClampInt(L, 3, 0, NUM_COURSE_ZONES - 1);
    } else if (strcmp(k, "collected_emeralds") == 0) {
        s->collectedEmeralds = (u8)ClampInt(L, 3, 0, EMERALD_COLLECTED_ALL);
    } else if (strcmp(k, "unlock_flags") == 0) {
        s->unlockFlags = (u8)ClampInt(L, 3, 0, 255);
    } else if (strcmp(k, "lives") == 0) {
        s->unk36 = (u8)ClampInt(L, 3, 0, 255);
    } else if (strcmp(k, "difficulty") == 0) {
        s->difficulty = (u8)ClampInt(L, 3, 0, 1);
    } else if (strcmp(k, "time_limit_disabled") == 0) {
        s->disableTimeLimit = lua_toboolean(L, 3) ? TRUE : FALSE;
    } else {
        if (!ModLuaApiExt_SaveSet(L, (struct SaveGame_ *)s, k)) {
            return luaL_error(L, "save field '%s' is read-only or unknown", k);
        }
    }
    return 0;
}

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

static u16 CheckColor(lua_State *L, int idx) { return (u16)(luaL_checkinteger(L, idx) & 0x7FFF); }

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

static ModStorage sStorage[MOD_LUA_MAX_MODS];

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
    if (mod < 0 || mod >= MOD_LUA_MAX_MODS) {
        return luaL_error(L, "sa3.storage used outside of a mod");
    }
    ModStorage *st = &sStorage[mod];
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
    ModStorage *st = &sStorage[mod];
    if (L == NULL || !st->loaded || !st->dirty) {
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
    sStorage[mod].dirty = TRUE;
    return 0;
}

static int Storage_Save(lua_State *L)
{
    int mod = PushStorageTable(L);
    lua_pop(L, 1);
    sStorage[mod].dirty = TRUE;
    lua_pushboolean(L, FlushStorage(L, mod));
    return 1;
}

JsonValue *ModLuaApi_ToJson(lua_State *L, int idx) { return ToJson(L, idx, 0); }

/* ============================== Audio / video / assets ============================== */

static int Video_SetAspect(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.video.set_aspect");
    static const char *const kNames[] = { "3:2", "4:3", "16:10", "16:9", "21:9", "auto", NULL };
    VideoConfig_SetAspectRatio((AspectRatioMode)luaL_checkoption(L, 1, NULL, kNames));
    return 0;
}

static int Assets_Override(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.assets.override");
    const char *key = luaL_checkstring(L, 1);
    const char *rel = luaL_checkstring(L, 2);
    char full[1536];
    if (strlen(key) >= 250 || !ModLua_ResolveModPath(ModLua_CurrentMod(), rel, full, sizeof(full))) {
        return luaL_error(L, "sa3.assets.override: '%s' is not a valid path inside the mod", rel);
    }
    lua_pushboolean(L, ModLoader_RegisterAssetOverride(key, full));
    return 1;
}

/* ============================== Install ============================== */

static void NewProxyType(lua_State *L, const char *name, lua_CFunction index, lua_CFunction newindex)
{
    luaL_newmetatable(L, name);
    lua_pushcfunction(L, index);
    lua_setfield(L, -2, "__index");
    if (newindex != NULL) {
        lua_pushcfunction(L, newindex);
        lua_setfield(L, -2, "__newindex");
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

void ModLuaApi_Install(lua_State *L)
{
    /* stack top: the plain `sa3` table */
    NewProxyType(L, MT_PLAYER, Player_Index, Player_NewIndex);
    NewProxyType(L, MT_STAGE, Stage_Index, Stage_NewIndex);
    NewProxyType(L, MT_CAMERA, Camera_Index, Camera_NewIndex);
    NewProxyType(L, MT_SAVE, Save_Index, Save_NewIndex);
    NewProxyType(L, MT_HUD, Hud_Index, NULL);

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
    ModLuaApi_PushSave(L, &gLoadedSaveGame);
    lua_setfield(L, -2, "save");

    ModLuaUi_Install(L); /* sa3.ui and sa3.input */

    static const luaL_Reg kStorage[] = { { "get", Storage_Get }, { "set", Storage_Set }, { "save", Storage_Save }, { NULL, NULL } };
    luaL_newlib(L, kStorage);
    lua_setfield(L, -2, "storage");

    ModLuaAudio_Install(L); /* sa3.audio */

    static const luaL_Reg kVideo[] = { { "set_aspect", Video_SetAspect }, { NULL, NULL } };
    luaL_newlib(L, kVideo);
    lua_setfield(L, -2, "video");

    static const luaL_Reg kAssets[] = { { "override", Assets_Override }, { NULL, NULL } };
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
    SetInt(L, "CHARACTER_SONIC", CHARACTER_SONIC);
    SetInt(L, "CHARACTER_CREAM", CHARACTER_CREAM);
    SetInt(L, "CHARACTER_TAILS", CHARACTER_TAILS);
    SetInt(L, "CHARACTER_KNUCKLES", CHARACTER_KNUCKLES);
    SetInt(L, "CHARACTER_AMY", CHARACTER_AMY);
    SetInt(L, "NUM_CHARACTERS", NUM_CHARACTERS);
    SetInt(L, "MOVESTATE_FACING_LEFT", MOVESTATE_FACING_LEFT);
    SetInt(L, "MOVESTATE_IN_AIR", MOVESTATE_IN_AIR);
    SetInt(L, "MOVESTATE_JUMPING", MOVESTATE_JUMPING);
    SetInt(L, "MOVESTATE_DEAD", MOVESTATE_DEAD);
    SetInt(L, "MOVESTATE_GRAVITY_SWITCHED", MOVESTATE_GRAVITY_SWITCHED);
    SetInt(L, "MOVESTATE_GRINDING", MOVESTATE_GRINDING);
    SetInt(L, "MOVESTATE_IGNORE_INPUT", MOVESTATE_IGNORE_INPUT);
    SetInt(L, "MOVESTATE_TAG_ACTION_CHARGING", MOVESTATE_TAG_ACTION_CHARGING);
    SetInt(L, "MOVESTATE_TAG_ACTION_CHARGED", MOVESTATE_TAG_ACTION_CHARGED);
    /* item box kinds: "item_box" event and player:give_item */
    SetInt(L, "ITEM_ONE_UP", 0);
    SetInt(L, "ITEM_RINGS_5", 1);
    SetInt(L, "ITEM_RINGS_10", 2);
    SetInt(L, "ITEM_RINGS_RANDOM", 3);
    SetInt(L, "ITEM_SPEED_UP", 4);
    SetInt(L, "ITEM_INVINCIBILITY", 5);
    SetInt(L, "ITEM_SHIELD", 6);
    SetInt(L, "ITEM_MAGNET_SHIELD", 7);
    SetInt(L, "ZONE_1", ZONE_1);
    SetInt(L, "ZONE_2", ZONE_2);
    SetInt(L, "ZONE_3", ZONE_3);
    SetInt(L, "ZONE_4", ZONE_4);
    SetInt(L, "ZONE_5", ZONE_5);
    SetInt(L, "ZONE_6", ZONE_6);
    SetInt(L, "ZONE_7", ZONE_7);
    SetInt(L, "ZONE_FINAL", ZONE_FINAL);
    SetInt(L, "ZONE_EXTRA", ZONE_EXTRA);
    SetInt(L, "ACT_HUB", ACT_HUB);
    SetInt(L, "ACT_1", ACT_1);
    SetInt(L, "ACT_2", ACT_2);
    SetInt(L, "ACT_3", ACT_3);
    SetInt(L, "ACT_BOSS", ACT_BOSS);
    SetInt(L, "ACT_BONUS_CAPSULE", ACT_BONUS_CAPSULE);
    SetInt(L, "ACT_BONUS_ENEMIES", ACT_BONUS_ENEMIES);
    SetInt(L, "NUM_COURSE_ZONES", NUM_COURSE_ZONES);
    SetInt(L, "CHAO_ALL", CHAO_COLLECTED_ALL);
    SetInt(L, "EMERALDS_ALL", EMERALD_COLLECTED_ALL);
    SetInt(L, "MAX_PLAYERS", (lua_Integer)ARRAY_COUNT(gPlayers));
    lua_setfield(L, -2, "constants");

    ModLuaEvents_Install(L);
    ModLuaContent_Install(L);
}

void ModLuaApi_Reset(void)
{
    lua_State *L = ModLua_State();
    for (int i = 0; i < MOD_LUA_MAX_MODS; i++) {
        FlushStorage(L, i);
    }
    memset(sStorage, 0, sizeof(sStorage));
    sHudGeneration++;
    sSaveGeneration++;
    ModLuaEvents_Reset();
    ModLuaUi_Reset();
    ModLuaApiExt_Reset();
    ModLuaContent_Reset();
}
