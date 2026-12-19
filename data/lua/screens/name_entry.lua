-- Name Entry Screen (`name_entry`).
-- 1:1 GBA parity port of src/game/sa3/options/name_entry_screen.c.
-- Modes (mode_id):
--   0 = Boot first-time setup -> Game_StartOpening
--   1 = Options -> Player Data -> Name Entry -> Game_StartOptions(8)
--   2 = Multi-Pak -> LinkLobby_CreateConnectionCheck(0)
--   3 = Single-Pak -> Game_LaunchSinglePakTransfer(0)

local DISPCNT_NE      = 0x1340 -- MODE_0 | OBJ_1D_MAP | BG0_ON | BG1_ON | OBJ_ON
local DISPCNT_WIN_ALL = 0x6000 -- WIN0_ON | WIN1_ON
local BGCNT_BG0       = 0x0602 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(2) | 16COLOR | TXT256x256
local BGCNT_BG1       = 0x9007 -- SCREENBASE(16) | CHARBASE(1) | PRIORITY(3) | 16COLOR | TXT256x512

local TM_NE_BG0 = 351
local TM_NE_BG1 = 352

local WININ_NE = 0x3D32 -- (WIN1_ALL & ~WIN1_BG1) | WIN0_CLR | WIN0_OBJ | WIN0_BG1

-- Header banner by language and mode (kNameEntryHeadlineTiles)
local HDR_BY_LANG = {
    [0] = { [0] = { 1027, 2 }, [1] = { 1027, 1 } },
    [1] = { [0] = { 1080, 1 }, [1] = { 1080, 0 } },
    [2] = { [0] = { 1081, 1 }, [1] = { 1081, 0 } },
    [3] = { [0] = { 1082, 1 }, [1] = { 1082, 0 } },
    [4] = { [0] = { 1084, 1 }, [1] = { 1084, 0 } },
    [5] = { [0] = { 1083, 1 }, [1] = { 1083, 0 } },
}

local ANIMATION_UI         = 1027 -- 3=lr_btn, 4=name_box, 5=end_btn, 6=underline, 7=grid_cursor, 8=side_cursor
local ANIMATION_GLYPH_LO   = 1028 -- kNameEntryCharTile
local ANIMATION_GLYPH_HI   = 1029 -- kNameEntryAltCharTile (dakuten / handakuten)
local ANIMATION_SCROLL_ARR = 1040 -- kNameEntryScrollArrowTile

local HEADER_SPRING_VEL = { [0] = 0x0C00, [1] = -0x0400, [2] = 0x0400 }

-- Pulsing grid highlight alpha table (kNameEntryCursorBlendAlphas)
local PULSE_ALPHA = { 0x000F, 0x000F, 0x020D, 0x020D, 0x040B, 0x0807, 0x0A06, 0x0E02 }

-- Empty (skipped) character grid cells (kNameEntryBlockedCells: { col, row })
local SKIP_CELLS = {
    { 6, 1 }, { 8, 1 }, { 6, 3 }, { 8, 3 }, { 9, 6 }, { 10, 6 }, { 6, 5 },
    { 8, 5 }, { 10, 9 }, { 10, 12 }, { 9, 15 }, { 10, 15 }, { 10, 18 }, { 10, 21 },
}

-- Rounded window horizontal edges (kNameEntryWindowEdges: 24 rows, 12 top + 12 bottom)
local WIN_ROUND = {
    { 38, 203 }, { 35, 206 }, { 34, 207 }, { 33, 208 }, { 32, 209 }, { 31, 210 },
    { 31, 210 }, { 31, 210 }, { 30, 211 }, { 30, 211 }, { 30, 211 }, { 30, 211 },
    { 30, 211 }, { 30, 211 }, { 30, 211 }, { 30, 211 }, { 31, 210 }, { 31, 210 },
    { 31, 210 }, { 32, 209 }, { 33, 208 }, { 34, 207 }, { 35, 206 }, { 38, 203 },
}

