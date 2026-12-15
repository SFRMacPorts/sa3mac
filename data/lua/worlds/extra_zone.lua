-- Vanilla Final / Extra Zone: Altar Emerald (level 71) and Nonaggression (level 72).

return {
    name = "ALTAR EMERALD",
    zone_number = 7,
    order = 8,
    team_size = 2,
    is_hub = false,
    hub_music = "mus.overworld.altar_emerald",
    unlock_sound = "mus.stage_clear",
    portal_sound = "se.big_warp_ring",
    time_attack = { enabled = true, group = "boss" },

    boss_stages = {
        {
            stage_id = "altar_emerald",
            level_id = 71,
            name = "ALTAR EMERALD",
            music = "mus.vs.final_boss",
            pinch_music = "mus.vs.final_boss_pinch",
            clear_music = "mus.final_clear",
            medal_times = { gold = 9000, silver = 10800 },
            seamless_next = false,
        },
        {
            stage_id = "nonaggression",
            level_id = 72,
            name = "NONAGGRESSION",
            music = "mus.vs.ex_boss",
            pinch_music = "mus.vs.ex_boss_pinch",
            clear_music = "mus.extra_clear",
            medal_times = { gold = 10800, silver = 12600 },
            team_size = 1,
            seamless_next = false,
        },
    },

    boss_unlock = function(world, save)
        return true
    end,
}
