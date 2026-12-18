-- Vanilla Hub: Twinkle Snow Hub (Zone 5, level 42).
return {
    name = "Twinkle Snow Hub",
    world_id = "twinkle_snow",
    stage_id = "zone_5_hub",
    level_index = 42,
    mode = "playable_stage",
    is_overworld = false,
    return_stage_id = "sonic_factory",
    return_level_index = 1,
    music = "mus.overworld.twinkle_snow",
    portals = {
        factory_ring = {
            kind = "factory_ring",
            slot = 0,
            stage_id = "sonic_factory",
            level_index = 1,
            warp_id = 4,
            action = "overworld",
            label = "Sonic Factory",
        },
        act_1 = {
            kind = "act_ring",
            slot = 0,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.act_1",
            level_index = 43,
            warp_id = 0,
            action = "warp",
        },
        act_2 = {
            kind = "act_ring",
            slot = 1,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.act_2",
            level_index = 44,
            warp_id = 0,
            action = "warp",
        },
        act_3 = {
            kind = "act_ring",
            slot = 2,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.act_3",
            level_index = 45,
            warp_id = 0,
            action = "warp",
        },
        boss = {
            kind = "bonus_ufo",
            slot = 0,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.boss",
            level_index = 47,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return (((save.unlocked_stages and save.unlocked_stages[5]) or 0) & 0x7) == 7
            end,
        },
        bonus_capsule = {
            kind = "bonus_ufo",
            slot = 1,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.bonus_capsule",
            level_index = 48,
            warp_id = 0,
            action = "warp",
        },
        bonus_enemies = {
            kind = "bonus_ufo",
            slot = 2,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.bonus_enemies",
            level_index = 49,
            warp_id = 0,
            action = "warp",
        },
        special_spring = {
            kind = "special_spring",
            slot = 0,
            world_id = "twinkle_snow",
            stage_id = "twinkle_snow.special",
            level_index = -1,
            warp_id = 0,
            action = "special_stage",
            is_unlocked = function(save)
                return ((save.special_keys and save.special_keys[5]) or 0) > 0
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
            world_id = "cyber_track",
            stage_id = "zone_6_hub",
            level_index = 52,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 5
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
