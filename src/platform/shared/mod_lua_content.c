#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "constants/animations.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_sprites.h"

/*
 * Lua bindings for runtime content registries: sa3.sprites (and, further down the
 * plan, characters / stages / audio).
 */

/* Reads a description given either as a table or as the path of a .json file inside the mod. */
static JsonValue *CheckDescription(lua_State *L, int idx, const char *what)
{
    JsonValue *def = NULL;
    if (lua_type(L, idx) == LUA_TSTRING) {
        char path[1536];
        const char *rel = lua_tostring(L, idx);
        if (!ModLua_ResolveModPath(ModLua_CurrentMod(), rel, path, sizeof(path))) {
            luaL_error(L, "%s: '%s' is not a valid path inside the mod", what, rel);
        }
        def = Json_ParseFile(path);
        if (def == NULL) {
            luaL_error(L, "%s: cannot read or parse '%s'", what, rel);
        }
    } else {
        luaL_checktype(L, idx, LUA_TTABLE);
        def = ModLuaApi_ToJson(L, idx);
    }
    if (def == NULL || def->type != JSON_OBJECT) {
        Json_Free(def);
        luaL_error(L, "%s: expected a table or the path of a .json file", what);
    }
    return def;
}

/* Loads the sheet described at stack index idx; returns the anim id or raises a Lua error. */
int ModLuaContent_LoadSprite(lua_State *L, int idx)
{
    JsonValue *def = CheckDescription(L, idx, "sa3.sprites.load");
    char sheetPath[1536];
    char err[256];
    const char *sheetRel = Json_GetString(def, "sheet", NULL);
    int anim = -1;

    if (sheetRel == NULL || !ModLua_ResolveModPath(ModLua_CurrentMod(), sheetRel, sheetPath, sizeof(sheetPath))) {
        snprintf(err, sizeof(err), "\"sheet\" must be the path of a .png inside the mod");
    } else {
        anim = ModSprite_LoadEx(def, sheetPath, ModLua_CurrentMod(), ModLua_CurrentModRoot(), err, sizeof(err));
    }
    Json_Free(def);
    if (anim < 0) {
        return luaL_error(L, "sa3.sprites.load: %s", err);
    }
    return anim;
}

static int Sprites_Load(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.sprites.load");
    lua_pushinteger(L, ModLuaContent_LoadSprite(L, 1));
    return 1;
}

static int Sprites_Recolor(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.sprites.recolor");
    int baseAnim = (int)luaL_checkinteger(L, 1);
    luaL_checkany(L, 2);
    JsonValue *palDef = ModLuaApi_ToJson(L, 2);
    char err[256];
    int newAnim = -1;
    if (palDef == NULL) {
        return luaL_error(L, "sa3.sprites.recolor: palette must be a table, array, or file path");
    }
    newAnim = ModSprite_Recolor(baseAnim, palDef, ModLua_CurrentMod(), ModLua_CurrentModRoot(), err, sizeof(err));
    Json_Free(palDef);
    if (newAnim < 0) {
        return luaL_error(L, "sa3.sprites.recolor: %s", err);
    }
    lua_pushinteger(L, newAnim);
    return 1;
}

static int Sprites_Replace(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.sprites.replace");
    int romAnim = (int)luaL_checkinteger(L, 1);
    char err[256];
    bool32 ok = FALSE;
    if (lua_type(L, 2) == LUA_TNUMBER) {
        int existingAnim = (int)lua_tointeger(L, 2);
        ok = ModSprite_ReplaceRom(romAnim, NULL, existingAnim, ModLua_CurrentMod(), ModLua_CurrentModRoot(), err, sizeof(err));
    } else {
        JsonValue *def = CheckDescription(L, 2, "sa3.sprites.replace");
        ok = ModSprite_ReplaceRom(romAnim, def, -1, ModLua_CurrentMod(), ModLua_CurrentModRoot(), err, sizeof(err));
        Json_Free(def);
    }
    if (!ok) {
        return luaL_error(L, "sa3.sprites.replace: %s", err);
    }
    return 0;
}

static int Sprites_Restore(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.sprites.restore");
    int romAnim = (int)luaL_checkinteger(L, 1);
    lua_pushboolean(L, ModSprite_RestoreRom(romAnim));
    return 1;
}

static int Sprites_Info(lua_State *L)
{
    ModSpriteInfo info;
    int animId = (int)luaL_checkinteger(L, 1);
    if (!ModSprite_GetInfo(animId, &info)) {
        int variants = ModSprite_VariantCount(animId);
        if (variants <= 0) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 5);
        lua_pushinteger(L, animId);
        lua_setfield(L, -2, "anim");
        lua_pushinteger(L, variants);
        lua_setfield(L, -2, "variants");
        lua_pushinteger(L, ModSprite_MaxTiles(animId));
        lua_setfield(L, -2, "tiles");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "custom");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "replaced");
        return 1;
    }
    lua_createtable(L, 0, 9);
    lua_pushinteger(L, info.animId);
    lua_setfield(L, -2, "anim");
    lua_pushinteger(L, info.frameCount);
    lua_setfield(L, -2, "frames");
    lua_pushinteger(L, info.variantCount);
    lua_setfield(L, -2, "variants");
    lua_pushinteger(L, info.maxTiles);
    lua_setfield(L, -2, "tiles");
    lua_pushinteger(L, info.maxParts);
    lua_setfield(L, -2, "parts");
    lua_pushinteger(L, info.bpp);
    lua_setfield(L, -2, "bpp");
    lua_pushinteger(L, info.paletteCount);
    lua_setfield(L, -2, "palettes");
    lua_pushboolean(L, animId >= MOD_SPRITE_ANIM_BASE);
    lua_setfield(L, -2, "custom");
    lua_pushboolean(L, info.replaced);
    lua_setfield(L, -2, "replaced");
    return 1;
}

#define MT_SPRITE_INST "sa3.Sprite"

typedef struct {
    int idx;
    u32 gen;
} LuaSpriteUd;

static LuaSpriteUd *CheckSpriteUd(lua_State *L, int idx)
{
    return (LuaSpriteUd *)luaL_checkudata(L, idx, MT_SPRITE_INST);
}

static int SpriteInst_Destroy(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:destroy");
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    lua_pushboolean(L, ModSprite_DestroyInstance(ud->idx, ud->gen));
    return 1;
}

static int SpriteInst_Reset(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:reset");
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    if (!ModSprite_ResetInstanceAnim(ud->idx, ud->gen)) {
        return luaL_error(L, "sprite instance has been destroyed");
    }
    return 0;
}

static int SpriteInst_Hitbox(lua_State *L)
{
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    int slot = (int)luaL_optinteger(L, 2, 1) - 1;
    if (slot < 0 || slot >= 16) {
        return luaL_error(L, "sprite:hitbox: slot %d out of range (1..16)", slot + 1);
    }
    Hitbox hb;
    if (!ModSprite_GetInstanceHitbox(ud->idx, ud->gen, slot, &hb)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, hb.b.left);
    lua_pushinteger(L, hb.b.top);
    lua_pushinteger(L, hb.b.right);
    lua_pushinteger(L, hb.b.bottom);
    return 4;
}

