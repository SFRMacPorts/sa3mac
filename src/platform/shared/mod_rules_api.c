#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_rules_api.h"

#include "lauxlib.h"

#define RULE_ID_MAX    64
#define NOTIF_TEXT_MAX 256
#define LANG_CODE_MAX  16
#define LANG_MAX_HOPS  8

typedef struct {
    char id[RULE_ID_MAX];
    int defRef;
    int ownerMod;
    bool8 used;
    bool8 disabled;
    bool8 modModified;
} GenericEntry;

typedef struct {
    const char *name;
    const char *what;
    GrowList entries; /* GenericEntry */
    NameIndex index;
    bool8 ready;
} GenericReg;

enum {
    GREG_RULES = 0,
    GREG_ITEMS,
    GREG_COLLECTIBLES,
    GREG_SPECIAL_STAGE,
    GREG_NOTIFICATIONS,
    GREG_STRINGS,
    GREG_LANGUAGES,
    GREG_COUNT
};

static GenericReg sRegs[GREG_COUNT] = {
    { "rules", "rule set", { 0 }, { 0 }, FALSE },
    { "items", "item kind", { 0 }, { 0 }, FALSE },
    { "collectibles", "collectible kind", { 0 }, { 0 }, FALSE },
    { "special_stage", "special stage", { 0 }, { 0 }, FALSE },
    { "notifications", "notification", { 0 }, { 0 }, FALSE },
    { "strings", "string table", { 0 }, { 0 }, FALSE },
    { "languages", "language", { 0 }, { 0 }, FALSE },
};

typedef struct {
    const char *code;
    const char *name;
    u8 slot;
} VanillaLangSeed;

static const VanillaLangSeed kVanillaLanguages[6] = {
    { "jp", "日本語", 0 },
    { "en", "ENGLISH", 1 },
    { "de", "DEUTSCH", 2 },
    { "fr", "FRANÇAIS", 3 },
    { "es", "ESPAÑOL", 4 },
    { "it", "ITALIANO", 5 },
};

static char sActiveNotif[NOTIF_TEXT_MAX];
static int sActiveNotifFrames = 0;
static char sCurrentLang[LANG_CODE_MAX] = "en";
static char sFallbackBuf[LANG_CODE_MAX] = "en";

#define GENTRY(r, i) GROW_LIST_AT(&(r)->entries, GenericEntry, (i))

static const char *GenericNameOf(void *ud, u32 i)
{
    GenericReg *r = (GenericReg *)ud;
    return (i < r->entries.count) ? GENTRY(r, i)->id : "";
}

static void FreezeAllGeneric(void)
{
    for (int k = 0; k < GREG_COUNT; k++) {
        if (sRegs[k].ready) {
            GrowList_Freeze(&sRegs[k].entries);
        }
    }
}

static void UnfreezeAllGeneric(void)
{
    for (int k = 0; k < GREG_COUNT; k++) {
        if (sRegs[k].ready) {
            sRegs[k].entries.frozen = FALSE;
        }
    }
}

static bool8 sFreezeRegistered = FALSE;

static void EnsureReg(int kind)
{
    GenericReg *r = &sRegs[kind];
    if (!sFreezeRegistered) {
        sFreezeRegistered = TRUE;
        ModLimits_RegisterFreeze(FreezeAllGeneric, UnfreezeAllGeneric);
    }
    if (!r->ready) {
        r->ready = TRUE;
        GrowList_Init(&r->entries, sizeof(GenericEntry), GROW_LIST_CEILING, r->name);
        NameIndex_Init(&r->index);
    }
}

static int FindGeneric(GenericReg *r, const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    idx = (int)NameIndex_Get(&r->index, id, GenericNameOf, r);
    return (idx >= 0 && (u32)idx < r->entries.count && GENTRY(r, idx)->used) ? idx : -1;
}

static int FindEnabledLanguageIdx(const char *code)
{
    if (code == NULL || code[0] == '\0') {
        return -1;
    }
    EnsureReg(GREG_LANGUAGES);
    int idx = FindGeneric(&sRegs[GREG_LANGUAGES], code);
    if (idx < 0 || GENTRY(&sRegs[GREG_LANGUAGES], idx)->disabled) {
        return -1;
    }
    return idx;
}

