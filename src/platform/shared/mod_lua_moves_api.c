#include "mod_lua_moves_internal.h"

/*
 * Step 3C4 — Physics Kernel & Move Primitives Lua API.
 *
 * Strictly OS-agnostic C99 (RULES.md W7).
 * All fixed-point arithmetic avoids signed-shift and signed-overflow UB so
 * ASan/UBSan builds stay clean while matching GBA/C arithmetic bit-for-bit.
 *
 * Split modules:
 *   mod_lua_moves_api.c           - sa3.int, sa3.terrain, stage/camera move helpers, install & reset
 *   mod_lua_moves_player.c        - Player move methods (kPlayerMoveMethods) & built-in C effect spawners
 *   mod_lua_moves_player_fields.c - Player Q24.8 / raw fields, scratch8 proxy & generic tag effect tasks
 *   mod_lua_moves_partner_ai.c    - sa3.partner_ai registry & C bridge
 *   mod_lua_moves_companion.c     - sa3.companions registry & C bridge
 */

/* ============================== Shared internal helpers ============================== */

const char *PlayerPhys_EventName(PlayerPhysEvent ev)
{
    switch (ev) {
        case PLAYER_PHYS_EV_LAND:
            return "land";
        case PLAYER_PHYS_EV_LAND_TAG_CHARGED:
            return "land_tag_charged";
        case PLAYER_PHYS_EV_LAND_ROLLING:
            return "land_rolling";
        case PLAYER_PHYS_EV_LEFT_GROUND:
            return "left_ground";
        case PLAYER_PHYS_EV_WATER_FLOAT:
            return "water_float";
        case PLAYER_PHYS_EV_WATER_FLOAT_ALT:
            return "water_float_alt";
        case PLAYER_PHYS_EV_GLIDE_DROP:
            return "glide_drop";
        case PLAYER_PHYS_EV_NONE:
        default:
            return NULL;
    }
}

void ModLuaMovesInt_PushPhysEvent(lua_State *L, PlayerPhysEvent ev)
{
    const char *name = PlayerPhys_EventName(ev);
    if (name != NULL) {
        lua_pushstring(L, name);
    } else {
        lua_pushnil(L);
    }
}

u16 ModLuaMovesInt_ButtonMaskForName(lua_State *L, int idx)
{
    const char *name = luaL_checkstring(L, idx);
    if (strcmp(name, "jump") == 0) {
        return gStageData.padLayout.keyJump;
    }
    if (strcmp(name, "attack") == 0) {
        return gStageData.padLayout.attack;
    }
    if (strcmp(name, "trick") == 0) {
        return gStageData.padLayout.keyTrick;
    }
    luaL_argerror(L, idx, "button must be \"jump\", \"attack\", or \"trick\"");
    return 0;
}

int ModLuaMovesInt_RefOptionalField(lua_State *L, int tblIdx, const char *field, int expectedType, char *err, size_t errSize,
                                    bool32 *ok)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return LUA_NOREF;
    }
    if (lua_type(L, -1) != expectedType) {
        snprintf(err, errSize, "field '%s' must be a %s", field, lua_typename(L, expectedType));
        lua_pop(L, 1);
        *ok = FALSE;
        return LUA_NOREF;
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

/* ============================== sa3.int ============================== */

static lua_Integer CheckExactInt(lua_State *L, int idx)
{
    if (lua_isinteger(L, idx)) {
        return lua_tointeger(L, idx);
    }
    if (lua_type(L, idx) == LUA_TNUMBER) {
        lua_Number n = lua_tonumber(L, idx);
        lua_Integer i = 0;
        if (lua_numbertointeger(n, &i) && (lua_Number)i == n) {
            return i;
        }
    }
    luaL_argerror(L, idx, "expected integer (floats are not allowed in sa3.int)");
    return 0;
}

static s32 Asr32(s32 x, unsigned n)
{
    if (x >= 0) {
        return (s32)((u32)x >> n);
    }
    return (s32)(~((~(u32)x) >> n));
}

static int Int_Div(lua_State *L)
{
    s32 a = (s32)(u32)CheckExactInt(L, 1);
    s32 b = (s32)(u32)CheckExactInt(L, 2);
    if (b == 0) {
        return luaL_error(L, "sa3.int.div: division by zero");
    }
    if (a == INT32_MIN && b == -1) {
        lua_pushinteger(L, (lua_Integer)INT32_MIN);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)(a / b));
    return 1;
}

