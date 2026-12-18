#ifndef GUARD_PLATFORM_SHARED_MOD_CHARACTERS_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_CHARACTERS_INTERNAL_H

#include "platform/shared/mod_characters.h"

/*
 * Internal helpers shared across the split mod_characters*.c modules.
 * Public callers should include only "platform/shared/mod_characters.h".
 */

/* mod_characters.c */
void ModCharInternal_EnsureLists(void);
bool32 ModCharInternal_CopyLangTextList(ModCharLangText **dst, u32 *dstCount, const ModCharLangText *src, u32 srcCount);
bool32 ModCharInternal_CopyLangAnimList(ModCharLangAnim **dst, u32 *dstCount, const ModCharLangAnim *src, u32 srcCount);
const char *ModCharInternal_ResolveLangText(const ModCharLangText *list, u32 count, const char *lang, const char *fallbackText);
bool32 ModCharInternal_ResolveLangAnim(const ModCharLangAnim *list, u32 count, const char *lang,
                                       const ModCharAnimRef *fallbackAnim, s16 *anim, u16 *variant);
int ModCharInternal_PlayerIndex(const PlayerActor *p);

/* mod_characters_interactions.c */
void ModCharInternal_InitInteractions(void);
void ModCharInternal_FreezeInteractions(void);
void ModCharInternal_UnfreezeInteractions(void);
void ModCharInternal_ResetInteractions(void);
void ModCharInternal_PlayerPairContext(const PlayerActor *p, int *outSelfId, int *outOtherId, bool32 *outAsPartner);
int ModCharInternal_CollectPairRoles(int selfId, int otherId, bool32 asPartner, const ModCharInteractionRole *outRoles[4],
                                     int outIdx[4], int outRoleCode[4]);

/* mod_characters_slots.c */
void ModCharInternal_InitSlots(void);
void ModCharInternal_FreezeSlots(void);
void ModCharInternal_UnfreezeSlots(void);
void ModCharInternal_ResetSlots(void);

/* mod_characters_runtime.c */
void ModCharInternal_ResetPlayOverlay(void);
void ModCharInternal_ResetPlayerInitDone(void);
void ModCharInternal_ClearPlayerInitDone(int playerIndex);
bool32 ModCharInternal_HasPairDispatch(void);
bool32 ModCharInternal_InvokePairDispatch(int idx, int roleCode, int hookKind, PlayerActor *self, PlayerActor *other);

#endif /* GUARD_PLATFORM_SHARED_MOD_CHARACTERS_INTERNAL_H */
