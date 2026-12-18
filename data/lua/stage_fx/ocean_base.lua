-- Zone 3: Ocean Base & Hub background scroll + sinusoidal HBlank wave
-- (`camera.c` StageBg_InitZone3 / StageBg_TaskZone3Parallax / StageBg_BuildZone3WaveLines / StageBg_TaskZone3HubParallax).

local fx = sa3.stage_fx

local act_def = {
    on_load = function()
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(3, { charbase = 2, screenbase = 22, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x960A })
        fx.set_bg_regs(0, { charbase = 3, screenbase = 28, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x9C0E })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        local bg3_x = (cam_x >> 3) & 0xFF
        local bg3_y = (cam_y >> 3) & 0x1FF
        fx.set_bg_scroll(3, bg3_x, bg3_y)
        fx.set_bg_scroll(0, (cam_x >> 2) & 0xFF, (cam_y >> 2) & 0x1FF)

        -- Sinusoidal HBlank ripple on BG3 (`StageBg_TaskZone3Parallax` -> `StageBg_BuildZone3WaveLines`, SP/TA only)
        if (sa3.stage.game_mode or 0) <= 4 then
            local timer = sa3.stage.timer or 0
            local phase = (((timer & 0xFF) >> 3) + bg3_y) & 0xF
            local lines = fx.get_hblank_lines(3)
            local buf = {}
            for line = 1, lines do
                local wave = fx.sin(phase << 6) >> 13
                buf[line] = (bg3_x + wave) & 0xFFFF
                phase = (phase + 1) & 0xF
            end
            fx.set_hblank("bg3_x", buf)
        end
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
        if sy < 0 then sy = 0 elseif sy > 0x2F then sy = 0x30 end
        fx.set_bg_scroll(3, (cam_x >> 2) & 0xFF, sy)
    end,
}

if fx and fx.add then
    fx.add("ocean_base.act_1", act_def)
    fx.add("ocean_base.act_2", act_def)
    fx.add("ocean_base.act_3", act_def)
    fx.add("ocean_base.hub", hub_def)
end

return {
    act = act_def,
    hub = hub_def,
}
