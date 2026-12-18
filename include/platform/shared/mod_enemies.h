#ifndef GUARD_PLATFORM_SHARED_MOD_ENEMIES_H
#define GUARD_PLATFORM_SHARED_MOD_ENEMIES_H

/*
 * Lua Enemies Runtime & Registry (sa3.enemies, sa3.projectiles, sa3.players.nearest — Step 4B-2a).
 *
 * Enemies are Lua content definitions in data/lua/enemies/<id>.lua (and mods' enemies/<id>.lua)
 * managed through the standard Rule 13 verbs: add, overwrite, replace, disable, get, list, info,
 * plus the runtime action sa3.enemies.spawn(id, x, y, data).
 *
 * Strictly OS-agnostic C99 (Rule W7).
 */

#include "global.h"
#include "core.h"
#include "lua.h"
#include "game/shared/stage/entity.h"
#include "platform/shared/mod_content.h"

/* Content registry descriptor (registered in mod_content.c & mod_lua.c). */
extern const ContentKind gContentEnemies;

/* Installs sa3.enemies (verbs + spawn), sa3.projectiles (spawn), and sa3.players (nearest, list)
 * into the plain `sa3` table at the top of the Lua stack. */
void ModEnemies_Install(lua_State *L);

/* Clears all registered enemy definitions and resets live enemy/projectile handle tables. */
void ModEnemies_Reset(void);

/* TRUE if enemy `id` is registered and not disabled. */
bool32 ModEnemies_Has(const char *id);

/* Spawns a Task_LuaEnemy for a stage EntityPlacement.
 * Calls MARK_PLACEMENT_SPAWNED(me) when spawned.
 * Returns the created TaskNode *, or NULL if `id` is unknown or disabled. */
struct TaskNode *ModEnemies_Spawn(const char *id, EntityPlacement *me, u16 regionX, u16 regionY, u8 mapId);

/* Spawns a Task_LuaEnemy at world Q24.8 coordinates (no EntityPlacement).
 * `dataTableRef` is an optional Lua registry ref to a data table (or LUA_NOREF; NOT consumed).
 * Returns the created TaskNode *, or NULL if `id` is unknown or disabled. */
struct TaskNode *ModEnemies_SpawnAt(const char *id, s32 qWorldX, s32 qWorldY, int dataTableRef);

/* Returns the number of currently active Lua enemy tasks (for diagnostics / tests). */
u32 ModEnemies_ActiveCount(void);

#endif /* GUARD_PLATFORM_SHARED_MOD_ENEMIES_H */
