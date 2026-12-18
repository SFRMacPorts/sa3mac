#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/grow_list.h"
#include "mod_characters_internal.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_player_states.h"

/*
 * Character pair interactions registry, sound cue chain, pair abilities, team metadata,
 * tag actions, companion / partner AI / pair-move queries, and look / underwater colour lookup.
 */

typedef struct {
    ModCharInteraction e;
    char key[MOD_CHAR_ID_LEN * 2];
} InteractionEntry;

static GrowList sInteractionList; /* InteractionEntry */
static NameIndex sInteractionIndex;
#define INTERACTION(i)    (&GROW_LIST_AT(&sInteractionList, InteractionEntry, (i))->e)
#define sInteractionCount ((int)sInteractionList.count)
static bool8 sInteractionsResolved = FALSE;

static void FreeInteractionTables(ModCharInteraction *e)
{
    ModChar_FreeInteractionRole(&e->shared);
    ModChar_FreeInteractionRole(&e->leader);
    ModChar_FreeInteractionRole(&e->partner);
}

void ModCharInternal_InitInteractions(void)
{
    GrowList_Init(&sInteractionList, sizeof(InteractionEntry), GROW_LIST_CEILING, "interaction entries");
    NameIndex_Init(&sInteractionIndex);
}

void ModCharInternal_FreezeInteractions(void) { GrowList_Freeze(&sInteractionList); }

void ModCharInternal_UnfreezeInteractions(void) { sInteractionList.frozen = FALSE; }

void ModCharInternal_ResetInteractions(void)
{
    for (int i = 0; i < sInteractionCount; i++) {
        FreeInteractionTables(INTERACTION(i));
    }
    GrowList_Clear(&sInteractionList);
    NameIndex_Clear(&sInteractionIndex);
    sInteractionsResolved = FALSE;
}

void ModChar_InitInteractionRole(ModCharInteractionRole *r)
{
    if (r == NULL) {
        return;
    }
    memset(r, 0, sizeof(*r));
    ModSoundTable_Clear(&r->sounds);
    r->teamType = MOD_TEAM_TYPE_UNSET;
    r->teamBanner.anim = -1;
}

void ModChar_FreeInteractionRole(ModCharInteractionRole *r)
{
    if (r == NULL) {
        return;
    }
    ModSoundTable_Free(&r->sounds);
    free(r->animOverrides);
    r->animOverrides = NULL;
    r->animOverrideCount = 0;
    ModChar_FreeLangText(&r->teamNameByLang, &r->teamNameByLangCount);
    ModChar_FreeLangText(&r->teamDescByLang, &r->teamDescByLangCount);
    ModChar_FreeLangAnim(&r->teamBannerByLang, &r->teamBannerByLangCount);
}

bool32 ModChar_CopyInteractionRole(ModCharInteractionRole *dst, const ModCharInteractionRole *src)
{
    if (dst == NULL) {
        return FALSE;
    }
    ModChar_FreeInteractionRole(dst);
    if (src == NULL) {
        ModChar_InitInteractionRole(dst);
        return TRUE;
    }
    *dst = *src;
    dst->animOverrides = NULL;
    dst->animOverrideCount = 0;
    dst->teamNameByLang = NULL;
    dst->teamNameByLangCount = 0;
    dst->teamDescByLang = NULL;
    dst->teamDescByLangCount = 0;
    dst->teamBannerByLang = NULL;
    dst->teamBannerByLangCount = 0;
    ModSoundTable_Clear(&dst->sounds);
    if (!ModSoundTable_Copy(&dst->sounds, &src->sounds)) {
        return FALSE;
    }
    if (src->animOverrideCount > 0) {
        dst->animOverrides = (ModCharSlotOverride *)malloc(sizeof(ModCharSlotOverride) * src->animOverrideCount);
        if (dst->animOverrides == NULL) {
            ModChar_FreeInteractionRole(dst);
            return FALSE;
        }
        memcpy(dst->animOverrides, src->animOverrides, sizeof(ModCharSlotOverride) * src->animOverrideCount);
        dst->animOverrideCount = src->animOverrideCount;
    }
    if (!ModCharInternal_CopyLangTextList(&dst->teamNameByLang, &dst->teamNameByLangCount, src->teamNameByLang, src->teamNameByLangCount)
        || !ModCharInternal_CopyLangTextList(&dst->teamDescByLang, &dst->teamDescByLangCount, src->teamDescByLang, src->teamDescByLangCount)
        || !ModCharInternal_CopyLangAnimList(&dst->teamBannerByLang, &dst->teamBannerByLangCount, src->teamBannerByLang,
                                             src->teamBannerByLangCount)) {
        ModChar_FreeInteractionRole(dst);
        return FALSE;
    }
    return TRUE;
}

