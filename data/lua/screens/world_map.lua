-- World Map Screen (Step 6D; sa3.screens + sa3.ui).
-- Displays worlds for the active chapter with Chao/Key progress from unified sa3.save.

local VANILLA_WORLDS = {
    { id = "route_99", name = "ROUTE 99" },
    { id = "sunset_hill", name = "SUNSET HILL" },
    { id = "ocean_base", name = "OCEAN BASE" },
    { id = "toy_kingdom", name = "TOY KINGDOM" },
    { id = "twinkle_snow", name = "TWINKLE SNOW" },
    { id = "cyber_track", name = "CYBER TRACK" },
    { id = "chaos_angel", name = "CHAOS ANGEL" },
}

local function build_worlds(params)
    if params and type(params.worlds) == "table" and #params.worlds > 0 then
        return params.worlds
    end
    if sa3.worlds and sa3.worlds.list then
        local ids = sa3.worlds.list()
        if ids and #ids > 0 then
            local out = {}
            for i = 1, #ids do
                local w = sa3.worlds.get and sa3.worlds.get(ids[i]) or nil
                out[#out + 1] = {
                    id = ids[i],
                    name = (w and w.name) or ids[i],
                    hub_stage = (w and (w.hub_stage or w.hub)) or nil,
                }
            end
            return out
        end
    end
    return VANILLA_WORLDS
end

return {
    title = "WORLD MAP",
    margin_x = 20,
    margin_y = 28,
    node_spacing = 16,

    init = function(ctx, params)
        local st = ctx.state
        st.worlds = build_worlds(params)
        st.cursor = 1
        if sa3.save and sa3.save.get_bookmark then
            local bm = sa3.save.get_bookmark()
            if bm and bm.world then
                for i = 1, #st.worlds do
                    if st.worlds[i].id == bm.world then
                        st.cursor = i
                        break
                    end
                end
            end
        end
    end,

    update = function(ctx)
        local st = ctx.state
        local count = #st.worlds
        if count == 0 then
            return
        end
        if sa3.input and sa3.input.pressed then
            if sa3.input.pressed("up") or sa3.input.pressed("left") then
                st.cursor = (st.cursor > 1) and (st.cursor - 1) or count
            elseif sa3.input.pressed("down") or sa3.input.pressed("right") then
                st.cursor = (st.cursor < count) and (st.cursor + 1) or 1
            elseif sa3.input.action_pressed("confirm") or sa3.input.pressed("start") then
                local w = st.worlds[st.cursor]
                if w then
                    if sa3.save and sa3.save.set_bookmark then
                        sa3.save.set_bookmark({ world = w.id, hub = w.hub_stage or "" })
                        if sa3.save.save then
                            sa3.save.save()
                        end
                    end
                    local params = ctx.params
                    ctx:close()
                    if params and type(params.on_select) == "function" then
                        params.on_select(w)
                    end
                end
            elseif sa3.input.action_pressed("cancel") then
                ctx:close()
            end
        end
    end,

    draw = function(ctx, hud)
        if hud == nil then
            return
        end
        local cfg = ctx.config or {}
        local st = ctx.state
        local mx = cfg.margin_x or 20
        local my = cfg.margin_y or 28
        local sp = cfg.node_spacing or 16
        local w = hud.width or 240
        local h = hud.height or 160
        local c_bg = hud:rgb(12, 30, 46)
        local c_white = hud:rgb(255, 255, 255)
        local c_sel = hud:rgb(102, 255, 170)
        local c_text = hud:rgb(200, 216, 232)
        local c_black = hud:rgb(0, 0, 0)

        hud:fill_rect(0, 0, w, h, c_bg)
        hud:draw_text(mx, 8, cfg.title or "WORLD MAP", c_white, c_black)
        local max_vis = math.max(2, (h - my - 6) // sp)
        local scroll = st.scroll or 0
        if st.cursor - 1 < scroll then scroll = st.cursor - 1
        elseif st.cursor > scroll + max_vis then scroll = st.cursor - max_vis end
        st.scroll = scroll
        local last = math.min(#st.worlds, scroll + max_vis)
        for i = scroll + 1, last do
            local world = st.worlds[i]
            local y = my + (i - scroll - 1) * sp
            local sel = (i == st.cursor)
            local chao = (sa3.save and sa3.save.get_chao_count and sa3.save.get_chao_count(world.id)) or 0
            local prefix = sel and "> " or "  "
            local label = string.format("%s%s  [CHAO %d]", prefix, world.name or world.id, tonumber(chao) or 0)
            hud:draw_text(mx, y, label, sel and c_sel or c_text, c_black)
        end
    end,
}
