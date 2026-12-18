/*
 * Hubs & Overworlds Registry (sa3.hubs — Step 5C).
 * Strictly OS-agnostic C99 (Rule W7).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "task.h"
#include "stage_entry.h"
#include "constants/zones.h"
#include "game/game_over.h"
#include "game/save.h"
#include "game/sa3/character_select.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_hubs.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_special_stage.h"
#include "platform/shared/mod_worlds.h"

#include "lua.h"
#include "lauxlib.h"

static GrowList sHubs; /* of ModHubDef */
static NameIndex sHubNames;
static bool8 sHubsInit = FALSE;
static lua_State *sHubsL = NULL;

static const char *HubNameOf(void *ud, u32 index)
{
    (void)ud;
    if (index >= sHubs.count) {
        return "";
    }
    return GROW_LIST_AT(&sHubs, ModHubDef, index)->id;
}

static void EnsureInit(void)
{
    if (!sHubsInit) {
        GrowList_Init(&sHubs, sizeof(ModHubDef), GROW_LIST_CEILING, "hubs");
        NameIndex_Init(&sHubNames);
        sHubsInit = TRUE;
    }
}

static void FreePortal(ModHubPortalDef *p)
{
    if (p == NULL) {
        return;
    }
    free(p->targets);
    p->targets = NULL;
    p->targetCount = 0;
}

static void FreeHub(ModHubDef *h)
{
    u32 i;
    if (h == NULL) {
        return;
    }
    if (h->portals != NULL) {
        for (i = 0; i < h->portalCount; i++) {
            FreePortal(&h->portals[i]);
        }
        free(h->portals);
    }
    h->portals = NULL;
    h->portalCount = 0;
}

static void CopyStrField(lua_State *L, int tblIdx, const char *key, char *dst, size_t dstSize)
{
    lua_getfield(L, tblIdx, key);
    if (lua_isstring(L, -1)) {
        const char *s = lua_tostring(L, -1);
        snprintf(dst, dstSize, "%s", s != NULL ? s : "");
    }
    lua_pop(L, 1);
}

static s32 ReadIntField(lua_State *L, int tblIdx, const char *key, s32 defVal)
{
    s32 out = defVal;
    lua_getfield(L, tblIdx, key);
    if (lua_isinteger(L, -1)) {
        out = (s32)lua_tointeger(L, -1);
    } else if (lua_isnumber(L, -1)) {
        out = (s32)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);
    return out;
}

