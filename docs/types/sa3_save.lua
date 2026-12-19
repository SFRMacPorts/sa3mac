---@meta
--- Sonic Advance 3 Lua Modding API — Unified Lua-Authoritative Save System (`sa3.save` / `sa3.save_store`).
--- Auto-checked against `data/lua/save/init.lua` by `scripts/check_luals_types.py`.
---
--- All save schemas, defaults, validation, completion, migration, ranking, and serialization live in
--- `data/lua/save/` -> `vanilla/save/`. Active saves are persisted as human-readable, hand-editable
--- `.lua` files (`<prefDir>/saves/<campaign>/slot_<N>.lua`) loaded inside an isolated pure-data VM.
--- Every method accepts both dot (`sa3.save.get(...)`) and colon (`save:get(...)`) call syntax.

-- ============================================================================
-- Save Sub-Types & Registration Definitions
-- ============================================================================

--- Current campaign bookmark returned by `sa3.save.get_bookmark()` / accepted by `set_bookmark()`.
---@class Sa3SaveBookmark
---@field chapter? string Active chapter ID (e.g. `"sa3"`).
---@field world? string Active world ID (e.g. `"route_99"`).
---@field hub? string Active hub ID (e.g. `"zone_1_hub"`).
---@field leader? string Last selected leader character string ID (e.g. `"sonic"`).
---@field partner? string Last selected partner character string ID (e.g. `"tails"`).

--- Per-stage completion & medal record returned by `sa3.save.get_stage()` / accepted by `set_stage()`.
---@class Sa3SaveStageInfo
---@field cleared? boolean Whether the stage has been cleared.
---@field medals? { gold?: boolean, silver?: boolean, bronze?: boolean } Earned medal flags.
---@field medal_bits? integer Bitmask (`1 = bronze`, `2 = silver`, `4 = gold`).
---@field best_time? integer Optional best clear time in frames.

--- A Time Attack record returned by `sa3.save:get_time_record` / accepted by `sa3.save:set_time_record`.
--- Canonical entries inside `sa3.save.get_time_records(stage_id)` store `{ time, leader, partner }`.
---@class Sa3SaveTimeRecord
---@field time integer Clear time in 60 Hz frames (`0..65535`; `36000` = 10:00.00 default).
---@field leader? string Persistent leader character string ID (canonical `get_time_records` format).
---@field partner? string|integer Persistent partner string ID or legacy roster index (`255` = empty).
---@field character? integer Legacy 16-bit roster index of the leader (`255` = empty, `nil` if mod absent).
---@field character_id? string Persistent string ID of the leader character (e.g. `"sonic"`, `"author.char"`).
---@field partner_id? string Persistent string ID of the partner character (or `nil` if none).

--- A VS record returned by `sa3.save:get_vs_record` / accepted by `sa3.save:set_vs_record`.
---@class Sa3SaveVsRecord
---@field player_id? integer Opponent player ID.
---@field name? integer[] Opponent name as a list of SA3 glyph codes (up to 6).
---@field wins? integer Win count (`0..255`).
---@field losses? integer Loss count (`0..255`).
---@field draws? integer Draw count (`0..255`).

--- Metadata passed as the 2nd argument to `save_load` / `save_write` and 1st argument to `save_delete`.
---@class Sa3SaveEventMeta
---@field campaign string Campaign ID (e.g. `"vanilla"`).
---@field slot integer 0-based save slot index.
---@field migrated? boolean Present on `save_load`: `true` if the slot was freshly migrated from legacy files.

--- Campaign save schema passed to `sa3.save.register_schema` / `sa3.save.overwrite_schema` (load-time only).
---@class Sa3SaveSchema
---@field version? integer Schema version integer (default `2`).
---@field defaults? fun(player_id: integer, campaign_id: string, slot: integer, base?: table): table Produces initial save data for a new game.
---@field validate? fun(data: table, campaign_id: string, slot: integer): table? Normalizes/repairs loaded data (must preserve unknown keys).
---@field complete? fun(data: table, keep_identity: boolean) Populates 100% completion fields on `data`.
---@field migrate? fun(data: table, from_version: integer, campaign_id: string, slot: integer): table? Upgrades older schema versions.

