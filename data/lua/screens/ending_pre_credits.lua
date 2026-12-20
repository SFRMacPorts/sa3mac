-- Vanilla Sonic Advance 3 Pre-Credits Cutscene (screens/ending_pre_credits.lua).
-- Full-Lua port of CreditsPreCutscene_Create(u8 param0) from 048cca61:credits_sequence.c.
--
-- Modes:
--   mode == 0 : Normal Ending pre-credits (Altar gathering, unselected cast arrival,
--               Master Emerald pillar rise, lightning & WIN0/WIN1 altar crack + palette swap,
--               camera pan, orbiting sparkles, Tornado camera flash -> TM_307/TM_308 photo -> credits(0)).
--   mode ~= 0 : True Ending pre-credits (Damaged/transformed Altar, Sonic & Tails + unselected cast,
--               sparkles, Tornado flyby & cast departure, Knuckles descending with Master Emerald ->
--               ending_sequence(mode = 1, TM_313..318)).

local DISPCNT_MODE_0 = 0x0000
local DISPCNT_OBJ_1D = 0x0040
local DISPCNT_BG0_ON = 0x0100
local DISPCNT_BG1_ON = 0x0200
local DISPCNT_OBJ_ON = 0x1000
local DISPCNT_WIN0_ON = 0x2000
local DISPCNT_WIN1_ON = 0x4000

local BGCNT_SKY   = 0x8D07 -- TXT256x512 | SCREENBASE(13) | CHARBASE(1) | PRIORITY(3)
local BGCNT_ALTAR = 0x4501 -- TXT512x256 | SCREENBASE(5)  | CHARBASE(0) | PRIORITY(1)
local BGCNT_PHOTO = 0x1681 -- SCREENBASE(22) | CHARBASE(0) | 256COLOR | PRIORITY(1)

local TILEMAP_MASTER_EMERALD_ALTAR = 305
local TM_ALTAR_EMERALD_BG          = 306
local TM_PHOTO_COLOR               = 307
local TM_PHOTO_SEPIA               = 308

local BLDCNT_NONE        = 0x0000
local BLDCNT_ALPHA_BG1   = 0x2042 -- BLDCNT_TGT1_BG1 | BLDCNT_TGT2_BD | BLDCNT_EFFECT_BLEND
local BLDCNT_ALPHA_BEAM  = 0x3F7F
local BLDCNT_LIGHTEN_ALL = 0x3FBF -- LIGHTEN TGT1_ALL (except backdrop/obj masks)
local BLDCNT_DARKEN_ALL  = 0x3FFF -- DARKEN TGT1_ALL

-- Extracted GBA pose tables (kCreditsPlayerAnimSetSlot0..kCreditsPlayerAnimSetSlot5 & kCreditsRosterAnimsSonic..kCreditsRosterAnimsCheese).
-- Poses indices match GBA 0-based `param1` values:
--   0=idle, 1=walk0, 2=walk1, 3=walk2, 4=shock0, 5=shock1, 6=react0, 7=react1,
--   8=turn/wave0, 9=wave1, 10=run_fast, 11=run_alt, 12=run_alt2
local VANILLA_POSES = {
    sonic = {
        [0]  = { 0, 0 },
        [1]  = { 8, 0 },
        [2]  = { 8, 1 },
        [3]  = { 8, 2 },
        [4]  = { 1475, 0 },
        [5]  = { 1475, 1 },
        [6]  = { 1476, 0 },
        [7]  = { 1476, 1 },
        [8]  = { 10, 0 },
        [9]  = { 10, 1 },
        [10] = { 8, 5 },
    },
    tails = {
        [0]  = { 326, 0 },
        [1]  = { 334, 0 },
        [2]  = { 334, 1 },
        [3]  = { 334, 2 },
        [4]  = { 1477, 0 },
        [5]  = { 1477, 1 },
        [6]  = { 1478, 0 },
        [7]  = { 1478, 1 },
        [8]  = { 326, 0 },
        [9]  = { 326, 0 },
        [10] = { 334, 1 },
        [11] = { 334, 3 },
        [12] = { 334, 4 },
    },
    knuckles = {
        [0]  = { 489, 0 },
        [1]  = { 497, 0 },
        [2]  = { 497, 1 },
        [3]  = { 497, 2 },
        [4]  = { 1473, 0 },
        [5]  = { 1473, 1 },
        [6]  = { 1474, 0 },
        [7]  = { 1474, 1 },
        [8]  = { 489, 0 },
        [9]  = { 489, 0 },
        [10] = { 497, 1 },
        [11] = { 497, 1 },
        [12] = { 497, 1 },
        [13] = { 1493, 0 },
        [14] = { 1493, 1 },
    },
    cream = {
        [0]  = { 163, 0 },
        [1]  = { 171, 0 },
        [2]  = { 171, 1 },
        [3]  = { 171, 2 },
        [4]  = { 1469, 0 },
        [5]  = { 1469, 1 },
        [6]  = { 1470, 0 },
        [7]  = { 1470, 1 },
        [8]  = { 163, 0 },
        [9]  = { 163, 0 },
        [10] = { 171, 1 },
        [11] = { 171, 3 },
        [12] = { 171, 4 },
    },
    amy = {
        [0]  = { 652, 0 },
        [1]  = { 660, 0 },
        [2]  = { 660, 1 },
        [3]  = { 660, 2 },
        [4]  = { 1467, 0 },
        [5]  = { 1467, 1 },
        [6]  = { 1468, 0 },
        [7]  = { 1468, 1 },
        [8]  = { 652, 0 },
        [9]  = { 652, 0 },
        [10] = { 660, 1 },
        [11] = { 660, 3 },
        [12] = { 660, 4 },
    },
    cheese = {
        [0]  = { 815, 0 },
        [1]  = { 816, 0 },
        [2]  = { 816, 0 },
        [3]  = { 816, 0 },
        [4]  = { 1471, 0 },
        [5]  = { 1471, 1 },
        [6]  = { 1472, 0 },
        [7]  = { 1472, 1 },
        [8]  = { 815, 0 },
        [9]  = { 815, 0 },
        [10] = { 816, 0 },
        [11] = { 816, 0 },
        [12] = { 816, 0 },
    },
}

-- Unselected cast table uses slightly different pose numbering (kCreditsRosterAnimsSonic..kCreditsRosterAnimsCheese):
--   0=idle, 1=shock0, 2=shock1, 3=react0, 4=react1, 5=run0, 6=run1, 7=run2
local UNSEL_MAP = {
    [0] = 0,
    [1] = 4,
    [2] = 5,
    [3] = 6,
    [4] = 7,
    [5] = 10,
    [6] = 11,
    [7] = 12,
}

-- GBA Altar standing X slots by CharacterSelectOrderLUT (Sonic, Tails, Knuckles, Cream, Amy).
local CHAR_TO_LUT = { sonic = 0, tails = 1, knuckles = 2, cream = 3, amy = 4 }
local NORMAL_X = { [0] = 185, [1] = 142, [2] = 75, [3] = 24, [4] = 215 }
local TRUE_X   = { [0] = 110, [1] = 90,  [2] = -30, [3] = 140, [4] = 130 }

-- kCreditsPlayerAnimSequence, kCreditsTimelineDurations, kCreditsTimelineSteps
local NORMAL_POSE_SEQ  = { 0, 1, 2, 3, 3, 3, 2, 1, 0, 6, 7, 8, 9, 10, 11, 12 }
local NORMAL_DURATIONS = { 60, 30, 30, 0, 30, 0, 60 }

-- kCreditsBlendAlphaRamp (17 BLDALPHA 16-bit entries, packed low=EVA, high=EVB)
local ALTAR_ALPHA_RAMP = {
    0x001F, 0x010F, 0x020E, 0x030D, 0x040C, 0x050B, 0x060A, 0x0809,
    0x0908, 0x0A07, 0x0B06, 0x0B05, 0x0C04, 0x0D03, 0x0E02, 0x0F01, 0x1F00,
}

-- kCreditsAltarRowPattern: 33 emerald pillar segment indices (val > 3 means subtract 4 and flip_h)
local PILLAR_SEGS = {
    3, 2, 6, 7, 1, 5, 3, 7, 1, 0, 4, 5, 3, 7, 1, 0, 4, 5,
    3, 7, 1, 0, 4, 5, 3, 7, 1, 0, 4, 5, 7, 1, 5,
}

local FLASH_TIMINGS_1 = { 10, 20, 5, 30, 15, 5 }         -- kCreditsSpotlightFlashFrames
local FLASH_TIMINGS_2 = { 0, 10, 10, 30, 30, 60, 120, 120 } -- kCreditsSpotlightPulseFrames