static bool8 ReadBoolField(lua_State *L, int tblIdx, const char *key, bool8 defVal)
{
    bool8 out = defVal;
    lua_getfield(L, tblIdx, key);
    if (lua_isboolean(L, -1)) {
        out = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    return out;
}

static u8 ParseHubMode(const char *s)
{
    if (s == NULL || s[0] == '\0' || strcmp(s, "playable_stage") == 0) {
        return MOD_HUB_MODE_PLAYABLE_STAGE;
    }
    if (strcmp(s, "world_map") == 0) {
        return MOD_HUB_MODE_WORLD_MAP;
    }
    if (strcmp(s, "linear") == 0) {
        return MOD_HUB_MODE_LINEAR;
    }
    return MOD_HUB_MODE_PLAYABLE_STAGE;
}

static u8 ParsePortalKind(const char *s)
{
    if (s == NULL || s[0] == '\0' || strcmp(s, "custom") == 0) {
        return MOD_PORTAL_CUSTOM;
    }
    if (strcmp(s, "warp") == 0) {
        return MOD_PORTAL_WARP;
    }
    if (strcmp(s, "zone_warp") == 0) {
        return MOD_PORTAL_ZONE_WARP;
    }
    if (strcmp(s, "act_ring") == 0) {
        return MOD_PORTAL_ACT_RING;
    }
    if (strcmp(s, "factory_ring") == 0) {
        return MOD_PORTAL_FACTORY_RING;
    }
    if (strcmp(s, "final_zone_ring") == 0 || strcmp(s, "final_ring") == 0) {
        return MOD_PORTAL_FINAL_RING;
    }
    if (strcmp(s, "bonus_ufo") == 0) {
        return MOD_PORTAL_BONUS_UFO;
    }
    if (strcmp(s, "special_spring") == 0) {
        return MOD_PORTAL_SPECIAL_SPRING;
    }
    return MOD_PORTAL_CUSTOM;
}

static bool32 ParsePortalTargets(lua_State *L, int portalIdx, ModHubPortalDef *p, char *err, size_t errSize)
{
    lua_Integer n, i;
    lua_getfield(L, portalIdx, "targets");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "portals.%s.targets: expected list of target tables", p->id);
        return FALSE;
    }
    n = (lua_Integer)lua_rawlen(L, -1);
    if (n > 0) {
        p->targets = (ModHubPortalTarget *)calloc((size_t)n, sizeof(ModHubPortalTarget));
        if (p->targets == NULL) {
            lua_pop(L, 1);
            snprintf(err, errSize, "portals.%s.targets: out of memory", p->id);
            return FALSE;
        }
        p->targetCount = (u32)n;
        for (i = 1; i <= n; i++) {
            ModHubPortalTarget *t = &p->targets[i - 1];
            t->levelIndex = -1;
            lua_rawgeti(L, -1, i);
            if (lua_istable(L, -1)) {
                int tidx = lua_absindex(L, -1);
                CopyStrField(L, tidx, "world_id", t->worldId, sizeof(t->worldId));
                CopyStrField(L, tidx, "stage_id", t->stageId, sizeof(t->stageId));
                t->levelIndex = ReadIntField(L, tidx, "level_index", -1);
                t->warpId = (u8)ReadIntField(L, tidx, "warp_id", 0);
                CopyStrField(L, tidx, "label", t->label, sizeof(t->label));
                CopyStrField(L, tidx, "icon", t->icon, sizeof(t->icon));
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return TRUE;
}

static bool32 ParsePortals(lua_State *L, int defIdx, ModHubDef *hub, char *err, size_t errSize)
{
    u32 count = 0;
    u32 idx = 0;

    lua_getfield(L, defIdx, "portals");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return TRUE;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "portals: expected table keyed by portal id");
        return FALSE;
    }
    int portalsIdx = lua_absindex(L, -1);

    /* Count valid portal entries. */
    lua_pushnil(L);
    while (lua_next(L, portalsIdx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
            count++;
        }
        lua_pop(L, 1);
    }

    if (count > 0) {
        hub->portals = (ModHubPortalDef *)calloc(count, sizeof(ModHubPortalDef));
        if (hub->portals == NULL) {
            lua_pop(L, 1);
            snprintf(err, errSize, "portals: out of memory");
            return FALSE;
        }
        hub->portalCount = count;

        lua_pushnil(L);
        while (lua_next(L, portalsIdx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                const char *pid = lua_tostring(L, -2);
                int pIdx = lua_absindex(L, -1);
                ModHubPortalDef *p = &hub->portals[idx++];
                char kindBuf[32];

                snprintf(p->id, sizeof(p->id), "%s", pid != NULL ? pid : "");
                kindBuf[0] = '\0';
                CopyStrField(L, pIdx, "kind", kindBuf, sizeof(kindBuf));
                p->kind = ParsePortalKind(kindBuf);
                p->slotIndex = (s16)ReadIntField(L, pIdx, "slot", -1);
                CopyStrField(L, pIdx, "world_id", p->worldId, sizeof(p->worldId));
                CopyStrField(L, pIdx, "stage_id", p->stageId, sizeof(p->stageId));
                p->levelIndex = ReadIntField(L, pIdx, "level_index", -1);
                p->warpId = (u8)ReadIntField(L, pIdx, "warp_id", 0);
                CopyStrField(L, pIdx, "action", p->action, sizeof(p->action));
                if (p->action[0] == '\0') {
                    snprintf(p->action, sizeof(p->action), "warp");
                }
                CopyStrField(L, pIdx, "icon", p->icon, sizeof(p->icon));
                CopyStrField(L, pIdx, "label", p->label, sizeof(p->label));

                lua_getfield(L, pIdx, "x");
                lua_getfield(L, pIdx, "y");
                if (lua_isnumber(L, -2) && lua_isnumber(L, -1)) {
                    p->x = (s32)lua_tonumber(L, -2);
                    p->y = (s32)lua_tonumber(L, -1);
                    p->hasPosition = TRUE;
                }
                lua_pop(L, 2);

                p->facingLeft = ReadBoolField(L, pIdx, "facing_left", FALSE);
                p->hidden = ReadBoolField(L, pIdx, "hidden", FALSE);
                p->disabled = ReadBoolField(L, pIdx, "disabled", FALSE);

                lua_getfield(L, pIdx, "is_unlocked");
                p->hasIsUnlockedFn = lua_isfunction(L, -1) ? TRUE : FALSE;
                lua_pop(L, 1);

                lua_getfield(L, pIdx, "on_enter");
                p->hasOnEnterFn = lua_isfunction(L, -1) ? TRUE : FALSE;
                lua_pop(L, 1);

                if (!ParsePortalTargets(L, pIdx, p, err, errSize)) {
                    lua_pop(L, 2); /* value + key */
                    lua_pop(L, 1); /* portals table */
                    return FALSE;
                }
            }
            lua_pop(L, 1);
        }
    }

    lua_pop(L, 1);
    return TRUE;
}