static int SpriteInst_Index(lua_State *L)
{
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, ModSprite_IsInstanceValid(ud->idx, ud->gen));
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 2);

    ModSpriteInstanceState st;
    if (!ModSprite_GetInstanceState(ud->idx, ud->gen, &st)) {
        return luaL_error(L, "sprite instance has been destroyed");
    }

    if (strcmp(k, "x") == 0) {
        lua_pushnumber(L, st.x);
    } else if (strcmp(k, "y") == 0) {
        lua_pushnumber(L, st.y);
    } else if (strcmp(k, "world_space") == 0) {
        lua_pushboolean(L, st.worldSpace);
    } else if (strcmp(k, "anim") == 0) {
        lua_pushinteger(L, st.anim);
    } else if (strcmp(k, "variant") == 0) {
        lua_pushinteger(L, st.variant);
    } else if (strcmp(k, "speed") == 0) {
        lua_pushnumber(L, st.speed);
    } else if (strcmp(k, "flip_h") == 0) {
        lua_pushboolean(L, st.flipH);
    } else if (strcmp(k, "flip_v") == 0) {
        lua_pushboolean(L, st.flipV);
    } else if (strcmp(k, "rotation") == 0) {
        lua_pushnumber(L, st.rotation);
    } else if (strcmp(k, "scale_x") == 0) {
        lua_pushnumber(L, st.scaleX);
    } else if (strcmp(k, "scale_y") == 0) {
        lua_pushnumber(L, st.scaleY);
    } else if (strcmp(k, "priority") == 0) {
        lua_pushinteger(L, st.priority);
    } else if (strcmp(k, "oam_order") == 0) {
        lua_pushinteger(L, st.oamOrder);
    } else if (strcmp(k, "palette") == 0) {
        if (st.palette < 0) {
            lua_pushnil(L);
        } else {
            lua_pushinteger(L, st.palette);
        }
    } else if (strcmp(k, "visible") == 0) {
        lua_pushboolean(L, st.visible);
    } else {
        return luaL_error(L, "sa3.Sprite has no field '%s'", k);
    }
    return 1;
}

static int SpriteInst_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a sprite field");
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    const char *k = luaL_checkstring(L, 2);
    ModSpriteInstanceState st;
    if (!ModSprite_GetInstanceState(ud->idx, ud->gen, &st)) {
        return luaL_error(L, "sprite instance has been destroyed");
    }

    if (strcmp(k, "x") == 0) {
        st.x = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "y") == 0) {
        st.y = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "world_space") == 0) {
        st.worldSpace = lua_toboolean(L, 3) ? TRUE : FALSE;
    } else if (strcmp(k, "anim") == 0) {
        lua_Integer a = luaL_checkinteger(L, 3);
        if (a < 0 || a >= MOD_SPRITE_ANIM_END) {
            return luaL_error(L, "sprite.anim out of range");
        }
        st.anim = (u16)a;
    } else if (strcmp(k, "variant") == 0) {
        lua_Integer v = luaL_checkinteger(L, 3);
        if (v < 0 || v >= MOD_SPRITE_MAX_VARIANTS) {
            return luaL_error(L, "sprite.variant out of range");
        }
        st.variant = (u8)v;
    } else if (strcmp(k, "speed") == 0) {
        st.speed = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "flip_h") == 0) {
        st.flipH = lua_toboolean(L, 3) ? TRUE : FALSE;
    } else if (strcmp(k, "flip_v") == 0) {
        st.flipV = lua_toboolean(L, 3) ? TRUE : FALSE;
    } else if (strcmp(k, "rotation") == 0) {
        st.rotation = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "scale_x") == 0) {
        st.scaleX = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "scale_y") == 0) {
        st.scaleY = (f32)luaL_checknumber(L, 3);
    } else if (strcmp(k, "priority") == 0) {
        st.priority = (u8)(luaL_checkinteger(L, 3) & 3);
    } else if (strcmp(k, "oam_order") == 0) {
        st.oamOrder = (u8)(luaL_checkinteger(L, 3) & 31);
    } else if (strcmp(k, "palette") == 0) {
        if (lua_isnil(L, 3)) {
            st.palette = -1;
        } else {
            lua_Integer p = luaL_checkinteger(L, 3);
            if (p < -1 || p > 15) {
                return luaL_error(L, "sprite.palette must be nil or 0..15");
            }
            st.palette = (s8)p;
        }
    } else if (strcmp(k, "visible") == 0) {
        st.visible = lua_toboolean(L, 3) ? TRUE : FALSE;
    } else {
        return luaL_error(L, "sa3.Sprite field '%s' is unknown or read-only", k);
    }

    char err[256];
    if (!ModSprite_SetInstanceState(ud->idx, ud->gen, &st, err, sizeof(err))) {
        return luaL_error(L, "sa3.Sprite: %s", err);
    }
    return 0;
}

static int Sprites_Spawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.sprites.spawn");
    int animId = -1;
    bool32 hasOpts = lua_istable(L, 1);
    if (hasOpts) {
        lua_getfield(L, 1, "anim");
        animId = (int)luaL_checkinteger(L, -1);
        lua_pop(L, 1);
    } else {
        animId = (int)luaL_checkinteger(L, 1);
    }

    char err[256];
    u32 gen = 0;
    int idx = ModSprite_SpawnInstance(animId, ModLua_CurrentMod(), &gen, err, sizeof(err));
    if (idx < 0) {
        return luaL_error(L, "%s", err);
    }

    ModSpriteInstanceState st;
    ModSprite_GetInstanceState(idx, gen, &st);
    if (hasOpts) {
        lua_getfield(L, 1, "x");
        if (!lua_isnil(L, -1))
            st.x = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "y");
        if (!lua_isnil(L, -1))
            st.y = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "world_space");
        if (!lua_isnil(L, -1))
            st.worldSpace = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 1, "variant");
        if (!lua_isnil(L, -1))
            st.variant = (u8)luaL_checkinteger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "speed");
        if (!lua_isnil(L, -1))
            st.speed = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "flip_h");
        if (!lua_isnil(L, -1))
            st.flipH = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 1, "flip_v");
        if (!lua_isnil(L, -1))
            st.flipV = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 1, "rotation");
        if (!lua_isnil(L, -1))
            st.rotation = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "scale_x");
        if (!lua_isnil(L, -1))
            st.scaleX = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "scale_y");
        if (!lua_isnil(L, -1))
            st.scaleY = (f32)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 1, "priority");
        if (!lua_isnil(L, -1))
            st.priority = (u8)(luaL_checkinteger(L, -1) & 3);
        lua_pop(L, 1);

        lua_getfield(L, 1, "oam_order");
        if (!lua_isnil(L, -1))
            st.oamOrder = (u8)(luaL_checkinteger(L, -1) & 31);
        lua_pop(L, 1);

        lua_getfield(L, 1, "palette");
        if (!lua_isnil(L, -1)) {
            lua_Integer p = luaL_checkinteger(L, -1);
            st.palette = (p < -1 || p > 15) ? -1 : (s8)p;
        }
        lua_pop(L, 1);

        lua_getfield(L, 1, "visible");
        if (!lua_isnil(L, -1))
            st.visible = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
    } else {
        if (!lua_isnoneornil(L, 2))
            st.x = (f32)luaL_checknumber(L, 2);
        if (!lua_isnoneornil(L, 3))
            st.y = (f32)luaL_checknumber(L, 3);
    }

    if (!ModSprite_SetInstanceState(idx, gen, &st, err, sizeof(err))) {
        ModSprite_DestroyInstance(idx, gen);
        return luaL_error(L, "sa3.sprites.spawn: %s", err);
    }

    LuaSpriteUd *ud = (LuaSpriteUd *)lua_newuserdatauv(L, sizeof(LuaSpriteUd), 0);
    ud->idx = idx;
    ud->gen = gen;
    luaL_setmetatable(L, MT_SPRITE_INST);
    return 1;
}