static int Int_Mod(lua_State *L)
{
    s32 a = (s32)(u32)CheckExactInt(L, 1);
    s32 b = (s32)(u32)CheckExactInt(L, 2);
    if (b == 0) {
        return luaL_error(L, "sa3.int.mod: division by zero");
    }
    if (a == INT32_MIN && b == -1) {
        lua_pushinteger(L, 0);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)(a % b));
    return 1;
}

static int Int_Asr(lua_State *L)
{
    s32 x = (s32)(u32)CheckExactInt(L, 1);
    lua_Integer n = CheckExactInt(L, 2);
    luaL_argcheck(L, n >= 0 && n <= 31, 2, "shift amount must be 0..31");
    lua_pushinteger(L, (lua_Integer)Asr32(x, (unsigned)n));
    return 1;
}

static int Int_Lsr(lua_State *L)
{
    u32 x = (u32)CheckExactInt(L, 1);
    lua_Integer n = CheckExactInt(L, 2);
    luaL_argcheck(L, n >= 0 && n <= 31, 2, "shift amount must be 0..31");
    lua_pushinteger(L, (lua_Integer)(x >> (unsigned)n));
    return 1;
}

static int Int_Shl(lua_State *L)
{
    u32 x = (u32)CheckExactInt(L, 1);
    lua_Integer n = CheckExactInt(L, 2);
    luaL_argcheck(L, n >= 0 && n <= 31, 2, "shift amount must be 0..31");
    lua_pushinteger(L, (lua_Integer)(s32)(x << (unsigned)n));
    return 1;
}

static int Int_S8(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(s8)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_U8(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(u8)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_S16(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(s16)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_U16(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(u16)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_S32(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(s32)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_U32(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(u32)CheckExactInt(L, 1));
    return 1;
}

static int Int_Band(lua_State *L)
{
    int n = lua_gettop(L);
    luaL_argcheck(L, n >= 1, 1, "expected at least one integer");
    u32 acc = (u32)CheckExactInt(L, 1);
    for (int i = 2; i <= n; i++) {
        acc &= (u32)CheckExactInt(L, i);
    }
    lua_pushinteger(L, (lua_Integer)acc);
    return 1;
}

static int Int_Bor(lua_State *L)
{
    int n = lua_gettop(L);
    luaL_argcheck(L, n >= 1, 1, "expected at least one integer");
    u32 acc = (u32)CheckExactInt(L, 1);
    for (int i = 2; i <= n; i++) {
        acc |= (u32)CheckExactInt(L, i);
    }
    lua_pushinteger(L, (lua_Integer)acc);
    return 1;
}

static int Int_Bxor(lua_State *L)
{
    int n = lua_gettop(L);
    luaL_argcheck(L, n >= 1, 1, "expected at least one integer");
    u32 acc = (u32)CheckExactInt(L, 1);
    for (int i = 2; i <= n; i++) {
        acc ^= (u32)CheckExactInt(L, i);
    }
    lua_pushinteger(L, (lua_Integer)acc);
    return 1;
}

static int Int_Bnot(lua_State *L)
{
    u32 x = (u32)CheckExactInt(L, 1);
    lua_pushinteger(L, (lua_Integer)(~x));
    return 1;
}

static int Int_Mul(lua_State *L)
{
    u32 a = (u32)(s32)(u32)CheckExactInt(L, 1);
    u32 b = (u32)(s32)(u32)CheckExactInt(L, 2);
    lua_pushinteger(L, (lua_Integer)(s32)(a * b));
    return 1;
}

static int Int_Q(lua_State *L)
{
    lua_Number v = luaL_checknumber(L, 1);
    if (!(v > -8388608.0 && v < 8388608.0)) {
        return luaL_error(L, "sa3.int.q: value out of Q24.8 range");
    }
    lua_pushinteger(L, (lua_Integer)(s32)(v * 256.0));
    return 1;
}

static int Int_I(lua_State *L)
{
    s32 q = (s32)(u32)CheckExactInt(L, 1);
    lua_pushinteger(L, (lua_Integer)Asr32(q, 8));
    return 1;
}

static int Int_QMul(lua_State *L)
{
    u32 a = (u32)(s32)(u32)CheckExactInt(L, 1);
    u32 b = (u32)(s32)(u32)CheckExactInt(L, 2);
    s32 prod = (s32)(a * b);
    lua_pushinteger(L, (lua_Integer)Asr32(prod, 8));
    return 1;
}

static int CheckTrigIdx(lua_State *L)
{
    lua_Integer i = CheckExactInt(L, 1);
    if (i < 0 || i > 1023) {
        luaL_error(L, "sa3.int trig index %d out of range (0..1023)", (int)i);
    }
    return (int)i;
}

static int Int_Sin(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)kTrigSineSamples[CheckTrigIdx(L)]);
    return 1;
}

static int Int_Cos(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)kTrigSineSamples[CheckTrigIdx(L) + 256]);
    return 1;
}