static bool32 Hub_Apply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    ModHubDef parsed;
    char modeBuf[32];
    s32 existing;
    ModHubDef *slot;

    (void)mode;
    (void)file;
    EnsureInit();
    sHubsL = L;

    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "hub '%s': expected definition table", id);
        return FALSE;
    }

    memset(&parsed, 0, sizeof(parsed));
    snprintf(parsed.id, sizeof(parsed.id), "%s", id);
    parsed.levelIndex = -1;
    parsed.returnLevelIndex = -1;

    CopyStrField(L, defIdx, "name", parsed.name, sizeof(parsed.name));
    if (parsed.name[0] == '\0') {
        snprintf(parsed.name, sizeof(parsed.name), "%s", id);
    }
    CopyStrField(L, defIdx, "world_id", parsed.worldId, sizeof(parsed.worldId));
    CopyStrField(L, defIdx, "stage_id", parsed.stageId, sizeof(parsed.stageId));
    parsed.levelIndex = ReadIntField(L, defIdx, "level_index", -1);

    modeBuf[0] = '\0';
    CopyStrField(L, defIdx, "mode", modeBuf, sizeof(modeBuf));
    parsed.mode = ParseHubMode(modeBuf);
    parsed.isOverworld = ReadBoolField(L, defIdx, "is_overworld", FALSE);

    CopyStrField(L, defIdx, "return_stage_id", parsed.returnStageId, sizeof(parsed.returnStageId));
    parsed.returnLevelIndex = ReadIntField(L, defIdx, "return_level_index", -1);
    CopyStrField(L, defIdx, "music", parsed.music, sizeof(parsed.music));

    lua_getfield(L, defIdx, "on_portal_enter");
    parsed.hasOnPortalEnterFn = lua_isfunction(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    if (!ParsePortals(L, defIdx, &parsed, err, errSize)) {
        FreeHub(&parsed);
        return FALSE;
    }

    existing = NameIndex_Get(&sHubNames, id, HubNameOf, NULL);
    if (existing >= 0) {
        slot = GROW_LIST_AT(&sHubs, ModHubDef, (u32)existing);
        FreeHub(slot);
        *slot = parsed;
    } else {
        slot = (ModHubDef *)GrowList_Add(&sHubs, err, errSize);
        if (slot == NULL) {
            FreeHub(&parsed);
            return FALSE;
        }
        *slot = parsed;
        NameIndex_Put(&sHubNames, slot->id, sHubs.count - 1, HubNameOf, NULL);
    }
    return TRUE;
}

