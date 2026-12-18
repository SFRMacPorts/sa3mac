/* The sprite store: animations as pictures. See sprite_store.h. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "sprite.h"
#include "animation_commands.h"
#include "data/sprite_data.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/sprite_store.h"

#define GAME_TITLE_ACTIVE  SPRITE_STORE_ANIMATIONS

/* A pose's collision box (Step 3C2 item 3): what a "show" step (or its animation) gives. */
enum {
    POSE_BOX_UNSET = 0, /* none given: the move's shape is in force */
    POSE_BOX_SIZE,      /* { width, height } */
    POSE_BOX_SHAPE,     /* a shape name of the character showing it ("curled") */
    POSE_BOX_OFF,       /* "none": none, even when the animation gives one */
};
typedef struct {
    u8 kind;
    u16 w, h;
    char shape[MOD_CHAR_SHAPE_NAME_LEN];
} PoseBox;
/* the collision box of one "show" of a variant: its first word is word `at` of the variant */
typedef struct {
    s32 at;
    PoseBox box;
} PoseBoxAt;

typedef struct {
    bool8 used;
    bool8 game;
    char name[SPRITE_NAME_MAX];
    char modId[64];
    s32 aliasOf;          /* -1, or the animation it plays */
    u16 colors;
    u16 variantCount;
    u16 frameCount;
    s32 **variants;       /* compiled commands */
    const AnimOpRecord **variantPtrs;
    SpriteFrame *frames;
    char **frameFiles;
    u16 *recolors;
    u16 recolorCount;
    s16 row;
    /* collision boxes per pose (NULL when the animation gives none, as the game's own): for each
     * variant, every "show" in order with the box it gives (its own, else the animation's) */
    PoseBoxAt **poseShows;
    u16 *poseShowCounts;
} Anim;

/*
 * The animations by number (LIMITS_PLAN.md Section 2): a list that grows with the content, up to
 * 32,767 numbers in all (the game's 1,524 included; animation numbers are signed 16-bit). Each
 * animation is allocated on its own and the list holds pointers, so an animation never moves when
 * the list grows (game screens make picture animations during play: options_menu.c).
 */
static GrowList sAnimList; /* of Anim * */
#define ANIM(n) (*GROW_LIST_AT(&sAnimList, Anim *, (n)))
#define TOTAL   ((int)sAnimList.count)
/* names to numbers: each name maps to the lowest used number that has it */
static NameIndex sAnimNames;
static u32 sDupNames; /* names given to more than one used number since the index was rebuilt */
static char sFullReason[200];

/* the tables the engine draws from, sized to the list's room */
static const AnimOpRecord ***sAnimPtrs;
static const SpriteFrame **sFramePtrs;
static u16 *sFrameCounts;
static u16 *sVariantCounts;
static u16 *sColors;
static u32 sPublishedCap;
static SpriteAssetSet sTables;
static bool32 sReady;

/* the game's animations as read at start, to put back after the mods */
static Anim sGameAnims[GAME_TITLE_ACTIVE];

/* files for sa3.assets: one per game animation, then one per game picture */
typedef struct {
    char *path;       /* "sprites/<id as a path>/<file>" (allocated: the game's files are read once) */
    u32 picture;      /* PICTURE_NONE for an animation file */
    u32 gamePicture;
    int anim;
    char modId[64];
} StoreFile;
static StoreFile *sFiles;
static char *sFilePathPool;
static int sFileCount, sFileCap;

const SpriteAssetSet *SpriteStore_Tables(void) { return &sTables; }
int SpriteStore_Count(void) { return TOTAL; }
const char *SpriteStore_FullReason(void) { return sFullReason; }

static const char *AnimNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sAnimList.count && ANIM(i)->used) ? ANIM(i)->name : "";
}

/* Before number n's name or use changes: its name stops naming it (the next number with that
 * name, if any, takes it). */
static void NameDrop(int n)
{
    const Anim *a = ANIM(n);
    if (!a->used || a->name[0] == '\0' || NameIndex_Get(&sAnimNames, a->name, AnimNameOf, NULL) != n) {
        return;
    }
    NameIndex_Remove(&sAnimNames, a->name, AnimNameOf, NULL);
    for (int m = 0; sDupNames > 0 && m < TOTAL; m++) {
        if (m != n && ANIM(m)->used && strcmp(ANIM(m)->name, a->name) == 0) {
            NameIndex_Put(&sAnimNames, a->name, (u32)m, AnimNameOf, NULL);
            break;
        }
    }
}

/* After number n got its name: it names n unless a lower used number has it. */
static void NameAdd(int n)
{
    const Anim *a = ANIM(n);
    s32 cur;
    if (!a->used || a->name[0] == '\0') {
        return;
    }
    cur = NameIndex_Get(&sAnimNames, a->name, AnimNameOf, NULL);
    if (cur == n) {
        return;
    }
    if (cur >= 0) {
        sDupNames++;
    }
    if (cur < 0 || n < cur) {
        NameIndex_Put(&sAnimNames, a->name, (u32)n, AnimNameOf, NULL);
    }
}

static void NameRebuild(void)
{
    NameIndex_Clear(&sAnimNames);
    sDupNames = 0;
    for (int n = 0; n < TOTAL; n++) {
        NameAdd(n);
    }
}

/* The published tables follow the list's room (the engine reads them through gSpriteTableBase,
 * which points at sTables). */
static bool32 GrowPublished(void)
{
    u32 cap = sAnimList.cap;
    if (cap <= sPublishedCap) {
        return TRUE;
    }
    const AnimOpRecord ***ap = (const AnimOpRecord ***)realloc(sAnimPtrs, sizeof(*ap) * cap);
    if (ap != NULL) {
        sAnimPtrs = ap;
    }
    const SpriteFrame **fp = (const SpriteFrame **)realloc(sFramePtrs, sizeof(*fp) * cap);
    if (fp != NULL) {
        sFramePtrs = fp;
    }
    u16 *fc = (u16 *)realloc(sFrameCounts, sizeof(u16) * cap);
    if (fc != NULL) {
        sFrameCounts = fc;
    }
    u16 *vc = (u16 *)realloc(sVariantCounts, sizeof(u16) * cap);
    if (vc != NULL) {
        sVariantCounts = vc;
    }
    u16 *co = (u16 *)realloc(sColors, sizeof(u16) * cap);
    if (co != NULL) {
        sColors = co;
    }
    if (ap == NULL || fp == NULL || fc == NULL || vc == NULL || co == NULL) {
        return FALSE;
    }
    for (u32 i = sPublishedCap; i < cap; i++) {
        sAnimPtrs[i] = NULL;
        sFramePtrs[i] = NULL;
        sFrameCounts[i] = 0;
        sVariantCounts[i] = 0;
        sColors[i] = COLORS_NONE;
    }
    sPublishedCap = cap;
    sTables.animations = (const AnimOpRecord **const *)sAnimPtrs;
    sTables.frames = (const SpriteFrame *const *)sFramePtrs;
    sTables.frameCounts = sFrameCounts;
    sTables.variantCounts = sVariantCounts;
    sTables.colors = sColors;
    return TRUE;
}

/* One more number at the end of the list (empty); FALSE with sFullReason past the ceiling. */
static bool32 AppendNumber(void)
{
    char err[160];
    Anim *a;
    Anim **slot;
    if (sAnimList.itemSize == 0) {
        GrowList_Init(&sAnimList, sizeof(Anim *), GROW_LIST_CEILING_ANIMS, "animations");
        NameIndex_Init(&sAnimNames);
    }
    a = (Anim *)calloc(1, sizeof(Anim));
    if (a == NULL) {
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for another animation");
        return FALSE;
    }
    slot = (Anim **)GrowList_Add(&sAnimList, err, sizeof(err));
    if (slot == NULL) {
        free(a);
        snprintf(sFullReason, sizeof(sFullReason), "%s (animation numbers are 16-bit with -1 for none)", err);
        return FALSE;
    }
    a->aliasOf = -1;
    *slot = a;
    if (!GrowPublished()) {
        GrowList_Pop(&sAnimList);
        free(a);
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for another animation");
        return FALSE;
    }
    return TRUE;
}

int SpriteStore_CmdWords(s32 cmdId)
{
    switch (cmdId) {
        case -2: return 2;   /* colors */
        case -3: return 2;   /* loop */
        case -4: return 1;   /* end */
        case -5: return 2;   /* sound */
        case -6: return 4;   /* a box (16-bit edges) */
        case -7: return 2;   /* move */
        case -9: return 2;   /* goto */
        case -11: return 2;  /* priority */
        case -12: return 2;  /* order */
        case -13: return 2;  /* look */
        default: return (cmdId >= 0) ? 2 : 1;
    }
}

static void FreeAnimData(Anim *a);

/* Empties number n; the game's own buffers are kept (they come back at a reset). */
static void ReleaseAnim(int n)
{
    NameDrop(n);
    if (n < GAME_TITLE_ACTIVE && sReady && (*ANIM(n)).variants == sGameAnims[n].variants && (*ANIM(n)).frames == sGameAnims[n].frames) {
        memset(&(*ANIM(n)), 0, sizeof(Anim));
        (*ANIM(n)).aliasOf = -1;
    } else {
        FreeAnimData(&(*ANIM(n)));
    }
}

/* An animation answers every variant number up to VARIANT_SLOTS: one it does not have plays its
 * first (as Step 3A's did), so a character's animation with fewer variants than the game asks of
 * that state still plays. */
#define VARIANT_SLOTS 32
static const AnimOpRecord **NewVariantPtrs(int count)
{
    return (const AnimOpRecord **)calloc((size_t)(count > VARIANT_SLOTS ? count : VARIANT_SLOTS), sizeof(AnimOpRecord *));
}
static void PadVariantPtrs(const AnimOpRecord **ptrs, int count)
{
    for (int v = count; v < VARIANT_SLOTS; v++) {
        ptrs[v] = ptrs[0];
    }
}

static void Publish(int n)
{
    const Anim *a = &(*ANIM(n));
    int src = n;
    for (int guard = 0; guard < 8 && (*ANIM(src)).used && (*ANIM(src)).aliasOf >= 0; guard++) {
        src = (*ANIM(src)).aliasOf;
    }
    a = &(*ANIM(src));
    if (!(*ANIM(n)).used || !a->used || a->variantCount == 0) {
        sAnimPtrs[n] = NULL;
        sFramePtrs[n] = NULL;
        sFrameCounts[n] = 0;
        sVariantCounts[n] = 0;
        sColors[n] = COLORS_NONE;
        return;
    }
    sAnimPtrs[n] = (const AnimOpRecord **)a->variantPtrs;
    sFramePtrs[n] = a->frames;
    sFrameCounts[n] = a->frameCount;
    sVariantCounts[n] = a->variantCount;
    sColors[n] = a->colors;
}

static void PublishAll(void)
{
    for (int n = 0; n < TOTAL; n++) {
        Publish(n);
    }
    for (u32 n = (u32)TOTAL; n < sPublishedCap; n++) {
        sAnimPtrs[n] = NULL;
        sFramePtrs[n] = NULL;
        sFrameCounts[n] = 0;
        sVariantCounts[n] = 0;
        sColors[n] = COLORS_NONE;
    }
}

static s32 **PackVariants(s32 *const *vars, const int *lens, int count, const AnimOpRecord **variantPtrs)
{
    int n = (count > 0) ? count : 1;
    size_t ptrBytes = (size_t)n * sizeof(s32 *);
    size_t totalWords = 0;
    char *blk;
    s32 **ptrs;
    s32 *dst;
    for (int i = 0; i < count; i++) {
        totalWords += (size_t)lens[i];
    }
    blk = (char *)malloc(ptrBytes + totalWords * sizeof(s32));
    if (blk == NULL) {
        return NULL;
    }
    ptrs = (s32 **)blk;
    dst = (s32 *)(blk + ptrBytes);
    if (count == 0) {
        ptrs[0] = NULL;
    }
    for (int i = 0; i < count; i++) {
        size_t words = (size_t)lens[i];
        ptrs[i] = dst;
        if (words > 0 && vars[i] != NULL) {
            memcpy(dst, vars[i], words * sizeof(s32));
        }
        if (variantPtrs != NULL) {
            variantPtrs[i] = (const AnimOpRecord *)dst;
        }
        dst += words;
    }
    return ptrs;
}

