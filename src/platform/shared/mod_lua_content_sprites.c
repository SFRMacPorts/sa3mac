#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/color_store.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/sprite_store.h"
#include "mod_lua_content_internal.h"

/*
 * Lua content registries and runtime bindings for colours (sa3.colors), looks (sa3.looks),
 * animations (sa3.animations), and sprite instances (sa3.sprites / sa3.SpriteInstance).
 */

/* ============================== colours and looks ============================== */

const char *ModLuaContent_CurModId(void)
{
    const char *id = ModLua_ModId(ModLua_CurrentMod());
    return id ? id : "";
}

static void PushColorHex(lua_State *L, u32 c)
{
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02x%02x%02x", (unsigned)(c & 0xFF), (unsigned)((c >> 8) & 0xFF), (unsigned)((c >> 16) & 0xFF));
    lua_pushstring(L, hex); /* (lua_pushfstring has no widths) */
}

/* A colour list as a sprite's field gives it: its id, or nil. */
static void PushColorList(lua_State *L, u16 id)
{
    const ColorList *l = (id == COLORS_NONE) ? NULL : Colors_Get(id);
    if (l == NULL) {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, l->name);
    }
}

/* A look as a sprite's field gives it: its id, or nil (also for a sprite's own unnamed look). */
static void PushLook(lua_State *L, u16 id)
{
    const Look *l = (id == LOOK_NONE) ? NULL : Look_Get(id);
    if (l == NULL || l->name[0] == '\0') {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, l->name);
    }
}

/* One colour: "#rrggbb" or { r, g, b }. */
static bool32 ColorAt(lua_State *L, int idx, u32 *out)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) == LUA_TSTRING) {
        return ModSprite_ParseColor(lua_tostring(L, idx), out);
    }
    if (lua_istable(L, idx) && lua_rawlen(L, idx) == 3) {
        lua_Integer c[3];
        for (int i = 0; i < 3; i++) {
            lua_rawgeti(L, idx, i + 1);
            if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0 || lua_tointeger(L, -1) > 255) {
                lua_pop(L, 1);
                return FALSE;
            }
            c[i] = lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        *out = 0xFF000000u | (u32)c[0] | ((u32)c[1] << 8) | ((u32)c[2] << 16);
        return TRUE;
    }
    return FALSE;
}

/*
 * The colours of a table whose keys are colour numbers (0 is the clear one): { [0] = "#000000",
 * "#f8f8f8", ... } or { [15] = { 255, 0, 255 } }. `rgba` keeps what it has for the numbers the table
 * does not give. Returns the count (highest number + 1), -1 with `err`.
 */
static int ColorsFromTable(lua_State *L, int idx, u32 *rgba, int count, char *err, size_t errSize)
{
    idx = lua_absindex(L, idx);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_Integer i;
        u32 c;
        if (!lua_isinteger(L, -2) || (i = lua_tointeger(L, -2)) < 0 || i > 255) {
            snprintf(err, errSize, "a colour list's keys are colour numbers 0..255 ([0] is the clear one)");
            lua_pop(L, 2);
            return -1;
        }
        if (!ColorAt(L, -1, &c)) {
            snprintf(err, errSize, "[%d]: a colour is \"#rrggbb\" or {r, g, b}", (int)i);
            lua_pop(L, 2);
            return -1;
        }
        rgba[i] = c;
        if (i + 1 > count) {
            count = (int)i + 1;
        }
        lua_pop(L, 1);
    }
    if (count <= 0) {
        snprintf(err, errSize, "a colour list has 1 to 256 colours");
        return -1;
    }
    return count;
}

/* A colour list from a Lua value: an existing list's id, or a table of colours (a list named
 * newName); nil / false gives COLORS_NONE. Raises a Lua error if the id is unknown or the table is bad. */
