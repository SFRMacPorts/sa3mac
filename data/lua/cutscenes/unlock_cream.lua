-- Vanilla Cream Rescue cutscene (cutscenes/unlock_cream.lua, id "unlock_cream").
-- 1:1 Lua port of Cream in-stage rescue sequence (CreateUnkTask9C -> sub_80ACC40(1) -> sub_80AE95C(1))
-- from new_game_opening.c, plus standalone fullscreen fallback when played directly.

local MUS_DEMO       = 0x3B
local MUS_VS_SUCCESS = 0x63

local TEXT_TOP    = { 32, 0, 34, 0, 254, 37, 0, 255, 0 }
local EXPR_TOP    = {  0, 0,  0, 0,   3,  0, 0,   0, 0 }
local TEXT_BOT    = {  0, 33, 0, 35, 36, 0, 38, 255, 0 }
local EXPR_BOT    = {  0,  0, 0,  0,  0, 0,  1,   1, 0 }

local SONIC_FACES = {
    [0] = { { 1494, 0 }, { 1494, 1 }, { 1494, 2 } },
    [1] = { { 1495, 0 }, { 1495, 1 }, { 1495, 2 }, { 1495, 3 } },
    [2] = { { 1496, 0 }, { 1496, 1 } },
    [3] = { { 1497, 0 } },
}
local CREAM_FACES = {
    [0] = { { 1498, 0 }, { 1498, 1 }, { 1498, 2 } },
    [1] = { { 1499, 0 }, { 1499, 1 }, { 1499, 2 }, { 1499, 3 } },
}
local CHEESE_FACES = {
    [0] = { { 1500, 0 }, { 1500, 1 } },
    [1] = { { 1501, 0 }, { 1501, 1 } },
}
local UNLOCK_TEXT_TM = { [0] = 409, [1] = 410, [2] = 412, [3] = 414, [4] = 411, [5] = 413 }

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