static char **PackFrameFiles(char *const *files, int count)
{
    size_t ptrBytes;
    size_t strBytes = 0;
    char *blk;
    char **ptrs;
    char *dst;
    if (count <= 0) {
        return NULL;
    }
    ptrBytes = (size_t)count * sizeof(char *);
    for (int i = 0; i < count; i++) {
        strBytes += (files[i] != NULL) ? (strlen(files[i]) + 1u) : 1u;
    }
    blk = (char *)malloc(ptrBytes + strBytes);
    if (blk == NULL) {
        return NULL;
    }
    ptrs = (char **)blk;
    dst = blk + ptrBytes;
    for (int i = 0; i < count; i++) {
        const char *s = (files[i] != NULL) ? files[i] : "";
        size_t len = strlen(s) + 1u;
        ptrs[i] = dst;
        memcpy(dst, s, len);
        dst += len;
    }
    return ptrs;
}

static void FreeAnimData(Anim *a)
{
    free(a->variants);
    free(a->variantPtrs);
    free(a->frames);
    free(a->frameFiles);
    free(a->recolors);
    if (a->poseShows != NULL) {
        for (int v = 0; v < a->variantCount; v++) {
            free(a->poseShows[v]);
        }
    }
    free(a->poseShows);
    free(a->poseShowCounts);
    memset(a, 0, sizeof(*a));
    a->aliasOf = -1;
}

int SpriteStore_FindAnim(const char *name)
{
    if (name == NULL || *name == '\0') {
        return -1;
    }
    return NameIndex_Get(&sAnimNames, name, AnimNameOf, NULL);
}

const char *SpriteStore_AnimName(int number) { return (number >= 0 && number < TOTAL && (*ANIM(number)).used) ? (*ANIM(number)).name : ""; }

const char *SpriteStore_AnimMod(int number)
{
    return (number >= 0 && number < TOTAL && (*ANIM(number)).used && (*ANIM(number)).modId[0]) ? (*ANIM(number)).modId : NULL;
}

bool32 SpriteStore_GetAnim(int number, SpriteStoreAnim *out)
{
    const Anim *a;
    memset(out, 0, sizeof(*out));
    if (number < 0 || number >= TOTAL || !(*ANIM(number)).used) {
        return FALSE;
    }
    a = &(*ANIM(number));
    while (a->aliasOf >= 0) {
        a = &(*ANIM(a->aliasOf));
    }
    out->variantCount = a->variantCount;
    out->frameCount = a->frameCount;
    out->variants = (const AnimOpRecord *const *)a->variantPtrs;
    out->frames = a->frames;
    out->colors = a->colors;
    out->frameFiles = (const char *const *)a->frameFiles;
    return TRUE;
}

bool32 SpriteStore_Recolors(int number, const u16 **lists, int *count, int *row)
{
    const Anim *a;
    if (number < 0 || number >= TOTAL || !(*ANIM(number)).used) {
        return FALSE;
    }
    a = &(*ANIM(number));
    while (a->aliasOf >= 0) {
        a = &(*ANIM(a->aliasOf));
    }
    *lists = a->recolors;
    *count = a->recolorCount;
    *row = a->row;
    return a->recolorCount > 0 || a->row >= 0;
}

/* ---------- collision boxes per pose; boxes and pictures that follow the collision box (Step 3C2) ---------- */

/* The animation that plays for `number` (an alias plays its target's). */
static const Anim *PlayedAnim(int number)
{
    const Anim *a;
    if (number < 0 || number >= TOTAL || !(*ANIM(number)).used) {
        return NULL;
    }
    a = &(*ANIM(number));
    for (int guard = 0; guard < 8 && a->aliasOf >= 0; guard++) {
        a = &(*ANIM(a->aliasOf));
    }
    return (a->aliasOf >= 0 || !a->used) ? NULL : a;
}

bool32 SpriteStore_PoseCollision(u16 anim, u8 variant, int step, u16 *w, u16 *h, const char **shapeName)
{
    const Anim *a = PlayedAnim(anim);
    const PoseBoxAt *list;
    const PoseBox *box;
    int count;
    if (a == NULL || a->poseShows == NULL || a->variantCount == 0) {
        return FALSE;
    }
    if (variant >= a->variantCount) {
        variant = 0; /* a variant it does not have plays its first (NewVariantPtrs) */
    }
    list = a->poseShows[variant];
    count = a->poseShowCounts[variant];
    if (list == NULL || count == 0) {
        return FALSE;
    }
    /* the "show" the cursor has just passed (a show is 2 words; before the first, the first) */
    box = &list[0].box;
    for (int k = 1; k < count && list[k].at + 2 <= step; k++) {
        box = &list[k].box;
    }
    switch (box->kind) {
        case POSE_BOX_SIZE:
            *w = box->w;
            *h = box->h;
            *shapeName = NULL;
            return TRUE;
        case POSE_BOX_SHAPE:
            *shapeName = box->shape;
            return TRUE;
        default:
            return FALSE;
    }
}

/* The character whose animation `anim` is: the one whose id its name starts with ("sonic.idle" is
 * Sonic's; a character's animations are named "<character id>.<animation>"). An alias is its
 * target's. NULL when no character has it. */
static const ModCharDef *AnimOwner(u16 anim)
{
    const ModCharDef *best = NULL;
    const char *name;
    size_t bestLen = 0;
    int n = anim;
    for (int guard = 0; guard < 8 && n >= 0 && n < TOTAL && (*ANIM(n)).used && (*ANIM(n)).aliasOf >= 0; guard++) {
        n = (*ANIM(n)).aliasOf;
    }
    name = SpriteStore_AnimName(n);
    if (name[0] == '\0') {
        return NULL;
    }
    for (int i = 0; i < ModChar_GetCount(); i++) {
        const ModCharDef *d = ModChar_Get(i);
        size_t len;
        if (d == NULL || d->id[0] == '\0') {
            continue;
        }
        len = strlen(d->id);
        if (len > bestLen && strncmp(name, d->id, len) == 0 && name[len] == '.') {
            best = d;
            bestLen = len;
        }
    }
    return best;
}

static bool32 CharShape(const ModCharDef *d, const char *shape, u16 *w, u16 *h)
{
    int i = (d != NULL && shape != NULL) ? ModChar_FindShape(d, shape) : -1;
    if (i < 0 || !d->shapes[i].used) {
        return FALSE;
    }
    *w = d->shapes[i].w;
    *h = d->shapes[i].h;
    return TRUE;
}

bool32 SpriteStore_AnimMadeForBox(u16 anim, u16 *w, u16 *h) { return CharShape(AnimOwner(anim), "standing", w, h); }

/*
 * The box the pose `s` shows was made for, when it is `owner`'s: the box the pose gives (a size as
 * written; a shape name as the owner's shape of that name), else the owner's shape of the name in
 * force (`inShape`: a rolling pose was made for the owner's "curled"), else the owner's standing box.
 */
static bool32 PoseMadeFor(const ModCharDef *owner, const SpriteInstance *s, const char *inShape, u16 *w, u16 *h)
{
    const char *shape = NULL;
    if (SpriteStore_PoseCollision(s->animId, s->variant, s->scriptPos, w, h, &shape)) {
        if (shape == NULL || CharShape(owner, shape, w, h)) {
            return TRUE;
        }
    } else if (CharShape(owner, inShape, w, h)) {
        return TRUE;
    }
    return CharShape(owner, "standing", w, h);
}

/* The sprites of players whose boxes or pictures follow the collision box. Only borrowed poses (and a
 * mod's poses with no origin) put one here, so the five vanilla characters never do. */
#define FOLLOW_MAX 32
typedef struct {
    const SpriteInstance *s;
    u32 stamp;        /* gFrameCounter when SpriteStore_FollowCollision last saw it */
    s16 shift;        /* how far its poses move down, in the sprite's own frame (pixels) */
    u16 feetHalf;     /* half the box in force's height: where a pose with no origin stands */
    bool8 scaled;     /* boxes 0 and 1 hold `written`, scaled from `raw` */
    bool8 dirty[2];   /* an animation step set the box since */
    HitboxSlot raw[2];    /* the boxes as the animation (or game code) set them */
    HitboxSlot written[2];
    SpriteFrame frame; /* what SpriteGetFrame gives for it */
} Follow;
static Follow sFollow[FOLLOW_MAX];
static int sFollowCount;

static Follow *FindFollow(const SpriteInstance *s)
{
    for (int i = 0; i < sFollowCount; i++) {
        if (sFollow[i].s == s) {
            return &sFollow[i];
        }
    }
    return NULL;
}

static void DropFollow(Follow *e)
{
    *e = sFollow[--sFollowCount];
}

static Follow *NewFollow(const SpriteInstance *s)
{
    Follow *e;
    for (int i = 0; i < sFollowCount; i++) {
        if (gFrameCounter - sFollow[i].stamp > 1) {
            DropFollow(&sFollow[i--]); /* a sprite no player has shown lately */
        }
    }
    if (sFollowCount == FOLLOW_MAX) {
        return NULL;
    }
    e = &sFollow[sFollowCount++];
    memset(e, 0, sizeof(*e));
    e->s = s;
    return e;
}

void SpriteStore_BoxWritten(const SpriteInstance *s, int slot)
{
    Follow *e;
    if (sFollowCount == 0 || slot < 0 || slot > 1 || (e = FindFollow(s)) == NULL) {
        return;
    }
    e->dirty[slot] = TRUE;
}

const SpriteFrame *SpriteStore_SpriteFrame(const SpriteInstance *s, const SpriteFrame *f)
{
    Follow *e;
    if (sFollowCount == 0 || (e = FindFollow(s)) == NULL || gFrameCounter - e->stamp > 1) {
        return f;
    }
    if (f->defaultOrigin && e->feetHalf != 0) {
        /* stands with its bottom centre on the bottom of the box in force */
        e->frame = *f;
        e->frame.originY = (s16)(f->height - e->feetHalf);
        return &e->frame;
    }
    if (e->shift != 0) {
        e->frame = *f;
        e->frame.originY = (s16)(f->originY - e->shift);
        return &e->frame;
    }
    return f;
}

/* v * in / made, rounded to the nearest pixel, within the box limits */
static s16 ScaleEdge(s32 v, s32 in, s32 made)
{
    s32 n = v * in;
    s32 r = (n >= 0) ? (n + made / 2) / made : -((-n + made / 2) / made);
    return (s16)((r > RECT16_EDGE_MAX) ? RECT16_EDGE_MAX : (r < -RECT16_EDGE_MAX) ? -RECT16_EDGE_MAX : r);
}

