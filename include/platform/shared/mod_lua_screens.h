#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_SCREENS_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_SCREENS_H

/*
 * Lua Screens Registry & Task Host (sa3.screens — Steps 3E, 3F, 5D, 6B, 6D2).
 *
 * Screens (character select, HUD, results, menus) are Lua content definitions in
 * data/lua/screens/<id>.lua (and mods' screens/<id>.lua) using the standard Rule 13
 * verbs: add, overwrite, replace, disable, get, list, info.
 *
 * A screen definition table provides:
 *   - update = function(ctx) ... end        (required)
 *   - init   = function(ctx, params) ... end (optional)
 *   - draw   = function(ctx) ... end        (optional; runs during HUD overlay pass)
 *   - destroy = function(ctx) ... end       (optional; runs when task is destroyed)
 *   - Any custom layout/config fields (e.g. wheel_spacing, ring_pos), readable via ctx.config
 *     so mods can tweak layout with sa3.screens.overwrite(id, { ... }).
 */

#include <stdbool.h>
#include "global.h"
#include "core.h"
#include "lua.h"

/* Installs `sa3.screens` (verbs + open/close/is_open) into the table at stack top (`sa3`). */
void ModLuaScreens_Install(lua_State *L);

/* Clears all registered screens and active host tracking (called on ModLua_Shutdown). */
void ModLuaScreens_Reset(void);

/* TRUE if screen `id` is registered and not disabled. */
bool32 ModLuaScreens_Has(const char *id);

/* TRUE if screen `id` is registered, enabled, and added/overwritten/replaced by a mod. */
bool32 ModLuaScreens_IsModOverridden(const char *id);

/* Opens screen `id` on a new GBA Task with `priority` (0 -> 0x1000 default).
 * `paramsRef` is a Lua registry ref to a params table (or LUA_NOREF; consumed by this call).
 * `hostData` is an optional opaque pointer for C host bridges (retrievable via ModLuaScreens_GetHostData).
 * Returns the created TaskNode *, or NULL if the screen does not exist / is disabled. */
struct TaskNode *ModLuaScreens_Open(const char *id, int paramsRef, u16 priority, void *hostData);

/* Convenience C entry point: opens screen `id` with params = { mode = modeName, mode_id = modeInt }. */
struct TaskNode *ModLuaScreens_OpenSimple(const char *id, const char *modeName, int modeInt, u16 priority, void *hostData);

/* Closes a specific screen host task or all active instances of screen `id`. */
void ModLuaScreens_CloseTask(struct TaskNode *t);
void ModLuaScreens_Close(const char *id);

/* TRUE if at least one instance of screen `id` is currently active. */
bool32 ModLuaScreens_IsOpen(const char *id);

/* Retrieves the opaque hostData pointer passed to ModLuaScreens_Open for task `t`. */
void *ModLuaScreens_GetHostData(struct TaskNode *t);

/* Saves the active player/partner team before Character Select clears it, for cancel restore. */
void ModLuaScreens_SavePriorTeam(int leaderChar, int partnerChar);

/* Looks up the sprite the open screen `id` last drew with draw_gba_sprite option `key`.
 * On success writes its position and the screen's frame counter at that draw (it rises every
 * update and draw pass, so a value that did not move means the sprite was not drawn). Used by checks. */
bool32 ModLuaScreens_FindKeyedSprite(const char *id, const char *key, s16 *outX, s16 *outY, u32 *outFrame);

/* Invokes `draw(ctx, hud)` for every active Lua screen that defines a draw callback. */
void ModLuaScreens_DrawAll(u16 *fb, int w, int h, bool *ioHas);

#endif /* GUARD_PLATFORM_SHARED_MOD_LUA_SCREENS_H */
