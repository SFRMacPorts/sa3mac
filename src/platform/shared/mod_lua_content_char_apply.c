#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "mod_lua_content_internal.h"
#include "platform/shared/sprite_store.h"

/*
 * Character definition application (gContentCharacters), state recolouring,
 * per-move tuning overrides, limb attachment parsing, and reference collection.
 */

/* ---- colours and looks, once every folder has loaded ---- */

/* The lists a character's animations switch to with "colors" steps, other than `normal`, in the
 * animations whose own list is `normal` (another character's animations keep their owner's looks). */
static int CharStateLists(const ModCharDef *c, u16 normal, u16 *out, int max)
{
    int n = 0;
    for (int slot = 0; slot < (int)c->slotCount; slot++) {
        SpriteStoreAnim a;
        bool32 again = FALSE;
        if (!c->slots[slot].set || c->slots[slot].anim < 0 || !SpriteStore_GetAnim(c->slots[slot].anim, &a) || a.colors != normal) {
            continue;
        }
        for (int s = 0; s < slot && !again; s++) {
            again = c->slots[s].set && c->slots[s].anim == c->slots[slot].anim;
        }
        if (again) {
            continue;
        }
        for (int v = 0; v < a.variantCount; v++) {
            const s32 *w = (const s32 *)a.variants[v];
            for (int k = 0; w != NULL && k < 4096;) {
                s32 id = w[k];
                if (id == -2 && (u16)w[k + 1] != normal && (u16)w[k + 1] != COLORS_NONE) {
                    bool32 seen = FALSE;
                    for (int i = 0; i < n; i++) {
                        seen |= out[i] == (u16)w[k + 1];
                    }
                    if (!seen && n < max) {
                        out[n++] = (u16)w[k + 1];
                    }
                }
                if (id == -3 || id == -4 || id == -9) {
                    break;
                }
                k += SpriteStore_CmdWords(id);
            }
        }
    }
    return n;
}

/* Which of the character's states a list of its own is (by the game's names). */
static int StateKindOfList(const char *name)
{
    if (strstr(name, "super") != NULL) {
        return MOD_CHAR_LOOK_SUPER;
    }
    if (strstr(name, "tag_action") != NULL) {
        return MOD_CHAR_LOOK_TAG_FLASH;
    }
    return -1;
}

/* A state's derived look for poses that are not in the character's normal colours: the way the
 * state's list differs from the normal one, as a tint toward its mean change. */
static u16 DerivedStateLook(u16 list, u16 normal, const char *modId)
{
    const ColorList *l = Colors_Get(list), *n = Colors_Get(normal);
    int dr = 0, dg = 0, db = 0, count = 0;
    u16 look;
    if (l == NULL || n == NULL) {
        return LOOK_NONE;
    }
    for (int i = 1; i < l->count && i < n->count; i++) {
        u32 a = l->rgba[i], b = n->rgba[i];
        if ((a & 0xFFFFFF) != (b & 0xFFFFFF)) {
            dr += (int)(a & 0xFF);
            dg += (int)((a >> 8) & 0xFF);
            db += (int)((a >> 16) & 0xFF);
            count++;
        }
    }
    if (count == 0) {
        return LOOK_NONE;
    }
    look = Look_Create(modId);
    if (look != LOOK_NONE) {
        Look_AddOp(look, LOOK_OP_TINT, (u8)(128 * count / (l->count - 1 > 0 ? l->count - 1 : 1)),
                   RGBA(dr / count, dg / count, db / count, 255));
    }
    return look;
}

/* Is list the normal colours (colors.normal) of a character other than c? */
static bool32 OtherCharsNormal(const ModCharDef *c, u16 list)
{
    for (int r = 0; r < ModChar_GetCount(); r++) {
        const ModCharDef *o = ModChar_Get(r);
        if (o != NULL && o != c && o->colors.normal == list) {
            return TRUE;
        }
    }
    return FALSE;
}

/* The state lists one animation switches to ("colors" steps other than its own list). */
static int AnimStateLists(int anim, u16 own, u16 *out, int n, int max)
{
    SpriteStoreAnim a;
    if (!SpriteStore_GetAnim(anim, &a)) {
        return n;
    }
    for (int v = 0; v < a.variantCount; v++) {
        const s32 *w = (const s32 *)a.variants[v];
        for (int k = 0; w != NULL && k < 4096;) {
            s32 id = w[k];
            if (id == -2 && (u16)w[k + 1] != own && (u16)w[k + 1] != COLORS_NONE) {
                bool32 seen = FALSE;
                for (int i = 0; i < n; i++) {
                    seen |= out[i] == (u16)w[k + 1];
                }
                if (!seen && n < max) {
                    out[n++] = (u16)w[k + 1];
                }
            }
            if (id == -3 || id == -4 || id == -9) {
                break;
            }
            k += SpriteStore_CmdWords(id);
        }
    }
    return n;
}

/* A slot animation drawn in another character's normal colours is shown in this character's: a
 * recoloured copy (its state lists copied as "<id>.<state>", so their looks are this character's).
 * The same for every character; the game's five name only animations in their own colours. */
