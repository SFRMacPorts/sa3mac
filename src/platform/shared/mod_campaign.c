#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "game/save.h"
#include "lauxlib.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_worlds.h"

/*
 * Campaign Registry & Transition Router (Step 6C; sa3.campaigns).
 *
 * Strictly OS-agnostic C99. Follows the Rule 13 content registry pattern
 * (GrowList + NameIndex + ModLimits_RegisterFreeze + Content_InstallVerbs).
 */

static GrowList sCampaigns; /* ModCampaignDef */
static NameIndex sCampaignIndex;
static bool8 sCampaignsReady = FALSE;

static int sActiveCampaignIdx = -1;
static int sActiveChapterIdx = 0;

#define CAMP_AT(i) GROW_LIST_AT(&sCampaigns, ModCampaignDef, (i))
#define CAMP_OK(i) ((i) >= 0 && (u32)(i) < sCampaigns.count && CAMP_AT(i)->used)

static void CopyStr(char *dst, size_t dstSize, const char *src)
{
    if (dst == NULL || dstSize == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dstSize, "%s", src);
}

static char *DupStr(const char *s)
{
    if (s == NULL) {
        return NULL;
    }
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (copy != NULL) {
        memcpy(copy, s, n + 1);
    }
    return copy;
}

static void FreeStrList(char **list, u32 count)
{
    if (list == NULL) {
        return;
    }
    for (u32 i = 0; i < count; i++) {
        free(list[i]);
    }
    free(list);
}

static void FreeChapter(ModCampaignChapter *ch)
{
    if (ch == NULL) {
        return;
    }
    FreeStrList(ch->worlds, ch->worldCount);
    FreeStrList(ch->initialRoster, ch->initialRosterCount);
    ch->worlds = NULL;
    ch->worldCount = 0;
    ch->initialRoster = NULL;
    ch->initialRosterCount = 0;
}

static void FreeCollectibleSet(ModCampaignCollectibleSet *set)
{
    if (set == NULL) {
        return;
    }
    FreeStrList(set->aliases, set->aliasCount);
    free(set->items);
    set->aliases = NULL;
    set->aliasCount = 0;
    set->items = NULL;
    set->itemCount = 0;
    set->total = 0;
}

static void UnrefIfSet(lua_State *L, int *ref)
{
    if (ref == NULL) {
        return;
    }
    if (L != NULL && *ref != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, *ref);
    }
    *ref = LUA_NOREF;
}

static void FreeCampaignData(lua_State *L, ModCampaignDef *c)
{
    if (c == NULL) {
        return;
    }
    if (c->chapters != NULL) {
        for (u32 i = 0; i < c->chapterCount; i++) {
            FreeChapter(&c->chapters[i]);
        }
        free(c->chapters);
        c->chapters = NULL;
        c->chapterCount = 0;
    }
    if (c->collectibleSets != NULL) {
        for (u32 i = 0; i < c->collectibleSetCount; i++) {
            FreeCollectibleSet(&c->collectibleSets[i]);
        }
        free(c->collectibleSets);
        c->collectibleSets = NULL;
        c->collectibleSetCount = 0;
    }
    UnrefIfSet(L, &c->onStageCompleteRef);
    UnrefIfSet(L, &c->hasAllCollectiblesRef);
    UnrefIfSet(L, &c->extraBossUnlockedRef);
    UnrefIfSet(L, &c->specialStageSelectUnlockedRef);
    UnrefIfSet(L, &c->trueEndingUnlockedRef);
    UnrefIfSet(L, &c->defTableRef);
}

static const char *CampaignNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sCampaigns.count) ? CAMP_AT(i)->id : "";
}

static void FreezeCampaigns(void) { GrowList_Freeze(&sCampaigns); }
static void UnfreezeCampaigns(void) { sCampaigns.frozen = FALSE; }

static void EnsureCampaigns(void)
{
    if (sCampaignsReady) {
        return;
    }
    sCampaignsReady = TRUE;
    GrowList_Init(&sCampaigns, sizeof(ModCampaignDef), GROW_LIST_CEILING, "campaigns");
    NameIndex_Init(&sCampaignIndex);
    ModLimits_RegisterFreeze(FreezeCampaigns, UnfreezeCampaigns);
}

static int FindCampaignIndex(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureCampaigns();
    int idx = (int)NameIndex_Get(&sCampaignIndex, id, CampaignNameOf, NULL);
    return CAMP_OK(idx) ? idx : -1;
}

static bool32 Fail(char *err, size_t errSize, const char *fmt, const char *arg)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, arg);
    }
    return FALSE;
}

static bool32 ParseStrListField(lua_State *L, int tblIdx, const char *field, char ***outList, u32 *outCount, char *err, size_t errSize)
{
    *outList = NULL;
    *outCount = 0;

    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return Fail(err, errSize, "%s: expected a list of string IDs", field);
    }
    lua_Integer n = luaL_len(L, -1);
    if (n <= 0) {
        lua_pop(L, 1);
        return TRUE;
    }
    char **items = (char **)calloc((size_t)n, sizeof(char *));
    if (items == NULL) {
        lua_pop(L, 1);
        return Fail(err, errSize, "%s: out of memory", field);
    }
    u32 count = 0;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, -1, i);
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 2);
            FreeStrList(items, count);
            return Fail(err, errSize, "%s: every entry must be a string ID", field);
        }
        items[count] = DupStr(lua_tostring(L, -1));
        count++;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    *outList = items;
    *outCount = count;
    return TRUE;
}

