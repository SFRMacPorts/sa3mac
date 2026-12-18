#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "game/save.h"
#include "lauxlib.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_endings.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_save.h"

/*
 * Endings & Credits Registries (Phase 6B; sa3.endings, sa3.credits).
 *
 * Strictly OS-agnostic C99 (Rule W7).
 */

static GrowList sEndings; /* ModEndingDef */
static NameIndex sEndingIndex;
static GrowList sCredits; /* ModCreditsDef */
static NameIndex sCreditsIndex;
static bool8 sEndingsReady = FALSE;

#define ENDING_AT(i) GROW_LIST_AT(&sEndings, ModEndingDef, (i))
#define ENDING_OK(i) ((i) >= 0 && (u32)(i) < sEndings.count && ENDING_AT(i)->used)

#define CREDITS_AT(i) GROW_LIST_AT(&sCredits, ModCreditsDef, (i))
#define CREDITS_OK(i) ((i) >= 0 && (u32)(i) < sCredits.count && CREDITS_AT(i)->used)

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

static bool32 Fail(char *err, size_t errSize, const char *fmt, const char *arg)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, arg);
    }
    return FALSE;
}

static bool32 ReadOptStr(lua_State *L, int tblIdx, const char *field, char *out, size_t outSize, char *err, size_t errSize)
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

static const char *EndingNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sEndings.count) ? ENDING_AT(i)->id : "";
}

static const char *CreditsNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sCredits.count) ? CREDITS_AT(i)->id : "";
}

static void FreezeEndings(void)
{
    GrowList_Freeze(&sEndings);
    GrowList_Freeze(&sCredits);
}

static void UnfreezeEndings(void)
{
    sEndings.frozen = FALSE;
    sCredits.frozen = FALSE;
}

static void EnsureEndings(void)
{
    if (sEndingsReady) {
        return;
    }
    sEndingsReady = TRUE;
    GrowList_Init(&sEndings, sizeof(ModEndingDef), GROW_LIST_CEILING, "endings");
    NameIndex_Init(&sEndingIndex);
    GrowList_Init(&sCredits, sizeof(ModCreditsDef), GROW_LIST_CEILING, "credits");
    NameIndex_Init(&sCreditsIndex);
    ModLimits_RegisterFreeze(FreezeEndings, UnfreezeEndings);
}

static int FindEndingIdx(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureEndings();
    int idx = (int)NameIndex_Get(&sEndingIndex, id, EndingNameOf, NULL);
    return ENDING_OK(idx) ? idx : -1;
}

static int FindCreditsIdx(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureEndings();
    int idx = (int)NameIndex_Get(&sCreditsIndex, id, CreditsNameOf, NULL);
    return CREDITS_OK(idx) ? idx : -1;
}

/* ============================== sa3.endings ContentKind ============================== */

static bool32 Ending_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    EnsureEndings();

    if (id == NULL || id[0] == '\0' || strlen(id) >= MOD_ENDING_ID_LEN) {
        return Fail(err, errSize, "ending id '%s': must be 1..63 characters", (id != NULL) ? id : "");
    }
    if (!lua_istable(L, defIdx)) {
        return Fail(err, errSize, "ending '%s': definition must be a table", id);
    }

    ModEndingDef parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.ownerMod = ModLua_CurrentMod();
    parsed.conditionRef = LUA_NOREF;
    parsed.used = TRUE;
    CopyStr(parsed.id, sizeof(parsed.id), id);
    CopyStr(parsed.nextScreen, sizeof(parsed.nextScreen), "title");

    lua_getfield(L, defIdx, "priority");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            lua_pop(L, 1);
            return Fail(err, errSize, "ending '%s': priority must be an integer", id);
        }
        parsed.priority = (int)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    if (!ReadOptStr(L, defIdx, "cutscene", parsed.cutscene, sizeof(parsed.cutscene), err, errSize)
        || !ReadOptStr(L, defIdx, "credits", parsed.credits, sizeof(parsed.credits), err, errSize)
        || !ReadOptStr(L, defIdx, "screen", parsed.screen, sizeof(parsed.screen), err, errSize)) {
        return FALSE;
    }
    if (parsed.credits[0] == '\0') {
        if (!ReadOptStr(L, defIdx, "credits_id", parsed.credits, sizeof(parsed.credits), err, errSize)) {
            return FALSE;
        }
    }

    lua_getfield(L, defIdx, "screen_mode");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            lua_pop(L, 1);
            return Fail(err, errSize, "ending '%s': screen_mode must be an integer", id);
        }
        parsed.screenMode = (int)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    char nextBuf[MOD_ENDING_ID_LEN];
    if (!ReadOptStr(L, defIdx, "next_screen", nextBuf, sizeof(nextBuf), err, errSize)) {
        return FALSE;
    }
    if (nextBuf[0] != '\0') {
        CopyStr(parsed.nextScreen, sizeof(parsed.nextScreen), nextBuf);
    }

    lua_getfield(L, defIdx, "condition");
    if (!lua_isnil(L, -1)) {
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            return Fail(err, errSize, "ending '%s': condition must be a function(save, ctx)", id);
        }
        parsed.conditionRef = luaL_ref(L, LUA_REGISTRYINDEX);
    } else {
        lua_pop(L, 1);
    }

    int existing = FindEndingIdx(id);
    if (existing >= 0) {
        ModEndingDef *slot = ENDING_AT(existing);
        bool8 wasDisabled = slot->disabled;
        if (slot->conditionRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, slot->conditionRef);
        }
        *slot = parsed;
        slot->disabled = wasDisabled;
        return TRUE;
    }

    ModEndingDef *slot = (ModEndingDef *)GrowList_Add(&sEndings, err, errSize);
    if (slot == NULL) {
        if (parsed.conditionRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, parsed.conditionRef);
        }
        return FALSE;
    }
    int newIdx = (int)(sEndings.count - 1);
    *slot = parsed;
    NameIndex_Put(&sEndingIndex, slot->id, (u32)newIdx, EndingNameOf, NULL);
    return TRUE;
}

