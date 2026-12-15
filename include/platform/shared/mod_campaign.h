#ifndef GUARD_PLATFORM_SHARED_MOD_CAMPAIGN_H
#define GUARD_PLATFORM_SHARED_MOD_CAMPAIGN_H

/*
 * Campaign Registry & Transition Router (Step 6C; sa3.campaigns).
 *
 * A campaign is an ordered or branching graph of chapters. Each chapter sets its own
 * team_size (1 solo / 2 duo), boss_style ("arena" / "autorun"), hub_mode ("linear" /
 * "world_map" / "playable_stage"), overworld_hub, worlds, initial_roster,
 * collectible_namespace, and HUD/title-card styles.
 *
 * Every act clear, boss defeat, hub exit, or game over routes through
 * campaign:on_stage_complete(ctx), returning a ModCampaignTransition.
 */

#include <stddef.h>

#include "gba/types.h"
#include "lua.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_hubs.h"

#define MOD_CAMPAIGN_ID_LEN   64
#define MOD_CAMPAIGN_NAME_LEN 64
#define MOD_CAMPAIGN_DESC_LEN 256

typedef enum {
    MOD_BOSS_STYLE_ARENA = 0,
    MOD_BOSS_STYLE_AUTORUN,
} ModBossStyle;

typedef enum {
    MOD_TRANSITION_NONE = 0,
    MOD_TRANSITION_NEXT_STAGE,
    MOD_TRANSITION_CUTSCENE,
    MOD_TRANSITION_RETURN_TO_HUB,
    MOD_TRANSITION_OPEN_WORLD_MAP,
    MOD_TRANSITION_ADVANCE_CHAPTER,
    MOD_TRANSITION_EVALUATE_ENDING,
} ModTransitionKind;

typedef struct {
    char id[MOD_CAMPAIGN_ID_LEN];
    char name[MOD_CAMPAIGN_NAME_LEN];
    u8 teamSize;  /* 1 = solo, 2 = duo */
    u8 bossStyle; /* ModBossStyle */
    u8 hubMode;   /* ModHubMode */
    char overworldHub[MOD_CAMPAIGN_ID_LEN];
    char collectibleNamespace[MOD_CAMPAIGN_ID_LEN];
    char hudStyle[MOD_CAMPAIGN_ID_LEN];
    char titleCardStyle[MOD_CAMPAIGN_ID_LEN];
    char nextChapter[MOD_CAMPAIGN_ID_LEN];
    char **worlds;
    u32 worldCount;
    char **initialRoster;
    u32 initialRosterCount;
} ModCampaignChapter;

typedef struct {
    char id[MOD_CAMPAIGN_ID_LEN];
    char name[MOD_CAMPAIGN_NAME_LEN];
    char color[32];
    char world[MOD_CAMPAIGN_ID_LEN];
    char sprite[MOD_CAMPAIGN_ID_LEN];
    int index;
    int hudVariant;
} ModCampaignCollectibleItem;

typedef struct {
    char ns[MOD_CAMPAIGN_ID_LEN];
    char keyPrefix[32];
    char **aliases;
    u32 aliasCount;
    ModCampaignCollectibleItem *items;
    u32 itemCount;
    u32 total;
} ModCampaignCollectibleSet;

typedef struct {
    char id[MOD_CAMPAIGN_ID_LEN];
    char name[MOD_CAMPAIGN_NAME_LEN];
    char description[MOD_CAMPAIGN_DESC_LEN];
    int ownerMod;
    bool8 used;
    bool8 disabled;
    ModCampaignChapter *chapters;
    u32 chapterCount;
    ModCampaignCollectibleSet *collectibleSets;
    u32 collectibleSetCount;
    int onStageCompleteRef;            /* LUA_NOREF if unset */
    int hasAllCollectiblesRef;         /* LUA_NOREF if unset */
    int extraBossUnlockedRef;          /* LUA_NOREF if unset */
    int specialStageSelectUnlockedRef; /* LUA_NOREF if unset */
    int trueEndingUnlockedRef;         /* LUA_NOREF if unset */
    int defTableRef;                   /* LUA_NOREF if unset */
} ModCampaignDef;

