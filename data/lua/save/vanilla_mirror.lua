-- Bijective projection between canonical Lua save tables and the legacy C
-- `SaveProfile` struct mirror (`ACTIVE_SAVE_PTR`) used by unconverted C gameplay code.
--
-- Supports 3-way snapshot-diff merging (`apply_c_delta`) so direct C writes
-- to `ACTIVE_SAVE_PTR` merge ONLY the fields C mutated without ever clobbering
-- custom mod keys, custom characters, custom worlds, or untouched Lua fields.

local schema = require("save.schema")

local M = {}

--- Projects canonical Lua save `data` into a flat vanilla table consumed by
--- C's `_io.write_c_mirror(target, flat)`.
function M.to_c_table(data)
    local char_bits = 0
    for i = 0, 4 do
        if schema.list_contains(data.unlocked_characters, schema.VANILLA_CHARS[i]) then
            char_bits = char_bits | (1 << i)
        end
    end

    local cz = schema.WORLD_TO_VANILLA_ZONE[data.continue_world] or 0
    if cz < 0 or cz > 6 then
        cz = 0
    end

    local chao_arr = {}
    local keys_arr = {}
    for z = 0, 6 do
        local wid = schema.VANILLA_WORLDS[z]
        chao_arr[z + 1] = schema.chao_world_to_mask(data.collectibles.chao[wid])
        keys_arr[z + 1] = math.floor(tonumber(data.collectibles.special_keys[wid]) or 0) & 0xFF
    end

    local stages_arr = {}
    local medals_arr = {}
    for z = 0, 8 do
        local wid = schema.VANILLA_WORLDS[z]
        local bits = 0
        for a = 0, 6 do
            local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
            local entry = data.stages[sid]
            if type(entry) == "table" and entry.cleared == true then
                bits = bits | (1 << a)
            end
        end
        stages_arr[z + 1] = bits & 0x7F

        local zm = {}
        for a = 0, 3 do
            local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
            zm[a + 1] = schema.stage_medals_to_bits(data.stages[sid]) & 0x07
        end
        medals_arr[z + 1] = zm
    end

    local time_arr = {}
    for z = 0, 6 do
        local zt = {}
        for a = 0, 3 do
            local sid = schema.stage_id_for(z, a)
            local list = data.time_records[sid]
            local at = {}
            for r = 1, schema.MAX_TIME_RECORDS do
                local rec = (type(list) == "table") and list[r] or nil
                if type(rec) == "table" then
                    local c1 = schema.CHAR_TO_VANILLA_INDEX[rec.leader]
                    local c2 = schema.CHAR_TO_VANILLA_INDEX[rec.partner]
                    at[r] = {
                        time = math.floor(tonumber(rec.time) or schema.COURSE_TIME_LIMIT) & 0xFFFF,
                        character1 = (c1 ~= nil) and c1 or 0xFF,
                        character2 = (c2 ~= nil) and c2 or 0xFF,
                    }
                else
                    at[r] = { time = schema.COURSE_TIME_LIMIT, character1 = 0xFF, character2 = 0xFF }
                end
            end
            zt[a + 1] = at
        end
        time_arr[z + 1] = zt
    end

    local vs_arr = {}
    for i = 1, schema.MAX_VS_RECORDS do
        local r = data.vs.records[i]
        if type(r) == "table" then
            vs_arr[i] = {
                slot_filled = true,
                player_id = math.floor(tonumber(r.player_id) or 0),
                name = r.name or {},
                wins = math.floor(tonumber(r.wins) or 0) & 0xFF,
                losses = math.floor(tonumber(r.losses) or 0) & 0xFF,
                draws = math.floor(tonumber(r.draws) or 0) & 0xFF,
            }
        else
            vs_arr[i] = { slot_filled = false, player_id = 0, name = {}, wins = 0, losses = 0, draws = 0 }
        end
    end

    return {
        player_id = math.floor(tonumber(data.player.id) or 0),
        player_name = data.player.name or {},
        unlocked_characters = char_bits & 0x1F,
        unlocked_zones = math.floor(tonumber(data.unlocked_zones) or 1),
        continue_zone = cz,
        chao = chao_arr,
        special_keys = keys_arr,
        unlocked_stages = stages_arr,
        collected_emeralds = (type(data.collectibles.chaos_emeralds) == "table")
            and schema.emerald_mask(data.collectibles.chaos_emeralds) or 0,
        unlock_flags = math.floor(tonumber(data.story.unlock_flags) or 0) & 0x07,
        story_flags = math.floor(tonumber(data.story.story_flags) or 0) & 0x0031,
        lives = math.floor(tonumber(data.story.lives) or 2) & 0xFF,
        collected_medals = medals_arr,
        vs_wins = math.floor(tonumber(data.vs.wins) or 0) & 0xFF,
        vs_losses = math.floor(tonumber(data.vs.losses) or 0) & 0xFF,
        vs_draws = math.floor(tonumber(data.vs.draws) or 0) & 0xFF,
        vs_records = vs_arr,
        time_records = time_arr,
        buttons = {
            jump = data.options.buttons.jump,
            attack = data.options.buttons.attack,
            trick = data.options.buttons.trick,
        },
        difficulty = math.floor(tonumber(data.options.difficulty) or 0) & 0xFF,
        disable_time_limit = (data.options.time_limit_disabled == true),
        language = math.floor(tonumber(data.options.language) or 1) & 0xFF,
    }
