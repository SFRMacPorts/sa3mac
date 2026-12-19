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
    { -30, -1 }, { -30, -1 }, { -20, -1 }, { -20, -1 }, { 260, -1 },
    { -20, -1 }, { 250, -1 }, { -10, -1 }, {  70, -1 }, { -10, -1 },
    { 180, -1 }, { -20, -1 }, { 120, -1 }, {  -5, -1 }, { 200, -1 },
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

local function spawn_sparkle(st, idx)
    local sp = SPARKLE_SPAWN[idx] or { -20, -1 }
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

local function update_normal_mode(ctx, st, ox, oy)
    -- Step 1..15 Normal Altar narrative -> Tornado photo -> TM_307 color -> TM_308 sepia -> credits(0).
    if st.sub_scene == "photo" then
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_WIN0_ON)
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
        ctx:bg_scroll(0, (-ox) % 256, (-oy) % 256)

        st.sub_timer = st.sub_timer + 1
        if st.sub_phase == "wait_flash" then
            ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 16)
            if st.sub_timer >= 90 then
                st.sub_phase = "fade_in"
                st.sub_timer = 0
            end
        elseif st.sub_phase == "fade_in" then
            local bldy = math.max(0, 16 - (st.sub_timer // 4))
            ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
            if bldy == 0 then
                st.sub_phase = "hold"
                st.sub_timer = 0
            end
        elseif st.sub_phase == "hold" then
            ctx:set_blend(BLDCNT_NONE, 0, 0)
            if st.sub_timer >= 180 then
                st.sub_phase = "sepia_fade"
                st.sub_timer = 0
                ctx:bg_load_tilemap(0, TM_PHOTO_SEPIA, 0x0000, 0xB000, 4, 32, 32)
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 8)
            end
        elseif st.sub_phase == "sepia_fade" then
            -- Gentle reveal into sepia group photo before Credits start.
            local bldy = math.max(0, 8 - (st.sub_timer // 12))
            ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
            if st.sub_timer >= 140 then
                finish_to_next(ctx, st)
                return
            end
        end
        return
    end

    -- Altar BG scrolls
    local sky_x = (8 + (st.frame // 10)) % 256
    ctx:bg_scroll(0, (sky_x - ox) % 256, (48 - oy) % 512)
    ctx:bg_scroll(1, (st.bg1_x - ox) % 512, (80 + st.bg1_y - oy) % 256)

    -- Default windowing: clip cleanly to 240x160 viewport (or beam/crack WIN0/WIN1)
    if st.beam_state == "alpha_open" then
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON)
        local alpha = ALTAR_ALPHA_RAMP[clamp(st.beam_step, 1, #ALTAR_ALPHA_RAMP)]
        ctx:set_blend(BLDCNT_ALPHA_BG1, alpha, 0)
        ctx:set_win(0, ox + 95, ox + 138, oy, oy + 159, 0x3E3E, 0x0000)
        ctx:set_win(1, ox + 95, ox + 139, oy, oy + 160)
        st.beam_step = st.beam_step + 2
        if st.beam_step > #ALTAR_ALPHA_RAMP then
            st.beam_state = "cracked_fade_in"
            st.beam_step = 32
            apply_dark_altar_palette(ctx)
            st.crystals_visible = true
            st.scene_step = 13
        end
    elseif st.beam_state == "cracked_fade_in" then
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
        st.beam_step = math.max(0, st.beam_step - 2)
        ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, st.beam_step // 2)
        if st.beam_step == 0 then
            st.beam_state = "beam_expand"
            st.beam_timer = 0
            st.beam_left = 113
            st.beam_right = 118
            st.scene_step = 11
            play_cue("se.cutscene_rumble")
            st.pillar_rising = false
            -- Update unselected friends to shock pose
            for i = 1, #st.cast do
                local a = st.cast[i]
                if a.role == "friend" then a.pose = UNSEL_MAP[3] end
            end
        end
    elseif st.beam_state == "beam_expand" then
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON)
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
        ctx:set_win(1, ox + st.beam_left, ox + st.beam_right, oy, oy + math.max(1, 90 - st.bg1_y), 0x3F3E, 0x0000)
        ctx:set_blend(BLDCNT_ALPHA_BEAM, 0x081F, 0)
        st.beam_timer = st.beam_timer + 1
        if st.beam_left > 94 then
            st.beam_left = math.max(94, st.beam_left - 1)
            st.beam_right = st.beam_left + (115 - st.beam_left) * 2 + 2
        elseif st.beam_timer >= 120 then
            st.scene_step = 12
        end
    else
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
        ctx:set_win(0, ox, ox + 240, oy, oy + 160, 0x3F3F, 0x0000)
    end

    -- Lightning flashes
    if st.lightning_active then
        st.lightning_flash_timer = st.lightning_flash_timer - 1
        if st.lightning_flash_timer <= 0 then
            st.lightning_flash_timer = 18 + ((st.frame * 7) % 14)
            st.lightning_x = 115 + (((st.frame * 13) % 31) - 15)
            st.lightning_y = 27 - st.bg1_y
            st.lightning_variant = (st.lightning_variant + 1) % 2
        end
        if st.beam_state == "flash_white" then
            st.beam_timer = st.beam_timer + 1
            local target = FLASH_TIMINGS_1[st.beam_step] or 5
            if st.beam_timer >= target then
                st.beam_step = st.beam_step + 1
                st.beam_timer = 0
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 15)
                if st.beam_step > #FLASH_TIMINGS_1 then
                    st.beam_state = "alpha_open"
                    st.beam_step = 1
                    play_cue("se.cutscene_warp")
                end
            else
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 0)
            end
        elseif st.beam_state == "closing_flashes" then
            st.beam_timer = st.beam_timer + 1
            local target = FLASH_TIMINGS_2[st.beam_step] or 30
            if st.beam_timer >= target then
                st.beam_timer = 0
                st.beam_step = st.beam_step + 1
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 12)
                if st.beam_step >= 8 then
                    st.lightning_active = false
                    st.beam_state = "none"
                    st.scene_step = 16
                    ctx:set_blend(BLDCNT_NONE, 0, 0)
                end
            else
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, 0)
            end
        end
    end

    -- P1 / P2 & Camera state machine (`scene_step`)
    if st.scene_step <= 5 then
        local dur = NORMAL_DURATIONS[st.seq_idx] or 30
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer >= dur then
            st.seq_timer = 0
            st.seq_idx = st.seq_idx + 1
            st.scene_step = st.seq_idx - 1
            local pose = NORMAL_POSE_SEQ[st.seq_idx] or 0
            for i = 1, 2 do
                if st.cast[i] then st.cast[i].pose = pose end
            end
            if pose == 3 and not st.friends_spawned then
                st.friends_spawned = true
                st.pillar_active = true
                st.pillar_rising = true
                st.crystals_visible = false
                st.scene_step = 5
                for i = 1, 2 do
                    if st.cast[i] then st.cast[i].pose = 2 end
                end
            end
        end
    elseif st.scene_step == 6 then
        -- P1/P2 walk right +1 px/f while BG1 pans 240 -> 4 and pillar segments scroll in.
        for i = 1, 2 do
            if st.cast[i] then
                st.cast[i].x = st.cast[i].x + 1
            end
        end
        st.bg1_x = math.max(4, st.bg1_x - 2)
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer >= 60 then
            st.seq_timer = 0
            st.scene_step = 7
        end
    elseif st.scene_step == 7 then
        -- P1/P2 run back to their Altar slots (NORMAL_X).
        st.bg1_x = math.max(4, st.bg1_x - 1)
        local arrived = 0
        for i = 1, 2 do
            local a = st.cast[i]
            if a then
                if a.x < a.target_x then
                    a.flip_h = true
                    a.x = math.min(a.target_x, a.x + 2)
                elseif a.x > a.target_x then
                    a.flip_h = false
                    a.x = math.max(a.target_x, a.x - 2)
                else
                    a.pose = 0
                    if a.lut == 2 or a.lut == 3 then a.flip_h = true else a.flip_h = false end
                    arrived = arrived + 1
                end
            else
                arrived = arrived + 1
            end
        end
        if arrived >= 2 then
            st.scene_step = 8
            st.seq_timer = 0
        end
    elseif st.scene_step == 8 then
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer >= 180 then
            st.scene_step = 9
            st.seq_timer = 0
            for i = 1, #st.cast do
                local a = st.cast[i]
                a.pose = (a.role == "friend") and UNSEL_MAP[1] or 4
            end
        end
    elseif st.scene_step == 9 then
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer >= 30 then
            st.scene_step = 10
            st.seq_timer = 0
            for i = 1, #st.cast do
                local a = st.cast[i]
                a.pose = (a.role == "friend") and UNSEL_MAP[2] or 5
            end
            st.lightning_active = true
            st.beam_state = "flash_white"
            st.beam_step = 1
            st.beam_timer = 0
            play_cue("se.cutscene_flash")
        end
    elseif st.scene_step == 11 then
        st.pillar_float_q = st.pillar_float_q + 0.125
        for i = 1, 2 do
            if st.cast[i] then
                st.cast[i].y = 120 + st.pillar_float_q - st.bg1_y
            end
        end
        st.pillar_y = 152 + st.pillar_float_q - st.bg1_y
    elseif st.scene_step == 12 then
        -- Pan camera down (bg1_y: 0 -> -52) as emerald pillars hover.
        if st.bg1_y > -52 then
            st.bg1_y = math.max(-52, st.bg1_y - 0.5)
            st.friend_dy = st.friend_dy + 0.25
        else
            st.scene_step = 13
            st.seq_timer = 0
            st.sparkle_idx = 1
            st.sparkle_timer = 0
            spawn_sparkle(st, 1)
        end
        st.pillar_y = 152 - st.bg1_y
    elseif st.scene_step == 13 or st.scene_step == 14 then
        -- Pan camera back up (bg1_y: -52 -> 0) and spawn 14 sparkles.
        if st.bg1_y < 0 then
            st.bg1_y = math.min(0, st.bg1_y + 0.5)
            st.friend_dy = math.max(0, st.friend_dy - 0.5)
        elseif st.scene_step == 13 then
            st.scene_step = 14
            st.beam_state = "closing_flashes"
            st.beam_step = 1
            st.beam_timer = 0
        end
        st.pillar_y = 152 - st.bg1_y
        for i = 1, 2 do
            if st.cast[i] then
                st.cast[i].y = 120 - st.bg1_y
            end
        end
        st.sparkle_timer = st.sparkle_timer + 1
        local nxt_int = SPARKLE_INTERVALS[st.sparkle_idx] or 30
        if st.sparkle_idx < 14 and st.sparkle_timer >= nxt_int then
            st.sparkle_timer = 0
            st.sparkle_idx = st.sparkle_idx + 1
            spawn_sparkle(st, st.sparkle_idx)
        elseif st.sparkle_idx >= 14 then
            for i = 1, 2 do
                if st.cast[i] then st.cast[i].pose = 6 end
            end
            st.scene_step = 16
            st.seq_timer = 0
        end
    elseif st.scene_step == 16 then
        st.seq_timer = st.seq_timer + 1
        if st.seq_timer == 240 then
            for i = 1, 2 do
                if st.cast[i] then st.cast[i].pose = 7 end
            end
        elseif st.seq_timer >= 360 and not st.tornado_photo then
            st.tornado_photo = { x = -50, y = 60, variant = 0, timer = 0, flash = 0 }
        end
        if st.tornado_photo then
            local tp = st.tornado_photo
            if tp.x < 30 then
                tp.x = math.min(30, tp.x + 1)
            end
            if tp.y > 40 then
                tp.y = math.max(40, tp.y - 0.25)
            end
            tp.timer = tp.timer + 1
            if tp.timer == 120 then
                for i = 1, #st.cast do
                    local a = st.cast[i]
                    if a.role == "friend" then a.pose = UNSEL_MAP[4] end
                end
            elseif tp.timer == 180 then
                tp.variant = 1
            elseif tp.timer == 210 then
                tp.variant = 2
                play_cue("se.photo_camera")
            elseif tp.timer >= 228 then
                tp.flash = tp.flash + 1
                local bldy = math.min(16, tp.flash)
                ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
                if bldy >= 16 then
                    st.sub_scene = "photo"
                    st.sub_phase = "wait_flash"
                    st.sub_timer = 0
                    st.sparkles = {}
                    st.tornado_photo = nil
                    st.pillar_active = false
                    ctx:set_bgcnt(0, BGCNT_PHOTO)
                    ctx:bg_load_tilemap(0, TM_PHOTO_COLOR, 0x0000, 0xB000, 4, 32, 32)
                    return
                end
            end
        end
    end

    -- Pillar segments slide in until complete
    if st.pillar_rising then
        if st.pillar_x > 240 then
            local rem = math.floor(st.pillar_x - 240)
            if rem > 15 then
                st.pillar_x = st.pillar_x - 16
                st.pillar_seg_offset = st.pillar_seg_offset + 1
            end
        end
        local spd = (st.scene_step == 6 or st.scene_step == 2 or st.scene_step == 3 or st.scene_step == 4 or st.scene_step == 5) and 2.0625 or 1.0
        st.pillar_x = st.pillar_x + spd
        if st.pillar_seg_offset + 15 > 32 and st.pillar_rising then
            -- All segments placed; keep crystals visible
            st.crystals_visible = true
            st.pillar_rising = false
            st.pillar_x = 240
        end
    end

    update_sparkles(st)
    draw_actors_and_pillars(ctx, st, ox, oy)
end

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
            if st.tornado_flyby.x <= -210 then
                st.tornado_flyby = nil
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

        if is_true then
            if current_music() ~= "mus.ending_a_copy" then
                if ctx.stop_all_audio then ctx:stop_all_audio() end
                play_music("mus.ending_a_copy", true)
            end
        else
            if ctx.stop_all_audio then ctx:stop_all_audio() end
            play_music("mus.credits_epilogue", true)
        end

        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_WIN0_ON)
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

        if st.frame >= 24 and is_start_pressed() then
            finish_to_next(ctx, st)
            return
        end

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
