#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "game/game.h"
#include "platform/shared/grow_list.h"
#include "mod_characters_internal.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_rules_api.h"
#include "platform/shared/mod_save.h"

/*
 * Character roster registry, localized text/anim helpers, definition lifecycle,
 * unlock state, and active player-to-character assignment.
 */

/* The roster (LIMITS_PLAN.md Kind A): a list that grows while folders load, found by id through a name
 * index, frozen when the game starts. Entries move while it grows: keep a roster id, not a pointer,
 * across a ModChar_Register. */
static GrowList sRosterList; /* ModCharDef */
static NameIndex sRosterIndex;
#define ROSTER(i)    GROW_LIST_AT(&sRosterList, ModCharDef, (i))
#define sRosterCount ((int)sRosterList.count)
static bool8 sListsReady = FALSE;

static void FreezeLists(void)
{
    GrowList_Freeze(&sRosterList);
    ModCharInternal_FreezeInteractions();
    ModCharInternal_FreezeSlots();
}

static void UnfreezeLists(void)
{
    sRosterList.frozen = FALSE;
    ModCharInternal_UnfreezeInteractions();
    ModCharInternal_UnfreezeSlots();
}

void ModCharInternal_EnsureLists(void)
{
    if (sListsReady) {
        return;
    }
    sListsReady = TRUE;
    GrowList_Init(&sRosterList, sizeof(ModCharDef), GROW_LIST_CEILING, "characters");
    NameIndex_Init(&sRosterIndex);
    ModCharInternal_InitInteractions();
    ModCharInternal_InitSlots();
    ModLimits_RegisterFreeze(FreezeLists, UnfreezeLists);
}

/* ------------------------------------------------------------------ */
/* Unlock persistence: delegated to ModSave (Lua-authoritative save)  */
/* ------------------------------------------------------------------ */

static bool32 IsPersistedUnlocked(const char *id) { return ModSave_IsUnlocked(id); }

/* ------------------------------------------------------------------ */
/* Registry                                                            */
/* ------------------------------------------------------------------ */

static bool32 Fail(char *err, size_t errSize, const char *fmt, const char *arg)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, arg);
    }
    return FALSE;
}

void ModChar_FreeLangText(ModCharLangText **list, u32 *count)
{
    if (list == NULL || count == NULL) {
        return;
    }
    if (*list != NULL) {
        for (u32 i = 0; i < *count; i++) {
            free((*list)[i].text);
        }
        free(*list);
        *list = NULL;
    }
    *count = 0;
}

void ModChar_FreeLangAnim(ModCharLangAnim **list, u32 *count)
{
    if (list == NULL || count == NULL) {
        return;
    }
    free(*list);
    *list = NULL;
    *count = 0;
}

bool32 ModChar_SetLangText(ModCharLangText **list, u32 *count, const char *lang, const char *text)
{
    if (list == NULL || count == NULL || lang == NULL || lang[0] == '\0' || strlen(lang) >= MOD_LANG_CODE_LEN || text == NULL) {
        return FALSE;
    }
    for (u32 i = 0; i < *count; i++) {
        if (strcmp((*list)[i].lang, lang) == 0) {
            char *copy = strdup(text);
            if (copy == NULL) {
                return FALSE;
            }
            free((*list)[i].text);
            (*list)[i].text = copy;
            return TRUE;
        }
    }
    if (*count >= GROW_LIST_CEILING) {
        return FALSE;
    }
    char *copy = strdup(text);
    if (copy == NULL) {
        return FALSE;
    }
    ModCharLangText *grown = (ModCharLangText *)realloc(*list, sizeof(ModCharLangText) * (size_t)(*count + 1));
    if (grown == NULL) {
        free(copy);
        return FALSE;
    }
    *list = grown;
    ModCharLangText *dst = &(*list)[*count];
    memset(dst, 0, sizeof(*dst));
    snprintf(dst->lang, sizeof(dst->lang), "%s", lang);
    dst->text = copy;
    (*count)++;
    return TRUE;
}

