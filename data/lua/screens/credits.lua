-- Vanilla Sonic Advance 3 Staff Credits (screens/credits.lua, id "credits").
-- Full-Lua GBA port of CreditsNameRoll_* / CreditsEntryLine_* / CreditsEntrySprite_* / CreditsLetterRoll_* / CreditsTextScreen_* tasks
-- from 048cca61:credits_sequence.c, honoring `sa3.credits` definitions and mod overwrites.

local DISPCNT_MODE_0 = 0x0000
local DISPCNT_OBJ_1D = 0x0040
local DISPCNT_BG0_ON = 0x0100
local DISPCNT_OBJ_ON = 0x1000
local DISPCNT_WIN0_ON = 0x2000

local BGCNT_PHOTO_NORMAL = 0x1681 -- SCREENBASE(22) | CHARBASE(0) | 256COLOR | PRIORITY(1) (TM_308)
local BGCNT_PHOTO_TRUE   = 0x5C81 -- TXT512x256 | SCREENBASE(28) | CHARBASE(0) | 256COLOR | PRIORITY(1) (TM_319)
local BGCNT_SEGA         = 0x5687 -- TXT512x256 | SCREENBASE(22) | CHARBASE(1) | 256COLOR | PRIORITY(3) (TM_321)

local TM_PHOTO_NORMAL_SEPIA = 308
local TM_PHOTO_TRUE_SEPIA   = 319
local TM_PRESENTED_BY_SEGA  = 321

local BLDCNT_NONE        = 0x0000
local BLDCNT_OBJ_FADE    = 0x2150 -- BLDCNT_TGT1_OBJ | BLDCNT_EFFECT_BLEND | BLDCNT_TGT2_BG0 | BLDCNT_TGT2_BD
local BLDCNT_DARKEN_ALL  = 0x3FFF

local ANIMATION_ASCII           = 1122
local ANIMATION_CONGRATULATIONS = 1521
local ANIMATION_THANK_YOU_CHAR  = 1522

-- kCreditsHBlankAlphaRamp (BLDALPHA scanline ramp, packed (EVB << 8) | EVA)
local CREDITS_ALPHA_RAMP = {
    0x0E00, 0x0D01, 0x0C02, 0x0B03, 0x0A04, 0x0905, 0x0806, 0x0707,
    0x0608, 0x0509, 0x040A, 0x030B, 0x020C, 0x010D, 0x000E, 0x000F,
}

-- kCreditsObjPaletteA (role palette), kCreditsObjPaletteB (names palette), and factory_ring (heading palette, palId 0)
local PAL_HEADER_BYTES = { 96,2,255,127,57,103,255,79,224,127,128,127,255,18,224,126,0,0,64,126,149,33,17,33,138,24,115,78,8,33,223,0 }
local PAL_NAMES_BYTES  = { 96,2,255,127,57,103,255,79,255,127,255,127,255,18,255,127,0,0,90,107,149,33,17,33,138,24,115,78,8,33,223,0 }
local PAL_HEADING_RGB = {
    [0]  = { 0, 156, 0 },
    [1]  = { 255, 255, 255 },
    [2]  = { 205, 205, 205 },
    [3]  = { 255, 255, 156 },
    [4]  = { 255, 255, 0 },
    [5]  = { 255, 205, 0 },
    [6]  = { 255, 189, 32 },
    [7]  = { 255, 156, 65 },
    [8]  = { 0, 0, 0 },
    [9]  = { 222, 115, 65 },
    [10] = { 172, 98, 65 },
    [11] = { 139, 65, 65 },
    [12] = { 82, 32, 49 },
    [13] = { 156, 156, 156 },
    [14] = { 65, 65, 65 },
    [15] = { 255, 49, 0 },
}

-- kCreditsLetterPositions (+0x38, +0x84) and kCreditsLetterSpriteOrder (19 letter variants of anim 1522)
local THANK_YOU_POS = {
    { 20, 0 }, { 32, 0 }, { 44, 0 }, { 56, 0 }, { 68, 0 },
    { 85, 0 }, { 97, 0 }, { 109, 0 },
    { 12, 16 }, { 24, 16 }, { 36, 16 },
    { 52, 16 }, { 64, 16 }, { 76, 16 }, { 88, 16 }, { 97, 16 }, { 106, 16 }, { 118, 16 }, { 127, 16 },
}
local THANK_YOU_VARS = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 6, 9, 10, 11, 2, 5, 14, 3, 12, 13 }