static void RecolorCharAnims(ModCharDef *c, const char *modId)
{
    s16 src[64], dst[64];
    int copies = 0;
    c->colors.gameNormal = c->colors.normal;
    for (int slot = 0; slot < (int)c->slotCount; slot++) {
        SpriteStoreAnim a;
        int found = -1;
        ModCharAnimRef *ref = &c->slots[slot];
        if (!ref->set || ref->anim < 0 || !SpriteStore_GetAnim(ref->anim, &a) || a.colors == c->colors.normal
            || a.colors == COLORS_NONE || c->colors.normal == COLORS_NONE || !OtherCharsNormal(c, a.colors)) {
            continue;
        }
        for (int i = 0; i < copies && found < 0; i++) {
            found = (src[i] == ref->anim) ? i : -1;
        }
        if (found < 0 && copies < (int)ARRAY_COUNT(src)) {
            u16 from[65], to[65], states[64];
            char name[SPRITE_NAME_MAX];
            int pairs = 0, stateCount = AnimStateLists(ref->anim, a.colors, states, 0, 64);
            from[pairs] = a.colors;
            to[pairs++] = c->colors.normal;
            for (int i = 0; i < stateCount; i++) {
                const ColorList *l = Colors_Get(states[i]);
                const char *suffix = strchr(l->name, '.') ? strchr(l->name, '.') + 1 : l->name;
                char listName[COLOR_NAME_MAX];
                snprintf(listName, sizeof(listName), "%s.%s", c->id, suffix);
                from[pairs] = states[i];
                to[pairs] = Colors_Find(listName);
                if (to[pairs] == COLORS_NONE) {
                    to[pairs] = Colors_Set(listName, l->rgba, l->c555, l->count, modId);
                }
                if (to[pairs] != COLORS_NONE) {
                    pairs++;
                }
            }
            snprintf(name, sizeof(name), "%s@%s", SpriteStore_AnimName(ref->anim), c->id);
            src[copies] = ref->anim;
            dst[copies] = (s16)SpriteStore_Clone(ref->anim, -1, name, from, to, pairs, modId);
            found = copies++;
            if (c->colors.gameNormal == c->colors.normal) {
                c->colors.gameNormal = a.colors;
            }
        }
        if (found >= 0 && dst[found] >= 0) {
            ref->anim = dst[found];
        }
    }
}

/* colors = { normal = list, underwater = list / { [zone] = list } / false }, looks = { each state:
 * a look, a table of effects, or false }. Every character's file names them; nothing is chosen by
 * whose character it is. Phase 1 (normal only, every character) runs before phase 2, so a
 * character can tell another's normal colours. */
void ModLuaContent_ApplyCharNormalColors(lua_State *L, int defIdx, ModCharDef *c)
{
    char name[COLOR_NAME_MAX];
    int cIdx = ModLuaContent_SubTable(L, defIdx, "colors");
    memset(&c->colors, 0, sizeof(c->colors));
    if (cIdx == 0) {
        return;
    }
    lua_getfield(L, cIdx, "normal");
    snprintf(name, sizeof(name), "%s.normal", c->id);
    c->colors.normal = ModLuaContent_ToColors(L, lua_gettop(L), "colors.normal", name);
    c->colors.gameNormal = c->colors.normal;
    lua_pop(L, 2);
}

void ModLuaContent_ApplyCharColors(lua_State *L, int defIdx, ModCharDef *c, const char *modId)
{
    char name[COLOR_NAME_MAX];
    u16 states[64];
    int stateCount, cIdx, lIdx;
    size_t lookCount = 0;
    const char *const *lookNames = ModLuaContent_LookNames(&lookCount);
    cIdx = ModLuaContent_SubTable(L, defIdx, "colors");
    if (cIdx == 0) {
        return;
    }
    lua_getfield(L, cIdx, "underwater");
    if (lua_istable(L, -1)) {
        int uIdx = lua_gettop(L);
        for (int z = 0; z < MOD_CHAR_WATER_ZONES; z++) {
            c->colors.underwater[z] = COLORS_NONE;
        }
        lua_pushnil(L);
        while (lua_next(L, uIdx) != 0) {
            int zone = (lua_type(L, -2) == LUA_TSTRING) ? Colors_WaterZoneByName(lua_tostring(L, -2)) : -1;
            if (zone < 0) {
                luaL_error(L, "colors.underwater: '%s' is not a zone with water (ocean_base, toy_kingdom, twinkle_snow, cyber_track, "
                              "cyber_track_act9)",
                           lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "?");
            }
            snprintf(name, sizeof(name), "%s.underwater.%s", c->id, lua_tostring(L, -2));
            c->colors.underwater[zone] = (lua_isboolean(L, -1) && !lua_toboolean(L, -1))
                                             ? COLORS_NONE
                                             : ModLuaContent_ToColors(L, lua_gettop(L), "colors.underwater", name);
            lua_pop(L, 1);
        }
    } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
        for (int z = 0; z < MOD_CHAR_WATER_ZONES; z++) {
            c->colors.underwater[z] = COLORS_NONE; /* false: the zone's water look */
        }
    } else {
        u16 all;
        snprintf(name, sizeof(name), "%s.underwater", c->id);
        all = ModLuaContent_ToColors(L, lua_gettop(L), "colors.underwater", name);
        for (int z = 0; z < MOD_CHAR_WATER_ZONES; z++) {
            c->colors.underwater[z] = all;
        }
    }
    /* Step 3F: optional colors.mp_bg */
    lua_getfield(L, cIdx, "mp_bg");
    if (lua_type(L, -1) == LUA_TSTRING) {
        snprintf(name, sizeof(name), "%s.mp_bg", c->id);
        c->colors.mpBg = ModLuaContent_ToColors(L, lua_gettop(L), "colors.mp_bg", name);
    } else {
        c->colors.mpBg = COLORS_NONE;
    }
    lua_pop(L, 1);
    lua_pop(L, 2); /* underwater, colors */

    lIdx = ModLuaContent_SubTable(L, defIdx, "looks");
    for (int k = 0; lIdx != 0 && k < (int)lookCount; k++) {
        char what[48];
        lua_getfield(L, lIdx, lookNames[k]);
        snprintf(what, sizeof(what), "looks.%s", lookNames[k]);
        c->colors.looks[k] = (lua_isnil(L, -1) || (lua_isboolean(L, -1) && !lua_toboolean(L, -1)))
                                 ? LOOK_NONE
                                 : ModLuaContent_ToLook(L, lua_gettop(L), what);
        lua_pop(L, 1);
    }
    if (lIdx != 0) {
        lua_pop(L, 1);
    }

    RecolorCharAnims(c, modId);
    /* the state lists of its animations take its looks for poses not drawn in its normal colours
     * (a state the file gives false: the look derived from the list) */
    stateCount = CharStateLists(c, c->colors.normal, states, (int)ARRAY_COUNT(states));
    for (int i = 0; i < stateCount; i++) {
        const ColorList *l = Colors_Get(states[i]);
        int kind = StateKindOfList(l->name);
        u16 look = (kind >= 0 && c->colors.looks[kind] != LOOK_NONE) ? c->colors.looks[kind]
                                                                     : DerivedStateLook(states[i], c->colors.normal, modId);
        Colors_SetState(states[i], c->colors.normal, look);
    }
}

