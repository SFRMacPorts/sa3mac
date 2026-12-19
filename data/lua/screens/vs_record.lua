-- VS Record Screen (`vs_record`).
-- 1:1 GBA parity port of src/game/sa3/options/vs_record_screen.c.
-- Displays the player's own W/L/D summary and scrollable list of up to 10 VS rivals.

local DISPCNT_VS      = 0x1340 -- MODE_0 | OBJ_1D_MAP | BG0_ON | BG1_ON | OBJ_ON
local DISPCNT_BG2_ON  = 0x0400
local DISPCNT_WIN_ALL = 0x6000

local BGCNT_BG0 = 0x0602 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(2) | 16COLOR | TXT256x256
local BGCNT_BG1 = 0x1007 -- SCREENBASE(16) | CHARBASE(1) | PRIORITY(3) | 16COLOR | TXT256x256
local BGCNT_BG2 = 0x1E0D -- SCREENBASE(30) | CHARBASE(3) | PRIORITY(1) | 16COLOR | TXT256x256

local TM_VS_BG0 = 351
local TM_VS_BG2 = 356

-- Authentic GBA VS Record sprites (vs_record_screen.c: kVsRecordHeadlineTiles..kVsRecordWindowEdges)
local VS_HDR_BY_LANG     = { [0] = 1039, [1] = 1111, [2] = 1112, [3] = 1113, [4] = 1115, [5] = 1114 }
local ANIMATION_DIGITS   = 1122 -- kVsRecordDigitTile (variant 16 + digit)
local ANIMATION_GLYPH_LO = 1028 -- kVsRecordNameCharTile
local ANIMATION_GLYPH_HI = 1029 -- kVsRecordAltNameCharTile
local ANIMATION_ARROW    = 1036 -- kVsRecordScrollArrowTile (variant 29)

local DIGIT_X_OFF       = { 6, 14, 46, 54, 96, 104 } -- kVsRecordDigitOffsetsX
local HEADER_SPRING_VEL = { [0] = 0x0C00, [1] = -0x0400, [2] = 0x0400 }

local WIN_ROUND = {
    { 38, 203 }, { 35, 206 }, { 34, 207 }, { 33, 208 }, { 32, 209 }, { 31, 210 },
    { 31, 210 }, { 31, 210 }, { 30, 211 }, { 30, 211 }, { 30, 211 }, { 30, 211 },
    { 30, 211 }, { 30, 211 }, { 30, 211 }, { 30, 211 }, { 31, 210 }, { 31, 210 },
    { 31, 210 }, { 32, 209 }, { 33, 208 }, { 34, 207 }, { 35, 206 }, { 38, 203 },
}

local function q(v) return v << 8 end
local function qi(v) return v >> 8 end