-- kCreditsSpawnDelays & kCreditsSpawnPositions (14 orbiting sparkles)
local SPARKLE_INTERVALS = { 20, 30, 20, 10, 40, 60, 20, 50, 5, 30, 5, 10, 30, 15, 50 }
local SPARKLE_SPAWN = {
    { -30, -30 }, { -20, -20 }, { 260, -20 }, { 250, -10 }, {  70, -10 },
    { 180, -20 }, { 120,  -5 }, { 200, -35 }, { -20, -70 }, { 260, -60 },
    { 260, -60 }, {  80, -15 }, { 250, -15 }, { -10, -30 }, { -60, -30 },
}
local SPARKLE_TARGETS = {
    { 20, 30 }, { 180, 10 }, { 130, 40 }, { 90, 10 }, { 160, 50 },
    { 50, 70 }, { 100, 60 }, { 140, 75 }, { 150, 65 }, { 200, 70 },
    { 100, 50 }, { 200, 20 }, { 220, 30 }, { 170, 45 }, { 190, 60 },
}
local SPARKLE_AMPLITUDES = { 10, 20, 25, 30, 60, 50, 30, 40, 20, 70, 100, 40, 20, 80, 10 }
local SPARKLE_SPEEDS     = { 1, 4, 2, 2, 3, 4, 1, 1, 3, 2, 4, 2, 1, 3, 2 }

-- Departure hop sequence (kCreditsRunOffPhaseFrames & kCreditsRunOffSpeeds)
local DEPART_DUR = { 10, 10, 10, 10, 10, 10, 10 }
local DEPART_VEL = { 1, 1, 1, 2, 2, 2, 3 }

-- Cracked/darkened Altar BG palette (kCreditsRosterPalette, 256 u16 RGB555 colors packed as LE bytes)
local ALTAR_DARK_PAL_BYTES = {
    255,255,255,127,124,111,215,90,116,78,207,57,75,41,179,93,79,81,41,57,233,111,138,70,202,49,31,0,31,0,0,0,
    64,2,255,127,124,111,215,90,116,78,207,57,75,41,120,2,212,1,15,1,215,0,178,4,140,12,31,0,31,0,0,0,
    0,22,95,30,219,29,113,25,44,25,224,3,241,45,109,29,116,71,15,59,106,50,231,37,128,5,178,46,13,42,0,0,
    0,22,213,86,114,78,15,66,205,57,139,49,73,41,91,87,181,70,49,58,175,41,109,37,11,29,45,21,255,127,0,0,
    181,1,255,127,242,83,224,39,96,23,224,6,64,2,192,1,96,1,255,119,124,115,248,98,116,82,50,74,207,61,166,24,
    181,1,255,127,255,111,91,111,25,103,31,0,255,119,191,103,223,123,124,115,248,98,116,82,50,74,207,61,108,49,166,24,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    224,26,214,90,128,76,0,117,0,48,96,2,255,79,127,3,83,9,191,42,21,0,159,16,66,8,255,127,206,57,96,126,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,31,0,
    31,0,31,0,255,127,221,127,186,127,152,127,118,127,84,127,50,127,16,127,237,126,201,126,135,126,67,126,1,126,192,125,
    64,2,45,0,50,0,54,1,29,2,127,3,224,3,68,4,199,24,9,33,75,41,140,49,16,66,181,86,90,107,255,127,
    64,2,45,0,50,0,59,1,127,3,192,84,132,125,96,126,68,4,199,24,75,41,140,49,16,66,181,86,90,107,255,127,
}

