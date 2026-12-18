#include "platform/shared/mod_worlds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lauxlib.h"
#include "lua.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_save.h"

static GrowList sWorlds;
static NameIndex sWorldIndex;
static bool8 sWorldsReady = FALSE;

#define WORLD_AT(i) GROW_LIST_AT(&sWorlds, ModWorldDef, (i))

static const char *WorldIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sWorlds.count) ? WORLD_AT(i)->id : "";
}

static void FreezeWorlds(void) { GrowList_Freeze(&sWorlds); }
static void UnfreezeWorlds(void) { sWorlds.frozen = FALSE; }

static void WorldsListsInit(void)
{
    if (!sWorldsReady) {
        GrowList_Init(&sWorlds, sizeof(ModWorldDef), GROW_LIST_CEILING, "worlds");
        NameIndex_Init(&sWorldIndex);
        ModLimits_RegisterFreeze(FreezeWorlds, UnfreezeWorlds);
        sWorldsReady = TRUE;
    }
}

static void FreeWorldDef(lua_State *L, ModWorldDef *w)
{
    if (w == NULL) {
        return;
    }
    free(w->acts);
    free(w->bossStages);
    free(w->bonusStages);
    w->acts = NULL;
    w->bossStages = NULL;
    w->bonusStages = NULL;
    w->actCount = 0;
    w->bossStageCount = 0;
    w->bonusStageCount = 0;
    if (L != NULL) {
        if (w->bossUnlockRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, w->bossUnlockRef);
        }
        if (w->titleCardDrawRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, w->titleCardDrawRef);
        }
    }
    w->bossUnlockRef = LUA_NOREF;
    w->titleCardDrawRef = LUA_NOREF;
}

static bool32 ReadOptionalString(lua_State *L, int tblIdx, const char *field, char *out, size_t outSize, char *err, size_t errSize)
{
    lua_getfield(L, tblIdx, field);
    int t = lua_type(L, -1);
    if (t == LUA_TNIL || (t == LUA_TBOOLEAN && !lua_toboolean(L, -1))) {
        out[0] = '\0';
        lua_pop(L, 1);
        return TRUE;
    }
    if (t != LUA_TSTRING) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field '%s' must be a string or false", field);
        return FALSE;
    }
    const char *s = lua_tostring(L, -1);
    snprintf(out, outSize, "%s", s ? s : "");
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ReadOptionalInt(lua_State *L, int tblIdx, const char *field, s32 defaultVal, s32 *out, char *err, size_t errSize)
{
    lua_getfield(L, tblIdx, field);
    int t = lua_type(L, -1);
    if (t == LUA_TNIL || (t == LUA_TBOOLEAN && !lua_toboolean(L, -1))) {
        *out = defaultVal;
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_isinteger(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field '%s' must be an integer", field);
        return FALSE;
    }
    *out = (s32)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ReadOptionalBool(lua_State *L, int tblIdx, const char *field, bool8 defaultVal, bool8 *out, char *err, size_t errSize)
{
    lua_getfield(L, tblIdx, field);
    int t = lua_type(L, -1);
    if (t == LUA_TNIL) {
        *out = defaultVal;
        lua_pop(L, 1);
        return TRUE;
    }
    if (t != LUA_TBOOLEAN) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field '%s' must be a boolean", field);
        return FALSE;
    }
    *out = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ParseMedalTimes(lua_State *L, int tblIdx, ModWorldActDef *act, char *err, size_t errSize)
{
    lua_getfield(L, tblIdx, "medal_times");
    int t = lua_type(L, -1);
    if (t == LUA_TNIL || (t == LUA_TBOOLEAN && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (t != LUA_TTABLE) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field 'medal_times' must be a table { gold, silver [, bronze] }");
        return FALSE;
    }
    int mtIdx = lua_absindex(L, -1);
    /* Accept either positional { gold, silver, bronze } or named { gold = ..., silver = ..., bronze = ... }. */
    lua_getfield(L, mtIdx, "gold");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, mtIdx, 1);
    }
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0) {
            lua_pop(L, 2);
            snprintf(err, errSize, "medal_times.gold must be a non-negative integer");
            return FALSE;
        }
        act->medalGold = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, mtIdx, "silver");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, mtIdx, 2);
    }
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0) {
            lua_pop(L, 2);
            snprintf(err, errSize, "medal_times.silver must be a non-negative integer");
            return FALSE;
        }
        act->medalSilver = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, mtIdx, "bronze");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, mtIdx, 3);
    }
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0) {
            lua_pop(L, 2);
            snprintf(err, errSize, "medal_times.bronze must be a non-negative integer");
            return FALSE;
        }
        act->medalBronze = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 2); /* bronze + medal_times */
    return TRUE;
}

