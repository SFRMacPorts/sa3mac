-- Vanilla Sonic Advance 3 Ending Sequence, Epilogue & Cliffhanger (screens/ending_sequence.lua).
-- Full-Lua GBA port of CreditsScrollBg_Create, CreditsWipe_Create, CreditsGemerlCream_Create, CreditsTitleCard_Create, and CreditsEndScreen_Create
-- from 048cca61:credits_sequence.c.
--
-- Modes:
--   0      : True Ending aftermath slideshow (TM 309 -> 310 -> 311 -> 312 with WIN0 shutter wipe,
--            mus.ending_a_copy) -> chains to ending_pre_credits (mode = 1).
--   1..6   : True Ending CG stills slideshow (TM 313..318; mode 6 pans BG0 X 0..120 -> sepia TM_319)
--            -> opens credits (mode = 1, ending_kind = "true").
--   11..19 : True Ending post-credits Cream & Gemerl epilogue (black backdrop, anims 1490/1491 5-pose
--            walk-in & departure -> TM 320 "THE END" -> credits_hint(1/2) or title(1)).
--   20+    : Normal Ending (<7 Emeralds) post-credits Eggman/Gemerl cliffhanger (TM 299 + TM 300,
--            mus.message, WIN0/WIN1 reveal, anims 1489 & 1483..1488 -> credits_hint(1/2) or title(1)).

local DISPCNT_MODE_0  = 0x0000
local DISPCNT_MODE_1  = 0x0001
local DISPCNT_OBJ_1D  = 0x0040
local DISPCNT_BG0_ON  = 0x0100
local DISPCNT_BG1_ON  = 0x0200
local DISPCNT_BG2_ON  = 0x0400
local DISPCNT_OBJ_ON  = 0x1000
local DISPCNT_WIN0_ON = 0x2000
local DISPCNT_WIN1_ON = 0x4000

local BGCNT_SLIDE       = 0x5C81 -- TXT512x256 | SCREENBASE(28) | 256COLOR | PRIORITY(1)
local BGCNT_THE_END     = 0x4E07 -- TXT512x256 | SCREENBASE(14) | CHARBASE(1) | PRIORITY(3)
local BGCNT_CLIFF_BG1   = 0x0681 -- SCREENBASE(6)  | CHARBASE(0) | 256COLOR | PRIORITY(1) (TM_299)
local BGCNT_CLIFF_BG2   = 0x5888 -- TXT512x256 | SCREENBASE(24) | CHARBASE(2) | 256COLOR | PRIORITY(0) (TM_300)

local BLDCNT_NONE         = 0x0000
local BLDCNT_LIGHTEN_ALL  = 0x3FBF
local BLDCNT_DARKEN_ALL   = 0x3FFF
local BLDCNT_THE_END_FADE = 0x01C1

local TM_CLIFF_SKY    = 299
local TM_CLIFF_EG     = 300
local TM_TRUE_SEPIA   = 319
local TM_THE_END      = 320

local ANIMATION_EPILOGUE_GEMERL = 1490
local ANIMATION_EPILOGUE_CREAM  = 1491
local ANIMATION_CLIFF_EGG_GEM   = 1489
local ANIMATION_TO_BE_CONT      = 1483 -- + language (kCreditsLanguageAnims)
local ANIMATION_TO_BE_CONT_SUB  = 1484 -- var 1 (kCreditsCaptionAnim)

-- kCreditsWipeTargets & kCreditsWipeSpeeds (WIN0 shutter wipe over TM_309)
local SHUTTER_TARGETS = { 80, 120, 80, 120, 0 }
local SHUTTER_SPEEDS  = { 2.0, 2.0, 3.0, 1.0, 0.5 }

local TRUE_AFTERMATH_SLIDES = {
    { tm = 309, tx = 64, ty = 32, hold = 180, fade_in_rate = 16 / 256, fade_out_rate = 0.25, shutter = true },
    { tm = 310, tx = 32, ty = 32, hold = 360, fade_in_rate = 0.25,     fade_out_rate = 0.25 },
    { tm = 311, tx = 32, ty = 32, hold = 180, fade_in_rate = 0.25,     fade_out_rate = 0.25 },
    { tm = 312, tx = 32, ty = 32, hold = 180, fade_in_rate = 0.25,     fade_out_rate = 0.25 },
}

