-- Main Menu & Time Attack Results Menu (`main_menu`).
-- Registered in sa3.screens as "main_menu" (auto-loaded from screens/main_menu.lua).
-- Matches GBA src/game/sa3/main_menu.c (and /tmp/sa3_decomp_ref/src/game/sa3/main_menu.c) 1:1:
--   - All 6 entryMode paths via params.entry_mode (0=1P sub, 1=Main, 2=TA results, 3=Boss TA results, 4=MP sub, 5=TA sub)
--   - Exact BG0 HBlank striped wipe, BG1 vertical scroll, BG2 affine rotation & zoom
--   - Exact 2-half button sprites + SpriteXform_Apply spin-flip + main_menu.row0/row1/row3 palette swap
--   - Exact Chao + mini-Chao + category emblem + MP/TA Chao speech bubbles (MainMenuChaoBubble)
--   - Secret Special Stage Select input code (UP, R, DOWN, L, RIGHT, LEFT) & Options-Left Credits Hint shortcut
--   - Preserves mod extensibility (`extra_entries`, `entries`, `back_screen`, SFX overrides)

-- GBA register / tilemap constants matching src/game/sa3/main_menu.c (MainMenu_InitBackgrounds)
local DISPCNT_MM   = 0x3741 -- MODE_1 | BG0_ON | BG1_ON | BG2_ON | OBJ_ON | OBJ_1D_MAP | WIN0_ON
local BGCNT_BG0    = 0x4E07 -- SCREENBASE(14) | CHARBASE(1) | PRIORITY(3) | 16COLOR | TXT512x256
local BGCNT_BG1    = 0x0601 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(1) | 16COLOR | TXT256x256
local BGCNT_BG2    = 0x188A -- SCREENBASE(24) | CHARBASE(2) | PRIORITY(2) | 256COLOR | AFF128x128

local TM_MM_BG0 = 343
local TM_MM_BG1 = 344
-- kMainMenuButtonBgTilemaps[4]: BG2 affine backdrop tilemaps per category (0..3)
local TM_MM_BG2 = { [0] = 345, [1] = 346, [2] = 347, [3] = 348 }

-- Language -> button sprite anim ID (kMainMenuStoryButtonAnims..kMainMenuMultiplayerSecondOptionAnims)
local MM_ANIM_BY_LANG = {
    [0] = 1014, -- JP
    [1] = 1018, -- EN
    [2] = 1019, -- DE
    [3] = 1020, -- FR
    [4] = 1021, -- ES
    [5] = 1022, -- IT
}

-- kMainMenuChaoPoseAnims[4]: Emblem variants on anim 1015 (index 0..3 -> var 3, 2, 1, 0)
local ANIMATION_CHAO = 1015
local EMBLEM_VAR     = { [0] = 3, [1] = 2, [2] = 1, [3] = 0 }
local CHAO_MAIN_VAR  = 4 -- kMainMenuChaoTileLoads[0]
local CHAO_MINI_VAR  = 5 -- kMainMenuChaoTileLoads[1]

-- kMainMenuChaoAccessoryOffsets[4][2]: Mini-Chao offset from main Chao per chao_pose (0..3)
local CHAO_MINI_OFF = {
    [0] = {  24, -46 },
    [1] = {   7, -49 },
    [2] = {  -4, -49 },
    [3] = { -18, -44 },
}

-- Speech bubble sprites (kMainMenuChaoMessageSprites, kMainMenuTimeAttackMessageAnims..kMainMenuMultiplayerMessageAltAnims)
local ANIMATION_MSG_BOX  = 1016 -- var 0 = MP box quadrant, var 1 = TA box quadrant, var 2 = tail
local ANIMATION_MSG_TEXT = 1017
local MSG_MP_VAR_0       = { [0] = 0, [1] = 4, [2] =  8, [3] = 12, [4] = 16, [5] = 20 } -- kMainMenuMultiplayerMessageAnims
local MSG_MP_VAR_1       = { [0] = 1, [1] = 5, [2] =  9, [3] = 13, [4] = 17, [5] = 21 } -- kMainMenuMultiplayerMessageAltAnims
local MSG_TA_VAR_0       = { [0] = 2, [1] = 6, [2] = 11, [3] = 14, [4] = 18, [5] = 22 } -- kMainMenuTimeAttackMessageAnims
local MSG_TA_VAR_1       = { [0] = 3, [1] = 7, [2] = 10, [3] = 15, [4] = 19, [5] = 23 } -- kMainMenuTimeAttackMessageAltAnims

-- kMainMenuSecretCodeKeys[6]: Secret Special Stage Select button sequence
local SECRET_KEYS = { "up", "r", "down", "l", "right", "left" }

local BGM_MAIN_MENU_ID               = 0x02
local BGM_TIME_ATTACK_2_ID           = 0x48
local SFX_MAIN_MENU_LOCKED_BUTTON_ID = 0x69
local SFX_SELECT_ID                  = 0x6A
local SFX_ABORT_ID                   = 0x6B
local SFX_DPAD_SELECT_ID             = 0x6C

local function sin_24_8(idx)
    local rad = ((idx & 0x3FF) / 1024.0) * (2.0 * math.pi)
    local q14 = math.floor(math.sin(rad) * 16384.0 + 0.5)
    return q14 >> 6
end

local function cos_24_8(idx)
    return sin_24_8(idx + 256)
end

local function asr8(v)
    return v >> 8
end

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

local function get_feature_unlock_bits()
    if sa3.save and tonumber(sa3.save.unlock_flags) then
        return tonumber(sa3.save.unlock_flags)
    end
    return 0
end

