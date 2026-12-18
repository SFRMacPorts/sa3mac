-- Vanilla New Game Opening cutscene (cutscenes/new_game_opening.lua, id "new_game_opening").
-- 1:1 Lua port of src/game/sa3/cutscenes/new_game_opening.c (CreateNewGamesaveOpening, NewGameOpeningEnding_Create)
-- and the new-game visual sequence in opening.c (states 0, 4, 5).

local BGM_NEWGAME_INTRO = 8

local TM_EGGMAN_FRAME  = 299
local TM_EGGMAN_BG     = 300
local TM_EMERALD_FG    = 301
local TM_EMERALD_BG    = 302
local TM_WHITE_CURTAIN = 303
local TM_CHAOS_FLASH   = 304
local TM_HORIZON_GLOW  = 423
local TM_ROAD_AFFINE   = 424

local BG_FLAG_AFFINE = 4
local BG_FLAG_NO_PAL = 0x10

-- kNewGameOpeningIntroTextIds: opening story text IDs; kNewGameOpeningEndingTextIds: save-reset text ID
local OPENING_TEXT_IDS   = { 39, 40, 41, 63 }
local SAVE_RESET_TEXT_ID = 61

-- sTileInfoOpeningEggman hand/button frames
local EGGMAN_HAND_UP = { { 1466, 0 }, { 1466, 1 } }
local EGGMAN_HAND_DN = { { 1466, 2 }, { 1466, 3 } }

