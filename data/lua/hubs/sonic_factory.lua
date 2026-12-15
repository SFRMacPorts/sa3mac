-- Vanilla Hub: Sonic Factory (overworld hub, level 1).
return {
    name = "Sonic Factory",
    stage_id = "sonic_factory",
    level_index = 1,
    mode = "playable_stage",
    is_overworld = true,
    music = "mus.sonic_factory",
    portals = {
        return_to_hub = {
            kind = "warp",
            slot = 0,
            action = "previous_hub",
            label = "Return to Zone Hub",
        },
        chao_playground = {
            kind = "warp",
            slot = 1,
            stage_id = "chao_playground",
            level_index = 11,
            warp_id = 0,
            action = "warp",
            label = "Chao Playground",
        },
        character_select = {
            kind = "warp",
            slot = 2,
            action = "character_select",
            label = "Character Select",
            on_enter = function()
                sa3.hubs.open_character_select({ mode = "sonic_factory" })
                return true
            end,
        },
    },
}
