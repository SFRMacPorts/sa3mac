-- Zone 5: Twinkle Snow, Hub & Boss background scroll + HBlank aurora shimmer
-- (`camera.c` StageBg_InitZone5 / StageBg_TaskZone5Parallax / StageBg_BuildZone5WaveLines / StageBg_InitZone5Boss / StageBg_TaskZone5HubStatic / StageBg_TaskZone5BossFollow).

local fx = sa3.stage_fx

local act_def = {
    on_load = function()
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(3, { charbase = 2, screenbase = 20, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x940A })
        fx.set_bg_regs(0, { charbase = 3, screenbase = 28, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x9C0E })
    end,
    on_bg_scroll = function(_cam_x, cam_y)
        local sy = cam_y - 800
        if sy >= 0 then sy = sy >> 3 else sy = 0 end
        if sy > 288 then sy = 288 end

        fx.set_bg_scroll(0, 8, sy)
        fx.set_bg_scroll(3, 8, sy)

        -- HBlank wave on upper sky region (`StageBg_TaskZone5Parallax` -> `StageBg_BuildZone5WaveLines`, SP/TA only)
        if (sa3.stage.game_mode or 0) <= 4 then
            local timer = ((sa3.stage.timer or 0) & 0x1FF) >> 1
            local lines = fx.get_hblank_lines(0)
            local buf = {}
            for line = 0, lines - 1 do
                local y = sy + line
                if y > 112 then
                    buf[line + 1] = 8
                else
                    local angle = ((timer + (y * 2)) * 4) & 0x3FF
                    local wave = fx.sin(angle) >> 11
                    buf[line + 1] = (wave + 8) & 0xFFFF
                end
            end
            fx.set_hblank("bg0_x", buf)
        end
    end,
}

local hub_def = {
    on_load = function()
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(0, { charbase = 2, screenbase = 28, bgcnt = 0x1C0A })
        fx.set_bg_regs(3, { charbase = 3, screenbase = 29, target_tiles_x = 32, target_tiles_y = 32, flags = 3, bgcnt = 0x1D0E })
    end,
    on_bg_scroll = function(_cam_x, _cam_y)
        fx.set_bg_scroll(3, 0, 0)
    end,
}

local boss_def = {
    on_load = function()
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(3, { charbase = 2, screenbase = 20, target_tiles_x = 64, target_tiles_y = 32, bgcnt = 0x540A })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        local bx = (cam_x - 1152) & 0x1FF -- Q(4.5) = 1152
        fx.set_bg_scroll(3, bx, cam_y & 0xFF)
        local vw = (sa3.camera and sa3.camera.view_width) or 240
        if sa3.stage and sa3.stage.set_bg_layer_opts then
            if vw > 240 then
                sa3.stage.set_bg_layer_opts(3, {
                    wrap_x = false,
                    wrap_y = true,
                    scroll_x = cam_x - 1152,
                })
            else
                sa3.stage.set_bg_layer_opts(3, nil)
            end
        end
    end,
}

if fx and fx.add then
    fx.add("twinkle_snow.act_1", act_def)
    fx.add("twinkle_snow.act_2", act_def)
    fx.add("twinkle_snow.act_3", act_def)
    fx.add("twinkle_snow.hub", hub_def)
    fx.add("twinkle_snow.boss", boss_def)
end

return {
    act = act_def,
    hub = hub_def,
    boss = boss_def,
}