local function run_in_stage_rescue(cs)
    cs:skip_allowed(false)
    cs:unlock_character("cream")

    -- Stage entrance: Cream & Cheese descend (Task_9C_80ADCF8..Task_9C_80AE884)
    local qx, qy = 190 * 256, -40 * 256
    local stage_state = 0
    local timer = 0
    local spr_desc = cs:gba_sprite(192, 1, {
        x = qx // 256, y = qy // 256, oam_flags = 0x480,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })
    local spr_cheese = cs:gba_sprite(815, 0, {
        x = qx // 256, y = qy // 256, oam_flags = 0x440, frame_flags = 0x400,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local spr_idle = cs:gba_sprite(163, 0, {
        x = qx // 256, y = qy // 256, oam_flags = 0x480,
        colors_group = "new_game_opening", colors_row = 2, update = true,
    })

    local function draw_stage_actor()
        local main_spr = (stage_state <= 1) and spr_desc or spr_idle
        main_spr:set_pos(qx // 256, qy // 256)
        main_spr:update()
        main_spr:display()

        spr_cheese:set_pos((qx // 256) - 0x12, (qy // 256) - 5)
        if stage_state <= 1 then
            spr_cheese:or_frame_flags(0x400)
        else
            spr_cheese:clear_frame_flags(0x400)
        end
        spr_cheese:update()
        spr_cheese:display()
    end

    cs:wait(1)
    while stage_state < 2 do
        if stage_state == 1 then
            timer = timer + 1
        end
        local landed = false
        if qy < 122 * 256 then
            qy = qy + 0x100
            if qy > 122 * 256 then qy = 122 * 256; landed = true end
        else
            qy = 122 * 256
            landed = true
        end
        if landed and stage_state == 0 then
            spr_desc:set_anim(192, 2, true)
            stage_state = 1
        elseif timer == 0xD then
            stage_state = 2
            timer = 0
            cs:wait(1)
            break
        end
        draw_stage_actor()
        cs:wait(1)
    end

    while timer < 0x78 do
        draw_stage_actor()
        timer = timer + 1
        cs:wait(1)
    end

    -- Dialogue sequence (sub_80ACC40(1))
    cs:stop_all_audio()
    cs:play_m4a(MUS_DEMO)

    local spr_edge = cs:gba_sprite(1506, 1, {
        x = -0xD2, y = 0x1C, oam_flags = 0x140,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local spr_body = cs:gba_sprite(1506, 0, {
        x = -0xD2, y = 0x1C, oam_flags = 0x140,
        colors_group = "new_game_opening", colors_row = 0, update = true,
    })
    local sonic_sprs, cream_sprs, cheese_sprs = {}, {}, {}
    for i = 1, 4 do
        sonic_sprs[i] = cs:gba_sprite(1495, i - 1, { oam_flags = 0, frame_flags = 0x400, colors_group = "new_game_opening", colors_row = 0, update = true })
        cream_sprs[i] = cs:gba_sprite(1499, i - 1, { oam_flags = 0x40, colors_group = "new_game_opening", colors_row = 0, update = true })
    end
    for i = 1, 2 do
        cheese_sprs[i] = cs:gba_sprite(1500, i - 1, { oam_flags = 0, colors_group = "new_game_opening", colors_row = 0, update = true })
    end

    local top_qx, top_qy = -0xD200, 0x1C00
    local top_px, top_py = -0xD200, 0x4C00
    local bot_qx, bot_qy = 0x1C200, 0x6200
    local bot_px, bot_py = 0x1C200, 0x9200

    local top_idx, bot_idx = 1, 1
    local top_expr, bot_expr = 0, 0
    local turn = 0
    local top_state, bot_state = "active", "active"
    local top_ready, bot_ready = true, true
    local bot_delay = 0
    local fade_acc, fade_started = 0, false

    while true do
        draw_stage_actor()
        draw_banner(spr_body, spr_edge, top_qx, top_qy, false)
        draw_face_group(sonic_sprs, SONIC_FACES[top_expr] or SONIC_FACES[0], top_px // 256, top_py // 256, 0, 0x400)

        draw_banner(spr_body, spr_edge, bot_qx, bot_qy, true)
        draw_face_group(cream_sprs, CREAM_FACES[bot_expr] or CREAM_FACES[0], bot_px // 256, bot_py // 256, 0x40, 0)
        draw_face_group(cheese_sprs, CHEESE_FACES[bot_expr] or CHEESE_FACES[0], bot_px // 256, bot_py // 256, 0, 0)

        local top_in = false
        if top_qx >= 0 then top_qx = 0; top_in = true
        else top_qx = top_qx + 0x500; if top_qx > 0 then top_qx = 0; top_in = true end end
        if not top_in then top_px = top_qx + 0x2000; top_py = top_qy + 0x2C00 end

        local bot_in = false
        if bot_qx <= 0xF000 then bot_qx = 0xF000; bot_in = true
        else bot_qx = bot_qx - 0x500; if bot_qx <= 0xEFFF then bot_qx = 0xF000; bot_in = true end end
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
                local info = cs:get_stage_info()
                if not fade_started then
                    cs:set_dispcnt(cs:get_dispcnt() | 0x2000)
                    cs:set_win_reg(0, info.display_width)
                    cs:set_win_reg(2, info.display_height)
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
                            cs:notif_begin(1, tid, 0x30, 0x6E, true)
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

        cs:wait(1)
    end

    -- Unlock celebration screen (sub_80AE95C(1))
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
    cs:bg_load_tilemap(0, UNLOCK_TEXT_TM[lang] or 410, 0x0000, 6 * 0x800, 0)

    cs:set_bgcnt(1, 0x1608)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, 0x156, 0x8000, 22 * 0x800, 0)

    cs:apply_unlock_bg_palette(1)
    cs:portrait_spawn(3, 0x1B, 0x7800, 51 * 256)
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
    cs:play_m4a(MUS_VS_SUCCESS)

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
        cs:unlock_character("cream")
        cs:fade_in(16, { 0, 0, 0 })

        local actor = cs:spawn_actor("cream", 120, 104)
        if actor then
            actor:set_anim("stage_clear_neutral", "idle")
        end

        cs:say("CREAM", nil, "Cream and Cheese have joined the team!", {
            position = "bottom",
            auto_advance = 90,
        })

        cs:fade_out(16, { 0, 0, 0 })
    end,

    on_skip = function(cs, opts)
        cs:unlock_character("cream")
    end,
}