static void Hub_Disable(const char *id)
{
    s32 idx;
    if (!sHubsInit || id == NULL) {
        return;
    }
    idx = NameIndex_Get(&sHubNames, id, HubNameOf, NULL);
    if (idx >= 0) {
        GROW_LIST_AT(&sHubs, ModHubDef, (u32)idx)->disabled = TRUE;
    }
}

const ContentKind gContentHubs = {
    .name = "hubs",
    .what = "hub",
    .apply = Hub_Apply,
    .disable = Hub_Disable,
    .pushDef = NULL,
    .refs = NULL,
    .numbered = FALSE,
    .defFromStore = FALSE,
    .facts = NULL,
};

/* ---------- C Lookup & Runtime API ---------- */

void ModHubs_Reset(void)
{
    u32 i;
    if (sHubsInit) {
        for (i = 0; i < sHubs.count; i++) {
            FreeHub(GROW_LIST_AT(&sHubs, ModHubDef, i));
        }
        GrowList_Clear(&sHubs);
        NameIndex_Clear(&sHubNames);
    }
    sHubsL = NULL;
}

int ModHubs_Count(void)
{
    return sHubsInit ? (int)sHubs.count : 0;
}

const ModHubDef *ModHubs_Get(int index)
{
    if (!sHubsInit || index < 0 || (u32)index >= sHubs.count) {
        return NULL;
    }
    return GROW_LIST_AT(&sHubs, ModHubDef, (u32)index);
}

const ModHubDef *ModHubs_Find(const char *id)
{
    s32 idx;
    if (!sHubsInit || id == NULL || id[0] == '\0') {
        return NULL;
    }
    idx = NameIndex_Get(&sHubNames, id, HubNameOf, NULL);
    if (idx < 0) {
        return NULL;
    }
    return GROW_LIST_AT(&sHubs, ModHubDef, (u32)idx);
}

const ModHubDef *ModHubs_ForLevel(s32 levelIndex)
{
    u32 i;
    if (!sHubsInit || levelIndex < 0) {
        return NULL;
    }
    for (i = 0; i < sHubs.count; i++) {
        const ModHubDef *h = GROW_LIST_AT(&sHubs, ModHubDef, i);
        if (!h->disabled && h->levelIndex == levelIndex) {
            return h;
        }
    }
    return NULL;
}

const ModHubDef *ModHubs_ForStage(const char *stageId)
{
    u32 i;
    if (!sHubsInit || stageId == NULL || stageId[0] == '\0') {
        return NULL;
    }
    for (i = 0; i < sHubs.count; i++) {
        const ModHubDef *h = GROW_LIST_AT(&sHubs, ModHubDef, i);
        if (!h->disabled && strcmp(h->stageId, stageId) == 0) {
            return h;
        }
    }
    return NULL;
}

const ModHubDef *ModHubs_ForWorld(const char *worldId)
{
    u32 i;
    if (!sHubsInit || worldId == NULL || worldId[0] == '\0') {
        return NULL;
    }
    for (i = 0; i < sHubs.count; i++) {
        const ModHubDef *h = GROW_LIST_AT(&sHubs, ModHubDef, i);
        if (!h->disabled && strcmp(h->worldId, worldId) == 0) {
            return h;
        }
    }
    return NULL;
}

bool32 ModHubs_IsHubLevel(s32 levelIndex)
{
    return ModHubs_ForLevel(levelIndex) != NULL;
}

const ModHubPortalDef *ModHubs_FindPortal(const ModHubDef *hub, const char *portalId)
{
    u32 i;
    if (hub == NULL || portalId == NULL || portalId[0] == '\0') {
        return NULL;
    }
    for (i = 0; i < hub->portalCount; i++) {
        if (strcmp(hub->portals[i].id, portalId) == 0) {
            return &hub->portals[i];
        }
    }
    return NULL;
}

const ModHubPortalDef *ModHubs_FindPortalBySlot(const ModHubDef *hub, u8 kind, s16 slotIndex)
{
    u32 i;
    if (hub == NULL || slotIndex < 0) {
        return NULL;
    }
    for (i = 0; i < hub->portalCount; i++) {
        const ModHubPortalDef *p = &hub->portals[i];
        if (!p->disabled && p->kind == kind && p->slotIndex == slotIndex) {
            return p;
        }
    }
    return NULL;
}

