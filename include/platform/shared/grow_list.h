#ifndef GUARD_PLATFORM_SHARED_GROW_LIST_H
#define GUARD_PLATFORM_SHARED_GROW_LIST_H

#include "global.h"
#include <stddef.h>

/*
 * Lists sized by content (LIMITS_PLAN.md Section 2 items 1-2; LUA_MOD_PLAN Section 0.0 rule 14).
 *
 * ---- GrowList ----
 * One growable list of fixed-size items. It starts empty (no memory), doubles its room when full,
 * and refuses an entry past its ceiling. The ceiling is GROW_LIST_CEILING (65,535) for every list,
 * except animations, which use GROW_LIST_CEILING_ANIMS (32,767: animation numbers are signed
 * 16-bit with -1 for none).
 *
 * Items move when the list grows: never keep a pointer from GrowList_At across a GrowList_Add.
 * Keep the index instead. Kind A lists (content loaded from folders) are frozen when the game
 * starts (GrowList_Freeze, through ModLimits_FreezeAll), so nothing that holds an entry sees it
 * move during play; an Add on a frozen list fails and is counted (check LIMITS (d)).
 *
 * New items are zero-filled.
 */
#define GROW_LIST_CEILING       65535u
#define GROW_LIST_CEILING_ANIMS 32767u

typedef struct GrowList {
    void *items;
    u32 count; /* entries in use */
    u32 cap; /* room allocated */
    u32 itemSize;
    u32 ceiling;
    bool8 frozen;
    const char *what; /* names the content in errors, e.g. "characters" */
    /* Kind C handles only (GrowList_AddHandle): a check number per slot, and free slots */
    u16 *generation;
    u8 *live;
    u32 freeHint;
} GrowList;

void GrowList_Init(GrowList *l, u32 itemSize, u32 ceiling, const char *what);
/* Appends a zero-filled item and returns it. Returns NULL and writes err when the list is at its
 * ceiling ("too many <what>: the most is <ceiling>") or frozen ("<what> cannot be added once the
 * game has started"). err may be NULL. The caller adds the file and content to its own error. */
void *GrowList_Add(GrowList *l, char *err, size_t errLen);
/* The item at i, or NULL when out of range. */
void *GrowList_At(const GrowList *l, u32 i);
/* Unchecked access for hot paths (i must be < count). */
#define GROW_LIST_AT(l, type, i) (&((type *)(l)->items)[(i)])
/* Removes the last item. */
void GrowList_Pop(GrowList *l);
/* Empties the list (keeps its memory) and unfreezes it; for a reset before folders load again. */
void GrowList_Clear(GrowList *l);
/* Releases its memory; the list is empty and can be used again. */
void GrowList_Free(GrowList *l);
/* Makes sure there is room for n items in all (one allocation for a list sized after loading,
 * e.g. a character's slot table). Returns FALSE past the ceiling or when out of memory. */
bool8 GrowList_Reserve(GrowList *l, u32 n, char *err, size_t errLen);
void GrowList_Freeze(GrowList *l);

/* Adds attempted on a frozen list since start (check LIMITS (d)). */
u32 GrowList_FrozenAddAttempts(void);
void GrowList_ResetFrozenAddAttempts(void);

/*
 * ---- Kind C: handles (index plus check number) ----
 * For lists that change during play and that Lua holds handles to (sprites, timers, sounds). A
 * handle is (checkNumber << 16) | index. A released slot is reused, but its check number moves on,
 * so an old handle to it is refused (GrowList_FromHandle returns NULL), never silently reused.
 * Handle 0 is never issued (check numbers start at 1), so 0 can mean "none".
 * Use only the handle functions on such a list (not Add/Pop).
 */
typedef u32 GrowHandle;
#define GROW_HANDLE_NONE 0u
GrowHandle GrowList_AddHandle(GrowList *l, void **out, char *err, size_t errLen);
void *GrowList_FromHandle(const GrowList *l, GrowHandle h);
void GrowList_ReleaseHandle(GrowList *l, GrowHandle h);
/* Live entries, for walking a handle list: index i is live when GrowList_IsLive(l, i). */
bool8 GrowList_IsLive(const GrowList *l, u32 i);
GrowHandle GrowList_HandleOf(const GrowList *l, u32 i);
u32 GrowList_LiveCount(const GrowList *l);

/*
 * ---- NameIndex ----
 * A hash index from a name to an item's index in its list. It grows with its list (doubles when
 * over 3/4 full). It stores only indices; names are read back through nameOf, so renaming an item
 * means Remove then Put. Names are compared exactly (case-sensitive).
 */
typedef const char *(*NameIndexNameOf)(void *ud, u32 index);
typedef struct NameIndex {
    u32 *slots; /* index + 1; 0 = empty; ~0u = removed */
    u32 cap;
    u32 used;
    u32 removed;
} NameIndex;

void NameIndex_Init(NameIndex *ix);
void NameIndex_Free(NameIndex *ix);
void NameIndex_Clear(NameIndex *ix);
/* Adds or replaces the entry for name (the item at index). */
void NameIndex_Put(NameIndex *ix, const char *name, u32 index, NameIndexNameOf nameOf, void *ud);
/* The index for name, or -1. */
s32 NameIndex_Get(const NameIndex *ix, const char *name, NameIndexNameOf nameOf, void *ud);
void NameIndex_Remove(NameIndex *ix, const char *name, NameIndexNameOf nameOf, void *ud);
u32 NameIndex_Hash(const char *name);

/*
 * ---- Freeze at start ----
 * Each owner of Kind A lists registers one function that freezes them; the loader calls
 * ModLimits_FreezeAll once every folder has loaded and the resolve pass has run, just before the
 * game starts. ModLimits_UnfreezeAll is for the loader's own reset before folders load again.
 */
void ModLimits_RegisterFreeze(void (*freeze)(void), void (*unfreeze)(void));
void ModLimits_FreezeAll(void);
void ModLimits_UnfreezeAll(void);
bool8 ModLimits_Frozen(void);

/* Self-test for check LIMITS: growth, ceiling, freeze, stale handles, name index. */
bool8 GrowList_SelfTest(char *err, size_t errLen);

#endif // GUARD_PLATFORM_SHARED_GROW_LIST_H