u16 ModLuaContent_ToColors(lua_State *L, int idx, const char *what, const char *newName)
{
    char err[300];
    u32 rgba[256];
    int count;
    u16 id;
    if (lua_isnoneornil(L, idx)) {
        return COLORS_NONE;
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        id = Colors_Find(lua_tostring(L, idx));
        if (id == COLORS_NONE) {
            luaL_error(L, "%s: there is no colour list '%s'", what, lua_tostring(L, idx));
        }
        return id;
    }
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: a colour list is its id, or a table of colours by number", what);
    }
    memset(rgba, 0, sizeof(rgba));
    count = ColorsFromTable(L, idx, rgba, 0, err, sizeof(err));
    if (count < 0) {
        luaL_error(L, "%s: %s", what, err);
    }
    id = Colors_Set(newName, rgba, NULL, count, ModLuaContent_CurModId());
    if (id == COLORS_NONE) {
        luaL_error(L, "%s: %s", what, ColorStore_FullReason());
    }
    return id;
}

/* An unnamed look from a table of effects on the Lua stack. */
static u16 LookFromTable(lua_State *L, int idx, const char *what)
{
    char err[300];
    JsonValue *v;
    u16 id;
    bool32 hasMap;
    idx = lua_absindex(L, idx);
    lua_getfield(L, idx, "map");
    hasMap = lua_isfunction(L, -1);
    if (!hasMap && !lua_isnil(L, -1)) {
        luaL_error(L, "%s: map: a look's map is a function(color) that returns a colour", what);
    }
    lua_pop(L, 1);
    v = ModLuaApi_ToJson(L, idx);
    id = ModSprite_LookFromJson(v, ModLua_CurrentMod(), err, sizeof(err));
    Json_Free(v);
    if (id == LOOK_NONE) {
        luaL_error(L, "%s: %s", what, err);
    }
    if (hasMap) {
        Look *l = Look_Get(id);
        lua_getfield(L, idx, "map");
        l->luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
        l->hasMap = TRUE;
        l->luaMod = ModLua_CurrentMod();
        if (!Look_AddOp(id, LOOK_OP_MAP, 0, 0)) {
            luaL_error(L, "%s: a look has at most 65,535 effects", what);
        }
    }
    return id;
}

/* A look from a Lua value: an existing look's id, or a table of effects (unnamed look); nil /
 * false / "none" gives LOOK_NONE. */
u16 ModLuaContent_ToLook(lua_State *L, int idx, const char *what)
{
    int absIdx = lua_absindex(L, idx);
    u16 id;
    if (lua_isnoneornil(L, absIdx)) {
        return LOOK_NONE;
    }
    if (lua_type(L, absIdx) == LUA_TSTRING) {
        id = Look_Find(lua_tostring(L, absIdx));
        if (id == LOOK_NONE) {
            luaL_error(L, "%s: there is no look '%s'", what, lua_tostring(L, absIdx));
        }
        return id;
    }
    if (!lua_istable(L, absIdx)) {
        luaL_error(L, "%s: a look is its id, or a table of effects", what);
    }
    id = LookFromTable(L, absIdx, what);
    {
        char own[24];
        snprintf(own, sizeof(own), "look.%u", (unsigned)id);
        Look_SetName(id, own);
    }
    return id;
}

/* Answers any colour-mapping look queries queued while drawing sprites. */
void ModSprite_AnswerLookMaps(void)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return;
    }
    for (int i = 1; i < Look_Count(); i++) {
        Look *l = Look_Get((u16)i);
        if (l == NULL || l->luaRef < 0 || l->missingCount == 0) {
            continue;
        }
        int count = l->missingCount;
        u32 missing[64];
        memcpy(missing, l->missing, sizeof(u32) * (size_t)count);
        l->missingCount = 0;
        for (int k = 0; k < count; k++) {
            u32 answer = missing[k];
            lua_rawgeti(L, LUA_REGISTRYINDEX, l->luaRef);
            PushColorHex(L, missing[k]);
            if (ModLua_PCall(l->luaMod, 1, 1, "look map")) {
                if (lua_type(L, -1) == LUA_TSTRING) {
                    ModSprite_ParseColor(lua_tostring(L, -1), &answer);
                }
                lua_pop(L, 1);
            }
            Look_MapSet((u16)i, missing[k], answer);
            l = Look_Get((u16)i);
        }
    }
}

