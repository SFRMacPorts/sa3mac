---@meta
--- Sonic Advance 3 Lua Modding API — Common Types, Core Namespaces, Stage, Camera, Save, UI, Input, Audio, Int & Terrain.
--- Auto-checked against C bindings in `src/platform/shared/mod_lua*.c` by `scripts/check_luals_types.py`.

-- ============================================================================
-- Common Value Types & Aliases
-- ============================================================================

--- A colour value: hex string (`"#rrggbb"` / `"#rrggbbaa"`), packed integer, or `{ r, g, b [, a] }`.
---@alias Sa3Color string|integer|integer[]

--- A 2D axis-aligned rectangle in pixels.
---@class Sa3Box
---@field x number Left edge in pixels.
---@field y number Top edge in pixels.
---@field w number Width in pixels.
---@field h number Height in pixels.

--- A collision box size in pixels: `{ width = w, height = h }` or `{ w, h }`.
---@alias Sa3CollisionShape { width: integer, height: integer }|{ [1]: integer, [2]: integer }

--- Metadata returned by `<registry>.info(id)`.
---@class Sa3ContentInfo
---@field id string Entry identifier.
---@field added_by string Folder/mod that added this entry.
---@field file? string Definition file path, if loaded from a file.
---@field replaced_by? string Folder/mod that replaced this entry, if any.
---@field disabled_by? string Folder/mod that disabled this entry, if any.
---@field changed table<string, string> Map of field path to folder/mod that overwrote it.

--- A stage water volume rectangle returned by `sa3.stage:water_ranges()`.
---@class Sa3WaterRange
---@field min_x number Minimum X coordinate in pixels.
---@field max_x number Maximum X coordinate in pixels.
---@field min_y number Minimum Y coordinate in pixels.
---@field max_y number Maximum Y coordinate in pixels.

--- Mod metadata returned by `sa3.mods.list()` and `sa3.mods.get(id)`.
---@class Sa3ModInfo
---@field id string Mod identifier.
---@field name string Human-readable mod name.
---@field version string Version string.
---@field author string Author string.
---@field description string Description text.
---@field api_version integer Target API version.
---@field enabled boolean Whether the mod is enabled.
---@field loaded boolean Whether the mod loaded cleanly.
---@field has_script boolean Whether the mod has a `main.lua`.
---@field order integer 1-based load order index.
---@field dependencies string[] Declared dependency mod IDs.

--- Per-mod profiling counters returned by `sa3.mods.stats([id])`.
---@class Sa3ModStats
---@field calls integer Total Lua callback invocations.
---@field errors integer Total Lua errors raised.
---@field total_ms number Cumulative execution time in milliseconds.
---@field last_frame_ms number Execution time in the most recent frame in milliseconds.

-- ============================================================================
-- Exact 32-bit GBA Integer, Fixed-Point & Trig Helpers (sa3.int)
-- ============================================================================

---@class Sa3Int
local Sa3Int = {}

--- Signed 32-bit truncating division (towards zero, matching C/ARM).
---@param a integer
---@param b integer
---@return integer
function Sa3Int.div(a, b) end

--- Signed 32-bit remainder (matching C `%`).
---@param a integer
---@param b integer
---@return integer
function Sa3Int.mod(a, b) end

--- Arithmetic right shift of signed 32-bit `x` by `n` bits.
---@param x integer
---@param n integer
---@return integer
function Sa3Int.asr(x, n) end

--- Logical right shift of unsigned 32-bit `x` by `n` bits.
---@param x integer
---@param n integer
---@return integer
function Sa3Int.lsr(x, n) end

--- Left shift of 32-bit `x` by `n` bits.
---@param x integer
---@param n integer
---@return integer
function Sa3Int.shl(x, n) end

--- Truncate/sign-extend to signed 8-bit integer (`s8`).
---@param x integer
---@return integer
function Sa3Int.s8(x) end

--- Mask to unsigned 8-bit integer (`u8`).
---@param x integer
---@return integer
function Sa3Int.u8(x) end

--- Truncate/sign-extend to signed 16-bit integer (`s16`).
---@param x integer
---@return integer
function Sa3Int.s16(x) end

--- Mask to unsigned 16-bit integer (`u16`).
---@param x integer
---@return integer
function Sa3Int.u16(x) end

--- Truncate/sign-extend to signed 32-bit integer (`s32`).
---@param x integer
---@return integer
function Sa3Int.s32(x) end

--- Mask to unsigned 32-bit integer (`u32`).
---@param x integer
---@return integer
function Sa3Int.u32(x) end

--- Bitwise AND of one or more 32-bit integers.
---@param ... integer
---@return integer
function Sa3Int.band(...) end

--- Bitwise OR of one or more 32-bit integers.
---@param ... integer
---@return integer
function Sa3Int.bor(...) end

--- Bitwise XOR of one or more 32-bit integers.
---@param ... integer
---@return integer
function Sa3Int.bxor(...) end

--- Bitwise NOT of a 32-bit integer (unsigned 32-bit result).
---@param x integer
---@return integer
function Sa3Int.bnot(x) end

--- Wrapping 32-bit signed multiplication.
---@param a integer
---@param b integer
---@return integer
function Sa3Int.mul(a, b) end

--- Convert a floating-point pixel value to Q24.8 fixed-point integer (`math.floor(v * 256)`).
---@param v number
---@return integer
function Sa3Int.q(v) end

--- Convert Q24.8 fixed-point integer to integer pixels (`asr(q, 8)`).
---@param q integer
---@return integer
function Sa3Int.i(q) end

