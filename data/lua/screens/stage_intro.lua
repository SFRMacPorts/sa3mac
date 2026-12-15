-- Stage Intro / Title Card screen (`stage_intro`).
-- Step 5D: world-driven title cards true to each world's game, supporting:
--   - custom `world.title_card.draw(ctx, world, act, team)` Lua renderers
--   - custom `.png` banner images (`world.title_card.banner` / `world.title_card`)
--   - act 4+ emblems (`act.emblem` or dynamic "ACT N" badge)
--   - solo (`team_size == 1`) and duo (`team_size == 2`) character banners
--   - overwritable layout via `sa3.screens.overwrite("stage_intro", { layout = { ... } })`.

local function collect_world_and_act(params)
    if params == nil then
        return nil, nil, 1
    end
    local world = nil
    if params.world_id ~= nil and sa3.worlds ~= nil and sa3.worlds.get ~= nil then
        world = sa3.worlds.get(params.world_id)
    end
    local stage_id = params.stage_id
    local level_id = params.level_id
    if world == nil and sa3.worlds ~= nil and sa3.worlds.list ~= nil then
        for _, wid in ipairs(sa3.worlds.list()) do
            local w = sa3.worlds.get(wid)
            if w ~= nil then
                for idx, a in ipairs(w.acts or {}) do
                    if (stage_id ~= nil and a.stage_id == stage_id) or (level_id ~= nil and a.level_id == level_id) then
                        return w, a, idx
                    end
                end
                for idx, b in ipairs(w.boss_stages or {}) do
                    if (stage_id ~= nil and b.stage_id == stage_id) or (level_id ~= nil and b.level_id == level_id) then
                        return w, b, idx
                    end
                end
                if (stage_id ~= nil and w.hub_stage == stage_id) or (level_id ~= nil and w.hub_level_id == level_id) then
                    return w, { name = w.name, is_hub = true }, 0
                end
            end
        end
    end
    if world ~= nil then
        local act_idx = params.act_index or 1
        local act = (world.acts and world.acts[act_idx]) or (world.boss_stages and world.boss_stages[1]) or nil
        return world, act, act_idx
    end
    return nil, nil, params.act_index or 1
end

local function char_display_name(char_id, fallback)
    if char_id ~= nil and sa3.characters ~= nil and sa3.characters.get ~= nil then
        local def = sa3.characters.get(char_id)
        if def ~= nil and def.name ~= nil and def.name ~= "" then
            return def.name
        end
    end
    return fallback or "SONIC"
end

