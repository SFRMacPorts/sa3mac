-- Unified Lua-Authoritative Save System (`data/lua/save/init.lua`).
--
-- Receives the private sandboxed C I/O & mirror bridge as its chunk argument
-- (`local io_bridge = ...`); `io_bridge` is never exposed on `_G` or `sa3`.
-- Returns `{ bridge = ... }` to `ModSave_LoadRuntime()` in C.

local io_bridge = ...
if type(io_bridge) ~= "table" then
    error("save/init.lua must be loaded by ModSave_LoadRuntime", 0)
end

local serializer = require("save.serializer")
local schema = require("save.schema")
local migrate = require("save.migrate")
local mirror = require("save.vanilla_mirror")

local DEFAULT_CAMPAIGN = "vanilla"
local DEFAULT_SLOT = 0
local CHARACTER_VOID = 255

-- Registered campaign schemas & custom serializers (load-time only, Rule 10)
local schemas = {}
local field_defs = {}
local serializers = {}

-- Default vanilla schema registered through the exact same path mods use (Rule 13)
local DEFAULT_SCHEMA = {
    version = schema.SCHEMA_VERSION,
    defaults = function(player_id, campaign_id, slot)
        return schema.defaults(player_id, campaign_id, slot)
    end,
    validate = function(data, campaign_id, slot)
        return schema.validate(data, campaign_id, slot)
    end,
    complete = function(data, keep_identity)
        return schema.complete(data, keep_identity)
    end,
}
schemas[DEFAULT_CAMPAIGN] = DEFAULT_SCHEMA

-- Active save instance (live singleton for `sa3.save` / `sa3.save_store`)
local active = {
    id = 0, -- 0 = active save backed by ACTIVE_SAVE_PTR
    campaign = DEFAULT_CAMPAIGN,
    slot = DEFAULT_SLOT,
    data = schema.defaults(0, DEFAULT_CAMPAIGN, DEFAULT_SLOT),
    dirty = false,
    loaded = false,
    existed = false,
    is_temp = false,
}

-- Temporary isolated save instances keyed by positive integer ID (e.g. `SaveGame_FillNewGameDefaults(&saveTest)`)
local temp_instances = {}
local next_temp_id = 1

local function get_instance(inst_id)
    if inst_id == nil or inst_id == 0 then
        return active
    end
    return temp_instances[inst_id]
end

local function clamp_int(v, lo, hi)
    local n = tonumber(v)
    if n == nil or n ~= n then
        error("expected a number", 0)
    end
    n = math.floor(n)
    if n < lo then return lo end
    if n > hi then return hi end
    return n
end

local function require_loading(fn_name)
    if not io_bridge.is_loading_mods() then
        error(fn_name .. ": can only be called while content loads (before the game starts)", 0)
    end
end

local function get_schema(campaign_id)
    return schemas[campaign_id] or schemas[DEFAULT_CAMPAIGN]
end

local function get_serializer(campaign_id)
    local custom = serializers[campaign_id]
    if custom ~= nil then
        return custom
    end
    return {
        ext = ".lua",
        serialize = function(data)
            return serializer.serialize(data)
        end,
        deserialize = function(text, chunk_name)
            return serializer.deserialize(io_bridge, text, chunk_name)
        end,
    }
end