bool32 ModChar_SetLangAnim(ModCharLangAnim **list, u32 *count, const char *lang, ModCharAnimRef ref)
{
    if (list == NULL || count == NULL || lang == NULL || lang[0] == '\0' || strlen(lang) >= MOD_LANG_CODE_LEN) {
        return FALSE;
    }
    for (u32 i = 0; i < *count; i++) {
        if (strcmp((*list)[i].lang, lang) == 0) {
            (*list)[i].anim = ref;
            return TRUE;
        }
    }
    if (*count >= GROW_LIST_CEILING) {
        return FALSE;
    }
    ModCharLangAnim *grown = (ModCharLangAnim *)realloc(*list, sizeof(ModCharLangAnim) * (size_t)(*count + 1));
    if (grown == NULL) {
        return FALSE;
    }
    *list = grown;
    ModCharLangAnim *dst = &(*list)[*count];
    memset(dst, 0, sizeof(*dst));
    snprintf(dst->lang, sizeof(dst->lang), "%s", lang);
    dst->anim = ref;
    (*count)++;
    return TRUE;
}

bool32 ModCharInternal_CopyLangTextList(ModCharLangText **dst, u32 *dstCount, const ModCharLangText *src, u32 srcCount)
{
    *dst = NULL;
    *dstCount = 0;
    if (src == NULL || srcCount == 0) {
        return TRUE;
    }
    ModCharLangText *arr = (ModCharLangText *)calloc(srcCount, sizeof(ModCharLangText));
    if (arr == NULL) {
        return FALSE;
    }
    for (u32 i = 0; i < srcCount; i++) {
        snprintf(arr[i].lang, sizeof(arr[i].lang), "%s", src[i].lang);
        if (src[i].text != NULL) {
            arr[i].text = strdup(src[i].text);
            if (arr[i].text == NULL) {
                ModChar_FreeLangText(&arr, &i);
                return FALSE;
            }
        }
    }
    *dst = arr;
    *dstCount = srcCount;
    return TRUE;
}

bool32 ModCharInternal_CopyLangAnimList(ModCharLangAnim **dst, u32 *dstCount, const ModCharLangAnim *src, u32 srcCount)
{
    *dst = NULL;
    *dstCount = 0;
    if (src == NULL || srcCount == 0) {
        return TRUE;
    }
    ModCharLangAnim *arr = (ModCharLangAnim *)malloc(sizeof(ModCharLangAnim) * srcCount);
    if (arr == NULL) {
        return FALSE;
    }
    memcpy(arr, src, sizeof(ModCharLangAnim) * srcCount);
    *dst = arr;
    *dstCount = srcCount;
    return TRUE;
}

static const char *FindLangText(const ModCharLangText *list, u32 count, const char *lang)
{
    if (list == NULL || count == 0 || lang == NULL || lang[0] == '\0') {
        return NULL;
    }
    for (u32 i = 0; i < count; i++) {
        if (strcmp(list[i].lang, lang) == 0 && list[i].text != NULL && list[i].text[0] != '\0') {
            return list[i].text;
        }
    }
    return NULL;
}

const char *ModCharInternal_ResolveLangText(const ModCharLangText *list, u32 count, const char *lang, const char *fallbackText)
{
    const char *target = (lang != NULL && lang[0] != '\0') ? lang : ModLanguages_CurrentCode();
    const char *res = FindLangText(list, count, target);
    if (res != NULL) {
        return res;
    }
    if (target != NULL && target[0] != '\0') {
        const char *fb = ModLanguages_FallbackCode(target);
        if (fb != NULL && fb[0] != '\0' && strcmp(fb, target) != 0) {
            res = FindLangText(list, count, fb);
            if (res != NULL) {
                return res;
            }
        }
    }
    if (target == NULL || strcmp(target, "en") != 0) {
        res = FindLangText(list, count, "en");
        if (res != NULL) {
            return res;
        }
    }
    if (fallbackText != NULL && fallbackText[0] != '\0') {
        return fallbackText;
    }
    for (u32 i = 0; i < count; i++) {
        if (list[i].text != NULL && list[i].text[0] != '\0') {
            return list[i].text;
        }
    }
    return NULL;
}