local function q(v) return v << 8 end
local function qi(v) return v >> 8 end

local function play_sfx(id)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local function is_skip_cell(col, row)
    for i = 1, #SKIP_CELLS do
        if SKIP_CELLS[i][1] == col and SKIP_CELLS[i][2] == row then
            return true
        end
    end
    return false
end

local function cur_grid_col_row(st)
    local col = (st.grid_x - 0x1A) >> 4
    local row = ((st.grid_y - 0x34) >> 4) + (st.grid_scroll >> 4)
    return col, row
end

local function move_vertical(st, dir_down)
    while true do
        if not dir_down then
            if st.grid_y == 0x34 then
                if st.grid_scroll == 0 then
                    st.grid_y = 0x84
                    st.grid_scroll = 0x100
                else
                    st.grid_scroll = st.grid_scroll - 0x10
                end
            else
                st.grid_y = st.grid_y - 0x10
            end
        else
            if st.grid_y == 0x84 then
                if st.grid_scroll == 0x100 then
                    st.grid_y = 0x34
                    st.grid_scroll = 0
                else
                    st.grid_scroll = st.grid_scroll + 0x10
                end
            else
                st.grid_y = st.grid_y + 0x10
            end
        end
        local col, row = cur_grid_col_row(st)
        if not is_skip_cell(col, row) then
            return
        end
    end
end

local function update_hblank_win0h(ctx, st)
    local hb = st.hblank_buf
    local top = qi(st.win_y)
    local h = st.win_h >> 8
    local bot = top + h
    local x_off = qi(st.win_x) -- -14
    for line = 0, 159 do
        local l, r
        if line >= top and line < top + 12 then
            local pair = WIN_ROUND[(line - top) + 1]
            l = (x_off + pair[1]) & 0xFF
            r = (x_off + pair[2]) & 0xFF
        elseif line >= bot - 12 and line < bot then
            local idx = (line - (bot - 24)) + 1
            local pair = WIN_ROUND[idx] or WIN_ROUND[24]
            l = (x_off + pair[1]) & 0xFF
            r = (x_off + pair[2]) & 0xFF
        else
            l = (x_off + 30) & 0xFF
            r = (x_off + 0xD3) & 0xFF
        end
        hb[line + 1] = (l << 8) | r
    end
    ctx:set_hblank_copy("win0h", hb)
end

local function update_bg_scrolls(ctx, st)
    st.bg0_x = st.bg0_x - q(1)
    st.bg0_y = st.bg0_y + q(1)
    ctx:bg_scroll(0, -qi(st.bg0_x), -qi(st.bg0_y))
    ctx:bg_scroll(1, 0x16, st.grid_scroll + 0x24)
end

local function step_header_spring(st)
    local stage = st.hdr_stage
    st.hdr_x = st.hdr_x + (HEADER_SPRING_VEL[stage] or 0)
    if stage == 0 and st.hdr_x >= q(10) then
        st.hdr_stage = 1
    elseif stage == 1 and st.hdr_x <= -q(10) then
        st.hdr_stage = 2
    elseif stage == 2 and st.hdr_x > 0 then
        st.hdr_x = 0
        return true
    end
    return false
end

local function step_window_anim(st, closing)
    local done = 0
    if not closing then
        if st.win_h < 0x6C00 then
            st.win_h = math.min(0x6C00, st.win_h + q(16))
        else
            done = done + 1
        end
        if st.win_y > 0x2A00 then
            st.win_y = math.max(0x2A00, st.win_y - 0x800)
        else
            done = done + 1
        end
    else
        if st.win_h > 0 then
            st.win_h = math.max(0, st.win_h - q(16))
        else
            done = done + 1
        end
        if st.win_y < 0x6000 then
            st.win_y = math.min(0x6000, st.win_y + 0x800)
        else
            done = done + 1
        end
    end
    return done == 2
end

