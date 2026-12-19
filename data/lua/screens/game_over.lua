-- Game Over & Continue Screen (`game_over`).
-- Registered in sa3.screens as "game_over" (auto-loaded from screens/game_over.lua).
-- Matches GBA src/game/sa3/game_over.c (GameOver_Create / GameOver_TaskSlideIn / GameOver_StartFadeOut / GameOver_TaskFadeOut)
-- 1:1 in vanilla stage Game Over mode, while preserving optional continue prompt & mod overrides.

local DISPCNT_GAMEOVER    = 0x1041 -- MODE_1 | OBJ_1D_MAP | OBJ_ON
local ANIMATION_GAME_OVER = 1427   -- variant 0 = "GAME", variant 1 = "OVER"
local ANIMATION_DIGITS    = 1043   -- variants 0..9 (countdown digits)
local ANIMATION_OUTLINE   = 1025   -- variant 3 (YES/NO selection outline)

local BGM_GAME_OVER_ID = 0x52

-- YES/NO buttons by language (delete_save_data.c: kDeleteSaveButtonTiles)
local YESNO_ANIM_BY_LANG = {
    [0] = 1024, -- JP
    [1] = 1065, -- EN
    [2] = 1066, -- DE
    [3] = 1067, -- FR
    [4] = 1069, -- ES
    [5] = 1068, -- IT
}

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

local function play_game_over_music(cue)
    if type(cue) == "string" and cue ~= "" and cue ~= "mus.game_over" then
        if sa3.audio and sa3.audio.music and sa3.audio.music.play then
            pcall(sa3.audio.music.play, cue)
            return
        end
    end
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(BGM_GAME_OVER_ID)
    elseif sa3.audio and sa3.audio.play then
        pcall(sa3.audio.play, "mus.game_over")
    end
end

local function input_nav()
    return sa3.input and (
        sa3.input.pressed("left") or sa3.input.pressed("right")
        or sa3.input.pressed("up") or sa3.input.pressed("down")
        or sa3.input.action_pressed("left") or sa3.input.action_pressed("right")
        or sa3.input.action_pressed("up") or sa3.input.action_pressed("down")
    )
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
        ctx:close("main_menu")
    end
end