static const ModCharAnimRef *FindLangAnim(const ModCharLangAnim *list, u32 count, const char *lang)
{
    if (list == NULL || count == 0 || lang == NULL || lang[0] == '\0') {
        return NULL;
    }
    for (u32 i = 0; i < count; i++) {
        if (strcmp(list[i].lang, lang) == 0 && list[i].anim.set && list[i].anim.anim >= 0) {
            return &list[i].anim;
        }
    }
    return NULL;
}

bool32 ModCharInternal_ResolveLangAnim(const ModCharLangAnim *list, u32 count, const char *lang,
                                       const ModCharAnimRef *fallbackAnim, s16 *anim, u16 *variant)
{
    const char *target = (lang != NULL && lang[0] != '\0') ? lang : ModLanguages_CurrentCode();
    const ModCharAnimRef *r = FindLangAnim(list, count, target);
    if (r == NULL && target != NULL && target[0] != '\0') {
        const char *fb = ModLanguages_FallbackCode(target);
        if (fb != NULL && fb[0] != '\0' && strcmp(fb, target) != 0) {
            r = FindLangAnim(list, count, fb);
        }
    }
    if (r == NULL && (target == NULL || strcmp(target, "en") != 0)) {
        r = FindLangAnim(list, count, "en");
    }
    if (r == NULL && fallbackAnim != NULL && fallbackAnim->set && fallbackAnim->anim >= 0) {
        r = fallbackAnim;
    }
    if (r == NULL) {
        for (u32 i = 0; i < count; i++) {
            if (list[i].anim.set && list[i].anim.anim >= 0) {
                r = &list[i].anim;
                break;
            }
        }
    }
    if (r == NULL) {
        return FALSE;
    }
    if (anim != NULL) {
        *anim = r->anim;
    }
    if (variant != NULL) {
        *variant = r->variant;
    }
    return TRUE;
}

/* Nothing named: every slot, effect, ui picture and ability slot empty (the file fills them). The slot
 * and effect tables are made once every folder has loaded (ModChar_SizeAfterLoad). */
static void ClearAnimationFields(ModCharDef *def)
{
    ModCharAbilities *a = &def->abilities;
    free(def->slots);
    free(def->effects);
    def->slots = def->effects = NULL;
    def->slotCount = def->effectCount = 0;
    def->ui.lifeIcon.anim = def->ui.introName.anim = def->ui.itemBoxIcon.anim = def->ui.omochao.anim = -1;
    def->ui.selectPortrait.anim = def->ui.selectNameTag.anim = def->ui.selectWheelIcon.anim = def->ui.selectLocked.anim = -1;
    ModChar_FreeLangAnim(&def->ui.selectNameTagByLang, &def->ui.selectNameTagByLangCount);
    def->ui.selectColors = COLORS_NONE;
    def->ui.resultsName.anim = def->ui.openingName.anim = def->ui.timeRecordIcon.anim = -1;
    def->ui.bonusIcon.anim = def->ui.mpIndicator.anim = -1;
    for (int i = 0; i < MOD_CHAR_CREDITS_POSES; i++) {
        def->ui.credits.poses[i].anim = -1;
    }
    def->ui.credits.set = FALSE;
    def->colors.mpBg = COLORS_NONE;
    for (int i = 0; i < MOD_CHAR_SP_TORNADO_ANIMS; i++) {
        def->specialStage.tornadoAnims[i].anim = -1;
    }
    def->specialStage.hudIcon.anim = -1;
    def->specialStage.set = FALSE;
    a->tagStart = a->tagCarryStart = a->tagCarryHold = MOD_CHAR_SLOT_NONE;
    a->partnerCarry[0] = a->partnerCarry[1] = MOD_CHAR_SLOT_NONE;
    a->partnerBoost = a->partnerFlyLaunch = a->trickNeutralSlot = MOD_CHAR_SLOT_NONE;
    a->trickUpFollowup = a->trickDownFollowup = MOD_CHAR_SLOT_NONE;
    free(a->landReset);
    a->landReset = NULL;
    a->landResetCount = 0;
}