bool32 ModChar_RoleSetAnimOverride(ModCharInteractionRole *r, s32 slot, ModCharAnimRef ref)
{
    if (r == NULL || slot < 0) {
        return FALSE;
    }
    for (u32 i = 0; i < r->animOverrideCount; i++) {
        if (r->animOverrides[i].slot == slot) {
            r->animOverrides[i].ref = ref;
            return TRUE;
        }
    }
    if (r->animOverrideCount >= GROW_LIST_CEILING) {
        return FALSE;
    }
    ModCharSlotOverride *grown
        = (ModCharSlotOverride *)realloc(r->animOverrides, sizeof(ModCharSlotOverride) * (size_t)(r->animOverrideCount + 1));
    if (grown == NULL) {
        return FALSE;
    }
    r->animOverrides = grown;
    r->animOverrides[r->animOverrideCount].slot = slot;
    r->animOverrides[r->animOverrideCount].ref = ref;
    r->animOverrideCount++;
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Interactions: each character's `interactions`, from its own side    */
/* (rule 6, Section 3.2; Step 3C3 item 9 fills their sounds)           */
/* ------------------------------------------------------------------ */

static void ResolveInteraction(ModCharInteraction *e)
{
    int other;
    e->ownerId = ModChar_Find(e->owner);
    if (strcmp(e->other, MOD_CHAR_ANYONE) == 0) {
        e->otherId = MOD_CHAR_PAIR_ANY;
        return;
    }
    other = ModChar_Find(e->other);
    /* an entry for a character that is not loaded, or is disabled, is unused */
    e->otherId = (other >= 0 && !ModChar_IsDisabled(other)) ? other : MOD_CHAR_PAIR_UNRESOLVED;
}

void ModChar_ResolveInteractions(void)
{
    for (int i = 0; i < sInteractionCount; i++) {
        ModCharInteraction *e = INTERACTION(i);
        if (e->used) {
            ResolveInteraction(e);
            /* sized after loading: each table holds what it sets (LIMITS_PLAN.md Section 2 item 3) */
            ModSoundTable_Fit(&e->shared.sounds);
            ModSoundTable_Fit(&e->leader.sounds);
            ModSoundTable_Fit(&e->partner.sounds);
        }
    }
    sInteractionsResolved = TRUE;
}

static void InteractionKey(char *out, size_t size, const char *owner, const char *other)
{
    snprintf(out, size, "%s\n%s", owner, other);
}

static const char *InteractionKeyOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sInteractionList.count) ? GROW_LIST_AT(&sInteractionList, InteractionEntry, i)->key : "";
}

int ModChar_FindInteractionIndex(const char *owner, const char *other)
{
    char key[MOD_CHAR_ID_LEN * 2];
    int i;
    if (owner == NULL || other == NULL || strlen(owner) >= MOD_CHAR_ID_LEN || strlen(other) >= MOD_CHAR_ID_LEN) {
        return -1;
    }
    ModCharInternal_EnsureLists();
    InteractionKey(key, sizeof(key), owner, other);
    i = (int)NameIndex_Get(&sInteractionIndex, key, InteractionKeyOf, NULL);
    return (i >= 0 && INTERACTION(i)->used) ? i : -1;
}

const ModCharInteraction *ModChar_FindInteraction(const char *owner, const char *other)
{
    int i = ModChar_FindInteractionIndex(owner, other);
    return (i >= 0) ? INTERACTION(i) : NULL;
}

