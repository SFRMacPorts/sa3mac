-- Options Menu Screen (`options`).
-- 1:1 GBA parity port of src/game/sa3/options/options_menu.c + slide-in sub-panels
-- (player_data.c, difficulty.c, time_up.c, language.c, button_config.c, delete_save_data.c)
-- plus PC-port embedded OverlayMenu rows (Button Config, Display / FOV, Mods).
--
-- Sound Test (slot 5) delegates to `sound_test.lua` and custom/boot Language Select
-- delegates to `language_select.lua`.

local DISPCNT_OPT_BASE = 0x1341 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | OBJ_ON
local DISPCNT_BG2_ON   = 0x0400
local DISPCNT_WIN0_ON  = 0x2000

local BGCNT_BG0      = 0x0603 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(3) | 16COLOR  | TXT256x256
local BGCNT_BG1_16   = 0x5E06 -- SCREENBASE(30) | CHARBASE(1) | PRIORITY(2) | 16COLOR  | TXT512x256
local BGCNT_BG1_256  = 0x5E86 -- SCREENBASE(30) | CHARBASE(1) | PRIORITY(2) | 256COLOR | TXT512x256
local BGCNT_BG2_AFF  = 0x1C8D -- SCREENBASE(28) | CHARBASE(3) | PRIORITY(1) | 256COLOR

local TM_OPT_BG0     = 349
local TM_OPT_BG1     = 350
local TM_ST_BG1      = 357
local TM_OPT_BG2     = 358

local ENTRY_PLAYER_DATA = 0
local ENTRY_DIFFICULTY  = 1
local ENTRY_TIME_LIMIT  = 2
local ENTRY_LANGUAGE    = 3
local ENTRY_BUTTONS     = 4
local ENTRY_SOUND_TEST  = 5
local ENTRY_DELETE_SAVE = 6
local ENTRY_BACK        = 7
local ENTRY_DISPLAY     = 8
local ENTRY_MODS        = 9

local VISIBLE_SLOTS = 8

-- Authentic GBA animation tables (kOptionsMenuItemAnims..kTimeUpSettingOutlineTiles, 0-based lang 0..5).
local OPT_ROW_ANIM_BY_LANG   = { [0] = 1030, [1] = 1085, [2] = 1086, [3] = 1087, [4] = 1089, [5] = 1088 }
local OPT_ROW_VARIANT        = { [0] = 0, [1] = 1, [2] = 2, [3] = 3, [4] = 4, [5] = 6, [6] = 5, [7] = 7 }
local OPT_DIFF_ANIM_BY_LANG  = { [0] = 1025, [1] = 1070, [2] = 1071, [3] = 1072, [4] = 1074, [5] = 1073 }
local OPT_TIME_ANIM_BY_LANG  = { [0] = 1038, [1] = 1106, [2] = 1107, [3] = 1108, [4] = 1110, [5] = 1109 }
local OPT_PD_ANIM_BY_LANG    = { [0] = 1031, [1] = 1090, [2] = 1091, [3] = 1092, [4] = 1094, [5] = 1093 }
local OPT_CTRL_ANIM_BY_LANG  = { [0] = 1032, [1] = 1095, [2] = 1096, [3] = 1097, [4] = 1099, [5] = 1098 }
local OPT_DEL_ANIM_BY_LANG   = { [0] = 1024, [1] = 1065, [2] = 1066, [3] = 1067, [4] = 1069, [5] = 1068 }
local OPT_LANG_HDR_BY_LANG   = {
    [0] = { 1026, 6 },
    [1] = { 1075, 0 },
    [2] = { 1076, 0 },
    [3] = { 1077, 0 },
    [4] = { 1079, 0 },
    [5] = { 1078, 0 },
}

local ANIMATION_NAME_BADGE     = 1027 -- kOptionsMenuPlayerDataIconAnim (var 0)
local ANIMATION_NAME_GLYPH_LO  = 1028 -- kNameEntryCharTile
local ANIMATION_NAME_GLYPH_HI  = 1029 -- kNameEntryAltCharTile
local ANIMATION_LANG_LABELS    = 1026 -- kLanguageSelectButtonAnims (vars 0..5), badge kOptionsMenuLanguageValueAnims (vars 7..12)
local ANIMATION_PD_OUTLINE     = 1031 -- kOptionsMenuCursorAnim (var 5)
local ANIMATION_CHOICE_OUTLINE = 1025 -- kDifficultySelectOutlineTiles / kDeleteSaveOutlineTile / kTimeUpSettingOutlineTiles (var 3)

local ROW_ALPHA_BY_DIST = { 0x000F, 0x020C, 0x040A, 0x0608, 0x0806, 0x0A04, 0x0C02 }
local HEADER_SPRING_VEL = { [0] = 0x0C00, [1] = -0x0400, [2] = 0x0400 }

local function q(v) return v << 8 end
local function qi(v) return v >> 8 end

local function play_sfx(id)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local function has_sound_test()
    local flags = (sa3.save and tonumber(sa3.save.unlock_flags)) or 0
    return (flags & 1) ~= 0
end

local function visual_count()
    return has_sound_test() and 10 or 9
end

local function item_to_visual_slot(item)
    if item <= 4 then return item end
    if item == ENTRY_DISPLAY then return 5 end
    if item == ENTRY_MODS then return 6 end
    if has_sound_test() then
        if item == ENTRY_SOUND_TEST then return 7 end
        if item == ENTRY_DELETE_SAVE then return 8 end
        return 9
    end
    if item == ENTRY_DELETE_SAVE then return 7 end
    return 8
end

