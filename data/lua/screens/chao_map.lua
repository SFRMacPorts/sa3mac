-- Chao Map Screen (`chao_map`).
-- Registered in sa3.screens as "chao_map" (auto-loaded from screens/chao_map.lua).
-- Uses exact GBA tilemaps, scrolling, Chao sprites, and Chaos Emerald sprites
-- matching src/game/sa3/chao_map.c (and /tmp/sa3_decomp_ref/src/game/sa3/chao_map.c).
-- If a mod adds custom worlds beyond the 7 vanilla zones (or sets use_custom_list = true),
-- falls back to a scrollable multi-world collectible tracker.

-- GBA display / BG register constants matching chao_map.c: ChaoMap_InitBackgrounds
local DISPCNT_CHAOMAP = 0x1740 -- MODE_0 | OBJ_1D_MAP | BG0_ON | BG1_ON | BG2_ON | OBJ_ON
local BGCNT_BG0       = 0x0700 -- CHARBASE(0) | SCREENBASE(7)  | 16COLOR | TXT256x256 | PRIORITY(0)
local BGCNT_BG1       = 0x8E06 -- CHARBASE(1) | SCREENBASE(14) | 16COLOR | TXT256x512 | PRIORITY(2)
local BGCNT_BG2       = 0x970B -- CHARBASE(2) | SCREENBASE(23) | 16COLOR | TXT256x512 | PRIORITY(3)

-- Tilemap IDs (include/constants/tilemaps.h)
local TM_NOTIF_BY_LANG = {
    [0] = 447, -- TILEMAP_NOTIFICATION_CHAO_MAP_JP
    [1] = 448, -- TILEMAP_NOTIFICATION_CHAO_MAP_EN
    [2] = 449, -- TILEMAP_NOTIFICATION_CHAO_MAP_DE
    [3] = 450, -- TILEMAP_NOTIFICATION_CHAO_MAP_FR
    [4] = 451, -- TILEMAP_NOTIFICATION_CHAO_MAP_ES
    [5] = 452, -- TILEMAP_NOTIFICATION_CHAO_MAP_IT
}
local TILEMAP_CHAO_MAP_LIST = 453
local TILEMAP_CHAO_MAP_BG   = 454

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

-- kChaoPoseAnims[6][2] (src/game/sa3/interactables/chao.c)
local CHAO_ANIMS = {
    [0] = 1001, -- ANIMATION_CHAO_NEUTRAL
    [1] = 1002, -- ANIMATION_CHAO_UNSURE
    [2] = 1003, -- ANIMATION_CHAO_LOOK_OUT
    [3] = 1004, -- ANIMATION_CHAO_SITTING
    [4] = 1005, -- ANIMATION_CHAO_STANDING
    [5] = 1006, -- ANIMATION_CHAO_WALKING
}
local ANIMATION_CHAOS_EMERALD_BIG = 854

-- Display order of the 10 Chao per zone (chao_map.c: chaoIds[10])
local CHAO_IDS = { 0, 2, 4, 6, 8, 1, 3, 5, 7, 9 }

-- kChaoPlaygroundPlacement[7][10][0]: Chao animation kind (0..5) per zone & display slot
local CHAO_KINDS = {
    [0] = { 3, 4, 5, 0, 1, 2, 0, 4, 3, 5 }, -- ZONE_1
    [1] = { 3, 4, 0, 1, 5, 3, 4, 2, 3, 1 }, -- ZONE_2
    [2] = { 0, 0, 1, 4, 3, 1, 2, 4, 1, 5 }, -- ZONE_3
    [3] = { 3, 4, 2, 0, 5, 1, 4, 2, 0, 3 }, -- ZONE_4
    [4] = { 3, 4, 0, 1, 2, 5, 2, 1, 5, 4 }, -- ZONE_5
    [5] = { 1, 3, 4, 0, 2, 4, 0, 5, 3, 5 }, -- ZONE_6
    [6] = { 0, 3, 4, 3, 2, 1, 5, 3, 4, 4 }, -- ZONE_7
}

local MAX_SCROLL_Y = 0xD4 -- 212

local function get_language(params)
    local lang = params and tonumber(params.language) or nil
    if lang == nil and sa3.save then
        if type(sa3.save.get_language) == "function" then
            local ok, v = pcall(sa3.save.get_language)
            if ok and type(v) == "number" then lang = v end
        elseif tonumber(sa3.save.language) then
            lang = tonumber(sa3.save.language)
        end
    end
    lang = tonumber(lang) or 1
    if lang < 0 or lang > 5 then lang = 1 end
    return lang
end