static bool32 ReadOptStrField(lua_State *L, int tblIdx, const char *field, char *out, size_t outSize, char *err, size_t errSize)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1) || (lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        out[0] = '\0';
        lua_pop(L, 1);
        return TRUE;
    }
    if (lua_type(L, -1) != LUA_TSTRING) {
        lua_pop(L, 1);
        return Fail(err, errSize, "%s: expected string or false/nil", field);
    }
    CopyStr(out, outSize, lua_tostring(L, -1));
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ParseChapter(lua_State *L, int chIdx, int ordinal, ModCampaignChapter *out, char *err, size_t errSize)
{
    memset(out, 0, sizeof(*out));
    out->teamSize = 2;
    out->bossStyle = MOD_BOSS_STYLE_ARENA;
    out->hubMode = MOD_HUB_MODE_PLAYABLE_STAGE;

    if (!lua_istable(L, chIdx)) {
        return Fail(err, errSize, "chapters[%s]: expected a table", "n");
    }

    lua_getfield(L, chIdx, "id");
    if (lua_type(L, -1) != LUA_TSTRING || lua_tostring(L, -1)[0] == '\0') {
        lua_pop(L, 1);
        char idxBuf[16];
        snprintf(idxBuf, sizeof(idxBuf), "%d", ordinal);
        return Fail(err, errSize, "chapters[%s].id: required non-empty string", idxBuf);
    }
    CopyStr(out->id, sizeof(out->id), lua_tostring(L, -1));
    lua_pop(L, 1);

    if (!ReadOptStrField(L, chIdx, "name", out->name, sizeof(out->name), err, errSize)) {
        return FALSE;
    }
    if (out->name[0] == '\0') {
        CopyStr(out->name, sizeof(out->name), out->id);
    }

    lua_getfield(L, chIdx, "team_size");
    if (!lua_isnil(L, -1)) {
        int ts = (int)lua_tointeger(L, -1);
        if (!lua_isinteger(L, -1) || (ts != 1 && ts != 2)) {
            lua_pop(L, 1);
            return Fail(err, errSize, "chapters.%s.team_size: must be 1 (solo) or 2 (duo)", out->id);
        }
        out->teamSize = (u8)ts;
    }
    lua_pop(L, 1);

    lua_getfield(L, chIdx, "boss_style");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            return Fail(err, errSize, "chapters.%s.boss_style: expected \"arena\" or \"autorun\"", out->id);
        }
        const char *bs = lua_tostring(L, -1);
        if (strcmp(bs, "arena") == 0) {
            out->bossStyle = MOD_BOSS_STYLE_ARENA;
        } else if (strcmp(bs, "autorun") == 0) {
            out->bossStyle = MOD_BOSS_STYLE_AUTORUN;
        } else {
            lua_pop(L, 1);
            return Fail(err, errSize, "chapters.%s.boss_style: expected \"arena\" or \"autorun\"", out->id);
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, chIdx, "hub_mode");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TSTRING) {
            lua_pop(L, 1);
            return Fail(err, errSize, "chapters.%s.hub_mode: expected \"linear\", \"world_map\", or \"playable_stage\"", out->id);
        }
        const char *hm = lua_tostring(L, -1);
        if (strcmp(hm, "linear") == 0) {
            out->hubMode = MOD_HUB_MODE_LINEAR;
        } else if (strcmp(hm, "world_map") == 0) {
            out->hubMode = MOD_HUB_MODE_WORLD_MAP;
        } else if (strcmp(hm, "playable_stage") == 0) {
            out->hubMode = MOD_HUB_MODE_PLAYABLE_STAGE;
        } else {
            lua_pop(L, 1);
            return Fail(err, errSize, "chapters.%s.hub_mode: expected \"linear\", \"world_map\", or \"playable_stage\"", out->id);
        }
    }
    lua_pop(L, 1);

    if (!ReadOptStrField(L, chIdx, "overworld_hub", out->overworldHub, sizeof(out->overworldHub), err, errSize)
        || !ReadOptStrField(L, chIdx, "collectible_namespace", out->collectibleNamespace, sizeof(out->collectibleNamespace), err, errSize)
        || !ReadOptStrField(L, chIdx, "hud_style", out->hudStyle, sizeof(out->hudStyle), err, errSize)
        || !ReadOptStrField(L, chIdx, "title_card_style", out->titleCardStyle, sizeof(out->titleCardStyle), err, errSize)
        || !ReadOptStrField(L, chIdx, "next_chapter", out->nextChapter, sizeof(out->nextChapter), err, errSize)) {
        return FALSE;
    }

    if (!ParseStrListField(L, chIdx, "worlds", &out->worlds, &out->worldCount, err, errSize)) {
        FreeChapter(out);
        return FALSE;
    }
    if (!ParseStrListField(L, chIdx, "initial_roster", &out->initialRoster, &out->initialRosterCount, err, errSize)) {
        FreeChapter(out);
        return FALSE;
    }

    return TRUE;
}

static bool32 ParseCollectibleSet(lua_State *L, int setIdx, const char *keyName, ModCampaignCollectibleSet *out, char *err, size_t errSize)
{
    memset(out, 0, sizeof(*out));
    CopyStr(out->ns, sizeof(out->ns), keyName);
    CopyStr(out->keyPrefix, sizeof(out->keyPrefix), "item_");

    if (!lua_istable(L, setIdx)) {
        return Fail(err, errSize, "collectibles.%s: expected a table", keyName);
    }

    char nsBuf[MOD_CAMPAIGN_ID_LEN];
    if (!ReadOptStrField(L, setIdx, "namespace", nsBuf, sizeof(nsBuf), err, errSize)) {
        return FALSE;
    }
    if (nsBuf[0] != '\0') {
        CopyStr(out->ns, sizeof(out->ns), nsBuf);
    }

    char prefixBuf[32];
    if (!ReadOptStrField(L, setIdx, "key_prefix", prefixBuf, sizeof(prefixBuf), err, errSize)) {
        return FALSE;
    }
    if (prefixBuf[0] != '\0') {
        CopyStr(out->keyPrefix, sizeof(out->keyPrefix), prefixBuf);
    }

    if (!ParseStrListField(L, setIdx, "aliases", &out->aliases, &out->aliasCount, err, errSize)) {
        FreeCollectibleSet(out);
        return FALSE;
    }

    lua_getfield(L, setIdx, "items");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            FreeCollectibleSet(out);
            return Fail(err, errSize, "collectibles.%s.items: expected a list", keyName);
        }
        lua_Integer n = luaL_len(L, -1);
        if (n > 0) {
            out->items = (ModCampaignCollectibleItem *)calloc((size_t)n, sizeof(ModCampaignCollectibleItem));
            if (out->items == NULL) {
                lua_pop(L, 1);
                FreeCollectibleSet(out);
                return Fail(err, errSize, "collectibles.%s.items: out of memory", keyName);
            }
            for (lua_Integer i = 1; i <= n; i++) {
                ModCampaignCollectibleItem *it = &out->items[out->itemCount];
                it->index = (int)(i - 1);
                it->hudVariant = (int)(i - 1);
                lua_rawgeti(L, -1, i);
                if (lua_type(L, -1) == LUA_TSTRING) {
                    CopyStr(it->id, sizeof(it->id), lua_tostring(L, -1));
                    CopyStr(it->name, sizeof(it->name), it->id);
                } else if (lua_istable(L, -1)) {
                    int itIdx = lua_absindex(L, -1);
                    if (!ReadOptStrField(L, itIdx, "id", it->id, sizeof(it->id), err, errSize)
                        || !ReadOptStrField(L, itIdx, "name", it->name, sizeof(it->name), err, errSize)
                        || !ReadOptStrField(L, itIdx, "color", it->color, sizeof(it->color), err, errSize)
                        || !ReadOptStrField(L, itIdx, "world", it->world, sizeof(it->world), err, errSize)
                        || !ReadOptStrField(L, itIdx, "sprite", it->sprite, sizeof(it->sprite), err, errSize)) {
                        lua_pop(L, 2);
                        FreeCollectibleSet(out);
                        return FALSE;
                    }
                    lua_getfield(L, itIdx, "index");
                    if (lua_isinteger(L, -1)) {
                        it->index = (int)lua_tointeger(L, -1);
                    }
                    lua_pop(L, 1);
                    lua_getfield(L, itIdx, "hud_variant");
                    if (lua_isinteger(L, -1)) {
                        it->hudVariant = (int)lua_tointeger(L, -1);
                    } else {
                        it->hudVariant = it->index;
                    }
                    lua_pop(L, 1);
                    if (it->id[0] == '\0') {
                        snprintf(it->id, sizeof(it->id), "%s%d", out->keyPrefix, it->index);
                    }
                    if (it->name[0] == '\0') {
                        CopyStr(it->name, sizeof(it->name), it->id);
                    }
                } else {
                    lua_pop(L, 2);
                    FreeCollectibleSet(out);
                    return Fail(err, errSize, "collectibles.%s.items: entries must be strings or tables", keyName);
                }
                lua_pop(L, 1);
                out->itemCount++;
            }
        }
    }
    lua_pop(L, 1);

    out->total = out->itemCount;
    lua_getfield(L, setIdx, "total");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_getfield(L, setIdx, "count");
    }
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0) {
            lua_pop(L, 1);
            FreeCollectibleSet(out);
            return Fail(err, errSize, "collectibles.%s.total: expected non-negative integer", keyName);
        }
        out->total = (u32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    return TRUE;
}