local function visual_slot_to_item(slot)
    if slot <= 4 then return slot end
    if slot == 5 then return ENTRY_DISPLAY end
    if slot == 6 then return ENTRY_MODS end
    if has_sound_test() then
        if slot == 7 then return ENTRY_SOUND_TEST end
        if slot == 8 then return ENTRY_DELETE_SAVE end
        return ENTRY_BACK
    end
    if slot == 7 then return ENTRY_DELETE_SAVE end
    return ENTRY_BACK
end

local function slot_target_y(st, slot)
    return q(29) + (slot << 12) - st.scroll_y
end

local function is_row_visible(y)
    return y >= 26 and y <= 145
end

local function get_language()
    local l = (sa3.save and tonumber(sa3.save.language)) or 1
    if l < 0 or l > 5 then l = 1 end
    return math.floor(l)
end

local function load_player_name()
    local out = {}
    if sa3.save and sa3.save.get_name then
        local ok, codes = pcall(sa3.save.get_name)
        if ok and type(codes) == "table" then
            for i = 1, math.min(6, #codes) do
                local v = tonumber(codes[i])
                if v ~= nil and v ~= 0xFFFF then
                    out[#out + 1] = v
                end
            end
        end
    end
    return out
end

local function key_pressed(name)
    return sa3.input and sa3.input.pressed(name)
end

local function key_repeated(name)
    return sa3.input and sa3.input.repeated(name)
end

local function update_scroll(st)
    local count = visual_count()
    local sel_slot = item_to_visual_slot(st.selected)
    local max_top = (count > VISIBLE_SLOTS) and (count - VISIBLE_SLOTS) or 0
    if sel_slot < st.scroll_top then
        st.scroll_top = sel_slot
    elseif sel_slot >= st.scroll_top + VISIBLE_SLOTS then
        st.scroll_top = sel_slot - VISIBLE_SLOTS + 1
    end
    if st.scroll_top < 0 then st.scroll_top = 0 end
    if st.scroll_top > max_top then st.scroll_top = max_top end

    local target = q(st.scroll_top * 16)
    if st.scroll_y < target then
        st.scroll_y = math.min(target, st.scroll_y + q(4))
    elseif st.scroll_y > target then
        st.scroll_y = math.max(target, st.scroll_y - q(4))
    end
end

local function update_hblank_alpha(ctx, st)
    local hb = st.hblank_buf
    for y = 1, 160 do
        hb[y] = 0x000F
    end
    local count = visual_count()
    local sel_slot = item_to_visual_slot(st.selected)
    for slot = 0, count - 1 do
        local item = visual_slot_to_item(slot)
        local row_y = qi(st.rows[item].y)
        if is_row_visible(row_y) then
            local dist = math.abs(slot - sel_slot)
            if dist > 6 then dist = 6 end
            local alpha = ROW_ALPHA_BY_DIST[dist + 1]
            for line = row_y, row_y + 15 do
                if line >= 0 and line < 160 then
                    hb[line + 1] = alpha
                end
            end
        end
    end
    ctx:set_hblank_copy("bldalpha", hb)
end

local function update_header_spring(st)
    local stage = st.hdr_stage
    st.hdr_x = st.hdr_x + (HEADER_SPRING_VEL[stage] or 0)
    if stage == 0 and st.hdr_x >= q(10) then
        st.hdr_stage = 1
    elseif stage == 1 and st.hdr_x <= -q(10) then
        st.hdr_stage = 2
    elseif stage == 2 and st.hdr_x > 0 then
        st.hdr_x = 0
        return true
    end
    return false
end

local function update_bg0_scroll(ctx, st)
    st.bg0_x = st.bg0_x + 0x180
    st.bg0_y = st.bg0_y - 0x180
    ctx:bg_scroll(0, qi(st.bg0_x), qi(st.bg0_y))
end

local function step_rows_entry(st)
    local done = 0
    for item = 0, 7 do
        local tx = (item == st.selected) and 0x21 or 0x2B
        local r = st.rows[item]
        if r.x > q(tx) then
            r.x = r.x - q(8)
        else
            r.x = q(tx)
            local ty = slot_target_y(st, item_to_visual_slot(item))
            if r.y < ty then
                r.y = r.y + q(8)
            end
            if r.y >= ty then
                r.y = ty
                done = done + 1
            end
        end
    end
    for _, item in ipairs({ ENTRY_DISPLAY, ENTRY_MODS }) do
        local tx = (item == st.selected) and 0x21 or 0x2B
        local ty = slot_target_y(st, item_to_visual_slot(item))
        local r = st.rows[item]
        if r.x > q(tx) then
            r.x = r.x - q(8)
        else
            r.x = q(tx)
            if r.y < ty then
                r.y = r.y + q(8)
            end
            if r.y > ty then
                r.y = ty
            end
        end
    end
    st.bg1_pos_x = st.rows[st.selected].x + 0xB400
    return done
end

local function step_rows_exit_collapse(ctx, st)
    local target_y = slot_target_y(st, item_to_visual_slot(st.selected))
    local done = 0
    for item = 0, 7 do
        local r = st.rows[item]
        if r.y <= target_y then
            if r.y == target_y then
                done = done + 2
            else
                r.y = r.y + q(4)
                if r.y >= target_y then
                    r.y = target_y
                    done = done + 2
                end
            end
        else
            r.y = r.y - q(4)
            if r.y <= target_y then
                r.y = target_y
                done = done + 2
            end
        end
    end
    for _, item in ipairs({ ENTRY_DISPLAY, ENTRY_MODS }) do
        local r = st.rows[item]
        if r.y < target_y then
            r.y = math.min(target_y, r.y + q(4))
        elseif r.y > target_y then
            r.y = math.max(target_y, r.y - q(4))
        end
    end
    if done == 16 then
        local xb = st.rows[0].x
        if xb < q(180) then
            xb = xb + q(16)
            done = 15
        end
        for item = 0, 9 do
            st.rows[item].x = xb
        end
    end
    if st.bg1_pos_x < 0xDF00 then
        st.bg1_pos_x = st.rows[st.selected].x + q(180)
    end
    st.bg1_scroll_x = -qi(st.bg1_pos_x)
    ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
    return done >> 1
end

local function step_rows_main_idle(st)
    update_scroll(st)
    local sel_row = st.rows[st.selected]
    if st.bounce_phase == 0 and sel_row.x > 0x1C00 then
        sel_row.x = sel_row.x - q(3)
    elseif sel_row.x <= 0x20FF then
        st.bounce_phase = 1
        sel_row.x = sel_row.x + 0x400
    else
        sel_row.x = 0x2100
    end
    for item = 0, 9 do
        local r = st.rows[item]
        if item ~= st.selected and r.x < 0x2B00 then
            r.x = r.x + 0x200
        end
        r.y = slot_target_y(st, item_to_visual_slot(item))
    end
    st.bg1_pos_x = sel_row.x + 0xB400
end

local function step_sub_slide_in(st)
    local r = st.rows[st.selected]
    if st.bounce_phase == 0 and r.x > -0xBA00 then
        r.x = r.x - q(20)
    elseif r.x <= -0xB100 then
        if r.x < -0xB400 then
            st.bounce_phase = 1
            r.x = r.x + 0x600
        else
            r.x = -0xB400
        end
    else
        r.x = r.x - q(1)
    end
    st.bg1_pos_x = r.x + 0xB400
end

local function step_sub_slide_out(st)
    local r = st.rows[st.selected]
    local finished = false
    if st.bounce_phase == 0 and r.x < 0x2600 then
        r.x = r.x + q(20)
    elseif st.bounce_phase == 0 and r.x < 0x2F00 then
        r.x = r.x + q(8)
    elseif r.x > 0x2B00 then
        st.bounce_phase = 1
        r.x = r.x - q(8)
    else
        finished = true
        r.x = 0x2B00
    end
    st.bg1_pos_x = r.x + 0xB400
    return finished
end

local function draw_main_sprites(ctx, st, show_badges, show_name_chars, exiting_oam)
    local lang = st.lang_id
    local row_anim = OPT_ROW_ANIM_BY_LANG[lang] or 1085
    local st_unlocked = has_sound_test()

    -- Option rows 0..7
    for item = 0, 7 do
        if item ~= ENTRY_SOUND_TEST or st_unlocked then
            local r = st.rows[item]
            local x, y = qi(r.x), qi(r.y)
            if is_row_visible(y) then
                local sel = (item == st.selected)
                local oam
                if exiting_oam then
                    oam = sel and 0 or 0x100
                else
                    oam = (item == 0) and 0x100 or 0x180
                end
                ctx:draw_gba_sprite(row_anim, OPT_ROW_VARIANT[item], x, y, {
                    oam_flags = oam,
                    frame_flags = sel and 0x43000 or 0x43080,
                    colors = sel and "options.row0" or "options.row1",
                    key = "opt_row_" .. item,
                })
            end
        end
    end

    -- PC-port custom rows (Display / FOV and Mods)
    for _, spec in ipairs({
        { item = ENTRY_DISPLAY, anim = "options/display_row", key = "opt_row_display" },
        { item = ENTRY_MODS,    anim = "options/mods_row",    key = "opt_row_mods" },
    }) do
        local r = st.rows[spec.item]
        local x, y = qi(r.x), qi(r.y)
        if is_row_visible(y) then
            local sel = (spec.item == st.selected)
            local oam = exiting_oam and (sel and 0 or 0x100) or 0x180
            ctx:draw_gba_sprite(spec.anim, 0, x, y, {
                oam_flags = oam,
                frame_flags = sel and 0x43000 or 0x43080,
                colors = sel and "options.row0" or "options.row1",
                static_frame = true,
                key = spec.key,
            })
        end
    end

    -- Top-left header banner
    local hdr_opts = {
        oam_flags = 0x140,
        frame_flags = 0x43000,
        key = "opt_header",
    }
    if not st.sub_active then
        hdr_opts.colors = "options.row0"
    end
    ctx:draw_gba_sprite(row_anim, 8, qi(st.hdr_x), qi(st.hdr_y), hdr_opts)

    if not show_badges then
        return
    end

    -- Player Name badge (row 0)
    do
        local r = st.rows[ENTRY_PLAYER_DATA]
        local x, y = qi(r.x + 0x6B00), qi(r.y)
        if is_row_visible(y) then
            local sel = (st.selected == ENTRY_PLAYER_DATA)
            ctx:draw_gba_sprite(ANIMATION_NAME_BADGE, 0, x, y, {
                oam_flags = 0xC0,
                frame_flags = sel and 0x43000 or 0x43080,
                colors = sel and "options.row0" or "options.row4",
                key = "opt_name_badge",
            })
            if show_name_chars then
                for i = 1, #st.player_name do
                    local code = st.player_name[i]
                    local anim = (code > 0xFF) and ANIMATION_NAME_GLYPH_HI or ANIMATION_NAME_GLYPH_LO
                    local var = code & 0xFF
                    ctx:draw_gba_sprite(anim, var, x + (i - 1) * 10 + 10, y + 8, {
                        oam_flags = 0x80,
                        frame_flags = 0x43080,
                        colors = "options.row9",
                        static_frame = true,
                        key = "opt_name_ch_" .. i,
                    })
                end
            end
        end
    end

    -- Difficulty badge (row 1)
    do
        local r = st.rows[ENTRY_DIFFICULTY]
        local x, y = qi(r.x + q(115)), qi(r.y)
        if is_row_visible(y) then
            local sel = (st.selected == ENTRY_DIFFICULTY)
            ctx:draw_gba_sprite(OPT_DIFF_ANIM_BY_LANG[lang] or 1070, st.vals[ENTRY_DIFFICULTY], x, y, {
                oam_flags = 0x140,
                frame_flags = sel and 0x43000 or 0x43080,
                colors = sel and "options.row0" or "options.row4",
                key = "opt_val_diff",
            })
        end
    end

    -- Time Limit badge (row 2)
    do
        local r = st.rows[ENTRY_TIME_LIMIT]
        local x, y = qi(r.x + q(115)), qi(r.y)
        if is_row_visible(y) then
            local sel = (st.selected == ENTRY_TIME_LIMIT)
            ctx:draw_gba_sprite(OPT_TIME_ANIM_BY_LANG[lang] or 1106, st.vals[ENTRY_TIME_LIMIT], x, y, {
                oam_flags = 0x140,
                frame_flags = sel and 0x43000 or 0x43080,
                colors = sel and "options.row0" or "options.row4",
                key = "opt_val_time",
            })
        end
    end

    -- Language badge (row 3)
    do
        local r = st.rows[ENTRY_LANGUAGE]
        local x, y = qi(r.x + q(115)), qi(r.y)
        if is_row_visible(y) then
            local sel = (st.selected == ENTRY_LANGUAGE)
            ctx:draw_gba_sprite(ANIMATION_LANG_LABELS, 7 + lang, x, y, {
                oam_flags = 0x140,
                frame_flags = sel and 0x43000 or 0x43080,
                colors = sel and "options.row0" or "options.row4",
                key = "opt_val_lang",
            })
        end
    end
end

-- ============================================================================
-- Slide-in sub-panels (exact 1:1 GBA coordinates, sprites & state transitions)
-- ============================================================================

local function draw_sub_panel(ctx, st)
    if not st.sub_active then
        return
    end
    local sx = st.bg1_scroll_x
    local sy = -qi(st.bg1_pos_y)
    local lang = st.lang_id
    local ctrl_anim = OPT_CTRL_ANIM_BY_LANG[lang] or 1095
    local kind = st.sub_kind

    if kind == "player_data" then
        if sx < -100 then return end
        local pd_anim = OPT_PD_ANIM_BY_LANG[lang] or 1090
        local bx, by = 40 - sx, 50 - sy
        local sel = st.vals[ENTRY_PLAYER_DATA]
        for i = 0, 3 do
            ctx:draw_gba_sprite(pd_anim, i, bx, by + i * 16, {
                oam_flags = 0x40,
                colors = (i == sel) and "options.row0" or "options.row1",
                key = "sub_pd_btn_" .. i,
            })
        end
        ctx:draw_gba_sprite(ctrl_anim, 0, 120 - sx, 135 - sy, { oam_flags = 0, key = "sub_ctrl" })
        ctx:draw_gba_sprite(ANIMATION_PD_OUTLINE, 5, bx - 1, by + sel * 16 + 1, { oam_flags = 0, key = "sub_outline" })
        ctx:draw_gba_sprite(pd_anim, 4, 120 - sx, 30 - sy, { oam_flags = 0, key = "sub_hdr" })

    elseif kind == "difficulty" then
        local anim = OPT_DIFF_ANIM_BY_LANG[lang] or 1070
        local bx, by = 55 - sx, 70 - sy
        local val = st.vals[ENTRY_DIFFICULTY]
        for i = 0, 1 do
            ctx:draw_gba_sprite(anim, i, bx + i * 64, by, {
                oam_flags = 0x40,
                colors = (i == val) and "options.row0" or "options.row1",
                key = "sub_diff_btn_" .. i,
            })
        end
        ctx:draw_gba_sprite(anim, 2, 120 - sx, 30 - sy, { oam_flags = 0, key = "sub_hdr" })
        ctx:draw_gba_sprite(ctrl_anim, 0, 120 - sx, 135 - sy, { oam_flags = 0, key = "sub_ctrl" })
        ctx:draw_gba_sprite(ANIMATION_CHOICE_OUTLINE, 3, bx + val * 64 - 3, by, { oam_flags = 0, key = "sub_outline" })

    elseif kind == "time_limit" then
        local anim = OPT_TIME_ANIM_BY_LANG[lang] or 1106
        local bx, by = 55 - sx, 70 - sy
        local val = st.vals[ENTRY_TIME_LIMIT]
        for i = 0, 1 do
            ctx:draw_gba_sprite(anim, i, bx + i * 64, by, {
                oam_flags = 0x40,
                colors = (i == val) and "options.row0" or "options.row1",
                key = "sub_time_btn_" .. i,
            })
        end
        ctx:draw_gba_sprite(anim, 2, 120 - sx, 30 - sy, { oam_flags = 0, key = "sub_hdr" })
        ctx:draw_gba_sprite(ctrl_anim, 0, 120 - sx, 135 - sy, { oam_flags = 0, key = "sub_ctrl" })
        ctx:draw_gba_sprite(ANIMATION_CHOICE_OUTLINE, 3, bx + val * 64 - 3, by, { oam_flags = 0, key = "sub_outline" })

    elseif kind == "language" then
        local bx, by = 40 - sx, 38 - sy
        local sel = st.vals[ENTRY_LANGUAGE]
        for i = 0, 5 do
            ctx:draw_gba_sprite(ANIMATION_LANG_LABELS, i, bx, by + i * 16, {
                oam_flags = 0x40,
                colors = (i == sel) and "options.row0" or "options.row1",
                key = "sub_lang_btn_" .. i,
            })
        end
        local hdr = OPT_LANG_HDR_BY_LANG[sel] or OPT_LANG_HDR_BY_LANG[1]
        ctx:draw_gba_sprite(hdr[1], hdr[2], 120 - sx, 26 - sy, { oam_flags = 0, key = "sub_hdr" })
        ctx:draw_gba_sprite(OPT_CTRL_ANIM_BY_LANG[sel] or 1095, 0, 120 - sx, 140 - sy, { oam_flags = 0, key = "sub_ctrl" })
        ctx:draw_gba_sprite(ANIMATION_PD_OUTLINE, 5, bx - 1, by + sel * 16 + 1, { oam_flags = 0, key = "sub_outline" })

    elseif kind == "delete_save" then
        local anim = OPT_DEL_ANIM_BY_LANG[lang] or 1065
        local bx, by = 55 - sx, 70 - sy
        local val = st.vals[ENTRY_DELETE_SAVE]
        for i = 0, 1 do
            ctx:draw_gba_sprite(anim, i, bx + i * 64, by, {
                oam_flags = 0x40,
                colors = (i == val) and "options.row0" or "options.row1",
                key = "sub_del_btn_" .. i,
            })
        end
        ctx:draw_gba_sprite(ctrl_anim, 0, 120 - sx, 135 - sy, { oam_flags = 0, key = "sub_ctrl" })
        ctx:draw_gba_sprite(ANIMATION_CHOICE_OUTLINE, 3, bx + val * 64 - 3, by, { oam_flags = 0, key = "sub_outline" })
        local hdr_var = (st.del_confirm_step ~= 0) and 3 or 2
        ctx:draw_gba_sprite(anim, hdr_var, 120 - sx, 30 - sy, { oam_flags = 0, key = "sub_hdr" })
    end
end

local function activate_sub_panel(ctx, st)
    local item = st.selected
    st.sub_active = true
    st.sub_prev_scroll_abs = -st.bg1_scroll_x
    st.saved_val = st.vals[item]
    st.sub_exit_flag = false
    st.del_confirm_step = 0

    if item == ENTRY_PLAYER_DATA then
        -- Matches options_menu.c:1306: OptionsMenu_LaunchSubScreen resets itemValues[0] = 0.
        st.vals[ENTRY_PLAYER_DATA] = 0
        st.sub_kind = "player_data"
    elseif item == ENTRY_DIFFICULTY then
        st.sub_kind = "difficulty"
    elseif item == ENTRY_TIME_LIMIT then
        st.sub_kind = "time_limit"
    elseif item == ENTRY_LANGUAGE then
        local has_custom = sa3.ui and sa3.ui.options_save_action and sa3.ui.options_save_action("has_custom_languages")
        if has_custom then
            st.sub_kind = "language_lua"
            sa3.screens.open("language_select", { mode = "options_sub", mode_id = st.lang_id }, 0x100)
        else
            st.vals[ENTRY_LANGUAGE] = st.lang_id
            st.sub_kind = "language"
        end
    elseif item == ENTRY_BUTTONS then
        st.sub_kind = "button_overlay"
        st.overlay_entered = false
    elseif item == ENTRY_DISPLAY then
        st.sub_kind = "display_overlay"
        st.overlay_entered = false
    elseif item == ENTRY_MODS then
        st.sub_kind = "mods_overlay"
        st.overlay_entered = false
    elseif item == ENTRY_SOUND_TEST then
        st.sub_kind = "sound_test"
        ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG2_ON)
        ctx:set_bgcnt(1, BGCNT_BG1_256)
        ctx:bg_load_tilemap(1, TM_ST_BG1, 0x4000, 0xF000, 5, 30, 20)
        st.sound_test_done = false
        sa3.screens.open("sound_test", { mode = "options_slide", mode_id = 0 }, 0x100)
    elseif item == ENTRY_DELETE_SAVE then
        st.vals[ENTRY_DELETE_SAVE] = 1
        st.saved_val = 1
        st.sub_kind = "delete_save"
    end
end

local function update_sub_panel_input(ctx, st)
    local kind = st.sub_kind
    local sx = st.bg1_scroll_x

    if kind == "player_data" then
        if st.bld_y == 0 and sx == 0 then
            if key_pressed("b") then
                play_sfx(0x6B)
                st.bounce_phase = 0
                st.phase = "sub_return"
                return true
            elseif key_pressed("a") then
                play_sfx(0x6A)
                local sel = st.vals[ENTRY_PLAYER_DATA]
                if sel <= 2 then
                    st.pd_launch = sel
                    st.fade_q = 0
                    st.bld_y = 0
                    st.fade_inited = false
                    st.phase = "fade_out"
                else
                    st.bounce_phase = 0
                    st.phase = "sub_return"
                end
                return true
            elseif key_repeated("up") then
                play_sfx(0x6C)
                local v = st.vals[ENTRY_PLAYER_DATA]
                st.vals[ENTRY_PLAYER_DATA] = (v == 0) and 3 or (v - 1)
            elseif key_repeated("down") then
                play_sfx(0x6C)
                local v = st.vals[ENTRY_PLAYER_DATA]
                st.vals[ENTRY_PLAYER_DATA] = (v == 3) and 0 or (v + 1)
            end
        end

    elseif kind == "difficulty" or kind == "time_limit" then
        local item = st.selected
        if key_pressed("b") then
            play_sfx(0x6B)
            st.vals[item] = st.saved_val
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        elseif sx == 0 then
            if key_pressed("a") then
                play_sfx(0x6A)
                if item == ENTRY_DIFFICULTY then
                    if sa3.save and sa3.save.set_difficulty then
                        sa3.save.set_difficulty(st.vals[item])
                    end
                else
                    if sa3.save then
                        sa3.save.time_limit_disabled = (st.vals[item] == 1)
                    end
                end
                st.bounce_phase = 0
                st.phase = "sub_return"
                return true
            elseif key_repeated("left") or key_repeated("right") then
                play_sfx(0x6C)
                st.vals[item] = (st.vals[item] == 0) and 1 or 0
            end
        end

    elseif kind == "language" then
        if key_pressed("b") then
            play_sfx(0x6B)
            st.vals[ENTRY_LANGUAGE] = st.saved_val
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        elseif sx == 0 then
            if key_pressed("a") then
                play_sfx(0x6A)
                local v = st.vals[ENTRY_LANGUAGE]
                if st.lang_id ~= v then
                    if sa3.save and sa3.save.set_language then
                        sa3.save.set_language(v)
                    end
                    if sa3.ui and sa3.ui.options_save_action then
                        sa3.ui.options_save_action("sync_lang_from_slot", v)
                    end
                    st.lang_id = v
                    st.saved_val = v
                end
                st.bounce_phase = 0
                st.phase = "sub_return"
                return true
            elseif key_repeated("up") then
                play_sfx(0x6C)
                local v = st.vals[ENTRY_LANGUAGE]
                st.vals[ENTRY_LANGUAGE] = (v == 0) and 5 or (v - 1)
            elseif key_repeated("down") then
                play_sfx(0x6C)
                local v = st.vals[ENTRY_LANGUAGE]
                st.vals[ENTRY_LANGUAGE] = (v == 5) and 0 or (v + 1)
            end
        end

    elseif kind == "language_lua" then
        if not sa3.screens.is_open("language_select") then
            st.lang_id = get_language()
            st.vals[ENTRY_LANGUAGE] = st.lang_id
            st.saved_val = st.lang_id
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        end

    elseif kind == "button_overlay" then
        sa3.ui.options_overlay("set_slide_offset", -sx)
        if sx == 0 and not st.overlay_entered then
            st.overlay_entered = true
            sa3.ui.options_overlay("button_enter")
        end
        if st.overlay_entered and sa3.ui.options_overlay("button_consume_exit") then
            st.overlay_entered = false
            play_sfx(0x6B)
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        end

    elseif kind == "display_overlay" then
        sa3.ui.options_overlay("set_slide_offset", -sx)
        if sx == 0 and not st.overlay_entered then
            st.overlay_entered = true
            sa3.ui.options_overlay("display_enter")
        end
        if st.overlay_entered and sa3.ui.options_overlay("display_consume_exit") then
            st.overlay_entered = false
            play_sfx(0x6B)
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        end

    elseif kind == "mods_overlay" then
        sa3.ui.options_overlay("set_slide_offset", -sx)
        if sx == 0 and not st.overlay_entered then
            st.overlay_entered = true
            sa3.ui.options_overlay("mods_enter")
        end
        if st.overlay_entered and sa3.ui.options_overlay("mods_consume_exit") then
            st.overlay_entered = false
            play_sfx(0x6B)
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        end

    elseif kind == "sound_test" then
        if not sa3.screens.is_open("sound_test") then
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        end

    elseif kind == "delete_save" then
        if key_pressed("b") then
            play_sfx(0x6B)
            st.del_confirm_step = 0
            st.vals[ENTRY_DELETE_SAVE] = st.saved_val
            st.bounce_phase = 0
            st.phase = "sub_return"
            return true
        elseif sx == 0 and st.bld_y == 0 then
            if key_pressed("a") then
                play_sfx(0x6A)
                if st.vals[ENTRY_DELETE_SAVE] ~= 0 then
                    st.del_confirm_step = 0
                    st.vals[ENTRY_DELETE_SAVE] = st.saved_val
                    st.bounce_phase = 0
                    st.phase = "sub_return"
                    return true
                end
                st.del_confirm_step = st.del_confirm_step + 1
                if st.del_confirm_step == 1 then
                    st.vals[ENTRY_DELETE_SAVE] = 1
                elseif st.del_confirm_step >= 2 then
                    st.fade_q = 0
                    st.bld_y = 0
                    st.fade_inited = false
                    st.phase = "delete_fade_out"
                    return true
                end
            elseif key_repeated("left") or key_repeated("right") then
                play_sfx(0x6C)
                st.vals[ENTRY_DELETE_SAVE] = (st.vals[ENTRY_DELETE_SAVE] == 0) and 1 or 0
            end
        end
    end
    return false
end

return {
    init = function(ctx, params)
        local entry_mode = 0
        if type(params) == "table" and tonumber(params.mode_id) then
            entry_mode = math.floor(tonumber(params.mode_id))
        end

        local lang_id = get_language()
        local diff = (sa3.save and tonumber(sa3.save.difficulty)) or 0
        local time_dis = (sa3.save and sa3.save.time_limit_disabled) and 1 or 0

        local rows = {}
        local vals = {
            [ENTRY_PLAYER_DATA] = 0,
            [ENTRY_DIFFICULTY]  = diff,
            [ENTRY_TIME_LIMIT]  = time_dis,
            [ENTRY_LANGUAGE]    = lang_id,
            [ENTRY_BUTTONS]     = 0,
            [ENTRY_SOUND_TEST]  = 0,
            [ENTRY_DELETE_SAVE] = 1,
        }

        local st = {
            entry_mode = entry_mode,
            lang_id = lang_id,
            selected = 0,
            vals = vals,
            saved_val = 0,
            scroll_top = 0,
            scroll_y = 0,
            rows = rows,
            bg0_x = 0,
            bg0_y = 0,
            bg1_pos_x = 0xDF00,
            bg1_pos_y = 0x0A00,
            bg1_scroll_x = -0xDF,
            hdr_x = -0x7800,
            hdr_y = 0x1000,
            hdr_stage = 0,
            bounce_phase = 0,
            fade_q = 0x1000,
            bld_y = 16,
            fade_inited = false,
            sub_active = false,
            sub_kind = nil,
            sub_prev_scroll_abs = 0,
            overlay_entered = false,
            del_confirm_step = 0,
            del_committed = false,
            pd_launch = nil,
            player_name = load_player_name(),
            hblank_buf = {},
            phase = "init_bg2",
        }

        if entry_mode == 0 then
            for item = 0, 9 do
                rows[item] = { x = 0xAC00, y = 0x1D00 }
            end
            st.hdr_x = -0x7800
            st.hdr_stage = 0
            st.bg1_pos_x = 0xDF00
            st.bg1_scroll_x = -0xDF
        else
            st.vals[ENTRY_PLAYER_DATA] = math.max(0, math.min(2, entry_mode - 8))
            st.saved_val = st.vals[ENTRY_PLAYER_DATA]
            st.bounce_phase = 2
            st.hdr_x = 0
            st.hdr_stage = 2
            st.bg1_pos_x = 0
            st.bg1_scroll_x = 0
            for item = 0, 9 do
                local x = (item == 0) and -0xB400 or 0x2B00
                rows[item] = { x = x, y = slot_target_y(st, item_to_visual_slot(item)) }
            end
        end

        ctx.state = st

        if sa3.ui and sa3.ui.options_init_assets then
            sa3.ui.options_init_assets()
        end

        ctx:set_dispcnt(DISPCNT_OPT_BASE)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_clear_tilemap(1, 0, 0x40)
        ctx:bg_clear_tilemap(2, 0, 0x40)

        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_OPT_BG0, 0x0000, 0x3000, 0, 32, 32)

        ctx:set_bgcnt(1, BGCNT_BG1_16)
        ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
        ctx:bg_load_tilemap(1, TM_OPT_BG1, 0x4000, 0xF000, 1, 30, 20)

        play_sfx(0x6) -- BGM_OPTIONS_COPY
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        -- Frame 1: load BG2 (TM_358) matching OptionsMenu_TaskBoot
        if st.phase == "init_bg2" then
            ctx:set_bgcnt(2, BGCNT_BG2_AFF)
            ctx:bg_load_tilemap(2, TM_OPT_BG2, 0xC000, 0xE000, 6, 16, 16)
            ctx:bg_set_affine_gba(2, 0, 0x100, 0x100, 0x40, 0x40, 0x2150, qi(st.bg1_pos_y) + 92)
            st.phase = "init_sprites"
            return
        end

        -- Frame 2: finalize sprite init & open Player Data immediately when returning from sub-screen
        if st.phase == "init_sprites" then
            if st.entry_mode ~= 0 then
                activate_sub_panel(ctx, st)
            end
            st.phase = "fade_in"
            return
        end

        -- Fade in (OptionsMenu_TaskFadeIn)
        if st.phase == "fade_in" then
            if not st.fade_inited then
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_win(0, 0, 240, 0, 160, 0x3F, 0x1F)
                st.bld_y = 16
                st.fade_q = 0x1000
                st.fade_inited = true
            end
            ctx:set_blend(0x3EFF, 0, st.bld_y)
            update_hblank_alpha(ctx, st)
            if st.entry_mode == 0 then
                step_rows_entry(st)
            end
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, true, false)
            if st.sub_active then
                draw_sub_panel(ctx, st)
            end
            local bx = qi(st.bg1_pos_x)
            if bx > 0x59 then
                st.bg1_scroll_x = -bx
                ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            end
            if st.bld_y ~= 0 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q - q(1)
                ctx:set_blend(0x3EFF, 0, st.bld_y)
            else
                ctx:set_blend(0x3FFF, 0, 0)
                st.phase = (st.entry_mode == 0) and "entry_slide" or "sub_slide"
            end
            return
        end

        -- Entry slide-in of rows (OptionsMenu_TaskSlideInItems)
        if st.phase == "entry_slide" then
            update_hblank_alpha(ctx, st)
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, true, false)
            if step_rows_entry(st) == 8 then
                st.bounce_phase = 1
                ctx:set_blend(0x3F40, 1, 0)
                st.phase = "main"
                return
            end
            local bx = qi(st.bg1_pos_x)
            if bx > 0x59 then
                st.bg1_scroll_x = -bx
                ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            end
            return
        end

        -- Main Options list (OptionsMenu_TaskSelectItem)
        if st.phase == "main" then
            update_hblank_alpha(ctx, st)
            step_rows_main_idle(st)
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, true, false)
            if update_header_spring(st) then
                st.hdr_x = 0
            end
            if key_pressed("a") then
                play_sfx(0x6A)
                st.bounce_phase = 0
                if st.selected ~= ENTRY_BACK then
                    st.phase = "sub_slide"
                    return
                end
                st.phase = "exit_collapse"
                return
            elseif key_pressed("b") then
                play_sfx(0x6B)
                st.phase = "exit_collapse"
                return
            end
            if key_repeated("up") or key_repeated("down") then
                play_sfx(0x6C)
                local count = visual_count()
                local slot = item_to_visual_slot(st.selected)
                if key_repeated("up") then
                    slot = (slot == 0) and (count - 1) or (slot - 1)
                else
                    slot = (slot + 1 >= count) and 0 or (slot + 1)
                end
                st.selected = visual_slot_to_item(slot)
                st.bounce_phase = 0
            end
            st.bg1_scroll_x = -qi(st.bg1_pos_x)
            ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            return
        end

        -- Sub-panel slide-in & active interaction (OptionsMenu_TaskOpenItem)
        if st.phase == "sub_slide" then
            update_hblank_alpha(ctx, st)
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, false, false)
            if update_header_spring(st) then
                st.hdr_x = 0
            end
            if not st.sub_active and st.bg1_scroll_x <= -200 then
                activate_sub_panel(ctx, st)
                draw_sub_panel(ctx, st)
                return
            end
            if st.sub_active then
                draw_sub_panel(ctx, st)
                if update_sub_panel_input(ctx, st) then
                    return
                end
            end
            step_sub_slide_in(st)
            st.bg1_scroll_x = -qi(st.bg1_pos_x)
            ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            return
        end

        -- Sub-panel slide-out back to main list (OptionsMenu_TaskReturnToList)
        if st.phase == "sub_return" then
            update_hblank_alpha(ctx, st)
            update_bg0_scroll(ctx, st)
            local show_badges = (st.bg1_scroll_x <= -40)
            draw_main_sprites(ctx, st, show_badges, false, false)
            if st.sub_active then
                if st.sub_kind == "button_overlay" or st.sub_kind == "display_overlay" or st.sub_kind == "mods_overlay" then
                    sa3.ui.options_overlay("set_slide_offset", -st.bg1_scroll_x)
                end
                if st.bg1_scroll_x <= -200 and st.sub_prev_scroll_abs <= -st.bg1_scroll_x then
                    if st.sub_kind == "button_overlay" then
                        sa3.ui.options_overlay("button_exit")
                    elseif st.sub_kind == "display_overlay" then
                        sa3.ui.options_overlay("display_exit")
                    elseif st.sub_kind == "mods_overlay" then
                        sa3.ui.options_overlay("mods_exit")
                    end
                    st.sub_active = false
                    st.sub_kind = nil
                else
                    st.sub_prev_scroll_abs = -st.bg1_scroll_x
                    draw_sub_panel(ctx, st)
                end
            end
            if step_sub_slide_out(st) then
                st.bounce_phase = 0
                if st.selected == ENTRY_SOUND_TEST then
                    ctx:set_dispcnt(ctx:get_dispcnt() & ~DISPCNT_BG2_ON)
                    ctx:set_bgcnt(1, BGCNT_BG1_16)
                    ctx:bg_load_tilemap(1, TM_OPT_BG1, 0x4000, 0xF000, 1, 30, 20)
                    if sa3.ui and sa3.ui.options_init_assets then
                        sa3.ui.options_init_assets()
                    end
                end
                if st.selected == ENTRY_DELETE_SAVE and st.del_committed then
                    st.del_committed = false
                    if sa3.ui and sa3.ui.options_save_action then
                        sa3.ui.options_save_action("sync_save")
                    end
                    ctx:clear_hblank_copy()
                    ctx:close("options", 0)
                    return
                end
                st.sub_active = false
                st.sub_kind = nil
                st.phase = "main"
                return
            end
            st.bg1_scroll_x = -qi(st.bg1_pos_x)
            ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            return
        end

        -- Delete Save fade-out & wipe (OptionsMenu_TaskEraseSaveData)
        if st.phase == "delete_fade_out" then
            if not st.fade_inited then
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_win(0, 0, 240, 0, 160, 0x3F, 0x1F)
                ctx:set_blend(0x3EFF, 0, 0)
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, true, false)
            draw_sub_panel(ctx, st)
            if st.bld_y <= 15 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3EFF, 0, st.bld_y)
                return
            end
            st.bld_y = 16
            ctx:set_blend(0x3EFF, 0, 16)
            if sa3.ui and sa3.ui.options_save_action then
                sa3.ui.options_save_action("delete_active")
            end
            st.del_committed = true
            st.del_confirm_step = 0
            st.vals[ENTRY_DELETE_SAVE] = st.saved_val
            st.bounce_phase = 0
            st.phase = "sub_return"
            return
        end

        -- Exit collapse animation (OptionsMenu_TaskCloseOptions)
        if st.phase == "exit_collapse" then
            ctx:set_blend(0x3F40, 0x000F, 0)
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, false, true)
            if step_rows_exit_collapse(ctx, st) > 3 then
                st.bounce_phase = 1
                ctx:set_blend(0x3F40, 1, 0)
                st.pd_launch = nil
                st.fade_inited = false
                st.phase = "fade_out"
                return
            end
            local bx = qi(st.bg1_pos_x)
            if bx > 0x6E then
                st.bg1_scroll_x = -bx
                ctx:bg_scroll(1, st.bg1_scroll_x, -qi(st.bg1_pos_y))
            end
            return
        end

        -- Fade out to Main Menu or Player Data target (OptionsMenu_TaskFadeOut)
        if st.phase == "fade_out" then
            if not st.fade_inited then
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_win(0, 0, 240, 0, 160, 0x3F, 0x1F)
                ctx:set_blend(0x3EFF, 0, 0)
                st.fade_q = 0
                st.bld_y = 0
                st.fade_inited = true
            end
            if st.pd_launch == nil then
                step_rows_exit_collapse(ctx, st)
            end
            update_bg0_scroll(ctx, st)
            draw_main_sprites(ctx, st, true, true, st.pd_launch == nil)
            if st.pd_launch ~= nil and st.sub_active then
                draw_sub_panel(ctx, st)
            end
            if st.bld_y <= 15 then
                st.bld_y = qi(st.fade_q)
                st.fade_q = st.fade_q + 0x100
                ctx:set_blend(0x3EFF, 0, st.bld_y)
                return
            end
            ctx:set_blend(0x3FFF, 0, 16)
            ctx:clear_hblank_copy()
            if st.pd_launch ~= nil then
                local target = st.pd_launch
                ctx:close("none")
                if target == 0 then
                    sa3.screens.open("name_entry", { mode = "options", mode_id = 1 }, 0x101)
                elseif target == 1 then
                    sa3.screens.open("time_record", { mode = "act", mode_id = 0 }, 0x101)
                else
                    sa3.screens.open("vs_record", { mode = "options", mode_id = 0 }, 0x101)
                end
            else
                if sa3.ui and sa3.ui.options_save_action then
                    sa3.ui.options_save_action("sync_save")
                end
                ctx:close("main_menu", 3, 1)
            end
        end
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:clear_hblank_copy()
            ctx:set_win(0, 0, 240, 0, 160, 0, 0)
        end
        if sa3.ui and sa3.ui.options_overlay then
            sa3.ui.options_overlay("button_exit")
            sa3.ui.options_overlay("display_exit")
            sa3.ui.options_overlay("mods_exit")
        end
        ctx.state = nil
    end,
}
