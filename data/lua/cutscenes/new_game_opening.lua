-- Vanilla New Game Opening cutscene (cutscenes/new_game_opening.lua, id "new_game_opening").
-- 1:1 Lua port of src/game/sa3/cutscenes/new_game_opening.c (NewGameOpening_Create, NewGameOpeningEnding_Create)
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

-- kOpeningEggmanTileLoads hand/button frames
local EGGMAN_HAND_UP = { { 1466, 0 }, { 1466, 1 } }
local EGGMAN_HAND_DN = { { 1466, 2 }, { 1466, 3 } }

local function win0v_range(top_q, height_q)
    local top = top_q // 256
    local bot = top + (height_q // 256)
    return ((top & 0xFFFF) << 16) | (bot & 0xFFFF)
end

-- OpeningRunState for new-game states (0, 4, 5)
local function run_road_scene(cs, state, roster)
    cs:set_native_viewport(true)
    cs:set_opening_skippable(1)
    cs:set_blend(0xFF, 0, 0x10)
    cs:skip_allowed(false)
    cs:wait(1)

    -- OpeningRun_TaskInit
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

    local spr_runner_a = cs:gba_sprite(roster.leader_run_anim, roster.leader_run_variant, {
        x = 130, y = 140,
        oam_flags = 17 << 6,
        frame_flags = 0x1020,
        colors_group = "opening", colors_row = 0,
    })
    local spr_runner_b = cs:gba_sprite(roster.partner_run_anim, roster.partner_run_variant, {
        x = 100, y = 140,
        oam_flags = 16 << 6,
        frame_flags = 0x1021,
        colors_group = "opening", colors_row = 1,
    })

    local tf_runner_a_x, tf_runner_a_y, tf_runner_a_sx, tf_runner_a_sy = 130, 140, -224, 224
    local tf_runner_b_x, tf_runner_b_y, tf_runner_b_sx, tf_runner_b_sy = 100, 140, -256, 256

    cs:init_hblank_road()
    for i = 0, 15 do
        cs:set_bg_color(0x50 + i, 0)
    end
    cs:set_blend(0x1D42, 0x1010, 0)

    local floor_center_x = -240
    local horizon_y = 0x8C
    local floor_scroll_x = 0
    local floor_scroll_y = 0
    local phase_timer = 0
    local run_progress = 0
    local floor_scroll_speed_x = 0
    local floor_scroll_speed_y = -48
    local ramp_frame = 0
    local floor_palette = {}
    for i = 0, 15 do floor_palette[i] = 0 end

    local function draw_runners()
        spr_runner_a:update()
        spr_runner_a:transform(0, tf_runner_a_sx, tf_runner_a_sy, tf_runner_a_x, tf_runner_a_y)
        spr_runner_a:display()
        spr_runner_b:update()
        spr_runner_b:transform(0, tf_runner_b_sx, tf_runner_b_sy, tf_runner_b_x, tf_runner_b_y)
        spr_runner_b:display()
    end

    local function step_road()
        floor_scroll_x = (floor_scroll_x + floor_scroll_speed_x) & 0xFFF
        floor_scroll_y = (floor_scroll_y + floor_scroll_speed_y) & 0x7FF
        cs:update_hblank_road(horizon_y, floor_center_x, floor_scroll_x, floor_scroll_y)
    end

    local function update_horizon_runners(progress)
        if progress < 256 then
            local r0 = ((progress + 32) // 16) - 4
            tf_runner_a_y = horizon_y - r0
            local r1 = (progress // 16) - 4
            tf_runner_b_y = horizon_y - r1

            local half = progress // 2
            local sum = half + progress
            tf_runner_a_x = half + 0x82 + progress
            spr_runner_a:set_pos(tf_runner_a_x, tf_runner_a_y)
            local s0 = 0xE0 - sum
            if s0 > 0 then
                tf_runner_a_sx = -s0
                tf_runner_a_sy = s0
            end

            local x2 = (progress * 2) - ((progress // 4) - 100)
            tf_runner_b_x = x2
            spr_runner_b:set_pos(tf_runner_b_x, tf_runner_b_y)
            local s1 = 0x100 - sum
            if s1 > 0 then
                tf_runner_b_sx = -s1
                tf_runner_b_sy = s1
            end
        end
    end

    cs:wait(1)

    if state == 5 then
        -- OpeningRun_TaskWaitStart
        while true do
            cs:set_dispcnt(0x1641)
            update_horizon_runners(run_progress)
            cs:apply_road_palette(0)
            draw_runners()
            step_road()
            if phase_timer > 0 then
                phase_timer = phase_timer - 1
                cs:wait(1)
            else
                phase_timer = 0
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskPaletteRamp
        while true do
            update_horizon_runners(run_progress // 2)
            cs:apply_road_palette(phase_timer // 8)
            draw_runners()
            step_road()
            phase_timer = phase_timer + 1
            if phase_timer <= 0x3F then
                if phase_timer > 0x20 then
                    run_progress = (run_progress + 1) & 0xFFFF
                end
                cs:wait(1)
            else
                run_progress = (run_progress + 1) & 0xFFFF
                cs:apply_road_palette(7)
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskRunAndFadeOut
        while true do
            ramp_frame = (ramp_frame + 1) & 0xFF
            update_horizon_runners(run_progress // 2)
            phase_timer = phase_timer + 1
            run_progress = run_progress + 1
            if ramp_frame == 0 then
                for i = 0, 15 do floor_palette[i] = 0 end
            end
            for i = 0, 15 do
                if ramp_frame > i * 4 then
                    local chan = ramp_frame - i * 4
                    floor_palette[i] = (chan > 31) and 31 or chan
                end
            end
            for i = 0, 15 do
                local c = floor_palette[i] & 31
                cs:set_bg_color(0x50 + i, c | (c << 5) | (c << 10))
            end
            draw_runners()
            step_road()
            if ramp_frame == 0x95 then
                cs:fade_m4a(5)
            end
            if ramp_frame > 0x9F then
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
            phase_timer = phase_timer - 1
            draw_runners()
            step_road()
            if phase_timer <= 0 then
                phase_timer = 150
                cs:set_blend(0x3F41, 0x1000, 0)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskCrossfade
        while true do
            phase_timer = phase_timer - 1
            if phase_timer > 0x8D then
                local r0 = (0x96 - phase_timer) * 2
                cs:set_blend(nil, ((0x10 - r0) << 8) | r0, nil)
            elseif phase_timer <= 8 then
                local r2 = phase_timer * 2
                cs:set_blend(nil, ((0x10 - r2) << 8) | r2, nil)
            else
                cs:set_blend(nil, 0x10, nil)
            end
            draw_runners()
            step_road()
            if phase_timer <= 0 then
                if state == 4 then
                    phase_timer = 1
                end
                cs:set_dispcnt(0x1441)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskSpawnNextScene
        while true do
            phase_timer = phase_timer - 1
            if phase_timer > 0 then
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

-- OpeningPanState(1): Chaos Emerald scroll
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

    local q_window_top, q_window_height = 0x3000, 0x4000
    local q_scroll_x, q_scroll_y, scroll_speed, delay_frames = 0, 0, 2, 0

    cs:set_blend(0x3FFF, 0x1F, 0x10)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x3117)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
    cs:wait(1)

    while true do
        local done = false
        if delay_frames > 4 then
            if q_scroll_x <= 0x4FFF then
                q_scroll_x = q_scroll_x + (scroll_speed << 8)
                if q_scroll_x > 0x4FFF then
                    q_scroll_x = 0x5000
                    done = true
                end
            end
        else
            delay_frames = delay_frames + 1
            if delay_frames > 4 and q_scroll_x <= 0x4FFF then
                q_scroll_x = q_scroll_x + (scroll_speed << 8)
                if q_scroll_x > 0x4FFF then
                    q_scroll_x = 0x5000
                    done = true
                end
            end
        end
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_scroll_x // 256, q_scroll_y // 256)
        if done then
            return
        end
        cs:wait(1)
    end
end

-- OpeningEggmanState(1): Eggman pushing the Chaos Control button (no nametag)
local function run_eggman_scene(cs)
    local q_window_top, q_window_height = 0x4000, 0x2000
    local q_bg_scroll_x, q_bg_scroll_y = 0, -0x6400
    local q_hand_x, q_hand_y = 0xB400, 0xA000
    local speed, q_fade_y, frame_counter = 1, 0, 0

    cs:set_dispcnt(0x7140)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x400)
    cs:set_bgcnt(2, 0x5888)
    cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
    cs:bg_load_tilemap(2, TM_EGGMAN_BG, 0x8000, 24 * 0x800, BG_FLAG_AFFINE | 2)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0681)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EGGMAN_FRAME, 0x0000, 6 * 0x800, BG_FLAG_AFFINE | 1)

    cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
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
            q_fade_y = 0x1000
            started = true
            hand_up = {
                cs:gba_sprite(EGGMAN_HAND_UP[1][1], EGGMAN_HAND_UP[1][2], {
                    x = q_hand_x // 256, y = q_hand_y // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_UP[2][1], EGGMAN_HAND_UP[2][2], {
                    x = q_hand_x // 256, y = q_hand_y // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
            hand_dn = {
                cs:gba_sprite(EGGMAN_HAND_DN[1][1], EGGMAN_HAND_DN[1][2], {
                    x = q_hand_x // 256, y = q_hand_y // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_DN[2][1], EGGMAN_HAND_DN[2][2], {
                    x = q_hand_x // 256, y = q_hand_y // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
        end
        if q_window_top >= 0x3000 then
            q_window_top = q_window_top - 0x100
            if q_window_top <= 0x3000 then
                q_window_top = 0x3000
                reached = reached + 1
            end
        end
        if q_window_height <= 0x4000 then
            q_window_height = q_window_height + 0x200
            if q_window_height >= 0x4000 then
                q_window_height = 0x4000
                reached = reached + 1
            end
        end
        if bld_y ~= 0 then
            bld_y = q_fade_y >> 8
            cs:set_blend(nil, nil, bld_y)
            q_fade_y = (q_fade_y - 0x100) & 0xFFFF
        else
            reached = reached + 1
        end
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        if reached == 3 then
            cs:set_blend(0xF0, 0x1F, 0)
            bld_y = 0
            cs:set_win_reg(4, 0x3017)
            q_fade_y = 0
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    -- OpeningEggman_TaskScrollBackdrop
    while true do
        if q_bg_scroll_y < 0 then
            q_bg_scroll_y = q_bg_scroll_y + (speed << 8)
            if q_bg_scroll_y >= 0 then q_bg_scroll_y = 0 end
        end
        if bld_y < 0x10 then
            q_fade_y = (q_fade_y + 0x80) & 0xFFFF
            bld_y = q_fade_y >> 8
            cs:set_blend(nil, nil, bld_y)
        else
            cs:set_bg_color(0, 0)
        end
        frame_counter = frame_counter + 1
        if frame_counter > 150 then
            q_fade_y = 0x1000
            frame_counter = 0
            cs:set_blend(0xD0, 0x1F, 0x10)
            bld_y = 0x10
            cs:set_win_reg(4, 0x3017)
            cs:set_bg_color(0, 0)
            cs:wait(1)
            break
        end
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskShowNameTag
    while true do
        if bld_y == 0 then
            frame_counter = frame_counter + 1
            if frame_counter > 60 then
                frame_counter = 0
                q_fade_y = 0
                cs:wait(1)
                break
            end
        else
            q_fade_y = (q_fade_y - 0x100) & 0xFFFF
            bld_y = q_fade_y >> 8
            cs:set_blend(nil, nil, bld_y)
        end
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskFadeOut
    while true do
        if bld_y >= 0x10 then
            bld_y = 0x10
            cs:set_blend(nil, nil, 0x10)
            cs:set_win_reg(4, 0x2017)
            frame_counter = 0
            cs:wait(1)
            break
        end
        q_fade_y = (q_fade_y + 0x100) & 0xFFFF
        bld_y = q_fade_y >> 8
        cs:set_blend(nil, nil, bld_y)
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskRaiseHand
    while true do
        local hx, hy = q_hand_x // 256, q_hand_y // 256
        hand_up[1]:set_pos(hx, hy); hand_up[1]:display()
        hand_up[2]:set_pos(hx, hy); hand_up[2]:display()

        local hand_done = false
        if q_hand_y >= 0x7000 then
            q_hand_y = q_hand_y - 0x80 - (speed << 7)
            if q_hand_y <= 0x7000 then
                q_hand_y = 0x7000
                hand_done = true
            end
        end
        if hand_done then
            frame_counter = frame_counter + 1
            if frame_counter > 60 then
                frame_counter = 0
                cs:wait(1)
                break
            end
        end
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskPressButton
    while true do
        local hx, hy = q_hand_x // 256, q_hand_y // 256
        hand_dn[1]:set_pos(hx, hy); hand_dn[1]:display()
        hand_dn[2]:set_pos(hx, hy); hand_dn[2]:display()
        if frame_counter > 0x13 then
            return
        end
        frame_counter = frame_counter + 1
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        cs:bg_scroll(2, q_bg_scroll_x // 256, q_bg_scroll_y // 256)
        cs:wait(1)
    end
end

-- OpeningBackdropState(1): Chaos Control light flash
local function run_chaos_flash(cs)
    local q_window_top, q_window_height, frame_counter = 0x3000, 0x4000, 0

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
    cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
    cs:wait(1)

    while true do
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        frame_counter = frame_counter + 1
        if frame_counter == 4 then
            cs:set_dispcnt(cs:get_dispcnt() | 0x400)
        end
        if frame_counter == 5 then
            cs:set_bgcnt(2, 0x5D88)
            cs:bg_scroll(2, 0, 0)
            cs:bg_load_tilemap(2, TM_CHAOS_FLASH, 0x8000, 29 * 0x800, 6)
        end
        if frame_counter > 0xA then
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    local q_fade_y, bld_y, started = 0, 0, false
    while true do
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        if not started then
            cs:set_blend(0x3FBF, nil, 0)
            cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x24)
            cs:set_win_reg(5, 0)
            q_fade_y, bld_y, started = 0, 0, true
        end
        if bld_y <= 0xE then
            q_fade_y = (q_fade_y + 0x30) & 0xFFFF
            bld_y = q_fade_y >> 8
            cs:set_blend(nil, nil, bld_y)
            cs:wait(1)
        else
            return
        end
    end
end

-- OpeningFadeState(1): Whiteout curtain
local function run_whiteout_curtain(cs)
    local q_window_top, q_window_height = 0x3000, 0x4000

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
    cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
    cs:wait(1)

    local q_fade_y, bld_y = 0, 0
    while true do
        cs:set_win_reg(2, win0v_range(q_window_top, q_window_height))
        if bld_y <= 0xE then
            q_fade_y = (q_fade_y + 0x30) & 0xFFFF
            bld_y = q_fade_y >> 8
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

        -- 1. Four story narration cards (NewGameOpening_Create / NewGameOpening_TaskShowLine)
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

        -- 2. Opening visual sequence (NewGameOpening_TaskStartIntro -> OpeningRun_Create(0) -> ... -> state 5)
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
