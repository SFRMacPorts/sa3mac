#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"

#include "lauxlib.h"

/*
 * Content registries and their verbs: see mod_content.h. One Registry per kind; each holds its
 * entries in load order (a growable list, up to 65,535 entries; 32,767 for animations, whose
 * numbers are signed 16-bit), with a name index of the ids. The registries and the conflict list
 * grow only while content loads and are frozen when the game starts (LIMITS_PLAN.md Kind A).
 */

/* ids and field paths up to 255 characters: a mod's nested folders can pass 95 (LIMITS_PLAN.md
 * Kind E; a guard against a broken file, not a limit on content) */
#define CONTENT_ID_MAX   256
#define CONTENT_PATH_MAX 256
#define CONTENT_DEPTH    32

/* Folders are numbered by Lua mod index plus one (0 = vanilla, -1 = none): up to 65,536, so they are
 * kept in 32 bits. */
typedef struct {
    char path[CONTENT_PATH_MAX]; /* "physics.max_speed"; "" for the whole definition (replace) */
    s32 folder;
} Change;

typedef struct {
    char id[CONTENT_ID_MAX];
    char file[256];
    int defRef; /* the stored definition, or LUA_NOREF (read from the store when asked) */
    s32 addedBy;
    s32 replacedBy;
    s32 disabledBy;
    Change *changes; /* one entry's changed fields (sized by them) */
    int changeCount, changeCap;
} Entry;

typedef struct {
    const ContentKind *kind;
    GrowList entries; /* Entry, in load order */
    NameIndex index; /* id -> entry */
    bool8 ready;
} Registry;

#define ENTRY(r, i) GROW_LIST_AT(&(r)->entries, Entry, (i))

static const ContentKind *const kKinds[] = {
    &gContentColors,    &gContentLooks,     &gContentAnimations, &gContentSounds,
    &gContentMoves,     &gContentPartnerAi, &gContentCompanions, &gContentCharacters,
    &gContentScreens,   &gContentStageFx,   &gContentCamera,     &gContentObjects,
    &gContentEnemies,   &gContentWorlds,    &gContentHubs,       &gContentCutscenes,
    &gContentCampaigns, &gContentEndings,   &gContentCredits,
};
#define KIND_COUNT ((int)(sizeof(kKinds) / sizeof(kKinds[0])))

static Registry sRegs[KIND_COUNT];
static lua_State *sRefVm; /* the VM the stored definitions belong to */
static GrowList sConflicts; /* char *, one line each */
static NameIndex sConflictIndex; /* the line -> its index: each conflict is listed once */
static bool8 sConflictsReady;
static bool8 sConflictsFull; /* the ceiling was reached (said once) */
#define sConflictCount ((int)sConflicts.count)
#define CONFLICT(i)    (*GROW_LIST_AT(&sConflicts, char *, (i)))

static const char *EntryIdOf(void *ud, u32 i)
{
    Registry *r = (Registry *)ud;
    return (i < r->entries.count) ? ENTRY(r, i)->id : "";
}

static const char *ConflictOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sConflicts.count) ? CONFLICT(i) : "";
}

static void FreezeContent(void)
{
    for (int k = 0; k < KIND_COUNT; k++) {
        GrowList_Freeze(&sRegs[k].entries);
    }
    GrowList_Freeze(&sConflicts);
}

static void UnfreezeContent(void)
{
    for (int k = 0; k < KIND_COUNT; k++) {
        sRegs[k].entries.frozen = FALSE;
    }
    sConflicts.frozen = FALSE;
}

static void RegistriesInit(void)
{
    if (sConflictsReady) {
        return;
    }
    for (int k = 0; k < KIND_COUNT; k++) {
        Registry *r = &sRegs[k];
        r->kind = kKinds[k];
        GrowList_Init(&r->entries, sizeof(Entry), (kKinds[k] == &gContentAnimations) ? GROW_LIST_CEILING_ANIMS : GROW_LIST_CEILING,
                      kKinds[k]->name);
        NameIndex_Init(&r->index);
        r->ready = TRUE;
    }
    GrowList_Init(&sConflicts, sizeof(char *), GROW_LIST_CEILING, "conflicts between mods");
    NameIndex_Init(&sConflictIndex);
    ModLimits_RegisterFreeze(FreezeContent, UnfreezeContent);
    sConflictsReady = TRUE;
}

