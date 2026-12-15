/*
 * Lists sized by content: the growable list, its Kind C handles, the name index and the freeze
 * registration (include/platform/shared/grow_list.h; LIMITS_PLAN.md Section 2, items 1 and 2).
 */

#include "platform/shared/grow_list.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u32 sFrozenAddAttempts;

/* "65,535" */
static void FormatCount(char *buf, size_t len, u32 n)
{
    if (n >= 1000)
        snprintf(buf, len, "%u,%03u", (unsigned)(n / 1000), (unsigned)(n % 1000));
    else
        snprintf(buf, len, "%u", (unsigned)n);
}

static const char *WhatOf(const GrowList *l)
{
    return (l->what != NULL && l->what[0] != '\0') ? l->what : "entries";
}

static void ErrCeiling(const GrowList *l, char *err, size_t errLen)
{
    char num[32];

    if (err == NULL || errLen == 0)
        return;
    FormatCount(num, sizeof(num), l->ceiling);
    snprintf(err, errLen, "too many %s: the most is %s", WhatOf(l), num);
}

static void ErrFrozen(const GrowList *l, char *err, size_t errLen)
{
    sFrozenAddAttempts++;
    if (err == NULL || errLen == 0)
        return;
    snprintf(err, errLen, "%s cannot be added once the game has started", WhatOf(l));
}

static void ErrMemory(const GrowList *l, char *err, size_t errLen)
{
    if (err == NULL || errLen == 0)
        return;
    snprintf(err, errLen, "out of memory adding %s", WhatOf(l));
}

void GrowList_Init(GrowList *l, u32 itemSize, u32 ceiling, const char *what)
{
    memset(l, 0, sizeof(*l));
    l->itemSize = itemSize ? itemSize : 1;
    l->ceiling = (ceiling == 0 || ceiling > GROW_LIST_CEILING) ? GROW_LIST_CEILING : ceiling;
    l->what = what;
}

/* Room for at least `need` entries (need <= ceiling): doubles, one allocation per array. The
 * handle arrays (when the list uses handles) follow the room; their new part is zeroed. */
static bool8 Grow(GrowList *l, u32 need)
{
    u32 newCap;
    void *items;

    if (need <= l->cap)
        return TRUE;
    newCap = l->cap ? l->cap : 8;
    while (newCap < need)
        newCap *= 2;
    if (newCap > l->ceiling)
        newCap = l->ceiling;
    if (newCap < need)
        newCap = need;

    items = realloc(l->items, (size_t)newCap * l->itemSize);
    if (items == NULL)
        return FALSE;
    l->items = items;

    if (l->generation != NULL) {
        u16 *gen = realloc(l->generation, (size_t)newCap * sizeof(u16));
        u8 *live;

        if (gen == NULL)
            return FALSE;
        memset(gen + l->cap, 0, (size_t)(newCap - l->cap) * sizeof(u16));
        l->generation = gen;
        live = realloc(l->live, (size_t)newCap);
        if (live == NULL)
            return FALSE; /* generation already holds newCap entries; cap stays, retried next time */
        memset(live + l->cap, 0, (size_t)(newCap - l->cap));
        l->live = live;
    }
    l->cap = newCap;
    return TRUE;
}

void *GrowList_Add(GrowList *l, char *err, size_t errLen)
{
    void *item;

    if (l->frozen) {
        ErrFrozen(l, err, errLen);
        return NULL;
    }
    if (l->count >= l->ceiling) {
        ErrCeiling(l, err, errLen);
        return NULL;
    }
    if (!Grow(l, l->count + 1)) {
        ErrMemory(l, err, errLen);
        return NULL;
    }
    item = (u8 *)l->items + (size_t)l->count * l->itemSize;
    memset(item, 0, l->itemSize);
    l->count++;
    return item;
}

void *GrowList_At(const GrowList *l, u32 i)
{
    if (i >= l->count)
        return NULL;
    return (u8 *)l->items + (size_t)i * l->itemSize;
}