static void FollowSprite(const ModCharDef *def, SpriteInstance *s, u16 inW, u16 inH, const char *inShape)
{
    const ModCharDef *owner = AnimOwner(s->animId);
    const SpriteFrame *frame = NULL;
    bool32 borrowed = (owner != NULL && def != NULL && strcmp(owner->id, def->id) != 0);
    bool32 scale = FALSE, feet;
    s16 shift = 0;
    u16 mw = 0, mh = 0;
    Follow *e = FindFollow(s);
    if (s->frameIdx != (u32)-1 && s->animId < TOTAL && sFramePtrs[s->animId] != NULL && s->frameIdx < sFrameCounts[s->animId]) {
        frame = &sFramePtrs[s->animId][s->frameIdx];
    }
    feet = (frame != NULL && frame->defaultOrigin);
    if (borrowed && inW != 0 && inH != 0 && PoseMadeFor(owner, s, inShape, &mw, &mh)) {
        /* the bottom of the box the pose was made for sits on the bottom of this one */
        shift = (s16)(((s32)inH - (s32)mh) / 2);
        scale = def->boxesFollowCollision && (mw != inW || mh != inH);
    }
    if (shift == 0 && !scale && !feet) {
        if (e != NULL) {
            /* nothing follows any more: the boxes as the animation set them */
            for (int k = 0; k < 2 && e->scaled && gFrameCounter - e->stamp <= 1; k++) {
                if (!e->dirty[k] && memcmp(&s->hitboxSlots[k], &e->written[k], sizeof(HitboxSlot)) == 0) {
                    s->hitboxSlots[k] = e->raw[k];
                }
            }
            DropFollow(e);
        }
        return;
    }
    if (e == NULL && (e = NewFollow(s)) == NULL) {
        return;
    }
    if (gFrameCounter - e->stamp > 1) {
        /* not followed lately (another stage, another character on this sprite): what the sprite
         * holds now is as its animation set it */
        e->scaled = FALSE;
    }
    e->stamp = gFrameCounter;
    e->shift = shift;
    e->feetHalf = (u16)(inH / 2);
    for (int k = 0; k < 2; k++) {
        if (!e->scaled || e->dirty[k] || memcmp(&s->hitboxSlots[k], &e->written[k], sizeof(HitboxSlot)) != 0) {
            e->raw[k] = s->hitboxSlots[k];
        }
        e->dirty[k] = FALSE;
        s->hitboxSlots[k] = e->raw[k];
        if (scale && e->raw[k].index != HITBOX_SLOT_EMPTY) {
            /* about the centre of the collision box (the position), per axis */
            Rect16 *b = &s->hitboxSlots[k].bounds;
            b->xMin = ScaleEdge(b->xMin, inW, mw);
            b->xMax = ScaleEdge(b->xMax, inW, mw);
            b->yMin = ScaleEdge(b->yMin, inH, mh);
            b->yMax = ScaleEdge(b->yMax, inH, mh);
        }
        e->written[k] = s->hitboxSlots[k];
    }
    e->scaled = TRUE;
}

void SpriteStore_FollowCollision(struct PlayerActor *p)
{
    const ModCharDef *def;
    u16 w = 0, h = 0;
    int shapeIdx = -1;
    const char *inShape = NULL;
    if (p == NULL || p->bodyDraw == NULL) {
        return;
    }
    def = ModChar_GetForPlayer(p);
    if (def == NULL) {
        return;
    }
    Player_GetBox(p, &w, &h, &shapeIdx, NULL, NULL, NULL, NULL);
    if (shapeIdx >= 0 && (u32)shapeIdx < def->shapeCount && def->shapes[shapeIdx].used) {
        inShape = def->shapes[shapeIdx].name;
    }
    FollowSprite(def, (SpriteInstance *)&p->bodyDraw->s, w, h, inShape);
    if (p->limbsDraw != NULL) {
        for (u16 i = 0; i < p->limbCount; i++) {
            FollowSprite(def, (SpriteInstance *)&p->limbsDraw[i].s, w, h, inShape);
        }
    }
}

/* ---------- building an animation ---------- */

typedef struct {
    char *reason;
    size_t size;
    const char *anim;
} Why;

static bool32 Fail(Why *why, const char *fmt, ...)
{
    va_list ap;
    char msg[400];
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    snprintf(why->reason, why->size, "%s", msg);
    return FALSE;
}

typedef struct {
    const char *folder;
    bool32 gameFolder;
    int gamePoses;
    const SpriteStoreNamedPicture *named;
    int namedCount;
    const char *modId;
    const char *animName;
    /* frames being built */
    SpriteFrame *frames;
    char **files;
    int frameCount, frameCap;
    /* origin for frames without one */
    int originMode; /* 0 picture's own, 1 given, 2 centre, 3 bottom centre */
    s16 originX, originY;
    /* boxes the animation gives for every "show" step without its own (Step 3C2) */
    const JsonValue *animHurtbox, *animAttack, *animHitboxes;
    PoseBox animCollision;
    bool32 anyCollision;
    /* the "show" steps of the variant being compiled, with their collision boxes */
    PoseBoxAt *shows;
    int showCount, showCap;
} Builder;

static bool32 ReadOrigin(const JsonValue *v, int *mode, s16 *x, s16 *y, Why *why, const char *where)
{
    if (v->type == JSON_STRING) {
        if (strcmp(v->strVal, "center") == 0 || strcmp(v->strVal, "centre") == 0) {
            *mode = 2;
            return TRUE;
        }
        if (strcmp(v->strVal, "bottom") == 0) {
            *mode = 3;
            return TRUE;
        }
    } else if (v->type == JSON_ARRAY && v->count == 2 && v->items[0]->type == JSON_NUMBER && v->items[1]->type == JSON_NUMBER) {
        *mode = 1;
        *x = (s16)v->items[0]->numVal;
        *y = (s16)v->items[1]->numVal;
        return TRUE;
    }
    return Fail(why, "%s: \"origin\" is {x, y}, \"center\" or \"bottom\"", where);
}

/* sprites/rows.json: the game's poses drawn a few colour rows past their sprite's (for the game's
 * own screens, which fill rows of colours by number). Stored as compact sorted flat tables so the
 * parsed JSON DOM (~1.7 MB) is freed right after SpriteStore_Init(). */
typedef struct {
    u32 nameOff;
    u8 row;
} PoseRowEntry;

typedef struct {
    u16 anim;
    u16 variant;
    u32 first;
    u16 count;
} RowWriteGroup;

typedef struct {
    u8 row;
    u16 listId;
} RowWriteItem;

static bool32 sPoseRowsLoaded;
static char *sPoseRowNames;
static PoseRowEntry *sPoseRowEntries;
static size_t sPoseRowCount;
static RowWriteGroup *sRowWriteGroups;
static size_t sRowWriteGroupCount;
static RowWriteItem *sRowWriteItems;

static int CmpPoseRowEntry(const void *a, const void *b)
{
    const PoseRowEntry *ea = (const PoseRowEntry *)a;
    const PoseRowEntry *eb = (const PoseRowEntry *)b;
    return strcmp(sPoseRowNames + ea->nameOff, sPoseRowNames + eb->nameOff);
}

static int CmpRowWriteGroup(const void *a, const void *b)
{
    const RowWriteGroup *ga = (const RowWriteGroup *)a;
    const RowWriteGroup *gb = (const RowWriteGroup *)b;
    if (ga->anim != gb->anim) {
        return (ga->anim < gb->anim) ? -1 : 1;
    }
    if (ga->variant != gb->variant) {
        return (ga->variant < gb->variant) ? -1 : 1;
    }
    return 0;
}

static void LoadPoseRows(void)
{
    JsonValue *root = AssetFiles_ReadJson("sprites/rows.json");
    const JsonValue *poses, *writes;
    if (root == NULL) {
        return;
    }
    if (root->type != JSON_OBJECT) {
        fprintf(stderr, "[ASSETS] sprites/rows.json: {\"poses\": {...}, \"writes\": {...}}\n");
        Json_Free(root);
        return;
    }
    poses = Json_Get(root, "poses");
    if (poses != NULL && poses->type == JSON_OBJECT) {
        size_t count = 0, nameBytes = 0;
        for (size_t i = 0; i < poses->count; i++) {
            const JsonValue *v = poses->items[i];
            if (poses->keys[i] != NULL && v != NULL && v->type == JSON_NUMBER && v->numVal > 0 && v->numVal < 16) {
                count++;
                nameBytes += strlen(poses->keys[i]) + 1;
            }
        }
        if (count > 0 && nameBytes > 0) {
            char *names = (char *)malloc(nameBytes);
            PoseRowEntry *entries = (PoseRowEntry *)malloc(count * sizeof(PoseRowEntry));
            if (names != NULL && entries != NULL) {
                size_t idx = 0, off = 0;
                for (size_t i = 0; i < poses->count; i++) {
                    const JsonValue *v = poses->items[i];
                    if (poses->keys[i] != NULL && v != NULL && v->type == JSON_NUMBER && v->numVal > 0 && v->numVal < 16) {
                        size_t len = strlen(poses->keys[i]) + 1;
                        memcpy(names + off, poses->keys[i], len);
                        entries[idx].nameOff = (u32)off;
                        entries[idx].row = (u8)v->numVal;
                        off += len;
                        idx++;
                    }
                }
                sPoseRowNames = names;
                sPoseRowEntries = entries;
                sPoseRowCount = idx;
                if (sPoseRowCount > 1) {
                    qsort(sPoseRowEntries, sPoseRowCount, sizeof(PoseRowEntry), CmpPoseRowEntry);
                }
            } else {
                free(names);
                free(entries);
            }
        }
    }
    writes = Json_Get(root, "writes");
    if (writes != NULL && writes->type == JSON_OBJECT) {
        size_t groupCap = 0, itemCap = 0;
        for (size_t i = 0; i < writes->count; i++) {
            const JsonValue *vmap = writes->items[i];
            if (writes->keys[i] == NULL || vmap == NULL || vmap->type != JSON_OBJECT) {
                continue;
            }
            for (size_t j = 0; j < vmap->count; j++) {
                const JsonValue *arr = vmap->items[j];
                if (vmap->keys[j] != NULL && arr != NULL && arr->type == JSON_ARRAY && arr->count > 0) {
                    groupCap++;
                    itemCap += arr->count;
                }
            }
        }
        if (groupCap > 0 && itemCap > 0) {
            RowWriteGroup *groups = (RowWriteGroup *)malloc(groupCap * sizeof(RowWriteGroup));
            RowWriteItem *items = (RowWriteItem *)malloc(itemCap * sizeof(RowWriteItem));
            if (groups != NULL && items != NULL) {
                size_t gCount = 0, iCount = 0;
                for (size_t i = 0; i < writes->count; i++) {
                    const JsonValue *vmap = writes->items[i];
                    char animId[SPRITE_NAME_MAX];
                    s32 anim;
                    if (writes->keys[i] == NULL || vmap == NULL || vmap->type != JSON_OBJECT) {
                        continue;
                    }
                    AssetFiles_IdFromPath(writes->keys[i], animId, sizeof(animId));
                    anim = NameIndex_Get(&sAnimNames, animId, AnimNameOf, NULL);
                    if (anim < 0 || anim >= GAME_TITLE_ACTIVE) {
                        continue;
                    }
                    for (size_t j = 0; j < vmap->count; j++) {
                        const JsonValue *arr = vmap->items[j];
                        char *end = NULL;
                        long var;
                        size_t first;
                        if (vmap->keys[j] == NULL || arr == NULL || arr->type != JSON_ARRAY || arr->count == 0) {
                            continue;
                        }
                        var = strtol(vmap->keys[j], &end, 10);
                        if (end == vmap->keys[j] || *end != '\0' || var < 0 || var > 0xFFFF) {
                            continue;
                        }
                        first = iCount;
                        for (size_t k = 0; k < arr->count; k++) {
                            const JsonValue *w = arr->items[k];
                            if (w != NULL && w->type == JSON_ARRAY && w->count == 2 && w->items[0]->type == JSON_NUMBER
                                && w->items[1]->type == JSON_STRING) {
                                char list[COLOR_NAME_MAX];
                                u16 listId;
                                AssetFiles_IdFromPath(w->items[1]->strVal, list, sizeof(list));
                                listId = Colors_Find(list);
                                if (listId != COLORS_NONE) {
                                    items[iCount].row = (u8)w->items[0]->numVal;
                                    items[iCount].listId = listId;
                                    iCount++;
                                }
                            }
                        }
                        if (iCount > first) {
                            size_t n = iCount - first;
                            if (n > 0xFFFF) {
                                n = 0xFFFF;
                            }
                            groups[gCount].anim = (u16)anim;
                            groups[gCount].variant = (u16)var;
                            groups[gCount].first = (u32)first;
                            groups[gCount].count = (u16)n;
                            gCount++;
                        }
                    }
                }
                if (gCount == 0 || iCount == 0) {
                    free(groups);
                    free(items);
                } else {
                    if (gCount < groupCap) {
                        RowWriteGroup *shrunk = (RowWriteGroup *)realloc(groups, gCount * sizeof(RowWriteGroup));
                        if (shrunk != NULL) {
                            groups = shrunk;
                        }
                    }
                    if (iCount < itemCap) {
                        RowWriteItem *shrunk = (RowWriteItem *)realloc(items, iCount * sizeof(RowWriteItem));
                        if (shrunk != NULL) {
                            items = shrunk;
                        }
                    }
                    sRowWriteGroups = groups;
                    sRowWriteGroupCount = gCount;
                    sRowWriteItems = items;
                    if (sRowWriteGroupCount > 1) {
                        qsort(sRowWriteGroups, sRowWriteGroupCount, sizeof(RowWriteGroup), CmpRowWriteGroup);
                    }
                }
            } else {
                free(groups);
                free(items);
            }
        }
    }
    Json_Free(root);
    sPoseRowsLoaded = TRUE;
}

