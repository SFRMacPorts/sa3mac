-- Course Select screen (`course_select`).
-- Step 5D: N-world, variable-act Time Attack / Boss Time Attack course picker.
-- Driven entirely by `sa3.worlds` (supports > 7 worlds, 1..N acts, solo/duo badges).

local function build_courses(mode)
    local worlds = {}
    if sa3.worlds == nil or sa3.worlds.list == nil then
        return worlds
    end
    for _, wid in ipairs(sa3.worlds.list()) do
        local w = sa3.worlds.get(wid)
        if w ~= nil and not w.is_hub then
            local ta = w.time_attack
            local enabled = (ta == nil) or (ta == true) or (type(ta) == "table" and ta.enabled ~= false)
            if enabled then
                local entries = {}
                local src = (mode == "boss") and (w.boss_stages or {}) or (w.acts or {})
                for idx, st in ipairs(src) do
                    entries[#entries + 1] = {
                        stage_id = st.stage_id,
                        level_id = st.level_id,
                        name = st.name or ((mode == "boss" and "BOSS " or "ACT ") .. tostring(idx)),
                        team_size = st.team_size or w.team_size or 2,
                        medal_times = st.medal_times,
                        seamless_next = st.seamless_next == true,
                    }
                end
                if #entries > 0 then
                    worlds[#worlds + 1] = {
                        id = wid,
                        name = w.name or wid,
                        order = w.order or #worlds,
                        team_size = w.team_size or 2,
                        entries = entries,
                    }
                end
            end
        end
    end
    table.sort(worlds, function(a, b)
        return (a.order or 0) < (b.order or 0)
    end)
    return worlds
end

local function play_cue(cue)
    if sa3.audio ~= nil and sa3.audio.play ~= nil and cue ~= nil then
        sa3.audio.play(cue)
    end
end

local function resolve_color(hud, val, def_col)
    if type(val) == "number" then
        return val
    end
    if type(val) == "string" then
        local hex = val:match("^#?(%x%x%x%x%x%x)$")
        if hex then
            return hud:rgb(tonumber(hex:sub(1, 2), 16), tonumber(hex:sub(3, 4), 16), tonumber(hex:sub(5, 6), 16))
        end
    end
    return def_col
end