static void ReadCharTuningRec(lua_State *L, int tblIdx, const char *prefix, ModCharDef *def, u32 *cap, int depth)
{
    if (depth > 8) {
        luaL_error(L, "tuning: nested too deeply (max depth 8)");
    }
    tblIdx = lua_absindex(L, tblIdx);
    lua_pushnil(L);
    while (lua_next(L, tblIdx) != 0) {
        char path[MOD_TUNABLE_KEY_LEN];
        int n;
        if (lua_type(L, -2) != LUA_TSTRING) {
            luaL_error(L, "tuning: keys must be names (strings)");
        }
        const char *k = lua_tostring(L, -2);
        n = (prefix[0] != '\0') ? snprintf(path, sizeof(path), "%s.%s", prefix, k) : snprintf(path, sizeof(path), "%s", k);
        if (n <= 0 || (size_t)n >= sizeof(path)) {
            luaL_error(L, "tuning.%s: key path is at most %d characters", k, MOD_TUNABLE_KEY_LEN - 1);
        }
        if (lua_istable(L, -1)) {
            ReadCharTuningRec(L, lua_gettop(L), path, def, cap, depth + 1);
        } else if (lua_type(L, -1) == LUA_TNUMBER || lua_type(L, -1) == LUA_TBOOLEAN) {
            if (def->tuningCount >= GROW_LIST_CEILING) {
                luaL_error(L, "tuning: at most %d entries", (int)GROW_LIST_CEILING);
            }
            if (def->tuningCount == *cap) {
                u32 newCap = *cap ? (*cap * 2) : 8;
                ModTunable *grown = (ModTunable *)realloc(def->tunings, sizeof(ModTunable) * (size_t)newCap);
                if (grown == NULL) {
                    luaL_error(L, "tuning: out of memory");
                }
                def->tunings = grown;
                *cap = newCap;
            }
            ModTunable *t = &def->tunings[def->tuningCount++];
            memset(t, 0, sizeof(*t));
            snprintf(t->key, sizeof(t->key), "%s", path);
            if (lua_type(L, -1) == LUA_TBOOLEAN) {
                t->type = MOD_TUNABLE_BOOL;
                t->boolVal = lua_toboolean(L, -1) ? TRUE : FALSE;
            } else if (lua_isinteger(L, -1)) {
                t->type = MOD_TUNABLE_INT;
                t->intVal = (s64)lua_tointeger(L, -1);
                t->floatVal = (double)t->intVal;
            } else {
                t->type = MOD_TUNABLE_FLOAT;
                t->floatVal = (double)lua_tonumber(L, -1);
            }
        } else {
            luaL_error(L, "tuning.%s: value must be a number, boolean, or table", path);
        }
        lua_pop(L, 1);
    }
}

static void ReadCharTuning(lua_State *L, int defIdx, ModCharDef *def)
{
    lua_getfield(L, defIdx, "tuning");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        luaL_error(L, "tuning: a table of per-move tunable overrides ({ knuckles = { glide = { speed = ... } } })");
    }
    u32 cap = 0;
    ReadCharTuningRec(L, lua_gettop(L), "", def, &cap, 0);
    lua_pop(L, 1);
}

/* ---- limbs (Step 3G: replaces hide_limbs) ---- */
static void ReadCharLimbs(lua_State *L, int defIdx, ModCharDef *def)
{
    static const char *const kLimbKeys[] = { "anim", "follow", "offset_x", "offset_y", "oam_order_offset", "show_on" };
    lua_getfield(L, defIdx, "limbs");
    if (!lua_istable(L, -1)) {
        luaL_error(L, "limbs: a list of limb definitions { { anim = ..., follow = ..., show_on = ... }, ... } (may be empty)");
    }
    int lIdx = lua_gettop(L);
    lua_Integer n = (lua_Integer)lua_rawlen(L, lIdx);
    if (n < 0 || n > (lua_Integer)GROW_LIST_CEILING) {
        luaL_error(L, "limbs: at most %d limbs", (int)GROW_LIST_CEILING);
    }
    if (n > 0) {
        def->limbs = (ModCharLimbDef *)calloc((size_t)n, sizeof(ModCharLimbDef));
        if (def->limbs == NULL) {
            luaL_error(L, "limbs: out of memory");
        }
        def->limbCount = (u32)n;
    }
    for (lua_Integer i = 1; i <= n; i++) {
        char where[96];
        snprintf(where, sizeof(where), "limbs[%d]", (int)i);
        lua_rawgeti(L, lIdx, i);
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s: a table { anim = ..., follow = ..., show_on = ... }", where);
        }
        int eIdx = lua_gettop(L);
        ModLuaContent_CheckKeys(L, eIdx, where, kLimbKeys, (int)ARRAY_COUNT(kLimbKeys),
                                "anim, follow, offset_x, offset_y, oam_order_offset, show_on");
        ModCharLimbDef *lb = &def->limbs[i - 1];
        lb->anim.anim = -1;
        lb->follow = MOD_LIMB_FOLLOW_FIXED;
        lb->showAlways = TRUE;

        lua_getfield(L, eIdx, "anim");
        {
            char aw[112];
            snprintf(aw, sizeof(aw), "%s.anim", where);
            ModLuaContent_CheckAnimRefShape(L, -1, aw, FALSE);
        }
        lua_pop(L, 1);

        lua_getfield(L, eIdx, "follow");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) != LUA_TSTRING) {
                luaL_error(L, "%s.follow: \"fixed\", \"velocity\", or \"ground_angle\"", where);
            }
            const char *f = lua_tostring(L, -1);
            if (strcmp(f, "fixed") == 0) {
                lb->follow = MOD_LIMB_FOLLOW_FIXED;
            } else if (strcmp(f, "velocity") == 0) {
                lb->follow = MOD_LIMB_FOLLOW_VELOCITY;
            } else if (strcmp(f, "ground_angle") == 0) {
                lb->follow = MOD_LIMB_FOLLOW_GROUND_ANGLE;
            } else {
                luaL_error(L, "%s.follow: '%s' is not a follow mode (\"fixed\", \"velocity\", \"ground_angle\")", where, f);
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, eIdx, "offset_x");
        if (!lua_isnil(L, -1)) {
            if (!lua_isinteger(L, -1)) luaL_error(L, "%s.offset_x: an integer", where);
            lb->offsetX = (s16)lua_tointeger(L, -1);
        }
        lua_pop(L, 1);

        lua_getfield(L, eIdx, "offset_y");
        if (!lua_isnil(L, -1)) {
            if (!lua_isinteger(L, -1)) luaL_error(L, "%s.offset_y: an integer", where);
            lb->offsetY = (s16)lua_tointeger(L, -1);
        }
        lua_pop(L, 1);

        lua_getfield(L, eIdx, "oam_order_offset");
        if (!lua_isnil(L, -1)) {
            if (!lua_isinteger(L, -1)) luaL_error(L, "%s.oam_order_offset: an integer", where);
            lb->oamOrderOffset = (s8)lua_tointeger(L, -1);
        }
        lua_pop(L, 1);

        lua_getfield(L, eIdx, "show_on");
        if (!lua_isnil(L, -1)) {
            if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "always") == 0) {
                lb->showAlways = TRUE;
            } else if (lua_istable(L, -1)) {
                int sIdx = lua_gettop(L);
                lua_Integer sn = (lua_Integer)lua_rawlen(L, sIdx);
                lb->showAlways = FALSE;
                if (sn > 0) {
                    lb->showOn = (ModCharLimbShowCond *)calloc((size_t)sn, sizeof(ModCharLimbShowCond));
                    if (lb->showOn == NULL) luaL_error(L, "%s.show_on: out of memory", where);
                    lb->showOnCount = (u32)sn;
                    for (lua_Integer k = 1; k <= sn; k++) {
                        char sw[128];
                        snprintf(sw, sizeof(sw), "%s.show_on[%d]", where, (int)k);
                        lua_rawgeti(L, sIdx, k);
                        if (!lua_istable(L, -1)) {
                            luaL_error(L, "%s: { slot = \"...\", state = N }", sw);
                        }
                        lua_getfield(L, -1, "slot");
                        if (lua_type(L, -1) != LUA_TSTRING) {
                            luaL_error(L, "%s.slot: a slot name", sw);
                        }
                        lb->showOn[k - 1].slot = (s32)ModLuaContent_CheckSlotName(L, lua_tostring(L, -1), sw);
                        lua_pop(L, 1);
                        lua_getfield(L, -1, "state");
                        lb->showOn[k - 1].state = lua_isinteger(L, -1) ? (s16)lua_tointeger(L, -1) : -1;
                        lua_pop(L, 2); /* state, cond table */
                    }
                }
            } else {
                luaL_error(L, "%s.show_on: \"always\" or a list of { slot = \"...\", state = N }", where);
            }
        }
        lua_pop(L, 1); /* show_on */
        lua_pop(L, 1); /* limb entry */
    }
    lua_pop(L, 1); /* limbs */
}

