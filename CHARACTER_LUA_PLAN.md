# Unified Lua Character Engine & Interaction System Plan (`sa3mac`)

> **Audience:** A future Gemini instance continuing from where **Fable** (previous LLM) left off in [LUA_MOD_PLAN.md](LUA_MOD_PLAN.md).
> **Scope:** Complete **Phase 3** of [LUA_MOD_PLAN.md](LUA_MOD_PLAN.md) — converting **all characters in the engine (including the 5 vanilla characters)** to run through one unified Lua character system, removing all template-skin shortcuts, and providing a first-class **Character-to-Character Interaction System** so modded characters can define interactions with the default cast (and other modded characters) directly inside their own self-contained mod files.
> **Companion Documents:** [LUA_MOD_PLAN.md](LUA_MOD_PLAN.md) (master roadmap & binding Section 0 rules), [docs/MODDING_LUA.md](docs/MODDING_LUA.md) (live API reference), [PLAN.md](PLAN.md) (completed macOS SDL2 port).

---

## 1. Handoff: Where Fable Left Off

### 1.1 Completed & Verified (Do Not Redo or Regress)
- **Phase 1 — Lua 5.4.8 Runtime & Sandbox (Complete):**
  - Vendored PUC-Rio Lua 5.4.8 under `ext/lua/src/`.
  - Removed legacy `.dylib` native mod loader and multi-OS build switches (macOS-only SDL2 target).
  - Sandboxed single VM with per-mod `_ENV`, scoped `.zip`/dir `require()`, 2M-instruction watchdog, 512 MB memory cap.
- **Phase 2 — Core `sa3.*` API, Sanitizers & Docs (Complete):**
  - **Sanitizer baseline (`make asan` / `make ubsan` / `make check-asan` / `make check-ubsan`):** `scripts/run_checks.sh` passes all 13 headless checks (`MODS`, `LUA`, `API`, `SPRITES`, `CHARS`, `CHARSEL`, `INPUT`, `BOSSES`, `SPECIAL`, `VIDEO`, `ZOOM`, `FIXES`, `RENDER`) with an empty `tests/ubsan.supp`.
  - **Core Lua API (`mod_lua_events.c`, `mod_lua_api_ext.c`, `mod_lua_ui.c`, `mod_console.c`):** Events, timers/coroutines (`sa3.after`, `sa3.every`, `sa3.spawn`, `sa3.wait`), mod-to-mod `export`/`import`, `optional_dependencies`, F3 error console, software BGR555+alpha HUD canvas (`ui_draw.c/.h`), ROM & bitmap fonts, rebinding-aware input actions & capture, camera targets/bounds, save/time-record/VS-record proxies.
  - **All 351 Player States Named (`mod_player_states.c`, `scripts/gen_player_states.py`, `scripts/player_state_names.json`):** Every engine `Player::callback` function has a readable alias, exposed via `player.state`, `player:set_state(name)`, `sa3.player_states()`, and `player_state_change`. This is already built and ready to serve as the foundation for Lua-defined moves and abilities.
  - **Documentation:** `docs/MODDING_LUA.md` is live and accurate through Phase 2.

### 1.2 Reopened / Incomplete Work (Exact Starting Point)
Fable's first pass at **Phase 3** landed a working prototype that violated Section 0 of `LUA_MOD_PLAN.md` ("pass the gate and move on"). Fable reopened Phase 3 and documented the exact defects to remove before stopping:

1. **Characters are skins on a vanilla template (`mod_characters.c/.h`, `mod_lua_content.c`):**
   - `Player::charFlags.character` is still a 4-bit field (`0..4`). Custom characters never receive a real engine ID; they live in a side table (`sPlayerCharId[]`) and remap animations via `ModChar_RemapAnim`.
   - Zero `[NUM_CHARACTERS]` tables or `switch (p->charFlags.character)` blocks in `src/game/` have been converted. Voices, HUD icons, tag actions, special-stage sprites, water palettes, name tags, opening/credits art, and results icons always fall back to the template character.
2. **Vanilla characters are still hardcoded in C:**
   - Sonic, Cream, Tails, Knuckles, and Amy are not loaded through the Lua character engine; they have a separate hardcoded C path.
3. **Character select is a fake overlay (`ModChar_SelectDrawOverlay`):**
   - Custom characters are picked via L/R on top of a vanilla character's slot, drawing a `ui_draw` strip and gameplay-sprite preview box over the vanilla portrait. Co-op and multiplayer select ignore them.
4. **Abilities are only button-press interception hooks:**
   - Only `on_init`, `on_update`, `on_jump_action`, `on_attack`, `on_trick`, `on_tag_action` exist. Mods cannot define new player states, reuse named vanilla moves, override the movement/physics model, or define per-pair tag actions and animations.
5. **Physics is a 6-scalar ratio hack:**
   - `maxSpeed`, `boostSpeed`, `accel`, `decel`, `jumpForce`, `gravity` are scaled against guessed base constants (`MOD_CHAR_BASE_*`).
6. **Sprites (`mod_sprites.c/.h`) are incomplete:**
   - Only 4bpp sheets, hitbox slot 0, no 8bpp, no multi-palette/recolours, no sound/translate/priority/change-anim ACmds, no `sa3.sprites.spawn` instances with managed VRAM/palette slots, no ROM animation replacement, and pools are never freed on unload.
   - Player body frames are capped at 64 VRAM tiles (`PLAYER_BODY_VRAM_TILES`); limbs can only be hidden (`hideLimbs`), not defined.
7. **Persistence is a side file:**
   - Custom unlocks live in `mod_data/characters.json` instead of the save system.
8. **Existing checks (`HEADLESS_TEST_CHARS`, `HEADLESS_TEST_CHARSEL`) test the shortcuts**, not the real contract.

---

## 2. Binding Engineering Rules & Owner Requirements