void GrowList_Pop(GrowList *l)
{
    if (l->count > 0)
        l->count--;
}

void GrowList_Clear(GrowList *l)
{
    /* Handle lists keep their check numbers, so a handle given out before the Clear is refused
     * after it (the slot's next occupant gets the next number). */
    if (l->live != NULL)
        memset(l->live, 0, l->cap);
    l->count = 0;
    l->freeHint = 0;
    l->frozen = FALSE;
}

void GrowList_Free(GrowList *l)
{
    free(l->items);
    free(l->generation);
    free(l->live);
    l->items = NULL;
    l->generation = NULL;
    l->live = NULL;
    l->count = l->cap = l->freeHint = 0;
    l->frozen = FALSE;
}

bool8 GrowList_Reserve(GrowList *l, u32 n, char *err, size_t errLen)
{
    if (n <= l->cap)
        return TRUE;
    if (l->frozen) {
        /* More room would move the entries during play: refused and counted like an Add. */
        ErrFrozen(l, err, errLen);
        return FALSE;
    }
    if (n > l->ceiling) {
        ErrCeiling(l, err, errLen);
        return FALSE;
    }
    if (!Grow(l, n)) {
        ErrMemory(l, err, errLen);
        return FALSE;
    }
    return TRUE;
}

void GrowList_Freeze(GrowList *l)
{
    l->frozen = TRUE;
}

u32 GrowList_FrozenAddAttempts(void)
{
    return sFrozenAddAttempts;
}

void GrowList_ResetFrozenAddAttempts(void)
{
    sFrozenAddAttempts = 0;
}

/* ---- Kind C handles ---- */

/* `count` is the number of slots ever used (live or released); a slot is free when not live and
 * its check number can still move on (a slot at 0xFFFF is retired, never reused). */
static bool8 SlotFree(const GrowList *l, u32 i)
{
    return !l->live[i] && l->generation[i] < 0xFFFFu;
}

GrowHandle GrowList_AddHandle(GrowList *l, void **out, char *err, size_t errLen)
{
    u32 slot, i;
    u8 *item;

    if (out != NULL)
        *out = NULL;
    if (l->frozen) {
        ErrFrozen(l, err, errLen);
        return GROW_HANDLE_NONE;
    }
    if (l->generation == NULL) {
        /* First handle: the per-slot arrays start at the list's room and follow it from now on. */
        u32 n = l->cap ? l->cap : 1;

        l->generation = calloc(n, sizeof(u16));
        l->live = calloc(n, 1);
        if (l->generation == NULL || l->live == NULL) {
            free(l->generation);
            free(l->live);
            l->generation = NULL;
            l->live = NULL;
            ErrMemory(l, err, errLen);
            return GROW_HANDLE_NONE;
        }
        if (l->cap == 0 && !Grow(l, 1)) {
            ErrMemory(l, err, errLen);
            return GROW_HANDLE_NONE;
        }
    }

    /* The lowest released slot first, else a new one. freeHint: every slot below it is held or
     * retired, so the search starts there (a run of adds with no release costs nothing). */
    slot = l->count;
    for (i = l->freeHint; i < l->count; i++) {
        if (SlotFree(l, i)) {
            slot = i;
            break;
        }
    }
    if (slot == l->count) {
        if (l->count >= l->ceiling) {
            ErrCeiling(l, err, errLen);
            return GROW_HANDLE_NONE;
        }
        if (!Grow(l, l->count + 1)) {
            ErrMemory(l, err, errLen);
            return GROW_HANDLE_NONE;
        }
        l->count++;
    }
    l->freeHint = slot + 1;

    /* Check numbers run 1..0xFFFF, so no handle is 0. */
    l->generation[slot]++;
    l->live[slot] = 1;
    item = (u8 *)l->items + (size_t)slot * l->itemSize;
    memset(item, 0, l->itemSize);
    if (out != NULL)
        *out = item;
    return ((GrowHandle)l->generation[slot] << 16) | slot;
}

