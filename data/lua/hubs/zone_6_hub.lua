-- Vanilla Hub: Cyber Track Hub (Zone 6, level 52).
return {
    name = "Cyber Track Hub",
    world_id = "cyber_track",
    stage_id = "zone_6_hub",
    level_index = 52,
    mode = "playable_stage",
    is_overworld = false,
    return_stage_id = "sonic_factory",
    return_level_index = 1,
    music = "mus.overworld.cyber_track",
    portals = {
        factory_ring = {
            kind = "factory_ring",
            slot = 0,
            stage_id = "sonic_factory",
            level_index = 1,
            warp_id = 5,
            action = "overworld",
            label = "Sonic Factory",
        },
        act_1 = {
            kind = "act_ring",
            slot = 0,
            world_id = "cyber_track",
            stage_id = "cyber_track.act_1",
            level_index = 53,
            warp_id = 0,
            action = "warp",
        },
        act_2 = {
            kind = "act_ring",
            slot = 1,
            world_id = "cyber_track",
            stage_id = "cyber_track.act_2",
            level_index = 54,
            warp_id = 0,
            action = "warp",
        },
        act_3 = {
            kind = "act_ring",
            slot = 2,
            world_id = "cyber_track",
            stage_id = "cyber_track.act_3",
            level_index = 55,
            warp_id = 0,
            action = "warp",
        },
        boss = {
            kind = "bonus_ufo",
            slot = 0,
            world_id = "cyber_track",
            stage_id = "cyber_track.boss",
            level_index = 57,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return (((save.unlocked_stages and save.unlocked_stages[6]) or 0) & 0x7) == 7
            end,
        },
        bonus_capsule = {
            kind = "bonus_ufo",
            slot = 1,
            world_id = "cyber_track",
            stage_id = "cyber_track.bonus_capsule",
            level_index = 58,
            warp_id = 0,
            action = "warp",
        },
        bonus_enemies = {
            kind = "bonus_ufo",
            slot = 2,
            world_id = "cyber_track",
            stage_id = "cyber_track.bonus_enemies",
            level_index = 59,
            warp_id = 0,
            action = "warp",
        },
        special_spring = {
            kind = "special_spring",
            slot = 0,
            world_id = "cyber_track",
            stage_id = "cyber_track.special",
            level_index = -1,
            warp_id = 0,
            action = "special_stage",
            is_unlocked = function(save)
                return ((save.special_keys and save.special_keys[6]) or 0) > 0
            end,
        },
        zone_warp_0 = {
            kind = "zone_warp",
            slot = 0,
            world_id = "route_99",
            stage_id = "zone_1_hub",
            level_index = 2,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 0
            end,
        },
        zone_warp_1 = {
            kind = "zone_warp",
            slot = 1,
            world_id = "sunset_hill",
            stage_id = "zone_2_hub",
            level_index = 12,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 1
            end,
        },
        zone_warp_2 = {
            kind = "zone_warp",
            slot = 2,
            world_id = "ocean_base",
            stage_id = "zone_3_hub",
            level_index = 22,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 2
            end,
        },
        zone_warp_3 = {
            kind = "zone_warp",
            slot = 3,
            world_id = "toy_kingdom",
            stage_id = "zone_4_hub",
            level_index = 32,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 3
            end,
        },
        zone_warp_4 = {
            kind = "zone_warp",
            slot = 4,
            world_id = "twinkle_snow",
            stage_id = "zone_5_hub",
            level_index = 42,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 4
            end,
        },
        zone_warp_5 = {
            kind = "zone_warp",
            slot = 5,
            world_id = "chaos_angel",
            stage_id = "zone_7_hub",
            level_index = 62,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 6
            end,
        },
    },
}