local CG_SLIDES = {
    [1] = { tm = 313, tx = 32, ty = 32, hold = 180, pan_x = 0   },
    [2] = { tm = 314, tx = 32, ty = 32, hold = 180, pan_x = 0   },
    [3] = { tm = 315, tx = 32, ty = 32, hold = 180, pan_x = 0   },
    [4] = { tm = 316, tx = 32, ty = 32, hold = 180, pan_x = 0   },
    [5] = { tm = 317, tx = 32, ty = 32, hold = 300, pan_x = 0   },
    [6] = { tm = 318, tx = 64, ty = 32, hold = 240, pan_x = 120 },
}

local function play_cue(cue)
    if sa3 and sa3.audio and sa3.audio.play then
        sa3.audio.play(cue)
    end
end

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

local function finish_to_hints_or_title(ctx, st)
    st.done = true
    local all_emeralds = sa3 and sa3.emeralds and sa3.emeralds.all and sa3.emeralds.all() or false
    if all_emeralds then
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
    end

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
    elseif kind == "cg_slideshow" then
        if credits_id ~= false then
            local cid = (type(credits_id) == "string" and credits_id ~= "") and credits_id or "vanilla_credits"
            ctx:close("none")
            if sa3 and sa3.screens and sa3.screens.open then
                sa3.screens.open("credits", {
                    id = cid,
                    mode = 1,
                    mode_id = 1,
                    ending_kind = "true",
                    ending_id = ending_id,
                    next_screen = next_screen,
                }, 0x100)
            end
            return
        end
    end

    stop_music()
    finish_to_hints_or_title(ctx, st)
end

local function load_slide(ctx, slide)
    ctx:bg_clear_tilemap(0, 0, 0x40)
    ctx:set_bgcnt(0, BGCNT_SLIDE)
    ctx:bg_scroll(0, 0, 0)
    ctx:bg_load_tilemap(0, slide.tm, 0x0000, 0xE000, 4, slide.tx or 32, slide.ty or 32)
end

