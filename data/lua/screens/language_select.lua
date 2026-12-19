-- Language Select Screen (`language_select`).
-- 1:1 GBA parity port of src/game/sa3/options/language.c for vanilla boot & 6-language
-- selection, plus a clean scrollable HUD list when custom/modded languages are registered.

local DISPCNT_LANG = 0x3341 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | OBJ_ON | WIN0_ON
local BGCNT_BG0    = 0x0603 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(3) | 16COLOR | TXT256x256
local BGCNT_BG1    = 0x5E06 -- SCREENBASE(30) | CHARBASE(1) | PRIORITY(2) | 16COLOR | TXT512x256

local TM_OPT_BG0 = 349
local TM_OPT_BG1 = 350

-- Authentic GBA Language Select sprites (language.c: kOptionsMenuCursorAnim..kLanguageSelectLabelAnims)
local ANIMATION_LANG_LABELS = 1026 -- variants 0..5 = JP, EN, DE, FR, ES, IT
local ANIMATION_OUTLINE     = 1031 -- variant 5 (kOptionsMenuCursorAnim)
local LANG_HDR_BY_LANG      = {
    [0] = { 1026, 6 },
    [1] = { 1075, 0 },
    [2] = { 1076, 0 },
    [3] = { 1077, 0 },
    [4] = { 1079, 0 },
    [5] = { 1078, 0 },
}
local BOOT_CTRL_BY_LANG = {
    [0] = { 1026, 13 }, -- JP
    [1] = { 1075, 1 },  -- non-JP
}
local SUB_CTRL_ANIM_BY_LANG = { [0] = 1032, [1] = 1095, [2] = 1096, [3] = 1097, [4] = 1099, [5] = 1098 }

local VISIBLE_ROWS = 6
local ROW_HEIGHT   = 16

local function rgb(r, g, b)
    if sa3 and sa3.ui and sa3.ui.rgb then
        return sa3.ui.rgb(r, g, b)
    end
    return ((r >> 3) & 0x1F) | (((g >> 3) & 0x1F) << 5) | (((b >> 3) & 0x1F) << 10)
end

local function play_sfx(id)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local VANILLA_ASCII_NAMES = {
    jp = "JAPANESE",
    en = "ENGLISH",
    de = "DEUTSCH",
    fr = "FRANCAIS",
    es = "ESPANOL",
    it = "ITALIANO",
}

local function to_ascii_display(id, name)
    if type(name) == "string" and name ~= "" and not name:find("[\128-\255]") then
        return name
    end
    if type(id) == "string" and VANILLA_ASCII_NAMES[id] then
        return VANILLA_ASCII_NAMES[id]
    end
    if type(name) == "string" and name ~= "" then
        local out = name
        out = out:gsub("\195\135", "C"):gsub("\195\167", "c")
        out = out:gsub("\195\145", "N"):gsub("\195\177", "n")
        out = out:gsub("\195[\128-\133]", "A"):gsub("\195[\160-\165]", "a")
        out = out:gsub("\195[\136-\139]", "E"):gsub("\195[\168-\171]", "e")
        out = out:gsub("\195[\140-\143]", "I"):gsub("\195[\172-\175]", "i")
        out = out:gsub("\195[\146-\150]", "O"):gsub("\195[\178-\182]", "o")
        out = out:gsub("\195[\153-\156]", "U"):gsub("\195[\185-\188]", "u")
        if not out:find("[\128-\255]") and out ~= "" then
            return out
        end
    end
    return tostring(id or ""):upper()
end