void ModChar_FreeDef(ModCharDef *def)
{
    if (def == NULL) {
        return;
    }
    free(def->slots);
    free(def->effects);
    free(def->shapes);
    free(def->abilities.landReset);
    free(def->tunings);
    if (def->limbs != NULL) {
        for (u32 i = 0; i < def->limbCount; i++) {
            free(def->limbs[i].showOn);
        }
        free(def->limbs);
    }
    ModChar_FreeLangText(&def->nameByLang, &def->nameByLangCount);
    ModChar_FreeLangAnim(&def->ui.selectNameTagByLang, &def->ui.selectNameTagByLangCount);
    ModSoundTable_Free(&def->sounds);
    def->slots = def->effects = NULL;
    def->shapes = NULL;
    def->abilities.landReset = NULL;
    def->tunings = NULL;
    def->limbs = NULL;
    def->slotCount = def->effectCount = def->shapeCount = def->abilities.landResetCount = def->tuningCount = def->limbCount = 0;
}

/* *dst = a copy of src that owns lists of its own. */
static void CopyDef(ModCharDef *dst, const ModCharDef *src)
{
    *dst = *src;
    dst->slots = dst->effects = NULL;
    dst->shapes = NULL;
    dst->abilities.landReset = NULL;
    dst->tunings = NULL;
    dst->limbs = NULL;
    dst->nameByLang = NULL;
    dst->nameByLangCount = 0;
    dst->ui.selectNameTagByLang = NULL;
    dst->ui.selectNameTagByLangCount = 0;
    dst->slotCount = dst->effectCount = dst->shapeCount = dst->abilities.landResetCount = dst->tuningCount = dst->limbCount = 0;
    ModSoundTable_Clear(&dst->sounds);
    ModCharInternal_CopyLangTextList(&dst->nameByLang, &dst->nameByLangCount, src->nameByLang, src->nameByLangCount);
    ModCharInternal_CopyLangAnimList(&dst->ui.selectNameTagByLang, &dst->ui.selectNameTagByLangCount, src->ui.selectNameTagByLang,
                                     src->ui.selectNameTagByLangCount);
    if (src->slotCount > 0 && (dst->slots = malloc(sizeof(ModCharAnimRef) * src->slotCount)) != NULL) {
        memcpy(dst->slots, src->slots, sizeof(ModCharAnimRef) * src->slotCount);
        dst->slotCount = src->slotCount;
    }
    if (src->effectCount > 0 && (dst->effects = malloc(sizeof(ModCharAnimRef) * src->effectCount)) != NULL) {
        memcpy(dst->effects, src->effects, sizeof(ModCharAnimRef) * src->effectCount);
        dst->effectCount = src->effectCount;
    }
    if (src->shapeCount > 0 && (dst->shapes = malloc(sizeof(ModCharShape) * src->shapeCount)) != NULL) {
        memcpy(dst->shapes, src->shapes, sizeof(ModCharShape) * src->shapeCount);
        dst->shapeCount = src->shapeCount;
    }
    if (src->abilities.landResetCount > 0 && (dst->abilities.landReset = malloc(sizeof(s32) * src->abilities.landResetCount)) != NULL) {
        memcpy(dst->abilities.landReset, src->abilities.landReset, sizeof(s32) * src->abilities.landResetCount);
        dst->abilities.landResetCount = src->abilities.landResetCount;
    }
    if (src->tuningCount > 0 && (dst->tunings = malloc(sizeof(ModTunable) * src->tuningCount)) != NULL) {
        memcpy(dst->tunings, src->tunings, sizeof(ModTunable) * src->tuningCount);
        dst->tuningCount = src->tuningCount;
    }
    if (src->limbCount > 0 && (dst->limbs = calloc(src->limbCount, sizeof(ModCharLimbDef))) != NULL) {
        dst->limbCount = src->limbCount;
        for (u32 i = 0; i < src->limbCount; i++) {
            dst->limbs[i] = src->limbs[i];
            dst->limbs[i].showOn = NULL;
            dst->limbs[i].showOnCount = 0;
            if (src->limbs[i].showOnCount > 0 && src->limbs[i].showOn != NULL) {
                dst->limbs[i].showOn = malloc(sizeof(ModCharLimbShowCond) * src->limbs[i].showOnCount);
                if (dst->limbs[i].showOn != NULL) {
                    memcpy(dst->limbs[i].showOn, src->limbs[i].showOn, sizeof(ModCharLimbShowCond) * src->limbs[i].showOnCount);
                    dst->limbs[i].showOnCount = src->limbs[i].showOnCount;
                }
            }
        }
    }
    ModSoundTable_Copy(&dst->sounds, &src->sounds);
}

