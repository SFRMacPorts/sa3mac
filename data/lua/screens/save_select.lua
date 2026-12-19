-- Save & Chapter Select Screen (Step 6D2).
-- Registered in sa3.screens as "save_select" (auto-loaded from screens/save_select.lua).
-- Uses real GBA tilemaps and sprites matching src/game/sa3/options/options_menu.c,
-- player_data.c, and delete_save_data.c.

local DISPLAY_CENTER_X = 120

-- GBA register / tilemap constants matching options_menu.c (OptionsMenu_InitBackgrounds / OptionsMenu_TaskBoot)
local DISPCNT_OPT = 0x1741 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | BG2_ON | OBJ_ON
local BGCNT_BG0   = 0x0603 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(3) | 16COLOR | TXT256x256
local BGCNT_BG1   = 0x5E06 -- SCREENBASE(30) | CHARBASE(1) | PRIORITY(2) | TXT512x256
local BGCNT_BG2   = 0x1C8D -- SCREENBASE(28) | CHARBASE(3) | PRIORITY(1) | 256COLOR

local TM_OPT_BG0 = 349
local TM_OPT_BG1 = 350
local TM_OPT_BG2 = 358

-- Player Data sprites by language (player_data.c: kPlayerDataButtonAnims / kPlayerDataTitleAnims / kOptionsControlsHintTiles)
local PD_ANIM_BY_LANG = {
    [0] = 1031, -- JP
    [1] = 1090, -- EN
    [2] = 1091, -- DE
    [3] = 1092, -- FR
    [4] = 1094, -- ES
    [5] = 1093, -- IT
}

local PD_CTRL_BY_LANG = {
    [0] = 1032,
    [1] = 1095,
    [2] = 1096,
    [3] = 1097,
    [4] = 1099,
    [5] = 1098,
}

-- Delete Save confirmation sprites by language (delete_save_data.c: kDeleteSaveButtonTiles..kDeleteSaveConfirmHeadlineTiles)
local DEL_ANIM_BY_LANG = {
    [0] = 1024, -- JP
    [1] = 1065, -- EN
    [2] = 1066, -- DE
    [3] = 1067, -- FR
    [4] = 1069, -- ES
    [5] = 1068, -- IT
}

local ANIMATION_PD_CURSOR   = 1031 -- variant 5 (kOptionsMenuCursorAnim)
local ANIMATION_DEL_OUTLINE = 1025 -- variant 3 (kDeleteSaveOutlineTile)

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

local function input_up()
    return sa3.input and (sa3.input.pressed("up") or sa3.input.repeated("up") or sa3.input.action_pressed("up"))
end

local function input_down()
    return sa3.input and (sa3.input.pressed("down") or sa3.input.repeated("down") or sa3.input.action_pressed("down"))
end

local function input_left()
    return sa3.input and (sa3.input.pressed("left") or sa3.input.repeated("left") or sa3.input.action_pressed("left"))
end

local function input_right()
    return sa3.input and (sa3.input.pressed("right") or sa3.input.repeated("right") or sa3.input.action_pressed("right"))
end

local function input_confirm()
    return sa3.input and (sa3.input.pressed("a") or sa3.input.pressed("start")
        or sa3.input.action_pressed("confirm") or sa3.input.action_pressed("start"))
end

local function input_cancel()
    return sa3.input and (sa3.input.pressed("b") or sa3.input.action_pressed("cancel"))
end

