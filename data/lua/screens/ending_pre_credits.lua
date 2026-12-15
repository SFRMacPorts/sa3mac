-- Vanilla Sonic Advance 3 Pre-Credits Cutscene (screens/ending_pre_credits.lua).
-- Replaces the C pre-credits task in credits_related.c (CreatePreCreditsCutscene).
--
-- Params:
--   mode / mode_id : 0 = Normal Ending pre-credits (also TOUR_PRE_CREDITS),
--                    1+ = True Ending pre-credits (follows ending_sequence mode 0)
--   ending_id      : optional ending id from sa3.endings
--   credits_id     : optional credits id (defaults to "vanilla_credits"; false skips)
--   next_screen    : optional screen id after credits (defaults to "title")

local DISPCNT_MODE_0  = 0x0000
local DISPCNT_OBJ_1D  = 0x0040
local DISPCNT_BG0_ON  = 0x0100
local DISPCNT_BG1_ON  = 0x0200
local DISPCNT_OBJ_ON  = 0x1000

-- Vanilla GBA BGCNT settings:
--   BG0: TXT256x512 | SCREENBASE(13) | CHARBASE(1) | PRIORITY(3) = 0x8D07 (TM 306 sunset sky)
--   BG1: TXT256x256 | SCREENBASE(5)  | CHARBASE(0) | PRIORITY(1) = 0x0501 (TM 305 Master Emerald Altar, 32x32)
local BGCNT_SKY   = 0x8D07
local BGCNT_ALTAR = 0x0501

local TM_MASTER_EMERALD_ALTAR = 305 -- 0x131 (32x32 tilemap; Master Emerald painted on dais)
local TM_ALTAR_EMERALD_BG     = 306 -- 0x132 (32x64 tilemap; sunset cloud horizon in rows 0..27)

local BLDCNT_NONE        = 0x0000
local BLDCNT_LIGHTEN_ALL = 0x00BF -- BLDCNT_EFFECT_LIGHTEN | BLDCNT_TGT1_ALL
local BLDCNT_DARKEN_ALL  = 0x00FF -- BLDCNT_EFFECT_DARKEN  | BLDCNT_TGT1_ALL

-- Vanilla cutscene animations per character (gUnknown_080D99DC..080D9B1C).
local VANILLA_POSES = {
    sonic = {
        idle  = { 0, 0 },
        shock = { 1475, 0 },
        react = { 1476, 0 },
        run   = { 8, 1 },
    },
    tails = {
        idle  = { 326, 0 },
        shock = { 1477, 0 },
        react = { 1478, 0 },
        run   = { 334, 1 },
    },
    knuckles = {
        idle  = { 489, 0 },
        shock = { 1473, 0 },
        react = { 1474, 0 },
        run   = { 497, 1 },
    },
    cream = {
        idle  = { 163, 0 },
        shock = { 1469, 0 },
        react = { 1470, 0 },
        run   = { 171, 1 },
    },
    amy = {
        idle  = { 652, 0 },
        shock = { 1467, 0 },
        react = { 1468, 0 },
        run   = { 660, 1 },
    },
    cheese = {
        idle  = { 815, 0 },
        shock = { 1471, 0 },
        react = { 1472, 0 },
        run   = { 816, 0 },
    },
}

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function lerp(a, b, t)
    return a + (b - a) * clamp(t, 0.0, 1.0)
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
    if preset then
        return preset
    end
    local def = sa3 and sa3.characters and sa3.characters.get and sa3.characters.get(char_id)
    local anims = (type(def) == "table" and type(def.animations) == "table") and def.animations or nil
    if anims then
        local idle_a, idle_v = unpack_anim_ref(anims.idle, nil, 0)
        local look_a, look_v = unpack_anim_ref(anims.look_up or anims.await_input_a or anims.idle, idle_a, idle_v)
        local run_a, run_v   = unpack_anim_ref(anims.run or anims.idle, idle_a, idle_v)
        if idle_a then
            return {
                idle  = { idle_a, idle_v },
                shock = { look_a or idle_a, look_v or idle_v },
                react = { look_a or idle_a, look_v or idle_v },
                run   = { run_a or idle_a, run_v or idle_v },
            }
        end
    end
    return nil
