#ifndef GUARD_PLATFORM_SHARED_MOD_OBJECTS_H
#define GUARD_PLATFORM_SHARED_MOD_OBJECTS_H

/*
 * Lua Objects Runtime & Raw Simulation Primitives (Phase 4 Step 4B-1a).
 *
 * Strictly OS-agnostic C99 (plan/RULES.md W7). No gimmick archetypes live in C:
 * C provides only the raw Task_LuaObject lifecycle, the Rule 13 content registry
 * (`sa3.objects`), persistent per-placement `self` tables, multi-sprite attachment
 * handles, raw geometry/terrain/solid queries (`sa3.collision`), deterministic
 * simulation RNG (`sa3.rng`), multiplayer context (`sa3.mp`), and player helpers.
 *
 * Integrator Pass 1 wires:
 *   - ModObjects_Install(L) into mod_lua.c (sa3 table on top of stack)
 *   - ModObjects_Reset() into mod_lua.c (ModLua_Shutdown)
 *   - &gContentObjects into mod_content.c and mod_lua.c ("objects" folder)
 *   - ModObjects_Spawn / ModObjects_SpawnFromMapEntity into entities_manager.c
 *   - ModObjects_OnStageUnload() on stage teardown
 *   - ModObjects_DrawAll(fb, w, h) in the presentation pass
 *   - ModObjects_PlayerGet / ModObjects_PlayerSet in mod_lua_api_ext.c
 */

#include <stdbool.h>

#include "global.h"
#include "core.h"
#include "lua.h"
#include "platform/shared/mod_content.h"

struct EntityPlacement;
struct EntityPlacementIndexed;
struct PlayerActor;
struct TaskNode;

/* Rule 13 content registry descriptor for `sa3.objects` (objects/ folder). */
extern const ContentKind gContentObjects;

/* Installs `sa3.objects` (all 7 Rule 13 verbs + spawn/find/query_rect/count/all),
 * `sa3.collision`, `sa3.rng`, `sa3.mp`, and `sa3.players` into the `sa3` table on
 * top of the Lua stack. */
void ModObjects_Install(lua_State *L);

/* Full teardown on VM shutdown / Reset Game. Releases all object definitions,
 * live instances, and persistent placement state. */
void ModObjects_Reset(void);

/* Clears all live Lua object instances and per-stage persistent state when
 * leaving or reloading a stage. */
void ModObjects_OnStageUnload(void);

/* TRUE if object type `id` is registered and not disabled. */
bool32 ModObjects_Has(const char *id);

/* TRUE if object type `id` is registered, enabled, and added/replaced/overwritten by a mod. */
bool32 ModObjects_IsModOverridden(const char *id);

/* Spawns a Task_LuaObject for registered object `id` at world position (worldX, worldY).
 * `propsRef` is an optional Lua registry ref to a properties table (consumed by this call
 * when != LUA_NOREF). `me`, `regionX`, `regionY`, `meX` are optional map-entity culling
 * metadata (pass NULL/0 for dynamically spawned objects).
 * Returns the created TaskNode *, or NULL if `id` is unknown, disabled, or creation failed. */
struct TaskNode *ModObjects_Spawn(const char *id, f32 worldX, f32 worldY, int propsRef, struct EntityPlacement *me, u16 regionX, u16 regionY,
                              u8 meX);

/* Convenience entry point for entities_manager.c: converts EntityPlacement data bytes into a
 * Lua props table (`sdata`, `udata`, `index`, `region_x`, `region_y`, `me_x`) and spawns
 * `id` at WORLD_FROM_REGION_TILE(meX, regionX), WORLD_FROM_REGION_TILE(me->y, regionY). */
struct TaskNode *ModObjects_SpawnFromMapEntity(const char *id, struct EntityPlacement *me, u16 regionX, u16 regionY, u8 meX);

/* Extended EntityPlacement entry point passing entityIdInRegion, an optional variant prop pair
 * (`variantKey`/`variantVal`), and whether the entity came from the multiplayer spawn table. */
struct TaskNode *ModObjects_SpawnFromMapEntityEx(const char *id, struct EntityPlacement *me, u16 regionX, u16 regionY, u8 meX, u8 entityId,
                                             const char *variantKey, const char *variantVal, bool32 isMp);

/* EntityPlacementIndexed entry point (3-byte layout without sData/uData[5]). */
struct TaskNode *ModObjects_SpawnFromItemBox(const char *id, struct EntityPlacementIndexed *me, u16 regionX, u16 regionY, u8 meX, u8 entityId);

/* Presentation pass: invokes `on_draw(self, canvas)` for every live Lua object that
 * defines `on_draw`. Clears `fb` on first draw if `ioHas != NULL && !*ioHas` and sets
 * `*ioHas = true`. */
void ModObjects_DrawAll(u16 *fb, int w, int h, bool *ioHas);

/* Notifies every live Lua object defining `on_enemy_defeated(self, x, y, player)` when an enemy is defeated. */
void ModObjects_NotifyEnemyDefeated(int worldX, int worldY, struct PlayerActor *p);

/* Returns the number of currently live Lua object instances (all if `id == NULL`,
 * or only instances of type `id`). */
u32 ModObjects_Count(const char *id);

/* Additional Player proxy fields for objects (`visible`, `frame`, `sprite_rotation`,
 * `sprite_scale_x`, `sprite_scale_y`, `standing_on_object`). */
bool32 ModObjects_PlayerGet(lua_State *L, struct PlayerActor *p, const char *k);
bool32 ModObjects_PlayerSet(lua_State *L, struct PlayerActor *p, const char *k);

#endif /* GUARD_PLATFORM_SHARED_MOD_OBJECTS_H */