/* ------------------------------------------------------------------ bookkeeping */

static Registry *RegOf(const ContentKind *kind)
{
    RegistriesInit();
    for (int i = 0; i < KIND_COUNT; i++) {
        if (kKinds[i] == kind) {
            return &sRegs[i];
        }
    }
    return NULL;
}

static Registry *RegByName(const char *name)
{
    RegistriesInit();
    for (int i = 0; i < KIND_COUNT; i++) {
        if (strcmp(kKinds[i]->name, name) == 0) {
            return &sRegs[i];
        }
    }
    return NULL;
}

static Entry *Find(Registry *r, const char *id)
{
    s32 i;
    if (r == NULL || id == NULL) {
        return NULL;
    }
    i = NameIndex_Get(&r->index, id, EntryIdOf, r);
    return (i >= 0) ? ENTRY(r, (u32)i) : NULL;
}

/* A new entry, or NULL with err past the registry's ceiling (or once the game has started). The
 * entries move when the list grows: an Entry pointer is not kept across a NewEntry. */
static Entry *NewEntry(Registry *r, const char *id, int folder, const char *file, char *err, size_t errSize)
{
    Entry *e = (Entry *)GrowList_Add(&r->entries, err, errSize);
    if (e == NULL) {
        return NULL;
    }
    snprintf(e->id, sizeof(e->id), "%s", id);
    snprintf(e->file, sizeof(e->file), "%s", file ? file : "");
    e->defRef = LUA_NOREF;
    e->addedBy = folder;
    e->replacedBy = -1;
    e->disabledBy = -1;
    NameIndex_Put(&r->index, e->id, r->entries.count - 1, EntryIdOf, r);
    return e;
}

static void SetDef(lua_State *L, Entry *e, int copyIdx)
{
    /* copyIdx: a table owned by the registry from now on; popped */
    if (e->defRef != LUA_NOREF && sRefVm == L) {
        luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    }
    lua_pushvalue(L, copyIdx);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    sRefVm = L;
    lua_remove(L, copyIdx);
}

void Content_Reset(void)
{
    lua_State *L = ModLua_State();
    RegistriesInit();
    for (int k = 0; k < KIND_COUNT; k++) {
        Registry *r = &sRegs[k];
        for (u32 i = 0; i < r->entries.count; i++) {
            if (ENTRY(r, i)->defRef != LUA_NOREF && L != NULL && L == sRefVm) {
                luaL_unref(L, LUA_REGISTRYINDEX, ENTRY(r, i)->defRef);
            }
            free(ENTRY(r, i)->changes);
        }
        GrowList_Clear(&r->entries);
        NameIndex_Clear(&r->index);
    }
    for (int i = 0; i < sConflictCount; i++) {
        free(CONFLICT(i));
    }
    GrowList_Clear(&sConflicts);
    NameIndex_Clear(&sConflictIndex);
    sConflictsFull = FALSE;
    sRefVm = NULL;
}

int Content_CurrentFolder(void) { return ModLua_CurrentMod() + 1; }

const char *Content_FolderName(int folder)
{
    const char *id;
    if (folder <= 0) {
        return "vanilla";
    }
    id = ModLua_ModId(folder - 1);
    return id ? id : "?";
}

bool32 Content_IsLoading(void) { return ModLoader_IsLoadingMods() || ModLua_IsApplying(); }

bool32 Content_Exists(const ContentKind *kind, const char *id) { return Find(RegOf(kind), id) != NULL; }

bool32 Content_IsDisabled(const ContentKind *kind, const char *id)
{
    Entry *e = Find(RegOf(kind), id);
    return e != NULL && e->disabledBy >= 0;
}

int Content_AddedBy(const ContentKind *kind, const char *id)
{
    Entry *e = Find(RegOf(kind), id);
    return e ? e->addedBy : -1;
}

int Content_ReplacedBy(const ContentKind *kind, const char *id)
{
    Entry *e = Find(RegOf(kind), id);
    return e ? e->replacedBy : -1;
}