local function split_path(key)
    if type(key) ~= "string" or key == "" then
        error("save key must be a non-empty string", 0)
    end
    local parts = {}
    for seg in key:gmatch("[^%.]+") do
        parts[#parts + 1] = seg
    end
    if #parts == 0 then
        error("save key must be a non-empty string", 0)
    end
    return parts
end

local function set_nested(root, key, val)
    if not key:find(".", 1, true) then
        root[key] = val
        return
    end
    local parts = split_path(key)
    local cur = root
    for i = 1, #parts - 1 do
        local seg = parts[i]
        if type(cur[seg]) ~= "table" then
            if val == nil then
                return
            end
            cur[seg] = {}
        end
        cur = cur[seg]
    end
    cur[parts[#parts]] = val
end

local function get_nested(root, key)
    if type(root) ~= "table" then
        return nil
    end
    -- Direct flat key match takes priority (supports keys like "gate6.mid_scene_seen" if stored flat)
    if root[key] ~= nil then
        return root[key]
    end
    if not key:find(".", 1, true) then
        return nil
    end
    local parts = split_path(key)
    local cur = root
    for i = 1, #parts do
        if type(cur) ~= "table" then
            return nil
        end
        cur = cur[parts[i]]
    end
    return cur
end

local function apply_registered_fields_defaults(data, campaign_id)
    for key, def in pairs(field_defs) do
        if def.campaign == nil or def.campaign == campaign_id then
            if get_nested(data.custom, key) == nil then
                local val = def.default
                if type(val) == "function" then
                    val = val(data)
                end
                if val ~= nil then
                    set_nested(data.custom, key, serializer.sanitize_copy(val))
                end
            end
        end
    end
end

local function apply_registered_fields_validate(data, campaign_id)
    for key, def in pairs(field_defs) do
        if def.campaign == nil or def.campaign == campaign_id then
            local cur = get_nested(data.custom, key)
            if cur == nil and def.default ~= nil then
                local val = def.default
                if type(val) == "function" then
                    val = val(data)
                end
                if val ~= nil then
                    cur = serializer.sanitize_copy(val)
                    set_nested(data.custom, key, cur)
                end
            end
            if type(def.validate) == "function" and cur ~= nil then
                local ok, res = pcall(def.validate, cur, data)
                if ok and res ~= nil then
                    set_nested(data.custom, key, serializer.sanitize_copy(res))
                end
            end
        end
    end
end

local function apply_registered_fields_complete(data, campaign_id)
    for key, def in pairs(field_defs) do
        if def.campaign == nil or def.campaign == campaign_id then
            if def.on_complete ~= nil then
                local val = def.on_complete
                if type(val) == "function" then
                    local ok, res = pcall(val, data)
                    if ok and res ~= nil then
                        set_nested(data.custom, key, serializer.sanitize_copy(res))
                    end
                else
                    set_nested(data.custom, key, serializer.sanitize_copy(val))
                end
            end
        end
    end
end

local function validate_instance(inst)
    local sc = get_schema(inst.campaign)
    local d = schema.validate(inst.data, inst.campaign, inst.slot)
    if sc ~= nil and sc ~= DEFAULT_SCHEMA and type(sc.validate) == "function" then
        local ok, res = pcall(sc.validate, d, inst.campaign, inst.slot)
        if ok and type(res) == "table" then
            d = res
        end
    end
    apply_registered_fields_validate(d, inst.campaign)
    inst.data = d
end

local function sync_instance_to_c(inst)
    local flat = mirror.to_c_table(inst.data)
    io_bridge.write_c_mirror(inst.id, flat)
    if not inst.is_temp then
        io_bridge.sync_char_unlocks(inst.data.unlocked_characters)
        if io_bridge.sync_language then
            io_bridge.sync_language(inst.data.options.language_id or "en", inst.data.options.language or 1)
        end
    end
end

local function sync_c_delta_into_active()
    if not active.loaded then
        return false
    end
    local delta = io_bridge.sync_c_delta()
    if delta ~= nil then
        if mirror.apply_c_delta(active.data, delta) then
            active.dirty = true
            -- Re-sync baseline so subsequent reads do not re-apply the same delta
            sync_instance_to_c(active)
            return true
        end
    end
    return false
end

local function ensure_synced_read(inst)
    if not inst.is_temp then
        sync_c_delta_into_active()
    end
end

local function mark_dirty_and_project(inst)
    inst.dirty = true
    sync_instance_to_c(inst)
end

local function build_defaults(campaign_id, slot, player_id)
    local sc = get_schema(campaign_id)
    local d = schema.defaults(player_id or 0, campaign_id, slot)
    if sc ~= nil and sc ~= DEFAULT_SCHEMA and type(sc.defaults) == "function" then
        local ok, custom_d = pcall(sc.defaults, player_id or 0, campaign_id, slot)
        if ok and type(custom_d) == "table" then
            for k, v in pairs(custom_d) do
                d[k] = v
            end
        end
    end
    apply_registered_fields_defaults(d, campaign_id)
    d = schema.validate(d, campaign_id, slot)
    if sc ~= nil and sc ~= DEFAULT_SCHEMA and type(sc.validate) == "function" then
        local ok, res = pcall(sc.validate, d, campaign_id, slot)
        if ok and type(res) == "table" then
            d = res
        end
    end
    apply_registered_fields_validate(d, campaign_id)
    return d
end

local function load_instance_from_disk(inst, fire_load_event)
    local ser = get_serializer(inst.campaign)
    local ext = ser.ext or ".lua"
    local text = io_bridge.read_file(inst.campaign, inst.slot, ext)
    local existed = false
    local migrated = false

    if type(text) == "string" and #text > 0 then
        local chunk_name = string.format("saves/%s/slot_%d%s", inst.campaign, inst.slot, ext)
        local ok_call, parsed, parse_err = pcall(ser.deserialize, text, chunk_name)
        if ok_call and type(parsed) == "table" then
            -- Run schema migration if file version < schema version
            local sc = get_schema(inst.campaign)
            local from_ver = tonumber(parsed.version) or 1
            if sc ~= nil and type(sc.migrate) == "function" and from_ver < (sc.version or schema.SCHEMA_VERSION) then
                local mok, mres = pcall(sc.migrate, parsed, from_ver)
                if mok and type(mres) == "table" then
                    parsed = mres
                end
            end
            inst.data = parsed
            existed = true
        else
            io_bridge.log_error(string.format(
                "failed to load %s (%s); preserving file and falling back to defaults",
                chunk_name, tostring(parse_err or parsed or "invalid save data")))
            inst.data = build_defaults(inst.campaign, inst.slot, 0)
            existed = false
        end
    else
        -- One-time non-destructive migration from legacy formats
        local mig_data, did_migrate = migrate.try_migrate(io_bridge, inst.campaign, inst.slot)
        if did_migrate and mig_data ~= nil then
            inst.data = mig_data
            existed = true
            migrated = true
        else
            inst.data = build_defaults(inst.campaign, inst.slot, 0)
            existed = false
        end
    end

    validate_instance(inst)
    inst.loaded = true
    inst.existed = existed
    inst.dirty = migrated -- persist migrated .lua file on next save or immediately below
    sync_instance_to_c(inst)

    if migrated then
        -- Persist one-time migrated Lua save immediately (leaving legacy files untouched)
        local ok_ser, out_text = pcall(ser.serialize, inst.data)
        if ok_ser and type(out_text) == "string" then
            if io_bridge.write_file(inst.campaign, inst.slot, ext, out_text) then
                inst.dirty = false
            end
        end
    end

    if fire_load_event and not inst.is_temp then
        io_bridge.fire_event("save_load", inst.id, {
            campaign = inst.campaign,
            slot = inst.slot,
            existed = existed,
            migrated = migrated,
        })
        validate_instance(inst)
        sync_instance_to_c(inst)
    end
    return existed
end

local function save_instance_to_disk(inst)
    if inst.is_temp then
        error("only the active save (sa3.save) can be written to disk", 0)
    end
    sync_c_delta_into_active()
    validate_instance(inst)

    io_bridge.fire_event("save_write", inst.id, {
        campaign = inst.campaign,
        slot = inst.slot,
    })
    validate_instance(inst)

    local ser = get_serializer(inst.campaign)
    local ext = ser.ext or ".lua"
    local ok_ser, text = pcall(ser.serialize, inst.data)
    if not ok_ser or type(text) ~= "string" then
        io_bridge.log_error("save serialize failed: " .. tostring(text))
        return false
    end

    local wrote = io_bridge.write_file(inst.campaign, inst.slot, ext, text)
    if wrote then
        inst.dirty = false
        inst.existed = true
        sync_instance_to_c(inst)
    end
    return wrote
end

local function check_zone(zone, count)
    local z = tonumber(zone)
    if z == nil or z ~= math.floor(z) or z < 0 or z >= count then
        error(string.format("zone index %s out of range (0..%d)", tostring(zone), count - 1), 0)
    end
    return z
end

local function check_record_index(zone, act, rank)
    local z = tonumber(zone)
    local a = tonumber(act)
    local r = tonumber(rank)
    if z == nil or z ~= math.floor(z) or z < 0 or z >= 7 then
        error("zone out of range (0..6)", 0)
    end
    if a == nil or a ~= math.floor(a) or a < 0 or a >= 4 then
        error("act must be 0..3 (Act 1, 2, 3, Boss)", 0)
    end
    if r == nil or r ~= math.floor(r) or r < 1 or r > schema.MAX_TIME_RECORDS then
        error("rank must be 1..5", 0)
    end
    return z, a, r
end

local function resolve_char_id_arg(val, allow_none)
    if val == nil then
        return nil
    end
    if type(val) == "string" then
        return val
    end
    local n = tonumber(val)
    if n == nil or n ~= math.floor(n) then
        error("character must be 0..roster_count-1, 255 (empty), or a character string ID", 0)
    end
    if allow_none and n == CHARACTER_VOID then
        return ""
    end
    local count = io_bridge.char_count()
    if n < 0 or n >= count then
        error("character must be 0..roster_count-1, 255 (empty), or a character string ID", 0)
    end
    return io_bridge.char_id_from_index(n) or ""
end

local function slot_exists_on_disk(campaign_id, slot)
    local ser = get_serializer(campaign_id)
    if io_bridge.exists(campaign_id, slot, ser.ext or ".lua") then
        return true
    end
    if io_bridge.read_legacy_json("store", campaign_id, slot) ~= nil then
        return true
    end
    if campaign_id == DEFAULT_CAMPAIGN and slot == DEFAULT_SLOT then
        if io_bridge.has_legacy_gba() then
            return true
        end
    end
    return false
end

-- ============================================================================
-- Unified Public Methods (exposed on `sa3.save` and `sa3.save_store`)
-- Every method supports BOTH `sa3.save.fn(...)` and `sa3.save:fn(...)`!
-- ============================================================================

local METHODS = {}

function METHODS.campaign(inst)
    return inst.campaign
end

function METHODS.campaign_id(inst)
    return inst.campaign
end

function METHODS.slot(inst)
    return inst.slot
end

function METHODS.current_campaign(inst)
    return inst.campaign, inst.slot
end

function METHODS.select(inst, campaign_id, slot)
    io_bridge.deny_in_audio_scope("sa3.save.select")
    if inst.is_temp then
        error("sa3.save.select cannot be called on a temporary save handle", 0)
    end
    if type(campaign_id) ~= "string" or campaign_id == "" then
        error("sa3.save.select: campaign_id must be a non-empty string", 0)
    end
    local s = math.floor(tonumber(slot) or 0)
    if s < 0 then s = 0 end
    inst.campaign = campaign_id
    inst.slot = s
    return load_instance_from_disk(inst, true)
end
METHODS.select_campaign = METHODS.select

function METHODS.exists(inst, campaign_id, slot)
    local cid = (type(campaign_id) == "string" and campaign_id ~= "") and campaign_id or inst.campaign
    local s = (slot ~= nil) and math.floor(tonumber(slot) or 0) or inst.slot
    if s < 0 then s = 0 end
    return slot_exists_on_disk(cid, s)
end

function METHODS.list_campaigns()
    return io_bridge.list_campaigns()
end

function METHODS.list_slots(inst, campaign_id)
    local cid = (type(campaign_id) == "string" and campaign_id ~= "") and campaign_id or inst.campaign
    local ser = get_serializer(cid)
    return io_bridge.list_slots(cid, ser.ext or ".lua")
end

function METHODS.load(inst)
    if inst.is_temp then
        error("sa3.save.load cannot be called on a temporary save handle", 0)
    end
    return load_instance_from_disk(inst, true)
end

function METHODS.save(inst)
    io_bridge.deny_in_audio_scope("sa3.save.save")
    return save_instance_to_disk(inst)
end
METHODS.write = METHODS.save

function METHODS.is_dirty(inst)
    if not inst.is_temp then
        sync_c_delta_into_active()
    end
    return inst.dirty == true
end

function METHODS.reset(inst, player_id)
    io_bridge.deny_in_audio_scope("sa3.save.reset")
    local pid = (player_id ~= nil) and math.floor(tonumber(player_id) or 0) or 0
    inst.data = build_defaults(inst.campaign, inst.slot, pid)
    inst.loaded = true
    inst.dirty = true
    sync_instance_to_c(inst)
    io_bridge.fire_event("new_game", inst.id)
    validate_instance(inst)
    sync_instance_to_c(inst)
    return true
end
METHODS.new_game = METHODS.reset

function METHODS.delete_slot(inst, campaign_id, slot)
    io_bridge.deny_in_audio_scope("sa3.save.delete_slot")
    local cid = (type(campaign_id) == "string" and campaign_id ~= "") and campaign_id or inst.campaign
    local s = (slot ~= nil) and math.floor(tonumber(slot) or 0) or inst.slot
    if s < 0 then s = 0 end
    local ser = get_serializer(cid)
    local removed = io_bridge.remove_file(cid, s, ser.ext or ".lua")
    io_bridge.fire_event("save_delete", nil, { campaign = cid, slot = s })
    if not inst.is_temp and cid == inst.campaign and s == inst.slot then
        inst.data = build_defaults(cid, s, 0)
        inst.loaded = true
        inst.existed = false
        inst.dirty = true
        sync_instance_to_c(inst)
    end
    return removed
end

function METHODS.complete(inst, keep_identity)
    io_bridge.deny_in_audio_scope("sa3.save.complete")
    ensure_synced_read(inst)
    if keep_identity == nil then
        keep_identity = true
    end
    local sc = get_schema(inst.campaign)
    if sc ~= nil and type(sc.complete) == "function" then
        sc.complete(inst.data, keep_identity)
    else
        schema.complete(inst.data, keep_identity)
    end
    apply_registered_fields_complete(inst.data, inst.campaign)
    validate_instance(inst)
    mark_dirty_and_project(inst)
end

function METHODS.data(inst)
    ensure_synced_read(inst)
    return serializer.sanitize_copy(inst.data)
end

function METHODS.migrate_legacy(inst)
    io_bridge.deny_in_audio_scope("sa3.save.migrate_legacy")
    if inst.is_temp then
        return false
    end
    local mig_data, did_migrate = migrate.try_migrate(io_bridge, inst.campaign, inst.slot)
    if not did_migrate or mig_data == nil then
        return false
    end
    inst.data = mig_data
    validate_instance(inst)
    inst.dirty = true
    sync_instance_to_c(inst)
    return true
end

-- ---- Arbitrary custom data & namespaces ----

function METHODS.get(inst, key, default)
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.get: key must be a non-empty string", 0)
    end
    local v = get_nested(inst.data.custom, key)
    if v == nil then
        v = get_nested(inst.data.flags, key)
    end
    if v == nil then
        return default
    end
    return serializer.sanitize_copy(v)
end

function METHODS.set(inst, key, value)
    io_bridge.deny_in_audio_scope("sa3.save.set")
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.set: key must be a non-empty string", 0)
    end
    local clean = (value ~= nil) and serializer.sanitize_copy(value) or nil
    set_nested(inst.data.custom, key, clean)
    inst.dirty = true
end

function METHODS.has(inst, key)
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        return false
    end
    return get_nested(inst.data.custom, key) ~= nil or get_nested(inst.data.flags, key) ~= nil
end

function METHODS.delete_key(inst, key)
    io_bridge.deny_in_audio_scope("sa3.save.delete_key")
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.delete_key: key must be a non-empty string", 0)
    end
    if inst.data.custom[key] ~= nil then
        inst.data.custom[key] = nil
    else
        set_nested(inst.data.custom, key, nil)
    end
    if inst.data.flags[key] ~= nil then
        inst.data.flags[key] = nil
    end
    inst.dirty = true
end
METHODS.delete = METHODS.delete_key

function METHODS.namespace(inst, ns_id)
    local prefix = ns_id
    if prefix == nil or prefix == "" then
        prefix = io_bridge.current_mod_id()
    end
    if type(prefix) ~= "string" or prefix == "" then
        prefix = "vanilla"
    end
    local ns = {}
    function ns:get(k, default)
        if type(self) == "string" then
            default = k
            k = self
        end
        return METHODS.get(inst, prefix .. "." .. tostring(k), default)
    end
    function ns:set(k, v)
        if type(self) == "string" then
            v = k
            k = self
        end
        return METHODS.set(inst, prefix .. "." .. tostring(k), v)
    end
    function ns:has(k)
        if type(self) == "string" then
            k = self
        end
        return METHODS.has(inst, prefix .. "." .. tostring(k))
    end
    function ns:delete(k)
        if type(self) == "string" then
            k = self
        end
        return METHODS.delete_key(inst, prefix .. "." .. tostring(k))
    end
    function ns:all()
        local t = METHODS.get(inst, prefix, nil)
        return type(t) == "table" and t or {}
    end
    return ns
end

function METHODS.get_flag(inst, key, default)
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.get_flag: key must be a non-empty string", 0)
    end
    local v = inst.data.flags[key]
    if v == nil then
        return default
    end
    return serializer.sanitize_copy(v)
end

function METHODS.set_flag(inst, key, value)
    io_bridge.deny_in_audio_scope("sa3.save.set_flag")
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.set_flag: key must be a non-empty string", 0)
    end
    inst.data.flags[key] = (value ~= nil) and serializer.sanitize_copy(value) or nil
    inst.dirty = true
end

function METHODS.get_option(inst, key, default)
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.get_option: key must be a non-empty string", 0)
    end
    local v = inst.data.options[key]
    if v == nil then
        return default
    end
    return serializer.sanitize_copy(v)
end

function METHODS.set_option(inst, key, value)
    io_bridge.deny_in_audio_scope("sa3.save.set_option")
    ensure_synced_read(inst)
    if type(key) ~= "string" or key == "" then
        error("sa3.save.set_option: key must be a non-empty string", 0)
    end
    inst.data.options[key] = (value ~= nil) and serializer.sanitize_copy(value) or nil
    validate_instance(inst)
    mark_dirty_and_project(inst)
end

-- ---- Bookmarks, Characters, Worlds, Stages, Collectibles ----

function METHODS.get_bookmark(inst)
    ensure_synced_read(inst)
    return serializer.sanitize_copy(inst.data.bookmark)
end

function METHODS.set_bookmark(inst, tbl)
    io_bridge.deny_in_audio_scope("sa3.save.set_bookmark")
    ensure_synced_read(inst)
    if type(tbl) ~= "table" then
        error("sa3.save.set_bookmark: expected a table", 0)
    end
    for k, v in pairs(tbl) do
        if type(k) == "string" then
            inst.data.bookmark[k] = serializer.sanitize_copy(v)
        end
    end
    if type(tbl.world) == "string" and tbl.world ~= "" then
        inst.data.continue_world = schema.canonical_world_id(tbl.world) or tbl.world
    end
    if type(tbl.hub) == "string" and tbl.hub ~= "" then
        inst.data.bookmark.hub = schema.canonical_stage_id(tbl.hub) or tbl.hub
    end
    mark_dirty_and_project(inst)
end

function METHODS.is_unlocked(inst, char_id)
    ensure_synced_read(inst)
    if type(char_id) ~= "string" or char_id == "" then
        return false
    end
    return schema.list_contains(inst.data.unlocked_characters, char_id)
end

function METHODS.set_unlocked(inst, char_id, on)
    io_bridge.deny_in_audio_scope("sa3.save.set_unlocked")
    ensure_synced_read(inst)
    if type(char_id) ~= "string" or char_id == "" then
        error("sa3.save.set_unlocked: char_id must be a non-empty string", 0)
    end
    local present = (on == nil) and true or (on == true)
    if schema.list_set_present(inst.data.unlocked_characters, char_id, present) then
        mark_dirty_and_project(inst)
    end
end

function METHODS.list_unlocked(inst)
    ensure_synced_read(inst)
    return serializer.sanitize_copy(inst.data.unlocked_characters)
end

function METHODS.is_world_unlocked(inst, world_id)
    ensure_synced_read(inst)
    local wid = schema.canonical_world_id(world_id)
    if wid == nil then
        return false
    end
    return schema.list_contains(inst.data.unlocked_worlds, wid)
end

function METHODS.set_world_unlocked(inst, world_id, on)
    io_bridge.deny_in_audio_scope("sa3.save.set_world_unlocked")
    ensure_synced_read(inst)
    local wid = schema.canonical_world_id(world_id)
    if type(wid) ~= "string" or wid == "" then
        error("sa3.save.set_world_unlocked: world_id must be a non-empty string", 0)
    end
    local present = (on == nil) and true or (on == true)
    schema.list_set_present(inst.data.unlocked_worlds, wid, present)
    local z = schema.WORLD_TO_VANILLA_ZONE[wid]
    if z ~= nil then
        if present and (z + 1) > inst.data.unlocked_zones then
            inst.data.unlocked_zones = z + 1
        elseif not present then
            local highest = 1
            for i = 1, #inst.data.unlocked_worlds do
                local vz = schema.WORLD_TO_VANILLA_ZONE[inst.data.unlocked_worlds[i]]
                if vz ~= nil and (vz + 1) > highest then
                    highest = vz + 1
                end
            end
            inst.data.unlocked_zones = highest
        end
    end
    mark_dirty_and_project(inst)
end

function METHODS.list_unlocked_worlds(inst)
    ensure_synced_read(inst)
    return serializer.sanitize_copy(inst.data.unlocked_worlds)
end

function METHODS.get_stage(inst, stage_id)
    ensure_synced_read(inst)
    if type(stage_id) ~= "string" or stage_id == "" then
        error("sa3.save.get_stage: stage_id must be a non-empty string", 0)
    end
    local canon = schema.canonical_stage_id(stage_id) or stage_id
    local entry = inst.data.stages[canon]
    if entry == nil and canon ~= stage_id then
        entry = inst.data.stages[stage_id]
    end
    if entry == nil then
        return nil
    end
    return serializer.sanitize_copy(entry)
end

function METHODS.set_stage(inst, stage_id, info)
    io_bridge.deny_in_audio_scope("sa3.save.set_stage")
    ensure_synced_read(inst)
    if type(stage_id) ~= "string" or stage_id == "" then
        error("sa3.save.set_stage: stage_id must be a non-empty string", 0)
    end
    local canon = schema.canonical_stage_id(stage_id) or stage_id
    if canon ~= stage_id then
        inst.data.stages[stage_id] = nil
    end
    if info == nil then
        inst.data.stages[canon] = nil
    else
        if type(info) ~= "table" then
            error("sa3.save.set_stage: expected a table or nil", 0)
        end
        local copy = serializer.sanitize_copy(info)
        copy.cleared = (copy.cleared == true)
        schema.apply_stage_medal_bits(copy, schema.stage_medals_to_bits(copy))
        inst.data.stages[canon] = copy
    end
    mark_dirty_and_project(inst)
end

function METHODS.get_collectible(inst, ns, key)
    ensure_synced_read(inst)
    if type(ns) ~= "string" or ns == "" then
        error("sa3.save.get_collectible: namespace must be a non-empty string", 0)
    end
    if type(key) ~= "string" or key == "" then
        error("sa3.save.get_collectible: key must be a non-empty string", 0)
    end
    if ns == "chao" then
        local wid, idx_s = key:match("^([^:]+):(%d+)$")
        if wid ~= nil and idx_s ~= nil then
            local canon = schema.canonical_world_id(wid) or wid
            local bucket = inst.data.collectibles.chao[canon]
            return type(bucket) == "table" and bucket[tonumber(idx_s)] == true
        end
        local canon = schema.canonical_world_id(key) or key
        local bucket = inst.data.collectibles.chao[canon]
        if bucket == nil then
            return 0
        end
        return schema.chao_world_to_mask(bucket)
    elseif ns == "special_keys" then
        local canon = schema.canonical_world_id(key) or key
        return inst.data.collectibles.special_keys[canon] or 0
    elseif ns == "chaos_emeralds" or ns == "sa3.emeralds" then
        local em = inst.data.collectibles.chaos_emeralds
        return type(em) == "table" and em[key] == true
    end
    local sub = inst.data.collectibles[ns]
    if type(sub) ~= "table" then
        return nil
    end
    local v = sub[key]
    return (v ~= nil) and serializer.sanitize_copy(v) or nil
end

function METHODS.set_collectible(inst, ns, key, value)
    io_bridge.deny_in_audio_scope("sa3.save.set_collectible")
    ensure_synced_read(inst)
    if type(ns) ~= "string" or ns == "" then
        error("sa3.save.set_collectible: namespace must be a non-empty string", 0)
    end
    if type(key) ~= "string" or key == "" then
        error("sa3.save.set_collectible: key must be a non-empty string", 0)
    end
    if ns == "chao" then
        local wid, idx_s = key:match("^([^:]+):(%d+)$")
        if wid ~= nil and idx_s ~= nil then
            local canon = schema.canonical_world_id(wid) or wid
            local bucket = schema.normalize_chao_world(inst.data.collectibles.chao[canon])
            local idx = tonumber(idx_s)
            if value == true then
                bucket[idx] = true
            else
                bucket[idx] = nil
            end
            inst.data.collectibles.chao[canon] = bucket
        else
            local canon = schema.canonical_world_id(key) or key
            inst.data.collectibles.chao[canon] = schema.normalize_chao_world(value)
        end
        mark_dirty_and_project(inst)
        return
    elseif ns == "special_keys" then
        local canon = schema.canonical_world_id(key) or key
        if type(value) == "boolean" then
            inst.data.collectibles.special_keys[canon] = value and 1 or 0
        else
            inst.data.collectibles.special_keys[canon] = clamp_int(value or 0, 0, 255)
        end
        mark_dirty_and_project(inst)
        return
    elseif ns == "chaos_emeralds" or ns == "sa3.emeralds" then
        if type(inst.data.collectibles.chaos_emeralds) ~= "table" then
            inst.data.collectibles.chaos_emeralds = {}
        end
        inst.data.collectibles.chaos_emeralds[key] = (value == true)
        mark_dirty_and_project(inst)
        return
    end
    if type(inst.data.collectibles[ns]) ~= "table" then
        inst.data.collectibles[ns] = {}
    end
    inst.data.collectibles[ns][key] = (value ~= nil) and serializer.sanitize_copy(value) or nil
    inst.dirty = true
end

function METHODS.list_collectibles(inst, ns)
    ensure_synced_read(inst)
    if type(ns) ~= "string" or ns == "" then
        error("sa3.save.list_collectibles: namespace must be a non-empty string", 0)
    end
    if ns == "sa3.emeralds" then
        ns = "chaos_emeralds"
    end
    local sub = inst.data.collectibles[ns]
    if type(sub) ~= "table" then
        return {}
    end
    return serializer.sanitize_copy(sub)
end

function METHODS.get_chao_count(inst, world_or_zone)
    ensure_synced_read(inst)
    local wid = schema.canonical_world_id(world_or_zone)
    if wid == nil then
        return 0
    end
    return schema.chao_world_count(inst.data.collectibles.chao[wid])
end

-- ---- Time Records (string-keyed & legacy numeric) ----

function METHODS.get_time_records(inst, stage_id)
    ensure_synced_read(inst)
    if type(stage_id) ~= "string" or stage_id == "" then
        error("sa3.save.get_time_records: stage_id must be a non-empty string", 0)
    end
    local canon = schema.canonical_stage_id(stage_id) or stage_id
    local list = inst.data.time_records[canon]
    if type(list) ~= "table" and canon ~= stage_id then
        list = inst.data.time_records[stage_id]
    end
    if type(list) ~= "table" then
        return {}
    end
    return serializer.sanitize_copy(list)
end

function METHODS.set_time_records(inst, stage_id, list)
    io_bridge.deny_in_audio_scope("sa3.save.set_time_records")
    ensure_synced_read(inst)
    if type(stage_id) ~= "string" or stage_id == "" then
        error("sa3.save.set_time_records: stage_id must be a non-empty string", 0)
    end
    local canon = schema.canonical_stage_id(stage_id) or stage_id
    if canon ~= stage_id then
        inst.data.time_records[stage_id] = nil
    end
    if list == nil then
        inst.data.time_records[canon] = nil
    else
        if type(list) ~= "table" then
            error("sa3.save.set_time_records: expected a list or nil", 0)
        end
        inst.data.time_records[canon] = serializer.sanitize_copy(list)
    end
    validate_instance(inst)
    mark_dirty_and_project(inst)
end

function METHODS.insert_time_record(inst, stage_id, time_frames, leader_id, partner_id)
    io_bridge.deny_in_audio_scope("sa3.save.insert_time_record")
    ensure_synced_read(inst)
    if type(stage_id) ~= "string" or stage_id == "" then
        error("sa3.save.insert_time_record: stage_id must be a non-empty string", 0)
    end
    local canon = schema.canonical_stage_id(stage_id) or stage_id
    if canon ~= stage_id and type(inst.data.time_records[stage_id]) == "table" then
        local legacy = inst.data.time_records[stage_id]
        inst.data.time_records[stage_id] = nil
        if inst.data.time_records[canon] == nil then
            inst.data.time_records[canon] = legacy
        else
            for i = 1, #legacy do
                local rec = legacy[i]
                if type(rec) == "table" and rec.time ~= nil then
                    schema.insert_time_record(inst.data, canon, rec.time, rec.leader or "", rec.partner or "")
                end
            end
        end
    end
    local rank = schema.insert_time_record(inst.data, canon, time_frames, leader_id, partner_id or "")
    if rank ~= nil then
        mark_dirty_and_project(inst)
    end
    return rank
end

function METHODS.get_time_record(inst, zone, act, rank)
    ensure_synced_read(inst)
    local z, a, r = check_record_index(zone, act, rank or 1)
    local sid = schema.stage_id_for(z, a)
    local list = inst.data.time_records[sid]
    local rec = (type(list) == "table") and list[r] or nil
    local t = (type(rec) == "table" and tonumber(rec.time)) or schema.COURSE_TIME_LIMIT
    local l = (type(rec) == "table" and type(rec.leader) == "string") and rec.leader or ""
    local p = (type(rec) == "table" and type(rec.partner) == "string") and rec.partner or ""

    local out = { time = math.floor(t) }
    if l ~= "" then
        local idx1 = io_bridge.char_index_from_id(l)
        if idx1 ~= nil and idx1 >= 0 then
            out.character = idx1
        end
        out.character_id = l
    else
        out.character = CHARACTER_VOID
    end
    if p ~= "" then
        local idx2 = io_bridge.char_index_from_id(p)
        if idx2 ~= nil and idx2 >= 0 then
            out.partner = idx2
        end
        out.partner_id = p
    else
        out.partner = CHARACTER_VOID
    end
    return out
end

function METHODS.set_time_record(inst, zone, act, rank, record)
    io_bridge.deny_in_audio_scope("sa3.save.set_time_record")
    ensure_synced_read(inst)
    local z, a, r = check_record_index(zone, act, rank)
    if type(record) ~= "table" then
        error("sa3.save.set_time_record: expected a record table", 0)
    end
    local sid = schema.stage_id_for(z, a)
    local list = inst.data.time_records[sid]
    if type(list) ~= "table" then
        list = {}
        inst.data.time_records[sid] = list
    end
    for k = 1, r do
        if list[k] == nil then
            list[k] = { time = schema.COURSE_TIME_LIMIT, leader = "", partner = "" }
        end
    end
    local cur = list[r]
    if record.time ~= nil then
        local tv = tonumber(record.time)
        if tv == nil or tv ~= math.floor(tv) or tv < 0 or tv > 0xFFFF then
            error("time must be 0..65535 frames", 0)
        end
        cur.time = tv
    end
    if record.character_id ~= nil then
        cur.leader = tostring(record.character_id)
    elseif record.character ~= nil then
        cur.leader = resolve_char_id_arg(record.character, true) or ""
    end
    if record.partner_id ~= nil then
        cur.partner = tostring(record.partner_id)
    elseif record.partner ~= nil then
        cur.partner = resolve_char_id_arg(record.partner, true) or ""
    end
    mark_dirty_and_project(inst)
end

-- ---- Legacy vanilla numeric helpers (backed by canonical Lua tables) ----

function METHODS.get_chao(inst, zone)
    ensure_synced_read(inst)
    local z = check_zone(zone, 7)
    return schema.chao_world_to_mask(inst.data.collectibles.chao[schema.VANILLA_WORLDS[z]])
end

function METHODS.set_chao(inst, zone, bits)
    io_bridge.deny_in_audio_scope("save:set_chao")
    ensure_synced_read(inst)
    local z = check_zone(zone, 7)
    local wid = schema.VANILLA_WORLDS[z]
    local m = clamp_int(bits, 0, schema.CHAO_ALL_MASK)
    local cur = schema.normalize_chao_world(inst.data.collectibles.chao[wid])
    for b = 0, 9 do
        if (m & (1 << b)) ~= 0 then
            cur[b] = true
        else
            cur[b] = nil
        end
    end
    inst.data.collectibles.chao[wid] = cur
    mark_dirty_and_project(inst)
end

function METHODS.get_special_keys(inst, zone)
    ensure_synced_read(inst)
    local z = check_zone(zone, 7)
    return inst.data.collectibles.special_keys[schema.VANILLA_WORLDS[z]] or 0
end

function METHODS.set_special_keys(inst, zone, count)
    io_bridge.deny_in_audio_scope("save:set_special_keys")
    ensure_synced_read(inst)
    local z = check_zone(zone, 7)
    inst.data.collectibles.special_keys[schema.VANILLA_WORLDS[z]] = clamp_int(count, 0, 255)
    mark_dirty_and_project(inst)
end

function METHODS.get_stage_bits(inst, zone)
    ensure_synced_read(inst)
    local z = check_zone(zone, 9)
    local wid = schema.VANILLA_WORLDS[z]
    local bits = 0
    for a = 0, 6 do
        local entry = inst.data.stages[wid .. "." .. schema.ACT_SUFFIXES[a]]
        if type(entry) == "table" and entry.cleared == true then
            bits = bits | (1 << a)
        end
    end
    return bits
end

function METHODS.set_stage_bits(inst, zone, bits)
    io_bridge.deny_in_audio_scope("save:set_stage_bits")
    ensure_synced_read(inst)
    local z = check_zone(zone, 9)
    local wid = schema.VANILLA_WORLDS[z]
    local b = clamp_int(bits, 0, 255) & 0x7F
    for a = 0, 6 do
        local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
        local cleared = (b & (1 << a)) ~= 0
        if cleared then
            inst.data.stages[sid] = inst.data.stages[sid] or { cleared = true }
            inst.data.stages[sid].cleared = true
        elseif type(inst.data.stages[sid]) == "table" then
            inst.data.stages[sid].cleared = false
        end
    end
    mark_dirty_and_project(inst)
end

function METHODS.get_medals(inst, zone, act)
    ensure_synced_read(inst)
    local z = check_zone(zone, 9)
    local a = check_zone(act, 4)
    local sid = schema.stage_id_for(z, a)
    return schema.stage_medals_to_bits(inst.data.stages[sid])
end

function METHODS.set_medals(inst, zone, act, bits)
    io_bridge.deny_in_audio_scope("save:set_medals")
    ensure_synced_read(inst)
    local z = check_zone(zone, 9)
    local a = check_zone(act, 4)
    local sid = schema.stage_id_for(z, a)
    inst.data.stages[sid] = inst.data.stages[sid] or { cleared = false }
    schema.apply_stage_medal_bits(inst.data.stages[sid], clamp_int(bits, 0, 7))
    mark_dirty_and_project(inst)
end

-- ---- Player name, VS records, difficulty & language ----

function METHODS.get_name(inst)
    ensure_synced_read(inst)
    return serializer.sanitize_copy(inst.data.player.name)
end

function METHODS.set_name(inst, codes)
    io_bridge.deny_in_audio_scope("save:set_name")
    ensure_synced_read(inst)
    if type(codes) ~= "table" then
        error("save:set_name: expected a table of glyph codes", 0)
    end
    local n = #codes
    if n > schema.MAX_PLAYER_NAME_LEN then
        error("name is too long", 0)
    end
    local out = {}
    for i = 1, n do
        local v = tonumber(codes[i])
        if v == nil or v ~= math.floor(v) or v < 0 or v >= 0xFFFF then
            error("glyph code out of range", 0)
        end
        out[i] = v
    end
    inst.data.player.name = out
    mark_dirty_and_project(inst)
end

function METHODS.get_vs_record(inst, slot_idx)
    ensure_synced_read(inst)
    local n = tonumber(slot_idx)
    if n == nil or n ~= math.floor(n) or n < 1 or n > schema.MAX_VS_RECORDS then
        error("record must be 1..10", 0)
    end
    local rec = inst.data.vs.records[n]
    if type(rec) ~= "table" then
        return nil
    end
    return serializer.sanitize_copy(rec)
end

function METHODS.set_vs_record(inst, slot_idx, record)
    io_bridge.deny_in_audio_scope("save:set_vs_record")
    ensure_synced_read(inst)
    local n = tonumber(slot_idx)
    if n == nil or n ~= math.floor(n) or n < 1 or n > schema.MAX_VS_RECORDS then
        error("record must be 1..10", 0)
    end
    if record == nil then
        inst.data.vs.records[n] = nil
        mark_dirty_and_project(inst)
        return
    end
    if type(record) ~= "table" then
        error("save:set_vs_record: expected a table or nil", 0)
    end
    local cur = inst.data.vs.records[n]
    if type(cur) ~= "table" then
        cur = { player_id = 0, name = {}, wins = 0, losses = 0, draws = 0 }
        inst.data.vs.records[n] = cur
    end
    for _, field in ipairs({ "wins", "losses", "draws" }) do
        if record[field] ~= nil then
            local v = tonumber(record[field])
            if v == nil or v ~= math.floor(v) or v < 0 or v > 255 then
                error("wins / losses / draws must be 0..255", 0)
            end
            cur[field] = v
        end
    end
    if record.player_id ~= nil then
        cur.player_id = math.floor(tonumber(record.player_id) or 0)
    end
    if record.name ~= nil then
        if type(record.name) ~= "table" then
            error("vs record name must be a table of glyph codes", 0)
        end
        if #record.name > schema.MAX_PLAYER_NAME_LEN then
            error("name is too long", 0)
        end
        local nm = {}
        for i = 1, #record.name do
            local v = tonumber(record.name[i])
            if v == nil or v ~= math.floor(v) or v < 0 or v >= 0xFFFF then
                error("glyph code out of range", 0)
            end
            nm[i] = v
        end
        cur.name = nm
    end
    mark_dirty_and_project(inst)
end

function METHODS.get_difficulty(inst)
    ensure_synced_read(inst)
    return inst.data.options.difficulty
end

function METHODS.set_difficulty(inst, difficulty)
    io_bridge.deny_in_audio_scope("sa3.save.set_difficulty")
    ensure_synced_read(inst)
    inst.data.options.difficulty = clamp_int(difficulty, 0, 1)
    mark_dirty_and_project(inst)
    io_bridge.set_stage_difficulty(inst.data.options.difficulty)
end

function METHODS.get_language(inst)
    ensure_synced_read(inst)
    return inst.data.options.language
end

function METHODS.set_language(inst, language)
    io_bridge.deny_in_audio_scope("sa3.save.set_language")
    ensure_synced_read(inst)
    if type(language) == "string" then
        return METHODS.set_language_id(inst, language)
    end
    local slot = clamp_int(language, 0, 5)
    inst.data.options.language = slot
    inst.data.options.language_id = schema.language_code_for_slot(slot)
    mark_dirty_and_project(inst)
end

function METHODS.get_language_id(inst)
    ensure_synced_read(inst)
    return inst.data.options.language_id or schema.language_code_for_slot(inst.data.options.language)
end

function METHODS.set_language_id(inst, code)
    io_bridge.deny_in_audio_scope("sa3.save.set_language_id")
    ensure_synced_read(inst)
    if type(code) ~= "string" or code == "" then
        error("sa3.save.set_language_id: code must be a non-empty string", 0)
    end
    local canon = schema.canonical_language_id(code)
    if sa3 and sa3.languages and sa3.languages.index_of then
        if sa3.languages.index_of(canon) == nil then
            error("sa3.save.set_language_id: unknown or disabled language '" .. tostring(code) .. "'", 0)
        end
    end
    inst.data.options.language_id = canon
    inst.data.options.language = schema.resolve_language_fallback_slot(canon)
    mark_dirty_and_project(inst)
end

-- ---- Load-time mod extensibility (Rule 10) ----

function METHODS.register_schema(_, campaign_id, def)
    io_bridge.deny_in_audio_scope("sa3.save.register_schema")
    require_loading("sa3.save.register_schema")
    if type(campaign_id) ~= "string" or campaign_id == "" then
        error("sa3.save.register_schema: campaign_id must be a non-empty string", 0)
    end
    if type(def) ~= "table" then
        error("sa3.save.register_schema: schema definition must be a table", 0)
    end
    schemas[campaign_id] = {
        version = math.floor(tonumber(def.version) or schema.SCHEMA_VERSION),
        defaults = def.defaults,
        validate = def.validate,
        complete = def.complete,
        migrate = def.migrate,
    }
end

function METHODS.overwrite_schema(_, campaign_id, changes)
    io_bridge.deny_in_audio_scope("sa3.save.overwrite_schema")
    require_loading("sa3.save.overwrite_schema")
    if type(campaign_id) ~= "string" or campaign_id == "" then
        error("sa3.save.overwrite_schema: campaign_id must be a non-empty string", 0)
    end
    if type(changes) ~= "table" then
        error("sa3.save.overwrite_schema: changes must be a table", 0)
    end
    local prev = schemas[campaign_id] or schemas[DEFAULT_CAMPAIGN]
    local merged = {
        version = changes.version or (prev and prev.version) or schema.SCHEMA_VERSION,
        defaults = prev and prev.defaults,
        validate = prev and prev.validate,
        complete = prev and prev.complete,
        migrate = prev and prev.migrate,
    }
    if type(changes.defaults) == "function" then
        local old_def = merged.defaults
        merged.defaults = function(pid, cid, slot)
            local base = old_def and old_def(pid, cid, slot) or schema.defaults(pid, cid, slot)
            local extra = changes.defaults(pid, cid, slot, base)
            if type(extra) == "table" then
                for k, v in pairs(extra) do base[k] = v end
            end
            return base
        end
    end
    if type(changes.validate) == "function" then
        local old_val = merged.validate
        merged.validate = function(d, cid, slot)
            if old_val then d = old_val(d, cid, slot) or d end
            local res = changes.validate(d, cid, slot)
            return type(res) == "table" and res or d
        end
    end
    if type(changes.complete) == "function" then
        local old_cmp = merged.complete
        merged.complete = function(d, keep_id)
            if old_cmp then old_cmp(d, keep_id) end
            changes.complete(d, keep_id)
        end
    end
    if type(changes.migrate) == "function" then
        merged.migrate = changes.migrate
    end
    schemas[campaign_id] = merged
end

function METHODS.register_field(_, key, def)
    io_bridge.deny_in_audio_scope("sa3.save.register_field")
    require_loading("sa3.save.register_field")
    if type(key) ~= "string" or key == "" then
        error("sa3.save.register_field: key must be a non-empty string", 0)
    end
    if type(def) ~= "table" then
        error("sa3.save.register_field: field definition must be a table", 0)
    end
    field_defs[key] = {
        default = def.default,
        validate = def.validate,
        on_complete = def.on_complete,
        campaign = def.campaign,
    }
end

function METHODS.set_serializer(_, campaign_id, def)
    io_bridge.deny_in_audio_scope("sa3.save.set_serializer")
    require_loading("sa3.save.set_serializer")
    if type(campaign_id) ~= "string" or campaign_id == "" then
        error("sa3.save.set_serializer: campaign_id must be a non-empty string", 0)
    end
    if type(def) ~= "table" or type(def.serialize) ~= "function" or type(def.deserialize) ~= "function" then
        error("sa3.save.set_serializer: expected { serialize = fn, deserialize = fn, ext? = '.lua' }", 0)
    end
    local ext = def.ext or ".lua"
    if type(ext) ~= "string" or ext:match("^%.[A-Za-z0-9][A-Za-z0-9_%-]*$") == nil or #ext > 12 then
        error("sa3.save.set_serializer: invalid file extension '" .. tostring(ext) .. "'", 0)
    end
    serializers[campaign_id] = {
        ext = ext,
        serialize = def.serialize,
        deserialize = def.deserialize,
    }
end

function METHODS.on_boot(_, fn)
    return sa3.on("boot_save", fn)
end

function METHODS.on_new_game(_, fn)
    return sa3.on("new_game", fn)
end

function METHODS.on_load(_, fn)
    return sa3.on("save_load", fn)
end

function METHODS.on_save(_, fn)
    return sa3.on("save_write", fn)
end

function METHODS.on_delete(_, fn)
    return sa3.on("save_delete", fn)
end

-- ============================================================================
-- Properties (read/write) on SaveProxy
-- ============================================================================

local PROP_GET = {
    unlocked_characters = function(inst)
        local bits = 0
        for i = 0, 4 do
            if schema.list_contains(inst.data.unlocked_characters, schema.VANILLA_CHARS[i]) then
                bits = bits | (1 << i)
            end
        end
        return bits
    end,
    unlocked_zones = function(inst) return inst.data.unlocked_zones end,
    continue_zone = function(inst)
        local cz = schema.WORLD_TO_VANILLA_ZONE[inst.data.continue_world] or 0
        return (cz >= 0 and cz <= 6) and cz or 0
    end,
    collected_emeralds = function(inst)
        return (type(inst.data.collectibles.chaos_emeralds) == "table")
            and schema.emerald_mask(inst.data.collectibles.chaos_emeralds) or 0
    end,
    chaos_emeralds = function(inst)
        return (type(inst.data.collectibles.chaos_emeralds) == "table")
            and schema.emerald_mask(inst.data.collectibles.chaos_emeralds) or 0
    end,
    unlock_flags = function(inst) return inst.data.story.unlock_flags end,
    story_flags = function(inst) return inst.data.story.story_flags end,
    lives = function(inst) return inst.data.story.lives end,
    difficulty = function(inst) return inst.data.options.difficulty end,
    language = function(inst) return inst.data.options.language end,
    language_id = function(inst)
        return inst.data.options.language_id or schema.language_code_for_slot(inst.data.options.language)
    end,
    time_limit_disabled = function(inst) return inst.data.options.time_limit_disabled == true end,
    player_id = function(inst) return inst.data.player.id end,
    vs_wins = function(inst) return inst.data.vs.wins end,
    vs_losses = function(inst) return inst.data.vs.losses end,
    vs_draws = function(inst) return inst.data.vs.draws end,
    jump_button = function(inst) return inst.data.options.buttons.jump end,
    attack_button = function(inst) return inst.data.options.buttons.attack end,
    trick_button = function(inst) return inst.data.options.buttons.trick end,
    -- Snapshot read-only views for `data/lua/hubs/*.lua` compatibility (1-based)
    unlocked_stages = function(inst)
        local arr = {}
        for z = 0, 8 do
            arr[z + 1] = METHODS.get_stage_bits(inst, z)
        end
        return arr
    end,
    special_keys = function(inst)
        local arr = {}
        for z = 0, 6 do
            arr[z + 1] = inst.data.collectibles.special_keys[schema.VANILLA_WORLDS[z]] or 0
        end
        return arr
    end,
}

local PROP_SET = {
    unlocked_characters = function(inst, v)
        local bits = clamp_int(v, 0, 255)
        for i = 0, 4 do
            schema.list_set_present(inst.data.unlocked_characters, schema.VANILLA_CHARS[i], (bits & (1 << i)) ~= 0)
        end
    end,
    unlocked_zones = function(inst, v)
        local uz = clamp_int(v, 1, 9)
        inst.data.unlocked_zones = uz
        for z = 0, 8 do
            schema.list_set_present(inst.data.unlocked_worlds, schema.VANILLA_WORLDS[z], z < uz)
        end
    end,
    continue_zone = function(inst, v)
        local cz = clamp_int(v, 0, 6)
        local wid = schema.VANILLA_WORLDS[cz] or "route_99"
        inst.data.continue_world = wid
        inst.data.bookmark.world = wid
        inst.data.bookmark.hub = "zone_" .. tostring(cz + 1) .. "_hub"
    end,
    collected_emeralds = function(inst, v)
        if type(inst.data.collectibles.chaos_emeralds) ~= "table" then
            inst.data.collectibles.chaos_emeralds = {}
        end
        schema.set_emerald_mask(inst.data.collectibles.chaos_emeralds, clamp_int(v, 0, schema.EMERALDS_ALL_MASK))
    end,
    unlock_flags = function(inst, v)
        inst.data.story.unlock_flags = clamp_int(v, 0, 255) & 0x07
    end,
    story_flags = function(inst, v)
        inst.data.story.story_flags = clamp_int(v, 0, 0xFFFF) & 0x0031
    end,
    lives = function(inst, v)
        inst.data.story.lives = clamp_int(v, 0, 255)
    end,
    difficulty = function(inst, v)
        inst.data.options.difficulty = clamp_int(v, 0, 1)
    end,
    language = function(inst, v)
        if type(v) == "string" then
            local canon = schema.canonical_language_id(v)
            if sa3 and sa3.languages and sa3.languages.index_of and sa3.languages.index_of(canon) == nil then
                error("sa3.save.language: unknown or disabled language '" .. tostring(v) .. "'", 0)
            end
            inst.data.options.language_id = canon
            inst.data.options.language = schema.resolve_language_fallback_slot(canon)
            return
        end
        local slot = clamp_int(v, 0, 5)
        inst.data.options.language = slot
        inst.data.options.language_id = schema.language_code_for_slot(slot)
    end,
    language_id = function(inst, v)
        if type(v) ~= "string" or v == "" then
            error("sa3.save.language_id: code must be a non-empty string", 0)
        end
        local canon = schema.canonical_language_id(v)
        if sa3 and sa3.languages and sa3.languages.index_of and sa3.languages.index_of(canon) == nil then
            error("sa3.save.language_id: unknown or disabled language '" .. tostring(v) .. "'", 0)
        end
        inst.data.options.language_id = canon
        inst.data.options.language = schema.resolve_language_fallback_slot(canon)
    end,
    time_limit_disabled = function(inst, v)
        inst.data.options.time_limit_disabled = (v == true)
    end,
    vs_wins = function(inst, v)
        inst.data.vs.wins = clamp_int(v, 0, 255)
    end,
    vs_losses = function(inst, v)
        inst.data.vs.losses = clamp_int(v, 0, 255)
    end,
    vs_draws = function(inst, v)
        inst.data.vs.draws = clamp_int(v, 0, 255)
    end,
}

-- Cached bound method wrappers per method name for active save (zero per-call allocs)
local active_method_wrappers = {}
for name, fn in pairs(METHODS) do
    active_method_wrappers[name] = function(a1, ...)
        local proxy_id = io_bridge.check_save_proxy(a1)
        if proxy_id ~= nil then
            local target = get_instance(proxy_id)
            if target == nil then
                error("this save object is only valid inside the hook that received it; use sa3.save instead", 0)
            end
            return fn(target, ...)
        end
        return fn(active, a1, ...)
    end
end

local function make_temp_method_wrapper(inst, fn)
    return function(a1, ...)
        local proxy_id = io_bridge.check_save_proxy(a1)
        if proxy_id ~= nil then
            local target = get_instance(proxy_id)
            if target == nil then
                error("this save object is only valid inside the hook that received it; use sa3.save instead", 0)
            end
            return fn(target, ...)
        end
        return fn(inst, a1, ...)
    end
end

-- ============================================================================
-- Private C Bridge Callbacks (invoked ONLY by src/platform/shared/mod_save.c)
-- ============================================================================

local bridge = {}

function bridge.proxy_get(inst_id, key)
    local inst = get_instance(inst_id)
    if inst == nil then
        error("this save object is only valid inside the hook that received it; use sa3.save instead", 0)
    end
    local getter = PROP_GET[key]
    if getter ~= nil then
        ensure_synced_read(inst)
        return getter(inst)
    end
    local fn = METHODS[key]
    if fn ~= nil then
        if inst.id == 0 then
            return active_method_wrappers[key]
        end
        inst._wrappers = inst._wrappers or {}
        local w = inst._wrappers[key]
        if w == nil then
            w = make_temp_method_wrapper(inst, fn)
            inst._wrappers[key] = w
        end
        return w
    end
    return nil
end

function bridge.proxy_set(inst_id, key, val)
    io_bridge.deny_in_audio_scope("sa3.save." .. tostring(key))
    local inst = get_instance(inst_id)
    if inst == nil then
        error("this save object is only valid inside the hook that received it; use sa3.save instead", 0)
    end
    local setter = PROP_SET[key]
    if setter == nil then
        error("save field '" .. tostring(key) .. "' is read-only or unknown", 0)
    end
    ensure_synced_read(inst)
    setter(inst, val)
    mark_dirty_and_project(inst)
end

function bridge.boot_init()
    active.campaign = DEFAULT_CAMPAIGN
    active.slot = DEFAULT_SLOT
    if slot_exists_on_disk(active.campaign, active.slot) then
        load_instance_from_disk(active, false)
    else
        active.data = build_defaults(active.campaign, active.slot, 0)
        active.loaded = true
        active.existed = false
        active.dirty = false
        sync_instance_to_c(active)
    end
end

function bridge.exists()
    return slot_exists_on_disk(active.campaign, active.slot)
end

function bridge.load()
    return load_instance_from_disk(active, true)
end

function bridge.save()
    return save_instance_to_disk(active)
end

function bridge.is_dirty()
    sync_c_delta_into_active()
    return active.dirty == true
end

function bridge.save_if_dirty()
    sync_c_delta_into_active()
    if active.dirty then
        return save_instance_to_disk(active)
    end
    return true
end

function bridge.sync_c_changes()
    return sync_c_delta_into_active()
end

function bridge.sync_lua_to_c()
    sync_instance_to_c(active)
end

function bridge.new_game(inst_id, player_id, fire_hooks)
    local inst = get_instance(inst_id)
    if inst == nil then
        return false
    end
    inst.data = build_defaults(inst.campaign, inst.slot, player_id or 0)
    inst.loaded = true
    inst.dirty = true
    sync_instance_to_c(inst)
    if fire_hooks then
        io_bridge.fire_event("new_game", inst.id)
        validate_instance(inst)
        sync_instance_to_c(inst)
    end
    return true
end

function bridge.run_new_game_hooks(inst_id)
    local inst = get_instance(inst_id)
    if inst == nil then
        return false
    end
    ensure_synced_read(inst)
    local ran = io_bridge.fire_event("new_game", inst.id)
    validate_instance(inst)
    sync_instance_to_c(inst)
    return ran
end

function bridge.run_boot_hooks(inst_id)
    local inst = get_instance(inst_id)
    if inst == nil then
        return false
    end
    ensure_synced_read(inst)
    local was_dirty = inst.dirty
    local modified = io_bridge.fire_event("boot_save", inst.id)
    if not modified and not was_dirty and inst.dirty then
        modified = true
    end
    validate_instance(inst)
    if modified then
        inst.dirty = true
    end
    sync_instance_to_c(inst)
    return modified
end

function bridge.complete(inst_id, keep_identity)
    local inst = get_instance(inst_id)
    if inst == nil then
        return
    end
    METHODS.complete(inst, keep_identity)
end

function bridge.validate(inst_id)
    local inst = get_instance(inst_id)
    if inst == nil then
        return
    end
    ensure_synced_read(inst)
    validate_instance(inst)
    sync_instance_to_c(inst)
end

function bridge.delete_active(keep_player_id)
    local cid = active.campaign
    local s = active.slot
    local ser = get_serializer(cid)
    io_bridge.remove_file(cid, s, ser.ext or ".lua")
    io_bridge.fire_event("save_delete", nil, { campaign = cid, slot = s })
    active.data = build_defaults(cid, s, keep_player_id or 0)
    active.loaded = true
    active.existed = false
    active.dirty = true
    sync_instance_to_c(active)
    io_bridge.fire_event("new_game", active.id)
    validate_instance(active)
    sync_instance_to_c(active)
    save_instance_to_disk(active)
end

function bridge.create_temp(raw_c_table)
    local id = next_temp_id
    next_temp_id = next_temp_id + 1
    local d
    if type(raw_c_table) == "table" then
        d = mirror.from_c_table(raw_c_table, active.campaign, active.slot)
        apply_registered_fields_defaults(d, active.campaign)
    else
        d = build_defaults(active.campaign, active.slot, 0)
    end
    temp_instances[id] = {
        id = id,
        campaign = active.campaign,
        slot = active.slot,
        data = d,
        dirty = false,
        loaded = true,
        existed = false,
        is_temp = true,
    }
    return id
end

function bridge.destroy_temp(inst_id)
    temp_instances[inst_id] = nil
end

function bridge.select(campaign_id, slot)
    return METHODS.select(active, campaign_id, slot)
end

function bridge.current_campaign()
    return active.campaign, active.slot
end

function bridge.get_bookmark()
    return METHODS.get_bookmark(active)
end

function bridge.set_bookmark(tbl)
    METHODS.set_bookmark(active, tbl)
end

function bridge.is_unlocked(char_id)
    return METHODS.is_unlocked(active, char_id)
end

function bridge.set_unlocked(char_id, on)
    METHODS.set_unlocked(active, char_id, on)
end

function bridge.unlock_char_bits(bits)
    ensure_synced_read(active)
    local b = math.floor(tonumber(bits) or 0)
    local changed = false
    for i = 0, 4 do
        if (b & (1 << i)) ~= 0 then
            if schema.list_set_present(active.data.unlocked_characters, schema.VANILLA_CHARS[i], true) then
                changed = true
            end
        end
    end
    if changed then
        mark_dirty_and_project(active)
    end
end

function bridge.set_chao_bit(zone, chao_idx)
    ensure_synced_read(active)
    local wid = schema.VANILLA_WORLDS[zone]
    if wid == nil then return end
    local bucket = schema.normalize_chao_world(active.data.collectibles.chao[wid])
    if bucket[chao_idx] ~= true then
        bucket[chao_idx] = true
        active.data.collectibles.chao[wid] = bucket
        mark_dirty_and_project(active)
    end
end

function bridge.get_chao_bit(zone, chao_idx)
    ensure_synced_read(active)
    local wid = schema.VANILLA_WORLDS[zone]
    if wid == nil then return false end
    local bucket = active.data.collectibles.chao[wid]
    return type(bucket) == "table" and bucket[chao_idx] == true
end

function bridge.get_chao_count(zone)
    ensure_synced_read(active)
    local wid = schema.VANILLA_WORLDS[zone]
    if wid == nil then return 0 end
    return schema.chao_world_count(active.data.collectibles.chao[wid])
end

function bridge.insert_time_record_zone(zone, act, time_frames, char1_id, char2_id)
    local sid = schema.stage_id_for(zone, act)
    if sid == nil then return nil end
    return METHODS.insert_time_record(active, sid, time_frames, char1_id or "", char2_id or "")
end

function bridge.get_time_record_raw(zone, act, rank0)
    ensure_synced_read(active)
    local sid = schema.stage_id_for(zone, act)
    if sid == nil then return schema.COURSE_TIME_LIMIT, "", "" end
    local list = active.data.time_records[sid]
    local rec = (type(list) == "table") and list[rank0 + 1] or nil
    if type(rec) ~= "table" then
        return schema.COURSE_TIME_LIMIT, "", ""
    end
    return math.floor(tonumber(rec.time) or schema.COURSE_TIME_LIMIT),
        type(rec.leader) == "string" and rec.leader or "",
        type(rec.partner) == "string" and rec.partner or ""
end

function bridge.set_time_record_raw(zone, act, rank0, time_frames, char1_id, char2_id)
    ensure_synced_read(active)
    local sid = schema.stage_id_for(zone, act)
    if sid == nil then return end
    local list = active.data.time_records[sid]
    if type(list) ~= "table" then
        list = {}
        active.data.time_records[sid] = list
    end
    for k = 1, rank0 + 1 do
        if list[k] == nil then
            list[k] = { time = schema.COURSE_TIME_LIMIT, leader = "", partner = "" }
        end
    end
    list[rank0 + 1] = {
        time = math.floor(tonumber(time_frames) or schema.COURSE_TIME_LIMIT),
        leader = type(char1_id) == "string" and char1_id or "",
        partner = type(char2_id) == "string" and char2_id or "",
    }
    mark_dirty_and_project(active)
end

function bridge.get_last_team()
    ensure_synced_read(active)
    local l = active.data.bookmark.leader or ""
    local p = active.data.bookmark.partner or ""
    return l, p
end

function bridge.set_last_team(leader_id, partner_id)
    ensure_synced_read(active)
    if type(leader_id) ~= "string" or leader_id == "" then
        return
    end
    active.data.bookmark.leader = leader_id
    active.data.bookmark.partner = type(partner_id) == "string" and partner_id or ""
    active.dirty = true
end

function bridge.has_emerald(idx)
    ensure_synced_read(active)
    local em = active.data.collectibles.chaos_emeralds
    return type(em) == "table" and em["emerald_" .. tostring(idx)] == true
end

function bridge.collect_emerald(idx)
    ensure_synced_read(active)
    if type(active.data.collectibles.chaos_emeralds) ~= "table" then
        active.data.collectibles.chaos_emeralds = {}
    end
    local key = "emerald_" .. tostring(idx)
    local newly = active.data.collectibles.chaos_emeralds[key] ~= true
    active.data.collectibles.chaos_emeralds[key] = true
    if newly then
        mark_dirty_and_project(active)
    end
    return newly
end

function bridge.emerald_mask()
    ensure_synced_read(active)
    local em = active.data.collectibles.chaos_emeralds
    return (type(em) == "table") and schema.emerald_mask(em) or 0
end

function bridge.collect_item(kind, world_or_key, index_or_delta)
    ensure_synced_read(active)
    if kind == "chao" then
        local wid = schema.canonical_world_id(world_or_key) or world_or_key or "route_99"
        local idx = math.floor(tonumber(index_or_delta) or 0)
        METHODS.set_collectible(active, "chao", wid .. ":" .. tostring(idx), true)
        return true
    elseif kind == "special_key" then
        local wid = schema.canonical_world_id(world_or_key) or world_or_key or "route_99"
        local delta = math.floor(tonumber(index_or_delta) or 1)
        local cur = tonumber(active.data.collectibles.special_keys[wid]) or 0
        local nxt = cur + delta
        if nxt < 0 then nxt = 0 end
        if nxt > 99 then nxt = 99 end
        METHODS.set_collectible(active, "special_keys", wid, nxt)
        return true
    elseif kind == "sa3.emeralds" or kind == "chaos_emeralds" or kind == "emerald" then
        local idx = math.floor(tonumber(world_or_key) or 0)
        bridge.collect_emerald(idx)
        return true
    end
    METHODS.set_collectible(active, kind, tostring(world_or_key or "default"), true)
    return true
end

function bridge.has_item(ns, key, sub_index, has_sub)
    ensure_synced_read(active)
    if ns == "sa3.emeralds" or ns == "chaos_emeralds" or ns == "emerald" then
        return bridge.has_emerald(math.floor(tonumber(key) or 0))
    elseif ns == "chao" then
        local wid = schema.canonical_world_id(key) or tostring(key or "")
        if has_sub then
            return METHODS.get_collectible(active, "chao", wid .. ":" .. tostring(math.floor(tonumber(sub_index) or 0))) == true
        end
        return schema.chao_world_count(active.data.collectibles.chao[wid]) > 0
    end
    local v = METHODS.get_collectible(active, ns, tostring(key or ""))
    return v ~= nil and v ~= false and v ~= 0
end

return {
    bridge = bridge,
    methods = METHODS,
    properties = PROP_GET,
}