/* Called by Content_Add/Replace/Overwrite for a colour list: a table of colours or a .pal/.gpl/.hex file. */
static bool32 ColorsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    u32 rgba[256];
    u16 c555[256];
    bool32 exact = FALSE;
    int count;
    (void)mode;
    memset(rgba, 0, sizeof(rgba));
    if (lua_type(L, defIdx) == LUA_TSTRING) {
        char path[1536], reason[200];
        size_t size = 0;
        u8 *data;
        if (file != NULL && file[0]) {
            snprintf(path, sizeof(path), "%s", file);
        } else if (!ModLua_ResolveModPath(ModLua_CurrentMod(), lua_tostring(L, defIdx), path, sizeof(path))) {
            snprintf(err, errSize, "'%s' is not a path inside the folder", lua_tostring(L, defIdx));
            return FALSE;
        }
        data = AssetFiles_ReadFile(path, &size);
        if (data == NULL) {
            snprintf(err, errSize, "cannot read the colour list file '%s'", lua_tostring(L, defIdx));
            return FALSE;
        }
        count = Colors_Parse(data, size, rgba, c555, &exact, reason, sizeof(reason));
        free(data);
        if (count <= 0) {
            snprintf(err, errSize, "%s: %s", lua_tostring(L, defIdx), reason);
            return FALSE;
        }
    } else if (lua_istable(L, defIdx)) {
        bool32 hasClear = lua_rawgeti(L, defIdx, 0) != LUA_TNIL;
        lua_pop(L, 1);
        if (!hasClear) {
            snprintf(err, errSize, "a colour list starts at colour [0], the clear one");
            return FALSE;
        }
        count = ColorsFromTable(L, defIdx, rgba, 0, err, errSize);
        if (count < 0) {
            return FALSE;
        }
        for (int i = 0; i < count; i++) {
            rgba[i] |= 0xFF000000u;
        }
    } else {
        snprintf(err, errSize, "a colour list is a table of colours by number, or a .pal / .gpl / .hex file");
        return FALSE;
    }
    if (strlen(id) >= COLOR_NAME_MAX) {
        snprintf(err, errSize, "a colour list's id is at most %d characters", COLOR_NAME_MAX - 1);
        return FALSE;
    }
    if (Colors_Set(id, rgba, exact ? c555 : NULL, count, ModLuaContent_CurModId()) == COLORS_NONE) {
        snprintf(err, errSize, "%s", ColorStore_FullReason());
        return FALSE;
    }
    return TRUE;
}

static bool32 ColorsPushDef(lua_State *L, const char *id)
{
    const ColorList *l = Colors_Get(Colors_Find(id));
    if (l == NULL) {
        return FALSE;
    }
    lua_createtable(L, l->count, 1);
    for (int i = 0; i < l->count; i++) {
        PushColorHex(L, l->rgba[i]);
        lua_rawseti(L, -2, i);
    }
    return TRUE;
}

const ContentKind gContentColors = { "colors", "colour list", ColorsApply, NULL, ColorsPushDef, NULL, TRUE, TRUE, NULL };

/* sa3.colors.get(name): returns a copy of any registered or live colour list by id, or nil. */
static int Colors_GetL(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    if (!ColorsPushDef(L, id)) {
        lua_pushnil(L);
    }
    return 1;
}

/* sa3.colors.set(name, table): changes an existing list's colours live while the game runs. */
static int Colors_SetL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.colors.set");
    const char *name = luaL_checkstring(L, 1);
    u16 id = Colors_Find(name);
    char err[300];
    luaL_checktype(L, 2, LUA_TTABLE);
    if (strlen(name) >= COLOR_NAME_MAX) {
        return luaL_error(L, "sa3.colors.set: the id is too long");
    }
    if (Content_IsLoading()) {
        return luaL_error(L, "sa3.colors.set: changes a live list while the game runs; while content loads, overwrite changes a list");
    }
    if (id == COLORS_NONE) {
        ModLuaContent_ToColors(L, 2, "sa3.colors.set", name);
        return 0;
    }
    {
        const ColorList *l = Colors_Get(id);
        u32 rgba[256];
        int count;
        memcpy(rgba, l->rgba, sizeof(u32) * (size_t)l->count);
        count = ColorsFromTable(L, 2, rgba, l->count, err, sizeof(err));
        if (count < 0) {
            return luaL_error(L, "sa3.colors.set: %s", err);
        }
        for (int i = 0; i < count; i++) {
            lua_pushinteger(L, i);
            if (lua_rawget(L, 2) != LUA_TNIL) {
                Colors_SetColor(id, i, rgba[i]);
            }
            lua_pop(L, 1);
        }
    }
    return 0;
}

