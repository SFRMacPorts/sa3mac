-- Zone 2: Sunset Hill, Chao Playground & Hub background scroll
-- (`camera.c` StageBg_InitChaoPlayground / StageBg_InitZone2 / StageBg_TaskChaoPlaygroundStatic / StageBg_TaskZone2HubParallax / StageBg_TaskZone2Parallax).

local fx = sa3.stage_fx

local act_def = {
    on_load = function()
        fx.set_bg_regs(0, { charbase = 3, screenbase = 26, target_tiles_x = 30, target_tiles_y = 20, bgcnt = 0x1A0E })
        fx.set_bg_regs(3, { charbase = 2, screenbase = 28, target_tiles_x = 30, target_tiles_y = 20, bgcnt = 0x1C0A })
    end,
    on_bg_scroll = function(cam_x, _cam_y)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_scroll(0, (cam_x >> 3) & 0xFF, 0)
    end,
}

local chao_playground_def = {
    on_load = function()
        local lang = (sa3.save and tonumber(sa3.save.language)) or 1
        if lang < 0 or lang > 5 then lang = 1 end
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(3, { charbase = 3, screenbase = 29, bgcnt = 0x1D0E })
        fx.set_bg_regs(0, { charbase = 2, screenbase = 28, clear_screenbase = true, bgcnt = 0x1C08, tilemap_id = 441 + lang, draw = true })
        fx.set_disp_cnt_mask(0x100)
    end,
    on_bg_scroll = function(_cam_x, _cam_y)
        fx.set_bg_scroll(0, 0, -16)
        fx.set_bg_scroll(3, 0, 0)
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

if fx and fx.add then
    fx.add("sunset_hill.act_1", act_def)
    fx.add("sunset_hill.act_2", act_def)
    fx.add("sunset_hill.act_3", act_def)
    fx.add("chao_playground", chao_playground_def)
    fx.add("sunset_hill.hub", hub_def)
end

return {
    act = act_def,
    chao_playground = chao_playground_def,
    hub = hub_def,
}