/* ---- the definition ---- */

static bool32 CharsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    int ownerMod = ModLua_CurrentMod(), slot = -1, number, rosterId, existing = ModChar_Find(id);
    int physIdx, abIdx, animIdx, effIdx, sndIdx, uiIdx, colIdx, lookIdx, intIdx, collIdx, top = lua_gettop(L);
    bool32 abilitiesComplete;
    const char *moves[48];
    int moveCount;
    ModLuaCharMissing m;
    static char sMissingBuf[CHAR_MISSING_MAX];
    ModCharDef *def = NULL; /* in a Lua userdata from ModChar_InitDefaultDef on: an error frees its lists */
    size_t charFieldCount = 0, charOptCount = 0, physCount = 0, abCount = 0, uiCount = 0, colCount = 0, lookCount = 0;
    const ModLuaCharField *charFields = ModLuaContent_CharFields(&charFieldCount);
    const char *const *charOpt = ModLuaContent_CharOptional(&charOptCount);
    const ModLuaCharPhysField *physFields = ModLuaContent_PhysFields(&physCount);
    const ModLuaCharAbilityField *abFields = ModLuaContent_AbilityFields(&abCount);
    const ModLuaCharField *uiFields = ModLuaContent_UiFields(&uiCount);
    const ModLuaCharField *colFields = ModLuaContent_ColorFields(&colCount);
    const char *const *lookNames = ModLuaContent_LookNames(&lookCount);
    const char *const *lookWhat = ModLuaContent_LookWhat(&lookCount);
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a character is a table of fields (start from a copy of data/lua/characters/sonic.lua)");
        return FALSE;
    }
    if (strlen(id) >= sizeof(((ModCharDef *)0)->id)) {
        snprintf(err, errSize, "a character's id is at most %d characters", (int)sizeof(((ModCharDef *)0)->id) - 1);
        return FALSE;
    }
    if (strcmp(id, MOD_CHAR_ANYONE) == 0) {
        snprintf(err, errSize, "'%s' is the word interactions use for every other character; a character takes another id", id);
        return FALSE;
    }
    if (ModLuaContent_HasField(L, defIdx, "template")) {
        snprintf(err, errSize,
                 "template: a character does not copy another; its file names every field. Start from a copy of a vanilla file: copy "
                 "data/lua/characters/sonic.lua into your folder's characters/, or take sa3.characters.get(\"sonic\"), change what you "
                 "want, and add that");
        return FALSE;
    }
    /* the fields of the format */
    lua_pushnil(L);
    while (lua_next(L, defIdx) != 0) {
        const char *key = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : NULL;
        bool32 known = FALSE;
        for (size_t i = 0; key != NULL && i < charFieldCount && !known; i++) {
            known = strcmp(key, charFields[i].name) == 0;
        }
        for (size_t i = 0; key != NULL && i < charOptCount && !known; i++) {
            known = strcmp(key, charOpt[i]) == 0;
        }
        for (int h = 0; key != NULL && h < MOD_CHAR_HOOK_COUNT && !known; h++) {
            known = strcmp(key, ModLuaContent_CharHookName(h)) == 0;
        }
        if (!known) {
            snprintf(err, errSize,
                     "'%s' is not a field of a character (its fields: name, unlocked, select_order, limbs, physics, animations, "
                     "effects, sounds, abilities, ui, colors, looks, interactions, collision, boxes_follow_collision; optional: number, "
                     "tuning, companion, special_stage and the hooks on_init, on_update, on_hurt, on_death, on_ring_gain, on_ring_loss, "
                     "on_stage_clear)",
                     key ? key : "?");
            lua_settop(L, top);
            return FALSE;
        }
        lua_pop(L, 1);
    }

    /* `number`: the engine's character slot, only the game's five (optional) */
    lua_getfield(L, defIdx, "number");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            lua_settop(L, top);
            snprintf(err, errSize, "number: the engine's character slot, 0..4 (only the game's five have one)");
            return FALSE;
        }
        slot = (int)lua_tointeger(L, -1);
        if (mode != CONTENT_ADD && slot != existing) {
            lua_settop(L, top);
            snprintf(err, errSize, "number: a character's engine slot cannot change");
            return FALSE;
        }
    }
    lua_pop(L, 1);
    number = (mode == CONTENT_ADD) ? slot : ((existing >= 0 && existing < PLAYABLE_COUNT) ? existing : -1);

    /* every field is there: one message lists every one that is not */
    memset(&m, 0, sizeof(m));
    m.L = L;
    m.buf = sMissingBuf;
    m.buf[0] = '\0';
    if (ModLuaContent_PushSonicDef(L)) {
        m.sonic = lua_gettop(L);
    }
    for (size_t i = 0; i < charFieldCount; i++) {
        if (!ModLuaContent_HasField(L, defIdx, charFields[i].name)) {
            ModLuaContent_Miss(&m, NULL, charFields[i].name, charFields[i].what);
        }
    }
    physIdx = ModLuaContent_SubTable(L, defIdx, "physics");
    abIdx = ModLuaContent_SubTable(L, defIdx, "abilities");
    animIdx = ModLuaContent_SubTable(L, defIdx, "animations");
    effIdx = ModLuaContent_SubTable(L, defIdx, "effects");
    sndIdx = ModLuaContent_SubTable(L, defIdx, "sounds");
    uiIdx = ModLuaContent_SubTable(L, defIdx, "ui");
    colIdx = ModLuaContent_SubTable(L, defIdx, "colors");
    lookIdx = ModLuaContent_SubTable(L, defIdx, "looks");
    intIdx = ModLuaContent_SubTable(L, defIdx, "interactions");
    collIdx = ModLuaContent_SubTable(L, defIdx, "collision");
    {
        static const char *const kTables[] = { "physics", "abilities", "animations", "effects", "sounds", "ui", "colors", "looks",
                                               "interactions", "collision" };
        for (size_t i = 0; i < ARRAY_COUNT(kTables); i++) {
            lua_getfield(L, defIdx, kTables[i]);
            if (!lua_isnil(L, -1) && !lua_istable(L, -1)) {
                snprintf(err, errSize, "%s: a table", kTables[i]);
                lua_settop(L, top);
                return FALSE;
            }
            lua_pop(L, 1);
        }
    }
    for (size_t i = 0; physIdx && i < physCount; i++) {
        if (!ModLuaContent_HasField(L, physIdx, physFields[i].name)) {
            ModLuaContent_Miss(&m, "physics", physFields[i].name, physFields[i].what);
        }
    }
    abilitiesComplete = abIdx != 0;
    for (size_t i = 0; abIdx && i < abCount; i++) {
        if (!ModLuaContent_HasField(L, abIdx, abFields[i].name)) {
            ModLuaContent_Miss(&m, "abilities", abFields[i].name, abFields[i].what);
            abilitiesComplete = FALSE;
        }
    }
    for (size_t i = 0; uiIdx && i < uiCount; i++) {
        if (!ModLuaContent_HasField(L, uiIdx, uiFields[i].name)) {
            ModLuaContent_Miss(&m, "ui", uiFields[i].name, uiFields[i].what);
        }
    }
    for (size_t i = 0; colIdx && i < colCount; i++) {
        if (!ModLuaContent_HasField(L, colIdx, colFields[i].name)) {
            ModLuaContent_Miss(&m, "colors", colFields[i].name, colFields[i].what);
        }
    }
    for (int k = 0; lookIdx && k < (int)lookCount; k++) {
        if (k == MOD_CHAR_LOOK_HIT_FLASH) {
            continue; /* optional in older fixtures; vanilla files set hit_flash = false */
        }
        if (!ModLuaContent_HasField(L, lookIdx, lookNames[k])) {
            ModLuaContent_Miss(&m, "looks", lookNames[k], lookWhat[k]);
        }
    }
    if (intIdx && !ModLuaContent_HasField(L, intIdx, MOD_CHAR_ANYONE)) {
        ModLuaContent_Miss(&m, "interactions", MOD_CHAR_ANYONE,
                           "what it does with every character its file does not name, a table (may be empty)");
    }

    /* the abilities say which moves it has, and so which slots, sound events and effects it fills */
    def = ModLuaContent_NewOwnedDef(L);
    snprintf(def->id, sizeof(((ModCharDef *)0)->id), "%s", id);
    if (abilitiesComplete) {
        ModLuaContent_ReadAbilities(L, abIdx, &def->abilities);
    }
    moveCount = ModLuaContent_BoundMoves(&def->abilities, moves, (int)ARRAY_COUNT(moves));
    if (animIdx) {
        /* every key is a slot (a misspelt one is refused, by name) */
        lua_pushnil(L);
        while (lua_next(L, animIdx) != 0) {
            char where[96];
            if (lua_type(L, -2) != LUA_TSTRING) {
                luaL_error(L, "animations: its keys are slots' names (idle = \"sonic.idle\")");
            }
            snprintf(where, sizeof(where), "animations.%s", lua_tostring(L, -2));
            ModLuaContent_CheckSlotName(L, lua_tostring(L, -2), where);
            ModLuaContent_CheckAnimRefShape(L, -1, where, FALSE);
            lua_pop(L, 1);
        }
    }
    if (abilitiesComplete) {
        ModLuaSlotCheck sc = { L, animIdx, &m };
        ModChar_ForEachRequiredSlot(def, number, ModLuaContent_MissingSlot, &sc);
    }
    if (collIdx) {
        /* every key is a shape name (a misspelt one is refused, by name); every shape it needs is there:
         * standing and curled, and each shape a move it binds asks for */
        ModLuaShapeCheck shc = { L, collIdx, &m };
        ModLuaContent_CheckShapeKeys(L, collIdx, id);
        ModChar_ForEachRequiredShape(def, ModLuaContent_MissingShape, &shc);
    }
    if (effIdx) {
        lua_pushnil(L);
        while (lua_next(L, effIdx) != 0) {
            char where[96];
            if (lua_type(L, -2) != LUA_TSTRING || ModChar_FindEffect(lua_tostring(L, -2)) < 0) {
                luaL_error(L, "effects: there is no effect slot '%s' (the engine's: tag, trick_neutral, hammer_jump; a move adds its own "
                              "with `effects`)",
                           lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "?");
            }
            snprintf(where, sizeof(where), "effects.%s", lua_tostring(L, -2));
            ModLuaContent_CheckAnimRefShape(L, -1, where, TRUE);
            lua_pop(L, 1);
        }
        for (int e = 0; e < ModChar_EffectCount(); e++) {
            const char *by;
            char what[200];
            if (ModLuaContent_EffectRequired(e, moves, moveCount, &by) && !ModLuaContent_HasField(L, effIdx, ModChar_EffectName(e))) {
                snprintf(what, sizeof(what), "the effect '%s'%s%s: an animation, { id, variant }, or false", ModChar_EffectName(e),
                         by ? ", which needs " : "", by ? by : "");
                ModLuaContent_Miss(&m, "effects", ModChar_EffectName(e), what);
            }
        }
    }
    if (sndIdx) {
        for (int ev = 0; ev < ModAudio_PlayerEventCount(); ev++) {
            const char *by;
            char what[200];
            if (ModLuaContent_SoundEventRequired(ev, moves, moveCount, &by)
                && !ModLuaContent_HasField(L, sndIdx, ModAudio_PlayerEventName(ev))) {
                if (ev == MOD_SND_ANIM_STEP) {
                    snprintf(what, sizeof(what), "the cues its animations' steps play instead of theirs, { [cue] = cue or false } (may be empty)");
                } else {
                    snprintf(what, sizeof(what), "the cue of the sound event '%s'%s%s, or false for silence", ModAudio_PlayerEventName(ev),
                             by ? ", which needs " : "", by ? by : "");
                }
                ModLuaContent_Miss(&m, "sounds", ModAudio_PlayerEventName(ev), what);
            }
        }
    }
    if (m.count > 0) {
        snprintf(err, errSize, "%s %d field%s (a character's file names every field; start from a copy of "
                 "data/lua/characters/sonic.lua, or of sa3.characters.get(\"sonic\")): %s",
                 mode == CONTENT_REPLACE   ? "replace takes a whole character (overwrite changes single fields); it is missing"
                 : mode == CONTENT_OVERWRITE ? "after this overwrite the character is missing"
                                             : "it is missing",
                 m.count, m.count == 1 ? "" : "s", m.buf);
        if (m.shown < m.count) {
            size_t len = strlen(err);
            snprintf(err + len, errSize - len, " (%d not shown)", m.count - m.shown);
        }
        lua_settop(L, top);
        return FALSE;
    }

    /* every field, read */
    lua_getfield(L, defIdx, "name");
    ModLuaContent_ReadLangTextField(L, -1, "name", def->name, sizeof(def->name), &def->nameByLang, &def->nameByLangCount, FALSE, 128);
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "name_by_lang");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            luaL_error(L, "name_by_lang: a locale table { [lang] = string }");
        }
        int nlIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, nlIdx) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING || lua_rawlen(L, -2) == 0 || lua_rawlen(L, -2) >= MOD_LANG_CODE_LEN) {
                luaL_error(L, "name_by_lang: locale keys must be language codes (1 to %d characters)", MOD_LANG_CODE_LEN - 1);
            }
            const char *lang = lua_tostring(L, -2);
            if (lua_type(L, -1) != LUA_TSTRING || lua_rawlen(L, -1) == 0 || lua_rawlen(L, -1) >= 128) {
                luaL_error(L, "name_by_lang.%s: a string of 1 to 127 characters", lang);
            }
            if (!ModChar_SetLangText(&def->nameByLang, &def->nameByLangCount, lang, lua_tostring(L, -1))) {
                luaL_error(L, "name_by_lang: out of memory");
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "unlocked");
    if (!lua_isboolean(L, -1)) {
        luaL_error(L, "unlocked: true or false");
    }
    def->unlocked = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    ReadCharLimbs(L, defIdx, def);
    lua_getfield(L, defIdx, "select_order");
    if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0 || lua_tointeger(L, -1) > 0x7FFF) {
        luaL_error(L, "select_order: a whole number 0..32767");
    }
    def->selectOrder = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);
    ModLuaContent_ReadPhysics(L, physIdx, &def->physics);
    ModLuaContent_ReadShapes(L, collIdx, id, ownerMod, def);
    lua_getfield(L, defIdx, "boxes_follow_collision");
    if (!lua_isboolean(L, -1)) {
        luaL_error(L, "boxes_follow_collision: true or false");
    }
    def->boxesFollowCollision = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    {
        static const char *const kAllUiNames[] = {
            "life_icon", "intro_name", "itembox_icon", "omochao",
            "select_portrait", "select_name_tag", "select_name_tag_by_lang", "select_wheel_icon", "select_locked", "select_colors",
            "results_name", "opening_name", "time_record_icon", "bonus_icon", "mp_indicator", "credits",
        };
        ModLuaContent_CheckKeys(L, uiIdx, "ui", kAllUiNames, (int)ARRAY_COUNT(kAllUiNames),
                                "life_icon, intro_name, itembox_icon, omochao, select_portrait, select_name_tag, "
                                "select_name_tag_by_lang, select_wheel_icon, select_locked, select_colors, results_name, "
                                "opening_name, time_record_icon, bonus_icon, mp_indicator, credits");
        lua_getfield(L, uiIdx, "select_name_tag");
        if (!lua_isnil(L, -1)) {
            if (ModLuaContent_IsLocaleAnimMap(L, -1)) {
                ModLuaContent_CheckLocaleAnimMapShape(L, -1, "ui.select_name_tag", TRUE);
            } else {
                ModLuaContent_CheckOptAnimRefOrNamedShape(L, -1, "ui.select_name_tag", TRUE);
            }
        }
        lua_pop(L, 1);
        lua_getfield(L, uiIdx, "select_name_tag_by_lang");
        if (!lua_isnil(L, -1)) {
            ModLuaContent_CheckLocaleAnimMapShape(L, -1, "ui.select_name_tag_by_lang", TRUE);
        }
        lua_pop(L, 1);
        for (int u = 0; u < (int)uiCount; u++) {
            char where[64];
            lua_getfield(L, uiIdx, uiFields[u].name);
            snprintf(where, sizeof(where), "ui.%s", uiFields[u].name);
            if (u == 1 && lua_istable(L, -1)) {
                /* intro_name may be { anim = ..., variant = ..., width_left = ..., width_right = ... } or { id, variant } */
                lua_getfield(L, -1, "anim");
                bool32 hasNamed = !lua_isnil(L, -1);
                lua_pop(L, 1);
                if (!hasNamed) {
                    ModLuaContent_CheckAnimRefShape(L, -1, where, TRUE);
                }
            } else {
                ModLuaContent_CheckAnimRefShape(L, -1, where, TRUE);
            }
            lua_pop(L, 1);
        }
    }
    {
        static const char *const kColorNames[] = { "normal", "underwater", "mp_bg" };
        ModLuaContent_CheckKeys(L, colIdx, "colors", kColorNames, (int)ARRAY_COUNT(kColorNames), "normal, underwater, mp_bg");
        ModLuaContent_CheckKeys(L, lookIdx, "looks", lookNames, (int)lookCount,
                                "normal, underwater, tag_flash, afterimage, super, hit_flash");
        lua_getfield(L, colIdx, "normal");
        if (lua_type(L, -1) != LUA_TSTRING) {
            luaL_error(L, "colors.normal: a colour list's id (\"sonic.normal\")");
        }
        lua_pop(L, 1);
        lua_getfield(L, colIdx, "underwater");
        if (lua_type(L, -1) != LUA_TSTRING && !lua_istable(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
            luaL_error(L, "colors.underwater: a colour list's id, { [zone] = id } for the zones with water, or false");
        }
        lua_pop(L, 1);
        for (int k = 0; k < (int)lookCount; k++) {
            lua_getfield(L, lookIdx, lookNames[k]);
            if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TSTRING && !lua_istable(L, -1)
                && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
                luaL_error(L, "looks.%s: a look's id, a table of effects, or false for none", lookNames[k]);
            }
            lua_pop(L, 1);
        }
    }
    ModLuaAudio_ReadSoundTable(L, sndIdx, "sounds", &def->sounds, NULL, NULL);
    ReadCharTuning(L, defIdx, def);
    lua_getfield(L, defIdx, "companion");
    def->companion[0] = '\0';
    if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        if (lua_type(L, -1) != LUA_TSTRING || lua_rawlen(L, -1) == 0 || lua_rawlen(L, -1) >= sizeof(def->companion)) {
            luaL_error(L, "companion: a companion id string (1 to %d characters), or false", (int)sizeof(def->companion) - 1);
        }
        snprintf(def->companion, sizeof(def->companion), "%s", lua_tostring(L, -1));
    }
    lua_pop(L, 1);
    ModLuaContent_ReadHooks(L, defIdx, def);
    /* the interactions are read before anything changes */
    ModLuaContent_ReadInteractions(L, intIdx, def->id, FALSE);

    if (mode == CONTENT_ADD) {
        rosterId = ModChar_Register(def, slot, ownerMod, err, errSize);
    } else {
        rosterId = ModChar_Replace(existing, def, ownerMod, err, errSize);
    }
    if (rosterId < 0) {
        lua_settop(L, top);
        return FALSE;
    }
    ModLuaContent_ApplyCharHooks(L, defIdx, rosterId);
    ModLuaContent_ReadInteractions(L, intIdx, id, TRUE); /* def was emptied: the roster took its lists */
    lua_settop(L, top);
    return TRUE;
}