local function update_bg2_gear(ctx, angle_u16)
    local rad = (angle_u16 / 65536.0) * (2.0 * math.pi)
    local c = math.cos(rad)
    local s = math.sin(rad)
    local pa = math.floor(c * 256.0 + 0.5)
    local pb = math.floor(-s * 256.0 + 0.5)
    local pc = math.floor(s * 256.0 + 0.5)
    local pd = math.floor(c * 256.0 + 0.5)
    local refx = math.floor((64.0 - (pa * 208.0 + pb * 92.0) / 256.0) * 256.0)
    local refy = math.floor((64.0 - (pc * 208.0 + pd * 92.0) / 256.0) * 256.0)
    ctx:bg_set_affine(2, pa, pb, pc, pd, refx, refy)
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
    cursor_sfx = "se.menu_cursor",
    confirm_sfx = "se.menu_confirm",
    cancel_sfx = "se.abort",
    back_screen = "main_menu",
    continue_screen = "character_select",
    new_game_screen = "character_select",
    chapter_screen = "chapter_select",

    init = function(ctx, params)
        local entries = {
            { id = "continue", variant = 0 },
            { id = "new_game", variant = 1 },
        }
        if sa3.screens and sa3.screens.get and sa3.screens.get("chapter_select") then
            entries[#entries + 1] = { id = "chapters", variant = 2 }
        end
        entries[#entries + 1] = { id = "delete", variant = 3 }

        ctx.state = {
            cursor = 1,
            confirm_delete = false,
            delete_cursor = 2, -- 1 = YES, 2 = NO (default NO for safety)
            entries = entries,
            frame = 0,
            angle = 0,
            phase = "fade_in",
            fade = 16,
            pending = nil,
            params = params or {},
        }

        ctx:set_dispcnt(DISPCNT_OPT)
        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_OPT_BG0, 0x0000, 0x3000, 0)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, 0, 0)
        ctx:bg_load_tilemap(1, TM_OPT_BG1, 0x4000, 0xF000, 1)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(2, 0, 0)
        ctx:bg_load_tilemap(2, TM_OPT_BG2, 0xC000, 0xE000, 6)
        update_bg2_gear(ctx, 0)

        ctx:set_blend(0x3FFF, 0, 16)
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        local n = #st.entries
        st.frame = st.frame + 1
        st.angle = (st.angle + 0x60) & 0xFFFF

        ctx:bg_scroll(0, math.floor(st.frame / 2) & 0xFF, math.floor(st.frame / 2) & 0xFF)
        update_bg2_gear(ctx, st.angle)

        if st.phase == "fade_in" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade > 0 then
                st.fade = st.fade - 1
            else
                ctx:set_blend(0, 0, 0)
                st.phase = "active"
            end

        elseif st.phase == "active" then
            if st.confirm_delete then
                if input_left() or input_right() or input_up() or input_down() then
                    st.delete_cursor = (st.delete_cursor == 1) and 2 or 1
                    play_cue(cfg.cursor_sfx)
                elseif input_confirm() then
                    if st.delete_cursor == 1 then
                        play_cue(cfg.confirm_sfx)
                        if sa3.save then
                            if sa3.save.delete_slot then
                                pcall(sa3.save.delete_slot)
                            end
                            if sa3.save.reset then
                                pcall(sa3.save.reset)
                            end
                            if sa3.save.save then
                                pcall(sa3.save.save)
                            end
                        end
                    else
                        play_cue(cfg.cancel_sfx)
                    end
                    st.confirm_delete = false
                elseif input_cancel() then
                    play_cue(cfg.cancel_sfx)
                    st.confirm_delete = false
                end
            else
                if n > 0 and input_up() then
                    st.cursor = ((st.cursor - 2) % n) + 1
                    play_cue(cfg.cursor_sfx)
                elseif n > 0 and input_down() then
                    st.cursor = (st.cursor % n) + 1
                    play_cue(cfg.cursor_sfx)
                elseif n > 0 and input_confirm() then
                    local item = st.entries[st.cursor]
                    play_cue(cfg.confirm_sfx)
                    if item.id == "delete" then
                        st.confirm_delete = true
                        st.delete_cursor = 2
                    else
                        st.pending = { kind = "select", id = item.id }
                        st.fade = 0
                        st.phase = "fade_out"
                    end
                elseif input_cancel() then
                    play_cue(cfg.cancel_sfx)
                    st.pending = { kind = "back" }
                    st.fade = 0
                    st.phase = "fade_out"
                end
            end

        elseif st.phase == "fade_out" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade < 16 then
                st.fade = st.fade + 1
            else
                local pend = st.pending
                if pend and pend.kind == "select" then
                    if pend.id == "chapters" then
                        open_or_fallback(ctx, cfg.chapter_screen or "chapter_select", { from = "save_select" })
                    elseif pend.id == "new_game" then
                        open_or_fallback(ctx, cfg.new_game_screen or "character_select", { mode = "story", new_game = true })
                    else
                        open_or_fallback(ctx, cfg.continue_screen or "character_select", { mode = "story", new_game = false })
                    end
                else
                    open_or_fallback(ctx, cfg.back_screen or "main_menu", { from = "save_select" })
                end
                return
            end
        end

        -- Draw authentic GBA Player Data / Delete Save sprites
        local lang = get_language()
        local pd_anim = PD_ANIM_BY_LANG[lang] or 1090
        local ctrl_anim = PD_CTRL_BY_LANG[lang] or 1095

        if st.confirm_delete then
            local del_anim = DEL_ANIM_BY_LANG[lang] or 1065
            ctx:draw_gba_sprite(del_anim, 3, 100, 14, { oam_flags = 0, colors = "options", key = "del_hdr" })
            ctx:draw_gba_sprite(del_anim, 0, 55, 70, { oam_flags = 0x40, colors = "options", key = "del_yes" })
            ctx:draw_gba_sprite(del_anim, 1, 55, 96, { oam_flags = 0x40, colors = "options", key = "del_no" })
            local oy = (st.delete_cursor == 1) and 70 or 96
            ctx:draw_gba_sprite(ANIMATION_DEL_OUTLINE, 3, 55, oy, { oam_flags = 0, colors = "options", key = "del_outline" })
        else
            ctx:draw_gba_sprite(pd_anim, 4, 100, 14, { oam_flags = 0, colors = "options", key = "pd_hdr" })
            for i, item in ipairs(st.entries) do
                local y = 44 + (i - 1) * 20
                ctx:draw_gba_sprite(pd_anim, item.variant or ((i - 1) % 4), 24, y, {
                    oam_flags = 0x40,
                    colors = "options",
                    key = "pd_btn_" .. i,
                })
            end
            local cy = 44 + (st.cursor - 1) * 20
            ctx:draw_gba_sprite(ANIMATION_PD_CURSOR, 5, 23, cy + 1, { oam_flags = 0, colors = "options", key = "pd_cursor" })
        end

        -- Control legend footer
        ctx:draw_gba_sprite(ctrl_anim, 0, 0, 138, { oam_flags = 0, colors = "options", key = "ctrl" })
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:set_blend(0, 0, 0)
        end
        ctx.state = nil
    end,
}
