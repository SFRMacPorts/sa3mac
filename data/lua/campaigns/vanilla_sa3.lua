-- Vanilla Sonic Advance 3 campaign (campaigns/vanilla_sa3.lua, id "vanilla_sa3").
--
-- Names every character, world, hub, and cutscene by string id (never by number).
-- When a vanilla character is disabled by a mod, this script skips its rescue scene,
-- counts only enabled characters in unlock checks, and filters initial_roster to
-- enabled characters. Mods may customize any field via sa3.campaigns.overwrite("vanilla_sa3", ...).

local function is_char_enabled(char_id)
    if sa3 == nil or sa3.characters == nil or sa3.characters.list == nil then
        return true
    end
    local list = sa3.characters.list()
    for i = 1, #list do
        local entry = list[i]
        if entry == char_id or (type(entry) == "table" and entry.id == char_id) then
            return true
        end
    end
    return false
end

local function is_char_unlocked(char_id)
    if sa3 ~= nil and sa3.characters ~= nil and sa3.characters.is_unlocked ~= nil then
        return sa3.characters.is_unlocked(char_id) == true
    end
    return false
end

local WORLD_ORDER = {
    "route_99",
    "sunset_hill",
    "ocean_base",
    "toy_kingdom",
    "twinkle_snow",
    "cyber_track",
    "chaos_angel",
    "altar_emerald",
    "nonaggression",
}

local ACT_RESCUES = {
    sunset_hill = { act = 3, char_id = "knuckles", cutscene_id = "unlock_knuckles" },
    toy_kingdom = { act = 3, char_id = "amy", cutscene_id = "unlock_amy" },
    cyber_track = { act = 3, char_id = "cream", cutscene_id = "unlock_cream" },
}

-- Vanilla Chaos Emeralds defined purely in campaign Lua (never hardcoded in C).
-- Custom campaigns may replace this table (e.g. Sol Emeralds, Time Stones, or 0 collectibles)
-- via `sa3.campaigns.add(...)` or `sa3.campaigns.overwrite("vanilla_sa3", ...)`.
local CHAOS_EMERALDS = {
    namespace = "chaos_emeralds",
    aliases = { "sa3.emeralds", "emerald" },
    key_prefix = "emerald_",
    total = 7,
    items = {
        { id = "emerald_0", index = 0, name = "Red Chaos Emerald",    color = "red",    world = "route_99",     sprite = "sp_stage_ui_emerald_red",    hud_variant = 0 },
        { id = "emerald_1", index = 1, name = "Blue Chaos Emerald",   color = "blue",   world = "sunset_hill",  sprite = "sp_stage_ui_emerald_blue",   hud_variant = 1 },
        { id = "emerald_2", index = 2, name = "Yellow Chaos Emerald", color = "yellow", world = "ocean_base",   sprite = "sp_stage_ui_emerald_yellow", hud_variant = 2 },
        { id = "emerald_3", index = 3, name = "Green Chaos Emerald",  color = "green",  world = "toy_kingdom",  sprite = "sp_stage_ui_emerald_green",  hud_variant = 3 },
        { id = "emerald_4", index = 4, name = "White Chaos Emerald",  color = "white",  world = "twinkle_snow", sprite = "sp_stage_ui_emerald_white",  hud_variant = 4 },
        { id = "emerald_5", index = 5, name = "Cyan Chaos Emerald",   color = "cyan",   world = "cyber_track",  sprite = "sp_stage_ui_emerald_cyan",   hud_variant = 5 },
        { id = "emerald_6", index = 6, name = "Purple Chaos Emerald", color = "purple", world = "chaos_angel",  sprite = "sp_stage_ui_emerald_purple", hud_variant = 6 },
    },
}

local function find_collectible_set(self, ns)
    local sets = self and self.collectibles
    if type(sets) ~= "table" then
        return nil
    end
    local target = ns
    if type(target) ~= "string" or target == "" then
        if type(self.chapters) == "table" and type(self.chapters[1]) == "table" then
            target = self.chapters[1].collectible_namespace
        end
    end
    if type(target) == "string" and target ~= "" then
        if type(sets[target]) == "table" then
            return sets[target]
        end
        for _, def in pairs(sets) do
            if type(def) == "table" then
                if def.namespace == target then
                    return def
                end
                if type(def.aliases) == "table" then
                    for i = 1, #def.aliases do
                        if def.aliases[i] == target then
                            return def
                        end
                    end
                end
            end
        end
    end
    return sets.chaos_emeralds
end

local function save_has_collectible(save, ns, key)
    local target = save or (sa3 and sa3.save)
    if target ~= nil and target.get_collectible ~= nil then
        local v = target:get_collectible(ns, key)
        return v == true or (type(v) == "number" and v ~= 0)
    end
    return false
end

local function next_world_id(world_id)
    for i = 1, #WORLD_ORDER - 1 do
        if WORLD_ORDER[i] == world_id then
            return WORLD_ORDER[i + 1]
        end
    end
    return nil
end