/* ============================== sa3.characters ============================== */

static int sCharHookRefs[MOD_CHAR_MAX][MOD_CHAR_HOOK_COUNT];
static int sCharHookMod[MOD_CHAR_MAX];
static bool8 sCharHooksInit = FALSE;

static const char *const kCharHookNames[MOD_CHAR_HOOK_COUNT] = {
    "on_init",
    "on_update",
    "on_jump_action",
    "on_attack",
    "on_trick",
    "on_tag_action",
    "on_ground_physics",
    "on_air_physics",
    "on_slope_physics",
    "on_physics",
};

static const char *const kMovementSubNames[4] = {
    "on_ground",
    "on_air",
    "on_slope",
    "on_physics",
};

static void PushMovementInput(lua_State *L, const Player *p)
{
    const ButtonConfig *bc = &gStageData.buttonConfig;
    lua_createtable(L, 0, 12);
    lua_pushinteger(L, p->keyInput);
    lua_setfield(L, -2, "held");
    lua_pushinteger(L, p->keyInput2);
    lua_setfield(L, -2, "pressed");
    lua_pushboolean(L, (p->keyInput & DPAD_LEFT) != 0);
    lua_setfield(L, -2, "left");
    lua_pushboolean(L, (p->keyInput & DPAD_RIGHT) != 0);
    lua_setfield(L, -2, "right");
    lua_pushboolean(L, (p->keyInput & DPAD_UP) != 0);
    lua_setfield(L, -2, "up");
    lua_pushboolean(L, (p->keyInput & DPAD_DOWN) != 0);
    lua_setfield(L, -2, "down");
    lua_pushboolean(L, (p->keyInput & bc->jump) != 0);
    lua_setfield(L, -2, "jump");
    lua_pushboolean(L, (p->keyInput2 & bc->jump) != 0);
    lua_setfield(L, -2, "jump_pressed");
    lua_pushboolean(L, (p->keyInput & bc->attack) != 0);
    lua_setfield(L, -2, "attack");
    lua_pushboolean(L, (p->keyInput2 & bc->attack) != 0);
    lua_setfield(L, -2, "attack_pressed");
    lua_pushboolean(L, (p->keyInput & bc->trick) != 0);
    lua_setfield(L, -2, "trick");
    lua_pushboolean(L, (p->keyInput2 & bc->trick) != 0);
    lua_setfield(L, -2, "trick_pressed");
}

static void ClearCharHooks(void)
{
    for (int i = 0; i < MOD_CHAR_MAX; i++) {
        for (int h = 0; h < MOD_CHAR_HOOK_COUNT; h++) {
            sCharHookRefs[i][h] = LUA_NOREF;
        }
        sCharHookMod[i] = -1;
    }
    sCharHooksInit = TRUE;
}

static bool32 DispatchCharHook(int rosterId, int hook, Player *p, Player *partner)
{
    lua_State *L = ModLua_State();
    if (L == NULL || !sCharHooksInit || rosterId < 0 || rosterId >= MOD_CHAR_MAX || hook < 0 || hook >= MOD_CHAR_HOOK_COUNT) {
        return FALSE;
    }
    int ref = sCharHookRefs[rosterId][hook];
    if (ref == LUA_NOREF) {
        return FALSE;
    }
    int nargs = 1;
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    ModLuaApi_PushPlayer(L, p);
    if (hook >= MOD_CHAR_HOOK_GROUND_PHYSICS) {
        PushMovementInput(L, p);
        lua_pushnumber(L, 1.0 / 60.0);
        nargs = 3;
    } else if (partner != NULL) {
        ModLuaApi_PushPlayer(L, partner);
        nargs++;
    }
    if (!ModLua_PCall(sCharHookMod[rosterId], nargs, 1, kCharHookNames[hook])) {
        /* a failing hook is switched off rather than erroring every frame */
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        sCharHookRefs[rosterId][hook] = LUA_NOREF;
        ModLua_Log(sCharHookMod[rosterId], "character hook '%s' disabled after error", kCharHookNames[hook]);
        return FALSE;
    }
    bool32 handled = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return handled;
}

static f32 OptPhysics(lua_State *L, int physIdx, const char *field, f32 fallback, f32 maxVal)
{
    f32 value = fallback;
    if (physIdx != 0) {
        lua_getfield(L, physIdx, field);
        if (!lua_isnil(L, -1)) {
            lua_Number n = luaL_checknumber(L, -1);
            if (!(n >= 0.0 && n < (lua_Number)maxVal)) {
                luaL_error(L, "physics.%s must be in [0, %.0f)", field, (double)maxVal);
            }
            value = (f32)n;
        }
        lua_pop(L, 1);
    }
    return value;
}

static u16 OptU16Field(lua_State *L, int tblIdx, const char *field, u16 fallback)
{
    u16 value = fallback;
    if (tblIdx != 0) {
        lua_getfield(L, tblIdx, field);
        if (!lua_isnil(L, -1)) {
            value = (u16)luaL_checkinteger(L, -1);
        }
        lua_pop(L, 1);
    }
    return value;
}

static bool8 OptBoolField(lua_State *L, int tblIdx, const char *field, bool8 fallback)
{
    bool8 value = fallback;
    if (tblIdx != 0) {
        lua_getfield(L, tblIdx, field);
        if (!lua_isnil(L, -1)) {
            value = lua_toboolean(L, -1) ? TRUE : FALSE;
        }
        lua_pop(L, 1);
    }
    return value;
}

static void OptMoveField(lua_State *L, int tblIdx, const char *field, char *dst, size_t dstSize)
{
    if (tblIdx == 0) {
        return;
    }
    lua_getfield(L, tblIdx, field);
    if (!lua_isnil(L, -1)) {
        const char *s = luaL_checkstring(L, -1);
        if (s[0] != '\0' && !ModPlayerState_CanResolve(s)) {
            luaL_error(L, "abilities.%s: unknown move or state '%s'", field, s);
        }
        snprintf(dst, dstSize, "%s", s);
    }
    lua_pop(L, 1);
}