--- Fixed-point Q24.8 multiply (`asr(a * b, 8)`).
---@param a integer
---@param b integer
---@return integer
function Sa3Int.qmul(a, b) end

--- GBA sine lookup (`kTrigSineSamples[idx & 1023]`, Q2.14 range `-16384..16384`).
---@param idx integer Angle in 0..1023 units.
---@return integer
function Sa3Int.sin(idx) end

--- GBA cosine lookup (`kTrigSineSamples[(idx & 1023) + 256]`, Q2.14 range `-16384..16384`).
---@param idx integer Angle in 0..1023 units.
---@return integer
function Sa3Int.cos(idx) end

--- Sine scaled to Q24.8 (`asr(sin(idx), 6)`).
---@param idx integer Angle in 0..1023 units.
---@return integer
function Sa3Int.sin24_8(idx) end

--- Cosine scaled to Q24.8 (`asr(cos(idx), 6)`).
---@param idx integer Angle in 0..1023 units.
---@return integer
function Sa3Int.cos24_8(idx) end

--- GBA 8-bit `atan2(x, y)` returning angle in `0..255`.
---@param x integer
---@param y integer
---@return integer
function Sa3Int.atan2(x, y) end

--- GBA 10-bit `atan2(y, x)` returning angle in `0..1023`.
---@param y integer
---@param x integer
---@return integer
function Sa3Int.atan2_1024(y, x) end

--- Advance and return the engine's 32-bit pseudo-random number (`LCG_NEXT_U32()`).
---@return integer
function Sa3Int.rand32() end

-- ============================================================================
-- Terrain Probing (sa3.terrain)
-- ============================================================================

---@class Sa3Terrain
local Sa3Terrain = {}

--- Cast a single-tile terrain sensor probe.
---@param a integer Primary coordinate (pixels).
---@param b integer Secondary coordinate (pixels).
---@param layer integer Collision layer (`0` or `1`).
---@param dir integer Probe direction (`0`=down, `1`=up, `2`=right, `3`=left).
---@return integer dist Signed distance to surface in pixels.
---@return integer angle Surface angle (`0..255`).
function Sa3Terrain.probe(a, b, layer, dir) end

--- Cast a far-range terrain sensor probe.
---@param a integer Primary coordinate (pixels).
---@param b integer Secondary coordinate (pixels).
---@param layer integer Collision layer (`0` or `1`).
---@param dir integer Probe direction (`0`=down, `1`=up, `2`=right, `3`=left).
---@return integer dist Signed distance to surface in pixels.
---@return integer angle Surface angle (`0..255`).
function Sa3Terrain.probe_far(a, b, layer, dir) end

-- ============================================================================
-- Stage (sa3.stage)
-- ============================================================================

---@class Sa3Stage
---@field level integer Current level ID (read-only).
---@field zone integer Current zone index (read-only).
---@field act integer Current act slot. Writable: changes what the running stage counts as (in slots 1, 2, 8 and 9 hits cost no rings and cannot kill), not the loaded level.
---@field rings integer Current ring count.
---@field lives integer Current life count.
---@field timer integer Stage timer in frames.
---@field level_timer integer Level timer in frames.
---@field flags integer Stage flags bitmask.
---@field game_mode integer Current game mode (read-only).
---@field difficulty integer Current difficulty setting (read-only).
---@field player_index integer Index of the active player (read-only).
---@field respawn_x number Respawn X position in pixels.
---@field respawn_y number Respawn Y position in pixels.
---@field in_stage boolean Whether a stage is currently active (read-only).
---@field frame integer Current stage frame counter (read-only).
---@field warp_id integer Current warp ID (read-only).
---@field paused boolean Whether the stage is paused (read-only).
---@field has_boss boolean Whether the current stage has a boss (read-only).
---@field is_boss_act boolean Whether the current act is a boss act (read-only).
---@field special_key boolean Whether the special key has been collected.
---@field checkpoint integer Current checkpoint index (read-only).
---@field checkpoint_time integer Timer value at last checkpoint.
---@field jump_button integer Configured jump button mask (read-only).
---@field attack_button integer Configured attack button mask (read-only).
---@field trick_button integer Configured trick/tag button mask (read-only).
---@field state integer Engine stage state (`gStageData.stageState`: `3` = playing, `6` = cleared, `7` = game over, `9` = scripted boss intro/cutscene).
---@field water_y? integer Current dynamic water surface Y in pixels (write `nil` to clear).
---@field water_target_y? integer Target water surface Y in pixels.
---@field water_active boolean Whether a stage water task is active (read-only).
---@field gravity integer|"down"|"normal"|"up"|"flipped" Active stage gravity direction (`1` = down, `-1` = up).
---@field stage_id? string Active stage string ID (e.g. `"route_99.act_1"`, read-only).
---@field team_size? 1|2 Resolved team size (`1` = solo, `2` = duo) for the active gameplay stage (`nil` outside stages, read-only).
local Sa3Stage = {}

--- Warp to a stage by level ID or `(zone, act)`.
---@param level_or_zone integer
---@param act? integer
function Sa3Stage:warp(level_or_zone, act) end

--- Compute the level ID for a given `(zone, act)`.
---@param zone integer
---@param act integer
---@return integer
function Sa3Stage:level_id(zone, act) end

--- Add (or subtract) lives in the current stage, clamped to `[0, 99]`.
---@param delta integer
---@return integer lives Updated life count.
function Sa3Stage.add_lives(delta) end

--- Add (or subtract) rings in the current stage, clamping to `[0, 999]` and granting 1-ups per 100 rings in single player.
---@param delta integer
---@return integer rings Updated ring count.
function Sa3Stage.add_rings(delta) end

