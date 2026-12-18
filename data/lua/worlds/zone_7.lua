-- Vanilla World 7: Chaos Angel (zone 6).

return {
    name = "CHAOS ANGEL",
    zone_number = 6,
    order = 7,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_7_hub",
    hub_level_id = 62,
    hub_music = "mus.overworld.chaos_angel",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "chaos_angel.act_1",
            level_id = 63,
            name = "ACT 1",
            music = "mus.chaos_angel.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 18000, silver = 21600 },
            seamless_next = false,
        },
        {
            stage_id = "chaos_angel.act_2",
            level_id = 64,
            name = "ACT 2",
            music = "mus.chaos_angel.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 18900, silver = 22500 },
            seamless_next = false,
        },
        {
            stage_id = "chaos_angel.act_3",
            level_id = 65,
            name = "ACT 3",
            music = "mus.chaos_angel.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 10800, silver = 12600 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "chaos_angel.boss",
            level_id = 67,
            name = "BOSS",
            music = "mus.vs.7_boss",
            pinch_music = "mus.vs.7_boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 5400, silver = 7200 },
        },
    },

    bonus_stages = {
        { stage_id = "chaos_angel.bonus_capsule", level_id = 68, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "chaos_angel.bonus_enemies", level_id = 69, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 6) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
