-- Vanilla Sonic Advance 3 Save Schema (v2).
--
-- Defines the canonical string-keyed save layout, defaults (`new_game`),
-- validation/normalization (respecting hand-edited Lua saves without ever
-- stripping unknown/disabled mod keys), 100% completion (`complete`), and
-- deterministic time-record / VS-record helpers.

local M = {}

M.SCHEMA_VERSION = 2
M.COURSE_TIME_LIMIT = 36000 -- 10:00.00 in 60 Hz frames
M.MAX_TIME_RECORDS = 5
M.MAX_VS_RECORDS = 10
M.MAX_PLAYER_NAME_LEN = 6
M.CHAO_PER_VANILLA_ZONE = 10
M.CHAO_ALL_MASK = 0x3FF
M.EMERALDS_ALL_MASK = 0x7F

-- GBA button bit constants (matching include/gba/defines.h)
M.A_BUTTON = 0x0001
M.B_BUTTON = 0x0002
M.R_BUTTON = 0x0100

-- Vanilla characters indexed 0..4 (matching include/constants/characters.h)
M.VANILLA_CHARS = {
    [0] = "sonic",
    [1] = "cream",
    [2] = "tails",
    [3] = "knuckles",
    [4] = "amy",
}
M.CHAR_TO_VANILLA_INDEX = {
    sonic = 0,
    cream = 1,
    tails = 2,
    knuckles = 3,
    amy = 4,
}

-- Vanilla worlds indexed 0..8 (0..6 course zones, 7 Altar Emerald, 8 Nonaggression)
M.VANILLA_WORLDS = {
    [0] = "route_99",
    [1] = "sunset_hill",
    [2] = "ocean_base",
    [3] = "toy_kingdom",
    [4] = "twinkle_snow",
    [5] = "cyber_track",
    [6] = "chaos_angel",
    [7] = "altar_emerald",
    [8] = "nonaggression",
}
M.WORLD_TO_VANILLA_ZONE = {
    route_99 = 0,
    sunset_hill = 1,
    ocean_base = 2,
    toy_kingdom = 3,
    twinkle_snow = 4,
    cyber_track = 5,
    chaos_angel = 6,
    altar_emerald = 7,
    nonaggression = 8,
    -- Legacy zone_1..zone_7 aliases accepted on hand-edit/migration
    zone_1 = 0,
    zone_2 = 1,
    zone_3 = 2,
    zone_4 = 3,
    zone_5 = 4,
    zone_6 = 5,
    zone_7 = 6,
    extra_zone = 7,
}

M.ACT_SUFFIXES = {
    [0] = "act_1",
    [1] = "act_2",
    [2] = "act_3",
    [3] = "boss",
    [4] = "bonus_capsule",
    [5] = "bonus_enemies",
    [6] = "extra",
}
M.ACT_BITS = {
    act_1 = 0x01,
    act_2 = 0x02,
    act_3 = 0x04,
    boss = 0x08,
    bonus_capsule = 0x10,
    bonus_enemies = 0x20,
    extra = 0x40,
}

local LANGUAGE_NAMES = {
    japanese = 0, jp = 0, ja = 0,
    english = 1, en = 1,
    german = 2, de = 2,
    french = 3, fr = 3,
    spanish = 4, es = 4,
    italian = 5, it = 5,
}

local SLOT_TO_CODE = {
    [0] = "jp",
    [1] = "en",
    [2] = "de",
    [3] = "fr",
    [4] = "es",
    [5] = "it",
}

function M.language_code_for_slot(slot)
    local s = math.floor(tonumber(slot) or 1)
    return SLOT_TO_CODE[s] or "en"
end

function M.canonical_language_id(val)
    if type(val) == "number" then
        return M.language_code_for_slot(val)
    end
    if type(val) == "string" and val ~= "" then
        local slot = LANGUAGE_NAMES[val:lower()]
        if slot ~= nil then
            return SLOT_TO_CODE[slot]
        end
        return val
    end
    return "en"
end

function M.resolve_language_fallback_slot(code)
    if type(code) == "string" and code ~= "" then
        if sa3 and sa3.languages and sa3.languages.fallback_slot then
            local ok, s = pcall(sa3.languages.fallback_slot, code)
            if ok and type(s) == "number" then
                s = math.floor(s)
                if s >= 0 and s <= 5 then
                    return s
                end
            end
        end
        return LANGUAGE_NAMES[code:lower()] or 1
    end
    return 1
end

local DIFFICULTY_NAMES = {
    normal = 0,
    easy = 1,
}

function M.canonical_world_id(world_or_zone)
    if type(world_or_zone) == "number" then
        local z = math.floor(world_or_zone)
        return M.VANILLA_WORLDS[z]
    end
    if type(world_or_zone) == "string" then
        local z = M.WORLD_TO_VANILLA_ZONE[world_or_zone]
        if z ~= nil and M.VANILLA_WORLDS[z] ~= nil then
            return M.VANILLA_WORLDS[z]
        end
        return world_or_zone
    end
    return nil
