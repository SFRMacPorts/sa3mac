-- Stage HUD screen (SP, Hub, Chao Playground, Co-op, and Multi-Pak MP).
-- Replaces the C drawing in src/game/sa3/stage/stage_ui.c with Lua content
-- on sa3.screens. Mods can tweak layout fields (such as ring_pos) with
-- sa3.screens.overwrite("hud", { ring_pos = { x = ..., y = ... } }).

local ANIM_856 = 856
local ANIM_857 = 857
local ANIM_ASCII = 1122
local ANIM_UI_CHARACTER_TYPE = 1420
local ANIM_UI_SPECIAL_KEY = 1422
local ANIM_TIME_LABEL = 0x58D
local ANIM_ZONEX_NAME = 1424
local ANIM_MP_START = 1515
local ANIM_MP_GOAL = 1514

local SE_TIME_WARNING = 0x8B

local GAME_MODE_TIME_ATTACK = 3
local GAME_MODE_BOSS_TIME_ATTACK = 4
local GAME_MODE_MP_STORY_COOP = 5
local GAME_MODE_MP_MULTI_PACK = 6

-- ASCII variants in ANIM_ASCII: '0'..'9' (16..25), '\'' (7), '"' (2)
local ASCII_VARIANTS = {
    [0] = 16, [1] = 17, [2] = 18, [3] = 19, [4] = 20,
    [5] = 21, [6] = 22, [7] = 23, [8] = 24, [9] = 25,
    [10] = 7, [11] = 2,
}

local WARN_OPTS = { colors = "hud.warning" }

local function resolve_team_size(params, hs)
    if params and (params.team_size == 1 or params.team_size == 2) then
        return params.team_size
    end
    if hs and (hs.team_size == 1 or hs.team_size == 2) then
        return hs.team_size
    end
    if sa3.stage and (sa3.stage.team_size == 1 or sa3.stage.team_size == 2) then
        return sa3.stage.team_size
    end
    if sa3.worlds and sa3.worlds.list and sa3.worlds.get then
        local stage_id = sa3.stage and sa3.stage.stage_id or nil
        local level = (hs and hs.level) or (sa3.stage and sa3.stage.level)
        local wids = sa3.worlds.list()
        for i = 1, #wids do
            local w = sa3.worlds.get(wids[i])
            if w then
                local function check_list(list)
                    if type(list) ~= "table" then return nil end
                    for j = 1, #list do
                        local a = list[j]
                        if (stage_id and a.stage_id == stage_id) or (level and a.level == level) then
                            return a.team_size or w.team_size
                        end
                    end
                    return nil
                end
                local ts = check_list(w.acts) or check_list(w.boss_stages) or check_list(w.bonus_stages)
                if not ts and ((stage_id and w.hub_stage == stage_id) or (level and w.hub_level == level)) then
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

local function make_digits()
    local digits = {}
    for i = 0, 11 do
        digits[i] = sa3.ui.hud_sprite(ANIM_ASCII, ASCII_VARIANTS[i], { oam_order = 6 })
    end
    return digits
end

local function reset_stage_sprites(s)
    for i = 0, 11 do
        s.digits[i]:reset()
    end
    s.p1_life:reset()
    if s.p2_life then
        s.p2_life:reset()
    end
    if s.sp_key then
        s.sp_key:reset()
    end
    if s.team_type then
        s.team_type:reset()
    end
    s.time_label:reset()
    if s.zone_name then
        s.zone_name:reset()
    end
end

local function reset_mp_sprites(s)
    for i = 0, 11 do
        s.digits[i]:reset()
    end
    for i = 1, 4 do
        s.mp_life[i]:reset()
    end
    s.mp_arrow_partner:reset()
    s.mp_arrow_other:reset()
    if s.team_type then
        s.team_type:reset()
    end
    s.mp_start:reset()
    s.mp_goal:reset()
end

local function get_ring_pos(ctx)
    local rp = ctx.config and ctx.config.ring_pos
    if type(rp) == "table" then
        local x = rp.x or rp[1] or 48
        local y = rp.y or rp[2] or 18
        return x, y
    end
    return 48, 18
end

local function draw_digit(spr, x, y, warn)
    if warn then
        spr:draw(x, y, WARN_OPTS)
    else
        spr:draw(x, y)
    end
