---@meta
--- Sonic Advance 3 Lua Modding API — Phases 3E–7 Game Content Registries & Runtime APIs.
--- Covers: sa3.screens, sa3.stages, sa3.objects, sa3.collision, sa3.rng, sa3.mp,
--- sa3.enemies, sa3.projectiles, sa3.bosses, sa3.worlds, sa3.hubs, sa3.cutscenes,
--- sa3.campaigns, sa3.endings, sa3.credits, sa3.save_store, sa3.rules, sa3.items,
--- sa3.collectibles, sa3.special_stage, sa3.bonus_games, sa3.mp_modes,
--- sa3.notifications, sa3.strings, sa3.mods.get(id).hash, and Step 3H character hooks.

-- ============================================================================
-- Core Extensions (Phase 3G/3H/7)
-- ============================================================================

---@class Sa3ModInfo
---@field hash? string Lazy/cached SHA-256 deterministic content hash of the mod folder or `.zip` archive.

---@class Sa3CharacterLimbDef
---@field slot string Animation slot name on the character.
---@field follow? "velocity"|"ground_angle"|"fixed" Limb orientation/follow mode.
---@field offset_x? integer Horizontal offset in pixels (flipped with facing).
---@field offset_y? integer Vertical offset in pixels (flipped with gravity).
---@field oam_order_offset? integer Relative OAM priority offset.
---@field show_always? boolean If true, drawn in every player state.
---@field show_on? string[] Animation slot names where this limb is shown.

---@class Sa3CharacterLooks
---@field hit_flash? string|table|false Step 3F: hit-flash look override.

---@class Sa3CharacterDef
---@field limbs? Sa3CharacterLimbDef[] Step 3G: arbitrary character limbs/attachments.
---@field special_stage? { tornado_anims?: (string|integer)[], hud_icon?: string } Step 3F: special stage character art.
---@field on_hurt? fun(player: Sa3Player, source?: any): boolean? Step 3H: called when hit with rings.
---@field on_death? fun(player: Sa3Player, cause?: string): boolean? Step 3H: called on death.
---@field on_ring_gain? fun(player: Sa3Player, amount: integer) Step 3H: called when gaining rings.
---@field on_ring_loss? fun(player: Sa3Player, lost: integer) Step 3H: called when losing rings.
---@field on_stage_clear? fun(player: Sa3Player, stage_id: string, time_frames: integer) Step 3H: called on stage clear.

---@class Sa3Characters
---@field is_unlocked fun(id: string): boolean Step 3E/3H: whether a character is unlocked in the current save.
---@field team_info fun(leader_id: string, partner_id: string, lang?: string): { team_type?: string, team_name?: string, team_description?: string, team_banner?: { anim_name: string, variant: integer } } Step 3E/i18n: resolved localized team banner info.
---@field play_sound fun(id: string, event: string): boolean Step 3E: play a character's select/announcer sound event.

---@class Sa3Audio
---@field play_ambient fun(cue: string, opts?: table): Sa3AudioHandle? Step 4C: start a looping ambient stage sound.
---@field play_positional fun(cue: string, x: number, y: number, opts?: table): Sa3AudioHandle? Step 4C: start a positional looping stage sound.
---@field stage_loop_count fun(): integer Step 4C: active stage ambient/positional loop count.
---@field stop_stage_loops fun() Step 4C: stop all active stage ambient/positional loops.

---@class Sa3AudioHandle
---@field positional boolean Step 4C: whether this handle is positional.
---@field x number Step 4C: world X coordinate in pixels.
---@field y number Step 4C: world Y coordinate in pixels.
---@field spatial_gain number Step 4C: computed spatial attenuation gain.
---@field spatial_pan number Step 4C: computed spatial stereo pan (`-1.0 .. 1.0`).
---@field get_position fun(self: Sa3AudioHandle): number, number Step 4C: get world `(x, y)` position.
---@field set_position fun(self: Sa3AudioHandle, x: number, y: number) Step 4C: update world `(x, y)` position.
---@field set_range fun(self: Sa3AudioHandle, min_dist: number, max_dist: number) Step 4C: update spatial falloff range.

-- ============================================================================
-- Screens (Step 3E / 3F / 5D / 6D2)
-- ============================================================================

--- Options accepted by `ctx:draw_gba_sprite(anim, variant, x, y, opts)`.
---@class Sa3ScreenGbaSpriteOpts
---@field key? string|integer Cache key so the sprite preserves animation state across frames.
---@field oam_flags? integer Raw GBA OAM flags (`SPRITE_OAM_ORDER_BITS(n)`).
---@field frame_flags? integer Raw GBA sprite `frameFlags`.
---@field flip_h? boolean Horizontal flip.
---@field flip_v? boolean Vertical flip.
---@field priority? integer GBA BG priority (`0..3`).
---@field colors? string|false Colour list ID override, or `false` to clear.
---@field look? string|false Look ID override (`"grey"` applies locked-character grey palette), or `false` to clear.
---@field anim_speed? integer Raw Q4.4 animation speed (`16` = 1.0x).
---@field static_frame? boolean When `true`, skip advancing animation once cached.

---@class Sa3ScreenContext
---@field id string Registered screen ID (read-only).
---@field valid boolean `true` while this screen instance is open (read-only).
---@field state table Per-instance mutable state table.
---@field config table Screen definition table copy (including overwritable layout/tunables).
---@field def table Alias for `config` in screen definitions.
---@field params? table Parameters passed to `sa3.screens.open(id, params)` (or C entry shim).
---@field menu_pillarbox boolean `true` when non-gameplay menus render pillarboxed at 3:2 inside the window (read-only).
---@field close fun(self: Sa3ScreenContext, transition?: "none"|"title"|"main_menu"|"hub_warp"|"story_cancel"|"factory_cancel"|"coop_cancel"|"time_attack_cancel"|"options"|"game_intro"|"time_attack_stage"|"character_select"|"mp_multipak"|"mp_singlepak", arg1?: integer, arg2?: integer, arg3?: boolean|integer) Close this screen with optional engine transition.
---@field viewport fun(self: Sa3ScreenContext): integer, integer, integer, integer Return live viewport dimensions `(w, h, cx, cy)`.
---@field set_win fun(self: Sa3ScreenContext, win_idx: integer, x0: integer, x1: integer, y0: integer, y1: integer, winin?: integer, winout?: integer) Configure GBA hardware window 0 or 1 bounds (`0..65535`) and optional `WININ`/`WINOUT` masks.
---@field stop_all_audio fun(self: Sa3ScreenContext) Stop all active game audio (`m4aMPlayAllStop`).
---@field team_chars fun(self: Sa3ScreenContext): string, string, integer, integer Return `(leader_id, partner_id, leader_slot, partner_slot)` for the active team.
---@field set_dispcnt fun(self: Sa3ScreenContext, val: integer)
---@field get_dispcnt fun(self: Sa3ScreenContext): integer
---@field set_bgcnt fun(self: Sa3ScreenContext, bg: integer, val: integer)
---@field bg_load_tilemap fun(self: Sa3ScreenContext, bg: integer, tilemap_id: integer, tiles_off?: integer, map_off?: integer, flags?: integer, tiles_x?: integer, tiles_y?: integer)
---@field bg_clear_tilemap fun(self: Sa3ScreenContext, bg: integer, fill_tile?: integer, rows?: integer)
---@field bg_set_affine fun(self: Sa3ScreenContext, bg: integer, pa: integer, pb: integer, pc: integer, pd: integer, x: integer, y: integer)
---@field bg_set_affine_gba fun(self: Sa3ScreenContext, bg: integer, angle: integer, scale_x: integer, scale_y: integer, cx: integer, cy: integer, sx: integer, sy: integer)
---@field bg_scroll fun(self: Sa3ScreenContext, bg: integer, x: integer, y: integer)
---@field draw_gba_sprite fun(self: Sa3ScreenContext, anim: string|integer, variant: integer, x: integer, y: integer, opts?: Sa3ScreenGbaSpriteOpts): boolean
---@field set_palette_row fun(self: Sa3ScreenContext, is_obj: boolean, row: integer, color_name: string)
---@field set_bg_color fun(self: Sa3ScreenContext, idx: integer, color555: integer)
---@field set_blend fun(self: Sa3ScreenContext, bldcnt: integer, bldalpha?: integer, bldy?: integer)
---@field set_hblank_copy fun(self: Sa3ScreenContext, target: "bldalpha"|"win0h"|"bg2hofs"|"bg1hofs"|"bg0hofs", values: integer[]) Arm per-scanline HBlank DMA copy to a hardware register (`"win0h"` unpacks 16-bit `(left<<8)|right` values into `winreg_t` `WIN_RANGE`).
---@field clear_hblank_copy fun(self: Sa3ScreenContext) Disarm per-scanline HBlank DMA copy.
---@field draw_bg_sprite fun(self: Sa3ScreenContext, anim: string|integer, variant?: integer, x: integer, y: integer, bg?: integer, vram_off?: integer, frame_flags?: integer): boolean Render a sprite into BG tilemap VRAM (`BgAnim_StepSprite`).
---@field notif_begin fun(self: Sa3ScreenContext, slot: 0|1, text_id: integer, x: integer, y: integer) Start typing a notification string (`tables/notifications/<lang>.lua`, 0-based id) at a screen position.
---@field notif_step fun(self: Sa3ScreenContext, slot?: 0|1): boolean Type on by one frame; `true` once the string has ended.
---@field notif_draw fun(self: Sa3ScreenContext, slot?: 0|1, scroll_x?: integer, scroll_y?: integer) Draw what is typed so far, first moving it by the scroll (pixels this frame).
---@field notif_clear fun(self: Sa3ScreenContext, slot?: 0|1) Remove the typed text.
---@field confirm_team fun(self: Sa3ScreenContext, leader_id: string, partner_id: string, transition?: "none"|"mp"|"factory"|"coop_map"|"opening"|"time_records"|"main_menu"|"map")

---@class Sa3ScreenDef
---@field layout? table Overwritable layout/position table.
---@field sounds? table<string, string|false> Named sound cues.
---@field tunables? table Overwritable numeric tunables.
---@field init? fun(ctx: Sa3ScreenContext, params?: table)
---@field update? fun(ctx: Sa3ScreenContext)
---@field draw? fun(ctx: Sa3ScreenContext, hud?: Sa3Hud)
---@field destroy? fun(ctx: Sa3ScreenContext)