end

function M.stage_id_for(zone_or_world, act_index)
    local wid = M.canonical_world_id(zone_or_world)
    local suf = M.ACT_SUFFIXES[act_index]
    if wid == nil or suf == nil then
        return nil
    end
    return wid .. "." .. suf
end

local STAGE_SUFFIX_ALIASES = {
    ["1"] = "act_1",
    ["2"] = "act_2",
    ["3"] = "act_3",
    act_1 = "act_1",
    act_2 = "act_2",
    act_3 = "act_3",
    boss = "boss",
    bonus_capsule = "bonus_capsule",
    bonus_enemy = "bonus_enemies",
    bonus_enemies = "bonus_enemies",
    special = "special",
    extra = "extra",
}

local DIRECT_STAGE_ALIASES = {
    altar_emerald = "altar_emerald.boss",
    nonaggression = "nonaggression.boss",
}

function M.canonical_stage_id(stage_id)
    if type(stage_id) ~= "string" or stage_id == "" then
        return nil
    end
    local direct = DIRECT_STAGE_ALIASES[stage_id]
    if direct ~= nil then
        return direct
    end
    local hz = stage_id:match("^zone_([1-7])_act_hub$") or stage_id:match("^zone_([1-7])_hub$")
    if hz ~= nil then
        return "zone_" .. hz .. "_hub"
    end
    local wid_hub = stage_id:match("^([^%.]+)%.hub$")
    if wid_hub ~= nil then
        local z = M.WORLD_TO_VANILLA_ZONE[wid_hub]
        if z ~= nil and z >= 0 and z <= 6 then
            return "zone_" .. tostring(z + 1) .. "_hub"
        end
    end
    local z_str, suf = stage_id:match("^zone_([1-7])_act_([%w_]+)$")
    if z_str ~= nil and suf ~= nil then
        local wid = M.VANILLA_WORLDS[tonumber(z_str) - 1]
        local mapped = STAGE_SUFFIX_ALIASES[suf]
        if wid ~= nil and mapped ~= nil then
            return wid .. "." .. mapped
        end
    end
    local sz = stage_id:match("^zone_([1-7])_special$")
    if sz ~= nil then
        local wid = M.VANILLA_WORLDS[tonumber(sz) - 1]
        if wid ~= nil then
            return wid .. ".special"
        end
    end
    local wid_dot, act_dot = stage_id:match("^([^%.]+)%.([%w_]+)$")
    if wid_dot ~= nil and act_dot ~= nil then
        local cwid = M.canonical_world_id(wid_dot)
        local mapped = STAGE_SUFFIX_ALIASES[act_dot]
        if cwid ~= nil and mapped ~= nil and M.WORLD_TO_VANILLA_ZONE[cwid] ~= nil then
            return cwid .. "." .. mapped
        end
    end
    return stage_id
end

function M.list_contains(list, val)
    if type(list) ~= "table" then
        return false
    end
    for i = 1, #list do
        if list[i] == val then
            return true
        end
    end
    return false
end