void ModChar_InitDefaultDef(ModCharDef *def, const ModCharDef *copyFrom)
{
    if (def == NULL) {
        return;
    }
    if (copyFrom != NULL) {
        CopyDef(def, copyFrom);
        def->used = FALSE;
        def->ownerMod = -1;
        def->loadedFromLua = TRUE;
        def->modified = FALSE;
        def->hookMask = 0;
        return;
    }

    memset(def, 0, sizeof(*def));
    ModSoundTable_Clear(&def->sounds);
    def->ownerMod = -1;
    def->loadedFromLua = TRUE;
    def->unlocked = TRUE;
    def->defaultUnlocked = TRUE;
    def->selectOrder = -1;
    def->physics.maxSpeed = 7.5f;
    def->physics.boostSpeed = 10.0f;
    def->physics.topSpeedMargin = 2.0f;
    def->physics.accel = 12.0f / 256.0f;
    def->physics.decel = 0.25f;
    def->physics.jumpForce = 4.875f;
    def->physics.underwaterJumpForce = 2.625f;
    def->physics.gravity = 0.1640625f;
    def->physics.underwaterGravity = 0.046875f;
    def->physics.slopeFactor = 3.0f / 32.0f;
    def->physics.knockbackX = 0x0160;
    def->physics.knockbackY = 0x02C0;
    def->physics.ringAccel[0] = 8;
    def->physics.ringAccel[1] = 12;
    def->physics.ringAccel[2] = 14;
    def->physics.ringAccel[3] = 16;
    def->physics.ringAccel[4] = 18;
    def->physics.deathImpulse = 4.875f;
    def->physics.underwaterDeathImpulse = 2.625f;
    def->physics.spindashInitial = 2.0f;
    def->physics.spindashTapBoost = 2.0f;
    def->physics.spindashMax = 8.0f;
    def->physics.rollFriction = 8.0f / 256.0f;
    def->physics.friction = 8.0f / 256.0f;
    def->physics.jumpReleaseCap = 3.0f;
    def->physics.underwaterJumpReleaseCap = 1.5f;
    for (int i = 0; i < MOD_CHAR_SPINDASH_LEVELS; i++) {
        def->physics.spindashRelease[i] = 6.0f + (0.375f * (f32)i);
    }
    def->abilities.jumpAirAllowUnderwater = TRUE;
    ClearAnimationFields(def);
}

