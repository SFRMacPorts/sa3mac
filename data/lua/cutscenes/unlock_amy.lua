-- Vanilla Amy Rescue cutscene (cutscenes/unlock_amy.lua, id "unlock_amy").
-- 1:1 Lua port of Amy in-stage rescue sequence (NewGameOpeningArrivalC_Create -> NewGameOpeningDialog_Create(2) -> NewGameOpeningResult_Create(2))
-- from new_game_opening.c, plus standalone fullscreen fallback when played directly.

local BGM_DEMO       = 0x3B
local BGM_VS_SUCCESS = 0x63

local TEXT_TOP    = { 0, 25, 0, 27, 0, 29, 0, 31, 255 }
local EXPR_TOP    = { 2,  2, 2,  2, 2,  2, 2,  1,   1 }
local TEXT_BOT    = { 24, 0, 26, 0, 28, 0, 30, 0, 255 }
local EXPR_BOT    = {  0, 0,  0, 0,  0, 0,  1, 1,   0 }

local AMY_RUN_SPEEDS = { [0] = 4, [1] = 3, [2] = 2, [3] = 1, [4] = 1 }

local SONIC_FACES = {
    [0] = { { 1494, 0 }, { 1494, 1 }, { 1494, 2 } },
    [1] = { { 1495, 0 }, { 1495, 1 }, { 1495, 2 }, { 1495, 3 } },
    [2] = { { 1496, 0 }, { 1496, 1 } },
    [3] = { { 1497, 0 } },
}
local AMY_FACES = {
    [0] = { { 1504, 0 } },
    [1] = { { 1505, 0 }, { 1505, 1 }, { 1505, 2 }, { 1505, 3 } },
}
local UNLOCK_TEXT_TM = { [0] = 415, [1] = 416, [2] = 418, [3] = 420, [4] = 417, [5] = 419 }

local function draw_banner(spr_body, spr_edge, qx, qy, flip)
    local bx, by = qx // 256, qy // 256
    local step = flip and -0x40 or 0x40
    local off = 0
    for _ = 1, 3 do
        spr_body:set_pos(bx + off, by)
        if flip then
            spr_body:or_frame_flags(0x400)
            spr_body:update()
        else
            spr_body:clear_frame_flags(0x400)
            spr_body:set_colors_row("new_game_opening", 0)
        end
        spr_body:display()
        off = off + step
    end
    spr_edge:set_pos(bx + off, by)
    if flip then
        spr_edge:or_frame_flags(0x400)
        spr_edge:update()
    else
        spr_edge:clear_frame_flags(0x400)
        spr_edge:set_colors_row("new_game_opening", 0)
    end
    spr_edge:display()
end

local function draw_face_group(sprites, defs, x, y, oam_flags, frame_flags)
    for i = 1, #defs do
        local s = sprites[i]
        s:set_anim(defs[i][1], defs[i][2], true)
        s:set_pos(x, y)
        s:set_oam_flags(oam_flags)
        s:set_frame_flags(frame_flags)
        s:set_colors_row("new_game_opening", 0)
        s:update()
        s:display()
    end
end

