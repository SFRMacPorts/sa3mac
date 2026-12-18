-- Zone 6: Cyber Track & Hub background scroll + animated BG tiles + HBlank bands
-- (`camera.c` StageBg_InitZone6 / StageBg_TaskZone6Parallax / StageBg_BuildZone6DriftLines / StageBg_TaskZone6HubParallax).

local fx = sa3.stage_fx

-- Per-8px-band scroll speed multipliers (`kStageBgZone6BandSpeeds` in camera.c)
local CYBER_BAND_SPEEDS = {
    1, 2, 2, 3, 3, 3, 2, 2, 4, 4, 4, 1, 2, 2, 2, 2,
    1, 2, 2, 3, 3, 3, 2, 2, 4, 4, 4, 1, 2, 2, 2, 2,
}

local act_def = {
    on_load = function()
        fx.set_bg_regs(0, { charbase = 3, screenbase = 26, bgcnt = 0x9A0E })
        fx.set_bg_regs(3, { charbase = 2, screenbase = 29, bgcnt = 0x1D0A })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        local bg0_y = cam_y // 16
        if bg0_y > 0x60 then bg0_y = 0x60 end
        local bg3_y = (cam_y >> 6) & 0xFF

        fx.set_bg_scroll(0, (cam_x >> 3) & 0xFF, bg0_y)
        fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, bg3_y)
        fx.update_bg_anim_tiles(3)

        -- HBlank digital scanline drift (`StageBg_TaskZone6Parallax` -> `StageBg_BuildZone6DriftLines`, SP/TA only)
        if (sa3.stage.game_mode or 0) <= 4 then
            local timer = (((sa3.stage.timer or 0) << 21) & 0xFFFFFFFF) >> 22
            local lines = fx.get_hblank_lines(3)
            local buf = {}
            for line = 0, lines - 1 do
                local idx = (bg3_y + line) >> 3
                if idx < 0 then idx = 0 elseif idx > 31 then idx = 31 end
                buf[line + 1] = (timer * CYBER_BAND_SPEEDS[idx + 1]) & 0xFF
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
    on_bg_scroll = function(cam_x, _cam_y)
        fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, 0)
    end,
}

if fx and fx.add then
    fx.add("cyber_track.act_1", act_def)
    fx.add("cyber_track.act_2", act_def)
    fx.add("cyber_track.act_3", act_def)
    fx.add("cyber_track.hub", hub_def)
end

return {
    act = act_def,
    hub = hub_def,
}