static s32 SlotOfHandle(const GrowList *l, GrowHandle h)
{
    u32 slot = h & 0xFFFFu;

    if (h == GROW_HANDLE_NONE || l->generation == NULL || slot >= l->count)
        return -1;
    if (!l->live[slot] || l->generation[slot] != (h >> 16))
        return -1;
    return (s32)slot;
}

void *GrowList_FromHandle(const GrowList *l, GrowHandle h)
{
    s32 slot = SlotOfHandle(l, h);

    if (slot < 0)
        return NULL;
    return (u8 *)l->items + (size_t)slot * l->itemSize;
}

void GrowList_ReleaseHandle(GrowList *l, GrowHandle h)
{
    s32 slot = SlotOfHandle(l, h);

    if (slot < 0)
        return;
    l->live[slot] = 0;
    if (SlotFree(l, (u32)slot) && (u32)slot < l->freeHint)
        l->freeHint = (u32)slot;
}

bool8 GrowList_IsLive(const GrowList *l, u32 i)
{
    return l->live != NULL && i < l->count && l->live[i];
}

GrowHandle GrowList_HandleOf(const GrowList *l, u32 i)
{
    if (!GrowList_IsLive(l, i))
        return GROW_HANDLE_NONE;
    return ((GrowHandle)l->generation[i] << 16) | i;
}

u32 GrowList_LiveCount(const GrowList *l)
{
    u32 i, n = 0;

    if (l->live == NULL)
        return 0;
    for (i = 0; i < l->count; i++)
        n += l->live[i];
    return n;
}

/* ---- NameIndex ---- */

#define NI_EMPTY   0u
#define NI_REMOVED 0xFFFFFFFFu

u32 NameIndex_Hash(const char *name)
{
    u32 h = 2166136261u; /* FNV-1a */

    while (*name != '\0') {
        h ^= (u8)*name++;
        h *= 16777619u;
    }
    return h;
}

void NameIndex_Init(NameIndex *ix)
{
    memset(ix, 0, sizeof(*ix));
}

void NameIndex_Free(NameIndex *ix)
{
    free(ix->slots);
    memset(ix, 0, sizeof(*ix));
}

void NameIndex_Clear(NameIndex *ix)
{
    if (ix->slots != NULL)
        memset(ix->slots, 0, (size_t)ix->cap * sizeof(u32));
    ix->used = 0;
    ix->removed = 0;
}

static bool8 SameName(u32 slotValue, const char *name, NameIndexNameOf nameOf, void *ud)
{
    const char *other = nameOf(ud, slotValue - 1);

    return other != NULL && strcmp(other, name) == 0;
}

/* The table position holding name, or -1. */
static s32 FindPos(const NameIndex *ix, const char *name, NameIndexNameOf nameOf, void *ud)
{
    u32 mask, i, n;

    if (ix->cap == 0 || name == NULL)
        return -1;
    mask = ix->cap - 1;
    for (i = NameIndex_Hash(name) & mask, n = 0; n < ix->cap; i = (i + 1) & mask, n++) {
        u32 v = ix->slots[i];

        if (v == NI_EMPTY)
            return -1;
        if (v != NI_REMOVED && SameName(v, name, nameOf, ud))
            return (s32)i;
    }
    return -1;
}

/* Re-places every entry in a table of newCap positions (a power of two). */
static bool8 Rehash(NameIndex *ix, u32 newCap, NameIndexNameOf nameOf, void *ud)
{
    u32 *old = ix->slots;
    u32 oldCap = ix->cap, i;
    u32 *slots = calloc(newCap, sizeof(u32));

    if (slots == NULL)
        return FALSE;
    for (i = 0; i < oldCap; i++) {
        u32 v = old[i], j;
        const char *name;

        if (v == NI_EMPTY || v == NI_REMOVED)
            continue;
        name = nameOf(ud, v - 1);
        if (name == NULL) {
            ix->used--; /* its item has no name any more: nothing can find it */
            continue;
        }
        for (j = NameIndex_Hash(name) & (newCap - 1); slots[j] != NI_EMPTY; j = (j + 1) & (newCap - 1))
            ;
        slots[j] = v;
    }
    free(old);
    ix->slots = slots;
    ix->cap = newCap;
    ix->removed = 0;
    return TRUE;
}

