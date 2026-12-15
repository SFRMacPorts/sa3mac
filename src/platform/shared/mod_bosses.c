#include "mod_bosses_internal.h"

/*
 * Lua Bosses Runtime & Autorunner Primitives (Steps 4B-3a + 4B-3e).
 *
 * Strictly OS-agnostic C99 (Rule W7).
 * - `sa3.bosses`: Rule 13 registry with all 7 verbs (`add`, `overwrite`, `replace`,
 *   `disable`, `get`, `list`, `info`) plus run-time `spawn`, `active`, `count`,
 *   `set_loop_region`, `clear_loop_region`, `get_loop_region`, `get_autorun_state`.
 * - Split modules:
 *     mod_bosses.c         - registry, Rule 13 verbs, spawning, install & reset
 *     mod_bosses_parts.c   - active boss tracking, collision/arena helpers & BossPart
 *     mod_bosses_methods.c - Boss instance methods (`sa3.boss_self`)
 *     mod_bosses_runtime.c - Task_LuaBoss lifecycle, loop region & MP/inspection API
 */

/* Registry state */
static GrowList sBossReg;
static NameIndex sBossIndex;
static bool8 sBossRegReady = FALSE;
static lua_State *sBossVm = NULL;
static u32 sNextBossGen = 1;

/* ============================== Registry helpers ============================== */

static const char *BossEntryIdOf(void *ud, u32 i)
{
    (void)ud;
    if (i >= sBossReg.count) {
        return "";
    }
    return GROW_LIST_AT(&sBossReg, BossEntry, i)->id;
}

static void BossFreeze(void)
{
    GrowList_Freeze(&sBossReg);
}

static void BossUnfreeze(void)
{
    sBossReg.frozen = FALSE;
}

static void BossRegInit(void)
{
    if (sBossRegReady) {
        return;
    }
    GrowList_Init(&sBossReg, sizeof(BossEntry), GROW_LIST_CEILING, "bosses");
    NameIndex_Init(&sBossIndex);
    ModLimits_RegisterFreeze(BossFreeze, BossUnfreeze);
    sBossRegReady = TRUE;
}

static BossEntry *BossFindEntry(const char *id)
{
    s32 idx;
    if (!sBossRegReady || id == NULL || id[0] == '\0') {
        return NULL;
    }
    idx = NameIndex_Get(&sBossIndex, id, BossEntryIdOf, NULL);
    if (idx < 0 || (u32)idx >= sBossReg.count) {
        return NULL;
    }
    return GROW_LIST_AT(&sBossReg, BossEntry, (u32)idx);
}

static void BossRecordChange(BossEntry *e, const char *path, s32 folder)
{
    for (int i = 0; i < e->changeCount; i++) {
        if (strcmp(e->changes[i].path, path) == 0) {
            if (e->changes[i].folder != folder && e->changes[i].folder >= 0) {
                ModLua_LogLevel(ModLua_CurrentMod(), MOD_LOG_INFO,
                                "boss '%s' field '%s' changed by both '%s' and '%s' ('%s' wins)",
                                e->id, path, Content_FolderName(e->changes[i].folder),
                                Content_FolderName(folder), Content_FolderName(folder));
            }
            e->changes[i].folder = folder;
            return;
        }
    }
    if (e->changeCount >= e->changeCap) {
        int newCap = (e->changeCap == 0) ? 8 : e->changeCap * 2;
        BossChange *grown = (BossChange *)realloc(e->changes, (size_t)newCap * sizeof(BossChange));
        if (grown == NULL) {
            return;
        }
        e->changes = grown;
        e->changeCap = newCap;
    }
    snprintf(e->changes[e->changeCount].path, sizeof(e->changes[e->changeCount].path), "%s", path);
    e->changes[e->changeCount].folder = folder;
    e->changeCount++;
}

/* Deep copy table (preserves functions & primitives). Leaves copy on top of stack. */
static void DeepCopyValue(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) != LUA_TTABLE || depth >= BOSS_MERGE_DEPTH) {
        lua_pushvalue(L, idx);
        return;
    }
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        DeepCopyValue(L, -2, depth + 1);
        DeepCopyValue(L, -2, depth + 1);
        lua_rawset(L, -5);
        lua_pop(L, 1);
    }
}