end

local function draw_stage_hud(ctx, s, hs)
    sa3.ui.begin_hud_pass()

    local baseY = s.unk0
    local sp4 = hs.flag_sp_key
    local dw = hs.display_width
    local dh = hs.display_height
    local cx = dw // 2
    local zone = hs.zone
    local act = hs.act
    local mode = hs.game_mode
    local digits = s.digits

    if ((act > 2) and (zone <= 6)) or (zone == 7) or (zone == 8) then
        local warn = false
        if hs.unk2 == 0 then
            if (hs.level_timer >= 32400) and ((hs.timer & 0x10) ~= 0) then
                warn = true
            end
            if (hs.level_timer > 34799) and (hs.timer_rem_frames == 0) then
                sa3.ui.play_sfx_id(SE_TIME_WARNING)
            end
        end

        -- Timer layout: TIME M'SS"FF
        draw_digit(digits[hs.timer_cs_tens], cx + 24, 18 - baseY, warn)
        draw_digit(digits[hs.timer_cs_ones], cx + 32, 18 - baseY, warn)
        digits[11]:draw(cx + 17, 17 - baseY)
        draw_digit(digits[hs.timer_secs_tens], cx + 2, 18 - baseY, warn)
        draw_digit(digits[hs.timer_secs_ones], cx + 10, 18 - baseY, warn)
        digits[10]:draw(cx - 3, 17 - baseY)
        draw_digit(digits[hs.timer_mins], cx - 10, 18 - baseY, warn)
        s.time_label:draw(cx - 32, 7 - baseY)

        -- Ring counter (overridable via ctx.config.ring_pos)
        local rings = hs.rings
        if rings < 0 then
            rings = 0
        elseif rings > 999 then
            rings = 999
        end
        local r100 = rings // 100
        local rem = rings - r100 * 100
        local r10 = rem // 10
        local r1 = rem - r10 * 10
        local ringWarn = (hs.rings == 0) and ((hs.timer & 0x10) ~= 0)
        local rx, ry = get_ring_pos(ctx)

        draw_digit(digits[r100], rx - 8, ry - baseY, ringWarn)
        draw_digit(digits[r10], rx, ry - baseY, ringWarn)
        draw_digit(digits[r1], rx + 8, ry - baseY, ringWarn)
    else
        if mode ~= GAME_MODE_MP_STORY_COOP then
            sp4 = 1
            digits[hs.special_keys]:draw(36 - baseY * 2, 40)
        else
            sp4 = 0
        end

        if s.zone_name and (act < 3) and (zone < 7) then
            s.zone_name:draw(dw - 128, baseY + dh - 16)
        end

        if s.is_chao_overview then
            local chaoXOffset = (dw - 240) // 2
            s.chao_zone:draw(chaoXOffset + 160, 40)
            s.chao_count:draw(chaoXOffset + 180, 58)
            if hs.emerald_collected then
                s.chao_emerald:draw(chaoXOffset + 208, 58)
            end
        end
    end

    -- Lives counter (hidden in Time Attack and Boss Time Attack)
    if (mode ~= GAME_MODE_TIME_ATTACK) and (mode ~= GAME_MODE_BOSS_TIME_ATTACK) then
        local lives = hs.lives
        if lives < 0 then
            lives = 0
        elseif lives > 9 then
            lives = 9
        end
        digits[lives]:draw(36, baseY + dh - 4)
    end

    -- Player & partner life icons (partner icon & team badge hidden in solo team_size == 1)
    s.p1_life:draw(5, baseY + dh - 19)
    if (s.team_size or 2) >= 2 and s.p2_life then
        s.p2_life:draw(15, baseY + dh - 19)
    end

    -- Team type badge (hidden in solo mode)
    if (s.team_size or 2) >= 2 and s.team_type then
        s.team_type:draw(8 - baseY * 2, 0)
    end

    -- Special key icon
    if (sp4 ~= 0) and s.sp_key then
        s.sp_key:draw(11 - baseY * 2, 24)
    end

    sa3.ui.end_hud_pass()
end