return {
    name = "Sonic Advance 3",
    description = "The vanilla Sonic Advance 3 seven-zone duo campaign.",

    chapters = {
        {
            id = "sa3",
            name = "Sonic Advance 3",
            team_size = 2,
            boss_style = "arena",
            hub_mode = "playable_stage",
            overworld_hub = "sonic_factory",
            collectible_namespace = "chaos_emeralds",
            hud_style = "sa3",
            title_card_style = "sa3",
            worlds = WORLD_ORDER,
            initial_roster = { "sonic", "tails" },
        },
    },

    collectibles = {
        chaos_emeralds = CHAOS_EMERALDS,
    },

    rescues = ACT_RESCUES,

    all_characters_unlocked = function()
        local cast = { "sonic", "tails", "knuckles", "cream", "amy" }
        for i = 1, #cast do
            local id = cast[i]
            if is_char_enabled(id) and not is_char_unlocked(id) then
                return false
            end
        end
        return true
    end,

    has_all_collectibles = function(self, save, ns)
        local set = find_collectible_set(self, ns)
        if type(set) ~= "table" then
            return false
        end
        local canon_ns = set.namespace or ns or "chaos_emeralds"
        local total = tonumber(set.total) or (type(set.items) == "table" and #set.items or 0)
        if total <= 0 then
            return false
        end
        if type(set.items) == "table" and #set.items > 0 then
            local limit = math.min(total, #set.items)
            for i = 1, limit do
                local item = set.items[i]
                local key = (type(item) == "table" and item.id) or ((set.key_prefix or "item_") .. tostring(i - 1))
                if not save_has_collectible(save, canon_ns, key) then
                    return false
                end
            end
            return true
        end
        local prefix = set.key_prefix or "item_"
        for i = 0, total - 1 do
            if not save_has_collectible(save, canon_ns, prefix .. tostring(i)) then
                return false
            end
        end
        return true
    end,

    special_stage_select_unlocked = function(self, save)
        return self:has_all_collectibles(save, "chaos_emeralds")
    end,

    true_ending_unlocked = function(self, save)
        return self:has_all_collectibles(save, "chaos_emeralds")
    end,

    -- Extra Boss (Nonaggression / Super Sonic) unlock predicate (replaces hardcoded C ExtraBoss_MeetsEnableConditions).
    -- Requires Sonic as leader (or any leader if Sonic is disabled by a mod), all 7 Chaos Emeralds,
    -- all enabled vanilla characters unlocked, and Normal Ending story flag (0x10).
    extra_boss_unlocked = function(self, save, leader_id)
        local leader_ok = (not is_char_enabled("sonic"))
            or (leader_id == "sonic")
        if not leader_ok then
            return false
        end
        if not self:has_all_collectibles(save, "chaos_emeralds") then
            return false
        end
        if type(self.all_characters_unlocked) == "function" and not self.all_characters_unlocked() then
            return false
        end
        local target = save or (sa3 and sa3.save)
        local story_flags = (target ~= nil and tonumber(target.story_flags)) or 0
        return (math.floor(story_flags) & 0x10) ~= 0
    end,

    on_stage_complete = function(self, ctx)
        local world = (ctx and ctx.world_id) or "route_99"
        local outcome = (ctx and ctx.outcome) or "clear"

        if outcome == "hub_exit" then
            return {
                type = "return_to_hub",
                hub_id = "sonic_factory",
            }
        end

        if outcome == "game_over" then
            if world == "altar_emerald" or world == "nonaggression" then
                return {
                    type = "return_to_hub",
                    hub_id = "chaos_angel_hub",
                }
            end
            return {
                type = "return_to_hub",
                hub_id = world .. "_hub",
            }
        end

        if ctx and ctx.is_boss then
            if world == "altar_emerald" or world == "nonaggression" then
                return {
                    type = "evaluate_ending",
                }
            end

            if world == "chaos_angel" then
                return {
                    type = "next_stage",
                    stage_id = "altar_emerald",
                    world_id = "altar_emerald",
                }
            end

            local nxt = next_world_id(world)
            local dest_hub = nxt and (nxt .. "_hub") or "sonic_factory"
            return {
                type = "return_to_hub",
                hub_id = dest_hub,
                world_id = nxt or world,
            }
        end

        -- Act 3 character rescues (matches SA3 stage_clear_results.c: Sunset Hill -> Knuckles,
        -- Toy Kingdom -> Amy, Cyber Track -> Cream when Sonic leads or is disabled).
        local rescue = self.rescues and self.rescues[world]
        local act_idx = ctx and ctx.act_index
        local stage_id = ctx and ctx.stage_id
        local is_rescue_act = rescue and (
            (act_idx == (rescue.act or 3))
            or (type(stage_id) == "string" and stage_id:sub(-6) == ".act_3")
        )
        local leader_ok = (not is_char_enabled("sonic"))
            or (ctx == nil or ctx.leader_id == nil or ctx.leader_id == "" or ctx.leader_id == "sonic")
        if is_rescue_act and leader_ok and is_char_enabled(rescue.char_id) and not is_char_unlocked(rescue.char_id) then
            return {
                type = "cutscene",
                cutscene_id = rescue.cutscene_id,
                then_goto = world .. "_hub",
                world_id = world,
                spawn_index = act_idx or 3,
            }
        end

        -- Regular act clear: return to the current world's hub at the act's portal.
        return {
            type = "return_to_hub",
            hub_id = world .. "_hub",
            world_id = world,
            spawn_index = (ctx and ctx.act_index) or 0,
        }
    end,
}