function M.list_set_present(list, val, present)
    if type(val) ~= "string" or val == "" then
        return false
    end
    local idx = nil
    for i = 1, #list do
        if list[i] == val then
            idx = i
            break
        end
    end
    if present then
        if idx == nil then
            list[#list + 1] = val
            return true
        end
        return false
    else
        if idx ~= nil then
            table.remove(list, idx)
            return true
        end
        return false
    end
end

-- Normalize a Chao entry for one world (accepts integer bitmask, 0-based bool table,
-- or list of indices). Always produces a clean table `{ [0] = true, ... }`.
function M.normalize_chao_world(val)
    local out = {}
    if type(val) == "number" then
        local mask = math.floor(val)
        if mask < 0 then mask = 0 end
        for b = 0, 31 do
            if (mask & (1 << b)) ~= 0 then
                out[b] = true
            end
        end
        return out
    elseif type(val) == "string" then
        if val:lower() == "all" then
            for b = 0, M.CHAO_PER_VANILLA_ZONE - 1 do
                out[b] = true
            end
        end
        return out
    elseif type(val) == "table" then
        for k, v in pairs(val) do
            if type(k) == "number" and k >= 0 and k == math.floor(k) then
                if v == true then
                    out[k] = true
                elseif type(v) == "number" and v >= 0 and v == math.floor(v) and v ~= 0 then
                    -- Also tolerate `{ 0, 1, 2 }` index lists when keys are 1..n and values are numbers
                    if val[0] == nil and type(val[1]) == "number" then
                        out[v] = true
                    end
                end
            end
        end
    end
    return out
end

function M.chao_world_to_mask(entry)
    if type(entry) == "number" then
        return math.floor(entry) & M.CHAO_ALL_MASK
    end
    if type(entry) ~= "table" then
        return 0
    end
    local mask = 0
    for idx, collected in pairs(entry) do
        if collected == true and type(idx) == "number" and idx >= 0 and idx < 16 and idx == math.floor(idx) then
            mask = mask | (1 << idx)
        end
    end
    return mask & M.CHAO_ALL_MASK
end

function M.chao_world_count(entry)
    if type(entry) == "number" then
        local m = math.floor(entry)
        local c = 0
        for b = 0, 31 do
            if (m & (1 << b)) ~= 0 then
                c = c + 1
            end
        end
        return c
    end
    if type(entry) ~= "table" then
        return 0
    end
    local c = 0
    for _, collected in pairs(entry) do
        if collected == true then
            c = c + 1
        end
    end
    return c
end

function M.emerald_mask(emeralds_tbl)
    if type(emeralds_tbl) == "number" then
        return math.floor(emeralds_tbl) & M.EMERALDS_ALL_MASK
    end
    if type(emeralds_tbl) ~= "table" then
        return 0
    end
    local mask = 0
    for e = 0, 6 do
        if emeralds_tbl["emerald_" .. tostring(e)] == true then
            mask = mask | (1 << e)
        end
    end
    return mask & M.EMERALDS_ALL_MASK
end

function M.set_emerald_mask(emeralds_tbl, mask)
    mask = math.floor(tonumber(mask) or 0) & M.EMERALDS_ALL_MASK
    for e = 0, 6 do
        emeralds_tbl["emerald_" .. tostring(e)] = ((mask & (1 << e)) ~= 0)
    end
end

function M.stage_medals_to_bits(stage_entry)
    if type(stage_entry) ~= "table" then
        return 0
    end
    local m = stage_entry.medals
    local bronze = (type(m) == "table" and m.bronze == true) or stage_entry.bronze == true
    local silver = (type(m) == "table" and m.silver == true) or stage_entry.silver == true
    local gold = (type(m) == "table" and m.gold == true) or stage_entry.gold == true
    local bits = 0
    if bronze then bits = bits | 0x01 end
    if silver then bits = bits | 0x02 end
    if gold then bits = bits | 0x04 end
    return bits
end

function M.apply_stage_medal_bits(stage_entry, bits)
    bits = math.floor(tonumber(bits) or 0) & 0x07
    stage_entry.medals = {
        bronze = (bits & 0x01) ~= 0,
        silver = (bits & 0x02) ~= 0,
        gold = (bits & 0x04) ~= 0,
    }
    stage_entry.bronze = stage_entry.medals.bronze
    stage_entry.silver = stage_entry.medals.silver
    stage_entry.gold = stage_entry.medals.gold
end

--- Creates a fresh default vanilla save data table (replaces C ClearSaveRaw).
--- Returns true when the campaign uses the vanilla Chaos Emeralds collectible set
--- (`collectible_namespace == "sa3.emeralds"` / `"chaos_emeralds"` or default vanilla).
--- Custom campaigns that declare another collectible namespace (or `emeralds = false`)
--- do not get 7 vanilla Chaos Emeralds forced into their save tables.
function M.campaign_uses_vanilla_emeralds(campaign_id)
    local cid = (type(campaign_id) == "string" and campaign_id ~= "") and campaign_id or "vanilla"
    if sa3 and sa3.campaigns and sa3.campaigns.get then
        local lookup = (cid == "vanilla") and "vanilla_sa3" or cid
        local ok, cdef = pcall(sa3.campaigns.get, lookup)
        if ok and type(cdef) == "table" then
            if cdef.emeralds == false then
                return false
            end
            if type(cdef.emeralds) == "table" then
                if cdef.emeralds.count == 0 then
                    return false
                end
                if type(cdef.emeralds.namespace) == "string"
                    and cdef.emeralds.namespace ~= ""
                    and cdef.emeralds.namespace ~= "sa3.emeralds"
                    and cdef.emeralds.namespace ~= "chaos_emeralds" then
                    return false
                end
            end
            if type(cdef.chapters) == "table" and #cdef.chapters > 0 then
                local ch = cdef.chapters[1]
                if type(ch) == "table" and ch.collectible_namespace ~= nil then
                    return ch.collectible_namespace == "sa3.emeralds"
                        or ch.collectible_namespace == "chaos_emeralds"
                end
            end
        end
    end
    return true
end

function M.defaults(player_id, campaign_id, slot)
    local pid = math.floor(tonumber(player_id) or 0)
    if pid < 0 then pid = 0 end

    local cid = campaign_id or "vanilla"
    local chao = {}
    local special_keys = {}
    local use_emeralds = M.campaign_uses_vanilla_emeralds(cid)
    local chaos_emeralds = use_emeralds and {} or nil
    for z = 0, 6 do
        local wid = M.VANILLA_WORLDS[z]
        chao[wid] = {}
        special_keys[wid] = 0
        if chaos_emeralds ~= nil then
            chaos_emeralds["emerald_" .. tostring(z)] = false
        end
    end

    local collectibles = {
        chao = chao,
        special_keys = special_keys,
    }
    if chaos_emeralds ~= nil then
        collectibles.chaos_emeralds = chaos_emeralds
    end

    return {
        version = M.SCHEMA_VERSION,
        campaign = cid,
        slot = math.floor(tonumber(slot) or 0),
        player = {
            id = pid,
            name = {},
        },
        bookmark = {
            chapter = "sa3",
            world = "route_99",
            hub = "zone_1_hub",
            leader = "sonic",
            partner = "tails",
        },
        unlocked_characters = { "sonic", "tails" },
        unlocked_worlds = { "route_99" },
        unlocked_zones = 1,
        continue_world = "route_99",
        stages = {},
        collectibles = collectibles,
        time_records = {},
        vs = {
            wins = 0,
            losses = 0,
            draws = 0,
            records = {},
        },
        options = {
            difficulty = 0,
            language = 1,
            language_id = "en",
            time_limit_disabled = false,
            buttons = {
                jump = M.A_BUTTON,
                attack = M.B_BUTTON,
                trick = M.R_BUTTON,
            },
        },
        story = {
            unlock_flags = 0,
            story_flags = 0,
            lives = 2,
        },
        flags = {},
        custom = {},
    }
end

local function clamp_int(v, lo, hi, fallback)
    local n = tonumber(v)
    if n == nil or n ~= n then
        return fallback
    end
    n = math.floor(n)
    if n < lo then return lo end
    if n > hi then return hi end
    return n
end

local function normalize_glyph_name(tbl)
    local out = {}
    if type(tbl) ~= "table" then
        return out
    end
    local n = math.min(#tbl, M.MAX_PLAYER_NAME_LEN)
    for i = 1, n do
        local code = math.floor(tonumber(tbl[i]) or 0xFFFF)
        if code == 0xFFFF or code < 0 then
            break
        end
        if code >= 270 then
            code = 0x00F1
        end
        out[#out + 1] = code
    end
    return out
end

--- Validates & normalizes a save table in place without EVER removing unknown
--- mod keys, custom characters, custom worlds, custom stages, or collectibles.
function M.validate(data, campaign_id, slot)
    if type(data) ~= "table" then
        return M.defaults(0, campaign_id, slot)
    end

    data.version = M.SCHEMA_VERSION
    if type(data.campaign) ~= "string" or data.campaign == "" then
        data.campaign = campaign_id or "vanilla"
    end
    data.slot = clamp_int(data.slot, 0, 999, slot or 0)

    -- Player identity
    if type(data.player) ~= "table" then
        data.player = { id = 0, name = {} }
    end
    data.player.id = math.floor(tonumber(data.player.id) or 0)
    if data.player.id < 0 then data.player.id = 0 end
    data.player.name = normalize_glyph_name(data.player.name)

    -- Bookmark
    if type(data.bookmark) ~= "table" then
        data.bookmark = {}
    end
    if type(data.bookmark.chapter) ~= "string" then data.bookmark.chapter = "sa3" end
    if type(data.bookmark.world) ~= "string" or data.bookmark.world == "" then
        data.bookmark.world = "route_99"
    end
    if type(data.bookmark.hub) ~= "string" then
        data.bookmark.hub = "zone_1_hub"
    else
        data.bookmark.hub = M.canonical_stage_id(data.bookmark.hub) or data.bookmark.hub
    end
    if type(data.bookmark.leader) ~= "string" then data.bookmark.leader = "" end
    if type(data.bookmark.partner) ~= "string" then data.bookmark.partner = "" end

    -- Unlocked characters (preserve all string IDs, deduplicated; also accept hand-edited bitmask)
    if type(data.unlocked_characters) == "number" then
        local bits = math.floor(data.unlocked_characters)
        local list = {}
        for i = 0, 4 do
            if (bits & (1 << i)) ~= 0 then
                list[#list + 1] = M.VANILLA_CHARS[i]
            end
        end
        data.unlocked_characters = list
    elseif type(data.unlocked_characters) ~= "table" then
        data.unlocked_characters = { "sonic", "tails" }
    else
        local clean = {}
        local seen = {}
        for i = 1, #data.unlocked_characters do
            local id = data.unlocked_characters[i]
            if type(id) == "string" and id ~= "" and not seen[id] then
                seen[id] = true
                clean[#clean + 1] = id
            end
        end
        data.unlocked_characters = clean
    end

    -- Unlocked worlds & unlocked_zones sync
    if type(data.unlocked_worlds) ~= "table" then
        data.unlocked_worlds = { "route_99" }
    else
        local clean = {}
        local seen = {}
        for i = 1, #data.unlocked_worlds do
            local wid = data.unlocked_worlds[i]
            if type(wid) == "string" and wid ~= "" then
                wid = M.canonical_world_id(wid) or wid
                if not seen[wid] then
                    seen[wid] = true
                    clean[#clean + 1] = wid
                end
            end
        end
        data.unlocked_worlds = clean
    end

    local highest_vanilla = 1
    for i = 1, #data.unlocked_worlds do
        local z = M.WORLD_TO_VANILLA_ZONE[data.unlocked_worlds[i]]
        if z ~= nil and (z + 1) > highest_vanilla then
            highest_vanilla = z + 1
        end
    end
    local uz = clamp_int(data.unlocked_zones, 1, 9, highest_vanilla)
    if uz < highest_vanilla then
        uz = highest_vanilla
    end
    data.unlocked_zones = uz
    for z = 0, uz - 1 do
        local wid = M.VANILLA_WORLDS[z]
        if wid ~= nil then
            M.list_set_present(data.unlocked_worlds, wid, true)
        end
    end

    -- Continue world (supports hand-edited continue_zone integer or continue_world string)
    if type(data.continue_world) ~= "string" or data.continue_world == "" then
        data.continue_world = "route_99"
    else
        data.continue_world = M.canonical_world_id(data.continue_world) or data.continue_world
    end

    -- Stages
    if type(data.stages) ~= "table" then
        data.stages = {}
    end
    local stage_renames = {}
    for sid, entry in pairs(data.stages) do
        if type(entry) == "table" then
            entry.cleared = (entry.cleared == true)
            local mb = M.stage_medals_to_bits(entry)
            M.apply_stage_medal_bits(entry, mb)
        elseif entry == true then
            data.stages[sid] = {
                cleared = true,
                medals = { bronze = false, silver = false, gold = false },
                bronze = false,
                silver = false,
                gold = false,
            }
        end
        if type(sid) == "string" then
            local canon = M.canonical_stage_id(sid)
            if canon ~= nil and canon ~= sid then
                stage_renames[#stage_renames + 1] = { raw = sid, canon = canon, entry = data.stages[sid] }
            end
        end
    end
    for i = 1, #stage_renames do
        local item = stage_renames[i]
        data.stages[item.raw] = nil
        if type(item.entry) == "table" then
            local cur = data.stages[item.canon]
            if type(cur) == "table" then
                cur.cleared = (cur.cleared == true) or (item.entry.cleared == true)
                local merged_bits = M.stage_medals_to_bits(cur) | M.stage_medals_to_bits(item.entry)
                M.apply_stage_medal_bits(cur, merged_bits)
            else
                data.stages[item.canon] = item.entry
            end
        end
    end

    -- Collectibles (preserve any custom mod namespaces verbatim!)
    if type(data.collectibles) ~= "table" then
        data.collectibles = {}
    end
    if type(data.collectibles.chao) ~= "table" then
        data.collectibles.chao = {}
    end
    -- Fold any flat `"route_99:3" = true` keys into canonical `chao["route_99"][3] = true`
    local flat_chao_keys = {}
    for k, v in pairs(data.collectibles.chao) do
        if type(k) == "string" then
            local wid, idx_str = k:match("^([^:]+):(%d+)$")
            if wid ~= nil and idx_str ~= nil then
                flat_chao_keys[#flat_chao_keys + 1] = { raw = k, wid = M.canonical_world_id(wid) or wid, idx = tonumber(idx_str), val = v }
            end
        end
    end
    for i = 1, #flat_chao_keys do
        local item = flat_chao_keys[i]
        data.collectibles.chao[item.raw] = nil
        local bucket = M.normalize_chao_world(data.collectibles.chao[item.wid])
        if item.val == true then
            bucket[item.idx] = true
        elseif item.val == false then
            bucket[item.idx] = nil
        end
        data.collectibles.chao[item.wid] = bucket
    end
    local chao_renames = {}
    for k, v in pairs(data.collectibles.chao) do
        if type(k) == "string" then
            local canon = M.canonical_world_id(k) or k
            local norm = M.normalize_chao_world(v)
            if canon ~= k then
                chao_renames[#chao_renames + 1] = { raw = k, canon = canon, norm = norm }
            else
                data.collectibles.chao[k] = norm
            end
        end
    end
    for i = 1, #chao_renames do
        local item = chao_renames[i]
        data.collectibles.chao[item.raw] = nil
        local existing = M.normalize_chao_world(data.collectibles.chao[item.canon])
        for idx, flag in pairs(item.norm) do
            if flag then existing[idx] = true end
        end
        data.collectibles.chao[item.canon] = existing
    end
    for z = 0, 6 do
        local wid = M.VANILLA_WORLDS[z]
        if type(data.collectibles.chao[wid]) ~= "table" then
            data.collectibles.chao[wid] = {}
        end
    end

    if type(data.collectibles.special_keys) ~= "table" then
        data.collectibles.special_keys = {}
    end
    for z = 0, 6 do
        local wid = M.VANILLA_WORLDS[z]
        data.collectibles.special_keys[wid] = clamp_int(data.collectibles.special_keys[wid], 0, 255, 0)
    end

    -- Campaign-defined Chaos Emeralds: only seed when the active campaign uses vanilla emeralds
    -- or when the save already carries a `chaos_emeralds` entry (preserving unknown custom keys).
    local use_vanilla_emeralds = M.campaign_uses_vanilla_emeralds(data.campaign)
    if type(data.collectibles.chaos_emeralds) == "number" then
        local m = math.floor(data.collectibles.chaos_emeralds)
        local em = {}
        M.set_emerald_mask(em, m)
        data.collectibles.chaos_emeralds = em
    elseif type(data.collectibles.chaos_emeralds) == "table" then
        local em = data.collectibles.chaos_emeralds
        -- Fix legacy 1-based emerald_1..7 tables when emerald_0 is absent and emerald_7 is present
        if em["emerald_0"] == nil and em["emerald_7"] ~= nil then
            for e = 0, 6 do
                em["emerald_" .. tostring(e)] = (em["emerald_" .. tostring(e + 1)] == true)
            end
            em["emerald_7"] = nil
        end
        if use_vanilla_emeralds then
            for e = 0, 6 do
                local key = "emerald_" .. tostring(e)
                em[key] = (em[key] == true)
            end
        end
    elseif use_vanilla_emeralds then
        local em = {}
        M.set_emerald_mask(em, 0)
        data.collectibles.chaos_emeralds = em
    end

    -- Time records (preserve unknown stage IDs and unknown character string IDs!)
    if type(data.time_records) ~= "table" then
        data.time_records = {}
    end
    local tr_renames = {}
    for sid, list in pairs(data.time_records) do
        if type(list) == "table" then
            for i = 1, #list do
                local rec = list[i]
                if type(rec) == "table" then
                    rec.time = clamp_int(rec.time, 0, 0xFFFF, M.COURSE_TIME_LIMIT)
                    if type(rec.leader) ~= "string" then
                        rec.leader = type(rec.character1) == "string" and rec.character1 or ""
                    end
                    if type(rec.partner) ~= "string" then
                        rec.partner = type(rec.character2) == "string" and rec.character2 or ""
                    end
                end
            end
            if type(sid) == "string" then
                local canon = M.canonical_stage_id(sid)
                if canon ~= nil and canon ~= sid then
                    tr_renames[#tr_renames + 1] = { raw = sid, canon = canon, list = list }
                end
            end
        end
    end
    for i = 1, #tr_renames do
        local item = tr_renames[i]
        data.time_records[item.raw] = nil
        if data.time_records[item.canon] == nil then
            data.time_records[item.canon] = item.list
        else
            for j = 1, #item.list do
                local rec = item.list[j]
                if type(rec) == "table" and rec.time ~= nil then
                    M.insert_time_record(data, item.canon, rec.time, rec.leader or "", rec.partner or "")
                end
            end
        end
    end

    -- VS records
    if type(data.vs) ~= "table" then
        data.vs = { wins = 0, losses = 0, draws = 0, records = {} }
    end
    data.vs.wins = clamp_int(data.vs.wins, 0, 255, 0)
    data.vs.losses = clamp_int(data.vs.losses, 0, 255, 0)
    data.vs.draws = clamp_int(data.vs.draws, 0, 255, 0)
    if type(data.vs.records) ~= "table" then
        data.vs.records = {}
    end
    for i = 1, M.MAX_VS_RECORDS do
        local r = data.vs.records[i]
        if type(r) == "table" then
            r.player_id = math.floor(tonumber(r.player_id) or 0)
            if r.player_id < 0 then r.player_id = 0 end
            r.wins = clamp_int(r.wins, 0, 255, 0)
            r.losses = clamp_int(r.losses, 0, 255, 0)
            r.draws = clamp_int(r.draws, 0, 255, 0)
            r.name = normalize_glyph_name(r.name)
        end
    end

    -- Options (difficulty, language, time_limit_disabled, button config)
    if type(data.options) ~= "table" then
        data.options = {}
    end
    if type(data.options.difficulty) == "string" then
        data.options.difficulty = DIFFICULTY_NAMES[data.options.difficulty:lower()] or 0
    else
        data.options.difficulty = clamp_int(data.options.difficulty, 0, 1, 0)
    end
    if type(data.options.language) == "string" then
        local mapped = LANGUAGE_NAMES[data.options.language:lower()]
        if mapped ~= nil then
            data.options.language = mapped
            if type(data.options.language_id) ~= "string" or data.options.language_id == "" then
                data.options.language_id = M.language_code_for_slot(mapped)
            end
        else
            if type(data.options.language_id) ~= "string" or data.options.language_id == "" then
                data.options.language_id = data.options.language
            end
            data.options.language = M.resolve_language_fallback_slot(data.options.language)
        end
    else
        data.options.language = clamp_int(data.options.language, 0, 5, 1)
    end
    if type(data.options.language_id) ~= "string" or data.options.language_id == "" then
        data.options.language_id = M.language_code_for_slot(data.options.language)
    else
        data.options.language_id = M.canonical_language_id(data.options.language_id)
        local registered = true
        if sa3 and sa3.languages and sa3.languages.index_of then
            local ok, idx = pcall(sa3.languages.index_of, data.options.language_id)
            registered = ok and (idx ~= nil)
        end
        if registered then
            data.options.language = M.resolve_language_fallback_slot(data.options.language_id)
        end
    end
    data.options.time_limit_disabled = (data.options.time_limit_disabled == true)
    if type(data.options.buttons) ~= "table" then
        data.options.buttons = { jump = M.A_BUTTON, attack = M.B_BUTTON, trick = M.R_BUTTON }
    end
    local j = math.floor(tonumber(data.options.buttons.jump) or 0)
    local a = math.floor(tonumber(data.options.buttons.attack) or 0)
    local t = math.floor(tonumber(data.options.buttons.trick) or 0)
    local valid_btn = function(b) return b == M.A_BUTTON or b == M.B_BUTTON or b == M.R_BUTTON end
    if not (valid_btn(j) and valid_btn(a) and valid_btn(t)
            and (j | a | t) == (M.A_BUTTON | M.B_BUTTON | M.R_BUTTON)) then
        data.options.buttons.jump = M.A_BUTTON
        data.options.buttons.attack = M.B_BUTTON
        data.options.buttons.trick = M.R_BUTTON
    else
        data.options.buttons.jump = j
        data.options.buttons.attack = a
        data.options.buttons.trick = t
    end

    -- Story flags & lives
    if type(data.story) ~= "table" then
        data.story = {}
    end
    data.story.unlock_flags = clamp_int(data.story.unlock_flags, 0, 0x7F, 0) & 0x07
    data.story.story_flags = clamp_int(data.story.story_flags, 0, 0xFFFF, 0) & 0x0031
    data.story.lives = clamp_int(data.story.lives, 0, 255, 2)

    -- Flags & custom mod data (preserved untouched)
    if type(data.flags) ~= "table" then
        data.flags = {}
    end
    if type(data.custom) ~= "table" then
        data.custom = {}
    end

    return data
end

--- Marks a save 100% completed via Lua (replaces C SaveGame_GrantFullCompletion & ModLoader_CompleteSaveKeepingIdentity).
--- Unlocks all vanilla & enabled custom characters, all vanilla & registered worlds,
--- all stages + Gold/Silver/Bronze medals, all Chao, 9 Special Keys per zone, all Chaos Emeralds,
--- Sound Test / Boss Time Attack / Extra Boss flags, and 9 lives.
--- When `keep_identity` is true (default), preserves player id/name, language, buttons, records, and custom data.
function M.complete(data, keep_identity)
    if keep_identity == nil then
        keep_identity = true
    end
    local saved_id = data.player and data.player.id or 0
    local saved_name = data.player and data.player.name or {}
    local had_name = type(saved_name) == "table" and #saved_name > 0
    local saved_lang = data.options and data.options.language or 1
    local saved_lang_id = data.options and data.options.language_id or M.language_code_for_slot(saved_lang)
    local saved_buttons = data.options and data.options.buttons or nil

    -- Unlock all 5 vanilla characters + any enabled custom characters in sa3.characters
    for i = 0, 4 do
        M.list_set_present(data.unlocked_characters, M.VANILLA_CHARS[i], true)
    end
    if sa3 and sa3.characters and sa3.characters.list then
        local ok, chars = pcall(sa3.characters.list)
        if ok and type(chars) == "table" then
            for i = 1, #chars do
                local cid = chars[i]
                if type(cid) == "string" and cid ~= "" then
                    M.list_set_present(data.unlocked_characters, cid, true)
                end
            end
        end
    end

    -- Unlock all 9 vanilla worlds + any registered mod worlds
    for z = 0, 8 do
        M.list_set_present(data.unlocked_worlds, M.VANILLA_WORLDS[z], true)
    end
    data.unlocked_zones = 9
    data.continue_world = "route_99"

    if sa3 and sa3.worlds and sa3.worlds.list then
        local ok, worlds = pcall(sa3.worlds.list)
        if ok and type(worlds) == "table" then
            for i = 1, #worlds do
                local wid = worlds[i]
                if type(wid) == "string" and wid ~= "" then
                    M.list_set_present(data.unlocked_worlds, wid, true)
                end
            end
        end
    end

    -- All vanilla stages (acts 1-3, boss, bonus games, extra) + Gold/Silver/Bronze medals
    for z = 0, 8 do
        local wid = M.VANILLA_WORLDS[z]
        for a = 0, 6 do
            local sid = wid .. "." .. M.ACT_SUFFIXES[a]
            local entry = data.stages[sid]
            if type(entry) ~= "table" then
                entry = {}
                data.stages[sid] = entry
            end
            entry.cleared = true
            if a <= 3 then
                M.apply_stage_medal_bits(entry, 0x07)
            end
        end
    end

    -- All 70 vanilla Chao, 9 Special Keys per zone, and campaign Chaos Emeralds (when used)
    local use_vanilla_emeralds = M.campaign_uses_vanilla_emeralds(data.campaign)
        or type(data.collectibles.chaos_emeralds) == "table"
    if use_vanilla_emeralds and type(data.collectibles.chaos_emeralds) ~= "table" then
        data.collectibles.chaos_emeralds = {}
    end
    for z = 0, 6 do
        local wid = M.VANILLA_WORLDS[z]
        local chao_set = {}
        for c = 0, M.CHAO_PER_VANILLA_ZONE - 1 do
            chao_set[c] = true
        end
        data.collectibles.chao[wid] = chao_set
        data.collectibles.special_keys[wid] = 9
        if use_vanilla_emeralds then
            data.collectibles.chaos_emeralds["emerald_" .. tostring(z)] = true
        end
    end

    -- Also fill any custom worlds that declare Chao collectibles
    if sa3 and sa3.worlds and sa3.worlds.list and sa3.worlds.get then
        local ok, worlds = pcall(sa3.worlds.list)
        if ok and type(worlds) == "table" then
            for i = 1, #worlds do
                local wid = worlds[i]
                local wok, wdef = pcall(sa3.worlds.get, wid)
                if wok and type(wdef) == "table" and type(wdef.collectibles) == "table" then
                    local chao_n = tonumber(wdef.collectibles.chao) or 0
                    if chao_n > 0 then
                        local cset = M.normalize_chao_world(data.collectibles.chao[wid])
                        for c = 0, chao_n - 1 do
                            cset[c] = true
                        end
                        data.collectibles.chao[wid] = cset
                    end
                end
            end
        end
    end

    data.story.unlock_flags = 0x07
    data.story.story_flags = 0x31
    data.story.lives = 9

    if keep_identity and had_name then
        data.player.id = saved_id
        data.player.name = saved_name
        data.options.language = saved_lang
        data.options.language_id = saved_lang_id
        if type(saved_buttons) == "table" then
            data.options.buttons = {
                jump = saved_buttons.jump or M.A_BUTTON,
                attack = saved_buttons.attack or M.B_BUTTON,
                trick = saved_buttons.trick or M.R_BUTTON,
            }
        end
    elseif not keep_identity then
        data.player.id = 0
        data.player.name = {}
        data.options.difficulty = 0
        data.options.time_limit_disabled = false
        data.options.language = 1
        data.options.language_id = "en"
        data.options.buttons = { jump = M.A_BUTTON, attack = M.B_BUTTON, trick = M.R_BUTTON }
        data.vs = { wins = 0, losses = 0, draws = 0, records = {} }
        data.time_records = {}
    end

    return M.validate(data, data.campaign, data.slot)
end

--- Rank-inserts a time record ascending by frame time into `data.time_records[stage_id]`.
--- Returns 1-based rank if inserted into top `max_records`, else nil.
function M.insert_time_record(data, stage_id, time_frames, leader_id, partner_id, max_records)
    max_records = max_records or M.MAX_TIME_RECORDS
    local t = clamp_int(time_frames, 0, 0xFFFF, M.COURSE_TIME_LIMIT)
    local l = type(leader_id) == "string" and leader_id or ""
    local p = type(partner_id) == "string" and partner_id or ""

    local list = data.time_records[stage_id]
    if type(list) ~= "table" then
        list = {}
    end

    -- Pad/normalize existing entries up to max_records
    local next_list = {}
    local inserted = false
    local rank = nil
    for i = 1, #list do
        if #next_list >= max_records then
            break
        end
        local cur = list[i]
        local cur_t = (type(cur) == "table" and tonumber(cur.time)) or M.COURSE_TIME_LIMIT
        if not inserted and t < cur_t then
            next_list[#next_list + 1] = { time = t, leader = l, partner = p }
            rank = #next_list
            inserted = true
        end
        if #next_list < max_records and type(cur) == "table" then
            next_list[#next_list + 1] = {
                time = clamp_int(cur_t, 0, 0xFFFF, M.COURSE_TIME_LIMIT),
                leader = type(cur.leader) == "string" and cur.leader or "",
                partner = type(cur.partner) == "string" and cur.partner or "",
            }
        end
    end
    if not inserted and #next_list < max_records then
        next_list[#next_list + 1] = { time = t, leader = l, partner = p }
        rank = #next_list
    end

    data.time_records[stage_id] = next_list
    return rank
end

return M