--- Return all water volume rectangles in the current stage.
---@return Sa3WaterRange[]
function Sa3Stage:water_ranges() end

--- Background picture layer options accepted by `sa3.stage.set_bg_layer_opts` and returned by `get_bg_layer_opts`.
---@class Sa3BgLayerOpts
---@field scale_mode? "gba_stretch"|"native"|"pixel_1x" `"gba_stretch"` (default) or `"native"`/`"pixel_1x"` for full-viewport rendering without 240x160 scaling.
---@field wrap_x? boolean Horizontal wrapping (default `true`; `false` clips outside bounds).
---@field wrap_y? boolean Vertical wrapping (default `true`; `false` clips outside bounds).
---@field clamp_left_x? boolean When `true` and `srcX < 0`, repeat leftmost 8px pattern (`srcX & 7`).
---@field wrap_width? integer Horizontal wrap period in pixels (`0..65535`; `0` = auto).
---@field wrap_height? integer Vertical wrap period in pixels (`0..65535`; `0` = auto).
---@field scroll_scale_x? number Horizontal parallax scroll multiplier (default `1.0`).
---@field scroll_scale_y? number Vertical parallax scroll multiplier (default `1.0`).
---@field scroll_x? integer|false Signed 32-bit horizontal scroll override, or `false` to clear.
---@field scroll_y? integer|false Signed 32-bit vertical scroll override, or `false` to clear.
---@field crop? Sa3BgLayerCrop|false Draw only the layer's pixels inside this rectangle, or `false` to clear.

--- A rectangle in a background layer's own pixels (after wrapping), used by `Sa3BgLayerOpts.crop`.
---@class Sa3BgLayerCrop
---@field x? integer Left edge (`0..65535`, default `0`).
---@field y? integer Top edge (`0..65535`, default `0`).
---@field width integer Width in pixels (`0..65535`).
---@field height integer Height in pixels (`0..65535`).

--- Check whether world position `(x, y)` is inside water.
---@param x number
---@param y number
---@return boolean
function Sa3Stage:is_water(x, y) end

--- Override runtime background picture layer options for hardware slot `bg_id` (`0..3`); pass `nil` to reset.
---@param bg_id integer Hardware BG slot (`0..3`).
---@param opts? Sa3BgLayerOpts?
function Sa3Stage.set_bg_layer_opts(bg_id, opts) end

--- Return the effective background picture layer options for hardware slot `bg_id` (`0..3`).
---@param bg_id integer Hardware BG slot (`0..3`).
---@return Sa3BgLayerOpts
function Sa3Stage.get_bg_layer_opts(bg_id) end

-- ============================================================================
-- Camera (sa3.camera)
-- ============================================================================

--- Resolved camera target snapshot returned by `sa3.camera.resolved_target`.
---@class Sa3CameraResolvedTarget
---@field x integer Target world X in pixels.
---@field y integer Target world Y in pixels.
---@field speed_x_q integer Target horizontal velocity in Q24.8.
---@field is_point boolean `true` when following a fixed point override rather than the player.
---@field shift_x integer Camera X lead shift in pixels.
---@field shift_y integer Camera Y lead shift in pixels.
---@field sprite_offset_y integer Target player's sprite Y offset.
---@field gravity_flipped boolean Whether the target player has inverted gravity.
---@field air_deadzone boolean Whether the vertical airborne deadzone applies.
---@field is_single_pak boolean `true` in Single-Pak multiplayer mode.

---@class Sa3Camera
---@field x number Camera X position in pixels.
---@field y number Camera Y position in pixels.
---@field min_x number Left camera bound in pixels.
---@field player_min_x integer|nil Left bound for the players only (they stop 12 px right of it), used when further right than `min_x`; nil when unset, reset on stage load.
---@field max_x number Right camera bound in pixels.
---@field min_y number Top camera bound in pixels.
---@field max_y number Bottom camera bound in pixels.
---@field zoom number Camera zoom factor.
---@field view_width integer Viewport width in pixels (read-only).
---@field view_height integer Viewport height in pixels (read-only).
---@field target? { x: number, y: number } Current camera target override, or `nil` (read-only).
---@field lock_x boolean Lock horizontal camera movement.
---@field lock_y boolean Lock vertical camera movement.
---@field shake_x number Current horizontal shake offset (read-only).
---@field shake_y number Current vertical shake offset (read-only).
---@field shift_x number Horizontal camera shift offset.
---@field shift_y number Vertical camera shift offset.
---@field dx number Horizontal camera delta this frame.
---@field dy number Vertical camera delta this frame.
---@field center_x number Camera viewport center X in world pixels (read-only).
---@field center_y number Camera viewport center Y in world pixels (read-only).
---@field active? string Active camera behavior ID (read-only).
---@field target_x integer Low-level target X (`gCameraState.targetX`).
---@field target_y integer Low-level target Y (`gCameraState.targetY`).
---@field speed_x_q integer Low-level horizontal camera speed in Q24.8 (`gCameraState.qMaxScrollSpeedX`).
---@field speed_y integer Low-level vertical camera speed (`gCameraState.maxScrollSpeedY`).
---@field deadzone_x integer Horizontal follow deadzone (`gCameraState.deadZoneX`).
---@field deadzone_y integer Vertical follow deadzone (`gCameraState.deadZoneY`).
---@field follow_delay integer Horizontal follow delay (`gCameraState.followPauseFrames`).
---@field look_offset_y integer Vertical look-up/down offset.
---@field vertical_offset integer Vertical camera offset (`gCameraState.easedSpriteOffsetY`).
---@field shake2_x integer Secondary horizontal shake offset (`gCameraState.postClampOffsetX`, read-only).
---@field shake2_y integer Secondary vertical shake offset (`gCameraState.postClampOffsetY`, read-only).
---@field wrap_offset integer Horizontal loop wrap offset (`gCameraState.wrapDeltaX`).
---@field cam_x_vel_avg integer Averaged horizontal camera velocity (`gCameraState.qLookAheadSpeedX`).
---@field lock_flags integer Low-level camera lock bitmask (`gCameraState.targetLockFlags`).
---@field view_center_x integer Live viewport half-width (`DISPLAY_CENTER_X`, read-only).
---@field view_center_y integer Live viewport half-height (`DISPLAY_CENTER_Y`, read-only).
---@field max_level_x integer Resolved stage width clamp in pixels (read-only).
---@field max_level_y integer Resolved stage height clamp in pixels (read-only).
---@field resolved_target Sa3CameraResolvedTarget Resolved follow target snapshot (read-only).
local Sa3Camera = {}