static bool32 ParseCollectiblesTable(lua_State *L, int defIdx, ModCampaignDef *out, char *err, size_t errSize)
{
    lua_getfield(L, defIdx, "collectibles");
    if (lua_isnil(L, -1) || (lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
        lua_pop(L, 1);
        /* Also accept `emeralds = { namespace = ..., count/total = ..., items = ... }` shorthand. */
        lua_getfield(L, defIdx, "emeralds");
        if (lua_istable(L, -1)) {
            out->collectibleSets = (ModCampaignCollectibleSet *)calloc(1, sizeof(ModCampaignCollectibleSet));
            if (out->collectibleSets == NULL) {
                lua_pop(L, 1);
                return Fail(err, errSize, "campaign '%s': out of memory", out->id);
            }
            if (!ParseCollectibleSet(L, lua_absindex(L, -1), "chaos_emeralds", &out->collectibleSets[0], err, errSize)) {
                lua_pop(L, 1);
                return FALSE;
            }
            out->collectibleSetCount = 1;
        }
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return Fail(err, errSize, "campaign '%s': `collectibles` must be a table or false/nil", out->id);
    }
    int tblIdx = lua_absindex(L, -1);
    u32 count = 0;
    lua_pushnil(L);
    while (lua_next(L, tblIdx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
            count++;
        }
        lua_pop(L, 1);
    }
    if (count == 0) {
        lua_pop(L, 1);
        return TRUE;
    }
    out->collectibleSets = (ModCampaignCollectibleSet *)calloc(count, sizeof(ModCampaignCollectibleSet));
    if (out->collectibleSets == NULL) {
        lua_pop(L, 1);
        return Fail(err, errSize, "campaign '%s': out of memory", out->id);
    }
    lua_pushnil(L);
    while (lua_next(L, tblIdx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
            const char *k = lua_tostring(L, -2);
            int valIdx = lua_absindex(L, -1);
            if (!ParseCollectibleSet(L, valIdx, k, &out->collectibleSets[out->collectibleSetCount], err, errSize)) {
                lua_pop(L, 3);
                return FALSE;
            }
            out->collectibleSetCount++;
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ParseOptFnField(lua_State *L, int defIdx, const char *campId, const char *field, int *outRef, char *err, size_t errSize)
{
    *outRef = LUA_NOREF;
    lua_getfield(L, defIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "campaign '%s': `%s` must be a function", campId, field);
        }
        return FALSE;
    }
    *outRef = luaL_ref(L, LUA_REGISTRYINDEX);
    return TRUE;
}

static bool32 Campaign_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    EnsureCampaigns();

    if (id == NULL || id[0] == '\0' || strlen(id) >= MOD_CAMPAIGN_ID_LEN) {
        return Fail(err, errSize, "campaign id '%s': must be 1..63 characters", (id != NULL) ? id : "");
    }
    if (!lua_istable(L, defIdx)) {
        return Fail(err, errSize, "campaign '%s': definition must be a table", id);
    }

    ModCampaignDef parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.onStageCompleteRef = LUA_NOREF;
    parsed.hasAllCollectiblesRef = LUA_NOREF;
    parsed.extraBossUnlockedRef = LUA_NOREF;
    parsed.specialStageSelectUnlockedRef = LUA_NOREF;
    parsed.trueEndingUnlockedRef = LUA_NOREF;
    parsed.defTableRef = LUA_NOREF;
    parsed.ownerMod = ModLua_CurrentMod();
    parsed.used = TRUE;
    CopyStr(parsed.id, sizeof(parsed.id), id);

    if (!ReadOptStrField(L, defIdx, "name", parsed.name, sizeof(parsed.name), err, errSize)
        || !ReadOptStrField(L, defIdx, "description", parsed.description, sizeof(parsed.description), err, errSize)) {
        FreeCampaignData(L, &parsed);
        return FALSE;
    }
    if (parsed.name[0] == '\0') {
        CopyStr(parsed.name, sizeof(parsed.name), id);
    }

    lua_getfield(L, defIdx, "chapters");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        FreeCampaignData(L, &parsed);
        return Fail(err, errSize, "campaign '%s': required field `chapters` must be a non-empty list", id);
    }
    lua_Integer chCount = luaL_len(L, -1);
    if (chCount <= 0) {
        lua_pop(L, 1);
        FreeCampaignData(L, &parsed);
        return Fail(err, errSize, "campaign '%s': `chapters` must have at least one chapter", id);
    }
    parsed.chapters = (ModCampaignChapter *)calloc((size_t)chCount, sizeof(ModCampaignChapter));
    if (parsed.chapters == NULL) {
        lua_pop(L, 1);
        FreeCampaignData(L, &parsed);
        return Fail(err, errSize, "campaign '%s': out of memory", id);
    }
    for (lua_Integer i = 1; i <= chCount; i++) {
        lua_rawgeti(L, -1, i);
        int absIdx = lua_absindex(L, -1);
        if (!ParseChapter(L, absIdx, (int)i, &parsed.chapters[parsed.chapterCount], err, errSize)) {
            lua_pop(L, 2);
            FreeCampaignData(L, &parsed);
            return FALSE;
        }
        parsed.chapterCount++;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);

    if (!ParseCollectiblesTable(L, defIdx, &parsed, err, errSize)
        || !ParseOptFnField(L, defIdx, id, "on_stage_complete", &parsed.onStageCompleteRef, err, errSize)
        || !ParseOptFnField(L, defIdx, id, "has_all_collectibles", &parsed.hasAllCollectiblesRef, err, errSize)
        || !ParseOptFnField(L, defIdx, id, "extra_boss_unlocked", &parsed.extraBossUnlockedRef, err, errSize)
        || !ParseOptFnField(L, defIdx, id, "special_stage_select_unlocked", &parsed.specialStageSelectUnlockedRef, err, errSize)
        || !ParseOptFnField(L, defIdx, id, "true_ending_unlocked", &parsed.trueEndingUnlockedRef, err, errSize)) {
        FreeCampaignData(L, &parsed);
        return FALSE;
    }

    lua_pushvalue(L, defIdx);
    parsed.defTableRef = luaL_ref(L, LUA_REGISTRYINDEX);

    int existing = FindCampaignIndex(id);
    if (existing >= 0) {
        ModCampaignDef *slot = CAMP_AT(existing);
        bool8 wasDisabled = slot->disabled;
        FreeCampaignData(L, slot);
        *slot = parsed;
        slot->disabled = wasDisabled;
        return TRUE;
    }

    ModCampaignDef *slot = (ModCampaignDef *)GrowList_Add(&sCampaigns, err, errSize);
    if (slot == NULL) {
        FreeCampaignData(L, &parsed);
        return FALSE;
    }
    int newIdx = (int)(sCampaigns.count - 1);
    *slot = parsed;
    NameIndex_Put(&sCampaignIndex, slot->id, (u32)newIdx, CampaignNameOf, NULL);

    /* Default active campaign: prefer "vanilla_sa3", else the first enabled campaign. */
    if (sActiveCampaignIdx < 0 || strcmp(id, "vanilla_sa3") == 0) {
        sActiveCampaignIdx = newIdx;
        sActiveChapterIdx = 0;
    }
    return TRUE;
}

