-- Time Attack & Boss Time Attack Records Screen (`time_record`).
-- 1:1 GBA parity port of src/game/sa3/options/time_record_screen.c.
-- Modes (mode_id):
--   0 = Options -> Player Data -> Time Record (shows Stage/Boss selector first)
--   1 = Stage Time Attack select -> StageEntry_WarpToLevel(zone, act) / B -> CharSelect(STORY_SINGLE)
--   2 = Boss Time Attack select  -> StageEntry_WarpToLevel(zone, boss) / B -> CharSelect(STORY_SINGLE)
--   3 = Stage Time Attack results -> StageEntry_WarpToLevel(zone, act) / B -> CharSelect(TA_RESULTS)
--   4 = Boss Time Attack results  -> StageEntry_WarpToLevel(zone, boss) / B -> CharSelect(TA_RESULTS)

local DISPCNT_TR_BASE = 0x1040 -- MODE_0 | OBJ_1D_MAP | OBJ_ON
local DISPCNT_BG0_ON  = 0x0100
local DISPCNT_BG1_ON  = 0x0200
local DISPCNT_BG2_ON  = 0x0400
local DISPCNT_WIN_ALL = 0x6000

local BGCNT_BG0 = 0x0603 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(3) | 16COLOR | TXT256x256
local BGCNT_BG1 = 0x4E06 -- SCREENBASE(14) | CHARBASE(1) | PRIORITY(2) | 16COLOR | TXT512x256
local BGCNT_BG2 = 0x5609 -- SCREENBASE(22) | CHARBASE(2) | PRIORITY(1) | 16COLOR | TXT512x256

local TM_TR_BG0 = 353
local TM_TR_BG1 = 354
local TM_TR_BG2 = 355

local PLAY_MODE_TIME_TRIAL      = 3
local PLAY_MODE_BOSS_TIME_TRIAL = 4
local CHARSEL_ENTRY_STORY_SOLO  = 0
local CHARSEL_ENTRY_TA_RESULTS  = 3

-- Authentic GBA sprite tables (time_record_screen.c: kVsCourseSelectLabelAnims..kTimeRecordDigitTile)
local ANIMATION_TA_UI    = 1036
local ANIMATION_TA_UI_EN = 1105
local RANK_Y_POS         = { 16, 40, 64, 88, 112 }
local SLIDE_THRESHOLDS   = { 150, 105, 75, 54, 39, 20, 10, 0, -10, 0 }
local SLIDE_SPEEDS       = { 22, 21, 20, 19, 18, 17, 14, 11, 10, -3 }
local DEFAULT_DIGITS     = { 9, 5, 9, 9, 9 }

-- Exact GBA frame-to-centisecond conversion table (src/game/timer_digits.c: kTimerDigitsCentiseconds)
local FRAME_TO_CS = {
    [0]={0,0},  [1]={0,2},  [2]={0,3},  [3]={0,5},  [4]={0,7},  [5]={0,8},
    [6]={1,0},  [7]={1,2},  [8]={1,3},  [9]={1,5},  [10]={1,7}, [11]={1,8},
    [12]={2,0}, [13]={2,2}, [14]={2,3}, [15]={2,5}, [16]={2,7}, [17]={2,8},
    [18]={3,0}, [19]={3,2}, [20]={3,3}, [21]={3,5}, [22]={3,7}, [23]={3,8},
    [24]={4,0}, [25]={4,2}, [26]={4,3}, [27]={4,5}, [28]={4,7}, [29]={4,8},
    [30]={5,0}, [31]={5,2}, [32]={5,3}, [33]={5,5}, [34]={5,7}, [35]={5,8},
    [36]={6,0}, [37]={6,2}, [38]={6,3}, [39]={6,5}, [40]={6,7}, [41]={6,8},
    [42]={7,0}, [43]={7,2}, [44]={7,3}, [45]={7,5}, [46]={7,7}, [47]={7,8},
    [48]={8,0}, [49]={8,2}, [50]={8,3}, [51]={8,5}, [52]={8,7}, [53]={8,8},
    [54]={9,0}, [55]={9,2}, [56]={9,3}, [57]={9,5}, [58]={9,7}, [59]={9,9},
}

local function q(v) return v << 8 end
local function qi(v) return v >> 8 end

local function play_sfx(id)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local function reset_rank_rows(st)
    for i = 1, 5 do
        st.rank_pos[i] = { x = q((i - 1) * 64 + 240), y = q((i - 1) * 16 + 16), stage = 0 }
    end