end

local function build_cast(ctx)
    local leader_id, partner_id = "sonic", "tails"
    if ctx.team_chars then
        local l, p = ctx:team_chars()
        if type(l) == "string" and l ~= "" then leader_id = l end
        if type(p) == "string" and p ~= "" then partner_id = p end
    end

    local cast = {}
    local seen = {}

    local function add_actor(id, role)
        if not id or id == "" or seen[id] then
            return
        end
        local poses = resolve_char_poses(id)
        if not poses then
            return
        end
        seen[id] = true
        cast[#cast + 1] = {
            id = id,
            role = role,
            poses = poses,
        }
    end

    add_actor(leader_id, "leader")
    add_actor(partner_id, "partner")

    -- Gather up to 3 remaining enabled characters as altar friends (mod-safe).
    if sa3 and sa3.characters and sa3.characters.list then
        local list = sa3.characters.list()
        if type(list) == "table" then
            local friends = 0
            for i = 1, #list do
                local cid = list[i]
                if type(cid) == "table" then
                    cid = cid.id
                end
                if type(cid) == "string" and cid ~= "" and not seen[cid] then
                    add_actor(cid, "friend")
                    friends = friends + 1
                    if friends >= 3 then
                        break
                    end
                end
            end
        end
    end

    -- Include Cheese fluttering beside Cream whenever Cream is in the cast.
    local has_cream = seen["cream"] == true
    return cast, has_cream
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