static bool32 IsSequenceTable(lua_State *L, int idx)
{
    lua_Integer n = 0;
    lua_Integer maxI = 0;
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) != LUA_TTABLE) {
        return FALSE;
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pop(L, 1);
        if (!lua_isinteger(L, -1)) {
            lua_pop(L, 1);
            return FALSE;
        }
        {
            lua_Integer k = lua_tointeger(L, -1);
            if (k < 1) {
                lua_pop(L, 1);
                return FALSE;
            }
            if (k > maxI) {
                maxI = k;
            }
            n++;
        }
    }
    return (n > 0 && n == maxI);
}

static void DeepMergeTable(lua_State *L, BossEntry *e, int dstIdx, int srcIdx, const char *prefix, s32 folder, int depth)
{
    dstIdx = lua_absindex(L, dstIdx);
    srcIdx = lua_absindex(L, srcIdx);
    if (depth >= BOSS_MERGE_DEPTH) {
        return;
    }
    lua_pushnil(L);
    while (lua_next(L, srcIdx) != 0) {
        char pathBuf[BOSS_PATH_MAX];
        int keyIdx = lua_absindex(L, -2);
        int valIdx = lua_absindex(L, -1);

        if (lua_type(L, keyIdx) == LUA_TSTRING) {
            const char *k = lua_tostring(L, keyIdx);
            if (prefix[0] != '\0') {
                snprintf(pathBuf, sizeof(pathBuf), "%s.%s", prefix, k);
            } else {
                snprintf(pathBuf, sizeof(pathBuf), "%s", k);
            }
        } else if (lua_isinteger(L, keyIdx)) {
            snprintf(pathBuf, sizeof(pathBuf), "%s[%lld]", prefix, (long long)lua_tointeger(L, keyIdx));
        } else {
            snprintf(pathBuf, sizeof(pathBuf), "%s", prefix);
        }

        if (Content_IsNone(L, valIdx)) {
            lua_pushvalue(L, keyIdx);
            lua_pushnil(L);
            lua_rawset(L, dstIdx);
            BossRecordChange(e, pathBuf, folder);
        } else if (lua_type(L, valIdx) == LUA_TTABLE && !IsSequenceTable(L, valIdx)) {
            lua_pushvalue(L, keyIdx);
            lua_rawget(L, dstIdx);
            if (lua_type(L, -1) == LUA_TTABLE) {
                DeepMergeTable(L, e, -1, valIdx, pathBuf, folder, depth + 1);
                lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
                lua_pushvalue(L, keyIdx);
                DeepCopyValue(L, valIdx, depth + 1);
                lua_rawset(L, dstIdx);
                BossRecordChange(e, pathBuf, folder);
            }
        } else {
            lua_pushvalue(L, keyIdx);
            DeepCopyValue(L, valIdx, depth + 1);
            lua_rawset(L, dstIdx);
            BossRecordChange(e, pathBuf, folder);
        }
        lua_pop(L, 1);
    }
}

static void CheckLoadingVerb(lua_State *L, const char *verb)
{
    ModLua_DenyInAudioScope(L, verb);
    if (!Content_IsLoading()) {
        luaL_error(L, "sa3.bosses.%s() can only be called while content loads (Rule 10/13)", verb);
    }
}

