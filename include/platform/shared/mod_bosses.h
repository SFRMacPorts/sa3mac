#ifndef GUARD_PLATFORM_SHARED_MOD_BOSSES_H
#define GUARD_PLATFORM_SHARED_MOD_BOSSES_H

/*
 * Lua Bosses Runtime & Autorunner Primitives (Steps 4B-3a + 4B-3e).
 *
 * Strictly OS-agnostic C99 (Rule W7). Exposes:
 *  - `sa3.bosses` registry with all 7 Rule 13 verbs:
 *      add, overwrite, replace, disable, get, list, info
 *    plus run-time functions:
 *      spawn(id, props), active(), count(),
 *      set_loop_region(x0, x1), clear_loop_region(), get_loop_region(),
 *      get_autorun_state()
 *  - `Task_LuaBoss`: multi-part articulated sprites & boxes, arena camera lock,
 *    phase state machine, HP & invulnerability frames (or `hp = nil` custom win),
 *    `boss_hit` / `boss_defeated` events, projectiles, and autorunner primitives
 *    (`set_scroll`, `set_screen_pos`, `spawn_rings`, `set_autorun`).
 *  - `ModBosses_StageGet`: exposes `set_loop_region`, `clear_loop_region`,
 *    `get_loop_region` onto `sa3.stage` when wired in `mod_lua_api.c`.
 */

#include "global.h"
#include "lua.h"
#include "task.h"

struct PlayerActor;

/* Install `sa3.bosses` onto the plain `sa3` table at the top of the Lua stack. */
void ModBosses_Install(lua_State *L);

/* Tear down registry entries, active boss handles, and loop region state (Rule 10 Reset). */
void ModBosses_Reset(void);

/* Spawn a registered Lua boss by string id via Task_LuaBoss.
 * Returns the created TaskNode*, or NULL if `id` is unknown or disabled.
 * `phaseOut` (optional, may be NULL) mirrors the boss's phase/state byte for legacy callers. */
struct TaskNode *ModBosses_Spawn(const char *id, s32 worldX, s32 worldY, u8 *phaseOut);

/* Returns TRUE if a boss with `id` is registered and enabled in `sa3.bosses`. */
bool32 ModBosses_Has(const char *id);

/* Returns TRUE if `t` is an active Task_LuaBoss task. */
bool32 ModBosses_IsLuaTask(const struct TaskNode *t);

/* Route Co-op MP Story boss sync packets to an active Task_LuaBoss safely. */
void ModBosses_OnMpSync(u8 *data, s16 param1);

/* Stage proxy extension: returns TRUE and pushes value on L for `set_loop_region`,
 * `clear_loop_region`, `get_loop_region`. */
bool32 ModBosses_StageGet(lua_State *L, const char *k);

/* Endless looping track region (Step 4B-3e autorunner primitive, usable by any stage). */
void ModBosses_SetLoopRegion(s32 loopX0, s32 loopX1);
void ModBosses_ClearLoopRegion(void);
bool32 ModBosses_GetLoopRegion(s32 *outX0, s32 *outX1, u32 *outWrapCount);

/* Advance loop region check: when camera passes loopX1, shifts camera, players, active
 * bosses, projectiles, and rings back by (loopX1 - loopX0) atomically in the same frame. */
void ModBosses_TickLoopRegion(void);

/* Active Task_LuaBoss instance count and stage-unload cleanup. */
int ModBosses_ActiveCount(void);
bool32 ModBosses_InspectActive(s32 *outX, s32 *outY, s32 *outMaceY, u8 *outWrappedY);
bool32 ModBosses_InspectEggChaser(s32 *outBossY, s32 *outMaceY, s32 outChainY[8], s32 *outPlatCount, s32 *outMinPlatY,
                                  s32 *outMaxPlatY, u8 *outWrappedY, bool8 *outInCombat);
bool32 ModBosses_DefeatActiveForTest(void);
bool32 ModBosses_SetGemerlState35(struct TaskNode *t, s32 worldX, s32 worldY, s32 vxQ, bool8 facingRight);
bool32 ModBosses_InspectGemerl(struct TaskNode *t, s32 *outStateId, u8 *outAtkSlot);
void ModBosses_OnStageUnload(void);

#endif /* GUARD_PLATFORM_SHARED_MOD_BOSSES_H */