bool32 ModHubs_IsPortalUnlocked(const ModHubDef *hub, const ModHubPortalDef *portal)
{
    lua_State *L = sHubsL;
    bool32 unlocked = TRUE;
    int top;

    if (hub == NULL || portal == NULL || hub->disabled || portal->disabled) {
        return FALSE;
    }
    if (!portal->hasIsUnlockedFn || L == NULL) {
        return TRUE;
    }

    top = lua_gettop(L);
    Content_PushDef(L, &gContentHubs, hub->id);
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "portals");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, portal->id);
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "is_unlocked");
                if (lua_isfunction(L, -1)) {
                    ModSave_PushSaveHandle(L, ACTIVE_SAVE_PTR);
                    if (lua_pcall(L, 1, 1, 0) == LUA_OK) {
                        unlocked = lua_toboolean(L, -1) ? TRUE : FALSE;
                    }
                    ModSave_EndSaveScope();
                }
            }
        }
    }
    lua_settop(L, top);
    return unlocked;
}

void ModHubs_OpenCharacterSelect(const char *modeName)
{
    CharSelectEntryKind mode = CHARSEL_ENTRY_FACTORY;
    if (modeName != NULL) {
        if (strcmp(modeName, "story") == 0) {
            mode = CHARSEL_ENTRY_STORY_SOLO;
        } else if (strcmp(modeName, "time_attack") == 0) {
            mode = CHARSEL_ENTRY_TA_RESULTS;
        } else if (strcmp(modeName, "coop") == 0) {
            mode = CHARSEL_ENTRY_STORY_COOP;
        }
    }
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        PlayerMp_RequestCharacterSelect();
        return;
    }
    StageController_DestroyPlayersAndCamera();
    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();
    CharSelect_Create(mode);
}