static void Campaign_Disable(const char *id)
{
    int idx = FindCampaignIndex(id);
    if (idx < 0) {
        return;
    }
    CAMP_AT(idx)->disabled = TRUE;
    if (sActiveCampaignIdx == idx) {
        sActiveCampaignIdx = -1;
        for (u32 i = 0; i < sCampaigns.count; i++) {
            if (CAMP_AT(i)->used && !CAMP_AT(i)->disabled) {
                sActiveCampaignIdx = (int)i;
                sActiveChapterIdx = 0;
                break;
            }
        }
    }
}

static void Campaign_Facts(lua_State *L, const char *id, int infoIdx)
{
    int idx = FindCampaignIndex(id);
    if (idx < 0) {
        return;
    }
    const ModCampaignDef *c = CAMP_AT(idx);
    lua_pushinteger(L, (lua_Integer)c->chapterCount);
    lua_setfield(L, infoIdx, "chapter_count");
    lua_pushboolean(L, (sActiveCampaignIdx == idx) ? 1 : 0);
    lua_setfield(L, infoIdx, "active");
}

const ContentKind gContentCampaigns = {
    .name = "campaigns",
    .what = "campaign",
    .apply = Campaign_Apply,
    .disable = Campaign_Disable,
    .pushDef = NULL,
    .refs = NULL,
    .numbered = FALSE,
    .defFromStore = FALSE,
    .facts = Campaign_Facts,
};

/* ============================== C Queries & Router ============================== */

void ModCampaign_Reset(void)
{
    EnsureCampaigns();
    lua_State *L = ModLua_State();
    for (u32 i = 0; i < sCampaigns.count; i++) {
        if (CAMP_AT(i)->used) {
            FreeCampaignData(L, CAMP_AT(i));
        }
    }
    GrowList_Clear(&sCampaigns);
    NameIndex_Clear(&sCampaignIndex);
    sActiveCampaignIdx = -1;
    sActiveChapterIdx = 0;
}

int ModCampaign_Count(void)
{
    EnsureCampaigns();
    return (int)sCampaigns.count;
}

const ModCampaignDef *ModCampaign_Get(int index)
{
    EnsureCampaigns();
    return CAMP_OK(index) ? CAMP_AT(index) : NULL;
}

const ModCampaignDef *ModCampaign_Find(const char *id)
{
    int idx = FindCampaignIndex(id);
    return (idx >= 0) ? CAMP_AT(idx) : NULL;
}

bool32 ModCampaign_SetActive(const char *id)
{
    int idx = FindCampaignIndex(id);
    if (idx < 0 || CAMP_AT(idx)->disabled) {
        return FALSE;
    }
    sActiveCampaignIdx = idx;
    sActiveChapterIdx = 0;
    return TRUE;
}

const ModCampaignDef *ModCampaign_GetActive(void)
{
    EnsureCampaigns();
    if (CAMP_OK(sActiveCampaignIdx) && !CAMP_AT(sActiveCampaignIdx)->disabled) {
        return CAMP_AT(sActiveCampaignIdx);
    }
    return NULL;
}

const char *ModCampaign_GetActiveId(void)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    return (c != NULL) ? c->id : NULL;
}

const ModCampaignChapter *ModCampaign_FindChapter(const ModCampaignDef *camp, const char *chapterId)
{
    if (camp == NULL || chapterId == NULL || chapterId[0] == '\0') {
        return NULL;
    }
    for (u32 i = 0; i < camp->chapterCount; i++) {
        if (strcmp(camp->chapters[i].id, chapterId) == 0) {
            return &camp->chapters[i];
        }
    }
    return NULL;
}

bool32 ModCampaign_SetActiveChapter(const char *chapterId)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL || chapterId == NULL) {
        return FALSE;
    }
    for (u32 i = 0; i < c->chapterCount; i++) {
        if (strcmp(c->chapters[i].id, chapterId) == 0) {
            sActiveChapterIdx = (int)i;
            return TRUE;
        }
    }
    return FALSE;
}

const ModCampaignChapter *ModCampaign_GetActiveChapter(void)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL || c->chapterCount == 0) {
        return NULL;
    }
    if (sActiveChapterIdx < 0 || (u32)sActiveChapterIdx >= c->chapterCount) {
        sActiveChapterIdx = 0;
    }
    return &c->chapters[sActiveChapterIdx];
}

bool32 ModCampaign_AdvanceChapter(const char *explicitNextId)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL || c->chapterCount == 0) {
        return FALSE;
    }
    if (explicitNextId != NULL && explicitNextId[0] != '\0') {
        return ModCampaign_SetActiveChapter(explicitNextId);
    }
    const ModCampaignChapter *cur = ModCampaign_GetActiveChapter();
    if (cur != NULL && cur->nextChapter[0] != '\0') {
        return ModCampaign_SetActiveChapter(cur->nextChapter);
    }
    if ((u32)(sActiveChapterIdx + 1) < c->chapterCount) {
        sActiveChapterIdx++;
        return TRUE;
    }
    return FALSE;
}

u8 ModCampaign_ActiveTeamSize(void)
{
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    return (ch != NULL && ch->teamSize == 1) ? 1 : 2;
}

u8 ModCampaign_ActiveBossStyle(void)
{
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    return (ch != NULL) ? ch->bossStyle : MOD_BOSS_STYLE_ARENA;
}

u8 ModCampaign_ActiveHubMode(void)
{
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    return (ch != NULL) ? ch->hubMode : MOD_HUB_MODE_PLAYABLE_STAGE;
}

bool32 ModCampaign_StartingTeam(int *leaderOut, int *partnerOut)
{
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    if (ch != NULL && ch->initialRosterCount > 0) {
        int found[2] = { -1, -1 };
        int nFound = 0;
        for (u32 i = 0; i < ch->initialRosterCount && nFound < 2; i++) {
            int id = ModChar_Find(ch->initialRoster[i]);
            if (id >= 0 && ModChar_IsPlayable(id)) {
                found[nFound++] = id;
            }
        }
        if (nFound > 0) {
            int leader = found[0];
            int partner = (ch->teamSize == 1) ? leader : ((nFound >= 2) ? found[1] : leader);
            if (leaderOut != NULL) {
                *leaderOut = leader;
            }
            if (partnerOut != NULL) {
                *partnerOut = partner;
            }
            return TRUE;
        }
    }
    return ModChar_StartingTeam(leaderOut, partnerOut);
}