static void DeepCopyLua(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx) || depth > 16) {
        lua_pushvalue(L, idx);
        return;
    }
    luaL_checkstack(L, 6, "DeepCopyLua");
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pushvalue(L, -2);
        DeepCopyLua(L, -2, depth + 1);
        lua_settable(L, -5);
        lua_pop(L, 1);
    }
}

static void DeepMergeLua(lua_State *L, int dstIdx, int srcIdx, int depth)
{
    dstIdx = lua_absindex(L, dstIdx);
    srcIdx = lua_absindex(L, srcIdx);
    if (!lua_istable(L, dstIdx) || !lua_istable(L, srcIdx) || depth > 16) {
        return;
    }
    luaL_checkstack(L, 6, "DeepMergeLua");
    lua_pushnil(L);
    while (lua_next(L, srcIdx) != 0) {
        int valIdx = lua_gettop(L);
        if (Content_IsNone(L, valIdx)) {
            lua_pushvalue(L, -2);
            lua_pushnil(L);
            lua_settable(L, dstIdx);
        } else if (lua_istable(L, valIdx) && lua_rawlen(L, valIdx) == 0) {
            lua_pushvalue(L, -2);
            lua_gettable(L, dstIdx);
            if (lua_istable(L, -1)) {
                DeepMergeLua(L, lua_gettop(L), valIdx, depth + 1);
                lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
                lua_pushvalue(L, -2);
                DeepCopyLua(L, valIdx, depth + 1);
                lua_settable(L, dstIdx);
            }
        } else {
            lua_pushvalue(L, -2);
            DeepCopyLua(L, valIdx, depth + 1);
            lua_settable(L, dstIdx);
        }
        lua_pop(L, 1);
    }
}

/* ============================== Rule 13 Verbs ============================== */

static GenericReg *UpvalueReg(lua_State *L)
{
    int kind = (int)lua_tointeger(L, lua_upvalueindex(1));
    EnsureReg(kind);
    return &sRegs[kind];
}

static int GVerb_Add(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    if (strlen(id) >= RULE_ID_MAX) {
        return luaL_error(L, "sa3.%s.add: id is at most %d characters", r->name, RULE_ID_MAX - 1);
    }
    if (r == &sRegs[GREG_LANGUAGES] && strlen(id) >= LANG_CODE_MAX) {
        return luaL_error(L, "sa3.languages.add: language code is at most %d characters", LANG_CODE_MAX - 1);
    }
    if (FindGeneric(r, id) >= 0) {
        return luaL_error(L, "sa3.%s.add: '%s' already exists (use replace or overwrite)", r->name, id);
    }
    char why[160];
    GenericEntry *e = (GenericEntry *)GrowList_Add(&r->entries, why, sizeof(why));
    if (e == NULL) {
        return luaL_error(L, "sa3.%s.add('%s'): %s", r->name, id, why);
    }
    memset(e, 0, sizeof(*e));
    snprintf(e->id, sizeof(e->id), "%s", id);
    DeepCopyLua(L, 2, 0);
    if (r == &sRegs[GREG_LANGUAGES]) {
        lua_getfield(L, -1, "id");
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            lua_pushstring(L, id);
            lua_setfield(L, -2, "id");
        } else {
            lua_pop(L, 1);
        }
    }
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->ownerMod = ModLua_CurrentMod();
    e->used = TRUE;
    e->disabled = FALSE;
    e->modModified = (e->ownerMod >= 0) ? TRUE : FALSE;
    NameIndex_Put(&r->index, e->id, r->entries.count - 1, GenericNameOf, r);
    return 0;
}

static int GVerb_Replace(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    int idx = FindGeneric(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.replace: there is no %s '%s'", r->name, r->what, id);
    }
    GenericEntry *e = GENTRY(r, idx);
    if (e->defRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    }
    DeepCopyLua(L, 2, 0);
    if (r == &sRegs[GREG_LANGUAGES]) {
        lua_getfield(L, -1, "id");
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            lua_pushstring(L, id);
            lua_setfield(L, -2, "id");
        } else {
            lua_pop(L, 1);
        }
    }
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->ownerMod = ModLua_CurrentMod();
    if (ModLua_CurrentMod() >= 0) {
        e->modModified = TRUE;
    }
    return 0;
}