void Content_Record(const ContentKind *kind, const char *id, int folder, const char *file)
{
    Registry *r = RegOf(kind);
    char err[200];
    if (r != NULL && Find(r, id) == NULL && NewEntry(r, id, folder, file, err, sizeof(err)) == NULL) {
        char text[700];
        snprintf(text, sizeof(text), "%s '%s' (%s%s%s) is left out: %s", kind->what, id, Content_FolderName(folder),
                 (file && file[0]) ? ", " : "", file ? file : "", err);
        fprintf(stderr, "[MOD] %s\n", text);
        ModConsole_Add(MOD_LOG_ERROR, NULL, text);
    }
}

/* ------------------------------------------------------------------ conflicts */

static void AddConflict(const char *fmt, ...)
{
    char text[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    RegistriesInit();
    if (NameIndex_Get(&sConflictIndex, text, ConflictOf, NULL) >= 0) {
        return;
    }
    {
        char err[200];
        char *copy = strdup(text);
        char **slot = (copy != NULL) ? (char **)GrowList_Add(&sConflicts, err, sizeof(err)) : NULL;
        if (slot != NULL) {
            *slot = copy;
            NameIndex_Put(&sConflictIndex, copy, sConflicts.count - 1, ConflictOf, NULL);
        } else {
            /* past the ceiling the conflict is still in the console, and the list says it is full */
            free(copy);
            if (!sConflictsFull) {
                char full[300];
                sConflictsFull = TRUE;
                snprintf(full, sizeof(full), "the Mods menu's list of conflicts is full (%s); the rest are only in the console",
                         (copy != NULL) ? err : "out of memory");
                fprintf(stderr, "[MOD] %s\n", full);
                ModConsole_Add(MOD_LOG_ERROR, NULL, full);
            }
        }
    }
    fprintf(stderr, "[MOD] conflict: %s\n", text);
    ModConsole_Add(MOD_LOG_WARN, NULL, text);
}

int Content_ConflictCount(void) { return sConflictCount; }
const char *Content_Conflict(int index) { return (index >= 0 && index < sConflictCount) ? CONFLICT(index) : ""; }

/* Do two field paths name the same field (or one a field inside the other)? "" is the whole. */
static bool32 PathsOverlap(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (la == 0 || lb == 0) {
        return TRUE;
    }
    if (la == lb) {
        return strcmp(a, b) == 0;
    }
    if (la < lb) {
        return strncmp(a, b, la) == 0 && (b[la] == '.' || b[la] == '[');
    }
    return strncmp(a, b, lb) == 0 && (a[lb] == '.' || a[lb] == '[');
}

static void RecordChange(const ContentKind *kind, Entry *e, const char *path, int folder)
{
    for (int i = 0; i < e->changeCount; i++) {
        const Change *c = &e->changes[i];
        if (c->folder != folder && c->folder > 0 && folder > 0 && PathsOverlap(c->path, path)) {
            const char *shown = path[0] ? path : c->path;
            AddConflict("%s '%s' %s%s: %s and %s both changed it; %s's change is in force", kind->what, e->id, shown[0] ? "field " : "",
                        shown[0] ? shown : "(the whole definition)", Content_FolderName(c->folder), Content_FolderName(folder),
                        Content_FolderName(folder));
        }
    }
    for (int i = 0; i < e->changeCount; i++) {
        if (strcmp(e->changes[i].path, path) == 0) {
            e->changes[i].folder = folder;
            return;
        }
    }
    if (e->changeCount == e->changeCap) {
        e->changeCap = e->changeCap ? e->changeCap * 2 : 8;
        e->changes = (Change *)realloc(e->changes, sizeof(Change) * (size_t)e->changeCap);
    }
    snprintf(e->changes[e->changeCount].path, CONTENT_PATH_MAX, "%s", path);
    e->changes[e->changeCount].folder = folder;
    e->changeCount++;
}

/* ------------------------------------------------------------------ tables */

void Content_PushNone(lua_State *L)
{
    if (lua_getfield(L, LUA_REGISTRYINDEX, "sa3.none") == LUA_TNIL) {
        lua_pop(L, 1);
        lua_newuserdatauv(L, 0, 0);
        lua_newtable(L);
        lua_pushliteral(L, "sa3.none");
        lua_setfield(L, -2, "__name");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        lua_setfield(L, LUA_REGISTRYINDEX, "sa3.none");
    }
}

bool32 Content_IsNone(lua_State *L, int idx)
{
    bool32 none;
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) != LUA_TUSERDATA) {
        return FALSE;
    }
    Content_PushNone(L);
    none = lua_rawequal(L, idx, -1);
    lua_pop(L, 1);
    return none;
}