static bool32 ParseTransitionTable(lua_State *L, int tblIdx, ModCampaignTransition *out)
{
    memset(out, 0, sizeof(*out));
    if (!lua_istable(L, tblIdx)) {
        return FALSE;
    }

    /* Check explicit `type` field first, then shorthand keys (`next_stage`, `cutscene`, ...). */
    lua_getfield(L, tblIdx, "type");
    const char *kindStr = (lua_type(L, -1) == LUA_TSTRING) ? lua_tostring(L, -1) : NULL;
    if (kindStr != NULL) {
        if (strcmp(kindStr, "next_stage") == 0) {
            out->kind = MOD_TRANSITION_NEXT_STAGE;
        } else if (strcmp(kindStr, "cutscene") == 0) {
            out->kind = MOD_TRANSITION_CUTSCENE;
        } else if (strcmp(kindStr, "return_to_hub") == 0) {
            out->kind = MOD_TRANSITION_RETURN_TO_HUB;
        } else if (strcmp(kindStr, "open_world_map") == 0) {
            out->kind = MOD_TRANSITION_OPEN_WORLD_MAP;
        } else if (strcmp(kindStr, "advance_chapter") == 0) {
            out->kind = MOD_TRANSITION_ADVANCE_CHAPTER;
        } else if (strcmp(kindStr, "evaluate_ending") == 0) {
            out->kind = MOD_TRANSITION_EVALUATE_ENDING;
        }
    }
    lua_pop(L, 1);

    /* Read target fields */
    static const struct {
        const char *key;
        ModTransitionKind kind;
    } kShorthands[] = {
        { "next_stage", MOD_TRANSITION_NEXT_STAGE },
        { "cutscene", MOD_TRANSITION_CUTSCENE },
        { "return_to_hub", MOD_TRANSITION_RETURN_TO_HUB },
        { "open_world_map", MOD_TRANSITION_OPEN_WORLD_MAP },
        { "advance_chapter", MOD_TRANSITION_ADVANCE_CHAPTER },
        { "evaluate_ending", MOD_TRANSITION_EVALUATE_ENDING },
    };
    for (size_t i = 0; i < ARRAY_COUNT(kShorthands); i++) {
        lua_getfield(L, tblIdx, kShorthands[i].key);
        if (!lua_isnil(L, -1) && !(lua_isboolean(L, -1) && !lua_toboolean(L, -1))) {
            if (out->kind == MOD_TRANSITION_NONE) {
                out->kind = kShorthands[i].kind;
            }
            if (lua_type(L, -1) == LUA_TSTRING && out->targetId[0] == '\0') {
                CopyStr(out->targetId, sizeof(out->targetId), lua_tostring(L, -1));
            }
        }
        lua_pop(L, 1);
    }

    if (out->targetId[0] == '\0') {
        static const char *const kTargetKeys[] = { "stage_id", "hub_id", "chapter_id", "cutscene_id", "ending_id", "target" };
        for (size_t i = 0; i < ARRAY_COUNT(kTargetKeys); i++) {
            lua_getfield(L, tblIdx, kTargetKeys[i]);
            if (lua_type(L, -1) == LUA_TSTRING) {
                CopyStr(out->targetId, sizeof(out->targetId), lua_tostring(L, -1));
                lua_pop(L, 1);
                break;
            }
            lua_pop(L, 1);
        }
    }

    lua_getfield(L, tblIdx, "then_goto");
    if (lua_type(L, -1) == LUA_TSTRING) {
        CopyStr(out->thenGoto, sizeof(out->thenGoto), lua_tostring(L, -1));
    }
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "world_id");
    if (lua_type(L, -1) == LUA_TSTRING) {
        CopyStr(out->worldId, sizeof(out->worldId), lua_tostring(L, -1));
    }
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "seamless");
    out->seamless = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "spawn_index");
    if (lua_isinteger(L, -1)) {
        out->spawnIndex = (int)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    return (out->kind != MOD_TRANSITION_NONE);
}

bool32 ModCampaign_OnStageComplete(const ModStageCompleteCtx *ctx, ModCampaignTransition *out)
{
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    const ModCampaignDef *c = ModCampaign_GetActive();
    lua_State *L = ModLua_State();
    if (c == NULL || L == NULL || c->onStageCompleteRef == LUA_NOREF || ctx == NULL) {
        return FALSE;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, c->onStageCompleteRef);
    if (c->defTableRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c->defTableRef);
    } else {
        lua_newtable(L);
    }

    lua_newtable(L);
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    const char *chapterId = (ctx->chapterId != NULL && ctx->chapterId[0] != '\0') ? ctx->chapterId : ((ch != NULL) ? ch->id : "");
    lua_pushstring(L, chapterId);
    lua_setfield(L, -2, "chapter_id");
    lua_pushstring(L, (ctx->worldId != NULL) ? ctx->worldId : "");
    lua_setfield(L, -2, "world_id");
    lua_pushstring(L, (ctx->stageId != NULL) ? ctx->stageId : "");
    lua_setfield(L, -2, "stage_id");
    lua_pushinteger(L, ctx->actIndex);
    lua_setfield(L, -2, "act_index");
    lua_pushboolean(L, ctx->isBoss ? 1 : 0);
    lua_setfield(L, -2, "is_boss");
    lua_pushinteger(L, (lua_Integer)ctx->timeFrames);
    lua_setfield(L, -2, "time");
    lua_pushinteger(L, ctx->rings);
    lua_setfield(L, -2, "rings");
    lua_pushstring(L, (ctx->leaderId != NULL) ? ctx->leaderId : "");
    lua_setfield(L, -2, "leader_id");
    lua_pushstring(L, (ctx->partnerId != NULL) ? ctx->partnerId : "");
    lua_setfield(L, -2, "partner_id");
    lua_pushstring(L, (ctx->outcome != NULL) ? ctx->outcome : "clear");
    lua_setfield(L, -2, "outcome");

    if (!ModLua_PCall(c->ownerMod, 2, 1, "campaign.on_stage_complete")) {
        return FALSE;
    }
    bool32 ok = FALSE;
    if (out != NULL && lua_istable(L, -1)) {
        ok = ParseTransitionTable(L, lua_absindex(L, -1), out);
    }
    lua_pop(L, 1);
    return ok;
}

/* ============================== Campaign Collectibles & Predicates ============================== */

static bool32 CollectibleSetMatches(const ModCampaignCollectibleSet *set, const char *ns)
{
    if (set == NULL || ns == NULL || ns[0] == '\0') {
        return FALSE;
    }
    if (strcmp(set->ns, ns) == 0) {
        return TRUE;
    }
    for (u32 i = 0; i < set->aliasCount; i++) {
        if (set->aliases[i] != NULL && strcmp(set->aliases[i], ns) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

const ModCampaignCollectibleSet *ModCampaign_FindCollectibleSet(const ModCampaignDef *camp, const char *ns)
{
    if (camp == NULL || camp->collectibleSetCount == 0) {
        return NULL;
    }
    const char *target = ns;
    if (target == NULL || target[0] == '\0') {
        const ModCampaignChapter *ch = (camp == ModCampaign_GetActive())
            ? ModCampaign_GetActiveChapter()
            : ((camp->chapterCount > 0) ? &camp->chapters[0] : NULL);
        if (ch != NULL && ch->collectibleNamespace[0] != '\0') {
            target = ch->collectibleNamespace;
        }
    }
    if (target != NULL && target[0] != '\0') {
        for (u32 i = 0; i < camp->collectibleSetCount; i++) {
            if (CollectibleSetMatches(&camp->collectibleSets[i], target)) {
                return &camp->collectibleSets[i];
            }
        }
        return NULL;
    }
    return NULL;
}

const ModCampaignCollectibleSet *ModCampaign_GetActiveCollectibleSet(const char *ns)
{
    return ModCampaign_FindCollectibleSet(ModCampaign_GetActive(), ns);
}

static const char *ResolveCollectibleTarget(const char *ns, const ModCampaignCollectibleSet **outSet)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (outSet != NULL) {
        *outSet = NULL;
    }
    if (c == NULL) {
        if (ns != NULL && ns[0] != '\0') {
            return ns;
        }
        return "chaos_emeralds";
    }
    const ModCampaignCollectibleSet *set = ModCampaign_FindCollectibleSet(c, ns);
    if (set != NULL) {
        if (outSet != NULL) {
            *outSet = set;
        }
        return set->ns;
    }
    if (ns != NULL && ns[0] != '\0') {
        return ns;
    }
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    if (ch != NULL && ch->collectibleNamespace[0] != '\0') {
        return ch->collectibleNamespace;
    }
    return NULL;
}

const char *ModCampaign_ActiveCollectibleNamespace(void)
{
    return ResolveCollectibleTarget(NULL, NULL);
}

static void FormatCollectibleKey(const ModCampaignCollectibleSet *set, const char *canonNs, int index, char *buf, size_t bufSize)
{
    if (set != NULL) {
        for (u32 i = 0; i < set->itemCount; i++) {
            if (set->items[i].index == index && set->items[i].id[0] != '\0') {
                CopyStr(buf, bufSize, set->items[i].id);
                return;
            }
        }
        if (index >= 0 && (u32)index < set->itemCount && set->items[index].id[0] != '\0') {
            CopyStr(buf, bufSize, set->items[index].id);
            return;
        }
        snprintf(buf, bufSize, "%s%d", (set->keyPrefix[0] != '\0') ? set->keyPrefix : "item_", index);
        return;
    }
    if (canonNs != NULL
        && (strcmp(canonNs, "chaos_emeralds") == 0 || strcmp(canonNs, "sa3.emeralds") == 0 || strcmp(canonNs, "emerald") == 0)) {
        snprintf(buf, bufSize, "emerald_%d", index);
    } else {
        snprintf(buf, bufSize, "item_%d", index);
    }
}

static bool32 PushSa3SaveMethod(lua_State *L, const char *methodName)
{
    if (L == NULL) {
        return FALSE;
    }
    lua_getglobal(L, "sa3");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    lua_getfield(L, -1, "save");
    lua_remove(L, -2);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    lua_getfield(L, -1, methodName);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 2);
        return FALSE;
    }
    lua_remove(L, -2);
    return TRUE;
}