local DEFAULT_ENTRIES = {
    { heading = "SONIC ADVANCE 3" },
    { spacer = 24 },
    { role = "CREDITS", names = { "SONIC TEAM", "DIMPS" } },
}

local LOGO_ANIM_MAP = {
    credits_sonic_team  = { "credits_sonic_team",  0, 120, 32 },
    credits_dimps       = { "credits_dimps",       0, 120, 32 },
    credits_wave_master = { "credits_wave_master", 0, 120, 32 },
    credits_sega        = { "credits_sega",        0, 120, 32 },
}

local function bytes_to_palette(bytes)
    local pal = {}
    for i = 0, 15 do
        local c555 = bytes[i * 2 + 1] + (bytes[i * 2 + 2] << 8)
        local r = (c555 & 0x1F) * 8
        local g = ((c555 >> 5) & 0x1F) * 8
        local b = ((c555 >> 10) & 0x1F) * 8
        pal[i] = { r, g, b }
    end
    return pal
end

local function ensure_credits_palettes()
    if not (sa3 and sa3.colors and sa3.colors.set) then
        return
    end
    if not (sa3.colors.get and sa3.colors.get("credits_font_heading")) then
        pcall(sa3.colors.set, "credits_font_heading", PAL_HEADING_RGB)
    end
    if not (sa3.colors.get and sa3.colors.get("credits_font_role")) then
        pcall(sa3.colors.set, "credits_font_role", bytes_to_palette(PAL_HEADER_BYTES))
    end
    if not (sa3.colors.get and sa3.colors.get("credits_font_name")) then
        pcall(sa3.colors.set, "credits_font_name", bytes_to_palette(PAL_NAMES_BYTES))
    end
end

