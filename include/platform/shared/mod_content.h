#ifndef GUARD_PLATFORM_SHARED_MOD_CONTENT_H
#define GUARD_PLATFORM_SHARED_MOD_CONTENT_H

/*
 * Content registries and their verbs (LUA_MOD_PLAN.md Section 0.0 rule 13, Step L1).
 *
 * The game is content: characters, moves, animations, colour lists, looks and sound cues are each a
 * registry of definitions under string ids. Every content folder - `vanilla` (the game's own:
 * data/lua/ and the game's files), then each enabled mod in load order - changes them with the same
 * verbs, and only while content loads (before the game starts):
 *
 *   add(id, def)          new content with a complete definition; a taken id is an error naming
 *                         the folder that holds it
 *   overwrite(id, changes) changes only what `changes` names: tables merge at every depth, a list
 *                         (a table written as a sequence) is replaced whole, sa3.none removes an
 *                         optional field; the colours of a colour list change one by one, by number
 *   replace(id, def)      a new complete definition under the same id
 *   disable(id)           left out of what the game offers or uses; `get` still reads it
 *   get(id)               a copy of the definition as it stands (functions are the same functions)
 *   list()                the ids that are on, in load order
 *   info(id)              which folder added it, which replaced it, which changed which field, and
 *                         which disabled it
 *
 * This file keeps the bookkeeping every registry shares: the stored definitions, who added and
 * changed what, the merge, the conflicts between mods, and the checks of references between content
 * once every folder has loaded. What a definition means is each registry's own (ContentKind).
 *
 * Folders are numbered by their Lua mod index plus one: 0 is `vanilla` (Lua mod index -1).
 */

#include "lua.h"
#include "gba/types.h"

typedef enum {
    CONTENT_ADD,
    CONTENT_REPLACE,
    CONTENT_OVERWRITE,
} ContentMode;

typedef void (*ContentRefFn)(void *ud, const char *kind, const char *otherId, const char *field);

typedef struct ContentKind {
    const char *name; /* "characters": also sa3.<name> */
    const char *what; /* "character": in messages */
    /* Builds the content from the definition table at defIdx (absolute). `file` is the definition
     * file it came from ("" for one made in Lua). FALSE with `err` (which names the field). */
    bool32 (*apply)(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize);
    /* Takes the content out of what the game offers or uses (NULL: the registry's list() is all). */
    void (*disable)(const char *id);
    /* Pushes the definition of content that has no stored table (the game's, read when asked);
     * FALSE when there is none. */
    bool32 (*pushDef)(lua_State *L, const char *id);
    /* Calls `fn` for each reference of the content to other content (NULL: none). defIdx is its
     * stored definition, or 0 when it has none. */
    void (*refs)(lua_State *L, const char *id, int defIdx, ContentRefFn fn, void *ud);
    /* overwrite: changes the top level by number (colour lists) */
    bool8 numbered;
    /* the definition is always read from the store (pushDef), never kept as a table */
    bool8 defFromStore;
    /* info(id): adds what the engine made of the content to the info table at infoIdx (NULL: nothing) */
    void (*facts)(lua_State *L, const char *id, int infoIdx);
} ContentKind;

/* The registries. */
extern const ContentKind gContentCharacters, gContentMoves, gContentPartnerAi, gContentCompanions, gContentScreens, gContentAnimations,
    gContentColors, gContentLooks, gContentSounds, gContentStageFx, gContentCamera, gContentObjects, gContentEnemies, gContentWorlds,
    gContentHubs, gContentCutscenes, gContentCampaigns, gContentEndings, gContentCredits;

/* All content goes (the start of a load). */
void Content_Reset(void);
/* The folder whose files and main.lua are being read (0 = vanilla). */
int Content_CurrentFolder(void);
const char *Content_FolderName(int folder);
/* TRUE while content loads: the verbs work only then. */
bool32 Content_IsLoading(void);

/* Records content the engine already holds for the folder (the game's animations, colour lists,
 * cues and engine moves, read by their stores): its definition is read when asked (pushDef). */
void Content_Record(const ContentKind *kind, const char *id, int folder, const char *file);
/* The verbs, from C (the loader's definition files). The definition is at defIdx; FALSE with err. */
bool32 Content_Add(lua_State *L, const ContentKind *kind, const char *id, int defIdx, const char *file, char *err, size_t errSize);
bool32 Content_Replace(lua_State *L, const ContentKind *kind, const char *id, int defIdx, const char *file, char *err, size_t errSize);

bool32 Content_Exists(const ContentKind *kind, const char *id);
bool32 Content_IsDisabled(const ContentKind *kind, const char *id);
/* The folder that added it (-1: none). */
int Content_AddedBy(const ContentKind *kind, const char *id);
/* The folder whose replace (or definition file at its path) is in force (-1: none). */
int Content_ReplacedBy(const ContentKind *kind, const char *id);
/* Pushes the content's definition as it stands (the stored table itself; nil when none). */
void Content_PushDef(lua_State *L, const ContentKind *kind, const char *id);

/* sa3.<kind.name>.add / overwrite / replace / disable / get / list / info into the table at
 * tableIdx. */
void Content_InstallVerbs(lua_State *L, int tableIdx, const ContentKind *kind);
/* sa3.none: the value that removes an optional field in overwrite. */
void Content_PushNone(lua_State *L);
bool32 Content_IsNone(lua_State *L, int idx);

/* Once every folder has loaded: every reference to content that is missing or disabled is an error
 * in the console naming both pieces of content and their folders. Returns how many. */
int Content_CheckReferences(void);

/* Fields two mods both changed (one line each), for the Mods menu and the console. */
int Content_ConflictCount(void);
const char *Content_Conflict(int index);

#endif