local function draw_mp_hud(ctx, s, hs)
    sa3.ui.begin_hud_pass()

    local baseY = s.unk0
    local dw = hs.display_width
    local dh = hs.display_height
    local cx = dw // 2
    local digits = s.digits
    local yRow = 18 - baseY

    local warn = (hs.level_timer > 32400) and ((hs.timer & 0x10) ~= 0)
    if (hs.level_timer > 0x87EF) and (hs.timer_rem_frames == 0) then
        sa3.ui.play_sfx_id(SE_TIME_WARNING)
    end

    draw_digit(digits[hs.timer_cs_tens], cx + 24, yRow, warn)
    draw_digit(digits[hs.timer_cs_ones], cx + 32, yRow, warn)
    digits[11]:draw(cx + 17, 17 - baseY)
    draw_digit(digits[hs.timer_secs_tens], cx + 2, yRow, warn)
    draw_digit(digits[hs.timer_secs_ones], cx + 10, yRow, warn)
    digits[10]:draw(cx - 3, 17 - baseY)
    draw_digit(digits[hs.timer_mins], cx - 10, yRow, warn)

    local rings = hs.rings
    if rings < 0 then
        rings = 0
    elseif rings > 999 then
        rings = 999
    end
    local r100 = rings // 100
    local rem = rings - r100 * 100
    local r10 = rem // 10
    local r1 = rem - r10 * 10
    local ringWarn = (hs.rings == 0) and ((hs.timer & 0x10) ~= 0)
    local rx, ry = get_ring_pos(ctx)

    draw_digit(digits[r100], rx - 8, ry - baseY, ringWarn)
    draw_digit(digits[r10], rx, ry - baseY, ringWarn)
    draw_digit(digits[r1], rx + 8, ry - baseY, ringWarn)

    local mpPlayers = hs.mp_players
    if mpPlayers then
        for i = 1, 4 do
            local mp = mpPlayers[i]
            if mp then
                if mp.show_bar then
                    s.mp_life[i]:draw(mp.bar_x, baseY + dh - 19)
                end
                if mp.show_arrow then
                    local arrow = mp.is_partner and s.mp_arrow_partner or s.mp_arrow_other
                    local wantVar = mp.is_partner and mp.indicator_variant or (mp.indicator_variant + 1)
                    if s.mp_arrow_anim[mp.is_partner] ~= mp.indicator_anim
                        or s.mp_arrow_var[mp.is_partner] ~= wantVar then
                        arrow:set(mp.indicator_anim, wantVar)
                        s.mp_arrow_anim[mp.is_partner] = mp.indicator_anim
                        s.mp_arrow_var[mp.is_partner] = wantVar
                    end
                    arrow:draw(mp.arrow_x, mp.arrow_y, {
                        rotation = mp.arrow_rot,
                        scale_x = 256,
                        scale_y = 256,
                        affine = true,
                    })
                end
            end
        end
    end

    if s.team_type then
        s.team_type:draw(8 - baseY * 2, 0)
    end
    s.mp_start:draw(8 - baseY * 2, dh - 6)
    s.mp_goal:draw(baseY * 2 + (dw - 8), dh - 10)

    sa3.ui.end_hud_pass()
end

