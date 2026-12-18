-- Vanilla World 4: Toy Kingdom (zone 3).

return {
    name = "TOY KINGDOM",
    zone_number = 3,
    order = 4,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_4_hub",
    hub_level_id = 32,
    hub_music = "mus.overworld.toy_kingdom",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "toy_kingdom.act_1",
            level_id = 33,
            name = "ACT 1",
            music = "mus.toy_kingdom.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 9900, silver = 13500 },
            seamless_next = false,
        },
        {
            stage_id = "toy_kingdom.act_2",
            level_id = 34,
            name = "ACT 2",
            music = "mus.toy_kingdom.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 9000, silver = 12600 },
            seamless_next = false,
        },
        {
            stage_id = "toy_kingdom.act_3",
            level_id = 35,
            name = "ACT 3",
            music = "mus.toy_kingdom.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 9900, silver = 13500 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "toy_kingdom.boss",
            level_id = 37,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 9000, silver = 10800 },
        },
    },

    bonus_stages = {
        { stage_id = "toy_kingdom.bonus_capsule", level_id = 38, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "toy_kingdom.bonus_enemies", level_id = 39, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 3) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
