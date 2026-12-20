# sa3mac Lua modding reference

This is the reference for the Lua mod API (`api_version` 2). It is kept in step with the code:
every function listed here exists and is exercised by `scripts/run_checks.sh` (checks `LUA`,
`VERBS`, `API`, `SPRITES`, `PICTURES`, `CHARS`, `CHARS3C`, `CHARLOOKS`, `CHARBOXES`, `LIMITS`; the game's files: `PALFILES`,
`SPRITEFILES`; sound: `AUDIOAPI`, `AUDIOSFX`, `SOUNDFILES`, `AUDIOSTREAM`, `AUDIOSEQ`, `R8`; the
engine itself: `AUDIO`, `AUDIOOUT`).

- [1. Content folders and the verbs](#1-content-folders-and-the-verbs)
- [2. The sandbox](#2-the-sandbox)
- [3. Events](#3-events)
- [4. Players](#4-players)
- [5. Stage, camera, save](#5-stage-camera-save)
- [6. Drawing](#6-drawing)
- [7. Input](#7-input)
- [8. Timers and tasks](#8-timers-and-tasks)
- [9. Other mods](#9-other-mods)
- [10. Storage and the game's files](#10-storage-and-the-games-files)
- [11. Diagnostics](#11-diagnostics)
- [12. Animations, colours, looks, sprites and characters](#12-animations-colours-looks-sprites-and-characters)
- [13. Sound](#13-sound-sa3audio)
- [14. Constants](#14-constants)
- [15. Limits](#15-limits)
- [16. Game Content Registries, Objects, Bosses, Screens, Cutscenes, Localization & SDK](#16-game-content-registries-objects-bosses-screens-cutscenes-localization--sdk)
- [17. Known platform limits](#17-known-platform-limits)

## 1. Content folders and the verbs

The game is made of **content**: characters, moves, partner AI, companions, animations, colour lists,
looks, sound cues, screens, stage effects, objects, enemies, bosses, special stages, bonus games,
multiplayer modes, worlds, hubs, cutscenes, endings, credits, campaigns, and languages. The engine
(the program: drawing, the mixer and sequencer, core physics/collision primitives, input, reading
files, Lua, the save bridge) only runs it. All content lives in **content folders**:

- **`vanilla`**, the game's own: a studiable folder on disk (`./vanilla/` in `--portable-save` / dev
  mode, `~/Library/Application Support/sa3mac/SonicAdvance3/vanilla/` in user installs) combining the
  game's Lua scripts (`data/lua/`) and all portable assets extracted from your ROM (including
  palettes and sprites). It loads first and is always on.
- **every enabled mod**, a folder or a `.zip` in the mods folder (F1 menu > Mods > Open Mods
  Folder), in the order the Mods menu shows.

Every folder is read the same way and changes content with the same seven **verbs**. There is
nothing the game's folder can do that a mod cannot, and the game's files are the examples: copy one
into your mod and change it.

### What a folder holds

| Path in the folder | What it is |
| --- | --- |
| `mod.json` | Who the mod is (mods only; below). |
| `characters/<id>.lua` | A character: one complete definition file ([section 12](#characters-sa3characters)). `characters/shade.lua` is character `shade`. |
| `moves/<id>.lua` | A move. |
| `sprites/<id>.lua` | An animation. `sprites/shade/run.lua` is animation `shade.run`. A folder of numbered PNGs with no `.lua` is an animation too. |
| `sprites/<id>/<n>.png` | The pictures of animation `<id>`: `sprites/sonic/idle/1.png` is Sonic's first idle pose. |
| `colors/<id>.lua`, `.pal`, `.gpl`, `.hex` | A colour list: `colors/sonic/normal.pal` is `sonic.normal`. |
| `looks/<id>.lua` | A look. |
| `cues/<id>.lua`, `.wav`, `.ogg`, `.aif` | A sound cue: `cues/mymod/boing.wav` is cue `mymod.boing`, that file as it is. |
| `screens/<id>.lua`, `objects/<id>.lua`, `enemies/<id>.lua`, `bosses/<id>.lua`, `stage_fx/<id>.lua`, `special_stages/<id>.lua`, `bonus_games/<id>.lua`, `mp_modes/<id>.lua`, `worlds/<id>.lua`, `hubs/<id>.lua`, `cutscenes/<id>.lua`, `endings/<id>.lua`, `credits/<id>.lua`, `campaigns/<id>.lua`, `partner_ai/<id>.lua`, `companions/<id>.lua` | Auto-loaded game content definitions ([section 16](#16-game-content-registries-objects-bosses-screens-cutscenes-localization--sdk)). Vanilla scripts under `vanilla/` are the live examples. |
| any other path of the game's files | Replaces the game's file at that path ([section 10](#the-games-files)): `backgrounds/zone_1_act_1_bg0/layer.png`, `stages/zone_1_act_1_fg/entities.tmj`, `tables/credits.lua`, `data_1_4/kNewGameOpeningResultPaletteSlot0.pal`, ... |
| `main.lua` | The folder's script: runs once, after its definition files. Optional. |

**Ids** come from paths: the path under the kind's folder without its extension, with `/`
written `.` (`sprites/shade/run.lua` → `shade.run`). An id is letters, digits, `_`, `-` and `.`.
Give your content ids under a name of your own (`shade.run`, `mymod.boing`); the game's are plain
(`sonic.idle`, `se.jump`, `ring`).

A **definition file** returns a table, the same table the verbs below take:

```lua
-- sprites/shade/run.lua
return {
    origin = { 16, 24 },
    frames = { { picture = "1.png", time = 4 }, { picture = "2.png", time = 4 } },
}
```

A character file is complete: it names every field. Start from a copy of
`data/lua/characters/sonic.lua` ([section 12](#characters-sa3characters)).

A definition file at an id nobody has **adds** that content; at an id an earlier folder has (the
game's included) it **replaces** it. A file at the path of one of the game's pictures replaces that
picture: draw `sprites/sonic/idle/1.png` in your mod and only that pose of Sonic changes.

A definition file that cannot be read (a Lua error, a field that is wrong) is reported in the mod
console with the file and the reason; the folder's other content still loads. An error in
`main.lua` turns the mod off.

### The verbs

Each kind of content is a registry with the same seven verbs: `sa3.characters`, `sa3.moves`,
`sa3.partner_ai`, `sa3.companions`, `sa3.animations`, `sa3.colors`, `sa3.looks`, `sa3.audio`,
`sa3.screens`, `sa3.stages`, `sa3.stage_fx`, `sa3.camera` (`sa3.camera_behaviors`), `sa3.objects`,
`sa3.enemies`, `sa3.bosses`, `sa3.special_stage`, `sa3.bonus_games`, `sa3.mp_modes`, `sa3.worlds`,
`sa3.hubs`, `sa3.cutscenes`, `sa3.endings`, `sa3.credits`, `sa3.campaigns`, `sa3.rules`,
`sa3.items`, `sa3.collectibles`, `sa3.notifications`, `sa3.strings`, and `sa3.languages`.

| Verb | |
| --- | --- |
| `add(id, def)` | New content under a new id, from a complete definition. An id that is taken is an error naming the folder that has it: `'sonic' is taken: vanilla added it (replace or overwrite changes it)`. |
| `overwrite(id, changes)` | Changes only what `changes` names. Tables merge at every depth (`{ physics = { max_speed = 9 } }` changes that one number); a list (a table written as a sequence, `{ a, b, c }`) is replaced whole; `sa3.none` removes an optional field. A colour list's colours change one by one, by number (`{ [3] = "#ff0000" }`). An overwrite that would leave the content incomplete (an animation with no frames, a move with no `on_update`) is refused and nothing changes. |
| `replace(id, def)` | A whole new definition under the same id. Everything that uses the id uses the new one. |
| `disable(id)` | The content is left out of what the game offers or uses: a disabled character is not offered at the character select, a disabled cue is silent, a disabled move cannot be entered, a disabled animation draws nothing. `get` still reads it. |
| `get(id)` | A copy of the definition as it stands now (functions in it are the same functions). Changing the copy changes nothing; give it to `add` under a new id to make a variant. |
| `list()` | The ids that are on, in the order they were added. |
| `info(id)` | `{ id, added_by, file, replaced_by, disabled_by, changed }`: which folder added it (`"vanilla"` or a mod id), the definition file it came from, which folder replaced or disabled it, and `changed`: field path → the folder that changed it last (`changed["physics.max_speed"] = "mymod"`). Some kinds add what the engine made of it (a cue's `sound`, [section 13](#cues)). `nil` for an id no folder has. |

```lua
-- main.lua: Sonic a little faster; nothing else of him changes
sa3.characters.overwrite("sonic", { physics = { max_speed = 9 } })

-- Sonic's idle in other colours, as a copy under a new id (its pictures stay Sonic's)
sa3.colors.add("mymod.green", "green.pal") -- a .pal file of this folder
local idle = sa3.animations.get("sonic.idle")
idle.colors = "mymod.green"
sa3.animations.add("mymod.green_idle", idle)
```

**The verbs work only while content loads**: in definition files and in the main script, before
the game starts. Called later (from a hook) they raise "the verbs work only while content loads
(before the game starts); once the game runs, the run-time functions act on what is on screen".
`get`, `list` and `info` work at any time. What changes while the game runs has functions of its
own: `sa3.sprites.spawn`, `sa3.colors.set`, `sa3.audio.play`, `player:play`, ...

**Two mods changing the same thing.** Mods load in the Mods menu's order, each over what the
folders before it left. Two mods that overwrite different fields of the same content both apply.
When a later mod changes a field an earlier mod changed too, the later one's value is in force,
and the conflict is shown in the Mods menu (under the list) and in the mod console:
`character 'sonic' field physics.jump_force: mod_a and mod_b both changed it; mod_b's change is in force`.

**References are checked once everything has loaded.** Content names other content by id (an
animation its colour list, a character its animations). When every folder has loaded, a reference
to an id no folder added, or to content a folder disabled, is an error in the mod console that names
both: `animation 'mymod.glow' (mymod) names colour list 'mymod.cols' (mymod) in colors, which other_mod disabled`.

### mod.json

A mod's `mod.json` says who the mod is; what it changes is in its files.

```json
{
  "id": "yourname.modname",
  "name": "Shown in the mods menu",
  "version": "1.0.0",
  "author": "you",
  "description": "One line.",
  "api_version": 2,
  "dependencies": ["other.mod.id"],
  "optional_dependencies": ["another.mod.id"]
}
```

| Key | Meaning |
| --- | --- |
| `id` | Unique id: the folder name in `info`, storage, `sa3.import`, dependencies. |
| `api_version` | Must be `2`. Version 1 (native `.dylib`) mods are listed but not run. |
| `dependencies` | Mod ids that must be installed, enabled and load without error first. Otherwise this mod is skipped ("Missing dep"). |
| `optional_dependencies` | Mod ids that are loaded before this mod when they are installed and enabled. This mod runs either way; check with `sa3.import` / `sa3.mods.is_loaded`. |

Any other key is not read, and the mod console says so.

### Mods apply only at start

When the game starts, the `vanilla` folder is loaded, then the enabled mods in load order, then
the game's files that mods replace are read, then the references are checked, and only then does
the game begin. The set of mods is fixed from that moment until the next reset:

- The Mods menu only records what you want: switching a mod on or off and changing the order are
  saved at once, but **take effect on Reset Game** (the button under the list). Nothing is loaded
  or unloaded while you play.
- A mod whose file you delete or move out of the mods folder while the game runs stays loaded
  and is listed as **GONE**; it is gone after the next reset.
- At a reset all content is built again from `vanilla` and the mods enabled then; hooks, sounds,
  sprites, timers and everything else of the mods before are gone (storage is written first). A mod
  never has to handle being unloaded or reloaded in the middle of a game.

The main script registers hooks with `sa3.on(event, fn)` ([section 3](#3-events)) and makes its
content with the verbs.

## 2. The sandbox

- Lua 5.4. Every mod has its own global environment; globals do not leak between mods.
- Available: the base library (without `dofile`, `loadfile`, `load` of binary chunks), `table`,
  `string` (without `dump`), `math`, `utf8`, `coroutine`, and from `os` only `time`, `clock`,
  `date`, `difftime`. There is no `io`, `debug`, or `package`.
- `require("lib.name")` loads `lib/name.lua` from inside the mod. Paths cannot leave the mod.
- `sa3.none` is the value that removes a field in `overwrite` ([section 1](#the-verbs)).
- The `sa3` table is read-only.
- A hook that raises an error is logged with a traceback and **disabled**; the mod's other hooks
  keep running. A hook that runs longer than 2,000,000 VM instructions is stopped the same way.
- Memory is capped at 512 MB for all mods together.

Basics:

| | |
| --- | --- |
| `sa3.api_version` | `2` |
| `sa3.mod_id` | This mod's id. |
| `sa3.on(event, fn)` | Register a hook. Several hooks per event are allowed. |
| `sa3.log(text)` | Same as `sa3.console.info`. |
| `sa3.rgb(r, g, b)` | A colour (0-255 per channel) for the drawing functions. |

## 3. Events

Hooks run in mod load order. For events marked *cancelable*, the first hook that returns a
non-`nil` value decides and later hooks are not called.

### Always

| Event | Arguments | Notes |
| --- | --- | --- |
| `frame_update` | | Once per game frame, on every screen. |
| `screen_change` | `name, previous` | The game moved to another screen. See `sa3.screen()`. |
| `hud_render` | `hud` | Draw. See [Drawing](#6-drawing). Runs on every screen. |
| `boot_save` | `save` | The save file was loaded at boot (all registered hooks run). Return `true` if you changed it. |
| `new_game` | `save` | A new save was initialized (new game or Delete Save Data). |
| `save_load` | `save, meta` | A save slot finished loading (`meta = { campaign, slot, migrated }`). |
| `save_write` | `save, meta` | Fired right before a save slot is serialized to disk (`meta = { campaign, slot }`). |
| `save_delete` | `meta` | A save slot was deleted (`meta = { campaign, slot }`). |
| `shutdown` | | The mods are being torn down: Reset Game, or the game is quitting. |

`sa3.screen()` returns the current screen name: `"intro"`, `"title"`, `"main_menu"`,
`"character_select"`, `"character_select_mp"`, `"stage"`, `"special_stage"`, `"chao_map"`,
`"options"`, `"time_records"`, `"vs_records"`, `"name_entry"`, `"new_game_opening"`,
`"ending"`, `"multiplayer_link"`.

### In a stage

| Event | Arguments | Return value |
| --- | --- | --- |
| `stage_load` | `level` | |
| `stage_exit` | `level` | |
| `stage_clear` | `level, time, rings` | The act was finished (goal or boss). |
| `player_update` | `player` | Once per frame per active player, before the engine moves them. |
| `ring_gain` | `count, total` | *Cancelable.* `false` cancels the pickup, a number replaces `count`. `total` is the ring count before. |
| `ring_loss` | `player, count` | Rings were scattered by a hit. |
| `life_gain` | `count, total` | *Cancelable*, like `ring_gain`. |
| `life_loss` | `player, lives` | A life was taken after a death. `lives` is what is left. |
| `player_hurt` | `player` | *Cancelable.* `false` cancels the hit. Fires only for hits that would land (not while invulnerable). |
| `player_death` | `player` | *Cancelable.* `false` cancels the death. |
| `item_box` | `player, item` | *Cancelable.* `false`: the box opens but gives nothing. `item` is an `ITEM_*` constant. |
| `enemy_defeated` | `x, y, player` | World position of the enemy; `player` may be `nil`. Fires for regular enemies, not bosses. |
| `checkpoint` | `player, x, y` | A checkpoint was activated. |
| `boss_hit` | `hits_left, level` | A boss took a hit. `hits_left` is `-1` for the Zone 4 boss, which has no hit count (it is pushed off its arena instead). |
| `boss_defeated` | `level` | The boss was beaten (last hit landed). Once per stage load. |
| `player_state_change` | `player, new, old` | The player's state changed; names as in `player.state` (`old` is `nil` for the first state after a stage load). |
| `pause`, `unpause` | | |

### Sound

`audio_play` (*cancelable*: `false` cancels the sound, a cue plays another), `audio_stop`,
`audio_loop` and `music_change` fire on every screen. Their arguments and what their handlers may
not do are in [section 13](#sound-events).

## 4. Players

`sa3.player()` is the player being controlled; `sa3.player(n)` is player slot `n`
(0 .. `MAX_PLAYERS` - 1, the same numbering as `player.index`), or `nil` outside that range.
A slot that is not in play still returns an object; check `player.role ~= 0`. Positions are
world pixels, speeds are pixels per frame, both with fractions.

### Fields

`rw` = can be assigned.

| Field | | Meaning |
| --- | --- | --- |
| `x`, `y` | rw | World position. |
| `speed_x`, `speed_y` | rw | Air speed. |
| `ground_speed` | rw | Speed along the ground. |
| `max_speed`, `accel` | rw | Current top speed and acceleration. |
| `screen_x`, `screen_y` | | Position relative to the camera. |
| `rotation` | rw | Ground angle, 0..255 for one full turn. |
| `facing_left` | rw | |
| `in_air` / `on_ground` | rw | |
| `jumping`, `grinding`, `underwater`, `boosting`, `dead` | | |
| `gravity_flipped` | rw | |
| `input_locked` | rw | The player ignores input while set. |
| `tag_charging`, `tag_charged` | | Tag action state. |
| `move_state` | rw | Raw flag word (`MOVESTATE_*`). `player:has_state(mask)`, `player:set_flag(mask, on)`. |
| `move_state2` | rw | Second raw flag word. |
| `keys` | rw | Buttons this player sees this frame (`BUTTON_*` mask). Assign in `player_update` to drive a player. |
| `keys_pressed` | rw | Buttons newly pressed this frame. |
| `character` | | Base character (`CHARACTER_*`). |
| `char_id`, `roster_id` | | The character's id (`"sonic"`, `"shade"`) / its place in the roster, see section 12. |
| `index` | | Player slot, as used by `sa3.player(n)`. |
| `partner`, `partner_index` | | The team mate. |
| `is_controlled`, `is_partner`, `role` | | Human-controlled / computer team mate / raw role number. |
| `layer` | rw | Collision layer (0 or 1). |
| `anim` | rw | The engine's animation state number (what the character is doing; -1 = none). |
| `animation` | rw | The slot shown now (`"idle"`, `"glide"`, a Lua move's `"wave"`), or `nil`. Assigning it is `player:play(slot)`. See [Slots](#slots). |
| `anim_id`, `anim_variant` | | The animation and variant that state resolves to. |
| `animation_override` | | The id of the animation set with `set_animation`, or `nil`. |
| `sprite_anim`, `sprite_variant` | | The id of the animation the body sprite is showing (`nil` if none), and its variant. |
| `collision` | | The collision box in force: `{ shape, width, height, from, waiting }`. `shape` is its shape's name (`"standing"`, `"curled"`, `"glide"`, ...; `nil` for a size with no name), `width` and `height` are pixels, `from` is `"pose"` (the pose shown gives it) or `"move"` (the move asked for it), `waiting` is `{ shape, width, height }` of a box that does not fit yet, else `nil`. See [Collision boxes, hurtboxes and attack boxes](#collision-boxes-hurtboxes-and-attack-boxes). Change it with `player:set_collision`. |
| `cam_offset_x`, `cam_offset_y` | rw | Camera look offset. |
| `invulnerable_frames` | rw | Flashing after a hit. |
| `invincible_frames`, `invincible` | rw / | Invincibility item. |
| `speed_up_frames`, `slow_frames` | rw | Speed shoes / slow item timers. |
| `shield` | rw | `"none"`, `"normal"` or `"magnet"`. |
| `spindash_charge` | | |
| `idle_frames`, `ring_speed_factor` | | |

Assigning a field that is unknown or read-only raises an error.

#### Q24.8 and raw integer fields

Positions and speeds in the physics kernel are Q24.8 fixed-point integers (`256` = 1 px or 1 px/frame;
`sa3.int.q(1.5)` = `384`). The float fields above (`x`, `speed_x`, ...) are views over the same
underlying C fields. Every write to a raw integer field wraps and sign-extends to the C member's
exact width (`s8`, `u8`, `s16`, `u16`, `s32`, `u32`).

- **Read/write:** `x_q`, `y_q` (`s32`), `speed_x_q`, `speed_y_q`, `ground_speed_q` (`s16`), `angle` (`u8`, 0..255),
  `anim_prev` (`s16`), `anim_step` (`u16`), `anim_done` (`bool`, body sprite bit `0x4000`),
  `max_speed_q`, `accel_q`, `decel_q`, `speed_cap_q`, `idle_frames`, `wall_lock_frames`, `boost_counter`,
  `cam_offset_x_q`, `cam_offset_y_q`, `spindash_q`, `items`, `items2`, `tag_delay`, `tag_charge`,
  `reserved_2b_bit5`, `force_anim_restart`, `launched_into_air` (`bool` or `0`/`1`), `state_step`, `grind_rail_id`, `air_action_phase`,
  `reserved_99`, `reserved_9a`, `dust_spawn_counter`, `sfx_timer`, `cheese_lent`, `air_timer_a`, `air_timer_b`, `homing_target` (`u32`), `homing_angle` (`u16`),
  `scratch8` (1-based `1..16` `s8` array proxy), `move_u8_1`..`4`, `move_s16_1`..`2`, `move2_u8_1`..`4`, `move2_s16_1`..`2`.
- **Read-only:** `ability_bits` (`u32`), `half_width`, `half_height`, `anim_state` (set via `player:set_anim(slot)`),
  `air_accel_q`, `friction_q`, `roll_friction_q`, `spindash_initial_q`, `spindash_tap_boost_q`,
  `spindash_max_q`, `knockback_x_q`, `knockback_y_q`.
- **Stage-object & interactable parity fields (`mod_objects.c`):**
  - *Read/write:* `visible` (`bool`, inverse of `MOVE_FLAG_OBJECT_CONTROLLED`), `frame` (`u32`, body sprite `frameNum`),
    `sprite_rotation` (`0..1023`), `sprite_scale_x`, `sprite_scale_y` (float scale),
    `standing_on_object` (`bool`, `MOVE_FLAG_ON_ENTITY`; writing `false` also clears `sprColliding`),
    `slide_zone_contact` (`0`/`1`), `hide_limbs_once` (`0`/`1`), `anim_index` (`s16`), `state_mode` (`0..7`),
    `state_extra_bit` (`0`/`1`).
  - *Read-only:* `has_colliding_ent` (`MOVE_FLAG_ON_ENTITY` and `sprColliding ~= NULL`),
    `rolling` (`MOVE_FLAG_SPINNING`), `attacking` (curled, boosting, invincible, or active attack hitbox),
    `interactable_immune` (`EntitiesManager_IsPlayerIntangible`), `interactive` (`!EntitiesManager_IsPlayerOutOfLocalPlay`),
    `partner_thrown` (partner in its throw animation slot), `no_itembox_bounce` (active move suppresses
    item-box bounce), `break_tier` (`1..3`, active move's breakable-object tier).

### Actions

| | |
| --- | --- |
| `player:bounce(strength = 6)` | Throw the player upward. |
| `player:launch(vx, vy)` | Set the velocity and put the player in the air. |
| `player:teleport(x, y, move_camera = true)` | Move the player; the camera follows the controlled player. |
| `player:give_rings(n)` | |
| `player:give_item(item)` | Apply an item-box effect (`ITEM_*`), exactly as if the player had opened that box. |
| `player:hurt()` | Hit the player through the game's own damage routine (rings scatter, shields absorb, `player_hurt` fires). Returns whether the hit landed. |
| `player:kill()` | Kill the player. Returns whether they died (`player_death` can cancel it). |
| `player:set_boost(on)` | Engage or drop boost mode. |
| `player:set_animation(id [, variant = 0 [, frames]])` | Show this animation (its id: `"sonic.look_up"`, or one a folder added) instead of the one the player's state asks for, for `frames` frames or until cleared. Only what is drawn changes; the player's state and physics do not. Ends when the player dies. |
| `player:clear_animation()` | |
| `player:play(slot [, { variant, speed, restart }])` | Show the character's animation for `slot` (its file names it). `speed` 1 is normal; `restart = true` starts it again when it is showing. The state does not change. See [Slots](#slots). |
| `player:effect(effect [, dx, dy])` | Start the character's effect for that effect slot at the player. Returns `false` when its file gives none. |
| `player:box(which)` | `left, top, right, bottom` of a box of the body sprite, in world pixels, or `nil` when that box is off. `which` is `"hurtbox"` (box 0), `"attack"` (box 1) or a box number `0..15`. |
| `player:set_collision(shape_or_size [, { anchor = "feet" \| "centre" }])` | Ask for a collision box: a shape name of the player's character (`"curled"`, `"crawl"`), or `{ width, height }`. It is what the move asks for; a pose that gives its own box is in force over it while it shows. Without `anchor`, the feet stay where they are on the ground and the centre in the air. Returns `true` when the box is in force now, `false` when terrain is in the way and it waits (`player.collision.waiting`). An unknown shape name or a size past 2..1024 is an error. |
| `player:has_state(mask)`, `player:set_flag(mask, on)` | Raw `MOVESTATE_*` flags. |
| `player:set_state(name)` | Put the player into an engine state or a move (see below). Error for an unknown name or a disabled move. |
| `player:move_and_collide()` | Move the player by its current speed for one frame and resolve terrain collision (ground speed along the floor when on the ground, `speed_x` / `speed_y` in the air). For custom states. |
| `player:floor_dist()` | Distance in pixels to the floor under the player (negative when inside it). |
| `player:air_control()`, `player:apply_gravity()` | The engine's left/right air steering and gravity step for one frame, using the character's `physics`. |
| `player:sound(event [, cue])`, `player:stop_sound(event [, cue])` | Start / stop the player's sound for `event`: a player sound event (`"jump"`, `"voice.trick"`, a move's own `sound_events`) or one of the active move's own sound names. Any other name needs `cue`, the cue to use when no one answers it. See [Player sounds](#player-sounds) in section 13. Returns whether a cue was started / stopped. |

#### Physics kernel and move primitives

Lua moves (including all vanilla shared and character moves in `data/lua/moves/`) are built on the
deterministic C physics kernel primitives below:

| Primitive | Inputs / outputs |
| --- | --- |
| `player:clear_colliding()` | Clear `sprColliding`. |
| `player:ground_to_air_speed()` | Clamp `ground_speed_q` to `±speed_cap_q` and project onto `speed_x_q` / `speed_y_q` using `angle`. |
| `player:move()` | Advance `x_q`, `y_q` by air speed (respecting gravity flip; Y speed capped at 15 px/frame). |
| `player:apply_gravity()` | Add the character's gravity (or `underwater_gravity`) to `speed_y_q`. |
| `player:collide_air()` → `ev` or `nil` | Air terrain collision by travel direction; returns a physics event string on landing or `nil`. |
| `player:collide_ground()` → `ev` or `nil` | Water-run check + floor following; returns `"left_ground"`, `"water_float"`, `"water_float_alt"`, or `nil`. |
| `player:follow_ground()` → `int` | Floor following only (raw C return value). |
| `player:collide_walls()` | Ground wall-push collision. |
| `player:apply_slope()` | Apply the character's slope factor to `ground_speed_q`. |
| `player:sensor(dir)` → `dist, angle, extra, ev` | Box sensor (`dir` `0..3`). |
| `player:sensor_raw(dir)` → `dist, angle, extra` | Raw GBA terrain sensor without water-surface side effects (`Player_ProbeTerrainRaw`). |
| `player:slot_variants(slot)` → `int` | Number of animation variants available for character slot `slot`. |
| `player:clearance(angle)` → `int` | Overhead clearance along `angle` (vanilla jump requires `> 3`). |
| `player:collide_glide()` | Glide terrain collision (result bits in `move_u8_3`). |
| `player:glide_wall_check()` → `ev` or `nil` | Glide wall-stick / drop check (`"glide_drop"` or `nil`). |
| `player:wall_test(at, along, dir [, layer])` → `dist, angle` | Multi-point wall test along the player's collision box. |
| `player:land()` | Standard landing reset (land sound event, standing box, uncurl, clear air flags). |
| `player:move_shape(shape [, anchor])` → `bool` | Immediate move-owned box change (`"standing"`, `"curled"`, `"glide"`, `"climb"`, ...; `anchor` `"feet"` or `"centre"`). Persists across multi-state moves. |
| `player:ramp_contact()` → `0 \| 1 \| 2` | Ramp object contact query. |
| `player:below_stage()` → `bool` | Whether the player has fallen past the stage's bottom death boundary. |
| `player:run_state()` | Run the current state's `on_update` immediately (for entry states that hand off in the same frame). |
| `player:in_state(id)` → `bool` | Whether `id` is the player's active state/move. |
| `player:bound_move(context)` → `id` or `nil` | Resolve the character's bound move for `"attack_ground"`, `"attack_air"`, `"jump_air"`, or `"trick"`. |
| `player:tunable(path)` | Read a move tunable: checks the character's `tuning` first, then the move's `tunables` (accepts short `"speed"` relative to the active move, or full `"knuckles.glide.speed"`). Returns `nil` if absent. |
| `player:button(name)` / `player:pressed(name)` | Held / newly pressed check for `"jump"`, `"attack"`, or `"trick"` via the player's button config. |
| `player:scale_jump_impulse(q)` | Scale a Q24.8 jump impulse by active mod/character jump multipliers. |
| `player:spindash_release_q(level)` | Character's Q24.8 spin-dash release speed for `level` (`0..8`). |
| `player:jump_release_cap_q(underwater)` | Character's Q24.8 jump-release upward velocity cap. |
| `player:death_impulse_q(underwater)` | Character's Q24.8 death launch impulse. |
| `player:can_air_trick()`, `player:jump_air_cancels_tag()`, `player:land_resets()` | Character ability queries. |
| `player:partner_is_carrying()` → `bool` | Whether the partner is currently in a `partner_carry` pose. |
| `player:set_anim(slot)` / `player:anim_is(slot)` | Set / test `anim_state` by character animation slot name. |
| `player:show_slot(slot)` / `player:anim_index_is(slot)` | Set / test `anim_index` directly by slot name without resetting `anim_state`. |
| `player:sound_continue(event [, cue])` | Start the sound event only if not already playing. |
| `player:land_event()` | Trigger the once-per-frame landing sound event. |
| `player:effect(name [, dx, dy])` | Spawn a character effect slot or one of the 14 built-in C effect spawners (`"spindash_dust"`, `"skid_dust"`, `"water_run"`, `"run_dust"`, `"air_attack"`, `"bound_attack"`, `"water_splash"`, `"warp_sparkle"`, `"hearts_tag"`, `"hearts_tag_air"`, `"hearts_hammer_ground"`, `"hearts_hammer_air"`, `"hearts_hammer_spin"`, `"hearts_hammer_swirl"`). |
| `player:command_companion(cmd)` | Command an attack companion (Cheese): `"follow"` (0), `"return"` (1), `"hurt"` (4), `"fly_exhausted"` / `"attack_return"` (5), `"act_clear"` / `"lend"` (6), `"act_clear_gold"` / `"lend_air"` (7), `"attack"` (9), `"attack_air"` (10), `"tag_hold"` (12), `"trick_attack"` (13), or integer `0..15`. |
| `player:death_event()` → `bool` | Fire `player_death`; returns `false` if a mod cancelled it. |
| `player:tag_action([in_air])`, `player:invoke_tag_action([in_air])` | Query or run the resolved partner tag action (`moves/tag.lua` or Lua function). |
| `player:tag_effect_spawn([variant])`, `tag_effect_advance()`, `tag_effect_clear()`, `tag_effect_active()` | Generic tag-action effect task helpers. |
| `player:tag_aura_spawn()`, `player:tag_aura_clear()` | Generic tag-action aura effect helpers (`effects.tag`). |
| `player:team_type()`, `team_name()`, `team_description()`, `partner_ai_id()`, `companion_id()` | Resolved pair / companion metadata from `interactions` and `companion`. |
| `player:has_capability(name)`, `player:capabilities()`, `player:ability_slot(name)`, `player:has_slot(slot)` | Character capability & animation-slot queries. |

Physics event strings returned by `collide_air`, `collide_ground`, `sensor`, and `glide_wall_check`:
`"land"`, `"land_tag_charged"`, `"land_rolling"`, `"left_ground"`, `"water_float"`,
`"water_float_alt"`, `"glide_drop"`.

#### Exact integer math (`sa3.int`)

`sa3.int` provides deterministic 32-bit C/GBA integer math for moves that need bit-exact parity.
Every argument and return value is a Lua integer; passing a float raises an error (except `q(v)`).

| Function | Meaning |
| --- | --- |
| `sa3.int.div(a, b)`, `sa3.int.mod(a, b)` | Signed 32-bit division truncating toward zero / remainder (`b == 0` errors). |
| `sa3.int.asr(x, n)`, `sa3.int.lsr(x, n)`, `sa3.int.shl(x, n)` | Arithmetic right shift (`s32`), logical right shift (`u32`), left shift wrapped to `s32`. |
| `sa3.int.s8(x)`, `u8(x)`, `s16(x)`, `u16(x)`, `s32(x)`, `u32(x)` | Wrap to exact width (sign-extending for signed). |
| `sa3.int.band(...)`, `bor(...)`, `bxor(...)`, `bnot(x)` | 32-bit bitwise operations on `u32`. |
| `sa3.int.mul(a, b)` | Product wrapped to `s32`. |
| `sa3.int.q(v)` / `sa3.int.i(q)` / `sa3.int.qmul(a, b)` | Convert float/int to Q24.8 (`(s32)(v * 256)`), Q24.8 to integer (`asr(q, 8)`), Q24.8 multiply (`asr(mul(a, b), 8)`). |
| `sa3.int.sin(i)`, `sa3.int.cos(i)` | Raw Q2.14 sine/cosine table lookup (`i` in `0..1023`; out of range errors). |
| `sa3.int.sin24_8(i)`, `sa3.int.cos24_8(i)` | Q24.8 sine/cosine (`asr(sin(i), 6)`). |
| `sa3.int.atan2(x, y)` | `ArcTan2((s16)x, (s16)y)`, returns `0..65535`. |
| `sa3.int.atan2_1024(y, x)` | Engine 10-bit `atan2` (`0..1023`, or `-1` when `x == 0 and y == 0`). |
| `sa3.int.rand32()` | Advance and return the engine's deterministic RNG (`LCG_NEXT_U32`). |

### Player states

The engine drives every player with a *state*: one function that runs each frame (standing and
running, a spring launch, grinding, the end-of-act pose, ...). `player.state` (read-only field)
is the name of the current one, `nil` if the player has none. `player:set_state(name)` switches
state the same way the engine's own code does, and `player_state_change` reports every switch.

`sa3.moves()` returns the full list of the engine's states (351), each `{ name, symbol, sources, about }`:

- `name` is the readable name: `"ground"`, `"jump"`, `"spin_dash_charge"`, `"hurt_knockback"`,
  `"grind"`, `"spring_launch_up"`, `"tails_fly"`, `"knuckles_glide"`, `"amy_hammer_attack_air"`,
  `"tag_tails_hang_carried"`, `"super_sonic_dash"`, ... Names are unique.
- `symbol` is the engine's name for the state function (`"PlayerGimmick_SpringLaunchFast"`). `set_state`
  accepts either.
- `sources` lists the stage objects that put a player into the state (`"spring, toy_balloon"`).
- `about` is a sentence on what the state does and what in the engine code shows it.

How the names are built:

- Many moves are two states: an entry state that sets the move up and runs for one frame, and
  the state that then runs every frame, named `<move>_update` (or a phase: `_rise`, `_fall`,
  `_land`, `_windup`, `_release`). Enter a move with the entry name. When watching
  `player_state_change`, expect to see the follow-up as well; a move the engine starts by
  calling the entry function itself shows up only as the follow-up (`player:kill()` reports
  `"death_update"`).
- Character moves start with the character (`sonic_`, `tails_`, `knuckles_`, `amy_`, `cream_`);
  `super_sonic_` and `eggman_` are the Extra boss fight; `tag_` are tag actions.
- Print the list with `about` to browse it:
  `for _, s in ipairs(sa3.moves()) do sa3.log(s.name .. ": " .. s.about) end`

The names come from reading each state's code (animations, sounds, callers, button checks).
Seven are marked uncertain in `scripts/player_state_names.json` because the code did not
settle what the move is: `amy_air_hang_jump` and its two phases, `tails_tail_spin_dizzy`, and
`auto_run_right` / `auto_run_right_end_frozen` (a scripted run nothing in the game seems to
start), and `hammer_attack_ground_update` (which partner ability selects it was not traced). If a name turns out wrong it will be corrected there; symbols never change.

Most states expect the situation the engine enters them in (a rail under the player for
`"grind"`, for example). Entering one elsewhere is allowed and does whatever that engine code
does; `player:set_state("ground")` always gets back to normal control.

### Moves (`sa3.moves`)

A **move** is content like any other: all vanilla shared and character moves live in
`data/lua/moves/` (`shared.lua`, `sonic.lua`, `cream.lua`, `tails.lua`, `knuckles.lua`, `amy.lua`)
and load first as the `vanilla` content folder. A mod can add new moves, overwrite tunables or
callbacks on vanilla moves, replace a move whole, or disable a move.

Files in a content folder's `moves/` directory support two formats:
- **Single-move file** (`moves/mymod/hover_attack.lua` → id `"mymod.hover_attack"`): returns a move
  definition table with `on_update` (and optional `on_enter`/`on_exit`).
- **Bundle file** (like `data/lua/moves/shared.lua` or `moves/mymod/pack.lua`): returns a table
  mapping `{ ["mymod.move_a"] = def_a, ["mymod.move_b"] = def_b, ... }` (detected when the returned
  table has no top-level `on_update`/`on_enter`/`on_exit`/`engine`). Keys are registered in sorted
  alphabetical order for deterministic load order.

```lua
-- moves/mymod/hover_attack.lua, or sa3.moves.add("mymod.hover_attack", { ... }) in main.lua
return {
    on_enter  = function(player) ... end, -- once, when the move is entered (optional)
    on_update = function(player) ... end, -- every frame while the player is in it (required)
    on_exit   = function(player) ... end, -- once, when anything switches the player to another state (optional)
    tunables  = {                         -- optional: named numbers/booleans read via player:tunable(name)
        speed = 4.0,                      -- a character's `tuning` table can override these per character
    },
    no_itembox_bounce = false,            -- optional (default false): true skips item-box bounce while in this move
    break_tier = 1,                       -- optional (default 1, range 1..3): breakable-wall damage tier
    sounds    = {                         -- optional (section 13, "Player sounds")
        enter = "mymod.whoosh",           -- started when the move is entered
        exit  = false,                    -- started when it is left (false / absent: nothing)
        loop  = "mymod.hum",              -- kept going while it is active, stopped when it is left
        jump  = "se.spring",              -- a player sound event: wins over the pair and the character while the move is active
        spark = "mymod.spark",            -- the move's own sound: player:sound("spark")
    },
    slots = { "hover" },                  -- optional: slots it shows; a character that binds it fills them
    effects = { "sparkle" },              -- optional: effect slots it starts; the same
    sound_events = { "whirr" },           -- optional: new player sound events; a character that binds it names a cue or false
    shapes = { "low" },                   -- optional: collision shapes it asks for (player:set_collision); the same
}
```

The verbs ([section 1](#the-verbs)) work on moves: `add`, `overwrite` (e.g.
`sa3.moves.overwrite("shared.jump", { tunables = { impulse_q = 0x600 } })` or `{ on_exit = fn }`),
`replace`, `disable`, `get`, `list`, `info`. Disabling a move that a character's `abilities` still
binds is an error once all folders have loaded, naming both the character and the move.

**Deferred move resolution:** character move bindings in `abilities` are validated after *every*
content folder has loaded, so a character in an earlier mod can bind a move added by a later mod.
If a bound move is missing or disabled after all folders load, the loader logs an error naming both
the character (with its folder) and the move (with its folder).

There is no set number of moves a folder may make ([section 15](#15-limits)). All vanilla
character moves and all 46 tag-action / partner-approach moves live in Lua (`data/lua/moves/shared.lua`,
`sonic.lua`, `cream.lua`, `tails.lua`, `knuckles.lua`, `amy.lua`, and `tag.lua`).

| | |
| --- | --- |
| `sa3.moves()` | The remaining C engine states plus all Lua moves. |
| `sa3.moves.moves()` | Ids of all registered moves. |

How a Lua move runs:

- Enter it with `player:set_state(id)`, or name it in a character's `abilities` (section 12) so
  the engine enters it on the button press. While it is active `player.state` is its id.
- The engine runs nothing else for that player's movement while the move is active: `on_update`
  is the whole move. Use either the high-level helpers (`player:move_and_collide()`,
  `player:apply_gravity()`, `player:air_control()`) or the exact physics kernel primitives above
  (`player:ground_to_air_speed()`, `player:move()`, `player:collide_ground()`, `player:collide_air()`,
  `player:collide_walls()`, `player:apply_slope()`). `player:play(slot)` / `player:set_anim(slot)`
  picks what is drawn, and the hurtbox and attack box of that animation's current frame are live
  (`player:box("attack")`).
- `shapes = { "crawl" }` (optional): the collision shapes the move asks for by name
  (`player:set_collision("crawl")`). A character that binds the move must have them in its
  `collision`, as with `slots`.
- Leave with `player:set_state("shared.ground")` (or any other state). `on_exit` runs exactly once per
  exit, whoever caused it: your own `set_state`, the engine (a hit, a spring, death), or another mod.
- If a function raises an error it is logged and the move keeps running.
- When the mods are torn down at a reset while a player is in a Lua move, the player is put into
  `"shared.ground"` (or `"shared.airborne_keep_anim"` when in the air); `on_exit` is not called in that case.

#### Walk-through: copy `sonic.air_dash` into your mod and change it

1. Copy the `sonic.air_dash` entry from `data/lua/moves/sonic.lua` into `moves/mymod/turbo_dash.lua`
   (returning the move table with your modified `tunables`, e.g. `boost_x = 8.0`, `max_x = 10.0`).
2. Bind it on your character (or overwrite a character):
   ```lua
   -- main.lua
   sa3.characters.overwrite("mymod.hero", {
       abilities = { jump_air = "mymod.turbo_dash" },
   })
   ```
3. Vanilla Sonic keeps `"sonic.air_dash"` unchanged; only characters binding `"mymod.turbo_dash"`
   use your modified move. To tune Sonic's own dash without copying it, either overwrite the move's
   tunables (`sa3.moves.overwrite("sonic.air_dash", { tunables = { boost_x = 6.0 } })`) or set
   per-character `tuning = { sonic = { air_dash = { boost_x = 6.0 } } }` on a character.

## 5. Stage, camera, save

### `sa3.stage`

| Field | | Meaning |
| --- | --- | --- |
| `in_stage` | | `false` on menus; most fields below only mean something in a stage. |
| `level`, `zone` | | `zone` is 0-based. `sa3.stage.level_id(zone, act)` builds a level id. |
| `act` | rw | The act slot. Writing it changes only what the running stage counts as, not the loaded level: in act slots 1, 2, 8 and 9 a hit costs no rings and cannot kill (the vanilla Altar Emerald Gemerl sets 3 so that its fight and Hyper Egg Robo's do). |
| `rings`, `lives` | rw | |
| `timer`, `level_timer` | rw | Frames. |
| `flags` | rw | Raw stage flags. |
| `respawn_x`, `respawn_y` | rw | Where the player returns after a death. |
| `checkpoint`, `checkpoint_time` | / rw | Last checkpoint touched (0 = none) and its stored time. |
| `special_key` | rw | The special stage key is held. |
| `paused`, `has_boss`, `is_boss_act`, `state` | | `state` is the engine's raw stage state. |
| `warp_id`, `game_mode`, `mode`, `difficulty`, `player_index`, `disable_time_limit`, `stage_state`, `hud_hidden` | | `mode` is the game mode string (`"single_player"`, `"demo"`, `"credits_demo"`, `"time_attack"`, `"boss_time_attack"`, `"mp_story_coop"`, `"mp_multi_pack"`, `"mp_single_pack"`). |
| `jump_button`, `attack_button`, `trick_button` | | The player's button configuration, as `BUTTON_*` masks. |
| `frame` | | Global frame counter. |

| | |
| --- | --- |
| `sa3.stage.warp(level, warp_id = 0)` | Load a level. |
| `sa3.stage.level_id(zone, act)` | |
| `sa3.stage.water_ranges()` | List of `{min_x, min_y, max_x, max_y}` water areas. |
| `sa3.stage.is_water(x, y)` | |
| `sa3.stage.water_at(x, y)` → `in_water, surface_y` | Water query in pixels returning whether `(x, y)` is submerged and the surface Y. |
| `sa3.stage.player_death_done(player)`, `partner_death_done(player)`, `mp_death_sync()` | Stage-flow death-tail helpers called by `shared.death_update` / `shared.partner_death_update`. |
| `sa3.stage.set_bg_layer_opts(bg_id, opts)` | Override runtime BG picture options for slot `bg_id` (`0..3`; pass `nil` to reset): `scale_mode` (`"gba_stretch"` \| `"native"` \| `"pixel_1x"`), `wrap_x`, `wrap_y`, `wrap_width`, `wrap_height`, `scroll_scale_x`, `scroll_scale_y`, `scroll_x` / `scroll_y` (signed 32-bit or `false` to clear), `crop` (`{ x =, y =, width =, height = }` in the layer's own pixels after wrapping; only pixels inside are drawn; `x`/`y` default to `0`; `false` to clear). |
| `sa3.stage.get_bg_layer_opts(bg_id)` | Return effective BG picture options table for slot `bg_id` (`0..3`). |

### `sa3.terrain`

| | |
| --- | --- |
| `sa3.terrain.probe(a, b, layer, dir [, horiz])` → `dist, angle` | Single terrain raycast (`a` along `dir`'s axis; `dir` is `±8` or `"down"`, `"up"`, `"right"`, `"left"`). |
| `sa3.terrain.probe_far(a, b, layer, dir [, horiz])` → `dist, angle` | Long-range terrain raycast. |

### `sa3.camera`

| Field | | Meaning |
| --- | --- | --- |
| `x`, `y` | rw | Top-left of the view, world pixels. |
| `center_x`, `center_y` | | |
| `min_x`, `max_x`, `min_y`, `max_y` | rw | Scroll bounds. The players are also held inside them (`min_x + 12` on the left). |
| `player_min_x` | rw | A left bound for the players only, used when it is further right than `min_x`; `nil` when unset, and reset on every stage load. Lets the camera show ground the players cannot walk to (the vanilla boss triggers use it on views wider than an arena). |
| `shift_x`, `shift_y` | rw | Look-ahead offset. |
| `dx`, `dy` | | Movement this frame. |
| `shake_x`, `shake_y` | | Current shake offset. |
| `zoom` | r | Read-only (the player's zoom setting). |
| `view_width`, `view_height` | | Size of the view in pixels. |
| `look_x_q` | rw | Q24.8 horizontal camera look-ahead (used by gliding). |

`sa3.camera.bounds()` returns `min_x, min_y, max_x, max_y` in world pixels.
`sa3.camera.player_bounds()` returns the same with `player_min_x` as the left edge when it is set and further right:
the bounds a move should hold the player in.

`sa3.camera.shake(pixels, frames, axis = "both")` shakes the screen, fading out over `frames`.
`axis` is `"x"`, `"y"` or `"both"`.

What the camera follows (single-player stages):

| | |
| --- | --- |
| `sa3.camera.set_target(x, y)` | Follow a fixed world point. The camera eases there with the game's own scrolling speed and stays inside the stage's camera bounds. |
| `sa3.camera.follow(player)` | Follow this player instead of the controlled one. |
| `sa3.camera.clear_target()` | Back to the controlled player. |
| `sa3.camera.snap()` | Jump to where the camera is heading instead of scrolling there. |
| `sa3.camera.target` | Read-only: `"player"`, `"point"`, or the followed player. |
| `sa3.camera.lock_x`, `lock_y` | rw. `true` stops the camera following on that axis (what the engine does in boss arenas). |

A target stays until cleared or until the next reset. To follow a moving
thing, call `set_target` every frame with its position.

### `sa3.save` (and `sa3.save_store`)

The save system is **Lua-authoritative** (`data/lua/save/` -> `vanilla/save/`). `sa3.save` and
`sa3.save_store` point to the exact same unified save engine, and every method accepts both dot
(`sa3.save.get(...)`) and colon (`save:get(...)`) call syntax.

- **On-disk format:** Saves are written atomically as human-readable, hand-editable Lua data files at
  `<prefDir>/saves/<campaign>/slot_<N>.lua` (`return { version = 2, ... }`). On load, files are
  executed inside an isolated, pure-data Lua sandbox (text-only — bytecode rejected, empty `_ENV`,
  16 MB memory cap, 2M instruction cap). Any valid edits you make to the `.lua` save file are
  respected by both Lua and the C engine.
- **One-time legacy migration:** On first boot (or via `sa3.save.migrate_legacy()`), existing
  `sa3.sav` (GBA Flash), `sa3.modsave.json`, `mod_data/characters.json`, and legacy
  `saves/<campaign>/slot_<N>.json` files are imported non-destructively into `slot_<N>.lua`.
  Legacy files are never overwritten or deleted.
- **Unknown-key preservation:** Keys written by a mod under `custom`, `flags`, `stages`,
  `collectibles`, `time_records`, `unlocked_characters`, or `unlocked_worlds` are preserved
  intact across loads and saves even while that mod is disabled.
- **Campaign-defined collectibles:** Collectibles live under `collectibles.<namespace>` (e.g.
  `"chao"`, `"special_keys"`, `"chaos_emeralds"` / `"sa3.emeralds"`, or custom namespaces such as
  `"sol_emeralds"`). Custom campaigns that declare their own `collectible_namespace` (or
  `emeralds = false`) do not get vanilla Chaos Emeralds forced into their save data; the legacy
  C mirror (`collected_emeralds`) is only projected when the save carries `chaos_emeralds`.
- **Scope & audio safety:** The `save` passed to `boot_save`, `new_game`, `save_load`, and
  `save_write` has the full `sa3.save` API; temporary handles created for off-active saves are only
  valid inside that hook. Writes (`set*`, `save`, `reset`, `delete_slot`, `complete`, property
  assignments, and schema registration) raise an error inside audio hooks.

#### Properties

| Field | Access | Meaning |
| --- | --- | --- |
| `unlocked_characters` | rw | Vanilla 5-bit unlocked characters mask (`0..31`; synced with `unlocked_characters` ID list). |
| `unlocked_zones` | rw | Highest unlocked vanilla zone count (`1..9`; synced with `unlocked_worlds`). |
| `continue_zone` | rw | Vanilla Continue zone index (`0..6`; synced with `continue_world`). |
| `collected_emeralds` | rw | Vanilla 7-bit Chaos Emeralds mask (`0..0x7F`; synced with `collectibles.chaos_emeralds`). |
| `chaos_emeralds` | ro | Alias of `collected_emeralds` for hub/ending predicates. |
| `unlock_flags`, `story_flags` | rw | Story / unlock bitmasks (`unlock_flags`: `1` = Final/Sound Test, `2` = Extra Boss, `4` = Boss TA). |
| `lives` | rw | Saved life count (`0..255`). |
| `difficulty`, `language`, `language_id`, `time_limit_disabled` | rw | Options (`difficulty`: `0` Normal / `1` Easy; `language`: `0..5` fallback slot; `language_id`: string locale code such as `"en"`, `"jp"`, `"pt_br"`). |
| `vs_wins`, `vs_losses`, `vs_draws` | rw | Total VS record counters (`0..255`). |
| `player_id` | ro | Saved player ID. |
| `jump_button`, `attack_button`, `trick_button` | ro | Saved GBA button configuration bitmasks. |
| `unlocked_stages`, `special_keys` | ro | 1-based snapshot arrays (`[1..9]`, `[1..7]`) for hub portal `is_unlocked(save)` predicates. |

#### Slots, campaigns & persistence

| Method | Meaning |
| --- | --- |
| `sa3.save.campaign()` / `campaign_id()` | Active campaign ID (e.g. `"vanilla"`). |
| `sa3.save.slot()` | Active 0-based slot index. |
| `sa3.save.current_campaign()` | Returns `campaign_id, slot`. |
| `sa3.save.select(campaign_id [, slot])` / `select_campaign(...)` | Flushes the current slot if dirty, switches to `(campaign_id, slot or 0)`, and loads it (`true` if an existing save loaded). |
| `sa3.save.exists([campaign_id [, slot]])` | `true` if the save file (or a migratable legacy save) exists on disk. |
| `sa3.save.list_campaigns()` | List of campaign directory names under `<prefDir>/saves/`. |
| `sa3.save.list_slots([campaign_id])` | Sorted list of existing 0-based slot indices for `campaign_id`. |
| `sa3.save.load()` | Reload the active slot from disk (migrating legacy saves if needed); fires `save_load`. |
| `sa3.save.save()` / `write()` | Validate, fire `save_write`, and atomically write the active `.lua` save file. |
| `sa3.save.is_dirty()` | `true` if Lua or C gameplay has unsaved changes. |
| `sa3.save.reset([player_id])` / `new_game([player_id])` | Reinitialize to campaign schema defaults and run `new_game` hooks. |
| `sa3.save.delete_slot([campaign_id [, slot]])` | Delete a slot file from disk and fire `save_delete`. |
| `sa3.save.complete([keep_identity])` | Unlock all vanilla + enabled custom characters, worlds, stages, medals, Chao, Special Keys, campaign collectibles, flags, and registered fields' `on_complete`. Keeps player identity by default (`true`). |
| `sa3.save.data()` | Returns a sanitized deep copy of the entire canonical Lua save table. |
| `sa3.save.migrate_legacy()` | Explicitly run one-time import from legacy `sa3.sav` / `sa3.modsave.json` / `slot_<N>.json`. |

#### Arbitrary mod data, namespaces, flags & options

| Method | Meaning |
| --- | --- |
| `sa3.save.get(key [, default])` | Read dot-separated `custom.<key>` (returns `default` if absent). |
| `sa3.save.set(key, value)` | Store pure-data value (bool, number, string, nested plain tables; `nil` deletes) at `custom.<key>`. Rejects functions, userdata, cycles, `NaN`/`Inf`, and depth > 32. |
| `sa3.save.has(key)` | `true` if `custom.<key>` is non-`nil`. |
| `sa3.save.delete(key)` / `delete_key(key)` | Remove `custom.<key>`. |
| `sa3.save.namespace([ns_id])` | Returns a scoped `{ get, set, has, delete, all }` handle rooted at `custom.<ns_id>` (defaults to `sa3.mod_id`). |
| `sa3.save.get_flag(key [, default])` / `set_flag(key [, value])` | Read/write named progression flags under `flags[key]`. |
| `sa3.save.get_option(key [, default])` / `set_option(key, value)` | Read/write vanilla or custom options under `options[key]`. |

#### String-keyed progression, collectibles, bookmarks & records

| Method | Meaning |
| --- | --- |
| `sa3.save.get_bookmark()` / `set_bookmark(tbl)` | Read or merge `{ chapter, world, hub, leader, partner }`. |
| `sa3.save.is_unlocked(char_id)` / `set_unlocked(char_id [, on])` / `list_unlocked()` | Query/set/list unlocked character string IDs (works for both vanilla and custom mod characters). |
| `sa3.save.is_world_unlocked(world_id)` / `set_world_unlocked(world_id [, on])` / `list_unlocked_worlds()` | Query/set/list unlocked world string IDs (also accepts numeric zone `0..8`). |
| `sa3.save.get_stage(stage_id)` / `set_stage(stage_id, info_or_nil)` | Read/write `{ cleared, medals = { gold, silver, bronze }, medal_bits, ... }` by string ID (e.g. `"route_99.act_1"`). |
| `sa3.save.get_collectible(ns, key)` / `set_collectible(ns, key, value)` / `list_collectibles(ns)` | Read/write/list collectibles under `collectibles[ns]`. For `"chao"`, supports `"<world>:<idx>", bool` or `"<world>", bitmask_or_table`. |
| `sa3.save.get_chao_count(world_or_zone)` | Total collected Chao count in `world_or_zone` (string world ID or zone `0..6`). |
| `sa3.save.get_time_records(stage_id)` / `set_time_records(stage_id, list)` | Read/replace the ranked `{ { time, leader, partner }, ... }` list for any stage ID. |
| `sa3.save.insert_time_record(stage_id, frames, leader_id [, partner_id])` | Insert ascending by `frames` into top 5; returns 1-based rank or `nil`. |

#### Vanilla numeric compatibility helpers

| Method | Meaning |
| --- | --- |
| `save:get_chao(zone)` / `save:set_chao(zone, bits)` | Chao bitmask (`0..0x3FF`) for vanilla zone `0..6`. |
| `save:get_special_keys(zone)` / `save:set_special_keys(zone, n)` | Special Key count (`0..255`) for vanilla zone `0..6`. |
| `save:get_stage_bits(zone)` / `save:set_stage_bits(zone, bits)` | Cleared act bits (`0..0x7F`) for vanilla zone `0..8`. |
| `save:get_medals(zone, act)` / `save:set_medals(zone, act, bits)` | Medal bits (`0..7`) for vanilla zone `0..8`, act `0..3`. |
| `save:get_time_record(zone, act [, rank])` / `save:set_time_record(zone, act, rank, record)` | Vanilla zone/act/rank (`1..5`) view over canonical `time_records`; supports both string `character_id`/`partner_id` and numeric `character`/`partner` roster IDs. |
| `save:get_name()` / `save:set_name(codes)` | Player name as a list of up to 6 SA3 glyph codes. |
| `save:get_vs_record(n)` / `save:set_vs_record(n, record_or_nil)` | VS record `n` (`1..10`): `{ player_id, name, wins, losses, draws }`, or `nil` to clear. |
| `save:get_difficulty()` / `set_difficulty(d)` / `get_language()` / `set_language(l)` | Difficulty (`0`/`1`, syncs stage) and language (`0..5` or string locale code). |
| `save:get_language_id()` / `set_language_id(code)` | Read/write the persistent string language code (e.g. `"en"`, `"jp"`, `"pt_br"`), automatically syncing the clamped `language` slot (`0..5`). |

#### Load-time schema, field, serializer & hook registration

Schema, field, and serializer registration are **load-time only** (calling them after mods finish
loading raises an error):

| Method | Meaning |
| --- | --- |
| `sa3.save.register_schema(campaign_id, { version?, defaults?, validate?, complete?, migrate? })` | Register a custom save schema for a campaign. |
| `sa3.save.overwrite_schema(campaign_id, changes)` | Chain additional `defaults`, `validate`, `complete`, or `migrate` hooks onto an existing schema (e.g. `"vanilla"`). |
| `sa3.save.register_field(key, { default?, validate?, on_complete?, campaign? })` | Declare a typed custom field under `custom.<key>` with automatic defaults, validation, and 100%-complete support. |
| `sa3.save.set_serializer(campaign_id, { ext?, serialize, deserialize })` | Override the on-disk text format for `campaign_id` (default `ext = ".lua"`). |
| `sa3.save.on_boot(fn)` / `on_new_game(fn)` / `on_load(fn)` / `on_save(fn)` / `on_delete(fn)` | Convenience shortcuts for `sa3.on("boot_save" / "new_game" / "save_load" / "save_write" / "save_delete", fn)`. |

```lua
-- Example: mod-scoped persistent fields + lifecycle hooks
sa3.save.register_field("my_mod.best_combo", {
    default = 0,
    validate = function(v) return math.max(0, math.floor(tonumber(v) or 0)) end,
    on_complete = 99,
})

local store = sa3.save.namespace() -- scoped to custom[sa3.mod_id]

sa3.save.on_load(function(save, meta)
    sa3.log("Loaded " .. meta.campaign .. " slot " .. meta.slot
        .. ", best_combo=" .. tostring(store:get("best_combo", 0)))
end)

sa3.on("stage_clear", function()
    store:set("best_combo", math.max(store:get("best_combo", 0), 12))
    sa3.save.save()
end)
```

## 6. Drawing

The `hud` object passed to `hud_render` draws on an overlay above the game, in native pixels
(`hud.width` x `hud.height`, 240x160 at 3:2 and wider at other aspect ratios). It is only valid
inside the hook. Use `sa3.screen()` / `sa3.stage.in_stage` to decide what to draw where.

Colours come from `sa3.rgb`. Where an `alpha` is accepted it is 0..255 (default 255, solid).
Translucent drawing blends with the game underneath and with what is already on the overlay.

| | |
| --- | --- |
| `hud:fill_rect(x, y, w, h, color [, alpha])` | |
| `hud:draw_rect(x, y, w, h, color [, alpha])` | One-pixel outline. |
| `hud:draw_line(x1, y1, x2, y2, color [, alpha])` | |
| `hud:draw_pixel(x, y, color [, alpha])` | |
| `hud:set_clip(x, y, w, h)` / `hud:clear_clip()` | Restrict all drawing to a rectangle. Reset for every hook. |
| `hud:draw_image(image, x, y [, opts])` | See below. |
| `hud:draw_sprite(id, frame, x, y [, alpha])` | One pose of an animation (by id), its origin at `x, y`, in the animation's colours (indexed or full colour). |
| `hud:draw_sprite(anim, frame, x, y, { variant =, alpha = })` | |
| `hud:draw_text(x, y, text [, color [, outline]])` | Built-in game font. Returns width, height. |
| `hud:draw_text(x, y, text, opts)` | See below. |
| `hud:measure_text(text [, opts])` | Returns width, height, line count. Also `sa3.ui.measure_text`. |
| `hud:text_width(text [, font])` | One line. Also `sa3.ui.text_width`. |
| `hud.width`, `hud.height`, `hud.font_height` | |

### Images

`sa3.ui.load_image(path)` loads a PNG from the mod (any colour type, with alpha; at most
2048x2048). Load images once at load time, not per frame. `image.width`, `image.height`.

`draw_image` options: `src_x`, `src_y`, `src_w`, `src_h` (part of the image), `scale` or `w` /
`h` (nearest-neighbour), `flip_x`, `flip_y`, `alpha`, `tint` (a colour that replaces the image's
colours, keeping its transparency).

### Text and fonts

`sa3.ui.load_font(path, opts)` makes a bitmap font from a PNG grid of glyph cells, read left to
right, top to bottom:

| Option | |
| --- | --- |
| `cell_w`, `cell_h` | Required: the size of one cell. |
| `chars` | The characters in the grid, in order, as UTF-8 text: any character with a code up to 65,535 (`"ÀÉ語"`), as many as the grid has cells. Default: the codes starting at `first` (default 32), one per cell. |
| `spacing` | Pixels between glyphs (default 1). |
| `line_height` | Default `cell_h + 1`. |
| `monospace` | Every glyph is `cell_w` wide. Default: each glyph is as wide as its pixels. |

**Sprite fonts** use the game's own lettering, or any animation whose variants are glyphs
(including a mod's own sprite sheets):

- `sa3.ui.game_font("ascii")` is the game's HUD / results font: the characters from `!` to
  `~` that the game has glyphs for (check with `font:has`). A space advances half a glyph.
- `sa3.ui.sprite_font({ anim =, chars =, first_variant = 0, spacing = 0, space_width =, line_height = })`
  builds a font from the animation whose id is `anim` (`"ascii"`): the first character of `chars` is drawn with variant
  `first_variant`, the next with the following variant, and so on. Characters whose variant
  does not exist are left out of the font.

Every font has `font.height`, `font.line_height` and `font:has(char)`.

`draw_text` / `measure_text` options: `font`, `color` (omit to keep a bitmap or sprite font's own
colours), `outline` (colour), `alpha`, `wrap` (wrap at this pixel width; `\n` always breaks),
`align` (`"left"`, `"center"`, `"right"`) within `width` (default: `wrap`, else the widest line).

## 7. Input

`sa3.input` reads the real buttons, including while input is captured.

| | |
| --- | --- |
| `sa3.input.held(mask)`, `pressed(mask)`, `released(mask)` | `mask` is `BUTTON_*`, several can be or-ed. |
| `sa3.input.repeated(mask)` | Like `pressed`, and repeats while held (for menus). |
| `sa3.input.keys()` | All held buttons. |
| `sa3.input.game_keys()` | What the game received this frame (after capture / inject). |
| `sa3.input.action(name)` | The button mask for `"jump"`, `"attack"`, `"trick"` (the player's button configuration), `"left"`, `"right"`, `"up"`, `"down"`, `"start"`, `"select"`, `"confirm"`, `"cancel"`. |
| `sa3.input.action_held(name)`, `action_pressed(name)`, `action_released(name)` | |
| `sa3.input.capture(on)` | While on, the game receives no input (for a mod's own menu). Returns `false` if another mod holds it. Released automatically at the next reset. |
| `sa3.input.is_captured()` | Returns whether input is captured, and by which mod id. |
| `sa3.input.inject(mask [, frames = 1])` | The game sees these buttons as held for the next frames. |

Per-player input: `player.keys` / `player.keys_pressed` (section 4).

## 8. Timers and tasks

| | |
| --- | --- |
| `sa3.after(frames, fn)` | Call `fn` once, `frames` frames later. Returns an id. |
| `sa3.every(frames, fn)` | Call `fn` every `frames` frames. Returns an id. |
| `sa3.cancel(id)` | |
| `sa3.spawn(fn, ...)` | Run `fn(...)` as a task (coroutine); it starts immediately. |
| `sa3.wait(frames)` | Inside a task: pause for `frames` frames. |

A timer set during frame N runs at the start of frame N + `frames`, before that frame's
`frame_update` hooks. Timers keep running on every screen and while paused. There is no set number
of timers and tasks at once ([section 15](#15-limits)); a timer whose function raises an error is
stopped. A cancelled timer's id stays cancelled: `sa3.cancel` with it never stops a later timer.

```lua
sa3.spawn(function()
    sa3.console.info("3")
    sa3.wait(60)
    sa3.console.info("2")
    sa3.wait(60)
    sa3.console.info("1")
end)
```

## 9. Other mods

| | |
| --- | --- |
| `sa3.export(table)` | Publish an API for other mods. |
| `sa3.import(mod_id)` | The table that mod exported, or `nil`. List the mod in `dependencies` so it loads first. |
| `sa3.mods.list()` | `{ id, name, version, author, description, api_version, enabled, loaded, has_script, order }` for every installed mod (`order` 1 = loaded first). |
| `sa3.mods.get(mod_id)` | One entry, or `nil`. |
| `sa3.mods.is_loaded(mod_id)` | |
| `sa3.mods.stats([mod_id])` | `{ calls, errors, total_ms, last_frame_ms }`: time spent in that mod's Lua code. |

## 10. Storage and the game's files

| | |
| --- | --- |
| `sa3.storage.get(key [, default])` | This mod's persistent data (`mod_data/<mod id>.json`). |
| `sa3.storage.set(key, value)` | Numbers, strings, booleans and tables of those. |
| `sa3.storage.save()` | Write now. Also written when the mods are torn down at a reset or when the game quits. |
| `sa3.assets.replace(path, file)` | While content loads: the folder's `file` stands at `path`, exactly as a file at that path in the folder would ([section 1](#what-a-folder-holds)). A definition path (`colors/...`, `sprites/<id>.lua`, `cues/...`) replaces that content; any other path is what the game reads there. For when a file's name in your folder is not its game path. After start it raises an error. |
| `sa3.assets.list([prefix])` | The paths of [the game's files](#the-games-files) that `get` reads, sorted; with `prefix` only those that start with it (`"sprites/sonic/"`, `"colors/"`). |
| `sa3.assets.get(path)` | One of the game's files as the game uses it now, or `nil` when `path` names none (with or without its extension); `mod` is the id of the mod whose file is in force (`nil`: the game's own). While content loads (in a main script) it gives the game's own files; from the first frame on, the files after every mod. Return shapes by `kind`: **palette** (`"palette"`): `{ path, kind, colors = { ... }, mod }` (`0..0x7FFF`, red in bits 0–4); **colour list** (`"colors"`): `{ path, kind, id, colors = { "#rrggbb", ... }, mod }` (`colors[1]` is colour 0); **animation** (`"animation"`): `{ path, kind, id, colors, frames, variants, mod }` (`frames`: `{ picture, width, height, origin = { x, y } }`, `variants`: step lists); **pose** (`"picture"`): `{ path, kind, width, height, full_color, pixels, colors, list, mod }` (`pixels` is a byte string, row-major); **stage BG picture** (`"bg_picture"`): `{ path, kind, width, height, pixels, mod }`; **tileset** (`"tileset"`): `{ path, kind, bpp, size, tiles, mod }`; **tilemap** (`"tilemap"`): `{ path, kind, width, height, is_stage, affine, mod }`; **stage entities** (`"stage_entities"`): `{ path, kind, regions_x, regions_y, interactables, enemies, itemboxes, rings, singlepak, mod }`; **stage contents** (`"stage_contents"`): `{ path, kind, levels, mod }`; **demo** (`"demo"`): `{ path, kind, frames, size, mod }`; **special stage course** (`"special_stage_course"`): `{ path, kind, objects, size, mod }`; **misc tables** (`"debug_ascii"`, `"special_stage_hud"`, `"bonus_capsule"`, `"player_tile_info"`): `{ path, kind, size, mod }`; **tables & text** (`"tables"`, `"credits"`, `"notification_font"`, `"notification_strings"`): `{ path, kind, tables, size, mod }`. |

### The game's files

All game data lives in portable, studiable files on disk — **zero** ROM data is compiled into the
engine binary, and the ROM is never held in RAM during play. On first launch (or `--reextract`), the
built-in C extractor populates `vanilla/` (`./vanilla/` in `--portable-save` / dev mode;
`~/Library/Application Support/sa3mac/SonicAdvance3/vanilla/` in user installs) and merges the
vanilla Lua scripts alongside it. A mod replaces any of these files **by path**: a file at the same
path in the mod's folder ([section 1](#what-a-folder-holds)) or via `sa3.assets.replace(path, file)`.
When several mods replace the same file, the last in load order wins. A mod's file is validated with
the same rules as vanilla; an invalid file is reported in the mod console and vanilla's file is kept.

| Path | Format | What it is |
| --- | --- | --- |
| `characters/<id>.lua` | Lua table | Complete character definitions (`sonic`, `tails`, `knuckles`, `cream`, `amy`). |
| `moves/<id>.lua` | Lua table | Player move bundles (`shared`, `sonic`, `tails`, `knuckles`, `cream`, `amy`). |
| `sprites/<id>/<n>.png` | Indexed / RGBA PNG | **One picture per pose of every sprite**: characters, enemies, bosses, objects, rings, effects, HUD and menus (`sprites/sonic/idle/1.png`). Real colours, index 0 transparent. |
| `sprites/<id>.lua` | Lua table | Every sprite animation definition (frames, timings, origins, boxes, sounds, moves). See [Animations](#animations). |
| `colors/<id>.pal` | JASC-PAL / `.gpl` / `.hex` / `.lua` | Sprite colour lists (`colors/sonic/normal.pal` → `sonic.normal`, `colors/sonic/underwater/ocean_base.pal`, ...). |
| `looks/<id>.lua` | Lua table | Sprite colour looks (tint, replace, lighten, darken, flash, alpha, map). |
| `cues/<id>.lua`, `.ogg`, `.wav` | Lua + OGG / WAV | Every sound effect and music track (`cues/se/jump.lua` + `.wav`, `cues/mus/route_99/act_1.lua` + `.ogg`). See [section 13](#replacing-the-games-sounds). |
| `stages/<name>/tiles.png` (+ `anim.png`) | 8-bit indexed PNG | Stage foreground 8×8 tileset in real colours (48 stages), plus optional animated tile strip (`anim.png`). |
| `stages/<name>/palette.pal` | 256-colour JASC-PAL | Stage foreground & background palette. |
| `stages/<name>/map.tmj` | Tiled JSON | Stage foreground `fg0`/`fg1` chunk grids, 12×12-tile chunks (`chunk_gids`, `chunk_palrows`), and collision heightmaps/rotations/flags. |
| `stages/<name>/entities.tmj` | Tiled JSON | Per-stage object placement (`objectgroup` layers: `interactables`, `enemies`, `itemboxes`, `rings`) with named types and properties (no numeric IDs). |
| `stages/contents.lua` | Lua table | 73-slot level table mapping each level ID to its stage folder, ring flag, respawn coordinates, and goal progress endpoints. |
| `backgrounds/<name>/layer.png` (or `frame_<n>.png`) | 8-bit indexed PNG | **Whole-picture stage background layers** (30 layers; `frame_0.png`..`frame_7.png` for animated `zone_6_act_1_bg0`), real colours, `tRNS[0]=0`. |
| `backgrounds/<name>/palette.pal`, `layer.lua` | JASC-PAL + Lua | Stage background palette and layer metadata (`width`, `height`, `frames`, `anim_delay`, `pal_offset`, `pal_length`, plus optional `wrap_x`, `wrap_y`, `wrap_width`, `wrap_height`, `scale_mode` [`"gba_stretch"` \| `"native"` \| `"pixel_1x"`], `scroll_scale_x`, `scroll_scale_y`). Supports non-power-of-two pictures up to `4096x4096`. |
| `tilemaps/<name>/tiles.png` (+ `anim.png`), `palette.pal`, `map.tmj` | PNG + PAL + Tiled JSON | Menu, title, cutscene, and single-pak UI tilemaps (4bpp text, 8bpp text, 8bpp affine, plus `gb_player_map`). Indexed by `tilemaps/index.lua`. |
| `demos/demo_0.lua` .. `demo_5.lua` | Lua table | Uncompressed attract-mode demo frame input lists (`frames = { ... }`). |
| `special_stage/zone_1.lua` .. `zone_7.lua`, `hud.lua` | Lua tables | Special Stage course object tables and HUD icon/item/offset tables. |
| `misc/debug_ascii.lua`, `bonus_capsule.lua`, `player_tile_info.lua` | Lua tables | Debug ASCII tileset bytes, bonus capsule keyframes, and shield/Cheese/player tile info. |
| `misc/char_select_pal_0.pal` .. `char_select_pal_4.pal`, `char_select_locked.pal` | 16-colour JASC-PAL | Character select portrait palettes. |
| `gb_player_gfx/kGbPlayerLogoTiles.png`, `kGbPlayerLogoPalette.pal` | 8-bit indexed PNG + PAL | Game Boy Player screen picture and 256-colour palette. |
| `tables/<bundle>.lua` | Lua tables | Remaining gameplay/UI tables (`bosses_0`, `bosses`, `interactables`, `stage_misc` incl. `kGameMedalTimeThresholds`, `enemies_and_pal_anims`, `menus` incl. UI strings, `sound_test_and_ta` incl. `kSoundTestTrackTitles`, `ui_and_endings`, `credits`). |
| `tables/notifications/font.lua`, `{jp,en,de,fr,es,it}.lua` | Lua tables | Stage notification font table and UTF-8 notification text strings for all 6 languages. |
| `stage_ui_singlepak_palettes/char_0.pal` .. `char_3.pal` | 16-colour JASC-PAL | Opponent colours in the single-pak multiplayer stage UI. |
| `data_1_2_2/kHariisenPalette.pal`, `kHariisenFlashPalette.pal` | 16-colour JASC-PAL | Hariisen projectile colour sets. |
| `data_1_3/kOptionsMenuBackdropPalette.pal` | 256-colour JASC-PAL | Language select, options, and sound test screen sprites. |
| `data_1_4/kNewGameOpeningResultPaletteSlot0.pal`, `kNewGameOpeningResultPaletteSlot1.pal`, `kNewGameOpeningResultPaletteSlot2.pal` | 32-colour JASC-PAL | New-game opening background palette rows. |

**Poses** are PNGs. Draw them in any paint program; [Aseprite](https://www.aseprite.org/) opens
and saves everything here as it is. A pose is either:

- **indexed** (up to 256 colours, the PNG's own palette): index 0, or any index the PNG marks
  clear (`tRNS`), is transparent. An indexed pose can be drawn in a [colour list](#colour-lists),
  so the game can swap its colours (underwater, the tag flash, Super Sonic).
- **full colour** (RGBA): the PNG's alpha is its transparency, soft edges included. A full-colour
  pose cannot take a colour list; its colour changes are [looks](#looks).

There is no key colour. A replacement pose may be any size: the point of the pose that sits on the
sprite's position keeps its place relative to the pose's size (replace the animation's definition
too to set it exactly). A pose whose PNG has the colours of the animation's list (as the extracted
ones do) keeps following the list; a pose with colours of its own is drawn in them, and takes the
character's looks where the game would change the list.

**Colour lists** are JASC-PAL files, as most paint programs write them (Aseprite: *Save Palette*,
`.pal`): the lines `JASC-PAL`, `0100`, the number of colours, then one `r g b` line per colour,
each `0..255` (LF or CRLF line ends). Colour 0 is the clear one. A replacement has exactly the
number of colours of the list it replaces. GIMP `.gpl` and plain `.hex` files are read too, and a
`colors/<id>.lua` file returns the colours as a table ([section 12](#colour-lists)).

**Palettes** (the other `.pal` files above) are the same format and become the game's 15-bit
colours as `r / 8`, `g / 8`, `b / 8`. The port's own menus take a few colours from
`kOptionsMenuBackdropPalette.pal` when the program starts, before any mod, so mods do not recolour them.

## 11. Diagnostics

Press **F3** in the game for the mod console: the last 64 log lines of all mods, errors in
red. While it is closed, a badge in the top-right corner shows unread errors. While it is open,
type a command and press Return (the game gets no keys then; Esc or F3 closes it):

| Command | |
| --- | --- |
| `boxes` / `boxes on` / `boxes off` | The box view (`boxes` alone switches it). |
| `clear` | Empty the console. |
| `help` | The commands. |

**The box view** draws every box over the game, for every player and every sprite on the screen
([Collision boxes, hurtboxes and attack boxes](#collision-boxes-hurtboxes-and-attack-boxes)):

| Colour | Box |
| --- | --- |
| yellow `#f8f800` | A player's collision box in force (a sprite's, when its pose gives one). |
| magenta `#f800f8` | The points where the engine tests the terrain around that box (a small plus sign each). |
| cyan `#00f8f8` | Hurtboxes (box 0). |
| red `#f80000` | Attack boxes (box 1). |
| orange `#f88000` | The numbered boxes 2..15. |

It changes nothing in the game. The environment variable `HEADLESS_SHOW_BOXES=1` turns it on from
the start, so dumped frames show it (check `CHARBOXES` reads the colours back from one).

The console also has what the content loader found: a definition file that could not be read, a
field two mods both changed (also listed in the Mods menu under the mods), and a reference to
content that no folder added or that a folder disabled ([section 1](#the-verbs)).

| | |
| --- | --- |
| `sa3.console.debug(text)`, `info`, `warn`, `error` | Also printed to the terminal. |
| `sa3.console.toggle()`, `sa3.console.is_open()` | |
| `sa3.mods.stats()` | Per-mod time, see section 9. |

## 12. Animations, colours, looks, sprites and characters

Every sprite is drawn as one picture: one pose of an animation, in a colour list or its own
colours, through a look. The game's sprites and a mod's are drawn the same way, from the same kinds
of content: animations (`sa3.animations`), colour lists (`sa3.colors`) and looks (`sa3.looks`),
each with the verbs of [section 1](#the-verbs).

### Walk-through 1: redraw one of Sonic's poses

1. Copy `vanilla/sprites/sonic/idle/1.png` into your mod as `sprites/sonic/idle/1.png`.
2. Open it in Aseprite and draw. Keep it indexed with the same palette, and Sonic still changes
   colour underwater and in the tag flash; or save it in full colour and give him
   [looks](#looks) for those.
3. Start the game. Only that pose changes; every animation that shows it shows yours.

### Walk-through 2: a green Sonic with one colour list

Copy `vanilla/colors/sonic/normal.pal` into your mod as `colors/sonic/normal.pal`, open
it in a text editor or Aseprite, and change the blues to greens (keep the number of colours).
Every pose drawn in that list is green: in stages, menus, the character select. His underwater,
tag-flash and Super lists are their own files under `colors/sonic/`; change those too if you like.

To change one colour only, without a file: `sa3.colors.overwrite("sonic.normal", { [3] = "#20c040" })`.

### Walk-through 3: a character of your own

Copy `data/lua/characters/sonic.lua` into your folder as `characters/shade.lua`, delete its
`number` line and give it a name. Then give it poses of its own, slot by slot:
[Characters](#characters-sa3characters) walks through it.

Draw the poses in full colour (RGBA, soft edges welcome) or indexed. A full-colour pose has no
colour list; where the game would change the character's list (underwater, the tag flash, Super),
its poses take its `looks`. For indexed poses give `colors = { normal = "shade.normal", ... }` and
a `colors/shade/normal.pal`.

### Animations

An animation is a definition: its pictures and the steps that play them. Its pictures are in
`sprites/<its id as a path>/` of any content folder (`sprites/shade/idle/1.png` for `shade.idle`),
or in the folder of the animation `pictures` names.

```lua
sa3.animations.add("mymod.spark", {
    origin = { 8, 8 },
    frames = {                                  -- played in order, then round again
        { picture = "1.png", time = 4 },
        { picture = "2.png", time = 4, hurtbox = { -6, -6, 6, 6 } },
    },
})
```

| Field | |
| --- | --- |
| `frames` | A list of poses played in order: `{ picture = "1.png", time, origin, collision, hurtbox, attack, hitboxes, sound, move, priority, order, colors, look }`, then round again; `loop = false` stops on the last, `loop_frame = k` goes round from frame `k`. |
| `variants` | Instead of (or with) `frames`: 1..256 plays of the animation, a sprite plays one of them (its variant). Each is a list of steps (below), or with `frames` `{ frames = { { frame = 0, time = 4, sound = ... }, ... }, loop_frame = 0 }` (frames counted from 0; an entry's fields go over the frame's). A variant number the animation lacks plays its first variant. |
| `pictures` | The id of the animation whose folder holds the pictures (default: this one's). |
| `sheet`, `grid` | Poses cut from one picture when it loads: `sheet = "sheet.png"` with `grid = { w, h, anchor_x, anchor_y }` (every cell with something in it), or frames with `x, y, w, h` (a frame may be a cell number). |
| `time` | The default time of a frame, in game frames. |
| `origin` | The point of a pose that sits on the sprite's position: `{ x, y }` from the pose's top-left corner, `"center"` or `"bottom"` (bottom centre). Without one, a pose's centre; a character's pose without one stands on the bottom of its collision box. |
| `collision`, `hurtbox`, `attack`, `hitboxes` | The boxes of every pose, unless a step gives its own: see [the step table](#animations) and [Collision boxes, hurtboxes and attack boxes](#collision-boxes-hurtboxes-and-attack-boxes). |
| `colors` | The colour list its poses are drawn in (an id). A colour list on a full-colour picture is an error: give it a look instead, or save it as an indexed PNG. |
| `same_as` | Instead of the rest: this animation plays another (an id). |
| `recolors`, `row` | Only on a colour-only animation (one that shows no pose, such as a boss's hit flash): the lists drawn in its colours while it plays, and the background colour row it writes. |

The game's animations are the files `sprites/<id>.lua` ([section 10](#the-games-files)), written
with `variants` of steps; their `name` and `number` are the extractor's notes (the id and the
game's number for it), which a folder's own definitions leave out. A variant's steps run in order.
A `show` is the only one that takes time; the steps before it run at once.

| Step | |
| --- | --- |
| `{ show = "1.png", time = T }` | Show pose `1.png` of the animation's folder (or `"none"`) for `T` game frames (`1..65535`). Optional: `origin` (as above); `collision` (the collision box of a character showing this pose: `{ width, height }`, `{ width = W, height = H }`, a shape name of that character such as `"curled"`, or `"none"`: the move's); `hurtbox` and `attack` (`{ left, top, right, bottom }`, `-1024..1024` around the sprite's position; `"none"` removes it); `hitboxes` (`{ ["2"] = { ... }, ["15"] = { ... } }`: the numbered boxes 2..15). |
| `{ colors = "<id>" }` | Draw the following poses in that colour list; `"own"`: in their own colours. |
| `{ look = "<id>" }` | A look (`"none"`: none). |
| `{ hurtbox = { l, t, r, b } }`, `{ attack = ... }`, `{ hitboxes = { ["S"] = ... } }` | Set those boxes without showing a pose (`"none"` removes one); they stay until a step sets them again. `collision` goes only on a `show` step or on the animation. |
| `{ sound = "<cue>" }` | Play a sound cue ([section 13](#13-sound-sa3audio)). A step of a player's animation plays that character's own sound for the cue. |
| `{ move = { x, y } }` | Move the sprite by `x`, `y`. |
| `{ priority = P }` | The sprite's priority against the backgrounds (0..3). |
| `{ order = O }` | Its place among the sprites (0..31). |
| `{ ["goto"] = "<id>", variant = V }` | Go on with variant `V` of another animation. |
| `{ loop = K }` | Go on from step `K` of this variant (counted from 0, with a `show` between). |
| `{ ["end"] = true }` | The animation is over; the sprite keeps its pose. |

A variant ends with `end`, `loop` or `goto`. A broken definition is reported with the step and
what is wrong. A copy in other colours: `get` the animation, change `colors`, `add` it under a new
id (its pictures stay the original's: `get` names them in `pictures`). A disabled animation draws
nothing where the game plays it.

### Colour lists

A colour list is a list of colours by number; an indexed picture drawn in it takes colour `i` of
the list for its index `i`. Colour `[0]` is the clear one, and every list starts with it. A
definition is a table of colours (`"#rrggbb"`, or `{ r, g, b }`), or a `.pal` / `.gpl` / `.hex`
file of the folder:

```lua
sa3.colors.add("mymod.fire", { [0] = "#000000", "#f80000", "#f8a000", "#f8f800" })
sa3.colors.add("mymod.ice", "ice.pal")
sa3.colors.overwrite("sonic.normal", { [3] = "#20c040" }) -- one colour of the game's list
```

`get` gives the colours as `{ [0] = "#000000", "#f80000", ... }`. The game's lists are
`colors/<id>.pal` ([section 10](#the-games-files)).

While the game runs, `sa3.colors.set(id, colors)` changes colours of a list by number
(`{ [15] = "#ff00ff" }`): every sprite drawn in it changes from the next frame. Given an id no
list has, it makes a list of that id with those colours, for a sprite's own use.

### Looks

A look changes the colours of any picture, indexed or full colour, as it is drawn. Its definition
is a table of effects, applied in this order:

| Effect | |
| --- | --- |
| `replace = { ["#rrggbb"] = "#rrggbb", ... }` | Exact colours become others. |
| `tint = { "#rrggbb", amount }` | Every colour moves toward one (`amount` 0..1). |
| `lighten = amount`, `darken = amount` | Toward white or black. |
| `flash = "#rrggbb"` | Every colour becomes one (transparency kept). |
| `alpha = amount` | More transparent (1: as drawn, 0: invisible). |
| `map = function(color) ... end` | Your own rule: gets `"#rrggbb"`, returns the colour to draw. It is asked once for each colour it meets (answers are kept), the frame after it first meets it. |

```lua
sa3.looks.add("mymod.frozen", { tint = { "#80c0ff", 0.5 }, lighten = 0.1 })
```

A look needs at least one effect; an effect it does not know is an error. Animations name a look
in a `look` step, sprites in their `look` field, characters in `looks`. Replacing a look changes
it everywhere it is used.

### Sprites (`sa3.sprites`)

A sprite is an animation on the screen, made while the game runs.

| Function | |
| --- | --- |
| `sa3.sprites.spawn(fields)` | A sprite on the screen (an `sa3.Sprite`): `{ anim, x, y, ... }` with any field below, or `spawn(anim, x, y)`. It lives across stages and goes at the next reset. |
| `sa3.sprites.find(id)` | The animation's id when there is an animation that can be drawn under it, else `nil`. |
| `sa3.sprites.info(id)` | `{ id, frames, variants, colors, full_color }` of the animation as the engine built it, or `nil`. |

An `sa3.Sprite` has the fields `x`, `y`, `world_space` (`true`: a place in the stage; `false`: on
the screen), `anim` (an animation's id), `variant`, `speed` (1 normal), `flip_h`, `flip_v`,
`rotation` (degrees), `scale` (both), `scale_x`, `scale_y`, `priority` (0..3), `order` (0..31),
`colors` (a colour list's id for its poses, `nil`: the animation's), `look` (a look's id, or a
table of effects of the sprite's own; `nil`: none), `underwater` (below a water line: a colour
list, or a look or table of effects; `nil`: the list's own underwater colours, else the zone's
water look), `visible`; read-only `valid`. Methods: `s:box(which)` (`"hurtbox"`, `"attack"` or `0..15`:
`left, top, right, bottom` in the sprite's own space, world or screen, or `nil`), `s:reset()`, `s:destroy()`. `hud:draw_sprite` draws any animation's pose
([section 6](#6-drawing)).

### Characters (`sa3.characters`)

A character is a definition like the rest. The game's five are `data/lua/characters/sonic.lua`,
`cream.lua`, `tails.lua`, `knuckles.lua` and `amy.lua`. A folder's are `characters/<id>.lua`, or
`sa3.characters.add(id, def)` in its `main.lua`. The game's files are the examples: copy one and
change it.

A character file is **complete**. It names every field below; nothing is filled in from another
character. A definition that leaves fields out is refused with one message. The message lists
every missing field, what it is, and Sonic's value:

```
characters/shade.lua: character 'shade': it is missing 3 fields (a character's file names every
field; start from a copy of data/lua/characters/sonic.lua, or of sa3.characters.get("sonic")):
effects (...; Sonic: { ... }); animations.glide (the animation of the slot 'glide', which
knuckles.glide needs; Sonic: none); ...
```

There are two easy ways to start:

- Copy `data/lua/characters/sonic.lua` into your folder as `characters/<your id>.lua`. Delete the
  `number` line (only the game's five have one). Change what you like.
- In `main.lua`, take a copy and add it:

```lua
local d = sa3.characters.get("sonic") -- every field of Sonic, as it stands now
d.number = nil                        -- only the game's five have one
d.name = "SHADE"
d.physics.max_speed = 8.25
sa3.characters.add("shade", d)
```

Besides the verbs:

| Function | |
| --- | --- |
| `sa3.characters.unlock(id)` | Unlock a character (`true` if found). |
| `sa3.characters.set_player(player_index, id)` | While the game runs: player slot `0..3` plays this character from now on (`nil`: Sonic). A disabled character is an error. |

#### The fields of a character file

| Field | What it is | Sonic |
| --- | --- | --- |
| `number` | Optional. The engine's character slot, `0..4`. Only the game's five have one; a new character leaves it out. | `0` |
| `name` | The name the menus show: a plain string (1–23 chars) or a per-language map `{ en = ..., jp = ..., pt_br = ... }` (stored in `name_by_lang`, with `sa3.characters.localized_name(id [, lang])` resolving `lang -> fallback -> "en" -> name`). | `"SONIC"` |
| `name_by_lang` | Optional per-language display name map `{ [lang] = string }` (when `name` is kept as a fallback string). | none |
| `unlocked` | `true`: playable from the start. `false`: once `sa3.characters.unlock(id)` runs. | `true` |
| `select_order` | Its place on the character select. Lower comes first; characters with the same number keep their load order. Two content folders may use the same number. A new game starts with the first two unlocked, playable characters in this order. | `0` (Tails 1, Knuckles 2, Cream 3, Amy 4) |
| `hide_limbs` | `true`: no limb sprite beside the body. The game's limb sprites are Tails' tails and Cream's ears. | `true` (Cream and Tails `false`) |
| `physics` | How it moves (below). | |
| `collision` | Its collision boxes by shape name: `{ standing = { 12, 28 }, curled = { 12, 18 }, ... }` (below). Every shape its moves ask for is required. | `standing = { 12, 28 }, curled = { 12, 18 }` (Knuckles also `glide = { 12, 12 }`, `climb = { 12, 20 }`) |
| `boxes_follow_collision` | `true`: the hurtboxes and attack boxes of another character's animations are scaled to its collision box (below). | `true` |
| `animations` | The animation of every slot it needs (below, "Slots"). | |
| `effects` | The sprite the engine starts at it for each effect slot (below). | |
| `sounds` | The cue of every player sound event, or `false` for silence ([section 13](#player-sounds)). | `jump = "se.jump"`, `["voice.hurt"] = "voice.sonic.whoa"`, ... |
| `abilities` | Its moves, its ability flags, and the slots shared moves show it in (below). | |
| `ui` | Its pictures outside its own sprite (below). | |
| `colors` | Its colour lists (below). | |
| `looks` | Its look in each state (below). | |
| `limbs` | Optional list of character limb/attachment definitions `{ slot, follow = "velocity"\|"ground_angle"\|"fixed", offset_x, offset_y, oam_order_offset, show_always, show_on }` (Step 3G; replaces `hide_limbs`). | `{}` |
| `companion` | Optional. Companion id in `sa3.companions` (e.g. `"cheese"`), or `false` for none. | `false` |
| `interactions` | What it does with other characters (below). `anyone` is required. | `{ anyone = {} }` |
| `tuning` | Optional. Per-character overrides for move `tunables` (nested `tuning = { knuckles = { glide = { speed = 4.5 } } }` or dotted `tuning["knuckles.glide"].speed`). Read by moves via `player:tunable(path)`. | none |
| `on_init`, `on_update`, `on_hurt`, `on_death`, `on_ring_gain`, `on_ring_loss`, `on_stage_clear` | Optional character hooks: `on_init(player)` on stage load; `on_update(player)` every frame; `on_hurt(player, source)` when hit with rings; `on_death(player, cause)` on death; `on_ring_gain(player, amount)` / `on_ring_loss(player, lost)` on ring changes; `on_stage_clear(player, stage_id, time_frames)` on act/boss clear. | none |

A field the format does not have is refused and the message lists the fields. A character does
not copy another: copy a file instead.


An **animation reference** is an animation's id, `"sonic.idle"`, or an id and a variant,
`{ "sonic.spin_neutral", 1 }`. No number stands for an animation, a sound, a colour list, a
picture or an effect anywhere in a character file. The only numbers are `number`,
`select_order`, the physics, and the variant in `{ id, variant }`. Check `CHARLOOKS` reads the
game's five files to keep it so.

#### Physics

Every field is required. Speeds are pixels per frame; accelerations are pixels per frame per frame.

| Field | Sonic | Meaning |
| --- | --- | --- |
| `max_speed`, `boost_speed`, `top_speed_margin` | 7.5, 10.0, 2.0 | Top ground speed, top speed in boost mode, and how far a slope or a spring may push it over the top speed. |
| `accel`, `decel` | 12/256, 0.25 | Ground acceleration and braking. |
| `air_accel` | `"twice_accel"` | Air steering. A number, or `"twice_accel"`: twice the ground acceleration in force (the game's rule). |
| `ring_accel = { a0..a4 }` | 8, 12, 14, 16, 18 (/256) | Acceleration by ring-count tier. |
| `jump_force`, `underwater_jump_force` | 4.875, 2.625 | Jump speed. Launch pads use the same value, so a character that jumps higher is also thrown higher by them. |
| `gravity`, `underwater_gravity` | 0.1640625, 0.046875 | |
| `slope_factor` | 3/32 | How much slopes speed up or slow down running (0..16). |
| `knockback = { vx, vy }` | 1.375, 2.75 | The speed a hit throws it back with. |
| `death_impulse`, `underwater_death_impulse` | 4.875, 2.625 | The upward speed of the death bounce. |
| `spindash_initial`, `spindash_tap_boost`, `spindash_max` | 2.0, 2.0, 8.0 | Spin dash charge on the first press, and added by each further tap. After a tap the charge is `max(charge + spindash_tap_boost, spindash_max)`, as in the original game, so with these values one tap already gives the full charge; it then decays by 1/32 per frame. |
| `spindash_release = { r0..r8 }` | 6.0 to 9.0 in steps of 0.375 | The speed a spin dash lets go at, by charge level 0..8. |
| `roll_friction` | 8/256 | Speed lost each frame while rolling. The roll ends below 0.5 px/frame. |
| `friction` | 8/256 | Speed lost each frame on the ground when no direction is held. |
| `jump_release_cap`, `underwater_jump_release_cap` | 3.0, 1.5 | Letting go of jump cuts the upward speed to this (a short hop). |

#### Collision boxes, hurtboxes and attack boxes

A character has three kinds of box. They have the same names everywhere: in character files, in
animation files, in Lua and in the box view.

| Box | Where it is set | What it does |
| --- | --- | --- |
| **collision box** | the character's `collision` shapes, a pose's `collision`, `player:set_collision` | Where the character touches floors, walls, ceilings, slopes and objects (springs, rings, spikes, rails...). It is centred on the player's position. |
| **hurtbox** (box 0) | `hurtbox` of an animation or a step | Where the character can be hit. |
| **attack box** (box 1) | `attack` of an animation or a step | Where it hits: enemies, bosses, item boxes. |

The numbered boxes `hitboxes` 2..15 are the game's other boxes; few sprites use them.

**Units and limits.** All sizes are whole pixels. A collision box is `{ width, height }` (or
`{ width = W, height = H }`). Both are even numbers from 2 to 1024, because the box sits centred on
the position. An odd size is rounded up, and the console warns you. A hurtbox or attack box is
`{ left, top, right, bottom }` around the sprite's position (y grows downward), each edge -1024..1024,
both edges included. `"none"` removes it.

**Which way boxes face.** Write a hurtbox or attack box as the pose is drawn. The game's poses face
left, so "ahead" is negative x: Amy's hammer attack is `{ -54, -24, -12, 16 }`. When the
character faces right, the game mirrors the picture and its boxes, so a box reaching 300 px ahead
is `{ -300, -10, 0, 10 }` and covers 0..+300 facing right. `player:box` and `s:box` give the box as
it is now, already mirrored. Draw your own poses facing left too, so they turn the same way.

**What the original game did.** The game's moves set the collision box: Sonic and the others are
12 x 28 standing and 12 x 18 curled (jumping, rolling, spin dash). Knuckles is also 12 x 12 gliding
and 12 x 20 holding on to a wall. The poses carry only the hurtbox and the attack box. The five
vanilla files keep that exactly: their `collision` lists those shapes, and their animations give no
collision box.

**Which collision box is in force.**

1. A player starts every stage in its `standing` shape.
2. A move asks for a shape by name: the engine's moves ask for `standing` and `curled` (Knuckles'
   glide and climb also ask for `glide` and `climb`), and a Lua move asks with
   `player:set_collision`. The shape is always the one of the character doing the move, never the
   move owner's. `knuckles.glide` on your character uses your character's `glide`.
3. While a pose that gives its own `collision` shows (on its `show` step or on the whole
   animation), that box is in force instead. A shape name in a pose (`collision = "curled"`) means
   that shape of the character showing it. When the pose ends, the move's shape is back.
4. When the box changes on the ground the feet stay where they are; in the air the centre stays.
   `player:set_collision(shape, { anchor = "feet" })` or `"centre"` chooses.
5. When terrain would be inside the new box, the old box stays in force and the new one waits.
   It is put in force on the first frame it fits. `player.collision.waiting` shows the waiting box.

`player.collision` gives all of this: `shape`, `width`, `height`, `from` (`"pose"` or `"move"`) and
`waiting`.

**Bigger boxes.** A box bigger than 12 x 28 tests the terrain at points no more than 8 px apart
along every side, so it cannot straddle a gap or pass through a wall, pillar or step narrower than
itself. A slope under a corner stays floor (the step-up depth is half the width + 8 px, at least
14). A vanilla-sized box tests exactly the original game's points.

**Borrowed animations.** When your character's file names another character's animations
(`idle = "amy.idle"`), their hurtboxes and attack boxes are scaled to fit your character, about the
centre of the collision box, per axis. The scale is your box in force against the standing box of the
character they were made for. The poses are moved so the bottom of the box they were made for sits on
the bottom of yours. `boxes_follow_collision = false` turns off the scaling; the poses are still
moved. Your character's own animations (in its own folder) are used as written. A pose of your own
with no `origin` stands on the bottom of the collision box in force.

**Errors.** The message names the file, the field, the value and the limit:

| Mistake | Message |
| --- | --- |
| An odd size (a warning; it loads) | `character 'shade': collision.standing: the width 13 is odd; rounded up to 14 (...)` |
| A size past 2..1024 | `character 'shade': collision.standing: the height 1100 is past the limit: a size is 2 to 1024 pixels` |
| A shape name nobody asks for | `character 'shade': collision: there is no shape called 'crouch_low' (the shapes: ...)` |
| A shape a bound move needs is missing | The missing-fields message lists `collision.glide (the collision box of the shape 'glide', { width, height } in pixels, which the move knuckles.glide asks for; ...)` |
| A box edge past -1024..1024 | `variant 0 step 0: "hurtbox" left -1025 is past its limit, -1024..1024` |
| A pose's collision size past its limit | `variant 0 step 0: "collision" width 2000 is past its limit, 2..1024` |
| `collision` on a step that is not `show` | `"collision" goes on a "show" step (or on the animation)` |
| The old name `hitbox` (or `attackbox`) | `"hitbox" is no longer read: the hurtbox (box 0) is "hurtbox", the attack box (box 1) "attack", and the other boxes "hitboxes" (2..15)` |
| Box 0 or 1 under `hitboxes` | `"hitboxes" numbers its boxes 2..15: box 0 is "hurtbox" and box 1 "attack"` |
| `player:hitbox(n)`, `s:hitbox(n)` | `player:hitbox(n) was removed: use player:box("hurtbox"), player:box("attack") or player:box(n)` |
| `player.sprite_offset_x` / `_y` | `player.sprite_offset_x was removed: the collision box is player.collision` |

Turn on the [box view](#11-diagnostics) (F3, then `boxes`) to see every box while you play.

##### Walk-through: a shorter, classic-style Sonic

A mod that changes only Sonic's collision box. `main.lua`:

```lua
sa3.characters.overwrite("sonic", { collision = { standing = { 12, 22 }, curled = { 12, 14 } } })
```

Or copy `data/lua/characters/sonic.lua` into your folder as `characters/sonic.lua` (that replaces
the file) and change the two lines under `collision`. Start the game: Sonic lands with the bottom of
his 22-px box on the floor and fits under lower ceilings. His poses are his own, so they stay as
drawn: shrink the pictures too, or the picture overlaps ceilings he now fits under. His hurtbox and
attack box are the ones his animations give.

##### Walk-through: a taller Amy

Make a new character from Amy's file and make it taller:

1. Copy `data/lua/characters/amy.lua` into your folder as `characters/tall_amy.lua`. Delete the
   `number` line and change `name`.
2. Change `collision` to `standing = { 12, 36 }, curled = { 12, 24 }`.
3. Keep its `animations` naming Amy's (`"amy.idle"`, ...). They are borrowed, so with
   `boxes_follow_collision = true` her hurtbox and hammer's attack box grow with the box (36 / 28 in
   height), and her poses stand on the bottom of the taller box. Set it to `false` to keep Amy's
   boxes as she has them.

Draw taller poses in `sprites/tall_amy/<slot>/` and name them in `animations` when you want her to
look taller too. Those are her own, so their boxes are used as written.

##### Walk-through: a crawl pose with its own box

A character that crawls under low ceilings. Give the crawl animation its own collision box:

```lua
-- sprites/shade/crawl.lua
return {
    collision = { 24, 14 },                      -- every pose of this animation: 24 wide, 14 high
    hurtbox = { -12, -7, 12, 7 },
    variants = { { { show = "1.png", time = 8 }, { show = "2.png", time = 8 }, { loop = 0 } } },
}
```

Name it in the character's `animations` under a slot a move shows (`crawl = "shade.crawl"`, with a
move that lists `slots = { "crawl" }` and plays it with `player:play("crawl")`). While it shows,
the 24 x 14 box is in force. When the player stands up under the ceiling, the standing box waits
(`player.collision.waiting`) until there is room. A step can give its own box instead:
`{ show = "3.png", time = 8, collision = { 20, 18 } }`.

For a box that belongs to the move rather than the pose, name a shape. Put
`collision = { ..., crawl = { 24, 14 } }` in the character, `shapes = { "crawl" }` in the move,
and call `player:set_collision("crawl")` in its `on_enter` (and `"standing"` in `on_exit`).

#### Slots

A **slot** is a name for one thing a character can be shown doing: `idle`, `run`, `jump`,
`glide`, `trick_up`. The engine and every move show a player by slot. The character's file says
which animation each slot shows:

```lua
animations = {
    idle = "sonic.idle",
    run = "sonic.run",
    spin_neutral = { "sonic.spin_neutral", 1 }, -- variant 1 of that animation
    ...
},
```

So a character looks like itself in every move. `knuckles.glide` on your character shows your
character's `glide`, `glide_turn`, `glide_land`, ... animations, not Knuckles'. Two characters
can share a slot's animation: give both the same id.

**Which slots a character must fill.** Its required slots are the shared slots, plus the slots of
every move its `abilities` bind, plus the slots its `abilities` slot fields name. A slot it
misses is a load error that names the slot and the move that needs it:
`animations.glide (the animation of the slot 'glide', which knuckles.glide needs; ...)`. A slot
name that does not exist is an error too: `there is no slot 'idel'; did you mean 'idle'?`. It may
fill more slots than it needs; the extra ones are kept (a later move may use them).

**The shared slots** (every character fills them):

`idle`, `look_up`, `look_down`, `tag_action_hold`, `tag_action_hold_look_up`, `tag_action_hold_look_down`, `await_input_a`, `await_input_b`, `run`, `tag_action_run`, `spin_dash`, `spin_neutral`, `turn`, `ply_013`, `ply_014`, `brake`, `brake_sliding`, `brake_tag_action`, `spin_jump_a`, `spin_jump_b`, `jump_tag_action`, `fall`, `push`, `edge_forward`, `edge_backward`, `breathe`, `hit`, `died`, `jump`, `corkscrew_run`, `dash_ring`, `grinding_neutral`, `rotating_handle_a`, `rotating_handle_b`, `handle_hanging`, `bounce_capsule_top`, `corkscrew_run_2`, `pole_dance`, `ice_slide`, `unknown_137`, `fall_grip`, `hit_2`, `hanging_2`, `idle_3`, `barrel_hang`, `frozen`, `sp_stage_pilot`, `sp_stage_tripping_2`, `stage_clear_neutral`, `stage_clear_gold`, `snap`, `omochao_pick_up`, `omochao_pick_sit_down`, `landing_tag_action`, `boss_clear`

**Slots only one of the game's five needs** (by its engine slot, `number`; a new character does
not need them, until Steps 3C4 and 3D move the code that shows them):

| Character | Slots |
| --- | --- |
| Sonic | `grinding_2`, `grinding_2_spin`, `super_sonic_move_0`, `super_sonic_move_1`, `super_sonic_move_2`, `super_sonic_move_3`, `super_sonic_move_4`, `super_sonic_move_5`, `super_sonic_move_6`, `super_sonic_move_7`, `super_sonic_move_8`, `super_sonic_move_9`, `super_sonic_move_10`, `super_sonic_move_11`, `super_sonic_move_12`, `super_sonic_move_13`, `super_sonic_move_14`, `super_sonic_move_15`, `super_sonic_move_16`, `super_sonic_move_17`, `super_sonic_move_18`, `super_sonic_move_19`, `super_sonic_tag_action_0`, `super_sonic_tag_action_1`, `super_sonic_paralysed`, `super_sonic_transformation_0`, `super_sonic_transformation_1`, `super_sonic_transformation_2`, `super_sonic_transformation_3`, `super_sonic_transformation_4`, `super_sonic_transformation_5`, `super_sonic_transformation_6` |
| Cream | `limbs` |
| Tails | `fly`, `fly_exhausted`, `fly_turn`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn`, `null_85`, `neo_eggmobile_a`, `neo_eggmobile_b`, `neo_eggmobile_c`, `neo_eggmobile_e`, `neo_eggmobile_f`, `neo_eggmobile_h`, `limbs` |
| Knuckles | `glide`, `glide_turn`, `glide_land`, `glide_ground_slide`, `wall_attach`, `wall_climb_2`, `wall_spin_dash`, `wall_climb_3`, `outlier_spin` |
| Amy | `atk_piko_piko`, `await_input_amy_hearts`, `run_2`, `idle_2`, `null_86` |

**Other built-in slots:**

- `piggy_back` and `hanging`: every character but Tails (Tails carries); `upper_spin`: every
  character but Amy; `throw`: every character but Knuckles.
- `swim_float`, `swim_float_turn`, `swim_float_look_up`, `swim_float_move`, `spin_dash_charge`,
  `leap`, `trip_dash`: a character whose `interactions` row (with some partner) gives it the move
  that shows them.
- `hanging_turn`, `spin_attack_3`: optional; code compares with them but never shows them.

**The slots of each of the game's moves** (a character that binds the move fills these):

| Move | Slots |
| --- | --- |
| `sonic.air_dash` | `jump_dash` |
| `sonic.somersault` | `atk_neutral_a` |
| `sonic.skid_attack` | `atk_neutral_a` |
| `sonic.skid_attack_strong` | `atk_neutral_b` |
| `sonic.air_attack` | `atk_air` |
| `sonic.trick_up` | `upper_dash` |
| `sonic.trick_neutral` | none of its own |
| `sonic.bound_attack` | `trick_down` |
| `cream.fly` | `fly`, `fly_1`, `fly_exhausted`, `fly_cancel` |
| `cream.umbrella_glide` | `fly_cancel`, `umbrella_glide` |
| `cream.cheese_attack` | `atk_neutral_a`, `atk_neutral_b`, `null_40`, `null_41` |
| `cream.cheese_attack_alt` | `atk_neutral_a`, `atk_neutral_b`, `null_40`, `null_41` |
| `cream.cheese_attack_variant_c` | `atk_neutral_a`, `atk_neutral_b`, `null_40`, `null_41` |
| `cream.cheese_attack_air` | `atk_air`, `atk_air_2` |
| `cream.cheese_attack_air_alt` | `atk_air`, `atk_air_2` |
| `cream.cheese_attack_air_variant_c` | `atk_air`, `atk_air_2` |
| `cream.trick_down` | none of its own |
| `cream.trick_forward` | none of its own |
| `cream.trick_up` | none of its own |
| `tails.trick_up` | none of its own |
| `tails.trick_forward` | none of its own |
| `sonic.air_trick_up` | none of its own |
| `amy.air_trick_up` | none of its own |
| `amy.trick_neutral` | none of its own |
| `tails.fly` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.hover` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.high_fly` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.attack_fly` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.swim` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.swim_dash` | `fall`, `fly`, `fly_turn`, `fly_exhausted`, `unnamed_29`, `unnamed_29_1`, `null_30`, `null_31`, `null_32`, `swim`, `fly_change_dir`, `fly_exhausted_2`, `swim_dash`, `swim_turn` |
| `tails.tail_swipe` | `atk_neutral_a` |
| `tails.tail_spin` | `atk_neutral_b` |
| `tails.air_attack` | `spin_jump_b`, `atk_air` |
| `knuckles.glide` | `idle`, `spin_jump_b`, `fall`, `jump`, `glide`, `glide_turn`, `glide_land`, `glide_ground_slide`, `wall_attach`, `wall_climb_2`, `wall_spin_dash`, `wall_climb_3` |
| `knuckles.swim` | `idle`, `spin_jump_b`, `fall`, `jump`, `glide_turn`, `glide_land`, `glide_ground_slide`, `wall_attach`, `wall_climb_2`, `swim_move`, `wall_spin_dash`, `wall_climb_3` |
| `knuckles.knucklehead` | `knucklehead` |
| `knuckles.rising_punch` | `idle`, `spin_jump_b`, `fall`, `jump`, `glide`, `glide_turn`, `glide_land`, `glide_ground_slide`, `atk_air_punch_1`, `atk_air_punch`, `wall_attach`, `wall_climb_2`, `wall_spin_dash`, `wall_climb_3` |
| `knuckles.punch` | `atk_neutral_a` |
| `knuckles.uppercut` | `atk_neutral_b` |
| `knuckles.drill_claw` | `drill_claw` |
| `knuckles.climb` | `spin_jump_b`, `fall`, `jump`, `glide_land`, `wall_climb_2`, `wall_spin_dash`, `wall_climb_3` |
| `amy.hammer_attack` | `big_hammer_attack` |
| `amy.hammer_jump` | `null_74` |
| `amy.hammer_attack_air` | `atk_air` |
| `amy.hammer_spin_air` | `atk_piko_piko_air` |
| `amy.hammer_dive` | `trick_down` |
| `amy.air_dash` | `air_dash` |
| `amy.air_hang_jump` | `unnamed_29` |
| `amy.float_fall` | `null_31` |
| `shared.air_spin` | `spin_jump_a`, `spin_jump_b` |
| `shared.homing_attack` | `spin_jump_b` |
| `shared.tag_attack` | none of its own |
| `shared.cheese_lent_ground` | `command_cheese`, `command_cheese_air` |
| `shared.cheese_lent_air` | `command_cheese_air_2` |

The moves with "none of its own" show a slot named by an `abilities` slot field (below).

**A Lua move's own slots.** A move made in Lua lists the slots it shows
([section 4](#moves-sa3moves)): `slots = { "wave", "twirl" }`. They become slots. Every character
that binds the move must fill them. The move shows them with `player:play("wave")`.

**In Lua:**

| | |
| --- | --- |
| `player.animation` | The slot shown now (`"idle"`, `"glide"`, a Lua move's `"wave"`), or `nil` when the sprite shows none of the character's slots. Assigning it is `player:play(slot)`. |
| `player:play(slot [, { variant, speed, restart }])` | Show the character's animation for `slot` now. `variant`: the slot's own when left out. `speed`: 1 is normal (more than 0, at most 15.9). `restart = true` starts it again even when it is showing already. The player's state does not change; the sprite shows the slot until the state changes. An error when the character does not fill the slot. |
| `player:effect(effect [, dx, dy])` | Start the character's effect for that effect slot at the player, moved `dx`, `dy` pixels (`dx` toward where it faces). Returns `false` when the character's file gives none. |
| `sa3.characters.get(id).animations` | Slot → animation id, or `{ id, variant }`. |

#### Effects

Effect slots are sprites the engine starts at a player. Each is an animation reference, or
`false` for none.

| Effect | When | Who has one in the game |
| --- | --- | --- |
| `tag` | The tag action's charge effect at the player. | all five |
| `trick_neutral` | The burst after the neutral air trick. | Amy (hearts); the rest `false` |
| `hammer_jump` | The burst when `amy.hammer_jump` lands its hit. | Amy (hearts) |

A Lua move may list effects of its own: `effects = { "sparkle" }`. A character that binds the
move names an animation (or `false`) for each.

#### Abilities

`abilities` holds three kinds of field. Every field is required.

**Flags** (`true` or `false`):

| Flag | Sonic | |
| --- | --- | --- |
| `can_fly` | false | It flies (partner AI, bosses and objects ask). |
| `can_glide` | false | It glides. |
| `can_climb` | false | It climbs walls. |
| `can_air_dash` | true | It dashes in the air. |
| `can_hammer_bounce` | false | It bounces on its hammer. |
| `has_attack_companion` | false | A companion attacks for it (Cheese). |
| `is_super_capable` | true | It can turn super. |
| `can_homing_scan` | true | Its air jump looks for a homing target. |
| `can_glide_target_scan` | false | Its glide looks for a target. |
| `can_air_trick` | true | The trick button does air tricks. |
| `jump_air_allow_underwater` | true | Its air jump works under water. |
| `jump_air_cancels_tag_charge` | false | A jump press in the air drops a tag charge even when no air move is bound (Cream, Knuckles and Amy in the game). |

**Move bindings.** A binding is a move id or `false` (nothing happens). An id is one of the
game's moves (the table above), the name of any engine state, or a move a folder added
([section 4](#moves-sa3moves)).

| Field | Used when | Sonic |
| --- | --- | --- |
| `attack_ground` | Attack on the ground. When set it always wins over the next row. | false |
| `attack_ground_down`, `attack_ground_variants = { v1, v2, v3, v4 }` | Attack on the ground while holding down / otherwise, by the pair's ability variant. | false, `{ "sonic.somersault", "sonic.skid_attack_strong", false, "shared.tag_attack" }` |
| `attack_air` | Attack in the air; when set it always wins. | false |
| `attack_air_up`, `attack_air_down`, `attack_air_variants = { v1..v4 }` | Attack in the air with up / down held / otherwise. | `"sonic.trick_up"`, `"sonic.bound_attack"`, `{ false, "shared.air_spin", "sonic.air_attack", false }` |
| `jump_air` | Jump pressed again in the air; when set it always wins. | false |
| `jump_air_variants = { v1..v4 }` | Jump in the air, by the pair's ability variant. | `{ false, false, "sonic.air_dash", false }` |
| `underwater_action`, `underwater_action_alt` | Jump in the air under water (Tails' and Knuckles' swimming). | false, false |
| `trick_up`, `trick_down`, `trick_neutral` | The trick button in the air after a ramp or spring, with up / down / nothing held. Needs `can_air_trick`. | `"sonic.air_trick_up"`, `"sonic.bound_attack"`, `"sonic.trick_neutral"` |

The game's characters use the `*_variants` lists because what a character can do depends on the
partner. The variant comes from each character's `interactions` table (or defaults for custom
characters without an explicit partner entry). For a new character you can also use `attack_ground`,
`attack_air` and `jump_air`, which do not depend on the partner.

A move can be held like its original: `knuckles.glide` lasts while jump is held, `tails.fly`
rises on jump taps until its timer runs out. `player.state` shows the engine state the move is
in (`"knuckles_glide_update"`), or the id of a Lua move.

**Slot fields.** Some moves every character can do show a slot the character chooses. Each is a
slot name, or `false` for none.

| Field | What it shows | Sonic | Others in the game |
| --- | --- | --- | --- |
| `tag_start` | Starting a tag attack (`shared.tag_attack`). | `"atk_piko_piko"` | all `"atk_piko_piko"` |
| `tag_carry_start` | Riding a partner who glides off in the tag action. | `"gliding_atop"` | Knuckles `false` |
| `tag_carry_hold` | The same while the partner turns. | `"gliding_atop_turn"` | Knuckles `false` |
| `partner_carry = { gliding, turning }` | Riding a gliding partner. | `{ "gliding_atop", "gliding_atop_turn" }` | Knuckles `false` |
| `partner_boost` | The up air trick's launch (`sonic.air_trick_up`, `amy.air_trick_up`). | `"trick_up"` | Amy `"trick_up"`; others `false` |
| `partner_fly_launch` | The forward air trick (`cream.trick_forward`, `tails.trick_forward`). | `false` | Cream, Tails `"trick_side"` |
| `trick_neutral_slot` | The neutral air trick (`sonic.trick_neutral`, `amy.trick_neutral`). | `"trick_side"` | Amy `"trick_side"`; others `false` |
| `trick_up_followup` | After the up trick (`cream.trick_up`, `tails.trick_up`). | `false` | Cream, Tails `"trick_up"` |
| `trick_down_followup` | After the down trick (`cream.trick_down`). | `false` | Cream `"ground_pound"`, Tails `"trick_down"` |
| `land_reset = { ... }` | The slots it lands from as a plain landing, as many as it needs. May be empty. | `{}` | Cream `{ "swim_float", "swim_float_turn", "swim_float_look_up", "swim_float_move" }`, Knuckles `{ "swim_float", "swim_float_turn", "swim_float_look_up" }` |

A slot a slot field names must be filled in `animations`.

#### UI pictures

`ui` holds its pictures outside its own sprite. Each is an animation reference, or `false`.

| Field | What it is | Sonic |
| --- | --- | --- |
| `life_icon` | The stage HUD's life icon. | `{ "life_counter", 0 }` |
| `intro_name` | Its name on the stage intro. | its variant of the intro's name animation |
| `itembox_icon` | Its 1-UP item box icon. | `{ "item_box_type", 0 }` |
| `omochao` | Omochao's look when it picks him up. | `"omochao1"` |
| `select_name_tag` | Optional character select name tag (`"anim"` / `{ "anim", var }`, or a locale-keyed map). | none |
| `select_name_tag_by_lang` | Optional per-language character select name tags `{ jp = ..., en = ..., pt_br = ... }`. | none |

#### Colours and looks

| Field | What it is | Sonic |
| --- | --- | --- |
| `colors.normal` | The colour list its indexed poses are drawn in. | `"sonic.normal"` |
| `colors.underwater` | Its colours under water: one colour list, or `{ ocean_base =, toy_kingdom =, twinkle_snow =, cyber_track =, cyber_track_act9 = }`, or `false` (the zone's water look). | one list per zone, `"sonic.underwater.ocean_base"`, ... |
| `looks.normal`, `looks.underwater`, `looks.tag_flash`, `looks.afterimage`, `looks.super` | Its look in each state where the game changes its colours: a look's id, a table of effects, or `false` (none; for `tag_flash` and `super`, the game's derived look). Full-colour poses take these where the game would change the colour list. | `false` |

#### Interactions

`interactions` says what the character does with other characters. It is written from the
character's own side, with an entry per partner id and an `anyone` entry for every partner not
named explicitly:

```lua
interactions = {
    anyone = {
        as_leader = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            team_type = "speed",
            moves = { jump_air = "sonic.air_dash", attack_ground = "sonic.attack_ground" },
        },
        as_partner = {
            tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
            partner_ai = "vanilla",
        },
    },
    tails = {
        as_leader = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            team_type = "speed",
            team_name = "UNBREAKABLE BOND",
            team_description = "Sonic & Tails",
            sounds = { jump = "se.spring" },
            on_pair_init = function(self_p, other_p) end,
            on_pair_update = function(self_p, other_p) end,
        },
        as_partner = {
            animations = { idle = "sonic.bored_a", run = "sonic.run_2" },
            tag_action = { ground = "tag.sonic_ground", air = function(leader, partner) end },
            partner_ai = "vanilla_close",
            sounds = { skid = false },
        },
        sounds = { land = "mymod.clank" }, -- either role
    },
},
```

Every field below is accepted at an entry's top level (either role), inside `as_leader`, or inside
`as_partner`. Lookup order: `interactions[other].<role>` → `interactions[other]` →
`interactions.anyone.<role>` → `interactions.anyone` → character default. Unknown or disabled
partner ids in `interactions` are ignored without error.

| Field | Role | Meaning |
| --- | --- | --- |
| `ability_bits` | either | List of named flags (e.g. `{ "boost", "spin_dash", "spin_roll", "air_trick" }`), `{ flag = true }` map, or integer bitmask. All 24 named flags: `boost`, `spin_dash`, `amy_leap`, `attack_ground_v1`, `attack_ground_v2`, `attack_ground_down`, `spin_roll`, `jump_air_v1`, `jump_air_v2`, `fly_boost`, `glide_homing`, `glide_v1`, `glide_v2`, `hammer_bounce`, `attack_air_v1`, `attack_air_v2`, `attack_air_up`, `attack_air_down`, `cream_boost`, `water_float_cream`, `water_float_knuckles`, `underwater_swim`, `underwater_swim_alt`, `air_trick`. |
| `team_type` | `as_leader` | `"speed"`, `"power"`, `"fly"`, `"normal"`, or `"none"` / `false`. |
| `team_name`, `team_description` | `as_leader` | Team banner name (1–63 chars) and description (1–159 chars), per-language map `{ [lang] = string }`, or `false`. |
| `team_banner` | `as_leader` | Optional team banner sprite (`"anim"`, `{ "anim", var }`, `{ anim = ..., variant = ... }`, locale map `{ [lang] = ... }`, or `false`). Resolved by `sa3.characters.team_info(leader_id, partner_id [, lang])`. |
| `tag_action` | `as_partner` | `{ ground = "tag.xxx" \| fn(leader, partner) \| false, air = "tag.yyy" \| fn(leader, partner) \| false }`. |
| `partner_ai` | `as_partner` | Partner AI id in `sa3.partner_ai` (e.g. `"vanilla"`, `"vanilla_close"`), or `false`. |
| `animations` | either | `{ [slot_name] = "anim_id" \| { "anim_id", variant } }` pair animation overrides (resolved transparently by `player:set_anim(slot)`). |
| `moves` | either | `{ [ctx] = "move_id" \| false }` pair move overrides for `jump_air`, `underwater_action`, `underwater_action_alt`, `attack_ground`, `attack_ground_down`, `attack_air`, `attack_air_up`, `attack_air_down`, `trick_up`, `trick_side`, `trick_neutral`, `trick_down`, `tag_ground`, `tag_air`, `rail_action`. |
| `sounds` | either | Sound event table ([section 13](#player-sounds)). |
| `on_pair_init`, `on_pair_update` | either | `function(self_player, other_player)` running once on stage load / every frame. |

To change one pair in another folder, overwrite that field:
`sa3.characters.overwrite("tails", { interactions = { sonic = { as_partner = { animations = { idle = "tails.bored_a" } } } } })`.

#### Partner AI (`sa3.partner_ai` & `partner_ai/*.lua`)

Partner AI scripts live in `partner_ai/<id>.lua` (vanilla ships `data/lua/partner_ai/vanilla.lua`
and `vanilla_close.lua`) and register under `sa3.partner_ai` (`add`, `replace`, `disable`, `get`,
`list`, `info`). A definition returns `{ init = fn(ai, partner, leader), update = fn(ai, partner, leader) -> keys_u16, teardown = fn(ai), enemy_cue = fn(ai) -> bool, target_cue = fn(ai, partner, x_q, y_q), tunables = { ... } }`.

The `sa3.PartnerAi` userdata (`ai`) exposes `ai.state` (per-stage table), `ai.tunables`, struct
fields (`mode`, `offset_x_q`, `offset_y_q`, `frame_count`, `stuck_frames`, `enemy_cue_flag`,
`activity_timer`, `hurt_cooldown`, `target_x_q`, `target_y_q`, `target_dist_sq`, `keys`,
`keys_pressed`, `input_index`, `history_index`), and methods `ai:push_input(keys)`,
`ai:set_input(keys)`, `ai:reset_struct()`, `ai:history_clear()`, `ai:history_push(leader)`,
`ai:history_get(1..32)`. Use `sa3.stage.button_mask("jump"|"attack"|"trick")` for button masks.

#### Companions (`sa3.companions` & `companions/*.lua`)

Companions live in `companions/<id>.lua` (vanilla ships `data/lua/companions/cheese.lua`, id
`"cheese"`) and register under `sa3.companions` (`add`, `replace`, `disable`, `get`, `list`, `info`).
Any character with `companion = "cheese"` (and `abilities.has_attack_companion = true` to hit
enemies and bosses) spawns and commands it. A definition returns `{ init = fn(comp, owner), update = fn(comp), command = fn(comp, cmd, player, cmd_name), tunables = { ... } }`.

The `sa3.Companion` userdata (`comp`, also accessible as `sa3.stage.companion`) exposes `valid`,
`state`, `tunables`, position/state fields (`x_q`, `y_q`, `target_x_q`, `target_y_q`, `offset_x`,
`offset_y`, `speed_q`, `move_state`, `facing_left`, `attacking`, `invisible`, `cmd`, `anim_idx`,
`timer`, `phase`, `owner_facing`, `owner_angle`, `owner`, `lent_from`, `anim_done`, `frame_flags`,
`oam_flags`, `anim_speed`, `sprite_anim`, `sprite_variant`), and methods `comp:set_anim(anim_name [, variant])`,
`comp:update_and_draw()`, `comp:update_sprite()`, `comp:draw_sprite()`, `comp:hitboxes_clear()`,
`comp:send_mp_owner(player)`, `comp:destroy()`.

#### The verbs on characters

- `add(id, def)`: a complete definition under a new id.
- `replace(id, def)`: a complete definition under the same id. A part is refused:
  `replace takes a whole character (overwrite changes single fields); it is missing ...`.
- `overwrite(id, changes)`: changes only the fields named. The result must still be complete:
  `{ physics = sa3.none }` is refused (`after this overwrite the character is missing ...`), and
  nothing changes.
- `disable(id)`: below.
- `get(id)`: a complete copy, every field, slot names and animation ids included. Give it to
  `add` under a new id to make a variant.

#### Disabling a character

`sa3.characters.disable("sonic")` takes Sonic off the roster:

- He is not offered on the character select screens.
- He cannot be set as a player (`set_player` raises an error).
- A new game starts with the first two unlocked, playable characters in `select_order`. With only
  one of them, it partners itself. With none unlocked, it starts with the first two playable ones.
- A player whose character is disabled plays the starting team's character instead.
- His moves, animations and sounds stay. Another character can still bind `sonic.air_dash` and
  show `sonic.idle`.
- Disabling every character is an error in the mod console: `the content folders disable every
  character: none would be playable, so none is disabled`. The game needs one, so they all stay on.

```lua
-- main.lua: a cast of two
for _, id in ipairs({ "sonic", "cream", "tails", "knuckles", "amy" }) do
    sa3.characters.disable(id)
end
-- characters/shade.lua (select_order 0) and characters/rouge.lua (select_order 1) start the game
```

#### Custom movement via Lua moves

The old C-intercepting hooks (`on_jump_action`, `on_attack`, `on_trick`, and `movement` =
`{ on_ground, on_air, on_slope, on_physics }`) were removed in Step 3C4 now that all vanilla moves
are Lua. To give a character completely custom ground, slope, or air movement, write Lua moves on
top of the physics kernel primitives (`player:ground_to_air_speed()`, `player:move()`,
`player:collide_ground()`, `player:collide_walls()`, `player:collide_air()`, `player:apply_slope()`):

```lua
-- no momentum, no slope pull: constant 3.0 px/frame on ground and in air
local SPEED_Q = sa3.int.q(3.0)

sa3.moves.add("mymod.tank_ground", {
    on_enter = function(player)
        player:move_shape("standing", "feet")
    end,
    on_update = function(player)
        if sa3.int.band(player.keys, 0x10) ~= 0 then
            player.ground_speed_q = SPEED_Q; player.facing_left = false
        elseif sa3.int.band(player.keys, 0x20) ~= 0 then
            player.ground_speed_q = -SPEED_Q; player.facing_left = true
        else
            player.ground_speed_q = 0
        end
        player:ground_to_air_speed()
        player:move()
        player:collide_walls()
        if player:collide_ground() == "left_ground" then
            player:set_state("mymod.tank_air")
        end
    end,
})
```

To adjust a single parameter of a vanilla move for one character without copying the move, use
`tuning` in the character definition (`tuning = { knuckles = { glide = { speed = 4.5 } } }`); to
change it for every character, use `sa3.moves.overwrite`.

#### Walk-through: a copy of Sonic with poses of its own

1. Copy `data/lua/characters/sonic.lua` into your folder as `characters/shade.lua`.
2. Delete the `number = 0` line and set `name = "SHADE"` and `select_order = 5`.
3. Draw a pose, `sprites/shade/idle/1.png`, and give it an animation file,
   `sprites/shade/idle.lua`: `return { frames = { { picture = "1.png", time = 8 } } }`.
4. In `characters/shade.lua` change `idle = "sonic.idle"` to `idle = "shade.idle"`. Shade now
   stands in its own pose and does everything else in Sonic's.
5. Do the same for the next slot (`run`, `spin_jump_a`, `fall`, ...), one at a time. Every step
   works on its own. The slots of a move are in the table above.

#### Walk-through: a new character that borrows Knuckles' glide with its own poses

```lua
-- characters/hawk.lua (start from a copy of sonic.lua)
return {
    name = "HAWK",
    ...
    abilities = {
        ...
        jump_air = "knuckles.glide", -- jump again in the air: Knuckles' glide
        can_glide = true,
        can_climb = true,
        ...
    },
    animations = {
        ...
        glide = "hawk.glide",              -- knuckles.glide needs these slots
        glide_turn = "hawk.glide_turn",
        glide_land = "hawk.glide_land",
        glide_ground_slide = "hawk.slide",
        wall_attach = "hawk.cling",
        wall_climb_2 = "hawk.climb",
        wall_spin_dash = "hawk.wall_jump",
        wall_climb_3 = "hawk.climb_top",
    },
}
```

The glide moves exactly as Knuckles' does and shows Hawk's poses. Leave out `glide` and the
file is refused with `the slot 'glide', which knuckles.glide needs`.

#### Walk-through: a character's own animations

A character keeps its own animations under `sprites/`, in a folder named after its id:

```
characters/hawk.lua         -- the character
sprites/hawk/idle.lua       -- animation hawk.idle: its own timings
sprites/hawk/idle/1.png
sprites/hawk/idle/2.png
sprites/hawk/spin/1.png     -- animation hawk.spin: PNGs alone
sprites/hawk/spin/2.png
sprites/hawk/spin/3.png
```

A `.lua` file beside a picture folder is that animation's file ([Animations](#animations)):

```lua
-- sprites/hawk/idle.lua: a short blink
return { frames = { { picture = "1.png", time = 90 }, { picture = "2.png", time = 6 } } }
```

A folder of numbered PNGs with no `.lua` is an animation too: its poses in number order, 6 frames
each, round again. A folder at an id that exists already (`sprites/sonic/idle/`) changes that
animation's poses instead. A file there that is neither is an error in the mod console. The
character's file names its animations like any others: `idle = "hawk.idle"`.

**A new animation for a Lua move.** The move lists its slot; the character fills it:

```lua
-- moves/hawk/dance.lua
return {
    slots = { "dance" },
    on_enter = function(player) player:play("dance") end,
    on_update = function(player)
        if player.ground_speed ~= 0 then player:set_state("ground") end
    end,
}
```

```lua
-- characters/hawk.lua
abilities = { ..., attack_ground = "hawk.dance", ... },
animations = { ..., dance = "hawk.spin", ... }, -- the PNG-only animation above
```

Any other character that binds `hawk.dance` fills `dance` with a pose of its own.

## 13. Sound (`sa3.audio`)

Every sound the game can start is a **cue**: `vanilla`'s own sound effects, voices, jingles and
songs, and every sound a mod adds. `vanilla` and mods use the exact same `.ogg` / `.wav` (plus
`.aif` for samples) cue format and unified mixer (`vanilla/cues/` on disk). Cues are content:
`sa3.audio` has the verbs of [section 1](#the-verbs) (`add`, `overwrite`, `replace`, `disable`,
`get`, `list`, `info`). The game, the menus and the Lua API all start sounds through the same cue
layer, so a mod can play any cue, add its own, and give any cue another sound wherever the game
uses it.

What sound files a folder brings and which cue plays what are set up **once, at start**, with the
rest of the content ([section 1](#mods-apply-only-at-start)). While the game runs a mod plays and
stops sounds, and its [`audio_play` handler](#sound-events) decides starts as they happen. A
stream cue is added at start too; only its compressed file is held in memory, and it is decoded
while it plays ([Adding](#adding-sounds)). After a reset without a mod none of its cues, sounds,
decoders or memory are left.

- [Cues](#cues)
- [Adding sounds](#adding-sounds)
- [Playing sounds and handles](#playing-sounds-and-handles)
- [Buses](#buses)
- [Replacing the game's sounds](#replacing-the-games-sounds)
- [Sound events](#sound-events)
- [Music](#music)
- [Player sounds](#player-sounds)
- [Limits and memory](#limits-and-memory)
- [Mods in a `.zip`](#mods-in-a-zip)
- [The Sound Test](#the-sound-test)

### Cues

Every cue has an **id**, and the API names cues by id only.

- **`vanilla`'s cues** are extracted from the ROM on first launch (or via `"RE-EXTRACT FROM ROM"` /
  `--reextract`) into the studiable `vanilla/cues/` folder: `.ogg` stream cues for looping music
  and loops, `.wav` sample cues for one-shot sound effects, voices and jingles, and
  `vanilla/cues/*.lua` definitions in the exact layout a mod uses. Ids come from the game's sound
  constants: music `mus.*` (`"mus.route_99.act_1"`), jingles also `mus.*` (`"mus.1_up"`), effects
  `se.*` (`"se.jump"`, `"se.ring_old"`), voices `voice.*` (`"voice.sonic.whoa"`), plus
  `"unnamed.cue_612"` for the one active cue without a constant. A few game cues have a second
  constant (`mus.extralife` is `mus.1_up`); it is not an id, and naming it is an error that gives
  the id.
- **A folder's cues** have the ids it adds them under. Use a name of your own as a prefix:
  `"mymod.jump"`.

**Ids added later.** A sound field may name a cue that a later folder adds: a character's
`sounds`, a move's `sounds`, an animation step's `sound`, `same_as`. Until a folder adds it, it
sounds like nothing; when every folder has loaded, a cue named that way that no folder adds is
logged once ("names the sound cue '…', which no content folder adds; it is silent").

Wherever this document says *cue*, a cue's id is meant. `false` means "no sound" in the sound
fields of characters, moves and pairs ([Player sounds](#player-sounds)).

`sa3.audio.get(id)` gives a cue's definition as it stands, and `sa3.audio.list()` the ids of every
cue that is on. `sa3.audio.info(id)` adds `sound`: what the mixer has for the cue now.

| `info(id).sound` field | For | Meaning |
| --- | --- | --- |
| `kind` | every cue | `"sample"` or `"stream"`. |
| `bus` | every cue | `"music"`, `"sfx"`, `"voice"` or `"jingle"`. |
| `player` | cues bound to a game player slot (optional) | `"bgm"`, `"se1"`, `"se2"`, `"se3"`. |
| `plays` | a cue another plays in place of | The id of that cue (`same_as`, [Replacing](#replacing-the-games-sounds)). |
| `silent` | a disabled cue, or one whose sound cannot be used | `true`. |
| `file` | sample, stream | The path in the folder (`vanilla` or mod). |
| `volume` | sample, stream | As defined. |
| `error` | sample, stream that failed | Why it is silent (bad file, too large, bad loop points). |
| `stream`, `loop`, `speed_up`, `pitch_variance`, `max_instances`, `priority` | sample, stream | As defined (`speed_up` is `"tempo"`, `"stretch"`, `"none"` or `{ cue = id }`). |
| `frames`, `rate`, `channels`, `duration` | sample, stream that loaded | Length in sample frames, sample rate, channels, length in seconds. |
| `loop_start`, `loop_end`, `loop_start_samples`, `loop_end_samples` | sample, stream that loaded | The loop, in seconds and in sample frames of the file (`[start, end)` repeats). |

### Adding sounds

A folder (`vanilla` or any mod) adds a cue with a file under `cues/` (`cues/mymod/boing.wav` is
cue `mymod.boing`, that file with the defaults below), a definition file `cues/<id>.lua`, or
`sa3.audio.add(id, def)`. There are two kinds: a **sample** (a sound file decoded whole into memory:
effects, voices) and a **stream** (a sound file decoded while it plays: music and looping tracks).
Paths are inside the folder (see [`.zip`](#mods-in-a-zip)).

A file that cannot be used (not found, a format it does not take, malformed,
[too large](#limits-and-memory), bad loop points) leaves the cue added and **silent**: the reason is
logged once and is `info(id).sound.error`. A silent cue plays nothing and is not listed in the
Sound Test. A definition with a field of the wrong type or out of range is an error, and nothing is
added.

**Sample and stream cues**

```lua
sa3.audio.add("mymod.jump", { file = "sounds/jump.wav", volume = 0.8, pitch_variance = 0.05,
                              max_instances = 2, priority = 100 })
sa3.audio.add("mymod.stage", { file = "music/stage.ogg", stream = true,
                               loop_start = 12.5, loop_end = 96.0, speed_up = "tempo" })
sa3.audio.overwrite("mymod.jump", { volume = 0.5 }) -- that one field; the file stays
```

| Field | Default | Meaning |
| --- | --- | --- |
| `file` | required | `.wav` (PCM 8, 16, 24 or 32-bit, or 32-bit float), `.aif` / `.aiff` / AIFC without compression, `.ogg` (Vorbis). Mono or stereo, any sample rate. A stream takes only `.ogg` and `.wav`. No MIDI, no tracker formats, no `.mp3`. |
| `stream` | `false` | `true`: keep the file itself (compressed, for `.ogg`) in memory and decode it in blocks of 4096 frames while it plays, instead of decoding it whole when it is added. For music: a three-minute stereo `.ogg` takes the size of the file (a few MB) where a decoded sample would take about 60 MB. |
| `bus` | `"sfx"`; a stream `"music"` | See [Buses](#buses). |
| `player` | optional (`"bgm"`, `"se1"`, `"se2"`, `"se3"`) | Game player slot used when started as a game song (`play_song`, stage music, jingles). |
| `volume` | `1` | `0` .. `4`. |
| `pitch_variance` | `0` | `0` .. `1`: each play is pitched by a random factor in `[1 - v, 1 + v]`. |
| `max_instances` | `4` | `1` .. `65535`: how many of this cue may sound at once. One more ends the oldest (over 5 ms). |
| `priority` | `64` | `0` .. `255`, higher is more important. See [Limits](#limits-and-memory). |
| `loop` | a stream `true`, a sample `false` | Whether it repeats when nothing else says so. |
| `loop_start`, `loop_end` | start and end of the file | The loop in seconds; `[loop_start, loop_end)` repeats exactly to the sample frame: the frame after `loop_end` − 1 is `loop_start`. |
| `loop_start_samples`, `loop_end_samples` | | The same in sample frames of the file. Give seconds or frames, not both (error). |
| `speed_up` | a stream `"tempo"`, a sample `"none"` (vanilla music uses `"stretch"`) | What happens to the sound when it is the music and the game changes the music's tempo (speed shoes ×2): `"stretch"` performs pitch-preserving WSOLA time-stretching (speeds up/slows down tempo without shifting musical pitch); `"tempo"` plays the file faster (its pitch rises with it); `"none"` leaves it as it is; `{ cue = "mymod.stage_fast" }` switches to that cue at the same relative position (position / length) while the game's tempo is above 1, and back when it returns to 1. The other cue must be a loaded sample or stream cue when the switch is due, else the sound stays on its own file (logged once). Below 1 a sound with `{ cue = ... }` is left alone. |

Loop points that are out of order, past the end of the file or less than one frame apart leave
the cue added and silent; the message names both points and the file's length.

A sample cue started as a sound of its own plays as a free sound ([Playing](#playing-sounds-and-handles)).
A stream cue started any way but `sa3.audio.play` goes on the music slot ([Music](#music)).

### Playing sounds and handles

```lua
local h = sa3.audio.play("mymod.jump", { volume = 0.5, pan = -0.3, pitch = 1.2 })
sa3.audio.play("se.spring", { position = { player.x, player.y } })
local hum = sa3.audio.play("mymod.hum", { loop = true, fade_in = 0.5 })
-- later
hum.volume = 0.2
hum:stop(1.0) -- fade out over a second
```

`sa3.audio.play(cue [, opts])` starts any cue (`vanilla` or a mod's, sample or stream) as a
**free sound** and returns a **handle**. Every option works identically for every cue.

| Option | Default | Meaning |
| --- | --- | --- |
| `volume` | `1` | `0` .. `4`. |
| `pan` | `0` | `-1` .. `1`, a balance: at `0` both sides are at full level, at `-1` the right side is silent. |
| `pitch` | `1` | `0.25` .. `4`, a speed factor (2 = an octave up). |
| `loop` | as the cue says | `true`: repeat; `false`: once, even a cue that loops by itself. |
| `bus` | the cue's | Play on another bus. |
| `fade_in`, `delay` | `0` | Seconds, `0` .. `600`. |
| `position` | none | `{ x, y }` in world pixels: panned by the horizontal distance from the centre of the screen (half a screen width = full pan) and faded with distance (full level within half a screen width, silent from two screen widths on). |

As many free sounds play at once as are started, up to 65,535 ([Limits](#limits-and-memory)). A
stream cue started some other way than `sa3.audio.play` (or any cue started in place of music)
goes on the music slot ([Music](#music)). `same_as`, a cue's new sound and the `audio_play` hook
apply to every start (a handle is on the sound that actually started).

A handle:

| | |
| --- | --- |
| `h:stop([fade])` | Stop, with an optional fade in seconds (`0` .. `600`). |
| `h:pause()`, `h:resume()` | |
| `h.playing` | `true` while it is started (or waiting out its `delay`) and not paused or over. |
| `h.time` | Seconds it has sounded; `0` once it is over. |
| `h.cue` | Name of the cue that was asked for; `nil` if that cue no longer exists. |
| `h.volume`, `h.pan`, `h.pitch` | Read and write (clamped to the ranges above). A handle that is over reads `0`, `0`, `1` and ignores writes. |

A handle on a sound that never started (a silent cue, or every voice taken by more important
sounds) is valid and behaves like one that is over.

| | |
| --- | --- |
| `sa3.audio.stop(cue [, fade])` | Stop every sound of this cue (for a replaced cue: what its last start began, see [Replacing](#replacing-the-games-sounds)). |
| `sa3.audio.stop(bus [, fade])` | `"music"`, `"sfx"`, `"voice"`, `"jingle"` or `"master"` (everything): stop every sound on that bus. This stops sounds; it does not touch the bus's setting. |
| `sa3.audio.is_playing(cue)` | Whether a sound of the cue (or of what it is replaced by) is sounding. |
| `sa3.audio.play_song(cue)` | Start a cue on its game player slot (like the game's `m4aSongNumStart`), no handle. |
| `sa3.audio.stop_song(cue)` | Stop it the way the game does. |
| `sa3.audio.stop_all()` | Stop all player slots and every free sound (`m4aMPlayAllStop`). |

All sounds (`vanilla` and mods alike) are mixed together in one 48 kHz float mixer on the game
thread: what is playing is held while the pause menu or the overlay menu holds sound. A full-scale
sample at volume 1 on a bus at 1 peaks at a quarter of full output; a soft limiter keeps the sum in
range.

### Buses

Every cue is on one of four buses: `music`, `sfx`, `voice`, `jingle`; `master` is all of them.
`vanilla`'s cues are on a bus by their role (`music`, `sfx`, `voice`, `jingle`); a mod's cue on
the one its definition gives. The player sets the same volumes in the options (F1 menu > Display:
MASTER / MUSIC / SFX / VOICE / JINGLE VOLUME, each also MUTED), saved in `settings.json` under
`audio_buses`.

| | |
| --- | --- |
| `sa3.audio.bus(name)` | `name` is `"music"`, `"sfx"`, `"voice"`, `"jingle"` or `"master"`. |
| `bus.volume` | `0` .. `1`, read only. |
| `bus.muted` | `true` / `false`, read only. |
| `bus.name` | |
| `sa3.audio.master` | The same as `sa3.audio.bus("master")`. |

**A bus is the player's setting, and mods cannot change it.** Writing any field of a bus raises
`"… a bus's volume and mute are the player's settings; mods can read them, not change them"`. A
mod that wants its sounds quieter or gone sets the handle's or the cue's `volume`, sets
`sa3.audio.music.volume`, or stops them (`sa3.audio.stop(cue or bus)`, `sa3.audio.music.stop()`).

### Replacing the game's sounds

Any cue, `vanilla`'s or another mod's, gets another sound with the verbs while content loads.
Because `vanilla`'s cues live in `vanilla/cues/` in the same format as any mod, replacing a vanilla
sound uses the exact same mechanism. The new sound plays at every start of the cue: the game's,
the menus', other mods' and `sa3.audio.play`.

```lua
-- a new sound for the cue: a file of this folder
sa3.audio.replace("se.ring_old", { file = "sounds/ring.wav", bus = "sfx" })
-- or another cue plays in its place
sa3.audio.replace("se.spring", { same_as = "mymod.boing" })
sa3.audio.overwrite("mus.route_99.act_1", { same_as = "mymod.stage" })
-- or nothing: the cue is silent
sa3.audio.disable("se.lost_rings")
```

The same works as a file at the cue's path in `cues/`, such as `cues/se/ring_old.wav`,
`cues/mus/route_99/act_1.ogg`, or `cues/se/spring.lua` returning `{ same_as = "mymod.boing" }`.

**`same_as`** makes a cue play another in its place (`add` refuses it: a new cue has a sound of
its own). A cue cannot be its own `same_as`. **One step only**: when B plays in place of A, what
plays in place of B is not followed.

**Which sound wins.** Each folder has at most one for a cue: the newest change of the newest
folder is in force (with several mods, the last in load order), then `vanilla`'s own definition.
A sound that cannot play (its file failed to load) is passed over. `info(A).sound.plays` names
what plays in place of A.

**Choices while the game runs** (only for one character, only in one zone, ...) are the
[`audio_play` handler](#sound-events)'s: it sees every start and returns the cue that plays,
`e.requested` for the cue that was asked for as it is, or `false` for nothing:

```lua
sa3.audio.overwrite("mus.route_99.act_1", { same_as = "mymod.stage" })
sa3.on("audio_play", function(e)
    -- the stage's own song unless the player is Shade
    if e.requested == "mus.route_99.act_1" and sa3.player().char_id ~= "shade" then
        return e.requested
    end
end)
```

What else changes for a cue A that another sound plays in place of:

- `sa3.audio.stop(A)`, `is_playing(A)` and the game's own stop, continue and "is it playing" act
  on what A's last start began; before any start of A, on what plays in place of A.
- If a start of A starts a different sound than the start before it, what that earlier start
  began is stopped first.
- Starting B directly is not affected; `is_playing(A)` is also true while B sounds because
  something else started it.

### Sound events

Four events through `sa3.on` ([section 3](#3-events)). Each handler gets one read-only table;
every cue in it is an id.

| Event | When | Fields |
| --- | --- | --- |
| `audio_play` | A sound is about to start, before anything sounds. Every start the game makes, `play`, `play_song`, `music.play` / `push` / `pop`, `player:sound`. The game's "start or change" / "start or continue" forms only when they really start the cue. | `cue` (the cue that is about to sound, after `same_as`), `requested` (the cue that was asked for), `bus`, `source` (`"lua"` for `sa3.audio.play`, `play_song`, `music.play` / `push` / `pop`; `"game"` for everything else, including `player:sound`) |
| `audio_stop` | A sound is over. | `cue`, `bus`, `reason`: `"stop"` (a stop reached it, or another sound took its place) or `"end"` (it ran out or faded out) |
| `audio_loop` | A looping sample, stream, or handle started over (at most once per voice per frame). | `cue`, `bus` |
| `music_change` | The cue that counts as the music is a different one than a frame ago. The music is the cue on the music slot, else the newest free sound on the `music` bus, else nothing (also while the music is paused). | `cue` (`nil` when there is no music now), `bus`, `previous` |

`audio_play` runs inside the start and decides it:

- return `false`: the sound does not start;
- return a cue: that cue starts instead, as it is (what plays in place of it is not followed;
  `e.requested` starts the asked-for cue itself);
- return `true`: it starts as it is;
- any of these ends the round (later handlers are not called); `nil` lets the next handler see
  it. A return that is none of these is logged and the sound starts as it is.

A start made by an `audio_play` handler itself is not reported to `audio_play`. The other three
events are collected while the sound runs and delivered once per frame, after the frame's sound.

```lua
sa3.on("audio_play", function(e)
    local p = sa3.player()
    if e.requested == "se.jump" and p ~= nil and p.char_id == "shade" then
        return "mymod.boing"
    end
end)
sa3.on("music_change", function(e) sa3.log("music: " .. tostring(e.cue)) end)
```

**What sound handlers may not do.** Sound is presentation: it never changes the game. While an
`audio_play`, `audio_stop`, `audio_loop` or `music_change` handler runs,
every `sa3` call that changes the game raises an error, and that error costs the handler its
hook like any other. That covers writes to player, stage, camera, save and sprite fields; the
player actions (`launch`, `hurt`, `kill`, `give_rings`, `give_item`, `set_state`, `teleport`,
`set_boost`, `set_flag`, `set_animation`, `move_and_collide`, …); `sa3.spawn`, `sa3.cancel`,
`sa3.stage.warp`, the camera functions, `sa3.input.inject` / `capture`, the `save:` writes,
the verbs of every kind of content, `sa3.characters.unlock` / `set_player`, `sa3.sprites.spawn`
and the sprite fields, `sa3.colors.set` and `sa3.assets.replace`. Sound calls (`play`, `stop`,
handles, music, `player:sound` / `stop_sound`) are allowed. What a handler can still
do is set its own Lua variables or storage, which a game hook may read later:
keep game decisions out of sound handlers.

### Music

`sa3.audio.music` acts on the music: the cue on the music slot (`vanilla` or a mod's). It works
through the game's own music logic, so jingles (1-up, invincibility, speed shoes, drowning, boss),
fades, act clear, death and game over treat a mod's music identically to `vanilla`'s.

A stream cue, or any cue started in place of a music or jingle cue, plays on the music slot:
everything the game does to its music (stop, continue, fade out, fade in, volume, speed-shoes
tempo, the overlay's hold, another cue taking the slot, "is this song on") applies to it. When it
runs out the music stops as usual.

| | |
| --- | --- |
| `music.play(cue [, { fade_in =, restart = }])` | Make `cue` the music. In a stage it becomes the stage's song, so it comes back after a jingle. A cue that already is the music and sounding is left alone unless `restart = true`. Returns `true` when it is now the music. |
| `music.stop([fade])` | Stop the music. In a stage the game does not start the stage's song again until `play`, `resume` or `pop`. |
| `music.current()` | Name of the cue on the music slot (sounding or paused), or `nil`. |
| `music.pause()`, `music.resume()` | Pause holds the music where it is (the game does not restart the stage's song meanwhile). |
| `music.push(cue)` | Start `cue` and remember the music and its position. At most 8 deep; `false` when the stack is full or nothing started. |
| `music.pop()` | Back to the music before the last `push`, at its position; also happens by itself when the pushed cue runs out. `false` when nothing was pushed. |
| `music.tempo` | Read / write, `0.25` .. `4` (default 1): a factor on top of whatever tempo the game sets, applied to the music cue's playback speed. |
| `music.volume` | Read / write, `0` .. `4` (default 1): a factor on the music slot's output. |
| `music.position` | Read / write, seconds: the playback position in the current music cue's file (clamped to it). At most 3600 s. |
| `music.speed` | Read only: the game's tempo times `music.tempo`. |
| `music.paused` | Read only. |
| `music.depth` | Read only: how many cues are pushed. |

`tempo` and `volume` go back to 1 and the stack is emptied at Reset Game.

### Player sounds

Every sound the engine starts on behalf of a player is a *player sound event*. A character, a
pair of characters and a move can each set the cue for every event. The list
(also `MOD_PLAYER_SOUND_EVENTS` in `include/platform/shared/mod_audio.h`):

| Event | When | The game's own cue |
| --- | --- | --- |
| `voice.hurt` | A hit with no rings kills the player | the character's voice |
| `voice.death` | Any other death | the character's voice |
| `voice.trick` | An air trick starts | the character's voice (Knuckles none) |
| `voice.victory`, `voice.victory_gold` | The act-clear pose (gold: a top-rank time) | the character's voice |
| `voice.select`, `voice.announcer_1`, `voice.announcer_2` | Character select: picked, name as leader, name as partner (played by `screens/character_select.lua`). | — |
| `fly` | Flying (`tails.fly`, `cream.fly`); kept going while flying, stopped when it ends | Tails / Cream flying |
| `trick_down_followup` | The second phase of the down trick | Cream `se.air_trick_sa2` |
| `jump` | Every jump | `se.jump` |
| `spin` | Rolling starts | `se.spin_attack` |
| `spindash_charge`, `spindash_release` | Spin dash start and each charge tap; release | `se.spin_attack`, `se.spin_release` |
| `skid` | Braking skid | `se.stopping` |
| `land` | Touching the ground from the air | nothing |
| `hurt` | A hit with rings | nothing (the rings make `ring_loss`) |
| `ring_loss` | The rings scatter | `se.lost_rings` |
| `death` | The death sound | `se.hit_with_no_rings` |
| `trick_up`, `trick_down`, `trick_neutral` | An air trick starts (with `voice.trick`) | nothing |
| `tag_ground`, `tag_air` | A tag action starts on the ground / in the air | nothing |
| `tag_charging`, `tag_charged` | The tag action charges / is charged | `se.tag_action_charging`, `se.tag_action_charged` |
| `anim_step` | A step of one of the player's animations plays a cue; keyed by that cue | the step's cue |

**Where entries are set:**

| Level | Field |
| --- | --- |
| A move | `sounds` in a move's definition ([section 4](#moves-sa3moves)): any event above, plus `enter`, `exit`, `loop` and names of its own (1 to 31 characters, as many as it needs) that it fires with `player:sound(name)`. A move's `sound_events` adds player sound events; every character that binds it names a cue (or `false`) for each. |
| A pair | `sounds`, `as_leader.sounds` and `as_partner.sounds` of an entry in the character's `interactions` ([section 12](#interactions)): its entry for its partner, then its `anyone` entry. |
| A character | `sounds` in its file. It names every event: a cue, or `false`. |
| An animation step | `sound` in a frame or step of an animation ([section 12](#animations)): a cue's id. This is the step's own cue, which `anim_step` entries can change per character. |

An entry is a cue's id (`vanilla` or a mod's sample or stream cue), or `false` for explicit
silence. `anim_step` is a table keyed by the cue the step plays:
`anim_step = { ["se.jump"] = "mymod.boing", ["se.spin_attack"] = false }` (as many entries as it needs).
A key that is not an event is an error that lists the events (except in a move's `sounds`, where
it is one of the move's own names).

For each sound the engine looks, in this order, at:

1. the player's active Lua move's `sounds`;
2. the character's `interactions` entry for its partner: the role's `sounds` (`as_leader` when it
   leads, `as_partner` when it follows), then the entry's own `sounds`. The controlled player
   leads and its partner follows;
3. the character's `interactions.anyone`, the same way;
4. the character's own `sounds`;
5. the game's own cue.

`false` at any level is silence and ends the search; an entry that is not there falls through to
the next level. Partners' ids are found once every folder has loaded, so an entry may name a
character a later mod adds. The cue found is then started like any other, so `same_as` and the
`audio_play` hook still apply. The search happens once per start, in the engine (no Lua runs for
it). A move's `enter` cue starts when the move is entered, `exit` when it is left, `loop` is
kept going while it is active and stopped when it is left.

| | |
| --- | --- |
| `player:sound(event [, cue])` | Start the player's sound for `event`: a player sound event, resolved through levels 1–4 (the game's own cue is not used: with no entry nothing plays), or one of the active Lua move's own names (`"enter"`, `"loop"`, `"exit"` or a name in its `sounds`). Any other name needs `cue`, played when no one answers it. `anim_step` cannot be played by name (error). Returns whether a cue was started. |
| `player:stop_sound(event [, cue])` | Stop what that event resolves to now. Returns whether there was a cue to stop. |
| `sa3.characters.get(id).sounds` | The character's own entries as they are written: event name → cue id, `false` for silence (`anim_step` is `{ [cue id] = cue id or false }`). |

```lua
-- in characters/shade.lua (a copy of sonic.lua)
sounds = {
    ...
    ["voice.hurt"] = "mymod.ouch",
    ["voice.death"] = "mymod.ouch",
    ["voice.trick"] = false,
    jump = "se.spring",
    land = "mymod.clank",
    anim_step = { ["se.jump"] = "mymod.boing" }, -- an animation step that plays se.jump plays this
    ...
},
interactions = {
    anyone = {},
    tails = { as_leader = { sounds = { tag_air = "mymod.whirr" } } }, -- leading Tails
    knuckles = { as_partner = { sounds = { skid = false } } },       -- following Knuckles: a silent skid
},
```

### Limits and memory

| Limit | Value | What happens |
| --- | --- | --- |
| Sound memory per mod | 64 MiB (67,108,864 bytes) | Decoded sample cues are stored compactly in RAM as signed 16-bit PCM (`s16`, with identical-channel stereo folded to mono; non-stream looping `.ogg` SFX stay compressed in RAM), while the 64 MiB budget still accounts logically at 4 bytes per sample per channel (~2.8 min stereo / ~5.6 min mono at 48 kHz) plus stream/compressed file sizes. Longer tracks should use `stream = true`, which lazy-loads and decodes in blocks while playing. Protects against out-of-memory mods; a cue that would go over is added silent with `"too large: … bytes, … of the mod's 67108864 are left"`. Freed by Reset Game. `sa3.audio.memory()` reads it. |
| Free sounds at once | 65,535 (all mods) | As many as are started play, each costing a little mixing time (measured: about 2.2 µs a frame per sound on an M4). Only at 65,535 does a new sound take the place of the playing one with the lowest priority (the oldest of those) unless that one's priority is higher than its own; then the new sound does not play. |
| Instances per cue | `max_instances`, 1 .. 65,535 | One more ends the oldest (5 ms fade). |
| Music stack | 8 | `music.push` returns `false`. |
| Song seek | 3600 s | `music.position` raises above it. |
| Cues | 65535 in all | Adding one more raises "no cue number is left". |
| Lua memory | 512 MB for all mods ([section 2](#2-the-sandbox)) | Separate from the sound memory above. |

`sa3.audio.memory([mod_id])` returns `{ used = bytes, limit = 67108864 }` for this mod, or for the
mod `mod_id` (`nil` when that mod is not loaded): what its sound cues take now, as counted above.

### Mods in a `.zip`

A mod's sound files are read directly from inside its `.zip`. A stream's file is held in memory
and decoded from there; nothing is unpacked to disk for it. Folder and `.zip` behave the same.

### The Sound Test

Options > Sound Test lists the game's 123 entries and then every cue a mod added that can play
(sample or stream), by id, in the order they were added, up to 999 entries in all. An id
longer than the 24 places scrolls. Silent and disabled cues are not listed, nor the new sounds
`replace` / `overwrite` give a cue (its own entry plays them).

## 14. Constants

In `sa3.constants`:

- Buttons: `BUTTON_A`, `BUTTON_B`, `BUTTON_L`, `BUTTON_R`, `BUTTON_START`, `BUTTON_SELECT`,
  `BUTTON_UP`, `BUTTON_DOWN`, `BUTTON_LEFT`, `BUTTON_RIGHT`
- Characters: `CHARACTER_SONIC`, `CHARACTER_CREAM`, `CHARACTER_TAILS`, `CHARACTER_KNUCKLES`,
  `CHARACTER_AMY`, `NUM_CHARACTERS`
- Items: `ITEM_ONE_UP`, `ITEM_RINGS_5`, `ITEM_RINGS_10`, `ITEM_RINGS_RANDOM`, `ITEM_SPEED_UP`,
  `ITEM_INVINCIBILITY`, `ITEM_SHIELD`, `ITEM_MAGNET_SHIELD` (values 8..15 are the multiplayer items)
- Player flags: `MOVESTATE_FACING_LEFT`, `MOVESTATE_IN_AIR`, `MOVESTATE_JUMPING`,
  `MOVESTATE_DEAD`, `MOVESTATE_GRAVITY_SWITCHED`, `MOVESTATE_GRINDING`,
  `MOVESTATE_IGNORE_INPUT`, `MOVESTATE_TAG_ACTION_CHARGING`, `MOVESTATE_TAG_ACTION_CHARGED`
- Zones and acts: `ZONE_1` .. `ZONE_7`, `ZONE_FINAL`, `ZONE_EXTRA`, `ACT_HUB`, `ACT_1`, `ACT_2`,
  `ACT_3`, `ACT_BOSS`, `ACT_BONUS_CAPSULE`, `ACT_BONUS_ENEMIES`, `NUM_COURSE_ZONES`
- Other: `CHAO_ALL`, `EMERALDS_ALL`, `MAX_PLAYERS`

## 15. Limits

The engine sizes its lists by the content that loads and by what scripts do while the game runs.
No number is set aside in advance, and the Lua side is not bound by the Game Boy Advance's limits.
Check `LIMITS` loads 300 characters with a team-up between every two, 200 moves, 5,000 colour
lists, 2,000 looks, 10,000 animations, 71 hooks on one event, 11 dependencies in `mod.json`, 150
distinct event names, and 260 conflicts, and runs 1,000 sprites, 1,000 timers and 300 sounds at once.
What remains, and why:

**The ceilings (the 16-bit range).**

| What | Ceiling | Why |
| --- | --- | --- |
| Every kind of content, in all folders together: characters, team-up entries, slots, effect slots, collision shape names, moves, player sound events, colour lists, looks, cues, content folders, event names, hooks on one event, conflicts listed in the Mods menu | 65,535 | Content is kept by 16-bit numbers. |
| Every list inside one piece of content: a character's shapes and `land_reset` slots, a move's slots, sound events, effects, shapes and own sound names, a sound table's `anim_step` entries, a look's effects, a mod's dependencies, a font's glyphs (UTF-8 codes 0 .. 65,535; codes above 65,535 are omitted and the table is sized by its glyphs) | 65,535 | The same. |
| What lives during play: Lua sprites, timers and tasks, mod sounds playing at once, game sounds held by handle, sound events delivered in one frame | 65,535 at once | The same. Thousands of these at once is a script's bug (a looping sound started every frame), not a limit to plan for. |
| Animations, the game's 1,524 included | 32,767 | Animation numbers are signed 16-bit throughout the game's code, with -1 for none. |
| A variant in `{ id, variant }` | 0 .. 65,535 | A variant the animation lacks plays its first variant; one animation has 1 .. 256 variants ([Animations](#animations)). |

One entry past a ceiling is refused with a message that names the file, the content and the
ceiling; the folder's other content still loads. Content registries and `sa3.on` hooks are fixed from
the moment the game starts ([mods apply only at start](#mods-apply-only-at-start)); colour lists,
looks and animations remain open for runtime creation (`sa3.colors.set`, `sprite.look`,
`sprite.underwater`, screen canvases) up to their ceilings, with each entry individually allocated so
existing pointers never move when the list grows. Lists of what lives during play grow and shrink
while it runs; a handle to a destroyed sprite, a finished sound or a cancelled timer is refused from
then on and never stands for what took its place.

**Guards.** They stop a broken mod or file from hanging the game or taking all memory; they do not
limit content.

| Guard | Value |
| --- | --- |
| One call into a mod (a hook, a move's function, a timer) | 2,000,000 Lua instructions ([section 2](#2-the-sandbox)) |
| Lua memory, all mods together | 512 MB |
| Reading a data file | 50,000,000 Lua instructions, tables 64 levels deep |
| Content definitions and `overwrite` tables | 32 levels deep |
| Storage tables | 16 levels deep |
| A song given as a Lua table | 8 levels deep ([sequence cues](#adding-sounds)) |
| Event names (`sa3.on`) | 47 characters |
| Timer and `wait` frames (`sa3.after`, `sa3.every`, `sa3.wait`) | 1 .. 216,000 frames (1 hour at 60 fps) |
| A picture for `sa3.ui.load_image` / `load_font` | 2048 x 2048 |
| Seeking in a song | 3600 s |
| Sound memory per mod | 64 MiB ([Limits and memory](#limits-and-memory)) |
| The music stack (`music.push`) | 8 deep |
| Ids, paths and folder scans | Content ids and field paths: 255 characters; safe mod-relative paths: 480 characters; folder scans (`colors/`, `looks/`, `sprites/`, `cues/`, `moves/`, `characters/`): 16 directories deep; mod ids in `mod.json`: 64 characters (127 in storage/enabled lists); a character's id 63, its menu name 23 (what fits on screen) |

**Budgets of the engine.** Two numbers are kept because changing them would change the game itself:

- **16 numbered boxes per pose** (`hitboxes` `0` .. `15`, with box 0 the hurtbox and box 1 the attack
  box; the named collision box is separate). Every `Sa3ObjectSprite` allocates all 16 hitbox slots
  (`0..15`), editable via `spr:set_hitbox(slot, l, t, r, b)` / `spr:clear_hitbox([slot])` and
  readable via `spr:box(slot)`.
- **The game's sound driver: 4 sequencer players and 12 sample channels.** The game's own songs and
  effects, and sequence cues, play on it; when more notes want to sound than that, the driver cuts
  some, as the original does. Mod sounds from files (sample and stream cues) do not go through it.

## 16. Game Content Registries, Objects, Bosses, Screens, Cutscenes, Localization & SDK

Under **"Vanilla Is The First Mod"**, 100% of vanilla screens, stage interactables (145 SP + 25 MP +
`itembox`), enemies (34), bosses (Bosses 1–7, Final, Extra, Gemerl, Eggman Escape), cutscenes,
endings, credits, special stages, bonus games, worlds, hubs, campaigns, and saves run directly on
the Lua 5.4 runtime with **zero C gameplay fallbacks**. Every registry below supports all 7 Rule 13
content verbs (`add`, `overwrite`, `replace`, `disable`, `get`, `list`, `info`) while content loads,
and auto-loads definition files from its corresponding folder under `vanilla/` (`data/lua/`) and
each enabled mod.

### Screens (`sa3.screens`, `screens/*.lua`) & Options Helpers (`sa3.ui`)

All 25 vanilla game screens — title, main menu, options (Player Data, Difficulty, Time Limit,
Language, Delete Save Data, plus embedded PC Button Config / Display / Mods overlays), Sound Test,
Language Select, Name Entry, Time Record, VS Record, Character Select, Stage Intro / Title Cards,
HUD, Results, Pause, Game Over, Chao Map, Course Select, Credits, Pre-Credits, Ending Sequences,
and Emerald Hints — are pure Lua scripts in `screens/*.lua` registered under `sa3.screens`.

A screen table defines optional `layout`, `sounds`, `tunables`, and lifecycle callbacks
`init(ctx, params)`, `update(ctx)`, `draw(ctx, hud)`, `destroy(ctx)`. Open, close, and query screens
at runtime with `sa3.screens.open(id [, params [, priority]])`, `sa3.screens.close(id)`, and
`sa3.screens.is_open(id)`.

- **Screen context (`ctx` / `Sa3ScreenContext`):** Exposes `ctx.id`, `ctx.valid`, `ctx.state`,
  `ctx.config`, `ctx.params`, plus hardware & transition primitives:
  - *Transitions & team:* `ctx:close([transition [, arg1 [, arg2 [, arg3]]]])` (`"none"`, `"title"`,
    `"main_menu"`, `"hub_warp"`, `"story_cancel"`, `"factory_cancel"`, `"coop_cancel"`,
    `"time_attack_cancel"`, `"options"`, `"game_intro"`, `"time_attack_stage"`,
    `"character_select"`, `"mp_multipak"`, `"mp_singlepak"`),
    `ctx:confirm_team(leader_id, partner_id [, transition])` (`"none"`, `"mp"`, `"factory"`,
    `"coop_map"`, `"opening"`, `"time_records"`, `"main_menu"`, `"map"`),
    `ctx:team_chars() -> leader_id, partner_id, leader_slot, partner_slot`.
  - *GBA PPU, BG, HBlank & sprites:* `ctx:viewport() -> w, h, cx, cy`,
    `ctx:set_win(win_idx, x0, x1, y0, y1 [, winin, winout])`, `ctx:stop_all_audio()`,
    `ctx:set_dispcnt(val)` / `ctx:get_dispcnt()`, `ctx:set_bgcnt(bg, val)`,
    `ctx:bg_scroll(bg, x, y)`, `ctx:bg_set_affine(bg, pa, pb, pc, pd, x, y)`,
    `ctx:bg_set_affine_gba(bg, angle, sx, sy, cx, cy, scx, scy)`,
    `ctx:bg_load_tilemap(bg, tilemap_id [, tiles_off, map_off, flags, tiles_x, tiles_y])`,
    `ctx:bg_clear_tilemap(bg [, fill_tile, rows])`, `ctx:set_palette_row(is_obj, row, color_name)`,
    `ctx:set_bg_color(idx, color555)`, `ctx:set_blend(bldcnt [, bldalpha, bldy])`,
    `ctx:set_hblank_copy(target, values)` (per-scanline HBlank DMA to `"bldalpha"`, `"win0h"` —
    automatically packing 16-bit `(left<<8)|right` entries into `winreg_t` `WIN_RANGE` — `"bg2hofs"`,
    `"bg1hofs"`, or `"bg0hofs"`), `ctx:clear_hblank_copy()`,
    `ctx:draw_bg_sprite(anim [, variant], x, y [, bg [, vram_off [, frame_flags]]])` (pooled
    BG-layer sprite rendering via `BgAnim_StepSprite`), and
    `ctx:draw_gba_sprite(anim, variant, x, y [, opts])` (`opts`: `key`, `oam_flags`, `frame_flags`,
    `flip_h`, `flip_v`, `priority`, `colors`, `look`, `anim_speed`, `static_frame`).
  - *Typed text:* `ctx:notif_begin(slot, text_id, x, y)`, `ctx:notif_step([slot]) -> done`,
    `ctx:notif_draw([slot [, scroll_x, scroll_y]])`, `ctx:notif_clear([slot])` — the game's sprite-font
    typewriter (slots `0`/`1`) for a notification string, as the True Ending's speech banner uses it.
- **Engine settings & Options/Record helpers on `sa3.ui`:**
  - `sa3.ui.open_engine_settings() -> bool` — opens the native PC engine settings overlay (or pause
    config overlay when paused).
  - `sa3.ui.options_init_assets()`, `sa3.ui.options_fill_sound_test_pal()`,
    `sa3.ui.options_overlay(action [, arg])` (`"set_slide_offset"`, `"button_enter"`,
    `"button_exit"`, `"button_is_open"`, `"button_consume_exit"`, `"display_enter"`,
    `"display_exit"`, `"display_consume_exit"`, `"mods_enter"`, `"mods_exit"`,
    `"mods_consume_exit"`), `sa3.ui.sound_test(action [, index])` (`"count"`, `"meter"`,
    `"name" -> text, is_mod`, `"play"`, `"stop"`, `"is_playing"`),
    `sa3.ui.options_save_action(action [, arg])` (`"delete_active"`, `"commit_name"`, `"sync_save"`,
    `"has_custom_languages"`, `"sync_lang_from_slot"`, `"advance_rng"`),
    `sa3.ui.time_record_icon(char_idx [, lang]) -> anim, variant, width, char_count`,
    `sa3.ui.gba_bg_scroll_get(bg) -> x, y`.
  - HUD/Results helpers: `sa3.ui.begin_hud_pass()`, `end_hud_pass()`, `hud_sprite(anim [, variant, opts])`,
    `draw_sprite_hud(...)`, `fade_new([opts])`, `host_fade_update()`, `set_dispcnt_bits(...)`,
    `set_win(...)`, `set_bld(...)`, `set_bg_palette0(c555)`, `play_sfx_id(song_id)`; plus
    `sa3.stage.hud_state()`, `sa3.stage.results_state([p1, p2])`, `sa3.stage.results_finish([action, val])`.

### Stages, Objects (`sa3.objects` / `Sa3ObjectSprite`), Collision (`sa3.collision`), Enemies & Stage FX

All 145 SP interactables, 25 MP interactables, `itembox`, and 34 enemies dispatch unconditionally
to Lua (`objects/*.lua` and `enemies/*.lua`), with zero C entity fallbacks. Modders can copy any
vanilla script from `vanilla/objects/` or `vanilla/enemies/` into their mod, tune its `tunables` /
`sounds` via `.overwrite()`, or register entirely new object and enemy types via `.add()`.

#### Stage Objects (`sa3.objects` & `Sa3ObjectInstance`)

An object definition (`objects/<id>.lua` or `sa3.objects.add(id, def)`) accepts optional metadata
`persist` (save plain fields on `self` across offscreen cull/respawn), `auto_cull` (defaults to
`true` for map entities, `false` for manual spawns), `cull_margin` (default `128`; clamped `>= 128`
for map entities), `priority` (GBA task priority, default `0x2100`), `sounds`, `tunables`, and
lifecycle hooks `on_spawn(self, props)`, `on_update(self)`, `on_late_update(self)`,
`on_draw(self, hud)`, and `on_despawn(self)`.

- **Instance fields (`self` / `Sa3ObjectInstance`):** `id`, `handle`, `x`, `y`, `spawn_x`,
  `spawn_y`, `vx`, `vy`, `width`, `height`, `persist`, `auto_cull`, `cull_margin`, `region_x`,
  `region_y`, `config` (overwritable def table), `props` (for map entities: `sdata[1..5]`,
  `udata[1..5]`, `s0..s4`, `u0..u4`, `data0..data4`, `uData0..uData4`, `index`, `entity_id`,
  `region_x`, `region_y`, `me_x`, `from_map_entity`, `mp`, `is_itembox`), `restored`, plus arbitrary
  Lua state fields.
- **Instance methods:** `self:add_sprite(opts_or_anim [, ox, oy]) -> Sa3ObjectSprite`,
  `self:remove_sprite(spr) -> bool`, `self:sprites() -> Sa3ObjectSprite[]`, `self:sync_sprites()`,
  `self:get_map_entity_state() -> s8?`, `self:set_map_entity_state(val_s8)` (reads/writes raw `EntityPlacement.x`, e.g. `-3` for permanent
  destruction/collection), `self:despawn([respawn_or_opts])`, `self:is_alive() -> bool`,
  `self:bounds() -> l, t, r, b`, `self:distance_to(target_or_x [, y]) -> number`.

#### In-Task Object Sprites (`Sa3ObjectSprite`)

`self:add_sprite(...)` allocates a heap-backed GBA `Sprite` (`Sa3ObjectSprite`) with a stable
`&spr->s` address (safe for `Player::sprColliding`) and 16 hitbox slots (`0..15`). Attached
`auto_update = true` sprites automatically advance animation and submit to OAM inside the object's
`Task` during `Tasks_RunAll()`, and automatically detach standing players on `destroy()` or despawn.

- **Options & fields:** `anim`, `x`, `y`, `offset_x`, `offset_y`, `world_space`, `variant`,
  `speed`, `flip_h`, `flip_v`, `mosaic`, `rotation` (degrees), `rotation_q` (raw 10-bit `0..1023`),
  `scale` (write-only), `scale_x`, `scale_y`, `priority` (`0..3`), `order` / `oam_order` (`0..31`),
  `pal_id` (`0..15`), `colors`, `look`, `underwater`, `visible`, `auto_update`, `frame_flags`, read-only `valid`,
  `anim_over`, `frame`, plus `update_on_spawn = true` in `add_sprite(opts)` to populate hitboxes
  immediately on spawn.
- **Methods:**
  - *Animation & OAM:* `spr:update() -> anim_over`, `spr:display([wx, wy])`, `spr:reset()`,
    `spr:destroy() -> bool`.
  - *Hitboxes:* `spr:box("hurtbox"|"attack"|0..15) -> l, t, r, b`,
    `spr:set_hitbox(slot, left, top, right, bottom)`, `spr:clear_hitbox([slot])`.
  - *Exact 1:1 GBA collision & riding:* `spr:collide_player(p [, hb, phb, wx, wy]) -> bool`
    (`Player_HitboxOverlapsSprite`), `spr:collide_solid(p [, param4, wx, wy]) -> mask` (`Player_CollideSolidSprite`),
    `spr:collide_rect(p [, hb, phb, param6, wx, wy]) -> mask` (`Player_GetSpriteHitboxContact`),
    `spr:collide_hurt(p [, hb, wx, wy]) -> bool` (`Player_HurtOnSpriteHitbox`),
    `spr:is_player_standing(p) -> bool`, `spr:attach_player(p [, clear_in_air])`,
    `spr:detach_player(p)`, `spr:collide_cheese([require_lent [, wx, wy]]) -> bool` (`Badnik_IsHitByCheese`).

#### `sa3.objects.*` Runtime & GBA Helpers

| Group | Functions |
| --- | --- |
| Registry & queries | Rule 13 verbs (`add`, `overwrite`, `replace`, `disable`, `get`, `list`, `info`), `spawn(id, x, y [, props])`, `find(id_or_predicate)`, `query_rect(x, y, w, h [, filter_id])`, `count([id])`, `all([id])` |
| Math & bits | `cos(angle10)` (`COS_AS_Q8`), `sin(angle10)` (`SIN_AS_Q8`), `first_set_bit(val [, max_bits=8])` |
| Audio | `player_play_song(p, song_or_cue) -> bool`, `player_stop_song(p, song_or_cue)`, `play_se(song_or_cue)`, `stop_se(song_or_cue)`, `play_se_loop(song_or_cue)`, `stop_all_se()`, `pause_drowning_bgm()`, `resume_drowning_bgm()` |
| Player actions & state | `player_reset_move_fx(p)`, `player_is_state(p, state_name) -> bool`, `itembox_icon(char_id) -> anim, variant`, `player_enter_action(p, action [, arg1, arg2])` (`"ramp_launch"`, `"spring_box_launch"`, `"curved_dip_enter"`, `"barrel_spin_enter"`, `"ice_slide_exit"`, `"waterfall_jump"`, `"ferris_grab"`, `"breakable_wall_bounce"`, `"rocket_grab"`, `"reset_anim_state"`, `"grind_rail_launch"`, `"restore_air_bubble"`), `teardown_stage_for_warp()`, `show_zone_name(zone, act [, unk, set_hub])`, `save_if_dirty() -> bool`, `notif_new(prompt_spr, text_id)`, `bonus_capsule_halves_new()`, `ui_overlay_offset() -> ox, oy` |
| Stage fields, targeting & events | `get_stage_field(name [, idx])`, `set_stage_field(name, val [, idx])` (`"stage_state"`, `"vs_outcomes"`, `"next_warp_id"`, `"last_checkpoint_id"`, `"hud_hidden"`, `"special_key_variant"`, `"bonus_capsule_score"`, `"item_box_claimed"`, `"mp_itembox_group"`, `"mp_itembox_timer"`, `"mp_itembox_kind"`, `"mp_chao_group"`, `"pause_owner_mask"`, `"intro_obj_flags"`, `"arena_recheck_pending"`, `"bonus_games_played"`, `"spring_timer_bits"`, `"platform_timer_bits"`, `"spring_timer"`, `"platform_timer"`, `"wheel_raise_levels"`, `"wheel_platform_levels"`, `"wheel_drain_speeds"`, `"act_sp_key_taken"`, `"next_map_index"`, `"warp_id"`, `"mp_opponent_index"`, `"language"`, `"timer"`), `cheese_register_target(wx, wy)`, `register_homing_target(wx, wy)`, `fire_item_box_event(p, kind) -> bool`, `fire_checkpoint_event(p, wx, wy)`, `mp_notify_*` / `mp_coop_*` / `mp_itembox_type_next()` / `spawn_mp_chao(p, wx, wy)` |

#### Collision, Stage FX, Tiles, Enemies, RNG, MP & Players

| Namespace | Purpose & Key Functions |
| --- | --- |
| `sa3.collision` | **High-level:** `floor_dist(x, y [, layer, max_dist])`, `ceil_dist(...)`, `wall_dist(x, y, dir [, layer])`, `raycast(x0, y0, x1, y1 [, layer, step])`, `overlap_rect(ax, ay, aw, ah, bx, by, bw, bh)`, `overlap_circle(ax, ay, ar, bx, by, br_or_rw [, rh])`, `overlap_line(x1, y1, x2, y2, x3, y3, x4, y4)`, `players_in_rect(x, y, w, h)`, `entities_in_rect(x, y, w, h [, filter_id])`, `resolve_solid(player, box_or_height_fn [, opts])`. **Exact GBA primitives:** `is_world_pt_active(x, y)`, `is_pt_or_screen_active(wx, wy, sx, sy)`, `is_screen_pt_active_128(sx, sy)`, `is_screen_pt_active_32(sx, sy)`, `is_player_active(p)`, `is_player_interactive(p)`, `is_player_valid_role(p)`, `terrain_col(y, x [, layer])`, `terrain_row(x, y [, layer])`, `terrain_scan_v(y, x [, layer, step])`, `terrain_scan_h(x, y [, layer, step])`, `is_in_water(x, y) -> bool, surface_y`, `player_crush_{up,down,left,right}(p)`, `player_terrain_snap(p)`, `player_sensor(dir, p) -> dist, angle, flags`. |
| `sa3.stages`, `sa3.stage_fx`, `sa3.tiles` | Stage registry (`sa3.stages`: `map` `.tmj`, `tileset`, `music`, `boss_music`, `is_hub`, `team_size`, `on_*` hooks), runtime stage effects (`sa3.stage_fx`: BG scroll/regs/anim tiles, parallax mask, HBlank scroll arrays, BG palette updates, player colors/looks, dynamic water ranges/level, stage gravity), and copy-on-write tilemap editor (`sa3.tiles`: `map_size`, `chunk_count`, `get_chunk`/`set_chunk`, `get_tile`/`set_tile`, `get_chunk_tiles`, `create_chunk`, `get_tile_collision`). Stage cue routing lives at `sa3.audio.stage` (`set_cues`, `get_cues`, `set_active`, `active`, `music`, `boss_music`, `jingle`, `play_boss_music`, `play_jingle`). |
| `sa3.rng` | Deterministic simulation RNG (`LCG_NEXT_U32`): `next()`, `range(min, max)`, `float()`, `state()`, `seed(val)`. |
| `sa3.mp`, `sa3.players` | Multiplayer queries (`sa3.mp`: `is_multiplayer()`, `mode() -> "single"\|"coop"\|"vs"\|"single_pak"`, `player_count()`, `local_player_index()`, `is_host()`) and stage player iteration (`sa3.players`: `all()`, `list([include_dead])`, `count()`, `get(idx)`, `nearest(x, y [, include_dead]) -> p, dist, dx, dy`). |
| `sa3.enemies`, `sa3.projectiles` | Pure-Lua badnik registry (`enemies/*.lua`: `anim`, `variant`, `hp`, `score`, `armored`, `on_spawn`, `on_update`, `on_hit`, `on_defeat`, `on_despawn` + `sa3.enemies.spawn(id, x, y [, props])`; instances expose terrain probes/snaps, `despawn_offset_x`/`despawn_offset_y`, `check_cam_range([wx, wy])`, `set_map_flags(flags)`, `clear_hitbox(slot)`, sub-sprites `sub_init`/`sub_set_anim`/`sub_draw` with `bounce_only = true`, ring inhale, hitboxes, flash palettes, `check_players`, `damage`, `defeat`, `destroy`) and standalone projectiles (`sa3.projectiles.spawn(def)` with `check_cam_range()`). |
| `sa3.bosses` | Boss registry & runtime engine (`bosses/*.lua`). See [Bosses (`sa3.bosses`)](#bosses-sa3bosses). |
| `sa3.special_stage`, `sa3.bonus_games`, `sa3.mp_modes` | Arbitrary-Lua special stages (`special_stages/*.lua`), bonus games (`bonus_games/*.lua`), and multiplayer mode rules (`mp_modes/*.lua`). See [Special Stages, Bonus Games & MP Modes](#special-stages-bonus-games--mp-modes). |

### Bosses (`sa3.bosses`)

All vanilla boss encounters (`bosses/boss_1..7.lua`, `boss_final.lua`, `boss_extra.lua`, `gemerl.lua`,
`eggman_escape.lua`) and mod boss additions run on the multi-part Lua boss runtime (`sa3.bosses`).
A boss definition table supports `hp` (`nil` for custom win conditions or integer >= 1), `style`
(`"arena"`, `"autorun"`, or custom), `invuln_frames`, `pinch_hp`, `music`, `pinch_music`,
`clear_music`, `sounds`, `tunables`, and lifecycle hooks `on_intro(self)`, `on_update(self)`,
`on_hit(self, player, part_name)`, `on_phase_change(self, phase)`, `on_defeat(self)`,
`on_fall_behind(self, player)`, `on_despawn(self)`, and `on_mp_sync(self, event, data)`.

- **Registry & global helpers (`sa3.bosses`):** Rule 13 verbs (`add`, `overwrite`, `replace`,
  `disable`, `get`, `list`, `info`), `spawn(id, x_or_opts [, y])`, `active()`, `count()`,
  `set_loop_region(loop_x0, loop_x1)`, `clear_loop_region()`, `get_loop_region()`, and
  `get_autorun_state()`.
- **Boss instance fields (`self`):** `id`, `x`, `y`, `screen_x`, `screen_y`, `hp`, `max_hp`,
  `invuln_frames`, `phase`, `defeated`, `scroll_speed`, `wrap_count`, `trigger_phase`.
- **Arena, camera & autorun methods:** `lock_arena(min_x, max_x [, min_y, max_y])`,
  `unlock_arena([add_max_x [, new_max_y [, new_min_y]]])`, `set_vertical_loop(min_y, delta)` /
  `set_vertical_loop(false)`, `set_vertical_cam_span(threshold_y, span_below [, span_above [, max_y_offset]])` /
  `set_vertical_cam_span(false)`, `set_scroll(speed [, accel [, max_speed]])`, `set_screen_pos(sx, sy)`,
  `set_world_pos(wx, wy)`, `set_autorun(opts_or_false)`, `notify_fall_behind([player])`,
  `screen_shake([amp, decay, sine_step, duration, flags])`, `clear_camera_freeze()`.
- **Multi-part sprites & hitboxes (`Sa3BossPart`):** `add_part(name, opts) -> part`,
  `get_part(name) -> part?`, `remove_part(name)`, `hide_all_parts()`. `add_part` options accept
  `anim`, `variant`, `ox`, `oy`, `x`, `y`, `visible`, `flip_h`, `flip_v`, `priority`, `oam_order`,
  `rotation`, `scale_x`, `scale_y`, `speed` (`0.0..15.0`), `colors` (colour list ID, colour table,
  or `false` to reset), `look` (look ID, look table e.g. `{ flash = "#ffffff" }`, or `false` to
  clear), `hurtbox`, `attack`, and `solid`. Each `Sa3BossPart` exposes readable properties (`name`,
  `x`, `y`, `ox`, `oy`, `visible`, `flip_h`, `flip_v`, `rotation`, `scale_x`, `scale_y`, `priority`,
  `oam_order`, `speed`, `variant`) and methods:
  - `set_anim(anim [, variant])`, `set_offset(ox, oy)`, `set_pos(x, y)`, `set_flip(h [, v])`,
    `set_visible(v)`, `set_rotation(deg)`, `set_scale(sx [, sy])`, `set_priority(0..3)`,
    `set_oam_order(0..31)`, `set_speed(0..15)`, `set_colors(id_or_table_or_false)`,
    `set_look(id_or_table_or_false)`.
  - `set_box(kind, box_or_coords)` (where `kind` is `"hurtbox"`, `"attack"`, or `"solid"`; pass
    `{ x1, y1, x2, y2, one_way = true }` on `"solid"` boxes for one-way jump-through platforms),
    `get_box(kind)`, `world_bounds([kind])`, and `destroy()`.
- **Combat, projectiles, rings, audio & endings:** `check_player_hits()`, `check_attack_overlap(x1, y1, x2, y2 [, allow_cheese])`,
  `hurt_player(player)`, `clear_player_attack_hitbox(player)`, `damage([amount [, player [, part_name]]])`, `defeat()`, `set_phase(p)`,
  `spawn_projectile({ x?, y?, vx?, vy?, gravity?, radius?, life?, damage?, anim?, variant?, flip_h?, flip_v?, speed?, screen_relative? })`
  (set `damage = false` for decorative particles/confetti/debris; `variant`, `flip_h`, `flip_v`,
  and `speed` configure the projectile sprite directly), `clear_projectiles()`, `spawn_rings(opts)`,
  `set_music(cue)`, `play_sound(cue)`, `stop_sound(cue [, fade_sec])`, `trigger_final_ending()`,
  `trigger_extra_ending()`, `init_bg0_hyper_eggrobo()`, `set_bg0_scroll(wx, wy [, visible])`,
  `kill_nonaggression_players()`, `check_extra_eggman_hit([part_name])`, `destroy()`.

### Special Stages, Bonus Games & MP Modes

Special stages (`special_stages/*.lua`), bonus games (`bonus_games/*.lua`), and multiplayer modes
(`mp_modes/*.lua`) auto-load as definition files and run directly on the Lua runtime — no C special-stage
game logic is baked into the engine. Every registry supports the 7 Rule 13 verbs (`add`, `overwrite`,
`replace`, `disable`, `get`, `list`, `info`) plus runtime controls `start(id [, params])` / `launch(...)`,
`stop()`, `is_active()`, and `active_id()`.

#### `sa3.special_stage` (Arbitrary-Lua Special Stage Runtime)

When a player enters a Special Stage (from a hub Special Spring or Special Stage Select), the engine
resolves the current world's `special_stage` ID (defaulting to `"vanilla_special"`), creates a GBA
task host (so Pause and `TASKS_DESTROY_EVERY()` work cleanly), and invokes the definition's callbacks:

| Callback (alias) | Signature | Meaning |
| --- | --- | --- |
| `on_enter` (`init`) | `(st, ss, params)` | Initialize state `st` on launch (`params = { character_index, character_id, character, zone, emerald_index, world_id, collected_emeralds, select_mode, demo_mode }`). |
| `on_update` (`update`) | `(st, ss)` | Per-frame simulation tick (automatically frozen while Pause is open). |
| `on_draw` (`draw`) | `(st, ss, hud)` | Optional 2D HUD overlay draw pass using the full `hud` canvas (`hud.width` x `hud.height`). |
| `on_exit` (`destroy`) | `(st, ss)` | Teardown cleanup when finished or interrupted. |
| `on_test_trigger` | `(st, ss, cmd) -> bool` | Optional headless test trigger hook (e.g. `cmd == "lap1_fail"`). |

The `ss` context (`Sa3SpecialStageContext`) exposes read-only properties (`ss.valid`, `ss.id`,
`ss.state`, `ss.params`, `ss.config`) and general-purpose hardware/engine primitives:

| Group | Methods on `ss` |
| --- | --- |
| Viewport & status | `ss:viewport() -> w, h, cx, cy`, `ss:set_status({ mode2_active?, can_pause?, in_results?, stage_state? })`, `ss:get_status()`, `ss:set_stage_state(v)` |
| Display, BG & Mode-7 | `ss:set_mode(disp_cnt)`, `ss:get_mode()`, `ss:set_bgcnt(layer, bg_cnt)`, `ss:set_bg_scroll(layer, sx, sy)`, `ss:clear_bg_screen(screen_base, size_bytes)`, `ss:set_bg_sprite_bounds(layer, fill, x0, y0, x1, y1)`, `ss:set_bg(layer, tilemap_id, char_base, screen_base, tiles_x, tiles_y, flags [, bg_cnt [, sx [, sy [, pal_offset]]]])`, `ss:pad_affine_tilemap_edges(screen_base)`, `ss:set_bg_affine(bg_slot, rot10, sx_q8, sy_q8, tex_cx, tex_cy, scr_x, scr_y)`, `ss:set_bg_affine_raw(bg_slot, pa, pb, pc, pd, rx, ry)`, `ss:update_floor_hblank(cam_x_q16, scroll_z_q16, angle10, cam_y_q8 [, fov_scale])`, `ss:set_hblank_row(y, pa, pb, pc, pd, rx, ry)`, `ss:enable_hblank_affine()`, `ss:clear_floor_hblank()`, `ss:project_3d(x_q16, y_q16, z_q12, cam_x_q16, cam_y_q16, angle10, half_w, half_h, depth_bias, horizon_shift_y) -> sx, sy, z_off, pa, pb, pc, pd, row` |
| Blend & fades | `ss:set_blend(bld_cnt, bld_alpha, bld_y)`, `ss:set_winout(val)`, `ss:start_fade(window, flags, brightness, speed, bld_cnt [, bld_alpha])`, `ss:update_fade() -> "running"\|"complete"` |
| Sprites (`Sa3SpSprite`) | `ss:sprite(anim_id_or_name [, variant [, opts]])` returning a sprite handle with `:set_anim(...)`, `:reset_anim()`, `:set_flags(f)`, `:get_flags()`, `:set_oam_order(ord)`, `:set_oam_flags(f)`, `:set_colors(name)`, `:set_look(name)`, `:update() -> anim_over`, `:draw(x, y [, oam_order])`, `:draw_transform(x, y, rot10, sx_q8, sy_q8 [, frame_flags [, oam_order]])`, `:draw_affine(slot, x, y, pa, pb, pc, pd [, oam_order [, frame_flags]])`; plus `ss:apply_palette_anim(anim_id_or_name)` |
| Data, input, audio & math | `ss:course_objects(zone)`, `ss:hud_data()`, `ss:character_info(char_idx_or_id)`, `ss:input()`, `ss:open_pause()`, `ss:is_paused()`, `ss:play_sound(cue)`, `ss:play_music(cue)`, `ss:stop_sound(cue)`, `ss:sin(angle10)`, `ss:cos(angle10)`, `ss:spline(tbl, t_u16)` |
| Clean deferred exit | `ss:finish({ action = "hub"\|"extra_unlock"\|"next_zone"\|"retry"\|"title"\|"stop", next_screen?, zone?, character?, collected_emeralds?, level?, warp_id?, save? })` |

Standalone math helpers on the registry table itself: `sa3.special_stage.project(x, y, z, cx, cy, cz, yaw [, fov])`,
`sa3.special_stage.floor_affine(yaw [, sx [, sy [, ref_x [, ref_y]]]])`, and `sa3.special_stage.spline_eval(tbl, t_u16)`.

```lua
-- Example: custom 2D Lua special stage bound to Zone 1 (special_stages/star_rush.lua)
return {
    name = "STAR RUSH",
    on_enter = function(st, ss, params)
        st.zone = params.zone or 0
        st.timer = 300
        ss:set_mode(0x1040)
        ss:clear_floor_hblank()
        ss:set_status({ mode2_active = false, can_pause = true, in_results = false })
    end,
    on_update = function(st, ss)
        st.timer = st.timer - 1
        if st.timer <= 0 then
            sa3.emeralds.collect(st.zone)
            sa3.save.save()
            ss:finish({ action = "hub", zone = st.zone })
        end
    end,
    on_draw = function(st, ss, hud)
        hud:fill_rect(0, 0, hud.width, hud.height, sa3.rgb(16, 24, 48))
        hud:draw_text(16, 16, "STAR RUSH: " .. tostring(st.timer), sa3.rgb(255, 224, 64))
    end,
}
-- In main.lua: sa3.worlds.overwrite("zone_1", { special_stage = "star_rush" })
```

#### `sa3.bonus_games`

Vanilla bonus games run in Lua via `objects/bonus_game_capsule.lua` and
`objects/bonus_game_enemies.lua` while honoring tunables registered in `bonus_games/capsule.lua`
and `bonus_games/enemies.lua` (`sa3.bonus_games.overwrite` on `tunables = { time_limit_frames,
target_score / target_scores / target_enemies, lives_tier_fast_frames, lives_tier_mid_frames,
lives_tier_fast, lives_tier_mid, lives_tier_base, return_warp_id }`). Mods can also replace a bonus
game with standalone `sa3.bonus_games` callbacks by setting `mode = "lua"` (or `use_vanilla_c = false`)
and providing `on_enter(st, params)`, `on_update(st)`, `on_draw(st, hud)`, `on_exit(st)`:

- `sa3.bonus_games.finish({ won?, lives?, warp_id?, skip_fade? })` — awards `lives` (if specified),
  warps back to the hub via `warp_id`, and cleanly stops the bonus game.
- `sa3.bonus_games.has_override(id)` / `sa3.bonus_games.consume_result()` — dispatch & result-polling helpers for vanilla bonus-game object wrappers when a mod sets `mode = "lua"`.

### Worlds & Hubs

| Namespace | Purpose & Key Fields |
| --- | --- |
| `sa3.worlds` (`worlds/*.lua`) | World definitions with `1..N` `acts` (each with `stage_id`, `name`, `emblem`, `music`, `clear_music`, `medal_times = { gold, silver [, bronze] }`, `seamless_next`, `team_size`, `is_hub`), `boss_stages`, `bonus_stages`, `hub_stage`, `hub_music`, `collectibles`, `time_attack`, `title_card` (banner or `{ draw = fn }`), and `boss_unlock(world, save) -> bool`. |
| `sa3.hubs` (`hubs/*.lua`) | Playable overworlds and world hubs with keyed `portals = { [id] = { target_world, target_stage, x, y, icon, sound, is_unlocked, on_enter } }`, `on_portal_enter(portal_id, player)`, and runtime helpers `open_character_select([opts])`, `for_stage(stage_id_or_level)`, `active()`, `portals(hub_id)`, `is_portal_unlocked(hub_id, portal_id)`, `enter_portal(hub_id, portal_id [, player_idx])`, and `cycle_portal(hub_id, portal_id [, delta])`. |

### Cutscenes (`sa3.cutscenes`, `cutscenes/*.lua`)

All vanilla cutscenes (`boot_intro`, `new_game_opening`, `unlock_knuckles`, `unlock_cream`,
`unlock_amy`, and save-reset) run 100% in Lua with zero C fallbacks. Launch and control cutscenes
with `sa3.cutscenes.play_fullscreen(id [, opts])`, `play_in_stage(id [, opts])`,
`is_playing([id])`, `stop([as_skip])`, `get_flag(key)`, and `set_flag(key, val)`.

A cutscene definition defines `run(cs, opts)` (executed as a yielding coroutine), optional
`skippable`, `on_skip(cs, opts)`, and `on_complete(skipped)`. The context `cs`
(`Sa3CutsceneContext`) exposes read-only fields (`valid`, `id`, `mode`, `frame`, `skipped`, `zoom`,
`config`) plus two layers of APIs:

- **High-level coroutine sequencer:** `wait([frames])`, `wait_until(pred)`, `skip_allowed(allow)`,
  `is_skip_allowed()`, `was_skipped()`, `lock_input(bool)`, `pause_stage(bool)`,
  `fade_in([frames, color])`, `fade_out([frames, color])`, `camera_move(x, y [, frames, wait])`,
  `camera_zoom(zoom [, frames, wait])`, `camera_shake(intensity [, frames, wait])`,
  `spawn_actor(char_or_sprite, x, y [, opts]) -> Sa3CutsceneActor` (`move_to`, `set_pos`, `get_pos`,
  `set_anim`, `set_flip`, `set_visible`, `destroy`), `set_bg(tilemap_or_png [, layer, sx, sy])`,
  `scroll_bg(layer, sx, sy)`, `draw_overlay(fn)`, `say(speaker, portrait, text [, opts])`,
  `choice(speaker, prompt, options [, opts]) -> idx, label`, `play_music(cue [, opts])`,
  `fade_music([frames])`, `play_sound(cue [, opts])`, `play_voice(cue [, opts])`,
  `unlock_character(char_id)`, `set_flag(key, val)`, `get_flag(key)`.
- **GBA PPU & hardware bridge (for 1:1 retro cutscenes):**
  - *Raw OAM sprites (`Sa3CutsceneGbaSprite`):* `cs:gba_sprite(anim [, variant, opts])` returning a
    handle with `set_anim`, `set_pos`, `set_oam_flags`, `set_frame_flags`, `or_frame_flags`,
    `clear_frame_flags`, `set_colors_row`, `reset_anim`, `update`, `transform`, `display`.
  - *PPU, BG, Window, Blend, Palettes & HBlank road:* `set_dispcnt`, `get_dispcnt`, `set_bgcnt`,
    `bg_scroll`, `bg_load_tilemap`, `bg_clear_tilemap`, `zero_bg_char_tile0`, `set_win_reg`,
    `or_win_reg`, `set_blend`, `get_bld_y`, `set_bg_color`, `clear_bg_pal01`,
    `apply_road_palette`, `apply_unlock_bg_palette`, `set_native_viewport`, `init_hblank_road`,
    `update_hblank_road`, `clear_hblank`.
  - *NotifTextState, portraits, m4a & roster:* `notif_begin(slot, text_id, x, y [, auto])`,
    `notif_step([slot])`, `notif_draw([slot])`, `notif_has_chars([slot])`, `notif_clear([slot])`,
    `portrait_spawn(tag, mode, qx, qy)`, `portrait_update(...)`, `portrait_close()`,
    `stop_all_audio()`, `play_m4a(song_id)`, `fade_m4a([speed])`, `set_opening_skippable(val)`,
    `get_stage_info()`, `pressed_a()`, `pressed_start()`, `opening_roster()`,
    `teardown_stage_keep_cutscene()`, `save_reset_step()`, `finish_save_reset_to_title()`.

### Multi-Language Localization (`sa3.languages`, `sa3.strings`, `lib/i18n.lua`)

Mods can add new languages alongside the 6 vanilla languages (`jp`, `en`, `de`, `fr`, `es`, `it`),
translate UI/story strings, and supply per-language names, name-tag sprites, and team descriptions
for custom or vanilla characters:

- **`sa3.languages`:** Pre-seeded with `jp`..`it`. Supports all 7 Rule 13 verbs plus `current()`,
  `set_current(code) -> bool`, `index_of(code)`, `code_for_index(idx)`, `fallback_slot(code) -> 0..5`,
  and `fallback_code(code)`. When any custom language is registered, `screens/language_select.lua`
  and Options > Language automatically display a scrollable multi-language list.
- **`sa3.strings`:** Per-language string tables (`add`/`overwrite` keyed by language code) with
  `sa3.strings.t(key [, lang])` walking `lang -> fallback -> ... -> "en" -> key`, plus
  `set_language(code)` / `get_language()` (kept in sync with `sa3.languages` and `sa3.save.language_id`).
- **Localized characters & teams:** Character definitions accept a `{ [lang] = string }` map in
  `name` (or `name_by_lang`), per-language select name tags in `ui.select_name_tag_by_lang`, and
  per-language `team_name`, `team_description`, and `team_banner` inside `interactions`. Query them
  with `sa3.characters.localized_name(char_id [, lang])`,
  `sa3.characters.team_info(leader_id, partner_id [, lang])`, or the shared helper
  `local i18n = require("lib/i18n")` (`i18n.current_lang()`, `i18n.resolve_text(val [, lang])`,
  `i18n.resolve_sprite(val [, lang])`, `i18n.char_name(def_or_id [, lang])`,
  `i18n.char_nametag(def_or_id [, lang])`).

```lua
-- Register a custom language + localized strings + localized character name
sa3.languages.add("pt_br", {
    name = "PORTUGUÊS (BR)",
    fallback = "en",
    fallback_slot = 1, -- vanilla GBA English fallback slot for legacy ROM sprites
})
sa3.strings.add("pt_br", {
    ["mymod.greeting"] = "Olá!",
})
sa3.characters.overwrite("sonic", {
    name_by_lang = { pt_br = "Sonic" },
})
```

### Endings, Credits, Campaigns, Rules & Save Store

| Namespace | Purpose & Key Functions |
| --- | --- |
| `sa3.endings`, `sa3.credits` | Auto-loaded pure-Lua endings (`endings/*.lua`) & credits rolls (`credits/*.lua`). Endings declare `priority`, `condition(save, ctx)` (`ctx = { campaign_id, leader_id, partner_id, ending_kind, level_id }`), `screen` + `screen_mode`, `cutscene`, `credits` / `credits_id`, and `next_screen`, with runtime `sa3.endings.evaluate([ctx])`, `trigger(id)`, and `trigger_best([ctx])`. Credits declare `music`, `entries`, `scroll_speed`, `show_characters`, `screen` (default `"credits"`), `next_screen`, and `on_complete`, with runtime `sa3.credits.open(id)`. Vanilla pre-credits, aftermath/epilogue, and Emerald hints run on Lua screens `ending_pre_credits`, `ending_sequence`, and `credits_hint`. |
| `sa3.campaigns` (`campaigns/*.lua`) | Multi-chapter campaigns (`chapters` with `worlds`, `team_size`, `boss_style`, `hub_mode`, `overworld_hub`, `initial_roster`, `collectible_namespace`, `collectibles` / `emeralds`, unlock predicates `has_all_collectibles`, `extra_boss_unlocked`, `special_stage_select_unlocked`, `true_ending_unlocked`, and `on_stage_complete`), plus `set_active(id)` / `get_active()`, `get_collectibles([ns])`, `has_all_collectibles([ns])`, and `check_*_unlock()`. |
| `sa3.emeralds` | Campaign-driven collectible helper backed by the active campaign's collectible set (the 7 Chaos Emeralds are defined in `campaigns/vanilla_sa3.lua`, never hardcoded in C): `has(index_or_id)`, `collect(index_or_id)`, `count()`, `total()`, `mask()`, `all()`, `namespace()`, `list()`. Custom campaigns can define 0 collectibles, 7 Sol Emeralds, 6 Time Stones, etc., and `sa3.emeralds` adapts automatically. |
| `sa3.save` / `sa3.save_store` | Unified Lua-authoritative save engine (`data/lua/save/`): hand-editable `.lua` saves per campaign & slot (`<prefDir>/saves/<campaign>/slot_<N>.lua`), custom fields/namespaces/schemas/serializers, lifecycle hooks, and one-time legacy migration. See [`sa3.save`](#sa3save-and-sa3save_store). |
| `sa3.rules`, `sa3.items`, `sa3.collectibles`, `sa3.notifications` | Gameplay rules, item box contents, custom collectibles (`collect`, `has`), and toast notifications (`show(text_or_id [, frames])`, `active()`, `clear()`). |

### SDK, Validation & Editor Types

- **Deterministic mod hash:** `sa3.mods.get(id).hash` (and `sa3.mods.list()`) lazily computes and caches the canonical SHA-256 content hash of the loaded mod folder or `.zip` archive.
- **CLI validation:** run `./sa3.sdl --validate-mod <path>` to validate a mod's `mod.json`, Lua syntax, content definitions, and cross-references without launching a window.
- **LuaLS editor completions:** `.luarc.json` and `docs/types/*.lua` (`sa3_common.lua`, `sa3_save.lua`, `sa3_assets.lua`, `sa3_characters.lua`, `sa3_moves.lua`, `sa3_game.lua`) provide full hover docs and autocompletion in VS Code / Neovim / lua-language-server.

## 17. Known platform limits

- **Camera targets in multiplayer.** `set_target` / `follow` apply to the single-player and
  co-op camera; the single-pak multiplayer camera scrolls on its own and ignores them.
- **Text input** (typing on the keyboard) is not available to mods; input is the game's ten buttons.