local function draw_common_sprites(ctx, st, show_underlines)
    local hdr = (HDR_BY_LANG[st.lang] or HDR_BY_LANG[1])[(st.entry_mode == 1) and 1 or 0]
    ctx:draw_gba_sprite(hdr[1], hdr[2], qi(st.hdr_x), 16, {
        oam_flags = 0xC0, key = "ne_hdr",
    })
    ctx:draw_gba_sprite(ANIMATION_UI, 4, 150, 24, {
        oam_flags = 0xC0, key = "ne_namebox",
    })
    ctx:draw_gba_sprite(ANIMATION_UI, 5, 217, 140, {
        oam_flags = 0xC0, key = "ne_endbtn",
    })
    ctx:draw_gba_sprite(ANIMATION_UI, 3, 217, 125, {
        oam_flags = 0xC0, flip_h = true, key = "ne_lr_l",
    })
    ctx:draw_gba_sprite(ANIMATION_UI, 3, 217, 110, {
        oam_flags = 0xC0, flip_h = false, key = "ne_lr_r",
    })

    if show_underlines then
        for i = 0, 5 do
            if (i == st.cursor_pos and st.blink < 40) or i > st.cursor_pos then
                ctx:draw_gba_sprite(ANIMATION_UI, 6, 160 + i * 12, 25, {
                    oam_flags = 0x80, key = "ne_ul_" .. i,
                })
            end
        end
        st.blink = (st.blink + 1) % 60
    end

    for i = 1, st.name_len do
        local ch = st.name_chars[i]
        ctx:draw_gba_sprite(ch.anim, ch.var, 160 + (i - 1) * 12, 24, {
            oam_flags = 0x40, static_frame = true, key = "ne_ch_" .. i,
        })
    end
end

local function draw_scroll_arrows(ctx, st)
    if st.grid_scroll <= 0xF0 then
        ctx:draw_gba_sprite(ANIMATION_SCROLL_ARR, 0, 5, 150, {
            oam_flags = 0x40, flip_v = true, key = "ne_arr_dn",
        })
    end
    if st.grid_scroll > 0 then
        ctx:draw_gba_sprite(ANIMATION_SCROLL_ARR, 0, 5, 42, {
            oam_flags = 0x40, flip_v = false, key = "ne_arr_up",
        })
    end
end

local function draw_side_cursor(ctx, st)
    ctx:draw_gba_sprite(ANIMATION_UI, 8, 216, 140 - st.side_visual * 15, {
        oam_flags = 0x80, key = "ne_side_cur",
    })
end

local function do_backspace(st)
    st.blink = 0
    if st.cursor_pos ~= st.name_len then
        for i = st.cursor_pos + 1, st.name_len - 1 do
            st.name_chars[i] = st.name_chars[i + 1]
        end
        st.name_chars[st.name_len] = nil
    else
        if st.cursor_pos > 0 then
            st.cursor_pos = st.cursor_pos - 1
        end
        st.name_chars[st.name_len] = nil
    end
    if st.name_len > 0 then
        st.name_len = st.name_len - 1
    end
end

local function apply_dakuten(st)
    if st.cursor_pos == 0 then return end
    local ch = st.name_chars[st.cursor_pos]
    if ch == nil then return end
    local v = ch.var
    if ch.anim == ANIMATION_GLYPH_LO and v >= 0x0A and v <= 0x0F then
        ch.var = (v - 0x19) & 0xFF
    elseif v >= 0x16 and v <= 0x1A then
        ch.var = (v - 0x1F) & 0xFF
    elseif v >= 0x21 and v <= 0x24 then
        ch.var = (v - 0x25) & 0xFF
    elseif v == 0x25 then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = 0
    elseif v >= 0x37 and v <= 0x3B then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = v - 0x36
    elseif ch.anim == ANIMATION_GLYPH_HI and v >= 6 and v <= 10 then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = v - 5
    elseif v == 2 then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = 0x0B
    end
end