static void Ending_Disable(const char *id)
{
    int idx = FindEndingIdx(id);
    if (idx >= 0) {
        ENDING_AT(idx)->disabled = TRUE;
    }
}

static void Ending_Refs(lua_State *L, const char *id, int defIdx, ContentRefFn fn, void *ud)
{
    (void)L;
    (void)defIdx;
    int idx = FindEndingIdx(id);
    if (idx < 0 || fn == NULL) {
        return;
    }
    const ModEndingDef *e = ENDING_AT(idx);
    if (e->cutscene[0] != '\0') {
        fn(ud, "cutscenes", e->cutscene, "cutscene");
    }
    if (e->credits[0] != '\0') {
        fn(ud, "credits", e->credits, "credits");
    }
    if (e->screen[0] != '\0') {
        fn(ud, "screens", e->screen, "screen");
    }
}

static void Ending_Facts(lua_State *L, const char *id, int infoIdx)
{
    int idx = FindEndingIdx(id);
    if (idx < 0) {
        return;
    }
    const ModEndingDef *e = ENDING_AT(idx);
    lua_pushinteger(L, e->priority);
    lua_setfield(L, infoIdx, "priority");
    if (e->cutscene[0] != '\0') {
        lua_pushstring(L, e->cutscene);
        lua_setfield(L, infoIdx, "cutscene");
    }
    if (e->credits[0] != '\0') {
        lua_pushstring(L, e->credits);
        lua_setfield(L, infoIdx, "credits");
    }
    if (e->screen[0] != '\0') {
        lua_pushstring(L, e->screen);
        lua_setfield(L, infoIdx, "screen");
        lua_pushinteger(L, e->screenMode);
        lua_setfield(L, infoIdx, "screen_mode");
    }
}

const ContentKind gContentEndings = {
    .name = "endings",
    .what = "ending",
    .apply = Ending_Apply,
    .disable = Ending_Disable,
    .pushDef = NULL,
    .refs = Ending_Refs,
    .numbered = FALSE,
    .defFromStore = FALSE,
    .facts = Ending_Facts,
};

/* ============================== sa3.credits ContentKind ============================== */

