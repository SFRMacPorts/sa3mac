-- Act-Clear, Boss-Clear Banner, Time Attack, and MP Results screen in Lua.
-- Replaces the C drawing & state machines in src/game/stage_clear_results.c
-- (StageResults_Create, BossClearTally_Create, VsOutcomeText_Create) and reads each character's
-- ui.results_name via sa3.stage.results_state().

local ANIMATION_GOAL_RING = 948
local ANIMATION_MP_TXT_CHARS_AND_ACTS = 1430
local ANIMATION_TIME_RECORD_RANKS = 1431

local SFX_GOAL_RING_RESULT = 0x208

local DISPCNT_WIN0_ON = 0x2000
local DISPCNT_WIN1_ON = 0x4000

local PLAY_MODE_TIME_TRIAL = 3
local PLAY_MODE_BOSS_TIME_TRIAL = 4

local TIME_OFFSETS = { 84, 68, 58, 42, 26, 16, 0 }

-- MP result text animations by language (0=JP, 1=EN, 2=DE, 3=FR, 4=ES, 5=IT).
local MP_RESULT_ANIMS = {
    [0] = 1447,
    [1] = 1443,
    [2] = 1445,
    [3] = 1444,
    [4] = 1448,
    [5] = 1446,
}

local function resolve_team_size(params, rs)
    if params and (params.team_size == 1 or params.team_size == 2) then
        return params.team_size
    end
    if rs and (rs.team_size == 1 or rs.team_size == 2) then
        return rs.team_size
    end
    if sa3.stage and (sa3.stage.team_size == 1 or sa3.stage.team_size == 2) then
        return sa3.stage.team_size
    end
    if sa3.worlds and sa3.worlds.list and sa3.worlds.get then
        local stage_id = sa3.stage and sa3.stage.stage_id or nil
        local level = (rs and rs.level) or (sa3.stage and sa3.stage.level)
        local wids = sa3.worlds.list()
        for i = 1, #wids do
            local w = sa3.worlds.get(wids[i])
            if w then
                local function check_list(list)
                    if type(list) ~= "table" then return nil end
                    for j = 1, #list do
                        local a = list[j]
                        if (stage_id and a.stage_id == stage_id)
                            or (level and (a.level_id == level or a.level == level)) then
                            return a.team_size or w.team_size
                        end
                    end
                    return nil
                end
                local ts = check_list(w.acts) or check_list(w.boss_stages) or check_list(w.bonus_stages)
                if not ts and ((stage_id and w.hub_stage == stage_id)
                    or (level and (w.hub_level_id == level or w.hub_level == level))) then
                    ts = w.team_size
                end
                if ts == 1 or ts == 2 then
                    return ts
                end
            end
        end
    end
    if sa3.campaigns and sa3.campaigns.get_chapter then
        local ok, ch = pcall(sa3.campaigns.get_chapter)
        if ok and type(ch) == "table" and (ch.team_size == 1 or ch.team_size == 2) then
            return ch.team_size
        end
    end
    if sa3.characters and sa3.characters.list then
        local ok, ids = pcall(sa3.characters.list)
        if ok and type(ids) == "table" and #ids <= 1 then
            return 1
        end
    end
    return 2
end

local function draw_names(s)
    local y = s.names_y - 8
    s.spr_name1:draw(s.names_x + s.off1, y)
    if (s.team_size or 2) >= 2 and s.spr_amp and s.spr_name2 then
        s.spr_amp:draw(s.names_x + s.off_amp, y)
        s.spr_name2:draw(s.names_x + s.off2, y)
    end
end

local function draw_act(s)
    local oy = s.oy or 0
    s.spr_act0:draw(s.act_x, 28 + oy)
    s.spr_act1:draw(s.act_x + s.act_w, 28 + oy)
end

local function draw_time_label(s)
    local ox = s.ox or 0
    local oy = s.oy or 0
    s.spr_time_label:draw(52 + ox, 52 + oy)
end

local function draw_time_digits(s)
    local oy = s.oy or 0
    for i = 1, 7 do
        s.spr_time[i]:draw(s.time_x + TIME_OFFSETS[i], 52 + oy)
    end
end