static bool32 ValidateBossDef(lua_State *L, int defIdx, const char *id, char *err, size_t errSize)
{
    defIdx = lua_absindex(L, defIdx);
    if (lua_type(L, defIdx) != LUA_TTABLE) {
        snprintf(err, errSize, "boss '%s': definition must be a table", id);
        return FALSE;
    }
    /* hp: optional (nil for custom win condition like Zone 4 push-off), else integer >= 1 */
    lua_getfield(L, defIdx, "hp");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 1) {
            lua_pop(L, 1);
            snprintf(err, errSize, "boss '%s': field 'hp' must be nil or an integer >= 1", id);
            return FALSE;
        }
    }
    lua_pop(L, 1);

    /* style: optional string ("arena", "autorun", or custom) */
    lua_getfield(L, defIdx, "style");
    if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TSTRING) {
        lua_pop(L, 1);
        snprintf(err, errSize, "boss '%s': field 'style' must be a string", id);
        return FALSE;
    }
    lua_pop(L, 1);

    /* Optional hooks must be functions when present */
    {
        static const char *const kHooks[] = {
            "on_intro", "on_update", "on_hit", "on_phase_change",
            "on_defeat", "on_fall_behind", "on_despawn", "on_mp_sync",
        };
        for (size_t i = 0; i < sizeof(kHooks) / sizeof(kHooks[0]); i++) {
            lua_getfield(L, defIdx, kHooks[i]);
            if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TFUNCTION) {
                lua_pop(L, 1);
                snprintf(err, errSize, "boss '%s': field '%s' must be a function", id, kHooks[i]);
                return FALSE;
            }
            lua_pop(L, 1);
        }
    }
    return TRUE;
}

/* ============================== Rule 13 Verbs ============================== */