void NameIndex_Put(NameIndex *ix, const char *name, u32 index, NameIndexNameOf nameOf, void *ud)
{
    u32 mask, i;
    s32 at;

    if (name == NULL || index >= NI_REMOVED - 1)
        return;
    at = FindPos(ix, name, nameOf, ud);
    if (at >= 0) {
        ix->slots[at] = index + 1;
        return;
    }
    /* Names plus removed positions stay at or under 3/4 of the table. */
    if ((ix->used + ix->removed + 1) * 4 > ix->cap * 3) {
        u32 newCap = ix->cap ? ix->cap : 16;

        while ((ix->used + 1) * 4 > newCap * 3)
            newCap *= 2;
        if ((ix->used + 1) * 2 > newCap)
            newCap *= 2; /* just after a rehash the table is at most half full */
        if (!Rehash(ix, newCap, nameOf, ud))
            return;
    }
    mask = ix->cap - 1;
    for (i = NameIndex_Hash(name) & mask; ix->slots[i] != NI_EMPTY && ix->slots[i] != NI_REMOVED;
         i = (i + 1) & mask)
        ;
    if (ix->slots[i] == NI_REMOVED)
        ix->removed--;
    ix->slots[i] = index + 1;
    ix->used++;
}

s32 NameIndex_Get(const NameIndex *ix, const char *name, NameIndexNameOf nameOf, void *ud)
{
    s32 at = FindPos(ix, name, nameOf, ud);

    return at < 0 ? -1 : (s32)(ix->slots[at] - 1);
}

void NameIndex_Remove(NameIndex *ix, const char *name, NameIndexNameOf nameOf, void *ud)
{
    s32 at = FindPos(ix, name, nameOf, ud);

    if (at < 0)
        return;
    ix->slots[at] = NI_REMOVED;
    ix->used--;
    ix->removed++;
}

/* ---- Freezing at start ---- */

typedef struct {
    void (*freeze)(void);
    void (*unfreeze)(void);
} FreezeEntry;

static GrowList sFreezeFns;
static bool8 sFreezeFnsReady;
static bool8 sFrozen;

void ModLimits_RegisterFreeze(void (*freeze)(void), void (*unfreeze)(void))
{
    FreezeEntry *e;
    u32 i;

    if (freeze == NULL && unfreeze == NULL)
        return;
    if (!sFreezeFnsReady) {
        GrowList_Init(&sFreezeFns, sizeof(FreezeEntry), GROW_LIST_CEILING, "freeze functions");
        sFreezeFnsReady = TRUE;
    }
    for (i = 0; i < sFreezeFns.count; i++) {
        e = GROW_LIST_AT(&sFreezeFns, FreezeEntry, i);
        if (e->freeze == freeze && e->unfreeze == unfreeze)
            return;
    }
    e = GrowList_Add(&sFreezeFns, NULL, 0);
    if (e != NULL) {
        e->freeze = freeze;
        e->unfreeze = unfreeze;
    }
}

void ModLimits_FreezeAll(void)
{
    u32 i;

    for (i = 0; i < sFreezeFns.count; i++) {
        FreezeEntry *e = GROW_LIST_AT(&sFreezeFns, FreezeEntry, i);

        if (e->freeze != NULL)
            e->freeze();
    }
    sFrozen = TRUE;
}

void ModLimits_UnfreezeAll(void)
{
    u32 i;

    for (i = 0; i < sFreezeFns.count; i++) {
        FreezeEntry *e = GROW_LIST_AT(&sFreezeFns, FreezeEntry, i);

        if (e->unfreeze != NULL)
            e->unfreeze();
    }
    sFrozen = FALSE;
}