static bool32 ParseActEntry(lua_State *L, int entryIdx, ModWorldActDef *out, char *err, size_t errSize)
{
    memset(out, 0, sizeof(*out));
    out->levelId = -1;
    out->nextLevelId = -1;
    out->teamSize = -1;

    if (lua_type(L, entryIdx) == LUA_TSTRING) {
        const char *sid = lua_tostring(L, entryIdx);
        snprintf(out->stageId, sizeof(out->stageId), "%s", sid ? sid : "");
        return TRUE;
    }
    if (lua_type(L, entryIdx) != LUA_TTABLE) {
        snprintf(err, errSize, "stage entry must be a table or stage_id string");
        return FALSE;
    }

    if (!ReadOptionalString(L, entryIdx, "stage_id", out->stageId, sizeof(out->stageId), err, errSize)) {
        return FALSE;
    }
    if (!ReadOptionalInt(L, entryIdx, "level_id", -1, &out->levelId, err, errSize)) {
        return FALSE;
    }
    if (out->stageId[0] == '\0' && out->levelId < 0) {
        snprintf(err, errSize, "stage entry must specify 'stage_id' or 'level_id'");
        return FALSE;
    }
    if (!ReadOptionalString(L, entryIdx, "name", out->name, sizeof(out->name), err, errSize)
        || !ReadOptionalString(L, entryIdx, "emblem", out->emblem, sizeof(out->emblem), err, errSize)
        || !ReadOptionalString(L, entryIdx, "music", out->music, sizeof(out->music), err, errSize)
        || !ReadOptionalString(L, entryIdx, "pinch_music", out->pinchMusic, sizeof(out->pinchMusic), err, errSize)
        || !ReadOptionalString(L, entryIdx, "clear_music", out->clearMusic, sizeof(out->clearMusic), err, errSize)
        || !ReadOptionalString(L, entryIdx, "next_stage_id", out->nextStageId, sizeof(out->nextStageId), err, errSize)) {
        return FALSE;
    }
    if (!ReadOptionalInt(L, entryIdx, "next_level_id", -1, &out->nextLevelId, err, errSize)) {
        return FALSE;
    }
    if (!ReadOptionalBool(L, entryIdx, "seamless_next", FALSE, &out->seamlessNext, err, errSize)
        || !ReadOptionalBool(L, entryIdx, "is_hub", FALSE, &out->isHub, err, errSize)) {
        return FALSE;
    }
    s32 ts = -1;
    if (!ReadOptionalInt(L, entryIdx, "team_size", -1, &ts, err, errSize)) {
        return FALSE;
    }
    if (ts != -1 && ts != 1 && ts != 2) {
        snprintf(err, errSize, "stage team_size must be 1, 2, or omitted");
        return FALSE;
    }
    out->teamSize = (s8)ts;
    return ParseMedalTimes(L, entryIdx, out, err, errSize);
}