--- Custom save field definition passed to `sa3.save.register_field(key, def)` (load-time only).
---@class Sa3SaveFieldDef
---@field default? any|(fun(data: table): any) Default value (deep-copied) or factory function when key is absent.
---@field validate? fun(value: any, data: table): any Normalizer/validator applied on load and validation.
---@field on_complete? any|(fun(data: table): any) Value or factory applied when `save:complete()` runs.
---@field campaign? string Optional campaign ID filter; if omitted, applies to all campaigns.

--- Custom save serializer passed to `sa3.save.set_serializer(campaign_id, def)` (load-time only).
---@class Sa3SaveSerializer
---@field ext? string File extension matching `^%.[A-Za-z0-9][A-Za-z0-9_%-]*$` (max 12 chars; default `".lua"`).
---@field serialize fun(data: table): string Converts the sanitized save table into text written atomically to disk.
---@field deserialize fun(text: string): table? Parses on-disk text back into a Lua table (return `nil` on failure).

--- Scoped custom-data handle returned by `sa3.save.namespace([ns_id])`.
--- Keys are stored under `custom.<ns_id>.<key>` and preserved automatically even if the mod is later disabled.
---@class Sa3SaveNamespace
local Sa3SaveNamespace = {}

--- Read `custom.<ns_id>.<key>`, returning `default` if absent.
---@param key string
---@param default? any
---@return any
function Sa3SaveNamespace:get(key, default) end

--- Write `custom.<ns_id>.<key>` (sanitized pure-data copy; marks save dirty).
---@param key string
---@param value any
function Sa3SaveNamespace:set(key, value) end

--- Return `true` if `custom.<ns_id>.<key>` is non-`nil`.
---@param key string
---@return boolean
function Sa3SaveNamespace:has(key) end

--- Delete `custom.<ns_id>.<key>` (marks save dirty).
---@param key string
function Sa3SaveNamespace:delete(key) end

--- Return a shallow/sanitized table copy of all keys stored under `custom.<ns_id>`.
---@return table<string, any>
function Sa3SaveNamespace:all() end

-- ============================================================================
-- Unified Save API (`sa3.save` and `sa3.save_store`)
-- ============================================================================

---@class Sa3Save
---@field unlocked_characters integer Vanilla 5-bit unlocked characters mask (`0..31`, rw; mirrors `unlocked_characters` string list).
---@field unlocked_zones integer Highest unlocked vanilla zone count (`1..9`, rw).
---@field continue_zone integer Vanilla Continue zone index (`0..6`, rw; mirrors `continue_world`).
---@field collected_emeralds integer Vanilla 7-bit Chaos Emeralds mask (`0..0x7F`, rw; mirrors `collectibles.chaos_emeralds`).
---@field chaos_emeralds integer Read-only alias of `collected_emeralds` for hub/ending predicates.
---@field unlock_flags integer Global unlock flags bitmask (`0..7`: `1` = Sound Test / Final cleared, `2` = Extra Boss, `4` = Boss TA, rw).
---@field story_flags integer Story progression bitmask (`0x0031` bits, rw).
---@field lives integer Saved life count (`0..255`, rw).
---@field difficulty integer Saved difficulty (`0` = Normal, `1` = Easy, rw; syncs `gStageData.difficulty`).
---@field language integer Saved language index (`0..5`, rw; also accepts string locale codes on write).
---@field language_id string Saved string language code (e.g. `"en"`, `"jp"`, `"pt_br"`, rw).
---@field time_limit_disabled boolean Whether the 10-minute stage timer limit is disabled (rw).
---@field player_id integer Saved player ID (read-only).
---@field vs_wins integer Total VS wins (`0..255`, rw).
---@field vs_losses integer Total VS losses (`0..255`, rw).
---@field vs_draws integer Total VS draws (`0..255`, rw).
---@field jump_button integer Saved GBA jump button bitmask (read-only).
---@field attack_button integer Saved GBA attack button bitmask (read-only).
---@field trick_button integer Saved GBA trick/tag button bitmask (read-only).
---@field unlocked_stages integer[] Read-only 1-based snapshot array (`[1..9]`) of vanilla cleared stage bitmasks (for hub predicates).
---@field special_keys integer[] Read-only 1-based snapshot array (`[1..7]`) of vanilla zone Special Key counts (for hub predicates).
local Sa3Save = {}

