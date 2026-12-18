#ifndef GUARD_PLATFORM_SHARED_MOD_ENDINGS_H
#define GUARD_PLATFORM_SHARED_MOD_ENDINGS_H

/*
 * Endings & Credits Registries (Phase 6B; sa3.endings, sa3.credits).
 *
 * Replaces the hard-coded emerald/character ending checks in stage_clear_results.c and the
 * fixed credits tables/character fallbacks in credits_sequence.c.
 *
 * Both registries expose all 7 Rule 13 verbs (`add`, `overwrite`, `replace`,
 * `disable`, `get`, `list`, `info`) plus runtime evaluation & triggering:
 *   - sa3.endings.evaluate([ctx]) -> winning ending id or nil
 *   - sa3.endings.trigger(id)     -> plays ending cutscene & chains into credits
 *   - sa3.credits.open(id)        -> opens the Lua credits screen for `id`
 *
 * Strictly OS-agnostic C99 (Rule W7).
 */

#include <stddef.h>

#include "gba/types.h"
#include "lua.h"
#include "platform/shared/mod_content.h"

#define MOD_ENDING_ID_LEN 64

typedef struct {
    char id[MOD_ENDING_ID_LEN];
    int ownerMod;
    int priority;
    char cutscene[MOD_ENDING_ID_LEN];
    char credits[MOD_ENDING_ID_LEN];
    char screen[MOD_ENDING_ID_LEN];
    int screenMode;
    char nextScreen[MOD_ENDING_ID_LEN];
    int conditionRef; /* LUA_NOREF if unconditional */
    bool8 used;
    bool8 disabled;
} ModEndingDef;

typedef struct {
    char id[MOD_ENDING_ID_LEN];
    int ownerMod;
    char music[MOD_ENDING_ID_LEN];
    char screen[MOD_ENDING_ID_LEN];
    char nextScreen[MOD_ENDING_ID_LEN];
    f32 scrollSpeed;
    bool8 showCharacters;
    bool8 used;
    bool8 disabled;
} ModCreditsDef;

extern const ContentKind gContentEndings;
extern const ContentKind gContentCredits;

/* Installs `sa3.endings` and `sa3.credits` into the `sa3` table on top of stack. */
void ModEndings_Install(lua_State *L);
void ModEndings_Reset(void);

/* Endings queries & evaluation. */
int ModEndings_Count(void);
const ModEndingDef *ModEndings_Get(int index);
const ModEndingDef *ModEndings_Find(const char *id);

/* Evaluates enabled endings in descending priority order; returns winning id or NULL. */
const char *ModEndings_Evaluate(const char *campaignId, const char *leaderId, const char *partnerId);
const char *ModEndings_EvaluateForEnding(const char *campaignId, const char *leaderId, const char *partnerId,
                                         const char *endingKind, int levelId);
/* Triggers a specific ending (screen / cutscene -> credits -> next_screen). */
bool32 ModEndings_Trigger(const char *id);
/* Evaluates and triggers the highest-priority matching ending. */
bool32 ModEndings_TriggerBest(const char *campaignId, const char *leaderId, const char *partnerId);
bool32 ModEndings_TriggerBestForEnding(const char *campaignId, const char *leaderId, const char *partnerId,
                                       const char *endingKind, int levelId);

/* Credits queries & launcher. */
int ModCredits_Count(void);
const ModCreditsDef *ModCredits_Get(int index);
const ModCreditsDef *ModCredits_Find(const char *id);
bool32 ModCredits_Open(const char *id);

#endif /* GUARD_PLATFORM_SHARED_MOD_ENDINGS_H */
