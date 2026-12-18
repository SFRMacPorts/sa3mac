#ifndef GUARD_PLATFORM_SHARED_MOD_WORLDS_H
#define GUARD_PLATFORM_SHARED_MOD_WORLDS_H

/*
 * Step 5A: World registry (`sa3.worlds`), variable-act topologies (1..N acts),
 * per-act medal times, seamless transitions (`seamless_next`), per-world/per-stage
 * `team_size` & `is_hub`, and Lua `boss_unlock` predicates.
 *
 * Replaces hard-coded `LEVEL_ID_OF(zone, act) = zone * 10 + act`, `zone < 7`,
 * `kGameMedalTimeThresholds`, and `currentLevel == 1 || currentLevel == 11` hub checks.
 * Strictly OS-agnostic C99 (Rule W7); zero fixed world/act count caps (Rule 14).
 */

#include <stddef.h>
#include "gba/types.h"
#include "platform/shared/mod_content.h"

struct lua_State;

#define MOD_WORLD_ID_LEN   64
#define MOD_WORLD_NAME_LEN 64

typedef enum {
    MOD_WORLD_STAGE_NONE = 0,
    MOD_WORLD_STAGE_ACT,
    MOD_WORLD_STAGE_BOSS,
    MOD_WORLD_STAGE_HUB,
    MOD_WORLD_STAGE_BONUS,
    MOD_WORLD_STAGE_SPECIAL,
} ModWorldStageKind;

typedef struct ModWorldActDef {
    char stageId[MOD_WORLD_ID_LEN];
    s32 levelId; /* legacy numeric level id, or -1 for string-only stages */
    char name[MOD_WORLD_NAME_LEN];
    char emblem[MOD_WORLD_ID_LEN];
    char music[MOD_WORLD_ID_LEN];
    char pinchMusic[MOD_WORLD_ID_LEN];
    char clearMusic[MOD_WORLD_ID_LEN];
    u16 medalGold;   /* frames (60 fps); 0 = unset */
    u16 medalSilver; /* frames (60 fps); 0 = unset */
    u16 medalBronze; /* optional 3rd tier (frames); 0 = unset */
    bool8 seamlessNext;
    char nextStageId[MOD_WORLD_ID_LEN];
    s32 nextLevelId; /* optional explicit numeric next level, or -1 */
    s8 teamSize;     /* -1 = inherit world, 1 = solo, 2 = duo */
    bool8 isHub;
} ModWorldActDef;

typedef struct ModWorldDef {
    char id[MOD_WORLD_ID_LEN];
    char name[MOD_WORLD_NAME_LEN];
    s32 zoneNumber; /* legacy engine zone index 0..8, or -1 for custom worlds */
    s32 order;
    s8 teamSize; /* -1 = inherit chapter/default, 1 = solo, 2 = duo */
    bool8 isHub;
    bool8 timeAttackEnabled;
    char timeAttackGroup[MOD_WORLD_ID_LEN];
    char hubStage[MOD_WORLD_ID_LEN];
    s32 hubLevelId; /* legacy numeric level id for hubStage, or -1 */
    char hubMusic[MOD_WORLD_ID_LEN];
    char hubIcon[MOD_WORLD_ID_LEN];
    char specialStage[MOD_WORLD_ID_LEN];
    s32 specialLevelId;
    char specialStageMusic[MOD_WORLD_ID_LEN];
    char unlockSound[MOD_WORLD_ID_LEN];
    char portalSound[MOD_WORLD_ID_LEN];
    char titleCardBanner[MOD_WORLD_ID_LEN];
    u16 collectiblesChao;
    u16 collectiblesSpecialRings;

    ModWorldActDef *acts;
    u32 actCount;
    ModWorldActDef *bossStages;
    u32 bossStageCount;
    ModWorldActDef *bonusStages;
    u32 bonusStageCount;

    int ownerMod;
    int bossUnlockRef;    /* LUA_NOREF if omitted (no condition) */
    int titleCardDrawRef; /* LUA_NOREF if omitted */
    bool8 used;
    bool8 disabled;
} ModWorldDef;

extern const ContentKind gContentWorlds;

/* Lifecycle & Lua installation (called by mod_lua.c). */
void ModWorlds_Install(struct lua_State *L);
void ModWorlds_Reset(void);
void ModWorlds_Shutdown(void);

/* World lookup & iteration. */
u32 ModWorld_Count(void);
int ModWorld_Find(const char *worldId);
int ModWorld_FindByZone(int zoneNumber);
const ModWorldDef *ModWorld_Get(int worldIndex);
bool32 ModWorld_IsDisabled(int worldIndex);

/* Stage-to-world resolution (by string stageId or legacy numeric levelId). */
const ModWorldDef *ModWorld_ForStageId(const char *stageId, ModWorldStageKind *outKind, u32 *outIndex);
const ModWorldDef *ModWorld_ForLevel(int levelId, ModWorldStageKind *outKind, u32 *outIndex);
const ModWorldActDef *ModWorld_FindStageEntry(int levelId, const char *stageId, const ModWorldDef **outWorld, ModWorldStageKind *outKind,
                                              u32 *outIndex);

/* Gameplay queries replacing hardcoded zone/act/medal/hub logic. */
bool32 ModWorld_GetMedalTimes(int levelId, const char *stageId, u16 *outGold, u16 *outSilver, u16 *outBronze);
bool32 ModWorld_IsHubStage(int levelId, const char *stageId);
int ModWorld_GetTeamSize(int levelId, const char *stageId, int fallbackTeamSize);
bool32 ModWorld_GetSeamlessNext(int levelId, const char *stageId, char *outNextStageId, size_t outSize, int *outNextLevelId);
const char *ModWorld_StageMusicCue(int levelId, const char *stageId);
bool32 ModWorld_EvalBossUnlock(int worldIndex);

#endif /* GUARD_PLATFORM_SHARED_MOD_WORLDS_H */