--- Add a camera behavior definition (load-time verb).
---@param id string
---@param def table
function Sa3Camera.add(id, def) end

--- Partially overwrite fields of a camera behavior (load-time verb).
---@param id string
---@param patch table
function Sa3Camera.overwrite(id, patch) end

--- Replace an existing camera behavior (load-time verb).
---@param id string
---@param def table
function Sa3Camera.replace(id, def) end

--- Disable an existing camera behavior (load-time verb).
---@param id string
function Sa3Camera.disable(id) end

--- Return a deep copy of a camera behavior definition, or `nil`.
---@param id string
---@return table?
function Sa3Camera.get(id) end

--- Return all active camera behavior IDs.
---@return string[]
function Sa3Camera.list() end

--- Return metadata for a camera behavior ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Camera.info(id) end

--- Switch the active camera behavior to `id` (e.g. `"default"`, `"multiplayer"`, or a custom behavior).
---@param id string
function Sa3Camera.set_active(id) end

--- Shake the camera for `frames` frames with given `strength` and optional `axis` (`"x"`, `"y"`, or `"both"`).
---@param frames integer
---@param strength? number
---@param axis? "x"|"y"|"both"
function Sa3Camera:shake(frames, strength, axis) end

--- Set a fixed world target `(x, y)` for the camera.
---@param x number
---@param y number
function Sa3Camera:set_target(x, y) end

--- Make the camera follow a player or `{ x, y }` target.
---@param target Sa3Player|{ x: number, y: number }
function Sa3Camera:follow(target) end

--- Clear any custom camera target override.
function Sa3Camera:clear_target() end

--- Immediately snap the camera to its target position.
function Sa3Camera:snap() end

--- Scroll bounds in world pixels.
---@return integer min_x, integer min_y, integer max_x, integer max_y
function Sa3Camera.bounds() end

--- The bounds the players are held in: `bounds()` with `player_min_x` as the left edge when set and further right.
---@return integer min_x, integer min_y, integer max_x, integer max_y
function Sa3Camera.player_bounds() end

-- ============================================================================
-- Save Data (`sa3.save` / `sa3.save_store`) — see `docs/types/sa3_save.lua`
-- ============================================================================

-- ============================================================================
-- HUD Drawing Canvas (passed to `hud_draw` hook)
-- ============================================================================

---@class Sa3Hud
---@field width integer Canvas width in pixels (read-only).
---@field height integer Canvas height in pixels (read-only).
---@field font_height integer Default built-in font height in pixels (read-only).
local Sa3Hud = {}

--- Pack RGB(A) components into a 32-bit colour integer.
---@param r integer
---@param g integer
---@param b integer
---@param a? integer
---@return integer
function Sa3Hud:rgb(r, g, b, a) end

--- Fill a solid rectangle.
---@param x integer
---@param y integer
---@param w integer
---@param h integer
---@param color Sa3Color
function Sa3Hud:fill_rect(x, y, w, h, color) end

--- Draw a 1px rectangle outline.
---@param x integer
---@param y integer
---@param w integer
---@param h integer
---@param color Sa3Color
function Sa3Hud:draw_rect(x, y, w, h, color) end

--- Draw a line segment.
---@param x0 integer
---@param y0 integer
---@param x1 integer
---@param y1 integer
---@param color Sa3Color
function Sa3Hud:draw_line(x0, y0, x1, y1, color) end

--- Draw a single pixel.
---@param x integer
---@param y integer
---@param color Sa3Color
function Sa3Hud:draw_pixel(x, y, color) end

--- Restrict subsequent drawing to the rectangle `(x, y, w, h)`.
---@param x integer
---@param y integer
---@param w integer
---@param h integer
function Sa3Hud:set_clip(x, y, w, h) end

--- Clear the active clip rectangle.
function Sa3Hud:clear_clip() end

--- Draw a loaded `Sa3Image`.
---@param img Sa3Image
---@param x integer
---@param y integer
---@param opts? table
function Sa3Hud:draw_image(img, x, y, opts) end

--- Draw a sprite animation frame directly onto the HUD.
---@param anim string
---@param x integer
---@param y integer
---@param opts? table
function Sa3Hud:draw_sprite(anim, x, y, opts) end

--- Draw text using the built-in or custom `Sa3Font`.
---@param x integer
---@param y integer
---@param text string
---@param color? Sa3Color
---@param opts? table
function Sa3Hud:draw_text(x, y, text, color, opts) end

--- Measure `(width, height)` of `text` in pixels.
---@param text string
---@param opts? table
---@return integer width
---@return integer height
function Sa3Hud:measure_text(text, opts) end