ModCharInteraction *ModChar_GetInteractionMutable(int index)
{
    if (index < 0 || index >= sInteractionCount || !INTERACTION(index)->used) {
        return NULL;
    }
    return INTERACTION(index);
}

void ModChar_ClearInteractions(const char *owner)
{
    int kept = 0;
    bool32 any = FALSE;
    ModCharInternal_EnsureLists();
    for (int i = 0; i < sInteractionCount && !any; i++) {
        any = INTERACTION(i)->used && strcmp(INTERACTION(i)->owner, owner) == 0;
    }
    if (!any) {
        return;
    }
    for (int i = 0; i < sInteractionCount; i++) {
        InteractionEntry *e = GROW_LIST_AT(&sInteractionList, InteractionEntry, i);
        if (e->e.used && strcmp(e->e.owner, owner) != 0) {
            if (kept != i) {
                *GROW_LIST_AT(&sInteractionList, InteractionEntry, kept) = *e;
            }
            kept++;
        } else {
            FreeInteractionTables(&e->e);
        }
    }
    while (sInteractionCount > kept) {
        GrowList_Pop(&sInteractionList);
    }
    /* the entries moved: the index is made again */
    NameIndex_Clear(&sInteractionIndex);
    for (int i = 0; i < sInteractionCount; i++) {
        NameIndex_Put(&sInteractionIndex, InteractionKeyOf(NULL, (u32)i), (u32)i, InteractionKeyOf, NULL);
    }
}

int ModChar_SetInteractionFull(const char *owner, const char *other, const ModCharInteractionRole *shared,
                               const ModCharInteractionRole *leader, const ModCharInteractionRole *partner, char *err,
                               size_t errSize)
{
    InteractionEntry *entry;
    ModCharInteraction *e;
    int index;
    if (owner == NULL || other == NULL || owner[0] == '\0' || other[0] == '\0' || strlen(owner) >= MOD_CHAR_ID_LEN
        || strlen(other) >= MOD_CHAR_ID_LEN) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "an entry is keyed by a character's id (1 to %d characters) or %s", MOD_CHAR_ID_LEN - 1,
                     MOD_CHAR_ANYONE);
        }
        return -1;
    }
    index = ModChar_FindInteractionIndex(owner, other);
    if (index < 0) {
        char why[160];
        if (GrowList_Add(&sInteractionList, why, sizeof(why)) == NULL) {
            if (err != NULL && errSize > 0) {
                snprintf(err, errSize, "%s", why);
            }
            return -1;
        }
        index = sInteractionCount - 1;
    }
    entry = GROW_LIST_AT(&sInteractionList, InteractionEntry, index);
    e = &entry->e;
    FreeInteractionTables(e);
    memset(entry, 0, sizeof(*entry));
    ModChar_InitInteractionRole(&e->shared);
    ModChar_InitInteractionRole(&e->leader);
    ModChar_InitInteractionRole(&e->partner);
    snprintf(e->owner, sizeof(e->owner), "%s", owner);
    snprintf(e->other, sizeof(e->other), "%s", other);
    InteractionKey(entry->key, sizeof(entry->key), owner, other);
    NameIndex_Put(&sInteractionIndex, entry->key, (u32)index, InteractionKeyOf, NULL);
    e->ownerId = -1;
    e->otherId = MOD_CHAR_PAIR_UNRESOLVED;
    if ((shared != NULL && !ModChar_CopyInteractionRole(&e->shared, shared))
        || (leader != NULL && !ModChar_CopyInteractionRole(&e->leader, leader))
        || (partner != NULL && !ModChar_CopyInteractionRole(&e->partner, partner))) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "out of memory");
        }
        FreeInteractionTables(e);
        return -1;
    }
    e->used = TRUE;
    if (sInteractionsResolved) {
        ResolveInteraction(e);
    }
    return index;
}

