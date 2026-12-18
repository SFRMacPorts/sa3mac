-- Vanilla Hub: Chaos Angel Hub (Zone 7, level 62).
return {
    name = "Chaos Angel Hub",
    world_id = "chaos_angel",
    stage_id = "zone_7_hub",
    level_index = 62,
    mode = "playable_stage",
    is_overworld = false,
    return_stage_id = "sonic_factory",
    return_level_index = 1,
    music = "mus.overworld.chaos_angel",
    portals = {
        factory_ring = {
            kind = "factory_ring",
            slot = 0,
            stage_id = "sonic_factory",
            level_index = 1,
            warp_id = 6,
            action = "overworld",
            label = "Sonic Factory",
        },
        act_1 = {
            kind = "act_ring",
            slot = 0,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.act_1",
            level_index = 63,
            warp_id = 0,
            action = "warp",
        },
        act_2 = {
            kind = "act_ring",
            slot = 1,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.act_2",
            level_index = 64,
            warp_id = 0,
            action = "warp",
        },
        act_3 = {
            kind = "act_ring",
            slot = 2,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.act_3",
            level_index = 65,
            warp_id = 0,
            action = "warp",
        },
        boss = {
            kind = "bonus_ufo",
            slot = 0,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.boss",
            level_index = 67,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return (((save.unlocked_stages and save.unlocked_stages[7]) or 0) & 0x7) == 7
            end,
        },
        bonus_capsule = {
            kind = "bonus_ufo",
            slot = 1,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.bonus_capsule",
            level_index = 68,
            warp_id = 0,
            action = "warp",
        },
        bonus_enemies = {
            kind = "bonus_ufo",
            slot = 2,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.bonus_enemies",
            level_index = 69,
            warp_id = 0,
            action = "warp",
        },
        special_spring = {
            kind = "special_spring",
            slot = 0,
            world_id = "chaos_angel",
            stage_id = "chaos_angel.special",
            level_index = -1,
            warp_id = 0,
            action = "special_stage",
            is_unlocked = function(save)
                return ((save.special_keys and save.special_keys[7]) or 0) > 0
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
            world_id = "cyber_track",
            stage_id = "zone_6_hub",
            level_index = 52,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return ((save.unlocked_zones or 1) - 1) >= 5
            end,
        },
        final_zone_ring = {
            kind = "final_zone_ring",
            slot = 0,
            world_id = "altar_emerald",
            stage_id = "altar_emerald.boss",
            level_index = 71,
            warp_id = 0,
            action = "warp",
            is_unlocked = function(save)
                return (save.unlocked_zones or 1) > 7
            end,
        },
    },
}