static bool32 Credits_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    EnsureEndings();

    if (id == NULL || id[0] == '\0' || strlen(id) >= MOD_ENDING_ID_LEN) {
        return Fail(err, errSize, "credits id '%s': must be 1..63 characters", (id != NULL) ? id : "");
    }
    if (!lua_istable(L, defIdx)) {
        return Fail(err, errSize, "credits '%s': definition must be a table", id);
    }

    ModCreditsDef parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.ownerMod = ModLua_CurrentMod();
    parsed.scrollSpeed = 0.5f;
    parsed.showCharacters = TRUE;
    parsed.used = TRUE;
    CopyStr(parsed.id, sizeof(parsed.id), id);
    CopyStr(parsed.nextScreen, sizeof(parsed.nextScreen), "title");

    if (!ReadOptStr(L, defIdx, "music", parsed.music, sizeof(parsed.music), err, errSize)
        || !ReadOptStr(L, defIdx, "screen", parsed.screen, sizeof(parsed.screen), err, errSize)) {
        return FALSE;
    }
    char nextBuf[MOD_ENDING_ID_LEN];
    if (!ReadOptStr(L, defIdx, "next_screen", nextBuf, sizeof(nextBuf), err, errSize)) {
        return FALSE;
    }
    if (nextBuf[0] != '\0') {
        CopyStr(parsed.nextScreen, sizeof(parsed.nextScreen), nextBuf);
    }

    lua_getfield(L, defIdx, "scroll_speed");
    if (!lua_isnil(L, -1)) {
        if (!lua_isnumber(L, -1)) {
            lua_pop(L, 1);
            return Fail(err, errSize, "credits '%s': scroll_speed must be a number", id);
        }
        parsed.scrollSpeed = (f32)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "show_characters");
    if (!lua_isnil(L, -1)) {
        parsed.showCharacters = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    int existing = FindCreditsIdx(id);
    if (existing >= 0) {
        ModCreditsDef *slot = CREDITS_AT(existing);
        bool8 wasDisabled = slot->disabled;
        *slot = parsed;
        slot->disabled = wasDisabled;
        return TRUE;
    }

    ModCreditsDef *slot = (ModCreditsDef *)GrowList_Add(&sCredits, err, errSize);
    if (slot == NULL) {
        return FALSE;
    }
    int newIdx = (int)(sCredits.count - 1);
    *slot = parsed;
    NameIndex_Put(&sCreditsIndex, slot->id, (u32)newIdx, CreditsNameOf, NULL);
    return TRUE;
}

static void Credits_Disable(const char *id)
{
    int idx = FindCreditsIdx(id);
    if (idx >= 0) {
        CREDITS_AT(idx)->disabled = TRUE;
    }
}

const ContentKind gContentCredits = {
    .name = "credits",
    .what = "credits",
    .apply = Credits_Apply,
    .disable = Credits_Disable,
    .pushDef = NULL,
    .refs = NULL,
    .numbered = FALSE,
    .defFromStore = FALSE,
    .facts = NULL,
};

/* ============================== Runtime Evaluation & Trigger ============================== */

void ModEndings_Reset(void)
{
    EnsureEndings();
    lua_State *L = ModLua_State();
    for (u32 i = 0; i < sEndings.count; i++) {
        if (ENDING_AT(i)->used && ENDING_AT(i)->conditionRef != LUA_NOREF) {
            if (L != NULL) {
                luaL_unref(L, LUA_REGISTRYINDEX, ENDING_AT(i)->conditionRef);
            }
            ENDING_AT(i)->conditionRef = LUA_NOREF;
        }
    }
    GrowList_Clear(&sEndings);
    NameIndex_Clear(&sEndingIndex);
    GrowList_Clear(&sCredits);
    NameIndex_Clear(&sCreditsIndex);
}

int ModEndings_Count(void)
{
    EnsureEndings();
    return (int)sEndings.count;
}

const ModEndingDef *ModEndings_Get(int index)
{
    EnsureEndings();
    return ENDING_OK(index) ? ENDING_AT(index) : NULL;
}

const ModEndingDef *ModEndings_Find(const char *id)
{
    int idx = FindEndingIdx(id);
    return (idx >= 0) ? ENDING_AT(idx) : NULL;
}

int ModCredits_Count(void)
{
    EnsureEndings();
    return (int)sCredits.count;
}

const ModCreditsDef *ModCredits_Get(int index)
{
    EnsureEndings();
    return CREDITS_OK(index) ? CREDITS_AT(index) : NULL;
}

const ModCreditsDef *ModCredits_Find(const char *id)
{
    int idx = FindCreditsIdx(id);
    return (idx >= 0) ? CREDITS_AT(idx) : NULL;
}

typedef struct {
    int idx;
    int priority;
} EndingOrder;

static int CompareEndingOrder(const void *a, const void *b)
{
    const EndingOrder *ea = (const EndingOrder *)a;
    const EndingOrder *eb = (const EndingOrder *)b;
    if (eb->priority != ea->priority) {
        return (eb->priority > ea->priority) ? 1 : -1;
    }
    return ea->idx - eb->idx;
}