local function play_sfx(id, cue)
    if type(cue) == "string" and cue ~= "" then
        if sa3.audio and sa3.audio.play then
            pcall(sa3.audio.play, cue)
            return
        end
    end
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local function play_bgm(is_ta_results)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(is_ta_results and BGM_TIME_ATTACK_2_ID or BGM_MAIN_MENU_ID)
    elseif sa3.audio and sa3.audio.music and sa3.audio.music.play then
        pcall(sa3.audio.music.play, is_ta_results and "mus.time_attack_2" or "mus.main_menu", { restart = true })
    end
end

local function make_btn_pair(anim, base_var, oam_flags, init_frame_flags)
    if not (sa3.ui and sa3.ui.hud_sprite) then
        return nil
    end
    local s0 = sa3.ui.hud_sprite(anim, base_var, {
        oam_flags = oam_flags,
        frame_flags = init_frame_flags or 0,
        speed = 0x10,
    })
    s0:update()
    local s1 = sa3.ui.hud_sprite(anim, base_var + 1, {
        oam_flags = oam_flags,
        frame_flags = init_frame_flags or 0,
        speed = 0x10,
    })
    s1:update()
    return { s0, s1 }
end

local function draw_btn_pair(pair, x, y, selected, q_scale_x, q_scale_y)
    if pair == nil then return end
    local col = nil
    if selected then
        col = (q_scale_x <= 0) and "main_menu.row3" or "main_menu.row1"
    end
    for i = 1, 2 do
        local s = pair[i]
        if selected then
            s:set_frame_flags(0x61)
            s:draw(x, y, {
                scale_x = q_scale_x,
                scale_y = q_scale_y,
                rotation = 0,
                colors = col,
                update = false,
            })
        else
            s:set_frame_flags(0)
            s:draw(x, y, {
                update = false,
            })
        end
    end
end

local function load_bg2(ctx, idx)
    local tm = TM_MM_BG2[idx] or TM_MM_BG2[0]
    ctx:bg_load_tilemap(2, tm, 0x8000, 0xC000, 6, 0x10, 0x10)
end

local function load_main_buttons(st)
    local anim = MM_ANIM_BY_LANG[st.lang] or 1018
    if st.is_ta_results then
        local rec_var = (st.entry_mode == 3) and 20 or 18
        st.main_btns[0] = make_btn_pair(anim, 14, 0x00, 0x20)
        st.main_btns[1] = make_btn_pair(anim, 16, 0x40, 0)
        st.main_btns[2] = make_btn_pair(anim, rec_var, 0x80, 0)
        st.main_btns[3] = make_btn_pair(anim, 22, 0xC0, 0)
        st.special_btn = nil
    else
        st.main_btns[0] = make_btn_pair(anim, 0, 0x00, 0x20)
        st.main_btns[1] = make_btn_pair(anim, 2, 0x40, 0)
        st.main_btns[2] = make_btn_pair(anim, 4, 0x80, 0)
        st.main_btns[3] = make_btn_pair(anim, 6, 0xC0, 0)
        st.special_btn = make_btn_pair(anim, 12, 0xC0, 0)
    end
end

local function load_sub_buttons(st, which)
    local anim = MM_ANIM_BY_LANG[st.lang] or 1018
    if which == 0 then
        -- 1P Game submenu: Single / Co-op
        st.sub_btns[0] = make_btn_pair(anim, 8, 0xC0, 0)
        st.sub_btns[1] = make_btn_pair(anim, 10, 0xC0, 0)
    elseif which == 1 then
        -- Multiplayer submenu: Multi-Pak / Single-Pak
        st.sub_btns[0] = make_btn_pair(anim, 24, 0xC0, 0)
        st.sub_btns[1] = make_btn_pair(anim, 26, 0xC0, 0)
    elseif which == 2 then
        -- Time Attack submenu: Zone / Boss (JP uses 1014, all non-JP use 1018)
        local ta_anim = (st.lang == 0) and 1014 or 1018
        st.sub_btns[0] = make_btn_pair(ta_anim, 28, 0xC0, 0)
        st.sub_btns[1] = make_btn_pair(ta_anim, 30, 0xC0, 0)
    end
end

local function init_chao_sprites(st)
    if not (sa3.ui and sa3.ui.hud_sprite) then return end
    st.spr_chao = sa3.ui.hud_sprite(ANIMATION_CHAO, CHAO_MAIN_VAR, { oam_flags = 0x140, frame_flags = 0, speed = 0x10 })
    st.spr_chao:update()
    st.spr_mini = sa3.ui.hud_sprite(ANIMATION_CHAO, CHAO_MINI_VAR, { oam_flags = 0x140, frame_flags = 0, speed = 0x10 })
    st.spr_mini:update()
    st.spr_emblem = sa3.ui.hud_sprite(ANIMATION_CHAO, EMBLEM_VAR[0], { oam_flags = 0x100, frame_flags = 0, speed = 0x10 })
    st.spr_emblem:update()
    st.spr_msg_box = sa3.ui.hud_sprite(ANIMATION_MSG_BOX, 0, { oam_flags = 0x40, frame_flags = 0, speed = 0x10 })
    st.spr_msg_tail = sa3.ui.hud_sprite(ANIMATION_MSG_BOX, 2, { oam_flags = 0x00, frame_flags = 0, speed = 0x10 })
    st.spr_msg_tail:update()
    st.spr_msg_text = sa3.ui.hud_sprite(ANIMATION_MSG_TEXT, 0, { oam_flags = 0x40, frame_flags = 0, speed = 0x10 })
end