int ModChar_SetInteraction(const char *owner, const char *other, const ModSoundTable *sounds, const ModSoundTable *leaderSounds,
                           const ModSoundTable *partnerSounds, char *err, size_t errSize)
{
    ModCharInteractionRole sh, ld, pt;
    int idx;
    ModChar_InitInteractionRole(&sh);
    ModChar_InitInteractionRole(&ld);
    ModChar_InitInteractionRole(&pt);
    if ((sounds != NULL && !ModSoundTable_Copy(&sh.sounds, sounds))
        || (leaderSounds != NULL && !ModSoundTable_Copy(&ld.sounds, leaderSounds))
        || (partnerSounds != NULL && !ModSoundTable_Copy(&pt.sounds, partnerSounds))) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "out of memory");
        }
        ModChar_FreeInteractionRole(&sh);
        ModChar_FreeInteractionRole(&ld);
        ModChar_FreeInteractionRole(&pt);
        return -1;
    }
    idx = ModChar_SetInteractionFull(owner, other, &sh, &ld, &pt, err, errSize);
    ModChar_FreeInteractionRole(&sh);
    ModChar_FreeInteractionRole(&ld);
    ModChar_FreeInteractionRole(&pt);
    return idx;
}

int ModChar_InteractionCount(void) { return sInteractionCount; }

const ModCharInteraction *ModChar_GetInteraction(int index)
{
    if (index < 0 || index >= sInteractionCount || !INTERACTION(index)->used) {
        return NULL;
    }
    return INTERACTION(index);
}

/* Determines player p's character id, its partner's character id (-1 if none/self), and whether p is acting as partner. */
void ModCharInternal_PlayerPairContext(const PlayerActor *p, int *outSelfId, int *outOtherId, bool32 *outAsPartner)
{
    int selfId = ModChar_GetPlayerChar(p);
    int otherId = -1;
    bool32 asPartner = FALSE;
    if (selfId >= 0) {
        const PlayerActor *local = &gPlayers[gStageData.playerIndex];
        const PlayerActor *mate = &gPlayers[p->identityBits.partnerIndex];
        if (mate != p) {
            otherId = ModChar_GetPlayerChar(mate);
        }
        asPartner = (p != local && mate == local && &gPlayers[local->identityBits.partnerIndex] == p);
    }
    if (outSelfId != NULL) *outSelfId = selfId;
    if (outOtherId != NULL) *outOtherId = otherId;
    if (outAsPartner != NULL) *outAsPartner = asPartner;
}

/* Finds selfId's resolved interaction entries for otherId (exact) and for `anyone` (any).
 * Entries for unloaded or disabled characters are unused (otherId == MOD_CHAR_PAIR_UNRESOLVED). */
static void FindPairEntries(int selfId, int otherId, int *outExactIdx, int *outAnyIdx)
{
    const ModCharDef *self = ModChar_Get(selfId);
    const ModCharDef *other = (otherId >= 0) ? ModChar_Get(otherId) : NULL;
    int exactIdx = -1, anyIdx = -1;
    if (self != NULL) {
        if (other != NULL && !other->disabled) {
            int i = ModChar_FindInteractionIndex(self->id, other->id);
            if (i >= 0) {
                const ModCharInteraction *e = INTERACTION(i);
                if (sInteractionsResolved ? (e->ownerId == selfId && e->otherId == otherId) : TRUE) {
                    exactIdx = i;
                }
            }
        }
        {
            int i = ModChar_FindInteractionIndex(self->id, MOD_CHAR_ANYONE);
            if (i >= 0) {
                const ModCharInteraction *e = INTERACTION(i);
                if (sInteractionsResolved ? (e->ownerId == selfId && e->otherId == MOD_CHAR_PAIR_ANY) : TRUE) {
                    anyIdx = i;
                }
            }
        }
    }
    if (outExactIdx != NULL) *outExactIdx = exactIdx;
    if (outAnyIdx != NULL) *outAnyIdx = anyIdx;
}

/* Collects up to 4 roles in unified precedence order:
 *   0: exact.<role>, 1: exact.shared, 2: anyone.<role>, 3: anyone.shared
 * Also returns interaction index and role code (0=shared, 1=leader, 2=partner) for hook dispatch. */