--- Return pixel width of `text`.
---@param text string
---@param opts? table
---@return integer
function Sa3Hud:text_width(text, opts) end

-- ============================================================================
-- UI Resources (sa3.ui)
-- ============================================================================

--- A loaded PNG/image resource returned by `sa3.ui.load_image`.
---@class Sa3Image
---@field width integer Image width in pixels (read-only).
---@field height integer Image height in pixels (read-only).

--- A loaded bitmap/sprite/game font returned by `sa3.ui.load_font` / `sprite_font` / `game_font`.
---@class Sa3Font
---@field height integer Glyph height in pixels (read-only).
---@field line_height integer Line advance height in pixels (read-only).
local Sa3Font = {}

--- Check whether the font contains a glyph for `ch`.
---@param ch string
---@return boolean
function Sa3Font:has(ch) end

---@class Sa3Ui
---@field font_height integer Default built-in font height in pixels (read-only).
local Sa3Ui = {}

--- Load an image from a mod-relative PNG path.
---@param path string
---@return Sa3Image
function Sa3Ui.load_image(path) end

--- Load a bitmap font from a mod-relative path.
---@param path string
---@param opts? table
---@return Sa3Font
function Sa3Ui.load_font(path, opts) end

--- Build a font from a sprite animation.
---@param anim string
---@param opts? table
---@return Sa3Font
function Sa3Ui.sprite_font(anim, opts) end

--- Retrieve a built-in game font (e.g. `"ascii"`).
---@param name? string
---@return Sa3Font
function Sa3Ui.game_font(name) end

--- Measure `(width, height)` of `text` in pixels.
---@param text string
---@param opts? table
---@return integer width
---@return integer height
function Sa3Ui.measure_text(text, opts) end

--- Return pixel width of `text`.
---@param text string
---@param opts? table
---@return integer
function Sa3Ui.text_width(text, opts) end

--- Open the native engine settings overlay menu (or pause config overlay when paused).
---@return boolean open
function Sa3Ui.open_engine_settings() end

--- Populate `"options.row*"` colour lists and PC options custom row pictures (`"options/display_row"`, `"options/mods_row"`).
function Sa3Ui.options_init_assets() end

--- Populate `"options.row15"` with the Sound Test ASCII font palette.
function Sa3Ui.options_fill_sound_test_pal() end

--- Bridge for embedded PC-port OverlayMenu tabs inside Options (`button_*`, `display_*`, `mods_*`, `set_slide_offset`).
---@param action "set_slide_offset"|"button_enter"|"button_exit"|"button_is_open"|"button_consume_exit"|"display_enter"|"display_exit"|"display_consume_exit"|"mods_enter"|"mods_exit"|"mods_consume_exit"
---@param arg? integer
---@return boolean?
function Sa3Ui.options_overlay(action, arg) end

--- Sound Test live ROM/mod song list & audio meter helper (`count`, `name`, `play`, `stop`, `is_playing`, `meter`).
---@param action "count"|"meter"|"name"|"play"|"stop"|"is_playing"
---@param index? integer
---@return any, boolean?
function Sa3Ui.sound_test(action, index) end

--- Save & language maintenance actions for Options & Name Entry (`delete_active`, `commit_name`, `sync_save`, `has_custom_languages`, `sync_lang_from_slot`, `advance_rng`).
---@param action "delete_active"|"commit_name"|"sync_save"|"has_custom_languages"|"sync_lang_from_slot"|"advance_rng"
---@param arg? integer
---@return boolean?
function Sa3Ui.options_save_action(action, arg) end

--- Resolve the Time Record character name sprite (`anim, variant, width, char_count`) for `char_idx` and `lang`.
---@param char_idx integer
---@param lang? integer
---@return integer? anim, integer? variant, integer width, integer char_count
function Sa3Ui.time_record_icon(char_idx, lang) end

--- Read current GBA hardware BG scroll registers `(x, y)` for `bg` (`0..3`).
---@param bg integer
---@return integer x, integer y
function Sa3Ui.gba_bg_scroll_get(bg) end

-- ============================================================================
-- Input (sa3.input)
-- ============================================================================

---@class Sa3Input
local Sa3Input = {}

--- Return whether key/button `key` is currently held.
---@param key string|integer
---@return boolean
function Sa3Input.held(key) end

--- Return whether key/button `key` was pressed this frame.
---@param key string|integer
---@return boolean
function Sa3Input.pressed(key) end

--- Return whether key/button `key` was released this frame.
---@param key string|integer
---@return boolean
function Sa3Input.released(key) end

--- Return whether key/button `key` triggered a key-repeat this frame.
---@param key string|integer
---@return boolean
function Sa3Input.repeated(key) end

--- Return the raw GBA key bitmask currently held.
---@return integer
function Sa3Input.keys() end

--- Return the GBA key bitmask for a logical game action (`"jump"`, `"attack"`, `"trick"` / `"tag"`).
---@param name "jump"|"attack"|"trick"|"tag"
---@return integer
function Sa3Input.game_keys(name) end

--- Query or bind a named input action.
---@param name string
---@param binding? string|integer|table
---@return any
function Sa3Input.action(name, binding) end

--- Return whether named action `name` is currently held.
---@param name string
---@return boolean
function Sa3Input.action_held(name) end

--- Return whether named action `name` was pressed this frame.
---@param name string
---@return boolean
function Sa3Input.action_pressed(name) end

--- Return whether named action `name` was released this frame.
---@param name string
---@return boolean
function Sa3Input.action_released(name) end

--- Acquire (`true`) or release (`false`) exclusive input capture for the current mod.
---@param enable boolean
---@return boolean acquired
function Sa3Input.capture(enable) end