-- MainMenu_UpdateBgSpin: BG2 rotation angle & zoom-in
local function step_bg2_spin(st)
    if st.bg_spin_slow == 0 then
        st.bg_rotation = (st.bg_rotation - 0x400) & 0xFFFF
    else
        st.bg_rotation = (st.bg_rotation - 0x100) & 0xFFFF
    end
    if st.bg_scale > 0x180 then
        st.bg_scale = st.bg_scale - 0x20
        if st.bg_scale <= 0x180 then
            st.bg_spin_slow = 1
        end
    else
        st.bg_scale = 0x180
    end
end

-- MainMenu_ScrollBackground / MainMenu_ApplyBgScroll: BG1 vertical scroll
local function step_bg1_scroll(st)
    st.q_bg_scroll_x = 0
    st.q_bg_scroll_y = st.q_bg_scroll_y + 0x100
end

local function apply_bg1_scroll(ctx, st)
    ctx:bg_scroll(1, asr8(st.q_bg_scroll_x), asr8(st.q_bg_scroll_y))
end

-- MainMenu_UpdateBgAffine: BG2 affine transform
local function apply_bg2_affine(ctx, st)
    ctx:bg_set_affine_gba(2, st.bg_rotation >> 6, st.bg_scale, st.bg_scale, 0x40, 0x40, 0x48, 0x50)
end

-- MainMenu_UpdateScanlineWipe: BG0 alternating 8px HBlank horizontal stripes
local function step_bg0_stripes(st)
    if type(st.params._set_bg0_stripes) == "function" then
        st.params._set_bg0_stripes(st.scanline_offset & 0xFFFF)
    end
    if st.chao_state <= 2 then
        if st.scanline_offset < 0 then
            st.scanline_offset = st.scanline_offset + 10
            return 0
        else
            return 1
        end
    else
        if st.scanline_offset <= -260 then
            return 1
        end
        st.scanline_offset = st.scanline_offset - 10
        return 0
    end
end

-- MainMenu_UpdateButtonPulse: Selected button 3D spin-flip scale
local function step_pulse_scale(st)
    st.pulse_phase = (st.pulse_phase + 2) & 0xFF
    local s = sin_24_8(st.pulse_phase * 4)
    st.q_pulse_scale_x = s + (s >> 1)
    if st.q_pulse_scale_x == 0 or st.q_pulse_scale_x == 0xFF then
        local s2 = sin_24_8(((st.pulse_phase + 3) & 0xFF) * 4)
        st.q_pulse_scale_x = s2 + (s2 >> 1)
    end
    st.q_pulse_scale_y = 0x180
end

-- MainMenu_UpdateChaoPosition: Main Chao flight & bob
local function step_chao1(st)
    st.chao_bob_phase = (st.chao_bob_phase + 3) & 0xFF
    if st.q_chao_x <= 0x5000 and st.chao_state == 0 then
        st.q_chao_x = st.q_chao_x + 0x400
        if st.q_chao_x > 0x4FFF then
            st.chao_state = 2
        end
    elseif st.q_chao_x > 0x4FFF and st.chao_state == 1 then
        st.q_chao_x = st.q_chao_x - 0x300
        if st.q_chao_x <= 0x5000 then
            st.q_chao_x = 0x5000
            st.chao_state = 2
        end
    elseif st.chao_state == 3 then
        st.q_chao_x = st.q_chao_x - 0x400
    end
    st.q_chao_y = (cos_24_8(st.chao_bob_phase * 4) * 4) + (86 << 8)
end

-- MainMenu_UpdateChaoAccessory: Mini-Chao orbit/follow
local function step_chao2(st)
    st.chao_bob_phase = (st.chao_bob_phase + 3) & 0xFF
    if st.chao_state == 0 then
        st.q_chao_accessory_x = st.q_chao_x - 0x300
        st.q_chao_accessory_y = st.q_chao_y - (54 << 8)
    elseif st.chao_state == 1 or st.chao_state == 3 then
        st.q_chao_accessory_x = st.q_chao_x + 0x300
        st.q_chao_accessory_y = st.q_chao_y - (54 << 8)
    elseif st.chao_state == 2 then
        local off = CHAO_MINI_OFF[st.chao_pose] or CHAO_MINI_OFF[0]
        st.q_chao_accessory_x = st.q_chao_x - (off[1] << 8)
        st.q_chao_accessory_y = st.q_chao_y + (off[2] << 8)
    end
    st.q_chao_accessory_y = st.q_chao_accessory_y + (sin_24_8(st.chao_bob_phase * 4) * 2)
end

-- MainMenu_DisplayChao: Draw Chao, mini-Chao, and category emblem
local function draw_chao(st)
    if st.spr_chao == nil then return end
    local flip = (st.chao_state == 1 or st.chao_state == 3) and 0x400 or 0
    local cx = asr8(st.q_chao_x)
    local cy = asr8(st.q_chao_y)

    st.spr_chao:set_frame_flags(flip)
    st.spr_chao:draw(cx, cy, { update = false })

    st.spr_mini:set_frame_flags(0)
    st.spr_mini:draw(asr8(st.q_chao_accessory_x), asr8(st.q_chao_accessory_y), { update = false })

    local evar = EMBLEM_VAR[st.chao_pose] or 3
    st.spr_emblem:set(ANIMATION_CHAO, evar)
    st.spr_emblem:set_frame_flags(flip)
    st.spr_emblem:draw(cx, cy, { update = true })
end