local function win0v_range(top_q, height_q)
    local top = top_q // 256
    local bot = top + (height_q // 256)
    return ((top & 0xFFFF) << 16) | (bot & 0xFFFF)
end

-- Opening170 for new-game states (0, 4, 5)
local function run_road_scene(cs, state, roster)
    cs:set_native_viewport(true)
    cs:set_stage_unk7(1)
    cs:set_blend(0xFF, 0, 0x10)
    cs:skip_allowed(false)
    cs:wait(1)

    -- Task_170_GameIntroInit
    cs:set_dispcnt(0x0042)
    cs:set_bgcnt(0, 0x1F0C)
    cs:set_bgcnt(1, 0x1708)
    cs:set_bgcnt(2, 0x6B81)
    cs:bg_scroll(0, 0, 0)
    cs:bg_scroll(1, 16, 116)
    cs:bg_scroll(2, 0, 0)
    cs:bg_scroll(3, 0, 0)

    cs:bg_load_tilemap(2, TM_ROAD_AFFINE, 0x0000, 11 * 0x800, BG_FLAG_AFFINE | 2)
    if state == 5 then
        cs:bg_load_tilemap(1, TM_HORIZON_GLOW, 0x8000, 23 * 0x800, BG_FLAG_NO_PAL | 1)
    end

    local spr0 = cs:gba_sprite(roster.leader_run_anim, roster.leader_run_variant, {
        x = 130, y = 140,
        oam_flags = 17 << 6,
        frame_flags = 0x1020,
        colors_group = "opening", colors_row = 0,
    })
    local spr28 = cs:gba_sprite(roster.partner_run_anim, roster.partner_run_variant, {
        x = 100, y = 140,
        oam_flags = 16 << 6,
        frame_flags = 0x1021,
        colors_group = "opening", colors_row = 1,
    })

    local tf50_x, tf50_y, tf50_sx, tf50_sy = 130, 140, -224, 224
    local tf5C_x, tf5C_y, tf5C_sx, tf5C_sy = 100, 140, -256, 256

    cs:init_hblank_road()
    for i = 0, 15 do
        cs:set_bg_color(0x50 + i, 0)
    end
    cs:set_blend(0x1D42, 0x1010, 0)

    local unk134 = -240
    local unk136 = 0x8C
    local unk138 = 0
    local unk13A = 0
    local unk13C = 0
    local unk13E = 0
    local unk140 = 0
    local unk142 = -48
    local unk14C = 0
    local pal = {}
    for i = 0, 15 do pal[i] = 0 end

    local function draw_runners()
        spr0:update()
        spr0:transform(0, tf50_sx, tf50_sy, tf50_x, tf50_y)
        spr0:display()
        spr28:update()
        spr28:transform(0, tf5C_sx, tf5C_sy, tf5C_x, tf5C_y)
        spr28:display()
    end

    local function step_road()
        unk138 = (unk138 + unk140) & 0xFFF
        unk13A = (unk13A + unk142) & 0x7FF
        cs:update_hblank_road(unk136, unk134, unk138, unk13A)
    end

    local function update_horizon_runners(param0)
        if param0 < 256 then
            local r0 = ((param0 + 32) // 16) - 4
            tf50_y = unk136 - r0
            local r1 = (param0 // 16) - 4
            tf5C_y = unk136 - r1

            local half = param0 // 2
            local sum = half + param0
            tf50_x = half + 0x82 + param0
            spr0:set_pos(tf50_x, tf50_y)
            local s0 = 0xE0 - sum
            if s0 > 0 then
                tf50_sx = -s0
                tf50_sy = s0
            end

            local x2 = (param0 * 2) - ((param0 // 4) - 100)
            tf5C_x = x2
            spr28:set_pos(tf5C_x, tf5C_y)
            local s1 = 0x100 - sum
            if s1 > 0 then
                tf5C_sx = -s1
                tf5C_sy = s1
            end
        end
    end

    cs:wait(1)

    if state == 5 then
        -- OpeningRun_TaskWaitStart
        while true do
            cs:set_dispcnt(0x1641)
            update_horizon_runners(unk13E)
            cs:apply_road_palette(0)
            draw_runners()
            step_road()
            if unk13C > 0 then
                unk13C = unk13C - 1
                cs:wait(1)
            else
                unk13C = 0
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskPaletteRamp
        while true do
            update_horizon_runners(unk13E // 2)
            cs:apply_road_palette(unk13C // 8)
            draw_runners()
            step_road()
            unk13C = unk13C + 1
            if unk13C <= 0x3F then
                if unk13C > 0x20 then
                    unk13E = (unk13E + 1) & 0xFFFF
                end
                cs:wait(1)
            else
                unk13E = (unk13E + 1) & 0xFFFF
                cs:apply_road_palette(7)
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskRunAndFadeOut
        while true do
            unk14C = (unk14C + 1) & 0xFF
            update_horizon_runners(unk13E // 2)
            unk13C = unk13C + 1
            unk13E = unk13E + 1
            if unk14C == 0 then
                for i = 0, 15 do pal[i] = 0 end
            end
            for i = 0, 15 do
                if unk14C > i * 4 then
                    local chan = unk14C - i * 4
                    pal[i] = (chan > 31) and 31 or chan
                end
            end
            for i = 0, 15 do
                local c = pal[i] & 31
                cs:set_bg_color(0x50 + i, c | (c << 5) | (c << 10))
            end
            draw_runners()
            step_road()
            if unk14C == 0x95 then
                cs:fade_m4a(5)
            end
            if unk14C > 0x9F then
                cs:set_blend(0xBF, 0, 0x10)
                cs:clear_hblank()
                cs:wait(1) -- OpeningRun_TaskExit
                cs:set_native_viewport(false)
                return
            end
            cs:wait(1)
        end
    else
        -- OpeningRun_TaskWaitBeforeBlend
        while true do
            cs:set_dispcnt(0x1441)
            cs:set_blend(0, 0, 0)
            unk13C = unk13C - 1
            draw_runners()
            step_road()
            if unk13C <= 0 then
                unk13C = 150
                cs:set_blend(0x3F41, 0x1000, 0)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskCrossfade
        while true do
            unk13C = unk13C - 1
            if unk13C > 0x8D then
                local r0 = (0x96 - unk13C) * 2
                cs:set_blend(nil, ((0x10 - r0) << 8) | r0, nil)
            elseif unk13C <= 8 then
                local r2 = unk13C * 2
                cs:set_blend(nil, ((0x10 - r2) << 8) | r2, nil)
            else
                cs:set_blend(nil, 0x10, nil)
            end
            draw_runners()
            step_road()
            if unk13C <= 0 then
                if state == 4 then
                    unk13C = 1
                end
                cs:set_dispcnt(0x1441)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskSpawnNextScene
        while true do
            unk13C = unk13C - 1
            if unk13C > 0 then
                draw_runners()
                step_road()
                cs:wait(1)
            else
                cs:set_blend(0xFF, 0, 0x10)
                cs:clear_hblank()
                cs:set_native_viewport(false)
                return
            end
        end
    end
end

-- OpeningA0(1): Chaos Emerald scroll
local function run_emerald_scroll(cs)
    cs:set_dispcnt(0x1040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0C81)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EMERALD_BG, 0x0000, 12 * 0x800, BG_FLAG_AFFINE | 1)

    cs:set_dispcnt(cs:get_dispcnt() | 0x400)
    cs:set_bgcnt(2, 0x5888)
    cs:bg_scroll(2, 0, 0)
    cs:bg_load_tilemap(2, TM_EMERALD_FG, 0x8000, 24 * 0x800, BG_FLAG_AFFINE | 2)

    cs:set_bg_color(0, 0)
    cs:wait(1)

    local unk14, unkC = 0x3000, 0x4000
    local unk18, unk1C, unk1, unk4 = 0, 0, 2, 0

    cs:set_blend(0x3FFF, 0x1F, 0x10)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x3117)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk14, unkC))
    cs:wait(1)

    while true do
        local done = false
        if unk4 > 4 then
            if unk18 <= 0x4FFF then
                unk18 = unk18 + (unk1 << 8)
                if unk18 > 0x4FFF then
                    unk18 = 0x5000
                    done = true
                end
            end
        else
            unk4 = unk4 + 1
            if unk4 > 4 and unk18 <= 0x4FFF then
                unk18 = unk18 + (unk1 << 8)
                if unk18 > 0x4FFF then
                    unk18 = 0x5000
                    done = true
                end
            end
        end
        cs:set_win_reg(2, win0v_range(unk14, unkC))
        cs:bg_scroll(2, unk18 // 256, unk1C // 256)
        if done then
            return
        end
        cs:wait(1)
    end
end

-- OpeningEggman(1): Eggman pushing the Chaos Control button (no nametag)
local function run_eggman_scene(cs)
    local unk10, unk8 = 0x4000, 0x2000
    local bg2_sx, bg2_sy = 0, -0x6400
    local unk1C, unk20 = 0xB400, 0xA000
    local unk1, unk4, unk2 = 1, 0, 0

    cs:set_dispcnt(0x7140)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x400)
    cs:set_bgcnt(2, 0x5888)
    cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
    cs:bg_load_tilemap(2, TM_EGGMAN_BG, 0x8000, 24 * 0x800, BG_FLAG_AFFINE | 2)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0681)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EGGMAN_FRAME, 0x0000, 6 * 0x800, BG_FLAG_AFFINE | 1)

    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:set_bg_color(0, 0)
    cs:wait(1)

    local hand_up, hand_dn
    local bld_y = 0x10
    local started = false

    -- OpeningEggman_TaskOpenWindow
    while true do
        local reached = 0
        if not started then
            cs:set_blend(0xC2, nil, 0x10)
            bld_y = 0x10
            cs:set_dispcnt((cs:get_dispcnt() | 0x6000) & 0xFEFF)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x1137)
            cs:set_win_reg(5, 0)
            unk4 = 0x1000
            started = true
            hand_up = {
                cs:gba_sprite(EGGMAN_HAND_UP[1][1], EGGMAN_HAND_UP[1][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_UP[2][1], EGGMAN_HAND_UP[2][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
            hand_dn = {
                cs:gba_sprite(EGGMAN_HAND_DN[1][1], EGGMAN_HAND_DN[1][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_DN[2][1], EGGMAN_HAND_DN[2][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
        end
        if unk10 >= 0x3000 then
            unk10 = unk10 - 0x100
            if unk10 <= 0x3000 then
                unk10 = 0x3000
                reached = reached + 1
            end
        end
        if unk8 <= 0x4000 then
            unk8 = unk8 + 0x200
            if unk8 >= 0x4000 then
                unk8 = 0x4000
                reached = reached + 1
            end
        end
        if bld_y ~= 0 then
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            unk4 = (unk4 - 0x100) & 0xFFFF
        else
            reached = reached + 1
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if reached == 3 then
            cs:set_blend(0xF0, 0x1F, 0)
            bld_y = 0
            cs:set_win_reg(4, 0x3017)
            unk4 = 0
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    -- OpeningEggman_TaskScrollBackdrop
    while true do
        if bg2_sy < 0 then
            bg2_sy = bg2_sy + (unk1 << 8)
            if bg2_sy >= 0 then bg2_sy = 0 end
        end
        if bld_y < 0x10 then
            unk4 = (unk4 + 0x80) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
        else
            cs:set_bg_color(0, 0)
        end
        unk2 = unk2 + 1
        if unk2 > 150 then
            unk4 = 0x1000
            unk2 = 0
            cs:set_blend(0xD0, 0x1F, 0x10)
            bld_y = 0x10
            cs:set_win_reg(4, 0x3017)
            cs:set_bg_color(0, 0)
            cs:wait(1)
            break
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskShowNameTag
    while true do
        if bld_y == 0 then
            unk2 = unk2 + 1
            if unk2 > 60 then
                unk2 = 0
                unk4 = 0
                cs:wait(1)
                break
            end
        else
            unk4 = (unk4 - 0x100) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskFadeOut
    while true do
        if bld_y >= 0x10 then
            bld_y = 0x10
            cs:set_blend(nil, nil, 0x10)
            cs:set_win_reg(4, 0x2017)
            unk2 = 0
            cs:wait(1)
            break
        end
        unk4 = (unk4 + 0x100) & 0xFFFF
        bld_y = unk4 >> 8
        cs:set_blend(nil, nil, bld_y)
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskRaiseHand
    while true do
        local hx, hy = unk1C // 256, unk20 // 256
        hand_up[1]:set_pos(hx, hy); hand_up[1]:display()
        hand_up[2]:set_pos(hx, hy); hand_up[2]:display()

        local hand_done = false
        if unk20 >= 0x7000 then
            unk20 = unk20 - 0x80 - (unk1 << 7)
            if unk20 <= 0x7000 then
                unk20 = 0x7000
                hand_done = true
            end
        end
        if hand_done then
            unk2 = unk2 + 1
            if unk2 > 60 then
                unk2 = 0
                cs:wait(1)
                break
            end
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskPressButton
    while true do
        local hx, hy = unk1C // 256, unk20 // 256
        hand_dn[1]:set_pos(hx, hy); hand_dn[1]:display()
        hand_dn[2]:set_pos(hx, hy); hand_dn[2]:display()
        if unk2 > 0x13 then
            return
        end
        unk2 = unk2 + 1
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end
end

-- Opening94_A(1): Chaos Control light flash
local function run_chaos_flash(cs)
    local unk10, unk8, unk2 = 0x3000, 0x4000, 0

    cs:set_dispcnt(0x1040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0D81)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EMERALD_BG, 0x0000, 13 * 0x800, BG_FLAG_AFFINE | 1)
    cs:set_bg_color(0, 0)
    cs:wait(1)

    cs:set_blend(0x3FFF, 0x1F, 0x10)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x3117)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:wait(1)

    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        unk2 = unk2 + 1
        if unk2 == 4 then
            cs:set_dispcnt(cs:get_dispcnt() | 0x400)
        end
        if unk2 == 5 then
            cs:set_bgcnt(2, 0x5D88)
            cs:bg_scroll(2, 0, 0)
            cs:bg_load_tilemap(2, TM_CHAOS_FLASH, 0x8000, 29 * 0x800, 6)
        end
        if unk2 > 0xA then
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    local unk4, bld_y, started = 0, 0, false
    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if not started then
            cs:set_blend(0x3FBF, nil, 0)
            cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x24)
            cs:set_win_reg(5, 0)
            unk4, bld_y, started = 0, 0, true
        end
        if bld_y <= 0xE then
            unk4 = (unk4 + 0x30) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            cs:wait(1)
        else
            return
        end
    end
end

-- Opening54(1): Whiteout curtain
local function run_whiteout_curtain(cs)
    local unk10, unk8 = 0x3000, 0x4000

    cs:set_dispcnt(0x7040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x100)
    cs:set_bgcnt(0, 0x5888)
    cs:bg_scroll(0, 0, 0)
    cs:bg_load_tilemap(0, TM_WHITE_CURTAIN, 0x8000, 24 * 0x800, 4)
    cs:set_bg_color(0, 0)
    cs:wait(1)

    cs:set_blend(0x3FBF, nil, 0)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x21)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:wait(1)

    local unk4, bld_y = 0, 0
    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if bld_y <= 0xE then
            unk4 = (unk4 + 0x30) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            cs:wait(1)
        else
            return
        end
    end
end

local function setup_text_screen(cs, clear_bld_y, play_music)
    local info = cs:get_stage_info()
    cs:set_dispcnt(0x3040) -- DISPCNT_OBJ_ON | DISPCNT_WIN0_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_0
    cs:set_win_reg(0, info.display_width)
    cs:set_win_reg(2, info.display_height)
    cs:or_win_reg(4, 0x3F)
    cs:or_win_reg(5, 0x1F)
    if clear_bld_y then
        cs:set_blend(0x3FFF, nil, 0)
    else
        cs:set_blend(0x3FFF, nil, nil)
    end
    cs:zero_bg_char_tile0(2)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(1, 0x12, 0x20, 0, 0x40, 0x20)
    cs:bg_clear_tilemap(0, 0, 0, 0, 0xFF, 0x40)
    cs:set_bg_color(0, 0)
    cs:stop_all_audio()
    if play_music then
        cs:play_m4a(BGM_NEWGAME_INTRO)
    end
end

-- NewGameOpeningEnding_Create: Save reset notice -> 60f hold -> reset save -> title
local function run_save_reset_notice(cs)
    setup_text_screen(cs, false, false)
    cs:wait(1)

    cs:set_blend(nil, nil, 0)
    cs:notif_begin(0, SAVE_RESET_TEXT_ID, 0x0A, 0x41, true)
    while true do
        cs:set_blend(nil, nil, 0)
        local done = cs:notif_step(0)
        cs:notif_draw(0)
        cs:wait(1)
        if done then
            break
        end
    end

    -- NewGameOpeningEnding_TaskWaitAndSave: 60 frames holding notification text
    for i = 1, 60 do
        cs:notif_draw(0)
        if i == 60 then
            cs:save_reset_step()
        end
        cs:wait(1)
    end
    -- NewGameOpeningEnding_TaskReturnToTitle runs via opts.on_complete -> cs:finish_save_reset_to_title
end

return {
    skippable = false,

    run = function(cs, opts)
        cs:skip_allowed(false)

        if type(opts) == "table" and opts.mode == "save_reset" then
            run_save_reset_notice(cs)
            return
        end

        -- 1. Four story narration cards (CreateNewGamesaveOpening / NewGameOpening_TaskShowLine)
        setup_text_screen(cs, true, true)
        cs:wait(1)

        for i = 1, #OPENING_TEXT_IDS do
            cs:notif_begin(0, OPENING_TEXT_IDS[i], 0x0A, 0x41, true)
            while true do
                local done = cs:notif_step(0)
                cs:notif_draw(0)
                cs:wait(1)
                if done then
                    break
                end
            end
            -- NewGameOpening_TaskNextLine: 1 blank transition frame between cards (and before NewGameOpening_TaskStartIntro)
            cs:wait(1)
        end

        -- 2. Opening visual sequence (NewGameOpening_TaskStartIntro -> CreateGameIntroState(0) -> ... -> state 5)
        local roster = cs:opening_roster()
        run_road_scene(cs, 0, roster)
        run_emerald_scroll(cs)
        run_road_scene(cs, 4, roster)
        run_eggman_scene(cs)
        run_chaos_flash(cs)
        run_whiteout_curtain(cs)
        run_road_scene(cs, 5, roster)
    end,

    on_skip = function(cs, opts)
        cs:clear_hblank()
        cs:set_native_viewport(false)
    end,
}