static bool32 LooksApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    u16 made, old;
    char what[160];
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a look is a table of effects");
        return FALSE;
    }
    if (strlen(id) >= sizeof(((Look *)0)->name)) {
        snprintf(err, errSize, "a look's id is at most %d characters", (int)sizeof(((Look *)0)->name) - 1);
        return FALSE;
    }
    lua_pushnil(L);
    if (lua_next(L, defIdx) == 0) {
        snprintf(err, errSize, "a look needs at least one effect (replace, tint, lighten, darken, flash, alpha, map)");
        return FALSE;
    }
    lua_pop(L, 2);
    snprintf(what, sizeof(what), "look '%s'", id);
    made = LookFromTable(L, defIdx, what);
    old = (mode == CONTENT_ADD) ? LOOK_NONE : Look_Find(id);
    if (old == LOOK_NONE) {
        Look_SetName(made, id);
        return TRUE;
    }

    Look_Move(old, made);
    return TRUE;
}

const ContentKind gContentLooks = { "looks", "look", LooksApply, NULL, NULL, NULL, FALSE, FALSE, NULL };

/* ============================== animations (sa3.animations, sa3.sprites) ============================== */

/* An animation id, or error. */
static int CheckAnim(lua_State *L, int idx, const char *what)
{
    int n;
    if (lua_type(L, idx) != LUA_TSTRING) {
        luaL_error(L, "%s: an animation is named by its id (a string)", what);
    }
    n = SpriteStore_FindAnim(lua_tostring(L, idx));
    if (n < 0 || n >= SpriteStore_Count() || ModSprite_VariantCount(n) <= 0) {
        luaL_error(L, "%s: there is no animation '%s'", what, lua_tostring(L, idx));
    }
    return n;
}

static bool32 AnimsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    JsonValue *def;
    int n;
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "an animation is a table of fields");
        return FALSE;
    }
    def = ModLuaApi_ToJson(L, defIdx);
    n = ModSprite_Define(id, def, mode == CONTENT_ADD, ModLua_CurrentMod(), err, errSize);
    Json_Free(def);
    return n >= 0;
}

static void AnimsDisable(const char *id) { ModSprite_Disable(SpriteStore_FindAnim(id)); }

static bool32 AnimsPushDef(lua_State *L, const char *id)
{
    char file[SPRITE_NAME_MAX], rel[SPRITE_NAME_MAX + 16], path[1024], err[300];
    JsonValue *def;
    if (SpriteStore_FindAnim(id) < 0) {
        return FALSE;
    }
    AssetFiles_PathFromId(id, file, sizeof(file));
    snprintf(rel, sizeof(rel), "sprites/%s.lua", file);
    if (!AssetFiles_Locate(rel, path, sizeof(path)) || (def = LuaData_ParseFile(path, err, sizeof(err))) == NULL) {
        return FALSE;
    }
    ModLuaApi_PushJson(L, def);
    Json_Free(def);

    lua_pushnil(L);
    lua_setfield(L, -2, "name");
    lua_pushnil(L);
    lua_setfield(L, -2, "number");
    return TRUE;
}

/* Calls `fn` if tbl[key] is a non-empty string different from `skip`. */
void ModLuaContent_RefString(lua_State *L, int tbl, const char *key, const char *kind, const char *skip, const char *where,
                             ContentRefFn fn, void *ud)
{
    lua_getfield(L, tbl, key);
    if (lua_type(L, -1) == LUA_TSTRING && (skip == NULL || strcmp(lua_tostring(L, -1), skip) != 0)) {
        fn(ud, kind, lua_tostring(L, -1), where);
    }
    lua_pop(L, 1);
}