static bool32 ParseActList(lua_State *L, int tblIdx, const char *field, ModWorldActDef **outArr, u32 *outCount, char *err, size_t errSize)
{
    *outArr = NULL;
    *outCount = 0;
    lua_getfield(L, tblIdx, field);
    int t = lua_type(L, -1);
    if (t == LUA_TNIL || (t == LUA_TBOOLEAN && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (t != LUA_TTABLE) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field '%s' must be a list table", field);
        return FALSE;
    }
    int listIdx = lua_absindex(L, -1);
    lua_Integer len = (lua_Integer)luaL_len(L, listIdx);
    if (len <= 0) {
        lua_pop(L, 1);
        return TRUE;
    }
    ModWorldActDef *arr = (ModWorldActDef *)calloc((size_t)len, sizeof(ModWorldActDef));
    if (arr == NULL) {
        lua_pop(L, 1);
        snprintf(err, errSize, "out of memory allocating '%s'", field);
        return FALSE;
    }
    for (lua_Integer i = 1; i <= len; i++) {
        lua_rawgeti(L, listIdx, i);
        int elemIdx = lua_absindex(L, -1);
        if (!ParseActEntry(L, elemIdx, &arr[i - 1], err, errSize)) {
            lua_pop(L, 2);
            free(arr);
            return FALSE;
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    *outArr = arr;
    *outCount = (u32)len;
    return TRUE;
}

static bool32 WorldsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    WorldsListsInit();

    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "world definition must be a table");
        return FALSE;
    }
    if (id == NULL || id[0] == '\0' || strlen(id) >= MOD_WORLD_ID_LEN) {
        snprintf(err, errSize, "world id '%s' is empty or too long (max %d)", id ? id : "", MOD_WORLD_ID_LEN - 1);
        return FALSE;
    }

    ModWorldDef tmp;
    memset(&tmp, 0, sizeof(tmp));
    snprintf(tmp.id, sizeof(tmp.id), "%s", id);
    tmp.zoneNumber = -1;
    tmp.order = (s32)sWorlds.count;
    tmp.teamSize = -1;
    tmp.hubLevelId = -1;
    tmp.specialLevelId = -1;
    tmp.ownerMod = ModLua_CurrentMod();
    tmp.bossUnlockRef = LUA_NOREF;
    tmp.titleCardDrawRef = LUA_NOREF;
    tmp.used = TRUE;

    if (!ReadOptionalString(L, defIdx, "name", tmp.name, sizeof(tmp.name), err, errSize)) {
        goto fail;
    }
    if (tmp.name[0] == '\0') {
        snprintf(tmp.name, sizeof(tmp.name), "%s", id);
    }
    if (!ReadOptionalInt(L, defIdx, "zone_number", -1, &tmp.zoneNumber, err, errSize)
        || !ReadOptionalInt(L, defIdx, "order", tmp.order, &tmp.order, err, errSize)
        || !ReadOptionalInt(L, defIdx, "hub_level_id", -1, &tmp.hubLevelId, err, errSize)
        || !ReadOptionalInt(L, defIdx, "special_level_id", -1, &tmp.specialLevelId, err, errSize)
        || !ReadOptionalBool(L, defIdx, "is_hub", FALSE, &tmp.isHub, err, errSize)) {
        goto fail;
    }

    s32 ts = -1;
    if (!ReadOptionalInt(L, defIdx, "team_size", -1, &ts, err, errSize)) {
        goto fail;
    }
    if (ts != -1 && ts != 1 && ts != 2) {
        snprintf(err, errSize, "world team_size must be 1, 2, or omitted");
        goto fail;
    }
    tmp.teamSize = (s8)ts;

    if (!ReadOptionalString(L, defIdx, "hub_stage", tmp.hubStage, sizeof(tmp.hubStage), err, errSize)
        || !ReadOptionalString(L, defIdx, "hub_music", tmp.hubMusic, sizeof(tmp.hubMusic), err, errSize)
        || !ReadOptionalString(L, defIdx, "hub_icon", tmp.hubIcon, sizeof(tmp.hubIcon), err, errSize)
        || !ReadOptionalString(L, defIdx, "special_stage", tmp.specialStage, sizeof(tmp.specialStage), err, errSize)
        || !ReadOptionalString(L, defIdx, "special_stage_music", tmp.specialStageMusic, sizeof(tmp.specialStageMusic), err, errSize)
        || !ReadOptionalString(L, defIdx, "unlock_sound", tmp.unlockSound, sizeof(tmp.unlockSound), err, errSize)
        || !ReadOptionalString(L, defIdx, "portal_sound", tmp.portalSound, sizeof(tmp.portalSound), err, errSize)) {
        goto fail;
    }

    /* Optional `time_attack = { enabled = bool, group = string }` */
    lua_getfield(L, defIdx, "time_attack");
    if (lua_istable(L, -1)) {
        int taIdx = lua_absindex(L, -1);
        if (!ReadOptionalBool(L, taIdx, "enabled", TRUE, &tmp.timeAttackEnabled, err, errSize)
            || !ReadOptionalString(L, taIdx, "group", tmp.timeAttackGroup, sizeof(tmp.timeAttackGroup), err, errSize)) {
            lua_pop(L, 1);
            goto fail;
        }
    } else if (lua_isboolean(L, -1)) {
        tmp.timeAttackEnabled = lua_toboolean(L, -1) ? TRUE : FALSE;
    } else if (!lua_isnil(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field 'time_attack' must be a table or boolean");
        goto fail;
    }
    lua_pop(L, 1);

    /* Optional `collectibles = { chao = int, special_rings = int }` */
    lua_getfield(L, defIdx, "collectibles");
    if (lua_istable(L, -1)) {
        int cIdx = lua_absindex(L, -1);
        s32 chao = 0, srings = 0;
        if (!ReadOptionalInt(L, cIdx, "chao", 0, &chao, err, errSize)
            || !ReadOptionalInt(L, cIdx, "special_rings", 0, &srings, err, errSize)) {
            lua_pop(L, 1);
            goto fail;
        }
        tmp.collectiblesChao = (chao > 0) ? (u16)chao : 0;
        tmp.collectiblesSpecialRings = (srings > 0) ? (u16)srings : 0;
    } else if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field 'collectibles' must be a table or false");
        goto fail;
    }
    lua_pop(L, 1);

    /* Optional `title_card = "banner" | { banner = "...", draw = fn }` */
    lua_getfield(L, defIdx, "title_card");
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char *s = lua_tostring(L, -1);
        snprintf(tmp.titleCardBanner, sizeof(tmp.titleCardBanner), "%s", s ? s : "");
    } else if (lua_istable(L, -1)) {
        int tcIdx = lua_absindex(L, -1);
        if (!ReadOptionalString(L, tcIdx, "banner", tmp.titleCardBanner, sizeof(tmp.titleCardBanner), err, errSize)) {
            lua_pop(L, 1);
            goto fail;
        }
        lua_getfield(L, tcIdx, "draw");
        if (lua_isfunction(L, -1)) {
            tmp.titleCardDrawRef = luaL_ref(L, LUA_REGISTRYINDEX);
        } else if (lua_isnil(L, -1) || (lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
            lua_pop(L, 1);
        } else {
            lua_pop(L, 2);
            snprintf(err, errSize, "title_card.draw must be a function");
            goto fail;
        }
    } else if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
        snprintf(err, errSize, "field 'title_card' must be a string, table, or false");
        goto fail;
    }
    lua_pop(L, 1);

    /* Optional `boss_unlock = function(world, save) -> bool` */
    lua_getfield(L, defIdx, "boss_unlock");
    if (lua_isfunction(L, -1)) {
        tmp.bossUnlockRef = luaL_ref(L, LUA_REGISTRYINDEX);
    } else if (lua_isnil(L, -1) || (lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
        snprintf(err, errSize, "field 'boss_unlock' must be a function or false");
        goto fail;
    }

    if (!ParseActList(L, defIdx, "acts", &tmp.acts, &tmp.actCount, err, errSize)
        || !ParseActList(L, defIdx, "boss_stages", &tmp.bossStages, &tmp.bossStageCount, err, errSize)
        || !ParseActList(L, defIdx, "bonus_stages", &tmp.bonusStages, &tmp.bonusStageCount, err, errSize)) {
        goto fail;
    }

    int slot = ModWorld_Find(id);
    if (slot >= 0) {
        FreeWorldDef(L, WORLD_AT(slot));
    } else {
        char why[160];
        if (GrowList_Add(&sWorlds, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            goto fail;
        }
        slot = (int)sWorlds.count - 1;
    }
    *WORLD_AT(slot) = tmp;
    NameIndex_Put(&sWorldIndex, WORLD_AT(slot)->id, (u32)slot, WorldIdOf, NULL);
    return TRUE;

fail:
    FreeWorldDef(L, &tmp);
    return FALSE;
}

static void WorldsDisable(const char *id)
{
    int slot = ModWorld_Find(id);
    if (slot >= 0) {
        WORLD_AT(slot)->disabled = TRUE;
    }
}

static void WorldsFacts(lua_State *L, const char *id, int infoIdx)
{
    int slot = ModWorld_Find(id);
    if (slot < 0) {
        return;
    }
    const ModWorldDef *w = WORLD_AT(slot);
    lua_pushinteger(L, (lua_Integer)w->actCount);
    lua_setfield(L, infoIdx, "act_count");
    lua_pushinteger(L, (lua_Integer)w->bossStageCount);
    lua_setfield(L, infoIdx, "boss_stage_count");
    lua_pushboolean(L, w->hubStage[0] != '\0' || w->isHub);
    lua_setfield(L, infoIdx, "has_hub");
}

const ContentKind gContentWorlds = {
    "worlds", "world", WorldsApply, WorldsDisable, NULL, NULL, FALSE, FALSE, WorldsFacts,
};

void ModWorlds_Install(lua_State *L)
{
    WorldsListsInit();
    /* stack top: the plain `sa3` table */
    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentWorlds);
    lua_setfield(L, -2, "worlds");
}

