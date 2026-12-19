-- Title Screen & Demo Playback (`title`).
-- Registered in sa3.screens as "title" (auto-loaded from screens/title.lua).
-- Matches GBA src/game/sa3/title_screen.c (and /tmp/sa3_decomp_ref/src/game/sa3/title_screen.c) 1:1:
--   - Exact BG0/BG1/BG2 tilemaps, registers, WIN0/WININ masks, and blend curves
--   - Full fadein intro sequence: BG1 fade from white -> BG2 "3" emblem affine zoom & alpha blend ->
--     10-frame impact shake -> white flash -> final logo -> announcer voice -> Press Start idle
--   - Exact Press Start blink timing, 25-frame rapid blink on START, black fade -> Main Menu (0, 1)
--   - 600-frame (10s) idle timeout -> Game_StartDemo()
--   - Preserves mod extensibility (`menu_entries`, `demo_delay_frames`, `next_screen`, `on_demo`, `music`, etc.)

local DISPLAY_CENTER_X = 120

-- GBA register constants matching src/game/sa3/title_screen.c
local DISPCNT_TITLE = 0x1741 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | BG2_ON | OBJ_ON
local DISPCNT_WIN0  = 0x2000
local DISPCNT_BG1   = 0x0200
local DISPCNT_BG2   = 0x0400

local BGCNT_BG0 = 0x1783 -- SCREENBASE(23) | CHARBASE(0) | 256COLOR | PRIORITY(3)
local BGCNT_BG1 = 0x1F8A -- SCREENBASE(31) | CHARBASE(2) | 256COLOR | PRIORITY(2)
local BGCNT_BG2 = 0x5D8D -- SCREENBASE(29) | CHARBASE(3) | AFF256x256 | 256COLOR | 0xD | PRIORITY(1)

-- kTitleScreenTilemapIds[8]: JP (293, 294, 295) / non-JP (296, 297, 298)
local TM_TITLE_SKY     = 292
local TM_LOGO_JP_INTRO = 293
local TM_LOGO_JP_3     = 294
local TM_LOGO_JP_FINAL = 295
local TM_LOGO_EN_INTRO = 296
local TM_LOGO_EN_3     = 297
local TM_LOGO_EN_FINAL = 298

-- kTitleScreenAlphaRamp[17]: BLDALPHA ramp during BG2 "3" emblem slam-in
local ALPHA_TABLE = {
    0x1F00, 0x0F01, 0x0E02, 0x0D03, 0x0C04, 0x0B05, 0x0B06, 0x0A07,
    0x0908, 0x0809, 0x060A, 0x050B, 0x040C, 0x030D, 0x020E, 0x010F,
    0x001F,
}

-- kTitleScreenShakeOffsetX[10] / kTitleScreenShakeOffsetY[10]: 10-frame impact shake offsets
local SHAKE_X = { 3, -2, 1, -1, 2, -2, 1, -3, 3, 0 }
local SHAKE_Y = { -1, 2, 3, -3, 1, -2, -1, 3, -2, 0 }

-- kConnectionStatusPressStartTileLoads[6]: Press Start sprite per language (0=JP..5=IT)
local PRESS_START_ANIM = {
    [0] = 1007,
    [1] = 1009,
    [2] = 1010,
    [3] = 1011,
    [4] = 1012,
    [5] = 1013,
}

-- kTitleScreenFooterTile: Copyright sprite
local ANIMATION_COPYRIGHT = 1008

-- Main menu button anims (used only when a mod supplies custom menu_entries)
local MM_ANIM_BY_LANG = {
    [0] = 1014,
    [1] = 1018,
    [2] = 1019,
    [3] = 1020,
    [4] = 1021,
    [5] = 1022,
}

local VOICE_ANNOUNCER_SA3 = 0x1F4

local function get_language()
    local lang = 1
    if sa3.save then
        if type(sa3.save.get_language) == "function" then
            local ok, v = pcall(sa3.save.get_language)
            if ok and type(v) == "number" then lang = v end
        elseif tonumber(sa3.save.language) then
            lang = tonumber(sa3.save.language)
        end
    end
    if lang < 0 or lang > 5 then lang = 1 end
    return lang
end