static void AnimsRefs(lua_State *L, const char *id, int defIdx, ContentRefFn fn, void *ud)
{
    if (defIdx == 0) {
        SpriteStoreAnim a;
        if (SpriteStore_GetAnim(SpriteStore_FindAnim(id), &a) && a.colors != COLORS_NONE && Colors_Get(a.colors) != NULL) {
            fn(ud, "colors", Colors_Get(a.colors)->name, "colors");
        }
        return;
    }
    ModLuaContent_RefString(L, defIdx, "colors", "colors", "own", "colors", fn, ud);
    ModLuaContent_RefString(L, defIdx, "same_as", "animations", NULL, "same_as", fn, ud);
    lua_getfield(L, defIdx, "variants");
    if (lua_istable(L, -1)) {
        int variants = lua_gettop(L);
        for (lua_Integer v = 1; v <= (lua_Integer)lua_rawlen(L, variants); v++) {
            lua_rawgeti(L, variants, v);
            if (lua_istable(L, -1)) {
                int steps = lua_gettop(L);
                for (lua_Integer k = 1; k <= (lua_Integer)lua_rawlen(L, steps); k++) {
                    char where[64];
                    lua_rawgeti(L, steps, k);
                    if (lua_istable(L, -1)) {
                        snprintf(where, sizeof(where), "variants[%d][%d]", (int)v, (int)k);
                        ModLuaContent_RefString(L, lua_gettop(L), "goto", "animations", NULL, where, fn, ud);
                        ModLuaContent_RefString(L, lua_gettop(L), "colors", "colors", "own", where, fn, ud);
                        ModLuaContent_RefString(L, lua_gettop(L), "look", "looks", "none", where, fn, ud);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

const ContentKind gContentAnimations = { "animations", "animation", AnimsApply, AnimsDisable, AnimsPushDef, AnimsRefs, FALSE, FALSE, NULL };

/* sa3.sprites.find(id): the id when there is such an animation, or nil */
static int Sprites_Find(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int n = SpriteStore_FindAnim(id);
    if (n < 0 || ModSprite_VariantCount(n) <= 0) {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, SpriteStore_AnimName(n));
    }
    return 1;
}

/* sa3.sprites.info(id): { id, frames, variants, colors, full_color }, or nil */
static int Sprites_Info(lua_State *L)
{
    ModSpriteInfo info;
    int animId = SpriteStore_FindAnim(luaL_checkstring(L, 1));
    if (animId < 0 || !ModSprite_GetInfo(animId, &info)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 6);
    lua_pushstring(L, SpriteStore_AnimName(animId));
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, info.frameCount);
    lua_setfield(L, -2, "frames");
    lua_pushinteger(L, info.variantCount);
    lua_setfield(L, -2, "variants");
    if (info.colors != COLORS_NONE && Colors_Get(info.colors) != NULL) {
        lua_pushstring(L, Colors_Get(info.colors)->name);
        lua_setfield(L, -2, "colors");
    }
    lua_pushboolean(L, info.fullColor);
    lua_setfield(L, -2, "full_color");
    return 1;
}

#define MT_SPRITE_INST "sa3.Sprite"

typedef struct {
    int idx;
    u32 gen;
} LuaSpriteUd;

static LuaSpriteUd *CheckSpriteUd(lua_State *L, int idx) { return (LuaSpriteUd *)luaL_checkudata(L, idx, MT_SPRITE_INST); }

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

/* s:box("hurtbox" | "attack" | n) -> left, top, right, bottom in the sprite's own space (world or screen
 * pixels, as its position), or nil when the pose shown has no such box. n is the box's number as
 * animation files give it: 0 the hurtbox, 1 the attack box, 2..15 the numbered boxes (Step 3C2). */
static int SpriteInst_Box(lua_State *L)
{
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    ModSpriteInstanceState st;
    lua_Integer slot;
    HitboxSlot hb;
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char *name = lua_tostring(L, 2);
        if (strcmp(name, "hurtbox") == 0) {
            slot = 0;
        } else if (strcmp(name, "attack") == 0) {
            slot = 1;
        } else {
            return luaL_error(L, "sprite:box: '%s' is not a box (\"hurtbox\", \"attack\", or a box number 0..15)", name);
        }
    } else if (lua_isinteger(L, 2)) {
        slot = lua_tointeger(L, 2);
        if (slot < 0 || slot > 15) {
            return luaL_error(L, "sprite:box: box %d: a box number is 0..15 (0 the hurtbox, 1 the attack box)", (int)slot);
        }
    } else {
        return luaL_error(L, "sprite:box(\"hurtbox\" | \"attack\" | n): which box");
    }
    if (!ModSprite_GetInstanceState(ud->idx, ud->gen, &st)) {
        return luaL_error(L, "sprite instance has been destroyed");
    }
    if (!ModSprite_GetInstanceHitbox(ud->idx, ud->gen, (int)slot, &hb)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, st.x + hb.bounds.xMin);
    lua_pushnumber(L, st.y + hb.bounds.yMin);
    lua_pushnumber(L, st.x + hb.bounds.xMax);
    lua_pushnumber(L, st.y + hb.bounds.yMax);
    return 4;
}

/* Removed (Step 3C2, no alias): an error that gives the new name. */
static int SpriteInst_HitboxRemoved(lua_State *L)
{
    return luaL_error(L, "sprite:hitbox(slot) was removed: use sprite:box(\"hurtbox\"), sprite:box(\"attack\") or sprite:box(n) "
                         "(n as animation files number the boxes: 0 the hurtbox, 1 the attack box)");
}

static void PushUnderwater(lua_State *L, u16 colors, u16 look)
{
    if (colors == COLORS_NONE && look != LOOK_NONE) {
        PushLook(L, look);
    } else {
        PushColorList(L, colors);
    }
}

/* The underwater colours from a Lua value: a colour list's id or a look's id, or a table of effects
 * (the sprite's own look). */
static void ToUnderwater(lua_State *L, int idx, const char *what, u16 *colors, u16 *look)
{
    *colors = COLORS_NONE;
    *look = LOOK_NONE;
    if (lua_isnoneornil(L, idx)) {
        return;
    }
    if (lua_istable(L, idx) || (lua_type(L, idx) == LUA_TSTRING && Colors_Find(lua_tostring(L, idx)) == COLORS_NONE)) {
        *look = ModLuaContent_ToLook(L, idx, what);
        return;
    }
    *colors = ModLuaContent_ToColors(L, idx, what, "underwater");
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
        lua_pushstring(L, SpriteStore_AnimName(st.anim));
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
    } else if (strcmp(k, "order") == 0 || strcmp(k, "oam_order") == 0) {
        lua_pushinteger(L, st.oamOrder);
    } else if (strcmp(k, "colors") == 0) {
        PushColorList(L, st.colors);
    } else if (strcmp(k, "look") == 0) {
        PushLook(L, st.look);
    } else if (strcmp(k, "underwater") == 0) {
        PushUnderwater(L, st.underwaterColors, st.underwaterLook);
    } else if (strcmp(k, "visible") == 0) {
        lua_pushboolean(L, st.visible);
    } else {
        return luaL_error(L, "sa3.Sprite has no field '%s'", k);
    }
    return 1;
}

/* Sets one field of a sprite's state from the value at `vi`; FALSE if `k` is no field. */
static bool32 SetSpriteField(lua_State *L, ModSpriteInstanceState *st, const char *k, int vi)
{
    if (strcmp(k, "x") == 0) {
        st->x = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "y") == 0) {
        st->y = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "world_space") == 0) {
        st->worldSpace = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "anim") == 0) {
        st->anim = (u16)CheckAnim(L, vi, "sprite.anim");
    } else if (strcmp(k, "variant") == 0) {
        lua_Integer v = luaL_checkinteger(L, vi);
        if (v < 0 || v >= ModSprite_VariantCount(st->anim)) {
            luaL_error(L, "sprite.variant: animation '%s' has variants 0..%d", SpriteStore_AnimName(st->anim),
                       ModSprite_VariantCount(st->anim) - 1);
        }
        st->variant = (u8)v;
    } else if (strcmp(k, "speed") == 0) {
        st->speed = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "flip_h") == 0) {
        st->flipH = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "flip_v") == 0) {
        st->flipV = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "rotation") == 0) {
        st->rotation = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "scale") == 0) {
        st->scaleX = st->scaleY = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "scale_x") == 0) {
        st->scaleX = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "scale_y") == 0) {
        st->scaleY = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "priority") == 0) {
        st->priority = (u8)(luaL_checkinteger(L, vi) & 3);
    } else if (strcmp(k, "order") == 0 || strcmp(k, "oam_order") == 0) {
        st->oamOrder = (u8)(luaL_checkinteger(L, vi) & 31);
    } else if (strcmp(k, "colors") == 0) {
        char name[COLOR_NAME_MAX];
        snprintf(name, sizeof(name), "%s.sprite_colors", ModLuaContent_CurModId()[0] ? ModLuaContent_CurModId() : "vanilla");
        st->colors = ModLuaContent_ToColors(L, vi, "sprite.colors", name);
    } else if (strcmp(k, "look") == 0) {
        st->look = ModLuaContent_ToLook(L, vi, "sprite.look");
    } else if (strcmp(k, "underwater") == 0) {
        ToUnderwater(L, vi, "sprite.underwater", &st->underwaterColors, &st->underwaterLook);
    } else if (strcmp(k, "visible") == 0) {
        st->visible = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else {
        return FALSE;
    }
    return TRUE;
}