static bool32 SaveGetCollectibleBool(lua_State *L, const char *ns, const char *key, bool32 *outOk)
{
    if (outOk != NULL) {
        *outOk = FALSE;
    }
    if (!PushSa3SaveMethod(L, "get_collectible")) {
        return FALSE;
    }
    lua_pushstring(L, ns);
    lua_pushstring(L, key);
    if (!ModLua_PCall(-1, 2, 1, "campaign.get_collectible")) {
        return FALSE;
    }
    bool32 has = FALSE;
    if (lua_isboolean(L, -1)) {
        has = lua_toboolean(L, -1) ? TRUE : FALSE;
    } else if (lua_isnumber(L, -1)) {
        has = (lua_tonumber(L, -1) != 0) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    if (outOk != NULL) {
        *outOk = TRUE;
    }
    return has;
}

static bool32 SaveSetCollectibleBool(lua_State *L, const char *ns, const char *key, bool32 val)
{
    if (!PushSa3SaveMethod(L, "set_collectible")) {
        return FALSE;
    }
    lua_pushstring(L, ns);
    lua_pushstring(L, key);
    lua_pushboolean(L, val ? 1 : 0);
    return ModLua_PCall(-1, 3, 0, "campaign.set_collectible");
}

static bool32 CallCampaignPredicate(const ModCampaignDef *c, int fnRef, const char *dbgName, bool32 passStrArg, const char *strArg,
                                    bool32 *outCalled)
{
    if (outCalled != NULL) {
        *outCalled = FALSE;
    }
    lua_State *L = ModLua_State();
    if (c == NULL || L == NULL || fnRef == LUA_NOREF) {
        return FALSE;
    }
    ModSave_SyncCChangesToLua();

    lua_rawgeti(L, LUA_REGISTRYINDEX, fnRef);
    if (c->defTableRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, c->defTableRef);
    } else {
        lua_newtable(L);
    }
    lua_getglobal(L, "sa3");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "save");
        lua_remove(L, -2);
    } else {
        lua_pop(L, 1);
        lua_pushnil(L);
    }
    int nargs = 2;
    if (passStrArg) {
        if (strArg != NULL && strArg[0] != '\0') {
            lua_pushstring(L, strArg);
        } else {
            lua_pushnil(L);
        }
        nargs = 3;
    }
    if (!ModLua_PCall(c->ownerMod, nargs, 1, dbgName)) {
        return FALSE;
    }
    bool32 result = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    if (outCalled != NULL) {
        *outCalled = TRUE;
    }
    return result;
}

int ModCampaign_CollectibleTotal(const char *ns)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return EMERALD_TOTAL;
    }
    const ModCampaignCollectibleSet *set = ModCampaign_FindCollectibleSet(c, ns);
    if (set != NULL) {
        return (int)set->total;
    }
    return 0;
}

bool32 ModCampaign_HasCollectibleByKey(const char *ns, const char *key)
{
    if (key == NULL || key[0] == '\0') {
        return FALSE;
    }
    const ModCampaignCollectibleSet *set = NULL;
    const char *canonNs = ResolveCollectibleTarget(ns, &set);
    if (canonNs == NULL || canonNs[0] == '\0') {
        return FALSE;
    }
    lua_State *L = ModLua_State();
    bool32 ok = FALSE;
    bool32 has = SaveGetCollectibleBool(L, canonNs, key, &ok);
    if (ok) {
        return has;
    }
    /* Pre-VM fallback for vanilla emerald keys. */
    if (strncmp(key, "emerald_", 8) == 0) {
        int idx = atoi(key + 8);
        return (idx >= 0 && idx < EMERALD_TOTAL) && ((ACTIVE_SAVE_PTR->emeraldMask & (1u << (unsigned)idx)) != 0);
    }
    return FALSE;
}

bool32 ModCampaign_HasCollectible(const char *ns, int index)
{
    if (index < 0) {
        return FALSE;
    }
    const ModCampaignCollectibleSet *set = NULL;
    const char *canonNs = ResolveCollectibleTarget(ns, &set);
    if (canonNs == NULL || canonNs[0] == '\0') {
        return FALSE;
    }
    char key[MOD_CAMPAIGN_ID_LEN];
    FormatCollectibleKey(set, canonNs, index, key, sizeof(key));
    return ModCampaign_HasCollectibleByKey(canonNs, key);
}

bool32 ModCampaign_CollectCollectibleByKey(const char *ns, const char *key)
{
    if (key == NULL || key[0] == '\0') {
        return FALSE;
    }
    const ModCampaignCollectibleSet *set = NULL;
    const char *canonNs = ResolveCollectibleTarget(ns, &set);
    if (canonNs == NULL || canonNs[0] == '\0') {
        return FALSE;
    }
    lua_State *L = ModLua_State();
    bool32 ok = FALSE;
    bool32 already = SaveGetCollectibleBool(L, canonNs, key, &ok);
    if (ok) {
        if (!SaveSetCollectibleBool(L, canonNs, key, TRUE)) {
            return FALSE;
        }
        return !already;
    }
    /* Pre-VM fallback for vanilla emerald keys. */
    if (strncmp(key, "emerald_", 8) == 0) {
        int idx = atoi(key + 8);
        if (idx >= 0 && idx < EMERALD_TOTAL) {
            u8 bit = (u8)(1u << (unsigned)idx);
            bool32 newly = (ACTIVE_SAVE_PTR->emeraldMask & bit) == 0;
            ACTIVE_SAVE_PTR->emeraldMask |= bit;
            return newly;
        }
    }
    return FALSE;
}