return {
    layout = {
        banner_y = 88,
        banner_h = 30,
        act_x_offset = 44,
        act_y = 122,
        team_y = 142,
        fade_in_frames = 24,
        hold_frames = 72,
        slide_out_frames = 24,
        bg_color = "#101828",
        band_color = "#ffffff",
        accent_color = "#ffd028",
        text_color = "#101828",
        sub_text_color = "#ffffff",
    },

    init = function(ctx, params)
        local s = ctx.state
        local cfg = ctx.def or {}
        local lay = cfg.layout or {}
        local world, act, act_idx = collect_world_and_act(params)

        s.world = world
        s.act = act
        s.act_index = act_idx or 1
        s.world_name = (world and world.name) or (params and params.world_name) or "ZONE"
        s.act_name = (act and act.name) or (params and params.act_name) or ("ACT " .. tostring(s.act_index))
        s.team_size = (params and params.team_size) or (act and act.team_size) or (world and world.team_size) or 2
        s.leader_id = params and params.leader_id or nil
        s.partner_id = (s.team_size >= 2) and (params and params.partner_id) or nil
        s.leader_name = char_display_name(s.leader_id, "SONIC")
        s.partner_name = (s.team_size >= 2) and char_display_name(s.partner_id, "TAILS") or nil

        if s.team_size == 1 then
            s.team_banner = s.leader_name
        else
            s.team_banner = s.leader_name .. " & " .. (s.partner_name or "")
        end

        s.timer = 0
        s.fade_in = lay.fade_in_frames or 24
        s.hold = lay.hold_frames or 72
        s.slide_out = lay.slide_out_frames or 24
        s.total = s.fade_in + s.hold + s.slide_out
        s.done = false

        -- Optional custom title card image / Lua draw callback from world definition
        s.custom_draw = nil
        s.banner_img = nil
        s.emblem_img = nil
        if world ~= nil and world.title_card ~= nil then
            if type(world.title_card) == "string" and world.title_card ~= "" then
                if sa3.ui ~= nil and sa3.ui.load_image ~= nil then
                    s.banner_img = sa3.ui.load_image(world.title_card)
                end
            elseif type(world.title_card) == "table" then
                if type(world.title_card.draw) == "function" then
                    s.custom_draw = world.title_card.draw
                end
                if type(world.title_card.banner) == "string" and world.title_card.banner ~= "" then
                    if sa3.ui ~= nil and sa3.ui.load_image ~= nil then
                        s.banner_img = sa3.ui.load_image(world.title_card.banner)
                    end
                end
            end
        end
        if act ~= nil and type(act.emblem) == "string" and act.emblem ~= "" then
            if sa3.ui ~= nil and sa3.ui.load_image ~= nil then
                s.emblem_img = sa3.ui.load_image(act.emblem)
            end
        end
    end,

    update = function(ctx)
        local s = ctx.state
        s.timer = s.timer + 1
        if s.timer >= s.total then
            s.done = true
            ctx:close()
        end
    end,

    draw = function(ctx, hud)
        local s = ctx.state
        if s.done then
            return
        end
        if s.custom_draw ~= nil then
            s.custom_draw(ctx, s.world, s.act, {
                team_size = s.team_size,
                leader_id = s.leader_id,
                partner_id = s.partner_id,
                leader_name = s.leader_name,
                partner_name = s.partner_name,
                timer = s.timer,
                total = s.total,
            })
            return
        end

        local ui = sa3.ui
        if ui == nil then
            return
        end
        local lay = (ctx.def and ctx.def.layout) or {}
        local w = (hud and hud.width) or 426
        local h = (hud and hud.height) or 240

        -- Slide offset in/out
        local slide_x = 0
        if s.timer < s.fade_in then
            local p = 1.0 - (s.timer / math.max(1, s.fade_in))
            slide_x = math.floor(w * p)
        elseif s.timer > s.fade_in + s.hold then
            local p = (s.timer - s.fade_in - s.hold) / math.max(1, s.slide_out)
            slide_x = -math.floor(w * p)
        end

        -- Fullscreen backdrop during initial fade-in
        if s.timer < s.fade_in then
            ui.fill_rect(0, 0, w, h, lay.bg_color or "#101828")
        end

        local by = lay.banner_y or 88
        local bh = lay.banner_h or 30
        if s.banner_img ~= nil then
            ui.draw_image(s.banner_img, slide_x, by)
        else
            ui.fill_rect(slide_x, by, w, bh, lay.band_color or "#ffffff")
            ui.draw_text(s.world_name, slide_x + math.floor(w * 0.5) - (#s.world_name * 4), by + 10, lay.text_color or "#101828")
        end

        -- Act emblem (supports act 1..N including act 4+)
        local ay = lay.act_y or 122
        local ax = w - (lay.act_x_offset or 44) - (#s.act_name * 8) - slide_x
        if s.emblem_img ~= nil then
            ui.draw_image(s.emblem_img, ax, ay)
        else
            ui.fill_rect(ax - 6, ay - 2, (#s.act_name * 8) + 12, 14, lay.accent_color or "#ffd028")
            ui.draw_text(s.act_name, ax, ay + 2, lay.text_color or "#101828")
        end

        -- Solo or Duo character banner
        local ty = lay.team_y or 142
        local tx = w - 20 - (#s.team_banner * 8) - slide_x
        ui.draw_text(s.team_banner, tx, ty, lay.sub_text_color or "#ffffff")
    end,

    destroy = function(ctx)
        ctx.state.done = true
    end,
}
