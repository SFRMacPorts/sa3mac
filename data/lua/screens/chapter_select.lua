-- Chapter Select Screen (Step 6D; sa3.screens + sa3.ui).
-- Overwritable layout fields live at top level (readable via ctx.config).

local DEFAULT_CHAPTERS = {
    { id = "sa3_main", name = "SONIC ADVANCE 3", subtitle = "7 Zones + Altar Emerald", unlocked = true },
}

local function build_chapters(params)
    if params and type(params.chapters) == "table" and #params.chapters > 0 then
        return params.chapters
    end
    if sa3.campaigns and sa3.campaigns.list then
        local ids = sa3.campaigns.list()
        if ids and #ids > 0 then
            local out = {}
            for i = 1, #ids do
                local c = sa3.campaigns.get and sa3.campaigns.get(ids[i]) or nil
                out[#out + 1] = {
                    id = ids[i],
                    name = (c and c.name) or ids[i],
                    subtitle = (c and c.description) or "",
                    unlocked = true,
                }
            end
            return out
        end
    end
    return DEFAULT_CHAPTERS
end

return {
    title = "CHAPTER SELECT",
    margin_x = 24,
    margin_y = 32,
    row_height = 24,

    init = function(ctx, params)
        local st = ctx.state
        st.chapters = build_chapters(params)
        st.cursor = 1
        if sa3.save and sa3.save.get_bookmark then
            local bm = sa3.save.get_bookmark()
            if bm and bm.chapter then
                for i = 1, #st.chapters do
                    if st.chapters[i].id == bm.chapter then
                        st.cursor = i
                        break
                    end
                end
            end
        end
    end,

    update = function(ctx)
        local st = ctx.state
        local count = #st.chapters
        if count == 0 then
            return
        end
        if sa3.input and sa3.input.pressed then
            if sa3.input.pressed("up") then
                st.cursor = (st.cursor > 1) and (st.cursor - 1) or count
            elseif sa3.input.pressed("down") then
                st.cursor = (st.cursor < count) and (st.cursor + 1) or 1
            elseif sa3.input.pressed("confirm") or sa3.input.pressed("start") then
                local ch = st.chapters[st.cursor]
                if ch and ch.unlocked ~= false then
                    if sa3.save and sa3.save.set_bookmark then
                        sa3.save.set_bookmark({ chapter = ch.id })
                        if sa3.save.save then
                            sa3.save.save()
                        end
                    end
                    local params = ctx.params
                    ctx:close()
                    if params and type(params.on_select) == "function" then
                        params.on_select(ch)
                    elseif sa3.screens and sa3.screens.open then
                        sa3.screens.open("world_map", { chapter = ch.id })
                    end
                end
            elseif sa3.input.pressed("cancel") then
                ctx:close()
            end
        end
    end,

    draw = function(ctx)
        if not sa3.ui then
            return
        end
        local cfg = ctx.config or {}
        local st = ctx.state
        local mx = cfg.margin_x or 24
        local my = cfg.margin_y or 32
        local rh = cfg.row_height or 24
        if sa3.ui.fill_rect then
            sa3.ui.fill_rect(0, 0, 240, 160, "#101830")
        end
        if sa3.ui.draw_text then
            sa3.ui.draw_text(cfg.title or "CHAPTER SELECT", mx, 10, "#ffffff")
            for i = 1, #st.chapters do
                local ch = st.chapters[i]
                local y = my + (i - 1) * rh
                local sel = (i == st.cursor)
                local prefix = sel and "> " or "  "
                local col = (ch.unlocked == false) and "#666677" or (sel and "#ffdd44" or "#dce4ff")
                sa3.ui.draw_text(prefix .. (ch.name or ch.id), mx, y, col)
            end
        end
    end,
}