local function wrap_text_lines(text, max_chars)
    local out = {}
    for raw_line in tostring(text):gmatch("[^\n]+") do
        local s = raw_line:upper()
        if #s <= max_chars then
            out[#out + 1] = s
        else
            local cur = ""
            for word in s:gmatch("%S+") do
                if cur == "" then
                    cur = word
                elseif #cur + 1 + #word <= max_chars then
                    cur = cur .. " " .. word
                else
                    out[#out + 1] = cur
                    cur = word
                end
            end
            if cur ~= "" then
                out[#out + 1] = cur
            end
        end
    end
    return out
end

local function measure_gba_text(text)
    local w = 0
    for i = 1, #text do
        local ch = text:byte(i)
        if ch == 32 then
            w = w + 8
        else
            w = w + 9
        end
    end
    return w
end

local function ascii_variant(byte)
    if byte == 46 then return 14 -- '.'
    elseif byte == 38 then return 6 -- '&'
    elseif byte == 40 then return 8 -- '('
    elseif byte == 41 then return 9 -- ')'
    elseif byte == 45 then return 13 -- '-'
    elseif byte == 33 then return 1 -- '!'
    elseif byte == 44 then return 12 -- ','
    elseif byte == 58 then return 26 -- ':'
    elseif byte == 47 then return 15 -- '/'
    elseif byte == 39 then return 7 -- '\''
    elseif byte >= 48 and byte <= 57 then
        return byte - 32 -- '0'..'9' -> 16..25
    elseif byte >= 65 and byte <= 90 then
        return byte - 32 -- 'A'..'Z' -> 33..58
    end
    return nil
end

local function build_lines(def)
    local entries = (def and type(def.entries) == "table" and #def.entries > 0) and def.entries or DEFAULT_ENTRIES
    local lines = {}
    local y = 0

    for i = 1, #entries do
        local e = entries[i]
        if type(e) == "table" then
            if e.spacer then
                y = y + (tonumber(e.spacer) or 20)
            elseif e.logo then
                local logo_id = tostring(e.logo)
                if logo_id ~= "credits_thank_you_for_playing" then
                    local info = LOGO_ANIM_MAP[logo_id]
                    local anim = info and info[1] or logo_id
                    local var = tonumber(e.variant) or (info and info[2]) or 0
                    local lx = tonumber(e.x) or (info and info[3]) or 120
                    local h = tonumber(e.height) or (info and info[4]) or 40
                    lines[#lines + 1] = {
                        y = y,
                        x = lx,
                        logo = anim,
                        variant = var,
                        text = e.text and tostring(e.text) or logo_id,
                        kind = "logo",
                    }
                    y = y + h + 28
                end
            elseif e.heading then
                local wrapped = wrap_text_lines(e.heading, 24)
                for w = 1, #wrapped do
                    local txt = wrapped[w]
                    local hx = tonumber(e.x) or math.max(8, (240 - measure_gba_text(txt)) // 2)
                    lines[#lines + 1] = { y = y, x = hx, text = txt, kind = "heading" }
                    y = y + 20
                end
                y = y + 16
            elseif e.text then
                local wrapped = wrap_text_lines(e.text, 24)
                for w = 1, #wrapped do
                    local txt = wrapped[w]
                    local nx = tonumber(e.x) or 18
                    lines[#lines + 1] = { y = y, x = nx, text = txt, kind = "name" }
                    y = y + 20
                end
            else
                if e.role then
                    local wrapped = wrap_text_lines(e.role, 24)
                    for w = 1, #wrapped do
                        lines[#lines + 1] = { y = y, x = tonumber(e.x) or 10, text = wrapped[w], kind = "role" }
                        y = y + 20
                    end
                end
                if type(e.names) == "table" then
                    for j = 1, #e.names do
                        local wrapped = wrap_text_lines(e.names[j], 23)
                        for w = 1, #wrapped do
                            lines[#lines + 1] = { y = y, x = 18, text = wrapped[w], kind = "name" }
                            y = y + 20
                        end
                    end
                end
                y = y + 36
            end
        elseif type(e) == "string" then
            local wrapped = wrap_text_lines(e, 24)
            for w = 1, #wrapped do
                lines[#lines + 1] = { y = y, x = 18, text = wrapped[w], kind = "name" }
                y = y + 20
            end
        end
    end

    return lines, y + 130
end

local function build_hblank_table(vh, oy)
    local tbl = {}
    for row = 1, vh do
        local gba_y = (row - 1) - oy
        if gba_y < 40 or gba_y >= 131 then
            tbl[row] = 0xFF00
        elseif gba_y < 50 or gba_y >= 120 then
            tbl[row] = 0x0F00
        elseif gba_y < 65 then
            tbl[row] = CREDITS_ALPHA_RAMP[gba_y - 50 + 1]
        elseif gba_y < 105 then
            tbl[row] = 0x000F
        else
            tbl[row] = CREDITS_ALPHA_RAMP[15 - (gba_y - 105)]
        end
    end
    return tbl
end

local function is_start_pressed()
    if sa3 and sa3.input then
        if sa3.input.action_pressed and sa3.input.action_pressed("start") then
            return true
        end
        if sa3.input.pressed and sa3.input.pressed("start") then
            return true
        end
    end
    return false
end

local function is_fast_held()
    if sa3 and sa3.input and sa3.input.held then
        return sa3.input.held("a") or sa3.input.held("down")
    end
    return false
end

local function play_cue(cue)
    if sa3 and sa3.audio and sa3.audio.play then
        sa3.audio.play(cue)
    end
end

local function play_music(cue)
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.play then
        sa3.audio.music.play(cue, { restart = true })
    elseif sa3 and sa3.audio and sa3.audio.play_music then
        pcall(sa3.audio.play_music, cue)
    elseif sa3 and sa3.audio and sa3.audio.play then
        pcall(sa3.audio.play, cue)
    end
end

local ENDING_MUSIC = { ["mus.credits_epilogue"] = true, ["mus.ending_a_copy"] = true }

local function current_music()
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.current then
        return sa3.audio.music.current()
    end
    return nil
end

local function fade_out_audio()
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.stop then
        sa3.audio.music.stop(16)
    elseif sa3 and sa3.audio and sa3.audio.stop then
        pcall(sa3.audio.stop)
    end
end

local function can_skip_credits(st)
    if st.allow_skip then
        return true
    end
    local flags = (sa3 and sa3.save and sa3.save.story_flags) or 0
    if st.is_true then
        return (flags & 0x20) ~= 0
    else
        return (flags & 0x10) ~= 0
    end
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

local function route_post_credits(ctx, st)
    -- CreditsTextScreen_TaskDispatch exact GBA progression unlocks & routing:
    if not st.is_true then
        -- Normal Credits completion: persist story_flags |= 0x10 (required for Level 72 Nonaggression!)
        if sa3 and sa3.save then
            local prev = sa3.save.story_flags or 0
            if (prev & 0x10) == 0 then
                sa3.save.story_flags = prev | 0x10
                if sa3.save.save then sa3.save.save() end
            end
        end

        local all_emeralds = sa3 and sa3.emeralds and sa3.emeralds.all and sa3.emeralds.all() or false
        if not all_emeralds then
            -- Normal ending with <7 Chaos Emeralds -> Eggman/Gemerl cliffhanger (CreditsEndScreen_Create)
            ctx:close("none")
            if sa3 and sa3.screens and sa3.screens.open then
                sa3.screens.open("ending_sequence", {
                    mode = 20,
                    mode_id = 20,
                    ending_kind = "cliffhanger",
                    next_screen = st.next_screen,
                }, 0x100)
            end
            return
        end

        local unlocks = (sa3 and sa3.save and sa3.save.unlock_flags) or 0
        local gold = count_gold_medals()
        if (unlocks & 3) ~= 3 then
            if (unlocks & 1) == 0 then
                ctx:close("none")
                if sa3 and sa3.screens and sa3.screens.open then
                    sa3.screens.open("credits_hint", { mode = 1, mode_id = 1 }, 0x100)
                end
                return
            elseif gold >= 28 and (unlocks & 2) == 0 then
                ctx:close("none")
                if sa3 and sa3.screens and sa3.screens.open then
                    sa3.screens.open("credits_hint", { mode = 2, mode_id = 2 }, 0x100)
                end
                return
            end
        end
    else
        -- True Credits completion: persist story_flags |= 0x20, then open Cream & Gemerl epilogue (mode 11)
        if sa3 and sa3.save then
            local prev = sa3.save.story_flags or 0
            if (prev & 0x20) == 0 then
                sa3.save.story_flags = prev | 0x20
                if sa3.save.save then sa3.save.save() end
            end
        end

        ctx:close("none")
        if sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open("ending_sequence", {
                mode = 11,
                mode_id = 11,
                ending_kind = "true_epilogue",
                ending_id = st.ending_id,
                next_screen = st.next_screen,
            }, 0x100)
        end
        return
    end

    -- Fallback -> title screen (TitleScreen_Create(1)) or configured next_screen
    local next_screen = st.next_screen or "title"
    if next_screen == "title" then
        ctx:close("title", 1)
    elseif next_screen == "main_menu" then
        ctx:close("main_menu", 0, 0)
    else
        ctx:close("none")
        if sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open(next_screen)
        end
    end
end

return {
    scroll_speed = 0.5,
    fast_multiplier = 3.0,

    init = function(ctx, params)
        ensure_credits_palettes()

        local credits_id = "vanilla_credits"
        local is_true = false
        local next_screen = nil
        local allow_skip = false
        local ending_id = nil
        if type(params) == "table" then
            credits_id = params.id or params.credits_id or ((type(params.mode) == "string") and params.mode) or credits_id
            ending_id = params.ending_id
            if params.ending_kind == "true" or (type(params.mode) == "number" and params.mode ~= 0) or (type(params.mode_id) == "number" and params.mode_id ~= 0) then
                is_true = true
            end
            if type(params.next_screen) == "string" and params.next_screen ~= "" then
                next_screen = params.next_screen
            end
            if params.allow_skip == true then
                allow_skip = true
            end
        elseif type(params) == "string" and params ~= "" then
            credits_id = params
        end

        local def = nil
        if credits_id and credits_id ~= "" and sa3 and sa3.credits and sa3.credits.get then
            def = sa3.credits.get(credits_id)
        end

        local lines, total_height = build_lines(def)
        local cfg = ctx.config or {}
        local speed = (def and tonumber(def.scroll_speed)) or tonumber(cfg.scroll_speed) or 0.5
        if not next_screen then
            next_screen = (def and type(def.next_screen) == "string" and def.next_screen ~= "") and def.next_screen or "title"
        end

        local vw, vh = 240, 160
        if ctx.viewport then vw, vh = ctx:viewport() end

        ctx.state = {
            credits_id = credits_id,
            ending_id = ending_id,
            is_true = is_true,
            allow_skip = allow_skip,
            def = def,
            lines = lines,
            total_height = total_height,
            scroll_y = 0.0,
            speed = speed,
            fast_mult = tonumber(cfg.fast_multiplier) or 3.0,
            next_screen = next_screen,
            phase = "roll", -- "roll" -> "congrats" -> "sega_fade_in" -> "sega_hold" -> "sega_fade_out"
            phase_timer = 0,
            congrats_y = 140,
            congrats_blink = 30,
            thank_you_count = 0,
            thank_you_timer = 0,
            fade_q = 0,
            vw = vw,
            vh = vh,
            hblank_vh = 0,
            hblank_oy = -9999,
            done = false,
        }

        -- Load GBA credits backdrop (TM_308 Normal sepia group photo / TM_319 True sepia tea still)
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        local tm = (def and tonumber(def.bg_tilemap)) or (is_true and TM_PHOTO_TRUE_SEPIA or TM_PHOTO_NORMAL_SEPIA)
        local tx = is_true and 64 or 32
        ctx:set_bgcnt(0, is_true and BGCNT_PHOTO_TRUE or BGCNT_PHOTO_NORMAL)
        ctx:bg_load_tilemap(0, tm, 0x0000, is_true and 0xE000 or 0xB000, 4, tx, 32)
        ctx:set_blend(BLDCNT_OBJ_FADE, 0xFF00, 0)

        -- The GBA starts no music here: the ending cutscene's track (BGM_PRE_CREDITS or
        -- BGM_ENDING_A_COPY) simply carries on through the roll. The definition's own music
        -- is only for credits opened without that cutscene.
        local music = (def and def.music) or "mus.staff_credits"
        if not ENDING_MUSIC[current_music()] and type(music) == "string" and music ~= "" then
            play_music(music)
        end
    end,

    update = function(ctx)
        local st = ctx.state
        if not st or st.done then return end

        local vw, vh = st.vw or 240, st.vh or 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
            st.vw, st.vh = vw, vh
        end
        local ox = (vw - 240) // 2
        local oy = (vh - 160) // 2

        local function begin_sega_screen(skipped)
            if skipped then
                fade_out_audio()
            end
            if ctx.clear_hblank_copy then ctx:clear_hblank_copy() end
            ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
            ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
            ctx:set_bgcnt(0, BGCNT_SEGA)
            ctx:bg_clear_tilemap(0, 0, 0x20)
            ctx:bg_load_tilemap(0, TM_PRESENTED_BY_SEGA, 0x4000, 0xB000, 4, 32, 32)
            ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
            st.phase = "sega_fade_in"
            st.phase_timer = 0
            st.fade_q = 16 * 256
        end

        -- Handle Sega outro sequence (CreditsTextScreen_TaskFadeIn..CreditsTextScreen_TaskDispatch)
        if st.phase == "sega_fade_in" then
            ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
            ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
            local bldy = st.fade_q // 256
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            if bldy > 0 then
                st.fade_q = math.max(0, st.fade_q - 64)
            else
                st.phase = "sega_hold"
                st.phase_timer = 0
            end
            return
        elseif st.phase == "sega_hold" then
            ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
            ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            st.phase_timer = st.phase_timer + 2
            if st.phase_timer > 180 then
                st.phase = "sega_fade_out"
                st.fade_q = 0
            end
            return
        elseif st.phase == "sega_fade_out" then
            ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
            ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
            local bldy = st.fade_q // 256
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, math.min(16, bldy))
            if bldy < 16 then
                st.fade_q = st.fade_q + 64
            else
                st.done = true
                route_post_credits(ctx, st)
            end
            return
        end

        -- Scroll / Congrats states
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
        local bg_scroll_x = st.is_true and 120 or 0
        ctx:bg_scroll(0, (bg_scroll_x - ox) % 512, (-oy) % 256)

        if can_skip_credits(st) and is_start_pressed() then
            begin_sega_screen(true)
            return
        end

        if st.phase == "roll" then
            if st.hblank_vh ~= vh or st.hblank_oy ~= oy then
                st.hblank_vh = vh
                st.hblank_oy = oy
                st.hblank_table = build_hblank_table(vh, oy)
            end
            if ctx.set_hblank_copy then
                ctx:set_hblank_copy("bldalpha", st.hblank_table)
            end
            ctx:set_blend(BLDCNT_OBJ_FADE, 0xFF00, 0)

            local step = st.speed * (is_fast_held() and st.fast_mult or 1.0)
            st.scroll_y = st.scroll_y + step

            -- Draw visible sprite-font text lines & studio logos inside [20..150]
            local lines = st.lines
            local sprite_idx = 0
            for i = 1, #lines do
                local line = lines[i]
                local sy = math.floor(130 + line.y - st.scroll_y)
                if sy >= 34 and sy <= 140 then
                    if line.kind == "logo" then
                        sprite_idx = sprite_idx + 1
                        ctx:draw_gba_sprite(line.logo, line.variant or 0, ox + line.x, oy + sy, {
                            key = "cred_l_" .. sprite_idx,
                            priority = 0,
                            oam_flags = 0x200,
                        })
                    else
                        local col_name = "credits_font_name"
                        if line.kind == "role" or line.kind == "heading" then
                            col_name = (line.kind == "heading") and "credits_font_heading" or "credits_font_role"
                        end
                        local cx = line.x
                        local txt = line.text
                        for c = 1, #txt do
                            local b = txt:byte(c)
                            if b == 32 then
                                cx = cx + 8
                            else
                                local var = ascii_variant(b)
                                if var then
                                    sprite_idx = sprite_idx + 1
                                    ctx:draw_gba_sprite(ANIMATION_ASCII, var, ox + cx, oy + sy, {
                                        key = "cred_g_" .. sprite_idx,
                                        colors = col_name,
                                        priority = 0,
                                        oam_flags = 0x200,
                                    })
                                end
                                cx = cx + 9
                            end
                        end
                    end
                end
            end

            if st.scroll_y >= st.total_height then
                if ctx.clear_hblank_copy then ctx:clear_hblank_copy() end
                ctx:set_blend(BLDCNT_NONE, 0, 0)
                st.phase = "congrats_rise"
                st.congrats_y = 140
                st.congrats_blink = 30
                st.thank_you_count = 0
                st.thank_you_timer = 0
                st.phase_timer = 0
            end
        elseif st.phase == "congrats_rise" then
            st.congrats_y = math.max(20, st.congrats_y - 2)
            ctx:draw_gba_sprite(ANIMATION_CONGRATULATIONS, 0, ox + 120, oy + st.congrats_y, {
                key = "cred_congrats",
                priority = 0,
                oam_flags = 0x000,
            })
            if st.congrats_y <= 20 then
                play_cue("voice.announcer.congratulations")
                st.phase = "congrats_letters"
                st.phase_timer = 0
            end
        elseif st.phase == "congrats_letters" or st.phase == "congrats_hold" or st.phase == "congrats_fade" then
            st.congrats_blink = st.congrats_blink - 1
            if st.congrats_blink < 30 then
                ctx:draw_gba_sprite(ANIMATION_CONGRATULATIONS, 0, ox + 120, oy + 20, {
                    key = "cred_congrats",
                    priority = 0,
                    oam_flags = 0x000,
                })
                if st.congrats_blink < 0 then
                    st.congrats_blink = 50
                end
            end

            for i = 1, st.thank_you_count do
                local pos = THANK_YOU_POS[i]
                local var = THANK_YOU_VARS[i]
                if pos and var ~= nil then
                    ctx:draw_gba_sprite(ANIMATION_THANK_YOU_CHAR, var, ox + pos[1] + 0x38, oy + pos[2] + 0x84, {
                        key = "cred_ty_" .. i,
                        priority = 0,
                        oam_flags = 0x020,
                    })
                end
            end

            if st.phase == "congrats_letters" then
                st.thank_you_timer = st.thank_you_timer + 1
                if st.thank_you_timer >= 10 then
                    st.thank_you_timer = 0
                    st.thank_you_count = st.thank_you_count + 1
                    if st.thank_you_count >= 19 then
                        st.thank_you_count = 19
                        st.phase = "congrats_hold"
                        st.phase_timer = 0
                    end
                end
            elseif st.phase == "congrats_hold" then
                st.phase_timer = st.phase_timer + 1
                if st.phase_timer > 120 then
                    st.phase = "congrats_fade"
                    st.fade_q = 0
                end
            elseif st.phase == "congrats_fade" then
                local bldy = math.min(16, st.fade_q // 256)
                ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
                if bldy >= 16 then
                    begin_sega_screen(false)
                    return
                end
                st.fade_q = st.fade_q + 256
            end
        end
    end,

    destroy = function(ctx)
        if ctx.clear_hblank_copy then
            pcall(ctx.clear_hblank_copy, ctx)
        end
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
