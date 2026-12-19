-- Vanilla Sonic Advance 3 Unlock / Hint Notice Screen (screens/credits_hint.lua).
-- Replaces CreditsEndBg_Create(u8 mode) from credits_sequence.c.
--
-- Modes:
--   0 : All 7 Emeralds / Extra Zone unlock notice (from Special Stage).
--       Waits >= 120 frames + A, fades out, warps to hub.
--   1 : Normal Ending clear notice (TM 328..333 by language).
--       Sets unlock_flags |= 1 + saves; if all 28 gold medals collected and
--       bit 2 not yet set, chains to credits_hint(2), else returns to title.
--   2 : All-medals / Special Stage Select unlocked notice (TM 322..327 by language).
--       Sets unlock_flags |= 2 + saves, returns to title.
--   3 : Main Menu unlock hint (TM 335..340 by language).
--       Waits A, returns to main_menu(3, 1).

local DISPCNT_MODE_0 = 0x0000
local DISPCNT_OBJ_1D = 0x0040
local DISPCNT_BG0_ON = 0x0100
local DISPCNT_BG1_ON = 0x0200
local DISPCNT_BG2_ON = 0x0400
local DISPCNT_BG3_ON = 0x0800
local DISPCNT_OBJ_ON = 0x1000

-- Vanilla GBA BGCNT settings from CreditsEndBg_Create in credits_sequence.c:
local BGCNT_TEXT    = 0x0E04 -- BG0: SCREENBASE(14) | CHARBASE(1) | PRIORITY(0)
local BGCNT_BACK    = 0x0602 -- BG1: SCREENBASE(6)  | CHARBASE(0) | PRIORITY(2)
local BGCNT_FRAME   = 0x1D0D -- BG2: SCREENBASE(29) | CHARBASE(3) | PRIORITY(1)
local BGCNT_OVERLAY = 0x1608 -- BG3: SCREENBASE(22) | CHARBASE(2) | PRIORITY(0)

local TM_BACKDROP = 342
local TM_FRAME    = 334
local TM_OVERLAY  = 341

-- Animated Chao helper sprite (mp_singlepak_transfer_screen_chao).
local ANIMATION_CHAO = 1453

local BLDCNT_NONE       = 0x0000
local BLDCNT_DARKEN_ALL = 0x00FF

local FADE_FRAMES = 16

-- Authentic GBA BG palette for credits_hint (kCreditsEndPalette, rows 0..4 = 80 colors).
-- Applied after BgLayer_RenderTilemap in CreditsEndBg_TaskLoadScreen (credits_sequence.c:6250).
local BG_PALETTE_DA360 = {
    -- Row 0
    0x0000, 0x7FFF, 0x77BD, 0x6F7B, 0x6739, 0x5EF7, 0x56B5, 0x4E73,
    0x4631, 0x3DEF, 0x35AD, 0x2D6B, 0x2529, 0x3A7F, 0x01DF, 0x0000,
    -- Row 1
    0x0000, 0x7FFF, 0x77BD, 0x6F7B, 0x3EFF, 0x5EF7, 0x3A7F, 0x4E73,
    0x01DF, 0x1174, 0x02FF, 0x2529, 0x47FA, 0x03ED, 0x0360, 0x02E0,
    -- Row 2
    0x0000, 0x0000, 0x294A, 0x318C, 0x39CE, 0x4210, 0x4A52, 0x5294,
    0x5AD6, 0x6318, 0x6B5A, 0x739C, 0x7FFF, 0x6739, 0x4631, 0x2529,
    -- Row 3
    0x0000, 0x155F, 0x1D9F, 0x25BF, 0x2DFF, 0x3A3F, 0x427F, 0x4ABF,
    0x52DF, 0x5B1F, 0x675F, 0x6F9F, 0x7FFF, 0x03E0, 0x03E0, 0x03E0,
    -- Row 4
    0x0000, 0x619F, 0x65DF, 0x65FF, 0x6A3F, 0x6E5F, 0x6E9F, 0x72DF,
    0x72FF, 0x773F, 0x7B7F, 0x7B9F, 0x7FFF, 0x03E0, 0x03E0, 0x03E0,
}

local function get_language()
    local lang = (sa3 and sa3.save and tonumber(sa3.save.language)) or 1
    if lang < 0 or lang > 5 then
        lang = 1
    end
    return lang