return {
    layout = {
        visible_worlds = 6,
        visible_acts = 5,
        list_x = 16,
        list_y = 44,
        row_h = 24,
        act_x = 186,
    },

    sounds = {
        music = "mus.time_attack_1",
        cursor = "se.menu_cursor",
        confirm = "se.menu_confirm",
        cancel = "se.menu_cursor",
    },

    init = function(ctx, params)
        local s = ctx.state
        s.mode = (params and params.mode == "boss") and "boss" or "act"
        s.worlds = build_courses(s.mode)
        s.world_idx = 1
        s.world_scroll = 0
        s.act_idx = 1
        s.act_scroll = 0
        s.focus = "worlds"
        s.on_select = params and params.on_select or nil
        s.on_cancel = params and params.on_cancel or nil

        local snd = (ctx.config and ctx.config.sounds) or {}
        if sa3.audio ~= nil and sa3.audio.music ~= nil and sa3.audio.music.play ~= nil and snd.music then
            sa3.audio.music.play(snd.music)
        end
    end,

    update = function(ctx)
        local s = ctx.state
        local inp = sa3.input
        if inp == nil then
            return
        end
        local lay = (ctx.config and ctx.config.layout) or {}
        local snd = (ctx.config and ctx.config.sounds) or {}
        local _, vh = 426, 240
        if ctx.viewport then _, vh = ctx:viewport() end
        local ly = lay.list_y or ((vh < 200) and 28 or 44)
        local rh = lay.row_h or ((vh < 200) and 18 or 24)
        local fit_w = math.max(2, (vh - ly - 10) // rh)
        local fit_a = math.max(2, (vh - ly - 30) // rh)
        local max_vis_w = math.min(lay.visible_worlds or 6, fit_w)
        local max_vis_a = math.min(lay.visible_acts or 5, fit_a)

        if inp.action_pressed("cancel") then
            play_cue(snd.cancel)
            if s.focus == "acts" then
                s.focus = "worlds"
            else
                if type(s.on_cancel) == "function" then
                    s.on_cancel()
                else
                    ctx:close()
                end
            end
            return
        end

        if #s.worlds == 0 then
            return
        end

        if s.focus == "worlds" then
            if inp.action_pressed("up") or inp.repeated("up") then
                s.world_idx = ((s.world_idx - 2) % #s.worlds) + 1
                s.act_idx = 1
                s.act_scroll = 0
                play_cue(snd.cursor)
            elseif inp.action_pressed("down") or inp.repeated("down") then
                s.world_idx = (s.world_idx % #s.worlds) + 1
                s.act_idx = 1
                s.act_scroll = 0
                play_cue(snd.cursor)
            elseif inp.action_pressed("confirm") or inp.action_pressed("right") then
                s.focus = "acts"
                play_cue(snd.confirm)
            end
            if s.world_idx - 1 < s.world_scroll then
                s.world_scroll = s.world_idx - 1
            elseif s.world_idx > s.world_scroll + max_vis_w then
                s.world_scroll = s.world_idx - max_vis_w
            end
        else
            local cur_w = s.worlds[s.world_idx]
            local entries = cur_w.entries or {}
            local n_acts = #entries
            if n_acts > 0 then
                if inp.action_pressed("up") or inp.repeated("up") then
                    s.act_idx = ((s.act_idx - 2) % n_acts) + 1
                    play_cue(snd.cursor)
                elseif inp.action_pressed("down") or inp.repeated("down") then
                    s.act_idx = (s.act_idx % n_acts) + 1
                    play_cue(snd.cursor)
                elseif inp.action_pressed("left") then
                    s.focus = "worlds"
                    play_cue(snd.cursor)
                elseif inp.action_pressed("confirm") then
                    play_cue(snd.confirm)
                    local chosen = entries[s.act_idx]
                    if type(s.on_select) == "function" then
                        s.on_select(cur_w, chosen)
                    else
                        ctx:close()
                    end
                end
                if s.act_idx - 1 < s.act_scroll then
                    s.act_scroll = s.act_idx - 1
                elseif s.act_idx > s.act_scroll + max_vis_a then
                    s.act_scroll = s.act_idx - max_vis_a
                end
            end
        end
    end,

    draw = function(ctx, hud)
        if hud == nil then
            return
        end
        local s = ctx.state
        local lay = (ctx.config and ctx.config.layout) or {}
        local w = hud.width or 426
        local h = hud.height or 240
        local compact = (w < 340 or h < 200)
        local lx = lay.list_x or (compact and 8 or 16)
        local ly = lay.list_y or ((h < 200) and 28 or 44)
        local rh = lay.row_h or ((h < 200) and 18 or 24)
        local fit_w = math.max(2, (h - ly - 10) // rh)
        local fit_a = math.max(2, (h - ly - 30) // rh)
        local max_vis_w = math.min(lay.visible_worlds or 6, fit_w)
        local max_vis_a = math.min(lay.visible_acts or 5, fit_a)
        local ax = lay.act_x or math.max(lx + 96, math.floor(w * 0.48))

        local c_bg = resolve_color(hud, lay.bg_color, hud:rgb(18, 26, 46))
        local c_panel = resolve_color(hud, lay.panel_color, hud:rgb(31, 45, 77))
        local c_hi = resolve_color(hud, lay.highlight_color, hud:rgb(255, 208, 40))
        local c_text = resolve_color(hud, lay.text_color, hud:rgb(255, 255, 255))
        local c_dim = resolve_color(hud, lay.dim_color, hud:rgb(150, 173, 201))
        local c_black = hud:rgb(0, 0, 0)

        hud:fill_rect(0, 0, w, h, c_bg)
        local title = (s.mode == "boss") and "BOSS COURSE SELECT" or "COURSE SELECT"
        hud:draw_text(lx, compact and 8 or 14, title, c_hi, c_black)

        local left_w = math.max(60, ax - lx - 8)
        hud:fill_rect(lx - 4, ly - 4, left_w, max_vis_w * rh + 8, c_panel)
        local max_w_chars = math.max(6, (left_w - 8) // 6)
        for row = 0, max_vis_w - 1 do
            local wi = s.world_scroll + row + 1
            local entry = s.worlds[wi]
            if entry ~= nil then
                local y = ly + row * rh
                local col = (wi == s.world_idx) and c_hi or c_text
                local prefix = (wi == s.world_idx and s.focus == "worlds") and "> " or "  "
                local label = prefix .. entry.name
                if #label > max_w_chars then label = label:sub(1, max_w_chars) end
                hud:draw_text(lx, y + math.max(2, (rh - 10) // 2), label, col, c_black)
            end
        end

        local cur_w = s.worlds[s.world_idx]
        local right_w = math.max(60, w - ax - (compact and 4 or 12))
        hud:fill_rect(ax - 4, ly - 4, right_w, max_vis_a * rh + (compact and 22 or 32), c_panel)
        if cur_w ~= nil then
            local hdr = cur_w.name
            local max_r_chars = math.max(6, (right_w - 8) // 6)
            if #hdr > max_r_chars then hdr = hdr:sub(1, max_r_chars) end
            hud:draw_text(ax + 4, ly + 2, hdr, c_hi, c_black)
            for row = 0, max_vis_a - 1 do
                local ai = s.act_scroll + row + 1
                local st = cur_w.entries[ai]
                if st ~= nil then
                    local y = ly + (compact and 16 or 22) + row * rh
                    local col = (ai == s.act_idx and s.focus == "acts") and c_hi or c_text
                    local prefix = (ai == s.act_idx and s.focus == "acts") and "> " or "  "
                    local tag = compact and ((st.team_size == 1) and "[1]" or "[2]") or ((st.team_size == 1) and "[SOLO]" or "[DUO]")
                    local tag_w = (#tag) * 6 + 6
                    local act_label = prefix .. st.name
                    local max_a_chars = math.max(4, (right_w - tag_w - 8) // 6)
                    if #act_label > max_a_chars then act_label = act_label:sub(1, max_a_chars) end
                    hud:draw_text(ax + 4, y + math.max(2, (rh - 10) // 2), act_label, col, c_black)
                    hud:draw_text(ax + right_w - tag_w - 2, y + math.max(2, (rh - 10) // 2), tag, c_dim, c_black)
                end
            end
        end
    end,

    destroy = function(ctx)
        ctx.state.worlds = nil
    end,
}