static const char *EvaluateWithCtxIndex(lua_State *L, int ctxAbsIdx)
{
    EnsureEndings();
    if (sEndings.count == 0) {
        return NULL;
    }

    EndingOrder *order = (EndingOrder *)malloc(sEndings.count * sizeof(EndingOrder));
    if (order == NULL) {
        return NULL;
    }
    size_t n = 0;
    for (u32 i = 0; i < sEndings.count; i++) {
        if (ENDING_AT(i)->used && !ENDING_AT(i)->disabled) {
            order[n].idx = (int)i;
            order[n].priority = ENDING_AT(i)->priority;
            n++;
        }
    }
    if (n > 1) {
        qsort(order, n, sizeof(EndingOrder), CompareEndingOrder);
    }

    const char *winner = NULL;
    for (size_t i = 0; i < n; i++) {
        const ModEndingDef *e = ENDING_AT(order[i].idx);
        if (e->conditionRef == LUA_NOREF) {
            winner = e->id;
            break;
        }
        if (L == NULL) {
            continue;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->conditionRef);
        ModSave_PushSaveHandle(L, ACTIVE_SAVE_PTR);
        if (ctxAbsIdx > 0) {
            lua_pushvalue(L, ctxAbsIdx);
        } else {
            lua_newtable(L);
        }
        bool32 ok = ModLua_PCall(e->ownerMod, 2, 1, "ending.condition");
        ModSave_EndSaveScope();
        if (ok) {
            bool32 matched = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
            if (matched) {
                winner = e->id;
                break;
            }
        }
    }

    free(order);
    return winner;
}

const char *ModEndings_EvaluateForEnding(const char *campaignId, const char *leaderId, const char *partnerId,
                                         const char *endingKind, int levelId)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return EvaluateWithCtxIndex(NULL, 0);
    }
    lua_newtable(L);
    if (campaignId != NULL && campaignId[0] != '\0') {
        lua_pushstring(L, campaignId);
        lua_setfield(L, -2, "campaign_id");
    }
    if (leaderId != NULL && leaderId[0] != '\0') {
        lua_pushstring(L, leaderId);
        lua_setfield(L, -2, "leader_id");
    }
    if (partnerId != NULL && partnerId[0] != '\0') {
        lua_pushstring(L, partnerId);
        lua_setfield(L, -2, "partner_id");
    }
    if (endingKind != NULL && endingKind[0] != '\0') {
        lua_pushstring(L, endingKind);
        lua_setfield(L, -2, "ending_kind");
    }
    if (levelId >= 0) {
        lua_pushinteger(L, levelId);
        lua_setfield(L, -2, "level_id");
    }
    const char *winner = EvaluateWithCtxIndex(L, lua_absindex(L, -1));
    lua_pop(L, 1);
    return winner;
}

const char *ModEndings_Evaluate(const char *campaignId, const char *leaderId, const char *partnerId)
{
    return ModEndings_EvaluateForEnding(campaignId, leaderId, partnerId, NULL, -1);
}

bool32 ModCredits_Open(const char *id)
{
    const ModCreditsDef *cr = ModCredits_Find(id);
    if (cr == NULL || cr->disabled) {
        return FALSE;
    }
    const char *screenId = (cr->screen[0] != '\0') ? cr->screen : "credits";
    lua_State *L = ModLua_State();
    if (L != NULL) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, cr->id);
        lua_setfield(L, -2, "id");
        lua_pushstring(L, cr->id);
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, 0);
        lua_setfield(L, -2, "mode_id");
        int paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        return (ModLuaScreens_Open(screenId, paramsRef, 0x1000U, NULL) != NULL) ? TRUE : FALSE;
    }
    return (ModLuaScreens_OpenSimple(screenId, cr->id, 0, 0x1000, NULL) != NULL) ? TRUE : FALSE;
}

static int OnEndingCutsceneCompleteL(lua_State *L)
{
    const char *creditsId = lua_tostring(L, lua_upvalueindex(1));
    const char *nextScreen = lua_tostring(L, lua_upvalueindex(2));
    if (creditsId != NULL && creditsId[0] != '\0' && ModCredits_Open(creditsId)) {
        return 0;
    }
    if (nextScreen != NULL && nextScreen[0] != '\0' && ModLuaScreens_Has(nextScreen)) {
        ModLuaScreens_OpenSimple(nextScreen, "", 0, 0x1000, NULL);
    }
    return 0;
}

