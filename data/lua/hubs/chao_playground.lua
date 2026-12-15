-- Vanilla Hub: Chao Playground (overworld sub-hub, level 11).
return {
    name = "Chao Playground",
    stage_id = "chao_playground",
    level_index = 11,
    mode = "playable_stage",
    is_overworld = true,
    return_stage_id = "sonic_factory",
    return_level_index = 1,
    music = "mus.chao_playground",
    portals = {
        sonic_factory = {
            kind = "warp",
            slot = 3,
            stage_id = "sonic_factory",
            level_index = 1,
            warp_id = 2,
            action = "overworld",
            label = "Sonic Factory",
        },
    },
}