bool32 ModChar_SizeAfterLoad(ModCharDef *def)
{
    u32 slots = (u32)ModChar_SlotCount(), effects = (u32)ModChar_EffectCount();
    ModCharAnimRef *s, *e;
    if (def == NULL) {
        return FALSE;
    }
    s = (slots > 0) ? (ModCharAnimRef *)malloc(sizeof(ModCharAnimRef) * slots) : NULL;
    e = (effects > 0) ? (ModCharAnimRef *)malloc(sizeof(ModCharAnimRef) * effects) : NULL;
    if ((slots > 0 && s == NULL) || (effects > 0 && e == NULL)) {
        free(s);
        free(e);
        return FALSE;
    }
    for (u32 i = 0; i < slots; i++) {
        s[i].anim = -1;
        s[i].variant = 0;
        s[i].set = FALSE;
    }
    for (u32 i = 0; i < effects; i++) {
        e[i].anim = -1;
        e[i].variant = 0;
        e[i].set = FALSE;
    }
    free(def->slots);
    free(def->effects);
    def->slots = s;
    def->slotCount = slots;
    def->effects = e;
    def->effectCount = effects;
    ModSoundTable_Fit(&def->sounds);
    return TRUE;
}

int ModChar_GetCount(void) { return sRosterCount; }

const ModCharDef *ModChar_Get(int rosterId)
{
    if (rosterId < 0 || rosterId >= sRosterCount || !ROSTER(rosterId)->used) {
        return NULL;
    }
    return ROSTER(rosterId);
}

ModCharDef *ModChar_GetMutable(int rosterId)
{
    return (rosterId >= 0 && rosterId < sRosterCount && (*ROSTER(rosterId)).used) ? ROSTER(rosterId) : NULL;
}

static const char *RosterIdOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sRosterList.count) ? ROSTER(i)->id : "";
}

int ModChar_Find(const char *id)
{
    int r;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    ModCharInternal_EnsureLists();
    r = (int)NameIndex_Get(&sRosterIndex, id, RosterIdOf, NULL);
    return (r >= 0 && ROSTER(r)->used) ? r : -1;
}

int ModChar_Register(ModCharDef *init, int slot, int ownerMod, char *err, size_t errSize)
{
    int rosterId;
    ModCharDef c;
    ModCharInternal_EnsureLists();
    if (init == NULL || init->id[0] == '\0') {
        Fail(err, errSize, "a character needs an id%s", "");
        return -1;
    }
    if (ModChar_Find(init->id) >= 0) {
        Fail(err, errSize, "a character with the id '%s' already exists", init->id);
        return -1;
    }
    if (slot >= 0) {
        if (slot >= PLAYABLE_COUNT || (slot < sRosterCount && ROSTER(slot)->used)) {
            Fail(err, errSize, "number: the engine's character slots are 0..4 and each holds one character (%s)", init->id);
            return -1;
        }
        rosterId = slot;
    } else {
        rosterId = (sRosterCount < PLAYABLE_COUNT) ? PLAYABLE_COUNT : sRosterCount;
    }
    /* the list grows to hold the entry (the game's five keep 0..4; an entry not taken stays unused) */
    while (sRosterCount <= rosterId) {
        char why[160];
        if (GrowList_Add(&sRosterList, why, sizeof(why)) == NULL) {
            if (err != NULL && errSize > 0) {
                snprintf(err, errSize, "cannot add the character '%s': %s", init->id, why);
            }
            return -1;
        }
    }

    c = *init;
    c.ownerMod = ownerMod;
    c.used = TRUE;
    c.loadedFromLua = TRUE;
    c.modified = (ownerMod >= 0);
    c.disabled = FALSE;
    if (c.name[0] == '\0') {
        snprintf(c.name, sizeof(c.name), "%s", c.id);
    }
    if (c.selectOrder < 0) {
        c.selectOrder = (s16)rosterId;
    }
    c.defaultUnlocked = c.unlocked;
    c.unlocked = c.unlocked || IsPersistedUnlocked(c.id);

    *ROSTER(rosterId) = c; /* the roster takes over init's lists */
    memset(init, 0, sizeof(*init));
    NameIndex_Put(&sRosterIndex, ROSTER(rosterId)->id, (u32)rosterId, RosterIdOf, NULL);
    return rosterId;
}

