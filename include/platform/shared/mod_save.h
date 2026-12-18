#ifndef GUARD_PLATFORM_SHARED_MOD_SAVE_H
#define GUARD_PLATFORM_SHARED_MOD_SAVE_H

/*
 * Unified Lua-Authoritative Save System C Bridge.
 *
 * The canonical save state, schema, defaults, validation, completion, migration,
 * and serialization live in Lua (`data/lua/save/` -> `vanilla/save/`), persisted
 * on disk as clean, hand-editable `.lua` data files:
 *
 *   <prefDir>/saves/<campaign_id>/slot_<N>.lua
 *
 * C retains ONLY:
 *   - Sandboxed atomic disk I/O strictly inside `<prefDir>/saves/`
 *   - Read-only one-time migration readers for legacy `sa3.sav`, `sa3.modsave.json`,
 *     `mod_data/characters.json`, and legacy `saves/<campaign>/slot_<N>.json`
 *   - Sandboxed pure-data Lua loader (`_ENV = {}`, text-only, step-capped)
 *   - 3-way snapshot-diff projection between Lua's canonical save table and the
 *     legacy C `SaveProfile` struct (`ACTIVE_SAVE_PTR`) for unconverted C gameplay callers.
 *
 * Strictly OS-agnostic C99 (uses platform_paths.h + json_lite.h).
 */

#include <stddef.h>

#include "gba/types.h"
#include "game/save.h"

struct lua_State;

#define MOD_SAVE_ID_LEN       64
#define MOD_SAVE_STORE_ID_LEN MOD_SAVE_ID_LEN

typedef struct {
    u16 time;
    char character1[MOD_SAVE_ID_LEN];
    char character2[MOD_SAVE_ID_LEN];
} ModSaveTimeRecord;

typedef struct {
    char chapter[MOD_SAVE_ID_LEN];
    char world[MOD_SAVE_ID_LEN];
    char hub[MOD_SAVE_ID_LEN];
    char leader[MOD_SAVE_ID_LEN];
    char partner[MOD_SAVE_ID_LEN];
} ModSaveBookmark;

/* ---- Lua VM lifecycle & proxy installation ---- */

/* Installs unified `sa3.save` and `sa3.save_store` proxies into `sa3` at stack top. */
void ModSave_Install(struct lua_State *L);

/* Loads `save/init.lua` from `vanillaRoot` with the private C I/O bridge (called first in ModLua_LoadVanilla). */
bool32 ModSave_LoadRuntime(struct lua_State *L, const char *vanillaRoot, int envRef);

/* Releases Lua registry refs and resets in-memory bridge state (called on ModLua_Shutdown). */
void ModSave_Reset(void);

/* Pushes a Lua save handle for `target` (active save if NULL or ACTIVE_SAVE_PTR, else hook-scoped proxy). */
void ModSave_PushSaveHandle(struct lua_State *L, SaveProfile *target);

/* Invalidates hook-scoped save handles created since the previous scope end. */
void ModSave_EndSaveScope(void);

/* ---- Boot, load, flush & lifecycle operations ---- */

/* Initializes the active save store at boot (after ModLoader_Init), performing read-only legacy
 * migration from `sa3.sav` / `sa3.modsave.json` / `slot_0.json` if `saves/vanilla/slot_0.lua` is absent. */
void ModSave_BootInit(void);

/* Returns TRUE if the active slot exists on disk (or a legacy GBA/JSON save exists to migrate). */
bool32 ModSave_Exists(void);

/* Loads (or migrates) the active slot in Lua, runs validation + `save_load` hooks, and syncs ACTIVE_SAVE_PTR. */
bool32 ModSave_Load(void);

/* Syncs any direct C mutations on ACTIVE_SAVE_PTR into Lua, runs validation + `save_write`, and writes atomically. */
bool32 ModSave_Save(void);

/* Returns TRUE if ACTIVE_SAVE_PTR has unmerged C mutations or the Lua save state is dirty. */
bool32 ModSave_IsDirty(void);

/* Saves only when dirty; returns TRUE if clean or save succeeded. */
bool32 ModSave_SaveIfDirty(void);