local function load_languages()
    local list = {}
    if sa3 and sa3.languages and sa3.languages.list then
        local ok, codes = pcall(sa3.languages.list)
        if ok and type(codes) == "table" then
            for i = 1, #codes do
                local code = codes[i]
                local def = nil
                if sa3.languages.get then
                    local gok, d = pcall(sa3.languages.get, code)
                    if gok and type(d) == "table" then def = d end
                end
                local name = (def and type(def.name) == "string" and def.name ~= "") and def.name or tostring(code):upper()
                local fallback = (def and type(def.fallback) == "string" and def.fallback ~= "") and def.fallback or "en"
                local is_vanilla = (def and def.slot ~= nil)
                list[#list + 1] = { id = code, name = name, fallback = fallback, is_vanilla = is_vanilla }
            end
        end
    end
    if #list == 0 then
        list = {
            { id = "jp", name = "JAPANESE", fallback = "en", is_vanilla = true },
            { id = "en", name = "ENGLISH",  fallback = "en", is_vanilla = true },
            { id = "de", name = "DEUTSCH",  fallback = "en", is_vanilla = true },
            { id = "fr", name = "FRANCAIS", fallback = "en", is_vanilla = true },
            { id = "es", name = "ESPANOL",  fallback = "en", is_vanilla = true },
            { id = "it", name = "ITALIANO", fallback = "en", is_vanilla = true },
        }
    end
    return list
end

local function apply_custom_language(code, save_to_disk)
    if sa3 and sa3.languages and sa3.languages.set_current then
        pcall(sa3.languages.set_current, code)
    end
    if sa3 and sa3.save then
        if type(sa3.save.set_language_id) == "function" then
            pcall(sa3.save.set_language_id, code)
        elseif type(sa3.save.set_language) == "function" then
            pcall(sa3.save.set_language, code)
        end
        if save_to_disk and type(sa3.save.save) == "function" then
            pcall(sa3.save.save)
        end
    end
end

local function clamp_scroll(cursor, scroll, total)
    if total <= VISIBLE_ROWS then return 0 end
    local s = scroll
    if cursor - 1 < s then
        s = cursor - 1
    elseif cursor - 1 >= s + VISIBLE_ROWS then
        s = cursor - VISIBLE_ROWS
    end
    local max_s = total - VISIBLE_ROWS
    if s < 0 then s = 0 end
    if s > max_s then s = max_s end
    return s
end

return {
    init = function(ctx, params)
        local mode = (type(params) == "table" and params.mode) or "boot"
        local is_boot = (mode == "boot")
        local has_custom = sa3.ui and sa3.ui.options_save_action and sa3.ui.options_save_action("has_custom_languages")
        local use_custom_ui = has_custom or (mode == "custom")

        local cur_slot = (sa3.save and tonumber(sa3.save.language)) or 1
        if cur_slot < 0 or cur_slot > 5 then cur_slot = 1 end
        cur_slot = math.floor(cur_slot)

        local entries = load_languages()
        local cur_code = "en"
        if sa3 and sa3.save and type(sa3.save.get_language_id) == "function" then
            local ok, v = pcall(sa3.save.get_language_id)
            if ok and type(v) == "string" and v ~= "" then cur_code = v end
        elseif sa3 and sa3.languages and type(sa3.languages.current) == "function" then
            local ok, v = pcall(sa3.languages.current)
            if ok and type(v) == "string" and v ~= "" then cur_code = v end
        end

        local cursor = 1
        for i = 1, #entries do
            if entries[i].id == cur_code then
                cursor = i
                break
            end
        end

        ctx.state = {
            mode = mode,
            is_boot = is_boot,
            use_custom_ui = use_custom_ui,
            back_screen = (type(params) == "table" and params.back_screen) or nil,
            slot = cur_slot,
            moved = false,
            bg0_x = 0,
            bg0_y = 0,
            -- Custom-list UI state
            entries = entries,
            cursor = cursor,
            scroll = clamp_scroll(cursor, 0, #entries),
            initial_code = entries[cursor] and entries[cursor].id or cur_code,
            phase = (is_boot and use_custom_ui) and "fade_in" or "active",
            fade = (is_boot and use_custom_ui) and 16 or 0,
        }

        if is_boot or (not use_custom_ui and not (sa3.screens and sa3.screens.is_open and sa3.screens.is_open("options"))) then
            if sa3.ui and sa3.ui.options_init_assets then
                sa3.ui.options_init_assets()
            end
            ctx:set_dispcnt(DISPCNT_LANG)
            ctx:set_bgcnt(0, BGCNT_BG0)
            ctx:bg_scroll(0, 0, 0)
            ctx:bg_load_tilemap(0, TM_OPT_BG0, 0x0000, 0x3000, 0, 32, 32)

            ctx:set_bgcnt(1, BGCNT_BG1)
            ctx:bg_scroll(1, 0, -10)
            ctx:bg_load_tilemap(1, TM_OPT_BG1, 0x4000, 0xF000, 1, 30, 20)

            ctx:set_win(0, 0, 240, 0, 160, 0x3F, 0x1F)
            ctx:set_blend(0x3FFF, 0, use_custom_ui and 16 or 0)
        end
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        if st.is_boot or (not st.use_custom_ui and not (sa3.screens and sa3.screens.is_open and sa3.screens.is_open("options"))) then
            st.bg0_x = st.bg0_x + 0x180
            st.bg0_y = st.bg0_y - 0x180
            ctx:bg_scroll(0, st.bg0_x >> 8, st.bg0_y >> 8)
        end

        -- 1:1 Vanilla GBA Language Select (without custom languages)
        if not st.use_custom_ui then
            if sa3.input and (sa3.input.pressed("a") or sa3.input.pressed("start")) then
                play_sfx(0x6A) -- SFX_SELECT
                if sa3.save and sa3.save.set_language then
                    sa3.save.set_language(st.slot)
                end
                if sa3.ui and sa3.ui.options_save_action then
                    sa3.ui.options_save_action("sync_lang_from_slot", st.slot)
                end
                if st.is_boot then
                    ctx:close("none")
                    sa3.screens.open("name_entry", { mode = "boot", mode_id = 0 }, 0x101)
                elseif st.back_screen then
                    ctx:close(st.back_screen)
                else
                    ctx:close("none")
                end
                return
            end

            if not st.is_boot and sa3.input and sa3.input.pressed("b") then
                play_sfx(0x6B)
                if st.back_screen then
                    ctx:close(st.back_screen)
                else
                    ctx:close("none")
                end
                return
            end

            if sa3.input and (sa3.input.repeated("up") or sa3.input.repeated("down")) then
                play_sfx(0x6C) -- SFX_DPAD_SELECT
                st.moved = true
                if sa3.input.repeated("up") then
                    st.slot = (st.slot == 0) and 5 or (st.slot - 1)
                else
                    st.slot = (st.slot == 5) and 0 or (st.slot + 1)
                end
            end

            local bg1x, bg1y = 0, -10
            if sa3.ui and sa3.ui.gba_bg_scroll_get then
                bg1x, bg1y = sa3.ui.gba_bg_scroll_get(1)
            end
            local bx = 40 - bg1x
            local by = 38 - bg1y

            -- Language row sprites (kLanguageSelectButtonAnims)
            for i = 0, 5 do
                ctx:draw_gba_sprite(ANIMATION_LANG_LABELS, i, bx, by + i * 16, {
                    oam_flags = 0x40,
                    colors = (i == st.slot) and "options.row0" or "options.row1",
                    key = "lang_row_" .. i,
                })
            end

            -- Header (kLanguageSelectLabelAnims)
            -- Before first D-Pad move, boot CpuFastCopy(kOptionsMenuBackdropPalette, gObjPaletteShadow) applies options.row0.
            local hdr = LANG_HDR_BY_LANG[st.slot] or LANG_HDR_BY_LANG[1]
            local hdr_opts = { oam_flags = 0, key = "lang_hdr" }
            if st.is_boot and not st.moved then
                hdr_opts.colors = "options.row0"
            end
            ctx:draw_gba_sprite(hdr[1], hdr[2], 120 - bg1x, 26 - bg1y, hdr_opts)

            -- Controls footer (kLanguageSelectCaptionAnims on boot, kOptionsControlsHintTiles in options)
            if st.is_boot then
                local ctrl = BOOT_CTRL_BY_LANG[(st.slot == 0) and 0 or 1]
                ctx:draw_gba_sprite(ctrl[1], ctrl[2], 120 - bg1x, 140 - bg1y, {
                    oam_flags = 0,
                    key = "lang_ctrl",
                })
            else
                ctx:draw_gba_sprite(SUB_CTRL_ANIM_BY_LANG[st.slot] or 1095, 0, 120 - bg1x, 140 - bg1y, {
                    oam_flags = 0,
                    key = "lang_ctrl",
                })
            end

            -- Outline highlight box (kOptionsMenuCursorAnim)
            ctx:draw_gba_sprite(ANIMATION_OUTLINE, 5, bx - 1, by + st.slot * 16 + 1, {
                oam_flags = 0,
                key = "lang_outline",
            })
            return
        end

        -- Custom/modded language list mode
        if st.phase == "fade_in" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade > 0 then
                st.fade = st.fade - 1
            else
                ctx:set_blend(0, 0, 0)
                st.phase = "active"
            end
            return
        elseif st.phase == "fade_out" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade < 16 then
                st.fade = st.fade + 1
            else
                ctx:close("none")
                if st.is_boot then
                    sa3.screens.open("name_entry", { mode = "boot", mode_id = 0 }, 0x101)
                elseif st.back_screen then
                    sa3.screens.open(st.back_screen, {}, 0x100)
                end
            end
            return
        end

        local total = #st.entries
        if sa3.input and (sa3.input.pressed("up") or sa3.input.repeated("up")) and total > 0 then
            st.cursor = ((st.cursor - 2) % total) + 1
            st.scroll = clamp_scroll(st.cursor, st.scroll, total)
            play_sfx(0x6C)
        elseif sa3.input and (sa3.input.pressed("down") or sa3.input.repeated("down")) and total > 0 then
            st.cursor = (st.cursor % total) + 1
            st.scroll = clamp_scroll(st.cursor, st.scroll, total)
            play_sfx(0x6C)
        elseif sa3.input and (sa3.input.pressed("a") or sa3.input.pressed("start")) then
            local sel = st.entries[st.cursor]
            if sel ~= nil then
                apply_custom_language(sel.id, st.mode ~= "options_sub")
            end
            play_sfx(0x6A)
            if st.is_boot then
                st.fade = 0
                st.phase = "fade_out"
            elseif st.back_screen then
                ctx:close(st.back_screen)
            else
                ctx:close("none")
            end
        elseif not st.is_boot and sa3.input and sa3.input.pressed("b") then
            apply_custom_language(st.initial_code, false)
            play_sfx(0x6B)
            if st.back_screen then
                ctx:close(st.back_screen)
            else
                ctx:close("none")
            end
        end
    end,

    draw = function(ctx, hud)
        local st = ctx.state
        if st == nil or not st.use_custom_ui or hud == nil then
            return
        end
        local w = hud.width or 240
        local h = hud.height or 160

        local c_bg     = rgb(16, 24, 56)
        local c_border = rgb(120, 184, 248)
        local c_hi_bg  = rgb(40, 72, 136)
        local c_hi_bd  = rgb(248, 216, 64)
        local c_text   = rgb(248, 248, 248)
        local c_dim    = rgb(176, 192, 224)
        local c_gold   = rgb(248, 216, 64)
        local c_black  = rgb(0, 0, 0)

        local box_w = math.min(208, w - 16)
        local box_h = math.min(132, h - 8)
        local box_x = (w - box_w) // 2
        local box_y = (h - box_h) // 2
        local vis_rows = math.max(2, math.min(VISIBLE_ROWS, (box_h - 36) // ROW_HEIGHT))
        st.scroll = math.max(0, math.min(st.scroll, math.max(0, #st.entries - vis_rows)))
        if st.cursor - 1 < st.scroll then st.scroll = st.cursor - 1
        elseif st.cursor > st.scroll + vis_rows then st.scroll = st.cursor - vis_rows end

        hud:fill_rect(box_x, box_y, box_w, box_h, c_bg, 228)
        hud:draw_rect(box_x, box_y, box_w, box_h, c_border, 255)

        local title = "LANGUAGE"
        if sa3 and sa3.strings and sa3.strings.t then
            local t = sa3.strings.t("LANGUAGE")
            if type(t) == "string" and t ~= "" then title = t end
        end
        hud:draw_text(box_x + 10, box_y + 7, title, {
            color = c_gold, outline = c_black, width = box_w - 20, align = "center",
        })
        hud:fill_rect(box_x + 8, box_y + 18, box_w - 16, 1, c_border, 190)

        local total = #st.entries
        local list_y = box_y + 24
        if st.scroll > 0 then
            hud:draw_text(box_x + box_w - 16, list_y - 9, "^", { color = c_gold, outline = c_black })
        end

        local last = math.min(total, st.scroll + vis_rows)
        for i = st.scroll + 1, last do
            local row_i = i - st.scroll - 1
            local ry = list_y + row_i * ROW_HEIGHT
            local entry = st.entries[i]
            local sel = (i == st.cursor)
            if sel then
                hud:fill_rect(box_x + 8, ry, box_w - 16, ROW_HEIGHT - 2, c_hi_bg, 235)
                hud:draw_rect(box_x + 8, ry, box_w - 16, ROW_HEIGHT - 2, c_hi_bd, 255)
            end
            local label = (sel and "> " or "  ") .. to_ascii_display(entry.id, entry.name)
            hud:draw_text(box_x + 12, ry + 3, label, { color = sel and c_gold or c_text, outline = c_black })
            if box_w >= 160 then
                hud:draw_text(box_x + box_w - 14 - 64, ry + 3, "[" .. to_ascii_display(entry.id, entry.id) .. "]", {
                    color = sel and c_text or c_dim, outline = c_black, width = 64, align = "right",
                })
            end
        end

        if last < total then
            hud:draw_text(box_x + box_w - 16, list_y + vis_rows * ROW_HEIGHT - 4, "v", {
                color = c_gold, outline = c_black,
            })
        end

        local hint = st.is_boot and "A: SELECT" or "A: SELECT   B: BACK"
        hud:draw_text(box_x + 10, box_y + box_h - 13, hint, {
            color = c_dim, outline = c_black, width = box_w - 20, align = "center",
        })
    end,

    destroy = function(ctx)
        if ctx.valid and ctx.state and ctx.state.is_boot then
            ctx:set_blend(0, 0, 0)
        end
        ctx.state = nil
    end,
}