All rules from `LUA_MOD_PLAN.md` Sections 0.0 (direction: heavily Lua, portable assets in RAM, nothing compiled in, nothing read in place from the ROM) and 0, and Owner Requirements (2026-12-12), remain **strictly binding**:

1. **One Character System, No Overlay:** At runtime, **every** character — Sonic, Cream, Tails, Knuckles, Amy, and all modded characters — is defined and loaded through the **exact same Lua character registry API**. The engine has no hardcoded `character < NUM_CHARACTERS` fast path, no template-skin overlay, and no vanilla art painted behind a custom character. Editing or replacing Sonic uses the same path as adding a 6th character.
2. **Zero Compile-Time Mod Baking:** Everything a character mod needs (scripts, `.png` sheets, portraits, icons, sounds, interaction definitions) loads purely at runtime from its folder or self-contained `.zip` in `mods/`.
3. **Portable OS-Agnostic Core (macOS Current Target):** Do not add dead `#if _WIN32` / cross-OS Makefile branches right now, **but** write all asset loaders, PNG decoders, registries, and Lua bindings in **100% OS-agnostic, endian-explicit, alignment-safe C99 + SDL2**, isolating any OS path/dialog call inside `platform_paths.c/.h`.
4. **Deterministic C Kernel vs. Observable Lua Layer (Anti-Shim Rule):** Fast, deterministic physics/collision/slope/loop/OAM primitives stay in C; 100% of observable character definitions, moves, stats, hitboxes, UI bindings, and pair interactions live in `data/lua/characters/*.lua`. A character or interaction counts as converted **only** when editing its `.lua` file changes runtime behavior without recompiling C.
5. **No Shortcuts / No Silent Scope Cuts:** Do not keep `ModChar_RemapAnim`, L/R select strips, 64-tile caps, or "4bpp only". If any contract item is blocked, stop and ask the user before implementing an alternative.
5. **First-Class Mod ↔ Default & Mod ↔ Mod Interactions:** A modded character must be able to declare interactions with **default characters** (and with other mods' characters) **inside its own mod files**, in both leader/partner orders, without modifying vanilla scripts, so its scripts function properly in gameplay, partner AI, character select, and HUD.
6. **Automatic Tag-Action Defaults:** A modded character that defines no interactions for a given pair still works out of the box:
   - As **partner** (`(L, modChar)`): gives Sonic's speed-boost tag action and team behavior (equivalent to `(L, "sonic")`).
   - As **leader** (`(modChar, P)`): receives the action partner `P` gives Sonic (equivalent to `("sonic", P)`).
   - Both modded (`(modA, modB)`): defaults to Sonic's speed-boost baseline (never `0`/no-op).
7. **Verification Standard:** Every step must build cleanly, pass `make check-asan` (AddressSanitizer + UBSan with zero new suppressions), dump and visually inspect headless frames for UI/rendering checks, update `docs/MODDING_LUA.md` in the same change, and prove vanilla behavior is unchanged via the regression suite.

---

## 3. Target Architecture

### 3.1 Built-in Vanilla Character Scripts (Same Lua Engine as Mods)
Ship built-in Lua definitions for the 5 vanilla characters and their 20 ordered pair interactions:
- Location: `data/lua/characters/` (real `.lua` files, loaded at run time by the engine during `ModLua_Init()` *before* user mods, through the exact same `sa3.characters.*` bindings mods use. They are shipped as files beside the executable in the dev build and the release build alike — never compiled into the binary — so modders can read and copy them. They contain no ROM data.).
- Files:
  - `data/lua/characters/sonic.lua`
  - `data/lua/characters/cream.lua`
  - `data/lua/characters/tails.lua`
  - `data/lua/characters/knuckles.lua`
  - `data/lua/characters/amy.lua`
  - `data/lua/characters/interactions.lua` (all 20 vanilla `(leader, partner)` pairs: `unkC` capability flags, tag actions, team names/descriptions, HUD team-type badges, Amy-following-Sonic heart animations, Sonic-with-Amy grind animation, Tails-following-Sonic AI quirk).
- Each vanilla script calls `sa3.characters.register("sonic", { ... })` referencing ROM animation IDs, ROM song IDs, ROM tilemap/portrait IDs, named vanilla moves, physics tables, limbs/companions, water palettes, and special-stage tables.
- **Proof of symmetry:** The engine boots with an empty C character table; running the 5 built-in Lua scripts populates roster slots `0..4` (`"sonic"`, `"cream"`, `"tails"`, `"knuckles"`, `"amy"`). User mods then run in the same VM and can `register()` new characters (`5..MOD_CHAR_MAX-1`), `replace()` any character (including `"sonic"`), or `register_interaction()` with any character.

### 3.2 First-Class Character Interaction System (Mod ↔ Default & Mod ↔ Mod)

This is the core mechanism that lets a self-contained character mod (e.g., `mods/shadow.zip`) interact cleanly with Sonic, Tails, Knuckles, Cream, Amy, and optional peer-mod characters without touching any other mod's files.

#### A. Lua API Surface
A mod author can declare interactions in two equivalent ways:

1. **Inline inside `sa3.characters.register(id, def)`** (ergonomic for character mods):
   ```lua
   sa3.characters.register("author.shadow", {
       name = "SHADOW",
       -- ... animations, physics, abilities, ui, voices ...
       interactions = {
           as_leader = {
               sonic = {
                   team_name = "RIVAL DUO",
                   team_description = "Ultimate speed & chaos power.",
                   team_type = "speed", -- "speed" | "power" | "fly" | "normal" | custom icon
                   ability_flags = { ring_speed_boost = true, air_dash = true },
                   tag_action = {
                       ground = function(leader, partner) ... end, -- or named vanilla tag action
                       air = "sonic.air_tag",
                   },
                   leader_anims = {
                       grinding_neutral = custom_grind_anim,
                   },
                   partner_anims = {
                       -- Optional: even override Sonic's animation when Sonic partners with Shadow!
                       idle = sonic_rival_idle_anim,
                   },
                   on_pair_init = function(leader, partner) ... end,
                   on_pair_update = function(leader, partner) ... end,
               },
               tails = { ... },
               ["*"] = { ... }, -- wildcard fallback when Shadow leads any other partner
           },
           as_partner = {
               sonic = {
                   team_name = "RIVAL DUO",
                   team_type = "speed",
                   tag_action = {
                       ground = function(leader, partner) ... end,
                   },
                   partner_anims = {
                       -- Just like Amy's heart animations when following Sonic!
                       idle = shadow_follow_sonic_idle,
                       run = shadow_follow_sonic_run,
                       await_input_b = shadow_follow_sonic_wait,
                   },
                   leader_anims = { ... },
                   partner_ai = {
                       -- Optional AI profile or custom per-frame partner AI hook
                       on_update = function(partner, leader) ... end,
                   },
               },
               ["*"] = { ... }, -- wildcard fallback when Shadow is partner to any leader
           },
       },
   })
   ```

2. **Standalone `sa3.characters.register_interaction(leader_id, partner_id, def)`** (and `get_interaction(leader_id, partner_id)`, `remove_interaction(leader_id, partner_id)`):
   - Used by `data/lua/characters/interactions.lua` for the 20 vanilla pairs.
   - Used by standalone compatibility/synergy mods (e.g., a mod that adds custom interactions between two other mods' characters, or overrides Sonic+Tails).
   - Inline `interactions.as_leader[other]` simply desugars to `register_interaction(self_id, other, def)` and `interactions.as_partner[other]` desugars to `register_interaction(other, self_id, def)`.

#### B. Key Architectural Properties
- **String-ID Keyed & Deferred Resolution:** Interactions are stored in a registry keyed by `(leader_id: string, partner_id: string)` plus `owner_mod_index`. They do **not** require `partner_id` or `leader_id` to already be registered at registration time. When a stage or character-select screen resolves `(leaderRosterId, partnerRosterId)`, it looks up the pair by their string IDs and caches the resolved `ModCharInteraction *` for the active stage.
  - Result: A mod can ship interactions for `"sonic"`, `"tails"`, `"knuckles"`, `"cream"`, `"amy"`, AND optional third-party characters like `"other.rouge"` regardless of load order and without erroring if `"other.rouge"` is not installed.
- **Resolution Precedence (Deterministic):**
  1. Exact `(leader_id, partner_id)` registered by a user mod (highest load order wins; log a debug/info note if two mods override the same pair).
  2. Wildcard `(leader_id, "*")` (if defined by leader's mod) merged with `("*", partner_id)` (if defined by partner's mod); exact fields beat wildcard fields.
  3. Built-in vanilla `(leader_id, partner_id)` from `data/lua/characters/interactions.lua`.
  4. **Default SA3 Fallback (Owner Requirement #2):**
     - If `leader` is vanilla and `partner` is custom: inherit from `(leader_id, "sonic")`.
     - If `leader` is custom and `partner` is vanilla: inherit from `("sonic", partner_id)`.
     - If both are custom: inherit from `("sonic", "sonic")` / speed-boost baseline.
- **Clean Mod Lifecycle:** Interactions are registered once at start and rebuilt by the reset; a mod never unloads while the game runs (LUA_MOD_PLAN 0.0 rule 10). After a reset without a mod, none of its interactions exist. Vanilla interactions are never mutated in place — they live in the built-in layer (`owner_mod_index == -1`).

### 3.3 Unified `ModCharDef` Descriptor (C Engine Side)
Replace the current template-based `ModCharInfo` in `include/platform/shared/mod_characters.h` with a complete, self-contained descriptor:
- **Identity:** `char id[64]`, `char name[24]`, `int ownerMod`, `bool8 defaultUnlocked`, `int selectOrder`.
- **Animations:** `s16 animSlots[SA3_CHARANIM_COUNT]` + character-specific extra anim slots (mapping `PAS_*` states beyond `PAS_SHARED_COUNT` to anim/variant pairs, replacing `gUnknown_080CE7E2` character indexing).
- **Limbs & Companions:**
  - `limbs[]`: array of limb attachment specs (anim ID, anchor offsets, follow mode, VRAM tiles) — generalizes Tails' tails and Cream's ears so any character can have 0..N limb sprites.
  - `companion`: optional companion spec (e.g., Cheese-style autonomous/attacking companion with `hasAttackCompanion` flag, anims, attack behavior) — generalizes `character == CREAM` checks across all bosses, enemies, and `player.c`.
- **Physics & Movement:**
  - Full real-unit physics struct (ground top speed, boost speed, accel, decel, friction, air accel, jump impulse, jump release cap, gravity, roll friction, spindash min/max, slope factors, underwater multipliers, knockback `{vx, vy}` replacing `gUnknown_080CE6B8`).
  - Optional Lua movement hooks (`on_ground_physics`, `on_air_physics`, `on_slope_physics`, or full `on_physics`) that can completely replace the vanilla movement solver per frame.
- **Abilities & States:**
  - Move bindings per context (`jump_air`, `attack_ground`, `attack_air`, `trick_air`, `tag_ground`, `tag_air`, `rail_action`, `underwater_action`), each pointing to either a **named vanilla move** (C function / state) or a **Lua-defined player state** (`sa3.player_states.register`).
  - Capability flags (`can_fly`, `can_glide`, `can_climb`, `can_air_dash`, `can_hammer_bounce`, `has_attack_companion`) queried by `partner_ai.c`, bosses, and interactables instead of `character == X`.
- **Voices & Sounds:** Select voice, announcer 1st/2nd, hurt, death, trick, jump, victory, tag-action cues (song ID or future `mod_audio` key; `0` = explicit silence).
- **UI & Presentation Assets:**
  - Character select: portrait (`.png` or ROM tilemap), name tag, wheel icon, locked silhouette/tint, color palette.
  - Stage HUD: life icon, default character-type icon.
  - Stage intro & opening: name-tag graphic.
  - Water: per-zone underwater palette(s) (or auto-tinted from character palette if omitted).
  - Special stage: sprite set + parameters.
  - Credits / results / time-attack / save icon.
- **Lifecycle Hooks:** `on_init`, `on_update`, `on_hurt`, `on_death`, `on_ring_gain`, `on_ring_loss`, `on_stage_clear`.

---

## 4. Complete Codebase Character Audit Checklist

*Verified directly against `include/` and `src/` on 2026-12-12. Every item below must be converted to registry/interaction lookups in Steps 3B–3G and ticked off before Gate 3.*

### 4.1 Types & Storage Widths
- [x] `include/game/shared/stage/player.h:247` — `u8 character : 4` -> widen to `u8 character` (full 0..255 range).
- [x] `include/platform/shared/mod_characters.h` — expand `ModCharInfo` -> full `ModCharDef`, remove `templateChar`, `ModChar_RemapAnim`, `ModChar_SelectDrawOverlay` (`ModChar_SelectDrawOverlay` remains temporary until Step 3E replaces L/R select), `MOD_CHAR_BASE_*`.
- [ ] `include/game/save.h` — `TimeRecord::character1/2` are already `u8` (keep for runtime IDs, add string-ID sidecar mapping in save layer); keep `SaveGame::unlockedCharacters` (`u8`) synced for vanilla bits `0..4`, backed by string-ID unlock set in save metadata.

### 4.2 Core Player & Gameplay (`src/game/sa3/stage/player.c` — 75 sites)
- [x] **Idle / Base Animation Tables:** `gPlayerCharacterIdleAnims[5]` -> `ModChar_IdleAnim`/`ModChar_IdleAnimById`, `gUnknown_080CECD0/E4` removed, `gUnknown_08E2EB04[5][2]` -> `ModChar_TagEffectAnim`, `sp00[5]` (line 4408) -> `ModChar_TagStartAnim0`, `sp00/sp14[5][2]` (lines 19839–19863) -> `ModChar_PartnerCarryAnim0/2` (remaining per-character `PAS >= PAS_SHARED_COUNT` `gUnknown_080CE7E2` moves convert in Step 3C).
- [ ] **Team Ability Matrix (`sub_80141EC`, line 13150):** Replace `s32 sp[5][5]` with `ModChar_GetPairAbilityFlags(leader, partner)` (C lookup converted; Lua `interactions.lua` migration in Step 3D).
- [ ] **Pair-Specific Animations:**
  - Line 1271 (`AMY` + `SONIC` idle -> 249)
  - Line 1337 (`AMY` + `SONIC` run -> 250)
  - Line 13632 (`AMY` + `SONIC` await_input -> 251)
  - Line 4479 (`SONIC` + `AMY` grind -> 177)
  - Replace all 4 with generic `ModChar_ResolvePairAnim(p, partner, slot)`.
- [x] **Voices:** Hurt (`sp00[5]` line 4053), death (`charDeadSongIDs[5]` line 4117), trick (`trickVoices[5]` line 6520), victory (`sp00[5][2]` line 1746) -> `ModChar_Voice*`.
- [x] **Physics & Knockback:** `gUnknown_080CE6B8[5][2]` (line 14426) -> `ModChar_KnockbackX/Y` + direct real-unit `ModCharPhysics` struct (optional Lua movement override hook in Step 3C).
- [x] **Ability & State Dispatch (`switch (p->charFlags.character)`):** Lines 441, 1041, 2754, 2822, 6310, 6525, 7002, 7085, 7147, 7167, 12440, 13000, 14192, 14455, 14560, 14714, 16520, 17503, 17849, 17878 -> routed through `ModChar_Select*` + `ModPlayerState_Enter` (named move table in `mod_lua_states.c` / Lua player states) and per-character `abilities` anim fields *(Step 3C; the only `switch (p->charFlags.character)` left in `player.c` are the two limb/VRAM switches, which belong to the Limbs entry below / Step 3G)*.
- [ ] **Limbs (`spriteInfoLimbs`):** Lines 12830–12920 (currently hardcoded `CREAM` = 2 ears, `TAILS` = 2 tails) -> iterate `def->limbs[]`.
- [ ] **Cheese / Attack Companion:** Lines 817, 1824, 4036, 21424, 21646–21690, 22172–22336, 22530–22628 -> route via `ModChar_HasAttackCompanion(p)` and companion descriptor.
- [ ] **Super Sonic / Extra Boss:** Lines 8927, 9292, 9449, 9492, 9530, 9652, 9849, 9996, 10320 -> resolve via capability (`is_super_capable`) or story-mode ID lookup (`ModChar_Find("sonic")` / `ModChar_Find("tails")`).
- [ ] **Player VRAM Allocation:** Remove fixed 64-tile body VRAM assumption; allocate per-character tile budget from `ModSprite_MaxTiles` / character VRAM layout.

### 4.3 Partner AI (`src/game/sa3/partner_ai.c` — 19 sites)
- [ ] Line 176 (`TAILS` + `SONIC` or `CREAM` hover/follow quirk) -> interaction AI flag / `partner_ai` hook.
- [ ] Lines 478, 517, 553–558, 584, 615, 647, 673, 708, and remaining sites -> query character capability flags (`can_fly`, `can_glide`, `can_air_dash`, `unkC` flags) + optional Lua `partner_ai.on_update(partner, leader)`.

### 4.4 Character Select (`character_select.c`, `character_select_mp.c`, `code_2.c`)
- [ ] `include/game/sa3/character_select.h` — remove `CSLI_COUNT = NUM_CHARACTERS` fixed enum assumption.
- [ ] `src/game/sa3/character_select.c` (26 `charFlags.character` sites + `gUnknown_080D8F1D`, `gUnknown_080D8F95`, `gAnnouncerSelect1st/2nd`, `gCharacterSelectedVoices`, `gPlayerUnlockedMasks`, `gCharSelect3_Tilemaps`, `gTileInfo_CharSelect3_*`) — drive wheel from `ModChar_GetCount()`, scroll/page dynamically, render real per-character portraits/names/icons and per-pair team names/descriptions from Interaction Registry, remove `ModChar_SelectUpdate` / `ModChar_SelectDrawOverlay`.
- [ ] `src/game/sa3/character_select_mp.c` (5 sites + 6 `NUM_CHARACTERS` externs) — drive from registry.
- [ ] `src/game/sa3/code_2.c` (16 sites + `gUnknown_080D9468`, `gPlayerUnlockedMasks`, `gUnknown_080D961D`) — drive unlocks & display order from registry.

### 4.5 Presentation, Cutscenes, Special Stage, Bosses & Interactables
- [x] `src/game/sa3/stage/stage_ui.c` (`patternsLifeIcon[5]` -> `ModChar_LifeIconVariant`, `patternsCharType[5][5]` -> `ModChar_TeamTypeVariant`).
- [x] `src/game/sa3/stage/intro.c` (`mapPatternFromCharIndex[6]` -> `ModChar_IntroNameVariant`).
- [x] `src/game/shared/stage/water_effects.c` (`gUnknown_080D1BC4[5][4]` / `gUnknown_080D1BEC[5]` -> `ModChar_WaterPalette` / `ModChar_WaterSpecialPalette`; auto-tint fallback for PNG sprites added in Step 3F).
- [ ] `src/game/sa3/special_stage.c` (`character < NUM_CHARACTERS`, `sp18[5]`) -> registry lookup for special-stage anim data.
- [ ] `src/game/sa3/cutscenes/opening.c` (`sTileInfoOpeningCharacterNameTags[5]`) -> character opening name tag.
- [ ] `src/game/sa3/cutscenes/credits_related.c` (59 sites; `gCharacterSelectOrderLUT`, `gUnknown_080D9B79/9B7E`, 3 `> NUM_CHARACTERS` guards) -> registry lookup; remove fallback to Sonic & Tails.
- [ ] `src/game/sa3/options/time_record_screen.c` (line 1333 `< NUM_CHARACTERS`) -> `< ModChar_GetCount()` + string-ID resolution + character mini-icon.
- [ ] `src/game/code_1_3.c` (14 sites; `gUnknown_080D1CA8/1CAE`, `CHARACTER_BIT` unlock cutscenes) -> registry lookup; keep vanilla unlock cutscene triggers by string ID (`"knuckles"`, `"amy"`, `"cream"`).
- [ ] `src/game/sa3/bosses/` (`boss_1.c`, `boss_2.c`, `boss_3.c`, `boss_4.c`, `boss_7.c`, `boss_final.c`, `gemerl_states.c`) & `src/game/sa3/enemies/enemy_unknown_code.c` — replace `== CREAM` Cheese collision checks with `ModChar_HasAttackCompanion(p)`; replace `boss_final.c:3332` `TAILS` assignment with `ModChar_Find("tails")`.
- [ ] `src/game/sa3/interactables/` (`omochao.c` `gUnknown_080CF690[5]`, `bonus_game_capsule.c`, `bonus_game_enemies.c`, `goal_ring_impl.c`, `platform.c`, `act_ring.c`, `final_zone_ring.c`) -> registry lookup.
- [ ] `src/game/sa3/itembox.c` (6 sites), `src/game/sa3/game_over.c` (5 sites), `src/game/sa3/stage/camera.c` (2 sites), `src/game/shared/demo_manager.c` (2 sites), `src/game/game.c` (2 sites), `src/game/sio_debug_code_maybe.c` (3 sites) -> verify each site uses registry IDs safely without `0..4` assumptions.

---

## 5. Step-by-Step Implementation Plan

Execute steps **in order**. Do not start the next step until the current step's contract, headless check (with frame inspection), `make check-asan`, and `docs/MODDING_LUA.md` updates are all complete.

### Step 3.0 — Portable Asset Pipeline Repair, 8bpp PNG Preservation & Runtime UI Assets *(done 2026-12-12)*
1. [x] Convert extracted **8bpp** assets (`obj_tiles_8bpp.png`, `gUnknown_082B5544.png`) and all 4bpp sheets to stay purely as **indexed PNGs** (with embedded canonical palettes) loaded into RAM at runtime (`runtime_assets.c/.h`) — eliminating `.8bpp` binary intermediates completely the default characters' sheets being the game's own portable assets (`extracted/assets/` in the dev build; extracted from the ROM at start in the release build, `LUA_MOD_PLAN.md` Sections 0.0 and 3.9). **Correction 2026-12-12:** only the two 8bpp sheets are loaded from PNG at run time; the 4bpp sheets are PNG on disk but are still turned into `.4bpp` and compiled in at build time, which Section 0.0 rule 3 forbids — to be fixed when the sprite data moves to a RAM store.
2. [x] Replace build-time `scripts/build_ui_assets.py` (`sa3_ui_assets.c`) with runtime in-RAM glyph/UI construction from `gRefSpriteTables` + a minimal built-in 1bpp fallback font (`sa3_ui_assets.c/.h`, reusable by the release build's no-ROM boot screen in Phase 8).
3. [x] **Check `3.0′`:** `make tidy && make -j8 && make check` and `make check-asan` pass all 14 checks (including `ASSETS`) from a clean tree, zero `.8bpp` files exist on disk, and dumped frames (`assets_step30.png`, `api_gate.png`) visually inspected.

### Step 3A — Complete Dynamic Sprites (`mod_sprites.c/.h`, `mod_lua_content.c`)
Complete every missing piece of `LUA_MOD_PLAN.md` Section 3.2 before touching characters (because characters, portraits, limbs, hitboxes, and custom animations all depend on it):
1. [x] **8bpp & Multi-Palette / Recolours (Indexed + RGBA Mod PNGs):** Support `bpp: 8` and `bpp: 4` sheets (preserving exact indices for indexed PNGs and auto-quantizing RGBA PNGs with clear errors on overflow), multiple palettes per sheet, and palette-only recolour variants sharing tile data without duplicating tiles.
2. [x] **Full ACmd Command Set:** Support all hitbox slots per frame (**slot 0 = body/hurtbox, slot 1+ = attackbox**, fulfilling Owner Requirement #5), sound cues, sprite translation, priority / OAM order, change-to-animation, and variants.
3. [x] **ROM Animation Replacement:** `sa3.sprites.replace(rom_anim_id, def)` (wholesale or per-frame) with clean restoration on mod unload.
4. [x] **Lua Sprite Instances (`sa3.sprites.spawn{...}`):** Userdata handle with `x`, `y`, `world_space`, `anim`, `variant`, `speed`, `flip_h`, `flip_v`, `rotation`, `scale_x`, `scale_y`, `priority`, `palette`, `visible`, `destroy()`. Engine-managed OBJ VRAM and palette slot allocator that survives stage transitions.
5. [x] **Memory Lifecycle:** Reference-count or tag runtime sprite pools by `owner_mod_index`; free pools on mod unload once no active sprite references them; verify zero growth across reloads under ASan.
6. [x] **Check `3A′`:** Test 4bpp & 8bpp sheets, recolour, multi-hitbox frame (hurtbox + attackbox), affine+flipped spawned instance surviving stage transition, replaced ROM animation, unload-while-visible; inspect dumped frames; run `make check-asan`.

### Step 3B — Widen Character Identity & Convert Vanilla Cast to Built-in Lua Scripts *(done 2026-12-12)*
1. [x] Widen `Player::charFlags.character` to `u8` (`include/game/shared/stage/player.h`, `src/game/sio_stuff_x.c`).
2. [x] Replace `ModCharInfo` with the full `ModCharDef` descriptor (`include/platform/shared/mod_characters.h`).
3. [x] Create `data/lua/characters/{sonic,cream,tails,knuckles,amy}.lua` and load them during VM startup through `sa3.characters.register()` so roster slots `0..4` are populated by the **exact same Lua registration path** as user mods.
4. [x] Remove the template-skin shortcuts: delete `ModChar_RemapAnim`, `sPlayerCharId`, `MOD_CHAR_BASE_*`, and `templateChar` runtime proxying (`template` becomes a **load-time default-copy helper** only, copying omitted fields from any already-registered character at `register()` time).
5. [x] Convert all simple lookup tables from Section 4 (`gPlayerCharacterIdleAnims` callers, voice tables, `gUnknown_080CECD0/E4`, `gUnknown_08E2EB04`, `gUnknown_080CE6B8`, `sp00`/`sp14`, `stage_ui.c`, `intro.c`, `water_effects.c`, `itembox.c`, `omochao.c`) to `ModChar_*` registry queries.
6. [x] **Check `3B′`:** Verify all 5 vanilla characters load from Lua and pass the entire existing regression suite (`make check-asan`) with byte-identical gameplay behavior; verify `sa3.characters.replace("sonic", ...)` modifies Sonic through the same path; verify a 6th character runs with real engine ID `5` (not `0..4`).

### Step 3C — Named Vanilla Moves, Custom Lua Player States & Full Movement/Physics Replacement *(done 2026-12-12)*
1. [x] **Export Named Vanilla Moves:** Give every vanilla character move/ability a stable string ID (e.g. `"sonic.air_dash"`, `"sonic.somersault"`, `"tails.fly"`, `"tails.tail_swipe"`, `"knuckles.glide"`, `"knuckles.climb"`, `"knuckles.punch"`, `"cream.fly"`, `"cream.cheese_attack"`, `"amy.hammer_attack"`, `"amy.hammer_jump"`, etc.) backed by the C state functions in `player.c`.
2. [x] **Lua-Defined Player States (`sa3.player_states.register(id, def)`):**
   - Build directly on `mod_player_states.c` (which already names all 351 engine states).
   - `def = { on_enter = fn(player), on_update = fn(player), on_exit = fn(player) }`.
   - Engine dispatches a single C trampoline callback (`Player_LuaStateTrampoline`) when `player.callback` enters a Lua-registered state, exposing terrain collision queries, animation control, hitbox activation, and state transitions (`player:set_state(...)`).
   - ~~Clean fallback to `"ground"` / `"fall"` if the owning mod unloads while a player is in a Lua state.~~ Not a case (LUA_MOD_PLAN 0.0 rule 10); removed by Step L0.
3. [x] **Convert Ability Dispatch:** Replace the `switch (p->charFlags.character)` ability sites in `player.c` with `def->abilities` bindings (either a named vanilla move or a Lua state ID).
4. [x] **Full Physics & Movement Replacement (Owner Requirement #6):**
   - Expose all real-unit physics fields in `def.physics` (with vanilla values populated in `sonic.lua`..`amy.lua`).
   - Add optional `def.movement` hooks (`on_ground`, `on_air`, `on_slope`, or `on_physics`) that receive `(player, input, dt)` and can completely replace the vanilla movement/slope/air physics calculation when returning `true`.
5. [x] **Custom Hitboxes & Hurtboxes (Owner Requirement #5):**
   - Ensure `player.c` collision routines read frame hitboxes (hurtbox slot 0, attackbox slot 1) from `ModSprite` frames for custom animations identically to ROM animations.
6. [x] **Check `3C′`:** Test (a) a character composed purely from reused named vanilla moves (e.g. Tails' fly + Knuckles' glide), (b) a character with a fully Lua-defined player state move, (c) a character with a custom Lua movement solver (e.g. tank/float/zero-momentum movement), and (d) custom per-frame attackbox hitting an enemy; run `make check-asan`. — **Passed:** headless check `CHARS3C` (`RunHeadlessChar3CStep` in `sdl2.c`, fixture `tests/mods/char_3c_test`, registered in `scripts/run_checks.sh`) covers (a)–(d) plus `on_exit` exactly-once, that a reload without the fixture (installed and removed with no stage running; Step L0) leaves no character, Lua state or memory behind, the spin dash / roll physics fields (`char3c.dasher` against vanilla Sonic) and a table check that the five vanilla characters' move bindings match the original per-character switches; `make check` and `make check-asan` pass all 15 checks with no new `tests/ubsan.supp` entries. Notes for Step 3D: the `*_variants` move arrays are still indexed by the built-in 5x5 pair-ability table (`kVanillaPairAbilityFlags`, `p->unkC` bits), and the four AMY/SONIC pair animations above are still hardcoded.

### ⏸ Paused here (2026-12-12): audio detour before Step 3D
Step 3C is done. The next work is **Phase 3S** in [AUDIO_PLAN.md](AUDIO_PLAN.md): audit the port's audio against the original game, fix it, then build the complete Lua audio API. State at the pause: [PROGRESS.md](PROGRESS.md). Step 3D starts after Gate B of that plan.

What the detour changes for the remaining steps:
- **3D:** tag-action and interaction sounds are cue names (`"se.…"`, `"voice.…"` or a mod's own cue); check `3D′` asserts the custom tag action's sound plays.
- **3E:** `voices.select`, `announcer_1`, `announcer_2` are cue names and may be files in the mod; check `3E′` asserts each custom character's select and announcer cue.
- **3F:** results, special-stage, opening and credits sounds per character are cue names.
- **3H:** the example character's "voices (or explicit silence)" requirement is met with ROM cue names or explicit silence. No voice set is authored (AUDIO_PLAN Section 0 rule 11); that per-character sound overrides work is proved by audio check `R8′` with generated tones.

### ⏸ Also before Step 3D (owner decision 2026-12-12): `LUA_MOD_PLAN.md` Phase 3T
All remaining game data moves out of compiled C into portable files and RAM stores first. For this plan the part that matters is Step T2: sprite sheets as `.png`, animations, frame sizes and OAM layouts as `.json`, in a store Lua can reach. Steps 3D–3H are written against that store, not against `gAnimations` / `gSpriteDimensions` / `gSpriteOamData` as compiled arrays.

### Step 3D — First-Class Character Interaction System (Mod ↔ Default & Mod ↔ Mod)
1. Implement `mod_char_interactions.c/.h` (or inside `mod_characters.c/.h`) with string-ID-keyed `(leader_id, partner_id)` storage, wildcard `("*", id)` / `(id, "*")` support, deferred resolution, and `owner_mod_index` so a reset rebuilds the table from the mods then enabled.
2. Expose inline `interactions = { as_leader = {...}, as_partner = {...} }` in `sa3.characters.register` AND standalone `sa3.characters.register_interaction(leader_id, partner_id, def)` / `get_interaction` / `remove_interaction`.
3. Create `data/lua/characters/interactions.lua` containing all 20 vanilla pair definitions (exact `unkC` flags from `sub_80141EC`, tag actions, HUD team types from `stage_ui.c`, team names/descriptions, Amy-following-Sonic anims 249/250/251, Sonic-with-Amy grind anim 177, Tails-following-Sonic AI quirk).
4. **Wire into Engine:**
   - Replace `sub_80141EC`'s `sp[5][5]` with `ModChar_ResolvePairAbilityFlags(leader, partner)`.
   - Replace tag-action dispatch in `player.c` with `ModChar_DispatchTagAction(leader, partner, isAir)`.
   - Replace the 4 hardcoded Amy/Sonic pair-anim checks in `player.c` with `ModChar_ResolvePairAnim(p, partner, slot)` supporting **both** `leader_anims` and `partner_anims`.
   - Wire `on_pair_init(leader, partner)` on stage load and `on_pair_update(leader, partner)` per frame.
   - Refactor `src/game/sa3/partner_ai.c` (all 19 sites) to query character capability flags + interaction `partner_ai` hooks.
   - Generalize Cheese / attack companion (`has_attack_companion`) across `player.c`, `boss_1..7.c`, `gemerl_states.c`, `boss_final.c`, and `enemy_unknown_code.c`.
   - Implement the Owner Requirement #2 fallback rule (`(L, custom)` -> `(L, "sonic")`; `(custom, P)` -> `("sonic", P)`).
   - **Pair-specific moves and tricks for any pair (owner, 2026-12-12).** An interaction can bind every move context for that pair, not only the tag action: `moves = { trick_up, trick_side, trick_neutral, trick_down, jump_air, attack_ground, attack_air, tag_ground, tag_air, rail_action, underwater_action }`, each a named vanilla move or a Lua player state (Step 3C), with its animations, hitboxes and sounds. Resolution order per context: pair `moves` → the leader's own binding → none. This is how the vanilla pair differences are expressed in `interactions.lua` (for example what Sonic gains with Tails, or Cream with Amy), and it must work the same for a pair that has nothing special in vanilla: a mod can give Knuckles new tricks with a mod character (a hypothetical Knuckles + Rouge team), or give two vanilla characters a new shared trick, with no C change. Remove the remaining C dispatch that picks a variant by character id (`PROGRESS.md` Section 3: the ground-attack variant with no move, the reused-move sprites note).
   - **Partner-side pair moves:** the same table under `partner_moves` for what the partner does in that pair (its part of a team trick, its follow-up), driven by the partner AI or by player 2.
5. **Check `3D′`:**
   - **Pair tricks:** a fixture interaction gives vanilla Knuckles a Lua-defined `trick_up` and `attack_air` only when partnered with mod character `X`; verify they fire with `X` as partner, do not fire with Tails as partner (Knuckles' own binding is used), the pair's sound and animation play, the partner's `partner_moves` part runs, and after a reset without the mod none of it is left.
   - A self-contained mod character `X` defines custom interactions with `"sonic"` (both as leader and as partner) inside its own mod file: verify custom tag action fires in both orders, pair-specific animation plays for `X` when following Sonic AND for Sonic when paired with `X`, and `on_pair_update` runs.
   - A second mod character `Y` defines **no** interactions: verify as partner it gives Sonic's speed boost, and as leader with Tails it gets Tails' fly-carry tag action.
   - Cross-mod pair `(X, Y)` works regardless of load order; a reset without `X`'s mod leaves the vanilla interactions exactly as built in, with no growth under ASan.

### Step 3E — Roster-Driven Character Select (`character_select.c`, `character_select_mp.c`, `code_2.c`)
1. Remove `ModChar_SelectUpdate` and `ModChar_SelectDrawOverlay` (the L/R strip shortcut).
2. Refactor `character_select.c`, `character_select_mp.c`, and `code_2.c` to drive the wheel directly from `ModChar_GetCount()` (supporting any count `>= 5` with smooth scrolling/paging).
3. Render each character's own portrait, name tag, wheel icon, and lock state from `def.ui`, and each `(leader, partner)` pair's team name & description from the Interaction Registry.
4. Play each character's own `voices.select` and `voices.announcer_1st` / `announcer_2nd` (or explicit silence).
5. Enforce partner rules (cannot pick same character twice unless allowed) and lock checks across Single Player, Co-op, and Multiplayer select.
6. **Check `3E′`:** Navigate a 7-character wheel (5 vanilla + 2 custom) in both directions, select custom leader + custom partner, select custom leader + Sonic (verifying custom team name/description appears), verify locked-character rejection, verify co-op select; **dump and visually inspect frames** confirming zero vanilla artwork is substituted for custom characters; run `make check-asan`.

### Step 3F — Presentation Everywhere Else
Convert every remaining screen and system from Section 4.5:
1. `stage_ui.c`: HUD life icon from `def.ui.life_icon`; team-type badge from Interaction Registry `team_type`.
2. `stage/intro.c`: stage-intro name tag from `def.ui.intro_name_tag`.
3. `shared/stage/water_effects.c`: per-character underwater palettes (or auto-tinted fallback from character palette).
4. `special_stage.c`: special-stage sprite set & parameters from `def.special_stage`.
5. `cutscenes/opening.c` & `cutscenes/credits_related.c`: opening name tags and credits sprites/logic with zero `> NUM_CHARACTERS` fallbacks to Sonic & Tails.
6. `options/time_record_screen.c`, `code_1_3.c`, `interactables/omochao.c`, `bonus_game_capsule.c`, `bonus_game_enemies.c`, `goal_ring_impl.c`, `itembox.c`, `game_over.c`.
7. **Check `3F′`:** Run a 6th character (ID 5) through stage intro, HUD, underwater section, results, time-attack screen, special stage, opening, and credits; visually inspect dumped frames; run `make check-asan`.

### Step 3G — Limbs, Large Frames (>64 Tiles) & Dynamic Player VRAM
1. Replace the hardcoded 64-tile body VRAM window in `player.c` with a registry-driven player VRAM allocator sized to each character's `ModSprite_MaxTiles`.
2. Replace `spriteInfoLimbs` hardcoded Tails/Cream logic with `def.limbs[]` (arbitrary limb/attachment sprites with anchor/follow rules).
3. **Check `3G′`:** Character with >64-tile frames (e.g., 64×64 / 96×64 sprite) AND custom limb attachment renders cleanly with zero VRAM corruption or OOB reads under `make check-asan`; inspect frames.

### Step 3H — Persistence, Lifecycle, Docs & Ship-Ready Example Mod (Gate 3)
1. **Save Persistence:** Move custom character unlocks and per-character time-record ID mappings out of `mod_data/characters.json` into the save system keyed by string ID (`"author.char"`), surviving mod disable/re-enable and load-order changes without corrupting `sa3.sav`.
2. **Lifecycle Safety:** Define and test starting the game without a mod whose character is referenced in save / time records or was the last selected leader or partner (clean documented fallback, no crash, save intact). Mods never change while the game runs (LUA_MOD_PLAN 0.0 rule 10).
3. **Upgrade Example Mod (`mods/example_mod`):** Turn `Bolt` (packaged cleanly, and verify loading as a self-contained `.zip`) into a shippable reference character with:
   - Own 4bpp/8bpp sheets, custom hurtbox/attackbox, portrait, wheel icon, HUD life icon, intro name tag, voices as ROM cue names or explicit silence (no authored audio; AUDIO_PLAN rule 11).
   - At least one Lua-defined player state move AND one reused vanilla move.
   - Custom interactions with default characters (e.g., `Bolt + Sonic` and `Sonic + Bolt` with custom tag action, team name, and pair-specific animation) defined inside `example_mod`'s own files.
4. **Update `docs/MODDING_LUA.md`:** Remove "(under revision)" from Section 12 and document the complete `sa3.sprites`, `sa3.characters`, `sa3.player_states`, and `interactions` APIs with signatures, units, defaults, error messages, and runnable snippets.
5. **Gate 3 Sign-Off:** Run the entire regression suite + all new checks `3A′`–`3H′` under `make check` and `make check-asan`, visually inspect all dumped frames, and update the status header in `LUA_MOD_PLAN.md`.

---

## 6. Quick Reference Commands for the Next Session

```bash
# Standard build & full regression suite
make -j8 && make check

# Sanitizer build & full regression suite (required for every step gate)
make asan -j8 && make check-asan

# Run a single check under ASan (e.g., API, SPRITES, CHARS, CHARSEL)
scripts/run_checks.sh ./sa3_asan.sdl CHARS CHARSEL

# Regenerate named player state table after editing scripts/player_state_names.json
python3 scripts/gen_player_states.py
```