int ModCharInternal_CollectPairRoles(int selfId, int otherId, bool32 asPartner, const ModCharInteractionRole *outRoles[4], int outIdx[4],
                                     int outRoleCode[4])
{
    int exactIdx, anyIdx, n = 0;
    FindPairEntries(selfId, otherId, &exactIdx, &anyIdx);
    if (exactIdx >= 0) {
        const ModCharInteraction *e = INTERACTION(exactIdx);
        outRoles[n] = asPartner ? &e->partner : &e->leader;
        if (outIdx != NULL) outIdx[n] = exactIdx;
        if (outRoleCode != NULL) outRoleCode[n] = asPartner ? 2 : 1;
        n++;
        outRoles[n] = &e->shared;
        if (outIdx != NULL) outIdx[n] = exactIdx;
        if (outRoleCode != NULL) outRoleCode[n] = 0;
        n++;
    }
    if (anyIdx >= 0) {
        const ModCharInteraction *e = INTERACTION(anyIdx);
        outRoles[n] = asPartner ? &e->partner : &e->leader;
        if (outIdx != NULL) outIdx[n] = anyIdx;
        if (outRoleCode != NULL) outRoleCode[n] = asPartner ? 2 : 1;
        n++;
        outRoles[n] = &e->shared;
        if (outIdx != NULL) outIdx[n] = anyIdx;
        if (outRoleCode != NULL) outRoleCode[n] = 0;
        n++;
    }
    return n;
}

/* One entry's answer: its role's sounds, then its own (either role). */
static s32 EntrySound(const ModCharInteraction *e, bool32 asPartner, int event, u16 animCue)
{
    s32 v = ModSoundTable_Get(asPartner ? &e->partner.sounds : &e->leader.sounds, event, animCue);
    return (v != MOD_SOUND_ABSENT) ? v : ModSoundTable_Get(&e->shared.sounds, event, animCue);
}

/* The pair level from selfId's side, its partner being otherId: its entry for otherId, then its
 * `anyone` (Section 3.2 B). */
static s32 PairSound(int selfId, int otherId, bool32 asPartner, int event, u16 animCue)
{
    const ModCharDef *self = ModChar_Get(selfId), *other = ModChar_Get(otherId);
    const ModCharInteraction *e;
    if (self == NULL || other == NULL) {
        return MOD_SOUND_ABSENT;
    }
    /* by (owner, other) through the index: an entry for a character that is disabled is unused */
    e = ModChar_FindInteraction(self->id, other->id);
    if (e != NULL && e->ownerId == selfId && e->otherId == otherId) {
        s32 v = EntrySound(e, asPartner, event, animCue);
        if (v != MOD_SOUND_ABSENT) {
            return v;
        }
    }
    e = ModChar_FindInteraction(self->id, MOD_CHAR_ANYONE);
    return (e != NULL && e->ownerId == selfId && e->otherId == MOD_CHAR_PAIR_ANY) ? EntrySound(e, asPartner, event, animCue)
                                                                                    : MOD_SOUND_ABSENT;
}

static u16 ResolveChain(const ModSoundTable *stateTable, int selfId, int otherId, bool32 asPartner, int event, u16 gameCue)
{
    if (event < 0 || event >= ModAudio_PlayerEventCount()) {
        return gameCue;
    }
    u16 animCue = 0;
    if (event == MOD_SND_ANIM_STEP) {
        if (gameCue > 0 && gameCue < MOD_AUDIO_CUE_BASE) {
            int resolved = ModAudio_FindCueByRomIndex(gameCue);
            animCue = (resolved != MOD_AUDIO_NO_CUE) ? (u16)resolved : gameCue;
        } else {
            animCue = gameCue;
        }
    }
    s32 v = ModSoundTable_Get(stateTable, event, animCue);
    if (v == MOD_SOUND_ABSENT) {
        v = PairSound(selfId, otherId, asPartner, event, animCue);
    }
    if (v == MOD_SOUND_ABSENT) {
        const ModCharDef *c = ModChar_Get(selfId);
        v = (c != NULL) ? ModSoundTable_Get(&c->sounds, event, animCue) : MOD_SOUND_ABSENT;
    }
    if (v == MOD_SOUND_ABSENT) {
        return gameCue;
    }
    return (u16)v;
}