local function get_rescue_anchor(y_adjust, fallback_wx, fallback_wy)
    if sa3 and sa3.player then
        local ok, p = pcall(sa3.player, 0)
        if ok and p and p.x and p.y then
            local col = p.collision
            local half_h = (col and col.height) and (col.height // 2) or 14
            local floor_wy = math.floor(p.y) + half_h
            return math.floor(p.x) + 78, (floor_wy - 14) + y_adjust
        end
    end
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    return cam_x + fallback_wx, cam_y + fallback_wy
end

local function run_in_stage_rescue(cs)
    cs:skip_allowed(false)
    cs:unlock_character("amy")

    -- Stage entrance: Amy runs in from left & brakes (NewGameOpeningArrivalC_TaskInit..NewGameOpeningArrivalC_TaskWaitThenTalk)
    local target_wx, floor_wy = get_rescue_anchor(-1, 190, 121)
    local cam_x0 = (sa3 and sa3.camera and sa3.camera.x) or (target_wx - 190)
    -- Start off-screen left at any aspect ratio (and exactly cam.x - 40 = target_wx - 230 on 3:2 GBA).
    local start_wx = math.min(cam_x0 - 40, target_wx - 230)
    local qwx, qwy = start_wx * 256, floor_wy * 256
    local stage_state = 0
    local timer = 0
    local spr_run = cs:gba_sprite(660, 4, {
        x = -40, y = 121, oam_flags = 0x480, frame_flags = 0x400,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })
    local spr_dust = cs:gba_sprite(1328, 0, {
        x = -40, y = 121, oam_flags = 0x440, frame_flags = 0x400,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local spr_idle = cs:gba_sprite(700, 0, {
        x = -40, y = 121, oam_flags = 0x480, frame_flags = 0,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })

    local function draw_stage_actor()
        local anchor_wx, anchor_wy = get_rescue_anchor(-1, 190, 121)
        if stage_state >= 5 then
            qwx = anchor_wx * 256
        end
        qwy = anchor_wy * 256
        local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
        local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
        local sx = (qwx // 256) - cam_x
        local sy = (qwy // 256) - cam_y
        local main_spr = (stage_state <= 4) and spr_run or spr_idle
        main_spr:set_pos(sx, sy)
        main_spr:update()
        main_spr:display()

        if stage_state >= 1 and stage_state <= 4 then
            spr_dust:set_pos(sx, sy + 0x10)
            if spr_dust:update() == 0 then
                spr_dust:reset_anim()
            end
            spr_dust:display()
        end
    end

    cs:wait(1)
    while stage_state <= 4 do
        if stage_state == 1 then
            spr_run:set_anim(669, 0, true)
            stage_state = 2
        end
        local stop_wx = get_rescue_anchor(-1, 190, 121)
        local stop_qwx = stop_wx * 256
        local arrived = false
        if qwx <= stop_qwx - 1 then
            qwx = qwx + ((AMY_RUN_SPEEDS[stage_state] or 0) << 8)
            -- GBA brake thresholds relative to stop_x=190 (0xBE00): 100 (-90), 130 (-60), 160 (-30).
            if qwx >= stop_qwx - (90 * 256) and stage_state == 0 then
                stage_state = 1
            elseif qwx >= stop_qwx - (60 * 256) and stage_state == 2 then
                stage_state = 3
            elseif qwx >= stop_qwx - (30 * 256) and stage_state == 3 then
                stage_state = 4
            end
            if qwx > stop_qwx - 1 then
                qwx = stop_qwx
                arrived = true
            end
        else
            qwx = stop_qwx
            arrived = true
        end
        if arrived then
            stage_state = 5
            cs:wait(1)
            break
        end
        draw_stage_actor()
        cs:wait(1)
    end

    while timer < 120 do
        draw_stage_actor()
        timer = timer + 1
        cs:wait(1)
    end

    -- Dialogue sequence (NewGameOpeningDialog_Create(2))
    cs:stop_all_audio()
    cs:play_m4a(BGM_DEMO)

    local spr_edge = cs:gba_sprite(1506, 1, {
        x = -0xD2, y = 0x1C, oam_flags = 0x140,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local spr_body = cs:gba_sprite(1506, 0, {
        x = -0xD2, y = 0x1C, oam_flags = 0x140,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local sonic_sprs, amy_sprs = {}, {}
    for i = 1, 4 do
        sonic_sprs[i] = cs:gba_sprite(1495, i - 1, { oam_flags = 0, frame_flags = 0x400, colors_group = "new_game_opening", colors_row = 0, update = true })
        amy_sprs[i] = cs:gba_sprite(1505, i - 1, { oam_flags = 0x40, colors_group = "new_game_opening", colors_row = 0, update = true })
    end

    local world_info = cs:get_stage_info()
    local hud_pass = (sa3 and sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
    if hud_pass then sa3.ui.begin_hud_pass() end
    local stage_info = cs:get_stage_info()
    if hud_pass then sa3.ui.end_hud_pass() end
    local world_dw = (world_info and world_info.display_width) or 240
    local world_dh = (world_info and world_info.display_height) or 160
    local dw = (stage_info and stage_info.display_width) or 240
    local dh = (stage_info and stage_info.display_height) or 160
    local bot_target_qx = dw * 256
    local bot_text_x = math.max(8, dw - 192)
    local bot_banner_y = math.max(56, dh - 62)
    local bot_text_y = bot_banner_y + 12

    local top_qx, top_qy = -0xD200, 0x1C00
    local top_px, top_py = -0xD200, 0x4C00
    local bot_qx, bot_qy = (dw + 0xD2) * 256, bot_banner_y * 256
    local bot_px, bot_py = (dw + 0xD2) * 256, (bot_banner_y + 48) * 256

    local top_idx, bot_idx = 1, 1
    local top_expr, bot_expr = 0, 0
    local turn = 0
    local top_state, bot_state = "active", "active"
    local top_ready, bot_ready = true, true
    local bot_delay = 0
    local fade_acc, fade_started = 0, false

    while true do
        local cur_world = cs:get_stage_info()
        if cur_world then
            world_dw = cur_world.display_width or world_dw
            world_dh = cur_world.display_height or world_dh
        end
        draw_stage_actor()
        if hud_pass then sa3.ui.begin_hud_pass() end
        draw_banner(spr_body, spr_edge, top_qx, top_qy, false)
        draw_face_group(sonic_sprs, SONIC_FACES[top_expr] or SONIC_FACES[0], top_px // 256, top_py // 256, 0, 0x400)

        draw_banner(spr_body, spr_edge, bot_qx, bot_qy, true)
        draw_face_group(amy_sprs, AMY_FACES[bot_expr] or AMY_FACES[0], bot_px // 256, bot_py // 256, 0x40, 0)

        local top_in = false
        if top_qx >= 0 then top_qx = 0; top_in = true
        else top_qx = top_qx + 0x500; if top_qx > 0 then top_qx = 0; top_in = true end end
        if not top_in then top_px = top_qx + 0x2000; top_py = top_qy + 0x2C00 end

        local bot_in = false
        if bot_qx <= bot_target_qx then bot_qx = bot_target_qx; bot_in = true
        else bot_qx = bot_qx - 0x500; if bot_qx <= bot_target_qx then bot_qx = bot_target_qx; bot_in = true end end
        if not bot_in then bot_px = bot_qx - 32 * 256; bot_py = bot_qy + 44 * 256 end

        if top_in then
            if top_state == "active" then
                top_expr = EXPR_TOP[top_idx] or 0
                if turn == 0 and top_ready then
                    local tid = TEXT_TOP[top_idx] or 255
                    if tid ~= 0 then
                        if tid ~= 254 then
                            cs:notif_begin(0, tid, 0x48, 0x28, true)
                            top_ready = false
                        end
                    else
                        turn = 1
                    end
                    top_idx = top_idx + 1
                end
                if not top_ready then
                    top_ready = cs:notif_step(0)
                    cs:notif_draw(0)
                end
                if top_ready then
                    if cs:notif_has_chars(0) then cs:notif_draw(0) end
                    turn = 1
                    top_state = "wait"
                end
            elseif top_state == "wait" then
                local next_tid = TEXT_TOP[top_idx] or 255
                if next_tid ~= 254 then cs:notif_draw(0) else cs:notif_clear(0) end
                if turn == 0 then
                    top_ready = true
                    if next_tid == 255 then turn = 1; top_state = "fade" else top_state = "active" end
                end
            elseif top_state == "fade" then
                turn = 1
                cs:notif_draw(0)
                if not fade_started then
                    cs:set_dispcnt(cs:get_dispcnt() | 0x2000)
                    cs:set_win_reg(0, world_dw)
                    cs:set_win_reg(2, world_dh)
                    cs:or_win_reg(4, 0x3F)
                    cs:or_win_reg(5, 0x1F)
                    cs:set_blend(0x3FFF, nil, nil)
                    fade_acc = 0
                    fade_started = true
                end
                if cs:get_bld_y() < 0x10 then
                    cs:set_blend(nil, nil, fade_acc >> 8)
                    fade_acc = fade_acc + 0x100
                else
                    cs:set_blend(nil, nil, 0x10)
                    if hud_pass then sa3.ui.end_hud_pass() end
                    cs:teardown_stage_keep_cutscene()
                    break
                end
            end
        end

        if bot_in then
            if bot_state == "active" then
                bot_expr = EXPR_BOT[bot_idx] or 0
                if turn == 1 then
                    if bot_ready then
                        local tid = TEXT_BOT[bot_idx] or 255
                        if tid ~= 0 then
                            cs:notif_begin(1, tid, bot_text_x, bot_text_y, true)
                            bot_ready = false
                        else
                            turn = 0
                        end
                        bot_idx = bot_idx + 1
                    end
                    if not bot_ready then
                        bot_ready = cs:notif_step(1)
                        cs:notif_draw(1)
                    end
                    if bot_ready then
                        if cs:notif_has_chars(1) then cs:notif_draw(1) end
                        bot_delay = (bot_idx == 6) and 0x78 or 0
                        turn = 0
                        bot_ready = false
                        bot_state = "wait"
                    end
                end
            elseif bot_state == "wait" then
                if not bot_ready then cs:notif_draw(1) end
                if bot_delay > 0 then
                    bot_delay = bot_delay - 1
                elseif turn == 1 then
                    if (TEXT_BOT[bot_idx] or 255) == 255 then bot_state = "done"
                    else bot_ready = true; bot_state = "active" end
                end
            elseif bot_state == "done" then
                cs:notif_draw(1)
            end
        end
        if hud_pass then sa3.ui.end_hud_pass() end

        cs:wait(1)
    end

    -- Unlock celebration screen (NewGameOpeningResult_Create(2))
    local info = cs:get_stage_info()
    local lang = info.language
    if lang < 0 or lang > 5 then lang = 1 end

    cs:set_dispcnt(0x1041)
    cs:zero_bg_char_tile0(2)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(0, 0, 0, 0, 0xFF, 0x40)
    cs:wait(1)

    cs:set_dispcnt(cs:get_dispcnt() | 0x0300)
    cs:set_bgcnt(0, 0x0600)
    cs:bg_scroll(0, -4, -12)
    cs:bg_load_tilemap(0, UNLOCK_TEXT_TM[lang] or 416, 0x0000, 6 * 0x800, 0)

    cs:set_bgcnt(1, 0x1608)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, 0x156, 0x8000, 22 * 0x800, 0)

    cs:apply_unlock_bg_palette(2)
    cs:portrait_spawn(4, 0x1B, 0x7800, 55 * 256)
    cs:wait(1)

    local scroll_x, scroll_y = 0, 0
    local function step_bg1()
        scroll_x = scroll_x + 192
        scroll_y = scroll_y - 192
        cs:bg_scroll(1, scroll_x // 256, scroll_y // 256)
    end

    local bld_acc = 0x1000
    cs:set_blend(0x3FFF, nil, 0x10)
    while cs:get_bld_y() ~= 0 do
        step_bg1()
        cs:set_blend(nil, nil, bld_acc >> 8)
        bld_acc = bld_acc - 0x100
        cs:wait(1)
    end

    cs:stop_all_audio()
    cs:play_m4a(BGM_VS_SUCCESS)

    while true do
        step_bg1()
        if cs:pressed_a() then break end
        cs:wait(1)
    end

    bld_acc = 0
    while cs:get_bld_y() <= 0xF do
        step_bg1()
        cs:set_blend(nil, nil, bld_acc >> 8)
        bld_acc = bld_acc + 0x100
        cs:wait(1)
    end
    cs:portrait_close()
    cs:set_blend(nil, nil, 0x10)
end

return {
    skippable = true,

    run = function(cs, opts)
        if type(opts) == "table" and opts.in_stage_rescue then
            run_in_stage_rescue(cs)
            return
        end

        cs:skip_allowed(true)
        cs:unlock_character("amy")
        cs:fade_in(16, { 0, 0, 0 })

        local st_info = cs:get_stage_info()
        local fdw = (st_info and st_info.display_width) or 240
        local fdh = (st_info and st_info.display_height) or 160
        local actor = cs:spawn_actor("amy", fdw // 2, fdh - 56)
        if actor then
            actor:set_anim("stage_clear_neutral", "idle")
        end

        cs:say("AMY", nil, "Amy has joined the team!", {
            position = "bottom",
            auto_advance = 90,
        })

        cs:fade_out(16, { 0, 0, 0 })
    end,

    on_skip = function(cs, opts)
        cs:unlock_character("amy")
    end,
}