local function play_cue(cue)
    if type(cue) == "string" and cue ~= "" and sa3.audio and sa3.audio.play then
        pcall(sa3.audio.play, cue)
    end
end

local function play_music(cue)
    if type(cue) == "string" and cue ~= "" and sa3.audio and sa3.audio.music and sa3.audio.music.play then
        pcall(sa3.audio.music.play, cue)
    end
end

local function play_announcer()
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(VOICE_ANNOUNCER_SA3)
    else
        play_cue("voice.announcer.sonic_advance_3")
    end
end

local function input_up()
    return sa3.input and (sa3.input.pressed("up") or sa3.input.repeated("up") or sa3.input.action_pressed("up"))
end

local function input_down()
    return sa3.input and (sa3.input.pressed("down") or sa3.input.repeated("down") or sa3.input.action_pressed("down"))
end

local function input_start()
    return sa3.input and (sa3.input.pressed("start") or sa3.input.action_pressed("start"))
end

local function input_confirm()
    return sa3.input and (sa3.input.pressed("a") or sa3.input.pressed("start")
        or sa3.input.action_pressed("confirm") or sa3.input.action_pressed("start"))
end

local function open_or_fallback(ctx, screen_id, params)
    local opened = false
    if type(screen_id) == "string" and screen_id ~= "" and sa3.screens and sa3.screens.open then
        local ok, res = pcall(sa3.screens.open, screen_id, params or {})
        opened = ok and (res == true)
    end
    if opened then
        ctx:close()
    else
        ctx:close("main_menu", 0, 1)
    end
end

local function update_bg2_emblem(ctx, q_logo_scale, dx, dy)
    local scale = q_logo_scale >> 8
    ctx:bg_set_affine_gba(2, 0, scale, scale, 0x20, 0x28, 0xB4 + (dx or 0), 0x30 + (dy or 0))
end

local function draw_copyright(ctx)
    ctx:draw_gba_sprite(ANIMATION_COPYRIGHT, 0, 0, 130, {
        oam_flags = 0,
        frame_flags = 0x1000,
        key = "copyright",
    })
end

local function draw_press_start(ctx, lang)
    local anim = PRESS_START_ANIM[lang] or 1009
    ctx:draw_gba_sprite(anim, 0, DISPLAY_CENTER_X, 100, {
        oam_flags = 0,
        frame_flags = 0x1000,
        key = "press_start",
    })
end

