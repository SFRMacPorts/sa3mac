-- Vanilla World 2: Sunset Hill (zone 1).

return {
    name = "SUNSET HILL",
    zone_number = 1,
    order = 2,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_2_hub",
    hub_level_id = 12,
    hub_music = "mus.overworld.sunset_hill",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "sunset_hill.act_1",
            level_id = 13,
            name = "ACT 1",
            music = "mus.sunset_hill.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 6300, silver = 9900 },
            seamless_next = false,
        },
        {
            stage_id = "sunset_hill.act_2",
            level_id = 14,
            name = "ACT 2",
            music = "mus.sunset_hill.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 5400, silver = 9000 },
            seamless_next = false,
        },
        {
            stage_id = "sunset_hill.act_3",
            level_id = 15,
            name = "ACT 3",
            music = "mus.sunset_hill.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 9000, silver = 12600 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "sunset_hill.boss",
            level_id = 17,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 5400, silver = 7200 },
        },
    },

    bonus_stages = {
        { stage_id = "sunset_hill.bonus_capsule", level_id = 18, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "sunset_hill.bonus_enemies", level_id = 19, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 1) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