local function digits_from_wld(w, l, d)
    w = math.max(0, math.min(99, math.floor(w or 0)))
    l = math.max(0, math.min(99, math.floor(l or 0)))
    d = math.max(0, math.min(99, math.floor(d or 0)))
    return { w // 10, w % 10, l // 10, l % 10, d // 10, d % 10 }
end

local function load_vs_data()
    local own_name = {}
    if sa3.save and sa3.save.get_name then
        local ok, codes = pcall(sa3.save.get_name)
        if ok and type(codes) == "table" then
            for i = 1, math.min(6, #codes) do
                local c = tonumber(codes[i])
                if c ~= nil and c ~= 0xFFFF then
                    own_name[#own_name + 1] = c
                end
            end
        end
    end
    local own_digits = digits_from_wld(
        sa3.save and sa3.save.vs_wins,
        sa3.save and sa3.save.vs_losses,
        sa3.save and sa3.save.vs_draws
    )

    local rivals = {}
    local rival_count = 0
    if sa3.save and sa3.save.get_vs_record then
        for slot = 1, 10 do
            local ok, rec = pcall(sa3.save.get_vs_record, slot)
            if ok and type(rec) == "table" then
                rival_count = rival_count + 1
                local nm = {}
                if type(rec.name) == "table" then
                    for i = 1, math.min(6, #rec.name) do
                        local c = tonumber(rec.name[i])
                        if c ~= nil and c ~= 0xFFFF then
                            nm[#nm + 1] = c
                        end
                    end
                end
                rivals[slot] = {
                    filled = true,
                    name = nm,
                    digits = digits_from_wld(rec.wins, rec.losses, rec.draws),
                }
            else
                rivals[slot] = { filled = false, name = {}, digits = { 0, 0, 0, 0, 0, 0 } }
            end
        end
    end
    return own_name, own_digits, rivals, rival_count
end

local function update_hblank_win0h(ctx, st)
    local hb = st.hblank_buf
    local top = qi(st.win_y)
    local h = st.win_h >> 8
    local bot = top + h
    local x_off = qi(st.win_x) -- -22
    for line = 0, 159 do
        local l, r
        if line >= 30 and line < 34 then
            l, r = 120, 121
        elseif line >= top and line < top + 12 then
            local pair = WIN_ROUND[(line - top) + 1]
            l = (x_off + pair[1]) & 0xFF
            r = (x_off + pair[2] + 0x2B) & 0xFF
        elseif line >= bot - 12 and line < bot then
            local idx = (line - (bot - 24)) + 1
            local pair = WIN_ROUND[idx] or WIN_ROUND[24]
            l = (x_off + pair[1]) & 0xFF
            r = (x_off + pair[2] + 0x2B) & 0xFF
        else
            l = (x_off + 30) & 0xFF
            r = (x_off - 2) & 0xFF
        end
        hb[line + 1] = (l << 8) | r
    end
    ctx:set_hblank_copy("win0h", hb)
end

local function update_bg0_scroll(ctx, st)
    st.bg0_x = st.bg0_x - q(1)
    st.bg0_y = st.bg0_y + q(1)
    ctx:bg_scroll(0, -qi(st.bg0_x), -qi(st.bg0_y))
end

local function update_arrows_bob(st)
    st.arr_dn_y = st.arr_dn_y + 0x40
    if st.arr_dn_y > q(147) then st.arr_dn_y = q(142) end
    st.arr_up_y = st.arr_up_y - 0x40
    if st.arr_up_y < q(41) then st.arr_up_y = q(46) end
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
        if st.win_h < 0x5000 then
            st.win_h = math.min(0x5000, st.win_h + 0x1000)
        else
            done = done + 1
        end
        if st.win_y > 0x3C00 then
            st.win_y = math.max(0x3C00, st.win_y - 0x800)
        else
            done = done + 1
        end
    else
        if st.win_h > 0 then
            st.win_h = math.max(0, st.win_h - q(16))
        else
            done = done + 1
        end
        if st.win_y < 0x6400 then
            st.win_y = math.min(0x6400, st.win_y + 0x800)
        else
            done = done + 1
        end
    end
    return done == 2
end

local function draw_header(ctx, st)
    ctx:draw_gba_sprite(VS_HDR_BY_LANG[st.lang] or 1111, 0, qi(st.hdr_x), 16, {
        oam_flags = 0xC0, key = "vs_hdr",
    })
end

local function draw_arrows(ctx, st)
    if (st.rival_count - st.scroll_top) > 5 and st.scroll_top < 6 then
        ctx:draw_gba_sprite(ANIMATION_ARROW, 29, 120, qi(st.arr_dn_y), {
            oam_flags = 0, flip_v = true, key = "vs_arr_dn",
        })
    end
    if st.scroll_top > 0 then
        ctx:draw_gba_sprite(ANIMATION_ARROW, 29, 120, qi(st.arr_up_y), {
            oam_flags = 0, flip_v = false, key = "vs_arr_up",
        })
    end
end

local function draw_rows(ctx, st, scrolling)
    -- Row 0: Player's own name and total W/L/D (always fixed at y=69/75)
    for i = 1, 6 do
        ctx:draw_gba_sprite(ANIMATION_DIGITS, 16 + st.own_digits[i], 100 + DIGIT_X_OFF[i], 0x4B, {
            oam_flags = 0, frame_flags = 0x80, static_frame = true, key = "vs_own_d_" .. i,
        })
        if i <= #st.own_name then
            local code = st.own_name[i]
            local anim = (code >= 0x100) and ANIMATION_GLYPH_HI or ANIMATION_GLYPH_LO
            ctx:draw_gba_sprite(anim, code & 0xFF, 0x12 + (i - 1) * 10, 0x45, {
                oam_flags = 0, frame_flags = 0x80, static_frame = true, key = "vs_own_n_" .. i,
            })
        end
    end

    -- Rows 1..4 (or 1..5 when scrolling): Rival entries from st.rivals[scroll_top + row]
    local max_rows = scrolling and 5 or 4
    local base_y = qi(st.list_y)
    for row = 1, max_rows do
        local ridx = st.scroll_top + row
        local rival = st.rivals[ridx]
        if rival and rival.filled then
            local ry = base_y + row * 16
            for i = 1, 6 do
                ctx:draw_gba_sprite(ANIMATION_DIGITS, 16 + rival.digits[i], 100 + DIGIT_X_OFF[i], ry, {
                    oam_flags = 0x40, frame_flags = 0x2080, static_frame = true,
                    key = "vs_r" .. row .. "_d_" .. i,
                })
                if i <= #rival.name then
                    local code = rival.name[i]
                    local anim = (code >= 0x100) and ANIMATION_GLYPH_HI or ANIMATION_GLYPH_LO
                    ctx:draw_gba_sprite(anim, code & 0xFF, 0x12 + (i - 1) * 10, ry - 6, {
                        oam_flags = 0x40, frame_flags = 0x2080, static_frame = true,
                        key = "vs_r" .. row .. "_n_" .. i,
                    })
                end
            end
        end
    end
end

return {
    init = function(ctx)
        local lang = (sa3.save and tonumber(sa3.save.language)) or 1
        if lang < 0 or lang > 5 then lang = 1 end
        lang = math.floor(lang)

        local own_name, own_digits, rivals, rival_count = load_vs_data()

        ctx.state = {
            lang = lang,
            own_name = own_name,
            own_digits = own_digits,
            rivals = rivals,
            rival_count = rival_count,
            scroll_top = 0,
            scroll_dir = 0,
            list_y = 0x4B00,
            bg0_x = 0,
            bg0_y = 0,
            win_x = -0x1600,
            win_y = 0x6400,
            win_h = 0,
            hdr_x = -0x8C00,
            hdr_stage = 0,
            arr_dn_y = q(142),
            arr_up_y = q(46),
            fade_q = 0x1000,
            bld_y = 16,
            fade_inited = false,
            phase = "fade_in",
            hblank_buf = {},
        }

        ctx:set_dispcnt(DISPCNT_VS)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_clear_tilemap(1, 3, 0x40)
        ctx:bg_clear_tilemap(2, 0, 0x40)

        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_VS_BG0, 0x0000, 0x3000, 0, 32, 32)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, 0, 0)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(2, 0, 0)
        ctx:bg_load_tilemap(2, TM_VS_BG2, 0xC000, 0xF000, 2, 30, 20)

        -- Render table column header onto BG1 (VsRecord_InitSprites: columnHeaderSprite)
        ctx:draw_bg_sprite(VS_HDR_BY_LANG[lang] or 1111, 1, 0, 8, 1, 0x4000, 0x8000)

        if sa3.ui and sa3.ui.set_bg_palette0 then
            sa3.ui.set_bg_palette0(0)
        end
        ctx:set_win(0, 0, 255, 60, 60)
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        -- Fade in (VsRecord_TaskFadeIn)
        if st.phase == "fade_in" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 16)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(1, 0, 255, 0, 255, 0x3336, 0)
                st.bld_y = 16
                st.fade_q = 0x1000
                st.fade_inited = true
            end
            update_hblank_win0h(ctx, st)
            update_bg0_scroll(ctx, st)
            update_arrows_bob(st)
            draw_header(ctx, st)
            ctx:set_win(0, 0, 255, 60, 60)
            if st.bld_y ~= 0 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q - q(1)
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                ctx:bg_scroll(1, -100, -46)
                return
            end
            ctx:set_win(1, 0, 255, 0, 255, 0x3316, 0)
            ctx:set_blend(0x0140, 0x1F00, 0)
            ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG2_ON)
            st.phase = "open_window"
            return
        end

        -- Open window + header spring (VsRecord_TaskSlideIn)
        if st.phase == "open_window" then
            update_hblank_win0h(ctx, st)
            update_bg0_scroll(ctx, st)
            local h_done = step_header_spring(st)
            local w_done = step_window_anim(st, false)
            draw_header(ctx, st)
            draw_rows(ctx, st, false)
            ctx:set_win(0, 0, 255, qi(st.win_y), qi(st.win_y) + qi(st.win_h))
            if h_done and w_done then
                st.phase = "idle"
            end
            return
        end

        -- Interactive browse (VsRecord_TaskBrowse)
        if st.phase == "idle" then
            update_hblank_win0h(ctx, st)
            update_arrows_bob(st)
            update_bg0_scroll(ctx, st)
            draw_header(ctx, st)
            draw_rows(ctx, st, false)
            draw_arrows(ctx, st)

            if sa3.input and sa3.input.pressed("b") then
                st.phase = "close_window"
                return
            elseif sa3.input and sa3.input.repeated("up") and st.scroll_top > 0 then
                st.scroll_dir = 2
                st.phase = "scroll"
            elseif sa3.input and sa3.input.repeated("down")
                and (st.rival_count - st.scroll_top) > 5 and st.scroll_top < 6 then
                st.scroll_dir = 1
                st.phase = "scroll"
            end
            return
        end

        -- Smooth vertical row scroll (VsRecord_TaskScrollList / VsRecord_StepListScroll)
        if st.phase == "scroll" then
            update_hblank_win0h(ctx, st)
            update_bg0_scroll(ctx, st)
            update_arrows_bob(st)
            draw_arrows(ctx, st)
            draw_header(ctx, st)
            draw_rows(ctx, st, true)

            if st.scroll_dir == 1 then
                st.list_y = st.list_y - q(2)
                if st.list_y < 0x3B00 then
                    st.list_y = 0x4B00
                    st.scroll_top = math.min(6, st.scroll_top + 1)
                    st.phase = "idle"
                end
            else
                st.list_y = st.list_y + q(2)
                if st.list_y > 0x5B00 then
                    st.list_y = 0x4B00
                    st.scroll_top = math.max(0, st.scroll_top - 1)
                    st.phase = "idle"
                end
            end
            return
        end

        -- Close window (VsRecord_TaskSlideOut)
        if st.phase == "close_window" then
            update_hblank_win0h(ctx, st)
            update_bg0_scroll(ctx, st)
            local w_done = step_window_anim(st, true)
            draw_header(ctx, st)
            ctx:set_win(0, 0, 255, qi(st.win_y), qi(st.win_y) + (st.win_h >> 8))
            if w_done then
                ctx:set_win(1, 0, 255, 0, 255, 0x3332, 0)
                st.fade_inited = false
                st.phase = "fade_out"
            end
            return
        end

        -- Fade out back to Options (VsRecord_TaskFadeOut)
        if st.phase == "fade_out" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 0)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(1, 0, 255, 0, 255, 0x3332, 0)
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end
            update_hblank_win0h(ctx, st)
            update_bg0_scroll(ctx, st)
            update_arrows_bob(st)
            draw_header(ctx, st)
            if st.bld_y <= 15 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            ctx:set_blend(0x3FFF, 0, 16)
            ctx:clear_hblank_copy()
            ctx:close("options", 10)
        end
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:clear_hblank_copy()
        end
        ctx.state = nil
    end,
}