return {
    music = "mus.game_over",
    confirm_sfx = "se.select",
    cancel_sfx = "se.abort",
    cursor_sfx = "se.dpad_select",
    countdown_seconds = 10,
    auto_exit_frames = 420, -- GAME_OVER_HOLD_FRAMES = TIME(0, 7)
    allow_skip = false,
    title_screen = "title",

    init = function(ctx, params)
        local cfg = ctx.config or {}
        local p = params or {}
        local in_stage = (p.mode == "game_over")
        local hud_pass = (sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
        if hud_pass then
            sa3.ui.begin_hud_pass()
        end
        local vw = ctx:viewport()
        if hud_pass then
            sa3.ui.end_hud_pass()
        end
        ctx.state = {
            frame = 0,
            can_continue = (p.can_continue == true),
            countdown_frames = (cfg.countdown_seconds or 10) * 60,
            cursor = 1, -- 1 = YES, 2 = NO
            phase = "active",
            fade = 0,
            fade_obj = nil,
            pending = nil,
            game_x = in_stage and 0 or -40,
            over_x = in_stage and vw or (vw + 40),
            in_stage = in_stage,
            params = p,
        }

        if not in_stage then
            ctx:set_dispcnt(DISPCNT_GAMEOVER)
            ctx:set_bg_color(0, 0x0000)
            ctx:set_blend(0, 0, 0)
        end
        play_game_over_music(cfg.music or "mus.game_over")
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        st.frame = st.frame + 1

        local hud_pass = (sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
        if hud_pass then
            sa3.ui.begin_hud_pass()
        end
        local vw, _, cx, cy = ctx:viewport()

        if st.phase == "active" then
            if st.can_continue then
                -- Mod continue prompt mode
                local step = 6
                if st.game_x < cx then st.game_x = math.min(cx, st.game_x + step) end
                if st.over_x > cx then st.over_x = math.max(cx, st.over_x - step) end
                st.countdown_frames = st.countdown_frames - 1
                if input_nav() then
                    st.cursor = (st.cursor == 1) and 2 or 1
                    play_cue(cfg.cursor_sfx)
                elseif input_confirm() then
                    if st.cursor == 1 then
                        play_cue(cfg.confirm_sfx)
                        st.pending = "continue"
                        st.fade = 0
                        st.phase = "fade_out"
                    else
                        play_cue(cfg.cancel_sfx)
                        st.can_continue = false
                        st.frame = 0
                    end
                end
                if st.phase == "active" and st.countdown_frames <= 0 then
                    st.can_continue = false
                    st.frame = 0
                end
            elseif st.in_stage then
                -- Exact GBA GameOver_TaskSlideIn: slide 1px/frame up to cx for 420 frames, then fade via ScreenFadeState
                local limit = cfg.auto_exit_frames or 420
                if st.frame >= limit or (cfg.allow_skip and st.frame >= 60 and input_confirm()) then
                    st.pending = "quit"
                    st.phase = "fade_out"
                    if sa3.ui and sa3.ui.fade_new then
                        -- GameOver_StartFadeOut: windowId=0, flags=1, level=0, speed=Q(0.5)=128, blendCtrlValue=0xBF, blendAlphaValue=0
                        st.fade_obj = sa3.ui.fade_new(0, 1, 0, 128, 0xBF, 0)
                        st.fade_obj:update()
                    else
                        st.fade = 0
                    end
                    if hud_pass then sa3.ui.end_hud_pass() end
                    return
                end
                local tx = (vw == 240) and math.min(st.frame, cx) or math.min(cx, (st.frame * cx) // 120)
                st.game_x = tx
                st.over_x = vw - tx
            else
                -- Standalone screen preview mode
                local step = 6
                if st.game_x < cx then st.game_x = math.min(cx, st.game_x + step) end
                if st.over_x > cx then st.over_x = math.max(cx, st.over_x - step) end
                if (st.frame >= 60 and input_confirm()) or st.frame >= (cfg.auto_exit_frames or 420) then
                    st.pending = "quit"
                    st.fade = 0
                    st.phase = "fade_out"
                end
            end

        elseif st.phase == "fade_out" then
            local done = false
            if st.fade_obj ~= nil then
                done = st.fade_obj:update()
            else
                ctx:set_blend(0x3FFF, 0, st.fade)
                if st.fade < 16 then
                    st.fade = st.fade + 1
                else
                    done = true
                end
            end
            if done then
                if hud_pass then
                    sa3.ui.end_hud_pass()
                end
                if st.pending == "continue" then
                    if type(st.params.on_continue) == "function" then
                        pcall(st.params.on_continue)
                        if ctx.valid then
                            ctx:close()
                        end
                    else
                        open_or_fallback(ctx, "character_select", { mode = "story", from = "game_over" })
                    end
                else
                    if type(st.params.on_quit) == "function" then
                        pcall(st.params.on_quit)
                        if ctx.valid then
                            ctx:close()
                        end
                    elseif st.in_stage and (cfg.title_screen == nil or cfg.title_screen == "title") then
                        ctx:close()
                    else
                        open_or_fallback(ctx, cfg.title_screen or "title", { from = "game_over" })
                    end
                end
                return
            end
            if st.in_stage and not st.can_continue then
                -- GBA GameOver_TaskFadeOut does not draw GAME/OVER sprites during the ScreenFadeState out
                if hud_pass then sa3.ui.end_hud_pass() end
                return
            end
        end

        -- Draw authentic GBA GAME / OVER sprites (anim 1427, variants 0 & 1)
        local gy = st.can_continue and (cy - 16) or cy
        ctx:draw_gba_sprite(ANIMATION_GAME_OVER, 0, st.game_x, gy, { oam_flags = 0, key = "game_word" })
        ctx:draw_gba_sprite(ANIMATION_GAME_OVER, 1, st.over_x, gy, { oam_flags = 0, key = "over_word" })

        if st.can_continue then
            local secs = math.max(0, math.ceil(st.countdown_frames / 60))
            if secs >= 10 then
                ctx:draw_gba_sprite(ANIMATION_DIGITS, math.floor(secs / 10) % 10, cx - 8, cy - 50, {
                    oam_flags = 0,
                    key = "cnt_tens",
                })
                ctx:draw_gba_sprite(ANIMATION_DIGITS, secs % 10, cx + 8, cy - 50, {
                    oam_flags = 0,
                    key = "cnt_ones",
                })
            else
                ctx:draw_gba_sprite(ANIMATION_DIGITS, secs % 10, cx, cy - 50, {
                    oam_flags = 0,
                    key = "cnt_ones",
                })
            end

            local lang = get_language()
            local yn_anim = YESNO_ANIM_BY_LANG[lang] or 1065
            ctx:draw_gba_sprite(yn_anim, 0, cx - 44, cy + 38, { oam_flags = 0x40, key = "cont_yes" })
            ctx:draw_gba_sprite(yn_anim, 1, cx + 32, cy + 38, { oam_flags = 0x40, key = "cont_no" })
            local ox = (st.cursor == 1) and (cx - 44) or (cx + 32)
            ctx:draw_gba_sprite(ANIMATION_OUTLINE, 3, ox, cy + 38, { oam_flags = 0, key = "cont_outline" })
        end
        if hud_pass then
            sa3.ui.end_hud_pass()
        end
    end,

    destroy = function(ctx)
        if ctx.valid and not (ctx.state and ctx.state.in_stage) then
            ctx:set_blend(0, 0, 0)
        end
        ctx.state = nil
    end,
}
