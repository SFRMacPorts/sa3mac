-- In-Stage Pause Screen (`pause`).
-- Registered in sa3.screens as "pause" (auto-loaded from screens/pause.lua).
-- Matches GBA src/game/sa3/game_over.c (PauseMenu_Create / PauseMenu_TaskInit / PauseMenu_TaskUpdate) 1:1,
-- including the exact palette-swap highlight ("pause.second_choice": colors 9-11 <-> 12-14),
-- A/B release-edge confirmation, SELECT -> native engine settings overlay, and mod replace/overwrite support.

local ANIMATION_PAUSE_MENU      = 1425 -- variants 2..7 = full pause menu per language; 0/1 = minimal
local ANIMATION_PAUSE_MENU_CONT = 1426 -- variants 0..5 = Time Attack / Continue menu per language
local ANIMATION_CURSOR_ARROW    = 1027 -- Used only when a mod adds >2 custom entries

local PAUSE_VARIANT_BY_LANG = {
    [0] = 2, -- JP
    [1] = 3, -- EN
    [2] = 4, -- DE
    [3] = 5, -- FR
    [4] = 6, -- ES
    [5] = 7, -- IT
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

local function draw_pause_panel(ctx, st)
    local hud_pass = (sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass) ~= nil
    if hud_pass then
        sa3.ui.begin_hud_pass()
    end
    local _, _, cx, cy = ctx:viewport()
    local lang = get_language()
    local pause_anim = ANIMATION_PAUSE_MENU
    local pause_var = PAUSE_VARIANT_BY_LANG[lang] or 3
    if st.mode == "time_attack" then
        pause_anim = ANIMATION_PAUSE_MENU_CONT
        pause_var = lang
    elseif st.mode == "minimal" then
        pause_anim = ANIMATION_PAUSE_MENU
        pause_var = (lang >= 4) and 1 or 0
    end

    local opts = {
        oam_flags = 0,
        key = "pause_panel",
    }
    -- Authentic GBA highlight: second choice swaps colors 9-11 <-> 12-14 (game_over.c:1171)
    if st.mode ~= "minimal" and st.cursor == 2 and #st.entries == 2 then
        opts.colors = "pause.second_choice"
    else
        opts.colors = false
    end

    ctx:draw_gba_sprite(pause_anim, pause_var, cx, cy, opts)

    -- Only draw an extra cursor arrow if a mod injected >2 custom entries
    if #st.entries > 2 then
        local bob = math.floor((st.frame % 24) / 6)
        local cursor_y = (cy - 12) + (st.cursor - 1) * 16
        ctx:draw_gba_sprite(ANIMATION_CURSOR_ARROW, 0, cx - 48 - bob, cursor_y, {
            oam_flags = 0,
            key = "pause_cursor",
        })
    end

    if hud_pass then
        sa3.ui.end_hud_pass()
    end
end

return {
    cursor_sfx = nil,         -- GBA vanilla pause menu toggles silently
    confirm_sfx = "se.select",
    cancel_sfx = nil,         -- GBA vanilla unpause stops SFX_PAUSE and resumes music silently
    pause_sfx = "se.pause",
    entries = {
        { id = "resume", label = "CONTINUE" },
        { id = "quit",   label = "QUIT" },
    },

    init = function(ctx, params)
        local cfg = ctx.config or {}
        local p = params or {}
        local mode = p.mode or "normal"
        local entries = (mode == "minimal") and {} or (cfg.entries or {})
        local init_input = tonumber(p.init_input) or 0
        if init_input == 0 and sa3.input then
            if sa3.input.held("a") then init_input = init_input | 1 end
            if sa3.input.held("b") then init_input = init_input | 2 end
        end
        ctx.state = {
            cursor = 1,
            frame = 0,
            mode = mode,
            entries = entries,
            init_input = init_input, -- bit 0 = A held at open, bit 1 = B held at open (game_over.c:1066)
            was_config_open = false,
            is_multiplayer = (p.is_multiplayer == true),
            params = p,
        }
        play_cue(cfg.pause_sfx or "se.pause")
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        local n = #st.entries
        local inp = sa3.input
        st.frame = st.frame + 1

        local is_cfg_open = false
        if type(st.params._is_config_open) == "function" then
            local ok, v = pcall(st.params._is_config_open)
            if ok and v then is_cfg_open = true end
        end

        if is_cfg_open then
            st.was_config_open = true
            draw_pause_panel(ctx, st)
            return
        elseif st.was_config_open then
            -- 1-frame cooldown on config close + re-capture currently held A/B so
            -- releasing B/A from the overlay can never leak a synthetic release edge.
            st.was_config_open = false
            local held_mask = 0
            if inp ~= nil then
                if inp.held("a") then held_mask = held_mask | 1 end
                if inp.held("b") then held_mask = held_mask | 2 end
            end
            st.init_input = held_mask
            draw_pause_panel(ctx, st)
            return
        end

        -- Frame 1 corresponds to PauseMenu_TaskInit on GBA (pauses game, plays SFX_PAUSE, no input processing yet)
        if st.frame > 1 and inp ~= nil then
            -- SELECT opens native engine settings overlay in single-player (game_over.c:1137)
            if not st.is_multiplayer and (inp.pressed("select") or inp.action_pressed("select")) then
                play_cue(cfg.confirm_sfx or "se.select")
                if sa3.ui and sa3.ui.open_engine_settings then
                    pcall(sa3.ui.open_engine_settings)
                end
                st.was_config_open = true
                draw_pause_panel(ctx, st)
                return
            end

            -- Multiplayer: only START by pausing player resumes; no menu options
            if st.is_multiplayer then
                if inp.pressed("start") or inp.action_pressed("start") then
                    ctx:close()
                    return
                end
                draw_pause_panel(ctx, st)
                return
            end

            -- Single-player input handling (matches game_over.c:1160-1259)
            local choice_action = 0 -- 1 = resume, 2 = confirm selected entry
            if st.mode ~= "minimal" and n > 0 then
                -- GBA checks A/B on release, ignoring release of a button held when pause opened
                local rel_mask = 0
                if inp.released("a") then rel_mask = rel_mask | 1 end
                if inp.released("b") then rel_mask = rel_mask | 2 end
                local held_mask = 0
                if inp.held("a") then held_mask = held_mask | 1 end
                if inp.held("b") then held_mask = held_mask | 2 end

                local trigger = (st.init_input ~ rel_mask) & rel_mask
                st.init_input = st.init_input & held_mask

                if inp.pressed("up") or inp.action_pressed("up") then
                    st.cursor = ((st.cursor - 2) % n) + 1
                    play_cue(cfg.cursor_sfx)
                elseif inp.pressed("down") or inp.action_pressed("down") then
                    st.cursor = (st.cursor % n) + 1
                    play_cue(cfg.cursor_sfx)
                end

                if (trigger & 2) ~= 0 then
                    choice_action = 1
                elseif (trigger & 1) ~= 0 then
                    choice_action = 2
                end
            end

            if inp.pressed("start") or inp.action_pressed("start") or choice_action == 1 then
                play_cue(cfg.cancel_sfx)
                if type(st.params.on_resume) == "function" then
                    pcall(st.params.on_resume)
                    ctx:close()
                elseif st.params.standalone then
                    open_or_fallback(ctx, "main_menu", { from = "pause" })
                else
                    ctx:close()
                end
                return
            end

            if choice_action == 2 and n > 0 then
                local item = st.entries[st.cursor]
                if item == nil or item.id == "resume" then
                    if type(st.params.on_resume) == "function" then
                        pcall(st.params.on_resume)
                    end
                    if st.params.standalone then
                        open_or_fallback(ctx, "main_menu", { from = "pause" })
                    else
                        ctx:close()
                    end
                elseif item.id == "restart" then
                    play_cue(cfg.confirm_sfx or "se.select")
                    if type(st.params.on_restart) == "function" then
                        pcall(st.params.on_restart)
                    end
                    ctx:close()
                elseif item.id == "quit" then
                    play_cue(cfg.confirm_sfx or "se.select")
                    if type(st.params.on_quit) == "function" then
                        pcall(st.params.on_quit)
                        if ctx.valid then
                            ctx:close()
                        end
                    elseif st.params.standalone then
                        open_or_fallback(ctx, "main_menu", { from = "pause" })
                    elseif sa3.stage then
                        local gm = sa3.stage.game_mode
                        local zone = sa3.stage.zone or 0
                        local act = sa3.stage.act or 0
                        if gm == 3 or gm == 4 then
                            open_or_fallback(ctx, "main_menu", { from = "pause" })
                        elseif (zone >= 0 and zone <= 6) and act > 2 then
                            local warp_id = (act == 10) and 4 or (act - 2)
                            ctx:close("hub_warp", zone, warp_id)
                        else
                            open_or_fallback(ctx, "title", { from = "pause" })
                        end
                    else
                        open_or_fallback(ctx, "main_menu", { from = "pause" })
                    end
                elseif item.id == "hub" then
                    play_cue(cfg.confirm_sfx or "se.select")
                    if type(st.params.on_hub) == "function" then
                        pcall(st.params.on_hub)
                        ctx:close()
                    else
                        open_or_fallback(ctx, "main_menu", { from = "pause" })
                    end
                elseif item.id == "title" then
                    play_cue(cfg.confirm_sfx or "se.select")
                    open_or_fallback(ctx, "title", { from = "pause" })
                else
                    play_cue(cfg.confirm_sfx or "se.select")
                    if type(item.on_select) == "function" then
                        pcall(item.on_select, ctx)
                    end
                    if ctx.valid then
                        ctx:close()
                    end
                end
                return
            end
        end

        draw_pause_panel(ctx, st)
    end,

    destroy = function(ctx)
        ctx.state = nil
    end,
}