-- MainMenuChaoMessage_Display: Draw MP / TA Chao speech bubble (MainMenuChaoBubble)
local function draw_chao_message(st)
    if st.msg_type == nil or st.message_state == 0x0B then
        return
    end
    if st.spr_msg_box == nil then return end

    local mx = st.msg_x
    local my = st.msg_y
    local box_var = (st.msg_type == 1) and 1 or 0
    local flags_quads = { 0, 0x400, 0x800, 0xC00 }
    for q = 1, 4 do
        st.spr_msg_box:set(ANIMATION_MSG_BOX, box_var)
        st.spr_msg_box:set_frame_flags(flags_quads[q])
        st.spr_msg_box:draw(mx, my, { update = true })
    end

    local tx, ty
    if st.msg_type == 0 then
        tx = mx - 0x41
        ty = my + 0x0C
    else
        tx = mx - 0x2D
        ty = my + 8
    end
    st.spr_msg_tail:set_frame_flags(0)
    st.spr_msg_tail:draw(tx, ty, { update = true })

    local tvar
    if st.msg_type == 0 then
        tvar = (st.message_state == 0) and (MSG_MP_VAR_0[st.lang] or 4) or (MSG_MP_VAR_1[st.lang] or 5)
    else
        tvar = (st.message_state == 0) and (MSG_TA_VAR_0[st.lang] or 6) or (MSG_TA_VAR_1[st.lang] or 7)
    end
    st.spr_msg_text:set(ANIMATION_MSG_TEXT, tvar)
    st.spr_msg_text:set_frame_flags(0)
    st.spr_msg_text:draw(mx, my, { update = true })
end

local function draw_main_buttons(st)
    -- Order matches main_menu.c: 1, 3, 0, 2 (MainMenu_DisplayMultiplayerButton, MainMenu_DisplayOptionsButton, MainMenu_DisplayStoryButton, MainMenu_DisplayTimeAttackButton)
    local order = { 1, 3, 0, 2 }
    for _, idx in ipairs(order) do
        draw_btn_pair(
            st.main_btns[idx],
            asr8(st.btn_x[idx]),
            asr8(st.btn_y[idx]),
            st.highlit == idx,
            st.q_pulse_scale_x,
            st.q_pulse_scale_y
        )
    end
end

local function draw_sub_buttons(st)
    -- Order matches main_menu.c: 1, 0 (MainMenu_DisplaySubButtonSecond, MainMenu_DisplaySubButtonFirst)
    draw_btn_pair(st.sub_btns[1], asr8(st.sub_x[1]), asr8(st.sub_y[1]), st.sub_selection == 1, st.q_pulse_scale_x, st.q_pulse_scale_y)
    draw_btn_pair(st.sub_btns[0], asr8(st.sub_x[0]), asr8(st.sub_y[0]), st.sub_selection == 0, st.q_pulse_scale_x, st.q_pulse_scale_y)
end

-- MainMenu_SlideButtonsIn / MainMenu_SlideButtonsOut / MainMenu_SlideSubButtonsIn / MainMenu_SlideSubButtonsOut
local function slide_main_in(st)
    local done = 0
    for i = 0, 3 do
        if st.btn_x[i] <= 0xAA00 then
            st.btn_x[i] = 0xAA00
            done = done + 1
        else
            st.btn_x[i] = st.btn_x[i] - 0xC00
        end
    end
    return done
end

local function slide_main_out(st)
    local done = 0
    for i = 0, 3 do
        if st.btn_x[i] >= 0x12C00 then
            st.btn_x[i] = 0x12C00
            done = done + 1
        else
            st.btn_x[i] = st.btn_x[i] + 0x1800
        end
    end
    return done
end

local function slide_sub_in(st)
    local done = 0
    for i = 0, 1 do
        if st.sub_x[i] <= 0xAA00 then
            st.sub_x[i] = 0xAA00
            done = done + 1
        else
            st.sub_x[i] = st.sub_x[i] - 0xC00
        end
    end
    return done
end

local function slide_sub_out(st)
    local done = 0
    for i = 0, 1 do
        if st.sub_x[i] >= 0x12C00 then
            st.sub_x[i] = 0x12C00
            done = done + 1
        else
            st.sub_x[i] = st.sub_x[i] + 0x1800
        end
    end
    return done
end

-- MainMenu_UpdateSecretCode: Secret Special Stage Select unlock sequence
local function check_secret_unlock(st)
    local can_unlock = false
    if type(st.params._can_special_unlock) == "function" then
        local ok, v = pcall(st.params._can_special_unlock)
        can_unlock = ok and (v == true)
    elseif sa3.emeralds and type(sa3.emeralds.all) == "function" then
        local ok, v = pcall(sa3.emeralds.all)
        can_unlock = ok and (v == true)
    end
    if not can_unlock then
        return false
    end
    if st.secret_code_progress > 9 then
        return true
    end
    local inp = sa3.input
    if inp == nil then return false end
    local next_key = SECRET_KEYS[st.secret_code_progress + 2] -- secret_code_progress starts at -1 -> index 1
    if next_key and inp.pressed(next_key) then
        st.secret_code_progress = st.secret_code_progress + 1
        if st.secret_code_progress == 5 then
            play_sfx(SFX_DPAD_SELECT_ID)
            st.secret_code_progress = 10
            return true
        end
    elseif inp.pressed(SECRET_KEYS[1]) then
        st.secret_code_progress = 0
    else
        local any_pressed = inp.pressed("a") or inp.pressed("b") or inp.pressed("select") or inp.pressed("start")
            or inp.pressed("right") or inp.pressed("left") or inp.pressed("up") or inp.pressed("down")
            or inp.pressed("r") or inp.pressed("l")
        if any_pressed then
            st.secret_code_progress = -1
        end
    end
    return false
end

local function dispatch_transition(ctx, st)
    local fn = st.params._transition
    local is_ta = st.is_ta_results
    local btn = st.highlit
    local sub = st.sub_selection
    if type(st.params._clear_hblank) == "function" then
        pcall(st.params._clear_hblank)
    end
    if type(fn) == "function" then
        ctx:close()
        fn(is_ta, btn, sub)
    else
        -- Fallback when opened directly via sa3.screens.open("main_menu", ...)
        if btn == 4 then
            ctx:close("title", 1)
        elseif btn == 3 then
            if sa3.screens and sa3.screens.open and sa3.screens.open("options", {}) then
                ctx:close()
            else
                ctx:close("title", 1)
            end
        else
            if sa3.screens and sa3.screens.open and sa3.screens.open("character_select", { mode = "story" }) then
                ctx:close()
            else
                ctx:close("title", 1)
            end
        end
    end
