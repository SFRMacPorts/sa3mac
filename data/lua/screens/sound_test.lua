-- Sound Test Screen (`sound_test`).
-- 1:1 GBA parity port of src/game/sa3/options/sound_test.c.
-- Supports both:
--   - mode = "options_slide": embedded slide-in panel driven by `options.lua` BG1 scroll.
--   - standalone mode: sets up BG0 (TM_349), BG1 (TM_357), BG2 (TM_358) directly.

local DISPCNT_ST = 0x1741 -- MODE_1 | OBJ_1D_MAP | BG0_ON | BG1_ON | BG2_ON | OBJ_ON
local BGCNT_BG0  = 0x0603 -- SCREENBASE(6)  | CHARBASE(0) | PRIORITY(3) | 16COLOR  | TXT256x256
local BGCNT_BG1  = 0x5E86 -- SCREENBASE(30) | CHARBASE(1) | PRIORITY(2) | 256COLOR | TXT512x256
local BGCNT_BG2  = 0x1C8D -- SCREENBASE(28) | CHARBASE(3) | PRIORITY(1) | 256COLOR

local TM_OPT_BG0 = 349
local TM_ST_BG1  = 357
local TM_OPT_BG2 = 358

-- Authentic GBA Sound Test sprites (sound_test.c: kSoundTestControlsHintTiles..kSoundTestSpeakerTile)
local ST_CTRL_BY_LANG   = { [0] = 1034, [1] = 1051, [2] = 1053, [3] = 1052, [4] = 1055, [5] = 1054 }
local ST_PROMPT_BY_LANG = { [0] = 1033, [1] = 1046, [2] = 1048, [3] = 1047, [4] = 1050, [5] = 1049 }
local ST_HEADER_BY_LANG = { [0] = 1035, [1] = 1056, [2] = 1056, [3] = 1057, [4] = 1059, [5] = 1058 }

local ANIMATION_ST_DIGITS = 1043 -- kSoundTestDigitTiles (variants 0..9)
local ANIMATION_ST_ARROWS = 1045 -- kSoundTestSpeakerTile (variant 0)
local ANIMATION_ASCII     = 1122 -- kSoundTestSongNameCharTile (ASCII - 0x20)

local NAME_SPRITE_SLOTS = 24

local function get_language()
    local l = (sa3.save and tonumber(sa3.save.language)) or 1
    if l < 0 or l > 5 then l = 1 end
    return math.floor(l)
end

local function play_sfx(id)
    if sa3.ui and sa3.ui.play_sfx_id then
        sa3.ui.play_sfx_id(id)
    end
end