void ModWorlds_Reset(void)
{
    lua_State *L = ModLua_State();
    if (sWorldsReady) {
        for (u32 i = 0; i < sWorlds.count; i++) {
            FreeWorldDef(L, WORLD_AT(i));
        }
        GrowList_Clear(&sWorlds);
        NameIndex_Clear(&sWorldIndex);
    }
}

void ModWorlds_Shutdown(void)
{
    ModWorlds_Reset();
    if (sWorldsReady) {
        GrowList_Free(&sWorlds);
        NameIndex_Free(&sWorldIndex);
        sWorldsReady = FALSE;
    }
}

u32 ModWorld_Count(void) { return sWorldsReady ? sWorlds.count : 0; }

int ModWorld_Find(const char *worldId)
{
    if (!sWorldsReady || worldId == NULL || worldId[0] == '\0') {
        return -1;
    }
    int slot = NameIndex_Get(&sWorldIndex, worldId, WorldIdOf, NULL);
    return (slot >= 0 && WORLD_AT(slot)->used) ? slot : -1;
}

int ModWorld_FindByZone(int zoneNumber)
{
    if (!sWorldsReady || zoneNumber < 0) {
        return -1;
    }
    for (u32 i = 0; i < sWorlds.count; i++) {
        const ModWorldDef *w = WORLD_AT(i);
        if (w->used && !w->disabled && w->zoneNumber == zoneNumber) {
            return (int)i;
        }
    }
    return -1;
}