--- Check whether input is currently captured, and if so by which mod ID.
---@return boolean captured
---@return string? owner_mod_id
function Sa3Input.is_captured() end

--- Inject GBA key bits `keys` for `frames` frames (`1..600`, default `1`).
---@param keys integer|string
---@param frames? integer
function Sa3Input.inject(keys, frames) end

-- ============================================================================
-- Audio & Music (sa3.audio, sa3.audio.music, sa3.audio.master)
-- ============================================================================

--- Definition table for a sound cue in `sa3.audio.add` / `cues/<id>.lua`.
---@class Sa3SoundDef
---@field file? string Mod-relative path to `.wav`, `.ogg`, `.flac`, or `.mp3`.
---@field same_as? string Alias another existing cue ID.
---@field kind? "sample"|"stream" Decode whole into RAM (`"sample"`) or stream from disk (`"stream"`).
---@field stream? boolean Shorthand for `kind = "stream"` (`true`) or `"sample"` (`false`).
---@field bus? string Target audio bus name (e.g. `"sfx"`, `"music"`, `"voice"`).
---@field volume? number Base volume multiplier (`0.0..2.0`).
---@field loop? boolean Whether the sound loops.
---@field loop_start? number Loop start point in seconds.
---@field loop_end? number Loop end point in seconds.
---@field loop_start_samples? integer Loop start point in PCM samples.
---@field loop_end_samples? integer Loop end point in PCM samples.
---@field speed_up? "tempo"|"stretch"|"none"|{ cue: string } Speed-shoes tempo handling: `"stretch"` preserves pitch via WSOLA time-stretch (default for vanilla music), `"tempo"` scales rate & pitch (default for mod streams), `"none"` keeps normal speed, or `{ cue = id }` crossfades to an alternate cue.
---@field priority? integer Voice stealing priority.
---@field max_instances? integer Maximum simultaneous instances.
---@field pitch_variance? number Random pitch variation range.

--- A playing sound handle returned by `sa3.audio.play`.
---@class Sa3AudioHandle
---@field volume number Playback volume multiplier.
---@field pan number Stereo pan (`-1.0..1.0`).
---@field pitch number Playback pitch/rate multiplier.
---@field playing boolean Whether the handle is currently playing (read-only).
---@field time number Current playback position in seconds (read-only).
---@field cue string Cue ID being played (read-only).
local Sa3AudioHandle = {}

--- Stop this sound instance, optionally fading out over `fade_sec` seconds.
---@param fade_sec? number
function Sa3AudioHandle:stop(fade_sec) end

--- Pause this sound instance.
function Sa3AudioHandle:pause() end

--- Resume this paused sound instance.
function Sa3AudioHandle:resume() end

--- An audio mixer bus returned by `sa3.audio.bus(name)` or `sa3.audio.master`.
---@class Sa3AudioBus
---@field volume number Bus volume multiplier (`0.0..2.0`).
---@field muted boolean Whether the bus is muted.
---@field name string Bus name (read-only).

--- Music controller at `sa3.audio.music`.
---@class Sa3AudioMusic
---@field tempo number Playback tempo multiplier.
---@field volume number Music volume multiplier.
---@field position number Current playback position in seconds (read-only).
---@field speed number Current speed multiplier (read-only).
---@field paused boolean Whether music is paused (read-only).
---@field depth integer Music stack depth from `push`/`pop` (read-only).
local Sa3AudioMusic = {}

--- Play a music cue or song ID.
---@param cue string|integer
---@param opts? { restart?: boolean, fade?: number }
function Sa3AudioMusic.play(cue, opts) end

--- Stop the current music track.
---@param fade_sec? number
function Sa3AudioMusic.stop(fade_sec) end

--- Return the current music cue ID, or `nil`.
---@return string?
function Sa3AudioMusic.current() end

--- Pause the current music track.
function Sa3AudioMusic.pause() end

--- Resume the paused music track.
function Sa3AudioMusic.resume() end

--- Push the current music track onto the stack and play `cue`.
---@param cue string|integer
---@param opts? table
function Sa3AudioMusic.push(cue, opts) end

--- Pop and resume the previously pushed music track.
---@param fade_sec? number
function Sa3AudioMusic.pop(fade_sec) end

--- Stage music, boss music & jingle cue routing at `sa3.audio.stage`.
---@alias Sa3StageJingle "drowning"|"invincibility"|"one_up"|"act_clear"|"act_clear_gold"|"boss_clear"|"boss_clear_gold"

---@class Sa3AudioStageCues
---@field music? string|false
---@field boss_music? string|false
---@field boss_pinch_music? string|false
---@field drowning? string|false
---@field invincibility? string|false
---@field one_up? string|false
---@field act_clear? string|false
---@field act_clear_gold? string|false
---@field boss_clear? string|false
---@field boss_clear_gold? string|false

---@class Sa3AudioStage
local Sa3AudioStage = {}

--- Register stage music, boss music, and jingle cues for `stage_id`.
---@param stage_id string
---@param cues Sa3AudioStageCues
function Sa3AudioStage.set_cues(stage_id, cues) end

--- Return registered stage audio cues for `stage_id`, or `nil`.
---@param stage_id string
---@return Sa3AudioStageCues?
function Sa3AudioStage.get_cues(stage_id) end

--- Set (or clear with `nil`) the active stage audio routing ID.
---@param stage_id? string
function Sa3AudioStage.set_active(stage_id) end

--- Return the active stage audio routing ID, or `nil`.
---@return string?
function Sa3AudioStage.active() end