return {
    -- Overridable layout fields (e.g. sa3.screens.overwrite("hud", { ring_pos = { x = 120, y = 40 } })).
    ring_pos = { x = 48, y = 18 },

    init = function(ctx, params)
        local hs = sa3.stage.hud_state()
        local s = ctx.state
        s.unk0 = 16
        s.phase = "enter"
        s.is_mp = (params and params.mode == "mp") or (hs.game_mode == GAME_MODE_MP_MULTI_PACK)
        s.team_size = resolve_team_size(params, hs)
        s.digits = make_digits()

        if s.is_mp then
            s.mp_life = {}
            local mpPlayers = hs.mp_players
            for i = 1, 4 do
                local mp = mpPlayers and mpPlayers[i]
                local anim = mp and mp.life_anim or 1423
                local var = mp and mp.life_variant or 0
                local spr = sa3.ui.hud_sprite(anim, var, { oam_order = 5 })
                spr:update()
                s.mp_life[i] = spr
            end

            local indAnim = (mpPlayers and mpPlayers[1] and mpPlayers[1].indicator_anim) or 1425
            local indVar = (mpPlayers and mpPlayers[1] and mpPlayers[1].indicator_variant) or 0
            s.mp_arrow_partner = sa3.ui.hud_sprite(indAnim, indVar, { oam_order = 5, frame_flags = 0x40000 })
            s.mp_arrow_partner:update()
            s.mp_arrow_other = sa3.ui.hud_sprite(indAnim, indVar + 1, { oam_flags = 0x180, frame_flags = 0x40000 })
            s.mp_arrow_other:update()
            s.mp_arrow_anim = { [true] = indAnim, [false] = indAnim }
            s.mp_arrow_var = { [true] = indVar, [false] = indVar + 1 }

            if hs.team_type_variant >= 0 then
                s.team_type = sa3.ui.hud_sprite(ANIM_UI_CHARACTER_TYPE, hs.team_type_variant, { oam_flags = 0x180 })
                s.team_type:update()
            end

            s.mp_start = sa3.ui.hud_sprite(ANIM_MP_START, 0, { oam_flags = 0x180 })
            s.mp_start:update()
            s.mp_goal = sa3.ui.hud_sprite(ANIM_MP_GOAL, 0, { oam_flags = 0x180 })
            s.mp_goal:update()
        else
            s.p1_life = sa3.ui.hud_sprite(hs.p1_life_anim, hs.p1_life_variant, { oam_order = 5 })
            s.p1_life:update()

            if s.team_size >= 2 then
                s.p2_life = sa3.ui.hud_sprite(hs.p2_life_anim, hs.p2_life_variant, { oam_flags = 0x180 })
                s.p2_life:update()
            end

            if hs.game_mode ~= GAME_MODE_MP_STORY_COOP then
                s.sp_key = sa3.ui.hud_sprite(ANIM_UI_SPECIAL_KEY, 0, { oam_flags = 0x180 })
                s.sp_key:update()
            end

            if s.team_size >= 2 and hs.team_type_variant >= 0 then
                s.team_type = sa3.ui.hud_sprite(ANIM_UI_CHARACTER_TYPE, hs.team_type_variant, { oam_flags = 0x180 })
                s.team_type:update()
            end

            s.time_label = sa3.ui.hud_sprite(ANIM_TIME_LABEL, 0, { oam_flags = 0x180 })
            s.time_label:update()

            if (hs.act < 3) and (hs.zone < 7) then
                s.zone_name = sa3.ui.hud_sprite(ANIM_ZONEX_NAME, hs.zone, { oam_flags = 0x180 })
                s.zone_name:update()
            end

            s.is_chao_overview = (hs.level == 11)
            if s.is_chao_overview then
                local zone = hs.zone
                if zone < 0 then
                    zone = 0
                elseif zone > 6 then
                    zone = 6
                end
                s.chao_zone = sa3.ui.hud_sprite(ANIM_857, zone, { oam_order = 3, x = 160, y = 40 })
                s.chao_zone:update()
                s.chao_count = sa3.ui.hud_sprite(ANIM_857, 7 + hs.chao_count, { oam_order = 3, x = 180, y = 58 })
                s.chao_count:update()
                s.chao_emerald = sa3.ui.hud_sprite(ANIM_856, zone, { oam_order = 3, x = 208, y = 58 })
                s.chao_emerald:update()
            end
        end
    end,

    update = function(ctx)
        local s = ctx.state
        local hs = sa3.stage.hud_state()

        if s.phase == "enter" then
            s.unk0 = s.unk0 - 1
            if s.unk0 == 0 then
                s.phase = "idle"
            end
            if s.is_mp then
                draw_mp_hud(ctx, s, hs)
            else
                draw_stage_hud(ctx, s, hs)
            end
        elseif s.phase == "idle" then
            if s.is_mp then
                draw_mp_hud(ctx, s, hs)
            else
                draw_stage_hud(ctx, s, hs)
            end
            if hs.unk85 ~= 0 then
                s.phase = "exit"
            end
        elseif s.phase == "exit" then
            if s.unk0 < 16 then
                s.unk0 = s.unk0 + 1
                if s.is_mp then
                    draw_mp_hud(ctx, s, hs)
                else
                    draw_stage_hud(ctx, s, hs)
                end
            end
            if hs.unk85 == 0 then
                if s.is_mp then
                    reset_mp_sprites(s)
                else
                    reset_stage_sprites(s)
                end
                s.phase = "enter"
            end
        end
    end,
}