const ModWorldDef *ModWorld_Get(int worldIndex)
{
    if (!sWorldsReady || worldIndex < 0 || (u32)worldIndex >= sWorlds.count) {
        return NULL;
    }
    const ModWorldDef *w = WORLD_AT(worldIndex);
    return w->used ? w : NULL;
}

bool32 ModWorld_IsDisabled(int worldIndex)
{
    const ModWorldDef *w = ModWorld_Get(worldIndex);
    return (w == NULL || w->disabled || Content_IsDisabled(&gContentWorlds, w->id));
}

static bool32 ActMatches(const ModWorldActDef *act, int levelId, const char *stageId)
{
    if (stageId != NULL && stageId[0] != '\0' && act->stageId[0] != '\0' && strcmp(act->stageId, stageId) == 0) {
        return TRUE;
    }
    if (levelId >= 0 && act->levelId >= 0 && act->levelId == levelId) {
        return TRUE;
    }
    return FALSE;
}

const ModWorldActDef *ModWorld_FindStageEntry(int levelId, const char *stageId, const ModWorldDef **outWorld, ModWorldStageKind *outKind,
                                              u32 *outIndex)
{
    if (outWorld != NULL) {
        *outWorld = NULL;
    }
    if (outKind != NULL) {
        *outKind = MOD_WORLD_STAGE_NONE;
    }
    if (outIndex != NULL) {
        *outIndex = 0;
    }
    if (!sWorldsReady) {
        return NULL;
    }
    for (u32 wi = 0; wi < sWorlds.count; wi++) {
        const ModWorldDef *w = WORLD_AT(wi);
        if (!w->used || w->disabled) {
            continue;
        }
        for (u32 i = 0; i < w->actCount; i++) {
            if (ActMatches(&w->acts[i], levelId, stageId)) {
                if (outWorld != NULL) *outWorld = w;
                if (outKind != NULL) *outKind = MOD_WORLD_STAGE_ACT;
                if (outIndex != NULL) *outIndex = i;
                return &w->acts[i];
            }
        }
        for (u32 i = 0; i < w->bossStageCount; i++) {
            if (ActMatches(&w->bossStages[i], levelId, stageId)) {
                if (outWorld != NULL) *outWorld = w;
                if (outKind != NULL) *outKind = MOD_WORLD_STAGE_BOSS;
                if (outIndex != NULL) *outIndex = i;
                return &w->bossStages[i];
            }
        }
        for (u32 i = 0; i < w->bonusStageCount; i++) {
            if (ActMatches(&w->bonusStages[i], levelId, stageId)) {
                if (outWorld != NULL) *outWorld = w;
                if (outKind != NULL) *outKind = MOD_WORLD_STAGE_BONUS;
                if (outIndex != NULL) *outIndex = i;
                return &w->bonusStages[i];
            }
        }
        if ((stageId != NULL && stageId[0] != '\0' && w->hubStage[0] != '\0' && strcmp(w->hubStage, stageId) == 0)
            || (levelId >= 0 && w->hubLevelId >= 0 && w->hubLevelId == levelId)) {
            if (outWorld != NULL) *outWorld = w;
            if (outKind != NULL) *outKind = MOD_WORLD_STAGE_HUB;
            return NULL;
        }
        if ((stageId != NULL && stageId[0] != '\0' && w->specialStage[0] != '\0' && strcmp(w->specialStage, stageId) == 0)
            || (levelId >= 0 && w->specialLevelId >= 0 && w->specialLevelId == levelId)) {
            if (outWorld != NULL) *outWorld = w;
            if (outKind != NULL) *outKind = MOD_WORLD_STAGE_SPECIAL;
            return NULL;
        }
    }
    return NULL;
}