static int SpriteInst_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a sprite field");
    LuaSpriteUd *ud = CheckSpriteUd(L, 1);
    const char *k = luaL_checkstring(L, 2);
    ModSpriteInstanceState st;
    char err[256];
    if (!ModSprite_GetInstanceState(ud->idx, ud->gen, &st)) {
        return luaL_error(L, "sprite instance has been destroyed");
    }
    if (!SetSpriteField(L, &st, k, 3)) {
        return luaL_error(L, "sa3.Sprite field '%s' is unknown or read-only", k);
    }
    if (!ModSprite_SetInstanceState(ud->idx, ud->gen, &st, err, sizeof(err))) {
        return luaL_error(L, "sa3.Sprite: %s", err);
    }
    return 0;
}

/* sa3.sprites.spawn{ anim = id, x, y, ... every field above } or spawn(id, x, y) */
static int Sprites_Spawn(lua_State *L)
{
    static const char *const kFields[] = { "x",       "y",     "world_space", "variant", "speed",  "flip_h",     "flip_v",
                                           "rotation", "scale", "scale_x",     "scale_y", "priority", "order",   "oam_order",
                                           "colors",  "look",  "underwater",  "visible" };
    ModLua_DenyInAudioScope(L, "sa3.sprites.spawn");
    int animId;
    bool32 hasOpts = lua_istable(L, 1);
    if (hasOpts) {
        lua_getfield(L, 1, "anim");
        animId = CheckAnim(L, -1, "sa3.sprites.spawn");
        lua_pop(L, 1);
    } else {
        animId = CheckAnim(L, 1, "sa3.sprites.spawn");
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
        for (size_t i = 0; i < ARRAY_COUNT(kFields); i++) {
            lua_getfield(L, 1, kFields[i]);
            if (!lua_isnil(L, -1)) {
                SetSpriteField(L, &st, kFields[i], lua_gettop(L));
            }
            lua_pop(L, 1);
        }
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

static int SpriteInst_Eq(lua_State *L)
{
    LuaSpriteUd *a = (LuaSpriteUd *)luaL_testudata(L, 1, MT_SPRITE_INST);
    LuaSpriteUd *b = (LuaSpriteUd *)luaL_testudata(L, 2, MT_SPRITE_INST);
    lua_pushboolean(L, (a != NULL && b != NULL && a->idx == b->idx && a->gen == b->gen) ? 1 : 0);
    return 1;
}

void ModLuaContent_InstallSprites(lua_State *L)
{
    if (luaL_newmetatable(L, MT_SPRITE_INST)) {
        static const luaL_Reg kInstMethods[] = {
            { "destroy", SpriteInst_Destroy },
            { "box", SpriteInst_Box },
            { "hitbox", SpriteInst_HitboxRemoved },
            { "reset", SpriteInst_Reset },
            { "__index", SpriteInst_Index },
            { "__newindex", SpriteInst_NewIndex },
            { "__eq", SpriteInst_Eq },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kInstMethods, 0);
    }
    lua_pop(L, 1);

    /* stack top: the plain `sa3` table */
    static const luaL_Reg kSprites[] = {
        { "spawn", Sprites_Spawn },
        { "info", Sprites_Info },
        { "find", Sprites_Find },
        { NULL, NULL },
    };
    luaL_newlib(L, kSprites);
    lua_setfield(L, -2, "sprites");

    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentAnimations);
    lua_setfield(L, -2, "animations");

    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentColors);
    lua_pushcfunction(L, Colors_GetL);
    lua_setfield(L, -2, "get");
    lua_pushcfunction(L, Colors_SetL);
    lua_setfield(L, -2, "set");
    lua_setfield(L, -2, "colors");

    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentLooks);
    lua_setfield(L, -2, "looks");
}