int ModChar_Replace(int rosterId, ModCharDef *updated, int ownerMod, char *err, size_t errSize)
{
    ModCharDef c, *old;
    if (rosterId < 0 || rosterId >= sRosterCount || !ROSTER(rosterId)->used || updated == NULL) {
        Fail(err, errSize, "replace() target character does not exist%s", "");
        return -1;
    }
    old = ROSTER(rosterId);
    c = *updated;
    snprintf(c.id, sizeof(c.id), "%s", old->id);
    c.used = TRUE;
    c.loadedFromLua = TRUE;
    c.modified = (ownerMod >= 0) || old->modified;
    c.ownerMod = ownerMod;
    c.disabled = old->disabled;
    if (c.name[0] == '\0') {
        snprintf(c.name, sizeof(c.name), "%s", c.id);
    }
    if (c.selectOrder < 0) {
        c.selectOrder = old->selectOrder;
    }
    c.defaultUnlocked = c.unlocked;
    c.unlocked = c.unlocked || IsPersistedUnlocked(c.id);
    ModChar_FreeDef(old);
    *old = c; /* takes over updated's lists */
    memset(updated, 0, sizeof(*updated));
    return rosterId;
}

const ModTunable *ModChar_FindTunable(const ModCharDef *def, const char *path)
{
    if (def == NULL || def->tunings == NULL || path == NULL || path[0] == '\0') {
        return NULL;
    }
    for (u32 i = 0; i < def->tuningCount; i++) {
        if (strcmp(def->tunings[i].key, path) == 0) {
            return &def->tunings[i];
        }
    }
    return NULL;
}

void ModChar_Disable(int rosterId)
{
    if (rosterId >= 0 && rosterId < sRosterCount && (*ROSTER(rosterId)).used) {
        (*ROSTER(rosterId)).disabled = TRUE;
    }
}

bool32 ModChar_IsDisabled(int rosterId)
{
    return rosterId >= 0 && rosterId < sRosterCount && (*ROSTER(rosterId)).used && (*ROSTER(rosterId)).disabled;
}

bool32 ModChar_IsPlayable(int rosterId)
{
    return rosterId >= 0 && rosterId < sRosterCount && (*ROSTER(rosterId)).used && !(*ROSTER(rosterId)).disabled;
}

/* The playable characters in select order (select_order, then roster order), into a malloc'd list the
 * caller frees (NULL when there are none); returns how many. */
static int PlayableInSelectOrder(int **out)
{
    int *all = (sRosterCount > 0) ? (int *)malloc(sizeof(int) * (size_t)sRosterCount) : NULL;
    int n = 0;
    *out = all;
    if (all == NULL) {
        return 0;
    }
    for (int r = 0; r < sRosterCount; r++) {
        if (!ModChar_IsPlayable(r)) {
            continue;
        }
        /* insertion sort, stable: a later character with the same order goes after */
        int at = n++;
        while (at > 0 && ROSTER(all[at - 1])->selectOrder > ROSTER(r)->selectOrder) {
            all[at] = all[at - 1];
            at--;
        }
        all[at] = r;
    }
    return n;
}

bool32 ModChar_StartingTeam(int *leader, int *partner)
{
    int *all, first[2];
    int count = PlayableInSelectOrder(&all), n = 0;
    /* a new game starts with the first two that are unlocked (as the game starts with Sonic and
     * Tails); when every playable character is locked, with the first two playable ones */
    for (int i = 0; i < count && n < 2; i++) {
        if (ROSTER(all[i])->unlocked) {
            first[n++] = all[i];
        }
    }
    if (n == 0) {
        for (int i = 0; i < count && n < 2; i++) {
            first[n++] = all[i];
        }
    }
    free(all);
    if (n == 0) {
        return FALSE;
    }
    *leader = first[0];
    *partner = (n > 1) ? first[1] : first[0]; /* one playable character partners itself */
    return TRUE;
}

