-- Credits screen (screens/credits.lua, id "credits").
-- Driven by `sa3.credits` definitions (Phase 6B). Renders scrolling headings, roles,
-- names, studio logo sprites, optional dynamic character showcase, and custom mod entries
-- without hardcoding credits tables or falling back to Sonic/Tails for modded characters.

local DEFAULT_ENTRIES = {
    { heading = "SONIC ADVANCE 3" },
    { spacer = 24 },
    { role = "CREDITS", names = { "SONIC TEAM", "DIMPS" } },
    { spacer = 32 },
    { heading = "THANK YOU FOR PLAYING!" },
}

local LOGO_FALLBACK_TEXT = {
    credits_sonic_team = "SONIC TEAM",
    credits_dimps = "DIMPS",
    credits_wave_master = "WAVE MASTER",
    credits_sega = "SEGA",
    credits_congratulations = "CONGRATULATIONS!",
    credits_thank_you_for_playing = "THANK YOU FOR PLAYING!",
}

local function unpack_anim(ref)
    if type(ref) == "string" and ref ~= "" then
        return ref, 0
    elseif type(ref) == "table" then
        local a = ref[1] or ref.anim or ref.id
        local v = ref[2] or ref.variant or 0
        if type(a) == "string" and a ~= "" then
            return a, tonumber(v) or 0
        end
    end
    return nil, 0
end