return {
    music = "mus.title_screen",
    confirm_sfx = "se.select",
    cursor_sfx = "se.dpad_select",
    demo_delay_frames = 600, -- TIME(0, 10) matching title_screen.c:515
    next_screen = "main_menu",
    -- Optional quick-menu entries (nil = classic PRESS START -> main_menu;
    -- mods may overwrite with a list of { id, label, screen, params, on_select }).
    menu_entries = nil,

    init = function(ctx, params)
        local cfg = ctx.config or {}
        local p = params or {}
        local lang = get_language()
        local is_jp = (lang == 0)

        local fade_mode = tonumber(p.mode_id)
        if fade_mode == nil then
            if p.mode == "fadein" then
                fade_mode = 2
            elseif p.mode == "default" then
                fade_mode = 0
            else
                fade_mode = 1
            end
        end

        local init_bld_cnt = (fade_mode == 1) and 0x3FFF or 0x3FBF
        local q_fade_speed = (fade_mode == 2) and 0x40 or 0x100

        ctx.state = {
            phase = (fade_mode == 2) and "fade_in" or "fadeless_setup",
            fade_kind = fade_mode,
            q_fade_speed = q_fade_speed,
            shake_index = 0,
            idle_timer = 0,
            hold_timer = 0,
            q_fade_y = 0,
            q_alpha_index = 0,
            blink_timer = 0x1E,
            q_logo_scale = 0,
            bld_cnt = init_bld_cnt,
            bld_alpha = 0,
            bld_y = 0x0F,
            winin = 0,
            cursor = 1,
            frame = 0,
            pending_action = nil,
            lang = lang,
            params = p,
        }

        -- Set up exact GBA Title Screen backgrounds (title_screen.c: TitleScreen_InitBackgrounds)
        ctx:set_dispcnt(DISPCNT_TITLE)

        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_TITLE_SKY, 0x0000, 0xB800, 4, 30, 20)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, -20, -8)
        ctx:bg_load_tilemap(1, is_jp and TM_LOGO_JP_INTRO or TM_LOGO_EN_INTRO, 0x8000, 0xF800, 5, 25, 10)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(2, 0, 0)
        ctx:bg_load_tilemap(2, is_jp and TM_LOGO_JP_3 or TM_LOGO_EN_3, 0xC000, 0xE800, 6, 8, 10)

        ctx:set_blend(init_bld_cnt, 0, 0x0F)
        play_music(cfg.music or "mus.title_screen")
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        if st == nil then return end
        st.frame = st.frame + 1

        local lang = get_language()
        st.lang = lang
        local is_jp = (lang == 0)

        if st.phase == "fade_in" then
            -- TitleScreen_TaskMainWithFade (title_screen.c:255)
            ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0)
            st.winin = 0x22
            ctx:set_win(0, 0, 240, 0, 160, 0x22, 0)

            if st.fade_kind == 0 or st.fade_kind == 2 then
                st.bld_cnt = 0x3FBF
                st.bld_y = 0x10
                st.fade_kind = 3
                st.q_fade_y = 0x1000
                st.q_logo_scale = 0x40000
            elseif st.fade_kind == 1 then
                st.bld_cnt = 0x3FFF
                st.bld_y = 0x10
                st.fade_kind = 3
                st.q_fade_y = 0x1000
                st.q_logo_scale = 0x40000
            end
            update_bg2_emblem(ctx, st.q_logo_scale, 0, 0)

            if st.bld_y ~= 0 then
                st.bld_y = (st.q_fade_y >> 8) & 0xFFFF
                st.q_fade_y = (st.q_fade_y - st.q_fade_speed) & 0xFFFF
                ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)

                if input_start() then
                    st.bld_y = 0
                    st.q_fade_speed = 0x100
                    ctx:set_blend(st.bld_cnt, st.bld_alpha, 0)
                    st.phase = "fadeless_setup"
                end
            else
                ctx:set_blend(st.bld_cnt, st.bld_alpha, 0)
                if st.q_fade_speed > 0xFF then
                    st.phase = "idle"
                else
                    st.winin = 0x26
                    ctx:set_win(0, 0, 240, 0, 160, 0x26, 0)
                    st.bld_cnt = 0x2244
                    st.q_alpha_index = 0
                    st.bld_alpha = ALPHA_TABLE[1]
                    ctx:set_blend(st.bld_cnt, st.bld_alpha, 0)
                    st.phase = "emblem_zoom"
                end
            end

        elseif st.phase == "emblem_zoom" then
            -- TitleScreen_TaskLogoZoom (title_screen.c:347)
            local done_cnt = 0
            st.q_logo_scale = st.q_logo_scale - 0x2000
            if st.q_logo_scale < 0x10000 then
                st.q_logo_scale = 0x10000
                done_cnt = 1
            end
            if (st.q_alpha_index >> 8) > 0x0F then
                st.q_alpha_index = 0x1000
                done_cnt = done_cnt + 1
            else
                st.q_alpha_index = st.q_alpha_index + 0x100
                if (st.q_alpha_index >> 8) > 0x10 then
                    st.q_alpha_index = 0x1000
                    done_cnt = done_cnt + 1
                end
            end
            st.bld_alpha = ALPHA_TABLE[(st.q_alpha_index >> 8) + 1] or ALPHA_TABLE[17]
            ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)
            update_bg2_emblem(ctx, st.q_logo_scale, 0, 0)
            if done_cnt > 1 then
                st.shake_index = 0
                st.phase = "shake"
            end

        elseif st.phase == "shake" then
            -- TitleScreen_TaskLogoShake (title_screen.c:380)
            local dx = SHAKE_X[st.shake_index + 1] or 0
            local dy = SHAKE_Y[st.shake_index + 1] or 0
            ctx:bg_scroll(1, -20 - dx, -8 - dy)
            update_bg2_emblem(ctx, st.q_logo_scale, dx, dy)
            st.shake_index = st.shake_index + 1
            if st.shake_index > 9 then
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0)
                st.winin = st.winin | 0x26
                ctx:set_win(0, 0, 240, 0, 160, st.winin, 0)
                st.bld_cnt = 0x3FBF
                st.bld_y = 0
                st.fade_kind = 3
                st.q_fade_y = 0
                st.q_fade_speed = 0x200
                ctx:set_blend(st.bld_cnt, st.bld_alpha, 0)
                st.phase = "flash_white"
            end

        elseif st.phase == "flash_white" then
            -- TitleScreen_TaskFlashToWhite (title_screen.c:406)
            update_bg2_emblem(ctx, st.q_logo_scale, 0, 0)
            if st.bld_y <= 0x0E then
                st.bld_y = (st.q_fade_y >> 8) & 0xFFFF
                st.q_fade_y = (st.q_fade_y + st.q_fade_speed) & 0xFFFF
                ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)
                return
            end
            st.bld_y = 0x0F
            st.q_fade_y = 0xF00
            st.winin = st.winin | 0x33
            ctx:set_win(0, 0, 240, 0, 160, st.winin, 0)
            ctx:set_blend(st.bld_cnt, st.bld_alpha, 0x0F)
            st.phase = "fadeless_setup"

        elseif st.phase == "fadeless_setup" then
            -- TitleScreen_TaskMainFadeless (title_screen.c:421)
            local dc = (ctx:get_dispcnt() & (~DISPCNT_BG2)) | DISPCNT_BG1 | DISPCNT_WIN0
            ctx:set_dispcnt(dc)
            ctx:set_bgcnt(1, BGCNT_BG1)
            ctx:bg_scroll(1, -20, -8)
            ctx:bg_load_tilemap(1, is_jp and TM_LOGO_JP_FINAL or TM_LOGO_EN_FINAL, 0x8000, 0xF800, 5, 25, 10)

            st.winin = st.winin | 0x26 | 0x33
            ctx:set_win(0, 0, 240, 0, 160, st.winin, 0)
            st.bld_cnt = 0x3FBF
            st.bld_y = 0x0F
            st.q_fade_y = 0xF00
            ctx:set_blend(st.bld_cnt, st.bld_alpha, 0x0F)
            st.phase = "announcer_fade"

        elseif st.phase == "announcer_fade" then
            -- TitleScreen_TaskAnnouncer (title_screen.c:461)
            if st.q_fade_speed > 0xFF then
                draw_copyright(ctx)
            end
            if st.bld_y == 0 then
                st.hold_timer = 0x3C
                st.fade_kind = 0
                st.phase = "announcer_hold"
                play_announcer()
                return
            end
            st.bld_y = (st.q_fade_y >> 8) & 0xFFFF
            st.q_fade_y = (st.q_fade_y - st.q_fade_speed) & 0xFFFF
            if st.q_fade_y > 0xF00 then
                st.q_fade_y = 0
            end
            ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)
            if input_start() then
                st.hold_timer = 0x3C
                st.fade_kind = 0
                st.phase = "announcer_hold"
            end

        elseif st.phase == "announcer_hold" then
            -- TitleScreen_TaskHoldAfterAnnouncer (title_screen.c:329)
            draw_copyright(ctx)
            if st.fade_kind == 0 and st.bld_y ~= 0 then
                st.bld_y = (st.q_fade_y >> 8) & 0xFFFF
                st.q_fade_y = (st.q_fade_y - 0x100) & 0xFFFF
                ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)
            end
            if st.hold_timer ~= 0 then
                st.hold_timer = st.hold_timer - 1
                return
            end
            st.phase = "idle"

        elseif st.phase == "idle" then
            -- TitleScreen_TaskWaitForStart (title_screen.c:491)
            draw_copyright(ctx)
            local entries = cfg.menu_entries
            if type(entries) == "table" and #entries > 0 then
                -- Mod custom quick-menu entries on title screen
                if input_up() then
                    st.cursor = ((st.cursor - 2) % #entries) + 1
                    st.idle_timer = 0
                    play_cue(cfg.cursor_sfx or "se.dpad_select")
                elseif input_down() then
                    st.cursor = (st.cursor % #entries) + 1
                    st.idle_timer = 0
                    play_cue(cfg.cursor_sfx or "se.dpad_select")
                elseif input_confirm() then
                    play_cue(cfg.confirm_sfx or "se.select")
                    st.pending_action = entries[st.cursor]
                    st.fade_kind = 0
                    st.phase = "fade_out"
                    return
                end
                local mm_anim = MM_ANIM_BY_LANG[lang] or 1018
                for i = 1, math.min(#entries, 4) do
                    local sel = (i == st.cursor)
                    local y = 96 + (i - 1) * 14
                    local base_var = (i - 1) * 2
                    ctx:draw_gba_sprite(mm_anim, base_var, DISPLAY_CENTER_X, y, {
                        oam_flags = sel and 0x20 or 0x60,
                        key = "entry_l_" .. i,
                    })
                    ctx:draw_gba_sprite(mm_anim, base_var + 1, DISPLAY_CENTER_X, y, {
                        oam_flags = sel and 0x20 or 0x60,
                        key = "entry_r_" .. i,
                    })
                end
            else
                if st.blink_timer > 0x5A then
                    st.blink_timer = 0
                end
                if st.blink_timer > 0x1D then
                    draw_press_start(ctx, lang)
                end

                if input_start() then
                    play_cue(cfg.confirm_sfx or "se.select")
                    st.idle_timer = 25
                    st.blink_timer = 2
                    st.phase = "start_blink"
                    return
                end

                local delay = cfg.demo_delay_frames or 600
                if delay > 0 and st.idle_timer >= delay then
                    if type(cfg.on_demo) == "function" then
                        pcall(cfg.on_demo, ctx)
                    elseif type(st.params._launch_demo) == "function" then
                        st.params._launch_demo()
                    end
                    return
                end

                st.idle_timer = st.idle_timer + 1
                st.blink_timer = st.blink_timer + 1
            end

        elseif st.phase == "start_blink" then
            -- TitleScreen_TaskStartPressed (title_screen.c:543)
            draw_copyright(ctx)
            if st.blink_timer > 7 then
                st.blink_timer = 0
            end
            if st.blink_timer > 1 then
                draw_press_start(ctx, lang)
            end
            st.idle_timer = st.idle_timer - 1
            st.blink_timer = st.blink_timer + 1
            if st.idle_timer == 0 then
                st.fade_kind = 0
                st.phase = "fade_out"
            end

        elseif st.phase == "fade_out" then
            -- TitleScreen_TaskFadeToMenu (title_screen.c:302)
            st.bld_cnt = 0x3FFF
            if st.fade_kind == 0 then
                st.bld_y = 0
                st.fade_kind = 2
                st.q_fade_y = 0
            end
            if st.blink_timer > 7 then
                st.blink_timer = 0
            end
            if st.blink_timer > 1 and st.pending_action == nil then
                draw_press_start(ctx, lang)
            end
            draw_copyright(ctx)
            st.hold_timer = (st.hold_timer - 1) & 0xFFFF
            st.blink_timer = st.blink_timer + 1

            if st.bld_y < 0x0F then
                st.bld_y = (st.q_fade_y >> 8) & 0xFFFF
                st.q_fade_y = (st.q_fade_y + 0x100) & 0xFFFF
                ctx:set_blend(st.bld_cnt, st.bld_alpha, st.bld_y)
            else
                ctx:set_blend(0x3FFF, 0, 0x0F)
                local act = st.pending_action
                if act and type(act.on_select) == "function" then
                    pcall(act.on_select, ctx)
                    if ctx.valid then
                        ctx:close("main_menu", 0, 1)
                    end
                elseif act ~= nil then
                    open_or_fallback(ctx, act.screen or cfg.next_screen or "main_menu", act.params or { from = "title" })
                elseif type(cfg.next_screen) == "string" and cfg.next_screen ~= "" and cfg.next_screen ~= "main_menu" then
                    open_or_fallback(ctx, cfg.next_screen, { from = "title" })
                else
                    ctx:close("main_menu", 0, 1)
                end
                return
            end
        end
    end,

    destroy = function(ctx)
        if ctx.state and ctx.state.params and type(ctx.state.params._on_destroy) == "function" then
            pcall(ctx.state.params._on_destroy)
        end
        ctx.state = nil
    end,
}
