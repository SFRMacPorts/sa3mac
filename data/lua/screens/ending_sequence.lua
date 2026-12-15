-- Vanilla Sonic Advance 3 Ending Sequence & Epilogue (screens/ending_sequence.lua).
-- Replaces CreateCredRelatedStrc90(u8 mode) from credits_related.c.
--
-- Modes:
--   0      : True Ending aftermath slideshow (TM 309 -> 310 -> 311 -> 312,
--            mus.ending_a_copy) -> chains to ending_pre_credits (mode = 1).
--   1..6   : Ending CG stills slideshow (TM 313..318; mode 6 pans BG0 X 0..120)
--            -> opens credits (or next_screen).
--   11+    : True Ending epilogue (TM 292 + Cream & Gemerl playing sprites
--            1490/1491 + Congratulations 1521) -> opens credits (or next_screen).

local DISPCNT_MODE_0 = 0x0000
local DISPCNT_OBJ_1D = 0x0040
local DISPCNT_BG0_ON = 0x0100
local DISPCNT_OBJ_ON = 0x1000

-- Vanilla GBA BG0 setting from CreateCredRelatedStrc90:
--   TXT512x256 (0x4000) | SCREENBASE(28) (0x1C00) | 256COLOR (0x0080) | PRIORITY(1) = 0x5C81
local BGCNT_SLIDE = 0x5C81

local BLDCNT_NONE       = 0x0000
local BLDCNT_DARKEN_ALL = 0x00FF

-- Authentic SA3 ending CG tilemaps (gUnknown_080D9FA4 in credits_related.c).
local TRUE_AFTERMATH_SLIDES = {
    { tm = 309, tx = 64, ty = 32, hold = 150, pan_x = 0 },
    { tm = 310, tx = 32, ty = 32, hold = 140, pan_x = 0 },
    { tm = 311, tx = 32, ty = 32, hold = 140, pan_x = 0 },
    { tm = 312, tx = 32, ty = 32, hold = 150, pan_x = 0 },
}

local CG_SLIDES = {
    [1] = { tm = 313, tx = 32, ty = 32, hold = 150, pan_x = 0   },
    [2] = { tm = 314, tx = 32, ty = 32, hold = 150, pan_x = 0   },
    [3] = { tm = 315, tx = 32, ty = 32, hold = 150, pan_x = 0   },
    [4] = { tm = 316, tx = 32, ty = 32, hold = 150, pan_x = 0   },
    [5] = { tm = 317, tx = 32, ty = 32, hold = 150, pan_x = 0   },
    [6] = { tm = 318, tx = 64, ty = 32, hold = 180, pan_x = 120 },
}

local TM_EPILOGUE = 292

-- True Ending epilogue sprites (sTrueEndingPlayingGemerl / Cream + Congratulations).
local ANIM_EPILOGUE_GEMERL = 1490
local ANIM_EPILOGUE_CREAM  = 1491
local ANIM_CONGRATULATIONS = 1521

local FADE_FRAMES = 32

local function current_music()
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.current then
        return sa3.audio.music.current()
    end
    return nil
end

local function play_music(cue, restart)
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.play then
        sa3.audio.music.play(cue, { restart = restart == true })
    elseif sa3 and sa3.audio and sa3.audio.play then
        sa3.audio.play(cue)
    end
end

local function stop_music()
    if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.stop then
        sa3.audio.music.stop(0)
    end
end

local function is_skip_pressed()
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

local function is_confirm_pressed()
    if sa3 and sa3.input then
        if sa3.input.action_pressed and (sa3.input.action_pressed("confirm") or sa3.input.action_pressed("start")) then
            return true
        end
        if sa3.input.pressed and (sa3.input.pressed("a") or sa3.input.pressed("start")) then
            return true
        end
    end
    return false
end

local function load_slide(ctx, slide)
    ctx:bg_clear_tilemap(0, 0, 0x40)
    ctx:set_bgcnt(0, BGCNT_SLIDE)
    ctx:bg_scroll(0, 0, 0)
    ctx:bg_load_tilemap(0, slide.tm, 0x0000, 0xE000, 4, slide.tx or 32, slide.ty or 32)
end