const ModWorldDef *ModWorld_ForStageId(const char *stageId, ModWorldStageKind *outKind, u32 *outIndex)
{
    const ModWorldDef *w = NULL;
    ModWorld_FindStageEntry(-1, stageId, &w, outKind, outIndex);
    return w;
}

const ModWorldDef *ModWorld_ForLevel(int levelId, ModWorldStageKind *outKind, u32 *outIndex)
{
    const ModWorldDef *w = NULL;
    ModWorld_FindStageEntry(levelId, NULL, &w, outKind, outIndex);
    return w;
}

bool32 ModWorld_GetMedalTimes(int levelId, const char *stageId, u16 *outGold, u16 *outSilver, u16 *outBronze)
{
    const ModWorldActDef *act = ModWorld_FindStageEntry(levelId, stageId, NULL, NULL, NULL);
    if (act == NULL || (act->medalGold == 0 && act->medalSilver == 0 && act->medalBronze == 0)) {
        return FALSE;
    }
    if (outGold != NULL) *outGold = act->medalGold;
    if (outSilver != NULL) *outSilver = act->medalSilver;
    if (outBronze != NULL) *outBronze = act->medalBronze;
    return TRUE;
}

bool32 ModWorld_IsHubStage(int levelId, const char *stageId)
{
    const ModWorldDef *w = NULL;
    ModWorldStageKind kind = MOD_WORLD_STAGE_NONE;
    const ModWorldActDef *act = ModWorld_FindStageEntry(levelId, stageId, &w, &kind, NULL);
    if (kind == MOD_WORLD_STAGE_HUB) {
        return TRUE;
    }
    if (act != NULL && act->isHub) {
        return TRUE;
    }
    if (w != NULL && w->isHub && act == NULL) {
        return TRUE;
    }
    return FALSE;
}