bool32 ModHubs_OnPortalEnter(const ModHubDef *hub, const ModHubPortalDef *portal, struct PlayerActor *p)
{
    lua_State *L = sHubsL;
    bool32 handled = FALSE;
    int top;

    if (hub == NULL || portal == NULL || hub->disabled || portal->disabled) {
        return FALSE;
    }

    if (L != NULL && (portal->hasOnEnterFn || hub->hasOnPortalEnterFn)) {
        top = lua_gettop(L);
        Content_PushDef(L, &gContentHubs, hub->id);
        if (lua_istable(L, -1)) {
            int defIdx = lua_absindex(L, -1);
            if (portal->hasOnEnterFn) {
                lua_getfield(L, defIdx, "portals");
                if (lua_istable(L, -1)) {
                    lua_getfield(L, -1, portal->id);
                    if (lua_istable(L, -1)) {
                        lua_getfield(L, -1, "on_enter");
                        if (lua_isfunction(L, -1)) {
                            lua_pushinteger(L, (p != NULL) ? (lua_Integer)(p - &gPlayers[0]) : 0);
                            if (lua_pcall(L, 1, 1, 0) == LUA_OK) {
                                handled = lua_toboolean(L, -1) ? TRUE : FALSE;
                            }
                        }
                    }
                }
            }
            if (!handled && hub->hasOnPortalEnterFn) {
                lua_getfield(L, defIdx, "on_portal_enter");
                if (lua_isfunction(L, -1)) {
                    lua_pushstring(L, portal->id);
                    lua_pushinteger(L, (p != NULL) ? (lua_Integer)(p - &gPlayers[0]) : 0);
                    if (lua_pcall(L, 2, 1, 0) == LUA_OK) {
                        handled = lua_toboolean(L, -1) ? TRUE : FALSE;
                    }
                }
            }
        }
        lua_settop(L, top);
    }

    if (handled) {
        return TRUE;
    }

    /* Default built-in action dispatch when Lua did not override it. */
    if (strcmp(portal->action, "character_select") == 0) {
        ModHubs_OpenCharacterSelect("sonic_factory");
        return TRUE;
    }
    if (strcmp(portal->action, "special_stage") == 0) {
        s16 zone = gStageData.zone;
        const char *wid = (portal->worldId[0] != '\0') ? portal->worldId : hub->worldId;
        if (wid[0] != '\0') {
            int wIdx = ModWorld_Find(wid);
            const ModWorldDef *w = (wIdx >= 0) ? ModWorld_Get(wIdx) : NULL;
            if (w != NULL && w->zoneNumber >= 0) {
                zone = (s16)w->zoneNumber;
            }
        } else if (hub->levelIndex >= 0 && hub->levelIndex < COURSE_ZONE_COUNT * ZONE_ACT_COUNT) {
            zone = (s16)(hub->levelIndex / ZONE_ACT_COUNT);
        }
        s16 ch = (p != NULL) ? (s16)p->identityBits.character : (s16)gPlayers[gStageData.playerIndex].identityBits.character;
        SaveGame_WriteIfChanged();
        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        gStageData.specialStageFromMenu = 0;
        return ModSpecialStage_LaunchFromC(ch, zone, (u8)(ModCampaign_CollectibleMask(NULL) & 0xFFu));
    }
    if (strcmp(portal->action, "warp") == 0 || strcmp(portal->action, "overworld") == 0
        || strcmp(portal->action, "previous_hub") == 0) {
        s32 destLevel = portal->levelIndex;
        u8 destWarp = portal->warpId;
        if (portal->targetCount > 0 && portal->targets != NULL) {
            u32 sel = portal->selectedTarget % portal->targetCount;
            destLevel = portal->targets[sel].levelIndex;
            destWarp = portal->targets[sel].warpId;
        }
        if (destLevel < 0 && strcmp(portal->action, "previous_hub") == 0) {
            s32 zone = (gStageData.zone < COURSE_ZONE_COUNT)
                ? (s32)gStageData.zone
                : (s32)((ACTIVE_SAVE_PTR->resumeZone < COURSE_ZONE_COUNT) ? ACTIVE_SAVE_PTR->resumeZone : 0);
            destLevel = LEVEL_ID_OF(zone, ACT_SLOT_HUB_AREA);
        }
        if (destLevel >= 0) {
            StageController_DestroyPlayersAndCamera();
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            StageEntry_WarpToLevel((u8)destLevel, destWarp);
            return TRUE;
        }
    }
    return FALSE;
}

bool32 ModHubs_CyclePortal(const char *hubId, const char *portalId, s32 delta)
{
    s32 idx;
    ModHubDef *hub;
    u32 i;

    if (!sHubsInit || hubId == NULL || portalId == NULL) {
        return FALSE;
    }
    idx = NameIndex_Get(&sHubNames, hubId, HubNameOf, NULL);
    if (idx < 0) {
        return FALSE;
    }
    hub = GROW_LIST_AT(&sHubs, ModHubDef, (u32)idx);
    for (i = 0; i < hub->portalCount; i++) {
        ModHubPortalDef *p = &hub->portals[i];
        if (strcmp(p->id, portalId) == 0 && p->targetCount > 0) {
            s32 next = ((s32)p->selectedTarget + delta) % (s32)p->targetCount;
            if (next < 0) {
                next += (s32)p->targetCount;
            }
            p->selectedTarget = (u32)next;
            return TRUE;
        }
    }
    return FALSE;
}

/* ---------- Lua API (`sa3.hubs.*`) ---------- */

static int L_Hubs_OpenCharacterSelect(lua_State *L)
{
    const char *mode = NULL;
    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "mode");
        if (lua_isstring(L, -1)) {
            mode = lua_tostring(L, -1);
        }
        lua_pop(L, 1);
    } else if (lua_isstring(L, 1)) {
        mode = lua_tostring(L, 1);
    }
    ModHubs_OpenCharacterSelect(mode);
    return 0;
}