static void CharsDisable(const char *id) { ModChar_Disable(ModChar_Find(id)); }

/* Each reference to other content: every animation it names, its colour lists and looks, and its
 * moves. A missing or disabled one is an error in the console, naming both (Content_CheckReferences). */
static void RefAnim(lua_State *L, int idx, const char *where, ContentRefFn fn, void *ud)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) == LUA_TSTRING) {
        fn(ud, "animations", lua_tostring(L, idx), where);
    } else if (lua_istable(L, idx)) {
        if (lua_rawlen(L, idx) > 0) {
            lua_rawgeti(L, idx, 1);
            if (lua_type(L, -1) == LUA_TSTRING) {
                fn(ud, "animations", lua_tostring(L, -1), where);
            }
            lua_pop(L, 1);
        } else {
            lua_getfield(L, idx, "anim");
            if (lua_type(L, -1) == LUA_TSTRING) {
                fn(ud, "animations", lua_tostring(L, -1), where);
                lua_pop(L, 1);
                return;
            }
            lua_pop(L, 1);
        }
    }
}

static void RefAnimOrLocaleMap(lua_State *L, int idx, const char *where, ContentRefFn fn, void *ud)
{
    idx = lua_absindex(L, idx);
    if (ModLuaContent_IsLocaleAnimMap(L, idx)) {
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                char kw[224];
                snprintf(kw, sizeof(kw), "%s.%s", where, lua_tostring(L, -2));
                RefAnim(L, -1, kw, fn, ud);
            }
            lua_pop(L, 1);
        }
    } else {
        RefAnim(L, idx, where, fn, ud);
    }
}