static u8 PoseRow(const char *path)
{
    size_t lo = 0, hi = sPoseRowCount;
    const char *key;
    if (sPoseRowCount == 0 || path == NULL || strncmp(path, "sprites/", 8) != 0) {
        return 0;
    }
    key = path + 8;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(sPoseRowNames + sPoseRowEntries[mid].nameOff, key);
        if (cmp == 0) {
            return sPoseRowEntries[mid].row;
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

static u32 PictureForFile(Builder *b, const char *file, Why *why);

int SpriteStore_RowWrites(int number, int variant, u8 *rows, u16 *lists, int max)
{
    size_t lo = 0, hi = sRowWriteGroupCount;
    if (sRowWriteGroupCount == 0 || number < 0 || number >= GAME_TITLE_ACTIVE || variant < 0 || variant > 0xFFFF
        || max <= 0 || !(*ANIM(number)).used || SpriteStore_AnimMod(number) != NULL) {
        return 0;
    }
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const RowWriteGroup *g = &sRowWriteGroups[mid];
        if ((int)g->anim < number || ((int)g->anim == number && (int)g->variant < variant)) {
            lo = mid + 1;
        } else if ((int)g->anim > number || (int)g->variant > variant) {
            hi = mid;
        } else {
            int n = ((int)g->count < max) ? (int)g->count : max;
            for (int i = 0; i < n; i++) {
                const RowWriteItem *it = &sRowWriteItems[g->first + (u32)i];
                rows[i] = it->row;
                lists[i] = it->listId;
            }
            return n;
        }
    }
    return 0;
}

/* The picture for a file name of the animation (PictureForFile), with its row on the game's screens */
static u32 PictureFor(Builder *b, const char *file, Why *why)
{
    u32 id = PictureForFile(b, file, why);
    if (id != PICTURE_NONE && b->folder != NULL && b->gameFolder) {
        char path[512];
        u8 row;
        snprintf(path, sizeof(path), "%s/%s", b->folder, file);
        row = PoseRow(path);
        if (row != 0) {
            Picture_GetMutable(id)->gameRow = row;
        }
    }
    return id;
}

/* The picture for a file name of the animation: a named one, the mod's or game's file, or (a mod's
 * description of one of the game's animations) the game's picture at that path. */
static u32 PictureForFile(Builder *b, const char *file, Why *why)
{
    char path[512], reason[200];
    u32 id;
    for (int i = 0; i < b->namedCount; i++) {
        if (strcmp(b->named[i].name, file) == 0) {
            return b->named[i].picture;
        }
    }
    if (b->folder != NULL) {
        snprintf(path, sizeof(path), "%s/%s", b->folder, file);
        if (b->gameFolder) {
            /* a mod's PNG at the game's path stands in for the game's */
            char key[512];
            const char *modId = NULL, *modPath;
            snprintf(key, sizeof(key), "%s", path);
            if (strlen(key) > 4 && strcmp(key + strlen(key) - 4, ".png") == 0) {
                key[strlen(key) - 4] = '\0';
            }
            modPath = ModAsset_FilePath(key, &modId);
            if (modPath != NULL) {
                id = Pictures_Load(modPath, FALSE, modId, reason, sizeof(reason));
                if (id != PICTURE_NONE) {
                    return id;
                }
                {
                    char msg[700];
                    snprintf(msg, sizeof(msg), "%s: %s; the game's picture is kept", path, reason);
                    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
                }
            }
            if (modPath == NULL && ModLua_CurrentModRoot() != NULL && ModLua_CurrentModRoot()[0] != '\0') {
                char curPath[1536];
                snprintf(curPath, sizeof(curPath), "%s/%s", ModLua_CurrentModRoot(), path);
                FILE *cf = fopen(curPath, "rb");
                if (cf != NULL) {
                    fclose(cf);
                    id = Pictures_Load(curPath, FALSE, b->modId, reason, sizeof(reason));
                    if (id != PICTURE_NONE) {
                        return id;
                    }
                }
            }
            if (AssetFiles_Exists(path)) {
                id = Pictures_Load(path, TRUE, b->gameFolder && b->modId[0] == '\0' ? "" : b->modId, reason, sizeof(reason));
                if (id == PICTURE_NONE) {
                    Fail(why, "%s: %s", path, reason);
                }
                return id;
            }
        } else {
            FILE *f = fopen(path, "rb");
            if (f != NULL) {
                fclose(f);
                id = Pictures_Load(path, FALSE, b->modId, reason, sizeof(reason));
                if (id == PICTURE_NONE) {
                    Fail(why, "%s: %s", file, reason);
                }
                return id;
            }
        }
    }
    if (b->gamePoses >= 0) {
        SpriteStoreAnim ga;
        if (SpriteStore_GetAnim(b->gamePoses, &ga)) {
            for (int f = 0; f < ga.frameCount; f++) {
                if (ga.frameFiles[f] != NULL && strcmp(ga.frameFiles[f], file) == 0) {
                    return ga.frames[f].picture;
                }
            }
        }
    }
    Fail(why, "picture %s: no such file in %s", file, b->folder ? b->folder : "the animation");
    return PICTURE_NONE;
}

/* The frame index for a show of `file` with an origin. */
static int FrameFor(Builder *b, const char *file, int mode, s16 ox, s16 oy, Why *why)
{
    u32 pic;
    const Picture *p;
    SpriteFrame fr;
    if (mode == 0) {
        mode = b->originMode, ox = b->originX, oy = b->originY;
    }
    for (int i = 0; i < b->frameCount; i++) {
        if (strcmp(b->files[i], file) == 0) {
            p = Picture_Get(b->frames[i].picture);
            fr = b->frames[i];
            if (mode == 1) {
                fr.originX = ox, fr.originY = oy;
            } else if (mode == 2) {
                fr.originX = (s16)(p->width / 2), fr.originY = (s16)(p->height / 2);
            } else if (mode == 3) {
                fr.originX = (s16)(p->width / 2), fr.originY = (s16)p->height;
            } else {
                fr.originX = p->originX, fr.originY = p->originY;
            }
            fr.defaultOrigin = (mode == 0 && b->modId[0] != '\0');
            if (fr.originX == b->frames[i].originX && fr.originY == b->frames[i].originY && fr.defaultOrigin == b->frames[i].defaultOrigin) {
                return i;
            }
        }
    }
    pic = PictureFor(b, file, why);
    p = Picture_Get(pic);
    if (p == NULL) {
        return -1;
    }
    if (b->frameCount >= 16383) {
        Fail(why, "more than 16383 frames");
        return -1;
    }
    if (b->frameCount == b->frameCap) {
        b->frameCap = b->frameCap ? b->frameCap * 2 : 4;
        b->frames = (SpriteFrame *)realloc(b->frames, sizeof(SpriteFrame) * b->frameCap);
        b->files = (char **)realloc(b->files, sizeof(char *) * b->frameCap);
    }
    fr.picture = pic;
    fr.width = p->width;
    fr.height = p->height;
    if (mode == 1) {
        fr.originX = ox, fr.originY = oy;
    } else if (mode == 2) {
        fr.originX = (s16)(p->width / 2), fr.originY = (s16)(p->height / 2);
    } else if (mode == 3) {
        fr.originX = (s16)(p->width / 2), fr.originY = (s16)p->height;
    } else {
        fr.originX = p->originX, fr.originY = p->originY;
    }
    /* no origin given for a mod's own picture: on a player it stands on the collision box (Step 3C2) */
    fr.defaultOrigin = (mode == 0 && b->modId[0] != '\0');
    b->frames[b->frameCount] = fr;
    b->files[b->frameCount] = strdup(file);
    return b->frameCount++;
}

/* The old name of the hurtbox, refused (Step 3C2: no alias). */
#define OLD_HITBOX_NAME                                                                                                                    \
    "\"hitbox\" is no longer read: the hurtbox (box 0) is \"hurtbox\", the attack box (box 1) \"attack\", and the other boxes "        \
    "\"hitboxes\" (2..15)"

static bool32 IsWhole(double d) { return isfinite(d) && d == floor(d); }

/* A box: { left, top, right, bottom } in pixels around the position (each -1024..1024), or "none". */
static bool32 ReadBox(const JsonValue *v, s16 box[4], bool32 *none, Why *why, const char *where, const char *field)
{
    static const char *const kEdge[4] = { "left", "top", "right", "bottom" };
    *none = FALSE;
    if (v->type == JSON_STRING && strcmp(v->strVal, "none") == 0) {
        *none = TRUE;
        return TRUE;
    }
    if (v->type != JSON_ARRAY || v->count != 4) {
        return Fail(why, "%s: \"%s\" is { left, top, right, bottom } or \"none\"", where, field);
    }
    for (int k = 0; k < 4; k++) {
        double d = (v->items[k]->type == JSON_NUMBER) ? v->items[k]->numVal : 0.5;
        if (!IsWhole(d)) {
            return Fail(why, "%s: \"%s\" %s is a whole number of pixels", where, field, kEdge[k]);
        }
        if (d < -RECT16_EDGE_MAX || d > RECT16_EDGE_MAX) {
            return Fail(why, "%s: \"%s\" %s %.0f is past its limit, -%d..%d", where, field, kEdge[k], d, RECT16_EDGE_MAX, RECT16_EDGE_MAX);
        }
        box[k] = (s16)d;
    }
    return TRUE;
}

/* A collision box: { width, height } (or { width = w, height = h }) in whole pixels, even, 2..1024 (an odd
 * one is rounded up, with a warning), a shape name of the character showing it ("curled"), or "none". */
static bool32 ReadCollision(Builder *b, const JsonValue *v, PoseBox *out, Why *why, const char *where)
{
    const JsonValue *wv = NULL, *hv = NULL;
    memset(out, 0, sizeof(*out));
    if (v->type == JSON_STRING) {
        if (strcmp(v->strVal, "none") == 0) {
            out->kind = POSE_BOX_OFF;
            return TRUE;
        }
        if (v->strVal[0] == '\0' || strlen(v->strVal) >= sizeof(out->shape)) {
            return Fail(why, "%s: \"collision\" names a shape of the character (\"curled\", at most %d letters)", where,
                        (int)sizeof(out->shape) - 1);
        }
        out->kind = POSE_BOX_SHAPE;
        snprintf(out->shape, sizeof(out->shape), "%s", v->strVal);
        return TRUE;
    }
    if (v->type == JSON_ARRAY && v->count == 2) {
        wv = v->items[0], hv = v->items[1];
    } else if (v->type == JSON_OBJECT) {
        wv = Json_Get(v, "width"), hv = Json_Get(v, "height");
    }
    if (wv == NULL || hv == NULL) {
        return Fail(why, "%s: \"collision\" is { width, height }, a shape name (\"curled\") or \"none\"", where);
    }
    for (int k = 0; k < 2; k++) {
        const JsonValue *n = k ? hv : wv;
        const char *what = k ? "height" : "width";
        double d = (n->type == JSON_NUMBER) ? n->numVal : 0.5;
        u16 size;
        if (!IsWhole(d)) {
            return Fail(why, "%s: \"collision\" %s is a whole number of pixels", where, what);
        }
        if (d < MOD_CHAR_SHAPE_SIZE_MIN || d > MOD_CHAR_SHAPE_SIZE_MAX) {
            return Fail(why, "%s: \"collision\" %s %.0f is past its limit, %d..%d", where, what, d, MOD_CHAR_SHAPE_SIZE_MIN,
                        MOD_CHAR_SHAPE_SIZE_MAX);
        }
        size = (u16)d;
        if (size & 1) {
            char msg[300];
            snprintf(msg, sizeof(msg), "animation %s: %s: \"collision\" %s %d is odd; it is rounded up to %d", why->anim ? why->anim : "?",
                     where, what, size, size + 1);
            ModConsole_Add(MOD_LOG_WARN, b->modId[0] ? b->modId : NULL, msg);
            if (b->modId[0] == '\0') {
                fprintf(stderr, "[ASSETS] %s\n", msg);
            }
            size++;
        }
        if (k) {
            out->h = size;
        } else {
            out->w = size;
        }
    }
    out->kind = POSE_BOX_SIZE;
    return TRUE;
}

typedef struct {
    s32 *w;
    int count, cap;
} Words;

static void Put(Words *w, s32 v)
{
    if (w->count == w->cap) {
        w->cap = w->cap ? w->cap * 2 : 8;
        w->w = (s32 *)realloc(w->w, sizeof(s32) * w->cap);
    }
    w->w[w->count++] = v;
}

static void PutHitbox(Words *w, int slot, const s16 box[4], bool32 none)
{
    Put(w, -6);
    Put(w, slot);
    if (none) {
        Put(w, 0);
        Put(w, 0);
    } else {
        Put(w, (s32)((u32)(u16)box[0] | ((u32)(u16)box[1] << 16)));
        Put(w, (s32)((u32)(u16)box[2] | ((u32)(u16)box[3] << 16)));
    }
}

/* The boxes of a step (`hurtbox`, `attack`, `hitboxes`), each one given, or else the animation's when
 * `useAnim` (a "show" step): as box commands, in the order hurtbox, attack, then the numbered ones. */
static bool32 PutStepBoxes(Builder *b, const JsonValue *s, bool32 useAnim, Words *out, Why *why, const char *where)
{
    static const char *const kNamed[2] = { "hurtbox", "attack" };
    const JsonValue *boxes;
    for (int slot = 0; slot < 2; slot++) {
        const JsonValue *v = Json_Get(s, kNamed[slot]);
        s16 box[4];
        bool32 none;
        if (v == NULL && useAnim) {
            v = slot ? b->animAttack : b->animHurtbox;
        }
        if (v != NULL) {
            if (!ReadBox(v, box, &none, why, where, kNamed[slot])) {
                return FALSE;
            }
            PutHitbox(out, slot, box, none);
        }
    }
    boxes = Json_Get(s, "hitboxes");
    if (boxes == NULL && useAnim) {
        boxes = b->animHitboxes;
    }
    if (boxes != NULL) {
        if (boxes->type != JSON_OBJECT) {
            return Fail(why, "%s: \"hitboxes\" is { [\"2\"] = box, ... } (boxes 2..15)", where);
        }
        for (size_t k = 0; k < boxes->count; k++) {
            s16 box[4];
            bool32 none;
            char *end;
            long slot = strtol(boxes->keys[k], &end, 10);
            if (*end != '\0' || boxes->keys[k][0] == '\0' || slot < 0 || slot > 15) {
                return Fail(why, "%s: \"hitboxes\" numbers its boxes 2..15 (\"%s\" is not one)", where, boxes->keys[k]);
            }
            if (slot < 2) {
                return Fail(why, "%s: \"hitboxes\" numbers its boxes 2..15: box 0 is \"hurtbox\" and box 1 \"attack\"", where);
            }
            if (!ReadBox(boxes->items[k], box, &none, why, where, "hitboxes")) {
                return FALSE;
            }
            PutHitbox(out, (int)slot, box, none);
        }
    }
    return TRUE;
}

/* An animation named by its id (names only: an unnamed animation's id is its number written as a string). */
static int AnimById(const JsonValue *v)
{
    if (v->type == JSON_STRING) {
        return SpriteStore_FindAnim(v->strVal);
    }
    return -1;
}

static bool32 CompileVariant(Builder *b, const JsonValue *list, int vi, Words *out, Why *why)
{
    int *stepAt;
    int shows = 0;
    char where[160];
    bool32 ended = FALSE;
    if (list->type != JSON_ARRAY || list->count == 0) {
        return Fail(why, "variant %d: a variant is a list of steps", vi);
    }
    int pendingColors = -1; /* the word of the last "colors" step's list, until a pose drawn in it shows */
    stepAt = (int *)calloc(list->count + 1, sizeof(int));
    for (size_t i = 0; i < list->count; i++) {
        const JsonValue *s = list->items[i];
        const JsonValue *v;
        snprintf(where, sizeof(where), "variant %d step %zu", vi, i);
        stepAt[i] = out->count;
        if (ended) {
            free(stepAt);
            return Fail(why, "%s: comes after the variant's end", where);
        }
        if (s->type != JSON_OBJECT) {
            free(stepAt);
            return Fail(why, "%s: a step is an object", where);
        }
        if (Json_Get(s, "hitbox") != NULL || Json_Get(s, "attackbox") != NULL) {
            free(stepAt);
            return Fail(why, "%s: " OLD_HITBOX_NAME, where);
        }
        if ((v = Json_Get(s, "show")) != NULL) {
            const JsonValue *t = Json_Get(s, "time");
            const JsonValue *col = Json_Get(s, "collision"), *org = Json_Get(s, "origin");
            PoseBoxAt shown;
            int frame = -1, mode = 0;
            s16 ox = 0, oy = 0;
            double time = (t != NULL && t->type == JSON_NUMBER) ? t->numVal : -1;
            if (time < 1 || time > 65535 || time != (int)time) {
                free(stepAt);
                return Fail(why, "%s: \"time\" is a whole number of game frames, 1..65535", where);
            }
            if (org != NULL && !ReadOrigin(org, &mode, &ox, &oy, why, where)) {
                free(stepAt);
                return FALSE;
            }
            if (!PutStepBoxes(b, s, TRUE, out, why, where)) {
                free(stepAt);
                return FALSE;
            }
            memset(&shown, 0, sizeof(shown));
            if (col != NULL) {
                if (!ReadCollision(b, col, &shown.box, why, where)) {
                    free(stepAt);
                    return FALSE;
                }
            } else {
                shown.box = b->animCollision;
            }
            b->anyCollision |= (shown.box.kind != POSE_BOX_UNSET);
            if (v->type != JSON_STRING) {
                free(stepAt);
                return Fail(why, "%s: \"show\" names a picture (\"1.png\") or \"none\"", where);
            }
            if (strcmp(v->strVal, "none") != 0) {
                frame = FrameFor(b, v->strVal, mode, ox, oy, why);
                if (frame < 0) {
                    free(stepAt);
                    return FALSE;
                }
                if (pendingColors >= 0) {
                    /* on the game's screens the step's colours go to the row its poses are drawn in */
                    const Picture *pic = Picture_Get(b->frames[frame].picture);
                    if (pic != NULL && pic->list == (u16)out->w[pendingColors]) {
                        out->w[pendingColors] |= (s32)pic->gameRow << 16;
                        pendingColors = -1;
                    }
                }
            }
            shown.at = out->count;
            if (b->showCount == b->showCap) {
                b->showCap = b->showCap ? b->showCap * 2 : 16;
                b->shows = (PoseBoxAt *)realloc(b->shows, sizeof(PoseBoxAt) * b->showCap);
            }
            b->shows[b->showCount++] = shown;
            Put(out, (s32)time);
            Put(out, frame);
            shows++;
        } else if ((v = Json_Get(s, "colors")) != NULL) {
            u16 list = COLORS_NONE;
            if (v->type != JSON_STRING) {
                free(stepAt);
                return Fail(why, "%s: \"colors\" names a colour list or \"own\"", where);
            }
            if (strcmp(v->strVal, "own") != 0) {
                list = Colors_Find(v->strVal);
                if (list == COLORS_NONE) {
                    free(stepAt);
                    return Fail(why, "%s: there is no colour list \"%s\"", where, v->strVal);
                }
            }
            Put(out, -2);
            Put(out, list);
            pendingColors = out->count - 1;
        } else if ((v = Json_Get(s, "look")) != NULL) {
            u16 look = LOOK_NONE;
            if (v->type == JSON_STRING && strcmp(v->strVal, "none") != 0) {
                look = Look_Find(v->strVal);
                if (look == LOOK_NONE) {
                    free(stepAt);
                    return Fail(why, "%s: there is no look \"%s\"", where, v->strVal);
                }
            } else if (v->type != JSON_STRING) {
                free(stepAt);
                return Fail(why, "%s: \"look\" is a look's id or \"none\"", where);
            }
            Put(out, -13);
            Put(out, look);
        } else if (Json_Get(s, "collision") != NULL) {
            free(stepAt);
            return Fail(why, "%s: \"collision\" goes on a \"show\" step (or on the animation)", where);
        } else if (Json_Get(s, "hurtbox") != NULL || Json_Get(s, "attack") != NULL || Json_Get(s, "hitboxes") != NULL) {
            /* a step that only sets boxes; they stay until a later step sets them again */
            if (!PutStepBoxes(b, s, FALSE, out, why, where)) {
                free(stepAt);
                return FALSE;
            }
        } else if ((v = Json_Get(s, "sound")) != NULL) {
            int cue;
            if (v->type != JSON_STRING) {
                free(stepAt);
                return Fail(why, "%s: \"sound\" is a sound cue's id", where);
            }
            /* a cue no folder has added yet is reserved, so a later folder may add it */
            cue = ModAudio_FindCue(v->strVal);
            if (cue < 0) {
                cue = ModAudio_ReserveCue(v->strVal, -1, "an animation's \"sound\"");
            }
            if (cue == MOD_AUDIO_NO_CUE || cue < 0 || cue > 65535) {
                free(stepAt);
                return Fail(why, "%s: sound '%s' cannot be the id of a sound cue", where, v->strVal);
            }
            Put(out, -5);
            Put(out, cue);
        } else if ((v = Json_Get(s, "move")) != NULL) {
            if (v->type != JSON_ARRAY || v->count != 2 || v->items[0]->type != JSON_NUMBER || v->items[1]->type != JSON_NUMBER) {
                free(stepAt);
                return Fail(why, "%s: \"move\" is {x, y}", where);
            }
            Put(out, -7);
            Put(out, (s32)(((u32)(u16)(s16)v->items[0]->numVal) | ((u32)(u16)(s16)v->items[1]->numVal << 16)));
        } else if ((v = Json_Get(s, "priority")) != NULL || (v = Json_Get(s, "order")) != NULL) {
            bool32 prio = Json_Get(s, "priority") != NULL;
            double d = (v->type == JSON_NUMBER) ? v->numVal : -1;
            if (d < 0 || d > (prio ? 3 : 31) || d != (int)d) {
                free(stepAt);
                return Fail(why, prio ? "%s: \"priority\" is 0..3" : "%s: \"order\" is 0..31", where);
            }
            Put(out, prio ? -11 : -12);
            Put(out, (s32)d);
        } else if ((v = Json_Get(s, "goto")) != NULL) {
            const JsonValue *var = Json_Get(s, "variant");
            int target = AnimById(v);
            int variant = (var != NULL && var->type == JSON_NUMBER) ? (int)var->numVal : 0;
            if (target < 0 && v->type == JSON_STRING && b->animName != NULL && strcmp(v->strVal, b->animName) == 0) {
                target = -2; /* this animation itself: filled in by the caller */
            }
            if (target == -1) {
                free(stepAt);
                return Fail(why, "%s: there is no animation \"%s\"", where, v->type == JSON_STRING ? v->strVal : "?");
            }
            if (variant < 0 || variant > 255) {
                free(stepAt);
                return Fail(why, "%s: \"variant\" is 0..255", where);
            }
            Put(out, -9);
            Put(out, (s32)(((u32)(u16)target) | ((u32)variant << 16)));
            ended = TRUE;
        } else if ((v = Json_Get(s, "loop")) != NULL) {
            double d = (v->type == JSON_NUMBER) ? v->numVal : -1;
            int k = (int)d;
            bool32 showBetween = FALSE;
            if (d < 0 || d != k || (size_t)k >= i) {
                free(stepAt);
                return Fail(why, "%s: \"loop\" names an earlier step of the variant", where);
            }
            for (size_t j = (size_t)k; j < i; j++) {
                showBetween |= (Json_Get(list->items[j], "show") != NULL);
            }
            if (!showBetween) {
                free(stepAt);
                return Fail(why, "%s: a loop needs a \"show\" between its step and itself", where);
            }
            {
                s32 back = (s32)(out->count - stepAt[k]); /* from the -3 back to step k's first word */
                Put(out, -3);
                Put(out, back);
            }
            ended = TRUE;
        } else if (Json_Get(s, "end") != NULL) {
            Put(out, -4);
            ended = TRUE;
        } else {
            free(stepAt);
            return Fail(why, "%s: not a step this format has", where);
        }
    }
    free(stepAt);
    if (!ended) {
        return Fail(why, "variant %d: does not end with \"end\", \"loop\" or \"goto\"", vi);
    }
    if (shows == 0 && Json_Get(list->items[list->count - 1], "goto") == NULL) {
        return Fail(why, "variant %d: shows nothing", vi);
    }
    return TRUE;
}

bool32 SpriteStore_Build(int number, const char *name, const JsonValue *root, const char *folder, bool32 gameFolder, int gamePoses,
                         const SpriteStoreNamedPicture *pictures, int pictureCount, const char *modId, char *reason, size_t reasonSize)
{
    Why why = { reason, reasonSize, name };
    Builder b;
    Anim a;
    const JsonValue *variants, *v;
    if (number < 0 || number >= TOTAL || root == NULL || root->type != JSON_OBJECT) {
        return Fail(&why, "an animation is a table of fields");
    }
    memset(&b, 0, sizeof(b));
    memset(&a, 0, sizeof(a));
    a.aliasOf = -1;
    b.folder = folder;
    b.gameFolder = gameFolder;
    b.gamePoses = gamePoses;
    b.named = pictures;
    b.namedCount = pictureCount;
    b.modId = modId ? modId : "";
    b.animName = name;
    snprintf(a.name, sizeof(a.name), "%s", name ? name : "");
    snprintf(a.modId, sizeof(a.modId), "%s", modId ? modId : "");
    a.used = TRUE;
    if ((v = Json_Get(root, "same_as")) != NULL) {
        int target = AnimById(v);
        if (target < 0 || target == number) {
            return Fail(&why, "\"same_as\" names no other animation");
        }
        a.aliasOf = target;
        ReleaseAnim(number);
        (*ANIM(number)) = a;
        NameAdd(number);
        Publish(number);
        return TRUE;
    }
    a.colors = COLORS_NONE;
    if ((v = Json_Get(root, "colors")) != NULL) {
        if (v->type != JSON_STRING || (a.colors = Colors_Find(v->strVal)) == COLORS_NONE) {
            return Fail(&why, "\"colors\": there is no colour list \"%s\"", v->type == JSON_STRING ? v->strVal : "?");
        }
    }
    a.row = -1;
    if ((v = Json_Get(root, "row")) != NULL) {
        if (v->type != JSON_NUMBER || v->numVal < 0 || v->numVal > 15 || v->numVal != (int)v->numVal) {
            return Fail(&why, "\"row\" is 0..15");
        }
        a.row = (s16)v->numVal;
    }
    if ((v = Json_Get(root, "recolors")) != NULL) {
        if (v->type != JSON_ARRAY) {
            return Fail(&why, "\"recolors\" is a list of colour list names");
        }
        a.recolors = (u16 *)calloc(v->count ? v->count : 1, sizeof(u16));
        for (size_t k = 0; k < v->count; k++) {
            u16 id = (v->items[k]->type == JSON_STRING) ? Colors_Find(v->items[k]->strVal) : COLORS_NONE;
            if (id == COLORS_NONE) {
                free(a.recolors);
                return Fail(&why, "\"recolors\": there is no colour list \"%s\"",
                            v->items[k]->type == JSON_STRING ? v->items[k]->strVal : "?");
            }
            a.recolors[a.recolorCount++] = id;
        }
    }
    if ((v = Json_Get(root, "origin")) != NULL && !ReadOrigin(v, &b.originMode, &b.originX, &b.originY, &why, "the animation")) {
        free(a.recolors);
        return FALSE;
    }
    /* the boxes given once for the animation: every "show" step without its own has them */
    if (Json_Get(root, "hitbox") != NULL || Json_Get(root, "attackbox") != NULL) {
        free(a.recolors);
        return Fail(&why, "the animation: " OLD_HITBOX_NAME);
    }
    b.animHurtbox = Json_Get(root, "hurtbox");
    b.animAttack = Json_Get(root, "attack");
    b.animHitboxes = Json_Get(root, "hitboxes");
    if ((v = Json_Get(root, "collision")) != NULL && !ReadCollision(&b, v, &b.animCollision, &why, "the animation")) {
        free(a.recolors);
        return FALSE;
    }
    variants = Json_Get(root, "variants");
    if (variants == NULL || variants->type != JSON_ARRAY || variants->count == 0 || variants->count > 256) {
        free(a.recolors);
        return Fail(&why, "\"variants\" is a list of 1..256 variants");
    }
    a.variantCount = (u16)variants->count;
    a.variants = (s32 **)calloc(a.variantCount, sizeof(s32 *));
    a.variantPtrs = NewVariantPtrs(a.variantCount);
    {
        /* each variant's "show" steps, kept when some pose gives a collision box */
        PoseBoxAt **shows = (PoseBoxAt **)calloc(a.variantCount, sizeof(PoseBoxAt *));
        u16 *showCounts = (u16 *)calloc(a.variantCount, sizeof(u16));
        int varLens[256];
        s32 **packedVars;
        for (int vi = 0; vi < a.variantCount; vi++) {
            Words w = { NULL, 0, 0 };
            b.showCount = 0;
            if (!CompileVariant(&b, variants->items[vi], vi, &w, &why)) {
                free(w.w);
                for (int j = 0; j < vi; j++) {
                    free(a.variants[j]);
                }
                free(a.variants);
                a.variants = NULL;
                for (int f = 0; f < b.frameCount; f++) {
                    free(b.files[f]);
                }
                free(b.files);
                a.frames = b.frames;
                a.frameCount = (u16)b.frameCount;
                a.poseShows = shows;
                a.poseShowCounts = showCounts;
                free(b.shows);
                FreeAnimData(&a);
                return FALSE;
            }
            if (b.showCount > 0) {
                shows[vi] = (PoseBoxAt *)malloc(sizeof(PoseBoxAt) * b.showCount);
                memcpy(shows[vi], b.shows, sizeof(PoseBoxAt) * b.showCount);
                showCounts[vi] = (u16)b.showCount;
            }
            a.poseShows = shows;
            a.poseShowCounts = showCounts;
            /* a goto to the animation itself */
            for (int k = 0; k < w.count;) {
                s32 id = w.w[k];
                if (id == -9 && (s16)(w.w[k + 1] & 0xFFFF) == -2) {
                    w.w[k + 1] = (s32)(((u32)w.w[k + 1] & 0xFFFF0000u) | (u16)number);
                }
                k += SpriteStore_CmdWords(id);
            }
            a.variants[vi] = w.w;
            varLens[vi] = w.count;
        }
        packedVars = PackVariants(a.variants, varLens, a.variantCount, a.variantPtrs);
        for (int vi = 0; vi < a.variantCount; vi++) {
            free(a.variants[vi]);
        }
        free(a.variants);
        a.variants = packedVars;
        free(b.shows);
        if (!b.anyCollision) {
            for (int vi = 0; vi < a.variantCount; vi++) {
                free(shows[vi]);
            }
            free(shows);
            free(showCounts);
            a.poseShows = NULL;
            a.poseShowCounts = NULL;
        }
        if (a.variants == NULL) {
            for (int f = 0; f < b.frameCount; f++) {
                free(b.files[f]);
            }
            free(b.files);
            a.frames = b.frames;
            a.frameCount = (u16)b.frameCount;
            FreeAnimData(&a);
            return Fail(&why, "out of memory");
        }
    }
    PadVariantPtrs(a.variantPtrs, a.variantCount);
    if (b.frameCount > 0 && b.frameCount < b.frameCap) {
        SpriteFrame *sf = (SpriteFrame *)realloc(b.frames, sizeof(SpriteFrame) * (size_t)b.frameCount);
        if (sf != NULL) {
            b.frames = sf;
        }
    }
    a.frames = b.frames;
    a.frameFiles = PackFrameFiles(b.files, b.frameCount);
    for (int f = 0; f < b.frameCount; f++) {
        free(b.files[f]);
    }
    free(b.files);
    a.frameCount = (u16)b.frameCount;
    /* the pictures in the animation's colour list follow the list: the game's own poses always
     * (an edited colour list recolours them), any other while its own colours are the list's,
     * and a mod's own indexed picture in an animation that names a list */
    if (a.colors != COLORS_NONE) {
        const ColorList *l = Colors_Get(a.colors);
        for (int f = 0; f < a.frameCount; f++) {
            Picture *p = Picture_GetMutable(a.frames[f].picture);
            bool32 indexed = (p != NULL && p->pixels != NULL && !p->fullColor);
            bool32 same = (indexed && !p->trueColor && p->colorCount <= l->count);
            for (int i = 1; same && i < p->colorCount; i++) {
                same = (p->palette555[i] == l->c555[i]);
            }
            if (same || (indexed && gameFolder && p->colorCount <= l->count) || (indexed && p->modId[0] != '\0')) {
                p->list = a.colors;
            }
        }
    }
    ReleaseAnim(number);
    (*ANIM(number)) = a;
    NameAdd(number);
    Publish(number);
    return TRUE;
}

int SpriteStore_PictureAnim(const char *name, u32 picture, s16 originX, s16 originY, const char *modId)
{
    const Picture *p = Picture_Get(picture);
    int n = SpriteStore_FindAnim(name);
    Anim a;
    if (p == NULL) {
        return -1;
    }
    if (n < 0) {
        n = SpriteStore_NewNumber();
        if (n < 0) {
            return -1;
        }
    }
    memset(&a, 0, sizeof(a));
    a.used = TRUE;
    a.aliasOf = -1;
    a.row = -1;
    snprintf(a.name, sizeof(a.name), "%s", name);
    snprintf(a.modId, sizeof(a.modId), "%s", modId ? modId : "");
    a.variantCount = 1;
    {
        size_t ptrBytes = sizeof(s32 *);
        char *varBlk = (char *)malloc(ptrBytes + 3u * sizeof(s32));
        a.variants = (s32 **)varBlk;
        a.variants[0] = (s32 *)(varBlk + ptrBytes);
    }
    a.variantPtrs = NewVariantPtrs(1);
    a.variants[0][0] = 1;  /* show frame 0 for a frame */
    a.variants[0][1] = 0;
    a.variants[0][2] = -4; /* end */
    a.variantPtrs[0] = (const AnimOpRecord *)a.variants[0];
    PadVariantPtrs(a.variantPtrs, 1);
    a.frameCount = 1;
    a.frames = (SpriteFrame *)calloc(1, sizeof(SpriteFrame));
    a.frames[0].picture = picture;
    a.frames[0].originX = originX;
    a.frames[0].originY = originY;
    a.frames[0].width = p->width;
    a.frames[0].height = p->height;
    {
        size_t ptrBytes = sizeof(char *);
        char *fileBlk = (char *)malloc(ptrBytes + sizeof("1.png"));
        a.frameFiles = (char **)fileBlk;
        a.frameFiles[0] = fileBlk + ptrBytes;
        memcpy(a.frameFiles[0], "1.png", sizeof("1.png"));
    }
    ReleaseAnim(n);
    (*ANIM(n)) = a;
    NameAdd(n);
    Publish(n);
    return n;
}

static s32 *CopyWords(const s32 *w, int *outLen)
{
    int n = 0;
    s32 *out;
    for (;;) {
        s32 id = w[n];
        n += SpriteStore_CmdWords(id);
        if (id == -3 || id == -4 || id == -9) {
            break;
        }
    }
    out = (s32 *)malloc(sizeof(s32) * (size_t)n);
    memcpy(out, w, sizeof(s32) * (size_t)n);
    if (outLen != NULL) {
        *outLen = n;
    }
    return out;
}

int SpriteStore_Clone(int src, int dst, const char *name, const u16 *recolorFrom, const u16 *recolorTo, int pairs, const char *modId)
{
    u16 recolorTo0 = (pairs > 0) ? recolorTo[0] : COLORS_NONE;
    const Anim *from;
    Anim a;
    if (src < 0 || src >= TOTAL || !(*ANIM(src)).used) {
        return -1;
    }
    from = &(*ANIM(src));
    while (from->aliasOf >= 0) {
        from = &(*ANIM(from->aliasOf));
    }
    if (dst < 0) {
        dst = SpriteStore_NewNumber();
        if (dst < 0) {
            return -1;
        }
    }
    memset(&a, 0, sizeof(a));
    a.used = TRUE;
    a.aliasOf = -1;
    a.row = -1;
    snprintf(a.name, sizeof(a.name), "%s", (name != NULL) ? name : from->name);
    snprintf(a.modId, sizeof(a.modId), "%s", modId ? modId : "");
    /* an animation in its pictures' own colours (a mod's sheet) stays in them, unless the call
     * recolours exactly those (a recoloured copy: sa3.animations.add with another colour list); one drawn in a list takes the copy's list */
    bool32 takesList = (from->colors != COLORS_NONE) || (pairs > 0 && recolorFrom[0] == COLORS_NONE);
    a.colors = from->colors;
    for (int k = 0; k < pairs && takesList; k++) {
        if (recolorFrom[k] == from->colors || (k == 0 && recolorTo[0] != COLORS_NONE)) {
            a.colors = recolorTo[k];
            break;
        }
    }
    a.variantCount = from->variantCount;
    a.variantPtrs = NewVariantPtrs(a.variantCount);
    if (from->poseShows != NULL) {
        /* the poses' collision boxes come along (past the "colors" step a recoloured copy starts with) */
        s32 moved = (pairs > 0 && takesList) ? 2 : 0;
        a.poseShows = (PoseBoxAt **)calloc(a.variantCount ? a.variantCount : 1, sizeof(PoseBoxAt *));
        a.poseShowCounts = (u16 *)calloc(a.variantCount ? a.variantCount : 1, sizeof(u16));
        for (int v = 0; v < a.variantCount; v++) {
            if (from->poseShowCounts[v] > 0) {
                a.poseShows[v] = (PoseBoxAt *)malloc(sizeof(PoseBoxAt) * from->poseShowCounts[v]);
                memcpy(a.poseShows[v], from->poseShows[v], sizeof(PoseBoxAt) * from->poseShowCounts[v]);
                for (int k = 0; k < from->poseShowCounts[v]; k++) {
                    a.poseShows[v][k].at += moved;
                }
                a.poseShowCounts[v] = from->poseShowCounts[v];
            }
        }
    }
    {
        int varCount = a.variantCount ? a.variantCount : 1;
        s32 **tmpVars = (s32 **)calloc((size_t)varCount, sizeof(s32 *));
        int *varLens = (int *)calloc((size_t)varCount, sizeof(int));
        for (int v = 0; v < a.variantCount; v++) {
            int len = 0;
            s32 *w = CopyWords(from->variants[v], &len);
            if (pairs > 0) {
                /* a recoloured copy: each "colors" step of a list in `recolorFrom` names its new list,
                 * and the first pair's list is drawn from the first step on */
                int n = 0, k = 0;
                s32 *more;
                for (;;) {
                    s32 id = w[n];
                    for (int p = 0; id == -2 && p < pairs; p++) {
                        if ((u16)w[n + 1] == recolorFrom[p]) {
                            w[n + 1] = (s32)(((u32)w[n + 1] & 0xFFFF0000u) | recolorTo[p]);
                            break;
                        }
                    }
                    n += SpriteStore_CmdWords(id);
                    if (id == -3 || id == -4 || id == -9) {
                        break;
                    }
                }
                more = (s32 *)malloc(sizeof(s32) * (size_t)(n + (takesList ? 2 : 0)));
                if (takesList) {
                    more[k++] = -2;
                    more[k++] = recolorTo0;
                }
                memcpy(more + k, w, sizeof(s32) * (size_t)n);
                free(w);
                w = more;
                len = n + k;
            }
            tmpVars[v] = w;
            varLens[v] = len;
        }
        a.variants = PackVariants(tmpVars, varLens, a.variantCount, a.variantPtrs);
        for (int v = 0; v < a.variantCount; v++) {
            free(tmpVars[v]);
        }
        free(tmpVars);
        free(varLens);
    }
    PadVariantPtrs(a.variantPtrs, a.variantCount);
    a.frameCount = from->frameCount;
    a.frames = (SpriteFrame *)malloc(sizeof(SpriteFrame) * (a.frameCount ? a.frameCount : 1));
    for (int f = 0; f < a.frameCount; f++) {
        a.frames[f] = from->frames[f];
    }
    a.frameFiles = PackFrameFiles(from->frameFiles, a.frameCount);
    ReleaseAnim(dst);
    (*ANIM(dst)) = a;
    NameAdd(dst);
    PublishAll();
    return dst;
}

bool32 SpriteStore_RestoreGame(int number)
{
    if (number < 0 || number >= GAME_TITLE_ACTIVE || !sReady) {
        return FALSE;
    }
    if ((*ANIM(number)).variants != sGameAnims[number].variants || (*ANIM(number)).aliasOf != sGameAnims[number].aliasOf) {
        NameDrop(number);
        if ((*ANIM(number)).frames == sGameAnims[number].frames) {
            memset(&(*ANIM(number)), 0, sizeof(Anim));
        } else {
            FreeAnimData(&(*ANIM(number)));
        }
        (*ANIM(number)) = sGameAnims[number];
        NameAdd(number);
    }
    PublishAll();
    return TRUE;
}

int SpriteStore_NewBlock(int count)
{
    int start;
    if (count <= 0) {
        return -1;
    }
    for (int n = GAME_TITLE_ACTIVE; n + count <= TOTAL; n++) {
        int k = 0;
        while (k < count && !(*ANIM(n + k)).used) {
            k++;
        }
        if (k == count) {
            return n;
        }
        n += k;
    }
    /* the free numbers at the end, and as many more as the block needs */
    start = TOTAL;
    while (start > GAME_TITLE_ACTIVE && !ANIM(start - 1)->used) {
        start--;
    }
    while (TOTAL < start + count) {
        if (!AppendNumber()) {
            return -1;
        }
    }
    return start;
}

int SpriteStore_NewNumber(void)
{
    for (int n = GAME_TITLE_ACTIVE; n < TOTAL; n++) {
        if (!(*ANIM(n)).used) {
            return n;
        }
    }
    return AppendNumber() ? TOTAL - 1 : -1;
}

void SpriteStore_Free(int number)
{
    if (number < 0 || number >= TOTAL) {
        return;
    }
    ReleaseAnim(number);
    Publish(number);
}

bool32 SpriteStore_Alias(int number, int target, const char *modId)
{
    if (number < 0 || number >= TOTAL || target < 0 || target >= TOTAL || !(*ANIM(target)).used || number == target) {
        return FALSE;
    }
    {
        char name[SPRITE_NAME_MAX];
        snprintf(name, sizeof(name), "%s", (*ANIM(number)).name);
        ReleaseAnim(number);
        if (number < GAME_TITLE_ACTIVE && name[0] != '\0') {
            snprintf((*ANIM(number)).name, sizeof((*ANIM(number)).name), "%s", name);
        } else {
            snprintf((*ANIM(number)).name, sizeof((*ANIM(number)).name), "%d", number);
        }
    }
    (*ANIM(number)).used = TRUE;
    (*ANIM(number)).aliasOf = target;
    snprintf((*ANIM(number)).modId, sizeof((*ANIM(number)).modId), "%s", modId ? modId : "");
    NameAdd(number);
    PublishAll();
    return TRUE;
}

/* ---------- the game's files ---------- */

static void AddFile(const char *path, u32 picture, int anim)
{
    if (sFileCount == sFileCap) {
        sFileCap = sFileCap ? sFileCap * 2 : 16384;
        sFiles = (StoreFile *)realloc(sFiles, sizeof(StoreFile) * sFileCap);
    }
    memset(&sFiles[sFileCount], 0, sizeof(StoreFile));
    sFiles[sFileCount].path = strdup(path);
    sFiles[sFileCount].picture = sFiles[sFileCount].gamePicture = picture;
    sFiles[sFileCount].anim = anim;
    sFileCount++;
}

static bool32 LoadGameAnim(int number, const char *name, bool32 report)
{
    char path[SPRITE_NAME_MAX + 16], folder[SPRITE_NAME_MAX + 16], full[1024], file[SPRITE_NAME_MAX], reason[500];
    JsonValue *root;
    AssetFiles_PathFromId(name, file, sizeof(file));
    snprintf(path, sizeof(path), "sprites/%s.lua", file);
    snprintf(folder, sizeof(folder), "sprites/%s", file);
    if (!AssetFiles_Locate(path, full, sizeof(full))) {
        fprintf(stderr, "[ASSETS] %s: missing\n", path);
        return FALSE;
    }
    root = LuaData_ParseFile(full, reason, sizeof(reason));
    if (root == NULL || root->type != JSON_OBJECT) {
        fprintf(stderr, "[ASSETS] %s\n", root == NULL ? reason : "an animation file returns a table of fields");
        Json_Free(root);
        return FALSE;
    }
    if (!SpriteStore_Build(number, name, root, folder, TRUE, -1, NULL, 0, "", reason, sizeof(reason))) {
        if (report) {
            fprintf(stderr, "[ASSETS] %s: %s\n", path, reason);
        }
        Json_Free(root);
        return FALSE;
    }
    Json_Free(root);
    (*ANIM(number)).game = TRUE;
    return TRUE;
}

bool32 SpriteStore_Init(void)
{
    JsonValue *index = AssetFiles_ReadJson("sprites/index.json");
    bool32 ok = TRUE;
    if (index == NULL) {
        return FALSE;
    }
    if (index->type != JSON_ARRAY || index->count != GAME_TITLE_ACTIVE) {
        fprintf(stderr, "[ASSETS] sprites/index.json: a list of %d animation names (null for an empty number)\n", GAME_TITLE_ACTIVE);
        Json_Free(index);
        return FALSE;
    }
    while (TOTAL < GAME_TITLE_ACTIVE) {
        if (!AppendNumber()) {
            fprintf(stderr, "[ASSETS] sprites/index.json: %s\n", sFullReason);
            Json_Free(index);
            return FALSE;
        }
    }
    for (int n = 0; n < TOTAL; n++) {
        (*ANIM(n)).aliasOf = -1;
    }
    /* names first, so a "same_as" or "goto" may name an animation after its own */
    for (int n = 0; n < GAME_TITLE_ACTIVE; n++) {
        const JsonValue *v = index->items[n];
        if (v->type == JSON_STRING) {
            (*ANIM(n)).used = TRUE;
            AssetFiles_IdFromPath(v->strVal, (*ANIM(n)).name, sizeof((*ANIM(n)).name));
            NameAdd(n);
        } else if (v->type != JSON_NULL) {
            fprintf(stderr, "[ASSETS] sprites/index.json: entry %d is not a name or null\n", n);
            ok = FALSE;
        }
    }
    if (ok && !sPoseRowsLoaded) {
        LoadPoseRows();
    }
    for (int n = 0; n < GAME_TITLE_ACTIVE && ok; n++) {
        if ((*ANIM(n)).used) {
            char name[SPRITE_NAME_MAX];
            snprintf(name, sizeof(name), "%s", (*ANIM(n)).name);
            ok = LoadGameAnim(n, name, TRUE);
        }
    }
    Json_Free(index);
    if (!ok) {
        return FALSE;
    }
    for (int n = 0; n < GAME_TITLE_ACTIVE; n++) {
        if ((*ANIM(n)).used) {
            char path[2 * SPRITE_NAME_MAX + 16], file[SPRITE_NAME_MAX];
            AssetFiles_PathFromId((*ANIM(n)).name, file, sizeof(file));
            snprintf(path, sizeof(path), "sprites/%s.lua", file);
            AddFile(path, PICTURE_NONE, n);
            if ((*ANIM(n)).aliasOf < 0) {
                for (int f = 0; f < (*ANIM(n)).frameCount; f++) {
                    bool32 seen = FALSE;
                    for (int g = 0; g < f && !seen; g++) {
                        seen = (strcmp((*ANIM(n)).frameFiles[g], (*ANIM(n)).frameFiles[f]) == 0);
                    }
                    if (!seen) {
                        snprintf(path, sizeof(path), "sprites/%s/%s", file, (*ANIM(n)).frameFiles[f]);
                        AddFile(path, (*ANIM(n)).frames[f].picture, n);
                    }
                }
            }
        }
        sGameAnims[n] = (*ANIM(n)); /* shares the buffers: SpriteStore_Reset puts the game's back */
    }
    if (sFileCount > 0) {
        if (sFileCount < sFileCap) {
            StoreFile *shrunk = (StoreFile *)realloc(sFiles, sizeof(StoreFile) * (size_t)sFileCount);
            if (shrunk != NULL) {
                sFiles = shrunk;
                sFileCap = sFileCount;
            }
        }
        size_t totalPathBytes = 0;
        for (int i = 0; i < sFileCount; i++) {
            totalPathBytes += strlen(sFiles[i].path) + 1u;
        }
        sFilePathPool = (char *)malloc(totalPathBytes);
        if (sFilePathPool != NULL) {
            size_t off = 0;
            for (int i = 0; i < sFileCount; i++) {
                size_t len = strlen(sFiles[i].path) + 1u;
                memcpy(sFilePathPool + off, sFiles[i].path, len);
                free(sFiles[i].path);
                sFiles[i].path = sFilePathPool + off;
                off += len;
            }
        }
    }
    Pictures_MarkGame();
    PublishAll();
    sReady = TRUE;
    return TRUE;
}

void SpriteStore_Reset(void)
{
    if (!sReady) {
        return;
    }
    for (int n = 0; n < TOTAL; n++) {
        if (n < GAME_TITLE_ACTIVE && (*ANIM(n)).variants == sGameAnims[n].variants && (*ANIM(n)).aliasOf == sGameAnims[n].aliasOf) {
            if ((*ANIM(n)).frames != sGameAnims[n].frames) {
                /* a mod's pose took a picture's place: only the frames were copied (SetPosePicture) */
                free((*ANIM(n)).frames);
                (*ANIM(n)) = sGameAnims[n];
            }
            continue;
        }
        if (n >= GAME_TITLE_ACTIVE || !((*ANIM(n)).variants == sGameAnims[n].variants)) {
            if (n < GAME_TITLE_ACTIVE && (*ANIM(n)).frames == sGameAnims[n].frames) {
                memset(&(*ANIM(n)), 0, sizeof(Anim)); /* the buffers are the game's */
            } else {
                FreeAnimData(&(*ANIM(n)));
            }
        }
        if (n < GAME_TITLE_ACTIVE) {
            (*ANIM(n)) = sGameAnims[n];
        }
    }
    /* the mods' numbers go: the list holds the game's again */
    while (TOTAL > GAME_TITLE_ACTIVE) {
        free(ANIM(TOTAL - 1));
        GrowList_Pop(&sAnimList);
    }
    NameRebuild();
    for (int i = 0; i < sFileCount; i++) {
        sFiles[i].picture = sFiles[i].gamePicture;
        sFiles[i].modId[0] = '\0';
    }
    PublishAll();
}

/* A mod's PNG at a game pose's path takes the pose's place in every frame of its animation. */
/* Pose file `fileIndex` becomes the PNG at `path` (a mod's): every frame that shows it. */
static bool32 SetPosePicture(int fileIndex, const char *path, const char *modId, char *reason, size_t reasonSize)
{
    StoreFile *f = &sFiles[fileIndex];
    u32 id;
    Anim *a;
    id = Pictures_Load(path, FALSE, modId, reason, reasonSize);
    if (id == PICTURE_NONE) {
        return FALSE;
    }
    a = &(*ANIM(f->anim));
    if (a->frames == sGameAnims[f->anim].frames) {
        /* copy the game's frames before changing them */
        SpriteFrame *frames = (SpriteFrame *)malloc(sizeof(SpriteFrame) * (a->frameCount ? a->frameCount : 1));
        memcpy(frames, a->frames, sizeof(SpriteFrame) * a->frameCount);
        a->frames = frames;
        /* the rest of the game's buffers stay shared: Reset frees only the copy */
    }
    {
        const Picture *p = Picture_Get(id);
        const Picture *old = Picture_Get(f->gamePicture);
        if (old != NULL) {
            Picture_GetMutable(id)->gameRow = old->gameRow;
        }
        for (int k = 0; k < a->frameCount; k++) {
            if (a->frames[k].picture == f->picture) {
                const SpriteFrame *gf = &sGameAnims[f->anim].frames[k];
                a->frames[k].picture = id;
                a->frames[k].width = p->width;
                a->frames[k].height = p->height;
                if (old != NULL && (old->width != p->width || old->height != p->height)) {
                    /* a picture of another size keeps the origin's place relative to its size */
                    a->frames[k].originX = (s16)(gf->originX * p->width / (old->width ? old->width : 1));
                    a->frames[k].originY = (s16)(gf->originY * p->height / (old->height ? old->height : 1));
                } else {
                    a->frames[k].originX = gf->originX;
                    a->frames[k].originY = gf->originY;
                }
            }
        }
    }
    {
        /* still drawn with the animation's colour list while its own colours are the list's */
        Picture *p = Picture_GetMutable(id);
        const ColorList *l = Colors_Get(a->colors);
        bool32 same = (l != NULL && l->game555 != NULL && p->pixels != NULL && !p->trueColor && p->colorCount <= l->gameCount);
        for (int i = 1; same && i < p->colorCount; i++) {
            same = (p->palette555[i] == l->game555[i]);
        }
        p->list = same ? a->colors : COLORS_NONE;
    }
    f->picture = id;
    snprintf(f->modId, sizeof(f->modId), "%s", modId ? modId : "");
    Publish(f->anim);
    return TRUE;
}

static void ApplyModPicture(int fileIndex)
{
    StoreFile *f = &sFiles[fileIndex];
    char key[2 * SPRITE_NAME_MAX + 16], reason[300];
    const char *modId = NULL, *path;
    snprintf(key, sizeof(key), "%s", f->path);
    key[strlen(key) - 4] = '\0';
    path = ModAsset_FilePath(key, &modId);
    if (path == NULL) {
        return;
    }
    if (!SetPosePicture(fileIndex, path, modId, reason, sizeof(reason))) {
        char msg[600];
        snprintf(msg, sizeof(msg), "%s: %s; the game's picture is kept", f->path, reason);
        fprintf(stderr, "[MOD] %s: %s: %s\n", modId ? modId : "?", path, msg);
        ModConsole_Add(MOD_LOG_ERROR, modId, msg);
    }
}

bool32 SpriteStore_ReplacePose(const char *posePath, const char *pngPath, const char *modId, char *reason, size_t reasonSize)
{
    int i = SpriteStore_FindFile(posePath);
    if (i < 0 || sFiles[i].gamePicture == PICTURE_NONE) {
        snprintf(reason, reasonSize, "\"%s\" is not one of the game's pose pictures", posePath);
        return FALSE;
    }
    if ((*ANIM(sFiles[i].anim)).variants != sGameAnims[sFiles[i].anim].variants) {
        snprintf(reason, reasonSize, "the animation of \"%s\" has been replaced as a whole", posePath);
        return FALSE;
    }
    return SetPosePicture(i, pngPath, modId, reason, reasonSize);
}

void SpriteStore_ApplyMods(void)
{
    if (!sReady) {
        return;
    }
    /* a content folder's animation file at a game path is applied by the loader (sa3.animations);
     * here its pictures at the game's paths replace the game's poses of animations nobody rebuilt */
    for (int i = 0; i < sFileCount; i++) {
        if (sFiles[i].gamePicture != PICTURE_NONE && (*ANIM(sFiles[i].anim)).variants == sGameAnims[sFiles[i].anim].variants) {
            ApplyModPicture(i);
        }
    }
    PublishAll();
}

/* ---------- files for sa3.assets ---------- */

int SpriteStore_FileCount(void) { return sFileCount; }
const char *SpriteStore_FilePath(int index) { return (index >= 0 && index < sFileCount) ? sFiles[index].path : NULL; }
const char *SpriteStore_FileMod(int index)
{
    return (index >= 0 && index < sFileCount && sFiles[index].modId[0]) ? sFiles[index].modId : NULL;
}
int SpriteStore_FileAnim(int index) { return (index >= 0 && index < sFileCount) ? sFiles[index].anim : -1; }
u32 SpriteStore_FilePicture(int index) { return (index >= 0 && index < sFileCount) ? sFiles[index].picture : PICTURE_NONE; }

int SpriteStore_FindFile(const char *path)
{
    size_t n;
    if (path == NULL) {
        return -1;
    }
    n = strlen(path);
    for (int i = 0; i < sFileCount; i++) {
        const char *p = sFiles[i].path;
        size_t m = strlen(p);
        if (strcmp(p, path) == 0) {
            return i;
        }
        /* without the extension */
        if (n < m && strncmp(p, path, n) == 0 && p[n] == '.' && strchr(p + n, '/') == NULL) {
            return i;
        }
    }
    return -1;
}