local function apply_dark_altar_palette(ctx)
    if not ctx.set_bg_color then return end
    local count = math.min(256, #ALTAR_DARK_PAL_BYTES // 2)
    for i = 0, count - 1 do
        local c555 = ALTAR_DARK_PAL_BYTES[i * 2 + 1] + (ALTAR_DARK_PAL_BYTES[i * 2 + 2] << 8)
        ctx:set_bg_color(i, c555)
    end
end

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function unpack_anim_ref(ref, fallback_anim, fallback_var)
    if type(ref) == "string" and ref ~= "" then
        return ref, 0
    elseif type(ref) == "number" then
        return ref, 0
    elseif type(ref) == "table" then
        local a = ref[1] or ref.anim or ref.id
        local v = ref[2] or ref.variant or 0
        if a and a ~= false then
            return a, v
        end
    end
    return fallback_anim, fallback_var or 0
end

local function resolve_char_poses(char_id)
    local preset = VANILLA_POSES[char_id]
    if preset then return preset end
    local def = sa3 and sa3.characters and sa3.characters.get and sa3.characters.get(char_id)
    local anims = (type(def) == "table" and type(def.animations) == "table") and def.animations or nil
    if anims then
        local idle_a, idle_v = unpack_anim_ref(anims.idle, nil, 0)
        local look_a, look_v = unpack_anim_ref(anims.look_up or anims.await_input_a or anims.idle, idle_a, idle_v)
        local run_a, run_v   = unpack_anim_ref(anims.run or anims.idle, idle_a, idle_v)
        if idle_a then
            local p = {}
            for k = 0, 12 do
                if k == 0 or k == 8 or k == 9 then
                    p[k] = { idle_a, idle_v }
                elseif k >= 4 and k <= 7 then
                    p[k] = { look_a, look_v }
                else
                    p[k] = { run_a, run_v }
                end
            end
            return p
        end
    end
    return nil
end

-- The cutscene's effects all play on the GBA's third effect player, so starting one cuts off
-- whichever was sounding: this is what ends the looping rumble when the warp effect begins.
local SCENE_CUES = { "se.cutscene_flash", "se.cutscene_rumble", "se.cutscene_warp", "se.photo_camera" }

local function play_cue(cue)
    if not (sa3 and sa3.audio and sa3.audio.play) then return end
    if sa3.audio.stop then
        for _, other in ipairs(SCENE_CUES) do
            sa3.audio.stop(other)
        end
    end
    sa3.audio.play(cue)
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

local function build_cast(ctx, is_true)
    local leader_id, partner_id = "sonic", "tails"
    if not is_true and ctx.team_chars then
        local l, p = ctx:team_chars()
        if type(l) == "string" and l ~= "" then leader_id = l end
        if type(p) == "string" and p ~= "" then partner_id = p end
    end

    local cast = {}
    local seen = {}
    local pos_table = is_true and TRUE_X or NORMAL_X

    local function slot_x(id, idx)
        local lut = CHAR_TO_LUT[id]
        if lut ~= nil and pos_table[lut] ~= nil then
            return pos_table[lut]
        end
        -- Modded characters occupy unused slots cleanly.
        return is_true and (130 - idx * 14) or (40 + idx * 38)
    end

    local function make_actor(id, role, idx)
        local poses = resolve_char_poses(id)
        if not poses then return nil end
        local lut = CHAR_TO_LUT[id]
        return {
            id = id,
            role = role,
            lut = lut,
            poses = poses,
            target_x = slot_x(id, idx),
            x = (role == "leader") and 100 or ((role == "partner") and 132 or (slot_x(id, idx) + 4)),
            y = 120,
            pose = 0,
            flip_h = false,
            depart_stage = 0,
            depart_timer = 0,
        }
    end

    local a1 = make_actor(leader_id, "leader", 1)
    if a1 then
        seen[leader_id] = true
        if is_true then a1.x = slot_x(leader_id, 1); a1.y = 121 end
        cast[#cast + 1] = a1
    end
    local a2 = make_actor(partner_id, "partner", 2)
    if a2 and not seen[partner_id] then
        seen[partner_id] = true
        if is_true then a2.x = slot_x(partner_id, 2); a2.y = 121 end
        cast[#cast + 1] = a2
    end

    if sa3 and sa3.characters and sa3.characters.list then
        local list = sa3.characters.list()
        if type(list) == "table" then
            local friends = 0
            for i = 1, #list do
                local cid = list[i]
                if type(cid) == "table" then cid = cid.id end
                if type(cid) == "string" and cid ~= "" and not seen[cid] then
                    local af = make_actor(cid, "friend", 2 + friends)
                    if af then
                        seen[cid] = true
                        af.target_x = af.target_x + (is_true and 0 or 4)
                        af.x = af.target_x
                        af.flip_h = true
                        cast[#cast + 1] = af
                        friends = friends + 1
                        if friends >= 3 then break end
                    end
                end
            end
        end
    end

    return cast
end

local function finish_to_next(ctx, st)
    if st.done then return end
    st.done = true
    ctx:set_blend(BLDCNT_NONE, 0, 0)
    if st.is_true then
        -- True Pre-Credits chains to ending_sequence(mode = 1 -> TM_313..318 -> credits(1)).
        ctx:close("none")
        if sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open("ending_sequence", {
                mode = 1,
                mode_id = 1,
                ending_kind = "true",
                ending_id = st.ending_id,
                credits_id = st.credits_id,
                next_screen = st.next_screen,
            }, 0x100)
        end
    else
        -- Normal Pre-Credits chains directly through TM_307/308 to Staff Credits (mode = 0).
        local cid = (type(st.credits_id) == "string" and st.credits_id ~= "") and st.credits_id or "vanilla_credits"
        ctx:close("none")
        if sa3 and sa3.screens and sa3.screens.open then
            sa3.screens.open("credits", {
                id = cid,
                mode = 0,
                mode_id = 0,
                ending_kind = "normal",
                ending_id = st.ending_id,
                next_screen = st.next_screen,
            }, 0x100)
        end
    end
end

local function spawn_sparkle(st, idx, x, y)
    local sp = SPARKLE_SPAWN[idx] or { -20, -20 }
    if x then sp = { x, y } end
    local tg = SPARKLE_TARGETS[idx] or { 120, 40 }
    st.sparkles[#st.sparkles + 1] = {
        idx = idx,
        x = sp[1],
        y = sp[2],
        tx = tg[1],
        ty = tg[2],
        amp = SPARKLE_AMPLITUDES[idx] or 20,
        spd = SPARKLE_SPEEDS[idx] or 2,
        dir = ((idx - 1) % 2 == 1) and 1 or -1,
        phase = 0,
        arrived = false,
    }
end

local function update_sparkles(st)
    for i = 1, #st.sparkles do
        local s = st.sparkles[i]
        if not s.arrived then
            local done_x, done_y = false, false
            if s.x < s.tx then
                s.x = math.min(s.tx, s.x + 1)
                s.dir = 1
            elseif s.x > s.tx then
                s.x = math.max(s.tx, s.x - 1)
                s.dir = -1
            else
                done_x = true
            end
            if s.y < s.ty then
                s.y = math.min(s.ty, s.y + 1)
            elseif s.y > s.ty then
                s.y = math.max(s.ty, s.y - 1)
            else
                done_y = true
            end
            if done_x and done_y then
                s.arrived = true
            end
        else
            local min_x = s.tx - s.amp
            local max_x = s.tx + s.amp
            if s.x <= min_x then
                s.dir = 1
            elseif s.x >= max_x then
                s.dir = -1
            end
            s.x = s.x + s.dir
            local ang = ((s.phase % 256) / 256.0) * math.pi * 2.0
            s.y = s.ty + math.sin(ang) * 16.0
            s.phase = (s.phase + s.spd) % 256
        end
    end
end

local function draw_actors_and_pillars(ctx, st, ox, oy)
    local bg1_x = st.bg1_x
    local bg1_y = st.bg1_y

    -- Rising / floating emerald pillars (CreditsAltar_TaskStart / CreditsAltar_TaskRise).
    if st.pillar_active then
        local px = st.pillar_x
        local py = st.pillar_y
        if st.pillar_rising then
            local seg_x = 8
            for seg = 0, 15 do
                local idx = st.pillar_seg_offset + seg
                if idx > 32 then
                    if seg == 5 and st.scene_step < 6 then
                        st.scene_step = 6
                    end
                    break
                end
                local code = PILLAR_SEGS[idx + 1] or 0
                local flip = (code > 3)
                local var = flip and (code - 4) or code
                ctx:draw_gba_sprite(985, var, ox + math.floor(px) - seg_x, oy + math.floor(py), {
                    key = "pillar_seg_" .. seg,
                    flip_h = flip,
                    priority = 2,
                    oam_flags = 0x500,
                })
                seg_x = seg_x + 16
            end
        end

        -- 4 glowing crystals (kCreditsAltarAnims[0] or [5])
        if st.crystals_visible then
            local crystal_anim = (st.scene_step > 12) and 998 or 959
            local cx = 24
            for i = 1, 4 do
                ctx:draw_gba_sprite(crystal_anim, 0, ox + math.floor(px) - 6 - cx, oy + math.floor(py) - 3, {
                    key = "altar_crystal_" .. i,
                    priority = 2,
                    oam_flags = 0x500,
                })
                cx = cx + 60
            end
        end
    end

    -- Lightning bolt & flicker over Altar (CreditsSpark_TaskFlicker / CreditsSpark_TaskUpdate).
    if st.lightning_active then
        local ly = 0x5D - bg1_y
        if (st.frame % 4) ~= 0 then
            ctx:draw_gba_sprite(1481, 0, ox + 115, oy + ly, {
                key = "altar_beam",
                priority = 2,
                oam_flags = 0x280,
            })
        end
        if st.lightning_flash_timer > 0 then
            ctx:draw_gba_sprite(1310, st.lightning_variant, ox + st.lightning_x, oy + st.lightning_y, {
                key = "altar_flash_spark",
                priority = 2,
                oam_flags = 0x2A0,
            })
        end
    end

    -- Orbiting sparkles (CreditsFlyer_Create, anim 1480).
    for i = 1, #st.sparkles do
        local sp = st.sparkles[i]
        ctx:draw_gba_sprite(1480, 0, ox + math.floor(sp.x), oy + math.floor(sp.y), {
            key = "pre_spark_" .. i,
            flip_h = (sp.dir > 0),
            priority = 1,
            oam_flags = 0x200,
        })
    end

    -- Tornado (True mode flyby CreditsBanner_Create or Normal photo rescue CreditsHover_Create).
    if st.tornado_flyby then
        local tx = math.floor(st.tornado_flyby.x)
        local ty = math.floor(st.tornado_flyby.y)
        for p = 0, 2 do
            ctx:draw_gba_sprite(1506, 0, ox + tx + p * 64, oy + ty, {
                key = "torn_body_" .. p,
                priority = 1,
                oam_flags = 0x140,
            })
        end
        ctx:draw_gba_sprite(1506, 1, ox + tx + 192, oy + ty, {
            key = "torn_nose",
            priority = 1,
            oam_flags = 0x140,
        })
        for p = 0, 3 do
            ctx:draw_gba_sprite(1492, p, ox + tx + 58, oy + ty + 40, {
                key = "torn_prop_" .. p,
                priority = 1,
                oam_flags = 0x100,
            })
        end
    elseif st.tornado_photo then
        ctx:draw_gba_sprite(1479, st.tornado_photo.variant, ox + math.floor(st.tornado_photo.x), oy + math.floor(st.tornado_photo.y), {
            key = "torn_photo",
            priority = 1,
            oam_flags = 0x040,
        })
    end

    -- Cast characters (P1, P2, Cheese, unselected friends).
    for i = 1, #st.cast do
        local a = st.cast[i]
        local ax = a.x
        local ay = a.y
        if a.role == "friend" then
            ax = a.x - bg1_x
            ay = 120 + (st.friend_dy - bg1_y)
        end
        local pair = a.poses[a.pose] or a.poses[0]
        local prio = (st.scene_step > 12) and 0 or 1
        ctx:draw_gba_sprite(pair[1], pair[2], ox + math.floor(ax), oy + math.floor(ay), {
            key = "pre_cast_" .. i,
            flip_h = a.flip_h,
            priority = prio,
            oam_flags = 0x040 + i * 0x20,
        })
        if a.id == "cream" and not st.hide_cheese then
            local cx = ax + ((a.pose == 0 or a.pose == 8 or a.pose == 9) and 18 or 0)
            local cy = ay - ((a.pose == 0 or a.pose == 8 or a.pose == 9) and 15 or 0)
            if a.role == "friend" and (a.pose == 0 or a.pose == 5) then
                cx = ax - 18
                cy = ay - 15
            end
            local ch = VANILLA_POSES.cheese[a.pose] or VANILLA_POSES.cheese[0]
            ctx:draw_gba_sprite(ch[1], ch[2], ox + math.floor(cx), oy + math.floor(cy), {
                key = "pre_cheese_" .. i,
                flip_h = a.flip_h,
                priority = prio,
                oam_flags = 0x280,
            })
        end
    end

    -- Landing Knuckles with Master Emerald in True mode finale.
    if st.knuckles_emerald then
        local ke = st.knuckles_emerald
        local pair = VANILLA_POSES.knuckles[ke.landed and 14 or 13]
        ctx:draw_gba_sprite(pair[1], pair[2], ox + math.floor(ke.x), oy + math.floor(ke.y), {
            key = "pre_knuckles_me",
            priority = 0,
            oam_flags = 0x040,
        })
    end
end

-- ---------------------------------------------------------------------------------------------
-- Normal ending: CreditsPreCutscene_Create(0) and the tasks it spawns, in GBA task order
-- (players, altar floor, bench roster, spark, spotlight, flyers, Tornado camera).
-- Positions are Q8 fixed point like the original; `n.step` is the shared scene step.
-- ---------------------------------------------------------------------------------------------

local ORDER_IDS = { [0] = "sonic", [1] = "tails", [2] = "knuckles", [3] = "cream", [4] = "amy" }
local TIMELINE_DURATIONS = { [0] = 60, 30, 30, 0, 30, 0, 60, 0 }   -- kCreditsTimelineDurations
local ALTAR_SPEEDS = { 0x100, 0x200, 0x210, 0x210, 0x210, 0x200, 0x100 } -- CreditsAltar_AdvanceX by step
local ALTAR_ROW_SPRITES = { [0] = { 0, false }, { 3, false }, { 2, true }, { 3, true } } -- { variant of 985, alt palette }
local FLYER_DELAYS = { [0] = 20, 30, 20, 10, 40, 60, 20, 50, 5, 30, 5, 10, 30, 15, 50 } -- kCreditsSpawnDelays
local PLAYER_SHOCK_FRAMES = 45  -- length of the one-shot surprise pose (anim 5)
local CAMERA_FLASH_FRAMES = 18  -- length of the Tornado camera flash (anim 1479 variant 2)

local function fx(q)
    return q // 256
end

local function n_scroll_y(n)
    return n.roster and fx(n.roster.scroll_y) or 0
end

local function n_set_player_anims(n, anim)
    for _, p in ipairs(n.players) do
        p.anim = anim
        if anim <= 5 then
            p.flip = (p.order == 2 or p.order == 3) and n.step > 7
        else
            p.flip = (p == n.players[2]) and p.order == 3 and anim == 7
        end
    end
    n.cheese_anim = anim
    n.cheese_flip = anim < 4 and n.step > 7
end

local function n_draw_players(ctx, n, ox, oy)
    for i, p in ipairs(n.players) do
        local x, y = fx(p.x), fx(p.y)
        if p.order == 3 then
            local ch = VANILLA_POSES.cheese[n.cheese_anim] or VANILLA_POSES.cheese[0]
            local cx, cy = x, y
            if n.step < 9 then cx, cy = x + 18, y - 15 end
            ctx:draw_gba_sprite(ch[1], ch[2], ox + cx, oy + cy, {
                key = "pre_p_cheese", flip_h = n.cheese_flip, priority = 0, oam_flags = 0x280,
            })
        end
        -- Knuckles and Cream idle facing the altar once the walk-in is over.
        if n.step > 5 and n.step < 9 and p.anim == 0 and (p.order == 2 or p.order == 3) then
            p.flip = true
        end
        local pair = p.poses[p.anim] or p.poses[0]
        ctx:draw_gba_sprite(pair[1], pair[2], ox + x, oy + y, {
            key = "pre_p_" .. i, flip_h = p.flip, priority = 0, oam_flags = 0x40 * i,
        })
    end
end

local function n_move_to_mark(p, speed)
    local target = NORMAL_X[p.order] * 256
    if p.x < target then
        p.flip = true
        p.x = math.min(target, p.x + speed)
    elseif p.x > target then
        p.flip = false
        p.x = math.max(target, p.x - speed)
    end
    return p.x == target
end

local function n_settle_players(n)
    n.rise = math.max(0, n.rise - 0x40)
    local y = n.rise + 120 * 256 - n_scroll_y(n) * 256
    n.players[1].y, n.players[2].y = y, y
end

-- CreditsRoster_*: the three characters that were not picked, standing on the altar ground (BG1).
local function n_create_roster(n)
    local slots = {}
    for order = 0, 4 do
        if order ~= n.players[1].order and order ~= n.players[2].order then
            slots[#slots + 1] = {
                order = order,
                poses = VANILLA_POSES[ORDER_IDS[order]],
                x = (NORMAL_X[order] + 4) * 256,
                y = 0,
                flip = true,
            }
        end
    end
    n.roster = {
        task = "scroll_in",
        slots = slots,
        anim = 0,
        anim_set = false,
        cheese_flip = true,
        scroll_x = 240 * 256,
        scroll_y = 0,
        offset_y = 0,
        level = 0,
        init = false,
    }
    local r = n.reg
    r.win0_on, r.wrap0 = true, false
    r.win0 = { 0, 240, 0, 160 }
    r.winin, r.winout = 0x003F, 0x001F
    r.bldcnt, r.fade = 0x3FFF, 0
end

local function n_roster_set_anim(n, anim)
    local ro = n.roster
    ro.anim, ro.anim_set = anim, true
    ro.cheese_flip = false
    for _, s in ipairs(ro.slots) do
        s.flip = (anim ~= 3 and anim ~= 4) and (s.order == 2 or s.order == 3)
    end
end

local function n_draw_roster(ctx, n, ox, oy, settle_facing)
    local ro = n.roster
    local sx = fx(ro.scroll_x)
    local pose = UNSEL_MAP[ro.anim] or 0
    local oam = (n.step > 12) and 0x040 or 0x240
    for i, s in ipairs(ro.slots) do
        local x, y = fx(s.x) - sx, fx(s.y) + 120
        if s.order == 3 then
            local ch = VANILLA_POSES.cheese[pose] or VANILLA_POSES.cheese[0]
            local cx, cy = x, y
            if ro.anim == 0 or ro.anim == 5 then cx, cy = x + 18, y - 15 end
            ctx:draw_gba_sprite(ch[1], ch[2], ox + cx, oy + cy, {
                key = "pre_r_cheese", flip_h = ro.cheese_flip, priority = 0, oam_flags = 0x280,
            })
        end
        -- Sonic, Tails and Amy turn to face the altar once the walk-in is over.
        if settle_facing and n.step > 5 and n.step < 9 and ro.anim == 0
            and (s.order == 0 or s.order == 1 or s.order == 4) then
            s.flip = false
        end
        local pair = s.poses[pose] or s.poses[0]
        ctx:draw_gba_sprite(pair[1], pair[2], ox + x, oy + y, {
            key = "pre_r_" .. i, flip_h = s.flip, priority = ro.anim_set and 1 or 0, oam_flags = oam,
        })
    end
end

local function n_roster_place_slots(ro)
    for _, s in ipairs(ro.slots) do
        s.y = -ro.scroll_y + ro.offset_y
    end
end

-- The beam column (x 95..138) is WIN1 on the GBA while WIN0 wraps around it.
local function n_roster_column_windows(n, winin, bldcnt)
    local r = n.reg
    r.win0_on, r.win1_on, r.wrap0 = true, true, true
    r.win1 = { 95, 139, 0, 160 }
    r.winin = winin
    r.winout = r.winout | 0x1F
    r.bldcnt = bldcnt
end

local function n_update_roster(ctx, n, ox, oy)
    local ro = n.roster
    local r = n.reg
    local task = ro.task
    if task == "scroll_in" then
        n_draw_roster(ctx, n, ox, oy, true)
        if ro.scroll_x > 0x400 then
            if n.step == 6 then
                ro.scroll_x = ro.scroll_x - 0x200
            elseif n.step == 7 then
                ro.scroll_x = ro.scroll_x - 0x100
            elseif n.step <= 5 then
                ro.scroll_x = ro.scroll_x - 0x210
            end
            if ro.scroll_x < 0x400 then ro.scroll_x = 0x400 end
        end
        if n.step == 9 then
            n_roster_set_anim(n, 1)
            ro.task = "start_pose"
        end
    elseif task == "start_pose" then
        n_draw_roster(ctx, n, ox, oy)
        n_roster_set_anim(n, 2)
        ro.task = "wait_step10"
    elseif task == "wait_step10" then
        n_draw_roster(ctx, n, ox, oy)
        if n.step == 10 then ro.task = "wait_step11" end
    elseif task == "wait_step11" then
        n_draw_roster(ctx, n, ox, oy)
        if n.step == 11 then ro.task = "scroll_up" end
    elseif task == "scroll_up" then
        n_draw_roster(ctx, n, ox, oy)
        local done = ro.scroll_y <= -52 * 256
        if not done then
            ro.scroll_y = math.max(-52 * 256, ro.scroll_y - 0x40)
            done = ro.scroll_y <= -52 * 256
        end
        ro.offset_y = ro.offset_y + 0x20
        n_roster_place_slots(ro)
        if done and n.step == 12 then
            ro.init = false
            ro.task = "fade_dark"
        end
    elseif task == "fade_dark" then
        if not ro.init then
            n_roster_column_windows(n, 0x1E3F, 0x3FBF)
            r.fade = 0
            ro.level = 0
            ro.init = true
            play_cue("se.cutscene_warp")
        end
        if r.fade < 16 then
            r.fade = fx(ro.level)
            ro.level = ro.level + 0x100
        else
            r.fade = 16
            ro.task = "blend_in"
        end
    elseif task == "blend_in" then
        if ro.init then
            n_roster_column_windows(n, 0x3E00, 0x2042)
            r.fade = 0
            ro.level = 0
            ro.init = false
        end
        local idx = fx(ro.level)
        if idx < #ALTAR_ALPHA_RAMP then
            r.alpha = ALTAR_ALPHA_RAMP[idx + 1]
            ro.level = ro.level + 0x200
        else
            ro.level = 0x1000
            ro.task = "swap_palette"
        end
    elseif task == "swap_palette" then
        apply_dark_altar_palette(ctx)
        n.step = 13
        ro.task = "blend_out"
    elseif task == "blend_out" then
        if not ro.init then
            n_roster_column_windows(n, 0x3E00, 0x2042)
            r.fade = 0
            ro.init = true
        end
        local idx = fx(ro.level)
        if idx ~= 0 then
            r.alpha = ALTAR_ALPHA_RAMP[idx + 1]
            ro.level = ro.level - 0x200
        else
            ro.level = 0
            ro.task = "fade_from_dark"
        end
    elseif task == "fade_from_dark" then
        if ro.init then
            n_roster_column_windows(n, 0x1E3F, 0x3FBF)
            r.fade = 16
            ro.level = 0x1000
            ro.init = false
        end
        if r.fade ~= 0 then
            ro.level = ro.level - 0x200
            r.fade = fx(ro.level)
        else
            n_roster_set_anim(n, 3)
            n.step = 14
            ro.task = "scroll_down"
        end
    elseif task == "scroll_down" then
        n_draw_roster(ctx, n, ox, oy)
        ro.scroll_y = math.min(0, ro.scroll_y + 0x40)
        ro.offset_y = math.max(0, ro.offset_y - 0x40)
        n_roster_place_slots(ro)
        if ro.scroll_y >= 0 then
            n.step = 15
            ro.task = "wait_step16"
        end
    elseif task == "wait_step16" then
        n_draw_roster(ctx, n, ox, oy)
        if n.step == 16 then ro.task = "choose_exit" end
    elseif task == "choose_exit" then
        n_draw_roster(ctx, n, ox, oy)
        if n.step == 18 then
            n_roster_set_anim(n, 4)
            ro.task = "wait_exit"
        end
    else
        n_draw_roster(ctx, n, ox, oy)
    end
end

-- CreditsAltar_*: the floor strip the team walks along and the four altar pedestals.
local function n_draw_altar_row(ctx, n, ox, oy)
    local a = n.altar
    local result, px = 0, 8
    for column = 0, 15 do
        if a.x > 240 * 256 and fx(a.x - 240 * 256) > 15 then
            a.x = a.x - 16 * 256
            a.columns = a.columns + 1
        end
        local tile = a.columns + column
        if tile > 32 then
            result = 2
            if column ~= 0 then
                result = 1
                if n.step < 4 then n.step = 4 end
            end
            if column == 5 and n.step <= 5 then n.step = 6 end
            break
        end
        local code = PILLAR_SEGS[tile + 1] or 0
        local flip = code > 3
        if flip then code = code - 4 end
        ctx:draw_gba_sprite(985, ALTAR_ROW_SPRITES[code][1], ox + fx(a.x) - px, oy + fx(a.y), {
            key = "pre_floor_" .. column, flip_h = flip, priority = 0, oam_flags = 0x500,
        })
        px = px + 16
    end
    return result, px
end

local function n_draw_altar_strips(ctx, n, ox, oy, origin_x)
    local a = n.altar
    for i = 0, 3 do
        ctx:draw_gba_sprite(a.strip_anim, 0, ox + fx(a.x) - origin_x - 24 - 60 * i, oy + fx(a.y) - 3, {
            key = "pre_strip_" .. i, priority = 0, oam_flags = 0x500,
        })
    end
end

local function n_update_altar(ctx, n, ox, oy)
    local a = n.altar
    local task = a.task
    if task == "run" then
        local result, px = n_draw_altar_row(ctx, n, ox, oy)
        if result ~= 0 then
            n_draw_altar_strips(ctx, n, ox, oy, px)
            if result == 2 then
                a.timer = 0
                a.task = "hold"
                return
            end
        end
        local speed = ALTAR_SPEEDS[n.step]
        if speed then a.x = a.x + speed end
    elseif task == "hold" then
        n_draw_altar_strips(ctx, n, ox, oy, 6)
        if n.step > 7 then
            a.timer = a.timer + 1
            if a.timer > 0x77 then
                a.timer = 0
                n.step = 9
                a.task = "wait_exit"
            end
        end
    elseif task == "wait_exit" then
        n_draw_altar_strips(ctx, n, ox, oy, 6)
        if n.step == 11 then a.task = "rise" end
    elseif task == "rise" then
        if n.step <= 11 then
            a.y = a.rise + 0x9620 - n_scroll_y(n) * 256
            a.rise = a.rise + 0x20
        end
        if n.step > 12 then
            a.strip_anim = 998
            a.task = "settle"
            return
        end
        n_draw_altar_strips(ctx, n, ox, oy, 6)
    elseif task == "settle" then
        if n.step == 14 then
            a.rise = math.max(0, a.rise - 0x40)
            a.y = a.rise - n_scroll_y(n) * 256 + 0x9800
        else
            a.y = 0x9800 - n_scroll_y(n) * 256
        end
        n_draw_altar_strips(ctx, n, ox, oy, 6)
    end
end

-- CreditsSpotlight_* kind 0: a one pixel wide WIN0 streak shooting up through the beam.
local function n_spawn_streak(n)
    local r = n.reg
    local offset = math.random(0, 15)
    r.win0_on, r.wrap0 = true, false
    r.winin = r.winin | ((math.random(0, 1) == 1) and 0x3C or 0x3E)
    r.winout = r.winout | 0x1F
    n.streak = {
        left = 115 + ((math.random(0, 1) == 1) and offset or -offset),
        top = (27 - n_scroll_y(n)) * 256,
        height = 42 * 256,
    }
end

local function n_update_streak(n)
    local s = n.streak
    local r = n.reg
    if not s then
        if not r.wrap0 then r.win0 = nil end
        return
    end
    if s.top ~= 0 then
        s.top = math.max(0, s.top - 5 * 256)
    else
        s.height = s.height - 5 * 256
    end
    if fx(s.top + s.height) <= 0 then
        n.streak = nil
        r.win0 = nil
        return
    end
    r.win0 = { s.left, s.left + 1, fx(s.top), fx(s.top) + fx(s.height) }
end

-- CreditsSpotlight_* kind 1: white flashes, then the WIN1 light beam over the altar.
local function n_spot_write_beam(n)
    local sp = n.spot
    sp.height = (90 - n_scroll_y(n)) * 256 - sp.top
    n.reg.win1 = { fx(sp.left), fx(sp.left) + fx(sp.width), fx(sp.top), fx(sp.top) + fx(sp.height) }
end

local function n_create_spot(n)
    local r = n.reg
    n.spot = { task = "flash", phase = 0, timer = 0, left = 0, top = 0, width = 240 * 256, height = 160 * 256 }
    r.win1_on = true
    r.win1 = { 0, 240, 0, 160 }
    r.winin = 0x3F00
    r.winout = r.winout | 0x1F
    r.bldcnt, r.fade = 0x3FBF, 0
end

local function n_update_spot(n)
    local sp = n.spot
    local r = n.reg
    local task = sp.task
    if task == "flash" then
        if sp.phase > 4 then
            sp.width, sp.left, sp.top = 0x500, 0x7100, 0
            r.bldcnt, r.fade, r.alpha = 0x3F7F, 0, 0x081F
            r.winin = 0x3F3E
            n.step = 11
            play_cue("se.cutscene_rumble")
            sp.task = "track"
            return
        end
        sp.timer = sp.timer + 1
        if sp.timer >= FLASH_TIMINGS_1[sp.phase + 1] then
            sp.phase = sp.phase + 1
            sp.timer = 0
            r.fade = 15
        else
            r.fade = 0
        end
        if not n.streak then n_spawn_streak(n) end
    elseif task == "track" then
        if sp.left <= 0x5E00 then
            sp.left = 0x5E00
            sp.timer = 0
            sp.task = "hold"
            return
        end
        sp.left = sp.left - 0x10
        if sp.left < 0x5E00 then
            sp.left = 0x5E00
            sp.timer = 0
            sp.task = "hold"
            return
        end
        sp.width = (0x7300 - sp.left) * 2 + 0x200
        if not n.streak then n_spawn_streak(n) end
        n_spot_write_beam(n)
    elseif task == "hold" then
        if sp.timer <= 120 then
            sp.timer = sp.timer + 1
            n_spot_write_beam(n)
            if sp.timer == 120 then n.step = 12 end
        end
        if n.step == 14 then sp.task = "reset" end
    elseif task == "reset" then
        r.win0_on, r.wrap0, r.win0 = false, false, nil
        sp.left, sp.top = 0x5E00, 0
        sp.width = (0x7300 - sp.left) * 2 + 0x200
        r.bldcnt, r.fade, r.alpha = 0x3F7F, 0, 0x081F
        r.winin = 0x3F3E
        n_spot_write_beam(n)
        sp.task = "track_wait"
    elseif task == "track_wait" then
        n_spot_write_beam(n)
        if n.step == 15 then
            sp.phase, sp.timer = 0, 0
            sp.task = "pulse"
        end
    elseif task == "pulse" then
        if sp.left >= 0x7300 or sp.left + 0x10 > 0x72FF then
            sp.left, sp.width = 0x7300, 0
        else
            sp.left = sp.left + 0x10
            sp.width = (0x7300 - sp.left) * 2 + 0x200
        end
        sp.timer = sp.timer + 1
        if sp.timer >= FLASH_TIMINGS_2[sp.phase + 1] and not n.streak then
            n_spawn_streak(n)
            sp.timer = 0
            sp.phase = sp.phase + 1
            if sp.phase == 8 then
                n.step = 16
                sp.task = "done"
                return
            end
        end
        n_spot_write_beam(n)
    end
end

-- CreditsSpark_* / CreditsRiser_*: the flickering orb where the beam lands and the sparks rising from it.
local function n_update_spark(ctx, n, ox, oy)
    local s = n.spark
    local scroll = n_scroll_y(n)
    if s.task == "flicker" then
        if (s.timer & 3) ~= 0 then
            ctx:draw_gba_sprite(1481, 0, ox + 115, oy + 0x5D - scroll, {
                key = "pre_orb", priority = 0, oam_flags = 0x280,
            })
        end
        if n.step == 16 then
            s.task = "idle"
        else
            s.timer = s.timer + 1
            if not n.spot and s.timer == 180 then
                n_create_spot(n)
            end
            if s.timer >= math.random(0, 31) + 196 then
                s.timer = 181
                s.next_riser = (s.next_riser % 8) + 1
                s.risers[s.next_riser] = { x = 95 + math.random(0, 31), y = 70, variant = math.random(0, 1) }
            end
        end
    end
    for slot = 1, 8 do
        local rs = s.risers[slot]
        if rs then
            ctx:draw_gba_sprite(1310, rs.variant, ox + rs.x, oy + rs.y - scroll, {
                key = "pre_riser_" .. slot, priority = 0, oam_flags = 0x280,
            })
            rs.y = rs.y - 1
            if rs.y < -20 then s.risers[slot] = nil end
        end
    end
end

-- CreditsHover_*: the Tornado flies in and takes the group photo.
local function n_update_hover(ctx, n, ox, oy)
    local h = n.hover
    local r = n.reg
    if h.task ~= "flash" then
        if h.x < 30 * 256 then
            h.x = math.min(30 * 256, h.x + 0x100)
            if h.x < 30 * 256 and h.y > 40 * 256 then
                h.y = math.max(40 * 256, h.y - 0x40)
            end
        end
    end
    ctx:draw_gba_sprite(1479, h.variant, ox + fx(h.x), oy + fx(h.y), {
        key = "pre_tornado", priority = 0, oam_flags = 0x040,
    })
    h.timer = h.timer + 1
    if h.task == "move_in" then
        if h.timer == 120 then n.step = 18 end
        if h.timer > 179 then
            h.variant, h.timer = 1, 0
            h.task = "pose"
        end
    elseif h.task == "pose" then
        if h.timer >= 30 then
            h.variant, h.timer = 2, 0
            h.task = "flash"
        end
    elseif h.timer >= CAMERA_FLASH_FRAMES then
        if not h.init then
            r.win0_on, r.wrap0 = true, false
            r.win0 = { 0, 240, 0, 160 }
            n.streak = nil
            r.winin = 0x3FFF
            r.winout = r.winout | 0x1F
            r.bldcnt, r.fade = 0x3FBF, 0
            h.level = 0
            h.init = true
            play_cue("se.photo_camera")
        end
        if r.fade < 16 then
            h.level = h.level + 0x100
            r.fade = fx(h.level)
        else
            r.fade = 16
            n.step = 22
        end
    end
end

local function n_update_players(ctx, n, ox, oy)
    local lead, partner = n.players[1], n.players[2]
    local task = n.task
    n_draw_players(ctx, n, ox, oy)
    if task == "walk_in" then
        if n.step == 6 then
            lead.x = lead.x + 0x100
            partner.x = partner.x + 0x100
        end
        n.timer = n.timer + 1
        if n.timer >= TIMELINE_DURATIONS[n.timeline] then
            n.timer = 0
            n.timeline = n.step + 1
            n.step = n.timeline
            local anim = NORMAL_POSE_SEQ[n.timeline + 1]
            n_set_player_anims(n, anim)
            if anim == 3 then
                n.task = "wait_roster"
            elseif n.step == 7 then
                n.task = "move_to_marks"
            end
        end
    elseif task == "wait_roster" then
        if n.step == 4 then
            n_create_roster(n)
            n.step = 5
        end
        if n.step == 6 then
            n.timer = 0
            n.timeline = n.timeline + 1
            n_set_player_anims(n, 2)
            n.task = "walk_in"
        end
    elseif task == "move_to_marks" then
        n.timer = n.timer + 1
        local arrived = 0
        for i, p in ipairs(n.players) do
            if n_move_to_mark(p, (i == 1) and 0x200 or 0x100) then
                if p.anim ~= 0 then
                    p.anim = 0
                    p.flip = (p.order == 2 or p.order == 3)
                end
                arrived = arrived + 1
            end
        end
        if arrived == 2 then
            n_set_player_anims(n, 0)
            n.timeline = n.timeline + 1
            n.task = "hold_step8"
        end
    elseif task == "hold_step8" then
        if n.timer <= 179 then
            n.timer = n.timer + 1
            if n.timer == 180 then n.step = 8 end
        end
        if n.step == 9 then
            n.timer = 0
            n_set_player_anims(n, 4)
            n.task = "set_pose"
        end
    elseif task == "set_pose" then
        n_set_player_anims(n, 5)
        n.pose_timer = 0
        n.task = "wait_players_done"
    elseif task == "wait_players_done" then
        n.pose_timer = n.pose_timer + 1
        if n.pose_timer >= PLAYER_SHOCK_FRAMES then
            n.step = 10
            n.spark = { task = "flicker", timer = 0, risers = {}, next_riser = 0 }
            play_cue("se.cutscene_flash")
            n.task = "wait_step11"
        end
    elseif task == "wait_step11" then
        if n.step == 11 then n.task = "float" end
    elseif task == "float" then
        if n.step == 11 then
            local y = n.rise + 0x7820 - n_scroll_y(n) * 256
            n.rise = n.rise + 0x20
            lead.y, partner.y = y, y
        end
        if n.step == 13 then
            n.timer = 0
            n.flyer_slot = 0
            spawn_sparkle(n, 1, -20, -90)
            n.task = "spawn_flyers"
        end
    elseif task == "spawn_flyers" then
        if n.step == 14 then n_settle_players(n) end
        n.timer = n.timer + 1
        if n.timer > FLYER_DELAYS[n.flyer_slot] then
            n.flyer_slot = n.flyer_slot + 1
            spawn_sparkle(n, n.flyer_slot + 1)
            if n.flyer_slot > 13 then
                n_set_player_anims(n, 6)
                n.task = "settle"
            end
        end
    elseif task == "settle" then
        if n.step == 14 then n_settle_players(n) end
        if n.step == 16 then n.task = "wait_step18" end
    elseif task == "wait_step18" then
        if n.timer < 480 then
            n.timer = n.timer + 1
            if n.timer == 480 then
                n.hover = { task = "move_in", x = -50 * 256, y = 60 * 256, variant = 0, timer = 0 }
            end
        end
        if n.step == 18 then
            n_set_player_anims(n, 7)
            n.task = "wait_finish"
        end
    end
end

local function n_apply_registers(ctx, n, ox, oy)
    local r = n.reg
    local disp = DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_OBJ_ON
    if n.roster then disp = disp | DISPCNT_BG1_ON end

    local function rect_ok(w)
        return w and w[2] > w[1] and w[4] > w[3]
    end

    local bldcnt = r.bldcnt
    if r.wrap0 then
        -- GBA: WIN0 wraps around the beam column and WIN1 is the column. Without wrapping windows
        -- the column becomes WIN0 and everything around it WINOUT.
        local column = (r.winin >> 8) & 0x3F
        local around = r.winin & 0x3F
        local w = r.win1
        disp = disp | DISPCNT_WIN0_ON
        ctx:set_win(0, ox + math.max(95, w[1]), ox + math.min(138, w[2]), oy + w[3], oy + w[4],
            column | (column << 8), around)
    else
        local win0 = r.win0_on and rect_ok(r.win0) and r.win0 or nil
        local win1 = r.win1_on and rect_ok(r.win1) and r.win1 or nil
        if win0 then
            disp = disp | DISPCNT_WIN0_ON
            ctx:set_win(0, ox + win0[1], ox + win0[2], oy + win0[3], oy + win0[4], r.winin, r.winout)
        end
        if win1 then
            disp = disp | DISPCNT_WIN1_ON
            ctx:set_win(1, ox + win1[1], ox + win1[2], oy + win1[3], oy + win1[4], r.winin, r.winout)
        end
        if not win0 and not win1 then
            -- Both windows are empty: everything shows through WINOUT, which has no colour effects.
            bldcnt = BLDCNT_NONE
        end
    end
    ctx:set_dispcnt(disp)
    ctx:set_blend(bldcnt, r.alpha, r.fade)

    ctx:bg_scroll(0, (8 - ox) % 256, (48 - oy) % 512)
    if n.roster then
        ctx:bg_scroll(1, (fx(n.roster.scroll_x) - ox) % 512, (fx(n.roster.scroll_y) + 80 - oy) % 256)
    end
end

-- CreditsBackdrop_* / CreditsPaletteFade_*: the developed group photo, then its sepia version.
local function n_update_photo(ctx, n, ox, oy)
    local ph = n.photo
    ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
    ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
    ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)
    ph.timer = ph.timer + 1
    if ph.phase == "wait" then
        ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 16)
        if ph.timer >= 120 then
            ph.phase, ph.level = "fade_in", 0x1000
        end
    elseif ph.phase == "fade_in" then
        ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, fx(ph.level))
        if fx(ph.level) == 0 then
            ph.phase, ph.timer = "hold", 0
        else
            ph.level = ph.level - 0x20
        end
    elseif ph.phase == "hold" then
        ctx:set_blend(BLDCNT_NONE, 0, 0)
        if ph.timer > 179 then
            ph.phase, ph.timer = "sepia", 0
            ctx:bg_load_tilemap(0, TM_PHOTO_SEPIA, 0x0000, 0xB000, 4, 32, 32)
        end
    else
        -- The GBA cross-fades the palette to sepia in 16 steps, 11 frames apart.
        ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, math.max(0, 8 - ph.timer // 11))
        if ph.timer >= 16 * 11 then
            return true
        end
    end
    return false
end

local function new_normal_state(ctx)
    local leader_id, partner_id = "sonic", "tails"
    if ctx.team_chars then
        local l, p = ctx:team_chars()
        if type(l) == "string" and l ~= "" then leader_id = l end
        if type(p) == "string" and p ~= "" then partner_id = p end
    end
    local lead_order, partner_order = CHAR_TO_LUT[leader_id], CHAR_TO_LUT[partner_id]
    if not lead_order or not partner_order or lead_order == partner_order then
        -- Like the GBA, an unknown team takes Sonic's and Tails' marks.
        lead_order, partner_order = 0, 1
        if leader_id == partner_id then leader_id, partner_id = "sonic", "tails" end
    end
    local function player(id, order, x)
        return {
            order = order,
            poses = resolve_char_poses(id) or VANILLA_POSES[ORDER_IDS[order]],
            x = x * 256,
            y = 120 * 256,
            anim = 0,
            flip = false,
        }
    end
    return {
        step = 0,
        task = "walk_in",
        timer = 0,
        timeline = 0,
        rise = 0,
        cheese_anim = 0,
        cheese_flip = false,
        players = { player(leader_id, lead_order, 100), player(partner_id, partner_order, 132) },
        altar = { task = "run", x = 160 * 256, y = 150 * 256, columns = 0, rise = 0, timer = 0, strip_anim = 959 },
        sparkles = {},
        reg = {
            win0_on = true, win1_on = false, wrap0 = false,
            win0 = { 0, 240, 0, 160 }, win1 = nil,
            winin = 0x003F, winout = 0x001F,
            bldcnt = 0x3FFF, alpha = 0, fade = 0,
        },
    }
end

local function update_normal_mode(ctx, st, ox, oy)
    local n = st.n
    if n.photo then
        if n_update_photo(ctx, n, ox, oy) then
            finish_to_next(ctx, st)
        end
        return
    end

    n_update_players(ctx, n, ox, oy)
    n_update_altar(ctx, n, ox, oy)
    if n.roster then n_update_roster(ctx, n, ox, oy) end
    if n.spark then n_update_spark(ctx, n, ox, oy) end
    if n.spot then
        n_update_spot(n)
        n_update_streak(n)
    end
    update_sparkles(n)
    for i = 1, #n.sparkles do
        local sp = n.sparkles[i]
        ctx:draw_gba_sprite(1480, 0, ox + math.floor(sp.x), oy + math.floor(sp.y), {
            key = "pre_spark_" .. i, flip_h = (sp.dir > 0), priority = 0, oam_flags = 0x200,
        })
    end
    if n.hover then n_update_hover(ctx, n, ox, oy) end
    n_apply_registers(ctx, n, ox, oy)

    if n.step == 22 then
        -- CreditsBackdrop_Create: everything is white now, swap in the group photo.
        n.photo = { phase = "wait", timer = 0, level = 0x1000 }
        if ctx.clear_hblank_copy then ctx:clear_hblank_copy() end
        ctx:set_bgcnt(0, BGCNT_PHOTO)
        ctx:bg_load_tilemap(0, TM_PHOTO_COLOR, 0x0000, 0xB000, 4, 32, 32)
    end
end

-- Sonic's line in the True Ending banner (NewGameOpening_StartText(notif, 0x2B, 100, 40)): "Here we Go!!".
local NOTICE_TEXT_ID    = 0x2B
local NOTICE_TEXT_X     = 100
local NOTICE_TEXT_Y     = 40
local NOTICE_TEXT_DELAY = 120 -- frames after the banner starts sliding in (0x258 - 0x1E0)

local function update_true_mode(ctx, st, ox, oy)
    ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
    ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)

    local sky_x = (8 + (st.frame // 10)) % 256
    ctx:bg_scroll(0, (sky_x - ox) % 256, (48 - oy) % 512)
    ctx:bg_scroll(1, (st.bg1_x - ox) % 512, (80 + st.bg1_y - oy) % 256)

    -- Lighting pulse (CreditsSpark_TaskUpdate)
    st.lightning_flash_timer = st.lightning_flash_timer - 1
    if st.lightning_flash_timer <= 0 then
        st.lightning_flash_timer = 18 + ((st.frame * 7) % 14)
        st.lightning_x = 115 + (((st.frame * 13) % 31) - 15)
        st.lightning_y = 27 - st.bg1_y
        st.lightning_variant = (st.lightning_variant + 1) % 2
    end

    -- Spawn 13 sparkles in beat 1
    if st.sparkle_idx < 13 then
        st.sparkle_timer = st.sparkle_timer + 1
        local target = SPARKLE_INTERVALS[st.sparkle_idx] or 20
        if st.sparkle_timer >= target then
            st.sparkle_timer = 0
            st.sparkle_idx = st.sparkle_idx + 1
            spawn_sparkle(st, st.sparkle_idx)
        end
    elseif not st.tornado_started then
        -- Wait 480f after sparkles finish, then spawn Tornado flyby (CreditsBanner_Create)
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer >= 480 then
            st.tornado_started = true
            st.seq_timer = 0
            st.tornado_flyby = { x = -210, y = 28, timer = 0 }
            st.scene_step = 19
            for i = 1, 2 do
                if st.cast[i] then
                    st.cast[i].pose = 8
                    if st.cast[i].id == "sonic" then
                        st.cast[i].y = st.cast[i].y + 6
                    end
                end
            end
        end
    elseif not st.cast_departed then
        -- Tornado approaches (`-210 -> 0` at 7 px/f), holds briefly, then team runs left offscreen
        local tf = st.tornado_flyby
        if tf then
            if tf.x < 0 then
                tf.x = math.min(0, tf.x + 7)
            end
            tf.timer = tf.timer + 1
            -- CreditsPreCutscene_TaskShowNotice: 120 frames after the banner, Sonic's line is typed into it.
            if tf.timer == NOTICE_TEXT_DELAY and ctx.notif_begin then
                ctx:notif_begin(0, NOTICE_TEXT_ID, ox + NOTICE_TEXT_X, oy + NOTICE_TEXT_Y)
                st.notice_typing = true
                st.notice_shown = true
            end
            if st.notice_typing and ctx:notif_step(0) then
                st.notice_typing = false
            end
            if tf.timer >= 300 then
                st.cast_departed = true
                st.seq_timer = 0
                st.scene_step = 20
                for i = 1, 2 do
                    if st.cast[i] then
                        st.cast[i].pose = 10
                        st.cast[i].flip_h = false
                    end
                end
            end
        end
    elseif not st.knuckles_landing then
        -- Tornado, P1, P2 & unselected cast depart left
        if st.tornado_flyby then
            st.tornado_flyby.x = st.tornado_flyby.x - 5
            -- CreditsPreCutscene_ScrollPanelLeft: the line leaves with its banner.
            st.notice_scroll_x = -5
            if st.tornado_flyby.x <= -210 then
                st.tornado_flyby = nil
                if st.notice_shown then
                    ctx:notif_clear(0)
                    st.notice_shown = false
                end
            end
        end
        if st.cast[1] and st.cast[1].x > -40 then
            st.cast[1].x = st.cast[1].x - 5
        end
        st.seq_timer = st.seq_timer + 1
        -- P2 departs with stepped acceleration (kCreditsRunOffPhaseFrames / 9BAA)
        local p2 = st.cast[2]
        if p2 and p2.x > -40 then
            p2.depart_timer = p2.depart_timer + 1
            if p2.depart_timer > (DEPART_DUR[p2.depart_stage + 1] or 10) then
                p2.depart_timer = 0
                p2.depart_stage = math.min(6, p2.depart_stage + 1)
                if p2.depart_stage == 3 then p2.pose = 11 end
                if p2.depart_stage == 6 then p2.pose = 12 end
            end
            p2.x = p2.x - (DEPART_VEL[p2.depart_stage + 1] or 1)
        end
        -- Unselected cast departs staggered at frames 9, 59, 89 (CreditsRoster_TaskRunOff)
        local friends_gone = true
        for i = 3, #st.cast do
            local a = st.cast[i]
            local trigger = (i == 3) and 9 or ((i == 4) and 59 or 89)
            if st.seq_timer == trigger then
                a.pose = UNSEL_MAP[5]
                a.flip_h = false
            end
            if st.seq_timer >= trigger and a.x > -40 then
                a.depart_timer = a.depart_timer + 1
                if a.depart_timer > (DEPART_DUR[a.depart_stage + 1] or 10) then
                    a.depart_timer = 0
                    a.depart_stage = math.min(6, a.depart_stage + 1)
                    if a.depart_stage == 3 then a.pose = UNSEL_MAP[6] end
                    if a.depart_stage == 6 then a.pose = UNSEL_MAP[7] end
                end
                a.x = a.x - (DEPART_VEL[a.depart_stage + 1] or 1)
            end
            if a.x > -40 then friends_gone = false end
        end
        if (not st.cast[1] or st.cast[1].x <= -40) and (not p2 or p2.x <= -40) and friends_gone then
            st.knuckles_landing = true
            st.scene_step = 22
            st.seq_timer = 0
            st.knuckles_emerald = { x = 130, y = -30, landed = false, hold = 0, fade = 0 }
        end
    else
        -- Knuckles descends with Master Emerald (`130, -30` -> `130, 121` at `3 px/f`)
        local ke = st.knuckles_emerald
        if not ke.landed then
            st.seq_timer = st.seq_timer + 1
            if st.seq_timer > 120 then
                ke.y = math.min(121, ke.y + 3)
                if ke.y >= 121 then
                    ke.landed = true
                end
            end
        elseif ke.hold < 180 then
            ke.hold = ke.hold + 1
        else
            ke.fade = ke.fade + 1
            local bldy = math.min(16, (ke.fade * 32) // 256)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
            if bldy >= 16 and ke.fade >= 300 then
                finish_to_next(ctx, st)
                return
            end
        end
    end

    update_sparkles(st)
    draw_actors_and_pillars(ctx, st, ox, oy)
    if st.notice_shown then
        ctx:notif_draw(0, st.notice_scroll_x or 0, 0)
    end
    -- Sonic dust swirl `1331` while P1 stands in True mode beat 1..2 (CreditsPreCutscene_TaskShowNotice)
    if not st.cast_departed and st.cast[1] then
        ctx:draw_gba_sprite(1331, 0, ox + math.floor(st.cast[1].x), oy + math.floor(st.cast[1].y) + 8, {
            key = "true_dust",
            priority = 1,
            oam_flags = 0x060,
        })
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
            if params.credits_id ~= nil then credits_id = params.credits_id end
            if type(params.next_screen) == "string" and params.next_screen ~= "" then
                next_screen = params.next_screen
            end
        end

        local is_true = (mode ~= 0)
        local vw, vh = 240, 160
        if ctx.viewport then vw, vh = ctx:viewport() end

        local cast = build_cast(ctx, is_true)
        local st = {
            mode = mode,
            is_true = is_true,
            ending_id = ending_id,
            credits_id = credits_id,
            next_screen = next_screen,
            frame = 0,
            vw = vw,
            vh = vh,
            cast = cast,
            scene_step = is_true and 16 or 0,
            bg1_x = is_true and 4 or 240,
            bg1_y = 0,
            friend_dy = 0,
            seq_idx = 1,
            seq_timer = 0,
            friends_spawned = is_true,
            pillar_active = is_true,
            pillar_rising = false,
            crystals_visible = is_true,
            pillar_x = 240,
            pillar_y = 152,
            pillar_seg_offset = 0,
            pillar_float_q = 0,
            lightning_active = is_true,
            lightning_flash_timer = 10,
            lightning_x = 115,
            lightning_y = 27,
            lightning_variant = 0,
            beam_state = "none",
            beam_step = 1,
            beam_timer = 0,
            beam_left = 113,
            beam_right = 118,
            sparkles = {},
            sparkle_idx = 0,
            sparkle_timer = 0,
            tornado_photo = nil,
            tornado_flyby = nil,
            tornado_started = false,
            cast_departed = false,
            knuckles_landing = false,
            knuckles_emerald = nil,
            sub_scene = nil,
            sub_phase = nil,
            sub_timer = 0,
            done = false,
        }
        ctx.state = st
        if not is_true then
            st.n = new_normal_state(ctx)
        end

        if is_true then
            if current_music() ~= "mus.ending_a_copy" then
                if ctx.stop_all_audio then ctx:stop_all_audio() end
                play_music("mus.ending_a_copy", true)
            end
        else
            if ctx.stop_all_audio then ctx:stop_all_audio() end
            play_music("mus.credits_epilogue", true)
        end

        local dispcnt = DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON
        if is_true then dispcnt = dispcnt | DISPCNT_BG1_ON end
        ctx:set_dispcnt(dispcnt)
        ctx:set_bgcnt(0, BGCNT_SKY)
        ctx:set_bgcnt(1, BGCNT_ALTAR)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_clear_tilemap(1, 0x12, 0x40)
        ctx:bg_load_tilemap(0, TM_ALTAR_EMERALD_BG, 0x4000, 0x6800, 0, 32, 64)
        ctx:bg_load_tilemap(1, TILEMAP_MASTER_EMERALD_ALTAR, 0x0000, 0x2800, 1, 32, 32)
        if is_true then
            apply_dark_altar_palette(ctx)
            spawn_sparkle(st, 1)
            st.sparkle_idx = 1
        end
        ctx:set_blend(BLDCNT_NONE, 0, 0)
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

        if st.is_true then
            update_true_mode(ctx, st, ox, oy)
        else
            update_normal_mode(ctx, st, ox, oy)
        end
        st.frame = st.frame + 1
    end,

    destroy = function(ctx)
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
