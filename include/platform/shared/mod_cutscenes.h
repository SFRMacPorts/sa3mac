#ifndef GUARD_PLATFORM_SHARED_MOD_CUTSCENES_H
#define GUARD_PLATFORM_SHARED_MOD_CUTSCENES_H

/*
 * Cutscene Coroutine Sequencer & Registry (sa3.cutscenes — Phase 6A, plan/spec/game.md).
 *
 * Cutscenes are Lua scripts executed as coroutines inside the embedded Lua 5.4 VM by
 * Task_LuaCutscene. All cutscenes (vanilla and modded alike) register through the
 * unified Rule 13 verbs on `sa3.cutscenes`:
 *   add, overwrite, replace, disable, get, list, info
 *
 * Runtime entry points:
 *   - sa3.cutscenes.play_fullscreen(id [, opts])
 *       Performs the full SA3 teardown (StageController_DestroyPlayersAndCamera, TASKS_DESTROY_EVERY, BG_UPDATE_QUEUE_STALL,
 *       gBgSpriteListCount = 0, VRAM_COPY_QUEUE_STALL, reset gDisplayControl/gBlendRegs/gWindowRegs,
 *       VideoConfig_SetInGameplayStage(FALSE)), runs the cutscene coroutine, tears down all
 *       cutscene actors/tasks on finish or START skip, invokes on_skip / on_complete, and
 *       optionally transitions to opts.next_level.
 *   - sa3.cutscenes.play_in_stage(id [, opts])
 *       Runs as a non-destructive overlay inside a running stage (optionally locking player
 *       input and pausing stage/entity timers via gStageData.stageStatusBits), restoring input,
 *       timers, camera, and cutscene zoom seamlessly on finish or skip.
 *
 * Strictly OS-agnostic C99 (Rule W7); no platform conditionals and no SDL calls.
 */

#include <stddef.h>

#include "global.h"
#include "core.h"
#include "lua.h"
#include "platform/shared/mod_content.h"

extern const ContentKind gContentCutscenes;

/* Installs `sa3.cutscenes` (Rule 13 verbs + play_fullscreen/play_in_stage/is_playing/stop/flags)
 * into the `sa3` table at the top of the Lua stack. */
void ModCutscenes_Install(lua_State *L);

/* Clears all registered cutscenes, active sequencer state, cutscene zoom overlay, and story flags
 * (called on ModLua_Shutdown / mod reload). */
void ModCutscenes_Reset(void);

/* TRUE if cutscene `id` is registered and not disabled. */
bool32 ModCutscenes_Has(const char *id);

/* TRUE if cutscene `id` is registered, enabled, and added/overwritten/replaced by a mod. */
bool32 ModCutscenes_IsModOverridden(const char *id);

/* Starts cutscene `id` in full-screen mode (performs full SA3 teardown first).
 * `optsRef` is a Lua registry ref to an opts table (or LUA_NOREF; consumed by this call). */
bool32 ModCutscenes_PlayFullscreen(const char *id, int optsRef);

/* Starts cutscene `id` as an in-stage overlay (destroys nothing).
 * `optsRef` is a Lua registry ref to an opts table (or LUA_NOREF; consumed by this call). */
bool32 ModCutscenes_PlayInStage(const char *id, int optsRef);

/* TRUE if any cutscene (or specifically `id`) is currently playing. */
bool32 ModCutscenes_IsPlaying(void);
bool32 ModCutscenes_IsPlayingId(const char *id);

/* Stops the active cutscene cleanly (if `asSkip` is TRUE, runs on_skip callbacks first). */
void ModCutscenes_Stop(bool32 asSkip);

/* Draws active cutscene PNG backgrounds, dialogue boxes / portraits / choices, Lua overlay
 * callback, and screen fade onto the HUD/overlay BGR555 framebuffer. */
void ModCutscenes_DrawOverlay(u16 *fb, int w, int h);

/* Returns the cutscene's own overlay camera zoom scale (1.0f when no cutscene is active).
 * Never modifies gCameraZoomTarget or user settings (Rule W12). */
f32 ModCutscenes_GetZoomScale(void);

/* Cutscene/story flag store (shared by cs:set_flag / cs:get_flag and C/save-store bridges). */
bool32 ModCutscenes_GetFlag(const char *key, char *outVal, size_t outSize);
void ModCutscenes_SetFlag(const char *key, const char *val);

#endif /* GUARD_PLATFORM_SHARED_MOD_CUTSCENES_H */
