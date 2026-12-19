#ifndef GUARD_PLATFORM_SHARED_MOD_STAGE_FX_H
#define GUARD_PLATFORM_SHARED_MOD_STAGE_FX_H

/*
 * Stage Effects, Per-Level stage.lua, Tiles-from-Lua, and Camera Lua Runtime
 * (Phase 4 Step 4A-2, plan/spec/game.md).
 *
 * Strictly OS-agnostic C99 (Rule W7).
 *
 * Provides:
 *   - `sa3.stage_fx`: Rule 13 content registry (add, overwrite, replace, disable,
 *     get, list, info) + runtime primitives for background scroll, HBlank scanline
 *     shear buffers, background palette / color list updates, water ranges & dynamic
 *     water_y, gravity, and per-stage `stage.lua` lifecycle hooks:
 *       on_load, on_update, on_bg_scroll, on_draw_bg, on_draw_fg, on_unload.
 *   - `sa3.tiles`: Runtime Tiles-from-Lua API with copy-on-write (COW) stage map
 *     and metatile (12x12 chunk) buffers so reading/placing tiles and building new
 *     chunks updates both visuals and `gTerrainActiveCollision` safely without mutating shared
 *     vanilla store data.
 *   - `sa3.camera`: Rule 13 content registry for camera behavior (`data/lua/camera.lua`)
 *     + low-level camera state accessors for Lua camera scripts. Zoom, view_width,
 *     and view_height remain strictly engine-owned read-only values (Rule W12).
 */

#include "global.h"
#include "lua.h"
#include "platform/shared/mod_content.h"

/* Rule 13 ContentKind descriptors. */
extern const ContentKind gContentStageFx;
extern const ContentKind gContentCamera;

/* Installs `sa3.stage_fx`, `sa3.tiles`, and the `sa3.camera` behavior registry
 * onto the `sa3` table at the top of the Lua stack. */
void ModStageFx_Install(lua_State *L);

/* Drops all registered stage effects, camera behaviors, active stage script state,
 * COW tile/chunk buffers, and dynamic water ranges (called on VM reset / shutdown). */
void ModStageFx_Reset(void);

/* ---- Stage lifecycle & hook dispatchers (for camera.c / game_over.c / sdl2.c) ---- */

/* Loads a stage's `stage.lua` file from `scriptPath` and binds its hooks to `stageId`.
 * Returns TRUE if loaded cleanly, FALSE on error (logged to console). */
bool32 ModStageFx_LoadStageScript(const char *stageId, const char *scriptPath);

/* Maps a numeric vanilla level index (0..72) to its canonical string stage ID
 * (e.g. "route_99.act_1", "sunset_hill.hub", "chaos_angel.boss"). */
const char *ModStageFx_VanillaStageId(int level);

/* Fires `on_load(stage)` for the active stage's `stage.lua` / `stage_fx` entry. */
void ModStageFx_OnStageLoad(int level, const char *stageId);

/* Fires `on_update(stage)` once per simulation frame for the active stage. */
void ModStageFx_OnUpdate(void);

/* Fires `on_bg_scroll(cam_x, cam_y)` once per presentation frame.
 * Returns TRUE if a Lua handler ran, FALSE if none is active. */
bool32 ModStageFx_OnBgScroll(s32 camX, s32 camY);

/* Fires `on_draw_bg(canvas)` / `on_draw_fg(canvas)` during presentation. */
void ModStageFx_OnDrawBg(u16 *fb, int w, int h);
/* TRUE when the active stage has an on_draw_bg handler (else drawing for it can be skipped). */
bool32 ModStageFx_HasDrawBg(void);
void ModStageFx_OnDrawFg(u16 *fb, int w, int h);

/* Fires `on_unload(stage)` and releases COW tile buffers and dynamic water ranges. */
void ModStageFx_OnStageUnload(void);

/* ---- Background palette cycling (called by bg_palette_anim.c) ---- */

/* Initializes / updates background palette cycling for `slot` via Lua `stage_fx`.
 * Returns TRUE if handled by Lua. */
bool32 ModStageFx_OnPaletteInit(u8 slot);
bool32 ModStageFx_OnPaletteUpdate(u8 slot);

/* ---- Water initialization (called by game_over.c:StageController_CreateWaterTask) ---- */

/* Initializes water ranges and the stage water task from Lua `stage_fx`.
 * Returns TRUE if handled by Lua. */
bool32 ModStageFx_InitWater(int level, const char *stageId);

/* ---- Camera behavior dispatch (called by camera.c:Camera_FollowLocalPlayer*) ---- */

/* Runs the active Lua camera behavior (`data/lua/camera.lua`).
 * Returns TRUE if handled by Lua, FALSE if no Lua camera behavior is loaded. */
bool32 ModStageFx_UpdateCamera(s16 arg0);
bool32 ModStageFx_UpdateCameraMultiplayer(void);

/* ---- Proxy extensions (for mod_lua_api.c / mod_lua_api_ext.c) ---- */

bool32 ModStageFx_StageGet(lua_State *L, const char *k);
bool32 ModStageFx_StageSet(lua_State *L, const char *k);
bool32 ModStageFx_CameraGet(lua_State *L, const char *k);
bool32 ModStageFx_CameraSet(lua_State *L, const char *k);

#endif /* GUARD_PLATFORM_SHARED_MOD_STAGE_FX_H */
