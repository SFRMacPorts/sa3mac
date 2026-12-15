-- Zone 7: Chaos Angel, Hub & Boss background scroll + sky/indoor HBlank switch
-- (`camera.c` sub_8050E18 / sub_8050E78 / sub_8050EE4 / sub_8050FF0 / sub_8051250 / sub_8051418 / sub_8051558 / sub_80515A0 / sub_80515FC).

local fx = sa3.stage_fx

-- Per-8px-band sky drift table (`gUnknown_080D098C` in camera.c)
local CHAOS_ANGEL_SKY_BANDS = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, 1, 2, 3,
    3, 4, 4, 4, 4, 4, 4, 4, 4,  4,  4,  4,  4, 4, 4, 4,
}

local function chaos_angel_bg_init()
    fx.set_bg_regs(3, { charbase = 2, screenbase = 22, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x960A })
    fx.set_bg_regs(0, { charbase = 3, screenbase = 28, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x9C0E })
end

-- Outdoor sky HBlank bands (`sub_8050EE4`)
local function scroll_outdoor(cam_x, cam_y)
    local timer = (sa3.stage.timer or 0) & 0x7FF
    local old_y = ((cam_y // 1024) < 0x60) and (cam_y // 512) or 0x60
    local bg0_y = cam_y // 512
    if bg0_y > 0x60 then bg0_y = 0x60 end

    fx.set_bg_scroll(3, (cam_x >> 4) & 0xFF, old_y + 256)
    fx.set_bg_scroll(0, (cam_x >> 3) & 0xFF, bg0_y + 256)

    local buf = {}
    for line = 0, 159 do
        local idx = (old_y + line) // 8
        if idx < 0 then idx = 0 elseif idx > 31 then idx = 31 end
        local val = CHAOS_ANGEL_SKY_BANDS[idx + 1]
        if val == 0 then
            buf[line + 1] = 0
        elseif val == -1 then
            buf[line + 1] = (cam_x >> 6) & 0xFF
        else
            buf[line + 1] = (timer >> (4 - val)) & 0xFF
        end
    end
    fx.set_hblank("bg3_x", buf)
end

-- Indoor vertical-wrap HBlank split (`sub_8050FF0`)
local function scroll_indoor(cam_x, cam_y)
    local bg3_y = ((cam_y // 1024) < 0x60) and (cam_y // 512) or 0x60
    local bg0_y = (cam_y >> 3) & 0xFF
    fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, bg3_y)
    fx.set_bg_scroll(0, (cam_x >> 3) & 0xFF, bg0_y)

    local wrap_y = (bg0_y - 0x100) & 0xFFFF
    local lines = fx.get_hblank_lines(0)
    local buf = {}
    for line = 0, lines - 1 do
        if (bg0_y + line) >= 0x100 then
            buf[line + 1] = wrap_y
        else
            buf[line + 1] = bg0_y
        end
    end
    fx.set_hblank("bg0_y", buf)
end

local act1_def = {
    on_load = chaos_angel_bg_init,
    on_bg_scroll = function(cam_x, cam_y)
        if cam_x > 0x527 and (cam_x <= 0x28FB or (cam_x > 0x301B and cam_x <= 0x3647)) then
            scroll_indoor(cam_x, cam_y)
        else
            scroll_outdoor(cam_x, cam_y)
        end
    end,
}

local act2_def = {
    on_load = chaos_angel_bg_init,
    on_bg_scroll = function(cam_x, cam_y)
        local indoor = (cam_x > 0x88F and cam_x <= 0x2237)
            or (cam_x > 0x3493 and cam_x <= 0x3EBF)
            or (cam_x > 0x439F and cam_x <= 0x505F)
        if indoor then
            scroll_indoor(cam_x, cam_y)
        else
            scroll_outdoor(cam_x, cam_y)
        end
    end,
}

local act3_def = {
    on_load = chaos_angel_bg_init,
    on_bg_scroll = scroll_outdoor,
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

local boss_def = {
    on_load = function()
        fx.set_bg_regs(0, { charbase = 3, screenbase = 25, target_tiles_x = 64, target_tiles_y = 64, bgcnt = 0x990D })
        fx.set_bg_regs(3, { charbase = 2, screenbase = 29, bgcnt = 0x1D0A })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        fx.set_bg_scroll(0, cam_x - 840, cam_y - 440)
        fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, cam_y // 512)
    end,
}

if fx and fx.add then
    fx.add("chaos_angel.act_1", act1_def)
    fx.add("chaos_angel.act_2", act2_def)
    fx.add("chaos_angel.act_3", act3_def)
    fx.add("chaos_angel.hub", hub_def)
    fx.add("chaos_angel.boss", boss_def)
end

return {
    act_1 = act1_def,
    act_2 = act2_def,
    act_3 = act3_def,
    hub = hub_def,
    boss = boss_def,
}
