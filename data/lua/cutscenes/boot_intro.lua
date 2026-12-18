-- Vanilla Boot Intro cutscene (cutscenes/boot_intro.lua, id "boot_intro").
-- 1:1 Lua port of src/game/sa3/cutscenes/opening.c (CreateGameIntroState).
-- Runs unconditionally for vanilla and mods alike; showcases enabled playable
-- characters dynamically via cs:opening_roster().

local BGM_INTRO = 0

local TM_EGGMAN_FRAME  = 299
local TM_EGGMAN_BG     = 300
local TM_EMERALD_FG    = 301
local TM_EMERALD_BG    = 302
local TM_WHITE_CURTAIN = 303
local TM_CHAOS_FLASH   = 304
local TM_HORIZON_GLOW  = 423
local TM_ROAD_AFFINE   = 424
local TM_LOGO_SEGA     = 425
local TM_LOGO_SONICTM  = 426

local BG_FLAG_AFFINE = 4
local BG_FLAG_NO_PAL = 0x10

-- sTileInfoOpeningEggman (nametag + hand/button animation frames)
local EGGMAN_NAMETAG = { 1465, 5 }
local EGGMAN_HAND_UP = { { 1466, 0 }, { 1466, 1 } }
local EGGMAN_HAND_DN = { { 1466, 2 }, { 1466, 3 } }