static void OptMoveVariants(lua_State *L, int tblIdx, const char *field, char dst[4][MOD_CHAR_MOVE_ID_LEN])
{
    if (tblIdx == 0) {
        return;
    }
    lua_getfield(L, tblIdx, field);
    if (lua_istable(L, -1)) {
        for (int i = 0; i < 4; i++) {
            lua_rawgeti(L, -1, i + 1);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                lua_geti(L, -1, i);
            }
            if (!lua_isnil(L, -1)) {
                const char *s = luaL_checkstring(L, -1);
                if (s[0] != '\0' && !ModPlayerState_CanResolve(s)) {
                    luaL_error(L, "abilities.%s[%d]: unknown move or state '%s'", field, i + 1, s);
                }
                snprintf(dst[i], MOD_CHAR_MOVE_ID_LEN, "%s", s);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

/* Reads character fields present in `defIdx` on top of existing defaults in `def`. */
static void ReadCharDef(lua_State *L, int defIdx, ModCharDef *def, int ownerMod)
{
    lua_getfield(L, defIdx, "name");
    if (lua_type(L, -1) == LUA_TSTRING) {
        snprintf(def->name, sizeof(def->name), "%s", lua_tostring(L, -1));
    }
    lua_pop(L, 1);

    if (ownerMod < 0) {
        lua_getfield(L, defIdx, "anim_base");
        if (!lua_isnil(L, -1)) {
            def->animBase = (s16)luaL_checkinteger(L, -1);
        }
        lua_pop(L, 1);
    }

    lua_getfield(L, defIdx, "select_order");
    if (!lua_isnil(L, -1)) {
        def->selectOrder = (s16)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "select_group");
    if (lua_type(L, -1) == LUA_TNUMBER) {
        lua_Integer g = lua_tointeger(L, -1);
        if (g >= 0 && g < NUM_CHARACTERS) {
            def->selectGroup = (u8)g;
        }
    } else if (lua_type(L, -1) == LUA_TSTRING) {
        int id = ModChar_Find(lua_tostring(L, -1));
        if (id >= 0 && id < NUM_CHARACTERS) {
            def->selectGroup = (u8)id;
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "physics");
    if (lua_istable(L, -1)) {
        int physIdx = lua_gettop(L);
        def->physics.maxSpeed = OptPhysics(L, physIdx, "max_speed", def->physics.maxSpeed, 64.0f);
        def->physics.boostSpeed = OptPhysics(L, physIdx, "boost_speed", def->physics.boostSpeed, 64.0f);
        def->physics.topSpeedMargin = OptPhysics(L, physIdx, "top_speed_margin", def->physics.topSpeedMargin, 64.0f);
        lua_getfield(L, physIdx, "accel");
        if (!lua_isnil(L, -1)) {
            lua_Number n = luaL_checknumber(L, -1);
            if (!(n > 0.0 && n < 64.0)) {
                luaL_error(L, "physics.accel must be a positive number");
            }
            def->physics.accel = (f32)n;
            if (ownerMod >= 0) {
                def->physics.hasCustomAccel = TRUE;
            }
        }
        lua_pop(L, 1);
        def->physics.decel = OptPhysics(L, physIdx, "decel", def->physics.decel, 64.0f);
        lua_getfield(L, physIdx, "air_accel");
        if (!lua_isnil(L, -1)) {
            lua_Number n = luaL_checknumber(L, -1);
            if (!(n >= 0.0 && n < 64.0)) {
                luaL_error(L, "physics.air_accel must be in [0, 64)");
            }
            def->physics.airAccel = (f32)n;
            def->physics.hasCustomAirAccel = TRUE;
        }
        lua_pop(L, 1);
        def->physics.jumpForce = OptPhysics(L, physIdx, "jump_force", def->physics.jumpForce, 64.0f);
        def->physics.underwaterJumpForce = OptPhysics(L, physIdx, "underwater_jump_force", def->physics.underwaterJumpForce, 64.0f);
        def->physics.gravity = OptPhysics(L, physIdx, "gravity", def->physics.gravity, 64.0f);
        def->physics.underwaterGravity = OptPhysics(L, physIdx, "underwater_gravity", def->physics.underwaterGravity, 64.0f);
        lua_getfield(L, physIdx, "slope_factor");
        if (!lua_isnil(L, -1)) {
            lua_Number n = luaL_checknumber(L, -1);
            if (!(n >= 0.0 && n < 16.0)) {
                luaL_error(L, "physics.slope_factor must be in [0, 16)");
            }
            def->physics.slopeFactor = (f32)n;
            if (ownerMod >= 0) {
                def->physics.hasCustomSlope = TRUE;
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, physIdx, "ring_accel");
        if (lua_istable(L, -1)) {
            for (int r = 0; r < MOD_CHAR_RING_SPEED_CNT; r++) {
                lua_rawgeti(L, -1, r + 1);
                if (lua_isnumber(L, -1)) {
                    def->physics.ringAccel[r] = (s16)llround(lua_tonumber(L, -1) * 256.0);
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, physIdx, "knockback");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_isnumber(L, -1)) {
                def->physics.knockbackX = (s16)llround(lua_tonumber(L, -1) * 256.0);
            }
            lua_pop(L, 1);
            lua_rawgeti(L, -1, 2);
            if (lua_isnumber(L, -1)) {
                def->physics.knockbackY = (s16)llround(lua_tonumber(L, -1) * 256.0);
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "vx");
            if (lua_isnumber(L, -1)) {
                def->physics.knockbackX = (s16)llround(lua_tonumber(L, -1) * 256.0);
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "vy");
            if (lua_isnumber(L, -1)) {
                def->physics.knockbackY = (s16)llround(lua_tonumber(L, -1) * 256.0);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        def->physics.deathImpulse = OptPhysics(L, physIdx, "death_impulse", def->physics.deathImpulse, 64.0f);
        def->physics.underwaterDeathImpulse = OptPhysics(L, physIdx, "underwater_death_impulse", def->physics.underwaterDeathImpulse, 64.0f);
        def->physics.spindashInitial = OptPhysics(L, physIdx, "spindash_initial", def->physics.spindashInitial, 64.0f);
        def->physics.spindashTapBoost = OptPhysics(L, physIdx, "spindash_tap_boost", def->physics.spindashTapBoost, 64.0f);
        def->physics.spindashMax = OptPhysics(L, physIdx, "spindash_max", def->physics.spindashMax, 64.0f);
        def->physics.rollFriction = OptPhysics(L, physIdx, "roll_friction", def->physics.rollFriction, 64.0f);

        lua_getfield(L, physIdx, "spindash_release");
        if (lua_istable(L, -1)) {
            for (int r = 0; r < MOD_CHAR_SPINDASH_LEVELS; r++) {
                lua_rawgeti(L, -1, r + 1);
                if (lua_isnumber(L, -1)) {
                    def->physics.spindashRelease[r] = (f32)lua_tonumber(L, -1);
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "voices");
    if (lua_istable(L, -1)) {
        int vIdx = lua_gettop(L);
        /* voices.<x> is the entry "voice.<x>" of the character's sounds */
        for (int ev = 0; ev < MOD_SND_COUNT; ev++) {
            const char *name = ModAudio_PlayerEventName(ev);
            if (strncmp(name, "voice.", 6) == 0) {
                ModLuaAudio_SoundField(L, vIdx, "voices", name + 6, &def->sounds.cue[ev]);
            }
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "abilities");
    if (lua_istable(L, -1)) {
        int aIdx = lua_gettop(L);
        def->abilities.canFly = OptBoolField(L, aIdx, "can_fly", def->abilities.canFly);
        def->abilities.canGlide = OptBoolField(L, aIdx, "can_glide", def->abilities.canGlide);
        def->abilities.canClimb = OptBoolField(L, aIdx, "can_climb", def->abilities.canClimb);
        def->abilities.canAirDash = OptBoolField(L, aIdx, "can_air_dash", def->abilities.canAirDash);
        def->abilities.canHammerBounce = OptBoolField(L, aIdx, "can_hammer_bounce", def->abilities.canHammerBounce);
        def->abilities.hasAttackCompanion = OptBoolField(L, aIdx, "has_attack_companion", def->abilities.hasAttackCompanion);
        def->abilities.isSuperCapable = OptBoolField(L, aIdx, "is_super_capable", def->abilities.isSuperCapable);
        def->abilities.canHomingScan = OptBoolField(L, aIdx, "can_homing_scan", def->abilities.canHomingScan);
        def->abilities.canGlideTargetScan = OptBoolField(L, aIdx, "can_glide_target_scan", def->abilities.canGlideTargetScan);
        def->abilities.canAirTrick = OptBoolField(L, aIdx, "can_air_trick", def->abilities.canAirTrick);
        def->abilities.jumpAirAllowUnderwater = OptBoolField(L, aIdx, "jump_air_allow_underwater", def->abilities.jumpAirAllowUnderwater);
        def->abilities.jumpAirCancelsTagCharge
            = OptBoolField(L, aIdx, "jump_air_cancels_tag_charge", def->abilities.jumpAirCancelsTagCharge);
        ModLuaAudio_SoundField(L, aIdx, "abilities", "fly_sound", &def->sounds.cue[MOD_SND_FLY]);
        def->abilities.partnerBoostAnim0 = OptU16Field(L, aIdx, "partner_boost_anim0", def->abilities.partnerBoostAnim0);
        def->abilities.partnerFlyLaunchAnim0 = OptU16Field(L, aIdx, "partner_fly_launch_anim0", def->abilities.partnerFlyLaunchAnim0);
        def->abilities.tagStartAnim0 = OptU16Field(L, aIdx, "tag_start_anim0", def->abilities.tagStartAnim0);

        OptMoveField(L, aIdx, "jump_air", def->abilities.moveJumpAir, sizeof(def->abilities.moveJumpAir));
        OptMoveVariants(L, aIdx, "jump_air_variants", def->abilities.moveJumpAirVariants);
        OptMoveField(L, aIdx, "underwater_action", def->abilities.moveUnderwater, sizeof(def->abilities.moveUnderwater));
        OptMoveField(L, aIdx, "underwater_action_alt", def->abilities.moveUnderwaterAlt, sizeof(def->abilities.moveUnderwaterAlt));
        OptMoveField(L, aIdx, "attack_ground", def->abilities.moveAttackGround, sizeof(def->abilities.moveAttackGround));
        OptMoveField(L, aIdx, "attack_ground_down", def->abilities.moveAttackGroundDown, sizeof(def->abilities.moveAttackGroundDown));
        OptMoveVariants(L, aIdx, "attack_ground_variants", def->abilities.moveAttackGroundVariants);
        OptMoveField(L, aIdx, "attack_air", def->abilities.moveAttackAir, sizeof(def->abilities.moveAttackAir));
        OptMoveField(L, aIdx, "attack_air_up", def->abilities.moveAttackAirUp, sizeof(def->abilities.moveAttackAirUp));
        OptMoveField(L, aIdx, "attack_air_down", def->abilities.moveAttackAirDown, sizeof(def->abilities.moveAttackAirDown));
        OptMoveVariants(L, aIdx, "attack_air_variants", def->abilities.moveAttackAirVariants);
        OptMoveField(L, aIdx, "trick_up", def->abilities.moveTrickUp, sizeof(def->abilities.moveTrickUp));
        OptMoveField(L, aIdx, "trick_down", def->abilities.moveTrickDown, sizeof(def->abilities.moveTrickDown));
        OptMoveField(L, aIdx, "trick_neutral", def->abilities.moveTrickNeutral, sizeof(def->abilities.moveTrickNeutral));

        lua_getfield(L, aIdx, "tag_effect");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_isinteger(L, -1)) def->abilities.tagEffectAnim = (u16)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_rawgeti(L, -1, 2);
            if (lua_isinteger(L, -1)) def->abilities.tagEffectVariant = (u16)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        lua_getfield(L, aIdx, "partner_carry_anim0");
        if (lua_istable(L, -1)) {
            for (int k = 0; k < 2; k++) {
                lua_rawgeti(L, -1, k + 1);
                if (lua_isinteger(L, -1)) def->abilities.partnerCarryAnim0[k] = (u16)lua_tointeger(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, aIdx, "partner_carry_anim2");
        if (lua_istable(L, -1)) {
            for (int k = 0; k < 2; k++) {
                lua_rawgeti(L, -1, k + 1);
                if (lua_isinteger(L, -1)) def->abilities.partnerCarryAnim2[k] = (u16)lua_tointeger(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);

        /* Per-character anims inside shared move states (Step 3C). */
        def->abilities.tagCarryHoldAnim0 = OptU16Field(L, aIdx, "tag_carry_hold_anim0", def->abilities.tagCarryHoldAnim0);
        def->abilities.tagCarryHoldAnim2 = OptU16Field(L, aIdx, "tag_carry_hold_anim2", def->abilities.tagCarryHoldAnim2);
        def->abilities.tagCarryStartAnim0 = OptU16Field(L, aIdx, "tag_carry_start_anim0", def->abilities.tagCarryStartAnim0);
        def->abilities.trickNeutralAnim0 = OptU16Field(L, aIdx, "trick_neutral_anim0", def->abilities.trickNeutralAnim0);
        def->abilities.trickNeutralEffect = (u8)OptU16Field(L, aIdx, "trick_neutral_effect", def->abilities.trickNeutralEffect);
        def->abilities.trickUpFollowupAnim0 = OptU16Field(L, aIdx, "trick_up_followup_anim0", def->abilities.trickUpFollowupAnim0);
        def->abilities.trickDownFollowupAnim0 = OptU16Field(L, aIdx, "trick_down_followup_anim0", def->abilities.trickDownFollowupAnim0);
        ModLuaAudio_SoundField(L, aIdx, "abilities", "trick_down_followup_sound", &def->sounds.cue[MOD_SND_TRICK_DOWN_FOLLOWUP]);

        lua_getfield(L, aIdx, "land_reset_anims");
        if (lua_istable(L, -1)) {
            def->abilities.landResetCount = 0;
            for (int k = 0; k < 4; k++) {
                lua_rawgeti(L, -1, k + 1);
                if (lua_isinteger(L, -1)) {
                    def->abilities.landResetFrom[k] = (u16)lua_tointeger(L, -1);
                    def->abilities.landResetCount = (u8)(k + 1);
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "ui");
    if (lua_istable(L, -1)) {
        int uIdx = lua_gettop(L);
        def->ui.lifeIconVariant = (u8)OptU16Field(L, uIdx, "life_icon_variant", def->ui.lifeIconVariant);
        def->ui.introNameVariant = (u8)OptU16Field(L, uIdx, "intro_name_variant", def->ui.introNameVariant);
        def->ui.omochaoAnim = OptU16Field(L, uIdx, "omochao_anim", def->ui.omochaoAnim);
        def->ui.waterSpecialPalette = OptU16Field(L, uIdx, "water_special_palette", def->ui.waterSpecialPalette);

        lua_getfield(L, uIdx, "itembox_icon");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_isinteger(L, -1)) def->ui.itemBoxAnim = (u16)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_rawgeti(L, -1, 2);
            if (lua_isinteger(L, -1)) def->ui.itemBoxVariant = (u16)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);

        lua_getfield(L, uIdx, "water_palettes");
        if (lua_istable(L, -1)) {
            for (int z = 0; z < 4; z++) {
                lua_rawgeti(L, -1, z + 1);
                if (lua_isinteger(L, -1)) def->ui.waterPalettes[z] = (u16)lua_tointeger(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    for (int h = 0; h < MOD_CHAR_HOOK_COUNT; h++) {
        lua_getfield(L, defIdx, kCharHookNames[h]);
        if (lua_isfunction(L, -1)) {
            def->hookMask |= (u16)(1u << h);
        } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            def->hookMask &= (u16)~(1u << h);
        } else if (!lua_isnil(L, -1)) {
            luaL_error(L, "%s must be a function", kCharHookNames[h]);
        }
        lua_pop(L, 1);
    }

    lua_getfield(L, defIdx, "movement");
    if (lua_istable(L, -1)) {
        int mIdx = lua_gettop(L);
        for (int k = 0; k < 4; k++) {
            int h = MOD_CHAR_HOOK_GROUND_PHYSICS + k;
            lua_getfield(L, mIdx, kMovementSubNames[k]);
            if (lua_isfunction(L, -1)) {
                def->hookMask |= (u16)(1u << h);
            } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                def->hookMask &= (u16)~(1u << h);
            } else if (!lua_isnil(L, -1)) {
                luaL_error(L, "movement.%s must be a function", kMovementSubNames[k]);
            }
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, -1)) {
        luaL_error(L, "movement must be a table");
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "animations");
    bool32 hasAnims = lua_istable(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "hide_limbs");
    if (!lua_isnil(L, -1)) {
        def->hideLimbs = lua_toboolean(L, -1) ? TRUE : FALSE;
    } else if (ownerMod >= 0 && hasAnims) {
        def->hideLimbs = TRUE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "unlocked");
    if (!lua_isnil(L, -1)) {
        def->unlocked = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    /* R8: the character's own sound entries; read after voices / abilities, so a `sounds`
       entry wins over the same entry written through voices.<x> or abilities.*_sound */
    lua_getfield(L, defIdx, "sounds");
    ModLuaAudio_ReadSoundTable(L, lua_gettop(L), "sounds", &def->sounds, NULL, NULL);
    lua_pop(L, 1);
}

/* ---------- Interactions (Step 3D item 1; R8 fills only their sounds) ---------- */

/* An interaction definition: { sounds = {...}, partner_sounds = {...} }. */
static void ReadInteractionDef(lua_State *L, int idx, const char *where, ModSoundTable *sounds, ModSoundTable *partnerSounds)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: an interaction is a table { sounds = ..., partner_sounds = ... }", where);
    }
    ModSoundTable_Clear(sounds);
    ModSoundTable_Clear(partnerSounds);
    char what[192];
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        const char *key = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : NULL;
        if (key != NULL && strcmp(key, "sounds") == 0) {
            snprintf(what, sizeof(what), "%s.sounds", where);
            ModLuaAudio_ReadSoundTable(L, lua_gettop(L), what, sounds, NULL, NULL);
        } else if (key != NULL && strcmp(key, "partner_sounds") == 0) {
            snprintf(what, sizeof(what), "%s.partner_sounds", where);
            ModLuaAudio_ReadSoundTable(L, lua_gettop(L), what, partnerSounds, NULL, NULL);
        } else {
            luaL_error(L, "%s: '%s' is not a field of an interaction (this build has sounds and partner_sounds)", where,
                       key != NULL ? key : "?");
        }
        lua_pop(L, 1);
    }
}

static void RegisterInteractionAt(lua_State *L, const char *leader, const char *partner, int idx, const char *where)
{
    ModSoundTable sounds, partnerSounds;
    char err[256];
    ReadInteractionDef(L, idx, where, &sounds, &partnerSounds);
    if (ModChar_RegisterInteraction(leader, partner, ModLua_CurrentMod(), &sounds, &partnerSounds, err, sizeof(err)) < 0) {
        luaL_error(L, "%s: %s", where, err);
    }
}

/* interactions = { as_leader = { [partner id or "*"] = def }, as_partner = { [leader id or "*"] = def } } */
static void ReadInlineInteractions(lua_State *L, int defIdx, const char *selfId, const char *ctx)
{
    lua_getfield(L, defIdx, "interactions");
    int iIdx = lua_gettop(L);
    if (lua_isnil(L, iIdx)) {
        lua_pop(L, 1);
        return;
    }
    if (!lua_istable(L, iIdx)) {
        luaL_error(L, "%s: interactions must be a table { as_leader = {...}, as_partner = {...} }", ctx);
    }
    lua_pushnil(L);
    while (lua_next(L, iIdx) != 0) {
        const char *side = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : "?";
        bool32 asLeader = strcmp(side, "as_leader") == 0;
        if (!asLeader && strcmp(side, "as_partner") != 0) {
            luaL_error(L, "%s: interactions.%s: the sides are as_leader and as_partner", ctx, side);
        }
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s: interactions.%s must be a table keyed by character id (or \"*\")", ctx, side);
        }
        int sideIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, sideIdx) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING) {
                luaL_error(L, "%s: interactions.%s: keys are character ids (or \"*\")", ctx, side);
            }
            const char *other = lua_tostring(L, -2);
            char where[256];
            snprintf(where, sizeof(where), "%s: interactions.%s[\"%s\"]", ctx, side, other);
            RegisterInteractionAt(L, asLeader ? selfId : other, asLeader ? other : selfId, lua_gettop(L), where);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

/* sa3.characters.register_interaction(leader, partner, { sounds = ..., partner_sounds = ... }) */
static int Characters_RegisterInteraction(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.register_interaction");
    const char *leader = luaL_checkstring(L, 1);
    const char *partner = luaL_checkstring(L, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    char where[192];
    snprintf(where, sizeof(where), "sa3.characters.register_interaction(%s, %s)", leader, partner);
    RegisterInteractionAt(L, leader, partner, 3, where);
    return 0;
}

/* An animation value is an anim id, or a sheet description (table / .json path) to load. */
static int CheckAnimValue(lua_State *L, int idx)
{
    if (lua_type(L, idx) == LUA_TNUMBER) {
        return (int)lua_tointeger(L, idx);
    }
    return ModLuaContent_LoadSprite(L, idx);
}

static void ApplyCharAnimsAndHooks(lua_State *L, int defIdx, int rosterId, bool32 preserveMissingHooks)
{
    char err[256];
    lua_getfield(L, defIdx, "animations");
    if (lua_istable(L, -1)) {
        int animsIdx = lua_gettop(L);

        /* "default" first: it fills every slot, the named ones then override it. */
        lua_getfield(L, animsIdx, "default");
        if (!lua_isnil(L, -1)) {
            int anim = CheckAnimValue(L, lua_gettop(L));
            for (int slot = 0; slot < SA3_CHARANIM_COUNT; slot++) {
                if (!ModChar_SetAnim(rosterId, slot, anim, err, sizeof(err))) {
                    luaL_error(L, "animations.default: %s", err);
                }
            }
        }
        lua_pop(L, 1);

        lua_pushnil(L);
        while (lua_next(L, animsIdx) != 0) {
            int slots[8];
            int slotCount = 0;
            const char *label = "?";
            if (lua_type(L, -2) == LUA_TNUMBER) {
                slots[0] = (int)lua_tointeger(L, -2);
                slotCount = 1;
                label = "[slot]";
            } else if (lua_type(L, -2) == LUA_TSTRING) {
                label = lua_tostring(L, -2);
                if (strcmp(label, "default") == 0) {
                    lua_pop(L, 1);
                    continue;
                }
                slotCount = ModChar_AnimSlotsForName(label, slots, 8);
                if (slotCount == 0) {
                    luaL_error(L, "animations: unknown state '%s'", label);
                }
            }
            int anim = CheckAnimValue(L, lua_gettop(L));
            for (int i = 0; i < slotCount; i++) {
                if (!ModChar_SetAnim(rosterId, slots[i], anim, err, sizeof(err))) {
                    luaL_error(L, "animations.%s: %s", label, err);
                }
            }
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, -1)) {
        luaL_error(L, "animations must be a table");
    }
    lua_pop(L, 1);

    if (!sCharHooksInit) {
        ClearCharHooks();
    }
    sCharHookMod[rosterId] = ModLua_CurrentMod();
    lua_getfield(L, defIdx, "movement");
    int movIdx = lua_istable(L, -1) ? lua_gettop(L) : 0;

    for (int h = 0; h < MOD_CHAR_HOOK_COUNT; h++) {
        lua_getfield(L, defIdx, kCharHookNames[h]);
        if (lua_isnil(L, -1) && movIdx != 0 && h >= MOD_CHAR_HOOK_GROUND_PHYSICS) {
            lua_pop(L, 1);
            lua_getfield(L, movIdx, kMovementSubNames[h - MOD_CHAR_HOOK_GROUND_PHYSICS]);
        }
        if (lua_isfunction(L, -1)) {
            if (sCharHookRefs[rosterId][h] != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, sCharHookRefs[rosterId][h]);
            }
            sCharHookRefs[rosterId][h] = luaL_ref(L, LUA_REGISTRYINDEX);
        } else if (!preserveMissingHooks || (lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
            lua_pop(L, 1);
            if (sCharHookRefs[rosterId][h] != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, sCharHookRefs[rosterId][h]);
                sCharHookRefs[rosterId][h] = LUA_NOREF;
            }
        } else {
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1); /* pop movement */
    ModChar_SetHookDispatcher(DispatchCharHook);
}

static int ResolveCharacterTarget(lua_State *L, int idx, const char *ctx)
{
    int id = -1;
    if (lua_type(L, idx) == LUA_TNUMBER) {
        id = (int)lua_tointeger(L, idx);
    } else if (lua_type(L, idx) == LUA_TSTRING) {
        id = ModChar_Find(lua_tostring(L, idx));
    }
    if (ModChar_Get(id) == NULL) {
        luaL_error(L, "%s: unknown character target", ctx);
    }
    return id;
}

static int Characters_Register(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.register");
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    char err[256];
    int ownerMod = ModLua_CurrentMod();

    const ModCharDef *copyFrom = NULL;
    lua_getfield(L, 2, "template");
    if (!lua_isnil(L, -1)) {
        int copyId = ResolveCharacterTarget(L, lua_gettop(L), "sa3.characters.register template");
        copyFrom = ModChar_Get(copyId);
    } else if (ownerMod >= 0 && ModChar_GetCount() > 0) {
        /* Load-time defaults for omitted fields when no template is specified. */
        int sonicId = ModChar_Find("sonic");
        if (sonicId >= 0) {
            copyFrom = ModChar_Get(sonicId);
        }
    }
    lua_pop(L, 1);

    ModCharDef def;
    ModChar_InitDefaultDef(&def, copyFrom);
    if (strlen(id) >= sizeof(def.id)) {
        return luaL_error(L, "sa3.characters.register: id is too long");
    }
    snprintf(def.id, sizeof(def.id), "%s", id);
    if (copyFrom != NULL) {
        if (copyFrom->selectGroup < NUM_CHARACTERS) {
            def.selectGroup = copyFrom->selectGroup;
        }
    }
    ReadCharDef(L, 2, &def, ownerMod);

    int rosterId = ModChar_Register(&def, ownerMod, err, sizeof(err));
    if (rosterId < 0) {
        return luaL_error(L, "sa3.characters.register: %s", err);
    }
    ApplyCharAnimsAndHooks(L, 2, rosterId, FALSE);
    ReadInlineInteractions(L, 2, def.id, "sa3.characters.register");
    lua_pushinteger(L, rosterId);
    return 1;
}

static int Characters_Replace(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.replace");
    int targetId = ResolveCharacterTarget(L, 1, "sa3.characters.replace");
    const ModCharDef *existing = ModChar_Get(targetId);
    luaL_checktype(L, 2, LUA_TTABLE);
    char err[256];
    ModCharDef def = *existing;
    int ownerMod = ModLua_CurrentMod();
    ReadCharDef(L, 2, &def, ownerMod);
    int rosterId = ModChar_Replace(targetId, &def, ownerMod, err, sizeof(err));
    if (rosterId < 0) {
        return luaL_error(L, "sa3.characters.replace: %s", err);
    }
    ApplyCharAnimsAndHooks(L, 2, rosterId, TRUE);
    ReadInlineInteractions(L, 2, def.id, "sa3.characters.replace");
    lua_pushinteger(L, rosterId);
    return 1;
}

/* One sound entry as a mod writes it: the cue's name (also a name only reserved so far), false
   for explicit silence. */
static void PushSoundEntry(lua_State *L, s32 cue)
{
    const char *name = (cue > 0) ? ModAudio_CueNameOrReserved(cue) : NULL;
    if (cue == 0) {
        lua_pushboolean(L, 0);
    } else if (name != NULL) {
        lua_pushstring(L, name);
    } else {
        lua_pushinteger(L, cue); /* not reached: every entry is a cue or a reserved name */
    }
}

static void PushCharInfo(lua_State *L, int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL) {
        lua_pushnil(L);
        return;
    }
    lua_createtable(L, 0, 9);
    lua_pushstring(L, c->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, c->name);
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, rosterId);
    lua_setfield(L, -2, "roster_id");
    lua_pushinteger(L, c->animBase);
    lua_setfield(L, -2, "anim_base");
    lua_pushboolean(L, c->unlocked);
    lua_setfield(L, -2, "unlocked");
    lua_pushboolean(L, c->ownerMod >= 0);
    lua_setfield(L, -2, "custom");
    lua_pushboolean(L, c->loadedFromLua);
    lua_setfield(L, -2, "loaded_from_lua");
    lua_pushboolean(L, c->modified);
    lua_setfield(L, -2, "modified");

    lua_createtable(L, 0, 6);
    lua_pushnumber(L, c->physics.maxSpeed);
    lua_setfield(L, -2, "max_speed");
    lua_pushnumber(L, c->physics.boostSpeed);
    lua_setfield(L, -2, "boost_speed");
    lua_pushnumber(L, c->physics.accel);
    lua_setfield(L, -2, "accel");
    lua_pushnumber(L, c->physics.decel);
    lua_setfield(L, -2, "decel");
    lua_pushnumber(L, c->physics.jumpForce);
    lua_setfield(L, -2, "jump_force");
    lua_pushnumber(L, c->physics.gravity);
    lua_setfield(L, -2, "gravity");
    lua_pushnumber(L, c->physics.deathImpulse);
    lua_setfield(L, -2, "death_impulse");
    lua_pushnumber(L, c->physics.underwaterDeathImpulse);
    lua_setfield(L, -2, "underwater_death_impulse");
    lua_pushnumber(L, c->physics.spindashInitial);
    lua_setfield(L, -2, "spindash_initial");
    lua_pushnumber(L, c->physics.spindashTapBoost);
    lua_setfield(L, -2, "spindash_tap_boost");
    lua_pushnumber(L, c->physics.spindashMax);
    lua_setfield(L, -2, "spindash_max");
    lua_pushnumber(L, c->physics.rollFriction);
    lua_setfield(L, -2, "roll_friction");
    lua_createtable(L, MOD_CHAR_SPINDASH_LEVELS, 0);
    for (int r = 0; r < MOD_CHAR_SPINDASH_LEVELS; r++) {
        lua_pushnumber(L, c->physics.spindashRelease[r]);
        lua_rawseti(L, -2, r + 1);
    }
    lua_setfield(L, -2, "spindash_release");
    lua_setfield(L, -2, "physics");

    /* sounds: the character's own entries by event name, as cue names (false = explicit silence;
       absent ones left out); anim_step is { [cue name the step plays] = cue name or false } */
    lua_newtable(L);
    for (int ev = 0; ev < MOD_SND_COUNT; ev++) {
        if (ev == MOD_SND_ANIM_STEP) {
            if (c->sounds.animCount > 0) {
                lua_newtable(L);
                for (int k = 0; k < c->sounds.animCount; k++) {
                    PushSoundEntry(L, c->sounds.animFrom[k]);
                    PushSoundEntry(L, c->sounds.animTo[k]);
                    lua_rawset(L, -3);
                }
                lua_setfield(L, -2, ModAudio_PlayerEventName(ev));
            }
        } else if (c->sounds.cue[ev] != MOD_SOUND_ABSENT) {
            PushSoundEntry(L, c->sounds.cue[ev]);
            lua_setfield(L, -2, ModAudio_PlayerEventName(ev));
        }
    }
    lua_setfield(L, -2, "sounds");
}

static int Characters_List(lua_State *L)
{
    int count = ModChar_GetCount();
    lua_createtable(L, count, 0);
    for (int i = 0; i < count; i++) {
        PushCharInfo(L, i);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Characters_Get(lua_State *L)
{
    int id = (lua_type(L, 1) == LUA_TNUMBER) ? (int)lua_tointeger(L, 1) : ModChar_Find(luaL_checkstring(L, 1));
    PushCharInfo(L, id);
    return 1;
}

static int Characters_Unlock(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.unlock");
    lua_pushboolean(L, ModChar_Unlock(luaL_checkstring(L, 1)));
    return 1;
}

/* sa3.characters.set_player(player_index, id): writes the roster id directly into Player::charFlags.character. */
static int Characters_SetPlayer(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.set_player");
    int playerIndex = (int)luaL_checkinteger(L, 1);
    if (playerIndex < 0 || playerIndex >= NUM_MULTI_PLAYER_CHARS) {
        return luaL_error(L, "sa3.characters.set_player: player index out of range");
    }
    int rosterId = -1;
    if (!lua_isnoneornil(L, 2)) {
        rosterId = (lua_type(L, 2) == LUA_TNUMBER) ? (int)lua_tointeger(L, 2) : ModChar_Find(luaL_checkstring(L, 2));
        if (ModChar_Get(rosterId) == NULL) {
            return luaL_error(L, "sa3.characters.set_player: unknown character");
        }
    }
    ModChar_SetPlayerChar(playerIndex, rosterId);
    return 0;
}

void ModLuaContent_Install(lua_State *L)
{
    if (luaL_newmetatable(L, MT_SPRITE_INST)) {
        static const luaL_Reg kInstMethods[] = {
            { "destroy", SpriteInst_Destroy },
            { "hitbox", SpriteInst_Hitbox },
            { "reset", SpriteInst_Reset },
            { "__index", SpriteInst_Index },
            { "__newindex", SpriteInst_NewIndex },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kInstMethods, 0);
    }
    lua_pop(L, 1);

    /* stack top: the plain `sa3` table */
    static const luaL_Reg kSprites[] = {
        { "load", Sprites_Load },       { "recolor", Sprites_Recolor }, { "replace", Sprites_Replace },
        { "restore", Sprites_Restore }, { "info", Sprites_Info },       { "spawn", Sprites_Spawn },
        { NULL, NULL },
    };
    luaL_newlib(L, kSprites);
    lua_setfield(L, -2, "sprites");

    static const luaL_Reg kCharacters[] = {
        { "register", Characters_Register }, { "replace", Characters_Replace },       { "list", Characters_List },
        { "get", Characters_Get },           { "unlock", Characters_Unlock },         { "set_player", Characters_SetPlayer },
        { "register_interaction", Characters_RegisterInteraction },
        { NULL, NULL },
    };
    luaL_newlib(L, kCharacters);
    lua_setfield(L, -2, "characters");
}

void ModLuaContent_Reset(void)
{
    /* The VM is going away: its function references die with it. */
    ModPlayerState_Reset();
    ClearCharHooks();
    ModChar_SetHookDispatcher(NULL);
    ModChar_Reset();
    ModSprite_ResetForReload();
}