bool32 ModEndings_Trigger(const char *id)
{
    const ModEndingDef *e = ModEndings_Find(id);
    if (e == NULL || e->disabled) {
        return FALSE;
    }

    if (e->screen[0] != '\0' && ModLuaScreens_Has(e->screen)) {
        lua_State *L = ModLua_State();
        int paramsRef = LUA_NOREF;
        if (L != NULL) {
            lua_createtable(L, 0, 5);
            lua_pushinteger(L, e->screenMode);
            lua_setfield(L, -2, "mode");
            lua_pushinteger(L, e->screenMode);
            lua_setfield(L, -2, "mode_id");
            lua_pushstring(L, e->id);
            lua_setfield(L, -2, "ending_id");
            if (e->credits[0] != '\0') {
                lua_pushstring(L, e->credits);
                lua_setfield(L, -2, "credits_id");
            }
            if (e->nextScreen[0] != '\0') {
                lua_pushstring(L, e->nextScreen);
                lua_setfield(L, -2, "next_screen");
            }
            paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }
        ModEvent_Screen("ending");
        return (ModLuaScreens_Open(e->screen, paramsRef, 0x100U, NULL) != NULL) ? TRUE : FALSE;
    }

    if (e->cutscene[0] != '\0' && ModCutscenes_Has(e->cutscene)) {
        lua_State *L = ModLua_State();
        int optsRef = LUA_NOREF;
        if (L != NULL) {
            lua_newtable(L);
            lua_pushstring(L, e->credits);
            lua_pushstring(L, e->nextScreen);
            lua_pushcclosure(L, OnEndingCutsceneCompleteL, 2);
            lua_setfield(L, -2, "on_complete");
            optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }
        return ModCutscenes_PlayFullscreen(e->cutscene, optsRef);
    }

    if (e->credits[0] != '\0') {
        return ModCredits_Open(e->credits);
    }

    if (e->nextScreen[0] != '\0' && ModLuaScreens_Has(e->nextScreen)) {
        return (ModLuaScreens_OpenSimple(e->nextScreen, "", 0, 0x1000, NULL) != NULL) ? TRUE : FALSE;
    }

    return TRUE;
}

bool32 ModEndings_TriggerBest(const char *campaignId, const char *leaderId, const char *partnerId)
{
    const char *winner = ModEndings_Evaluate(campaignId, leaderId, partnerId);
    if (winner == NULL) {
        return FALSE;
    }
    return ModEndings_Trigger(winner);
}

bool32 ModEndings_TriggerBestForEnding(const char *campaignId, const char *leaderId, const char *partnerId,
                                       const char *endingKind, int levelId)
{
    const char *winner = ModEndings_EvaluateForEnding(campaignId, leaderId, partnerId, endingKind, levelId);
    if (winner == NULL) {
        return FALSE;
    }
    return ModEndings_Trigger(winner);
}

/* ============================== Lua Bindings ============================== */

static int Endings_EvaluateL(lua_State *L)
{
    int ctxIdx = lua_istable(L, 1) ? 1 : 0;
    const char *winner = EvaluateWithCtxIndex(L, ctxIdx);
    if (winner == NULL) {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, winner);
    }
    return 1;
}

static int Endings_TriggerL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.endings.trigger");
    const char *id = luaL_checkstring(L, 1);
    lua_pushboolean(L, ModEndings_Trigger(id) ? 1 : 0);
    return 1;
}

static int Endings_TriggerBestL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.endings.trigger_best");
    int ctxIdx = lua_istable(L, 1) ? 1 : 0;
    const char *winner = EvaluateWithCtxIndex(L, ctxIdx);
    if (winner == NULL) {
        lua_pushnil(L);
        return 1;
    }
    bool32 ok = ModEndings_Trigger(winner);
    if (ok) {
        lua_pushstring(L, winner);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Credits_OpenL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.credits.open");
    const char *id = luaL_checkstring(L, 1);
    lua_pushboolean(L, ModCredits_Open(id) ? 1 : 0);
    return 1;
}

void ModEndings_Install(lua_State *L)
{
    EnsureEndings();
    /* stack top: sa3 table */
    static const luaL_Reg kEndings[] = {
        { "evaluate", Endings_EvaluateL },
        { "trigger", Endings_TriggerL },
        { "trigger_best", Endings_TriggerBestL },
        { NULL, NULL },
    };
    luaL_newlib(L, kEndings);
    Content_InstallVerbs(L, -1, &gContentEndings);
    lua_setfield(L, -2, "endings");

    static const luaL_Reg kCredits[] = {
        { "open", Credits_OpenL },
        { NULL, NULL },
    };
    luaL_newlib(L, kCredits);
    Content_InstallVerbs(L, -1, &gContentCredits);
    lua_setfield(L, -2, "credits");
}
