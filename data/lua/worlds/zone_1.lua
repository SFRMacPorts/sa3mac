-- Vanilla World 1: Route 99 (zone 0).
-- Step 5A: variable-act world definition with exact vanilla medal_times and cue names.

return {
    name = "ROUTE 99",
    zone_number = 0,
    order = 1,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_1_act_hub",
    hub_level_id = 2,
    hub_music = "mus.overworld.route_99",
    special_stage = "zone_1_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "zone_1_act_1",
            level_id = 3,
            name = "ACT 1",
            music = "mus.route_99.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 5400, silver = 9000 },
            seamless_next = false,
        },
        {
            stage_id = "zone_1_act_2",
            level_id = 4,
            name = "ACT 2",
            music = "mus.route_99.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 8100, silver = 11700 },
            seamless_next = false,
        },
        {
            stage_id = "zone_1_act_3",
            level_id = 5,
            name = "ACT 3",
            music = "mus.route_99.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 7200, silver = 10800 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "zone_1_act_boss",
            level_id = 7,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 6300, silver = 8100 },
        },
    },

    bonus_stages = {
        { stage_id = "zone_1_act_bonus_capsule", level_id = 8, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "zone_1_act_bonus_enemy",   level_id = 9, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 0) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
