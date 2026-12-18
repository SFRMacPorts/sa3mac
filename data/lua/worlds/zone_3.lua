-- Vanilla World 3: Ocean Base (zone 2).

return {
    name = "OCEAN BASE",
    zone_number = 2,
    order = 3,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_3_hub",
    hub_level_id = 22,
    hub_music = "mus.overworld.ocean_base",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "ocean_base.act_1",
            level_id = 23,
            name = "ACT 1",
            music = "mus.ocean_base.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 12600, silver = 16200 },
            seamless_next = false,
        },
        {
            stage_id = "ocean_base.act_2",
            level_id = 24,
            name = "ACT 2",
            music = "mus.ocean_base.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 12600, silver = 16200 },
            seamless_next = false,
        },
        {
            stage_id = "ocean_base.act_3",
            level_id = 25,
            name = "ACT 3",
            music = "mus.ocean_base.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 7200, silver = 10800 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "ocean_base.boss",
            level_id = 27,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 6300, silver = 8100 },
        },
    },

    bonus_stages = {
        { stage_id = "ocean_base.bonus_capsule", level_id = 28, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "ocean_base.bonus_enemies", level_id = 29, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 2) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