/* Pushes a copy of the value at idx: tables copied at every depth, other values as they are. */
static void DeepCopy(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) != LUA_TTABLE) {
        lua_pushvalue(L, idx);
        return;
    }
    if (depth > CONTENT_DEPTH) {
        luaL_error(L, "a definition's tables are nested more than %d deep (does a table hold itself?)", CONTENT_DEPTH);
    }
    luaL_checkstack(L, 8, "definition copy");
    lua_newtable(L);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pushvalue(L, -2);
        DeepCopy(L, -2, depth + 1);
        lua_rawset(L, -5);
        lua_pop(L, 1);
    }
}

/* A table written as a sequence ({ a, b, c }): replaced whole by overwrite. */
static bool32 IsList(lua_State *L, int idx) { return lua_type(L, idx) == LUA_TTABLE && lua_rawlen(L, idx) > 0; }

static void KeyPath(lua_State *L, int keyIdx, const char *prefix, char *out, size_t outSize)
{
    if (lua_type(L, keyIdx) == LUA_TNUMBER) {
        snprintf(out, outSize, "%s[%lld]", prefix, (long long)lua_tointeger(L, keyIdx));
    } else if (lua_type(L, keyIdx) == LUA_TSTRING) {
        snprintf(out, outSize, "%s%s%s", prefix, prefix[0] ? "." : "", lua_tostring(L, keyIdx));
    } else {
        snprintf(out, outSize, "%s[?]", prefix);
    }
}

/* Merges the changes at srcIdx into the table at dstIdx (rule 13 item 4), recording each changed
 * field's path through `record`. */
static void Merge(lua_State *L, int dstIdx, int srcIdx, bool32 byNumber, const char *prefix, int depth, Entry *e, const ContentKind *kind,
                  int folder)
{
    dstIdx = lua_absindex(L, dstIdx);
    srcIdx = lua_absindex(L, srcIdx);
    if (depth > CONTENT_DEPTH) {
        luaL_error(L, "the changes are nested more than %d deep", CONTENT_DEPTH);
    }
    luaL_checkstack(L, 8, "overwrite");
    lua_pushnil(L);
    while (lua_next(L, srcIdx) != 0) {
        char path[CONTENT_PATH_MAX * 2];
        int val = lua_gettop(L), key = val - 1;
        KeyPath(L, key, prefix, path, sizeof(path));
        if (Content_IsNone(L, val)) {
            lua_pushvalue(L, key);
            lua_pushnil(L);
            lua_rawset(L, dstIdx);
            if (e != NULL) {
                RecordChange(kind, e, path, folder);
            }
        } else if (lua_type(L, val) == LUA_TTABLE && !byNumber && !IsList(L, val)) {
            lua_pushvalue(L, key);
            lua_rawget(L, dstIdx);
            if (lua_type(L, -1) != LUA_TTABLE || IsList(L, -1)) {
                lua_pop(L, 1);
                lua_newtable(L);
                lua_pushvalue(L, key);
                lua_pushvalue(L, -2);
                lua_rawset(L, dstIdx);
            }
            Merge(L, lua_gettop(L), val, FALSE, path, depth + 1, e, kind, folder);
            lua_pop(L, 1);
        } else {
            lua_pushvalue(L, key);
            DeepCopy(L, val, 0);
            lua_rawset(L, dstIdx);
            if (e != NULL) {
                RecordChange(kind, e, path, folder);
            }
        }
        lua_settop(L, key);
    }
}

/* Pushes the definition as it stands (the stored table itself, or the store's), or nil. */
void Content_PushDef(lua_State *L, const ContentKind *kind, const char *id)
{
    Entry *e = Find(RegOf(kind), id);
    if (e == NULL) {
        lua_pushnil(L);
        return;
    }
    if (e->defRef != LUA_NOREF && sRefVm == L && !kind->defFromStore) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        return;
    }
    if (kind->pushDef == NULL || !kind->pushDef(L, id)) {
        lua_pushnil(L);
    }
}

/* ------------------------------------------------------------------ verbs */

static bool32 Fail(char *err, size_t errSize, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errSize, fmt, ap);
    va_end(ap);
    return FALSE;
}