u16 ModChar_SoundCueForPair(int leaderId, int partnerId, bool32 asPartner, int event, u16 gameCue)
{
    return ResolveChain(NULL, asPartner ? partnerId : leaderId, asPartner ? leaderId : partnerId, asPartner, event, gameCue);
}

u16 ModChar_SoundCue(const PlayerActor *p, int event, u16 gameCue)
{
    int self = ModChar_GetPlayerChar(p);
    if (self < 0) {
        return gameCue;
    }
    const PlayerActor *local = &gPlayers[gStageData.playerIndex];
    const PlayerActor *mate = &gPlayers[p->identityBits.partnerIndex];
    int otherId = (mate != p) ? ModChar_GetPlayerChar(mate) : -1;
    /* the local player's partner follows it; every other player leads its own pair */
    bool32 asPartner = (p != local && mate == local && &gPlayers[local->identityBits.partnerIndex] == p);
    return ResolveChain(ModPlayerState_ActiveSounds(p), self, otherId, asPartner, event, gameCue);
}

u16 ModChar_AnimStepCue(const void *sprite, u16 cue)
{
    if (sprite == NULL) {
        return cue;
    }
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        const PlayerActor *p = &gPlayers[i];
        if (p->bodyDraw != NULL && sprite == (const void *)&p->bodyDraw->s) {
            return ModChar_SoundCue(p, MOD_SND_ANIM_STEP, cue);
        }
        if (p->limbsDraw != NULL) {
            for (u16 l = 0; l < p->limbCount; l++) {
                if (sprite == (const void *)&p->limbsDraw[l].s) {
                    return ModChar_SoundCue(p, MOD_SND_ANIM_STEP, cue);
                }
            }
        }
    }
    return cue;
}

u32 ModChar_GetPairAbilityFlagsForRole(int selfId, int partnerId, bool32 asPartner)
{
    const ModCharInteractionRole *roles[4];
    int n;
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        return 0x42u;
    }
    n = ModCharInternal_CollectPairRoles(selfId, partnerId, asPartner, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasAbilityBits) {
            return roles[i]->abilityBits;
        }
    }
    return 0u;
}

u32 ModChar_GetPairAbilityFlags(int selfId, int partnerId)
{
    return ModChar_GetPairAbilityFlagsForRole(selfId, partnerId, FALSE);
}

u8 ModChar_TeamTypeVariant(int leaderId, int partnerId)
{
    const ModCharInteractionRole *roles[4];
    int n = ModCharInternal_CollectPairRoles(leaderId, partnerId, FALSE, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->teamType != MOD_TEAM_TYPE_UNSET) {
            return roles[i]->teamType;
        }
    }
    return MOD_TEAM_TYPE_SPEED;
}

const char *ModChar_LocalizedName(int rosterId, const char *lang)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL) {
        return NULL;
    }
    if (c->nameByLangCount > 0) {
        return ModCharInternal_ResolveLangText(c->nameByLang, c->nameByLangCount, lang, c->name);
    }
    return c->name[0] ? c->name : NULL;
}

const char *ModChar_TeamNameForLang(int leaderId, int partnerId, const char *lang)
{
    const ModCharInteractionRole *roles[4];
    int n = ModCharInternal_CollectPairRoles(leaderId, partnerId, FALSE, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasTeamName) {
            if (roles[i]->teamNameByLangCount > 0) {
                return ModCharInternal_ResolveLangText(roles[i]->teamNameByLang, roles[i]->teamNameByLangCount, lang, roles[i]->teamName);
            }
            return roles[i]->teamName[0] ? roles[i]->teamName : NULL;
        }
    }
    return NULL;
}

