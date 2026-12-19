-- One-time non-destructive migration from legacy save formats into v2 Lua saves:
--   1. Legacy JSON save store (`<prefDir>/saves/<campaign>/slot_<N>.json`)
--   2. Legacy GBA Flash binary (`<prefDir>/sa3.sav`) for vanilla slot 0
--   3. Legacy mod sidecar (`<prefDir>/sa3.modsave.json` or `mod_data/characters.json`)
--
-- Legacy files are read only and NEVER modified or deleted on disk.

local schema = require("save.schema")

local M = {}

local function merge_modsave_json(data, modsave, char_json)
    local merged = false
    local src_unlocked = nil
    if type(modsave) == "table" and type(modsave.unlocked) == "table" then
        src_unlocked = modsave.unlocked
    elseif type(char_json) == "table" and type(char_json.unlocked) == "table" then
        src_unlocked = char_json.unlocked
    end
    if src_unlocked ~= nil then
        for i = 1, #src_unlocked do
            local cid = src_unlocked[i]
            if type(cid) == "string" and cid ~= "" then
                schema.list_set_present(data.unlocked_characters, cid, true)
                merged = true
            end
        end
    end

    if type(modsave) == "table" then
        if type(modsave.time_records) == "table" then
            for key, entry in pairs(modsave.time_records) do
                if type(key) == "string" and type(entry) == "table" then
                    local z_s, a_s, r_s = key:match("^(%d+):(%d+):(%d+)$")
                    if z_s and a_s and r_s then
                        local z = tonumber(z_s)
                        local a = tonumber(a_s)
                        local r0 = tonumber(r_s)
                        local sid = schema.stage_id_for(z, a)
                        if sid and r0 >= 0 and r0 < schema.MAX_TIME_RECORDS then
                            if type(data.time_records[sid]) ~= "table" then
                                data.time_records[sid] = {}
                            end
                            local list = data.time_records[sid]
                            for k = 1, r0 + 1 do
                                if list[k] == nil then
                                    list[k] = { time = schema.COURSE_TIME_LIMIT, leader = "", partner = "" }
                                end
                            end
                            list[r0 + 1] = {
                                time = math.floor(tonumber(entry.time) or schema.COURSE_TIME_LIMIT),
                                leader = type(entry.character1) == "string" and entry.character1 or "",
                                partner = type(entry.character2) == "string" and entry.character2 or "",
                            }
                            merged = true
                        end
                    end
                end
            end
        end

        if type(modsave.last_team) == "table" then
            local l = modsave.last_team.leader
            local p = modsave.last_team.partner
            if type(l) == "string" and l ~= "" then
                data.bookmark.leader = l
                data.bookmark.partner = type(p) == "string" and p or ""
                merged = true
            end
        end
    end

    return merged
end