static int GVerb_Overwrite(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    int idx = FindGeneric(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.overwrite: there is no %s '%s'", r->name, r->what, id);
    }
    GenericEntry *e = GENTRY(r, idx);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    DeepMergeLua(L, lua_gettop(L), 2, 0);
    lua_pop(L, 1);
    if (ModLua_CurrentMod() >= 0) {
        e->modModified = TRUE;
    }
    return 0;
}

static int GVerb_Disable(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindGeneric(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.disable: there is no %s '%s'", r->name, r->what, id);
    }
    GenericEntry *e = GENTRY(r, idx);
    e->disabled = TRUE;
    if (ModLua_CurrentMod() >= 0) {
        e->modModified = TRUE;
    }
    return 0;
}

static int GVerb_Get(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindGeneric(r, id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, GENTRY(r, idx)->defRef);
    DeepCopyLua(L, -1, 0);
    lua_remove(L, -2);
    return 1;
}

static int GVerb_List(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    lua_newtable(L);
    int n = 0;
    for (u32 i = 0; i < r->entries.count; i++) {
        if (GENTRY(r, i)->used && !GENTRY(r, i)->disabled) {
            lua_pushstring(L, GENTRY(r, i)->id);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

static int GVerb_Info(lua_State *L)
{
    GenericReg *r = UpvalueReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindGeneric(r, id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    GenericEntry *e = GENTRY(r, idx);
    lua_createtable(L, 0, 3);
    lua_pushstring(L, e->id);
    lua_setfield(L, -2, "id");
    lua_pushboolean(L, e->disabled ? 1 : 0);
    lua_setfield(L, -2, "disabled");
    const char *modId = (e->ownerMod >= 0 && ModLua_ModId(e->ownerMod) != NULL) ? ModLua_ModId(e->ownerMod) : "vanilla";
    lua_pushstring(L, modId);
    lua_setfield(L, -2, "added_by");
    return 1;
}

static void InstallGenericVerbs(lua_State *L, int tblIdx, int kind)
{
    static const struct {
        const char *name;
        lua_CFunction fn;
    } kVerbs[] = {
        { "add", GVerb_Add }, { "overwrite", GVerb_Overwrite }, { "replace", GVerb_Replace }, { "disable", GVerb_Disable },
        { "get", GVerb_Get }, { "list", GVerb_List },           { "info", GVerb_Info },
    };
    tblIdx = lua_absindex(L, tblIdx);
    for (size_t i = 0; i < ARRAY_COUNT(kVerbs); i++) {
        lua_pushinteger(L, kind);
        lua_pushcclosure(L, kVerbs[i].fn, 1);
        lua_setfield(L, tblIdx, kVerbs[i].name);
    }
}

/* ============================== Languages Helpers ============================== */

static void SeedVanillaLanguages(lua_State *L)
{
    GenericReg *r = &sRegs[GREG_LANGUAGES];
    EnsureReg(GREG_LANGUAGES);
    if (r->entries.count > 0) {
        return;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kVanillaLanguages); i++) {
        const VanillaLangSeed *v = &kVanillaLanguages[i];
        char why[160];
        GenericEntry *e = (GenericEntry *)GrowList_Add(&r->entries, why, sizeof(why));
        if (e == NULL) {
            continue;
        }
        memset(e, 0, sizeof(*e));
        snprintf(e->id, sizeof(e->id), "%s", v->code);
        lua_createtable(L, 0, 4);
        lua_pushstring(L, v->code);
        lua_setfield(L, -2, "id");
        lua_pushstring(L, v->name);
        lua_setfield(L, -2, "name");
        lua_pushinteger(L, v->slot);
        lua_setfield(L, -2, "slot");
        lua_pushstring(L, "en");
        lua_setfield(L, -2, "fallback");
        e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
        e->ownerMod = -1;
        e->used = TRUE;
        e->disabled = FALSE;
        e->modModified = FALSE;
        NameIndex_Put(&r->index, e->id, r->entries.count - 1, GenericNameOf, r);
    }
}

static void ReadLangFields(lua_State *L, int defRef, int *outSlot, int *outFallbackSlot, char *outFallback, size_t outFallbackSize)
{
    if (outSlot != NULL) *outSlot = -1;
    if (outFallbackSlot != NULL) *outFallbackSlot = -1;
    if (outFallback != NULL && outFallbackSize > 0) outFallback[0] = '\0';
    if (L == NULL || defRef == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, defRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    if (outSlot != NULL) {
        lua_getfield(L, -1, "slot");
        if (lua_isnumber(L, -1)) {
            lua_Integer s = lua_tointeger(L, -1);
            if (s >= 0 && s <= 5) {
                *outSlot = (int)s;
            }
        }
        lua_pop(L, 1);
    }
    if (outFallbackSlot != NULL) {
        lua_getfield(L, -1, "fallback_slot");
        if (lua_isnumber(L, -1)) {
            lua_Integer s = lua_tointeger(L, -1);
            if (s >= 0 && s <= 5) {
                *outFallbackSlot = (int)s;
            }
        }
        lua_pop(L, 1);
    }
    if (outFallback != NULL && outFallbackSize > 0) {
        lua_getfield(L, -1, "fallback");
        if (lua_type(L, -1) == LUA_TSTRING) {
            const char *fb = lua_tostring(L, -1);
            if (fb != NULL && fb[0] != '\0') {
                snprintf(outFallback, outFallbackSize, "%s", fb);
            }
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

static int Lang_Current(lua_State *L)
{
    lua_pushstring(L, ModLanguages_CurrentCode());
    return 1;
}

static int Lang_SetCurrent(lua_State *L)
{
    const char *code = luaL_checkstring(L, 1);
    lua_pushboolean(L, ModLanguages_SetCurrent(code) ? 1 : 0);
    return 1;
}

static int Lang_IndexOf(lua_State *L)
{
    const char *code = luaL_checkstring(L, 1);
    EnsureReg(GREG_LANGUAGES);
    GenericReg *r = &sRegs[GREG_LANGUAGES];
    int enabledIdx = 0;
    for (u32 i = 0; i < r->entries.count; i++) {
        GenericEntry *e = GENTRY(r, i);
        if (e->used && !e->disabled) {
            if (strcmp(e->id, code) == 0) {
                lua_pushinteger(L, enabledIdx);
                return 1;
            }
            enabledIdx++;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int Lang_CodeForIndex(lua_State *L)
{
    lua_Integer target = luaL_checkinteger(L, 1);
    if (target < 0) {
        lua_pushnil(L);
        return 1;
    }
    EnsureReg(GREG_LANGUAGES);
    GenericReg *r = &sRegs[GREG_LANGUAGES];
    int enabledIdx = 0;
    for (u32 i = 0; i < r->entries.count; i++) {
        GenericEntry *e = GENTRY(r, i);
        if (e->used && !e->disabled) {
            if (enabledIdx == target) {
                lua_pushstring(L, e->id);
                return 1;
            }
            enabledIdx++;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int Lang_FallbackSlot(lua_State *L)
{
    const char *code = luaL_checkstring(L, 1);
    lua_pushinteger(L, (lua_Integer)ModLanguages_FallbackSlot(code));
    return 1;
}

static int Lang_FallbackCode(lua_State *L)
{
    const char *code = luaL_checkstring(L, 1);
    lua_pushstring(L, ModLanguages_FallbackCode(code));
    return 1;
}

/* ============================== Runtime Helpers ============================== */

static int Notif_Show(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.notifications.show");
    const char *text = luaL_checkstring(L, 1);
    int frames = (int)luaL_optinteger(L, 2, 180);
    /* If `text` matches a registered notification id, pull its `text` field. */
    EnsureReg(GREG_NOTIFICATIONS);
    int idx = FindGeneric(&sRegs[GREG_NOTIFICATIONS], text);
    if (idx >= 0 && !GENTRY(&sRegs[GREG_NOTIFICATIONS], idx)->disabled) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, GENTRY(&sRegs[GREG_NOTIFICATIONS], idx)->defRef);
        lua_getfield(L, -1, "text");
        if (lua_type(L, -1) == LUA_TSTRING) {
            text = lua_tostring(L, -1);
        }
        lua_pop(L, 2);
    }
    snprintf(sActiveNotif, sizeof(sActiveNotif), "%s", text);
    sActiveNotifFrames = (frames > 0) ? frames : 180;
    return 0;
}

static int Notif_Active(lua_State *L)
{
    if (sActiveNotifFrames > 0 && sActiveNotif[0] != '\0') {
        lua_pushstring(L, sActiveNotif);
        lua_pushinteger(L, sActiveNotifFrames);
        return 2;
    }
    lua_pushnil(L);
    return 1;
}

static int Notif_Clear(lua_State *L)
{
    (void)L;
    sActiveNotif[0] = '\0';
    sActiveNotifFrames = 0;
    return 0;
}

static int Strings_SetLang(lua_State *L)
{
    const char *lang = luaL_checkstring(L, 1);
    if (!ModLanguages_SetCurrent(lang) && lang[0] != '\0') {
        snprintf(sCurrentLang, sizeof(sCurrentLang), "%s", lang);
    }
    return 0;
}

static int Strings_GetLang(lua_State *L)
{
    lua_pushstring(L, sCurrentLang);
    return 1;
}

static const char *LookupStringWithFallback(lua_State *L, const char *key, const char *lang, bool32 pushOntoStack)
{
    if (L == NULL || key == NULL) {
        if (pushOntoStack && L != NULL) {
            lua_pushstring(L, key ? key : "");
        }
        return key ? key : "";
    }
    EnsureReg(GREG_STRINGS);

    char visited[LANG_MAX_HOPS][LANG_CODE_MAX];
    int visitedCount = 0;
    char cur[LANG_CODE_MAX];
    snprintf(cur, sizeof(cur), "%s", (lang != NULL && lang[0] != '\0') ? lang : sCurrentLang);
    bool32 checkedEn = FALSE;

    for (int hop = 0; hop < LANG_MAX_HOPS; hop++) {
        if (cur[0] == '\0') {
            break;
        }
        bool32 seen = FALSE;
        for (int v = 0; v < visitedCount; v++) {
            if (strcmp(visited[v], cur) == 0) {
                seen = TRUE;
                break;
            }
        }
        if (seen) {
            break;
        }
        if (visitedCount < LANG_MAX_HOPS) {
            snprintf(visited[visitedCount++], LANG_CODE_MAX, "%s", cur);
        }
        if (strcmp(cur, "en") == 0) {
            checkedEn = TRUE;
        }

        int idx = FindGeneric(&sRegs[GREG_STRINGS], cur);
        if (idx >= 0 && !GENTRY(&sRegs[GREG_STRINGS], idx)->disabled) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, GENTRY(&sRegs[GREG_STRINGS], idx)->defRef);
            lua_getfield(L, -1, key);
            if (lua_type(L, -1) == LUA_TSTRING) {
                const char *val = lua_tostring(L, -1);
                if (pushOntoStack) {
                    lua_remove(L, -2);
                } else {
                    lua_pop(L, 2);
                }
                return val;
            }
            lua_pop(L, 2);
        }

        const char *next = ModLanguages_FallbackCode(cur);
        if (next == NULL || next[0] == '\0' || strcmp(next, cur) == 0) {
            break;
        }
        snprintf(cur, sizeof(cur), "%s", next);
    }

    if (!checkedEn) {
        int idx = FindGeneric(&sRegs[GREG_STRINGS], "en");
        if (idx >= 0 && !GENTRY(&sRegs[GREG_STRINGS], idx)->disabled) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, GENTRY(&sRegs[GREG_STRINGS], idx)->defRef);
            lua_getfield(L, -1, key);
            if (lua_type(L, -1) == LUA_TSTRING) {
                const char *val = lua_tostring(L, -1);
                if (pushOntoStack) {
                    lua_remove(L, -2);
                } else {
                    lua_pop(L, 2);
                }
                return val;
            }
            lua_pop(L, 2);
        }
    }

    if (pushOntoStack) {
        lua_pushstring(L, key);
    }
    return key;
}

static int Strings_Translate(lua_State *L)
{
    const char *key = luaL_checkstring(L, 1);
    const char *lang = luaL_optstring(L, 2, sCurrentLang);
    LookupStringWithFallback(L, key, lang, TRUE);
    return 1;
}

/* ============================== Public C API ============================== */

const char *ModLanguages_CurrentCode(void)
{
    return (sCurrentLang[0] != '\0') ? sCurrentLang : "en";
}

bool32 ModLanguages_SetCurrent(const char *code)
{
    if (code == NULL || code[0] == '\0' || strlen(code) >= LANG_CODE_MAX) {
        return FALSE;
    }
    lua_State *L = ModLua_State();
    if (L == NULL || !sRegs[GREG_LANGUAGES].ready || sRegs[GREG_LANGUAGES].entries.count == 0) {
        for (size_t i = 0; i < ARRAY_COUNT(kVanillaLanguages); i++) {
            if (strcmp(kVanillaLanguages[i].code, code) == 0) {
                snprintf(sCurrentLang, sizeof(sCurrentLang), "%s", code);
                return TRUE;
            }
        }
        return FALSE;
    }
    if (FindEnabledLanguageIdx(code) < 0) {
        return FALSE;
    }
    snprintf(sCurrentLang, sizeof(sCurrentLang), "%s", code);
    return TRUE;
}

void ModLanguages_SyncFromSlot(u8 slot)
{
    u8 clamped = (slot <= 5) ? slot : 1;
    lua_State *L = ModLua_State();
    if (L != NULL && sRegs[GREG_LANGUAGES].ready) {
        GenericReg *r = &sRegs[GREG_LANGUAGES];
        for (u32 i = 0; i < r->entries.count; i++) {
            GenericEntry *e = GENTRY(r, i);
            if (!e->used || e->disabled) {
                continue;
            }
            int entrySlot = -1;
            ReadLangFields(L, e->defRef, &entrySlot, NULL, NULL, 0);
            if (entrySlot == (int)clamped) {
                snprintf(sCurrentLang, sizeof(sCurrentLang), "%s", e->id);
                return;
            }
        }
    }
    snprintf(sCurrentLang, sizeof(sCurrentLang), "%s", kVanillaLanguages[clamped].code);
}

const char *ModLanguages_FallbackCode(const char *code)
{
    if (code == NULL || code[0] == '\0') {
        return "en";
    }
    lua_State *L = ModLua_State();
    if (L == NULL || !sRegs[GREG_LANGUAGES].ready) {
        return "en";
    }
    int idx = FindGeneric(&sRegs[GREG_LANGUAGES], code);
    if (idx >= 0 && !GENTRY(&sRegs[GREG_LANGUAGES], idx)->disabled) {
        int fbSlot = -1;
        char fb[LANG_CODE_MAX];
        ReadLangFields(L, GENTRY(&sRegs[GREG_LANGUAGES], idx)->defRef, NULL, &fbSlot, fb, sizeof(fb));
        if (fb[0] != '\0' && strcmp(fb, code) != 0) {
            snprintf(sFallbackBuf, sizeof(sFallbackBuf), "%s", fb);
            return sFallbackBuf;
        }
        if (fbSlot >= 0 && fbSlot <= 5) {
            return kVanillaLanguages[fbSlot].code;
        }
    }
    return "en";
}

u8 ModLanguages_FallbackSlot(const char *code)
{
    if (code == NULL || code[0] == '\0') {
        return 1;
    }
    lua_State *L = ModLua_State();
    if (L == NULL || !sRegs[GREG_LANGUAGES].ready) {
        for (size_t i = 0; i < ARRAY_COUNT(kVanillaLanguages); i++) {
            if (strcmp(kVanillaLanguages[i].code, code) == 0) {
                return kVanillaLanguages[i].slot;
            }
        }
        return 1;
    }

    char visited[LANG_MAX_HOPS][LANG_CODE_MAX];
    int visitedCount = 0;
    char cur[LANG_CODE_MAX];
    snprintf(cur, sizeof(cur), "%s", code);

    for (int hop = 0; hop < LANG_MAX_HOPS; hop++) {
        bool32 seen = FALSE;
        for (int v = 0; v < visitedCount; v++) {
            if (strcmp(visited[v], cur) == 0) {
                seen = TRUE;
                break;
            }
        }
        if (seen) {
            break;
        }
        if (visitedCount < LANG_MAX_HOPS) {
            snprintf(visited[visitedCount++], LANG_CODE_MAX, "%s", cur);
        }

        int idx = FindGeneric(&sRegs[GREG_LANGUAGES], cur);
        if (idx >= 0 && !GENTRY(&sRegs[GREG_LANGUAGES], idx)->disabled) {
            int slot = -1;
            int fbSlot = -1;
            char fb[LANG_CODE_MAX];
            ReadLangFields(L, GENTRY(&sRegs[GREG_LANGUAGES], idx)->defRef, &slot, &fbSlot, fb, sizeof(fb));
            if (slot >= 0 && slot <= 5) {
                return (u8)slot;
            }
            if (fbSlot >= 0 && fbSlot <= 5) {
                return (u8)fbSlot;
            }
            if (fb[0] != '\0' && strcmp(fb, cur) != 0) {
                snprintf(cur, sizeof(cur), "%s", fb);
                continue;
            }
        }

        for (size_t i = 0; i < ARRAY_COUNT(kVanillaLanguages); i++) {
            if (strcmp(kVanillaLanguages[i].code, cur) == 0) {
                return kVanillaLanguages[i].slot;
            }
        }
        break;
    }

    return 1;
}

bool32 ModLanguages_HasCustom(void)
{
    if (!sRegs[GREG_LANGUAGES].ready) {
        return FALSE;
    }
    GenericReg *r = &sRegs[GREG_LANGUAGES];
    if (r->entries.count != ARRAY_COUNT(kVanillaLanguages)) {
        return TRUE;
    }
    for (u32 i = 0; i < r->entries.count; i++) {
        GenericEntry *e = GENTRY(r, i);
        if (!e->used || e->disabled || e->ownerMod >= 0 || e->modModified) {
            return TRUE;
        }
        if (strcmp(e->id, kVanillaLanguages[i].code) != 0) {
            return TRUE;
        }
    }
    return FALSE;
}

void ModRulesApi_TickNotifications(void)
{
    if (sActiveNotifFrames > 0) {
        sActiveNotifFrames--;
        if (sActiveNotifFrames == 0) {
            sActiveNotif[0] = '\0';
        }
    }
}

const char *ModRulesApi_ActiveNotification(void)
{
    return (sActiveNotifFrames > 0 && sActiveNotif[0] != '\0') ? sActiveNotif : NULL;
}

const char *ModRulesApi_GetString(const char *key)
{
    return LookupStringWithFallback(ModLua_State(), key, sCurrentLang, FALSE);
}

void ModRulesApi_Reset(void)
{
    for (int k = 0; k < GREG_COUNT; k++) {
        if (sRegs[k].ready) {
            GrowList_Clear(&sRegs[k].entries);
            NameIndex_Clear(&sRegs[k].index);
        }
    }
    sActiveNotif[0] = '\0';
    sActiveNotifFrames = 0;
    snprintf(sCurrentLang, sizeof(sCurrentLang), "en");
    snprintf(sFallbackBuf, sizeof(sFallbackBuf), "en");
}

void ModRulesApi_Install(lua_State *L)
{
    for (int k = 0; k < GREG_COUNT; k++) {
        EnsureReg(k);
        if (k == GREG_LANGUAGES) {
            SeedVanillaLanguages(L);
        }
        lua_newtable(L);
        InstallGenericVerbs(L, lua_gettop(L), k);
        if (k == GREG_NOTIFICATIONS) {
            lua_pushcfunction(L, Notif_Show);
            lua_setfield(L, -2, "show");
            lua_pushcfunction(L, Notif_Active);
            lua_setfield(L, -2, "active");
            lua_pushcfunction(L, Notif_Clear);
            lua_setfield(L, -2, "clear");
        } else if (k == GREG_STRINGS) {
            lua_pushcfunction(L, Strings_Translate);
            lua_setfield(L, -2, "t");
            lua_pushcfunction(L, Strings_SetLang);
            lua_setfield(L, -2, "set_language");
            lua_pushcfunction(L, Strings_GetLang);
            lua_setfield(L, -2, "get_language");
        } else if (k == GREG_LANGUAGES) {
            lua_pushcfunction(L, Lang_Current);
            lua_setfield(L, -2, "current");
            lua_pushcfunction(L, Lang_SetCurrent);
            lua_setfield(L, -2, "set_current");
            lua_pushcfunction(L, Lang_IndexOf);
            lua_setfield(L, -2, "index_of");
            lua_pushcfunction(L, Lang_CodeForIndex);
            lua_setfield(L, -2, "code_for_index");
            lua_pushcfunction(L, Lang_FallbackSlot);
            lua_setfield(L, -2, "fallback_slot");
            lua_pushcfunction(L, Lang_FallbackCode);
            lua_setfield(L, -2, "fallback_code");
        }
        lua_setfield(L, -2, sRegs[k].name);
    }
}