local function build_lines(def)
    local entries = (def and type(def.entries) == "table" and #def.entries > 0) and def.entries or DEFAULT_ENTRIES
    local lines = {}
    local y = 176

    for i = 1, #entries do
        local e = entries[i]
        if type(e) == "table" then
            if e.spacer then
                y = y + (tonumber(e.spacer) or 16)
            elseif e.logo then
                local logo_id = tostring(e.logo)
                local h = tonumber(e.height) or 36
                lines[#lines + 1] = {
                    y = y,
                    logo = logo_id,
                    variant = tonumber(e.variant) or 0,
                    text = e.text and tostring(e.text) or LOGO_FALLBACK_TEXT[logo_id] or logo_id,
                    kind = "logo",
                }
                y = y + h
            elseif e.heading then
                lines[#lines + 1] = { y = y, text = tostring(e.heading), kind = "heading" }
                y = y + 20
            elseif e.text then
                lines[#lines + 1] = { y = y, text = tostring(e.text), kind = "name" }
                y = y + 14
            else
                if e.role then
                    lines[#lines + 1] = { y = y, text = tostring(e.role), kind = "role" }
                    y = y + 14
                end
                if type(e.names) == "table" then
                    for j = 1, #e.names do
                        lines[#lines + 1] = { y = y, text = tostring(e.names[j]), kind = "name" }
                        y = y + 14
                    end
                end
                y = y + 12
            end
        elseif type(e) == "string" then
            lines[#lines + 1] = { y = y, text = e, kind = "name" }
            y = y + 14
        end
    end

    return lines, y + 72
end

local function build_showcase(ctx)
    local cast = {}
    local seen = {}

    local function push_char(char_id)
        if not char_id or seen[char_id] then return end
        if not sa3 or not sa3.characters or not sa3.characters.get then return end
        local ok, cdef = pcall(sa3.characters.get, char_id)
        if not ok or type(cdef) ~= "table" or cdef.disabled then return end
        seen[char_id] = true
        local ui = cdef.ui or {}
        local anim, var = unpack_anim(ui.select_wheel_icon)
        if not anim then anim, var = unpack_anim(ui.life_icon) end
        if not anim and cdef.animations then
            anim, var = unpack_anim(cdef.animations.idle)
        end
        cast[#cast + 1] = {
            id = char_id,
            name = cdef.name or char_id,
            anim = anim,
            variant = var or 0,
        }
    end

    -- Active team leads the showcase if available.
    if ctx.team_chars then
        local ok, leader_id, partner_id = pcall(ctx.team_chars, ctx)
        if ok then
            push_char(leader_id)
            push_char(partner_id)
        end
    end

    -- Append remaining enabled characters in roster order (supports custom/total-conversion casts).
    if sa3 and sa3.characters and sa3.characters.list then
        local ok, ids = pcall(sa3.characters.list)
        if ok and type(ids) == "table" then
            for i = 1, #ids do
                push_char(ids[i])
            end
        end
    end

    return cast
end

local function draw_centered_text(hud, w, y, text, color)
    local tw = 0
    if hud.text_width then
        local ok, res = pcall(hud.text_width, hud, text)
        if ok and type(res) == "number" then
            tw = res
        end
    end
    if tw <= 0 then
        tw = #text * 6
    end
    local x = math.floor((w - tw) * 0.5)
    if x < 6 then x = 6 end
    hud:draw_text(x, y, text, color)
end

return {
    scroll_speed = 0.5,
    fast_multiplier = 3.0,

    init = function(ctx, params)
        local credits_id = nil
        if type(params) == "table" then
            credits_id = params.id or params.mode
        elseif type(params) == "string" then
            credits_id = params
        end

        local def = nil
        if credits_id and credits_id ~= "" and sa3 and sa3.credits and sa3.credits.get then
            def = sa3.credits.get(credits_id)
        end

        local lines, total_height = build_lines(def)
        local cfg = ctx.config or {}
        local speed = (def and tonumber(def.scroll_speed)) or tonumber(cfg.scroll_speed) or 0.5
        local bg = (def and type(def.bg_color) == "table") and def.bg_color or { 8, 12, 24 }
        local show_chars = true
        if def and def.show_characters == false then
            show_chars = false
        end

        local next_screen = (def and type(def.next_screen) == "string" and def.next_screen ~= "") and def.next_screen or "title"
        if type(params) == "table" and type(params.next_screen) == "string" and params.next_screen ~= "" then
            next_screen = params.next_screen
        end

        local st = ctx.state
        st.credits_id = credits_id or "default"
        st.def = def
        st.lines = lines
        st.total_height = total_height
        st.scroll_y = 0.0
        st.speed = speed
        st.fast_mult = tonumber(cfg.fast_multiplier) or 3.0
        st.bg_color = bg
        st.show_characters = show_chars
        st.showcase = show_chars and build_showcase(ctx) or {}
        st.frame = 0
        st.fade_in = 20
        st.fade_out = -1
        st.next_screen = next_screen
        st.done = false

        -- Clear PPU layers cleanly so no stale gameplay/cutscene BGs show behind.
        if ctx.set_dispcnt then
            ctx:set_dispcnt(0x1040)
        end
        if ctx.set_blend then
            ctx:set_blend(0, 0, 0)
        end

        local music = def and def.music
        if type(music) == "string" and music ~= "" and sa3 and sa3.audio then
            if sa3.audio.play_music then
                pcall(sa3.audio.play_music, music)
            elseif sa3.audio.play then
                pcall(sa3.audio.play, music)
            end
        end
    end,

    update = function(ctx)
        local st = ctx.state
        if st.done then
            return
        end

        st.frame = (st.frame or 0) + 1
        if st.fade_in and st.fade_in > 0 then
            st.fade_in = st.fade_in - 1
        end

        -- Finish fade-out and transition cleanly.
        if st.fade_out and st.fade_out >= 0 then
            st.fade_out = st.fade_out + 1
            if st.fade_out >= 16 then
                st.done = true
                local next_screen = st.next_screen
                if next_screen == "title" then
                    ctx:close("title", 1)
                elseif next_screen == "main_menu" then
                    ctx:close("main_menu", 0, 0)
                elseif next_screen and next_screen ~= "" and sa3 and sa3.screens and sa3.screens.open then
                    ctx:close()
                    sa3.screens.open(next_screen)
                else
                    ctx:close()
                end
            end
            return
        end

        local skip = false
        local fast = false
        if sa3 and sa3.input then
            if sa3.input.action_pressed and sa3.input.action_pressed("start") then
                skip = true
            elseif sa3.input.pressed and sa3.input.pressed("start") then
                skip = true
            end
            if sa3.input.held and (sa3.input.held("a") or sa3.input.held("down")) then
                fast = true
            end
        end

        local step = st.speed * (fast and st.fast_mult or 1.0)
        st.scroll_y = st.scroll_y + step

        if skip or st.scroll_y >= st.total_height then
            if skip then
                st.done = true
                local next_screen = st.next_screen
                if next_screen == "title" then
                    ctx:close("title", 1)
                elseif next_screen == "main_menu" then
                    ctx:close("main_menu", 0, 0)
                elseif next_screen and next_screen ~= "" and sa3 and sa3.screens and sa3.screens.open then
                    ctx:close()
                    sa3.screens.open(next_screen)
                else
                    ctx:close()
                end
            else
                st.fade_out = 0
            end
        end
    end,

    draw = function(ctx, hud)
        if hud == nil then
            return
        end
        local st = ctx.state
        local bg = st.bg_color or { 8, 12, 24 }
        local w = hud.width or 240
        local h = hud.height or 160
        local cx = math.floor(w * 0.5)
        local frame = st.frame or 0

        -- Backdrop fill
        hud:fill_rect(0, 0, w, h, hud:rgb(bg[1] or 8, bg[2] or 12, bg[3] or 24))

        -- Subtle drifting starfield accents
        local star_dim = hud:rgb(72, 92, 148)
        local star_hi = hud:rgb(168, 192, 248)
        for s = 1, 18 do
            local sx = ((s * 53 + frame // (2 + (s % 3))) % w)
            local sy = ((s * 37 - math.floor((st.scroll_y or 0) * 0.25)) % h)
            local col = (((frame + s * 7) % 40) < 12) and star_hi or star_dim
            hud:fill_rect(sx, sy, 1, 1, col)
        end

        -- Reserve bottom strip for character showcase if enabled
        local clip_bottom = (st.show_characters and st.showcase and #st.showcase > 0) and (h - 28) or (h + 8)

        -- Scrolling staff entries & studio logos
        local lines = st.lines or {}
        local col_heading = hud:rgb(255, 224, 96)
        local col_role = hud:rgb(128, 208, 255)
        local col_name = hud:rgb(255, 255, 255)
        local col_rule = hud:rgb(88, 120, 192)

        for i = 1, #lines do
            local line = lines[i]
            local sy = math.floor(line.y - (st.scroll_y or 0))
            if sy >= -28 and sy <= clip_bottom then
                if line.kind == "logo" then
                    local drew = false
                    if hud.draw_sprite and line.logo then
                        local ok = pcall(hud.draw_sprite, hud, line.logo, 0, cx, sy + 12, { variant = line.variant or 0 })
                        if ok then
                            drew = true
                        end
                    end
                    if not drew then
                        draw_centered_text(hud, w, sy + 4, line.text, col_heading)
                    end
                elseif line.kind == "heading" then
                    draw_centered_text(hud, w, sy, line.text, col_heading)
                    hud:fill_rect(cx - 48, sy + 11, 96, 1, col_rule)
                elseif line.kind == "role" then
                    draw_centered_text(hud, w, sy, line.text, col_role)
                else
                    draw_centered_text(hud, w, sy, line.text, col_name)
                end
            end
        end

        -- Dynamic character showcase ribbon (uses active team & enabled roster; zero hardcoded Sonic/Tails)
        if st.show_characters and st.showcase and #st.showcase > 0 then
            local band_h = 26
            local band_y = h - band_h
            hud:fill_rect(0, band_y, w, band_h, hud:rgb(12, 18, 38), 220)
            hud:fill_rect(0, band_y, w, 1, col_rule)

            local cast = st.showcase
            local n = #cast
            local max_show = math.min(n, 6)
            local spacing = math.min(36, math.floor((w - 32) / math.max(1, max_show)))
            local start_x = cx - math.floor(((max_show - 1) * spacing) * 0.5)
            for i = 1, max_show do
                local c = cast[i]
                local ix = start_x + (i - 1) * spacing
                local bob = math.floor(math.sin(frame * 0.08 + i * 1.1) * 1.5)
                local iy = band_y + 13 + bob
                if c.anim and hud.draw_sprite then
                    pcall(hud.draw_sprite, hud, c.anim, 0, ix, iy, { variant = c.variant or 0 })
                else
                    hud:fill_rect(ix - 4, iy - 4, 8, 8, col_role)
                end
            end
        end

        -- Smooth fade-in / fade-out curtain
        local fade_alpha = 0
        if st.fade_in and st.fade_in > 0 then
            fade_alpha = math.floor((st.fade_in / 20.0) * 255)
        elseif st.fade_out and st.fade_out >= 0 then
            fade_alpha = math.min(255, math.floor((st.fade_out / 16.0) * 255))
        end
        if fade_alpha > 0 then
            hud:fill_rect(0, 0, w, h, hud:rgb(0, 0, 0), fade_alpha)
        end
    end,

    destroy = function(ctx)
        ctx.state.done = true
    end,
}