/* Flushes active save if dirty (called from sdl2.c before ModLoader_Shutdown, soft-reset, and return-to-title). */
void ModSave_FlushIfDirty(void);

/* Initializes `target` (ACTIVE_SAVE_PTR when NULL) with fresh Lua schema defaults; optionally fires `new_game` hooks. */
void ModSave_NewGame(SaveProfile *target, u32 playerId, bool32 fireHooks);

/* Runs all `boot_save` hooks (OR'd boolean result) on `target` (ACTIVE_SAVE_PTR when NULL) and projects back. */
bool32 ModSave_RunBootHooks(SaveProfile *target);

/* Runs all `new_game` hooks on `target` (ACTIVE_SAVE_PTR when NULL) and projects back. */
bool32 ModSave_RunNewGameHooks(SaveProfile *target);

/* Marks `target` (ACTIVE_SAVE_PTR when NULL) 100% completed via the active Lua schema's `complete()`. */
void ModSave_Complete(SaveProfile *target, bool32 keepIdentity);

/* Validates and normalizes `target` (ACTIVE_SAVE_PTR when NULL) through the active Lua schema. */
void ModSave_Validate(SaveProfile *target);

/* Deletes the active slot on disk, fires `save_delete`, creates fresh `new_game(keepPlayerId)`, writes, and syncs. */
void ModSave_DeleteActive(u32 keepPlayerId);

/* Compatibility wrapper for clearing the active save. */
void ModSave_Clear(void);

/* ---- Two-way C mirror sync (3-way snapshot diff) ---- */

/* Merges any direct C writes on ACTIVE_SAVE_PTR (diffed against last Lua projection) into Lua without clobbering. */
void ModSave_SyncCChangesToLua(void);

/* Projects Lua's active save into `target` (ACTIVE_SAVE_PTR when NULL) and updates the snapshot baseline. */
void ModSave_SyncLuaToC(SaveProfile *target);

/* ---- Campaign & slot selection ---- */

bool32 ModSave_Select(const char *campaignId, int slot);
const char *ModSave_CurrentCampaign(void);
int ModSave_CurrentSlot(void);

bool32 ModSave_GetBookmark(ModSaveBookmark *out);
void ModSave_SetBookmark(const ModSaveBookmark *bm);

/* ---- Gameplay helpers (all routed through Lua save state) ---- */

bool32 ModSave_IsUnlocked(const char *charId);
void ModSave_SetUnlocked(const char *charId, bool32 unlocked);
void ModSave_UnlockCharacterBits(u8 bits);

void ModSave_SetChao(u16 zone, u16 chaoIndex);
u16 ModSave_GetChao(u16 zone, u16 chaoIndex);
s16 ModSave_GetChaoCount(u16 zone);

void ModSave_InsertTimeRecord(u8 zone, u8 act, u16 levelTimer, u16 char1Id, u16 char2Id);
bool32 ModSave_GetTimeRecord(const SaveProfile *save, int zone, int act, int rank0, ModSaveTimeRecord *out);
void ModSave_SetTimeRecord(SaveProfile *save, int zone, int act, int rank0, u16 time, const char *char1Id, const char *char2Id);

bool32 ModSave_GetLastTeam(char *leaderOut, size_t leaderSize, char *partnerOut, size_t partnerSize);
void ModSave_SetLastTeam(const char *leaderId, const char *partnerId);
void ModSave_SetLastTeamIds(u16 leaderRosterId, u16 partnerRosterId);

/* ---- Emeralds & collectibles helpers (for sa3.emeralds / sa3.collectibles) ---- */

bool32 ModSave_HasEmerald(int index);
bool32 ModSave_CollectEmerald(int index);
int ModSave_EmeraldCount(void);
u8 ModSave_EmeraldMask(void);
bool32 ModSave_CollectItem(const char *kind, const char *worldOrKey, int indexOrDelta);
bool32 ModSave_HasItem(const char *ns, const char *key, int subIndex, bool32 hasSubIndex);

#endif /* GUARD_PLATFORM_SHARED_MOD_SAVE_H */