local function update_slideshow(ctx, st, ox, oy)
    local slide = st.slides[st.slide_idx]
    if not slide then
        finish_sequence(ctx, st)
        return
    end

    ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
    if st.shutter_active then
        local top = oy + math.floor(st.shutter_y)
        local bot = oy + 160
        ctx:set_win(0, ox, ox + 240, math.min(bot, top), bot, 0x3F3F, 0x0000)
    else
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
    end

    if st.total_frame >= 20 and not st.skip_all and is_skip_pressed() then
        st.skip_all = true
        st.phase = "fade_out"
        st.phase_frame = 0
        st.fade_y = 0
    end

    -- BG0 scroll (pan TM_318 from 0..120 after hold, matching CreditsScrollBg_TaskScrollOut)
    ctx:bg_scroll(0, (math.floor(st.pan_x) - ox) % 512, (-oy) % 256)

    if st.phase == "fade_in" then
        local rate = slide.fade_in_rate or 1.0
        st.fade_y = math.max(0, st.fade_y - rate)
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, math.floor(st.fade_y))
        if st.fade_y <= 0 then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            st.phase = "hold"
            st.phase_frame = 0
        end
    elseif st.phase == "hold" then
        ctx:set_blend(BLDCNT_NONE, 0, 0)
        st.phase_frame = st.phase_frame + 1
        if st.phase_frame >= (slide.hold or 180) then
            if slide.pan_x and slide.pan_x > 0 then
                st.phase = "pan"
                st.phase_frame = 0
            else
                st.phase = "fade_out"
                st.phase_frame = 0
                st.fade_y = 0
            end
        end
    elseif st.phase == "pan" then
        st.phase_frame = st.phase_frame + 1
        if st.phase_frame >= 60 then
            if st.pan_x < slide.pan_x then
                st.pan_x = math.min(slide.pan_x, st.pan_x + 1)
            else
                st.pan_hold = (st.pan_hold or 0) + 1
                if st.pan_hold >= 60 then
                    -- Cross into sepia TM_319 before starting True Credits (CreditsPaletteFade_Create(1))
                    ctx:bg_load_tilemap(0, TM_TRUE_SEPIA, 0x0000, 0xE000, 4, 64, 32)
                    st.phase = "sepia_hold"
                    st.phase_frame = 0
                end
            end
        end
    elseif st.phase == "sepia_hold" then
        st.phase_frame = st.phase_frame + 1
        local bldy = math.max(0, 6 - (st.phase_frame // 10))
        ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
        if st.phase_frame >= 176 then
            finish_sequence(ctx, st)
            return
        end
    elseif st.phase == "fade_out" then
        local rate = slide.fade_out_rate or 1.0
        st.fade_y = math.min(16, st.fade_y + rate)
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, math.floor(st.fade_y))
        if st.fade_y >= 16 then
            if st.skip_all or st.slide_idx >= #st.slides then
                finish_sequence(ctx, st)
                return
            end
            st.phase_frame = st.phase_frame + 1
            local wait_after = (st.kind == "true_aftermath" and st.slide_idx == 1) and 120 or 60
            if st.kind == "cg_slideshow" then wait_after = 1 end
            if st.phase_frame == 1 and st.kind == "true_aftermath" and st.slide_idx == 1 then
                -- Trigger WIN0 shutter wipe + mus.ending_a_copy (CreditsScrollBg_TaskFadeOut)
                play_music("mus.ending_a_copy", true)
                st.shutter_active = true
                st.shutter_y = 160
                st.shutter_idx = 1
            end
            if st.shutter_active then
                local idx = st.shutter_idx
                local tgt = SHUTTER_TARGETS[idx] or 0
                local spd = SHUTTER_SPEEDS[idx] or 1.0
                if st.shutter_y > tgt then
                    st.shutter_y = math.max(tgt, st.shutter_y - spd)
                    if st.shutter_y <= tgt then
                        st.shutter_idx = idx + 1
                        if st.shutter_y <= 0 then
                            st.shutter_active = false
                        end
                    end
                else
                    st.shutter_y = math.min(tgt, st.shutter_y + spd)
                    if st.shutter_y >= tgt then
                        st.shutter_idx = idx + 1
                    end
                end
            end
            if st.phase_frame >= wait_after and not st.shutter_active then
                st.slide_idx = st.slide_idx + 1
                st.pan_x = 0
                load_slide(ctx, st.slides[st.slide_idx])
                st.phase = "fade_in"
                st.fade_y = 16
                st.phase_frame = 0
            end
        end
    end
end

local function update_true_epilogue(ctx, st, ox, oy)
    -- CreditsGemerlCream_Create -> Cream & Gemerl 5-pose walk-in & departure -> TM_320 "THE END"
    if st.ep_phase == "the_end_in" or st.ep_phase == "the_end_hold" or st.ep_phase == "the_end_out" or st.ep_phase == "the_end_wait" then
        ctx:set_dispcnt(DISPCNT_MODE_1 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
        ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)

        if st.ep_phase == "the_end_in" then
            st.fade_y = math.max(0, st.fade_y - 0.25)
            ctx:set_blend(BLDCNT_THE_END_FADE, 0, math.floor(st.fade_y))
            if st.fade_y <= 0 then
                st.ep_phase = "the_end_hold"
                st.ep_timer = 0
            end
        elseif st.ep_phase == "the_end_hold" then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            st.ep_timer = st.ep_timer + 1
            if st.ep_timer > 300 or (st.ep_timer > 60 and is_skip_pressed()) then
                st.ep_phase = "the_end_out"
                st.fade_y = 0
            end
        elseif st.ep_phase == "the_end_out" then
            st.fade_y = math.min(16, st.fade_y + 0.25)
            ctx:set_blend(BLDCNT_THE_END_FADE, 0, math.floor(st.fade_y))
            if st.fade_y >= 16 then
                st.ep_phase = "the_end_wait"
                st.ep_timer = 0
            end
        elseif st.ep_phase == "the_end_wait" then
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
            st.ep_timer = st.ep_timer + 1
            if st.ep_timer >= 180 then
                finish_to_hints_or_title(ctx, st)
                return
            end
        end
        return
    end

    -- CreditsGemerlCream_Create loads no background: the two play on the black backdrop.
    ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
    ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)

    if st.total_frame >= 60 and is_skip_pressed() then
        stop_music()
        finish_to_hints_or_title(ctx, st)
        return
    end

    if st.ep_phase == "wait_black" then
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
        st.ep_timer = st.ep_timer + 1
        if st.ep_timer >= 240 then
            st.ep_phase = "fade_in"
            st.fade_y = 16
        end
        return
    end

    if st.ep_phase == "fade_in" then
        st.fade_y = math.max(0, st.fade_y - 1)
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, math.floor(st.fade_y))
        if st.fade_y <= 0 then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            st.ep_phase = "walk_in"
        end
    elseif st.ep_phase == "walk_in" then
        local arrived = 0
        if st.cream_x < 120 then
            st.cream_x = math.min(120, st.cream_x + 1.5)
        else
            arrived = arrived + 1
        end
        if st.gemerl_x < 290 then
            st.gemerl_x = math.min(290, st.gemerl_x + 2.5)
        else
            arrived = arrived + 1
        end
        if arrived >= 2 then
            st.ep_phase = "pose_1"
            st.ep_pose = 1
            st.ep_timer = 0
            play_cue("se.cutscene_sparkle")
        end
    elseif st.ep_phase == "pose_1" then
        st.ep_timer = st.ep_timer + 1
        local gemerl_back = false
        if st.gemerl_x > 143 then
            st.gemerl_x = math.max(143, st.gemerl_x - 1)
        else
            gemerl_back = true
        end
        if st.ep_timer > 240 and gemerl_back then
            st.ep_phase = "pose_2"
            st.ep_pose = 2
            st.ep_timer = 0
        end
    elseif st.ep_phase == "pose_2" then
        st.ep_timer = st.ep_timer + 1
        if st.ep_timer > 180 then
            st.ep_phase = "pose_3"
            st.ep_pose = 3
            st.ep_timer = 0
        end
    elseif st.ep_phase == "pose_3" then
        -- Wait for Cream's one-shot 1491 variant 3 pose (~64 frames in sprite table)
        st.ep_timer = st.ep_timer + 1
        if st.ep_timer >= 64 then
            st.ep_phase = "walk_out"
            st.ep_pose = 4
            st.ep_timer = 0
        end
    elseif st.ep_phase == "walk_out" then
        st.gemerl_x = math.min(290, st.gemerl_x + 1.25)
        st.cream_x = math.min(290, st.cream_x + 1.25)
        if st.gemerl_x >= 290 and st.cream_x >= 290 then
            st.ep_timer = st.ep_timer + 1
            if st.ep_timer >= 120 then
                -- Open TM_320 "THE END" (CreditsTitleCard_Create)
                ctx:set_dispcnt(DISPCNT_MODE_1 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
                ctx:set_bgcnt(0, BGCNT_THE_END)
                ctx:bg_clear_tilemap(0, 0, 0x40)
                ctx:bg_load_tilemap(0, TM_THE_END, 0x4000, 0x7000, 0, 32, 32)
                ctx:set_blend(BLDCNT_THE_END_FADE, 0, 16)
                st.ep_phase = "the_end_in"
                st.fade_y = 16
                st.ep_timer = 0
                return
            end
        end
    end

    -- GBA sprites 1490 (Gemerl) & 1491 (Cream) with X-flip (`0x400` from CreditsGemerlCream_InitSprites)
    ctx:draw_gba_sprite(ANIMATION_EPILOGUE_GEMERL, st.ep_pose, ox + math.floor(st.gemerl_x), oy + 110, {
        key = "epi_gemerl",
        flip_h = true,
        priority = 1,
        oam_flags = 0x000,
    })
    ctx:draw_gba_sprite(ANIMATION_EPILOGUE_CREAM, st.ep_pose, ox + math.floor(st.cream_x), oy + 110, {
        key = "epi_cream",
        flip_h = true,
        priority = 1,
        oam_flags = 0x000,
    })
end

local function cliff_draw_frame(ctx, st, ox, oy)
    -- CreditsEndScreen_DrawFrame: Eggman & Gemerl (kCreditsTitleAnims = anim 1489, variants 0 & 1)
    local y = oy + (st.q_frame_y >> 8)
    ctx:draw_gba_sprite(ANIMATION_CLIFF_EGG_GEM, 0, ox + 180, y, { key = "cliff_egg", priority = 1, oam_flags = 0x040 })
    ctx:draw_gba_sprite(ANIMATION_CLIFF_EGG_GEM, 1, ox + 180, y, { key = "cliff_gemerl", priority = 1, oam_flags = 0x040 })
end

local function cliff_draw_label(ctx, st, ox, oy)
    -- CreditsEndScreen_DrawLabel: kCreditsLanguageAnims[lang] (anims 1483..1488) + kCreditsCaptionAnim (1484 var 1)
    local lang = st.language
    local y = oy + 130
    if lang ~= 0 then y = y - 4 end
    ctx:draw_gba_sprite(ANIMATION_TO_BE_CONT + lang, 0, ox + 120, y, { key = "cliff_text", priority = 0, oam_flags = 0x000 })
    if lang ~= 0 then
        ctx:draw_gba_sprite(ANIMATION_TO_BE_CONT_SUB, 1, ox + 120, oy + 140, { key = "cliff_sub", priority = 0, oam_flags = 0x000 })
    end
end

local function update_cliffhanger(ctx, st, ox, oy)
    -- CreditsEndScreen_* (normal ending with <7 Emeralds): Eggman & Gemerl epilogue.
    -- WIN0 is the horizontal BG band, WIN1 covers the screen and only lets sprites through.
    ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_ON
        | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON)

    local phase = st.cliff_phase
    if phase == "open" then
        local ready = 0
        if st.q_win_top >= 0x3000 then
            st.q_win_top = st.q_win_top - 0x100
            if st.q_win_top <= 0x3000 then
                st.q_win_top = 0x3000
                ready = 1
            end
        end
        if st.q_win_bot <= 0x4000 then
            st.q_win_bot = st.q_win_bot + 0x200
            if st.q_win_bot >= 0x4000 then
                st.q_win_bot = 0x4000
                ready = ready + 1
            end
        end
        if st.fade ~= 0 then
            st.fade = st.q_fade >> 8
            st.q_fade = st.q_fade - 0x100
        else
            ready = ready + 1
        end
        st.bldcnt, st.winin = 0x00C2, 0x1137
        if ready == 3 then
            st.bldcnt, st.winin = 0x00F0, 0x3017
            st.fade, st.q_fade, st.cliff_timer = 0, 0, 0
            st.cliff_phase = "scroll_sky"
        end
    elseif phase == "scroll_sky" then
        if st.q_bg2_y < 0 then
            st.q_bg2_y = math.min(0, st.q_bg2_y + 0x200)
        end
        if st.fade <= 15 then
            st.q_fade = st.q_fade + 0x80
            st.fade = st.q_fade >> 8
        end
        st.cliff_timer = st.cliff_timer + 1
        if st.cliff_timer > 150 then
            st.cliff_timer = 0
            st.bldcnt, st.winin = 0x00D0, 0x3017
            st.fade, st.q_fade = 16, 0x1000
            st.cliff_phase = "rise_chars"
        end
    elseif phase == "rise_chars" then
        cliff_draw_frame(ctx, st, ox, oy)
        local arrived = false
        if st.q_frame_y >= 0x7000 then
            st.q_frame_y = st.q_frame_y - 0x180
            if st.q_frame_y <= 0x7000 then
                st.q_frame_y = 0x7000
                arrived = true
            end
        end
        if arrived then
            st.cliff_timer = st.cliff_timer + 1
            if st.cliff_timer > 60 then
                st.cliff_timer = 0
                st.cliff_phase = "label_in"
            end
        end
    elseif phase == "label_in" then
        cliff_draw_frame(ctx, st, ox, oy)
        cliff_draw_label(ctx, st, ox, oy)
        if st.fade ~= 0 then
            st.q_fade = st.q_fade - 0x100
            st.fade = st.q_fade >> 8
        else
            st.cliff_timer = st.cliff_timer + 1
            if st.cliff_timer > 60 then
                st.cliff_timer = 0
                st.q_fade = 0
                st.cliff_phase = "hold"
            end
        end
    elseif phase == "hold" then
        cliff_draw_frame(ctx, st, ox, oy)
        cliff_draw_label(ctx, st, ox, oy)
        st.cliff_timer = st.cliff_timer + 1
        if st.cliff_timer > 180 then
            st.cliff_timer = 0
            st.cliff_phase = "fade_out"
        end
    elseif phase == "fade_out" then
        cliff_draw_frame(ctx, st, ox, oy)
        cliff_draw_label(ctx, st, ox, oy)
        if st.fade < 16 then
            st.fade = st.q_fade >> 8
            st.q_fade = st.q_fade + 0x100
        else
            st.winin = 0x0017
            st.fade = 16
            st.cliff_phase = "close"
        end
    elseif phase == "close" then
        cliff_draw_frame(ctx, st, ox, oy)
        cliff_draw_label(ctx, st, ox, oy)
        local done = 0
        if st.q_win_top < 0x5000 then
            st.q_win_top = math.min(0x5000, st.q_win_top + 0x100)
        end
        if st.q_win_top >= 0x5000 then done = done + 1 end
        if st.q_win_bot > 0 then
            st.q_win_bot = math.max(0, st.q_win_bot - 0x200)
        end
        if st.q_win_bot <= 0 then done = done + 1 end
        if done == 2 then
            st.cliff_timer = 0
            st.cliff_phase = "wait_end"
        end
    elseif phase == "wait_end" then
        st.cliff_timer = st.cliff_timer + 1
        if st.cliff_timer >= 180 then
            finish_to_hints_or_title(ctx, st)
            return
        end
    end

    -- The GBA band is WIN0V = (top, bottom); while top > bottom the band is still shut.
    local top = st.q_win_top >> 8
    local bot = st.q_win_bot >> 8
    if bot < top then bot = top end
    ctx:set_win(0, ox, ox + 240, oy + top, oy + bot, st.winin, 0x0000)
    ctx:set_win(1, ox, ox + 240, oy, oy + 160)
    ctx:set_blend(st.bldcnt, 0x001F, st.fade)
    ctx:bg_scroll(1, (-ox) % 256, (-oy) % 256)
    ctx:bg_scroll(2, (-ox) % 512, ((st.q_bg2_y >> 8) - oy) % 256)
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
            if params.credits_id ~= nil then credits_id = params.credits_id end
            if type(params.next_screen) == "string" and params.next_screen ~= "" then
                next_screen = params.next_screen
            end
        end

        local vw, vh = 240, 160
        if ctx.viewport then vw, vh = ctx:viewport() end

        local kind, slides
        if mode == 0 then
            kind = "true_aftermath"
            slides = TRUE_AFTERMATH_SLIDES
        elseif mode >= 1 and mode <= 6 then
            kind = "cg_slideshow"
            slides = {}
            for i = mode, 6 do slides[#slides + 1] = CG_SLIDES[i] end
        elseif mode >= 11 and mode <= 19 then
            kind = "epilogue"
        else
            kind = "cliffhanger"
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
            fade_y = 16,
            pan_x = 0,
            pan_hold = 0,
            shutter_active = false,
            shutter_y = 160,
            shutter_idx = 1,
            -- Epilogue fields:
            ep_phase = "wait_black",
            ep_timer = 0,
            ep_pose = 0,
            cream_x = -100,
            gemerl_x = -50,
            -- Cliffhanger fields (CreditsEndScreenState, Q8 fixed point):
            cliff_phase = "open",
            cliff_timer = 0,
            language = 1,
            q_win_top = 0x4000,
            q_win_bot = 0x2000,
            q_bg2_y = -100 * 256,
            q_frame_y = 160 * 256,
            q_fade = 0x1000,
            fade = 16,
            bldcnt = 0x00C2,
            winin = 0x1137,
            total_frame = 0,
            skip_all = false,
            vw = vw,
            vh = vh,
            done = false,
        }

        if kind == "true_aftermath" then
            if ctx.stop_all_audio then ctx:stop_all_audio() end
            ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
            load_slide(ctx, slides[1])
        elseif kind == "cg_slideshow" then
            ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
            load_slide(ctx, slides[1])
            if current_music() ~= "mus.ending_a_copy" then
                play_music("mus.ending_a", true)
            end
        elseif kind == "epilogue" then
            ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
            ctx:bg_clear_tilemap(0, 0, 0x40)
            if ctx.set_bg_color then ctx:set_bg_color(0, 0) end
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
            -- No music starts here on the GBA: the ending track is still playing unless the
            -- credits were skipped, which fades it out.
        elseif kind == "cliffhanger" then
            local lang = (sa3 and sa3.save and tonumber(sa3.save.language)) or 1
            if lang < 0 or lang > 5 then lang = 1 end
            ctx.state.language = lang
            if ctx.stop_all_audio then ctx:stop_all_audio() end
            ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON)
            for bg = 0, 3 do ctx:bg_clear_tilemap(bg, 0, 0x40) end
            ctx:set_bgcnt(2, BGCNT_CLIFF_BG2)
            ctx:bg_load_tilemap(2, TM_CLIFF_EG, 0x8000, 0xC000, 6, 32, 32)
            ctx:set_bgcnt(1, BGCNT_CLIFF_BG1)
            ctx:bg_load_tilemap(1, TM_CLIFF_SKY, 0x0000, 0x3000, 5, 32, 32)
            if ctx.set_bg_color then ctx:set_bg_color(0, 0) end
            ctx:set_blend(0x00C2, 0x001F, 16)
            play_music("mus.message", true)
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

        if st.kind == "true_aftermath" or st.kind == "cg_slideshow" then
            update_slideshow(ctx, st, ox, oy)
        elseif st.kind == "epilogue" then
            update_true_epilogue(ctx, st, ox, oy)
        elseif st.kind == "cliffhanger" then
            update_cliffhanger(ctx, st, ox, oy)
        end

        st.total_frame = st.total_frame + 1
    end,

    destroy = function(ctx)
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