const char *ModChar_TeamDescriptionForLang(int leaderId, int partnerId, const char *lang)
{
    const ModCharInteractionRole *roles[4];
    int n = ModCharInternal_CollectPairRoles(leaderId, partnerId, FALSE, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasTeamDescription) {
            if (roles[i]->teamDescByLangCount > 0) {
                return ModCharInternal_ResolveLangText(roles[i]->teamDescByLang, roles[i]->teamDescByLangCount, lang,
                                                       roles[i]->teamDescription);
            }
            return roles[i]->teamDescription[0] ? roles[i]->teamDescription : NULL;
        }
    }
    return NULL;
}

bool32 ModChar_TeamBannerForLang(int leaderId, int partnerId, const char *lang, s16 *anim, u16 *variant)
{
    const ModCharInteractionRole *roles[4];
    int n = ModCharInternal_CollectPairRoles(leaderId, partnerId, FALSE, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasTeamBanner) {
            return ModCharInternal_ResolveLangAnim(roles[i]->teamBannerByLang, roles[i]->teamBannerByLangCount, lang, &roles[i]->teamBanner,
                                                   anim, variant);
        }
    }
    return FALSE;
}

const char *ModChar_TeamName(int leaderId, int partnerId) { return ModChar_TeamNameForLang(leaderId, partnerId, NULL); }

const char *ModChar_TeamDescription(int leaderId, int partnerId) { return ModChar_TeamDescriptionForLang(leaderId, partnerId, NULL); }

/* Resolves partner's tag_action entry for (leaderId, partnerId, inAir). */
static const ModCharInteractionRole *ResolveTagActionRole(int leaderId, int partnerId, bool32 inAir, int *outIdx, int *outRoleCode,
                                                          bool32 *outFromMoves)
{
    const ModCharInteractionRole *roles[4];
    int idxs[4], codes[4];
    int n = ModCharInternal_CollectPairRoles(partnerId, leaderId, TRUE, roles, idxs, codes);
    ModCharPairMoveCtx moveCtx = inAir ? MOD_PAIR_MOVE_TAG_AIR : MOD_PAIR_MOVE_TAG_GROUND;
    for (int i = 0; i < n; i++) {
        bool8 hasTag = inAir ? roles[i]->hasTagAir : roles[i]->hasTagGround;
        if (hasTag) {
            if (outIdx != NULL) *outIdx = idxs[i];
            if (outRoleCode != NULL) *outRoleCode = codes[i];
            if (outFromMoves != NULL) *outFromMoves = FALSE;
            return roles[i];
        }
        if (roles[i]->hasMove[moveCtx]) {
            if (outIdx != NULL) *outIdx = idxs[i];
            if (outRoleCode != NULL) *outRoleCode = codes[i];
            if (outFromMoves != NULL) *outFromMoves = TRUE;
            return roles[i];
        }
    }
    return NULL;
}

const char *ModChar_GetPairTagAction(int leaderId, int partnerId, bool32 inAir)
{
    bool32 fromMoves = FALSE;
    const ModCharInteractionRole *r = ResolveTagActionRole(leaderId, partnerId, inAir, NULL, NULL, &fromMoves);
    if (r == NULL) {
        return NULL;
    }
    if (fromMoves) {
        const char *mv = r->moves[inAir ? MOD_PAIR_MOVE_TAG_AIR : MOD_PAIR_MOVE_TAG_GROUND];
        return mv[0] ? mv : NULL;
    }
    if (inAir ? r->tagAirIsFn : r->tagGroundIsFn) {
        return NULL;
    }
    {
        const char *mv = inAir ? r->tagAirMove : r->tagGroundMove;
        return mv[0] ? mv : NULL;
    }
}

bool32 ModChar_PairTagActionIsFn(int leaderId, int partnerId, bool32 inAir)
{
    bool32 fromMoves = FALSE;
    const ModCharInteractionRole *r = ResolveTagActionRole(leaderId, partnerId, inAir, NULL, NULL, &fromMoves);
    if (r == NULL || fromMoves) {
        return FALSE;
    }
    return inAir ? r->tagAirIsFn : r->tagGroundIsFn;
}

