-- Zone 1: Route 99, Sonic Factory, Hub & Boss background scroll + HBlank shear
-- (`camera.c` StageBg_InitZone1 / StageBg_TaskZone1Parallax / StageBg_BuildZone1ParallaxLines / StageBg_TaskSonicFactoryDrift / StageBg_TaskZone1HubParallax / StageBg_InitZone1Boss / StageBg_TaskZone1BossParallax).

local fx = sa3.stage_fx

-- Per-8px-band parallax shift exponents (`kStageBgZone1BandSpeeds` in camera.c)
local ROUTE99_BAND_SHIFTS = {
    1, 1, 2, 3, 3, 3, 2, 3, 3, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
}

local function route99_bg_init()
    fx.set_bg_scroll(0, 0, 0)
    fx.set_bg_scroll(3, 0, 0)
    fx.set_bg_regs(3, { charbase = 3, screenbase = 29, bgcnt = 0x1D0E })
    fx.set_bg_regs(0, { charbase = 2, screenbase = 20, target_tiles_x = 64, target_tiles_y = 64, bgcnt = 0x940A })
end

local function route99_act_scroll(cam_x, cam_y)
    local bg3_x = (cam_x >> 6) & 0xFF
    local bg3_y = cam_y // 512
    local bg0_x = ((cam_x << 21) & 0xFFFFFFFF) >> 23
    local bg0_y = cam_y // 8
    if bg0_y < 0 then bg0_y = 0 end
    if bg0_y > 0x160 then bg0_y = 0x160 end

    fx.set_bg_scroll(3, bg3_x, bg3_y)
    fx.set_bg_scroll(0, bg0_x, bg0_y)

    -- HBlank scanline parallax + horizon shimmer (`StageBg_BuildZone1ParallaxLines`)
    local timer = sa3.stage.timer or 0
    local phase = (timer & 0x7F) >> 3
    local lines = fx.get_hblank_lines(3)
    local buf = {}
    for line = 0, lines - 1 do
        local y = line + bg3_y
        local idx = y // 8
        if idx < 0 then idx = 0 elseif idx > 31 then idx = 31 end
        local val = (cam_x >> (7 - ROUTE99_BAND_SHIFTS[idx + 1])) & 0xFF
        if y > 0x90 then
            if (phase & 1) == 0 then val = val + 1 end
            phase = (phase + 1) & 0xF
        elseif y > 0x80 then
            if (phase & 2) == 0 then val = val + 1 end
            phase = (phase + 1) & 0xF
        end
        buf[line + 1] = val
    end
    fx.set_hblank("bg3_x", buf)
end

local act_def = {
    on_load = route99_bg_init,
    on_bg_scroll = route99_act_scroll,
}

local sonic_factory_def = {
    on_load = route99_bg_init,
    on_bg_scroll = function(_cam_x, _cam_y)
        local sx, sy = fx.get_bg_scroll(3)
        fx.set_bg_scroll(3, (sx + 1) & 0xFF, (sy - 1) & 0xFF)
    end,
}

local hub_def = {
    on_load = function()
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(0, { charbase = 2, screenbase = 28, bgcnt = 0x1C0A })
        fx.set_bg_regs(3, { charbase = 3, screenbase = 29, target_tiles_x = 32, target_tiles_y = 32, flags = 3, bgcnt = 0x1D0E })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        local sy = cam_y // 32
        if sy < 0 then sy = 0 elseif sy > 0x1F then sy = 0x20 end
        fx.set_bg_scroll(3, (cam_x >> 4) & 0xFF, sy)
    end,
}

local boss_def = {
    on_load = function()
        fx.set_bg_scroll(0, 0, 0)
    end,
    on_bg_scroll = function(_cam_x, _cam_y)
        fx.set_bg_scroll(0, 0, 0)
    end,
}

if fx and fx.add then
    fx.add("route_99.act_1", act_def)
    fx.add("route_99.act_2", act_def)
    fx.add("route_99.act_3", act_def)
    fx.add("sonic_factory", sonic_factory_def)
    fx.add("route_99.hub", hub_def)
    fx.add("route_99.boss", boss_def)
end

return {
    act = act_def,
    sonic_factory = sonic_factory_def,
    hub = hub_def,
    boss = boss_def,
}