local function get_zone_chao_mask(zone)
    if sa3.save and sa3.save.get_chao then
        local ok, mask = pcall(sa3.save.get_chao, sa3.save, zone)
        if ok and type(mask) == "number" then
            return mask
        end
    end
    return 0
end

local function get_emerald_mask(params)
    if params and type(params.emerald_mask) == "number" then
        return params.emerald_mask
    end
    if sa3.save and type(sa3.save.collected_emeralds) == "number" then
        return sa3.save.collected_emeralds
    end
    if sa3.emeralds and type(sa3.emeralds.mask) == "function" then
        local ok, m = pcall(sa3.emeralds.mask)
        if ok and type(m) == "number" then return m end
    end
    return 0
end

local function collect_custom_worlds()
    local out = {}
    if sa3.worlds == nil or sa3.worlds.list == nil then
        return out
    end
    for _, wid in ipairs(sa3.worlds.list()) do
        local w = sa3.worlds.get(wid)
        if w ~= nil and not w.is_hub then
            local col = w.collectibles or {}
            local chao_total = col.chao or 0
            local sring_total = col.special_rings or 0
            if chao_total > 0 or sring_total > 0 then
                out[#out + 1] = {
                    id = wid,
                    name = w.name or wid,
                    zone_number = w.zone_number,
                    order = w.order or #out,
                    chao_total = chao_total,
                    sring_total = sring_total,
                }
            end
        end
    end
    table.sort(out, function(a, b)
        return (a.order or 0) < (b.order or 0)
    end)
    return out
end

local function world_collectible_counts(entry)
    local chao_got = 0
    local sring_got = 0
    local save = sa3.save
    if save ~= nil then
        if save.get_chao_count ~= nil and entry.id ~= nil then
            chao_got = save.get_chao_count(entry.id) or 0
        elseif save.get_chao ~= nil and entry.zone_number ~= nil and entry.zone_number >= 0 then
            local m = save:get_chao(entry.zone_number) or 0
            while m > 0 do
                if (m & 1) ~= 0 then chao_got = chao_got + 1 end
                m = m >> 1
            end
        end
        if save.get_collectible ~= nil and entry.id ~= nil then
            sring_got = tonumber(save.get_collectible("special_keys", entry.id)) or 0
        elseif save.get_special_keys ~= nil and entry.zone_number ~= nil and entry.zone_number >= 0 then
            sring_got = save:get_special_keys(entry.zone_number) or 0
        end
    end
    return chao_got, sring_got
end

local function build_vanilla_positions()
    -- Mirrors chao_map.c: ChaoMap_SetupSprites (7 zones * 10 slots)
    local positions = {}
    for zone = 0, 6 do
        local mask = get_zone_chao_mask(zone)
        local kinds = CHAO_KINDS[zone]
        for i = 0, 9 do
            local chao_id = CHAO_IDS[i + 1]
            local base_x, base_y, col
            if i < 5 then
                base_x = 0x38
                base_y = 0x10
                col = i
            else
                base_x = 0x4A
                base_y = 0x20
                col = i - 5
            end
            local idx = zone * 10 + i
            if (mask & (1 << chao_id)) ~= 0 then
                local kind = kinds[i + 1]
                local y_adj = (kind > 2) and 8 or 0
                positions[idx] = {
                    present = true,
                    kind = kind,
                    y_adj = y_adj,
                    x = base_x + col * 32,
                    y = base_y + (zone * 48 + 32),
                }
            else
                positions[idx] = { present = false }
            end
        end
    end
    return positions
end

local function draw_vanilla_sprites(ctx, s)
    -- Mirrors chao_map.c: ChaoMap_DrawSprites
    local z_start = (s.current_row > 4) and 4 or s.current_row
    local i_start = z_start * 10
    local i_end = math.min((z_start + 4) * 10, 70) - 1
    local scroll_y = s.scroll_y
    local positions = s.positions

    for kind = 0, 5 do
        local spr = s.chao_sprs[kind]
        if spr ~= nil then
            spr:update()
            for idx = i_start, i_end do
                local p = positions[idx]
                if p and p.present and p.kind == kind then
                    spr:draw(p.x, (p.y + p.y_adj) - scroll_y, { update = false })
                end
            end
        else
            for idx = i_start, i_end do
                local p = positions[idx]
                if p and p.present and p.kind == kind then
                    ctx:draw_gba_sprite(CHAO_ANIMS[kind], 0, p.x, (p.y + p.y_adj) - scroll_y, {
                        oam_flags = kind << 6,
                        frame_flags = 0x2000,
                        key = "chao_" .. idx,
                    })
                end
            end
        end
    end

    local emask = s.emerald_mask
    for z = 0, 6 do
        if (emask & (1 << z)) ~= 0 then
            local ey = (z * 48) - (scroll_y - 0x38)
            local espr = s.emerald_sprs[z]
            if espr ~= nil then
                espr:draw(120, ey, { update = false })
            else
                ctx:draw_gba_sprite(ANIMATION_CHAOS_EMERALD_BIG, z, 120, ey, {
                    oam_flags = 0,
                    frame_flags = 0x1000,
                    static_frame = true,
                    key = "emerald_" .. z,
                })
            end
        end
    end