---@class Sa3Screens
---@field add fun(id: string, def: Sa3ScreenDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3ScreenDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3ScreenDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field open fun(id: string, params?: table, priority?: integer): boolean
---@field close fun(id: string)
---@field is_open fun(id: string): boolean Return `true` if screen `id` is currently open.

--- Managed HUD sprite handle returned by `sa3.ui.hud_sprite(...)`.
---@class Sa3HudSprite
---@field set fun(self: Sa3HudSprite, anim: string|integer, variant?: integer, oam_order?: integer)
---@field set_pos fun(self: Sa3HudSprite, x: integer, y: integer)
---@field set_speed fun(self: Sa3HudSprite, speed: integer)
---@field get_speed fun(self: Sa3HudSprite): integer
---@field set_frame_flags fun(self: Sa3HudSprite, flags: integer)
---@field update fun(self: Sa3HudSprite): boolean
---@field reset fun(self: Sa3HudSprite)
---@field draw fun(self: Sa3HudSprite)

--- Screen fade controller returned by `sa3.ui.fade_new(...)`.
---@class Sa3ScreenFade
---@field update fun(self: Sa3ScreenFade): boolean
---@field reset fun(self: Sa3ScreenFade)

---@class Sa3Ui
---@field begin_hud_pass fun()
---@field end_hud_pass fun()
---@field hud_sprite fun(anim: string|integer, variant?: integer, opts?: table): Sa3HudSprite
---@field draw_sprite_hud fun(anim: string|integer, variant: integer, x: integer, y: integer, opts?: table)
---@field fade_new fun(opts?: table): Sa3ScreenFade
---@field host_fade_update fun(): boolean
---@field set_dispcnt_bits fun(set_mask: integer, clear_mask?: integer)
---@field set_win fun(win0h: integer, win0v: integer, winin: integer, winout: integer)
---@field set_bld fun(bldcnt: integer, bldalpha?: integer, bldy?: integer)
---@field set_bg_palette0 fun(color555: integer)
---@field play_sfx_id fun(song_id: integer)

---@class Sa3Stage
---@field hud_state fun(): table Return live HUD snapshot (`rings`, `lives`, `timer`, `chao_count`, `special_keys`, `emerald_collected`, `mp_players`, etc.).
---@field results_state fun(p1_char?: integer, p2_char?: integer): table Return live Stage Clear Results snapshot.
---@field results_finish fun(action?: "act_clear"|"boss_clear"|"set_hud_hidden", val?: integer) Signal the C host that the Lua Results screen has completed, start the post-boss clear banner (`"boss_clear"` -> `BossClear_Create`), or pass `("set_hud_hidden", val)` to update `gStageData.hudHidden`.

-- ============================================================================
-- Stages & Stage Effects (Step 4A-1 / 4A-2)
-- ============================================================================

---@class Sa3StageDef
---@field name? string Display name.
---@field map? string Path to Tiled `.tmj` map file (or vanilla stage id).
---@field tileset? string Path to tileset `.png`.
---@field music? string Background music cue name.
---@field boss_music? string Boss music cue name.
---@field is_hub? boolean Whether this stage is a hub (disables timer/ring-loss death).
---@field team_size? 1|2 Optional stage-level team size override.
---@field on_load? fun(stage: Sa3Stage)
---@field on_update? fun(stage: Sa3Stage)
---@field on_bg_scroll? fun(stage: Sa3Stage, cam_x: number, cam_y: number)
---@field on_draw_bg? fun(stage: Sa3Stage, hud: table)
---@field on_draw_fg? fun(stage: Sa3Stage, hud: table)
---@field on_unload? fun(stage: Sa3Stage)

---@class Sa3Stages
---@field add fun(id: string, def: Sa3StageDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3StageDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3StageDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?

--- Stage tile descriptor returned by `sa3.tiles.get_tile` and `sa3.tiles.get_chunk_tiles`.
---@class Sa3TileInfo
---@field tile integer Visual tile index.
---@field flip_x boolean Horizontal flip bit.
---@field flip_y boolean Vertical flip bit.
---@field palette integer 4bpp palette bank (`0..15`).
---@field coll_tile integer Collision tile index.
---@field flags? integer Collision tile flags (present on `get_tile`).
---@field angle? integer Collision tile surface angle (present on `get_tile`).
---@field chunk_id? integer Owning metatile chunk ID (present on `get_tile`).

--- Collision tile shape returned by `sa3.tiles.get_tile_collision`.
---@class Sa3TileCollisionInfo
---@field heights integer[] 8 column heights (`-8..8`).
---@field angle integer Surface rotation angle (`0..255`).
---@field flags integer Tile collision flags.

--- Runtime copy-on-write stage tilemap & collision editor (`sa3.tiles`).
---@class Sa3Tiles
---@field map_size fun(): integer, integer, integer, integer Return `(chunks_x, chunks_y, tile_width, tiles_per_chunk_axis)`.
---@field chunk_count fun(): integer Return total metatile chunk count in the active stage.
---@field get_chunk fun(layer: integer|"hi"|"lo"|"fg"|"bg", cx: integer, cy: integer): integer? Return chunk ID at `(cx, cy)`.
---@field set_chunk fun(layer: integer|"hi"|"lo"|"fg"|"bg", cx: integer, cy: integer, chunk_id: integer) Replace chunk ID at `(cx, cy)`.
---@field get_tile fun(layer: integer|"hi"|"lo"|"fg"|"bg", tx: integer, ty: integer): Sa3TileInfo? Return tile info at `(tx, ty)`.
---@field set_tile fun(layer: integer|"hi"|"lo"|"fg"|"bg", tx: integer, ty: integer, spec: table|integer): integer Mutate tile `(tx, ty)` (cloning shared chunk on write) and return the chunk ID.
---@field get_chunk_tiles fun(chunk_id: integer): Sa3TileInfo[]? Return all tiles belonging to `chunk_id`.
---@field create_chunk fun(tiles: (table|integer)[], base_chunk_id?: integer): integer Allocate a new metatile chunk and return its ID.
---@field get_tile_collision fun(coll_tile: integer): Sa3TileCollisionInfo? Inspect collision heightmap, angle, and flags for `coll_tile`.

--- Stage effects definition table (`stage_fx/*.lua` or `sa3.stage_fx.add`).
---@class Sa3StageFxDef
---@field on_load? fun(ctx: table)
---@field on_update? fun(ctx: table)
---@field on_bg_scroll? fun(cam_x: integer, cam_y: integer, ctx: table)
---@field on_draw_bg? fun(hud: Sa3Hud, ctx: table)
---@field on_draw_fg? fun(hud: Sa3Hud, ctx: table)
---@field on_unload? fun(ctx: table)
---@field on_palette_init? fun(slot: integer, ctx: table)
---@field on_palette_update? fun(slot: integer, ctx: table)
---@field on_water_init? fun(stage_id: string, level: integer)

--- Stage background, HBlank, palette, water & gravity runtime API (`sa3.stage_fx`).
---@class Sa3StageFx : Sa3GenericRegistry
---@field add fun(id: string, def: Sa3StageFxDef)
---@field replace fun(id: string, def: Sa3StageFxDef)
---@field get fun(id: string): Sa3StageFxDef?
---@field set_bg_scroll fun(bg: integer|"bg0"|"bg1"|"fg"|"bg"|"hi"|"lo"|"stage_fg"|"stage_bg", x: integer, y: integer)
---@field get_bg_scroll fun(bg: integer|"bg0"|"bg1"|"fg"|"bg"|"hi"|"lo"|"stage_fg"|"stage_bg"): integer, integer
---@field set_bg_regs fun(bg: integer|"bg0"|"bg1"|"fg"|"bg"|"hi"|"lo"|"stage_fg"|"stage_bg", opts: { charbase?: integer, screenbase?: integer, clear_screenbase?: boolean, target_tiles_x?: integer, target_tiles_y?: integer, flags?: integer, bgcnt?: integer, tilemap_id?: integer, draw?: boolean })
---@field update_bg_anim_tiles fun(bg: integer|"bg0"|"bg1"|"fg"|"bg"|"hi"|"lo"|"stage_fg"|"stage_bg")
---@field set_parallax_mask fun(mask: integer)
---@field get_parallax_mask fun(): integer
---@field set_disp_cnt_mask fun(bits: integer, replace?: boolean)
---@field set_dispcnt_bits fun(set_mask?: integer, clear_mask?: integer) Set and/or clear raw `gDisplayControl` bits (e.g. `WIN0_ON`/`BG0_ON`).
---@field get_dispcnt fun(): integer Return current `gDisplayControl` bitmask.
---@field set_win fun(win_idx: 0|1, x0: number, x1: number, y0: number, y1: number, winin?: integer, winout?: integer) Configure hardware window 0 or 1 bounds (`0..65535`) and optional `WININ`/`WINOUT` masks.
---@field clear_win fun(clear_dispcnt?: boolean|integer) Clear hardware window registers and optionally clear `DISPCNT` window/mask bits (defaults to `WIN0_ON | WIN1_ON`).
---@field set_blend fun(bldcnt: integer, bldalpha?: integer, bldy?: integer) Configure hardware blend registers (`gBlendRegs`).
---@field get_blend fun(): integer, integer, integer Return `(bldCnt, bldAlpha, fadeAmount)`.
---@field clear_blend fun() Zero all hardware blend registers (`gBlendRegs`).
---@field set_hblank fun(target: "bg0_x"|"bg0_y"|"bg1_x"|"bg1_y"|"bg2_x"|"bg2_y"|"bg3_x"|"bg3_y"|"win0_h"|"win1_h", values: (integer|{ [1]: number, [2]: number })[]) Arm HBlank copy (`"win0_h"`/`"win1_h"` accept `{left, right}` pairs or `WIN_RANGE` integers, clearing unused rows to `0`).
---@field get_hblank_lines fun(bg: integer|"bg0"|"bg1"|"fg"|"bg"|"hi"|"lo"|"stage_fg"|"stage_bg"): integer
---@field clear_hblank fun()
---@field set_bg_color fun(idx: integer, color: integer|string)
---@field get_bg_color fun(idx: integer): integer
---@field copy_bg_palette fun(offset: integer, colors: (integer|string)[], force_masked?: boolean)
---@field apply_bg_color_list fun(offset: integer, color_list_name: string)
---@field get_pal_anim_data fun(slot: integer): { offset: integer, length: integer, frames: { delay: integer, colors: integer[] }[] }[]
---@field set_player_colors fun(player: Sa3Player, color_list_name?: string)
---@field set_player_look fun(player: Sa3Player, look_name?: string)
---@field set_water_ranges fun(ranges: Sa3WaterRange[], blend?: integer, flags?: integer)
---@field clear_water fun()
---@field get_water_y fun(): integer?
---@field set_water_y fun(y?: integer)
---@field is_water_active fun(): boolean
---@field get_gravity fun(): integer
---@field set_gravity fun(dir: integer|"down"|"normal"|"up"|"flipped")
---@field sin fun(angle10: integer): integer
---@field cos fun(angle10: integer): integer
---@field active_stage_id fun(): string?
---@field vanilla_stage_id fun(level: integer): string
---@field load_stage_script fun(stage_id: string, rel_path: string): boolean

--- Camera behavior definition (`camera.lua` or `sa3.camera_behaviors.add`).
---@class Sa3CameraBehaviorDef
---@field on_update? fun(cam: Sa3Camera, player: Sa3Player, def: table, arg0: integer)
---@field on_update_multiplayer? fun(cam: Sa3Camera, player: Sa3Player, def: table)

--- Camera behavior registry (`sa3.camera_behaviors`, also mirrored onto `sa3.camera`).
---@class Sa3CameraBehaviors : Sa3GenericRegistry
---@field add fun(id: string, def: Sa3CameraBehaviorDef)
---@field replace fun(id: string, def: Sa3CameraBehaviorDef)
---@field get fun(id: string): Sa3CameraBehaviorDef?
---@field set_active fun(id: string)

-- ============================================================================
-- Deterministic RNG, Multiplayer & Players (`sa3.rng`, `sa3.mp`, `sa3.players`)
-- ============================================================================

---@class Sa3Rng
---@field next fun(): integer Advance and return next 32-bit deterministic RNG value (`LCG_NEXT_U32`).
---@field range fun(min: integer, max: integer): integer Inclusive deterministic integer in `[min, max]`.
---@field float fun(): number Deterministic float in `[0.0, 1.0)`.
---@field state fun(): integer Return current raw 32-bit `gRngState` state without advancing.
---@field seed fun(val: integer) Set `gRngState` seed (deterministic replays/tests).

---@class Sa3Mp
---@field is_multiplayer fun(): boolean
---@field mode fun(): "single"|"coop"|"vs"|"single_pak"
---@field player_count fun(): integer
---@field local_player_index fun(): integer
---@field is_host fun(): boolean

--- Active stage players query helpers (`sa3.players`).
---@class Sa3Players
---@field all fun(): Sa3Player[] Return all active players (1-based array).
---@field list fun(include_dead?: boolean): Sa3Player[] Return active players (optionally including dead players).
---@field count fun(): integer Return active player count (`2` in single player, `4` in multiplayer).
---@field get fun(index: integer): Sa3Player? Return `Sa3Player` at 0-based index, or `nil`.
---@field nearest fun(x: number, y: number, include_dead?: boolean): Sa3Player?, number?, number?, number? Return `(player, dist, dx, dy)` for the nearest player to `(x, y)`, or `nil`.

-- ============================================================================
-- Objects, Object Sprites & Collision (`sa3.objects`, `Sa3ObjectSprite`, `sa3.collision`)
-- ============================================================================

--- Options table passed to `obj:add_sprite(opts)`.
---@class Sa3ObjectSpriteOpts
---@field anim string|integer Animation ID string or numeric index.
---@field x? number Initial world/screen X override (defaults to `obj.x + offset_x`).
---@field y? number Initial world/screen Y override (defaults to `obj.y + offset_y`).
---@field offset_x? number Local X offset relative to owning object (default `0`).
---@field offset_y? number Local Y offset relative to owning object (default `0`).
---@field world_space? boolean World-space (`true`, default) or screen-space (`false`).
---@field variant? integer 0-based animation variant index (default `0`).
---@field speed? number Playback speed multiplier (`0.0..15.0`, default `1.0`).
---@field flip_h? boolean Horizontal flip.
---@field flip_v? boolean Vertical flip.
---@field mosaic? boolean GBA mosaic flag.
---@field rotation? number Rotation angle in degrees.
---@field rotation_q? integer Raw 10-bit GBA rotation angle (`0..1023`).
---@field scale? number Uniform scale factor.
---@field scale_x? number Horizontal scale factor (default `1.0`).
---@field scale_y? number Vertical scale factor (default `1.0`).
---@field priority? integer GBA BG layer priority (`0..3`, default `2`).
---@field order? integer OAM draw order (`0..31`, default `16`).
---@field oam_order? integer Alias for `order` (`0..31`).
---@field colors? string|Sa3ColorListDef|false Colour list ID or inline table.
---@field look? string|Sa3LookDef|false Look ID or inline effect table.
---@field underwater? string|Sa3LookDef|nil Underwater colour list ID or look.
---@field visible? boolean Initial visibility (default `true`).
---@field auto_update? boolean When `true` (default), `Task_LuaObjectMain` calls `update()` & `display()` automatically inside `Tasks_RunAll()`.
---@field frame_flags? integer Raw GBA `Sprite.frameFlags` bitmask.
---@field update_on_spawn? boolean When `true`, immediately run `SpriteAnim_Step` during `add_sprite` so hitboxes/frames are populated on frame 0.

--- Heap-backed, in-task GBA sprite owned by a Lua stage object (`obj:add_sprite(...)`).
--- Provides a stable `&spr->s` address for `Player::sprColliding`, 16 hitbox slots (`0..15`),
--- and 1:1 GBA collision/display primitives.
---@class Sa3ObjectSprite
---@field valid boolean `true` while this sprite is still alive (read-only).
---@field x number World (or screen) X position in pixels.
---@field y number World (or screen) Y position in pixels.
---@field offset_x number Local X offset from owning object (used by `obj:sync_sprites()`).
---@field offset_y number Local Y offset from owning object (used by `obj:sync_sprites()`).
---@field world_space boolean World-space (`true`) vs screen-space (`false`).
---@field anim string|integer Current animation name (accepts string or integer on write).
---@field variant integer Current 0-based variant index.
---@field speed number Playback speed multiplier (`0.0..15.0`).
---@field flip_h boolean Horizontal flip flag.
---@field flip_v boolean Vertical flip flag.
---@field mosaic boolean GBA mosaic flag (`FRAME_BIT_MASK_MOSAIC`).
---@field rotation number Rotation angle in degrees (clears raw 10-bit mode on write).
---@field rotation_q integer Raw 10-bit GBA rotation angle (`0..1023`, enables raw mode on write).
---@field scale number Write-only uniform scale setter (`scale_x = scale_y = v`).
---@field scale_x number Horizontal scale factor.
---@field scale_y number Vertical scale factor.
---@field priority integer GBA BG priority (`0..3`).
---@field order integer OAM draw order (`0..31`).
---@field oam_order integer Alias for `order` (`0..31`).
---@field pal_id integer GBA sprite palette override (`0..15`).
---@field colors string|Sa3ColorListDef|nil Active colour list ID or inline colours.
---@field look string|Sa3LookDef|nil Active look ID or inline effect table.
---@field underwater string|Sa3LookDef|nil Underwater colour list ID or look.
---@field visible boolean Visibility flag.
---@field auto_update boolean Whether `Task_LuaObjectMain` automatically updates and submits this sprite each frame.
---@field anim_over boolean `true` when `FRAME_BIT_MASK_ANIM_OVER` is set (read-only).
---@field frame integer Current animation frame index (`s.frameNum`, read-only).
---@field frame_flags integer Raw GBA `s.frameFlags` bitmask (writing syncs `flip_h`, `flip_v`, `mosaic`, `priority`).
local Sa3ObjectSprite = {}

--- Destroy this object sprite immediately and detach any players standing on it.
---@return boolean destroyed
function Sa3ObjectSprite:destroy() end

--- Reset the sprite's animation playback to frame 0 and clear `anim_over`.
function Sa3ObjectSprite:reset() end

--- Query world-space bounds `(left, top, right, bottom)` of hitbox `"hurtbox"` (`0`), `"attack"` (`1`), or `0..15`, or `nil` if inactive.
---@param slot "hurtbox"|"attack"|integer
---@return number? left
---@return number? top
---@return number? right
---@return number? bottom
function Sa3ObjectSprite:box(slot) end

--- Deprecated alias (raises error pointing to `:box()`).
---@deprecated Use `sprite:box()` instead.
function Sa3ObjectSprite:hitbox() end

--- Manually activate and set a hitbox rectangle (`slot` in `0..15`, signed 8-bit pixel offsets).
---@param slot integer
---@param left integer
---@param top integer
---@param right integer
---@param bottom integer
function Sa3ObjectSprite:set_hitbox(slot, left, top, right, bottom) end

--- Deactivate hitbox `slot` (`0..15`, default `0`).
---@param slot? integer
function Sa3ObjectSprite:clear_hitbox(slot) end

--- Advance the sprite's GBA animation (`SpriteAnim_Step`); returns `true` when `anim_over` is set.
---@return boolean anim_over
function Sa3ObjectSprite:update() end

--- Submit the sprite to OAM at `(wx, wy)` (defaults to `spr.x, spr.y`).
---@param wx? number
---@param wy? number
function Sa3ObjectSprite:display(wx, wy) end

--- Exact GBA player hitbox overlap check (`Player_HitboxOverlapsSprite`).
---@param player Sa3Player
---@param hb_idx? integer Sprite hitbox slot (default `0`).
---@param player_hb_idx? integer Player hitbox slot (default `0`).
---@param wx? number Override world X (defaults to `spr.x`).
---@param wy? number Override world Y (defaults to `spr.y`).
---@return boolean hit
function Sa3ObjectSprite:collide_player(player, hb_idx, player_hb_idx, wx, wy) end

--- Exact GBA solid platform/wall collision & standing resolution (`Player_CollideSolidSprite`); returns `COLL_FLAG_*` bitmask.
---@param player Sa3Player
---@param param4? integer GBA collision mode flags (default `0`).
---@param wx? number Override world X (defaults to `spr.x`).
---@param wy? number Override world Y (defaults to `spr.y`).
---@return integer mask
function Sa3ObjectSprite:collide_solid(player, param4, wx, wy) end

--- Exact GBA hitbox-vs-hitbox directional collision (`Player_GetSpriteHitboxContact`); returns `COLL_FLAG_*` bitmask.
---@param player Sa3Player
---@param hb_idx? integer Sprite hitbox slot (default `0`).
---@param player_hb_idx? integer Player hitbox slot (default `0`).
---@param param6? integer GBA mode flag (default `0`).
---@param wx? number Override world X (defaults to `spr.x`).
---@param wy? number Override world Y (defaults to `spr.y`).
---@return integer mask
function Sa3ObjectSprite:collide_rect(player, hb_idx, player_hb_idx, param6, wx, wy) end

--- Exact GBA damaging hazard collision (`Player_HurtOnSpriteHitbox`); returns `true` if `player` was hurt.
---@param player Sa3Player
---@param hb_idx? integer Sprite hitbox slot (default `0`).
---@param wx? number Override world X (defaults to `spr.x`).
---@param wy? number Override world Y (defaults to `spr.y`).
---@return boolean hurt
function Sa3ObjectSprite:collide_hurt(player, hb_idx, wx, wy) end

--- Return `true` when `player` is currently attached/standing on this exact sprite (`p->sprColliding == &spr->s`).
---@param player Sa3Player
---@return boolean standing
function Sa3ObjectSprite:is_player_standing(player) end

--- Detach `player` from this sprite (`PlayerCollision_DetachFromSprite`), restoring airborne state if standing on it.
---@param player Sa3Player
function Sa3ObjectSprite:detach_player(player) end

--- Attach `player` onto this sprite (`MOVE_FLAG_ON_ENTITY` + `p->sprColliding = &spr->s`, optionally clearing `MOVE_FLAG_IN_AIR`).
---@param player Sa3Player
---@param clear_in_air? boolean
function Sa3ObjectSprite:attach_player(player, clear_in_air) end

--- Exact GBA Cheese attack collision check (`Badnik_IsHitByCheese`).
---@param require_lent? boolean When `true`, require `CMS_LENT` (`0x4`) in addition to `CMS_ATTACKING` (`0x2`).
---@param wx? number Override world X (defaults to `spr.x`).
---@param wy? number Override world Y (defaults to `spr.y`).
---@return boolean hit
function Sa3ObjectSprite:collide_cheese(require_lent, wx, wy) end

--- Live stage object instance table (`self`) passed to all `Sa3ObjectDef` hooks.
---@class Sa3ObjectInstance
---@field id string Object type ID.
---@field handle integer Generational engine handle.
---@field x number World X in pixels.
---@field y number World Y in pixels.
---@field spawn_x number Initial spawn world X in pixels.
---@field spawn_y number Initial spawn world Y in pixels.
---@field vx number Velocity X in px/frame.
---@field vy number Velocity Y in px/frame.
---@field width? number Optional collision box width used by `bounds()` / `query_rect()`.
---@field height? number Optional collision box height used by `bounds()` / `query_rect()`.
---@field persist boolean When `true`, plain fields on `self` survive offscreen cull & respawn.
---@field auto_cull boolean Whether `Task_LuaObjectMain` automatically despawns when out of viewport + `cull_margin`.
---@field cull_margin number Offscreen cull margin in pixels (clamped `>= 128` for map entities).
---@field region_x integer Map entity region X index.
---@field region_y integer Map entity region Y index.
---@field config Sa3ObjectDef Deep copy of the registered object definition table (including overwrites).
---@field props table Placement properties (`sdata`, `udata`, `s0..s4`, `u0..u4`, `data0..data4`, `uData0..uData4`, `index`, `entity_id`, `from_map_entity`, `mp`, `is_itembox`, or custom props).
---@field restored boolean `true` if `self` was restored from persisted state on respawn.
---@field [string] any Arbitrary per-instance Lua state fields.
local Sa3ObjectInstance = {}

--- Attach a new heap-backed in-task `Sa3ObjectSprite` to this object.
---@overload fun(self: Sa3ObjectInstance, anim_id: string|integer, offset_x?: number, offset_y?: number): Sa3ObjectSprite
---@param opts Sa3ObjectSpriteOpts
---@return Sa3ObjectSprite
function Sa3ObjectInstance:add_sprite(opts) end

--- Remove and destroy an attached `Sa3ObjectSprite`; returns `true` if removed.
---@param spr Sa3ObjectSprite
---@return boolean removed
function Sa3ObjectInstance:remove_sprite(spr) end

--- Return a list of all live `Sa3ObjectSprite` handles attached to this object.
---@return Sa3ObjectSprite[]
function Sa3ObjectInstance:sprites() end

--- Sync every attached sprite's `(x, y)` to `(self.x + spr.offset_x, self.y + spr.offset_y)`.
function Sa3ObjectInstance:sync_sprites() end

--- Write a raw signed 8-bit state into the backing `EntityPlacement.x` slot (e.g. `-3` for permanent destruction/collection).
---@param val_s8 integer
function Sa3ObjectInstance:set_map_entity_state(val_s8) end

--- Despawn this object immediately; pass `true` or `{ respawn = true }` to restore the backing `EntityPlacement` slot so it can respawn when re-entering view.
---@param respawn_or_opts? boolean|{ respawn?: boolean }
function Sa3ObjectInstance:despawn(respawn_or_opts) end

--- Return `true` while this object instance has not been destroyed.
---@return boolean alive
function Sa3ObjectInstance:is_alive() end

--- Return this object's world AABB `(left, top, right, bottom)` derived from `(x, y, width, height)`.
---@return number left
---@return number top
---@return number right
---@return number bottom
function Sa3ObjectInstance:bounds() end

--- Return Euclidean distance in pixels from this object to `(x, y)` or a table/player with `.x`/`.y`.
---@overload fun(self: Sa3ObjectInstance, x: number, y: number): number
---@param target Sa3Player|Sa3ObjectInstance|{ x: number, y: number }
---@return number
function Sa3ObjectInstance:distance_to(target) end

---@alias Sa3Object Sa3ObjectInstance

--- Definition table for `sa3.objects.add(id, def)` (`objects/*.lua`).
---@class Sa3ObjectDef
---@field persist? boolean Default `self.persist` flag (default `false`).
---@field auto_cull? boolean Default `self.auto_cull` flag (defaults to `true` for map entities, `false` for manual spawns).
---@field cull_margin? number Default offscreen cull margin in pixels (default `128`).
---@field priority? integer GBA task priority (`0..0xE000`, default `0x2100`).
---@field sounds? table<string, string|false> Named sound cues.
---@field tunables? table Overwritable numeric tunables.
---@field on_spawn? fun(self: Sa3ObjectInstance, props: table)
---@field on_update? fun(self: Sa3ObjectInstance)
---@field on_late_update? fun(self: Sa3ObjectInstance)
---@field on_draw? fun(self: Sa3ObjectInstance, hud: Sa3Hud)
---@field on_despawn? fun(self: Sa3ObjectInstance)
---@field on_enemy_defeated? fun(self: Sa3ObjectInstance, x: integer, y: integer, player?: Sa3Player)

--- Named C player entry actions accepted by `sa3.objects.player_enter_action`.
---@alias Sa3PlayerEnterAction
---| "ramp_launch"
---| "spring_box_launch"
---| "curved_dip_enter"
---| "barrel_spin_enter"
---| "ice_slide_exit"
---| "waterfall_jump"
---| "ferris_grab"
---| "breakable_wall_bounce"
---| "rocket_grab"
---| "reset_anim_state"
---| "grind_rail_launch"
---| "restore_air_bubble"

--- Stage state fields accessible via `sa3.objects.get_stage_field` / `set_stage_field`.
---@alias Sa3StageFieldName
---| "stage_state"
---| "vs_outcomes"
---| "next_warp_id"
---| "last_checkpoint_id"
---| "hud_hidden"
---| "special_key_variant"
---| "bonus_capsule_score"
---| "item_box_claimed"
---| "mp_itembox_group"
---| "mp_itembox_timer"
---| "mp_itembox_kind"
---| "mp_chao_group"
---| "pause_owner_mask"
---| "intro_obj_flags"
---| "arena_recheck_pending"
---| "bonus_games_played"
---| "spring_timer_bits"
---| "platform_timer_bits"
---| "spring_timer"
---| "platform_timer"
---| "wheel_raise_levels"
---| "wheel_platform_levels"
---| "wheel_drain_speeds"
---| "act_sp_key_taken"
---| "next_map_index"
---| "warp_id"
---| "mp_opponent_index"
---| "language"
---| "timer"

---@class Sa3Objects
---@field add fun(id: string, def: Sa3ObjectDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3ObjectDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3ObjectDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field spawn fun(id: string, x: number, y: number, props?: table): Sa3ObjectInstance?
---@field find fun(id_or_predicate: string|(fun(obj: Sa3ObjectInstance): boolean)): Sa3ObjectInstance?
---@field query_rect fun(x: number, y: number, w: number, h: number, filter_id?: string): Sa3ObjectInstance[]
---@field count fun(id?: string): integer
---@field all fun(id?: string): Sa3ObjectInstance[]
---@field cos fun(angle10: integer): integer Exact GBA `COS_AS_Q8(angle10)` lookup (Q24.8).
---@field sin fun(angle10: integer): integer Exact GBA `SIN_AS_Q8(angle10)` lookup (Q24.8).
---@field first_set_bit fun(val: integer, max_bits?: integer): integer Exact GBA `FIRST_SET_BIT(val, max_bits)` (default `max_bits = 8`).
---@field player_play_song fun(player: Sa3Player, song_or_cue: integer|string): boolean Play a player-owned sound/song (`PlayerSfx_Start`).
---@field player_stop_song fun(player: Sa3Player, song_or_cue: integer|string) Stop a player-owned sound/song (`PlayerSfx_Stop`).
---@field play_se fun(song_or_cue: integer|string) Play a stage sound effect (`StageAudio_PlaySong`).
---@field stop_se fun(song_or_cue: integer|string) Stop a stage sound effect (`StageAudio_StopSong`).
---@field play_se_loop fun(song_or_cue: integer|string) Start/keep alive a looping stage sound effect (`StageAudio_PlaySongOrContinue`).
---@field stop_all_se fun() Stop all active stage sound effects (`m4aMPlayAllStop`).
---@field teardown_stage_for_warp fun() Full stage teardown before warping (`StageController_DestroyPlayersAndCamera`, `TASKS_DESTROY_EVERY`, queue pauses).
---@field show_zone_name fun(zone: integer, act: integer, unk?: integer, set_hub?: boolean) Show zone/act name banner (`StageIntro_PresentZoneBanner`).
---@field mp_notify_task90 fun() Notify MP stage task (`StageController_TaskVsResolveWinner`).
---@field mp_coop_goal_check fun(): boolean Story Co-op goal sync (`BossCommon_BeginCoopRegroup`).
---@field mp_coop_goal_ready fun(): boolean Story Co-op goal ready (`BossCommon_PollCoopRegroup`).
---@field mp_notify_stage_warp fun(level: integer, warp_id?: integer, arg2?: integer) Broadcast MP stage warp (`MpSync_QueueWarpRingEvent`).
---@field mp_coop_warp_player fun() Trigger Story Co-op slot-2 warp (`PlayerMp_RequestCharacterSelect`).
---@field mp_notify_checkpoint fun(cp_id: integer, x: integer, y: integer) Broadcast MP checkpoint (`MpSync_QueueCheckpointEvent`).
---@field mp_notify_itembox_break fun(self: Sa3ObjectInstance) Broadcast MP item box break (`MpSync_QueueEntityRemovedEvent`).
---@field mp_notify_itembox_effect fun(kind: integer, player_idx: integer, flags: integer) Broadcast MP item box effect (`MpSync_QueueItemBoxEvent` / `VsMosaic_Start`).
---@field mp_itembox_type_next fun(): integer Advance and return MP item box rotation index.
---@field mp_notify_chao_collect fun(player_idx: integer) Broadcast MP Chao collection (`MpSync_QueueOpponentChoiceEvent`).
---@field mp_notify_extra_life fun() Broadcast MP 1-Up (`MpSync_QueueLivesSyncEvent`).
---@field spawn_mp_chao fun(player: Sa3Player, wx: number, wy: number) Spawn MP Chao (`SinglePakChao_Spawn`).
---@field pause_drowning_bgm fun() Pause drowning countdown music (`MusManager_StopAndSuspend`).
---@field resume_drowning_bgm fun() Resume drowning countdown music (`MusManager_ResumeWithSong`).
---@field save_if_dirty fun(): boolean Flush save if dirty (`SaveGame_WriteIfChanged`).
---@field notif_new fun(prompt_spr: Sa3ObjectSprite?, text_id: integer): Sa3NotificationText Create GBA sprite-font notification box (`NotificationText_Init`).
---@field bonus_capsule_halves_new fun(): Sa3BonusCapsuleHalves Create broken bonus capsule halves renderer.
---@field ui_overlay_offset fun(): integer, integer Return centered `(ox, oy)` UI overlay offset (`VideoConfig_GetUiOverlayOffset`).
---@field player_reset_move_fx fun(player: Sa3Player) Reset active player move/tag visual effects (`PlayerTag_AbortCharge`).
---@field player_enter_action fun(player: Sa3Player, action: Sa3PlayerEnterAction, arg1?: integer, arg2?: integer) Invoke one of the 12 C player interactable entry helpers.
---@field player_is_state fun(player: Sa3Player, state_name: string): boolean Return `true` if `player` is currently running state `state_name`.
---@field itembox_icon fun(char_id: integer): string, integer Return `(anim_name, variant)` for `char_id`'s 1-UP item box icon.
---@field get_stage_field fun(name: Sa3StageFieldName, idx?: integer): integer Read raw `gStageData` stage state, timer, or flag field (`idx` required for indexed arrays like `spring_timer`, `platform_timer`, `wheel_raise_levels`, `wheel_platform_levels`, `wheel_drain_speeds`, `bonus_games_played`).
---@field set_stage_field fun(name: Sa3StageFieldName, val: integer, idx?: integer) Write raw `gStageData` stage state, timer, or flag field.
---@field cheese_register_target fun(wx: number, wy: number) Register world position `(wx, wy)` as a target for Cheese (`Player_OfferCheeseFetchTarget`).
---@field register_homing_target fun(wx: number, wy: number) Register world position `(wx, wy)` for Sonic/Knuckles/Cheese homing scans (`Player_OfferTarget`).
---@field fire_item_box_event fun(player: Sa3Player, kind: integer): boolean Fire the `"item_box"` mod event hook; returns `false` if cancelled.
---@field fire_checkpoint_event fun(player: Sa3Player, wx: number, wy: number) Fire the `"checkpoint"` mod event hook.

--- Contact descriptor returned by `sa3.collision.resolve_solid`.
---@class Sa3SolidContact
---@field side "top"|"bottom"|"left"|"right" Resolved contact face.
---@field riding boolean `true` when standing/riding on the top surface.
---@field overlap_x number Horizontal penetration depth in pixels.
---@field overlap_y number Vertical penetration depth in pixels.
---@field surface_y number Resolved surface Y coordinate in pixels.

---@class Sa3Collision
---@field floor_dist fun(x: number, y: number, layer?: integer, max_dist?: integer): integer, integer Probe distance & surface angle downward (`0..255`).
---@field ceil_dist fun(x: number, y: number, layer?: integer, max_dist?: integer): integer, integer Probe distance & surface angle upward (`0..255`).
---@field wall_dist fun(x: number, y: number, dir: "left"|"right"|number, layer?: integer): integer, integer Probe horizontal distance & surface angle.
---@field raycast fun(x0: number, y0: number, x1: number, y1: number, layer?: integer, step?: number): boolean, number?, number?, number?, integer? Step ray against solid terrain; returns `(hit, hx, hy, dist, angle)`.
---@field overlap_rect fun(ax: number, ay: number, aw: number, ah: number, bx: number, by: number, bw: number, bh: number): boolean Axis-aligned rectangle overlap test.
---@field overlap_circle fun(ax: number, ay: number, ar: number, bx: number, by: number, br_or_rw: number, rh?: number): boolean Circle-vs-circle (6 args) or circle-vs-rect (7 args) overlap test.
---@field overlap_line fun(x1: number, y1: number, x2: number, y2: number, x3: number, y3: number, x4: number, y4: number): boolean, number?, number?, number? Segment intersection test returning `(hit, ix, iy, t)`.
---@field players_in_rect fun(x: number, y: number, w: number, h: number): Sa3Player[] Return active players overlapping `(x, y, w, h)` using their live collision box.
---@field entities_in_rect fun(x: number, y: number, w: number, h: number, filter_id?: string): Sa3ObjectInstance[] Return live objects overlapping `(x, y, w, h)`.
---@field resolve_solid fun(player: Sa3Player, box_or_height_fn: { x: number, y: number, w?: number, h?: number, width?: number, height?: number }|{ left: number, top: number, right: number, bottom: number }|(fun(px: number): number?, number?), opts?: { one_way?: boolean, carry_x?: number, carry_y?: number, apply?: boolean }): Sa3SolidContact? Resolve solid/one-way box or height-function collision against `player`.
---@field is_world_pt_active fun(x: number, y: number): boolean Exact GBA `EntitiesManager_IsWorldPosInRange(x, y)`.
---@field is_pt_or_screen_active fun(wx: number, wy: number, sx: number, sy: number): boolean Exact GBA `EntitiesManager_IsWorldOrScreenPtActive(wx, wy, sx, sy)` active-range check for moving entities.
---@field is_player_active fun(player: Sa3Player): boolean Exact GBA `!EntitiesManager_IsPlayerIntangible(player)`.
---@field is_player_interactive fun(player: Sa3Player): boolean Exact GBA `!EntitiesManager_IsPlayerOutOfLocalPlay(player)`.
---@field is_player_valid_role fun(player: Sa3Player): boolean `true` when `player.input_source` is `1`, `2`, or `4`.
---@field terrain_col fun(y: integer, x: integer, layer?: integer): integer, integer Raw GBA column probe (`Terrain_ProbeTileAngleAlongY(y, x, layer)` -> `dist, angle`).
---@field terrain_row fun(x: integer, y: integer, layer?: integer): integer, integer Raw GBA row probe (`Terrain_ProbeTileAngleAlongX(x, y, layer)` -> `dist, angle`).
---@field terrain_scan_v fun(y: integer, x: integer, layer?: integer, step?: integer): integer, integer Raw GBA multi-tile vertical scan (`Terrain_ScanSurfaceDistance` + `Terrain_ProbeTileAngleAlongY` -> `dist, angle`).
---@field terrain_scan_h fun(x: integer, y: integer, layer?: integer, step?: integer): integer, integer Raw GBA multi-tile horizontal scan (`Terrain_ScanSurfaceDistance` + `Terrain_ProbeTileAngleAlongX` -> `dist, angle`).
---@field is_in_water fun(x: number, y: number): boolean, integer Exact GBA `Water_ContainsPoint(x, y)` returning `(in_water, surface_y)`.
---@field is_screen_pt_active_128 fun(sx: number, sy: number): boolean Exact GBA `EntitiesManager_IsScreenPosInWideMargin(sx, sy)`.
---@field is_screen_pt_active_32 fun(sx: number, sy: number): boolean Exact GBA `EntitiesManager_IsScreenPosInNarrowMargin(sx, sy)`.
---@field player_crush_up fun(player: Sa3Player): integer Exact GBA upward terrain crush distance (`Player_ProbeCrushCeiling`).
---@field player_crush_down fun(player: Sa3Player): integer Exact GBA downward terrain crush distance (`Player_ProbeCrushFloor`).
---@field player_crush_left fun(player: Sa3Player): integer Exact GBA leftward terrain crush distance (`Player_ProbeCrushLeftWall`).
---@field player_crush_right fun(player: Sa3Player): integer Exact GBA rightward terrain crush distance (`Player_ProbeCrushRightWall`).
---@field player_terrain_snap fun(player: Sa3Player) Snap player cleanly onto nearby terrain (`Player_SetStandingHitbox`).
---@field player_sensor fun(dir: integer, player: Sa3Player): integer, integer, integer Exact GBA player terrain sensor (`Player_ProbeTerrainRaw` -> `dist, angle, flags`).

-- ============================================================================
-- Enemies, Projectiles & Bosses (Step 4B-2 / 4B-3)
-- ============================================================================

---@class Sa3EnemyInstance
---@field alive boolean `true` while active and not defeated (read-only).
---@field id string Enemy type ID (read-only).
---@field def? Sa3EnemyDef Registered enemy definition table (read-only).
---@field x number World X in pixels.
---@field y number World Y in pixels.
---@field qx integer World X in Q24.8.
---@field qy integer World Y in Q24.8.
---@field spawn_x number Spawn world X in pixels (read-only).
---@field spawn_y number Spawn world Y in pixels (read-only).
---@field qspawn_x integer Spawn world X in Q24.8.
---@field qspawn_y integer Spawn world Y in Q24.8.
---@field vx number Velocity X in px/frame.
---@field vy number Velocity Y in px/frame.
---@field qvx integer Velocity X in Q24.8.
---@field qvy integer Velocity Y in Q24.8.
---@field hp integer Hit points.
---@field max_hp integer Maximum hit points.
---@field flip_x boolean Horizontal sprite flip.
---@field flip_y boolean Vertical sprite flip.
---@field direction integer Facing/patrol direction (`-1` or `1`).
---@field anim string Current sprite animation name (read-only; change via `set_anim`).
---@field variant integer Current sprite variant index.
---@field anim_speed number Animation playback speed multiplier (`1.0` = normal).
---@field anim_ended boolean `true` when the last sprite animation update ended (read-only).
---@field oam_order integer OAM draw order (`0..31`).
---@field priority integer GBA BG priority (`0..3`).
---@field visible boolean Sprite visibility flag.
---@field auto_draw boolean Automatically update and draw sprite each frame.
---@field auto_collide boolean Automatically run standard badnik-vs-player collision.
---@field auto_despawn boolean Automatically despawn when outside region bounds.
---@field armored boolean Armored flag (blocks normal spin attacks).
---@field keep_palette boolean Preserve sprite palette flag (`FRAME_BIT_MASK_SKIP_PALETTE_LOAD`).
---@field sprite_offset_x integer Draw X offset in pixels.
---@field sprite_offset_y integer Draw Y offset in pixels.
---@field despawn_offset_x integer Screen X offset applied to `check_cam_range` / offscreen despawn.
---@field despawn_offset_y integer Screen Y offset applied to `check_cam_range` / offscreen despawn.
---@field rotation integer Affine transform rotation (`0..1023`).
---@field rot_scale boolean Enable GBA affine transform rendering.
---@field rot_scale_slot integer Affine matrix slot index.
---@field rot_scale_double boolean Double-size affine sprite flag.
---@field region_x integer Backing map-entity region X (read-only).
---@field region_y integer Backing map-entity region Y (read-only).
---@field defeated boolean Whether the enemy has been defeated (read-only).
---@field stage_timer integer Current `gStageData.timer` (read-only).
---@field stage_paused boolean `true` when stage gameplay is paused (read-only).
---@field [string] any Per-instance Lua state fields stored in the enemy's state table.
---@field set_anim fun(self: Sa3EnemyInstance, anim: string, variant?: integer, reset?: boolean)
---@field update_sprite fun(self: Sa3EnemyInstance): boolean
---@field snap_to_floor fun(self: Sa3EnemyInstance, update_spawn?: boolean): integer
---@field snap_to_floor_at fun(self: Sa3EnemyInstance, qx: integer, qy: integer, floor_state?: integer): integer, integer, integer
---@field snap_to_ceiling fun(self: Sa3EnemyInstance, update_spawn?: boolean): integer
---@field probe_floor fun(self: Sa3EnemyInstance, dx?: integer, dy?: integer, layer?: integer): integer, integer
---@field probe_ceiling fun(self: Sa3EnemyInstance, dx?: integer, dy?: integer, layer?: integer): integer, integer
---@field probe_ledge fun(self: Sa3EnemyInstance, dx?: integer, max_drop?: integer, layer?: integer): boolean, integer
---@field probe_wall fun(self: Sa3EnemyInstance, dx?: integer, dy?: integer, layer?: integer, dir?: integer): integer, integer
---@field has_rings fun(self: Sa3EnemyInstance): boolean
---@field inhale_rings fun(self: Sa3EnemyInstance): boolean
---@field set_flash_palette fun(self: Sa3EnemyInstance, enable: boolean, alt?: boolean)
---@field sub_init fun(self: Sa3EnemyInstance, slot: integer, anim: string, variant?: integer, oam_order?: integer, priority?: integer)
---@field sub_set_anim fun(self: Sa3EnemyInstance, slot: integer, anim: string, variant?: integer, reset?: boolean)
---@field sub_draw fun(self: Sa3EnemyInstance, slot: integer, qx: integer, qy: integer, opts?: { flip_x?: boolean, flip_y?: boolean, rotation?: integer, rot_scale?: boolean, rot_scale_slot?: integer, rot_scale_double?: boolean, check_players?: boolean, bounce_only?: boolean }): boolean
---@field check_players fun(self: Sa3EnemyInstance): boolean, Sa3Player?, integer, integer
---@field check_despawn fun(self: Sa3EnemyInstance): boolean
---@field check_cam_range fun(self: Sa3EnemyInstance, wx?: number, wy?: number): boolean
---@field set_map_flags fun(self: Sa3EnemyInstance, flags: integer)
---@field damage fun(self: Sa3EnemyInstance, amount?: integer): boolean
---@field defeat fun(self: Sa3EnemyInstance)
---@field destroy fun(self: Sa3EnemyInstance, allow_respawn?: boolean)
---@field play_sound fun(self: Sa3EnemyInstance, cue: string)
---@field angle_to fun(self: Sa3EnemyInstance, x: number, y: number): integer
---@field set_hitbox fun(self: Sa3EnemyInstance, slot: 0|1, left?: integer, top?: integer, right?: integer, bottom?: integer)
---@field clear_hitbox fun(self: Sa3EnemyInstance, slot: 0|1)
---@field get_hitbox fun(self: Sa3EnemyInstance, slot: 0|1): { left: integer, top: integer, right: integer, bottom: integer }?

---@class Sa3EnemyDef
---@field anim? string Default sprite animation name.
---@field variant? integer Default variant index.
---@field oam_order? integer Default OAM draw order.
---@field priority? integer Default GBA BG priority (`0..3`).
---@field hp? integer Default hit points (default `1`).
---@field score? integer Points awarded on defeat (default `100`).
---@field armored? boolean Initial armored flag.
---@field sounds? table<string, string|false>
---@field tunables? table
---@field on_spawn? fun(enemy: Sa3EnemyInstance, props?: table)
---@field on_update? fun(enemy: Sa3EnemyInstance)
---@field on_hit? fun(enemy: Sa3EnemyInstance, player: Sa3Player): boolean?
---@field on_defeat? fun(enemy: Sa3EnemyInstance, player?: Sa3Player)
---@field on_despawn? fun(enemy: Sa3EnemyInstance)

---@class Sa3Enemies
---@field add fun(id: string, def: Sa3EnemyDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3EnemyDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3EnemyDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field spawn fun(id: string, x: number, y: number, props?: table): Sa3EnemyInstance?

--- Live projectile proxy returned by `sa3.projectiles.spawn(def)`.
---@class Sa3ProjectileInstance
---@field alive boolean `true` while active (read-only).
---@field x number World X in pixels.
---@field y number World Y in pixels.
---@field qx integer World X in Q24.8.
---@field qy integer World Y in Q24.8.
---@field vx number Velocity X in px/frame.
---@field vy number Velocity Y in px/frame.
---@field qvx integer Velocity X in Q24.8.
---@field qvy integer Velocity Y in Q24.8.
---@field gravity number Vertical acceleration in px/frame^2.
---@field qgravity integer Vertical acceleration in Q24.8.
---@field age integer Alive age in frames (read-only).
---@field flip_x boolean Horizontal sprite flip.
---@field flip_y boolean Vertical sprite flip.
---@field variant integer Current sprite variant.
---@field anim_speed number Playback speed multiplier.
---@field anim_ended boolean `true` when animation ended (read-only).
---@field oam_order integer OAM draw order (`0..31`).
---@field priority integer GBA BG priority (`0..3`).
---@field visible boolean Visibility flag.
---@field hurt_players boolean Whether touching a player deals damage.
---@field destroy_on_hit boolean Destroy projectile after hitting a player.
---@field destroy_offscreen boolean Automatically destroy when leaving the viewport.
---@field pause_on_stage_pause boolean Freeze motion while the stage is paused.
---@field sprite_offset_x integer Draw X offset in pixels.
---@field sprite_offset_y integer Draw Y offset in pixels.
---@field despawn_offset_x integer Screen X offset applied to `check_cam_range` / offscreen despawn.
---@field despawn_offset_y integer Screen Y offset applied to `check_cam_range` / offscreen despawn.
---@field rotation integer Affine transform rotation (`0..1023`).
---@field rot_scale boolean Enable GBA affine transform.
---@field rot_scale_slot integer Affine matrix slot index.
---@field rot_scale_double boolean Double-size affine flag.
---@field stage_paused boolean `true` when stage gameplay is paused (read-only).
---@field [string] any Per-instance Lua state fields.
---@field destroy fun(self: Sa3ProjectileInstance)
---@field set_anim fun(self: Sa3ProjectileInstance, anim: string, variant?: integer, reset?: boolean)
---@field probe_floor fun(self: Sa3ProjectileInstance, dx?: integer, dy?: integer, layer?: integer): integer, integer
---@field set_hitbox fun(self: Sa3ProjectileInstance, slot: 0|1, left?: integer, top?: integer, right?: integer, bottom?: integer)
---@field check_cam_range fun(self: Sa3ProjectileInstance): boolean

---@class Sa3ProjectileDef
---@field anim string Sprite animation name (required).
---@field x? number Initial world X in pixels (or pass `qx`).
---@field y? number Initial world Y in pixels (or pass `qy`).
---@field qx? integer Initial world X in Q24.8.
---@field qy? integer Initial world Y in Q24.8.
---@field vx? number Velocity X in px/frame (or pass `qvx` or `angle`+`speed`).
---@field vy? number Velocity Y in px/frame (or pass `qvy` or `angle`+`speed`).
---@field qvx? integer Velocity X in Q24.8.
---@field qvy? integer Velocity Y in Q24.8.
---@field angle? integer 10-bit launch angle (used with `speed`).
---@field speed? number Launch speed scalar (used with `angle`, default `2.0`).
---@field gravity? number Vertical acceleration in px/frame^2.
---@field variant? integer Animation variant index (default `0`).
---@field oam_order? integer OAM draw order (default `19`).
---@field priority? integer GBA BG priority `0..3` (default `1`).
---@field lifetime? integer Max lifetime in frames (`0` = unlimited).
---@field flip_x? boolean Horizontal flip.
---@field flip_y? boolean Vertical flip.
---@field hurt_players? boolean Deal hazard damage on player contact (default `true`).
---@field destroy_on_hit? boolean Destroy on player hit (default `false`).
---@field destroy_offscreen? boolean Auto-destroy when leaving viewport (default `true`).
---@field pause_on_stage_pause? boolean Freeze while stage paused (default `false`).
---@field rotation? integer Affine rotation angle (enables `rot_scale`).
---@field rot_scale? boolean Enable GBA affine transform.
---@field rot_scale_slot? integer Affine matrix slot (default `10`).
---@field rot_scale_double? boolean Double-size affine sprite (default `true`).
---@field anim_speed? number Playback speed multiplier (default `1.0`).
---@field sprite_offset_x? integer Draw X offset in pixels.
---@field sprite_offset_y? integer Draw Y offset in pixels.
---@field on_update? fun(proj: Sa3ProjectileInstance)
---@field on_hit? fun(proj: Sa3ProjectileInstance, player: Sa3Player): boolean?
---@field on_despawn? fun(proj: Sa3ProjectileInstance)

---@class Sa3Projectiles
---@field spawn fun(def: Sa3ProjectileDef): Sa3ProjectileInstance?

--- Relative collision/hurt/attack/solid box on a boss part (`part:set_box` / `part:get_box`).
---@class Sa3BossBox
---@field x1 integer Left offset in pixels relative to part origin.
---@field y1 integer Top offset in pixels relative to part origin.
---@field x2 integer Right offset in pixels relative to part origin.
---@field y2 integer Bottom offset in pixels relative to part origin.
---@field one_way? boolean For `"solid"` boxes: when `true`, resolves top-surface landing only (jump-through platform) and never pushes players downward or sideways.

--- Configuration table passed to `boss:add_part(name, opts)`.
---@class Sa3BossPartOpts
---@field anim? string|integer Sprite animation name or legacy ID.
---@field variant? integer Animation variant index.
---@field ox? number Offset X relative to boss origin (local positioning).
---@field oy? number Offset Y relative to boss origin (local positioning).
---@field x? number Absolute world X (switches part to world-space positioning).
---@field y? number Absolute world Y (switches part to world-space positioning).
---@field visible? boolean Initial visibility (default `true`).
---@field flip_h? boolean Horizontal flip.
---@field flip_v? boolean Vertical flip.
---@field priority? integer GBA BG priority (`0..3`, default `2`).
---@field oam_order? integer OAM draw order (`0..31`, default `16`).
---@field rotation? number Rotation angle in degrees.
---@field scale_x? number Horizontal scale factor (default `1.0`).
---@field scale_y? number Vertical scale factor (default `1.0`).
---@field speed? number Sprite playback speed multiplier (`0.0..15.0`, default `1.0`).
---@field colors? string|table|false Palette colour list ID or colour table (`false`/`nil` resets).
---@field look? string|table|false Look ID or look effect table (`false`/`nil` clears).
---@field hurtbox? Sa3BossBox Vulnerable weak-point box.
---@field attack? Sa3BossBox Damaging hitbox.
---@field solid? Sa3BossBox Solid or one-way platform box (`one_way = true` for jump-through platforms).

--- Multi-part boss sprite & hitbox handle returned by `boss:add_part` / `boss:get_part`.
---@class Sa3BossPart
---@field name string Part identifier (read-only).
---@field x number Current resolved world X in pixels (read-only).
---@field y number Current resolved world Y in pixels (read-only).
---@field ox number Local X offset from boss origin (read-only).
---@field oy number Local Y offset from boss origin (read-only).
---@field visible boolean Current visibility (read-only).
---@field flip_h boolean Horizontal flip state (read-only).
---@field flip_v boolean Vertical flip state (read-only).
---@field rotation number Rotation in degrees (read-only).
---@field scale_x number Horizontal scale (read-only).
---@field scale_y number Vertical scale (read-only).
---@field priority integer GBA BG priority `0..3` (read-only).
---@field oam_order integer OAM draw order `0..31` (read-only).
---@field speed number Sprite playback speed multiplier (read-only).
---@field variant integer Current animation variant (read-only).
local Sa3BossPart = {}

--- Change the part's animation and optional variant.
---@param anim string|integer
---@param variant? integer
function Sa3BossPart:set_anim(anim, variant) end

--- Position the part relative to the boss's origin (`(ox, oy)`).
---@param ox number
---@param oy number
function Sa3BossPart:set_offset(ox, oy) end

--- Position the part at absolute world coordinates `(x, y)`.
---@param x number
---@param y number
function Sa3BossPart:set_pos(x, y) end

--- Set horizontal and vertical flip flags.
---@param flip_h boolean
---@param flip_v? boolean
function Sa3BossPart:set_flip(flip_h, flip_v) end

--- Show or hide the part sprite (hidden parts also skip collision checks).
---@param visible boolean
function Sa3BossPart:set_visible(visible) end

--- Set sprite rotation in degrees.
---@param degrees number
function Sa3BossPart:set_rotation(degrees) end

--- Set sprite scale `(scale_x [, scale_y])` (`scale_y` defaults to `scale_x`).
---@param sx number
---@param sy? number
function Sa3BossPart:set_scale(sx, sy) end

--- Set GBA BG layer priority (`0..3`).
---@param priority integer
function Sa3BossPart:set_priority(priority) end

--- Set OAM draw order (`0..31`).
---@param order integer
function Sa3BossPart:set_oam_order(order) end

--- Set sprite playback speed multiplier (`0.0..15.0`, normal `1.0`).
---@param speed number
function Sa3BossPart:set_speed(speed) end

--- Set or clear (`nil`/`false`) a palette colour list ID or colour table.
---@param colors string|table|false|nil
function Sa3BossPart:set_colors(colors) end

--- Set or clear (`nil`/`false`) a look ID or effect table (e.g. `{ flash = "#ffffff" }`).
---@param look string|table|false|nil
function Sa3BossPart:set_look(look) end

--- Set or clear (`nil`) a part's `"hurtbox"`, `"attack"`, or `"solid"` box.
--- Accepts a `Sa3BossBox` table (with optional `one_way = true` for jump-through `"solid"` platforms)
--- or 4 integer coordinates `(x1, y1, x2, y2)`.
---@param kind "hurtbox"|"attack"|"solid"
---@param box_or_x1 Sa3BossBox|integer|nil
---@param y1? integer
---@param x2? integer
---@param y2? integer
function Sa3BossPart:set_box(kind, box_or_x1, y1, x2, y2) end

--- Return the part's `"hurtbox"`, `"attack"`, or `"solid"` box (`{ x1, y1, x2, y2, one_way }`), or `nil` if unset.
---@param kind "hurtbox"|"attack"|"solid"
---@return Sa3BossBox?
function Sa3BossPart:get_box(kind) end

--- Return world-space bounds `(wx1, wy1, wx2, wy2)` of the part's box (default `"hurtbox"`), or `nil` if unset.
---@param kind? "hurtbox"|"attack"|"solid"
---@return number? wx1
---@return number? wy1
---@return number? wx2
---@return number? wy2
function Sa3BossPart:world_bounds(kind) end

--- Remove this part and free its sprite instance.
function Sa3BossPart:destroy() end

--- Active loop-region descriptor returned by `sa3.bosses.get_loop_region()`.
---@class Sa3BossLoopRegion
---@field loop_x0 integer Left X wrap coordinate in pixels.
---@field loop_x1 integer Right X trigger coordinate in pixels.
---@field length integer Loop span (`loop_x1 - loop_x0`).
---@field wrap_count integer Number of camera/world wraps performed so far.

--- Active autorun state snapshot returned by `sa3.bosses.get_autorun_state()`.
---@class Sa3BossAutorunState
---@field active boolean Always `true` when returned.
---@field fly boolean Whether flight/Nonaggression autorun mode is active.
---@field scroll_speed number Current horizontal scroll speed in px/frame.
---@field min_screen_x number Left screen clamp boundary in pixels.
---@field max_screen_x number Right screen clamp boundary in pixels.
---@field fall_behind_x number Screen X threshold that triggers `on_fall_behind`.
---@field screen_w integer Current dynamic viewport width in pixels.
---@field screen_h integer Current dynamic viewport height in pixels.
---@field wrap_count integer Current horizontal loop wrap count.
---@field boss? Sa3BossInstance Active autorun boss instance.

--- Live boss instance passed as `self` to all `Sa3BossDef` hooks.
---@class Sa3BossInstance
---@field id string Registered boss ID.
---@field x number World X coordinate in pixels (synced to/from C).
---@field y number World Y coordinate in pixels (synced to/from C).
---@field screen_x number Screen-relative X coordinate in pixels.
---@field screen_y number Screen-relative Y coordinate in pixels.
---@field hp? integer Current hit points (`nil` for custom win-condition bosses).
---@field max_hp? integer Maximum hit points.
---@field invuln_frames integer Remaining invulnerability frames.
---@field phase integer Current phase index.
---@field defeated boolean Whether the boss has been defeated.
---@field scroll_speed number Current horizontal camera scroll speed in px/frame.
---@field wrap_count integer Current loop-region wrap counter.
---@field trigger_phase integer Boss trigger pan state (`2` once arena pan completes).
local Sa3BossInstance = {}

--- Lock the arena camera bounds `(min_x, max_x [, min_y, max_y])` (auto-expanded cleanly for widescreen).
---@param min_x integer
---@param max_x integer
---@param min_y? integer
---@param max_y? integer
function Sa3BossInstance:lock_arena(min_x, max_x, min_y, max_y) end

--- Unlock arena camera bounds after defeat (`add_max_x` defaults to `480`; optionally updates `max_y`/`min_y`) and restore player input.
---@param add_max_x? integer
---@param new_max_y? integer
---@param new_min_y? integer
function Sa3BossInstance:unlock_arena(add_max_x, new_max_y, new_min_y) end

--- Enable or disable (`false`/`nil`) seamless vertical wrap looping (`min_y`, `delta` px shift).
---@param min_y integer|false|nil
---@param delta? integer
function Sa3BossInstance:set_vertical_loop(min_y, delta) end

--- Configure dynamic vertical camera span for climbing bosses (e.g. Boss 5), or `false`/`nil` to disable.
---@param threshold_y integer|false|nil
---@param span_below? integer
---@param span_above? integer
---@param max_y_offset? integer
function Sa3BossInstance:set_vertical_cam_span(threshold_y, span_below, span_above, max_y_offset) end

--- Set continuous horizontal auto-scroll `(speed [, accel [, max_speed]])`; `0` stops scrolling and locks arena.
---@param speed number
---@param accel? number
---@param max_speed? number
function Sa3BossInstance:set_scroll(speed, accel, max_speed) end

--- Position the boss relative to the camera `(sx, sy)` (for autorun/scrolling bosses).
---@param sx number
---@param sy number
function Sa3BossInstance:set_screen_pos(sx, sy) end

--- Position the boss in absolute world coordinates `(wx, wy)`.
---@param wx number
---@param wy number
function Sa3BossInstance:set_world_pos(wx, wy) end

--- Create or replace a named sprite/hitbox part on the boss.
---@param name string
---@param opts? Sa3BossPartOpts
---@return Sa3BossPart
function Sa3BossInstance:add_part(name, opts) end

--- Look up an existing boss part by `name`, or `nil`.
---@param name string
---@return Sa3BossPart?
function Sa3BossInstance:get_part(name) end

--- Remove a boss part by `name`; returns `true` if removed.
---@param name string
---@return boolean
function Sa3BossInstance:remove_part(name) end

--- Hide every part on the boss and disable all part collision/attack/hurt boxes.
function Sa3BossInstance:hide_all_parts() end

--- Destroy all active boss projectiles.
function Sa3BossInstance:clear_projectiles() end

--- Run 3-pass collision checks across all visible parts (Pass 1: hurtboxes, Pass 2: solid & `one_way` platforms, Pass 3: attack boxes).
--- Returns `true` if the boss took a hit this frame.
---@return boolean hit
function Sa3BossInstance:check_player_hits() end

--- Check whether any attacking player (or Cheese when `allow_cheese ~= false`) overlaps world rect `(x1, y1, x2, y2)`.
---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param allow_cheese? boolean
---@return Sa3Player? player
---@return boolean via_cheese
function Sa3BossInstance:check_attack_overlap(x1, y1, x2, y2, allow_cheese) end

--- Apply standard boss hit damage/knockback to `player`; returns `true` if damage landed.
---@param player Sa3Player
---@return boolean damaged
function Sa3BossInstance:hurt_player(player) end

--- Clear `player`'s active attack hitbox (`hitboxes[1].index = -1`).
---@param player Sa3Player
function Sa3BossInstance:clear_player_attack_hitbox(player) end

--- Deal `amount` damage (default `1`) to the boss, firing `on_hit` and `on_defeat` if HP reaches 0.
---@param amount? integer
---@param player? Sa3Player
---@param part_name? string
---@return boolean applied
function Sa3BossInstance:damage(amount, player, part_name) end

--- Immediately mark the boss defeated, firing `on_defeat` and `boss_defeated`.
function Sa3BossInstance:defeat() end

--- Transition to `phase` and fire `on_phase_change(self, phase)`.
---@param phase integer
function Sa3BossInstance:set_phase(phase) end

--- Update the arena trigger pan phase (`1` = panning, `2` = arena ready, `3` = abort/destroy boss).
---@param phase integer
function Sa3BossInstance:set_trigger_phase(phase) end

--- Play looping boss music cue `cue`.
---@param cue string
function Sa3BossInstance:set_music(cue) end

--- Play a boss sound cue `cue`.
---@param cue string
function Sa3BossInstance:play_sound(cue) end

--- Stop a boss sound cue `cue`, optionally fading out over `fade_sec` seconds.
---@param cue string
---@param fade_sec? number
function Sa3BossInstance:stop_sound(cue, fade_sec) end

--- Trigger a GBA screen shake `(amp?, decay?, sine_step?, duration?, flags?)`.
---@param amp? integer
---@param decay? integer
---@param sine_step? integer
---@param duration? integer
---@param flags? integer
function Sa3BossInstance:screen_shake(amp, decay, sine_step, duration, flags) end

--- Options table passed to `boss:spawn_projectile(opts)`.
---@class Sa3BossProjectileOpts
---@field x? number World X (or screen X when `screen_relative = true`; defaults to boss position).
---@field y? number World Y (or screen Y when `screen_relative = true`; defaults to boss position).
---@field vx? number Horizontal velocity in px/frame (default `0`).
---@field vy? number Vertical velocity in px/frame (default `0`).
---@field gravity? number Vertical acceleration in px/frame^2 (default `0`).
---@field radius? integer Collision radius in pixels (default `8`).
---@field life? integer Lifetime in frames (default `240`).
---@field damage? boolean Whether touching a player deals damage (default `true`; set `false` for visual-only debris/confetti).
---@field anim? string|integer Sprite animation name or legacy ID.
---@field variant? integer 0-based animation variant index (`0..255`, clamped to variant count; default `0`).
---@field flip_h? boolean Horizontal flip (default `false`).
---@field flip_v? boolean Vertical flip (default `false`).
---@field speed? number Sprite animation playback speed multiplier (`0.0..15.0`, default `1.0`).
---@field screen_relative? boolean When `true`, `(x, y)` are relative to the camera viewport (default `false`).

--- Spawn a managed boss projectile (damaging hazard or decorative particle with `damage = false`).
---@param opts Sa3BossProjectileOpts
---@return boolean spawned
function Sa3BossInstance:spawn_projectile(opts) end

--- Spawn a ring group (or configure periodic ring feed) for autorun bosses (`{ every?, count?, spacing?, y?, ahead?, pattern?: "line"|"arc"|"wave", anim? }`).
---@param opts table
function Sa3BossInstance:spawn_rings(opts) end

--- Enable autorun camera/player bounds (`{ min_screen_x?, max_screen_x?, fall_behind_x?, fly?, scroll_speed? }`) or pass `false` to disable.
---@param opts table|false
function Sa3BossInstance:set_autorun(opts) end

--- Fire `on_fall_behind(self, player)` (defaults to active lead player).
---@param player? Sa3Player
function Sa3BossInstance:notify_fall_behind(player) end

--- Trigger the Altar Emerald / Final Boss ending transition.
function Sa3BossInstance:trigger_final_ending() end

--- Trigger the Nonaggression / Extra Boss True Ending transition (clears loop region automatically).
function Sa3BossInstance:trigger_extra_ending() end

--- Initialize Hyper Eggrobo BG0 background layer (Altar Emerald Final Boss).
function Sa3BossInstance:init_bg0_hyper_eggrobo() end

--- Update Hyper Eggrobo BG0 world scroll `(wx, wy)` and optional `visible` flag.
---@param wx number
---@param wy number
---@param visible? boolean
function Sa3BossInstance:set_bg0_scroll(wx, wy, visible) end

--- Clear boss camera freeze & window/BG0 bits.
function Sa3BossInstance:clear_camera_freeze() end

--- Kill players at 0 rings during Nonaggression flight battle.
function Sa3BossInstance:kill_nonaggression_players() end

--- Check whether the Nonaggression launched Eggman shell overlaps `part_name` (default `"core"`).
---@param part_name? string
---@return boolean hit
function Sa3BossInstance:check_extra_eggman_hit(part_name) end

--- Register world coordinates `(wx, wy)` (in pixels, fractional allowed) as an active homing/partner/Cheese target (`Player_OfferEnemyTarget`).
---@param wx number
---@param wy number
function Sa3BossInstance:register_homing_target(wx, wy) end

--- Destroy this boss instance and free all parts, projectiles, and rings.
function Sa3BossInstance:destroy() end

--- Definition table for `sa3.bosses.add(id, def)` (`bosses/*.lua`).
---@class Sa3BossDef
---@field hp? integer Default boss HP (`nil` for custom win condition; integer >= 1 otherwise).
---@field style? "arena"|"autorun"|string Boss fight style.
---@field invuln_frames? integer Default invulnerability frames after a hit.
---@field pinch_hp? integer Optional HP threshold for pinch phase/music.
---@field music? string Boss music cue name.
---@field pinch_music? string Pinch music cue name.
---@field clear_music? string Boss clear jingle cue name.
---@field sounds? table<string, string|false>
---@field tunables? table
---@field on_intro? fun(self: Sa3BossInstance)
---@field on_update? fun(self: Sa3BossInstance)
---@field on_hit? fun(self: Sa3BossInstance, player: Sa3Player, part_name: string)
---@field on_phase_change? fun(self: Sa3BossInstance, phase: integer)
---@field on_defeat? fun(self: Sa3BossInstance)
---@field on_fall_behind? fun(self: Sa3BossInstance, player: Sa3Player)
---@field on_despawn? fun(self: Sa3BossInstance)
---@field on_mp_sync? fun(self: Sa3BossInstance, event: string, data: table)

--- `sa3.bosses` registry & runtime boss helpers.
---@class Sa3Bosses
---@field add fun(id: string, def: Sa3BossDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3BossDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3BossDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field spawn fun(id: string, x_or_opts?: number|table, y?: number, initial_phase?: integer): Sa3BossInstance?, string? Spawn boss `id` at `(x, y [, initial_phase])` or with an options table (trigger phase defaults to `2`).
---@field set_trigger_phase fun(handle: Sa3BossInstance?, phase: integer): boolean Update an active boss's trigger pan phase (`1` = panning, `2` = ready, `3` = abort/destroy); returns `false` if no longer active.
---@field active fun(): Sa3BossInstance[] Return list of all currently active boss instances.
---@field count fun(): integer Return count of currently active boss instances.
---@field set_loop_region fun(loop_x0: integer, loop_x1: integer) Enable seamless horizontal world looping between `loop_x0` and `loop_x1`.
---@field clear_loop_region fun() Disable the active horizontal loop region.
---@field get_loop_region fun(): Sa3BossLoopRegion? Return current horizontal loop region info, or `nil`.
---@field get_autorun_state fun(): Sa3BossAutorunState? Return active autorun boss parameters & viewport info, or `nil`.

-- ============================================================================
-- Worlds & Hubs (Step 5A / 5C)
-- ============================================================================

---@class Sa3WorldActDef
---@field stage_id string Stage ID in `sa3.stages`.
---@field level_id? integer Optional legacy numeric level ID.
---@field name? string Display name (e.g. `"ACT 1"`, `"ACT 4"`).
---@field emblem? string Optional act emblem picture/animation ID.
---@field music? string Act music cue name.
---@field pinch_music? string Boss pinch music cue name.
---@field clear_music? string Stage/boss clear jingle cue name.
---@field medal_times? { gold: integer, silver: integer, bronze?: integer }|integer[] Clear times in frames (60 fps).
---@field seamless_next? boolean If true, transition directly to next act/boss without results screen.
---@field next_stage_id? string Explicit next stage ID for `seamless_next`.
---@field team_size? 1|2 Optional stage-level solo/duo override.
---@field is_hub? boolean True if this stage is a hub.

---@class Sa3WorldDef
---@field name string World display name.
---@field zone_number? integer Optional legacy engine zone index (`0..7`).
---@field order? integer Progression / display order.
---@field team_size? 1|2 World-level team size (`1` = solo, `2` = duo).
---@field is_hub? boolean True for overworld-hub-only worlds (e.g. `"sonic_factory"`).
---@field hub_stage? string Optional playable world hub stage ID.
---@field hub_level_id? integer Optional legacy level ID for `hub_stage`.
---@field hub_music? string Hub music cue name.
---@field hub_icon? string World icon sprite/picture ID.
---@field special_stage? string Optional special stage ID.
---@field special_stage_music? string Special stage music cue name.
---@field unlock_sound? string Unlock cue name.
---@field portal_sound? string Portal entry cue name.
---@field collectibles? { chao?: integer, special_rings?: integer }
---@field time_attack? boolean|{ enabled?: boolean, group?: string }
---@field title_card? string|{ banner?: string, draw?: fun(ctx: Sa3ScreenContext, world: Sa3WorldDef, act: Sa3WorldActDef?, team: table) }
---@field acts? Sa3WorldActDef[] Variable-length act list (`1..N`).
---@field boss_stages? Sa3WorldActDef[] Zero, one, or more boss stages.
---@field bonus_stages? Sa3WorldActDef[] Bonus stages (capsule / enemies / custom).
---@field boss_unlock? fun(world: Sa3WorldDef, save: Sa3Save): boolean Predicate gating boss access.

---@class Sa3Worlds
---@field add fun(id: string, def: Sa3WorldDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3WorldDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3WorldDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?

---@class Sa3HubPortalDef
---@field target_world? string Target world ID.
---@field target_stage? string Target stage ID.
---@field x? number Portal X position in pixels.
---@field y? number Portal Y position in pixels.
---@field icon? string Portal icon sprite/picture ID.
---@field sound? string Portal entry sound cue.
---@field is_unlocked? fun(save: Sa3Save): boolean
---@field on_enter? fun(portal_id: string, player: Sa3Player)

---@class Sa3HubDef
---@field name? string Hub display name.
---@field stage_id string Stage ID of the hub map.
---@field music? string Hub music cue name.
---@field portals? table<string, Sa3HubPortalDef> Keyed portal definitions (merges cleanly across overwrites).
---@field on_portal_enter? fun(portal_id: string, player: Sa3Player)

---@class Sa3Hubs
---@field add fun(id: string, def: Sa3HubDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3HubDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3HubDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field open_character_select fun(opts?: string|{ mode?: "sonic_factory"|"story"|"time_attack"|"coop" })
---@field for_stage fun(stage_id_or_level: string|integer): string? Return registered hub ID for a stage ID or numeric level, or `nil`.
---@field active fun(): string? Return the currently active hub ID, or `nil`.
---@field portals fun(hub_id: string): string[] Return all enabled portal IDs for `hub_id`.
---@field is_portal_unlocked fun(hub_id: string, portal_id: string): boolean Evaluate whether `portal_id` in `hub_id` is unlocked.
---@field enter_portal fun(hub_id: string, portal_id: string, player_idx?: integer): boolean Trigger `portal_id` in `hub_id` for `player_idx`.
---@field cycle_portal fun(hub_id: string, portal_id: string, delta?: integer): boolean Cycle a multi-target portal's selected destination by `delta` (default `1`).

-- ============================================================================
-- Cutscenes, Endings, Credits & Campaigns (Step 6A / 6B / 6C)
-- ============================================================================

---@class Sa3CutsceneActor
---@field move_to fun(self: Sa3CutsceneActor, x: number, y: number, frames?: integer, wait?: boolean)
---@field set_pos fun(self: Sa3CutsceneActor, x: number, y: number)
---@field get_pos fun(self: Sa3CutsceneActor): number?, number?
---@field set_anim fun(self: Sa3CutsceneActor, slot_or_anim: string|integer, fallback_slot_or_variant?: string|integer)
---@field set_flip fun(self: Sa3CutsceneActor, h: boolean, v?: boolean)
---@field set_visible fun(self: Sa3CutsceneActor, visible: boolean)
---@field destroy fun(self: Sa3CutsceneActor)

--- Options table passed to `cs:gba_sprite(anim, variant, opts)`.
---@class Sa3CutsceneGbaSpriteOpts
---@field x? integer Initial screen X coordinate.
---@field y? integer Initial screen Y coordinate.
---@field oam_flags? integer Raw GBA OAM flags (`SPRITE_OAM_ORDER_BITS(n)`).
---@field frame_flags? integer Raw GBA `Sprite.frameFlags`.
---@field anim_speed? integer Raw Q4.4 animation speed (`16` = 1.0x).
---@field colors_group? string Colour group name for `Colors_Row(group, row)`.
---@field colors_row? integer Palette row index for `colors_group` (default `0`).
---@field update? boolean Run `SpriteAnim_Step` immediately on creation.

--- Raw GBA OAM sprite handle created by `cs:gba_sprite(...)` (`mod_cutscenes_gba.c`).
---@class Sa3CutsceneGbaSprite
local Sa3CutsceneGbaSprite = {}

--- Set numeric animation ID, variant (default `0`), and optional reset flag (default `true`).
---@param anim integer
---@param variant? integer
---@param reset? boolean
function Sa3CutsceneGbaSprite:set_anim(anim, variant, reset) end

--- Set screen position `(x, y)`.
---@param x integer
---@param y integer
function Sa3CutsceneGbaSprite:set_pos(x, y) end

--- Write raw `oamFlags`.
---@param flags integer
function Sa3CutsceneGbaSprite:set_oam_flags(flags) end

--- Write raw `frameFlags`.
---@param flags integer
function Sa3CutsceneGbaSprite:set_frame_flags(flags) end

--- Bitwise-OR `mask` into `frameFlags`.
---@param mask integer
function Sa3CutsceneGbaSprite:or_frame_flags(mask) end

--- Clear `mask` bits from `frameFlags`.
---@param mask integer
function Sa3CutsceneGbaSprite:clear_frame_flags(mask) end

--- Bind `Colors_Row(group, row)` onto this sprite.
---@param group string
---@param row? integer
function Sa3CutsceneGbaSprite:set_colors_row(group, row) end

--- Reset animation (`prevVariant = -1`).
function Sa3CutsceneGbaSprite:reset_anim() end

--- Advance GBA sprite animation (`SpriteAnim_Step`) and return the `AnimStepResult` integer.
---@return integer result
function Sa3CutsceneGbaSprite:update() end

--- Apply affine `SpriteXform_Apply` with `(rotation, q_scale_x, q_scale_y [, x, y])`.
---@param rotation integer
---@param q_scale_x integer
---@param q_scale_y integer
---@param x? integer
---@param y? integer
function Sa3CutsceneGbaSprite:transform(rotation, q_scale_x, q_scale_y, x, y) end

--- Submit this sprite to OAM (`SpriteDraw_Emit`).
function Sa3CutsceneGbaSprite:display() end

--- Cutscene sequencer & GBA PPU hardware context (`cs`) passed to `Sa3CutsceneDef.run`.
---@class Sa3CutsceneContext
---@field valid boolean `true` while this cutscene is active (read-only).
---@field id string Registered cutscene ID (read-only).
---@field mode "fullscreen"|"in_stage" Playback mode (read-only).
---@field frame integer Elapsed cutscene frame count (read-only).
---@field skipped boolean `true` if skipped via START (read-only).
---@field zoom number Current cutscene overlay zoom scale (read-only).
---@field config? Sa3CutsceneDef Copy of the registered cutscene definition (read-only).
-- Core coroutine sequencer methods (`mod_cutscenes.c`)
---@field wait fun(self: Sa3CutsceneContext, frames?: integer)
---@field wait_until fun(self: Sa3CutsceneContext, pred: fun(): boolean)
---@field skip_allowed fun(self: Sa3CutsceneContext, allow: boolean)
---@field is_skip_allowed fun(self: Sa3CutsceneContext): boolean
---@field was_skipped fun(self: Sa3CutsceneContext): boolean
---@field lock_input fun(self: Sa3CutsceneContext, lock: boolean)
---@field pause_stage fun(self: Sa3CutsceneContext, pause: boolean)
---@field fade_in fun(self: Sa3CutsceneContext, frames?: integer, color?: Sa3Color)
---@field fade_out fun(self: Sa3CutsceneContext, frames?: integer, color?: Sa3Color)
---@field camera_move fun(self: Sa3CutsceneContext, x: number, y: number, frames?: integer, wait?: boolean)
---@field camera_zoom fun(self: Sa3CutsceneContext, zoom: number, frames?: integer, wait?: boolean)
---@field camera_shake fun(self: Sa3CutsceneContext, intensity: integer, frames?: integer, wait?: boolean)
---@field spawn_actor fun(self: Sa3CutsceneContext, sprite_or_char: string|integer, x: number, y: number, opts?: { world_space?: boolean }): Sa3CutsceneActor
---@field set_bg fun(self: Sa3CutsceneContext, tilemap_or_png: string|integer|false|nil, layer?: integer, sx?: integer, sy?: integer)
---@field scroll_bg fun(self: Sa3CutsceneContext, layer: integer, sx: integer, sy: integer)
---@field draw_overlay fun(self: Sa3CutsceneContext, fn: (fun(hud: Sa3Hud, w: integer, h: integer))?)
---@field say fun(self: Sa3CutsceneContext, speaker: string, portrait: string|false|nil, text: string, opts?: table)
---@field choice fun(self: Sa3CutsceneContext, speaker: string, prompt: string, options: string[], opts?: table): integer, string
---@field play_music fun(self: Sa3CutsceneContext, cue: string, opts?: table): boolean
---@field fade_music fun(self: Sa3CutsceneContext, frames?: integer)
---@field play_sound fun(self: Sa3CutsceneContext, cue: string, opts?: table): boolean
---@field play_voice fun(self: Sa3CutsceneContext, cue: string, opts?: table): boolean
---@field unlock_character fun(self: Sa3CutsceneContext, char_id: string): boolean
---@field set_flag fun(self: Sa3CutsceneContext, key: string, val: any)
---@field get_flag fun(self: Sa3CutsceneContext, key: string): any
-- GBA PPU / HBlank / NotifTextState / Portrait hardware bridge (`mod_cutscenes_gba.c`)
---@field gba_sprite fun(self: Sa3CutsceneContext, anim: integer, variant?: integer, opts?: Sa3CutsceneGbaSpriteOpts): Sa3CutsceneGbaSprite Create a raw GBA OAM sprite handle.
---@field set_dispcnt fun(self: Sa3CutsceneContext, val: integer) Write `gDisplayControl`.
---@field get_dispcnt fun(self: Sa3CutsceneContext): integer Read `gDisplayControl`.
---@field set_bgcnt fun(self: Sa3CutsceneContext, bg: integer, val: integer) Write `gBgControlRegs[bg]` (`0..3`).
---@field bg_scroll fun(self: Sa3CutsceneContext, bg: integer, x: integer, y: integer) Write `gBgScrollShadow[bg]` (`0..3`).
---@field bg_load_tilemap fun(self: Sa3CutsceneContext, bg: integer, tilemap_id: integer, tiles_off?: integer, map_off?: integer, flags?: integer, target_x?: integer, target_y?: integer) Load a GBA tilemap onto BG `0..3`.
---@field bg_clear_tilemap fun(self: Sa3CutsceneContext, bg: integer, fill_tile?: integer, x0?: integer, y0?: integer, x1?: integer, y1?: integer) Configure BG tilemap clear region for `bg` (`0..3`).
---@field zero_bg_char_tile0 fun(self: Sa3CutsceneContext, bg: integer) Zero-fill character tile 0 of `bg` (`0..3`).
---@field set_win_reg fun(self: Sa3CutsceneContext, reg: integer, val: integer) Write `gWindowRegs[reg]` (`0..5`).
---@field or_win_reg fun(self: Sa3CutsceneContext, reg: integer, val: integer) Bitwise-OR `val` into `gWindowRegs[reg]` (`0..5`).
---@field set_blend fun(self: Sa3CutsceneContext, bldcnt?: integer, bldalpha?: integer, bldy?: integer) Update `gBlendRegs` (`nil` preserves a register).
---@field get_bld_y fun(self: Sa3CutsceneContext): integer Read `gBlendRegs.fadeAmount`.
---@field set_bg_color fun(self: Sa3CutsceneContext, idx: integer, color555: integer, raw_direct?: boolean) Write BG palette entry `0..255` (converted via `PaletteFilter_MapColor` unless `raw_direct` is true).
---@field clear_bg_pal01 fun(self: Sa3CutsceneContext) Zero hardware `BG_PLTT[0..1]`.
---@field apply_road_palette fun(self: Sa3CutsceneContext, pal_id: integer) Load boot/opening 3D road palette `0..7` into `gBgPaletteShadow[0..31]`.
---@field apply_unlock_bg_palette fun(self: Sa3CutsceneContext, idx: integer) Load character-unlock BG palette `0..2` into `gBgPaletteShadow[16..47]`.
---@field set_native_viewport fun(self: Sa3CutsceneContext, enable: boolean) Toggle forced 240x160 native GBA viewport for pixel-exact cutscenes.
---@field init_hblank_road fun(self: Sa3CutsceneContext) Allocate/initialize HBlank affine perspective road tables.
---@field update_hblank_road fun(self: Sa3CutsceneContext, horizon_y: integer, cam_x: integer, scroll_x: integer, scroll_y: integer) Arm and update per-scanline BG2 perspective road HBlank DMA.
---@field clear_hblank fun(self: Sa3CutsceneContext) Disarm cutscene HBlank DMA copy.
---@field notif_begin fun(self: Sa3CutsceneContext, slot: 0|1, text_id: integer, x: integer, y: integer, auto_advance?: boolean) Start a GBA `NotifTextState` typewriter sequence in slot `0` or `1`.
---@field notif_step fun(self: Sa3CutsceneContext, slot?: 0|1): boolean Advance `NotifTextState` slot; returns `true` when finished.
---@field notif_draw fun(self: Sa3CutsceneContext, slot?: 0|1) Draw `NotifTextState` slot sprites (`NotificationText_Draw`).
---@field notif_has_chars fun(self: Sa3CutsceneContext, slot?: 0|1): boolean Return `true` if `NotifTextState` slot has visible characters.
---@field notif_clear fun(self: Sa3CutsceneContext, slot?: 0|1) Clear visible characters in `NotifTextState` slot.
---@field portrait_spawn fun(self: Sa3CutsceneContext, tag: integer, mode: integer, qx: integer, qy: integer) Spawn the GBA big character portrait task (`CharPortrait_Create`).
---@field portrait_update fun(self: Sa3CutsceneContext, tag?: integer, mode?: integer, qx?: integer, qy?: integer) Update live parameters of the active portrait task.
---@field portrait_close fun(self: Sa3CutsceneContext) Dismiss the active portrait task.
---@field stop_all_audio fun(self: Sa3CutsceneContext) Stop all active m4a players (`m4aMPlayAllStop`).
---@field play_m4a fun(self: Sa3CutsceneContext, song_id: integer) Start a numeric m4a song/SFX (`m4aSongNumStart`).
---@field fade_m4a fun(self: Sa3CutsceneContext, speed?: integer) Fade out BGM and SE1..SE3 m4a players (default `speed = 5`).
---@field set_opening_skippable fun(self: Sa3CutsceneContext, val: integer) Write `gStageData.openingSkippable` (e.g. boot intro START-skip gate).
---@field get_stage_info fun(self: Sa3CutsceneContext): { zone: integer, act: integer, player_index: integer, language: integer, display_width: integer, display_height: integer } Return current stage/language/viewport metadata.
---@field pressed_a fun(self: Sa3CutsceneContext): boolean Return `true` if GBA `A` button was pressed this frame.
---@field pressed_start fun(self: Sa3CutsceneContext): boolean Return `true` if GBA `START` button was pressed this frame.
---@field opening_roster fun(self: Sa3CutsceneContext): { leader_run_anim: integer, leader_run_variant: integer, partner_run_anim: integer, partner_run_variant: integer, playable: { char_id: integer, tag_index: integer, name_anim: integer, name_variant: integer }[] } Return mod-safe playable roster and perspective-run anims for opening cutscenes.
---@field teardown_stage_keep_cutscene fun(self: Sa3CutsceneContext) Tear down active gameplay stage tasks while keeping this cutscene task alive.
---@field save_reset_step fun(self: Sa3CutsceneContext) Perform save-reset clear and flush step.
---@field finish_save_reset_to_title fun(self: Sa3CutsceneContext) Transition cleanly from save-reset cutscene to the title screen.

---@class Sa3CutsceneDef
---@field skippable? boolean Whether START skips this cutscene by default.
---@field run fun(cs: Sa3CutsceneContext, opts?: table)
---@field on_skip? fun(cs: Sa3CutsceneContext, opts?: table)
---@field on_complete? fun(skipped: boolean)

---@class Sa3Cutscenes
---@field add fun(id: string, def: Sa3CutsceneDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3CutsceneDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3CutsceneDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field play_fullscreen fun(id: string, opts?: table): boolean
---@field play_in_stage fun(id: string, opts?: table): boolean
---@field is_playing fun(id?: string): boolean Return `true` if cutscene `id` (or any cutscene if omitted) is playing.
---@field stop fun(as_skip?: boolean) Stop the currently playing cutscene (`as_skip = true` runs `on_skip` hooks).
---@field get_flag fun(key: string): any Read a cutscene progression flag.
---@field set_flag fun(key: string, val: any) Write a cutscene progression flag.

--- Context table passed to `Sa3EndingDef.condition(save, ctx)` and `sa3.endings.evaluate(ctx)`.
---@class Sa3EndingEvalCtx
---@field campaign_id? string Active campaign ID.
---@field leader_id? string Leader character string ID.
---@field partner_id? string Partner character string ID.
---@field ending_kind? "normal"|"true"|string Ending trigger kind (`"normal"` for Altar Emerald, `"true"` for Nonaggression).
---@field level_id? integer Triggering numeric level ID (`71` Altar Emerald, `72` Nonaggression).

--- Definition table for `sa3.endings.add(id, def)` (`endings/*.lua`).
---@class Sa3EndingDef
---@field priority? integer Higher priority endings are checked first (default `0`; vanilla uses `1` normal / `5` true).
---@field condition? fun(save: Sa3Save, ctx?: Sa3EndingEvalCtx): boolean Optional predicate; omitted matches unconditionally.
---@field screen? string Optional Lua screen ID (e.g. `"ending_pre_credits"`, `"ending_sequence"`) opened directly when triggered.
---@field screen_mode? integer Optional mode integer passed to `screen` as `params.mode` / `params.mode_id` (default `0`).
---@field cutscene? string Optional fullscreen cutscene ID to play (chains into `credits` -> `next_screen`).
---@field credits? string Optional credits roll ID to open (`credits/*.lua`).
---@field credits_id? string Alias for `credits`.
---@field next_screen? string Screen opened after completion (default `"title"`).

--- `sa3.endings` registry & runtime evaluation/triggering helpers.
---@class Sa3Endings
---@field add fun(id: string, def: Sa3EndingDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3EndingDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3EndingDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field evaluate fun(ctx?: Sa3EndingEvalCtx): string? Return the highest-priority matching ending ID, or `nil`.
---@field trigger fun(id: string): boolean Launch ending `id` (`screen` -> `cutscene` -> `credits` -> `next_screen`).
---@field trigger_best fun(ctx?: Sa3EndingEvalCtx): string? Evaluate and trigger the best matching ending; returns its ID or `nil`.

--- Definition table for `sa3.credits.add(id, def)` (`credits/*.lua`).
---@class Sa3CreditsDef
---@field music? string Credits music cue name.
---@field next_screen? string Screen opened when credits finish (default `"title"`).
---@field scroll_speed? number Vertical scroll speed in pixels/frame (default `0.5`).
---@field show_characters? boolean Show character showcase alongside credits (default `true`).
---@field screen? string Optional Lua screen ID hosting this credits roll (default `"credits"`).
---@field entries table[] Credits lines, headings, roles, names, or illustrations.
---@field on_complete? fun() Optional completion callback.

--- `sa3.credits` registry & launcher.
---@class Sa3Credits
---@field add fun(id: string, def: Sa3CreditsDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3CreditsDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3CreditsDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field open fun(id: string): boolean Open registered credits roll `id` on its Lua screen.

---@class Sa3CollectibleItemDef
---@field id string Unique item ID within the collectible set (e.g. `"emerald_0"`, `"sol_0"`).
---@field index integer 0-based index.
---@field name? string Display name (e.g. `"Red Chaos Emerald"`).
---@field color? string Optional color label (e.g. `"red"`).
---@field world? string Optional associated world ID (e.g. `"route_99"`).
---@field sprite? string Optional sprite animation name.
---@field hud_variant? integer Optional HUD sprite variant index.
---@field collected? boolean Populated by `sa3.emeralds.list()` / `sa3.campaigns.get_collectibles()`.

---@class Sa3CollectibleSetDef
---@field namespace? string Canonical save namespace under `sa3.save` collectibles (defaults to key).
---@field aliases? string[] Optional namespace aliases (e.g. `{ "sa3.emeralds", "emerald" }`).
---@field key_prefix? string Prefix for numeric-index keys (e.g. `"emerald_"`).
---@field total? integer Total items needed for completion (defaults to `#items`; `0` disables).
---@field count? integer Alias for `total`.
---@field items? (Sa3CollectibleItemDef|string)[] Ordered collectible item descriptors.

---@class Sa3CampaignChapterDef
---@field id string Chapter identifier.
---@field name string Display name.
---@field worlds string[] Ordered world IDs in this chapter.
---@field team_size? 1|2 Solo or duo default for this chapter.
---@field boss_style? "arena"|"autorun"|"custom"
---@field hub_mode? "playable_stage"|"world_map"|"linear"
---@field overworld_hub? string Overworld hub ID (for `"playable_stage"`).
---@field initial_roster? string[] Unlocked character IDs when starting this chapter.
---@field collectible_namespace? string|false Namespace for chapter collectibles in save store (or `false` for none).

---@class Sa3CampaignDef
---@field name string Campaign display name.
---@field description? string Campaign description.
---@field start_screen? string Initial screen ID after boot.
---@field intro_cutscene? string New-game opening cutscene ID.
---@field chapters Sa3CampaignChapterDef[]
---@field collectibles? table<string, Sa3CollectibleSetDef>|false Campaign-defined collectible sets (e.g. Chaos Emeralds, Sol Emeralds, Time Stones).
---@field emeralds? Sa3CollectibleSetDef|false Optional shorthand for the primary collectible set (`false` disables emeralds).
---@field has_all_collectibles? fun(self: Sa3CampaignDef, save: Sa3Save, ns?: string): boolean
---@field extra_boss_unlocked? fun(self: Sa3CampaignDef, save: Sa3Save, leader_id?: string): boolean
---@field special_stage_select_unlocked? fun(self: Sa3CampaignDef, save: Sa3Save): boolean
---@field true_ending_unlocked? fun(self: Sa3CampaignDef, save: Sa3Save): boolean
---@field on_stage_complete? fun(campaign: Sa3CampaignDef, ctx: table): table?

---@class Sa3Campaigns
---@field add fun(id: string, def: Sa3CampaignDef)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: Sa3CampaignDef)
---@field disable fun(id: string)
---@field get fun(id: string): Sa3CampaignDef?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?
---@field set_active fun(id: string): boolean
---@field get_active fun(): string?
---@field get_chapter fun(): table?
---@field set_chapter fun(chapter_id: string): boolean
---@field advance_chapter fun(next_id?: string): boolean
---@field starting_team fun(): string?, string?
---@field get_collectibles fun(ns?: string): Sa3CollectibleSetDef? Return the active campaign's collectible set metadata & collected flags.
---@field has_all_collectibles fun(ns?: string): boolean Check whether all collectibles in `ns` (or active chapter's namespace) are collected.
---@field check_extra_boss_unlock fun(leader_id?: string): boolean Evaluate the active campaign's Extra Boss unlock predicate.
---@field check_special_stage_select_unlock fun(): boolean Evaluate the active campaign's Special Stage Select unlock predicate.
---@field check_true_ending_unlock fun(): boolean Evaluate the active campaign's True Ending unlock predicate.

-- ============================================================================
-- Rules, Items, Collectibles, Modes & Strings (Step 4D / 6D)
-- (Sa3SaveStore is unified with Sa3Save in `docs/types/sa3_save.lua`.)
-- ============================================================================

---@class Sa3LanguageDef
---@field id? string Language code (e.g. `"en"`, `"jp"`, `"pt_br"`).
---@field name string Display label shown in language select & options menus.
---@field fallback? string Fallback language code (defaults to `"en"`).
---@field slot? integer Vanilla GBA language slot (`0..5`), if applicable.
---@field fallback_slot? integer Fallback vanilla GBA language slot (`0..5`, defaults to `1` / `"en"`).

---@class Sa3Languages : Sa3GenericRegistry
---@field add fun(code: string, def: Sa3LanguageDef)
---@field overwrite fun(code: string, changes: table)
---@field replace fun(code: string, def: Sa3LanguageDef)
---@field get fun(code: string): Sa3LanguageDef?
---@field current fun(): string Return the active language code (e.g. `"en"`).
---@field set_current fun(code: string): boolean Set the active language code if enabled; returns `true` on success.
---@field index_of fun(code: string): integer? Return the 0-based index among enabled languages, or `nil`.
---@field code_for_index fun(index: integer): string? Return the language code at 0-based enabled index `index`, or `nil`.
---@field fallback_slot fun(code: string): integer Resolve the vanilla GBA fallback slot (`0..5`) for `code`.
---@field fallback_code fun(code: string): string Resolve the immediate fallback language code for `code` (defaults to `"en"`).

---@class Sa3Strings : Sa3GenericRegistry
---@field t fun(key: string, lang?: string): string Translate `key` with fallback chain `lang -> fallback -> ... -> "en" -> key`.
---@field set_language fun(lang: string) Set the active string/language code (synced with `sa3.languages`).
---@field get_language fun(): string Return the active string/language code.

---@class Sa3Notifications : Sa3GenericRegistry
---@field show fun(text_or_id: string, frames?: integer) Show a toast notification (resolves registered notification IDs' `.text` field; default `180` frames).
---@field active fun(): string?, integer? Return `(text, remaining_frames)` for the active notification, or `nil`.
---@field clear fun() Dismiss the active notification immediately.

---@class Sa3GenericRegistry
---@field add fun(id: string, def: table)
---@field overwrite fun(id: string, changes: table)
---@field replace fun(id: string, def: table)
---@field disable fun(id: string)
---@field get fun(id: string): table?
---@field list fun(): string[]
---@field info fun(id: string): Sa3ContentInfo?

---@class Sa3Emeralds
---@field has fun(index_or_id: integer|string): boolean Check whether collectible `index_or_id` (0-based index or item ID) is collected in the active campaign.
---@field collect fun(index_or_id: integer|string): boolean Mark collectible `index_or_id` as collected in the active campaign; returns `true` if newly collected.
---@field count fun(): integer Return the number of collected items in the active campaign's collectible set.
---@field total fun(): integer Return the total number of items defined by the active campaign (`7` in vanilla SA3, `0` if none).
---@field mask fun(): integer Return the bitmask of collected items in the active campaign's collectible set.
---@field all fun(): boolean Return `true` when all items in the active campaign's collectible set are collected.
---@field namespace fun(): string? Return the active campaign's canonical collectible namespace (e.g. `"chaos_emeralds"`), or `nil` if none.
---@field list fun(): Sa3CollectibleItemDef[] Return item descriptors with live `collected` flags for the active campaign.

---@class Sa3Collectibles : Sa3GenericRegistry
---@field collect fun(kind: string, world_or_key?: string|integer, index_or_delta?: integer): boolean Record a collected item (e.g. `"chao"`, `"special_key"`, `"sa3.emeralds"`).
---@field has fun(namespace: string, index_or_key: string|integer, sub_index?: integer): boolean Check whether a collectible has been collected.

-- ============================================================================
-- Special Stages, Bonus Games & MP Modes (`sa3.special_stage`, `sa3.bonus_games`, `sa3.mp_modes`)
-- ============================================================================

--- Launch parameters passed to a Special Stage's `on_enter(st, ss, params)`.
---@class Sa3SpecialStageParams
---@field character_index integer 0-based roster index of the pilot character.
---@field character_id string Persistent character string ID (e.g. `"sonic"`).
---@field character string Alias for `character_id`.
---@field zone integer 0-based zone index (`0..6` for vanilla).
---@field emerald_index integer 1-based emerald index (`zone + 1`).
---@field world_id string Canonical world string ID (e.g. `"route_99"`).
---@field collected_emeralds integer Bitmask of collected campaign emeralds on entry.
---@field select_mode boolean `true` when entered from Special Stage Select (`gStageData.specialStageFromMenu ~= 0`).
---@field demo_mode boolean `true` during attract/demo playback.

--- Status snapshot returned by `ss:get_status()` / accepted by `ss:set_status(...)`.
---@class Sa3SpecialStageStatus
---@field mode2_active? boolean Whether Mode-2 / Mode-7 rotating floor is active.
---@field can_pause? boolean Whether pressing `START` can open the pause menu.
---@field in_results? boolean Whether the special stage is currently showing results.
---@field stage_state? integer Mirrors `gStageData.stageState` (`3` = active, `9` = checkpoint, `6` = ending).

--- Input snapshot returned by `ss:input()`.
---@class Sa3SpecialStageInput
---@field held integer Raw held GBA key bitmask.
---@field pressed integer Raw newly-pressed GBA key bitmask.
---@field released integer Raw newly-released GBA key bitmask.
---@field left boolean
---@field right boolean
---@field up boolean
---@field down boolean
---@field left_pressed boolean
---@field right_pressed boolean
---@field up_pressed boolean
---@field down_pressed boolean
---@field a boolean
---@field a_pressed boolean
---@field b boolean
---@field b_pressed boolean
---@field jump_held boolean Bound jump button currently held.
---@field jump_pressed boolean Bound jump button pressed this frame.
---@field start_pressed boolean `START` pressed this frame.

--- Options passed to `ss:finish(opts)` for deferred post-tick teardown & transition.
---@class Sa3SpecialStageFinishOpts
---@field action? "hub"|"extra_unlock"|"next_zone"|"retry"|"title"|"stop"|"none" Exit transition action.
---@field next_screen? "hub"|"extra_unlock"|"next_zone"|"retry"|"title"|"stop"|"none" Alias for `action`.
---@field zone? integer Target zone index.
---@field character? integer|string Character roster index or string ID.
---@field collected_emeralds? integer Updated emerald bitmask.
---@field level? integer Optional destination level ID.
---@field warp_id? integer Optional hub return warp ID.
---@field save? boolean Flush save to disk before transitioning.

--- Managed GBA sprite handle created by `ss:sprite(...)`.
---@class Sa3SpSprite
local Sa3SpSprite = {}

--- Set animation ID or name, variant, and optional speed/flags/reset.
---@param anim integer|string
---@param variant? integer
---@param speed? integer
---@param flags? integer
---@param force_reset? boolean
function Sa3SpSprite:set_anim(anim, variant, speed, flags, force_reset) end

--- Reset the sprite animation back to frame 0.
function Sa3SpSprite:reset_anim() end

--- Set raw `frameFlags` on the sprite.
---@param flags integer
function Sa3SpSprite:set_flags(flags) end

--- Return raw `frameFlags` of the sprite.
---@return integer
function Sa3SpSprite:get_flags() end

--- Set OAM draw order priority (`0..31`).
---@param order integer
function Sa3SpSprite:set_oam_order(order) end

--- Set raw `oamFlags` on the sprite.
---@param flags integer
function Sa3SpSprite:set_oam_flags(flags) end

--- Bind a registered colour list by ID onto this sprite.
---@param name string|nil
function Sa3SpSprite:set_colors(name) end

--- Bind a registered look by ID onto this sprite.
---@param name string|nil
function Sa3SpSprite:set_look(name) end

--- Advance the sprite animation one frame; returns `true` when the animation finished.
---@return boolean anim_over
function Sa3SpSprite:update() end

--- Draw a standard (non-transformed) OAM sprite at `(x, y)`.
---@param x integer
---@param y integer
---@param oam_order? integer
function Sa3SpSprite:draw(x, y, oam_order) end

--- Draw a rotated/scaled sprite via GBA affine transform at `(x, y)`.
---@param x integer
---@param y integer
---@param rot10 integer 10-bit rotation angle (`0..1023`).
---@param scale_x_q8 integer Q8.8 horizontal scale (`256` = 1.0x).
---@param scale_y_q8 integer Q8.8 vertical scale (`256` = 1.0x).
---@param frame_flags? integer
---@param oam_order? integer
function Sa3SpSprite:draw_transform(x, y, rot10, scale_x_q8, scale_y_q8, frame_flags, oam_order) end

--- Draw a sprite using explicit affine matrix slot (`0..31`) and matrix `(pa, pb, pc, pd)`.
---@param slot integer Affine matrix slot (`0..31`).
---@param x integer
---@param y integer
---@param pa integer
---@param pb integer
---@param pc integer
---@param pd integer
---@param oam_order? integer
---@param frame_flags? integer
function Sa3SpSprite:draw_affine(slot, x, y, pa, pb, pc, pd, oam_order, frame_flags) end

--- Runtime Special Stage hardware & engine context (`ss`) passed to Special Stage callbacks.
---@class Sa3SpecialStageContext
---@field valid boolean `true` while this special stage host is alive (read-only).
---@field id string Registered special stage ID (read-only).
---@field state table Per-run mutable state table (`== st`, read-only).
---@field params Sa3SpecialStageParams Launch parameters table (read-only).
---@field config table? Deep copy of the registered definition table (read-only).
local Sa3SpecialStageContext = {}

--- Return the live dynamic viewport dimensions `(w, h, cx, cy)`.
---@return integer w
---@return integer h
---@return integer cx
---@return integer cy
function Sa3SpecialStageContext:viewport() end

--- Update reported special-stage status flags (`mode2_active`, `can_pause`, `in_results`, `stage_state`).
---@param status Sa3SpecialStageStatus
function Sa3SpecialStageContext:set_status(status) end

--- Query current reported special-stage status flags.
---@return Sa3SpecialStageStatus
function Sa3SpecialStageContext:get_status() end

--- Write `gStageData.stageState` (`3` = active, `9` = checkpoint, `6` = ending).
---@param v integer
function Sa3SpecialStageContext:set_stage_state(v) end

--- Write `gDisplayControl`.
---@param disp_cnt integer
function Sa3SpecialStageContext:set_mode(disp_cnt) end

--- Read `gDisplayControl`.
---@return integer
function Sa3SpecialStageContext:get_mode() end

--- Write `gBgControlRegs[layer]`.
---@param layer integer BG layer (`0..3`).
---@param bg_cnt integer
function Sa3SpecialStageContext:set_bgcnt(layer, bg_cnt) end

--- Write `gBgScrollShadow[layer]`.
---@param layer integer BG layer (`0..3`).
---@param sx integer
---@param sy integer
function Sa3SpecialStageContext:set_bg_scroll(layer, sx, sy) end

--- Zero-fill VRAM BG screenblock at `screen_base`.
---@param screen_base integer
---@param size_bytes integer
function Sa3SpecialStageContext:clear_bg_screen(screen_base, size_bytes) end

--- Set hardware BG sprite clipping bounds for `layer`.
---@param layer integer
---@param fill integer
---@param x0 integer
---@param y0 integer
---@param x1 integer
---@param y1 integer
function Sa3SpecialStageContext:set_bg_sprite_bounds(layer, fill, x0, y0, x1, y1) end

--- Load a tilemap onto BG `layer`.
---@param layer integer
---@param tilemap_id integer
---@param char_base integer
---@param screen_base integer
---@param tiles_x integer
---@param tiles_y integer
---@param flags integer
---@param bg_cnt? integer
---@param scroll_x? integer
---@param scroll_y? integer
---@param pal_offset? integer
function Sa3SpecialStageContext:set_bg(layer, tilemap_id, char_base, screen_base, tiles_x, tiles_y, flags, bg_cnt, scroll_x, scroll_y, pal_offset) end

--- Pad affine BG tilemap edges to prevent wrap artifacts on widescreen displays.
---@param screen_base integer
function Sa3SpecialStageContext:pad_affine_tilemap_edges(screen_base) end

--- Configure affine BG transform for `bg_slot` (`0|2` = BG2, `1|3` = BG3).
---@param bg_slot integer
---@param rot10 integer
---@param scale_x_q8 integer
---@param scale_y_q8 integer
---@param tex_cx integer
---@param tex_cy integer
---@param scr_x integer
---@param scr_y integer
function Sa3SpecialStageContext:set_bg_affine(bg_slot, rot10, scale_x_q8, scale_y_q8, tex_cx, tex_cy, scr_x, scr_y) end

--- Write raw affine matrix registers `(pa, pb, pc, pd, ref_x, ref_y)` for `bg_slot`.
---@param bg_slot integer
---@param pa integer
---@param pb integer
---@param pc integer
---@param pd integer
---@param ref_x integer
---@param ref_y integer
function Sa3SpecialStageContext:set_bg_affine_raw(bg_slot, pa, pb, pc, pd, ref_x, ref_y) end

--- Compute and arm per-scanline Mode-7 rotating floor + sky HBlank DMA parameters.
---@param cam_x_q16 integer
---@param scroll_z_q16 integer
---@param angle10 integer
---@param cam_y_q8 integer
---@param fov_scale? integer
function Sa3SpecialStageContext:update_floor_hblank(cam_x_q16, scroll_z_q16, angle10, cam_y_q8, fov_scale) end

--- Write one custom scanline row `(pa, pb, pc, pd, ref_x, ref_y)` into the HBlank affine buffer.
---@param y integer Scanline index (`0..h-1`).
---@param pa integer
---@param pb integer
---@param pc integer
---@param pd integer
---@param ref_x integer
---@param ref_y integer
function Sa3SpecialStageContext:set_hblank_row(y, pa, pb, pc, pd, ref_x, ref_y) end

--- Enable HBlank DMA transfer of the custom per-scanline affine buffer onto BG2.
function Sa3SpecialStageContext:enable_hblank_affine() end

--- Disarm BG2 HBlank affine DMA.
function Sa3SpecialStageContext:clear_floor_hblank() end

--- Project a 3D world point matching the Mode-7 perspective; returns `nil` when clipped behind camera.
---@param x_q16 integer
---@param y_q16 integer
---@param z_q12 integer
---@param cam_x_q16 integer
---@param cam_y_q16 integer
---@param angle10 integer
---@param half_w integer
---@param half_h integer
---@param depth_bias integer
---@param horizon_shift_y integer
---@return integer? sx
---@return integer? sy
---@return integer? z_off
---@return integer? pa
---@return integer? pb
---@return integer? pc
---@return integer? pd
---@return integer? row
function Sa3SpecialStageContext:project_3d(x_q16, y_q16, z_q12, cam_x_q16, cam_y_q16, angle10, half_w, half_h, depth_bias, horizon_shift_y) end

--- Set hardware color blending registers (`gBlendRegs`).
---@param bld_cnt integer
---@param bld_alpha integer
---@param bld_y integer
function Sa3SpecialStageContext:set_blend(bld_cnt, bld_alpha, bld_y) end

--- Configure GBA hardware window 0 or 1 bounds (`0..65535`) and optional `WININ`/`WINOUT` masks.
---@param win_idx integer Window index (`0` or `1`).
---@param x0 integer
---@param x1 integer
---@param y0 integer
---@param y1 integer
---@param winin? integer
---@param winout? integer
function Sa3SpecialStageContext:set_win(win_idx, x0, x1, y0, y1, winin, winout) end

--- Set `gWindowRegs[WINREG_WININ]` (`win0_mask | (win1_mask << 8)`).
---@param win0_mask integer
---@param win1_mask? integer
function Sa3SpecialStageContext:set_winin(win0_mask, win1_mask) end

--- Set `gWindowRegs[WINREG_WINOUT]`.
---@param val integer
function Sa3SpecialStageContext:set_winout(val) end

--- Start a screen transition fade.
---@param window integer
---@param flags integer
---@param brightness integer
---@param speed integer
---@param bld_cnt integer
---@param bld_alpha? integer
function Sa3SpecialStageContext:start_fade(window, flags, brightness, speed, bld_cnt, bld_alpha) end

--- Step the active screen fade; returns `"running"` or `"complete"`.
---@return "running"|"complete"
function Sa3SpecialStageContext:update_fade() end

--- Allocate a managed GBA sprite handle (`Sa3SpSprite`) for drawing in this special stage.
---@param anim_id_or_name integer|string
---@param variant? integer
---@param opts? table Optional `{ speed?, flags?, oam_order?, oam_flags?, tiles?, colors?, look? }`.
---@return Sa3SpSprite
function Sa3SpecialStageContext:sprite(anim_id_or_name, variant, opts) end

--- Apply a palette-only animation (such as emerald palette animations `1145..1151`).
---@param anim_id_or_name integer|string
function Sa3SpecialStageContext:apply_palette_anim(anim_id_or_name) end

--- Load special-stage course object placements for `zone` from `misc_store`.
---@param zone integer 0-based zone index (`0..6`).
---@return { id: integer, x: integer, y: integer, z: integer, amp_x: integer, amp_z: integer, kind: integer }[]
function Sa3SpecialStageContext:course_objects(zone) end

--- Load special-stage HUD sprite descriptors & offsets from `misc_store`.
---@return { icons: table[], items: table[], offsets_x: integer[], offsets_y: integer[] }
function Sa3SpecialStageContext:hud_data() end

--- Return pilot character metadata (`index`, `id`, `hud_icon`, `results_name`, `tornado_anims`).
---@param char_idx_or_id integer|string
---@return { index: integer, id: string, hud_icon?: table, results_name?: table, tornado_anims?: table[] }
function Sa3SpecialStageContext:character_info(char_idx_or_id) end

--- Return current frame's input snapshot (`held`, `pressed`, `released`, directional & jump booleans).
---@return Sa3SpecialStageInput
function Sa3SpecialStageContext:input() end

--- Open the engine's pause menu (freezes `on_update` automatically while paused).
function Sa3SpecialStageContext:open_pause() end

--- Return `true` while the pause menu is open.
---@return boolean
function Sa3SpecialStageContext:is_paused() end

--- Play a sound cue by string ID or legacy song number.
---@param id_or_cue integer|string
function Sa3SpecialStageContext:play_sound(id_or_cue) end

--- Play a music cue by string ID or legacy song number.
---@param id_or_cue integer|string
function Sa3SpecialStageContext:play_music(id_or_cue) end

--- Stop a playing sound/music cue by string ID or legacy song number.
---@param id_or_cue integer|string
function Sa3SpecialStageContext:stop_sound(id_or_cue) end

--- Fixed-point SA3 sine table lookup (`angle10` in `0..1023` -> Q2.14 integer).
---@param angle10 integer
---@return integer
function Sa3SpecialStageContext:sin(angle10) end

--- Fixed-point SA3 cosine table lookup (`angle10` in `0..1023` -> Q2.14 integer).
---@param angle10 integer
---@return integer
function Sa3SpecialStageContext:cos(angle10) end

--- Evaluate a piecewise spline table at `t_u16`.
---@param tbl table
---@param t_u16 integer
---@return number
function Sa3SpecialStageContext:spline(tbl, t_u16) end

--- Schedule clean post-tick teardown and transition out of the special stage.
---@param opts? Sa3SpecialStageFinishOpts
function Sa3SpecialStageContext:finish(opts) end

--- Definition table for `sa3.special_stage.add(id, def)` (`special_stages/*.lua`).
---@class Sa3SpecialStageDef
---@field name? string Display name.
---@field music? string Default music cue ID.
---@field tunables? table Optional tunable overrides table.
---@field on_enter? fun(st: table, ss: Sa3SpecialStageContext, params: Sa3SpecialStageParams)
---@field init? fun(st: table, ss: Sa3SpecialStageContext, params: Sa3SpecialStageParams) Alias for `on_enter`.
---@field on_update? fun(st: table, ss: Sa3SpecialStageContext)
---@field update? fun(st: table, ss: Sa3SpecialStageContext) Alias for `on_update`.
---@field on_draw? fun(st: table, ss: Sa3SpecialStageContext, hud: Sa3Hud)
---@field draw? fun(st: table, ss: Sa3SpecialStageContext, hud: Sa3Hud) Alias for `on_draw`.
---@field on_exit? fun(st: table, ss: Sa3SpecialStageContext)
---@field destroy? fun(st: table, ss: Sa3SpecialStageContext) Alias for `on_exit`.
---@field on_test_trigger? fun(st: table, ss: Sa3SpecialStageContext, cmd: string): boolean?

--- Base mode registry shared by `sa3.special_stage`, `sa3.bonus_games`, and `sa3.mp_modes`.
---@class Sa3ModeRegistry : Sa3GenericRegistry
---@field start fun(id: string, params?: table): boolean Launch mode `id` with optional `params`.
---@field launch fun(id: string, params?: table): boolean Alias for `start`.
---@field stop fun() Stop the currently active mode.
---@field is_active fun(): boolean Return `true` if a mode in this registry is currently active.
---@field active_id fun(): string? Return the active mode ID, or `nil`.

--- `sa3.special_stage` registry + standalone math helpers.
---@class Sa3SpecialStage : Sa3ModeRegistry
---@field project fun(x: number, y: number, z: number, cam_x: number, cam_y: number, cam_z: number, yaw_rad: number, fov?: number): number?, number?, number? Perspective projection helper (`sx, sy, scale` or `nil`).
---@field floor_affine fun(yaw_rad: number, scale_x?: number, scale_y?: number, ref_x?: number, ref_y?: number): integer, integer, integer, integer, integer, integer Compute Mode-7 BG2 affine matrix (`pa, pb, pc, pd, rx, ry`).
---@field spline_eval fun(tbl: table, t_u16: integer): number Evaluate a spline table at `t_u16`.

--- Options accepted by `sa3.bonus_games.finish(opts)`.
---@class Sa3BonusGameFinishOpts
---@field won? boolean Optional win indicator.
---@field lives? integer Extra lives awarded to the player on exit.
---@field warp_id? integer Hub return warp ID.
---@field skip_fade? boolean Skip the exit screen fade when `true`.

--- Definition table for `sa3.bonus_games.add(id, def)` (`bonus_games/*.lua`).
---@class Sa3BonusGameDef
---@field name? string Display name.
---@field music? string Music cue ID.
---@field mode? "lua"|"c" Set `"lua"` to run standalone `sa3.bonus_games` callbacks instead of the vanilla Lua bonus-game object script.
---@field use_vanilla_c? boolean Legacy alias for `mode`: set `false` to run standalone `sa3.bonus_games` callbacks instead of the vanilla Lua bonus-game object script.
---@field tunables? table Optional tunable overrides (`time_limit_frames`, `target_score`, `target_scores`, `target_enemies`, `lives_tier_fast_frames`, `lives_tier_mid_frames`, `lives_tier_fast`, `lives_tier_mid`, `lives_tier_base`, `return_warp_id`).
---@field on_enter? fun(st: table, params: table)
---@field on_update? fun(st: table)
---@field on_draw? fun(st: table, hud: Sa3Hud)
---@field on_exit? fun(st: table)

--- `sa3.bonus_games` registry + completion/override helpers.
---@class Sa3BonusGames : Sa3ModeRegistry
---@field finish fun(opts?: Sa3BonusGameFinishOpts) Finish the active Lua bonus game, awarding lives and returning to the hub.
---@field has_override fun(id: string): boolean Return `true` if `id` is overridden to run standalone Lua bonus-game callbacks.
---@field consume_result fun(): boolean, integer, integer, boolean Consume the pending bonus-game result `(ready, lives, warp_id, skip_fade)`.

--- GBA `NotifTextState` dialogue renderer (`sa3.objects.notif_new`).
---@class Sa3NotificationText
---@field step fun(self: Sa3NotificationText): boolean
---@field draw fun(self: Sa3NotificationText)
---@field is_waiting fun(self: Sa3NotificationText): boolean
---@field destroy fun(self: Sa3NotificationText)

--- Broken bonus capsule halves renderer (`sa3.objects.bonus_capsule_halves_new`).
---@class Sa3BonusCapsuleHalves
---@field step_and_draw fun(self: Sa3BonusCapsuleHalves, half_idx: 0|1, sx: number, sy: number)
---@field destroy fun(self: Sa3BonusCapsuleHalves)

--- `sa3.mp_modes` registry.
---@class Sa3MpModes : Sa3ModeRegistry

-- ============================================================================
-- Top-Level `sa3` Namespace Extensions
-- ============================================================================

---@class Sa3
---@field screens Sa3Screens
---@field stages Sa3Stages
---@field stage_fx Sa3StageFx
---@field tiles Sa3Tiles
---@field camera_behaviors Sa3CameraBehaviors
---@field objects Sa3Objects
---@field collision Sa3Collision
---@field rng Sa3Rng
---@field mp Sa3Mp
---@field players Sa3Players
---@field enemies Sa3Enemies
---@field projectiles Sa3Projectiles
---@field bosses Sa3Bosses
---@field worlds Sa3Worlds
---@field hubs Sa3Hubs
---@field cutscenes Sa3Cutscenes
---@field campaigns Sa3Campaigns
---@field endings Sa3Endings
---@field credits Sa3Credits
---@field save_store Sa3SaveStore
---@field emeralds Sa3Emeralds
---@field rules Sa3GenericRegistry
---@field items Sa3GenericRegistry
---@field collectibles Sa3Collectibles
---@field special_stage Sa3SpecialStage
---@field bonus_games Sa3BonusGames
---@field mp_modes Sa3MpModes
---@field notifications Sa3Notifications
---@field strings Sa3Strings
---@field languages Sa3Languages