--- Return the active stage's music cue name, `false` (silenced), or `nil`.
---@return string|false|nil
function Sa3AudioStage.music() end

--- Return the active stage's boss (or pinch boss) music cue name, `false` (silenced), or `nil`.
---@param pinch? boolean
---@return string|false|nil
function Sa3AudioStage.boss_music(pinch) end

--- Return the active stage's cue for jingle `name`, `false` (silenced), or `nil`.
---@param name Sa3StageJingle
---@return string|false|nil
function Sa3AudioStage.jingle(name) end

--- Play the active stage's boss (or pinch boss) music cue.
---@param pinch? boolean
---@return boolean started
function Sa3AudioStage.play_boss_music(pinch) end

--- Play the active stage's jingle `name`.
---@param name Sa3StageJingle
---@return boolean started
function Sa3AudioStage.play_jingle(name) end

---@class Sa3Audio
---@field master Sa3AudioBus Master audio bus.
---@field music Sa3AudioMusic Music playback & stack controller.
---@field stage Sa3AudioStage Per-stage music, boss music & jingle cue routing.
local Sa3Audio = {}

--- Add a new sound cue (load-time verb).
---@param id string
---@param def Sa3SoundDef|string
function Sa3Audio.add(id, def) end

--- Partially overwrite fields of an existing sound cue (load-time verb).
---@param id string
---@param patch table
function Sa3Audio.overwrite(id, patch) end

--- Replace an existing sound cue (load-time verb).
---@param id string
---@param def Sa3SoundDef|string
function Sa3Audio.replace(id, def) end

--- Disable an existing sound cue (load-time verb).
---@param id string
function Sa3Audio.disable(id) end

--- Return a deep copy of a sound cue's definition, or `nil`.
---@param id string
---@return Sa3SoundDef?
function Sa3Audio.get(id) end

--- Return a list of all active sound cue IDs.
---@return string[]
function Sa3Audio.list() end

--- Return metadata and sound diagnostics for a cue ID.
---@param id string
---@return Sa3ContentInfo?
function Sa3Audio.info(id) end

--- Play a GBA m4a song by numeric ID.
---@param song_id integer
---@param player_idx? integer
function Sa3Audio.play_song(song_id, player_idx) end

--- Stop a GBA m4a song by numeric ID.
---@param song_id integer
function Sa3Audio.stop_song(song_id) end

--- Stop all playing sounds and songs.
function Sa3Audio.stop_all() end

--- Play a sound cue by string ID or numeric song ID.
---@param cue string|integer
---@param opts? { volume?: number, pan?: number, pitch?: number, bus?: string, loop?: boolean, position?: number }
---@return Sa3AudioHandle?
function Sa3Audio.play(cue, opts) end

--- Stop all instances of a cue, bus, or `"master"`.
---@param target string|integer
---@param fade_sec? number
function Sa3Audio.stop(target, fade_sec) end

--- Check whether a cue ID or numeric song ID is currently playing.
---@param cue string|integer
---@return boolean
function Sa3Audio.is_playing(cue) end

--- Retrieve a named audio bus (e.g. `"master"`, `"sfx"`, `"music"`, `"voice"`).
---@param name string
---@return Sa3AudioBus
function Sa3Audio.bus(name) end

--- Return current sample audio memory usage `{ used, limit }` in bytes.
---@return { used: integer, limit: integer }
function Sa3Audio.memory() end

-- ============================================================================
-- Persistent Per-Mod Storage (sa3.storage)
-- ============================================================================

---@class Sa3Storage
local Sa3Storage = {}

--- Read a stored value for `key` (or `nil` if unset).
---@param key string
---@return any
function Sa3Storage.get(key) end

--- Set a stored value for `key`.
---@param key string
---@param value any
function Sa3Storage.set(key, value) end

--- Flush this mod's storage to disk.
---@return boolean
function Sa3Storage.save() end

-- ============================================================================
-- Mods & Console (sa3.mods, sa3.console)
-- ============================================================================

---@class Sa3Mods
local Sa3Mods = {}

--- Return metadata for all discovered mods in load order.
---@return Sa3ModInfo[]
function Sa3Mods.list() end

--- Return metadata for a specific mod ID, or `nil`.
---@param id string
---@return Sa3ModInfo?
function Sa3Mods.get(id) end

--- Return whether `id` is enabled and loaded cleanly.
---@param id string
---@return boolean
function Sa3Mods.is_loaded(id) end

--- Return execution stats for `id` (defaults to the calling mod).
---@param id? string
---@return Sa3ModStats?
function Sa3Mods.stats(id) end

---@class Sa3Console
local Sa3Console = {}

--- Log a debug-level message to the mod console.
---@param ... any
function Sa3Console.debug(...) end

--- Log an info-level message to the mod console.
---@param ... any
function Sa3Console.info(...) end

--- Log a warning-level message to the mod console.
---@param ... any
function Sa3Console.warn(...) end

--- Log an error-level message to the mod console.
---@param ... any
function Sa3Console.error(...) end

--- Toggle the in-game mod console overlay.
function Sa3Console.toggle() end

--- Return whether the in-game mod console overlay is open.
---@return boolean
function Sa3Console.is_open() end

-- ============================================================================
-- Engine Constants (sa3.constants)
-- ============================================================================

