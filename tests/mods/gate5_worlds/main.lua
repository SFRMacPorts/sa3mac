-- Gate 5 Fixture (5'): World 8 (hubless solo 2-act seamless->boss), World 9 (duo 4-act + .tmj hub),
-- expanded Sonic Factory + custom .tmj overworld, plus overwrite/disable/audio verification.

-- 1. World 8: hubless solo 2-act seamless -> boss
sa3.worlds.add("gate5.world_8", {
    name = "SOLO GAUNTLET",
    zone_number = 8,
    order = 8,
    team_size = 1,
    is_hub = false,
    hub_stage = nil,
    unlock_sound = "se.boss_hit",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 0, special_rings = 0 },
    time_attack = { enabled = true, group = "main" },
    acts = {
        {
            stage_id = "gate5.world_8.act_1",
            name = "ACT 1",
            music = "mus.route_99.act_1",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 3600, silver = 6000 },
            seamless_next = true,
            next_stage_id = "gate5.world_8.act_2",
        },
        {
            stage_id = "gate5.world_8.act_2",
            name = "ACT 2",
            music = "mus.route_99.act_2",
            clear_music = "mus.stage_clear",
            medal_times = { gold = 4200, silver = 6600 },
            seamless_next = true,
            next_stage_id = "gate5.world_8.boss",
        },
    },
    boss_stages = {
        {
            stage_id = "gate5.world_8.boss",
            name = "BOSS",
            music = "mus.vs.boss",
            pinch_music = "mus.vs.boss_pinch",
            clear_music = "mus.boss_clear",
            medal_times = { gold = 4800, silver = 7200 },
        },
    },
    boss_unlock = function() return true end,
})

-- 2. World 9: duo 4-act + custom .tmj hub
sa3.worlds.add("gate5.world_9", {
    name = "QUARTET ZONE",
    zone_number = 9,
    order = 9,
    team_size = 2,
    is_hub = false,
    hub_stage = "gate5.world_9_hub",
    hub_music = "mus.overworld.sunset_hill",
    unlock_sound = "se.boss_hit",
    portal_sound = "se.big_warp_ring",
    collectibles = { chao = 10, special_rings = 7 },
    time_attack = { enabled = true, group = "main" },
    acts = {
        { stage_id = "gate5.world_9.act_1", name = "ACT 1", music = "mus.sunset_hill.act_1", clear_music = "mus.stage_clear", medal_times = { gold = 5000, silver = 8000 }, seamless_next = false },
        { stage_id = "gate5.world_9.act_2", name = "ACT 2", music = "mus.sunset_hill.act_2", clear_music = "mus.stage_clear", medal_times = { gold = 5200, silver = 8200 }, seamless_next = false },
        { stage_id = "gate5.world_9.act_3", name = "ACT 3", music = "mus.sunset_hill.act_3", clear_music = "mus.stage_clear", medal_times = { gold = 5400, silver = 8400 }, seamless_next = false },
        { stage_id = "gate5.world_9.act_4", name = "ACT 4", music = "mus.cyber_track.act_1", clear_music = "mus.stage_clear", medal_times = { gold = 5600, silver = 8600 }, seamless_next = false },
    },
    boss_stages = {
        { stage_id = "gate5.world_9.boss", name = "BOSS", music = "mus.vs.boss", pinch_music = "mus.vs.boss_pinch", clear_music = "mus.boss_clear", medal_times = { gold = 6000, silver = 9000 } },
    },
    boss_unlock = function() return true end,
})

-- 3. Custom .tmj hub for World 9 + custom .tmj overworld
sa3.hubs.add("gate5.world_9_hub", {
    name = "Quartet Hub",
    stage_id = "gate5.world_9_hub",
    map = "hub_world9.tmj",
    mode = "playable_stage",
    is_overworld = false,
    music = "mus.overworld.sunset_hill",
    portals = {
        act_1 = { kind = "act_ring", slot = 0, stage_id = "gate5.world_9.act_1", label = "Act 1" },
        act_2 = { kind = "act_ring", slot = 1, stage_id = "gate5.world_9.act_2", label = "Act 2" },
        act_3 = { kind = "act_ring", slot = 2, stage_id = "gate5.world_9.act_3", label = "Act 3" },
        act_4 = { kind = "act_ring", slot = 3, stage_id = "gate5.world_9.act_4", label = "Act 4" },
        boss  = { kind = "boss_ring", slot = 4, stage_id = "gate5.world_9.boss", label = "Boss" },
    },
})

sa3.hubs.add("gate5.overworld", {
    name = "Custom Overworld",
    stage_id = "gate5.overworld",
    map = "overworld_custom.tmj",
    mode = "playable_stage",
    is_overworld = true,
    music = "mus.sonic_factory",
    portals = {
        world_8 = { kind = "zone_warp", slot = 0, stage_id = "gate5.world_8.act_1", label = "Solo Gauntlet" },
        world_9 = { kind = "zone_warp", slot = 1, stage_id = "gate5.world_9_hub", label = "Quartet Zone" },
    },
})

-- 4. Expand Sonic Factory with a portal to World 9 & Custom Overworld
sa3.hubs.overwrite("sonic_factory", {
    portals = {
        gate5_overworld = {
            kind = "warp",
            slot = 3,
            stage_id = "gate5.overworld",
            action = "warp",
            label = "Gate 5 Overworld",
        },
    },
})

-- 5. Overwrite & Disable verification
sa3.worlds.add("gate5.temp_world", {
    name = "TEMP",
    zone_number = 10,
    order = 10,
    team_size = 1,
    is_hub = false,
    acts = {
        { stage_id = "gate5.temp.act_1", name = "ACT 1", music = "mus.route_99.act_1", clear_music = "mus.stage_clear", medal_times = { gold = 3000, silver = 5000 } },
    },
})
sa3.worlds.overwrite("gate5.world_8", { name = "SOLO GAUNTLET EX" })
sa3.worlds.disable("gate5.temp_world")
