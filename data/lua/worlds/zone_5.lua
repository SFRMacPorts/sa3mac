-- Vanilla World 5: Twinkle Snow (zone 4).

return {
    name = "TWINKLE SNOW",
    zone_number = 4,
    order = 5,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_5_hub",
    hub_level_id = 42,
    hub_music = "mus.overworld.twinkle_snow",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "twinkle_snow.act_1",
            level_id = 43,
            name = "ACT 1",
            music = "mus.twinkle_snow.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 8100, silver = 11700 },
            seamless_next = false,
        },
        {
            stage_id = "twinkle_snow.act_2",
            level_id = 44,
            name = "ACT 2",
            music = "mus.twinkle_snow.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 12600, silver = 16200 },
            seamless_next = false,
        },
        {
            stage_id = "twinkle_snow.act_3",
            level_id = 45,
            name = "ACT 3",
            music = "mus.twinkle_snow.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 10800, silver = 14400 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "twinkle_snow.boss",
            level_id = 47,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 5400, silver = 7200 },
        },
    },

    bonus_stages = {
        { stage_id = "twinkle_snow.bonus_capsule", level_id = 48, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "twinkle_snow.bonus_enemies", level_id = 49, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 4) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