---@class Sa3Constants
---@field BUTTON_A integer
---@field BUTTON_B integer
---@field BUTTON_SELECT integer
---@field BUTTON_START integer
---@field BUTTON_RIGHT integer
---@field BUTTON_LEFT integer
---@field BUTTON_UP integer
---@field BUTTON_DOWN integer
---@field BUTTON_R integer
---@field BUTTON_L integer
---@field CHARACTER_SONIC integer
---@field CHARACTER_CREAM integer
---@field CHARACTER_TAILS integer
---@field CHARACTER_KNUCKLES integer
---@field CHARACTER_AMY integer
---@field NUM_CHARACTERS integer
---@field MOVESTATE_FACING_LEFT integer
---@field MOVESTATE_IN_AIR integer
---@field MOVESTATE_JUMPING integer
---@field MOVESTATE_DEAD integer
---@field MOVESTATE_GRAVITY_SWITCHED integer
---@field MOVESTATE_GRINDING integer
---@field MOVESTATE_IGNORE_INPUT integer
---@field MOVESTATE_TAG_ACTION_CHARGING integer
---@field MOVESTATE_TAG_ACTION_CHARGED integer
---@field ITEM_ONE_UP integer
---@field ITEM_RINGS_5 integer
---@field ITEM_RINGS_10 integer
---@field ITEM_RINGS_RANDOM integer
---@field ITEM_SPEED_UP integer
---@field ITEM_INVINCIBILITY integer
---@field ITEM_SHIELD integer
---@field ITEM_MAGNET_SHIELD integer
---@field ZONE_1 integer
---@field ZONE_2 integer
---@field ZONE_3 integer
---@field ZONE_4 integer
---@field ZONE_5 integer
---@field ZONE_6 integer
---@field ZONE_7 integer
---@field ZONE_FINAL integer
---@field ZONE_EXTRA integer
---@field ACT_HUB integer
---@field ACT_1 integer
---@field ACT_2 integer
---@field ACT_3 integer
---@field ACT_BOSS integer
---@field ACT_BONUS_CAPSULE integer
---@field ACT_BONUS_ENEMIES integer
---@field NUM_COURSE_ZONES integer
---@field CHAO_ALL integer
---@field EMERALDS_ALL integer
---@field MAX_PLAYERS integer

-- ============================================================================
-- Root `sa3` Global Table
-- ============================================================================

---@class Sa3
---@field api_version integer Current modding API version.
---@field none userdata Sentinel value used with `.overwrite()` to delete a field.
---@field stage Sa3Stage Active stage state & helpers.
---@field camera Sa3Camera Active camera state & helpers.
---@field save Sa3Save Active save file & sidecar state.
---@field ui Sa3Ui UI resource loaders & text measurement.
---@field input Sa3Input Keyboard/gamepad & action input queries.
---@field storage Sa3Storage Per-mod persistent key-value storage.
---@field audio Sa3Audio Sound cue registry, playback & music stack.
---@field assets Sa3Assets Low-level asset replacement & inspection.
---@field constants Sa3Constants Engine bitmask & enum constants.
---@field mods Sa3Mods Loaded mod inspection & profiling stats.
---@field console Sa3Console In-game mod console logging & visibility.
---@field sprites Sa3Sprites Runtime sprite spawning & lookup.
---@field animations Sa3Animations Sprite animation registry.
---@field colors Sa3Colors Colour list (palette) registry & live updates.
---@field looks Sa3Looks Colour effect (look) registry.
---@field characters Sa3Characters Playable character registry.
---@field moves Sa3Moves Player move/state registry (also callable as `sa3.moves()`).
---@field int Sa3Int Exact 32-bit GBA integer, fixed-point & trig helpers.
---@field terrain Sa3Terrain Stage terrain sensor probes.
---@field partner_ai Sa3PartnerAiRegistry Partner AI behaviour registry.
---@field companions Sa3CompanionsRegistry Companion entity registry.
sa3 = {}

--- Register an event hook callback (e.g. `"frame"`, `"stage_init"`, `"hud_draw"`, `"player_hurt"`).
---@param event string
---@param fn fun(...: any): any
function sa3.on(event, fn) end

--- Log one or more values to the mod console and stderr.
---@param ... any
function sa3.log(...) end

--- Return the calling mod's string ID.
---@return string
function sa3.mod_id() end

--- Return the `Sa3Player` proxy for player index `index` (`0` = leader, `1` = partner), or `nil` if inactive.
---@param index? integer Defaults to `0`.
---@return Sa3Player?
function sa3.player(index) end

--- Pack RGB(A) components (`0..255`) into a 32-bit colour integer.
---@param r integer
---@param g integer
---@param b integer
---@param a? integer
---@return integer
function sa3.rgb(r, g, b, a) end

--- Return the current game screen name (e.g. `"title"`, `"hub"`, `"stage"`).
---@return string
function sa3.screen() end

--- Schedule `fn` to run once after `frames` frames. Returns a timer handle.
---@param frames integer
---@param fn fun()
---@return integer handle
function sa3.after(frames, fn) end

--- Schedule `fn` to run repeatedly every `frames` frames. Returns a timer handle.
---@param frames integer
---@param fn fun()
---@return integer handle
function sa3.every(frames, fn) end

--- Cancel a timer or coroutine handle returned by `sa3.after`, `sa3.every`, or `sa3.spawn`.
---@param handle integer
function sa3.cancel(handle) end

--- Spawn a coroutine task managed by the engine frame loop.
---@param fn fun()
---@return integer handle
function sa3.spawn(fn) end

--- Yield the current `sa3.spawn` coroutine for `frames` frames (default `1`).
---@param frames? integer
function sa3.wait(frames) end

--- Export a table or function from the calling mod for other mods to `sa3.import`.
---@param value any
function sa3.export(value) end

--- Import the value exported by another mod `mod_id` (or `nil` if none).
---@param mod_id string
---@return any
function sa3.import(mod_id) end
