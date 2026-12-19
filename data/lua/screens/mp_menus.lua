-- Multiplayer Menus (Step 6D2).
-- Registered in sa3.screens as "mp_menus" (auto-loaded from screens/mp_menus.lua).
-- Uses real GBA tilemaps and sprites matching src/game/sa3/main_menu.c (Multiplayer submenu).

local DISPLAY_CENTER_X = 120

-- GBA register / tilemap constants matching src/game/sa3/main_menu.c
local DISPCNT_MP = 0x1741 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | BG2_ON | OBJ_ON
local BGCNT_BG0  = 0x4E07 -- SCREENBASE(14) | CHARBASE(1) | PRIORITY(3) | 16COLOR | TXT512x256
local BGCNT_BG1  = 0x0601 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(1) | 16COLOR | TXT256x256
local BGCNT_BG2  = 0x188A -- SCREENBASE(24) | CHARBASE(2) | PRIORITY(2) | 256COLOR | AFF128x128

local TM_MM_BG0    = 343
local TM_MM_BG1    = 344
local TM_MM_MP_BG2 = 346 -- Multi-Play affine backdrop

-- Main menu / multiplayer button anims by language (kMainMenuSpecialButtonAnims..kMainMenuResultsTimeAttackButton2Anims)
local MM_ANIM_BY_LANG = {
    [0] = 1014, -- JP
    [1] = 1018, -- EN
    [2] = 1019, -- DE
    [3] = 1020, -- FR
    [4] = 1021, -- ES
    [5] = 1022, -- IT
}

local ANIMATION_CHAO_EMBLEM = 1015

local MODE_VARIANTS = {
    coop       = 12,
    race       = 14,
    chao_hunt  = 16,
    single_pak = 18,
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

local function input_up()
    return sa3.input and (sa3.input.pressed("up") or sa3.input.repeated("up") or sa3.input.action_pressed("up"))
end

local function input_down()
    return sa3.input and (sa3.input.pressed("down") or sa3.input.repeated("down") or sa3.input.action_pressed("down"))
end

local function input_confirm()
    return sa3.input and (sa3.input.pressed("a") or sa3.input.pressed("start")
        or sa3.input.action_pressed("confirm") or sa3.input.action_pressed("start"))
end

local function input_cancel()
    return sa3.input and (sa3.input.pressed("b") or sa3.input.action_pressed("cancel"))
end

local function update_bg2_affine(ctx, angle_u16)
    local rad = (angle_u16 / 65536.0) * (2.0 * math.pi)
    local c = math.cos(rad)
    local s = math.sin(rad)
    local pa = math.floor(c * 256.0 + 0.5)
    local pb = math.floor(-s * 256.0 + 0.5)
    local pc = math.floor(s * 256.0 + 0.5)
    local pd = math.floor(c * 256.0 + 0.5)
    local refx = math.floor((64.0 - (pa * 48.0 + pb * 86.0) / 256.0) * 256.0)
    local refy = math.floor((64.0 - (pc * 48.0 + pd * 86.0) / 256.0) * 256.0)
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
    modes = {
        { id = "coop",       label = "CO-OP STORY", screen = "character_select",    params = { mode = "coop" } },
        { id = "race",       label = "VS RACE",     screen = "character_select_mp", params = { mode = "race" } },
        { id = "chao_hunt",  label = "CHAO HUNT",   screen = "character_select_mp", params = { mode = "chao_hunt" } },
        { id = "single_pak", label = "SINGLE-PAK",  screen = "character_select_mp", params = { mode = "single_pak" } },
    },

    init = function(ctx, params)
        local cfg = ctx.config or {}
        ctx.state = {
            cursor = 1,
            modes = cfg.modes or {},
            frame = 0,
            angle = 0,
            phase = "fade_in",
            fade = 16,
            pending = nil,
            params = params or {},
        }

        ctx:set_dispcnt(DISPCNT_MP)
        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_MM_BG0, 0x4000, 0x7000, 0)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, 0, 0)
        ctx:bg_load_tilemap(1, TM_MM_BG1, 0x0000, 0x3000, 1)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(2, 0, 0)
        ctx:bg_load_tilemap(2, TM_MM_MP_BG2, 0x8000, 0xC000, 6)
        update_bg2_affine(ctx, 0)

        ctx:set_blend(0x3FFF, 0, 16)
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        local n = #st.modes
        st.frame = st.frame + 1
        st.angle = (st.angle + 0x90) & 0xFFFF

        ctx:bg_scroll(0, st.frame & 0x1FF, 0)
        update_bg2_affine(ctx, st.angle)

        if st.phase == "fade_in" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade > 0 then
                st.fade = st.fade - 1
            else
                ctx:set_blend(0, 0, 0)
                st.phase = "active"
            end

        elseif st.phase == "active" then
            if n > 0 and input_up() then
                st.cursor = ((st.cursor - 2) % n) + 1
                play_cue(cfg.cursor_sfx)
            elseif n > 0 and input_down() then
                st.cursor = (st.cursor % n) + 1
                play_cue(cfg.cursor_sfx)
            elseif n > 0 and input_confirm() then
                play_cue(cfg.confirm_sfx)
                st.pending = { kind = "select", item = st.modes[st.cursor] }
                st.fade = 0
                st.phase = "fade_out"
            elseif input_cancel() then
                play_cue(cfg.cancel_sfx)
                st.pending = { kind = "back" }
                st.fade = 0
                st.phase = "fade_out"
            end

        elseif st.phase == "fade_out" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade < 16 then
                st.fade = st.fade + 1
            else
                local pend = st.pending
                if pend and pend.kind == "select" and pend.item then
                    open_or_fallback(ctx, pend.item.screen or "character_select_mp", pend.item.params)
                else
                    open_or_fallback(ctx, cfg.back_screen or "main_menu", { from = "mp_menus" })
                end
                return
            end
        end

        -- Draw authentic GBA Multiplayer submenu sprites
        local lang = get_language()
        local anim = MM_ANIM_BY_LANG[lang] or 1018

        -- Submenu header banner
        ctx:draw_gba_sprite(anim, 25, DISPLAY_CENTER_X, 14, { oam_flags = 0x40, key = "mp_hdr" })
        ctx:draw_gba_sprite(ANIMATION_CHAO_EMBLEM, 2, 48, 86, { oam_flags = 0x100, key = "mp_emblem" })

        for i, item in ipairs(st.modes) do
            local sel = (i == st.cursor)
            local base_var = MODE_VARIANTS[item.id] or (12 + ((i - 1) % 4) * 2)
            local var = base_var + (sel and 1 or 0)
            local bx = sel and 152 or 160
            local by = 42 + (i - 1) * 28

            ctx:draw_gba_sprite(anim, var, bx, by, {
                oam_flags = sel and 0x20 or 0x60,
                key = "mp_btn_" .. i,
            })
            if sel then
                local bob = math.floor((st.frame % 24) / 6)
                ctx:draw_gba_sprite(anim, 28, bx - 58 - bob, by, { oam_flags = 0, key = "mp_arrow" })
            end
        end
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:set_blend(0, 0, 0)
        end
        ctx.state = nil
    end,
}