local function win0v_range(top_q, height_q)
    local top = top_q // 256
    local bot = top + (height_q // 256)
    return ((top & 0xFFFF) << 16) | (bot & 0xFFFF)
end

-- Opening170: 3D HBlank perspective road with Sonic & Tails running.
-- Handles states 0..5 identically to opening.c (CreateGameIntroState).
local function run_road_scene(cs, state, roster)
    cs:set_native_viewport(true)
    local unk7 = (state == 1 or state == 2) and 0 or 1
    cs:set_stage_unk7(unk7)
    cs:set_blend(0xFF, 0, 0x10)
    cs:skip_allowed(false)
    cs:wait(1)

    -- Task_170_GameIntroInit
    cs:set_dispcnt(0x0042) -- DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_2
    cs:set_bgcnt(0, 0x1F0C) -- SCREENBASE(31) | CHARBASE(3) | TXT256x256 | 16COLOR | PRIORITY(0)
    cs:set_bgcnt(1, 0x1708) -- SCREENBASE(23) | CHARBASE(2) | TXT256x256 | 16COLOR | PRIORITY(0)
    cs:set_bgcnt(2, 0x6B81) -- SCREENBASE(11) | CHARBASE(0) | AFF256x256 | WRAP | 256COLOR | PRIORITY(1)
    cs:bg_scroll(0, 0, 0)
    cs:bg_scroll(1, 16, 116)
    cs:bg_scroll(2, 0, 0)
    cs:bg_scroll(3, 0, 0)

    cs:bg_load_tilemap(2, TM_ROAD_AFFINE, 0x0000, 11 * 0x800, BG_FLAG_AFFINE | 2)
    if state == 3 or state == 5 then
        cs:bg_load_tilemap(1, TM_HORIZON_GLOW, 0x8000, 23 * 0x800, BG_FLAG_NO_PAL | 1)
    end
    if state == 1 or state == 2 then
        local logo_tm = (state == 1) and TM_LOGO_SEGA or TM_LOGO_SONICTM
        cs:bg_load_tilemap(0, logo_tm, 0xC000, 31 * 0x800, 0)
    end

    local spr0 = cs:gba_sprite(roster.leader_run_anim, roster.leader_run_variant, {
        x = 130, y = 140,
        oam_flags = 17 << 6,
        frame_flags = 0x1020,
        colors_group = "opening", colors_row = 0,
    })
    local spr28 = cs:gba_sprite(roster.partner_run_anim, roster.partner_run_variant, {
        x = 100, y = 140,
        oam_flags = 16 << 6,
        frame_flags = 0x1021,
        colors_group = "opening", colors_row = 1,
    })

    local tf50_x, tf50_y, tf50_sx, tf50_sy = 130, 140, -224, 224
    local tf5C_x, tf5C_y, tf5C_sx, tf5C_sy = 100, 140, -256, 256

    cs:init_hblank_road()
    for i = 0, 15 do
        cs:set_bg_color(0x50 + i, 0)
    end
    cs:set_blend(0x1D42, 0x1010, 0)

    local unk134 = -240
    local unk136 = 0x8C
    local unk138 = 0
    local unk13A = 0
    local unk13C = 0
    local unk13E = 0
    local unk140 = 0
    local unk142 = -48
    local unk14C = 0
    local pal = {}
    for i = 0, 15 do pal[i] = 0 end

    local function draw_runners()
        spr0:update()
        spr0:transform(0, tf50_sx, tf50_sy, tf50_x, tf50_y)
        spr0:display()
        spr28:update()
        spr28:transform(0, tf5C_sx, tf5C_sy, tf5C_x, tf5C_y)
        spr28:display()
    end

    local function step_road()
        unk138 = (unk138 + unk140) & 0xFFF
        unk13A = (unk13A + unk142) & 0x7FF
        cs:update_hblank_road(unk136, unk134, unk138, unk13A)
    end

    local function update_horizon_runners(param0)
        if param0 < 256 then
            local r0 = ((param0 + 32) // 16) - 4
            tf50_y = unk136 - r0
            local r1 = (param0 // 16) - 4
            tf5C_y = unk136 - r1

            local half = param0 // 2
            local sum = half + param0
            tf50_x = half + 0x82 + param0
            spr0:set_pos(tf50_x, tf50_y)
            local s0 = 0xE0 - sum
            if s0 > 0 then
                tf50_sx = -s0
                tf50_sy = s0
            end

            local x2 = (param0 * 2) - ((param0 // 4) - 100)
            tf5C_x = x2
            spr28:set_pos(tf5C_x, tf5C_y)
            local s1 = 0x100 - sum
            if s1 > 0 then
                tf5C_sx = -s1
                tf5C_sy = s1
            end
        end
    end

    if state == 1 then
        cs:stop_all_audio()
        cs:play_m4a(BGM_INTRO)
        unk13C = 10
    elseif state == 2 then
        unk13C = 10
    end

    local can_skip_finale = (state == 3)
    if state == 3 or state == 5 then
        cs:skip_allowed(can_skip_finale)
    end
    cs:wait(1)

    if state == 3 or state == 5 then
        -- OpeningRun_TaskWaitStart
        while true do
            cs:set_dispcnt(0x1641)
            update_horizon_runners(unk13E)
            cs:apply_road_palette(0)
            draw_runners()
            step_road()
            if unk13C > 0 then
                unk13C = unk13C - 1
                cs:wait(1)
            else
                unk13C = 0
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskPaletteRamp
        while true do
            update_horizon_runners(unk13E // 2)
            cs:apply_road_palette(unk13C // 8)
            draw_runners()
            step_road()
            unk13C = unk13C + 1
            if unk13C <= 0x3F then
                if unk13C > 0x20 then
                    unk13E = (unk13E + 1) & 0xFFFF
                end
                cs:wait(1)
            else
                unk13E = (unk13E + 1) & 0xFFFF
                cs:apply_road_palette(7)
                cs:wait(1)
                break
            end
        end

        -- OpeningRun_TaskRunAndFadeOut
        while true do
            unk14C = (unk14C + 1) & 0xFF
            update_horizon_runners(unk13E // 2)
            unk13C = unk13C + 1
            unk13E = unk13E + 1
            if unk14C == 0 then
                for i = 0, 15 do pal[i] = 0 end
            end
            for i = 0, 15 do
                if unk14C > i * 4 then
                    local chan = unk14C - i * 4
                    pal[i] = (chan > 31) and 31 or chan
                end
            end
            for i = 0, 15 do
                local c = pal[i] & 31
                cs:set_bg_color(0x50 + i, c | (c << 5) | (c << 10))
            end
            draw_runners()
            step_road()
            if unk14C == 0x95 then
                cs:fade_m4a(5)
            end
            if unk14C > 0x9F then
                cs:skip_allowed(false)
                cs:set_blend(0xBF, 0, 0x10)
                cs:clear_hblank()
                cs:wait(1) -- OpeningRun_TaskExit
                cs:set_native_viewport(false)
                return
            end
            cs:wait(1)
        end
    else
        -- OpeningRun_TaskWaitBeforeBlend
        while true do
            cs:set_dispcnt(0x1441)
            cs:set_blend(0, 0, 0)
            unk13C = unk13C - 1
            draw_runners()
            step_road()
            if unk13C <= 0 then
                unk13C = 150
                if (state ~= 0 and state <= 3) or state == 5 then
                    cs:set_dispcnt(0x1541)
                end
                cs:set_blend(0x3F41, 0x1000, 0)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskCrossfade
        while true do
            unk13C = unk13C - 1
            if unk13C > 0x8D then
                local r0 = (0x96 - unk13C) * 2
                cs:set_blend(nil, ((0x10 - r0) << 8) | r0, nil)
            elseif unk13C <= 8 then
                local r2 = unk13C * 2
                cs:set_blend(nil, ((0x10 - r2) << 8) | r2, nil)
            else
                cs:set_blend(nil, 0x10, nil)
            end
            draw_runners()
            step_road()
            if unk13C <= 0 then
                if state == 1 then
                    unk13C = 10
                elseif state == 2 then
                    unk13C = 0x78
                    unk7 = 1
                    cs:set_stage_unk7(1)
                    cs:skip_allowed(true)
                elseif state ~= 0 then
                    unk13C = 1
                end
                cs:set_dispcnt(0x1441)
                cs:wait(1)
                break
            end
            cs:wait(1)
        end

        -- OpeningRun_TaskSpawnNextScene
        while true do
            unk13C = unk13C - 1
            if unk13C > 0 then
                draw_runners()
                step_road()
                cs:wait(1)
            else
                cs:skip_allowed(false)
                cs:set_blend(0xFF, 0, 0x10)
                cs:clear_hblank()
                cs:set_native_viewport(false)
                return
            end
        end
    end
end

-- OpeningA0: Chaos Emerald horizontal parallax reveal (CreateOpeningStrcA0).
local function run_emerald_scroll(cs)
    cs:set_dispcnt(0x1040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0C81)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EMERALD_BG, 0x0000, 12 * 0x800, BG_FLAG_AFFINE | 1)

    cs:set_dispcnt(cs:get_dispcnt() | 0x400)
    cs:set_bgcnt(2, 0x5888)
    cs:bg_scroll(2, 0, 0)
    cs:bg_load_tilemap(2, TM_EMERALD_FG, 0x8000, 24 * 0x800, BG_FLAG_AFFINE | 2)

    cs:set_bg_color(0, 0)
    cs:wait(1)

    local unk14 = 0x3000
    local unkC  = 0x4000
    local unk18 = 0
    local unk1C = 0
    local unk1  = 2
    local unk4  = 0

    -- OpeningPan_TaskInit
    cs:set_blend(0x3FFF, 0x1F, 0x10)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x3117)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk14, unkC))
    cs:wait(1)

    -- OpeningPan_TaskScroll
    while true do
        local done = false
        if unk4 > 4 then
            if unk18 <= 0x4FFF then
                unk18 = unk18 + (unk1 << 8)
                if unk18 > 0x4FFF then
                    unk18 = 0x5000
                    done = true
                end
            end
        else
            unk4 = unk4 + 1
            if unk4 > 4 and unk18 <= 0x4FFF then
                unk18 = unk18 + (unk1 << 8)
                if unk18 > 0x4FFF then
                    unk18 = 0x5000
                    done = true
                end
            end
        end
        cs:set_win_reg(2, win0v_range(unk14, unkC))
        cs:bg_scroll(2, unk18 // 256, unk1C // 256)
        if done then
            return
        end
        cs:wait(1)
    end
end

-- Opening94_B: Playable character showcase (CreateOpeningStrc94_B).
local function run_character_showcase(cs, roster)
    local playable = roster.playable
    local pos = 1
    local entry = playable[pos]

    local unk14 = 0x5000
    local unkC  = 0
    local unk18 = -0x7800
    local unk20 = 0x12C00
    local unk24 = 0x5000
    local unk1C = 0x5000
    local unk0  = 4
    local unk3  = 1
    local unk1  = 0x19
    local tag_index = entry.tag_index

    cs:set_dispcnt(0x1040)
    local name_spr = cs:gba_sprite(entry.name_anim, entry.name_variant, {
        x = unk20 // 256, y = unk24 // 256,
        oam_flags = 0x280,
        colors_group = "opening", colors_row = 0,
        update = true,
    })

    cs:set_dispcnt(cs:get_dispcnt() | 0x100)
    cs:set_bgcnt(0, 0x5888)
    cs:bg_scroll(0, 0, 0x6E)
    cs:bg_load_tilemap(0, TM_WHITE_CURTAIN, 0x8000, 24 * 0x800, BG_FLAG_AFFINE)
    cs:set_bg_color(0, 0xFFFF)
    cs:bg_clear_tilemap(0, 0, 0, 0, 0xFF, 0x40)
    cs:set_win_reg(2, win0v_range(unk14, unkC))
    cs:wait(1)

    -- OpeningCast_TaskOpenWindow (open letterbox curtain & spawn big portrait)
    local started = false
    while true do
        local reached = 0
        if not started then
            cs:set_blend(0x3FFF, nil, 0x10)
            cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x1011)
            cs:set_win_reg(5, 0)
            started = true
            cs:portrait_spawn(tag_index, unk1, unk18, unk1C)
        end
        if unk14 >= 0x4000 then
            unk14 = unk14 - 0x100
            if unk14 <= 0x4000 then
                unk14 = 0x4000
                reached = reached + 1
            end
        end
        if unkC <= 0x2000 then
            unkC = unkC + 0x200
            if unkC >= 0x2000 then
                unkC = 0x2000
                reached = reached + 1
            end
        end
        cs:set_win_reg(2, win0v_range(unk14, unkC))
        if reached == 2 then
            cs:set_blend(0x3FFF, 0, 0x10)
            cs:set_win_reg(4, 0x1011)
            cs:skip_allowed(true)
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    -- Showcase each playable character
    while true do
        -- OpeningCast_TaskEnter
        local unk4 = 0
        while true do
            name_spr:set_pos(unk20 // 256, unk24 // 256)
            name_spr:display()
            cs:set_win_reg(2, win0v_range(unk14, unkC))
            if unk4 > 0xE then
                if unk3 > 0 then
                    if unk18 <= 0x9600 then
                        unk18 = unk18 + (unk0 << 9)
                        if unk18 >= 0x9600 then unk18 = 0x9600 end
                    end
                else
                    if unk18 >= 0x5A00 then
                        unk18 = unk18 - (unk0 << 9)
                        if unk18 <= 0x5A00 then unk18 = 0x5A00 end
                    end
                end
            end
            cs:portrait_update(tag_index, unk1, unk18, unk1C)
            if unk4 > 0x2C then
                cs:wait(1)
                break
            end
            unk4 = unk4 + 1
            cs:wait(1)
        end

        -- OpeningCast_TaskHold
        unk4 = 0
        while true do
            name_spr:set_pos(unk20 // 256, unk24 // 256)
            name_spr:display()

            local name_arrived = false
            if unk3 > 0 then
                if unk20 >= 0xA00 then
                    unk20 = unk20 - (unk0 << 11)
                    if unk20 <= 0xA00 then
                        unk20 = 0xA00
                        name_arrived = true
                    end
                end
            else
                if unk20 <= 0xE600 then
                    unk20 = unk20 + (unk0 << 11)
                    if unk20 >= 0xE600 then
                        unk20 = 0xE600
                        name_arrived = true
                    end
                end
            end
            if name_arrived then
                unk1 = 0x1B
            end

            if unk3 > 0 then
                if unk18 <= 0xF000 then
                    unk18 = unk18 + (unk0 << 5)
                    if unk18 >= 0xF000 then unk18 = 0xF000 end
                end
            else
                if unk18 >= 0x100 then
                    unk18 = unk18 - (unk0 << 5)
                    if unk18 <= 0x100 then unk18 = 0x100 end
                end
            end
            cs:portrait_update(tag_index, unk1, unk18, unk1C)

            if unk4 > 0x77 then
                cs:skip_allowed(false)
                cs:wait(1)
                break
            end
            unk4 = unk4 + 1
            cs:wait(1)
        end

        -- OpeningCast_TaskNextCharacter
        unk18 = 0x13600
        unk1 = 0x1D
        pos = pos + 1
        if pos > #playable then
            cs:portrait_update(tag_index, unk1, unk18, unk1C)
            cs:set_blend(0xA0, nil, 0x10)
            cs:set_win_reg(4, 0x3000)
            cs:set_win_reg(5, 0)
            cs:set_bg_color(0, 0)
            cs:wait(1)
            break
        else
            entry = playable[pos]
            tag_index = entry.tag_index
            unk1 = 0x19
            unk3 = (unk3 > 0) and -1 or 1
            if unk3 > 0 then
                unk18 = -0x7800
                unk20 = 0x12C00
            else
                unk18 = 0x16800
                unk20 = -0x3C00
            end
            cs:portrait_update(tag_index, unk1, unk18, unk1C)
            name_spr:set_anim(entry.name_anim, entry.name_variant)
            name_spr:update()
            cs:skip_allowed(true)
            cs:wait(1)
        end
    end

    -- OpeningCast_TaskFinish
    local unk4 = 0
    while true do
        cs:set_blend(0xA0, nil, 0x10)
        cs:set_win_reg(4, 0x3000)
        cs:set_win_reg(5, 0)
        cs:clear_bg_pal01()
        if unk4 > 2 then
            return
        end
        unk4 = unk4 + 1
        cs:wait(1)
    end
end

-- OpeningEggman: Dr. Eggman reveal & Chaos Control button press (CreateIntroEggmanCutscene).
local function run_eggman_scene(cs, init_arg0)
    local skippable = (init_arg0 == 0)
    local unk10 = 0x4000
    local unk8  = 0x2000
    local bg2_sx = 0
    local bg2_sy = -0x6400
    local unk24 = 0xE600
    local unk28 = 0x8200
    local unk1C = 0xB400
    local unk20 = 0xA000
    local unk1  = 1
    local unk4  = 0
    local unk2  = 0

    cs:set_dispcnt(0x7140)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x400)
    cs:set_bgcnt(2, 0x5888)
    cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
    cs:bg_load_tilemap(2, TM_EGGMAN_BG, 0x8000, 24 * 0x800, BG_FLAG_AFFINE | 2)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0681)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EGGMAN_FRAME, 0x0000, 6 * 0x800, BG_FLAG_AFFINE | 1)

    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:set_bg_color(0, (init_arg0 ~= 0) and 0 or 0xFFFF)
    cs:wait(1)

    local spr_nametag, hand_up, hand_dn
    local bld_y = 0x10

    -- OpeningEggman_TaskOpenWindow
    local started = false
    while true do
        local reached = 0
        if not started then
            cs:set_blend(0xC2, nil, 0x10)
            bld_y = 0x10
            cs:set_dispcnt((cs:get_dispcnt() | 0x6000) & 0xFEFF)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x1137)
            cs:set_win_reg(5, 0)
            unk4 = 0x1000
            started = true

            spr_nametag = cs:gba_sprite(EGGMAN_NAMETAG[1], EGGMAN_NAMETAG[2], {
                x = unk24 // 256, y = unk28 // 256,
                oam_flags = 0, colors_group = "opening", colors_row = 0, update = true,
            })
            hand_up = {
                cs:gba_sprite(EGGMAN_HAND_UP[1][1], EGGMAN_HAND_UP[1][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_UP[2][1], EGGMAN_HAND_UP[2][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
            hand_dn = {
                cs:gba_sprite(EGGMAN_HAND_DN[1][1], EGGMAN_HAND_DN[1][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
                cs:gba_sprite(EGGMAN_HAND_DN[2][1], EGGMAN_HAND_DN[2][2], {
                    x = unk1C // 256, y = unk20 // 256,
                    oam_flags = 0x40, colors_group = "opening", colors_row = 0, update = true,
                }),
            }
        end
        if unk10 >= 0x3000 then
            unk10 = unk10 - 0x100
            if unk10 <= 0x3000 then
                unk10 = 0x3000
                reached = reached + 1
            end
        end
        if unk8 <= 0x4000 then
            unk8 = unk8 + 0x200
            if unk8 >= 0x4000 then
                unk8 = 0x4000
                reached = reached + 1
            end
        end
        if bld_y ~= 0 then
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            unk4 = (unk4 - 0x100) & 0xFFFF
        else
            reached = reached + 1
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if reached == 3 then
            cs:set_blend(0xF0, 0x1F, 0)
            bld_y = 0
            cs:set_win_reg(4, 0x3017)
            unk4 = 0
            cs:skip_allowed(skippable)
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    -- OpeningEggman_TaskScrollBackdrop
    while true do
        if bg2_sy < 0 then
            bg2_sy = bg2_sy + (unk1 << 8)
            if bg2_sy >= 0 then bg2_sy = 0 end
        end
        if bld_y < 0x10 then
            unk4 = (unk4 + 0x80) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
        else
            cs:set_bg_color(0, 0)
        end
        unk2 = unk2 + 1
        if unk2 > 150 then
            unk4 = 0x1000
            unk2 = 0
            cs:set_blend(0xD0, 0x1F, 0x10)
            bld_y = 0x10
            cs:set_win_reg(4, 0x3017)
            cs:set_bg_color(0, 0)
            cs:wait(1)
            break
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskShowNameTag
    while true do
        if init_arg0 == 0 then
            spr_nametag:set_pos(unk24 // 256, unk28 // 256)
            spr_nametag:display()
        end
        if bld_y == 0 then
            unk2 = unk2 + 1
            if unk2 > 60 then
                unk2 = 0
                unk4 = 0
                cs:wait(1)
                break
            end
        else
            unk4 = (unk4 - 0x100) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskFadeOut
    while true do
        if init_arg0 == 0 then
            spr_nametag:set_pos(unk24 // 256, unk28 // 256)
            spr_nametag:display()
        end
        if bld_y >= 0x10 then
            bld_y = 0x10
            cs:set_blend(nil, nil, 0x10)
            cs:set_win_reg(4, 0x2017)
            unk2 = 0
            cs:wait(1)
            break
        end
        unk4 = (unk4 + 0x100) & 0xFFFF
        bld_y = unk4 >> 8
        cs:set_blend(nil, nil, bld_y)
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskRaiseHand
    while true do
        local hx, hy = unk1C // 256, unk20 // 256
        hand_up[1]:set_pos(hx, hy); hand_up[1]:display()
        hand_up[2]:set_pos(hx, hy); hand_up[2]:display()

        local hand_done = false
        if unk20 >= 0x7000 then
            unk20 = unk20 - 0x80 - (unk1 << 7)
            if unk20 <= 0x7000 then
                unk20 = 0x7000
                hand_done = true
            end
        end
        if hand_done then
            unk2 = unk2 + 1
            if unk2 > 60 then
                unk2 = 0
                cs:wait(1)
                break
            end
        end
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end

    -- OpeningEggman_TaskPressButton
    while true do
        local hx, hy = unk1C // 256, unk20 // 256
        hand_dn[1]:set_pos(hx, hy); hand_dn[1]:display()
        hand_dn[2]:set_pos(hx, hy); hand_dn[2]:display()
        if unk2 > 0x13 then
            cs:skip_allowed(false)
            return
        end
        unk2 = unk2 + 1
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        cs:bg_scroll(2, bg2_sx // 256, bg2_sy // 256)
        cs:wait(1)
    end
end

-- Opening94_A: Chaos Control light flash (CreateOpeningStrc94_A).
local function run_chaos_flash(cs, param0)
    local skippable = (param0 == 0)
    local unk10 = 0x3000
    local unk8  = 0x4000
    local unk2  = 0

    cs:set_dispcnt(0x1040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x200)
    cs:set_bgcnt(1, 0x0D81)
    cs:bg_scroll(1, 0, 0)
    cs:bg_load_tilemap(1, TM_EMERALD_BG, 0x0000, 13 * 0x800, BG_FLAG_AFFINE | 1)
    cs:set_bg_color(0, 0)
    cs:wait(1)

    -- OpeningBackdrop_TaskInit
    cs:set_blend(0x3FFF, 0x1F, 0x10)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x3117)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:skip_allowed(skippable)
    cs:wait(1)

    -- OpeningBackdrop_TaskReveal
    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        unk2 = unk2 + 1
        if unk2 == 4 then
            cs:set_dispcnt(cs:get_dispcnt() | 0x400)
        end
        if unk2 == 5 then
            cs:set_bgcnt(2, 0x5D88)
            cs:bg_scroll(2, 0, 0)
            cs:bg_load_tilemap(2, TM_CHAOS_FLASH, 0x8000, 29 * 0x800, 6)
        end
        if unk2 > 0xA then
            cs:skip_allowed(false)
            cs:wait(1)
            break
        end
        cs:wait(1)
    end

    -- OpeningBackdrop_TaskFadeOut
    local unk4 = 0
    local bld_y = 0
    local started = false
    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if not started then
            cs:set_blend(0x3FBF, nil, 0)
            cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
            cs:set_win_reg(0, 0xFF)
            cs:set_win_reg(1, 0xFF)
            cs:set_win_reg(3, 0xFF)
            cs:set_win_reg(4, 0x24)
            cs:set_win_reg(5, 0)
            unk4 = 0
            bld_y = 0
            started = true
        end
        if bld_y <= 0xE then
            unk4 = (unk4 + 0x30) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            cs:wait(1)
        else
            return
        end
    end
end

-- Opening54: Whiteout curtain before final road run (CreateOpeningStrc54).
local function run_whiteout_curtain(cs, param0)
    local skippable = (param0 == 0)
    local unk10 = 0x3000
    local unk8  = 0x4000

    cs:set_dispcnt(0x7040)
    cs:zero_bg_char_tile0(0)
    cs:bg_clear_tilemap(1, 0, 0, 0, 0xFF, 0x40)
    cs:bg_clear_tilemap(2, 0, 0, 0, 0xFF, 0x40)

    cs:set_dispcnt(cs:get_dispcnt() | 0x100)
    cs:set_bgcnt(0, 0x5888)
    cs:bg_scroll(0, 0, 0)
    cs:bg_load_tilemap(0, TM_WHITE_CURTAIN, 0x8000, 24 * 0x800, 4)
    cs:set_bg_color(0, 0)
    cs:wait(1)

    -- OpeningCard_TaskInit
    cs:set_blend(0x3FBF, nil, 0)
    cs:set_dispcnt(cs:get_dispcnt() | 0x6000)
    cs:set_win_reg(0, 0xFF)
    cs:set_win_reg(1, 0xFF)
    cs:set_win_reg(3, 0xFF)
    cs:set_win_reg(4, 0x21)
    cs:set_win_reg(5, 0)
    cs:set_win_reg(2, win0v_range(unk10, unk8))
    cs:skip_allowed(skippable)
    cs:wait(1)

    -- OpeningCard_TaskFadeToRun
    local unk4 = 0
    local bld_y = 0
    while true do
        cs:set_win_reg(2, win0v_range(unk10, unk8))
        if bld_y <= 0xE then
            unk4 = (unk4 + 0x30) & 0xFFFF
            bld_y = unk4 >> 8
            cs:set_blend(nil, nil, bld_y)
            cs:wait(1)
        else
            cs:skip_allowed(false)
            return
        end
    end
end

return {
    skippable = false,

    run = function(cs, opts)
        local start_state = (type(opts) == "table" and tonumber(opts.state)) or 1
        local roster = cs:opening_roster()

        if start_state == 0 or start_state == 4 or start_state == 5 then
            -- New-game visual sequence (CreateGameIntroState(0/4/5))
            if start_state == 0 then
                run_road_scene(cs, 0, roster)
                run_emerald_scroll(cs)
            end
            if start_state == 0 or start_state == 4 then
                run_road_scene(cs, 4, roster)
                run_eggman_scene(cs, 1)
                run_chaos_flash(cs, 1)
                run_whiteout_curtain(cs, 1)
            end
            run_road_scene(cs, 5, roster)
        else
            -- Standard boot intro sequence (CreateGameIntroState(1/2/3))
            if start_state == 1 then
                run_road_scene(cs, 1, roster)
                run_emerald_scroll(cs)
            end
            if start_state == 1 or start_state == 2 then
                run_road_scene(cs, 2, roster)
                run_character_showcase(cs, roster)
                run_eggman_scene(cs, 0)
                run_chaos_flash(cs, 0)
                run_whiteout_curtain(cs, 0)
            end
            run_road_scene(cs, 3, roster)
        end
    end,

    on_skip = function(cs, opts)
        cs:clear_hblank()
        cs:portrait_close()
        cs:set_native_viewport(false)
    end,
}