static int L_BossesAdd(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    BossEntry *existing;
    BossEntry *e;
    u32 idx;

    CheckLoadingVerb(L, "add");
    BossRegInit();
    sBossVm = L;

    if (id[0] == '\0' || strlen(id) >= BOSS_ID_MAX) {
        return luaL_error(L, "sa3.bosses.add: invalid boss id '%s'", id);
    }
    luaL_checktype(L, 2, LUA_TTABLE);

    existing = BossFindEntry(id);
    if (existing != NULL) {
        return luaL_error(L, "sa3.bosses.add: boss '%s' was already added by '%s'",
                          id, Content_FolderName(existing->addedBy));
    }

    if (!ValidateBossDef(L, 2, id, err, sizeof(err))) {
        return luaL_error(L, "sa3.bosses.add: %s", err);
    }

    e = (BossEntry *)GrowList_Add(&sBossReg, err, sizeof(err));
    if (e == NULL) {
        return luaL_error(L, "sa3.bosses.add: %s", err);
    }
    idx = sBossReg.count - 1;
    snprintf(e->id, sizeof(e->id), "%s", id);
    DeepCopyValue(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->addedBy = Content_CurrentFolder();
    e->replacedBy = -1;
    e->disabledBy = -1;
    NameIndex_Put(&sBossIndex, e->id, idx, BossEntryIdOf, NULL);
    return 0;
}

static int L_BossesOverwrite(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    BossEntry *e;

    CheckLoadingVerb(L, "overwrite");
    BossRegInit();
    sBossVm = L;
    luaL_checktype(L, 2, LUA_TTABLE);

    e = BossFindEntry(id);
    if (e == NULL) {
        return luaL_error(L, "sa3.bosses.overwrite: unknown boss '%s'", id);
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    DeepCopyValue(L, -1, 0);
    lua_remove(L, -2);
    DeepMergeTable(L, e, -1, 2, "", Content_CurrentFolder(), 0);

    if (!ValidateBossDef(L, -1, id, err, sizeof(err))) {
        lua_pop(L, 1);
        return luaL_error(L, "sa3.bosses.overwrite: %s", err);
    }
    luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

static int L_BossesReplace(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    char err[256];
    BossEntry *e;

    CheckLoadingVerb(L, "replace");
    BossRegInit();
    sBossVm = L;
    luaL_checktype(L, 2, LUA_TTABLE);

    e = BossFindEntry(id);
    if (e == NULL) {
        return luaL_error(L, "sa3.bosses.replace: unknown boss '%s'", id);
    }
    if (!ValidateBossDef(L, 2, id, err, sizeof(err))) {
        return luaL_error(L, "sa3.bosses.replace: %s", err);
    }

    luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    DeepCopyValue(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->replacedBy = Content_CurrentFolder();
    BossRecordChange(e, "", Content_CurrentFolder());
    return 0;
}

static int L_BossesDisable(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    BossEntry *e;

    CheckLoadingVerb(L, "disable");
    BossRegInit();

    e = BossFindEntry(id);
    if (e == NULL) {
        return luaL_error(L, "sa3.bosses.disable: unknown boss '%s'", id);
    }
    e->disabledBy = Content_CurrentFolder();
    return 0;
}

static int L_BossesGet(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    BossEntry *e = BossFindEntry(id);
    if (e == NULL || e->defRef == LUA_NOREF) {
        lua_pushnil(L);
        return 1;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    DeepCopyValue(L, -1, 0);
    lua_remove(L, -2);
    return 1;
}

static int L_BossesList(lua_State *L)
{
    int out = 0;
    lua_newtable(L);
    if (!sBossRegReady) {
        return 1;
    }
    for (u32 i = 0; i < sBossReg.count; i++) {
        BossEntry *e = GROW_LIST_AT(&sBossReg, BossEntry, i);
        if (e->disabledBy >= 0) {
            continue;
        }
        lua_pushstring(L, e->id);
        lua_rawseti(L, -2, ++out);
    }
    return 1;
}

static int L_BossesInfo(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    BossEntry *e = BossFindEntry(id);
    if (e == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 6);
    lua_pushstring(L, e->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, Content_FolderName(e->addedBy));
    lua_setfield(L, -2, "added_by");
    if (e->replacedBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->replacedBy));
        lua_setfield(L, -2, "replaced_by");
    }
    if (e->disabledBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->disabledBy));
        lua_setfield(L, -2, "disabled_by");
    }
    lua_pushboolean(L, e->disabledBy >= 0);
    lua_setfield(L, -2, "disabled");
    lua_createtable(L, 0, e->changeCount);
    for (int i = 0; i < e->changeCount; i++) {
        lua_pushstring(L, Content_FolderName(e->changes[i].folder));
        lua_setfield(L, -2, e->changes[i].path[0] ? e->changes[i].path : "*");
    }
    lua_setfield(L, -2, "changes");
    return 1;
}

/* ============================== Spawning ============================== */

static void SetupBossSelfTable(lua_State *L, LuaBoss *b, int propsIdx)
{
    BossHandleUD *ud;

    lua_createtable(L, 0, 16);

    ud = (BossHandleUD *)lua_newuserdata(L, sizeof(BossHandleUD));
    ud->boss = b;
    ud->gen = b->gen;
    luaL_getmetatable(L, BOSS_HANDLE_MT);
    lua_setmetatable(L, -2);
    lua_setfield(L, -2, "_handle");

    lua_pushstring(L, b->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, b->style);
    lua_setfield(L, -2, "style");

    if (propsIdx != 0 && lua_istable(L, propsIdx)) {
        lua_pushnil(L);
        while (lua_next(L, propsIdx) != 0) {
            lua_pushvalue(L, -2);
            lua_insert(L, -2);
            lua_rawset(L, -4);
        }
    }

    luaL_getmetatable(L, "sa3.boss_self");
    lua_setmetatable(L, -2);
}

struct Task *ModBosses_Spawn(const char *id, s32 worldX, s32 worldY, u8 *phaseOut)
{
    BossEntry *e = BossFindEntry(id);
    lua_State *L = ModLua_State();
    struct Task *t;
    LuaBoss *b;

    if (e == NULL || e->disabledBy >= 0 || L == NULL || e->defRef == LUA_NOREF) {
        return NULL;
    }

    t = TaskCreate(BossInt_TaskLuaBoss, sizeof(LuaBoss), 0x2000, 0, BossInt_TaskDestructorLuaBoss);
    if (t == NULL) {
        return NULL;
    }
    b = (LuaBoss *)TASK_DATA(t);
    memset(b, 0, sizeof(*b));
    b->gen = sNextBossGen++;
    if (b->gen == 0) b->gen = sNextBossGen++;
    b->task = t;
    snprintf(b->id, sizeof(b->id), "%s", e->id);
    snprintf(b->style, sizeof(b->style), "arena");
    b->modIdx = (e->replacedBy >= 0 ? e->replacedBy : e->addedBy) - 1;
    b->selfRef = LUA_NOREF;
    b->defRef = LUA_NOREF;
    b->phaseOut = phaseOut;
    b->triggerPhase = (phaseOut != NULL) ? *phaseOut : 2;
    b->worldX = (f32)worldX;
    b->worldY = (f32)worldY;
    b->phase = 1;
    b->defaultInvuln = BOSS_DEFAULT_INVULN;

    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        b->parts[i].spriteIdx = -1;
        b->parts[i].animId = -1;
    }
    for (int i = 0; i < BOSS_MAX_PROJS; i++) {
        b->projs[i].spriteIdx = -1;
    }
    for (int i = 0; i < BOSS_MAX_RINGS; i++) {
        b->rings[i].spriteIdx = -1;
    }

    /* Reference boss definition and read static fields */
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    lua_pushvalue(L, -1);
    b->defRef = luaL_ref(L, LUA_REGISTRYINDEX);

    lua_getfield(L, -1, "hp");
    if (lua_isinteger(L, -1)) {
        b->hasHp = TRUE;
        b->hp = (s32)lua_tointeger(L, -1);
        b->maxHp = b->hp;
    } else {
        b->hasHp = FALSE;
        b->hp = 0;
        b->maxHp = 0;
    }
    lua_pop(L, 1);

    lua_getfield(L, -1, "invuln_frames");
    if (lua_isinteger(L, -1) && lua_tointeger(L, -1) >= 0) {
        b->defaultInvuln = (s32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, -1, "style");
    if (lua_type(L, -1) == LUA_TSTRING) {
        snprintf(b->style, sizeof(b->style), "%s", lua_tostring(L, -1));
    }
    lua_pop(L, 1);

    /* Optional track = { loop_x0, loop_x1 } on definition */
    lua_getfield(L, -1, "track");
    if (lua_istable(L, -1)) {
        s32 x0 = 0, x1 = 0;
        lua_getfield(L, -1, "loop_x0");
        if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_rawgeti(L, -1, 1); }
        x0 = (s32)lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, -1, "loop_x1");
        if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_rawgeti(L, -1, 2); }
        x1 = (s32)lua_tointeger(L, -1);
        lua_pop(L, 1);
        if (x1 > x0 && !IS_EXTRA_STAGE(gStageData.currentLevel)) {
            b->ownsLoopRegion = TRUE;
            ModBosses_SetLoopRegion(x0, x1);
        }
    }
    lua_pop(L, 1);

    lua_pop(L, 1); /* pop def */

    SetupBossSelfTable(L, b, 0);
    b->selfRef = luaL_ref(L, LUA_REGISTRYINDEX);
    BossInt_SyncToLua(L, b);
    BossInt_ActiveBossAdd(b);
    gStageData.taskBoss = t;
    return t;
}