static int Int_Sin24_8(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)Asr32((s32)kTrigSineSamples[CheckTrigIdx(L)], 6));
    return 1;
}

static int Int_Cos24_8(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)Asr32((s32)kTrigSineSamples[CheckTrigIdx(L) + 256], 6));
    return 1;
}

static int Int_Atan2(lua_State *L)
{
    s16 x = (s16)(u32)CheckExactInt(L, 1);
    s16 y = (s16)(u32)CheckExactInt(L, 2);
    lua_pushinteger(L, (lua_Integer)ArcTan2(x, y));
    return 1;
}

static int Int_Atan2_1024(lua_State *L)
{
    s16 y = (s16)(u32)CheckExactInt(L, 1);
    s16 x = (s16)(u32)CheckExactInt(L, 2);
    lua_pushinteger(L, (lua_Integer)Sprite_CalcVectorAngle(y, x));
    return 1;
}

static int Int_Rand32(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)(u32)LCG_NEXT_U32());
    return 1;
}

static const luaL_Reg kIntFuncs[] = {
    { "div", Int_Div },       { "mod", Int_Mod },       { "asr", Int_Asr },         { "lsr", Int_Lsr },
    { "shl", Int_Shl },       { "s8", Int_S8 },         { "u8", Int_U8 },           { "s16", Int_S16 },
    { "u16", Int_U16 },       { "s32", Int_S32 },       { "u32", Int_U32 },         { "band", Int_Band },
    { "bor", Int_Bor },       { "bxor", Int_Bxor },     { "bnot", Int_Bnot },       { "mul", Int_Mul },
    { "q", Int_Q },           { "i", Int_I },           { "qmul", Int_QMul },       { "sin", Int_Sin },
    { "cos", Int_Cos },       { "sin24_8", Int_Sin24_8 }, { "cos24_8", Int_Cos24_8 },
    { "atan2", Int_Atan2 },   { "atan2_1024", Int_Atan2_1024 }, { "rand32", Int_Rand32 }, { NULL, NULL },
};

/* ============================== sa3.terrain ============================== */

