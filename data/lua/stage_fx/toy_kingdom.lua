-- Zone 4: Toy Kingdom, Hub & Boss background scroll + HBlank band sway
-- (`camera.c` StageBg_InitZone4 / StageBg_TaskZone4Sway / StageBg_BuildZone4SwayLines / StageBg_InitZone4Boss / StageBg_TaskZone4HubParallax / StageBg_TaskZone4BossParallax).

local fx = sa3.stage_fx

-- Per-8px-band sway multipliers (`kStageBgZone4BandSway` in camera.c)
local TOY_KINGDOM_SWAY = {
     2,  2,  2,  2,  2, -2, -2, -2, -2, -2,  1,  1,  1,  1,  1, -1,
    -1, -1, -1, -1, -1,  3,  3,  3,  3,  3,  3, -2, -2, -2, -2, -2,
}

local act_def = {
    on_load = function(state)
        state.scroll_y = 0
        fx.set_bg_regs(0, { charbase = 3, screenbase = 28, target_tiles_x = 32, target_tiles_y = 32, bgcnt = 0x1C0E })
        fx.set_bg_regs(3, { charbase = 2, screenbase = 26, target_tiles_x = 32, target_tiles_y = 20, bgcnt = 0x1A0A })
    end,
    on_bg_scroll = function(_cam_x, _cam_y, state)
        fx.set_bg_scroll(3, 0, 0)
        local sy = ((state.scroll_y or 0) + 1) & 0xFF
        state.scroll_y = sy
        fx.set_bg_scroll(0, 0, sy)

        -- HBlank horizontal sway on BG0 (`StageBg_BuildZone4SwayLines`)
        local timer = (sa3.stage.timer or 0) & 0x3FC
        local sin_t = fx.sin(timer)
        local lines = fx.get_hblank_lines(0)
        local buf = {}
        for i = 0, lines - 1 do
            local band = ((sy + i) >> 3) & 0x1F
            buf[i + 1] = ((sin_t * TOY_KINGDOM_SWAY[band + 1]) >> 9) & 0xFFFF
        end
        fx.set_hblank("bg0_x", buf)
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
        if sy < 0 then sy = 0 elseif sy >= 0x30 then sy = 0x30 end
        fx.set_bg_scroll(3, (cam_x >> 2) & 0xFF, sy)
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
    fx.add("toy_kingdom.act_1", act_def)
    fx.add("toy_kingdom.act_2", act_def)
    fx.add("toy_kingdom.act_3", act_def)
    fx.add("toy_kingdom.hub", hub_def)
    fx.add("toy_kingdom.boss", boss_def)
end

return {
    act = act_def,
    hub = hub_def,
    boss = boss_def,
}
