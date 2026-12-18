-- Vanilla stage water ranges and blend tints (`game_over.c:StageController_CreateWaterTask` -> Lua, Step 4A-2).
--
-- Replaces the hard-coded `switch(level)` water table with a plain Lua table keyed by
-- canonical stage ID. Mods can edit water levels, add water to any stage via
-- `sa3.stage_fx.overwrite("water", { stages = { ... } })`, or animate `sa3.stage.water_y`
-- per frame from a stage's `stage.lua`.

local fx = sa3.stage_fx

local WATER_STAGES = {
    ["sunset_hill.act_1"] = {
        blend = 0x2F80,
        ranges = { { min_x = 11180, min_y = 1828, max_x = 13440, max_y = 2399 } },
    },
    ["ocean_base.act_2"] = {
        blend = 0x0000,
        ranges = { { min_x = 0, min_y = 5668, max_x = 5760, max_y = 6240 } },
    },
    ["ocean_base.act_3"] = {
        blend = 0x0000,
        ranges = { { min_x = 0, min_y = 2980, max_x = 6240, max_y = 3936 } },
    },
    ["twinkle_snow.act_1"] = {
        blend = 0x7FC2,
        ranges = { { min_x = 0, min_y = 2020, max_x = 13440, max_y = 3456 } },
    },
    ["twinkle_snow.act_2"] = {
        blend = 0x7FC2,
        ranges = { { min_x = 0, min_y = 1972, max_x = 13248, max_y = 3936 } },
    },
    ["twinkle_snow.bonus_enemies"] = {
        blend = 0x7FC2,
        ranges = { { min_x = 0, min_y = 440, max_x = 1152, max_y = 768 } },
    },
    ["twinkle_snow.act_3"] = {
        blend = 0x7FC2,
        ranges = { { min_x = 0, min_y = 2212, max_x = 19200, max_y = 3264 } },
    },
}

local def = {
    stages = WATER_STAGES,
    on_water_init = function(stage_id, _level)
        local cur = fx and fx.get and fx.get("water")
        local stages = (cur and cur.stages) or WATER_STAGES
        local cfg = stages[stage_id]
        if cfg and cfg.ranges and #cfg.ranges > 0 then
            fx.set_water_ranges(cfg.ranges, cfg.blend or 0, cfg.flags or 0)
        else
            fx.clear_water()
        end
    end,
}

if fx and fx.add then
    fx.add("water", def)
end

return def