end

local function text_tilemap_for(mode, lang)
    if mode == 1 then
        return 328 + lang
    elseif mode == 2 then
        return 322 + lang
    else
        return 335 + lang
    end
end

local function play_cue(cue)
    if sa3 and sa3.audio and sa3.audio.play then
        sa3.audio.play(cue)
    end
end

local function is_confirm_pressed(mode)
    if not (sa3 and sa3.input) then
        return false
    end
    local ap = sa3.input.action_pressed
    local pr = sa3.input.pressed
    if mode == 0 then
        return (ap and (ap("confirm") or ap("start"))) or (pr and (pr("a") or pr("start"))) or false
    end
    return (ap and (ap("confirm") or ap("cancel") or ap("start")))
        or (pr and (pr("a") or pr("b") or pr("start")))
        or false
end

local function count_gold_medals()
    if not (sa3 and sa3.save and sa3.save.get_medals) then
        return 0
    end
    local total = 0
    for z = 0, 6 do
        for a = 0, 3 do
            local bits = tonumber(sa3.save.get_medals(z, a)) or 0
            if (bits & 0x04) ~= 0 then
                total = total + 1
            end
        end
    end
    return total
end

local function finish_hint(ctx, st)
    st.done = true
    local mode = st.mode

    if mode == 0 then
        local zone = (sa3 and sa3.save and tonumber(sa3.save.continue_zone)) or 0
        if sa3 and sa3.stage and sa3.stage.zone ~= nil then
            zone = tonumber(sa3.stage.zone) or zone
        end
        ctx:close("hub_warp", zone, 4)
        return
    end

    if mode == 1 then
        local prev_flags = (sa3 and sa3.save and tonumber(sa3.save.unlock_flags)) or 0
        local gold = count_gold_medals()
        if sa3 and sa3.save then
            sa3.save.unlock_flags = prev_flags | 1
            if sa3.save.save then
                sa3.save.save()
            end
        end
        if gold == 28 and (prev_flags & 2) == 0 then
            ctx:close("none")
            if sa3 and sa3.screens and sa3.screens.open then
                sa3.screens.open("credits_hint", { mode = 2, mode_id = 2 }, 0x100)
                return
            end
        end
        ctx:close("title", 1)
        return
    end

    if mode == 2 then
        local prev_flags = (sa3 and sa3.save and tonumber(sa3.save.unlock_flags)) or 0
        if sa3 and sa3.save then
            sa3.save.unlock_flags = prev_flags | 2
            if sa3.save.save then
                sa3.save.save()
            end
        end
        ctx:close("title", 1)
        return
    end

    -- mode == 3 (or fallback): return to Main Menu Extras/Hint selection.
    ctx:close("main_menu", 3, 1)
end