static bool32 ValidId(const char *id, char *err, size_t errSize)
{
    size_t n = id ? strlen(id) : 0;
    if (n == 0 || n >= CONTENT_ID_MAX) {
        return Fail(err, errSize, "an id is 1 to %d characters", CONTENT_ID_MAX - 1);
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!(isalnum(c) || c == '_' || c == '.' || c == '-')) {
            return Fail(err, errSize, "'%s': an id is made of letters, digits, '_', '-' and '.' (a path's '/' is written '.')", id);
        }
    }
    return TRUE;
}

static void StoreCopy(lua_State *L, const ContentKind *kind, Entry *e, int defIdx)
{
    if (kind == &gContentSounds && lua_type(L, defIdx) == LUA_TSTRING) {
        /* a sound file that is its own definition: stored as { file = path }, so overwrite can change its other fields */
        lua_createtable(L, 0, 1);
        lua_pushvalue(L, defIdx);
        lua_setfield(L, -2, "file");
        SetDef(L, e, lua_gettop(L));
        return;
    }
    if (kind->defFromStore || lua_type(L, defIdx) != LUA_TTABLE) {
        return;
    }
    DeepCopy(L, defIdx, 0);
    SetDef(L, e, lua_gettop(L));
}

bool32 Content_Add(lua_State *L, const ContentKind *kind, const char *id, int defIdx, const char *file, char *err, size_t errSize)
{
    Registry *r = RegOf(kind);
    Entry *e;
    int folder = Content_CurrentFolder();
    defIdx = lua_absindex(L, defIdx);
    if (!ValidId(id, err, errSize)) {
        return FALSE;
    }
    if ((e = Find(r, id)) != NULL) {
        return Fail(err, errSize, "'%s' is taken: %s added it%s", id, Content_FolderName(e->addedBy),
                    e->addedBy == folder ? "" : " (replace or overwrite changes it)");
    }
    if (r->entries.count >= r->entries.ceiling) {
        /* refused before the content is built, so nothing is half added */
        return Fail(err, errSize, "'%s' is left out: there are %u %s already, the most there can be", id, (unsigned)r->entries.ceiling,
                    kind->name);
    }
    if (!kind->apply(L, id, defIdx, CONTENT_ADD, file ? file : "", err, errSize)) {
        return FALSE;
    }
    e = NewEntry(r, id, folder, file, err, errSize);
    if (e == NULL) {
        return FALSE;
    }
    StoreCopy(L, kind, e, defIdx);
    return TRUE;
}

bool32 Content_Replace(lua_State *L, const ContentKind *kind, const char *id, int defIdx, const char *file, char *err, size_t errSize)
{
    Entry *e = Find(RegOf(kind), id);
    int folder = Content_CurrentFolder();
    defIdx = lua_absindex(L, defIdx);
    if (e == NULL) {
        return Fail(err, errSize, "there is no %s '%s' to replace (add makes one)", kind->what, id);
    }
    if (!kind->apply(L, id, defIdx, CONTENT_REPLACE, file ? file : "", err, errSize)) {
        return FALSE;
    }
    e = Find(RegOf(kind), id); /* apply may have added entries */
    e->replacedBy = folder;
    if (file != NULL && file[0]) {
        snprintf(e->file, sizeof(e->file), "%s", file);
    }
    RecordChange(kind, e, "", folder);
    StoreCopy(L, kind, e, defIdx);
    return TRUE;
}

static bool32 Overwrite(lua_State *L, const ContentKind *kind, const char *id, int changesIdx, char *err, size_t errSize)
{
    Entry *e = Find(RegOf(kind), id);
    int folder = Content_CurrentFolder(), merged;
    changesIdx = lua_absindex(L, changesIdx);
    if (e == NULL) {
        return Fail(err, errSize, "there is no %s '%s' to overwrite (add makes one)", kind->what, id);
    }
    if (lua_type(L, changesIdx) != LUA_TTABLE) {
        return Fail(err, errSize, "the changes are a table of the fields to change");
    }
    Content_PushDef(L, kind, id);
    if (lua_type(L, -1) != LUA_TTABLE) {
        lua_pop(L, 1);
        return Fail(err, errSize, "%s '%s' has no definition that fields can be changed in", kind->what, id);
    }
    DeepCopy(L, -1, 0);
    lua_remove(L, -2);
    merged = lua_gettop(L);
    /* the fields are recorded once the result is built */
    Merge(L, merged, changesIdx, kind->numbered, "", 0, NULL, kind, folder);
    if (!kind->apply(L, id, merged, CONTENT_OVERWRITE, "", err, errSize)) {
        lua_settop(L, merged - 1);
        return FALSE;
    }
    e = Find(RegOf(kind), id);
    {
        /* record the changed fields (a second walk over the changes, into a scratch table) */
        lua_newtable(L);
        Merge(L, lua_gettop(L), changesIdx, kind->numbered, "", 0, e, kind, folder);
        lua_pop(L, 1);
    }
    if (!kind->defFromStore) {
        SetDef(L, e, merged);
    }
    lua_settop(L, merged - 1);
    return TRUE;
}