static int L_BossesSpawn(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    s32 wx = 0, wy = 0;
    bool32 hasInitialPhase = FALSE;
    u8 initialPhase = 2;
    struct Task *t;
    LuaBoss *b;

    ModLua_DenyInAudioScope(L, "sa3.bosses.spawn");
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "x");
        if (lua_isnumber(L, -1)) wx = (s32)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "y");
        if (lua_isnumber(L, -1)) wy = (s32)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "trigger_phase");
        if (lua_isinteger(L, -1)) {
            initialPhase = (u8)(lua_tointeger(L, -1) & 0xFF);
            hasInitialPhase = TRUE;
        }
        lua_pop(L, 1);
    } else if (lua_isnumber(L, 2) && lua_isnumber(L, 3)) {
        wx = (s32)lua_tonumber(L, 2);
        wy = (s32)lua_tonumber(L, 3);
        if (lua_isinteger(L, 4)) {
            initialPhase = (u8)(lua_tointeger(L, 4) & 0xFF);
            hasInitialPhase = TRUE;
        }
    }

    t = ModBosses_Spawn(id, wx, wy, NULL);
    if (t == NULL) {
        lua_pushnil(L);
        lua_pushfstring(L, "boss '%s' is not registered or is disabled", id);
        return 2;
    }
    b = (LuaBoss *)TASK_DATA(t);
    if (hasInitialPhase) {
        b->triggerPhase = initialPhase;
    }
    if (lua_istable(L, 2) && b->selfRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
        lua_pushnil(L);
        while (lua_next(L, 2) != 0) {
            lua_pushvalue(L, -2);
            lua_insert(L, -2);
            lua_rawset(L, -4);
        }
        lua_pop(L, 1);
        BossInt_SyncFromLua(L, b);
    }
    if (hasInitialPhase) {
        BossInt_SyncToLua(L, b);
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    return 1;
}