local function apply_handakuten(st)
    if st.cursor_pos == 0 then return end
    local ch = st.name_chars[st.cursor_pos]
    if ch == nil then return end
    local v = ch.var
    if v >= 0x37 and v <= 0x3B then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = v - 0x31
    elseif ch.anim == ANIMATION_GLYPH_HI and v >= 1 and v <= 5 then
        ch.anim = ANIMATION_GLYPH_HI
        ch.var = v + 5
    end
end

local function commit_char(st)
    if st.cursor_pos >= 6 then return end
    local slot = st.cursor_pos + 1
    st.cursor_pos = math.min(6, st.cursor_pos + 1)
    if st.cursor_pos > st.name_len then
        st.name_len = math.min(6, st.name_len + 1)
    end
    st.name_chars[slot] = { anim = ANIMATION_GLYPH_LO, var = st.cur_char }
end

local function save_name_to_save(st)
    local codes = {}
    for i = 1, st.name_len do
        local ch = st.name_chars[i]
        local code = ch.var
        if ch.anim ~= ANIMATION_GLYPH_LO then
            code = code + 0x100
        end
        codes[i] = code
    end
    if sa3.save and sa3.save.set_name then
        sa3.save.set_name(codes)
    end
end

return {
    init = function(ctx, params)
        local entry_mode = 0
        if type(params) == "table" and tonumber(params.mode_id) then
            entry_mode = math.floor(tonumber(params.mode_id))
        end
        local lang = (sa3.save and tonumber(sa3.save.language)) or 1
        if lang < 0 or lang > 5 then lang = 1 end
        lang = math.floor(lang)

        local name_chars = {}
        if sa3.save and sa3.save.get_name then
            local ok, codes = pcall(sa3.save.get_name)
            if ok and type(codes) == "table" then
                for i = 1, math.min(6, #codes) do
                    local code = tonumber(codes[i])
                    if code ~= nil and code ~= 0xFFFF then
                        if code > 0xFF then
                            name_chars[#name_chars + 1] = { anim = ANIMATION_GLYPH_HI, var = code & 0xFF }
                        else
                            name_chars[#name_chars + 1] = { anim = ANIMATION_GLYPH_LO, var = code }
                        end
                    end
                end
            end
        end

        local pulse_spr = nil
        if sa3.ui and sa3.ui.hud_sprite then
            pulse_spr = sa3.ui.hud_sprite(ANIMATION_UI, 7, { oam_flags = 0x80, frame_flags = 0xE1 })
            pulse_spr:update()
        end

        ctx.state = {
            entry_mode = entry_mode,
            lang = lang,
            phase = "fade_in",
            fade_inited = false,
            fade_q = 0x1000,
            bld_y = 16,
            bg0_x = 0,
            bg0_y = 0,
            win_x = -0x0E00,
            win_y = 0x6000,
            win_h = 0,
            hdr_x = -0x8C00,
            hdr_stage = 0,
            grid_x = 0x1A,
            grid_y = 0x34,
            grid_scroll = 0x90,
            cur_char = 0,
            pulse_scale = 0x100,
            side_sel = 0,
            side_visual = 0,
            edge_flag = false,
            edge_dir = 0,
            blink = 0,
            name_chars = name_chars,
            name_len = #name_chars,
            cursor_pos = #name_chars,
            pulse_spr = pulse_spr,
            hblank_buf = {},
        }

        if sa3.ui and sa3.ui.options_init_assets then
            sa3.ui.options_init_assets()
        end

        ctx:set_dispcnt(DISPCNT_NE)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_clear_tilemap(1, 0, 0x40)
        ctx:bg_clear_tilemap(2, 0, 0x40)

        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_NE_BG0, 0x0000, 0x3000, 0, 32, 32)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, 22, 36)
        ctx:bg_load_tilemap(1, TM_NE_BG1, 0x4000, 0x8000, 1, 32, 64)

        ctx:set_win(0, 0, 255, 42, 42)
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        -- Fade in (NameEntry_TaskRoot)
        if st.phase == "fade_in" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 16)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(1, 0, 255, 0, 255, WININ_NE, 0)
                st.bld_y = 16
                st.fade_q = 0x1000
                st.fade_inited = true
            end
            update_hblank_win0h(ctx, st)
            update_bg_scrolls(ctx, st)
            draw_common_sprites(ctx, st, true)
            ctx:set_win(0, 0, 255, 42, 42 + (st.win_h >> 8))
            if st.bld_y ~= 0 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q - q(1)
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            st.phase = "open_window"
            return
        end

        -- Open rounded window + header spring (NameEntry_TaskSlideIn)
        if st.phase == "open_window" then
            update_hblank_win0h(ctx, st)
            update_bg_scrolls(ctx, st)
            local h_done = step_header_spring(st)
            local w_done = step_window_anim(st, false)
            draw_common_sprites(ctx, st, true)
            ctx:set_win(0, 0, 255, qi(st.win_y), qi(st.win_y) + (st.win_h >> 8))
            if h_done and w_done then
                st.phase = "grid"
            end
            return
        end

        -- Character grid editing (NameEntry_TaskCharGrid)
        if st.phase == "grid" then
            if sa3.ui and sa3.ui.options_save_action then
                sa3.ui.options_save_action("advance_rng")
            end
            if sa3.input and sa3.input.pressed("b") then
                play_sfx(0x6B)
                do_backspace(st)
            end
            update_hblank_win0h(ctx, st)
            update_bg_scrolls(ctx, st)
            draw_common_sprites(ctx, st, true)
            draw_scroll_arrows(ctx, st)

            local held_lr = sa3.input and sa3.input.held("l") and sa3.input.held("r")
            local rep_up    = sa3.input and sa3.input.repeated("up")
            local rep_down  = sa3.input and sa3.input.repeated("down")
            local rep_left  = sa3.input and sa3.input.repeated("left")
            local rep_right = sa3.input and sa3.input.repeated("right")

            if rep_up or rep_down or rep_left or rep_right then
                if held_lr then
                    if rep_up then
                        st.grid_scroll = st.grid_scroll - 0x60
                        if st.grid_scroll <= 0 then
                            st.grid_y = 0x34
                            st.grid_scroll = 0
                        end
                        local col, row = cur_grid_col_row(st)
                        if is_skip_cell(col, row) then move_vertical(st, true) end
                    elseif rep_down then
                        st.grid_scroll = st.grid_scroll + 0x60
                        if st.grid_scroll >= 0x100 then
                            st.grid_y = 0x84
                            st.grid_scroll = 0x100
                        end
                        local col, row = cur_grid_col_row(st)
                        if is_skip_cell(col, row) then move_vertical(st, false) end
                    elseif rep_left then
                        st.grid_x = 0x1A
                        while true do
                            local col, row = cur_grid_col_row(st)
                            if not is_skip_cell(col, row) then break end
                            st.grid_x = st.grid_x + 0x10
                        end
                    elseif rep_right then
                        st.grid_x = 0xBA
                        while true do
                            local col, row = cur_grid_col_row(st)
                            if not is_skip_cell(col, row) then break end
                            st.grid_x = st.grid_x - 0x10
                        end
                    end
                else
                    play_sfx(0x6C)
                    if rep_up then
                        move_vertical(st, false)
                    elseif rep_down then
                        move_vertical(st, true)
                    elseif rep_left then
                        while true do
                            if st.grid_x == 0x1A then
                                if not st.edge_flag then
                                    st.edge_flag = true
                                    st.edge_dir = 0
                                    st.phase = "side_panel"
                                    return
                                end
                            else
                                st.edge_flag = false
                                st.grid_x = st.grid_x - 0x10
                            end
                            local col, row = cur_grid_col_row(st)
                            if not is_skip_cell(col, row) then break end
                        end
                    elseif rep_right then
                        while true do
                            if st.grid_x == 0xBA then
                                if not st.edge_flag then
                                    st.edge_flag = true
                                    st.edge_dir = 1
                                    st.phase = "side_panel"
                                    return
                                end
                            else
                                st.edge_flag = false
                                st.grid_x = st.grid_x + 0x10
                            end
                            local col, row = cur_grid_col_row(st)
                            if not is_skip_cell(col, row) then break end
                        end
                    end
                end
            end

            local col, row = cur_grid_col_row(st)
            st.cur_char = row * 11 + col

            if sa3.input and sa3.input.pressed("l") then
                st.side_visual = 1
                if st.cursor_pos > 0 then st.cursor_pos = st.cursor_pos - 1 end
            end
            if sa3.input and sa3.input.pressed("r") then
                st.side_visual = 2
                if st.cursor_pos < st.name_len then st.cursor_pos = st.cursor_pos + 1 end
            end

            -- Grid cursor + current char preview + pulsing affine box
            ctx:draw_gba_sprite(ANIMATION_UI, 7, st.grid_x, st.grid_y, {
                oam_flags = 0x80, key = "ne_grid_cur",
            })
            ctx:draw_gba_sprite(ANIMATION_GLYPH_LO, st.cur_char, st.grid_x, st.grid_y, {
                oam_flags = 0x40, static_frame = true, key = "ne_grid_preview",
            })
            if st.pulse_spr then
                st.pulse_spr:draw(st.grid_x, st.grid_y, {
                    scale_x = st.pulse_scale,
                    scale_y = st.pulse_scale,
                    update = false,
                })
            end

            -- Update pulse scale & blend alpha (NameEntry_PulseCursor)
            local step = (st.pulse_scale > 0x190) and 0x10 or 0x08
            st.pulse_scale = st.pulse_scale + step
            if st.pulse_scale >= 0x200 then
                st.pulse_scale = 0x100
            else
                local aidx = (st.pulse_scale >> 5) - 7
                local alpha = PULSE_ALPHA[aidx] or 0x000F
                ctx:set_blend(0x3F40, alpha, 0)
            end

            if sa3.input and sa3.input.pressed("a") and st.cursor_pos <= 6 then
                play_sfx(0x6A)
                if st.cur_char == 0x0A then
                    apply_dakuten(st)
                elseif st.cur_char == 0x15 then
                    apply_handakuten(st)
                elseif st.cursor_pos <= 5 then
                    commit_char(st)
                end
            end

            local held_l = sa3.input and sa3.input.held("l")
            local held_r = sa3.input and sa3.input.held("r")
            if (held_l or held_r) and not (held_l and held_r) then
                draw_side_cursor(ctx, st)
            end

            if sa3.input and sa3.input.pressed("start") then
                play_sfx(0x6A)
                st.side_visual = 0
                st.side_sel = 0
                st.phase = "side_panel"
            end
            return
        end

        -- Side buttons (END / <- / ->, NameEntry_TaskButtonRow)
        if st.phase == "side_panel" then
            if sa3.ui and sa3.ui.options_save_action then
                sa3.ui.options_save_action("advance_rng")
            end
            update_hblank_win0h(ctx, st)
            update_bg_scrolls(ctx, st)

            if sa3.input and sa3.input.pressed("b") then
                play_sfx(0x6B)
                do_backspace(st)
            end
            if sa3.input and sa3.input.pressed("l") then
                st.side_visual = 1
                st.side_sel = 1
                if st.cursor_pos > 0 then st.cursor_pos = st.cursor_pos - 1 end
            end
            if sa3.input and sa3.input.pressed("r") then
                st.side_visual = 2
                st.side_sel = 2
                if st.cursor_pos < st.name_len then st.cursor_pos = st.cursor_pos + 1 end
            end

            draw_side_cursor(ctx, st)
            draw_common_sprites(ctx, st, true)

            if sa3.input and sa3.input.pressed("a") then
                play_sfx(0x6A)
                if st.side_sel == 0 then
                    local spaces = 0
                    for i = 1, st.name_len do
                        local ch = st.name_chars[i]
                        if ch.anim == ANIMATION_GLYPH_LO and ch.var == 0x4D then
                            spaces = spaces + 1
                        end
                    end
                    if st.name_len > 0 and spaces < st.name_len then
                        save_name_to_save(st)
                        st.phase = "close_window"
                        return
                    end
                elseif st.side_sel == 1 then
                    if st.cursor_pos > 0 then st.cursor_pos = st.cursor_pos - 1 end
                elseif st.side_sel == 2 then
                    if st.cursor_pos < st.name_len then st.cursor_pos = st.cursor_pos + 1 end
                end
            end

            local rep_up    = sa3.input and sa3.input.repeated("up")
            local rep_down  = sa3.input and sa3.input.repeated("down")
            local rep_left  = sa3.input and sa3.input.repeated("left")
            local rep_right = sa3.input and sa3.input.repeated("right")
            if rep_up or rep_down or rep_left or rep_right then
                play_sfx(0x6C)
                if rep_up then
                    st.side_sel = (st.side_sel == 2) and 0 or (st.side_sel + 1)
                elseif rep_down then
                    st.side_sel = (st.side_sel == 0) and 2 or (st.side_sel - 1)
                elseif rep_left then
                    st.grid_x = 0xBA
                    if st.edge_dir == 0 then
                        if st.grid_y == 0x34 then
                            if st.grid_scroll == 0 then
                                st.grid_y = 0x84
                                st.grid_scroll = 0x100
                            else
                                st.grid_scroll = st.grid_scroll - 0x10
                            end
                        else
                            st.grid_y = st.grid_y - 0x10
                        end
                    end
                    while true do
                        local col, row = cur_grid_col_row(st)
                        if not is_skip_cell(col, row) then break end
                        st.grid_x = st.grid_x - 0x10
                    end
                    st.edge_flag = false
                    st.phase = "grid"
                    return
                elseif rep_right then
                    st.grid_x = 0x1A
                    if st.edge_dir == 1 then
                        if st.grid_y == 0x84 then
                            if st.grid_scroll == 0x100 then
                                st.grid_y = 0x34
                                st.grid_scroll = 0
                            else
                                st.grid_scroll = st.grid_scroll + 0x10
                            end
                        else
                            st.grid_y = st.grid_y + 0x10
                        end
                    end
                    while true do
                        local col, row = cur_grid_col_row(st)
                        if not is_skip_cell(col, row) then break end
                        st.grid_x = st.grid_x + 0x10
                    end
                    st.edge_flag = false
                    st.phase = "grid"
                    return
                end
                st.side_visual = st.side_sel
            end
            return
        end

        -- Close rounded window (NameEntry_TaskSlideOut)
        if st.phase == "close_window" then
            update_hblank_win0h(ctx, st)
            update_bg_scrolls(ctx, st)
            local w_done = step_window_anim(st, true)
            draw_common_sprites(ctx, st, false)
            ctx:set_win(0, 0, 255, qi(st.win_y), qi(st.win_y) + (st.win_h >> 8))
            if w_done then
                st.fade_inited = false
                st.phase = "fade_out"
            end
            return
        end

        -- Fade out & commit (NameEntry_TaskExit)
        if st.phase == "fade_out" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 0)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(1, 0, 255, 0, 255, WININ_NE, 0)
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end
            update_bg_scrolls(ctx, st)
            draw_common_sprites(ctx, st, false)
            if st.bld_y < 16 then
                update_hblank_win0h(ctx, st)
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            ctx:set_blend(0x3FFF, 0, 16)
            ctx:clear_hblank_copy()
            if sa3.ui and sa3.ui.options_save_action then
                sa3.ui.options_save_action("commit_name")
            end
            if st.entry_mode == 2 then
                ctx:close("mp_multipak")
            elseif st.entry_mode == 3 then
                ctx:close("mp_singlepak")
            elseif st.entry_mode == 1 then
                ctx:close("options", 8)
            else
                ctx:close("game_intro")
            end
        end
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:clear_hblank_copy()
        end
        ctx.state = nil
    end,
}
