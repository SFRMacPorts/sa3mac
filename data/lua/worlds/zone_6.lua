-- Vanilla World 6: Cyber Track (zone 5).

return {
    name = "CYBER TRACK",
    zone_number = 5,
    order = 6,
    team_size = 2,
    is_hub = false,
    hub_stage = "zone_6_hub",
    hub_level_id = 52,
    hub_music = "mus.overworld.cyber_track",
    special_stage = "vanilla_special",
    special_stage_music = "mus.special_stage",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },

    acts = {
        {
            stage_id = "cyber_track.act_1",
            level_id = 53,
            name = "ACT 1",
            music = "mus.cyber_track.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 7200, silver = 10800 },
            seamless_next = false,
        },
        {
            stage_id = "cyber_track.act_2",
            level_id = 54,
            name = "ACT 2",
            music = "mus.cyber_track.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 9000, silver = 12600 },
            seamless_next = false,
        },
        {
            stage_id = "cyber_track.act_3",
            level_id = 55,
            name = "ACT 3",
            music = "mus.cyber_track.act_3",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 15300, silver = 18900 },
            seamless_next = false,
        },
    },

    boss_stages = {
        {
            stage_id = "cyber_track.boss",
            level_id = 57,
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 7200, silver = 9000 },
        },
    },

    bonus_stages = {
        { stage_id = "cyber_track.bonus_capsule", level_id = 58, name = "BONUS CAPSULE", music = "mus.minigame" },
        { stage_id = "cyber_track.bonus_enemies", level_id = 59, name = "BONUS ENEMIES", music = "mus.minigame" },
    },

    boss_unlock = function(world, save)
        if save == nil or save.get_stage_bits == nil then
            return true
        end
        local bits = save.get_stage_bits(world.zone_number or 5) or 0
        local need = (1 << #(world.acts or {})) - 1
        return (bits & need) == need
    end,
}