static int L_BossesSetTriggerPhase(lua_State *L)
{
    LuaBoss *b;
    s32 phase;

    ModLua_DenyInAudioScope(L, "sa3.bosses.set_trigger_phase");
    if (lua_isnoneornil(L, 1)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    phase = (s32)luaL_checkinteger(L, 2);
    b = BossInt_FindActiveHandle(L, 1);
    if (b == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, BossInt_SetTriggerPhase(L, b, (u8)(phase & 0xFF)) ? 1 : 0);
    return 1;
}

static int L_BossesActive(lua_State *L)
{
    int out = 0;
    lua_newtable(L);
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b != NULL && !b->destroying && b->selfRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
            lua_rawseti(L, -2, ++out);
        }
    }
    return 1;
}

static int L_BossesCount(lua_State *L)
{
    lua_pushinteger(L, gModBosses_ActiveBossCount);
    return 1;
}

/* ============================== Public Registry & Lifecycle API ============================== */

bool32 ModBosses_Has(const char *id)
{
    BossEntry *e = BossFindEntry(id);
    return (e != NULL && e->disabledBy < 0) ? TRUE : FALSE;
}

static int L_BossHandleEq(lua_State *L)
{
    BossHandleUD *a = (BossHandleUD *)luaL_testudata(L, 1, BOSS_HANDLE_MT);
    BossHandleUD *b = (BossHandleUD *)luaL_testudata(L, 2, BOSS_HANDLE_MT);
    lua_pushboolean(L, (a != NULL && b != NULL && a->boss == b->boss && a->gen == b->gen) ? 1 : 0);
    return 1;
}

void ModBosses_Install(lua_State *L)
{
    static const luaL_Reg kBossesApi[] = {
        /* 7 Rule 13 verbs */
        { "add",       L_BossesAdd },
        { "overwrite", L_BossesOverwrite },
        { "replace",   L_BossesReplace },
        { "disable",   L_BossesDisable },
        { "get",       L_BossesGet },
        { "list",      L_BossesList },
        { "info",      L_BossesInfo },
        /* Run-time functions */
        { "spawn",             L_BossesSpawn },
        { "set_trigger_phase", L_BossesSetTriggerPhase },
        { "active",            L_BossesActive },
        { "count",             L_BossesCount },
        { NULL, NULL },
    };

    BossRegInit();
    sBossVm = L;

    luaL_newmetatable(L, BOSS_HANDLE_MT);
    lua_pushcfunction(L, L_BossHandleEq);
    lua_setfield(L, -2, "__eq");
    lua_pop(L, 1);

    BossInt_RegisterBossMetatable(L);
    BossInt_RegisterPartMetatable(L);

    /* Top of stack is plain `sa3` table */
    luaL_newlib(L, kBossesApi);
    BossInt_RegisterLoopApi(L);
    ModLua_MakeReadOnly(L);
    lua_setfield(L, -2, "bosses");
}

void ModBosses_Reset(void)
{
    if (sBossRegReady) {
        for (u32 i = 0; i < sBossReg.count; i++) {
            BossEntry *e = GROW_LIST_AT(&sBossReg, BossEntry, i);
            if (sBossVm != NULL && e->defRef != LUA_NOREF) {
                luaL_unref(sBossVm, LUA_REGISTRYINDEX, e->defRef);
                e->defRef = LUA_NOREF;
            }
            free(e->changes);
            e->changes = NULL;
            e->changeCount = 0;
            e->changeCap = 0;
        }
        GrowList_Clear(&sBossReg);
        NameIndex_Clear(&sBossIndex);
    }
    sBossVm = NULL;
    gModBosses_ActiveBossCount = 0;
    ModBosses_ClearLoopRegion();
}