static const ContentKind *VerbKind(lua_State *L) { return (const ContentKind *)lua_touserdata(L, lua_upvalueindex(1)); }

static void RequireLoading(lua_State *L, const ContentKind *kind, const char *verb)
{
    ModLua_DenyInAudioScope(L, verb);
    if (!Content_IsLoading()) {
        luaL_error(L, "sa3.%s.%s: the verbs work only while content loads (before the game starts); once the game runs, the "
                      "run-time functions act on what is on screen",
                   kind->name, verb);
    }
}

static int Verb_Add(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    const char *id = luaL_checkstring(L, 1);
    char err[16384]; /* a character's missing fields are one message */
    RequireLoading(L, kind, "add");
    luaL_checkany(L, 2);
    lua_settop(L, 2);
    if (!Content_Add(L, kind, id, 2, "", err, sizeof(err))) {
        return luaL_error(L, "sa3.%s.add(\"%s\"): %s", kind->name, id, err);
    }
    return 0;
}

static int Verb_Replace(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    const char *id = luaL_checkstring(L, 1);
    char err[16384]; /* a character's missing fields are one message */
    RequireLoading(L, kind, "replace");
    luaL_checkany(L, 2);
    lua_settop(L, 2);
    if (!Content_Replace(L, kind, id, 2, "", err, sizeof(err))) {
        return luaL_error(L, "sa3.%s.replace(\"%s\"): %s", kind->name, id, err);
    }
    return 0;
}

static int Verb_Overwrite(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    const char *id = luaL_checkstring(L, 1);
    char err[16384]; /* a character's missing fields are one message */
    RequireLoading(L, kind, "overwrite");
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_settop(L, 2);
    if (!Overwrite(L, kind, id, 2, err, sizeof(err))) {
        return luaL_error(L, "sa3.%s.overwrite(\"%s\"): %s", kind->name, id, err);
    }
    return 0;
}

static int Verb_Disable(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    const char *id = luaL_checkstring(L, 1);
    Entry *e;
    RequireLoading(L, kind, "disable");
    e = Find(RegOf(kind), id);
    if (e == NULL) {
        return luaL_error(L, "sa3.%s.disable(\"%s\"): there is no %s '%s'", kind->name, id, kind->what, id);
    }
    if (e->disabledBy < 0) {
        e->disabledBy = Content_CurrentFolder();
        if (kind->disable != NULL) {
            kind->disable(id);
        }
    }
    return 0;
}

static int Verb_Get(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    const char *id = luaL_checkstring(L, 1);
    Content_PushDef(L, kind, id);
    if (lua_type(L, -1) == LUA_TTABLE) {
        DeepCopy(L, -1, 0);
        if (kind == &gContentAnimations) {
            if (lua_getfield(L, -1, "pictures") == LUA_TNIL) {
                /* a copy keeps reading the original's pictures (sprites/<its id as a path>/) */
                lua_pushstring(L, id);
                lua_setfield(L, -3, "pictures");
            }
            lua_pop(L, 1);
        }
    }
    return 1; /* the copy (on top of the stored definition) */
}

