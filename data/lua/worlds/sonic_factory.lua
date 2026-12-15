-- Vanilla Overworld Hubs: Sonic Factory (level 1) and Chao Playground (level 11).

return {
    name = "SONIC FACTORY",
    zone_number = -1,
    order = 0,
    team_size = 2,
    is_hub = true,
    hub_stage = "sonic_factory",
    hub_level_id = 1,
    hub_music = "mus.sonic_factory",
    portal_sound = "se.big_warp_ring",
    time_attack = { enabled = false },

    acts = {
        {
            stage_id = "sonic_factory",
            level_id = 1,
            name = "SONIC FACTORY",
            music = "mus.sonic_factory",
            is_hub = true,
        },
        {
            stage_id = "chao_playground",
            level_id = 11,
            name = "CHAO PLAYGROUND",
            music = "mus.chao_playground",
            is_hub = true,
        },
    },
}