int ModChar_CheckPlayable(void)
{
    int *all, playable = PlayableInSelectOrder(&all);
    free(all);
    if (sRosterCount == 0 || playable > 0) {
        return 0;
    }
    /* every character is disabled: the game needs one, so they stay on */
    for (int r = 0; r < sRosterCount; r++) {
        if (ROSTER(r)->used) {
            ROSTER(r)->disabled = FALSE;
        }
    }
    return 1;
}

void ModChar_Reset(void)
{
    ModCharInternal_EnsureLists();
    for (int i = 0; i < sRosterCount; i++) {
        ModChar_FreeDef(ROSTER(i));
    }
    GrowList_Clear(&sRosterList);
    NameIndex_Clear(&sRosterIndex);
    ModCharInternal_ResetInteractions();
    ModCharInternal_ResetSlots();
    ModCharInternal_ResetPlayerInitDone();
    ModCharInternal_ResetPlayOverlay();
}

void ModChar_SanitizeActivePlayers(void)
{
    /* a player whose character is gone or disabled takes the starting team's (Step 3C3 item 8):
     * the second player its partner, the others its leader */
    int leader = CHARACTER_SONIC, partner = CHARACTER_SONIC;
    ModChar_StartingTeam(&leader, &partner);
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        u16 c = gPlayers[i].identityBits.character;
        if (c >= (u32)sRosterCount || !ROSTER(c)->used || ROSTER(c)->disabled) {
            gPlayers[i].identityBits.character = (u16)((i == PLAYER_SLOT_B) ? partner : leader);
            gPlayers[i].identityBits.forceAnimRestart = 1;
            ModCharInternal_ClearPlayerInitDone(i);
        }
    }
}

bool32 ModChar_IsUnlocked(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) && c->unlocked && !c->disabled;
}

void ModChar_SetUnlockedState(int rosterId, bool32 unlocked)
{
    if (rosterId < 0 || rosterId >= sRosterCount || !ROSTER(rosterId)->used) {
        return;
    }
    ROSTER(rosterId)->unlocked = unlocked ? TRUE : FALSE;
}

bool32 ModChar_IsOffered(int character, u32 unlockedBits, u32 mask)
{
    return (unlockedBits & mask) != 0 && !ModChar_IsDisabled(character);
}

bool32 ModChar_Unlock(const char *id)
{
    int rosterId = ModChar_Find(id);
    if (rosterId < 0) {
        return FALSE;
    }
    (*ROSTER(rosterId)).unlocked = TRUE;
    ModSave_SetUnlocked(id, TRUE);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Player assignment                                                   */
/* ------------------------------------------------------------------ */

void ModChar_SetPlayerChar(int playerIndex, int rosterId)
{
    if (playerIndex < 0 || playerIndex >= MULTI_ROSTER_SIZE) {
        return;
    }
    if (rosterId < 0 || rosterId >= sRosterCount || !(*ROSTER(rosterId)).used) {
        gPlayers[playerIndex].identityBits.character = CHARACTER_SONIC;
    } else {
        gPlayers[playerIndex].identityBits.character = (u16)rosterId;
    }
    gPlayers[playerIndex].identityBits.forceAnimRestart = 1;
    ModCharInternal_ClearPlayerInitDone(playerIndex);
    ModChar_RefreshPlayerInit(playerIndex);
}

void ModChar_ClearPlayerChars(void) { ModCharInternal_ResetPlayerInitDone(); }

int ModCharInternal_PlayerIndex(const PlayerActor *p)
{
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[MULTI_ROSTER_SIZE]) {
        return -1;
    }
    return (int)(p - &gPlayers[0]);
}

int ModChar_GetPlayerChar(const PlayerActor *p)
{
    if (p == NULL) {
        return -1;
    }
    int c = (int)p->identityBits.character;
    if (c < 0 || c >= sRosterCount || !(*ROSTER(c)).used) {
        return -1;
    }
    return c;
}

const ModCharDef *ModChar_GetForPlayer(const PlayerActor *p) { return ModChar_Get(ModChar_GetPlayerChar(p)); }