end

local function open_mod_entry(ctx, item)
    if type(item.on_select) == "function" then
        pcall(item.on_select, ctx)
        if ctx.valid then
            ctx:close("main_menu", 0, 1)
        end
        return
    end
    local target = item.screen
    if type(target) == "string" and target ~= "" and sa3.screens and sa3.screens.open then
        local ok, res = pcall(sa3.screens.open, target, item.params or {})
        if ok and res == true then
            ctx:close()
            return
        end
    end
    ctx:close("main_menu", 0, 1)
end

return {
    cursor_sfx = "se.dpad_select",
    confirm_sfx = "se.select",
    cancel_sfx = "se.abort",
    back_screen = "title",
    entries = {
        { id = "story",       label = "1P GAME",     screen = "character_select", params = { mode = "story" } },
        { id = "multiplayer", label = "MULTIPLAYER", screen = "mp_menus",         params = {} },
        { id = "time_attack", label = "TIME ATTACK", screen = "character_select", params = { mode = "time_attack" } },
        { id = "options",     label = "OPTIONS",     screen = "options",          params = {} },
    },
    extra_entries = {},

    init = function(ctx, params)
        local p = params or {}
        local lang = get_language()
        local entry_mode = tonumber(p.entry_mode)
        if entry_mode == nil then
            if p.mode == "time_attack" then
                entry_mode = 2
            elseif p.mode == "boss_time_attack" then
                entry_mode = 3
            elseif p.mode == "coop" then
                entry_mode = 4
            else
                entry_mode = 1
            end
        end
        local highlit = tonumber(p.highlit_button)
        if highlit == nil then
            highlit = tonumber(p.mode_id) or 0
        end
        local is_ta_results = (entry_mode == 2 or entry_mode == 3)
        local fade_setup_pending = (entry_mode == 0 or entry_mode == 4 or entry_mode == 5) and 0 or 1

        local st = {
            lang = lang,
            entry_mode = entry_mode,
            is_ta_results = is_ta_results,
            highlit = highlit,
            phase = "init_tick",
            buttons_settled = 0,
            bg_spin_slow = 0,
            pulse_phase = 0,
            chao_bob_phase = 0,
            chao_state = 0,
            chao_pose = 2,
            sub_selection = 0,
            message_state = 0,
            scanline_offset = -240,
            secret_code_progress = -1,
            q_bg_scroll_x = 0,
            q_bg_scroll_y = 0,
            q_chao_x = -(40 << 8),
            q_chao_y = 0x5600,
            q_chao_accessory_x = -(40 << 8),
            q_chao_accessory_y = 0x5600,
            q_pulse_scale_x = 0x100,
            q_pulse_scale_y = 0x100,
            fade_setup_pending = fade_setup_pending,
            q_fade_level = 0,
            bg_rotation = 0,
            bg_scale = 0x400,
            bld_y = 0x10,
            winin = 0,
            winout = 0,
            btn_x = { [0] = 0x12C00, [1] = 0x15C00, [2] = 0x18C00, [3] = 0x1BC00 },
            btn_y = { [0] = 0x2000,  [1] = 0x4000,  [2] = 0x6000,  [3] = 0x8000  },
            sub_x = { [0] = 0x18C00, [1] = 0x18C00 },
            sub_y = { [0] = 0x3A00,  [1] = 0x6600  },
            msg_type = nil,
            msg_x = 0,
            msg_y = 0,
            main_btns = {},
            sub_btns = {},
            special_btn = nil,
            mod_extra_idx = nil,
            params = p,
        }

        -- Load authentic GBA Main Menu backgrounds (MainMenu_InitBackgrounds)
        ctx:set_dispcnt(DISPCNT_MM)
        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_MM_BG0, 0x4000, 0x7000, 0, 0x40, 0x14)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_scroll(1, 0, 0)
        ctx:bg_load_tilemap(1, TM_MM_BG1, 0x0000, 0x3000, 1, 0x20, 0x20)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_scroll(2, 0, 0)
        local bg2_idx = is_ta_results and 2 or (highlit & 3)
        load_bg2(ctx, bg2_idx)

        ctx:set_win(0, 0, 240, 0, 160)
        ctx:set_blend(0x3FFF, 0, 0x10)

        load_main_buttons(st)
        init_chao_sprites(st)
        ctx:stop_all_audio()
        play_bgm(is_ta_results)

        ctx.state = st
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        if st == nil then return end
        local inp = sa3.input

        if st.phase == "init_tick" then
            -- Matches 1-frame MainMenu_TaskInit -> kMainMenuEntryTasks[entry_mode]
            if st.entry_mode == 0 then
                st.phase = "enter_sub_1p_direct"
            elseif st.entry_mode == 4 then
                st.phase = "enter_sub_mp_direct"
            elseif st.entry_mode == 5 then
                st.phase = "enter_sub_ta_direct"
            else
                st.phase = "main_fade_in"
            end
            return
        end

        if st.phase == "main_fade_in" then
            -- MainMenu_TaskFadeIn (main_menu.c:567)
            if st.fade_setup_pending ~= 0 then
                ctx:set_dispcnt(ctx:get_dispcnt() | 0x2000)
                st.winin = st.winin | 0x3F
                st.winout = st.winout | 0x1F
                ctx:set_win(0, 0, 240, 0, 160, st.winin, st.winout)
                st.bld_y = 0x10
                ctx:set_blend(0x3FFF, 0, 0x10)
                st.q_fade_level = 0x1000
                st.fade_setup_pending = 0
            end
            step_bg0_stripes(st)
            step_chao1(st)
            step_chao2(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            draw_main_buttons(st)
            apply_bg2_affine(ctx, st)
            apply_bg1_scroll(ctx, st)
            draw_chao(st)
            check_secret_unlock(st)
            if st.bld_y ~= 0 then
                st.bld_y = st.q_fade_level >> 8
                st.q_fade_level = (st.q_fade_level - 0x100) & 0xFFFF
                ctx:set_blend(0x3FFF, 0, st.bld_y)
            else
                ctx:set_blend(0x3FFF, 0, 0)
                st.phase = "main_slide_in"
            end

        elseif st.phase == "main_slide_in" then
            -- MainMenu_TaskSlideInButtons (main_menu.c:2271)
            step_bg0_stripes(st)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_main_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            check_secret_unlock(st)
            if slide_main_in(st) == 4 and step_bg0_stripes(st) ~= 0 then
                st.buttons_settled = 1
                st.phase = "main_active"
            end

        elseif st.phase == "main_slide_in_return" then
            -- MainMenu_TaskSlideInButtonsReturn (main_menu.c:2294)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            draw_main_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            check_secret_unlock(st)
            if slide_main_in(st) == 4 then
                st.buttons_settled = 1
                st.phase = "main_active"
            end

        elseif st.phase == "main_active" then
            -- MainMenu_TaskMainSelect (main_menu.c:815)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_main_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)

            -- Secret Credits Hint shortcut: Options + LEFT when featureUnlockBits & 4
            if not st.is_ta_results and inp ~= nil
                and st.secret_code_progress ~= 4 and inp.pressed("left")
                and (get_feature_unlock_bits() & 4) ~= 0 and st.highlit == 3 then
                play_sfx(SFX_DPAD_SELECT_ID)
                st.highlit = 11
                st.fade_setup_pending = 1
                st.phase = "fade_out"
                return
            end

            if not st.is_ta_results then
                if check_secret_unlock(st) then
                    draw_btn_pair(st.special_btn, 0x3C, 0x20, st.highlit > 9, st.q_pulse_scale_x, st.q_pulse_scale_y)
                    if st.secret_code_progress == 10 then
                        st.pulse_phase = 0
                        st.q_pulse_scale_x = 1
                        st.highlit = 10
                        st.secret_code_progress = 11
                    elseif inp ~= nil then
                        if inp.pressed("left") and st.highlit == 0 then
                            play_sfx(SFX_DPAD_SELECT_ID)
                            st.highlit = 10
                            st.pulse_phase = 0
                            st.q_pulse_scale_x = 0x100
                            st.q_pulse_scale_y = 0x100
                        end
                        if inp.pressed("right") and st.highlit == 10 then
                            play_sfx(SFX_DPAD_SELECT_ID)
                            st.highlit = 0
                            st.pulse_phase = 0
                            st.q_pulse_scale_x = 0x100
                            st.q_pulse_scale_y = 0x100
                        end
                    end
                end
                if inp ~= nil and inp.pressed("b") then
                    play_sfx(SFX_ABORT_ID, cfg.cancel_sfx)
                    st.scanline_offset = 0
                    st.fade_setup_pending = 1
                    st.highlit = 4
                    st.chao_state = 3
                    st.chao_pose = 2
                    st.phase = "main_slide_out"
                    return
                end
            end

            if inp ~= nil and inp.pressed("a") then
                play_sfx(SFX_SELECT_ID, cfg.confirm_sfx)
                st.fade_setup_pending = 1
                st.phase = "main_slide_out"
                return
            end

            -- Optional mod extra_entries shortcut via SELECT/R when a mod supplies extra_entries
            local extras = cfg.extra_entries
            if type(extras) == "table" and #extras > 0 and inp ~= nil and inp.pressed("select") then
                play_sfx(SFX_SELECT_ID, cfg.confirm_sfx)
                st.mod_extra_idx = 1
                st.fade_setup_pending = 1
                st.phase = "fade_out"
                return
            end

            if st.highlit <= 9 and inp ~= nil and (inp.repeated("up") or inp.repeated("down")) then
                play_sfx(SFX_DPAD_SELECT_ID, cfg.cursor_sfx)
                if inp.repeated("up") then
                    st.highlit = (st.highlit <= 0) and 3 or (st.highlit - 1)
                else
                    st.highlit = (st.highlit >= 3) and 0 or (st.highlit + 1)
                end
                st.q_pulse_scale_x = 0x100
                st.q_pulse_scale_y = 0x100
                st.buttons_settled = 0
                st.pulse_phase = 0x40
                if not st.is_ta_results then
                    load_bg2(ctx, st.highlit)
                end
            end

            step_pulse_scale(st)
            st.chao_pose = (st.highlit <= 9) and st.highlit or 0

        elseif st.phase == "main_slide_out" then
            -- MainMenu_TaskSlideOutButtons (main_menu.c:770)
            step_bg0_stripes(st)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_main_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            if slide_main_out(st) == 4 then
                if st.is_ta_results then
                    st.phase = "ta_fade_out"
                elseif st.highlit == 0 then
                    st.pulse_phase = 0
                    st.q_pulse_scale_x = 0x100
                    st.q_pulse_scale_y = 0x100
                    st.phase = "enter_sub_1p"
                elseif st.highlit == 1 then
                    st.pulse_phase = 0
                    st.q_pulse_scale_x = 0x100
                    st.q_pulse_scale_y = 0x100
                    st.phase = "enter_sub_mp"
                elseif st.highlit == 2 then
                    st.pulse_phase = 0
                    st.q_pulse_scale_x = 0x100
                    st.q_pulse_scale_y = 0x100
                    st.phase = "enter_sub_ta"
                else
                    st.phase = "fade_out"
                end
            end

        elseif st.phase == "enter_sub_1p_direct" then
            -- MainMenu_TaskEntryStorySubmenu (main_menu.c:1063)
            st.sub_x[0] = 0xAA00
            st.sub_x[1] = 0xAA00
            st.q_chao_x = 0x5000
            st.chao_state = 1
            st.bg_scale = 0x180
            st.bg_spin_slow = 1
            st.sub_selection = st.highlit & 0xFF
            st.chao_pose = (st.highlit + 1) & 0xFF
            st.highlit = 0
            st.sub_y[0] = st.btn_y[0] + 0x1A00
            st.sub_y[1] = st.btn_y[2] + 0x600
            load_sub_buttons(st, 0)
            load_bg2(ctx, 0)
            st.phase = "sub_fade_in"

        elseif st.phase == "enter_sub_mp_direct" then
            -- MainMenu_TaskEntryMultiplayerSubmenu (main_menu.c:926)
            st.sub_x[0] = 0xAA00
            st.sub_x[1] = 0xAA00
            st.q_chao_x = 0x5000
            st.chao_state = 1
            st.bg_scale = 0x180
            st.bg_spin_slow = 1
            st.sub_selection = st.highlit & 0xFF
            st.message_state = st.highlit & 0xFF
            st.highlit = 1
            st.sub_y[0] = 0x6400
            st.sub_y[1] = 0x8200
            load_sub_buttons(st, 1)
            st.msg_type = 0
            st.msg_x = 0x64
            st.msg_y = 0x26
            st.chao_pose = 2
            load_bg2(ctx, 1)
            st.phase = "sub_fade_in"

        elseif st.phase == "enter_sub_ta_direct" then
            -- MainMenu_TaskEntryTimeAttackSubmenu (main_menu.c:991)
            st.sub_x[0] = 0xAA00
            st.sub_x[1] = 0xAA00
            st.q_chao_x = 0x5000
            st.chao_state = 1
            st.bg_scale = 0x180
            st.bg_spin_slow = 1
            st.sub_selection = st.highlit & 0xFF
            st.highlit = 2
            st.sub_y[0] = 0x6400
            st.sub_y[1] = 0x8200
            load_sub_buttons(st, 2)
            st.message_state = 0
            st.msg_type = 1
            st.msg_x = 0x58
            st.msg_y = 0x22
            st.chao_pose = 2
            load_bg2(ctx, 2)
            st.phase = "sub_fade_in"

        elseif st.phase == "enter_sub_1p" then
            -- MainMenu_TaskBuildStorySubmenu (main_menu.c:1351)
            st.sub_y[0] = st.btn_y[0] + 0x1A00
            st.sub_y[1] = st.btn_y[2] + 0x600
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            load_sub_buttons(st, 0)
            st.chao_pose = 1
            st.phase = "sub_slide_in"

        elseif st.phase == "enter_sub_mp" then
            -- MainMenu_TaskBuildMultiplayerSubmenu (main_menu.c:1875)
            st.sub_y[0] = 0x6400
            st.sub_y[1] = 0x8200
            st.message_state = 0
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            load_sub_buttons(st, 1)
            st.msg_type = 0
            st.msg_x = 0x64
            st.msg_y = 0x26
            st.chao_pose = 2
            st.phase = "sub_slide_in"

        elseif st.phase == "enter_sub_ta" then
            -- MainMenu_TaskBuildTimeAttackSubmenu (main_menu.c:1936)
            st.sub_y[0] = 0x6400
            st.sub_y[1] = 0x8200
            st.message_state = 0
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            load_sub_buttons(st, 2)
            st.msg_type = 1
            st.msg_x = 0x58
            st.msg_y = 0x22
            st.chao_pose = 2
            st.phase = "sub_slide_in"

        elseif st.phase == "sub_fade_in" then
            -- MainMenu_TaskSubmenuFadeIn (main_menu.c:1125)
            if st.fade_setup_pending ~= 0 then
                ctx:set_dispcnt(ctx:get_dispcnt() | 0x2000)
                st.winin = st.winin | 0x3F
                st.winout = st.winout | 0x1F
                ctx:set_win(0, 0, 240, 0, 160, st.winin, st.winout)
                st.bld_y = 0x10
                ctx:set_blend(0x3FFF, 0, 0x10)
                st.q_fade_level = 0x1000
                st.fade_setup_pending = 0
            end
            step_chao1(st)
            step_chao2(st)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            draw_sub_buttons(st)
            apply_bg2_affine(ctx, st)
            apply_bg1_scroll(ctx, st)
            draw_chao(st)
            draw_chao_message(st)
            if st.bld_y ~= 0 then
                st.bld_y = st.q_fade_level >> 8
                st.q_fade_level = (st.q_fade_level - 0x100) & 0xFFFF
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            ctx:set_blend(0x3FFF, 0, 0)
            st.phase = "sub_active"

        elseif st.phase == "sub_slide_in" then
            -- MainMenu_TaskSlideInSubmenuButtons (main_menu.c:2314)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_sub_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            draw_chao_message(st)
            if slide_sub_in(st) == 2 then
                st.phase = "sub_active"
            end

        elseif st.phase == "sub_active" then
            -- MainMenu_TaskSubmenuSelect (main_menu.c:1158)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_sub_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            draw_chao_message(st)

            if inp ~= nil and inp.pressed("b") then
                play_sfx(SFX_ABORT_ID, cfg.cancel_sfx)
                st.scanline_offset = 0
                st.fade_setup_pending = 1
                st.chao_state = 2
                st.sub_selection = 0
                st.message_state = 0x0B
                st.msg_type = nil
                st.phase = "sub_slide_out_back"
                return
            end

            if inp ~= nil and (inp.repeated("up") or inp.repeated("down")) then
                play_sfx(SFX_DPAD_SELECT_ID, cfg.cursor_sfx)
                st.sub_selection = (st.sub_selection == 1) and 0 or 1
                if st.highlit == 0 then
                    st.chao_pose = st.sub_selection + 1
                elseif st.highlit == 1 then
                    st.chao_pose = st.sub_selection + 2
                    st.message_state = st.sub_selection
                elseif st.highlit == 2 then
                    st.chao_pose = st.sub_selection + 2
                    if (get_feature_unlock_bits() & 2) == 0 then
                        st.message_state = st.sub_selection
                    end
                end
                st.q_pulse_scale_x = 0x100
                st.q_pulse_scale_y = 0x100
                st.buttons_settled = 0
                st.pulse_phase = 0x40
            end

            step_pulse_scale(st)
            if inp ~= nil and inp.pressed("a") then
                if st.highlit == 2 and (get_feature_unlock_bits() & 2) == 0 and st.sub_selection == 1 then
                    play_sfx(SFX_MAIN_MENU_LOCKED_BUTTON_ID)
                    return
                end
                play_sfx(SFX_SELECT_ID, cfg.confirm_sfx)
                st.fade_setup_pending = 1
                st.phase = "sub_slide_out_go"
            end

        elseif st.phase == "sub_slide_out_back" then
            -- MainMenu_TaskSubmenuSlideOut (main_menu.c:1232)
            step_pulse_scale(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_sub_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            if slide_sub_out(st) == 2 then
                st.pulse_phase = 0
                st.q_pulse_scale_x = 0x100
                st.q_pulse_scale_y = 0x100
                st.phase = "reinit_main"
            end

        elseif st.phase == "reinit_main" then
            -- MainMenu_TaskRestoreMainButtons (main_menu.c:1253)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            load_main_buttons(st)
            st.phase = "main_slide_in_return"

        elseif st.phase == "sub_slide_out_go" then
            -- MainMenu_TaskSlideOutSubmenuButtons (main_menu.c:2333)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            step_chao1(st)
            step_chao2(st)
            draw_sub_buttons(st)
            apply_bg1_scroll(ctx, st)
            apply_bg2_affine(ctx, st)
            draw_chao(st)
            draw_chao_message(st)
            if slide_sub_out(st) == 2 then
                st.phase = "fade_out"
            end

        elseif st.phase == "fade_out" then
            -- MainMenu_TaskFadeOutToMode (main_menu.c:603)
            if st.fade_setup_pending ~= 0 then
                ctx:set_dispcnt(ctx:get_dispcnt() | 0x2000)
                st.winin = st.winin | 0x3F
                st.winout = st.winout | 0x1F
                ctx:set_win(0, 0, 240, 0, 160, st.winin, st.winout)
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                st.q_fade_level = 0
                st.fade_setup_pending = 0
            end
            if st.highlit == 4 then
                step_bg0_stripes(st)
            end
            step_pulse_scale(st)
            step_chao1(st)
            step_chao2(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            apply_bg2_affine(ctx, st)
            apply_bg1_scroll(ctx, st)
            draw_chao(st)
            draw_chao_message(st)
            if st.bld_y <= 0x0F then
                st.bld_y = st.q_fade_level >> 8
                st.q_fade_level = (st.q_fade_level + 0x100) & 0xFFFF
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            st.bld_y = 0x10
            ctx:set_blend(0x3FFF, 0, 0x10)
            st.message_state = 0x0B
            st.msg_type = nil
            st.phase = "transition_tick"

        elseif st.phase == "transition_tick" then
            -- MainMenu_TaskLaunchSelection (main_menu.c:637)
            if st.mod_extra_idx ~= nil then
                local extras = cfg.extra_entries
                local item = type(extras) == "table" and extras[st.mod_extra_idx] or nil
                if item ~= nil then
                    open_mod_entry(ctx, item)
                    return
                end
            end
            dispatch_transition(ctx, st)
            return

        elseif st.phase == "ta_fade_out" then
            -- MainMenu_TaskFadeOutResultsMenu (main_menu.c:707)
            if st.fade_setup_pending ~= 0 then
                ctx:set_dispcnt(ctx:get_dispcnt() | 0x2000)
                st.winin = st.winin | 0x3F
                st.winout = st.winout | 0x1F
                ctx:set_win(0, 0, 240, 0, 160, st.winin, st.winout)
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                st.q_fade_level = 0
                st.fade_setup_pending = 0
            end
            step_bg0_stripes(st)
            step_pulse_scale(st)
            step_chao1(st)
            step_chao2(st)
            step_bg2_spin(st)
            step_bg1_scroll(st)
            apply_bg2_affine(ctx, st)
            apply_bg1_scroll(ctx, st)
            draw_chao(st)
            if st.bld_y <= 0x0F then
                st.bld_y = st.q_fade_level >> 8
                st.q_fade_level = (st.q_fade_level + 0x100) & 0xFFFF
                ctx:set_blend(0x3FFF, 0, st.bld_y)
                return
            end
            st.bld_y = 0x10
            ctx:set_blend(0x3FFF, 0, 0x10)
            dispatch_transition(ctx, st)
            return
        end
    end,

    destroy = function(ctx)
        if ctx.state and ctx.state.params and type(ctx.state.params._clear_hblank) == "function" then
            pcall(ctx.state.params._clear_hblank)
        end
        ctx.state = nil
    end,
}