static int L_Hubs_ForStage(lua_State *L)
{
    const ModHubDef *h = NULL;
    if (lua_isinteger(L, 1)) {
        h = ModHubs_ForLevel((s32)lua_tointeger(L, 1));
    } else if (lua_isstring(L, 1)) {
        h = ModHubs_ForStage(lua_tostring(L, 1));
    }
    if (h != NULL) {
        lua_pushstring(L, h->id);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

static int L_Hubs_Active(lua_State *L)
{
    const ModHubDef *h = ModHubs_ForLevel((s32)gStageData.mapId);
    if (h != NULL) {
        lua_pushstring(L, h->id);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

static int L_Hubs_Portals(lua_State *L)
{
    const char *hubId = luaL_checkstring(L, 1);
    const ModHubDef *h = ModHubs_Find(hubId);
    u32 i;
    int out = 0;

    lua_newtable(L);
    if (h == NULL || h->disabled) {
        return 1;
    }
    for (i = 0; i < h->portalCount; i++) {
        const ModHubPortalDef *p = &h->portals[i];
        if (!p->disabled) {
            lua_pushstring(L, p->id);
            lua_rawseti(L, -2, ++out);
        }
    }
    return 1;
}

static int L_Hubs_IsPortalUnlocked(lua_State *L)
{
    const char *hubId = luaL_checkstring(L, 1);
    const char *portalId = luaL_checkstring(L, 2);
    const ModHubDef *h = ModHubs_Find(hubId);
    const ModHubPortalDef *p = ModHubs_FindPortal(h, portalId);
    lua_pushboolean(L, ModHubs_IsPortalUnlocked(h, p) ? 1 : 0);
    return 1;
}

static int L_Hubs_EnterPortal(lua_State *L)
{
    const char *hubId = luaL_checkstring(L, 1);
    const char *portalId = luaL_checkstring(L, 2);
    int playerIdx = (int)luaL_optinteger(L, 3, gStageData.playerIndex);
    const ModHubDef *h = ModHubs_Find(hubId);
    const ModHubPortalDef *p = ModHubs_FindPortal(h, portalId);
    PlayerActor *pl = (playerIdx >= 0 && playerIdx < MULTI_ROSTER_SIZE) ? &gPlayers[playerIdx] : NULL;
    lua_pushboolean(L, ModHubs_OnPortalEnter(h, p, pl) ? 1 : 0);
    return 1;
}

static int L_Hubs_CyclePortal(lua_State *L)
{
    const char *hubId = luaL_checkstring(L, 1);
    const char *portalId = luaL_checkstring(L, 2);
    s32 delta = (s32)luaL_optinteger(L, 3, 1);
    lua_pushboolean(L, ModHubs_CyclePortal(hubId, portalId, delta) ? 1 : 0);
    return 1;
}

void ModHubs_Install(lua_State *L)
{
    int sa3Idx = lua_absindex(L, -1);
    EnsureInit();
    sHubsL = L;

    lua_newtable(L);
    int tblIdx = lua_absindex(L, -1);
    Content_InstallVerbs(L, tblIdx, &gContentHubs);

    lua_pushcfunction(L, L_Hubs_OpenCharacterSelect);
    lua_setfield(L, tblIdx, "open_character_select");
    lua_pushcfunction(L, L_Hubs_ForStage);
    lua_setfield(L, tblIdx, "for_stage");
    lua_pushcfunction(L, L_Hubs_Active);
    lua_setfield(L, tblIdx, "active");
    lua_pushcfunction(L, L_Hubs_Portals);
    lua_setfield(L, tblIdx, "portals");
    lua_pushcfunction(L, L_Hubs_IsPortalUnlocked);
    lua_setfield(L, tblIdx, "is_portal_unlocked");
    lua_pushcfunction(L, L_Hubs_EnterPortal);
    lua_setfield(L, tblIdx, "enter_portal");
    lua_pushcfunction(L, L_Hubs_CyclePortal);
    lua_setfield(L, tblIdx, "cycle_portal");

    lua_setfield(L, sa3Idx, "hubs");
}