bool32 ModChar_InvokePairTagActionFn(PlayerActor *leader, PlayerActor *partner, bool32 inAir)
{
    int idx = -1, roleCode = 0;
    bool32 fromMoves = FALSE;
    int leaderId = ModChar_GetPlayerChar(leader);
    int partnerId = ModChar_GetPlayerChar(partner);
    const ModCharInteractionRole *r = ResolveTagActionRole(leaderId, partnerId, inAir, &idx, &roleCode, &fromMoves);
    if (r == NULL || fromMoves || !ModCharInternal_HasPairDispatch() || idx < 0) {
        return FALSE;
    }
    if (!(inAir ? r->tagAirIsFn : r->tagGroundIsFn)) {
        return FALSE;
    }
    return ModCharInternal_InvokePairDispatch(idx, roleCode, inAir ? MOD_PAIR_HOOK_TAG_AIR : MOD_PAIR_HOOK_TAG_GROUND, leader, partner);
}

const char *ModChar_GetPartnerAI(int leaderId, int partnerId)
{
    const ModCharInteractionRole *roles[4];
    int n = ModCharInternal_CollectPairRoles(partnerId, leaderId, TRUE, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasPartnerAi) {
            return roles[i]->partnerAi[0] ? roles[i]->partnerAi : NULL;
        }
    }
    return NULL;
}

const char *ModChar_GetCompanion(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->companion[0] != '\0') ? c->companion : NULL;
}

const char *ModChar_GetPlayerCompanion(const PlayerActor *p)
{
    return ModChar_GetCompanion(ModChar_GetPlayerChar(p));
}

bool32 ModChar_HasAttackCompanionById(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) && c->abilities.hasAttackCompanion;
}

bool32 ModChar_HasAttackCompanion(const PlayerActor *p)
{
    return ModChar_HasAttackCompanionById(ModChar_GetPlayerChar(p));
}

const char *ModChar_ResolvePairMove(const PlayerActor *p, ModCharPairMoveCtx ctx, bool32 *outSpecified)
{
    const ModCharInteractionRole *roles[4];
    int selfId, otherId, n;
    bool32 asPartner;
    if (outSpecified != NULL) {
        *outSpecified = FALSE;
    }
    if (p == NULL || ctx < 0 || ctx >= MOD_PAIR_MOVE_COUNT) {
        return NULL;
    }
    ModCharInternal_PlayerPairContext(p, &selfId, &otherId, &asPartner);
    n = ModCharInternal_CollectPairRoles(selfId, otherId, asPartner, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hasMove[ctx]) {
            if (outSpecified != NULL) {
                *outSpecified = TRUE;
            }
            return roles[i]->moves[ctx][0] ? roles[i]->moves[ctx] : NULL;
        }
    }
    return NULL;
}

const char *ModChar_SelectRailAction(const PlayerActor *p)
{
    bool32 spec = FALSE;
    return ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_RAIL_ACTION, &spec);
}

bool32 ModChar_ResolvePairSlot(int selfId, int otherId, bool32 asPartner, int slot, s16 *anim, u16 *variant)
{
    const ModCharInteractionRole *roles[4];
    int n;
    if (slot < 0) {
        return FALSE;
    }
    n = ModCharInternal_CollectPairRoles(selfId, otherId, asPartner, roles, NULL, NULL);
    for (int i = 0; i < n; i++) {
        for (u32 k = 0; k < roles[i]->animOverrideCount; k++) {
            if (roles[i]->animOverrides[k].slot == slot) {
                const ModCharAnimRef *ref = &roles[i]->animOverrides[k].ref;
                if (ref->set && ref->anim >= 0) {
                    if (anim != NULL) *anim = ref->anim;
                    if (variant != NULL) *variant = ref->variant;
                    return TRUE;
                }
                return FALSE;
            }
        }
    }
    return FALSE;
}

u16 ModChar_UnderwaterColors(int rosterId, int waterZone)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL || waterZone < 0 || waterZone >= MOD_CHAR_WATER_ZONES) {
        return COLORS_NONE;
    }
    return c->colors.underwater[waterZone];
}

u16 ModChar_Look(int rosterId, int kind)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && kind >= 0 && kind < MOD_CHAR_LOOK_COUNT) ? c->colors.looks[kind] : LOOK_NONE;
}