end

return {
    use_custom_list = false,
    layout = {
        visible_rows = 6,
        list_x = 20,
        list_y = 44,
        row_h = 26,
        bg_color = "#102030",
        panel_color = "#1c334a",
        highlight_color = "#ffd028",
        text_color = "#ffffff",
        dim_color = "#9ec2e0",
        complete_color = "#6ef08c",
    },

    init = function(ctx, params)
        local cfg = ctx.config or {}
        local p = params or {}
        local worlds = collect_custom_worlds()
        local custom_mode = (cfg.use_custom_list == true) or (#worlds > 7)

        if custom_mode then
            ctx.state = {
                custom_mode = true,
                worlds = worlds,
                index = 1,
                scroll = 0,
                on_close = p.on_close,
            }
            return
        end

        local lang = get_language(p)
        local notif_tm = TM_NOTIF_BY_LANG[lang] or TM_NOTIF_BY_LANG[1]

        -- Set up exact GBA Chao Map backgrounds (chao_map.c: ChaoMap_InitBackgrounds)
        ctx:set_dispcnt(DISPCNT_CHAOMAP)
        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_scroll(1, 0, 0)
        ctx:bg_scroll(2, 0, 0)

        ctx:bg_load_tilemap(0, notif_tm, 0x0000, 0x3800, 0, 32, 32)
        ctx:bg_load_tilemap(1, TILEMAP_CHAO_MAP_LIST, 0x4000, 0x7000, 1, 32, 64)
        ctx:bg_load_tilemap(2, TILEMAP_CHAO_MAP_BG, 0x8000, 0xB800, 2, 32, 32)

        local chao_sprs = {}
        local emerald_sprs = {}
        if sa3.ui and sa3.ui.hud_sprite then
            for kind = 0, 5 do
                chao_sprs[kind] = sa3.ui.hud_sprite(CHAO_ANIMS[kind], 0, {
                    oam_flags = kind << 6,
                    frame_flags = 0x2000,
                    speed = 0x10,
                })
            end
            for z = 0, 6 do
                local es = sa3.ui.hud_sprite(ANIMATION_CHAOS_EMERALD_BIG, z, {
                    oam_flags = 0,
                    frame_flags = 0x1000,
                    speed = 0x10,
                })
                es:update()
                emerald_sprs[z] = es
            end
        end

        ctx.state = {
            custom_mode = false,
            current_row = 0,
            target_row = 0,
            scroll_y = 0,
            target_scroll_y = 0,
            scrolling = false,
            positions = build_vanilla_positions(),
            emerald_mask = get_emerald_mask(p),
            chao_sprs = chao_sprs,
            emerald_sprs = emerald_sprs,
            on_close = p.on_close,
        }
    end,

    update = function(ctx)
        local s = ctx.state
        local inp = sa3.input
        if s == nil then return end

        if s.custom_mode then
            if inp == nil then return end
            local lay = (ctx.config and ctx.config.layout) or {}
            local _, vh = 426, 240
            if ctx.viewport then _, vh = ctx:viewport() end
            local ly = lay.list_y or ((vh < 200) and 28 or 44)
            local rh = lay.row_h or ((vh < 200) and 20 or 26)
            local fit = math.max(2, (vh - ly - 10) // rh)
            local max_vis = math.min(lay.visible_rows or 6, fit)
            if inp.pressed("select") or inp.action_pressed("cancel") then
                if type(s.on_close) == "function" then
                    s.on_close()
                else
                    ctx:close()
                end
                return
            end
            if #s.worlds == 0 then return end
            if inp.action_pressed("up") or inp.repeated("up") then
                s.index = ((s.index - 2) % #s.worlds) + 1
            elseif inp.action_pressed("down") or inp.repeated("down") then
                s.index = (s.index % #s.worlds) + 1
            end
            if s.index - 1 < s.scroll then
                s.scroll = s.index - 1
            elseif s.index > s.scroll + max_vis then
                s.scroll = s.index - max_vis
            end
            return
        end

        -- Vanilla GBA Chao Map state machine (ChaoMap_TaskBrowse / ChaoMap_HandleScrollInput / ChaoMap_TaskScroll)
        if s.scrolling then
            if s.target_scroll_y < s.scroll_y then
                s.scroll_y = s.scroll_y - 4
                if s.target_scroll_y > s.scroll_y then
                    s.scroll_y = s.target_scroll_y
                end
            elseif s.target_scroll_y > s.scroll_y then
                s.scroll_y = s.scroll_y + 4
                if s.target_scroll_y < s.scroll_y then
                    s.scroll_y = s.target_scroll_y
                end
            end
            ctx:bg_scroll(1, 0, s.scroll_y)
            draw_vanilla_sprites(ctx, s)
            if s.target_scroll_y == s.scroll_y then
                s.current_row = s.target_row
                s.scrolling = false
            end
            return
        end

        if inp ~= nil then
            local up_held = inp.held("up")
            local down_held = inp.held("down")
            if up_held or down_held then
                if up_held and s.current_row > 0 then
                    s.target_row = s.target_row - 1
                    s.current_row = s.target_row
                end
                if down_held and s.current_row < 5 then
                    s.target_row = s.target_row + 1
                end
                s.target_scroll_y = s.target_row * 0x30
                if s.target_scroll_y > MAX_SCROLL_Y then
                    s.target_scroll_y = MAX_SCROLL_Y
                end
                s.scrolling = true
            end

            if inp.pressed("select") then
                if type(s.on_close) == "function" then
                    s.on_close()
                else
                    ctx:close()
                end
                return
            end
        end

        draw_vanilla_sprites(ctx, s)
    end,

    draw = function(ctx, hud)
        local s = ctx.state
        if not s or not s.custom_mode or hud == nil then
            return
        end
        local lay = (ctx.config and ctx.config.layout) or {}
        local w = hud.width or 426
        local h = hud.height or 240
        local compact = (w < 340 or h < 200)
        local lx = lay.list_x or (compact and 8 or 20)
        local ly = lay.list_y or ((h < 200) and 28 or 44)
        local rh = lay.row_h or ((h < 200) and 20 or 26)
        local fit = math.max(2, (h - ly - 10) // rh)
        local max_vis = math.min(lay.visible_rows or 6, fit)

        local c_bg = resolve_color(hud, lay.bg_color, hud:rgb(16, 32, 48))
        local c_panel = resolve_color(hud, lay.panel_color, hud:rgb(28, 51, 74))
        local c_hi = resolve_color(hud, lay.highlight_color, hud:rgb(255, 208, 40))
        local c_text = resolve_color(hud, lay.text_color, hud:rgb(255, 255, 255))
        local c_dim = resolve_color(hud, lay.dim_color, hud:rgb(158, 194, 224))
        local c_done = resolve_color(hud, lay.complete_color, hud:rgb(110, 240, 140))
        local c_black = hud:rgb(0, 0, 0)

        hud:fill_rect(0, 0, w, h, c_bg)
        local title = compact and "CHAO MAP" or "CHAO & COLLECTIBLE MAP"
        hud:draw_text(lx, compact and 8 or 14, title, c_hi, c_black)
        local page_info = string.format("%d / %d", math.min(s.index, #s.worlds), #s.worlds)
        hud:draw_text(w - (#page_info * 6) - lx, compact and 8 or 14, page_info, c_dim, c_black)
        local panel_w = w - (lx * 2) + 8
        hud:fill_rect(lx - 4, ly - 4, panel_w, max_vis * rh + 8, c_panel)

        for row = 0, max_vis - 1 do
            local wi = s.scroll + row + 1
            local entry = s.worlds[wi]
            if entry ~= nil then
                local y = ly + row * rh
                local chao_got, sring_got = world_collectible_counts(entry)
                local col = (wi == s.index) and c_hi or c_text
                local prefix = (wi == s.index) and "> " or "  "
                local chao_col = (chao_got >= entry.chao_total and entry.chao_total > 0) and c_done or c_dim
                local stats = compact
                    and string.format("C:%d/%d K:%d/%d", chao_got, entry.chao_total, sring_got, entry.sring_total)
                    or string.format("CHAO %d/%d   KEYS %d/%d", chao_got, entry.chao_total, sring_got, entry.sring_total)
                local stats_w = #stats * 6 + 6
                local name_lbl = prefix .. entry.name
                local max_name_chars = math.max(6, (panel_w - stats_w - 10) // 6)
                if #name_lbl > max_name_chars then name_lbl = name_lbl:sub(1, max_name_chars) end
                local text_y = y + math.max(2, (rh - 10) // 2)
                hud:draw_text(lx, text_y, name_lbl, col, c_black)
                hud:draw_text(w - lx - stats_w + 4, text_y, stats, chao_col, c_black)
            end
        end
    end,

    destroy = function(ctx)
        ctx.state = nil
    end,
}