-- ---- Slots, Campaigns & Persistence ----

--- Return the active campaign ID (e.g. `"vanilla"`).
---@return string
function Sa3Save:campaign() end

--- Alias for `campaign()`. Return the active campaign ID.
---@return string
function Sa3Save:campaign_id() end

--- Return the active 0-based save slot index.
---@return integer
function Sa3Save:slot() end

--- Return both the active campaign ID and 0-based slot index.
---@return string campaign_id
---@return integer slot
function Sa3Save:current_campaign() end

--- Switch the active save to `(campaign_id, slot)` and load it (or initialize defaults if empty).
--- Writes the previous slot first if dirty.
---@param campaign_id string
---@param slot? integer 0-based slot index (default `0`).
---@return boolean loaded `true` if an existing save file was loaded from disk.
function Sa3Save:select(campaign_id, slot) end

--- Alias for `select(campaign_id, slot)`.
---@param campaign_id string
---@param slot? integer
---@return boolean
function Sa3Save:select_campaign(campaign_id, slot) end

--- Check whether a save file exists on disk for `(campaign_id, slot)` (defaults to active campaign/slot).
--- For vanilla slot 0, also returns `true` if a legacy `sa3.sav` or `slot_0.json` exists ready to migrate.
---@param campaign_id? string
---@param slot? integer
---@return boolean
function Sa3Save:exists(campaign_id, slot) end

--- List all campaign directories currently present under `<prefDir>/saves/`.
---@return string[]
function Sa3Save:list_campaigns() end

--- List all existing 0-based slot indices for `campaign_id` (defaults to active campaign).
---@param campaign_id? string
---@return integer[]
function Sa3Save:list_slots(campaign_id) end

--- Reload the active campaign/slot from disk (performing one-time legacy migration if needed).
--- Fires `save_load` hooks on success.
---@return boolean loaded `true` if loaded from disk or migrated, `false` if initialized to defaults.
function Sa3Save:load() end

--- Validate and atomically persist the active save to `<prefDir>/saves/<campaign>/slot_<N>.lua`.
--- Fires `save_write` hooks before serializing.
---@return boolean ok
function Sa3Save:save() end

--- Alias for `save()`. Atomically persist the active save to disk.
---@return boolean ok
function Sa3Save:write() end

--- Return `true` if the active save (or its C `ACTIVE_SAVE_PTR` mirror) has unsaved modifications.
---@return boolean
function Sa3Save:is_dirty() end

--- Reset the save to campaign schema defaults, run `new_game` hooks, and sync the C mirror.
---@param player_id? integer Optional player ID to keep/assign (default `0`).
function Sa3Save:reset(player_id) end

--- Alias for `reset(player_id)`. Start a fresh save in-memory and fire `new_game` hooks.
---@param player_id? integer
function Sa3Save:new_game(player_id) end

--- Permanently delete the save file on disk for `(campaign_id, slot)` (defaults to active) and fire `save_delete`.
--- Does not touch other slots or campaigns.
---@param campaign_id? string
---@param slot? integer
---@return boolean removed
function Sa3Save:delete_slot(campaign_id, slot) end

--- Mark the save as 100% completed (vanilla & enabled custom characters, worlds, stages, medals, Chao,
--- Special Keys, campaign collectibles, unlock flags, and registered custom fields with `on_complete`).
---@param keep_identity? boolean Preserve player ID, name, language, buttons, and records (default `true`).
function Sa3Save:complete(keep_identity) end

--- Return a sanitized deep copy of the entire canonical Lua save table (safe to inspect or log).
---@return table
function Sa3Save:data() end

--- Explicitly trigger one-time non-destructive migration from legacy `sa3.sav` / `sa3.modsave.json` /
--- `mod_data/characters.json` / `slot_<N>.json` into the active `.lua` save.
---@return boolean migrated `true` if legacy data was imported.
function Sa3Save:migrate_legacy() end

-- ---- Arbitrary Mod Data, Namespaces, Flags & Options ----

--- Read a custom value by dot-separated path under `custom` (e.g. `"my_mod.points"` or `"score"`).
--- Returns `default` if absent.
---@param key string Dot-separated key path.
---@param default? any Fallback value when key is `nil`.
---@return any
function Sa3Save:get(key, default) end