static void RefTableAnims(lua_State *L, int defIdx, const char *field, ContentRefFn fn, void *ud)
{
    lua_getfield(L, defIdx, field);
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, t) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                char where[112];
                const char *key = lua_tostring(L, -2);
                snprintf(where, sizeof(where), "%s.%s", field, key);
                if (strcmp(field, "ui") == 0
                    && (strcmp(key, "select_name_tag") == 0 || strcmp(key, "select_name_tag_by_lang") == 0)) {
                    RefAnimOrLocaleMap(L, -1, where, fn, ud);
                } else {
                    RefAnim(L, -1, where, fn, ud);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

static void RefRoleTable(lua_State *L, int rIdx, const char *prefix, ContentRefFn fn, void *ud)
{
    char where[160];
    rIdx = lua_absindex(L, rIdx);

    /* animations */
    lua_getfield(L, rIdx, "animations");
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, t) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                snprintf(where, sizeof(where), "%s.animations.%s", prefix, lua_tostring(L, -2));
                RefAnim(L, -1, where, fn, ud);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* moves */
    lua_getfield(L, rIdx, "moves");
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, t) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TSTRING && lua_tostring(L, -1)[0] != '\0') {
                snprintf(where, sizeof(where), "%s.moves.%s", prefix, lua_tostring(L, -2));
                fn(ud, "moves", lua_tostring(L, -1), where);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* tag_action */
    lua_getfield(L, rIdx, "tag_action");
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L);
        static const char *const kTagKeys[2] = { "ground", "air" };
        for (int a = 0; a < 2; a++) {
            lua_getfield(L, t, kTagKeys[a]);
            if (lua_type(L, -1) == LUA_TSTRING && lua_tostring(L, -1)[0] != '\0') {
                snprintf(where, sizeof(where), "%s.tag_action.%s", prefix, kTagKeys[a]);
                fn(ud, "moves", lua_tostring(L, -1), where);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* partner_ai */
    lua_getfield(L, rIdx, "partner_ai");
    if (lua_type(L, -1) == LUA_TSTRING && lua_tostring(L, -1)[0] != '\0') {
        snprintf(where, sizeof(where), "%s.partner_ai", prefix);
        fn(ud, "partner_ai", lua_tostring(L, -1), where);
    }
    lua_pop(L, 1);

    /* team_banner */
    lua_getfield(L, rIdx, "team_banner");
    if (!lua_isnil(L, -1)) {
        snprintf(where, sizeof(where), "%s.team_banner", prefix);
        RefAnimOrLocaleMap(L, -1, where, fn, ud);
    }
    lua_pop(L, 1);
}

static void CharsRefs(lua_State *L, const char *id, int defIdx, ContentRefFn fn, void *ud)
{
    size_t lookCount = 0, abCount = 0;
    const char *const *lookNames = ModLuaContent_LookNames(&lookCount);
    const ModLuaCharAbilityField *abFields = ModLuaContent_AbilityFields(&abCount);
    (void)id;
    if (defIdx == 0) {
        return;
    }
    RefTableAnims(L, defIdx, "animations", fn, ud);
    RefTableAnims(L, defIdx, "effects", fn, ud);
    RefTableAnims(L, defIdx, "ui", fn, ud);
    lua_getfield(L, defIdx, "companion");
    if (lua_type(L, -1) == LUA_TSTRING && lua_tostring(L, -1)[0] != '\0') {
        fn(ud, "companions", lua_tostring(L, -1), "companion");
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "colors");
    if (lua_istable(L, -1)) {
        int c = lua_gettop(L);
        ModLuaContent_RefString(L, c, "normal", "colors", NULL, "colors.normal", fn, ud);
        lua_getfield(L, c, "underwater");
        if (lua_type(L, -1) == LUA_TSTRING) {
            fn(ud, "colors", lua_tostring(L, -1), "colors.underwater");
        } else if (lua_istable(L, -1)) {
            int u = lua_gettop(L);
            lua_pushnil(L);
            while (lua_next(L, u) != 0) {
                if (lua_type(L, -1) == LUA_TSTRING && lua_type(L, -2) == LUA_TSTRING) {
                    char where[96];
                    snprintf(where, sizeof(where), "colors.underwater.%s", lua_tostring(L, -2));
                    fn(ud, "colors", lua_tostring(L, -1), where);
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "looks");
    if (lua_istable(L, -1)) {
        for (int k = 0; k < (int)lookCount; k++) {
            char where[48];
            snprintf(where, sizeof(where), "looks.%s", lookNames[k]);
            ModLuaContent_RefString(L, lua_gettop(L), lookNames[k], "looks", NULL, where, fn, ud);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, defIdx, "abilities");
    if (lua_istable(L, -1)) {
        int a = lua_gettop(L);
        for (size_t i = 0; i < abCount; i++) {
            char where[96];
            snprintf(where, sizeof(where), "abilities.%s", abFields[i].name);
            if (abFields[i].kind == AB_MOVE) {
                lua_getfield(L, a, abFields[i].name);
                if (lua_type(L, -1) == LUA_TSTRING && lua_tostring(L, -1)[0] != '\0') {
                    fn(ud, "moves", lua_tostring(L, -1), where);
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 1);
    /* Step 3D: validate pair animations, moves, tag_action, and partner_ai for `anyone` and active partners.
     * Unknown or disabled partner IDs in `interactions` are ignored without error per Step 3D contract. */
    lua_getfield(L, defIdx, "interactions");
    if (lua_istable(L, -1)) {
        int iIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, iIdx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                const char *other = lua_tostring(L, -2);
                bool32 active = (strcmp(other, MOD_CHAR_ANYONE) == 0);
                if (!active) {
                    int otherId = ModChar_Find(other);
                    active = (otherId >= 0 && !ModChar_IsDisabled(otherId));
                }
                if (active) {
                    char prefix[128], sub[144];
                    int eIdx = lua_gettop(L);
                    snprintf(prefix, sizeof(prefix), "interactions.%s", other);
                    RefRoleTable(L, eIdx, prefix, fn, ud);
                    lua_getfield(L, eIdx, "as_leader");
                    if (lua_istable(L, -1)) {
                        snprintf(sub, sizeof(sub), "%s.as_leader", prefix);
                        RefRoleTable(L, lua_gettop(L), sub, fn, ud);
                    }
                    lua_pop(L, 1);
                    lua_getfield(L, eIdx, "as_partner");
                    if (lua_istable(L, -1)) {
                        snprintf(sub, sizeof(sub), "%s.as_partner", prefix);
                        RefRoleTable(L, lua_gettop(L), sub, fn, ud);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

const ContentKind gContentCharacters = { "characters", "character", CharsApply, CharsDisable, NULL, CharsRefs, FALSE, FALSE, NULL };
