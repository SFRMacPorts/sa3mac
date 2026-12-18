-- Final zones (Altar Emerald, Nonaggression), Bonus Games & Single-Pak MP
-- background setup and scroll (`camera.c` StageBg_InitBonusCapsule / StageBg_InitBonusEnemies / StageBg_InitNonaggression /
-- StageBg_InitSinglePak / StageBg_TaskBonusCapsuleStatic / StageBg_TaskBonusEnemiesParallax / StageBg_InitAltarEmerald / StageBg_TaskSinglePakParallax).

local fx = sa3.stage_fx

local altar_emerald_def = {
    on_load = function()
        fx.set_bg_regs(3, { charbase = 2, screenbase = 29, bgcnt = 0x9D0A })
        -- GBA StageBg_InitAltarEmerald/StageBg_TaskAltarEmeraldStatic never reset BG3 scroll, so entering Altar Emerald
        -- from Zone 7 Hub's Final Zone Ring (x=432, cam_x~320) preserves BG3HOFS=5, BG3VOFS=0.
        local sx, sy = fx.get_bg_scroll(3)
        if sx == 0 and sy == 0 then
            fx.set_bg_scroll(3, 5, 0)
        end
    end,
    on_bg_scroll = function(_cam_x, _cam_y) end,
}

local nonaggression_def = {
    on_load = function()
        fx.set_bg_regs(0, { charbase = 3, screenbase = 27, target_tiles_x = 64, target_tiles_y = 32, bgcnt = 0x5B0C })
        fx.set_bg_regs(3, { charbase = 1, screenbase = 29, target_tiles_x = 32, target_tiles_y = 32, bgcnt = 0x1D06 })
        fx.set_disp_cnt_mask(0x1000, true)
    end,
    on_bg_scroll = function(_cam_x, _cam_y) end,
}

local function get_language()
    local lang = (sa3.save and tonumber(sa3.save.language)) or 1
    if lang < 0 or lang > 5 then lang = 1 end
    return lang
end

local bonus_capsule_def = {
    on_load = function()
        local lang = get_language()
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_regs(0, { charbase = 2, screenbase = 20, clear_screenbase = true, target_tiles_x = 30, target_tiles_y = 20, bgcnt = 0x1408, tilemap_id = 455 + lang, draw = true })
        fx.set_bg_regs(3, { charbase = 3, screenbase = 18, target_tiles_x = 32, target_tiles_y = 32, bgcnt = 0x120F })
    end,
    on_bg_scroll = function(_cam_x, _cam_y)
        fx.set_bg_scroll(3, 0, 0)
    end,
}

local bonus_enemies_def = {
    on_load = function()
        local lang = get_language()
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_regs(0, { charbase = 2, screenbase = 20, clear_screenbase = true, target_tiles_x = 30, target_tiles_y = 8, bgcnt = 0x1408, tilemap_id = 461 + lang, draw = true })
        fx.set_bg_regs(3, { charbase = 3, screenbase = 18, target_tiles_x = 32, target_tiles_y = 32, bgcnt = 0x120E })
    end,
    on_bg_scroll = function(_cam_x, cam_y)
        local sy = 0
        if sa3.stage.zone == 4 then
            sy = (cam_y // 8) + (cam_y // 16)
        end
        fx.set_bg_scroll(3, 0, sy)
    end,
}

local singlepak_mp_def = {
    on_load = function()
        fx.set_bg_scroll(0, 0, 0)
        fx.set_bg_scroll(3, 0, 0)
        fx.set_bg_regs(3, { charbase = 2, screenbase = 29, target_tiles_x = 32, target_tiles_y = 20, bgcnt = 0x1D0A })
    end,
    on_bg_scroll = function(cam_x, cam_y)
        fx.set_bg_scroll(3, (cam_x >> 6) & 0xFF, cam_y // 512)
    end,
}

if fx and fx.add then
    fx.add("altar_emerald", altar_emerald_def)
    fx.add("nonaggression", nonaggression_def)
    fx.add("singlepak_mp", singlepak_mp_def)

    local zones = {
        "route_99", "sunset_hill", "ocean_base", "toy_kingdom",
        "twinkle_snow", "cyber_track", "chaos_angel",
    }
    for i = 1, #zones do
        fx.add(zones[i] .. ".bonus_capsule", bonus_capsule_def)
        fx.add(zones[i] .. ".bonus_enemies", bonus_enemies_def)
    end
end

return {
    altar_emerald = altar_emerald_def,
    nonaggression = nonaggression_def,
    bonus_capsule = bonus_capsule_def,
    bonus_enemies = bonus_enemies_def,
    singlepak_mp = singlepak_mp_def,
}