end

--- Builds a fresh canonical Lua save table from a raw C `SaveProfile` mirror snapshot
--- (used for isolated/temporary `SaveProfile *` targets like `SaveGame_FillNewGameDefaults(&saveTest)`).
function M.from_c_table(raw, campaign_id, slot)
    local migrate = require("save.migrate")
    local data = migrate.from_gba(raw, campaign_id or "vanilla", slot or 0)
    data.flags.legacy_gba_migrated = nil
    return data
end

--- Merges a sparse delta table (containing ONLY fields that changed between
--- `sLastProjectedMirror` and `ACTIVE_SAVE_PTR` in C) into canonical Lua `data`.
--- Never touches custom mod keys, custom characters, or untouched fields.
--- Returns true if any field changed.
function M.apply_c_delta(data, delta)
    if type(delta) ~= "table" then
        return false
    end
    local changed = false

    if delta.player_id ~= nil then
        data.player.id = math.floor(tonumber(delta.player_id) or 0)
        changed = true
    end
    if type(delta.player_name) == "table" then
        data.player.name = delta.player_name
        changed = true
    end
    if delta.unlocked_characters ~= nil then
        local bits = math.floor(tonumber(delta.unlocked_characters) or 0)
        for i = 0, 4 do
            schema.list_set_present(data.unlocked_characters, schema.VANILLA_CHARS[i], (bits & (1 << i)) ~= 0)
        end
        changed = true
    end
    if delta.unlocked_zones ~= nil then
        local uz = math.floor(tonumber(delta.unlocked_zones) or 1)
        if uz < 1 then uz = 1 end
        if uz > 9 then uz = 9 end
        data.unlocked_zones = uz
        for z = 0, 8 do
            schema.list_set_present(data.unlocked_worlds, schema.VANILLA_WORLDS[z], z < uz)
        end
        changed = true
    end
    if delta.continue_zone ~= nil then
        local cz = math.floor(tonumber(delta.continue_zone) or 0)
        local wid = schema.VANILLA_WORLDS[cz] or "route_99"
        data.continue_world = wid
        data.bookmark.world = wid
        if cz >= 0 and cz <= 6 then
            data.bookmark.hub = "zone_" .. tostring(cz + 1) .. "_hub"
        end
        changed = true
    end
    if type(delta.chao) == "table" then
        for z_idx, mask in pairs(delta.chao) do
            local z = tonumber(z_idx)
            if z ~= nil and z >= 0 and z <= 6 then
                local wid = schema.VANILLA_WORLDS[z]
                local cur = schema.normalize_chao_world(data.collectibles.chao[wid])
                local m = math.floor(tonumber(mask) or 0)
                -- Update vanilla bits 0..9 while preserving any mod Chao >= 10!
                for b = 0, 9 do
                    if (m & (1 << b)) ~= 0 then
                        cur[b] = true
                    else
                        cur[b] = nil
                    end
                end
                data.collectibles.chao[wid] = cur
                changed = true
            end
        end
    end
    if type(delta.special_keys) == "table" then
        for z_idx, count in pairs(delta.special_keys) do
            local z = tonumber(z_idx)
            if z ~= nil and z >= 0 and z <= 6 then
                data.collectibles.special_keys[schema.VANILLA_WORLDS[z]] = math.floor(tonumber(count) or 0)
                changed = true
            end
        end
    end
    if type(delta.unlocked_stages) == "table" then
        for z_idx, bits in pairs(delta.unlocked_stages) do
            local z = tonumber(z_idx)
            if z ~= nil and z >= 0 and z <= 8 then
                local wid = schema.VANILLA_WORLDS[z]
                local b = math.floor(tonumber(bits) or 0)
                for a = 0, 6 do
                    local sid = wid .. "." .. schema.ACT_SUFFIXES[a]
                    local cleared = (b & (1 << a)) ~= 0
                    if cleared then
                        data.stages[sid] = data.stages[sid] or { cleared = true }
                        data.stages[sid].cleared = true
                    elseif type(data.stages[sid]) == "table" then
                        data.stages[sid].cleared = false
                    end
                end
                changed = true
            end
        end
    end
    if type(delta.collected_medals) == "table" then
        for key, mb in pairs(delta.collected_medals) do
            local z_s, a_s = tostring(key):match("^(%d+):(%d+)$")
            if z_s and a_s then
                local sid = schema.stage_id_for(tonumber(z_s), tonumber(a_s))
                if sid ~= nil then
                    data.stages[sid] = data.stages[sid] or { cleared = false }
                    schema.apply_stage_medal_bits(data.stages[sid], mb)
                    changed = true
                end
            end
        end
    end
    if delta.collected_emeralds ~= nil then
        if type(data.collectibles.chaos_emeralds) == "table" or delta.collected_emeralds ~= 0 then
            if type(data.collectibles.chaos_emeralds) ~= "table" then
                data.collectibles.chaos_emeralds = {}
            end
            schema.set_emerald_mask(data.collectibles.chaos_emeralds, delta.collected_emeralds)
            changed = true
        end
    end
    if delta.unlock_flags ~= nil then
        data.story.unlock_flags = math.floor(tonumber(delta.unlock_flags) or 0)
        changed = true
    end
    if delta.story_flags ~= nil then
        data.story.story_flags = math.floor(tonumber(delta.story_flags) or 0)
        changed = true
    end
    if delta.lives ~= nil then
        data.story.lives = math.floor(tonumber(delta.lives) or 2)
        changed = true
    end
    if delta.vs_wins ~= nil then
        data.vs.wins = math.floor(tonumber(delta.vs_wins) or 0)
        changed = true
    end
    if delta.vs_losses ~= nil then
        data.vs.losses = math.floor(tonumber(delta.vs_losses) or 0)
        changed = true
    end
    if delta.vs_draws ~= nil then
        data.vs.draws = math.floor(tonumber(delta.vs_draws) or 0)
        changed = true
    end
    if type(delta.vs_records) == "table" then
        for slot_i, rec in pairs(delta.vs_records) do
            local idx = tonumber(slot_i)
            if idx ~= nil and idx >= 1 and idx <= schema.MAX_VS_RECORDS then
                if type(rec) == "table" and rec.slot_filled then
                    data.vs.records[idx] = {
                        player_id = math.floor(tonumber(rec.player_id) or 0),
                        name = type(rec.name) == "table" and rec.name or {},
                        wins = math.floor(tonumber(rec.wins) or 0),
                        losses = math.floor(tonumber(rec.losses) or 0),
                        draws = math.floor(tonumber(rec.draws) or 0),
                    }
                else
                    data.vs.records[idx] = nil
                end
                changed = true
            end
        end
    end
    if type(delta.time_records) == "table" then
        for key, rec in pairs(delta.time_records) do
            local z_s, a_s, r_s = tostring(key):match("^(%d+):(%d+):(%d+)$")
            if z_s and a_s and r_s and type(rec) == "table" then
                local sid = schema.stage_id_for(tonumber(z_s), tonumber(a_s))
                local r1 = tonumber(r_s) + 1
                if sid ~= nil and r1 >= 1 and r1 <= schema.MAX_TIME_RECORDS then
                    if type(data.time_records[sid]) ~= "table" then
                        data.time_records[sid] = {}
                    end
                    local list = data.time_records[sid]
                    for k = 1, r1 do
                        if list[k] == nil then
                            list[k] = { time = schema.COURSE_TIME_LIMIT, leader = "", partner = "" }
                        end
                    end
                    local c1 = tonumber(rec.character1)
                    local c2 = tonumber(rec.character2)
                    -- Preserve custom string character IDs when C byte is 0xFF and time matches!
                    local prev = list[r1]
                    local new_t = math.floor(tonumber(rec.time) or schema.COURSE_TIME_LIMIT)
                    local l = (c1 ~= nil and schema.VANILLA_CHARS[c1]) or ((c1 == 0xFF and prev.time == new_t) and prev.leader or "")
                    local p = (c2 ~= nil and schema.VANILLA_CHARS[c2]) or ((c2 == 0xFF and prev.time == new_t) and prev.partner or "")
                    list[r1] = { time = new_t, leader = l, partner = p }
                    changed = true
                end
            end
        end
    end
    if type(delta.buttons) == "table" then
        data.options.buttons.jump = math.floor(tonumber(delta.buttons.jump) or schema.A_BUTTON)
        data.options.buttons.attack = math.floor(tonumber(delta.buttons.attack) or schema.B_BUTTON)
        data.options.buttons.trick = math.floor(tonumber(delta.buttons.trick) or schema.R_BUTTON)
        changed = true
    end
    if delta.difficulty ~= nil then
        data.options.difficulty = math.floor(tonumber(delta.difficulty) or 0)
        changed = true
    end
    if delta.disable_time_limit ~= nil then
        data.options.time_limit_disabled = (delta.disable_time_limit == true)
        changed = true
    end
    if delta.language ~= nil then
        local slot = math.floor(tonumber(delta.language) or 1)
        if slot < 0 or slot > 5 then slot = 1 end
        data.options.language = slot
        data.options.language_id = schema.language_code_for_slot(slot)
        changed = true
    end

    if changed then
        schema.validate(data, data.campaign, data.slot)
    end
    return changed
end

return M