local function build_playlist(mode)
    if mode == 0 then
        return TRUE_AFTERMATH_SLIDES, "true_aftermath"
    elseif mode >= 11 then
        return {
            { tm = TM_EPILOGUE, tx = 32, ty = 32, hold = 360, pan_x = 0 },
        }, "epilogue"
    else
        local start_idx = mode
        if start_idx < 1 then start_idx = 1 end
        if start_idx > 6 then start_idx = 6 end
        local list = {}
        for i = start_idx, 6 do
            list[#list + 1] = CG_SLIDES[i]
        end
        return list, "cg_slideshow"
    end
end

local function finish_sequence(ctx, st)
    st.done = true
    local kind = st.kind
    local credits_id = st.credits_id
    local next_screen = st.next_screen or "title"
    local ending_id = st.ending_id

    if kind == "true_aftermath" then
        ctx:close("none")
        if sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open("ending_pre_credits", {
                mode = 1,
                mode_id = 1,
                ending_id = ending_id,
                credits_id = credits_id,
                next_screen = next_screen,
            }, 0x100)
        end
        return
    end

    -- Hand off to credits (unless explicitly disabled with credits_id == false).
    stop_music()
    if credits_id ~= false then
        local cid = (type(credits_id) == "string" and credits_id ~= "") and credits_id or "vanilla_credits"
        ctx:close("none")
        if sa3 and sa3.credits and sa3.credits.open then
            sa3.credits.open(cid)
            return
        elseif sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open("credits", { id = cid, mode = cid, mode_id = 0 }, 0x100)
            return
        end
    end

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
    init = function(ctx, params)
        local mode = 0
        local ending_id = nil
        local credits_id = "vanilla_credits"
        local next_screen = "title"
        if type(params) == "table" then
            if type(params.mode) == "number" then
                mode = params.mode
            elseif type(params.mode_id) == "number" then
                mode = params.mode_id
            end
            ending_id = params.ending_id
            if params.credits_id ~= nil then
                credits_id = params.credits_id
            end
            if type(params.next_screen) == "string" and params.next_screen ~= "" then
                next_screen = params.next_screen
            end
        end

        local slides, kind = build_playlist(mode)
        local vw, vh = 240, 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
        end

        ctx.state = {
            mode = mode,
            kind = kind,
            ending_id = ending_id,
            credits_id = credits_id,
            next_screen = next_screen,
            slides = slides,
            slide_idx = 1,
            phase = "fade_in",
            phase_frame = 0,
            total_frame = 0,
            skip_all = false,
            vw = vw,
            vh = vh,
            done = false,
        }

        if kind == "true_aftermath" and ctx.stop_all_audio then
            ctx:stop_all_audio()
        end

        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_OBJ_ON)
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
        load_slide(ctx, slides[1])

        if kind == "true_aftermath" then
            play_music("mus.ending_a_copy", true)
        elseif kind == "epilogue" then
            play_music("mus.ending_b", true)
        elseif mode == 1 then
            -- In Normal Ending (ending_pre_credits(0) -> ending_sequence(1)),
            -- main:credits_related.c keeps mus.credits_epilogue playing across the CG slideshow
            -- (after its 23.5s ROM leading silence). Play mus.ending_a only if opened standalone.
            if current_music() ~= "mus.credits_epilogue" then
                play_music("mus.ending_a", true)
            end
        end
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

        local slide = st.slides[st.slide_idx]
        if not slide then
            finish_sequence(ctx, st)
            return
        end

        -- Allow START to skip the entire sequence cleanly after brief reveal.
        if st.total_frame >= 20 and not st.skip_all and is_skip_pressed() then
            st.skip_all = true
            st.phase = "fade_out"
            st.phase_frame = 0
        end

        -- Scroll / pan current slide (centered on widescreen).
        local pan_x = 0
        if slide.pan_x and slide.pan_x > 0 and st.phase == "hold" then
            local t = math.min(1.0, st.phase_frame / math.max(1, slide.hold))
            pan_x = math.floor(slide.pan_x * t)
        elseif slide.pan_x and slide.pan_x > 0 and st.phase == "fade_out" then
            pan_x = slide.pan_x
        end
        ctx:bg_scroll(0, (pan_x - ox) % 512, (-oy) % 256)

        -- Epilogue mode: animate Cream & Gemerl playing + Congratulations banner.
        if st.kind == "epilogue" then
            local cycle = (st.total_frame // 64) % 5
            local bounce = math.floor(math.abs(math.sin(st.total_frame * 0.09)) * 4)
            ctx:draw_gba_sprite(ANIM_EPILOGUE_CREAM, cycle, ox + 92, oy + 114 - bounce, {
                key = "epi_cream",
                priority = 0,
                oam_flags = 0x100,
            })
            ctx:draw_gba_sprite(ANIM_EPILOGUE_GEMERL, cycle, ox + 148, oy + 112, {
                key = "epi_gemerl",
                priority = 0,
                oam_flags = 0x110,
            })
            if st.total_frame >= 75 then
                ctx:draw_gba_sprite(ANIM_CONGRATULATIONS, 0, ox + 120, oy + 40, {
                    key = "epi_congrats",
                    priority = 0,
                    oam_flags = 0x080,
                })
            end
        end

        -- Phase transitions.
        if st.phase == "fade_in" then
            local bldy = math.max(0, 16 - (st.phase_frame * 16) // FADE_FRAMES)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            st.phase_frame = st.phase_frame + 1
            if st.phase_frame >= FADE_FRAMES then
                ctx:set_blend(BLDCNT_NONE, 0, 0)
                st.phase = "hold"
                st.phase_frame = 0
            end
        elseif st.phase == "hold" then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            st.phase_frame = st.phase_frame + 1
            local advance = (st.phase_frame >= (slide.hold or 150))
            if st.kind == "epilogue" and st.phase_frame >= 90 and is_confirm_pressed() then
                advance = true
            end
            if advance then
                st.phase = "fade_out"
                st.phase_frame = 0
            end
        elseif st.phase == "fade_out" then
            local bldy = math.min(16, (st.phase_frame * 16) // FADE_FRAMES)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            st.phase_frame = st.phase_frame + 1
            if st.phase_frame >= FADE_FRAMES then
                if st.skip_all or st.slide_idx >= #st.slides then
                    finish_sequence(ctx, st)
                    return
                end
                st.slide_idx = st.slide_idx + 1
                load_slide(ctx, st.slides[st.slide_idx])
                st.phase = "fade_in"
                st.phase_frame = 0
            end
        end

        st.total_frame = st.total_frame + 1
    end,

    destroy = function(ctx)
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