local function draw_medal(s)
    s.spr_medal:draw(s.medal_x, s.medal_y)
    s.spr_sparkle:draw(s.medal_x, s.medal_y)
end

local function draw_ta_rank(s)
    if s.spr_ta_rank then
        s.spr_ta_rank:draw(104 + (s.ox or 0), 90 + (s.oy or 0))
    end
end

local function init_common_sprites(s, rs, is_boss_banner)
    local ox = s.ox or 0
    local oy = s.oy or 0
    local w1 = rs.p1_name_width
    local solo = (s.team_size == 1)
    if solo then
        s.off1 = -(w1 // 2)
        s.off_amp = 0
        s.off2 = 0
    else
        s.off1 = -w1 - 8
        s.off_amp = -8
        s.off2 = 8
    end
    s.time_x = math.max(0xE6 + ox, s.dw + 16)

    s.spr_name1 = sa3.ui.hud_sprite(rs.p1_name_anim, rs.p1_name_variant, {
        oam_flags = 0x80, x = s.names_x + s.off1, y = s.names_y - 8,
    })

    if not solo then
        local p2Anim = rs.p2_name_anim
        local p2Var = rs.p2_name_variant
        if (not is_boss_banner) and (rs.zone == 8) then
            p2Anim = ANIMATION_MP_TXT_CHARS_AND_ACTS
            p2Var = 0x1A
        end
        s.spr_amp = sa3.ui.hud_sprite(ANIMATION_MP_TXT_CHARS_AND_ACTS, 5, {
            oam_flags = 0x80, x = s.names_x + s.off_amp, y = s.names_y - 8,
        })
        s.spr_name2 = sa3.ui.hud_sprite(p2Anim, p2Var, {
            oam_flags = 0x80, x = s.names_x + s.off2, y = s.names_y - 8,
        })
    end

    local actVar = 10
    local actW = 0x3A
    if not is_boss_banner then
        if rs.zone == 7 then
            actVar = 9
            actW = 0x3A
        elseif rs.zone == 8 then
            actVar = 0x19
            actW = 0x39
        elseif rs.act >= 3 and rs.act <= 6 then
            actVar = rs.act + 3
            actW = 0x32
        else
            actVar = 10
            actW = 0x3A
        end
    end
    s.act_w = actW

    s.spr_act0 = sa3.ui.hud_sprite(ANIMATION_MP_TXT_CHARS_AND_ACTS, actVar, {
        oam_flags = 0x80, x = s.act_x, y = 28 + oy,
    })
    s.spr_act1 = sa3.ui.hud_sprite(ANIMATION_MP_TXT_CHARS_AND_ACTS, 0x17, {
        oam_flags = 0x80, x = s.act_x + actW, y = 28 + oy,
    })
    s.spr_time_label = sa3.ui.hud_sprite(ANIMATION_MP_TXT_CHARS_AND_ACTS, 0xB, {
        oam_flags = 0x80, x = 52 + ox, y = 52 + oy,
    })

    s.spr_time = {}
    for i = 1, 7 do
        s.spr_time[i] = sa3.ui.hud_sprite(ANIMATION_MP_TXT_CHARS_AND_ACTS, rs.time_variants[i], {
            oam_flags = 0x80, x = s.time_x + TIME_OFFSETS[i], y = 52 + oy,
        })
    end

    local medal = is_boss_banner and rs.medal_no_unk20 or rs.medal
    s.medal_x = s.dw // 2
    s.medal_y = -16
    s.spr_medal = sa3.ui.hud_sprite(ANIMATION_GOAL_RING, 5 + medal, {
        oam_flags = 0x80, x = s.medal_x, y = -16, speed = 0x40,
    })
    s.spr_sparkle = sa3.ui.hud_sprite(ANIMATION_GOAL_RING, 8, {
        oam_flags = 0x80, frame_flags = 0x40000, x = s.medal_x, y = -16,
    })

    if (not is_boss_banner)
        and (rs.game_mode == PLAY_MODE_TIME_TRIAL or rs.game_mode == PLAY_MODE_BOSS_TIME_TRIAL)
        and (rs.ta_rank < 5) then
        s.spr_ta_rank = sa3.ui.hud_sprite(ANIMATION_TIME_RECORD_RANKS, rs.ta_rank, {
            oam_flags = 0x40, x = 104 + ox, y = 90 + oy,
        })
    end
end

local function update_act_clear(ctx, s)
    local ph = s.phase
    local ox = s.ox or 0
    local oy = s.oy or 0
    local cx = 120 + ox
    local cy = 80 + oy

    if ph == "fade_in" then
        if s.fade:update() then
            s.win_l = 0
            s.win_t = 0
            s.win_r = s.dw
            s.win_b = s.dh
            sa3.ui.set_dispcnt_bits(DISPCNT_WIN1_ON, DISPCNT_WIN0_ON)
            sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b, 0, 0x1F)
            s.phase = "win_close_to_bar"
        end
    elseif ph == "win_close_to_bar" then
        local bar_t = 68 + oy
        local bar_b = 92 + oy
        s.win_t = math.min(bar_t, s.win_t + 4)
        s.win_b = math.max(bar_b, s.win_b - 4)
        sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b)
        if s.win_t >= bar_t and s.win_b <= bar_b then
            s.win_t = bar_t
            s.win_b = bar_b
            sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b, 0x3000, 0x1F)
            sa3.ui.set_bld(0, 0, 0)
            s.timer = 0
            s.phase = "names_enter"
        end
    elseif ph == "names_enter" then
        if s.names_x > cx then
            local step = math.max(12, (s.names_x - cx + 14) // 15)
            s.names_x = math.max(cx, s.names_x - step)
        else
            s.names_x = cx
        end
        draw_names(s)
        s.timer = s.timer + 1
        if s.timer >= 60 then
            s.timer = 0
            s.phase = "win_slide_up"
        end
    elseif ph == "win_slide_up" then
        s.win_t = s.win_t - 2
        s.win_b = s.win_b - 2
        s.names_y = s.names_y - 2
        sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b)
        draw_names(s)
        if s.win_t < (25 + oy) then
            s.names_x = s.names_x + s.off1
            s.off2 = s.off2 - s.off1
            s.off_amp = s.off_amp - s.off1
            s.off1 = 0
            s.phase = "names_align_left"
        end
    elseif ph == "names_align_left" then
        local target_nx = math.max(8, 8 + ox)
        if s.names_x > target_nx then
            s.names_x = math.max(target_nx, s.names_x - 8)
        else
            s.names_x = target_nx
        end
        draw_names(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            s.phase = "act_enter"
        end
    elseif ph == "act_enter" then
        local target_ax = 130 + ox
        if s.act_x > target_ax then
            local step = math.max(12, (s.act_x - target_ax + 9) // 10)
            s.act_x = math.max(target_ax, s.act_x - step)
        else
            s.act_x = target_ax
        end
        draw_names(s)
        draw_act(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            s.phase = "time_enter"
        end
    elseif ph == "time_enter" then
        local target_tx = 132 + ox
        if s.time_x > target_tx then
            local step = math.max(8, (s.time_x - target_tx + 12) // 13)
            s.time_x = math.max(target_tx, s.time_x - step)
            if s.time_x == target_tx then
                draw_time_label(s)
            end
        else
            s.time_x = target_tx
            draw_time_label(s)
        end
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            sa3.ui.play_sfx_id(SFX_GOAL_RING_RESULT)
            s.phase = "medal_drop"
        end
    elseif ph == "medal_drop" then
        if s.medal_y < cy then
            local step = (s.dh == 160) and 2 or math.max(2, (cy + 16 + 47) // 48)
            s.medal_y = math.min(cy, s.medal_y + step)
        else
            local spd = s.spr_medal:get_speed()
            if spd > 0x10 then
                s.medal_y = cy
                s.spr_medal:set_speed(spd - 2)
            else
                s.medal_y = cy
                s.spr_medal:set_speed(0x10)
                s.phase = "hold"
            end
        end
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        draw_time_label(s)
        draw_medal(s)
        draw_ta_rank(s)
    elseif ph == "hold" then
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        draw_time_label(s)
        draw_medal(s)
        draw_ta_rank(s)
        s.timer = s.timer + 1
        local limit = (s.level == 72) and 180 or 120
        if s.timer >= limit then
            s.phase = "win_close_out"
        end
    elseif ph == "win_close_out" then
        s.win_t = s.win_t + 4
        s.win_b = s.win_b - 4
        sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b)
        if s.win_t >= s.win_b then
            sa3.ui.set_win(1, s.win_l, s.win_t, s.win_r, s.win_b, 0x10, 0x1F)
            sa3.ui.set_bld(0, 0, 0)
            s.timer = 0
            s.fade:reset(0, 1, 0, 0x200, 0xBF, 0)
            s.phase = "fade_out"
        end
    elseif ph == "fade_out" then
        if s.fade:update() then
            s.phase = "finish"
        end
    elseif ph == "finish" then
        s.phase = "done"
        sa3.stage.results_finish("act_clear")
    end
end

local function update_boss_banner(ctx, s)
    local ph = s.phase
    local ox = s.ox or 0
    local oy = s.oy or 0
    local cx = 120 + ox
    local cy = 80 + oy

    if ph == "fade_in" then
        if sa3.ui.host_fade_update() then
            sa3.ui.set_dispcnt_bits(DISPCNT_WIN0_ON, DISPCNT_WIN1_ON)
            s.win_l = 0
            s.win_t = 0
            s.win_r = s.dw
            s.win_b = s.dh
            sa3.ui.set_win(0, s.win_l, s.win_t, s.win_r, s.win_b, 0x20, 0x1F)
            s.phase = "win_close_to_bar"
        end
    elseif ph == "win_close_to_bar" then
        local bar_t = 68 + oy
        local bar_b = 92 + oy
        s.win_t = math.min(bar_t, s.win_t + 4)
        s.win_b = math.max(bar_b, s.win_b - 4)
        sa3.ui.set_win(0, s.win_l, s.win_t, s.win_r, s.win_b)
        if s.win_t >= bar_t and s.win_b <= bar_b then
            s.win_t = bar_t
            s.win_b = bar_b
            sa3.ui.set_win(0, s.win_l, s.win_t, s.win_r, s.win_b, 0x10, 0x1F)
            sa3.ui.set_bld(0, 0, 0)
            s.phase = "names_enter"
        end
    elseif ph == "names_enter" then
        if s.names_x > cx then
            local step = math.max(12, (s.names_x - cx + 14) // 15)
            s.names_x = math.max(cx, s.names_x - step)
        else
            s.names_x = cx
        end
        draw_names(s)
        s.timer = s.timer + 1
        if s.timer >= 60 then
            s.timer = 0
            s.phase = "win_slide_up"
        end
    elseif ph == "win_slide_up" then
        s.win_t = s.win_t - 2
        s.win_b = s.win_b - 2
        s.names_y = s.names_y - 2
        draw_names(s)
        sa3.ui.set_win(0, s.win_l, s.win_t, s.win_r, s.win_b)
        if s.win_t <= (0x18 + oy) then
            s.names_x = s.names_x + s.off1
            s.off2 = s.off2 - s.off1
            s.off_amp = s.off_amp - s.off1
            s.off1 = 0
            s.phase = "names_align_left"
        end
    elseif ph == "names_align_left" then
        local target_nx = math.max(8, 8 + ox)
        if s.names_x > target_nx then
            s.names_x = math.max(target_nx, s.names_x - 8)
        else
            s.names_x = target_nx
        end
        draw_names(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            s.phase = "act_enter"
        end
    elseif ph == "act_enter" then
        local target_ax = 130 + ox
        if s.act_x > target_ax then
            local step = math.max(12, (s.act_x - target_ax + 9) // 10)
            s.act_x = math.max(target_ax, s.act_x - step)
        else
            s.act_x = target_ax
        end
        draw_names(s)
        draw_act(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            s.phase = "time_enter"
        end
    elseif ph == "time_enter" then
        local target_tx = 132 + ox
        if s.time_x > target_tx then
            local step = math.max(8, (s.time_x - target_tx + 12) // 13)
            s.time_x = math.max(target_tx, s.time_x - step)
            if s.time_x == target_tx then
                draw_time_label(s)
            end
        else
            s.time_x = target_tx
            draw_time_label(s)
        end
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        s.timer = s.timer + 1
        if s.timer >= 30 then
            s.timer = 0
            s.phase = "pre_medal"
        end
    elseif ph == "pre_medal" then
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        draw_time_label(s)
        s.timer = s.timer + 1
        if s.timer >= 60 then
            s.timer = 0
            sa3.ui.play_sfx_id(SFX_GOAL_RING_RESULT)
            s.phase = "medal_drop"
        end
    elseif ph == "medal_drop" then
        if s.medal_y < cy then
            local step = (s.dh == 160) and 2 or math.max(2, (cy + 16 + 47) // 48)
            s.medal_y = math.min(cy, s.medal_y + step)
        else
            local spd = s.spr_medal:get_speed()
            if spd > 0x10 then
                s.medal_y = cy
                s.spr_medal:set_speed(spd - 2)
            else
                if s.timer > 120 then
                    s.medal_y = cy
                    s.spr_medal:set_speed(0x10)
                    s.timer = 0
                    s.phase = "win_close_out"
                else
                    s.timer = s.timer + 1
                end
            end
        end
        draw_names(s)
        draw_act(s)
        draw_time_digits(s)
        draw_time_label(s)
        draw_medal(s)
    elseif ph == "win_close_out" then
        s.win_t = s.win_t + 2
        s.win_b = s.win_b - 2
        sa3.ui.set_win(0, s.win_l, s.win_t, s.win_r, s.win_b)
        if s.win_t >= s.win_b then
            sa3.ui.set_dispcnt_bits(0, DISPCNT_WIN0_ON)
            ctx:close()
        end
    end
end

local function update_mp_result(ctx, s)
    s.spr_mp_text:draw(s.cx, s.cy)
    if s.show_medal then
        s.spr_mp_medal:draw(s.cx, s.cy - 40)
    end
end

return {
    init = function(ctx, params)
        local hud_pass = (sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
        if hud_pass then sa3.ui.begin_hud_pass() end
        local mode = (params and params.mode) or "act_clear"
        local s = ctx.state
        s.mode = mode

        if mode == "mp_result" then
            local rs = sa3.stage.results_state()
            local lang = rs.language or 1
            local anim = MP_RESULT_ANIMS[lang] or MP_RESULT_ANIMS[1]
            local medal_index = (params and params.medal) or 0
            local text_index = (params and params.result_variant) or 0
            local show_medal = (params and params.show_medal) or 0
            s.cx = rs.display_width // 2
            s.cy = rs.display_height // 2
            s.show_medal = (show_medal ~= 0)
            s.spr_mp_text = sa3.ui.hud_sprite(anim, text_index, { oam_order = 2, x = s.cx, y = s.cy })
            s.spr_mp_medal = sa3.ui.hud_sprite(ANIMATION_GOAL_RING, 5 + medal_index, { oam_order = 2, x = s.cx, y = s.cy - 40 })
            if hud_pass then sa3.ui.end_hud_pass() end
            return
        end

        local is_boss = (mode == "boss_banner")
        local rs
        if is_boss and params and params.char1 ~= nil and params.char2 ~= nil then
            rs = sa3.stage.results_state(params.char1, params.char2)
        else
            rs = sa3.stage.results_state()
        end

        s.dw = rs.display_width
        s.dh = rs.display_height
        s.ox = (s.dw - 240) // 2
        s.oy = (s.dh - 160) // 2
        s.level = rs.level
        s.team_size = resolve_team_size(params, rs)
        s.timer = 0
        s.names_x = math.max(300 + s.ox, s.dw + 60)
        s.names_y = 80 + s.oy
        s.act_x = s.dw
        s.phase = "fade_in"

        init_common_sprites(s, rs, is_boss)

        if not is_boss then
            s.fade = sa3.ui.fade_new(1, 1, 0, 1024, 0xBF, 0)
            sa3.ui.set_bg_palette0(0x7FFF)
            sa3.stage.results_finish("set_hud_hidden", 1)
        end
        if hud_pass then sa3.ui.end_hud_pass() end
    end,

    update = function(ctx)
        local hud_pass = (sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
        if hud_pass then sa3.ui.begin_hud_pass() end
        local s = ctx.state
        if s.mode == "boss_banner" then
            update_boss_banner(ctx, s)
        elseif s.mode == "mp_result" then
            update_mp_result(ctx, s)
        else
            update_act_clear(ctx, s)
        end
        if hud_pass then sa3.ui.end_hud_pass() end
    end,
}
