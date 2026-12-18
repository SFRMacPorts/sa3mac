#ifndef GUARD_PLATFORM_SHARED_MOD_HUBS_H
#define GUARD_PLATFORM_SHARED_MOD_HUBS_H

/*
 * Hubs & Overworlds Registry (sa3.hubs — Step 5C).
 *
 * Hubs (Sonic Factory, Chao Playground, ZONE_LOOP_VAR 1-7 hubs, and mod overworlds/hubs)
 * are Lua content definitions in data/lua/hubs/<id>.lua (and mods' hubs/<id>.lua)
 * using the standard Rule 13 verbs: add, overwrite, replace, disable, get, list, info.
 *
 * Portals inside a hub are keyed by string portal id so multiple mods can add or
 * customize portals on an existing hub via sa3.hubs.overwrite(hub_id, { portals = { ... } })
 * without colliding or editing the hub's map.
 */

#include "global.h"
#include "lua.h"
#include "platform/shared/mod_content.h"

struct PlayerActor;

#define MOD_HUB_ID_LEN    64
#define MOD_HUB_NAME_LEN  64
#define MOD_HUB_ICON_LEN  64
#define MOD_HUB_ACT_LEN   32

typedef enum {
    MOD_HUB_MODE_PLAYABLE_STAGE = 0, /* 2D playable overworld / world hub */
    MOD_HUB_MODE_WORLD_MAP,          /* Lua world-map screen on sa3.ui */
    MOD_HUB_MODE_LINEAR,             /* linear act-to-act with optional menu */
} ModHubMode;

typedef enum {
    MOD_PORTAL_CUSTOM = 0,
    MOD_PORTAL_WARP,
    MOD_PORTAL_ZONE_WARP,
    MOD_PORTAL_ACT_RING,
    MOD_PORTAL_FACTORY_RING,
    MOD_PORTAL_FINAL_RING,
    MOD_PORTAL_BONUS_UFO,
    MOD_PORTAL_SPECIAL_SPRING,
} ModHubPortalKind;

/* One target entry in a multi-world cycling/selector portal (>7 worlds on a vanilla hub). */
typedef struct {
    char worldId[MOD_HUB_ID_LEN];
    char stageId[MOD_HUB_ID_LEN];
    s32 levelIndex; /* -1 if string-only */
    u8 warpId;
    char label[MOD_HUB_NAME_LEN];
    char icon[MOD_HUB_ICON_LEN];
} ModHubPortalTarget;

/* One portal in a hub (keyed by id inside hub.portals). */
typedef struct {
    char id[MOD_HUB_ID_LEN];
    u8 kind;        /* ModHubPortalKind */
    s16 slotIndex;  /* vanilla map-entity bit/slot index, or -1 */
    char worldId[MOD_HUB_ID_LEN];
    char stageId[MOD_HUB_ID_LEN];
    s32 levelIndex; /* -1 if string-only */
    u8 warpId;
    char action[MOD_HUB_ACT_LEN]; /* "warp", "character_select", "chao_map", "previous_hub", "overworld", "special_stage", "custom" */
    s32 x;
    s32 y;
    bool8 hasPosition;
    bool8 facingLeft;
    bool8 hidden;
    bool8 disabled;
    char icon[MOD_HUB_ICON_LEN];
    char label[MOD_HUB_NAME_LEN];
    /* Multi-world target list (when a single portal cycles/selects among multiple worlds). */
    ModHubPortalTarget *targets;
    u32 targetCount;
    u32 selectedTarget;
    /* Lua callback presence flags (actual functions live in the stored ContentKind def table). */
    bool8 hasIsUnlockedFn;
    bool8 hasOnEnterFn;
} ModHubPortalDef;

/* One hub definition in sa3.hubs. */
typedef struct {
    char id[MOD_HUB_ID_LEN];
    char name[MOD_HUB_NAME_LEN];
    char worldId[MOD_HUB_ID_LEN];
    char stageId[MOD_HUB_ID_LEN];
    s32 levelIndex; /* -1 if string-only */
    u8 mode;        /* ModHubMode */
    bool8 isOverworld;
    bool8 disabled;
    char returnStageId[MOD_HUB_ID_LEN];
    s32 returnLevelIndex; /* -1 if none */
    char music[MOD_HUB_ID_LEN];
    ModHubPortalDef *portals;
    u32 portalCount;
    bool8 hasOnPortalEnterFn;
} ModHubDef;

extern const ContentKind gContentHubs;

/* Installs `sa3.hubs` (7 Rule 13 verbs + runtime helpers) into the `sa3` table at stack top. */
void ModHubs_Install(lua_State *L);

/* Clears all registered hubs (called on ModLua_Shutdown / reload). */
void ModHubs_Reset(void);

/* Registry queries. */
int ModHubs_Count(void);
const ModHubDef *ModHubs_Get(int index);
const ModHubDef *ModHubs_Find(const char *id);
const ModHubDef *ModHubs_ForLevel(s32 levelIndex);
const ModHubDef *ModHubs_ForStage(const char *stageId);
const ModHubDef *ModHubs_ForWorld(const char *worldId);
bool32 ModHubs_IsHubLevel(s32 levelIndex);

/* Portal lookups. */
const ModHubPortalDef *ModHubs_FindPortal(const ModHubDef *hub, const char *portalId);
const ModHubPortalDef *ModHubs_FindPortalBySlot(const ModHubDef *hub, u8 kind, s16 slotIndex);

/* Runtime portal predicates & actions (invoke Lua callbacks on the hub/portal definition). */
bool32 ModHubs_IsPortalUnlocked(const ModHubDef *hub, const ModHubPortalDef *portal);
bool32 ModHubs_OnPortalEnter(const ModHubDef *hub, const ModHubPortalDef *portal, struct PlayerActor *p);
bool32 ModHubs_CyclePortal(const char *hubId, const char *portalId, s32 delta);

/* Opens character select from a hub (handles single-player and story co-op). */
void ModHubs_OpenCharacterSelect(const char *modeName);

#endif /* GUARD_PLATFORM_SHARED_MOD_HUBS_H */