--- Imports a legacy GBA `sa3.sav` unpacked table (produced by `_io.read_legacy_gba()`).
function M.from_gba(raw, campaign_id, slot)
    local data = schema.defaults(raw.player_id or 0, campaign_id or "vanilla", slot or 0)
    data.player.id = math.floor(tonumber(raw.player_id) or 0)
    if type(raw.player_name) == "table" then
        data.player.name = raw.player_name
    end

    -- Unlocked characters (vanilla bits 0..4)
    local char_bits = math.floor(tonumber(raw.unlocked_characters) or 0x05)
    data.unlocked_characters = {}
    for i = 0, 4 do
        if (char_bits & (1 << i)) ~= 0 then
            data.unlocked_characters[#data.unlocked_characters + 1] = schema.VANILLA_CHARS[i]
        end
    end

    -- Worlds & continue zone
    local uz = math.floor(tonumber(raw.unlocked_zones) or 1)
    if uz < 1 then uz = 1 end
    if uz > 9 then uz = 9 end
    data.unlocked_zones = uz
    data.unlocked_worlds = {}
    for z = 0, uz - 1 do
        data.unlocked_worlds[#data.unlocked_worlds + 1] = schema.VANILLA_WORLDS[z]
    end
    local cz = math.floor(tonumber(raw.continue_zone) or 0)
    data.continue_world = schema.VANILLA_WORLDS[cz] or "route_99"
    data.bookmark.world = data.continue_world
    if cz >= 0 and cz <= 6 then
        data.bookmark.hub = "zone_" .. tostring(cz + 1) .. "_hub"
    end

    -- Chao & Special Keys
    if type(raw.chao) == "table" then
        for z = 0, 6 do
            local mask = tonumber(raw.chao[z + 1]) or 0
            data.collectibles.chao[schema.VANILLA_WORLDS[z]] = schema.normalize_chao_world(mask)
        end
    end
    if type(raw.special_keys) == "table" then
        for z = 0, 6 do
            data.collectibles.special_keys[schema.VANILLA_WORLDS[z]] = math.floor(tonumber(raw.special_keys[z + 1]) or 0)
        end
    end

    -- Stages & Medals
    if type(raw.unlocked_stages) == "table" then
        for z = 0, 8 do
            local bits = math.floor(tonumber(raw.unlocked_stages[z + 1]) or 0)
            local wid = schema.VANILLA_WORLDS[z]
            for a = 0, 6 do
                if (bits & (1 << a)) ~= 0 then
                    local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
                    data.stages[sid] = data.stages[sid] or { cleared = true }
                    data.stages[sid].cleared = true
                end
            end
        end
    end
    if type(raw.collected_medals) == "table" then
        for z = 0, 8 do
            local zmedals = raw.collected_medals[z + 1]
            if type(zmedals) == "table" then
                local wid = schema.VANILLA_WORLDS[z]
                for a = 0, 3 do
                    local mb = math.floor(tonumber(zmedals[a + 1]) or 0) & 0x07
                    if mb ~= 0 then
                        local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
                        data.stages[sid] = data.stages[sid] or { cleared = false }
                        schema.apply_stage_medal_bits(data.stages[sid], mb)
                    end
                end
            end
        end
    end

    -- Chaos Emeralds
    schema.set_emerald_mask(data.collectibles.chaos_emeralds, tonumber(raw.collected_emeralds) or 0)

    -- Story flags & lives
    data.story.unlock_flags = math.floor(tonumber(raw.unlock_flags) or 0)
    data.story.story_flags = math.floor(tonumber(raw.story_flags) or 0)
    data.story.lives = math.floor(tonumber(raw.lives) or 2)

    -- VS records
    data.vs.wins = math.floor(tonumber(raw.vs_wins) or 0)
    data.vs.losses = math.floor(tonumber(raw.vs_losses) or 0)
    data.vs.draws = math.floor(tonumber(raw.vs_draws) or 0)
    if type(raw.vs_records) == "table" then
        for i = 1, schema.MAX_VS_RECORDS do
            local r = raw.vs_records[i]
            if type(r) == "table" and r.slot_filled then
                data.vs.records[i] = {
                    player_id = math.floor(tonumber(r.player_id) or 0),
                    name = type(r.name) == "table" and r.name or {},
                    wins = math.floor(tonumber(r.wins) or 0),
                    losses = math.floor(tonumber(r.losses) or 0),
                    draws = math.floor(tonumber(r.draws) or 0),
                }
            end
        end
    end

    -- Time records
    if type(raw.time_records) == "table" then
        for z = 0, 6 do
            local zt = raw.time_records[z + 1]
            if type(zt) == "table" then
                for a = 0, 3 do
                    local at = zt[a + 1]
                    if type(at) == "table" then
                        local sid = schema.stage_id_for(z, a)
                        local list = {}
                        local any_real = false
                        for r = 1, schema.MAX_TIME_RECORDS do
                            local rec = at[r]
                            if type(rec) == "table" then
                                local t = math.floor(tonumber(rec.time) or schema.COURSE_TIME_LIMIT)
                                local c1 = tonumber(rec.character1)
                                local c2 = tonumber(rec.character2)
                                local l = (c1 ~= nil and schema.VANILLA_CHARS[c1]) or ""
                                local p = (c2 ~= nil and schema.VANILLA_CHARS[c2]) or ""
                                if t < schema.COURSE_TIME_LIMIT or l ~= "" or p ~= "" then
                                    any_real = true
                                end
                                list[r] = { time = t, leader = l, partner = p }
                            end
                        end
                        if any_real then
                            data.time_records[sid] = list
                        end
                    end
                end
            end
        end
    end

    -- Options
    if type(raw.buttons) == "table" then
        data.options.buttons = {
            jump = math.floor(tonumber(raw.buttons.jump) or schema.A_BUTTON),
            attack = math.floor(tonumber(raw.buttons.attack) or schema.B_BUTTON),
            trick = math.floor(tonumber(raw.buttons.trick) or schema.R_BUTTON),
        }
    end
    data.options.difficulty = math.floor(tonumber(raw.difficulty) or 0)
    data.options.time_limit_disabled = (raw.disable_time_limit == true)
    data.options.language = math.floor(tonumber(raw.language) or 1)
    data.flags.legacy_gba_migrated = true

    return schema.validate(data, data.campaign, data.slot)
end

--- Imports a legacy JSON save store (`saves/<campaign>/slot_<N>.json`).
function M.from_legacy_json_store(raw, campaign_id, slot)
    local data = schema.defaults(0, campaign_id, slot)
    if type(raw.bookmark) == "table" then
        for k, v in pairs(raw.bookmark) do
            data.bookmark[k] = v
        end
    end
    if type(raw.unlocked_characters) == "table" and #raw.unlocked_characters > 0 then
        data.unlocked_characters = raw.unlocked_characters
    end
    if type(raw.unlocked_worlds) == "table" and #raw.unlocked_worlds > 0 then
        data.unlocked_worlds = raw.unlocked_worlds
    end
    if type(raw.cleared_stages) == "table" then
        for sid, entry in pairs(raw.cleared_stages) do
            if type(entry) == "table" then
                data.stages[sid] = entry
            end
        end
    end
    if type(raw.stages) == "table" then
        for sid, entry in pairs(raw.stages) do
            if type(entry) == "table" then
                data.stages[sid] = entry
            end
        end
    end
    if type(raw.collectibles) == "table" then
        for ns, sub in pairs(raw.collectibles) do
            if type(sub) == "table" then
                data.collectibles[ns] = sub
            end
        end
    end
    if type(raw.time_records) == "table" then
        data.time_records = raw.time_records
    end
    if type(raw.flags) == "table" then
        for k, v in pairs(raw.flags) do
            data.flags[k] = v
        end
    end
    if type(raw.options) == "table" then
        for k, v in pairs(raw.options) do
            data.options[k] = v
        end
    end
    if type(raw.custom) == "table" then
        for k, v in pairs(raw.custom) do
            data.custom[k] = v
        end
    end
    data.flags.legacy_json_migrated = true
    return schema.validate(data, campaign_id, slot)
end

--- Attempts non-destructive one-time legacy migration for `(campaign_id, slot)`.
--- Returns `(data_table, true)` if any legacy save was found & migrated, else `(nil, false)`.
function M.try_migrate(io_bridge, campaign_id, slot)
    local data = nil
    local migrated = false

    -- 1. Check legacy JSON store `saves/<campaign>/slot_<N>.json`
    local legacy_store = io_bridge.read_legacy_json("store", campaign_id, slot)
    if type(legacy_store) == "table" then
        data = M.from_legacy_json_store(legacy_store, campaign_id, slot)
        migrated = true
    end

    -- 2. For vanilla slot 0, also check legacy GBA `sa3.sav` and `sa3.modsave.json`
    if campaign_id == "vanilla" and slot == 0 then
        local gba = io_bridge.read_legacy_gba()
        if type(gba) == "table" then
            if data == nil then
                data = M.from_gba(gba, campaign_id, slot)
            elseif not data.flags.legacy_gba_migrated then
                -- Overlay GBA fields that old JSON store never carried (name, medals, story flags, vs)
                local gba_data = M.from_gba(gba, campaign_id, slot)
                if #data.player.name == 0 and #gba_data.player.name > 0 then
                    data.player = gba_data.player
                end
                if data.unlocked_zones < gba_data.unlocked_zones then
                    data.unlocked_zones = gba_data.unlocked_zones
                end
                for i = 1, #gba_data.unlocked_characters do
                    schema.list_set_present(data.unlocked_characters, gba_data.unlocked_characters[i], true)
                end
                for i = 1, #gba_data.unlocked_worlds do
                    schema.list_set_present(data.unlocked_worlds, gba_data.unlocked_worlds[i], true)
                end
                for sid, st in pairs(gba_data.stages) do
                    if data.stages[sid] == nil then
                        data.stages[sid] = st
                    end
                end
                data.story = gba_data.story
                data.vs = gba_data.vs
                data.options.buttons = gba_data.options.buttons
                data.options.time_limit_disabled = gba_data.options.time_limit_disabled
                data.flags.legacy_gba_migrated = true
            end
            migrated = true
        end

        local modsave = io_bridge.read_legacy_json("modsave")
        local char_json = (modsave == nil) and io_bridge.read_legacy_json("characters") or nil
        if modsave ~= nil or char_json ~= nil then
            if data == nil then
                data = schema.defaults(0, campaign_id, slot)
            end
            if merge_modsave_json(data, modsave, char_json) then
                migrated = true
            end
        end
    end

    if migrated and data ~= nil then
        data = schema.validate(data, campaign_id, slot)
        return data, true
    end
    return nil, false
end

return M