--- Write a pure-data value (boolean, number, string, or nested plain tables) at dot-separated `custom.<key>`.
--- Rejects functions, userdata, cycles, `NaN`/`Inf`, and depth > 32. Passing `nil` removes the key.
---@param key string Dot-separated key path.
---@param value any
function Sa3Save:set(key, value) end

--- Return `true` if `custom.<key>` exists (is non-`nil`).
---@param key string Dot-separated key path.
---@return boolean
function Sa3Save:has(key) end

--- Remove `custom.<key>` (equivalent to `set(key, nil)`).
---@param key string Dot-separated key path.
function Sa3Save:delete_key(key) end

--- Alias for `delete_key(key)`. Remove `custom.<key>`.
---@param key string Dot-separated key path.
function Sa3Save:delete(key) end

--- Return a scoped `Sa3SaveNamespace` helper rooted at `custom.<ns_id>` (defaults to `sa3.mod_id`).
---@param ns_id? string Optional namespace prefix (default: calling mod's `sa3.mod_id`).
---@return Sa3SaveNamespace
function Sa3Save:namespace(ns_id) end

--- Read a named story/progression flag from `flags[key]` (returns `default` when absent).
---@param key string
---@param default? any
---@return any
function Sa3Save:get_flag(key, default) end

--- Set a named story/progression flag in `flags[key]` (defaults to `true`; `nil` clears).
---@param key string
---@param value? any
function Sa3Save:set_flag(key, value) end

--- Read an option value from `options[key]` (e.g. `"difficulty"`, `"language"`, or custom mod option).
---@param key string
---@param default? any
---@return any
function Sa3Save:get_option(key, default) end

--- Set an option value in `options[key]` (supports both vanilla options and arbitrary custom mod options).
---@param key string
---@param value any
function Sa3Save:set_option(key, value) end

-- ---- Bookmarks, Progression, Collectibles & Records (String-Keyed) ----

--- Return a copy of the active campaign bookmark (`chapter`, `world`, `hub`, `leader`, `partner`).
---@return Sa3SaveBookmark
function Sa3Save:get_bookmark() end

--- Merge fields into the active campaign bookmark (only keys present in `tbl` are updated).
---@param tbl Sa3SaveBookmark
function Sa3Save:set_bookmark(tbl) end

--- Check whether character `char_id` (e.g. `"sonic"`, `"knuckles"`, `"author.shadow"`) is unlocked in this save.
---@param char_id string
---@return boolean
function Sa3Save:is_unlocked(char_id) end

--- Unlock or lock character `char_id` in this save (syncs both vanilla bitmask and runtime roster state).
---@param char_id string
---@param on? boolean Default `true`.
function Sa3Save:set_unlocked(char_id, on) end

--- Return a list of all unlocked character string IDs in this save (including disabled mod IDs).
---@return string[]
function Sa3Save:list_unlocked() end

--- Check whether world `world_id` (string ID like `"route_99"` or legacy zone index `0..8`) is unlocked.
---@param world_id string|integer
---@return boolean
function Sa3Save:is_world_unlocked(world_id) end

--- Unlock or lock world `world_id` (updates `unlocked_zones` automatically for vanilla worlds).
---@param world_id string|integer
---@param on? boolean Default `true`.
function Sa3Save:set_world_unlocked(world_id, on) end

--- Return a list of all unlocked world string IDs in this save.
---@return string[]
function Sa3Save:list_unlocked_worlds() end

--- Return the stage progress table (`cleared`, `medals`, `medal_bits`, custom fields) for `stage_id`, or `nil`.
---@param stage_id string Stage ID (e.g. `"route_99.act_1"`).
---@return Sa3SaveStageInfo?
function Sa3Save:get_stage(stage_id) end

--- Set or clear (`nil`) the stage progress table for `stage_id`.
---@param stage_id string Stage ID (e.g. `"route_99.act_1"`).
---@param info Sa3SaveStageInfo?
function Sa3Save:set_stage(stage_id, info) end

--- Read a collectible entry from `collectibles[ns][key]`.
--- Supports built-in namespaces (`"chao"`, `"special_keys"`, `"chaos_emeralds"` / `"sa3.emeralds"`)
--- and any arbitrary campaign/mod collectible namespace (e.g. `"sol_emeralds"`, `"red_star_rings"`).
---@param ns string Collectible namespace.
---@param key string Collectible key (for `"chao"`, accepts `"<world_id>:<index>"` -> bool or `"<world_id>"` -> bitmask).
---@return any
function Sa3Save:get_collectible(ns, key) end

--- Write a collectible entry in `collectibles[ns][key]`.
--- For `"chao"`, accepts `"<world>:<idx>", bool` OR `"<world>", bitmask_or_table`.
---@param ns string Collectible namespace.
---@param key string Collectible key.
---@param value any
function Sa3Save:set_collectible(ns, key, value) end

--- Return a deep copy of all entries under collectible namespace `ns` (empty table if unset).
---@param ns string Collectible namespace.
---@return table<string, any>
function Sa3Save:list_collectibles(ns) end

--- Return the total number of collected Chao in `world_or_zone` (accepts world string ID or vanilla zone `0..6`).
---@param world_or_zone string|integer
---@return integer
function Sa3Save:get_chao_count(world_or_zone) end

--- Return the ranked Time Attack records list for `stage_id` (e.g. `"route_99.act_1"`).
---@param stage_id string
---@return Sa3SaveTimeRecord[]
function Sa3Save:get_time_records(stage_id) end

--- Replace or clear (`nil`) the Time Attack records list for `stage_id`.
---@param stage_id string
---@param list Sa3SaveTimeRecord[]?
function Sa3Save:set_time_records(stage_id, list) end

--- Rank-insert a Time Attack clear into `stage_id` (ascending by `time_frames`, top 5).
--- Returns the 1-based rank (`1..5`) if placed, or `nil` if slower than existing top 5.
---@param stage_id string
---@param time_frames integer Clear time in 60 Hz frames.
---@param leader_id string Leader character string ID.
---@param partner_id? string Partner character string ID (default `""`).
---@return integer? rank
function Sa3Save:insert_time_record(stage_id, time_frames, leader_id, partner_id) end

-- ---- Vanilla Numeric Compatibility Helpers ----

--- Get Time Attack record for vanilla `(zone, act, rank)`.
---@param zone integer Vanilla zone index (`0..6`).
---@param act integer Act index (`0..3`: Act 1, Act 2, Act 3, Boss).
---@param rank? integer 1-based rank (`1..5`, default `1`).
---@return Sa3SaveTimeRecord
function Sa3Save:get_time_record(zone, act, rank) end

--- Update Time Attack record at vanilla `(zone, act, rank)` (missing keys preserve existing values).
---@param zone integer Vanilla zone index (`0..6`).
---@param act integer Act index (`0..3`).
---@param rank integer 1-based rank (`1..5`).
---@param record Sa3SaveTimeRecord
function Sa3Save:set_time_record(zone, act, rank, record) end

--- Get collected Chao bitmask (`0..0x3FF`) for vanilla `zone` (`0..6`).
---@param zone integer
---@return integer
function Sa3Save:get_chao(zone) end

--- Set collected Chao bitmask (`0..0x3FF`) for vanilla `zone` (`0..6`) while preserving custom Chao indices >= 10.
---@param zone integer
---@param bits integer
function Sa3Save:set_chao(zone, bits) end

--- Get Special Keys count (`0..255`) for vanilla `zone` (`0..6`).
---@param zone integer
---@return integer
function Sa3Save:get_special_keys(zone) end

--- Set Special Keys count (`0..255`) for vanilla `zone` (`0..6`).
---@param zone integer
---@param count integer
function Sa3Save:set_special_keys(zone, count) end

--- Get cleared stage bitmask (`0..0x7F`) for vanilla `zone` (`0..8`).
---@param zone integer
---@return integer
function Sa3Save:get_stage_bits(zone) end

--- Set cleared stage bitmask (`0..0x7F`) for vanilla `zone` (`0..8`).
---@param zone integer
---@param bits integer
function Sa3Save:set_stage_bits(zone, bits) end

--- Get earned medal bitmask (`0..7`) for vanilla `(zone, act)` (`zone 0..8`, `act 0..3`).
---@param zone integer
---@param act integer
---@return integer
function Sa3Save:get_medals(zone, act) end

--- Set earned medal bitmask (`0..7`) for vanilla `(zone, act)` (`zone 0..8`, `act 0..3`).
---@param zone integer
---@param act integer
---@param bits integer
function Sa3Save:set_medals(zone, act, bits) end

--- Get the saved player name as a list of SA3 glyph codes (up to 6 entries; empty when unset).
---@return integer[]
function Sa3Save:get_name() end

--- Set the saved player name from a list of SA3 glyph codes (up to 6 entries).
---@param codes integer[]
function Sa3Save:set_name(codes) end

--- Get VS record at `slot` (`1..10`), or `nil` if the slot is empty.
---@param slot integer
---@return Sa3SaveVsRecord?
function Sa3Save:get_vs_record(slot) end

--- Update or clear (`nil`) VS record at `slot` (`1..10`).
---@param slot integer
---@param record Sa3SaveVsRecord?
function Sa3Save:set_vs_record(slot, record) end

--- Get the saved difficulty setting (`0` = Normal, `1` = Easy).
---@return integer
function Sa3Save:get_difficulty() end

--- Set the saved difficulty setting (`0` = Normal, `1` = Easy; syncs active stage difficulty).
---@param difficulty integer
function Sa3Save:set_difficulty(difficulty) end

--- Get the saved language index (`0..5`).
---@return integer
function Sa3Save:get_language() end

--- Set the saved language index (`0..5`) or string locale code (e.g. `"pt_br"`).
---@param language integer|string
function Sa3Save:set_language(language) end

--- Get the saved string language code (e.g. `"en"`, `"jp"`, `"pt_br"`).
---@return string
function Sa3Save:get_language_id() end

--- Set the active language by string code (persists `language_id` and syncs clamped `language` fallback slot `0..5`).
---@param code string
function Sa3Save:set_language_id(code) end

-- ---- Load-Time Mod Extensibility & Lifecycle Hooks ----

--- Register a full custom save schema for `campaign_id` (load-time only).
---@param campaign_id string
---@param def Sa3SaveSchema
function Sa3Save:register_schema(campaign_id, def) end

--- Extend/chain onto an existing campaign schema (such as `"vanilla"`) with additional defaults,
--- validation, completion, or migration logic (load-time only).
---@param campaign_id string
---@param changes Sa3SaveSchema
function Sa3Save:overwrite_schema(campaign_id, changes) end

--- Register a typed custom save field under `custom.<key>` with automatic defaults, validation,
--- and optional `on_complete` behavior (load-time only).
---@param key string Dot-separated key path under `custom`.
---@param def Sa3SaveFieldDef
function Sa3Save:register_field(key, def) end

--- Override the on-disk text serializer/deserializer for `campaign_id` (load-time only).
---@param campaign_id string
---@param def Sa3SaveSerializer
function Sa3Save:set_serializer(campaign_id, def) end

--- Shortcut for `sa3.on("boot_save", fn)`. Runs when a save is loaded at boot.
--- Return `true` if `fn(save)` modified `save`.
---@param fn fun(save: Sa3Save): boolean?
function Sa3Save:on_boot(fn) end

--- Shortcut for `sa3.on("new_game", fn)`. Runs when a fresh save is initialized.
---@param fn fun(save: Sa3Save)
function Sa3Save:on_new_game(fn) end

--- Shortcut for `sa3.on("save_load", fn)`. Runs after a save slot is loaded or migrated.
---@param fn fun(save: Sa3Save, meta: Sa3SaveEventMeta)
function Sa3Save:on_load(fn) end

--- Shortcut for `sa3.on("save_write", fn)`. Runs right before a save slot is serialized to disk.
---@param fn fun(save: Sa3Save, meta: Sa3SaveEventMeta)
function Sa3Save:on_save(fn) end

--- Shortcut for `sa3.on("save_delete", fn)`. Runs when a save slot is deleted.
---@param fn fun(meta: Sa3SaveEventMeta)
function Sa3Save:on_delete(fn) end

--- Unified alias for `Sa3Save`: `sa3.save_store` points to the exact same Lua-authoritative save engine as `sa3.save`.
---@class Sa3SaveStore : Sa3Save
local Sa3SaveStore = {}