local function draw_song_name(ctx, st, bg1x)
    local name, is_mod = sa3.ui.sound_test("name", st.track_idx)
    if type(name) ~= "string" or #name == 0 then
        return
    end
    local base_x = -bg1x + 35
    local base_y = 60

    if not is_mod then
        -- Vanilla GBA song name: byte 0x30 ('0') is space separator (sound_test.c:676).
        local len = math.min(NAME_SPRITE_SLOTS, #name)
        for i = 1, len do
            local b = name:byte(i)
            if b ~= 0x30 and b > 0x20 then
                ctx:draw_gba_sprite(ANIMATION_ASCII, b - 0x20, base_x + (i - 1) * 8, base_y, {
                    oam_flags = 0,
                    frame_flags = 0x40000,
                    colors = "options.row9",
                    static_frame = true,
                    key = "st_ch_" .. i,
                })
            end
        end
        return
    end

    -- Mod cue name: uppercase + marquee scroll when > 24 chars (sound_test.c:618).
    if st.marquee_idx ~= st.track_idx then
        st.marquee_idx = st.track_idx
        st.marquee_tick = 0
    end
    local len = #name
    local first = 1
    if len > NAME_SPRITE_SLOTS then
        local span = len - NAME_SPRITE_SLOTS
        local rest = 6
        local step = st.marquee_tick // 10
        if step >= span + 2 * rest then
            step = 0
            st.marquee_tick = 0
        end
        if step >= rest then
            first = 1 + math.min(span, step - rest)
        end
        st.marquee_tick = st.marquee_tick + 1
    end
    for i = 0, NAME_SPRITE_SLOTS - 1 do
        local pos = first + i
        if pos > len then break end
        local c = name:byte(pos)
        if c >= 97 and c <= 122 then
            c = c - 32
        elseif c == 95 or c > 90 then
            c = 45 -- '-'
        end
        if c > 32 then
            ctx:draw_gba_sprite(ANIMATION_ASCII, c - 32, base_x + i * 8, base_y, {
                oam_flags = 0,
                frame_flags = 0x40000,
                colors = "options.row9",
                static_frame = true,
                key = "st_ch_" .. (i + 1),
            })
        end
    end
end

return {
    init = function(ctx, params)
        local mode = (type(params) == "table" and params.mode) or "standalone"
        local is_slide = (mode == "options_slide")

        ctx.state = {
            mode = mode,
            is_slide = is_slide,
            lang = get_language(),
            track_idx = 0,
            playing = false,
            playing_idx = 0,
            idle_frames = 0,
            disc_scale = 0x100,
            arrow_off_q = 0,
            prev_scroll_abs = 0,
            name_pal_ready = false,
            marquee_idx = -1,
            marquee_tick = 0,
            exiting = false,
            bg0_x = 0,
            bg0_y = 0,
            phase = is_slide and "wait_slide" or "fade_in",
            fade = is_slide and 0 or 16,
        }

        if sa3.audio and sa3.audio.stop_song then
            pcall(sa3.audio.stop_song, "mus.options_copy")
        end

        if not is_slide then
            if sa3.ui and sa3.ui.options_init_assets then
                sa3.ui.options_init_assets()
            end
            ctx:set_dispcnt(DISPCNT_ST)
            ctx:set_bgcnt(0, BGCNT_BG0)
            ctx:bg_scroll(0, 0, 0)
            ctx:bg_load_tilemap(0, TM_OPT_BG0, 0x0000, 0x3000, 0, 32, 32)

            ctx:set_bgcnt(1, BGCNT_BG1)
            ctx:bg_scroll(1, 0, -10)
            ctx:bg_load_tilemap(1, TM_ST_BG1, 0x4000, 0xF000, 5, 30, 20)

            ctx:set_bgcnt(2, BGCNT_BG2)
            ctx:bg_load_tilemap(2, TM_OPT_BG2, 0xC000, 0xE000, 6, 16, 16)
            ctx:bg_set_affine_gba(2, 0, 0x100, 0x100, 0x40, 0x40, 80, 102)

            ctx:set_blend(0x3FFF, 0, 16)
        end
    end,

    update = function(ctx)
        local st = ctx.state
        if st == nil then return end

        local bg1x, bg1y = 0, -10
        if st.is_slide then
            if sa3.ui and sa3.ui.gba_bg_scroll_get then
                bg1x, bg1y = sa3.ui.gba_bg_scroll_get(1)
            end
        else
            st.bg0_x = st.bg0_x + 0x180
            st.bg0_y = st.bg0_y - 0x180
            ctx:bg_scroll(0, st.bg0_x >> 8, st.bg0_y >> 8)
        end

        -- Wait for Options BG1 to slide past -30 before initializing Sound Test UI (SoundTest_TaskBoot)
        if st.phase == "wait_slide" then
            if bg1x > -30 then
                if sa3.ui and sa3.ui.options_fill_sound_test_pal then
                    sa3.ui.options_fill_sound_test_pal()
                end
                st.name_pal_ready = true
                st.phase = "active"
            else
                return
            end
        elseif st.phase == "fade_in" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade > 0 then
                st.fade = st.fade - 1
            else
                ctx:set_blend(0, 0, 0)
                if sa3.ui and sa3.ui.options_fill_sound_test_pal then
                    sa3.ui.options_fill_sound_test_pal()
                end
                st.name_pal_ready = true
                st.phase = "active"
            end
        elseif st.phase == "fade_out" then
            ctx:set_blend(0x3FFF, 0, st.fade)
            if st.fade < 16 then
                st.fade = st.fade + 1
            else
                ctx:close("options", 0)
                return
            end
        end

        -- Audio meter pulse on BG2 disc (SoundTest_UpdateAudioLevels / SoundTest_UpdateBgZoom)
        if st.playing then
            local meter = sa3.ui.sound_test("meter") or 0
            st.disc_scale = 0x100 + meter
        else
            st.disc_scale = 0x100
        end
        ctx:bg_set_affine_gba(2, 0, st.disc_scale, st.disc_scale, 0x40, 0x40, 80 - bg1x, 92 - bg1y)

        -- Arrow oscillation (SoundTest_UpdateSpeakerBounce)
        if st.arrow_off_q <= 0x9FF then
            st.arrow_off_q = st.arrow_off_q + 0x60
            if st.arrow_off_q > 0x9FF then
                st.arrow_off_q = 0
            end
        end

        -- Draw all authentic GBA Sound Test sprites (SoundTest_RenderPlayControls..SoundTest_RenderHeadline)
        local lang = st.lang
        local ctrl_x, ctrl_y = 24 - bg1x, 135 - bg1y
        local hdr_x, hdr_y = 25 - bg1x, 25 - bg1y
        local num_x, num_y = 80 - bg1x, 92 - bg1y

        -- Controls & Play/Stop prompt
        ctx:draw_gba_sprite(ST_CTRL_BY_LANG[lang] or 1051, 0, ctrl_x, ctrl_y, {
            oam_flags = 0, key = "st_ctrl",
        })
        ctx:draw_gba_sprite(ST_PROMPT_BY_LANG[lang] or 1046, st.playing and 0 or 1, ctrl_x + 80, ctrl_y, {
            oam_flags = 0, key = "st_prompt",
        })

        -- Header
        ctx:draw_gba_sprite(ST_HEADER_BY_LANG[lang] or 1056, 0, hdr_x, hdr_y, {
            oam_flags = 0, key = "st_hdr",
        })

        -- 3-digit centered counter (1..999, SoundTest_RenderSongNumber)
        local n = st.track_idx + 1
        local d2 = (n // 100) % 10
        local d1 = (n // 10) % 10
        local d0 = n % 10

        local x0 = num_x
        if d1 ~= 0 then x0 = x0 + 6 end
        if d2 ~= 0 then
            if d1 ~= 0 then x0 = x0 - 6 end
            x0 = x0 + 12
        end
        ctx:draw_gba_sprite(ANIMATION_ST_DIGITS, d0, x0, num_y, { oam_flags = 0, key = "st_d0" })
        if d1 ~= 0 or d2 ~= 0 then
            local x1 = num_x - 6 + ((d2 ~= 0) and 6 or 0)
            ctx:draw_gba_sprite(ANIMATION_ST_DIGITS, d1, x1, num_y, { oam_flags = 0, key = "st_d1" })
        end
        if d2 ~= 0 then
            ctx:draw_gba_sprite(ANIMATION_ST_DIGITS, d2, num_x - 12, num_y, { oam_flags = 0, key = "st_d2" })
        end

        -- Selector arrows (SoundTest_RenderSpeakers)
        local aoff = st.arrow_off_q >> 8
        ctx:draw_gba_sprite(ANIMATION_ST_ARROWS, 0, 56 - bg1x - aoff, 90 - bg1y, {
            oam_flags = 0, flip_h = true, key = "st_arrow_l",
        })
        ctx:draw_gba_sprite(ANIMATION_ST_ARROWS, 0, 56 - bg1x + 48 + aoff, 90 - bg1y, {
            oam_flags = 0, flip_h = false, key = "st_arrow_r",
        })

        -- Song name characters (when panel is slid in past -20)
        if st.name_pal_ready and bg1x >= -20 then
            draw_song_name(ctx, st, bg1x)
        end

        -- Exit slide check when hosted by options.lua
        if st.is_slide then
            if bg1x <= -200 and st.prev_scroll_abs <= -bg1x then
                if sa3.ui and sa3.ui.options_init_assets then
                    sa3.ui.options_init_assets()
                end
                ctx:close("none")
                return
            end
            st.prev_scroll_abs = -bg1x
        end

        if st.phase ~= "active" or st.exiting then
            return
        end

        local total = sa3.ui.sound_test("count") or 123
        if st.track_idx >= total then
            st.track_idx = 0
        end

        if sa3.input and sa3.input.pressed("b") then
            if st.playing then
                st.playing = false
                st.arrow_off_q = 0
                sa3.ui.sound_test("stop", st.playing_idx)
            else
                sa3.ui.sound_test("stop", st.playing_idx)
                play_sfx(0x6B) -- SFX_ABORT
                play_sfx(0x6)  -- BGM_OPTIONS_COPY
                st.exiting = true
                if st.is_slide then
                    ctx:close("none")
                    return
                else
                    st.fade = 0
                    st.phase = "fade_out"
                    return
                end
            end
        elseif sa3.input and sa3.input.pressed("a") and bg1x == 0 then
            ctx:stop_all_audio()
            sa3.ui.sound_test("stop", st.playing_idx)
            st.idle_frames = 0
            st.disc_scale = 0x100
            st.playing = true
            st.playing_idx = st.track_idx
            sa3.ui.sound_test("play", st.track_idx)
            return
        end

        if bg1x == 0 and sa3.input and (sa3.input.repeated("left") or sa3.input.repeated("right")) then
            if sa3.input.repeated("right") then
                st.track_idx = (st.track_idx >= total - 1) and 0 or (st.track_idx + 1)
            else
                st.track_idx = (st.track_idx == 0) and (total - 1) or (st.track_idx - 1)
            end
        end

        if st.playing then
            if not sa3.ui.sound_test("is_playing", st.playing_idx) then
                st.idle_frames = st.idle_frames + 1
                if st.idle_frames >= 120 then
                    st.idle_frames = 0
                    st.playing = false
                    st.arrow_off_q = 0
                    sa3.ui.sound_test("stop", st.playing_idx)
                end
            else
                st.idle_frames = 0
            end
        end
    end,

    destroy = function(ctx)
        if ctx.valid and ctx.state and not ctx.state.is_slide then
            ctx:set_blend(0, 0, 0)
        end
        ctx.state = nil
    end,
}