static void ParseTerrainProbeArgs(lua_State *L, s32 *a, s32 *b, s32 *layer, s32 *dir, TerrainTileAngleProbeFn *fn)
{
    *a = (s32)luaL_checkinteger(L, 1);
    *b = (s32)luaL_checkinteger(L, 2);
    *layer = (s32)luaL_checkinteger(L, 3);
    *fn = Terrain_ProbeTileAngleAlongY;

    if (lua_type(L, 4) == LUA_TSTRING) {
        const char *d = lua_tostring(L, 4);
        if (strcmp(d, "down") == 0) {
            *dir = 8;
        } else if (strcmp(d, "up") == 0) {
            *dir = -8;
        } else if (strcmp(d, "right") == 0) {
            *dir = 8;
            *fn = Terrain_ProbeTileAngleAlongX;
        } else if (strcmp(d, "left") == 0) {
            *dir = -8;
            *fn = Terrain_ProbeTileAngleAlongX;
        } else {
            luaL_argerror(L, 4, "dir must be an integer (+/-8) or \"down\"/\"up\"/\"right\"/\"left\"");
        }
    } else {
        *dir = (s32)luaL_checkinteger(L, 4);
    }
    if (!lua_isnoneornil(L, 5) && lua_toboolean(L, 5)) {
        *fn = Terrain_ProbeTileAngleAlongX;
    }
}

static int Terrain_Probe(lua_State *L)
{
    s32 a, b, layer, dir;
    TerrainTileAngleProbeFn fn;
    u8 angle = 0;
    ParseTerrainProbeArgs(L, &a, &b, &layer, &dir, &fn);
    s32 dist = Terrain_ScanSurfaceDistance(a, b, layer, dir, &angle, fn);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Terrain_ProbeFar(lua_State *L)
{
    s32 a, b, layer, dir;
    TerrainTileAngleProbeFn fn;
    u8 angle = 0;
    ParseTerrainProbeArgs(L, &a, &b, &layer, &dir, &fn);
    s32 dist = Terrain_ScanSurfaceDistanceFar(a, b, layer, dir, &angle, fn);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static const luaL_Reg kTerrainFuncs[] = {
    { "probe", Terrain_Probe },
    { "probe_far", Terrain_ProbeFar },
    { NULL, NULL },
};

/* ============================== Stage Move Helpers ============================== */

static int Stage_WaterAt(lua_State *L)
{
    s32 x = (s32)luaL_checkinteger(L, 1);
    s32 y = (s32)luaL_checkinteger(L, 2);
    s16 surfaceY = 0;
    bool32 inWater = gInGameplayStage && Water_ContainsPoint(x, y, &surfaceY);
    lua_pushboolean(L, inWater != 0);
    lua_pushinteger(L, (lua_Integer)surfaceY);
    return 2;
}

static int Stage_PlayerDeathDone(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.player_death_done");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerPhys_PlayerDeathDone(p);
    return 0;
}

static int Stage_PartnerDeathDone(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.partner_death_done");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerPhys_PartnerDeathDone(p);
    return 0;
}

static int Stage_MpDeathSync(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.stage.mp_death_sync");
    (void)L;
    PlayerPhys_MpDeathSync();
    return 0;
}

static const char *GameModeName(u8 mode)
{
    switch (mode) {
        case PLAY_MODE_SOLO:
            return "single_player";
        case PLAY_MODE_ATTRACT_DEMO:
            return "demo";
        case GAME_MODE_CREDITS_DEMO:
            return "credits_demo";
        case PLAY_MODE_TIME_TRIAL:
            return "time_attack";
        case PLAY_MODE_BOSS_TIME_TRIAL:
            return "boss_time_attack";
        case GAME_MODE_MP_STORY_COOP:
            return "mp_story_coop";
        case GAME_MODE_MP_MULTI_PACK:
            return "mp_multi_pack";
        case PLAY_MODE_MP_ONE_CART:
            return "mp_single_pack";
        default:
            return "unknown";
    }
}

static int Stage_ButtonMask(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)ModLuaMovesInt_ButtonMaskForName(L, 1));
    return 1;
}