return {
    init = function(ctx, params)
        local mode = 0
        if type(params) == "table" then
            if type(params.mode) == "number" then
                mode = params.mode
            elseif type(params.mode_id) == "number" then
                mode = params.mode_id
            end
        end

        local lang = get_language()
        local has_overlay = (mode == 0 or mode == 3)
        local vw, vh = 240, 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
        end

        ctx.state = {
            mode = mode,
            lang = lang,
            has_overlay = has_overlay,
            phase = "fade_in",
            phase_frame = 0,
            timer = 0,
            chao_phase = 0.0,
            bg1_x = 0.0,
            bg1_y = 0.0,
            vw = vw,
            vh = vh,
            done = false,
        }

        local dispcnt = DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_ON
        if has_overlay then
            dispcnt = dispcnt | DISPCNT_BG3_ON
        end
        local ox = (vw - 240) // 2
        local oy = (vh - 160) // 2
        if (vw > 240 or vh > 160) and ctx.set_win then
            dispcnt = dispcnt | 0x2000 -- DISPCNT_WIN0_ON
            ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F, 0x00)
        end
        ctx:set_dispcnt(dispcnt)

        ctx:bg_clear_tilemap(0, 0, 0x20)
        ctx:bg_clear_tilemap(1, 0, 0x20)
        ctx:bg_clear_tilemap(2, 0, 0x20)
        ctx:set_bgcnt(0, BGCNT_TEXT)
        ctx:set_bgcnt(1, BGCNT_BACK)
        ctx:set_bgcnt(2, BGCNT_FRAME)

        ctx:bg_load_tilemap(1, TM_BACKDROP, 0x0000, 0x3000, 0, 32, 32)
        ctx:bg_load_tilemap(0, text_tilemap_for(mode, lang), 0x4000, 0x7000, 0, 32, 32)
        ctx:bg_load_tilemap(2, TM_FRAME, 0xC000, 0xE800, 0, 32, 32)

        if has_overlay then
            ctx:bg_clear_tilemap(3, 0, 0x20)
            ctx:set_bgcnt(3, BGCNT_OVERLAY)
            ctx:bg_load_tilemap(3, TM_OVERLAY, 0x8000, 0xB000, 0, 32, 32)
        end

        if ctx.set_bg_color then
            for i = 1, #BG_PALETTE_DA360 do
                ctx:set_bg_color(i - 1, BG_PALETTE_DA360[i])
            end
        end

        ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
        ctx:bg_scroll(1, (-ox) % 256, (-oy) % 256)
        ctx:bg_scroll(2, (-ox) % 256, (-oy) % 256)
        if has_overlay then
            ctx:bg_scroll(3, (-ox) % 256, (-oy) % 256)
        end

        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)

    end,

    update = function(ctx)
        local st = ctx.state
        if not st or st.done then
            return
        end

        local vw, vh = st.vw or 240, st.vh or 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
            st.vw, st.vh = vw, vh
        end
        local ox = (vw - 240) // 2
        local oy = (vh - 160) // 2

        -- Scrolling checkerboard backdrop (BG1: CreditsEndBg_ScrollBackground += Q(0.75), -= Q(0.75)) while text/frame stay centered.
        st.bg1_x = (st.bg1_x or 0.0) + 0.75
        st.bg1_y = (st.bg1_y or 0.0) - 0.75
        ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
        ctx:bg_scroll(1, (math.floor(st.bg1_x) - ox) % 256, (math.floor(st.bg1_y) - oy) % 256)
        ctx:bg_scroll(2, (-ox) % 256, (-oy) % 256)
        if st.has_overlay then
            ctx:bg_scroll(3, (-ox) % 256, (-oy) % 256)
        end

        -- Animate centered Chao sprite bobbing vertically (CreditsEndBg_UpdateSpritePos: x=120, y=122 + sin*8).
        st.chao_phase = (st.chao_phase or 0.0) + 2.125
        local angle = (math.floor(st.chao_phase) & 0xFF) * (2.0 * math.pi / 256.0)
        local chao_y = 122 + math.floor(math.sin(angle) * 8.0)
        ctx:draw_gba_sprite(ANIMATION_CHAO, 0, ox + 120, oy + chao_y, {
            key = "hint_chao",
            priority = 0,
            oam_flags = 0,
        })

        -- State machine: fade_in -> wait -> fade_out -> transition.
        if st.phase == "fade_in" then
            local bldy = math.max(0, 16 - (st.phase_frame * 16) // FADE_FRAMES)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            st.phase_frame = st.phase_frame + 1
            if st.phase_frame >= FADE_FRAMES then
                ctx:set_blend(BLDCNT_NONE, 0, 0)
                -- CreditsEndBg: once faded in, everything still sounding is cut and the notice
                -- jingle plays (SFX_CREDITS_SCENE_E for the menu hint, SFX_CREDITS_SCENE_F otherwise).
                if ctx.stop_all_audio then ctx:stop_all_audio() end
                play_cue(st.mode == 3 and "se.cutscene_whoosh" or "se.cutscene_chime")
                st.phase = "wait"
                st.phase_frame = 0
            end
        elseif st.phase == "wait" then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            local min_wait = (st.mode == 0) and 120 or 0
            if st.timer >= min_wait and is_confirm_pressed(st.mode) then
                st.phase = "fade_out"
                st.phase_frame = 0
            end
        elseif st.phase == "fade_out" then
            local bldy = math.min(16, (st.phase_frame * 16) // FADE_FRAMES)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            st.phase_frame = st.phase_frame + 1
            if st.phase_frame >= FADE_FRAMES then
                finish_hint(ctx, st)
                return
            end
        end

        st.timer = st.timer + 1
    end,

    destroy = function(ctx)
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
