-- Vanilla Knuckles Rescue cutscene (cutscenes/unlock_knuckles.lua, id "unlock_knuckles").
-- 1:1 Lua port of Knuckles in-stage rescue sequence (NewGameOpeningArrivalA_Create -> NewGameOpeningDialog_Create(0) -> NewGameOpeningResult_Create(0))
-- from new_game_opening.c, plus standalone fullscreen fallback when played directly.

local BGM_DEMO       = 0x3B
local BGM_VS_SUCCESS = 0x63

local TEXT_TOP    = { 18, 0, 0, 21, 254, 254, 254, 254, 255 }
local EXPR_TOP    = {  0, 0, 0,  0,   0,  -1,  -1,  -1,  -1 }
local TEXT_BOT    = {  0, 19, 20, 0, 0, 0, 22, 23, 255 }
local EXPR_BOT    = {  0,  0,  0, 1, 1, 1,  1,  2,   0 }

local SONIC_FACES = {
    [0] = { { 1494, 0 }, { 1494, 1 }, { 1494, 2 } },
    [1] = { { 1495, 0 }, { 1495, 1 }, { 1495, 2 }, { 1495, 3 } },
    [2] = { { 1496, 0 }, { 1496, 1 } },
    [3] = { { 1497, 0 } },
}
local KNUX_FACES = {
    [0] = { { 1502, 0 }, { 1502, 1 } },
    [1] = { { 1503, 0 }, { 1503, 1 } },
    [2] = { { 1503, 0 }, { 1503, 1 } },
}
local UNLOCK_TEXT_TM = { [0] = 403, [1] = 404, [2] = 406, [3] = 408, [4] = 405, [5] = 407 }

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
    cs:unlock_character("knuckles")

    -- Stage entrance: Knuckles drops from above (NewGameOpeningArrivalA_TaskInit..NewGameOpeningArrivalA_TaskWaitThenTalk)
    local target_wx, target_wy = get_rescue_anchor(0, 190, 122)
    local cam_y0 = (sa3 and sa3.camera and sa3.camera.y) or 0
    local qwx, qwy = target_wx * 256, (cam_y0 - 40) * 256
    local stage_state = 0
    local hold_timer = 0
    local spr_drop = cs:gba_sprite(570, 1, {
        x = 190, y = -40, oam_flags = 0x480,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })
    local spr_idle = cs:gba_sprite(489, 0, {
        x = 190, y = -40, oam_flags = 0x480,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })

    local function draw_stage_actor()
        local anchor_wx, anchor_wy = get_rescue_anchor(0, 190, 122)
        qwx = anchor_wx * 256
        if stage_state >= 1 then
            qwy = anchor_wy * 256
        end
        local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
        local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
        local s = (stage_state < 3) and spr_drop or spr_idle
        s:set_pos((qwx // 256) - cam_x, (qwy // 256) - cam_y)
        local res = s:update()
        s:display()
        return res
    end

    cs:wait(1)
    while stage_state < 3 do
        if stage_state == 0 then
            draw_stage_actor()
            local _, land_wy = get_rescue_anchor(0, 190, 122)
            local land_qwy = land_wy * 256
            qwy = qwy + 0x300
            if qwy > land_qwy then
                qwy = land_qwy
                stage_state = 1
            end
        elseif draw_stage_actor() == 0 then
            stage_state = stage_state + 1
        end
        if stage_state == 1 then
            spr_drop:set_anim(570, 2, true)
            stage_state = 2
        end
        cs:wait(1)
    end

    while hold_timer < 0xD2 do
        draw_stage_actor()
        hold_timer = hold_timer + 1
        cs:wait(1)
    end

    -- Dialogue sequence (NewGameOpeningDialog_Create(0))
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
    local sonic_sprs = {}
    for i = 1, 4 do
        sonic_sprs[i] = cs:gba_sprite(1495, i - 1, { oam_flags = 0, frame_flags = 0x400, colors_group = "new_game_opening", colors_row = 0, update = true })
    end
    local knux_sprs = {}
    for i = 1, 2 do
        knux_sprs[i] = cs:gba_sprite(1502, i - 1, { oam_flags = 0x40, colors_group = "new_game_opening", colors_row = 0, update = true })
    end
    local spr_sweat = cs:gba_sprite(1503, 2, { oam_flags = 0, colors_group = "new_game_opening", colors_row = 0, update = true })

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
    local top_off_x = 0
    local bot_qx, bot_qy = (dw + 0xD2) * 256, bot_banner_y * 256
    local bot_px, bot_py = (dw + 0xD2) * 256, (bot_banner_y + 48) * 256

    local top_idx, bot_idx = 1, 1
    local top_expr, bot_expr = 0, 0
    local turn = 0 -- 0 = top active, 1 = bottom active
    local top_state = "active" -- "active", "wait", "fade"
    local bot_state = "active" -- "active", "wait", "done"
    local top_ready, bot_ready = true, true
    local bot_delay = 0
    local sweat_qy = -0x2800
    local sweat_timer = 0
    local fade_acc = 0
    local fade_started = false

    while true do
        local cur_world = cs:get_stage_info()
        if cur_world then
            world_dw = cur_world.display_width or world_dw
            world_dh = cur_world.display_height or world_dh
        end
        draw_stage_actor()
        if hud_pass then sa3.ui.begin_hud_pass() end

        -- Top banner & Sonic portrait
        draw_banner(spr_body, spr_edge, top_qx, top_qy, false)
        local s_expr = (top_expr >= 0) and top_expr or 0
        draw_face_group(sonic_sprs, SONIC_FACES[s_expr], (top_px // 256) + (top_off_x // 256), top_py // 256, 0, 0x400)
        if top_expr < 0 and top_off_x > -70 * 256 then
            top_off_x = top_off_x - 256
        end

        -- Bottom banner & Knuckles portrait
        draw_banner(spr_body, spr_edge, bot_qx, bot_qy, true)
        draw_face_group(knux_sprs, KNUX_FACES[bot_expr], bot_px // 256, bot_py // 256, 0x40, 0)
        if bot_expr == 2 then
            if sweat_qy < -24 * 256 then
                sweat_qy = sweat_qy + 64
                if sweat_qy > -24 * 256 then sweat_qy = -24 * 256 end
                spr_sweat:set_pos((bot_px // 256) + 20, (bot_py // 256) + (sweat_qy // 256))
                spr_sweat:display()
            elseif sweat_timer < 60 then
                sweat_timer = sweat_timer + 1
                spr_sweat:set_pos((bot_px // 256) + 20, (bot_py // 256) + (sweat_qy // 256))
                spr_sweat:display()
            end
        end

        -- Slide banners in
        local top_in = false
        if top_qx >= 0 then
            top_qx = 0
            top_in = true
        else
            top_qx = top_qx + 0x500
            if top_qx > 0 then top_qx = 0; top_in = true end
        end
        if not top_in then
            top_px = top_qx + 0x2000
            top_py = top_qy + 0x2C00
        end

        local bot_in = false
        if bot_qx <= bot_target_qx then
            bot_qx = bot_target_qx
            bot_in = true
        else
            bot_qx = bot_qx - 0x500
            if bot_qx <= bot_target_qx then bot_qx = bot_target_qx; bot_in = true end
        end
        if not bot_in then
            bot_px = bot_qx - 32 * 256
            bot_py = bot_qy + 44 * 256
        end

        -- Top text task logic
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
                if next_tid ~= 254 then
                    cs:notif_draw(0)
                else
                    cs:notif_clear(0)
                end
                if turn == 0 then
                    top_ready = true
                    if next_tid == 255 then
                        turn = 1
                        top_state = "fade"
                    else
                        top_state = "active"
                    end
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

        -- Bottom text task logic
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
                if not bot_ready then
                    cs:notif_draw(1)
                end
                if bot_delay > 0 then
                    bot_delay = bot_delay - 1
                elseif turn == 1 then
                    if (TEXT_BOT[bot_idx] or 255) == 255 then
                        bot_state = "done"
                    else
                        bot_ready = true
                        bot_state = "active"
                    end
                end
            elseif bot_state == "done" then
                cs:notif_draw(1)
            end
        end
        if hud_pass then sa3.ui.end_hud_pass() end

        cs:wait(1)
    end

    -- Unlock celebration screen (NewGameOpeningResult_Create(0))
    local info = cs:get_stage_info()
    local lang = info.language
    if lang < 0 or lang > 5 then lang = 1 end

    cs:set_dispcnt(0x1041) -- MODE_1 | OBJ_1D | OBJ_ON
    cs:zero_bg_char_tile0(2)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(0, 0, 0, 0, 0xFF, 0x40)
    cs:wait(1)

    cs:set_dispcnt(cs:get_dispcnt() | 0x0300) -- BG0_ON | BG1_ON
    cs:set_bgcnt(0, 0x0600)
    cs:bg_scroll(0, -4, -12)
    cs:bg_load_tilemap(0, UNLOCK_TEXT_TM[lang] or 404, 0x0000, 6 * 0x800, 0)

    cs:set_bgcnt(1, 0x1608)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, 0x156, 0x8000, 22 * 0x800, 0)

    cs:apply_unlock_bg_palette(0)
    cs:portrait_spawn(2, 0x1B, 0x7800, 55 * 256)
    cs:wait(1)

    local scroll_x, scroll_y = 0, 0
    local function step_bg1()
        scroll_x = scroll_x + 192
        scroll_y = scroll_y - 192
        cs:bg_scroll(1, scroll_x // 256, scroll_y // 256)
    end

    -- Fade in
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

    -- Wait for A press
    while true do
        step_bg1()
        if cs:pressed_a() then
            break
        end
        cs:wait(1)
    end

    -- Fade out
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
        cs:unlock_character("knuckles")
        cs:fade_in(16, { 0, 0, 0 })

        local st_info = cs:get_stage_info()
        local fdw = (st_info and st_info.display_width) or 240
        local fdh = (st_info and st_info.display_height) or 160
        local actor = cs:spawn_actor("knuckles", fdw // 2, fdh - 56)
        if actor then
            actor:set_anim("stage_clear_neutral", "idle")
        end

        cs:say("KNUCKLES", nil, "Knuckles has joined the team!", {
            position = "bottom",
            auto_advance = 90,
        })

        cs:fade_out(16, { 0, 0, 0 })
    end,

    on_skip = function(cs, opts)
        cs:unlock_character("knuckles")
    end,
}