bool8 ModLimits_Frozen(void)
{
    return sFrozen;
}

/* ---- Self-test ---- */

typedef struct {
    u32 a, b;
} StItem;

typedef struct {
    char name[24];
} StName;

static const char *StNameOf(void *ud, u32 index)
{
    GrowList *names = ud;
    StName *n = GrowList_At(names, index);

    return (n != NULL && n->name[0] != '\0') ? n->name : NULL;
}

/* Makes the nth test name ("mod.thing_<n>", or every one of a few colliding short names). */
static StName *StAddName(GrowList *names, const char *text)
{
    StName *n = GrowList_Add(names, NULL, 0);

    if (n != NULL)
        snprintf(n->name, sizeof(n->name), "%s", text);
    return n;
}

static void StFreezeTest(void)
{
}

#define ST_CHECK(cond)                                                                            \
    do {                                                                                          \
        if (!(cond) && ok) {                                                                      \
            ok = FALSE;                                                                           \
            if (err != NULL && errLen > 0)                                                        \
                snprintf(err, errLen, "grow_list self-test: failed: %s (line %d)", #cond, __LINE__); \
        }                                                                                         \
    } while (0)

bool8 GrowList_SelfTest(char *err, size_t errLen)
{
    bool8 ok = TRUE;
    u32 savedAttempts = sFrozenAddAttempts;
    char msg[160];
    GrowList l;
    u32 i;

    if (err != NULL && errLen > 0)
        err[0] = '\0';

    /* Growth: starts empty, doubles, keeps entries, zero-fills. */
    GrowList_Init(&l, sizeof(StItem), GROW_LIST_CEILING, "test items");
    ST_CHECK(l.count == 0 && l.cap == 0 && l.items == NULL);
    for (i = 0; i < 1000; i++) {
        StItem *it = GrowList_Add(&l, msg, sizeof(msg));

        ST_CHECK(it != NULL);
        if (it == NULL)
            break;
        ST_CHECK(it->a == 0 && it->b == 0);
        it->a = i;
        it->b = i * 3;
    }
    ST_CHECK(l.count == 1000 && l.cap >= 1000 && l.cap <= 2048);
    for (i = 0; i < l.count; i++) {
        StItem *it = GrowList_At(&l, i);

        ST_CHECK(it != NULL && it->a == i && it->b == i * 3);
        ST_CHECK(GROW_LIST_AT(&l, StItem, i) == it);
    }
    ST_CHECK(GrowList_At(&l, 1000) == NULL);
    GrowList_Pop(&l);
    ST_CHECK(l.count == 999);
    ST_CHECK(GrowList_Reserve(&l, 5000, msg, sizeof(msg)) && l.cap >= 5000 && l.count == 999);
    ST_CHECK(GROW_LIST_AT(&l, StItem, 998)->a == 998);

    /* Freeze: Add and growth refused and counted, the message names the content; Clear unfreezes. */
    GrowList_Freeze(&l);
    msg[0] = '\0';
    ST_CHECK(GrowList_Add(&l, msg, sizeof(msg)) == NULL);
    ST_CHECK(strstr(msg, "test items") != NULL && strstr(msg, "started") != NULL);
    ST_CHECK(GrowList_Reserve(&l, l.cap, msg, sizeof(msg)));
    ST_CHECK(!GrowList_Reserve(&l, l.cap + 1, msg, sizeof(msg)));
    ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) == GROW_HANDLE_NONE);
    ST_CHECK(sFrozenAddAttempts == savedAttempts + 3);
    ST_CHECK(l.count == 999 && GROW_LIST_AT(&l, StItem, 5)->a == 5);
    GrowList_Clear(&l);
    ST_CHECK(!l.frozen && l.count == 0 && GrowList_Add(&l, NULL, 0) != NULL);
    GrowList_Free(&l);
    ST_CHECK(l.items == NULL && l.cap == 0 && l.count == 0);

    /* Ceiling: all 65,535 fit, the next is refused with a message naming content and ceiling. */
    GrowList_Init(&l, sizeof(u16), GROW_LIST_CEILING, "test sprites");
    for (i = 0; i < GROW_LIST_CEILING; i++) {
        if (GrowList_Add(&l, msg, sizeof(msg)) == NULL)
            break;
    }
    ST_CHECK(l.count == GROW_LIST_CEILING && l.cap == GROW_LIST_CEILING);
    msg[0] = '\0';
    ST_CHECK(GrowList_Add(&l, msg, sizeof(msg)) == NULL);
    ST_CHECK(strstr(msg, "too many test sprites") != NULL && strstr(msg, "65,535") != NULL);
    ST_CHECK(!GrowList_Reserve(&l, GROW_LIST_CEILING + 1, msg, sizeof(msg)));
    GrowList_Free(&l);

    GrowList_Init(&l, 4, GROW_LIST_CEILING_ANIMS, "animations");
    ST_CHECK(GrowList_Reserve(&l, GROW_LIST_CEILING_ANIMS, msg, sizeof(msg)));
    for (i = 0; i < GROW_LIST_CEILING_ANIMS; i++)
        GrowList_Add(&l, NULL, 0);
    msg[0] = '\0';
    ST_CHECK(l.count == GROW_LIST_CEILING_ANIMS);
    ST_CHECK(GrowList_Add(&l, msg, sizeof(msg)) == NULL && strstr(msg, "32,767") != NULL);
    GrowList_Free(&l);

    /* Kind C handles: survive growth, stale ones refused, a slot reused with a new check number. */
    {
        GrowHandle first, h, reused;
        StItem *p = NULL;

        GrowList_Init(&l, sizeof(StItem), 100, "test timers");
        first = GrowList_AddHandle(&l, (void **)&p, msg, sizeof(msg));
        ST_CHECK(first != GROW_HANDLE_NONE && p != NULL);
        if (p != NULL)
            p->a = 77;
        for (i = 1; i < 100; i++)
            ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) != GROW_HANDLE_NONE);
        ST_CHECK(GrowList_LiveCount(&l) == 100);
        p = GrowList_FromHandle(&l, first);
        ST_CHECK(p != NULL && p->a == 77);
        msg[0] = '\0';
        ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) == GROW_HANDLE_NONE);
        ST_CHECK(strstr(msg, "test timers") != NULL && strstr(msg, "100") != NULL);

        GrowList_ReleaseHandle(&l, first);
        ST_CHECK(GrowList_FromHandle(&l, first) == NULL && GrowList_LiveCount(&l) == 99);
        ST_CHECK(!GrowList_IsLive(&l, first & 0xFFFF));
        GrowList_ReleaseHandle(&l, first); /* stale: nothing */
        ST_CHECK(GrowList_LiveCount(&l) == 99);
        reused = GrowList_AddHandle(&l, (void **)&p, msg, sizeof(msg));
        ST_CHECK(reused != GROW_HANDLE_NONE && reused != first && (reused & 0xFFFF) == (first & 0xFFFF));
        ST_CHECK(p != NULL && p->a == 0);
        ST_CHECK(GrowList_FromHandle(&l, first) == NULL && GrowList_FromHandle(&l, reused) == p);
        ST_CHECK(GrowList_HandleOf(&l, reused & 0xFFFF) == reused);
        ST_CHECK(GrowList_FromHandle(&l, GROW_HANDLE_NONE) == NULL);
        ST_CHECK(GrowList_FromHandle(&l, (1u << 16) | 5000) == NULL);

        /* A slot cycled until its check number would wrap is retired, never reused. */
        h = reused;
        for (i = 0; i < 70000; i++) {
            u32 slot = h & 0xFFFF;

            GrowList_ReleaseHandle(&l, h);
            if (l.generation[slot] == 0xFFFF)
                break;
            h = GrowList_AddHandle(&l, NULL, msg, sizeof(msg));
            ST_CHECK((h & 0xFFFF) == slot);
        }
        ST_CHECK(l.generation[h & 0xFFFF] == 0xFFFF && GrowList_FromHandle(&l, h) == NULL);
        ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) == GROW_HANDLE_NONE);

        /* Clear: every earlier handle is refused afterwards. */
        h = GrowList_HandleOf(&l, 3);
        ST_CHECK(h != GROW_HANDLE_NONE);
        GrowList_Clear(&l);
        ST_CHECK(GrowList_FromHandle(&l, h) == NULL && GrowList_LiveCount(&l) == 0);
        for (i = 0; i < 10; i++)
            ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) != h);
        ST_CHECK(GrowList_FromHandle(&l, h) == NULL);
        GrowList_Free(&l);

        /* Handles before any room exists, then growth across many doublings. */
        GrowList_Init(&l, sizeof(StItem), GROW_LIST_CEILING, "test sounds");
        first = GrowList_AddHandle(&l, (void **)&p, msg, sizeof(msg));
        if (p != NULL)
            p->b = 9;
        for (i = 0; i < 5000; i++)
            ST_CHECK(GrowList_AddHandle(&l, NULL, msg, sizeof(msg)) != GROW_HANDLE_NONE);
        p = GrowList_FromHandle(&l, first);
        ST_CHECK(p != NULL && p->b == 9 && GrowList_LiveCount(&l) == 5001);
        GrowList_Free(&l);
    }

    /* Name index: put/get/replace/remove and growth over a real list of names. */
    {
        GrowList names;
        NameIndex ix;
        char text[24];

        GrowList_Init(&names, sizeof(StName), GROW_LIST_CEILING, "test names");
        NameIndex_Init(&ix);
        ST_CHECK(NameIndex_Get(&ix, "sonic", StNameOf, &names) == -1);
        for (i = 0; i < 20000; i++) {
            snprintf(text, sizeof(text), "mod.thing_%u", (unsigned)i);
            StAddName(&names, text);
            NameIndex_Put(&ix, text, i, StNameOf, &names);
        }
        ST_CHECK(names.count == 20000 && ix.used == 20000 && ix.cap * 3 >= 20000 * 4);
        for (i = 0; i < 20000; i += 7) {
            snprintf(text, sizeof(text), "mod.thing_%u", (unsigned)i);
            ST_CHECK(NameIndex_Get(&ix, text, StNameOf, &names) == (s32)i);
        }
        ST_CHECK(NameIndex_Get(&ix, "mod.thing_20000", StNameOf, &names) == -1);
        /* Replace: the name now points at another item (one with the same name). */
        StAddName(&names, "mod.thing_5");
        NameIndex_Put(&ix, "mod.thing_5", 20000, StNameOf, &names);
        ST_CHECK(NameIndex_Get(&ix, "mod.thing_5", StNameOf, &names) == 20000 && ix.used == 20000);
        for (i = 0; i < 20000; i += 2) {
            snprintf(text, sizeof(text), "mod.thing_%u", (unsigned)i);
            NameIndex_Remove(&ix, text, StNameOf, &names);
        }
        ST_CHECK(ix.used == 10000);
        ST_CHECK(NameIndex_Get(&ix, "mod.thing_4", StNameOf, &names) == -1);
        ST_CHECK(NameIndex_Get(&ix, "mod.thing_3", StNameOf, &names) == 3);
        ST_CHECK(NameIndex_Get(&ix, "mod.thing_19999", StNameOf, &names) == 19999);
        NameIndex_Remove(&ix, "not there", StNameOf, &names);
        ST_CHECK(ix.used == 10000);

        /* Collisions: a small table where names land on one another; removal keeps later ones found;
         * churn reclaims removed positions instead of filling the table. */
        NameIndex_Free(&ix);
        GrowList_Clear(&names);
        NameIndex_Init(&ix);
        {
            static const char *const shortNames[] = { "a", "b", "c", "d", "e", "f", "g", "h", "ab", "ba", "abc" };
            u32 n = sizeof(shortNames) / sizeof(shortNames[0]);
            u32 mask, collided = 0, j;

            for (i = 0; i < n; i++) {
                StAddName(&names, shortNames[i]);
                NameIndex_Put(&ix, shortNames[i], i, StNameOf, &names);
            }
            mask = ix.cap - 1;
            for (i = 0; i < n; i++)
                for (j = i + 1; j < n; j++)
                    collided += (NameIndex_Hash(shortNames[i]) & mask) == (NameIndex_Hash(shortNames[j]) & mask);
            ST_CHECK(collided > 0 || ix.cap == 16); /* 11 names in 16 positions */
            for (i = 0; i < n; i++)
                ST_CHECK(NameIndex_Get(&ix, shortNames[i], StNameOf, &names) == (s32)i);
            NameIndex_Remove(&ix, "a", StNameOf, &names);
            NameIndex_Remove(&ix, "c", StNameOf, &names);
            for (i = 0; i < n; i++)
                ST_CHECK(NameIndex_Get(&ix, shortNames[i], StNameOf, &names) == ((i == 0 || i == 2) ? -1 : (s32)i));
            StAddName(&names, "churn");
            for (i = 0; i < 10000; i++) {
                NameIndex_Put(&ix, "churn", n, StNameOf, &names);
                NameIndex_Remove(&ix, "churn", StNameOf, &names);
            }
            ST_CHECK(ix.cap <= 64);
            ST_CHECK(NameIndex_Get(&ix, "abc", StNameOf, &names) == 10);
            NameIndex_Clear(&ix);
            ST_CHECK(ix.used == 0 && NameIndex_Get(&ix, "b", StNameOf, &names) == -1);
        }

        /* Forced collisions: every name in one position (a table of 16, all hashing alike mod 16). */
        NameIndex_Free(&ix);
        GrowList_Clear(&names);
        NameIndex_Init(&ix);
        {
            u32 put = 0;

            for (i = 0; put < 10 && i < 100000; i++) {
                snprintf(text, sizeof(text), "c%u", (unsigned)i);
                if ((NameIndex_Hash(text) & 15) == 5) {
                    StAddName(&names, text);
                    NameIndex_Put(&ix, text, names.count - 1, StNameOf, &names);
                    put++;
                }
            }
            ST_CHECK(put == 10 && ix.cap == 16);
            for (i = 0; i < names.count; i++)
                ST_CHECK(NameIndex_Get(&ix, GROW_LIST_AT(&names, StName, i)->name, StNameOf, &names) == (s32)i);
            NameIndex_Remove(&ix, GROW_LIST_AT(&names, StName, 0)->name, StNameOf, &names);
            NameIndex_Remove(&ix, GROW_LIST_AT(&names, StName, 4)->name, StNameOf, &names);
            for (i = 0; i < names.count; i++)
                ST_CHECK(NameIndex_Get(&ix, GROW_LIST_AT(&names, StName, i)->name, StNameOf, &names)
                         == ((i == 0 || i == 4) ? -1 : (s32)i));
        }
        NameIndex_Free(&ix);
        GrowList_Free(&names);
    }

    /* Freeze registration: a pair registered twice is kept once. (The test entry is taken out again
     * at once; FreezeAll is not called here, since it would freeze the loader's real lists.) */
    {
        u32 before = sFreezeFns.count;

        ModLimits_RegisterFreeze(StFreezeTest, NULL);
        ModLimits_RegisterFreeze(StFreezeTest, NULL);
        ST_CHECK(sFreezeFns.count == before + 1);
        ST_CHECK(GROW_LIST_AT(&sFreezeFns, FreezeEntry, before)->freeze == StFreezeTest);
        GrowList_Pop(&sFreezeFns);
    }

    sFrozenAddAttempts = savedAttempts;
    return ok;
}