typedef struct {
    const char *chapterId;
    const char *worldId;
    const char *stageId;
    int actIndex;
    bool32 isBoss;
    u32 timeFrames;
    int rings;
    const char *leaderId;
    const char *partnerId;
    const char *outcome; /* "clear", "boss_defeat", "hub_exit", "game_over" */
} ModStageCompleteCtx;

typedef struct {
    ModTransitionKind kind;
    char targetId[MOD_CAMPAIGN_ID_LEN];
    char thenGoto[MOD_CAMPAIGN_ID_LEN];
    char worldId[MOD_CAMPAIGN_ID_LEN];
    bool8 seamless;
    int spawnIndex;
} ModCampaignTransition;

/* Content registry descriptor (for mod_content / mod_lua folder auto-load). */
extern const ContentKind gContentCampaigns;

/* Lifecycle & Lua installation (stack top: `sa3` table). */
void ModCampaign_Install(lua_State *L);
void ModCampaign_Reset(void);

/* Registry queries. */
int ModCampaign_Count(void);
const ModCampaignDef *ModCampaign_Get(int index);
const ModCampaignDef *ModCampaign_Find(const char *id);

/* Active campaign & chapter state. */
bool32 ModCampaign_SetActive(const char *id);
const ModCampaignDef *ModCampaign_GetActive(void);
const char *ModCampaign_GetActiveId(void);

bool32 ModCampaign_SetActiveChapter(const char *chapterId);
const ModCampaignChapter *ModCampaign_GetActiveChapter(void);
const ModCampaignChapter *ModCampaign_FindChapter(const ModCampaignDef *camp, const char *chapterId);
bool32 ModCampaign_AdvanceChapter(const char *explicitNextId);

/* Active chapter properties (safe defaults when no campaign is active). */
u8 ModCampaign_ActiveTeamSize(void);
u8 ModCampaign_ActiveBossStyle(void);
u8 ModCampaign_ActiveHubMode(void);

/*
 * Computes the starting team for the active chapter by filtering its `initial_roster`
 * against enabled/playable characters in the roster, falling back to ModChar_StartingTeam().
 */
bool32 ModCampaign_StartingTeam(int *leaderOut, int *partnerOut);

/*
 * Invokes active campaign's `on_stage_complete(ctx)` router and parses the returned
 * transition descriptor into `out`. Returns TRUE when a transition was returned.
 */
bool32 ModCampaign_OnStageComplete(const ModStageCompleteCtx *ctx, ModCampaignTransition *out);

/*
 * Campaign-defined collectibles & unlock predicates (replaces hardcoded C Chaos Emerald checks).
 * Passing `ns == NULL` targets the active chapter's `collectible_namespace` (or the active
 * campaign's first declared collectible set).
 */
const ModCampaignCollectibleSet *ModCampaign_FindCollectibleSet(const ModCampaignDef *camp, const char *ns);
const ModCampaignCollectibleSet *ModCampaign_GetActiveCollectibleSet(const char *ns);
const char *ModCampaign_ActiveCollectibleNamespace(void);
int ModCampaign_CollectibleTotal(const char *ns);
bool32 ModCampaign_HasCollectible(const char *ns, int index);
bool32 ModCampaign_HasCollectibleByKey(const char *ns, const char *key);
bool32 ModCampaign_CollectCollectible(const char *ns, int index);
bool32 ModCampaign_CollectCollectibleByKey(const char *ns, const char *key);
int ModCampaign_CountCollectibles(const char *ns);
u32 ModCampaign_CollectibleMask(const char *ns);
bool32 ModCampaign_HasAllCollectibles(const char *ns);
bool32 ModCampaign_HasWorldCollectible(int zoneIndex);
bool32 ModCampaign_HasWorldCollectibleById(const char *worldId);
bool32 ModCampaign_CheckExtraBossUnlock(const char *leaderId);
bool32 ModCampaign_CheckSpecialStageSelectUnlock(void);
bool32 ModCampaign_CheckTrueEndingUnlock(void);
void ModCampaign_PushCollectibleItemsLua(lua_State *L, const char *ns, bool32 includeCollected);

#endif /* GUARD_PLATFORM_SHARED_MOD_CAMPAIGN_H */