bool32 ModCampaign_CollectCollectible(const char *ns, int index)
{
    if (index < 0) {
        return FALSE;
    }
    const ModCampaignCollectibleSet *set = NULL;
    const char *canonNs = ResolveCollectibleTarget(ns, &set);
    if (canonNs == NULL || canonNs[0] == '\0') {
        return FALSE;
    }
    char key[MOD_CAMPAIGN_ID_LEN];
    FormatCollectibleKey(set, canonNs, index, key, sizeof(key));
    return ModCampaign_CollectCollectibleByKey(canonNs, key);
}

int ModCampaign_CountCollectibles(const char *ns)
{
    const ModCampaignCollectibleSet *set = NULL;
    const char *canonNs = ResolveCollectibleTarget(ns, &set);
    if (canonNs == NULL || canonNs[0] == '\0') {
        return 0;
    }
    int total = ModCampaign_CollectibleTotal(canonNs);
    int count = 0;
    if (total > 0) {
        for (int i = 0; i < total; i++) {
            if (ModCampaign_HasCollectible(canonNs, i)) {
                count++;
            }
        }
        return count;
    }
    /* No fixed set total declared: count truthy keys in save.list_collectibles(canonNs). */
    lua_State *L = ModLua_State();
    if (PushSa3SaveMethod(L, "list_collectibles")) {
        lua_pushstring(L, canonNs);
        if (ModLua_PCall(-1, 1, 1, "campaign.list_collectibles")) {
            if (lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2) != 0) {
                    if (lua_isboolean(L, -1) ? lua_toboolean(L, -1) : (lua_isnumber(L, -1) && lua_tonumber(L, -1) != 0)) {
                        count++;
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    return count;
}

u32 ModCampaign_CollectibleMask(const char *ns)
{
    int total = ModCampaign_CollectibleTotal(ns);
    if (total <= 0) {
        return 0;
    }
    if (total > 32) {
        total = 32;
    }
    u32 mask = 0;
    for (int i = 0; i < total; i++) {
        if (ModCampaign_HasCollectible(ns, i)) {
            mask |= (1u << (unsigned)i);
        }
    }
    return mask;
}

bool32 ModCampaign_HasAllCollectibles(const char *ns)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return (ACTIVE_SAVE_PTR->emeraldMask & EMERALD_FOUND_MASK_FULL) == EMERALD_FOUND_MASK_FULL;
    }
    if (c->hasAllCollectiblesRef != LUA_NOREF) {
        bool32 called = FALSE;
        bool32 res = CallCampaignPredicate(c, c->hasAllCollectiblesRef, "campaign.has_all_collectibles", TRUE, ns, &called);
        if (called) {
            return res;
        }
    }
    int total = ModCampaign_CollectibleTotal(ns);
    if (total <= 0) {
        return FALSE;
    }
    for (int i = 0; i < total; i++) {
        if (!ModCampaign_HasCollectible(ns, i)) {
            return FALSE;
        }
    }
    return TRUE;
}

bool32 ModCampaign_HasWorldCollectibleById(const char *worldId)
{
    if (worldId == NULL || worldId[0] == '\0') {
        return FALSE;
    }
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return FALSE;
    }
    const ModCampaignCollectibleSet *set = ModCampaign_FindCollectibleSet(c, NULL);
    if (set == NULL) {
        return FALSE;
    }
    for (u32 i = 0; i < set->itemCount; i++) {
        if (set->items[i].world[0] != '\0' && strcmp(set->items[i].world, worldId) == 0) {
            return ModCampaign_HasCollectibleByKey(set->ns, set->items[i].id);
        }
    }
    return FALSE;
}

bool32 ModCampaign_HasWorldCollectible(int zoneIndex)
{
    if (zoneIndex < 0) {
        return FALSE;
    }
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return (zoneIndex < EMERALD_TOTAL) && ((ACTIVE_SAVE_PTR->emeraldMask & (1u << (unsigned)zoneIndex)) != 0);
    }
    const ModCampaignCollectibleSet *set = ModCampaign_FindCollectibleSet(c, NULL);
    if (set == NULL) {
        return FALSE;
    }
    /* First try matching by world string ID (handles reordered/custom worlds). */
    int wIdx = ModWorld_FindByZone(zoneIndex);
    if (wIdx >= 0) {
        const ModWorldDef *w = ModWorld_Get(wIdx);
        if (w != NULL && w->id[0] != '\0') {
            for (u32 i = 0; i < set->itemCount; i++) {
                if (set->items[i].world[0] != '\0' && strcmp(set->items[i].world, w->id) == 0) {
                    return ModCampaign_HasCollectibleByKey(set->ns, set->items[i].id);
                }
            }
        }
    }
    /* Fallback: match item by 0-based index within the active set. */
    for (u32 i = 0; i < set->itemCount; i++) {
        if (set->items[i].index == zoneIndex) {
            return ModCampaign_HasCollectibleByKey(set->ns, set->items[i].id);
        }
    }
    if ((u32)zoneIndex < set->total) {
        return ModCampaign_HasCollectible(set->ns, zoneIndex);
    }
    return FALSE;
}

bool32 ModCampaign_CheckExtraBossUnlock(const char *leaderId)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        bool32 isSonic = (leaderId != NULL && strcmp(leaderId, "sonic") == 0);
        return isSonic && ((ACTIVE_SAVE_PTR->emeraldMask & EMERALD_FOUND_MASK_FULL) == EMERALD_FOUND_MASK_FULL)
            && (ACTIVE_SAVE_PTR->characterUnlockMask == PLAYABLE_SET_FULL) && ((ACTIVE_SAVE_PTR->progressFlags & 0x10) != 0);
    }
    if (c->extraBossUnlockedRef != LUA_NOREF) {
        bool32 called = FALSE;
        bool32 res = CallCampaignPredicate(c, c->extraBossUnlockedRef, "campaign.extra_boss_unlocked", TRUE, leaderId, &called);
        if (called) {
            return res;
        }
    }
    return FALSE;
}

bool32 ModCampaign_CheckSpecialStageSelectUnlock(void)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return (ACTIVE_SAVE_PTR->emeraldMask & EMERALD_FOUND_MASK_FULL) == EMERALD_FOUND_MASK_FULL;
    }
    if (c->specialStageSelectUnlockedRef != LUA_NOREF) {
        bool32 called = FALSE;
        bool32 res = CallCampaignPredicate(c, c->specialStageSelectUnlockedRef, "campaign.special_stage_select_unlocked", FALSE, NULL,
                                           &called);
        if (called) {
            return res;
        }
    }
    return ModCampaign_HasAllCollectibles(NULL);
}

bool32 ModCampaign_CheckTrueEndingUnlock(void)
{
    const ModCampaignDef *c = ModCampaign_GetActive();
    if (c == NULL) {
        return (ACTIVE_SAVE_PTR->emeraldMask & EMERALD_FOUND_MASK_FULL) == EMERALD_FOUND_MASK_FULL;
    }
    if (c->trueEndingUnlockedRef != LUA_NOREF) {
        bool32 called = FALSE;
        bool32 res = CallCampaignPredicate(c, c->trueEndingUnlockedRef, "campaign.true_ending_unlocked", FALSE, NULL, &called);
        if (called) {
            return res;
        }
    }
    return ModCampaign_HasAllCollectibles(NULL);
}