end

local function load_all_records()
    local recs = {}
    for z = 0, 6 do
        recs[z] = {}
        for a = 0, 3 do
            recs[z][a] = {}
            for r = 1, 5 do
                local c0, c1, frames = 0xFFFF, 0xFFFF, 35999
                if sa3.save and sa3.save.get_time_record then
                    local ok, entry = pcall(sa3.save.get_time_record, z, a, r)
                    if ok and type(entry) == "table" then
                        if type(entry.character) == "number" and entry.character ~= 255 then
                            c0 = entry.character
                        end
                        if type(entry.partner) == "number" and entry.partner ~= 255 then
                            c1 = entry.partner
                        end
                        if type(entry.time) == "number" then
                            frames = math.floor(entry.time)
                        end
                    end
                end
                local f = frames % 60
                local total_secs = frames // 60
                local mins = total_secs // 60
                local secs = total_secs % 60
                local cs = FRAME_TO_CS[f] or { 0, 0 }
                recs[z][a][r] = {
                    c0 = c0,
                    c1 = c1,
                    digits = { mins, secs // 10, secs % 10, cs[1], cs[2] },
                }
            end
        end
    end
    return recs
end

local function update_bg0_scroll(ctx, st)
    st.bg0_x = st.bg0_x + 0x180
    st.bg0_y = st.bg0_y - 0x180
    ctx:bg_scroll(0, qi(st.bg0_x), qi(st.bg0_y))
end

local function update_hblank_bg2(ctx, st)
    local hb = st.hblank_buf
    local row = 1
    local sub = 0
    for line = 0, 159 do
        local rx = qi(st.rank_pos[row].x) - 15
        if rx > 240 then rx = 240 end
        hb[line + 1] = (-rx) & 0xFFFF
        if line > 3 then
            sub = sub + 1
            if sub == 24 then
                row = math.min(5, row + 1)
                sub = 0
            end
        end
    end
    ctx:set_hblank_copy("bg2hofs", hb)
end

local function step_rank_slides(st)
    local done = 0
    for i = 1, 5 do
        local rp = st.rank_pos[i]
        rp.y = q(RANK_Y_POS[i])
        if rp.stage == 6 then
            if rp.x >= 0 then
                rp.x = 0
                done = done + 1
            else
                rp.x = 0
            end
        else
            if rp.stage < 6 then
                if qi(rp.x) <= SLIDE_THRESHOLDS[rp.stage + 1] then
                    rp.stage = rp.stage + 1
                end
            else
                if qi(rp.x) >= SLIDE_THRESHOLDS[rp.stage + 1] then
                    rp.stage = rp.stage + 1
                end
            end
            rp.x = rp.x - q(SLIDE_SPEEDS[rp.stage + 1] or 0)
        end
    end
    return done >= 5
end

local function step_zone_bg1_fade(ctx, st)
    if st.zone_fade_state == 2 then
        if st.bld_y < 16 then
            st.fade_q = st.fade_q + 0x100
            st.bld_y = qi(st.fade_q)
        end
        if st.bld_y >= 16 or st.bld_y == 0 then
            st.bld_y = 16
            st.zone_fade_state = 1
            st.fade_q = q(16)
            ctx:bg_scroll(1, 0, 128 + st.zone * 24)
        end
        ctx:set_blend(0x82, 0, st.bld_y)
    end
    if st.zone_fade_state == 1 then
        if st.bld_y ~= 0 then
            st.fade_q = st.fade_q - q(1)
            st.bld_y = qi(st.fade_q)
        end
        if st.bld_y == 0 or st.bld_y > 16 then
            st.bld_y = 0
            st.zone_fade_state = 0
        end
        ctx:set_blend(0x82, 0, st.bld_y)
    end
end

local function draw_label_stage(ctx, st)
    local anim = (st.lang ~= 0) and ANIMATION_TA_UI_EN or ANIMATION_TA_UI
    ctx:draw_gba_sprite(anim, 0, qi(st.lbl0_x), qi(st.lbl0_y), { oam_flags = 0xC0, key = "tr_lbl0" })
end

local function draw_label_boss(ctx, st)
    local anim = (st.lang ~= 0) and ANIMATION_TA_UI_EN or ANIMATION_TA_UI
    ctx:draw_gba_sprite(anim, 1, qi(st.lbl1_x), qi(st.lbl1_y), { oam_flags = 0xC0, key = "tr_lbl1" })
end

local function draw_label_act(ctx, st)
    local anim = (st.lang ~= 0) and ANIMATION_TA_UI_EN or ANIMATION_TA_UI
    ctx:draw_gba_sprite(anim, 2, qi(st.act_lbl_x), qi(st.act_lbl_y), { oam_flags = 0xC0, key = "tr_lbl2" })
end

local function draw_zone_digit(ctx, st)
    ctx:draw_gba_sprite(ANIMATION_TA_UI, 3 + st.zone, qi(st.lbl0_x) + 25, qi(st.lbl0_y), {
        oam_flags = 0xC0, key = "tr_zone_num",
    })
end

local function draw_act_digit(ctx, st)
    ctx:draw_gba_sprite(ANIMATION_TA_UI, 3 + st.act, qi(st.act_lbl_x) + 45, qi(st.act_lbl_y), {
        oam_flags = 0xC0, key = "tr_act_num",
    })
end

local function draw_choice_arrow(ctx, st)
    ctx:draw_gba_sprite(ANIMATION_TA_UI, 29, qi(st.ch_arr_x), qi(st.ch_arr_y) + qi(st.win_y), {
        oam_flags = 0x80,
        frame_flags = 0x80,
        flip_v = (st.is_boss == 0),
        key = "tr_ch_arr",
    })
end

local function draw_side_arrows(ctx, st)
    if st.side_arr_spr then
        st.side_arr_spr:update()
        if st.act == 3 and st.zone == 6 then
            st.side_arr_spr:update()
        end
        st.side_arr_spr:set_frame_flags(0)
        st.side_arr_spr:draw(qi(st.arr_l_x) - 32, qi(st.arr_l_y), { update = false })
        st.side_arr_spr:set_frame_flags(0x400)
        st.side_arr_spr:draw(qi(st.arr_r_x) + 105, qi(st.arr_r_y), { update = false })
    else
        ctx:draw_gba_sprite(ANIMATION_TA_UI, 28, qi(st.arr_l_x) - 32, qi(st.arr_l_y), {
            oam_flags = 0xC0, flip_h = false, key = "tr_arr_l",
        })
        ctx:draw_gba_sprite(ANIMATION_TA_UI, 28, qi(st.arr_r_x) + 105, qi(st.arr_r_y), {
            oam_flags = 0xC0, flip_h = true, key = "tr_arr_r",
        })
    end
end

local function draw_rank_times_and_chars(ctx, st)
    local list = st.records[st.zone][st.act]
    local hit_empty = false
    for r = 1, 5 do
        local rp = st.rank_pos[r]
        local rx, ry = qi(rp.x), qi(rp.y)
        local rec = list[r]

        -- Character pair icons (TimeRecord_RenderRankCharacters)
        if not hit_empty and rec.c0 ~= 0xFFFF and sa3.ui and sa3.ui.time_record_icon then
            local a0, v0, w0 = sa3.ui.time_record_icon(rec.c0, st.lang)
            if a0 ~= nil then
                local cx = rx + 32
                ctx:draw_gba_sprite(a0, v0, cx, ry, { oam_flags = 0xC0, static_frame = true, key = "tr_c0_" .. r })
                cx = cx + w0
                ctx:draw_gba_sprite(ANIMATION_TA_UI, 15, cx, ry, { oam_flags = 0xC0, static_frame = true, key = "tr_amp_" .. r })
                if rec.c1 ~= 0xFFFF then
                    local a1, v1 = sa3.ui.time_record_icon(rec.c1, st.lang)
                    if a1 ~= nil then
                        ctx:draw_gba_sprite(a1, v1, cx + 16, ry, { oam_flags = 0xC0, static_frame = true, key = "tr_c1_" .. r })
                    end
                end
            else
                hit_empty = true
            end
        else
            hit_empty = true
        end

        -- 5 time digits + 2 separators (TimeRecord_RenderRankTimes)
        local digs = hit_empty and DEFAULT_DIGITS or rec.digits
        local sep = 0
        for d = 1, 5 do
            if d == 2 or d == 4 then sep = sep + 1 end
            local dx = rx + 170 + (d - 1) * 9 + sep * 8
            ctx:draw_gba_sprite(ANIMATION_TA_UI, 16 + digs[d], dx, ry, {
                oam_flags = 0xC0, static_frame = true, key = "tr_dig_" .. r .. "_" .. d,
            })
        end
        ctx:draw_gba_sprite(ANIMATION_TA_UI, 26, rx + 0xB3, ry, { oam_flags = 0xC0, static_frame = true, key = "tr_col0_" .. r })
        ctx:draw_gba_sprite(ANIMATION_TA_UI, 27, rx + 0xCE, ry, { oam_flags = 0xC0, static_frame = true, key = "tr_col1_" .. r })
    end
end

local function step_title_slide_in(st)
    local target = q((st.is_boss == 0) and 0x7C or 0x8C)
    local done = false
    if st.lbl0_x <= target then
        local step = q(st.speed + 8)
        st.lbl0_x = st.lbl0_x + step
        st.act_lbl_x = st.act_lbl_x + step
        if st.lbl0_x > target then
            st.lbl0_x = target
            st.act_lbl_x = target + 0x2A00
            done = true
        end
    end
    st.lbl1_x = st.lbl0_x + ((st.lang ~= 0) and 0x4200 or 0x3C00)
    st.lbl1_y = st.lbl0_y
    return done
end

local function update_win0v(ctx, st)
    local top = qi(st.win_y)
    local bot = top + qi(st.win_h)
    ctx:set_win(0, 0, 255, top, bot)
end

return {
    init = function(ctx, params)
        local mode_id = 0
        if type(params) == "table" and tonumber(params.mode_id) then
            mode_id = math.floor(tonumber(params.mode_id))
        end
        local lang = (sa3.save and tonumber(sa3.save.language)) or 1
        if lang < 0 or lang > 5 then lang = 1 end
        lang = math.floor(lang)

        local max_zones = 7
        if mode_id ~= 0 and sa3.save and tonumber(sa3.save.unlocked_zones) then
            max_zones = math.min(7, math.max(1, math.floor(tonumber(sa3.save.unlocked_zones))))
        end

        local side_arr_spr = nil
        if sa3.ui and sa3.ui.hud_sprite then
            side_arr_spr = sa3.ui.hud_sprite(ANIMATION_TA_UI, 28, { oam_flags = 0xC0 })
            side_arr_spr:update()
        end

        local st = {
            side_arr_spr = side_arr_spr,
            mode_id = mode_id,
            lang = lang,
            is_boss = 0,
            boss_y_off = 0,
            zone = 0,
            act = 0,
            max_zones = max_zones,
            speed = 10,
            lbl0_x = -0x3200,
            lbl0_y = 0x5000,
            lbl1_x = -0x3200,
            lbl1_y = 0x7000,
            act_lbl_x = 0,
            act_lbl_y = 0,
            arr_l_x = 0x8400,
            arr_l_y = 0x5000,
            arr_r_x = 0x7C00,
            arr_r_y = 0x5000,
            ch_arr_x = 0x7800,
            ch_arr_y = 0x2000,
            bg0_x = 0,
            bg0_y = 0,
            win_y = 0,
            win_h = 0xA000,
            fade_q = 0x1000,
            bld_y = 16,
            fade_inited = false,
            zone_fade_state = 0,
            rank_pos = {},
            records = load_all_records(),
            hblank_buf = {},
            phase = "init_bg",
        }
        reset_rank_rows(st)
        ctx.state = st

        ctx:set_dispcnt(DISPCNT_TR_BASE)
        if mode_id ~= 0 then
            ctx:stop_all_audio()
            play_sfx(71) -- BGM_TIME_ATTACK_1
        end
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        -- Frame 1: set up BGs & route by mode_id (TimeRecord_TaskBoot)
        if st.phase == "init_bg" then
            ctx:bg_clear_tilemap(0, 0, 0x40)
            ctx:bg_clear_tilemap(1, 0, 0x40)
            ctx:bg_clear_tilemap(2, 0, 0x40)

            ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG0_ON | DISPCNT_BG2_ON)
            ctx:set_bgcnt(0, BGCNT_BG0)
            ctx:bg_scroll(0, 0, 0)
            ctx:bg_load_tilemap(0, TM_TR_BG0, 0x0000, 0x3000, 2, 32, 32)

            ctx:set_bgcnt(1, BGCNT_BG1)
            ctx:bg_scroll(1, 0, 128)
            ctx:bg_load_tilemap(1, TM_TR_BG1, 0x4000, 0x7000, 1, 32, 32)

            ctx:set_bgcnt(2, BGCNT_BG2)
            ctx:bg_scroll(2, -250, 0)
            ctx:bg_load_tilemap(2, TM_TR_BG2, 0x8000, 0xB000, 0, 32, 32)

            if sa3.ui and sa3.ui.set_bg_palette0 then
                sa3.ui.set_bg_palette0(0xFFFF)
            end

            if st.mode_id == 0 then
                st.phase = "choice_fade_in"
            elseif st.mode_id == 1 or st.mode_id == 3 then
                st.is_boss = 0
                st.boss_y_off = 0
                st.lbl0_x = q(280)
                st.lbl0_y = q(140)
                st.win_h = q(24)
                st.win_y = st.lbl0_y - q(12)
                st.fade_inited = false
                st.phase = "table_fade_in"
            else
                st.is_boss = 1
                st.boss_y_off = 0x20
                st.act = 3
                st.lbl0_x = q(280)
                st.lbl0_y = q(0x6C)
                st.lbl1_x = st.lbl0_x
                st.lbl1_y = st.lbl0_y
                st.win_h = q(24)
                st.win_y = q(0x6C + 20)
                st.fade_inited = false
                st.phase = "table_fade_in"
            end
            return
        end

        -- Mode 0: Choice screen fade-in (TimeRecord_TaskFadeInTitle)
        if st.phase == "choice_fade_in" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 16)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(0, 0, 255, 0, 160)
                ctx:set_win(1, 0, 255, 0, 255, 0x3130, 0)
                st.bld_y = 16
                st.fade_q = 0x1000
                st.fade_inited = true
            end
            update_win0v(ctx, st)
            if st.bld_y ~= 0 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = math.max(0, st.fade_q - q(2))
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            ctx:set_win(1, 0, 255, 0, 255, 0x3110, 0)
            ctx:set_blend(0x3FFF, 0x1F, 16)
            st.phase = "choice_enter"
            return
        end

        -- Mode 0: Choice strip narrows + label slides in (TimeRecord_TaskSlideTitleIn)
        if st.phase == "choice_enter" then
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            local d1 = false
            if st.lbl0_x < q(120) then
                st.lbl0_x = math.min(q(120), st.lbl0_x + q(st.speed + 1))
                st.lbl0_y = q(80)
            end
            if st.lbl0_x == q(120) then d1 = true end

            local d2 = true
            if st.win_h > 0x1800 then
                st.win_h = math.max(0x1800, st.win_h - q(st.speed))
                st.win_y = (st.lbl0_y + q(st.boss_y_off)) - (st.win_h >> 1)
                update_win0v(ctx, st)
                d2 = false
            end
            if d1 and d2 then
                st.phase = "choice_idle"
            end
            return
        end

        -- Mode 0: Stage / Boss choice idle (TimeRecord_TaskModeSelect)
        if st.phase == "choice_idle" then
            if st.lbl0_x == q(120) then
                if st.is_boss ~= 0 then
                    local tgt = q(80 - st.boss_y_off)
                    if st.lbl0_y > tgt then
                        st.lbl0_y = math.max(tgt, st.lbl0_y - q(st.speed - 1))
                    end
                else
                    if st.lbl0_y < q(80) then
                        st.lbl0_y = math.min(q(80), st.lbl0_y + q(st.speed - 1))
                    end
                end
            end
            st.lbl1_x = st.lbl0_x
            st.lbl1_y = st.lbl0_y + q(32)

            if st.is_boss == 0 then
                st.ch_arr_y = st.ch_arr_y + 0x80
                if st.ch_arr_y > 0x2500 then st.ch_arr_y = 0x2000 end
            else
                st.ch_arr_y = st.ch_arr_y - 0x80
                if st.ch_arr_y < -0x0D00 then st.ch_arr_y = -0x0800 end
            end

            draw_label_stage(ctx, st)
            draw_label_boss(ctx, st)
            draw_choice_arrow(ctx, st)

            if sa3.input and sa3.input.pressed("b") then
                play_sfx(0x6B)
                st.fade_inited = false
                st.phase = "choice_exit"
                return
            elseif sa3.input and sa3.input.pressed("a") then
                play_sfx(0x6A)
                st.phase = "choice_confirm"
                return
            elseif sa3.input and sa3.input.pressed("up") and st.is_boss ~= 0 then
                st.boss_y_off = 0
                st.is_boss = 0
                st.ch_arr_y = 0x2000
                play_sfx(0x6C)
            elseif sa3.input and sa3.input.pressed("down") and st.is_boss == 0 then
                st.boss_y_off = 0x20
                st.is_boss = 1
                st.ch_arr_y = -0x0800
                play_sfx(0x6C)
            end
            return
        end

        -- Mode 0: Choice exit (TimeRecord_TaskCollapseTitle)
        if st.phase == "choice_exit" then
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            if st.lbl0_x > -q(50) then
                st.lbl0_x = math.max(-q(50), st.lbl0_x - q(st.speed + 1))
                st.lbl0_y = q(80 - st.boss_y_off)
            end
            st.lbl1_x = st.lbl0_x
            local d1 = (st.lbl1_x == -q(50))
            local d2 = true
            if st.win_h < 0xA000 then
                st.win_h = math.min(0xA000, st.win_h + q(st.speed))
                st.win_y = (st.lbl0_y + q(st.boss_y_off)) - (st.win_h >> 1)
                d2 = false
            end
            update_win0v(ctx, st)
            if d1 and d2 then
                st.fade_inited = false
                st.phase = "final_fade_out"
            end
            return
        end

        -- Mode 0: Choice confirm slide right (TimeRecord_TaskMoveTitle)
        if st.phase == "choice_confirm" then
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            local target_y = q(0x8C - st.boss_y_off)
            local done = false
            if st.lbl0_y < target_y then
                st.lbl0_y = math.min(target_y, st.lbl0_y + q(st.speed - 1))
                st.lbl0_x = q(120)
            else
                st.lbl0_y = target_y
                st.lbl0_x = st.lbl0_x + q(st.speed + 2)
                if st.lbl0_x >= q(280) then
                    st.lbl0_x = q(280)
                    done = true
                end
            end
            st.lbl1_x = st.lbl0_x
            st.lbl1_y = st.lbl0_y + q(32)
            st.win_y = st.lbl0_y + q(st.boss_y_off) - q(12)
            update_win0v(ctx, st)
            if done then
                st.fade_inited = false
                if st.is_boss ~= 0 then st.act = 3 else st.act = 0 end
                st.phase = "table_fade_in"
            end
            return
        end

        -- Records table fade-in (TimeRecord_TaskFadeInList)
        if st.phase == "table_fade_in" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 16)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                local winin = (st.mode_id == 1 or st.mode_id == 2) and 0x3530 or 0x3510
                ctx:set_win(0, 0, 255, qi(st.win_y), qi(st.win_y) + qi(st.win_h))
                ctx:set_win(1, 0, 255, 0, 255, winin, 0)
                st.bld_y = 16
                st.fade_q = 0x1000
                st.fade_inited = true
            end
            update_win0v(ctx, st)
            update_bg0_scroll(ctx, st)
            update_hblank_bg2(ctx, st)
            step_rank_slides(st)
            step_title_slide_in(st)
            draw_rank_times_and_chars(ctx, st)
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            if st.bld_y ~= 0 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q - q(1)
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            st.lbl0_x = -0x3200
            ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG1_ON)
            if st.is_boss ~= 0 then
                st.lbl0_y = st.lbl0_y + q(32)
            end
            st.act_lbl_x = st.lbl0_x + 0x2A00
            st.act_lbl_y = st.lbl0_y
            ctx:set_win(1, 0, 255, 0, 255, 0x3532, 0)
            st.bld_y = 16
            st.fade_q = q(16)
            st.zone_fade_state = 0
            ctx:set_blend(0x82, 0, 16)
            st.phase = "table_slide"
            return
        end

        -- Records table slide-in (TimeRecord_TaskSlideInRows)
        if st.phase == "table_slide" then
            update_bg0_scroll(ctx, st)
            update_hblank_bg2(ctx, st)
            local ranks_done = step_rank_slides(st)
            step_title_slide_in(st)
            draw_zone_digit(ctx, st)
            if st.is_boss == 0 then
                draw_label_stage(ctx, st)
                draw_label_act(ctx, st)
                draw_act_digit(ctx, st)
            else
                draw_label_stage(ctx, st)
                draw_label_boss(ctx, st)
            end
            draw_rank_times_and_chars(ctx, st)

            local all_done = false
            if st.zone_fade_state ~= 0 then
                step_zone_bg1_fade(ctx, st)
            elseif ranks_done then
                if st.bld_y ~= 0 then
                    st.fade_q = st.fade_q - q(1)
                    st.bld_y = qi(st.fade_q)
                end
                if st.bld_y <= 0 then
                    st.bld_y = 0
                    st.fade_q = 0
                    all_done = true
                end
                ctx:set_blend(0x82, 0, st.bld_y)
            end

            if all_done or (ranks_done and st.zone_fade_state == 0 and st.bld_y == 0) then
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG1_ON | DISPCNT_BG2_ON)
                ctx:set_blend(0x82, 0, 0)
                ctx:set_win(1, 0, 255, 0, 255, 0x3532, 0)
                ctx:bg_scroll(2, qi(st.rank_pos[1].x) + 15, 0)
                st.arr_l_x = 0x8400
                st.arr_l_y = st.lbl0_y
                st.arr_r_x = 0x7C00
                st.arr_r_y = st.lbl0_y
                st.phase = "table_idle"
            end
            return
        end

        -- Records table interactive browse (TimeRecord_TaskBrowse)
        if st.phase == "table_idle" then
            if st.lbl0_x > 0x7BFF and st.zone_fade_state ~= 0 then
                step_zone_bg1_fade(ctx, st)
            end

            -- Pulse side arrows twice per frame matching TimeRecord_TaskBrowse
            for _ = 1, 2 do
                st.arr_l_x = st.arr_l_x - 0x20
                if st.arr_l_x <= 0x7FFF then st.arr_l_x = 0x8400 end
                st.arr_r_x = st.arr_r_x + 0x20
                if st.arr_r_x > 0x8000 then st.arr_r_x = 0x7C00 end
            end

            update_bg0_scroll(ctx, st)
            if st.is_boss == 0 then
                draw_label_stage(ctx, st)
                draw_act_digit(ctx, st)
                draw_label_act(ctx, st)
            else
                draw_label_stage(ctx, st)
                draw_label_boss(ctx, st)
            end
            draw_side_arrows(ctx, st)
            draw_zone_digit(ctx, st)
            draw_rank_times_and_chars(ctx, st)

            -- Input handling (TimeRecord_HandleBrowseInput)
            if sa3.input and sa3.input.pressed("b") then
                play_sfx(0x6B)
                st.fade_inited = false
                if st.mode_id == 1 then
                    st.mode_id = 5
                    st.phase = "final_fade_out"
                elseif st.mode_id == 2 then
                    st.mode_id = 6
                    st.phase = "final_fade_out"
                elseif st.mode_id == 3 then
                    st.mode_id = 7
                    st.phase = "final_fade_out"
                elseif st.mode_id == 4 then
                    st.mode_id = 8
                    st.phase = "final_fade_out"
                else
                    if st.is_boss ~= 0 then
                        st.lbl0_x = st.lbl1_x
                        st.lbl0_y = st.lbl1_y - q(32)
                    end
                    st.phase = "table_back_fade"
                end
                return
            end

            if st.mode_id ~= 0 and sa3.input and sa3.input.pressed("a") then
                play_sfx(0x6A)
                st.fade_inited = false
                st.phase = "final_fade_out"
                return
            end

            local prev_z, prev_a = st.zone, st.act
            if sa3.input and (sa3.input.repeated("up") or sa3.input.repeated("down")) then
                if sa3.input.repeated("up") then
                    st.zone = (st.zone + 1 >= st.max_zones) and 0 or (st.zone + 1)
                else
                    st.zone = (st.zone <= 0) and (st.max_zones - 1) or (st.zone - 1)
                end
                if st.zone ~= prev_z then
                    play_sfx(0x6C)
                    st.zone_fade_state = 2
                    reset_rank_rows(st)
                    st.phase = "table_slide"
                    return
                end
            end

            if sa3.input and (sa3.input.repeated("left") or sa3.input.repeated("right")) then
                play_sfx(0x6C)
                if sa3.input.repeated("right") then
                    if st.is_boss == 0 then
                        st.act = st.act + 1
                        if st.act > 2 then
                            st.act = 0
                            st.zone = (st.zone + 1 >= st.max_zones) and 0 or (st.zone + 1)
                        end
                    else
                        st.act = 3
                        st.zone = (st.zone + 1 >= st.max_zones) and 0 or (st.zone + 1)
                    end
                else
                    if st.is_boss == 0 then
                        st.act = st.act - 1
                        if st.act < 0 then
                            st.act = 2
                            st.zone = (st.zone <= 0) and (st.max_zones - 1) or (st.zone - 1)
                        end
                    else
                        st.act = 3
                        st.zone = (st.zone <= 0) and (st.max_zones - 1) or (st.zone - 1)
                    end
                end
                if st.zone ~= prev_z or st.act ~= prev_a then
                    if st.zone ~= prev_z then
                        st.zone_fade_state = 2
                    end
                    reset_rank_rows(st)
                    st.phase = "table_slide"
                end
            end
            return
        end

        -- Mode 0: Fade back to Stage/Boss choice (TimeRecord_TaskFadeOutList)
        if st.phase == "table_back_fade" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 0)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                ctx:set_win(1, 0, 255, 0, 255, 0x3510, 0)
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            update_bg0_scroll(ctx, st)
            -- Slide label back toward center
            if st.lbl0_x > q(120) then
                st.lbl0_x = math.max(q(120), st.lbl0_x - q(st.speed + 7))
                st.lbl0_y = q(0x8C - st.boss_y_off)
            else
                st.lbl0_x = q(120)
                st.lbl0_y = math.max(q(80 - st.boss_y_off), st.lbl0_y - q(st.speed - 1))
            end
            st.lbl1_x = st.lbl0_x
            st.lbl1_y = st.lbl0_y + q(32)
            st.win_y = st.lbl0_y + q(st.boss_y_off) - q(12)
            update_win0v(ctx, st)

            if st.bld_y < 16 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            reset_rank_rows(st)
            st.zone = 0
            st.act = 0
            ctx:bg_scroll(1, 0, 128)
            st.phase = "table_back_slide"
            return
        end

        -- Mode 0: Finish returning label to choice idle (TimeRecord_TaskRestoreTitle)
        if st.phase == "table_back_slide" then
            if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            local done = false
            if st.lbl0_x > q(120) then
                st.lbl0_x = math.max(q(120), st.lbl0_x - q(st.speed + 7))
                st.lbl0_y = q(0x8C - st.boss_y_off)
            else
                st.lbl0_x = q(120)
                local tgt = q(80 - st.boss_y_off)
                st.lbl0_y = st.lbl0_y - q(st.speed - 1)
                if st.lbl0_y <= tgt then
                    st.lbl0_y = tgt
                    done = true
                end
            end
            st.lbl1_x = st.lbl0_x
            st.lbl1_y = st.lbl0_y + q(32)
            st.win_y = st.lbl0_y + q(st.boss_y_off) - q(12)
            update_win0v(ctx, st)
            if done then
                st.phase = "choice_idle"
            end
            return
        end

        -- Final fade-out & transition (TimeRecord_TaskExit)
        if st.phase == "final_fade_out" then
            if not st.fade_inited then
                ctx:set_blend(0x3FFF, 0, 0)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN_ALL)
                if st.mode_id == 0 then
                    ctx:set_win(0, 0, 255, 0, 255)
                    ctx:set_win(1, 0, 255, 0, 255, 0x3130, 0)
                else
                    ctx:set_win(1, 0, 255, 0, 255, 0x3532, 0)
                end
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end

            local m = st.mode_id
            if m == 1 or m == 3 or m == 5 or m == 7 then
                draw_label_stage(ctx, st)
                draw_act_digit(ctx, st)
                draw_label_act(ctx, st)
                draw_side_arrows(ctx, st)
                draw_zone_digit(ctx, st)
                draw_rank_times_and_chars(ctx, st)
            elseif m == 2 or m == 4 or m == 6 or m == 8 then
                draw_label_boss(ctx, st)
                draw_label_stage(ctx, st)
                draw_side_arrows(ctx, st)
                draw_zone_digit(ctx, st)
                draw_rank_times_and_chars(ctx, st)
            else
                if st.is_boss == 0 then draw_label_stage(ctx, st) else draw_label_boss(ctx, st) end
            end

            if st.bld_y < 16 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end

            ctx:clear_hblank_copy()
            if m == 1 or m == 3 then
                ctx:close("time_attack_stage", st.zone, st.act, false)
            elseif m == 2 or m == 4 then
                ctx:close("time_attack_stage", st.zone, 3, true)
            elseif m == 5 then
                ctx:close("character_select", CHARSEL_ENTRY_STORY_SOLO, PLAY_MODE_TIME_TRIAL)
            elseif m == 6 then
                ctx:close("character_select", CHARSEL_ENTRY_STORY_SOLO, PLAY_MODE_BOSS_TIME_TRIAL)
            elseif m == 7 or m == 8 then
                ctx:close("character_select", CHARSEL_ENTRY_TA_RESULTS)
            else
                ctx:close("options", 9)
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