bool32 ModLuaMoves_StageGet(lua_State *L, const char *k)
{
    if (strcmp(k, "mode") == 0) {
        lua_pushstring(L, GameModeName(ACTIVE_PLAY_MODE));
    } else if (strcmp(k, "disable_time_limit") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.disableTimeLimit);
    } else if (strcmp(k, "stage_state") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.stageState);
    } else if (strcmp(k, "hud_hidden") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.hudHidden);
    } else if (strcmp(k, "companion") == 0) {
        if (gStageData.cheeseTask != NULL) {
            ModLuaMovesInt_PushCompanion(L);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "button_mask") == 0) {
        lua_pushcfunction(L, Stage_ButtonMask);
    } else if (strcmp(k, "water_at") == 0) {
        lua_pushcfunction(L, Stage_WaterAt);
    } else if (strcmp(k, "player_death_done") == 0) {
        lua_pushcfunction(L, Stage_PlayerDeathDone);
    } else if (strcmp(k, "partner_death_done") == 0) {
        lua_pushcfunction(L, Stage_PartnerDeathDone);
    } else if (strcmp(k, "mp_death_sync") == 0) {
        lua_pushcfunction(L, Stage_MpDeathSync);
    } else {
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaMoves_StageSet(lua_State *L, const char *k)
{
    (void)L;
    (void)k;
    return FALSE;
}

/* ============================== Camera Move Helpers ============================== */

static int Camera_Bounds(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)gCameraState.limitLeft);
    lua_pushinteger(L, (lua_Integer)gCameraState.limitTop);
    lua_pushinteger(L, (lua_Integer)gCameraState.maxX);
    lua_pushinteger(L, (lua_Integer)gCameraState.limitBottom);
    return 4;
}

/* The bounds the players are held in: the scroll bounds, with the left edge at player_min_x when that is set and
 * further right (Player_EnforceStageBounds). */
static int Camera_PlayerBounds(lua_State *L)
{
    s32 left = gCameraState.limitLeft;
    if (gCameraPlayerMinX > left) {
        left = gCameraPlayerMinX;
    }
    lua_pushinteger(L, (lua_Integer)left);
    lua_pushinteger(L, (lua_Integer)gCameraState.limitTop);
    lua_pushinteger(L, (lua_Integer)gCameraState.maxX);
    lua_pushinteger(L, (lua_Integer)gCameraState.limitBottom);
    return 4;
}

bool32 ModLuaMoves_CameraGet(lua_State *L, const char *k)
{
    if (strcmp(k, "bounds") == 0) {
        lua_pushcfunction(L, Camera_Bounds);
    } else if (strcmp(k, "player_bounds") == 0) {
        lua_pushcfunction(L, Camera_PlayerBounds);
    } else if (strcmp(k, "look_x_q") == 0) {
        lua_pushinteger(L, (lua_Integer)gCameraState.targetBiasY);
    } else {
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaMoves_CameraSet(lua_State *L, const char *k)
{
    if (strcmp(k, "look_x_q") == 0) {
        gCameraState.targetBiasY = (s32)(u32)luaL_checkinteger(L, 3);
        return TRUE;
    }
    return FALSE;
}

/* ============================== Install & Reset ============================== */

void ModLuaMoves_Reset(void)
{
    lua_State *L = ModLua_State();
    ModLuaMovesInt_PartnerAiReset(L);
    ModLuaMovesInt_CompanionReset(L);
}

void ModLuaMoves_Install(lua_State *L)
{
    /* stack top: the plain `sa3` table */
    ModLuaMovesInt_RegisterScratch8(L);

    luaL_newlib(L, kIntFuncs);
    lua_setfield(L, -2, "int");

    luaL_newlib(L, kTerrainFuncs);
    lua_setfield(L, -2, "terrain");

    ModLuaMovesInt_PartnerAiInstall(L);
    ModLuaMovesInt_CompanionInstall(L);
}