local TOTAL_FRAMES = 960
local FADE_OUT_LEN = 36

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

        local cast, has_cream = build_cast(ctx)
        local vw, vh = 240, 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
        end

        ctx.state = {
            mode = mode,
            ending_id = ending_id,
            credits_id = credits_id,
            next_screen = next_screen,
            frame = 0,
            fade_out_frame = -1,
            cast = cast,
            has_cream = has_cream,
            vw = vw,
            vh = vh,
            done = false,
        }

        -- Start the authentic SA3 pre-credits epilogue theme on the hosted music player
        -- so it never overlaps on a free polyphonic voice. In True Ending (mode ~= 0),
        -- continue mus.ending_a_copy seamlessly if already playing from ending_sequence(0).
        if mode ~= 0 then
            if current_music() ~= "mus.ending_a_copy" then
                if ctx.stop_all_audio then
                    ctx:stop_all_audio()
                end
                play_music("mus.ending_a_copy", true)
            else
                play_music("mus.ending_a_copy", false)
            end
        else
            if ctx.stop_all_audio then
                ctx:stop_all_audio()
            end
            play_music("mus.credits_epilogue", true)
        end

        -- Configure GBA Mode 0 layers with clean single-screenbase BG1 (256x256)
        -- and 256x512 BG0 sunset sky, keeping all scroll values strictly inside
        -- valid tilemap bounds so no uninitialized edge tiles ever appear.
        ctx:set_dispcnt(DISPCNT_MODE_0 | DISPCNT_OBJ_1D | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON)
        ctx:set_bgcnt(0, BGCNT_SKY)
        ctx:set_bgcnt(1, BGCNT_ALTAR)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_clear_tilemap(1, 0, 0x20)
        ctx:bg_load_tilemap(0, TM_ALTAR_EMERALD_BG, 0x4000, 0x6800, 0, 32, 64)
        ctx:bg_load_tilemap(1, TM_MASTER_EMERALD_ALTAR, 0x0000, 0x2800, 1, 32, 32)
        ctx:bg_scroll(0, 8, 48)
        ctx:bg_scroll(1, 8, 80)

        -- Start faded to black for smooth reveal.
        ctx:set_blend(BLDCNT_DARKEN_ALL, 0, 16)
    end,

    update = function(ctx)
        local st = ctx.state
        if not st or st.done then
            return
        end

        local f = st.frame
        local vw, vh = st.vw or 240, st.vh or 160
        if ctx.viewport then
            vw, vh = ctx:viewport()
            st.vw, st.vh = vw, vh
        end
        local ox = (vw - 240) // 2
        local oy = (vh - 160) // 2

        -- Allow player to skip with START after initial reveal (never triggered in 0-input tours).
        if st.fade_out_frame < 0 and f >= 24 and is_start_pressed() then
            st.fade_out_frame = 0
        end

        -- Auto-transition to ending_sequence after frame 960 (keeps frame 890 tour capture crisp).
        if st.fade_out_frame < 0 and f >= TOTAL_FRAMES then
            st.fade_out_frame = 0
        end

        -- Trigger timed vanilla SFX beats.
        if f == 240 then
            play_cue("se.cutscene_rumble")
        elseif f == 265 then
            play_cue("se.cutscene_flash")
        elseif f == 465 then
            play_cue("se.cutscene_warp")
        elseif f == 610 then
            play_cue("se.cutscene_sparkle")
        elseif f == 815 then
            play_cue("se.photo_camera")
        end

        -- Compute BG0 (sunset sky) and BG1 (Master Emerald Altar) scroll positions.
        -- Valid clean bounds:
        --   BG0 (TM 306): horizontal wraps seamlessly (256px clouds); vertical kept in [8, 52]
        --                 so only the sunset cloud sky is visible (never lower map rows).
        --   BG1 (TM 305): 256x256 single screenbase; X kept in [2, 14] (240px viewport fits
        --                 100% inside 256px width) and Y kept in [64, 84] (no bottom wrap).
        local sky_x = (8 + math.floor(f * 0.12)) % 256
        local sky_y = 48
        local altar_x = 8
        local altar_y = 80

        if f < 160 then
            -- Beat 1 (frames 0..160, covers frame 60): Gentle reveal as the team runs onto the Altar.
            local t = f / 160.0
            local ease = 1.0 - (1.0 - t) * (1.0 - t)
            altar_x = math.floor(lerp(14, 8, ease))
            altar_y = math.floor(lerp(68, 80, ease))
            sky_y = math.floor(lerp(36, 48, ease))
        elseif f < 460 then
            -- Beat 2 (frames 160..460, covers frame 300): Emerald surge rumble & light pulse.
            local shake = 0
            if f >= 240 and f < 310 then
                shake = ((f % 4) < 2) and 2 or -2
            end
            altar_x = clamp(8 + shake, 2, 14)
            altar_y = 80 + math.floor(math.sin(f * 0.06) * 2)
            sky_y = math.floor(lerp(48, 30, (f - 160) / 300.0))
        elseif f < 740 then
            -- Beat 3 (frames 460..740, covers frame 600): Sweeping upward gaze into golden clouds.
            local t = (f - 460) / 280.0
            local wave = math.sin(t * math.pi)
            altar_x = 8
            altar_y = math.floor(80 - wave * 14)
            sky_y = math.floor(30 - wave * 20)
        else
            -- Beat 4 (frames 740..960, covers frame 890): Peaceful reunion tableau on the Altar.
            local t = clamp((f - 740) / 80.0, 0.0, 1.0)
            altar_x = 8
            altar_y = 80 + math.floor(math.sin(f * 0.03) * 1.5)
            sky_y = math.floor(lerp(30, 48, t))
        end

        sky_y = clamp(sky_y, 8, 52)
        altar_x = clamp(altar_x, 2, 14)
        altar_y = clamp(altar_y, 64, 84)

        ctx:bg_scroll(0, (sky_x - ox) % 256, (sky_y - oy) % 512)
        ctx:bg_scroll(1, (altar_x - ox) % 256, (altar_y - oy) % 256)

        -- Blend / flash / fade state.
        if st.fade_out_frame >= 0 then
            local bldy = math.min(16, (st.fade_out_frame * 16) // FADE_OUT_LEN)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
        elseif f < 32 then
            local bldy = math.max(0, 16 - (f * 16) // 32)
            ctx:set_blend(BLDCNT_DARKEN_ALL, 0, bldy)
        elseif f >= 265 and f < 305 then
            -- Emerald surge flash.
            local dt = f - 265
            local bldy = (dt < 12) and ((dt * 14) // 12) or math.max(0, 14 - ((dt - 12) * 14) // 28)
            ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
        elseif f >= 815 and f < 835 then
            -- Subtle reunion camera flash (cleanly back to 0 well before frame 890).
            local dt = f - 815
            local bldy = (dt < 6) and ((dt * 10) // 6) or math.max(0, 10 - ((dt - 6) * 10) // 14)
            ctx:set_blend(BLDCNT_LIGHTEN_ALL, 0, bldy)
        else
            ctx:set_blend(BLDCNT_NONE, 0, 0)
        end

        -- Anchor character positions to the Altar's subtle motion (TM 305 already renders the Master Emerald).
        local altar_shift_x = (8 - altar_x)
        local altar_shift_y = (80 - altar_y)

        -- Draw the cast (active team + up to 3 enabled friends) gathered on the Altar steps.
        local slots = {
            -- Leader & partner stand foreground left/right of the Altar staircase.
            { x = 84,  y = 122, flip = false },
            { x = 156, y = 122, flip = true  },
            -- Friends gathered on the Altar dais & steps.
            { x = 52,  y = 118, flip = false },
            { x = 188, y = 118, flip = true  },
            { x = 120, y = 132, flip = false },
        }

        local pose_key = "idle"
        if f >= 245 and f < 460 then
            pose_key = "shock"
        elseif f >= 460 and f < 740 then
            pose_key = (f % 120 < 60) and "react" or "run"
        elseif f >= 740 then
            pose_key = (f % 160 < 80) and "react" or "idle"
        end

        local cast = st.cast or {}
        local cream_x, cream_y = nil, nil
        for i = 1, #cast do
            local actor = cast[i]
            local slot = slots[i] or slots[#slots]
            local poses = actor.poses
            local pair = poses[pose_key] or poses.idle

            local ax = ox + slot.x + altar_shift_x
            local ay = oy + slot.y + altar_shift_y
            local flip_h = slot.flip

            -- Smooth entrance run for leader/partner during Beat 1.
            if f < 90 and (i == 1 or i == 2) then
                local t = f / 90.0
                local start_x = (i == 1) and -12 or 252
                ax = ox + math.floor(lerp(start_x, slot.x, t)) + altar_shift_x
                pair = poses.run or poses.idle
            elseif f >= 460 and f < 740 and (i == 1 or i == 2) then
                -- Energetic celebratory hop during Beat 3.
                local hop = math.abs(math.sin((f - 460) * 0.12 + i)) * 8
                ay = ay - math.floor(hop)
            end

            ctx:draw_gba_sprite(pair[1], pair[2] or 0, ax, ay, {
                key = "pre_cast_" .. i,
                flip_h = flip_h,
                priority = 1,
                oam_flags = 0x100 + i * 0x10,
            })

            if actor.id == "cream" then
                cream_x = ax + (flip_h and 14 or -14)
                cream_y = ay - 16 + math.floor(math.sin(f * 0.14) * 3)
            end
        end

        if st.has_cream and cream_x then
            local ch_pose = VANILLA_POSES.cheese[pose_key] or VANILLA_POSES.cheese.idle
            ctx:draw_gba_sprite(ch_pose[1], ch_pose[2], cream_x, cream_y, {
                key = "pre_cheese",
                priority = 1,
                oam_flags = 0x160,
            })
        end

        -- Advance timers and chain to ending_sequence when fade-out completes.
        if st.fade_out_frame >= 0 then
            st.fade_out_frame = st.fade_out_frame + 1
            if st.fade_out_frame > FADE_OUT_LEN then
                st.done = true
                local next_mode = (st.mode ~= 0) and 11 or 1
                local next_params = {
                    mode = next_mode,
                    mode_id = next_mode,
                    ending_id = st.ending_id,
                    credits_id = st.credits_id,
                    next_screen = st.next_screen,
                }
                ctx:close("none")
                if sa3 and sa3.screens and sa3.screens.open then
                    sa3.screens.open("ending_sequence", next_params, 0x100)
                end
                return
            end
        end

        st.frame = f + 1
    end,

    destroy = function(ctx)
        if ctx.state then
            ctx.state.done = true
        end
    end,
}