void ModCampaign_PushCollectibleItemsLua(lua_State *L, const char *ns, bool32 includeCollected)
{
    const ModCampaignCollectibleSet *set = ModCampaign_GetActiveCollectibleSet(ns);
    lua_newtable(L);
    if (set == NULL) {
        return;
    }
    u32 count = (set->itemCount > 0) ? set->itemCount : set->total;
    for (u32 i = 0; i < count; i++) {
        lua_newtable(L);
        char keyBuf[MOD_CAMPAIGN_ID_LEN];
        if (i < set->itemCount) {
            const ModCampaignCollectibleItem *it = &set->items[i];
            CopyStr(keyBuf, sizeof(keyBuf), it->id);
            lua_pushstring(L, it->id);
            lua_setfield(L, -2, "id");
            lua_pushinteger(L, it->index);
            lua_setfield(L, -2, "index");
            lua_pushstring(L, it->name);
            lua_setfield(L, -2, "name");
            if (it->color[0] != '\0') {
                lua_pushstring(L, it->color);
                lua_setfield(L, -2, "color");
            }
            if (it->world[0] != '\0') {
                lua_pushstring(L, it->world);
                lua_setfield(L, -2, "world");
            }
            if (it->sprite[0] != '\0') {
                lua_pushstring(L, it->sprite);
                lua_setfield(L, -2, "sprite");
            }
            lua_pushinteger(L, it->hudVariant);
            lua_setfield(L, -2, "hud_variant");
        } else {
            FormatCollectibleKey(set, set->ns, (int)i, keyBuf, sizeof(keyBuf));
            lua_pushstring(L, keyBuf);
            lua_setfield(L, -2, "id");
            lua_pushinteger(L, (lua_Integer)i);
            lua_setfield(L, -2, "index");
            lua_pushstring(L, keyBuf);
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, (lua_Integer)i);
            lua_setfield(L, -2, "hud_variant");
        }
        if (includeCollected) {
            lua_pushboolean(L, ModCampaign_HasCollectibleByKey(set->ns, keyBuf) ? 1 : 0);
            lua_setfield(L, -2, "collected");
        }
        lua_rawseti(L, -2, (lua_Integer)(i + 1));
    }
}

/* ============================== Lua Bindings ============================== */

static int Campaigns_SetActiveL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.campaigns.set_active");
    const char *id = luaL_checkstring(L, 1);
    bool32 ok = ModCampaign_SetActive(id);
    if (!ok) {
        return luaL_error(L, "sa3.campaigns.set_active: unknown or disabled campaign '%s'", id);
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int Campaigns_GetActiveL(lua_State *L)
{
    const char *id = ModCampaign_GetActiveId();
    if (id == NULL) {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, id);
    }
    return 1;
}

static int Campaigns_GetChapterL(lua_State *L)
{
    const ModCampaignChapter *ch = ModCampaign_GetActiveChapter();
    if (ch == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    lua_pushstring(L, ch->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, ch->name);
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, ch->teamSize);
    lua_setfield(L, -2, "team_size");
    lua_pushstring(L, (ch->bossStyle == MOD_BOSS_STYLE_AUTORUN) ? "autorun" : "arena");
    lua_setfield(L, -2, "boss_style");
    lua_pushstring(L, (ch->hubMode == MOD_HUB_MODE_LINEAR) ? "linear"
                       : (ch->hubMode == MOD_HUB_MODE_WORLD_MAP) ? "world_map"
                                                                  : "playable_stage");
    lua_setfield(L, -2, "hub_mode");
    if (ch->overworldHub[0] != '\0') {
        lua_pushstring(L, ch->overworldHub);
        lua_setfield(L, -2, "overworld_hub");
    }
    if (ch->collectibleNamespace[0] != '\0') {
        lua_pushstring(L, ch->collectibleNamespace);
        lua_setfield(L, -2, "collectible_namespace");
    }
    return 1;
}

static int Campaigns_SetChapterL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.campaigns.set_chapter");
    const char *chapterId = luaL_checkstring(L, 1);
    lua_pushboolean(L, ModCampaign_SetActiveChapter(chapterId) ? 1 : 0);
    return 1;
}

static int Campaigns_AdvanceChapterL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.campaigns.advance_chapter");
    const char *nextId = luaL_optstring(L, 1, NULL);
    lua_pushboolean(L, ModCampaign_AdvanceChapter(nextId) ? 1 : 0);
    return 1;
}

static int Campaigns_StartingTeamL(lua_State *L)
{
    int leader = -1, partner = -1;
    if (!ModCampaign_StartingTeam(&leader, &partner)) {
        lua_pushnil(L);
        lua_pushnil(L);
        return 2;
    }
    const ModCharDef *ld = ModChar_Get(leader);
    const ModCharDef *pt = ModChar_Get(partner);
    lua_pushstring(L, (ld != NULL) ? ld->id : "");
    lua_pushstring(L, (pt != NULL) ? pt->id : "");
    return 2;
}

static int Campaigns_GetCollectiblesL(lua_State *L)
{
    const char *ns = luaL_optstring(L, 1, NULL);
    const ModCampaignCollectibleSet *set = ModCampaign_GetActiveCollectibleSet(ns);
    if (set == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    lua_pushstring(L, set->ns);
    lua_setfield(L, -2, "namespace");
    lua_pushstring(L, set->keyPrefix);
    lua_setfield(L, -2, "key_prefix");
    lua_pushinteger(L, (lua_Integer)set->total);
    lua_setfield(L, -2, "total");
    ModCampaign_PushCollectibleItemsLua(L, set->ns, TRUE);
    lua_setfield(L, -2, "items");
    return 1;
}

static int Campaigns_HasAllCollectiblesL(lua_State *L)
{
    const char *ns = luaL_optstring(L, 1, NULL);
    lua_pushboolean(L, ModCampaign_HasAllCollectibles(ns) ? 1 : 0);
    return 1;
}

static int Campaigns_CheckExtraBossUnlockL(lua_State *L)
{
    const char *leaderId = luaL_optstring(L, 1, NULL);
    lua_pushboolean(L, ModCampaign_CheckExtraBossUnlock(leaderId) ? 1 : 0);
    return 1;
}

static int Campaigns_CheckSpecialStageSelectUnlockL(lua_State *L)
{
    lua_pushboolean(L, ModCampaign_CheckSpecialStageSelectUnlock() ? 1 : 0);
    return 1;
}

static int Campaigns_CheckTrueEndingUnlockL(lua_State *L)
{
    lua_pushboolean(L, ModCampaign_CheckTrueEndingUnlock() ? 1 : 0);
    return 1;
}

void ModCampaign_Install(lua_State *L)
{
    EnsureCampaigns();
    /* stack top: sa3 table */
    static const luaL_Reg kCampaigns[] = {
        { "set_active", Campaigns_SetActiveL },
        { "get_active", Campaigns_GetActiveL },
        { "get_chapter", Campaigns_GetChapterL },
        { "set_chapter", Campaigns_SetChapterL },
        { "advance_chapter", Campaigns_AdvanceChapterL },
        { "starting_team", Campaigns_StartingTeamL },
        { "get_collectibles", Campaigns_GetCollectiblesL },
        { "has_all_collectibles", Campaigns_HasAllCollectiblesL },
        { "check_extra_boss_unlock", Campaigns_CheckExtraBossUnlockL },
        { "check_special_stage_select_unlock", Campaigns_CheckSpecialStageSelectUnlockL },
        { "check_true_ending_unlock", Campaigns_CheckTrueEndingUnlockL },
        { NULL, NULL },
    };
    luaL_newlib(L, kCampaigns);
    Content_InstallVerbs(L, -1, &gContentCampaigns);
    lua_setfield(L, -2, "campaigns");
}