int ModWorld_GetTeamSize(int levelId, const char *stageId, int fallbackTeamSize)
{
    const ModWorldDef *w = NULL;
    const ModWorldActDef *act = ModWorld_FindStageEntry(levelId, stageId, &w, NULL, NULL);
    if (act != NULL && act->teamSize > 0) {
        return act->teamSize;
    }
    if (w != NULL && w->teamSize > 0) {
        return w->teamSize;
    }
    return fallbackTeamSize;
}

bool32 ModWorld_GetSeamlessNext(int levelId, const char *stageId, char *outNextStageId, size_t outSize, int *outNextLevelId)
{
    const ModWorldDef *w = NULL;
    ModWorldStageKind kind = MOD_WORLD_STAGE_NONE;
    u32 idx = 0;
    const ModWorldActDef *act = ModWorld_FindStageEntry(levelId, stageId, &w, &kind, &idx);
    if (act == NULL || !act->seamlessNext) {
        return FALSE;
    }
    if (act->nextStageId[0] != '\0' || act->nextLevelId >= 0) {
        if (outNextStageId != NULL && outSize > 0) {
            snprintf(outNextStageId, outSize, "%s", act->nextStageId);
        }
        if (outNextLevelId != NULL) {
            *outNextLevelId = act->nextLevelId;
        }
        return TRUE;
    }
    if (w != NULL && kind == MOD_WORLD_STAGE_ACT) {
        const ModWorldActDef *next = NULL;
        if (idx + 1 < w->actCount) {
            next = &w->acts[idx + 1];
        } else if (w->bossStageCount > 0) {
            next = &w->bossStages[0];
        }
        if (next != NULL) {
            if (outNextStageId != NULL && outSize > 0) {
                snprintf(outNextStageId, outSize, "%s", next->stageId);
            }
            if (outNextLevelId != NULL) {
                *outNextLevelId = next->levelId;
            }
            return TRUE;
        }
    }
    return FALSE;
}

const char *ModWorld_StageMusicCue(int levelId, const char *stageId)
{
    const ModWorldDef *w = NULL;
    ModWorldStageKind kind = MOD_WORLD_STAGE_NONE;
    const ModWorldActDef *act = ModWorld_FindStageEntry(levelId, stageId, &w, &kind, NULL);
    if (act != NULL && act->music[0] != '\0') {
        return act->music;
    }
    if (w != NULL) {
        if (kind == MOD_WORLD_STAGE_HUB && w->hubMusic[0] != '\0') {
            return w->hubMusic;
        }
        if (kind == MOD_WORLD_STAGE_SPECIAL && w->specialStageMusic[0] != '\0') {
            return w->specialStageMusic;
        }
    }
    return NULL;
}

bool32 ModWorld_EvalBossUnlock(int worldIndex)
{
    const ModWorldDef *w = ModWorld_Get(worldIndex);
    if (w == NULL || w->disabled) {
        return FALSE;
    }
    if (w->bossUnlockRef == LUA_NOREF) {
        return TRUE;
    }
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return TRUE;
    }
    int base = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, w->bossUnlockRef);
    Content_PushDef(L, &gContentWorlds, w->id);
    ModSave_PushSaveHandle(L, ACTIVE_SAVE_PTR);
    bool32 unlocked = TRUE;
    if (ModLua_PCall(w->ownerMod, 2, 1, "world.boss_unlock")) {
        unlocked = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    ModSave_EndSaveScope();
    lua_settop(L, base);
    return unlocked;
}
