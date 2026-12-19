-- Zone 7: Chaos Angel, Hub & Boss background scroll + sky/indoor HBlank switch
-- (`camera.c` StageBg_InitZone7 / StageBg_TaskZone7Act3LowerHalf / StageBg_ScrollZone7LowerHalf / StageBg_ScrollZone7UpperHalf / StageBg_InitZone7Boss / StageBg_TaskZone7HubParallax / StageBg_TaskZone7Act1Regions / StageBg_TaskZone7Act2Regions / StageBg_TaskZone7BossParallax).

local fx = sa3.stage_fx

-- Per-8px-band sky drift table (`kStageBgZone7BandModes` in camera.c)
local CHAOS_ANGEL_SKY_BANDS = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, 1, 2, 3,
    3, 4, 4, 4, 4, 4, 4, 4, 4,  4,  4,  4,  4, 4, 4, 4,
}

local function chaos_angel_bg_init()
    fx.set_bg_regs(3, { charbase = 2, screenbase = 22, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x960A })
    fx.set_bg_regs(0, { charbase = 3, screenbase = 28, target_tiles_x = 32, target_tiles_y = 64, bgcnt = 0x9C0E })
end

-- Outdoor sky HBlank bands (`StageBg_ScrollZone7LowerHalf`)
local function scroll_outdoor(cam_x, cam_y)
    local timer = (sa3.stage.timer or 0) & 0x7FF
    local old_y = ((cam_y // 1024) < 0x60) and (cam_y // 512) or 0x60
    local bg0_y = cam_y // 512
    if bg0_y > 0x60 then bg0_y = 0x60 end

    fx.set_bg_scroll(3, (cam_x >> 4) & 0xFF, old_y + 256)
    fx.set_bg_scroll(0, (cam_x >> 3) & 0xFF, bg0_y + 256)

    local lines = fx.get_hblank_lines(3)
    local buf = {}
    for line = 0, lines - 1 do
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

-- Indoor vertical-wrap HBlank split (`StageBg_ScrollZone7UpperHalf`)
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

local function bg_switch_x(cam_x)
    local vw = (sa3.camera and sa3.camera.view_width) or 240
    if vw == 240 then return cam_x end
    return cam_x + (vw // 2) - 120
end

local act1_def = {
    on_load = chaos_angel_bg_init,
    on_bg_scroll = function(cam_x, cam_y)
        local cx = bg_switch_x(cam_x)
        if cx > 0x527 and (cx <= 0x28FB or (cx > 0x301B and cx <= 0x3647)) then
            scroll_indoor(cam_x, cam_y)
        else
            scroll_outdoor(cam_x, cam_y)
        end
    end,
}

local act2_def = {
    on_load = chaos_angel_bg_init,
    on_bg_scroll = function(cam_x, cam_y)
        local cx = bg_switch_x(cam_x)
        local indoor = (cx > 0x88F and cx <= 0x2237)
            or (cx > 0x3493 and cx <= 0x3EBF)
            or (cx > 0x439F and cx <= 0x505F)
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

-- Egg Gravity's spike frame (BG0) has its top-left corner at world (840, 440). The GBA copies the 64-tile-wide map
-- into a 32-tile-wide hardware layer (bgcnt 0x990D), so only the picture's left 256 px reach the screen, repeated
-- every 256 px: the spike rows run across the whole arena and the black around the frame in the right half of the
-- picture never shows. The GBA camera stays inside the arena (world x 832..1232, y 440..728), so a view wider or
-- taller than 240x160 is cropped to that same window and shows the stage art around the arena instead.
local BOSS_FRAME_WORLD_X = 840
local BOSS_FRAME_WORLD_Y = 440
local BOSS_FRAME_HW_WIDTH = 256
local BOSS_ARENA = { left = 832, right = 1232, top = 440, bottom = 728 }
local BOSS_FRAME_CROP = {
    x = BOSS_ARENA.left - BOSS_FRAME_WORLD_X,
    y = BOSS_ARENA.top - BOSS_FRAME_WORLD_Y,
    width = BOSS_ARENA.right - BOSS_ARENA.left,
    height = BOSS_ARENA.bottom - BOSS_ARENA.top,
}

local boss_def = {
    on_load = function()
        fx.set_bg_regs(0, { charbase = 3, screenbase = 25, target_tiles_x = 64, target_tiles_y = 64, bgcnt = 0x990D })
        fx.set_bg_regs(3, { charbase = 2, screenbase = 29, bgcnt = 0x1D0A })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        local frame_x = cam_x - BOSS_FRAME_WORLD_X
        local frame_y = cam_y - BOSS_FRAME_WORLD_Y
        fx.set_bg_scroll(0, frame_x, frame_y)
        fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, cam_y // 512)
        if sa3.stage and sa3.stage.set_bg_layer_opts then
            sa3.stage.set_bg_layer_opts(0, {
                wrap_x = true,
                wrap_width = BOSS_FRAME_HW_WIDTH,
                scroll_x = frame_x,
                scroll_y = frame_y,
                crop = BOSS_FRAME_CROP,
            })
        end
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