static int Verb_List(lua_State *L)
{
    Registry *r = RegOf(VerbKind(L));
    int n = 0;
    lua_createtable(L, r ? (int)r->entries.count : 0, 0);
    for (u32 i = 0; r != NULL && i < r->entries.count; i++) {
        if (ENTRY(r, i)->disabledBy < 0) {
            lua_pushstring(L, ENTRY(r, i)->id);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

static int Verb_Info(lua_State *L)
{
    const ContentKind *kind = VerbKind(L);
    Entry *e = Find(RegOf(kind), luaL_checkstring(L, 1));
    if (e == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 6);
    lua_pushstring(L, e->id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, Content_FolderName(e->addedBy));
    lua_setfield(L, -2, "added_by");
    if (e->file[0]) {
        lua_pushstring(L, e->file);
        lua_setfield(L, -2, "file");
    }
    if (e->replacedBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->replacedBy));
        lua_setfield(L, -2, "replaced_by");
    }
    if (e->disabledBy >= 0) {
        lua_pushstring(L, Content_FolderName(e->disabledBy));
        lua_setfield(L, -2, "disabled_by");
    }
    lua_createtable(L, 0, e->changeCount);
    for (int i = 0; i < e->changeCount; i++) {
        if (e->changes[i].path[0]) {
            lua_pushstring(L, Content_FolderName(e->changes[i].folder));
            lua_setfield(L, -2, e->changes[i].path);
        }
    }
    lua_setfield(L, -2, "changed");
    if (kind->facts != NULL) {
        kind->facts(L, e->id, lua_gettop(L));
    }
    return 1;
}

void Content_InstallVerbs(lua_State *L, int tableIdx, const ContentKind *kind)
{
    static const struct {
        const char *name;
        lua_CFunction fn;
    } kVerbs[] = {
        { "add", Verb_Add }, { "overwrite", Verb_Overwrite }, { "replace", Verb_Replace }, { "disable", Verb_Disable },
        { "get", Verb_Get }, { "list", Verb_List },           { "info", Verb_Info },
    };
    tableIdx = lua_absindex(L, tableIdx);
    for (size_t i = 0; i < sizeof(kVerbs) / sizeof(kVerbs[0]); i++) {
        lua_pushlightuserdata(L, (void *)kind);
        lua_pushcclosure(L, kVerbs[i].fn, 1);
        lua_setfield(L, tableIdx, kVerbs[i].name);
    }
}

/* ------------------------------------------------------------------ references */

typedef struct {
    const ContentKind *kind;
    const Entry *e;
    int errors;
} RefCheck;

static void CheckRef(void *ud, const char *kindName, const char *otherId, const char *field)
{
    RefCheck *rc = (RefCheck *)ud;
    Registry *other = RegByName(kindName);
    Entry *o = Find(other, otherId);
    char text[600];
    if (other == NULL || (o != NULL && o->disabledBy < 0)) {
        return;
    }
    if (o == NULL) {
        snprintf(text, sizeof(text), "%s '%s' (%s) names %s '%s' in %s, which no folder adds", rc->kind->what, rc->e->id,
                 Content_FolderName(rc->e->replacedBy >= 0 ? rc->e->replacedBy : rc->e->addedBy), other->kind->what, otherId, field);
    } else {
        snprintf(text, sizeof(text), "%s '%s' (%s) names %s '%s' (%s) in %s, which %s disabled", rc->kind->what, rc->e->id,
                 Content_FolderName(rc->e->replacedBy >= 0 ? rc->e->replacedBy : rc->e->addedBy), other->kind->what, otherId,
                 Content_FolderName(o->addedBy), field, Content_FolderName(o->disabledBy));
    }
    fprintf(stderr, "[MOD] %s\n", text);
    ModConsole_Add(MOD_LOG_ERROR, NULL, text);
    rc->errors++;
}

int Content_CheckReferences(void)
{
    lua_State *L = ModLua_State();
    int errors = 0;
    if (L == NULL) {
        return 0;
    }
    for (int k = 0; k < KIND_COUNT; k++) {
        Registry *r = RegOf(kKinds[k]);
        if (r->kind->refs == NULL) {
            continue;
        }
        for (u32 i = 0; i < r->entries.count; i++) {
            RefCheck rc = { r->kind, ENTRY(r, i), 0 };
            int top = lua_gettop(L), defIdx = 0;
            if (ENTRY(r, i)->disabledBy >= 0) {
                continue;
            }
            if (ENTRY(r, i)->defRef != LUA_NOREF && sRefVm == L && !r->kind->defFromStore) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, ENTRY(r, i)->defRef);
                defIdx = lua_gettop(L);
            }
            r->kind->refs(L, ENTRY(r, i)->id, defIdx, CheckRef, &rc);
            lua_settop(L, top);
            errors += rc.errors;
        }
    }
    return errors;
}
