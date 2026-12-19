-- Vanilla Sonic Advance 3 Special Stage (pure Lua on `sa3.special_stage`).
--
-- Full, faithful Lua implementation of the 3D Tornado rotating-floor Special
-- Stage across all 7 zones (Lap 1 & Lap 2 ring targets, Mode-7 HBlank floor &
-- sky, Tornado swoop/roll/boost physics, course objects from `misc_store`,
-- badnik homing missiles, 6-orb ring boosters, scattered rings, explosions,
-- HUD banners, Pause, Results screen, Special Stage Select retry flow, and
-- campaign collectible/emerald rewards via `sa3.emeralds` / `sa3.save`).
--
-- Mods can tune parameters via `sa3.special_stage.overwrite("vanilla_special", { tunables = ... })`
-- or replace this stage with completely arbitrary Lua via `sa3.special_stage.replace(...)`
-- or per-world `special_stage = "<custom_id>"`.

-- ============================== Integer Helpers ==============================

local function asr(v, n)
    return v // (1 << n)
end

local function cdiv(a, b)
    if b == 0 then
        return 0
    end
    local q = math.abs(a) // math.abs(b)
    if (a < 0) ~= (b < 0) then
        return -q
    end
    return q
end

local function s16(v)
    v = v & 0xFFFF
    if v >= 0x8000 then
        v = v - 0x10000
    end
    return v
end

local function u16(v)
    return v & 0xFFFF
end

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

-- ============================== Vanilla Tables ==============================

local WORLD_IDS = {
    [0] = "route_99",
    [1] = "sunset_hill",
    [2] = "ocean_base",
    [3] = "toy_kingdom",
    [4] = "twinkle_snow",
    [5] = "cyber_track",
    [6] = "chaos_angel",
}

local DEFAULT_RING_REQUIREMENTS = {
    [0] = { 80, 160 },
    [1] = { 80, 160 },
    [2] = { 90, 180 },
    [3] = { 90, 180 },
    [4] = { 100, 200 },
    [5] = { 110, 220 },
    [6] = { 120, 260 },
}

local FLOOR_TILEMAPS = {
    [0] = 434, [1] = 435, [2] = 436, [3] = 437, [4] = 438, [5] = 439, [6] = 440,
}

local EMERALD_PAL_ANIMS = {
    [0] = 1145, [1] = 1147, [2] = 1148, [3] = 1149, [4] = 1150, [5] = 1151, [6] = 1152,
}

-- GBA hardware register constants
local DISPCNT_MODE2        = 0x1C42 -- MODE_2 | OBJ_1D_MAP | BG2_ON | BG3_ON | OBJ_ON
local DISPCNT_MODE2_OBJWIN = 0x9C42 -- DISPCNT_MODE2 | OBJWIN_ON
local DISPCNT_MODE0_RES    = 0x1240 -- MODE_0 | OBJ_1D_MAP | BG1_ON | OBJ_ON
local BGCNT_FLOOR          = 0xF086 -- 0xD086 | BGCNT_WRAP (0x2000)
local BGCNT_TORNADO        = 0x1C80
local BGCNT_RESULTS        = 0x0703 -- SCREENBASE(7) | CHARBASE(0) | PRIORITY(3)
local WINOUT_FADE          = 0x103F -- WINOUT_WINOBJ_OBJ | WINOUT_WIN01_ALL

-- Sprite animation IDs (verified against include/constants/animations.h)
local ANIMATION_RING_COLLECT_FX = 1116
local ANIMATION_RING            = 1117
local ANIMATION_TXT_SP_STAGE    = 1120
local ANIMATION_ASCII           = 1122
local ANIMATION_MULTIPLIER      = 1123
local ANIMATION_RING_BACKDROP   = 1124
local ANIMATION_RESULT_MESSAGES = 1133
local ANIMATION_START_BANNER    = 1137
local ANIMATION_IRON_BALL       = 1139
local ANIMATION_BADNIK_PROJ     = 1140
local ANIMATION_RING_BOOSTER    = 1141
local ANIMATION_MISSILE_BADNIK  = 1142
local ANIMATION_NOTIF_DIGITS    = 1143
local ANIMATION_NOTIF_WORDS     = 1144
local ANIMATION_EMERALD         = 1145
local ANIMATION_EXPLOSION       = 1146
local ANIMATION_DISCLAIMERS     = 1153

local ASCII_ZERO_VARIANT   = 16 -- ANIMATION_ASCII_CHAR('0') == ('0' - '!' + 1)

-- Sprite frameFlags
local SF_X_FLIP     = 0x0400
local SF_Y_FLIP     = 0x0800
local SF_PRIO_1     = 0x1000
local SF_PRIO_3     = 0x3000
local SF_AFFINE_3D  = 0xC1060
local SF_SCATTER_3D = 0xC0060
local SF_INTRO_TF   = 0x1070

-- Notification digit/word lookup (0..9 = digits, 10 = GET, 11 = RINGS, 12 = GOOD!, 13 = BAD!)
local NOTIF_INFO = {
    [0]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 9 },
    [1]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 0 },
    [2]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 1 },
    [3]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 2 },
    [4]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 3 },
    [5]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 4 },
    [6]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 5 },
    [7]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 6 },
    [8]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 7 },
    [9]  = { anim = ANIMATION_NOTIF_DIGITS, variant = 8 },
    [10] = { anim = ANIMATION_NOTIF_WORDS,  variant = 0 }, -- "GET"
    [11] = { anim = ANIMATION_NOTIF_WORDS,  variant = 1 }, -- "RINGS"
    [12] = { anim = ANIMATION_NOTIF_WORDS,  variant = 2 }, -- "GOOD!"
    [13] = { anim = ANIMATION_NOTIF_WORDS,  variant = 3 }, -- "BAD!"
}

-- B-spline control tables (exact vanilla SA3 curves)
local BANNER_SPLINE = {
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x0384, 0x03C2, 0x0400, 0x043E, 0x047C, 0x0800, 0x0800, 0x0800,
    0x0800, 0x0800, 0x0800, 0x0800, 0x0800, 0x0802,
}

local BANNER_X = {
    [1] = { -436, -404, -388, -372, -336 }, -- 3-digit target
    [2] = { -436, -500, -396, -384, -336 }, -- 2-digit target
}
local BANNER_Y = { 60, 80, 80, 80, 100 }

local SWOOP_ROLL  = { 0x0000, 0x0000, 0x0000, 0x0400, 0x0400, 0x0400, 0x0400, 0x0400 }
local SWOOP_X     = { 0x0000, 0x0000, 0x007C, 0x007C, 0x0000, 0x0040, 0x0040, 0x0040 }
local SWOOP_ALT   = { 0x01E0, 0x0190, 0x0140, 0x0028, 0x0078, 0x00F0, 0x0140, 0x01E0 }
local SWOOP_SCALE = { 0x0800, 0x0200, 0x0080, 0x0080, 0x0202, 0x0202, 0x0202, 0x0202 }

-- Sonic baseline 21-slot Tornado animation table (flags: 1 = X_FLIP, 2 = Y_FLIP).
-- Character-specific anims from `ss:character_info` override `anim` & `variant`.
local DEFAULT_TORNADO_ANIMS = {
    [0]  = { anim = 146, variant = 0, speed = 16, flags = 0 }, -- idle
    [1]  = { anim = 148, variant = 0, speed = 16, flags = 1 }, -- walk left (X_FLIP)
    [2]  = { anim = 148, variant = 0, speed = 16, flags = 0 }, -- walk right
    [3]  = { anim = 149, variant = 0, speed = 16, flags = 0 }, -- jump
    [4]  = { anim = 150, variant = 0, speed = 16, flags = 0 }, -- hurt / tripping_2
    [5]  = { anim = 147, variant = 0, speed = 16, flags = 0 }, -- boost
    [6]  = { anim = 147, variant = 1, speed = 16, flags = 0 }, -- boost end
    [7]  = { anim = 103, variant = 0, speed = 16, flags = 0 }, -- fall / died
    [8]  = { anim = 103, variant = 0, speed = 16, flags = 0 }, -- fall done
    [9]  = { anim = 146, variant = 0, speed = 16, flags = 0 }, -- lap 1 check approach
    [10] = { anim = 151, variant = 0, speed = 16, flags = 0 }, -- lap 1 pass
    [11] = { anim = 151, variant = 1, speed = 16, flags = 0 }, -- lap 1 pass alt
    [12] = { anim = 156, variant = 0, speed = 16, flags = 0 }, -- lap 1 fail
    [13] = { anim = 156, variant = 0, speed = 16, flags = 0 }, -- lap 1 fail done
    [14] = { anim = 146, variant = 0, speed = 16, flags = 0 }, -- lap 2 check approach
    [15] = { anim = 151, variant = 0, speed = 16, flags = 0 }, -- lap 2 pass 1
    [16] = { anim = 151, variant = 0, speed = 16, flags = 0 }, -- lap 2 pass 2
    [17] = { anim = 153, variant = 0, speed = 16, flags = 0 }, -- lap 2 emerald grab
    [18] = { anim = 153, variant = 0, speed = 16, flags = 0 }, -- lap 2 emerald done
    [19] = { anim = 156, variant = 0, speed = 16, flags = 0 }, -- lap 2 fail
    [20] = { anim = 156, variant = 0, speed = 16, flags = 0 }, -- lap 2 fail done
}

-- ============================== Helper Builders ==============================

local function get_ring_target(st, lap)
    local req = st.ring_requirements[st.zone] or st.ring_requirements[st.zone + 1] or DEFAULT_RING_REQUIREMENTS[st.zone]
    if type(req) == "table" then
        return math.floor(tonumber(req[lap]) or DEFAULT_RING_REQUIREMENTS[st.zone][lap])
    end
    return DEFAULT_RING_REQUIREMENTS[st.zone][lap]
end

local function build_tornado_anims(char_info)
    local anims = {}
    local src = char_info and char_info.tornado_anims
    for i = 0, 20 do
        local base = DEFAULT_TORNADO_ANIMS[i]
        local entry = {
            anim = base.anim,
            variant = base.variant,
            speed = base.speed,
            flags = base.flags,
        }
        if type(src) == "table" then
            local ov = src[i + 1]
            if type(ov) == "table" and ov.anim ~= nil and ov.anim >= 0 then
                entry.anim = ov.anim
                entry.variant = ov.variant or 0
            end
        end
        anims[i] = entry
    end
    return anims
end

local function anim_entry_flags(entry, base_flags)
    local f = base_flags
    if (entry.flags & 1) ~= 0 then
        f = f | SF_X_FLIP
    end
    if (entry.flags & 2) ~= 0 then
        f = f | SF_Y_FLIP
    end
    return f
end

local function is_player_grounded(state)
    return (state <= 2) or (state == 5)
end

local function get_horizon_shift_y(alt_y, vh)
    return cdiv((30 - asr(alt_y, 10)) * vh, 160)
end

local function split_digits(n)
    n = clamp(math.floor(n), 0, 999)
    local h = n // 100
    local t = (n // 10) % 10
    local o = n % 10
    return h, t, o
end

-- ============================== Ring & Hazard Effects ==============================

local function spawn_scattered_rings(st, ss, count_req)
    local p = st.player
    local t = st.tornado
    local count = count_req
    if count == -1 then
        count = st.rings
        if count > 8 then
            count = 8
        end
    end
    local base_x = st.cam_x + ((120 - p.screen_x) << 14)
    local base_y = p.y
    local base_z = 0x7900 - ((p.alt_y - 0x1400) * 2)
    st.scatter_y_off = asr(t.alt_y - p.alt_y, 8)

    for i = 1, 8 do
        local slot = st.scattered_rings[i]
        if i <= count then
            local ang = (st.orbit_angle + ((i - 1) << 7)) & 0x3FF
            local sv = asr(ss:sin(ang), 7)
            slot.x = base_x
            slot.y = base_y
            slot.z = base_z
            slot.vx = sv
            slot.vy = 0xA0
            slot.vz = ang + 0x500
            slot.az = -0xA0
            slot.active = true
            slot.age = 0
        else
            slot.active = false
        end
    end
end

local function add_rings(st, ss, amount)
    local p = st.player
    if p.boost_timer ~= 0 then
        p.mult_popup_timer = 60
    end
    st.rings = clamp(st.rings + amount, 0, 999)
    ss:play_sound("se.ring_old_2")
end

local function lose_rings(st, ss, amount)
    spawn_scattered_rings(st, ss, -1)
    st.rings = clamp(st.rings - amount, 0, 999)
end

local function hurt_player(st, ss, loss)
    local p = st.player
    if p.invuln == 0 and not p.pending_hit then
        p.pending_hit = true
        if st.rings > 0 then
            local actual = loss
            if st.rings < loss then
                actual = st.rings
            end
            lose_rings(st, ss, actual)
            ss:play_sound("se.lost_rings")
        end
    end
end

local function trigger_boost(st)
    local p = st.player
    if p.invuln == 0 and not p.pending_fall then
        p.pending_boost = true
    end
end

local function spawn_explosion(st, x_q16, y_q16, z_q12)
    for i = 1, 4 do
        local ex = st.explosions[i]
        if ex.timer <= 0 then
            ex.x = x_q16
            ex.y = y_q16
            ex.z = z_q12
            ex.timer = 4
            return
        end
    end
end

local function spawn_badnik_projectile(st, x_q16, y_q16, z_q12)
    local p = st.player
    local target_x = st.cam_x + ((120 - p.screen_x) << 14)
    for i = 1, 4 do
        local pr = st.projectiles[i]
        if not pr.active then
            pr.x = x_q16
            pr.y = y_q16
            pr.z = z_q12
            pr.vx = asr((target_x - x_q16) * 0x23, 11)
            pr.vy = asr(p.y - (y_q16 - (0x68C4 << 8)), 6)
            pr.vz = asr((0x8C00 - asr(z_q12, 4)) - p.alt_y, 2)
            pr.active = true
            return
        end
    end
end

-- ============================== 3D Gameplay Setup ==============================

local function init_gameplay_scene(st, ss)
    local vw, vh, cx, cy = ss:viewport()
    st.cam_x = 0x02000000
    st.cam_y = 0x00640000
    st.angle10 = 0x200 -- 180 deg facing forward down the track
    st.floor_scroll_z = 0
    st.phase_state = 2
    st.timer = 0
    st.rings = 0
    st.rings_required = get_ring_target(st, 1)
    st.rings_met = false
    st.orbit_angle = 0
    st.osc_angle = 0
    st.scatter_parity = 0
    st.scatter_y_off = 0
    st.course_cursor = 1

    -- Load BG2 rotating floor/sky tilemap for this zone
    local floor_tm = FLOOR_TILEMAPS[st.zone] or 434
    ss:set_mode(DISPCNT_MODE2)
    ss:set_bgcnt(2, BGCNT_FLOOR)
    ss:set_bgcnt(3, BGCNT_TORNADO)
    ss:set_bg_scroll(2, 0, 0)
    ss:set_bg_scroll(3, 0, 0)
    ss:set_bg(2, floor_tm, 1, 16, 0x80, 0x80, 2)
    ss:pad_affine_tilemap_edges(16)

    -- Character special-stage animations
    local char_info = ss:character_info(st.character_index)
    st.char_info = char_info
    st.tornado_anims = build_tornado_anims(char_info)

    -- Player state (matches SpecialStagePlayerState)
    local hud_icon = (char_info and char_info.hud_icon) or { anim = 154, variant = 0 }
    local idle_anim = st.tornado_anims[0]
    local p_spr = ss:sprite(idle_anim.anim, idle_anim.variant, {
        frame_flags = anim_entry_flags(idle_anim, SF_PRIO_1),
        oam_order = 9,
        anim_speed = idle_anim.speed,
    })
    local mult_spr = ss:sprite(ANIMATION_MULTIPLIER, 0, {
        frame_flags = SF_PRIO_1,
        oam_order = 4,
        anim_speed = 16,
    })
    local emerald_icon_spr = ss:sprite(hud_icon.anim or 154, hud_icon.variant or 0, {
        frame_flags = SF_PRIO_1,
        oam_order = 8,
        anim_speed = 16,
    })

    st.player = {
        x = 512 << 16,
        y = 100 << 16,
        alt_y = 0,
        vx = 0,
        vz = 0,
        screen_x = 120,
        screen_y = 120,
        state = 0,
        prev_state = 0,
        state_timer = 0,
        boost_timer = 0,
        boost_end_timer = 0,
        ring_mult = 1,
        invuln = 0,
        at_edge = false,
        pending_hit = false,
        pending_boost = false,
        pending_fall = false,
        mult_popup_timer = 0,
        last_anim_idx = -1,
        intro_done = false,
        spr = p_spr,
        mult_spr = mult_spr,
        emerald_icon_spr = emerald_icon_spr,
    }

    -- Tornado state (matches SpecialStageCameraState)
    st.tornado = {
        x = 512 << 16,
        y = 100 << 16,
        alt_y = 0x7800,
        roll = 0,
        scale = 0x18000,
        spin_vel = 0,
        spring_y = 0,
        spring_vy = 0,
        boost_state = 0,
        swoop_timer = 0,
        anim_tick = 1,
        intro_done = false,
    }
    ss:play_sound("se.special_stage.ring")

    -- Course objects from misc_store (`special_stage/zone_N.lua`)
    local objs = ss:course_objects(st.zone) or {}
    st.course_objects = objs
    st.objects_ready = false
    st.obj_state = {}
    for i = 1, #objs do
        local o = objs[i]
        if o.id ~= nil and o.id >= 0 then
            st.obj_state[o.id] = 1
        end
    end

    -- Shared object template sprites (matches SpecialStageObjectLayer)
    st.obj_sprites = {
        ring       = ss:sprite(ANIMATION_RING, 0, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        ring5      = ss:sprite(ANIMATION_RING, 5, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        iron_ball  = ss:sprite(ANIMATION_IRON_BALL, 0, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        booster    = ss:sprite(ANIMATION_RING_BOOSTER, 0, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        badnik     = ss:sprite(ANIMATION_MISSILE_BADNIK, 0, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        proj       = ss:sprite(ANIMATION_BADNIK_PROJ, 0, { frame_flags = SF_PRIO_3, oam_order = 14 }),
        explosion  = ss:sprite(ANIMATION_EXPLOSION, 0, { frame_flags = SF_PRIO_1, oam_order = 14 }),
        emerald    = ss:sprite(ANIMATION_EMERALD, 0, { frame_flags = SF_PRIO_1, oam_order = 14 }),
        ring_fx_0  = ss:sprite(ANIMATION_RING_COLLECT_FX, 0, { frame_flags = SF_PRIO_1, oam_order = 14 }),
        ring_fx_1  = ss:sprite(ANIMATION_RING_COLLECT_FX, 1, { frame_flags = SF_PRIO_1, oam_order = 14 }),
    }

    st.scattered_rings = {}
    for i = 1, 8 do
        st.scattered_rings[i] = { x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, az = 0, active = false, age = 0 }
    end
    st.projectiles = {}
    for i = 1, 4 do
        st.projectiles[i] = { x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, active = false }
    end
    st.explosions = {}
    for i = 1, 4 do
        st.explosions[i] = { x = 0, y = 0, z = 0, timer = 0 }
    end

    -- HUD & banners (matches SpecialStageHudLayer)
    local rh, rt, ro = split_digits(st.rings_required)
    st.hud = {
        cur_digits = {
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT, { frame_flags = SF_PRIO_1, oam_order = 1 }),
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT, { frame_flags = SF_PRIO_1, oam_order = 1 }),
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT, { frame_flags = SF_PRIO_1, oam_order = 1 }),
        },
        backdrop = ss:sprite(ANIMATION_RING_BACKDROP, 0, { frame_flags = SF_PRIO_1, oam_order = 2 }),
        req_digits = {
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT + rh, { frame_flags = SF_PRIO_1, oam_order = 1 }),
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT + rt, { frame_flags = SF_PRIO_1, oam_order = 1 }),
            ss:sprite(ANIMATION_ASCII, ASCII_ZERO_VARIANT + ro, { frame_flags = SF_PRIO_1, oam_order = 1 }),
        },
        start_active = false,
        start_t = 0,
        start_spr = ss:sprite(ANIMATION_START_BANNER, 0, { frame_flags = 0, oam_order = 1 }),
        get_state = 0, -- 0=init, 1..3=lap1 sliding, 4=lap1 done, 5..6=lap2 sliding, 7=done
        get_t = { 0, 0, 0 },
        get_sprites = {
            ss:sprite(ANIMATION_NOTIF_WORDS, 0, { frame_flags = 0, oam_order = 1 }),
            ss:sprite(ANIMATION_NOTIF_DIGITS, 9, { frame_flags = 0, oam_order = 1 }),
            ss:sprite(ANIMATION_NOTIF_DIGITS, 9, { frame_flags = 0, oam_order = 1 }),
            ss:sprite(ANIMATION_NOTIF_DIGITS, 9, { frame_flags = 0, oam_order = 1 }),
            ss:sprite(ANIMATION_NOTIF_WORDS, 1, { frame_flags = 0, oam_order = 1 }),
        },
        judge_state = 0, -- 0=wait lap1, 1=show lap1, 2=wait lap2, 3=show lap2, 4=done
        judge_t = 0,
        judge_spr = ss:sprite(ANIMATION_NOTIF_WORDS, 2, { frame_flags = 0, oam_order = 1 }),
    }

    -- Start fade-in from black (matches SpecialStage_TaskTitleCard -> SpecialStage_TaskSpawnChildren -> SpecialStage_TaskWaitFadeIn)
    ss:set_blend(0xBF, 0, 0x10)
    ss:start_fade(0, 2, 0, 0x100, 0xBF, 0)

    -- Populate initial HBlank floor table immediately so frame 1 is never blank
    ss:update_floor_hblank(st.cam_x, st.floor_scroll_z, st.angle10, st.tornado.alt_y, 64)
    st.phase = "setup_1"
    st.phase_state = 3
    ss:set_status({ mode2_active = true, can_pause = false, in_results = false, stage_state = 3 })
end

-- ============================== Player Physics & Render ==============================

local function update_player_common(st)
    local p = st.player
    local t = st.tornado
    p.vx = asr(p.vx * 29, 5)

    if p.pending_fall then
        p.invuln = st.invuln_frames
        p.last_anim_idx = -1
        p.vx = 0
        p.pending_hit = false
        p.pending_boost = false
        p.boost_timer = 0
    elseif p.pending_hit then
        p.invuln = st.invuln_frames
        p.vz = -0x400
        p.state = 4
        p.last_anim_idx = -1
        p.vx = 0
        p.pending_hit = false
        p.pending_boost = false
        p.boost_timer = 0
    end

    if p.invuln > 0 then
        if not p.pending_fall then
            p.invuln = p.invuln - 1
        end
        p.pending_boost = false
    end

    if p.pending_boost and is_player_grounded(p.state) then
        if p.boost_timer == 0 then
            t.swoop_timer = 0
            t.boost_state = 1
            t.x = clamp(p.x, 0x01F00000, 0x020F0000)
        end
        p.boost_timer = st.boost_duration
        p.state = 5
        p.last_anim_idx = -1
        p.vx = 0
        p.pending_boost = false
    end
end

local function update_player_state(st, ss, inp)
    local p = st.player
    local t = st.tornado
    local s = p.state

    if s == 0 then
        -- Idle on Tornado wing (`SpecialStagePlayer_UpdateIdle`)
        local ns = 0
        if st.phase_state > 4 then
            if not p.at_edge then
                if inp.left then
                    ns = 1
                    p.last_anim_idx = -1
                elseif inp.right then
                    ns = 2
                    p.last_anim_idx = -1
                end
            elseif p.x <= 0x01E50000 then
                if inp.left then
                    ns = 1
                    p.last_anim_idx = -1
                end
            elseif p.x >= 0x021B0000 then
                if inp.right then
                    ns = 2
                    p.last_anim_idx = -1
                end
            end
            if inp.jump_pressed then
                ns = 3
                p.last_anim_idx = -1
                p.vz = -0x400
                t.spring_vy = 0x300
                ss:play_sound("se.jump")
            end
        end
        p.alt_y = t.alt_y
        p.state = ns

    elseif s == 1 or s == 2 then
        -- Walking laterally on Tornado wing (`SpecialStagePlayer_UpdateDrift`)
        local ns = s
        if inp.left then
            p.vx = p.vx + 0xA80
        elseif inp.right then
            p.vx = p.vx - 0xA80
        end

        if p.x <= 0x01E50000 then
            p.at_edge = true
            p.x = 0x01E50000
        elseif p.x >= 0x021B0000 then
            p.at_edge = true
            p.x = 0x021B0000
        end

        if math.abs(p.vx) < 0x4FF and not inp.left and not inp.right then
            ns = 0
            p.last_anim_idx = -1
            p.vx = 0
        else
            if p.vx > 0 then
                ns = 2
            elseif p.vx < 0 then
                ns = 1
            end
        end

        if inp.jump_pressed then
            ns = 3
            p.last_anim_idx = -1
            p.vz = -0x400
            t.spring_vy = 0x300
            ss:play_sound("se.jump")
        end
        p.alt_y = t.alt_y
        p.state = ns

    elseif s == 3 then
        -- Jumping (`SpecialStagePlayer_UpdateJump`)
        local ns = s
        local alt = p.alt_y
        local vz = p.vz + 0x30
        alt = alt + vz
        if vz < 0 and inp.jump_held then
            vz = vz - 0x10
        end
        if inp.left then
            p.vx = p.vx + 0xA80
        elseif inp.right then
            p.vx = p.vx - 0xA80
        end
        p.x = clamp(p.x, 0x01E50000, 0x021B0000)

        if alt >= t.alt_y then
            alt = t.alt_y
            vz = 0
            if p.vx == 0 then
                ns = 0
            elseif p.vx > 0 then
                ns = 2
            else
                ns = 1
            end
            t.spring_y = 0
            t.spring_vy = 0
        end
        p.alt_y = alt
        p.vz = vz
        p.state = ns

    elseif s == 4 then
        -- Hurt bounce (`SpecialStagePlayer_UpdateHurt`)
        p.vz = p.vz + 0x40
        p.alt_y = p.alt_y + p.vz
        if p.alt_y >= t.alt_y then
            p.alt_y = t.alt_y
            p.vz = 0
            p.last_anim_idx = -1
            p.state = 0
        end

    elseif s == 5 then
        -- Boost active (`SpecialStagePlayer_UpdateBoost`)
        local finished = false
        p.y = p.y + p.boost_timer
        st.floor_scroll_z = st.floor_scroll_z + p.boost_timer * 4
        p.boost_timer = p.boost_timer - 1
        if (st.boost_duration - p.boost_timer) > 0xB0 then
            p.boost_timer = p.boost_timer - 0x400
            if p.boost_timer <= 0 then
                finished = true
            end
        end

        if p.x < t.x then
            p.x = math.min(p.x + 0x20000, t.x)
        elseif p.x > t.x then
            p.x = math.max(p.x - 0x20000, t.x)
        end

        if inp.left then
            if (t.x + 0x8000) < 0x020F0000 then
                p.x = p.x + 0x8000
                t.x = t.x + 0x8000
            end
        elseif inp.right then
            if (t.x - 0x8000) > 0x01F00000 then
                p.x = p.x - 0x8000
                t.x = t.x - 0x8000
            end
        end

        local alt = p.alt_y
        if inp.down then
            alt = math.min(alt + 0x180, 0x7800)
        elseif inp.up then
            alt = math.max(alt - 0x180, 0x1400)
        end
        p.alt_y = alt
        t.alt_y = alt

        if finished then
            p.boost_end_timer = 0x14
            p.boost_timer = 0
            p.vx = 0
            p.state = 6
            p.last_anim_idx = -1
        end

    elseif s == 6 then
        -- Boost wind-down (`SpecialStagePlayer_UpdateBoostEnd`)
        p.boost_end_timer = p.boost_end_timer - 1
        local finished = (p.boost_end_timer <= 0)

        if p.x < t.x then
            p.x = math.min(p.x + 0x20000, t.x)
        elseif p.x > t.x then
            p.x = math.max(p.x - 0x20000, t.x)
        end

        if inp.left then
            if (t.x + 0x8000) < 0x020F0000 then
                p.x = p.x + 0x8000
                t.x = t.x + 0x8000
            end
        elseif inp.right then
            if (t.x - 0x8000) > 0x01F00000 then
                p.x = p.x - 0x8000
                t.x = t.x - 0x8000
            end
        end

        local alt = p.alt_y
        if inp.down then
            alt = math.min(alt + 0x180, 0x7800)
        elseif inp.up then
            alt = math.max(alt - 0x180, 0x1400)
        end
        p.alt_y = alt
        t.alt_y = alt

        if finished then
            p.boost_end_timer = 0
            p.vx = 0
            p.state = 0
            p.last_anim_idx = -1
        end

    elseif s == 7 then
        -- Fall off (`SpecialStagePlayer_UpdateRise`)
        p.vz = p.vz + 0x30
        p.alt_y = p.alt_y + p.vz
        if asr(p.alt_y, 8) > 0xC8 then
            p.state = 8
        end

    elseif s == 9 then
        -- Lap 1 checkpoint landing (`SpecialStagePlayer_UpdateLap1End`)
        p.vz = p.vz + 0x30
        p.alt_y = p.alt_y + p.vz
        p.vx = 0
        p.boost_timer = 0
        if p.alt_y >= t.alt_y then
            p.alt_y = t.alt_y
            p.vz = 0
            p.state_timer = 0
            t.spring_y = 0
            t.spring_vy = 0
            if st.rings >= st.rings_required then
                p.state = 10 -- Lap 1 Pass!
                p.last_anim_idx = -1
            else
                p.vz = -0x400
                p.state = 12 -- Lap 1 Fail!
                p.last_anim_idx = -1
            end
        end

    elseif s == 10 or s == 11 then
        -- Lap 1 Pass celebration + target ramp to Lap 2 (`SpecialStagePlayer_UpdateLap1Success`)
        if s == 10 then
            p.state_timer = p.state_timer + 1
            local lap2_req = get_ring_target(st, 2)
            if st.rings_required < lap2_req then
                st.rings_required = st.rings_required + 1
            end
            if p.state_timer > 0x168 then
                p.state_timer = 0
                p.state = 0
                st.rings_required = lap2_req
            end
        end

    elseif s == 12 or s == 13 then
        -- Lap 1 Fail hop (`SpecialStagePlayer_UpdateLap1Fail`)
        p.vz = p.vz + 0x30
        p.alt_y = p.alt_y + p.vz
        if s == 12 then
            p.state_timer = p.state_timer + 1
            if p.state_timer > 0xB4 then
                p.state_timer = 0
                p.state = 13
            end
        end

    elseif s == 14 then
        -- Lap 2 checkpoint landing (`SpecialStagePlayer_UpdateLap2End`)
        p.vz = p.vz + 0x30
        p.alt_y = p.alt_y + p.vz
        p.vx = 0
        p.boost_timer = 0
        if p.alt_y >= t.alt_y then
            p.alt_y = t.alt_y
            p.vz = 0
            p.state_timer = 0
            t.spring_y = 0
            t.spring_vy = 0
            if st.rings >= st.rings_required then
                p.state = 15 -- Lap 2 Pass!
                p.last_anim_idx = -1
                ss:play_music("mus.special_stage_clear")
            else
                p.vz = -0x400
                p.state = 19 -- Lap 2 Fail!
                p.last_anim_idx = -1
            end
        end

    elseif s == 15 or s == 16 then
        -- Lap 2 Pass center Tornado for Emerald grab (`SpecialStagePlayer_UpdateLap2Success`)
        if s == 15 then
            p.state_timer = p.state_timer + 1
            if p.state_timer > 0x168 then
                p.state_timer = 0
                p.state = 16
            end
            p.x = p.x + asr((0x01FFC000 - p.x) * 8, 8)
            p.alt_y = p.alt_y + asr(0x7800 - p.alt_y, 5)
            t.x = t.x + asr((0x01FFC000 - t.x) * 8, 8)
            t.alt_y = t.alt_y + asr(0x7800 - t.alt_y, 5)
        else
            p.state_timer = 0
            p.state = 17
            p.last_anim_idx = -1
        end

    elseif s == 17 or s == 18 then
        -- Emerald grab celebration (`SpecialStagePlayer_UpdateEmeraldGet`)
        if s ~= 18 then
            local prev = p.state_timer
            p.state_timer = prev + 1
            if prev >= 60 then
                p.state = 18
            end
        end
        if p.state_timer == 18 then
            ss:play_music("mus.emerald_get")
        end

    elseif s == 19 or s == 20 then
        -- Lap 2 Fail hop (`SpecialStagePlayer_UpdateLap2Fail`)
        p.vz = p.vz + 0x30
        p.alt_y = p.alt_y + p.vz
        if s == 19 then
            p.state_timer = p.state_timer + 1
            if p.state_timer > 0xB4 then
                p.state_timer = 0
                p.state = 20
            end
        end
    end
end

local function render_player_intro(st, ss, cx, vh)
    local p = st.player
    local t = st.tornado
    local dx_scr = asr((p.x - 0x01E50000) * 0x47, 20)
    local rx = (cx + 120) - dx_scr
    local roll_a = asr(t.roll, 8) & 0x3FF
    local sin_r = ss:sin(roll_a)
    local cos_r = ss:cos(roll_a)
    local b_off = asr((asr((t.x - p.x) * 5, 17) * sin_r) * 4, 16)
    local ry = b_off + asr(p.alt_y, 8)

    local depth_delta = t.x - p.x
    local scale_q8 = asr(t.scale, 8) & 0xFFFF
    local r2 = asr(scale_q8 * 0x1C00, 16)
    rx = rx + asr(r2 * sin_r, 14)
    ry = (ry + 0x18) - asr(r2 * cos_r, 14)
    local r4 = asr(depth_delta, 16)
    rx = rx + asr(r4 * cos_r, 12) - asr(r4 * 9, 1)
    ry = ry + asr(r4 * sin_r, 14) + (vh - 160)

    local entry = st.tornado_anims[0]
    p.spr:set_anim(entry.anim, entry.variant, entry.speed, SF_INTRO_TF, false)
    p.spr:update()
    p.spr:draw_transform(s16(rx), s16(ry), roll_a, s16(scale_q8), s16(scale_q8), SF_INTRO_TF, 9)
end

local function render_player_active(st, ss, cx, vh, paused)
    local p = st.player
    local t = st.tornado

    local anim_idx = (p.state == 9 or p.state == 14) and p.prev_state or p.state
    local entry = st.tornado_anims[anim_idx] or st.tornado_anims[0]

    local sx_gba = 240 - asr((p.x - 0x01E50000) * 0x47, 20)
    p.screen_x = sx_gba

    local speed = 16
    if p.state == 1 or p.state == 2 then
        speed = (math.abs(p.vx) << 6) >> 16
    end

    local sy_gba
    local at_edge_reset = false
    if is_player_grounded(p.state) then
        local roll_a = asr(t.roll, 8) & 0x3FF
        local b_off = asr((asr((t.x - p.x) * 5, 17) * ss:sin(roll_a)) * 4, 16)
        sy_gba = b_off + asr(p.alt_y, 8)
        if p.at_edge then
            anim_idx = 0
            entry = st.tornado_anims[0]
            at_edge_reset = true
        end
    else
        sy_gba = asr(p.alt_y, 8)
    end
    p.screen_y = sy_gba

    local draw_x = sx_gba + (cx - 120)
    local draw_y = sy_gba + (vh - 160)

    if p.mult_popup_timer > 0 then
        if not paused then
            p.mult_popup_timer = p.mult_popup_timer - 1
            p.mult_spr:update()
        end
        p.mult_spr:draw(draw_x - 8, draw_y - 20, 4)
    end

    local flags = anim_entry_flags(entry, SF_PRIO_1)
    if p.state == 5 or p.state == 6 then
        flags = flags & (~0x3000)
    end
    local force_reset = (p.last_anim_idx == -1) or at_edge_reset
    p.last_anim_idx = anim_idx
    p.spr:set_anim(entry.anim, entry.variant, speed, flags, force_reset)
    if not paused then
        p.spr:update()
    end

    if paused or ((p.invuln & 2) == 0) then
        p.spr:draw(draw_x, draw_y, 9)
    end

    if p.state == 17 or p.state == 18 then
        if not paused then
            p.emerald_icon_spr:update()
        end
        p.emerald_icon_spr:draw(draw_x, draw_y, 8)
    end
end

local function update_player(st, ss, inp, cx, vh, paused)
    local p = st.player
    local t = st.tornado

    if not paused then
        p.x = p.x + p.vx
        p.y = p.y + st.forward_speed
        st.cam_y = p.y
    end

    if not p.intro_done then
        if not paused then
            p.alt_y = t.alt_y
            p.state = 0
            update_player_common(st)
        end
        render_player_intro(st, ss, cx, vh)
        if not paused and t.swoop_timer > 300 then
            t.swoop_timer = 0
            p.intro_done = true
        end
        return
    end

    p.ring_mult = (p.boost_timer ~= 0) and 2 or 1
    if not paused then
        if st.phase_state ~= 7 then
            update_player_state(st, ss, inp)
            update_player_common(st)
        end
    end
    render_player_active(st, ss, cx, vh, paused)

    if p.state ~= 9 and p.state ~= 14 then
        p.prev_state = p.state
    end
end

-- ============================== Tornado Physics & BG3 Render ==============================

local function render_tornado(st, ss, cx, vh)
    local t = st.tornado
    local p = st.player
    local tm_id = 428

    if t.boost_state == 0 then
        tm_id = (t.anim_tick >> 1) + 0x1AC
        if p.boost_timer > 0xC750 then
            t.boost_state = 1
            t.swoop_timer = 0
        end
    elseif t.boost_state == 1 then
        tm_id = (t.swoop_timer < 6) and 0x1AE or 0x1AF
        if t.swoop_timer > 0xC then
            t.boost_state = 2
            t.swoop_timer = 0
        end
    elseif t.boost_state == 2 then
        tm_id = (t.anim_tick >> 1) + 0x1B0
        if (st.boost_duration - p.boost_timer) > 0xB0 then
            t.boost_state = 3
            t.swoop_timer = 0
        end
    else
        tm_id = (t.swoop_timer > 6) and 0x1AE or 0x1AF
        if t.swoop_timer > 0xC then
            t.boost_state = 0
            t.swoop_timer = 0
        end
    end

    local sc = asr(t.scale, 8)
    local elapsed = st.boost_duration - p.boost_timer
    if p.boost_timer > 0 and elapsed < 0xB0 then
        sc = sc + asr(math.abs(elapsed - 0x58) - 0x58, 1)
    end

    ss:set_bg(3, tm_id, 0, 28, 0x10, 0x10, 0x13)

    local tx = (cx + 70) - asr((t.x - 0x01F00000) * 0x47, 20)
    local ty = asr(t.alt_y, 8) + asr(t.spring_y, 9) + 0x19 + (vh - 160)
    local rot10 = asr(t.roll, 8) & 0x3FF
    ss:set_bg_affine(1, rot10, s16(sc), s16(sc), 0x40, 0x40, s16(tx), s16(ty))
    if st.phase ~= "fade_in" and st.phase ~= "intro" then
        st.cam_x = t.x
    end
end

local function update_tornado(st, ss, inp, cx, vh, paused)
    local t = st.tornado
    local p = st.player

    if not paused then
        t.anim_tick = (t.anim_tick + 1) & 3

        if not t.intro_done then
            local tt = u16(t.swoop_timer << 6)
            local r8 = ss:spline(SWOOP_SCALE, tt)
            local r4 = ss:spline(SWOOP_ALT, tt)
            local r7 = ss:spline(SWOOP_X, tt)
            local r2 = ss:spline(SWOOP_ROLL, tt)

            t.alt_y = clamp(r4 << 6, 0x1400, 0x7800)
            t.scale = r8 << 7
            st.floor_scroll_z = st.floor_scroll_z - 0x20000 + (r8 << 8)
            t.x = (r7 << 14) + 0x1F00000
            t.roll = (r2 & 0x3FF) << 8
            p.x = t.x

            if st.phase_state > 4 and p.state <= 2 then
                if inp.down then
                    t.alt_y = math.min(t.alt_y + 0x180, 0x7800)
                elseif inp.up then
                    t.alt_y = math.max(t.alt_y - 0x180, 0x1400)
                end
            end

            t.swoop_timer = t.swoop_timer + 1
            if t.swoop_timer > 300 then
                t.scale = 0x10000
                t.intro_done = true
            end
        else
            t.swoop_timer = t.swoop_timer + 1

            -- Spring bounce damping (`SpecialStageCamera_UpdateBounce`)
            if t.spring_y ~= 0 or t.spring_vy ~= 0 then
                local prev = t.spring_y
                if prev < 0 then
                    t.spring_vy = t.spring_vy + 0x28
                else
                    t.spring_vy = t.spring_vy - 0x28
                end
                t.spring_y = t.spring_y + t.spring_vy
                if (prev < 0 and t.spring_y > 0) or (prev >= 0 and t.spring_y < 0) then
                    t.spring_vy = asr(t.spring_vy * 100, 8)
                end
                if t.spring_y < 0 then
                    t.spring_y = 0
                    t.spring_vy = 0
                end
            end

            -- Follow & roll (`SpecialStageCamera_UpdateFollow`)
            local failing = (p.state == 12 or p.state == 13 or p.state == 19 or p.state == 20)
            if not failing then
                local edge = false
                if p.x < (t.x - 0xB0000) then
                    t.x = p.x + 0xB0000
                    edge = true
                elseif p.x > (t.x + 0xC0000) then
                    t.x = p.x - 0xC0000
                    edge = true
                end
                t.x = clamp(t.x, 0x01F00000, 0x020F0000)
                local r = s16(asr(p.vx, 11))
                local tilt = asr(s16(s16(r * r * r) * 5), 11)
                t.roll = ss:sin((-tilt) & 0x3FF) * 4
                p.at_edge = edge
            else
                t.spin_vel = t.spin_vel + 0x80
                t.alt_y = t.alt_y + 0x60
                t.x = t.x - t.spin_vel
                t.scale = t.scale + asr(t.spin_vel, 6)
                t.roll = t.roll + 0x1000
            end

            -- Altitude pitch control (`SpecialStageCamera_HandleAltitudeInput`)
            if st.phase_state > 4 and p.state <= 2 then
                if inp.down then
                    t.alt_y = math.min(t.alt_y + 0x180, 0x7800)
                elseif inp.up then
                    t.alt_y = math.max(t.alt_y - 0x180, 0x1400)
                end
            end
        end
    end

    render_tornado(st, ss, cx, vh)
end

-- ============================== Course Objects & 3D Sprites ==============================

local function update_object_collisions(st, ss)
    local p = st.player
    local t = st.tornado
    local ps = p.state
    local can_collide = (ps <= 6) or (ps == 17) or (ps == 18)
    if not can_collide or p.invuln ~= 0 then
        return
    end

    local sin_osc = ss:sin(st.osc_angle)
    local cos_osc = asr(ss:cos(st.osc_angle), 2)

    local px = asr(st.cam_x, 16) + asr(120 - p.screen_x, 2)
    local py = asr(p.y, 16)
    local pz = (120 - asr(p.alt_y, 8)) + (30 - asr(t.alt_y, 10))
    if ps == 5 then
        pz = pz - 20
    end

    local objs = st.course_objects
    local n = #objs
    local checked = 0
    local idx = st.course_cursor
    while idx <= n and checked < 16 do
        local o = objs[idx]
        if o.id == nil or o.id < 0 then
            break
        end
        if st.obj_state[o.id] == 1 then
            local ox = asr(o.amp_x * sin_osc, 16) + o.x
            local oy = o.y
            local oz = asr(o.amp_z * cos_osc, 14) + o.z
            local kind = o.kind

            if kind == 0 then
                -- Single Ring
                if ox > px - 10 and ox < px + 10 and oy > py - 10 and oy < py + 8 and oz >= pz - 26 and oz <= pz + 32 then
                    add_rings(st, ss, p.ring_mult)
                    st.obj_state[o.id] = 11
                end
            elseif kind == 1 then
                -- 5-Ring
                if ox > px - 10 and ox < px + 10 and oy > py - 10 and oy < py + 8 and oz >= pz - 26 and oz <= pz + 32 then
                    add_rings(st, ss, p.ring_mult * 5)
                    st.obj_state[o.id] = 11
                end
            elseif kind == 2 then
                -- Iron Ball
                if ox > px - 5 and ox < px + 5 and oy > py - 10 and oy < py + 8 and oz >= pz - 14 and oz <= pz + 28 then
                    hurt_player(st, ss, st.hit_ring_loss)
                    st.obj_state[o.id] = 0
                end
            elseif kind == 3 then
                -- Ring Booster
                if ox > px - 10 and ox < px + 10 and oy < py + 7 and oz >= pz - 32 and oz <= pz + 32 then
                    trigger_boost(st)
                    st.obj_state[o.id] = 0
                end
            elseif kind == 4 or kind == 9 then
                -- Missile Badnik
                if ox > px - 5 and ox < px + 9 and oy > py - 10 and oy < py + 8 then
                    if ps == 3 then
                        if oz >= pz - 6 and oz <= pz + 36 then
                            p.vz = -0x400
                            p.vx = -p.vx
                            add_rings(st, ss, p.ring_mult * 5)
                            local ex = (o.x << 16) + o.amp_x * sin_osc
                            local ey = o.y << 16
                            local ez = (o.z << 12) + o.amp_z * asr(ss:cos(st.osc_angle), 4)
                            spawn_explosion(st, ex, ey, ez)
                            st.obj_state[o.id] = 0
                        end
                    else
                        if oz >= pz - 6 and oz <= pz + 36 then
                            hurt_player(st, ss, st.hit_ring_loss)
                            st.obj_state[o.id] = 0
                        end
                    end
                end
            end
        end
        idx = idx + 1
        checked = checked + 1
    end
end

local function advance_course_cursor(st)
    local p = st.player
    local t = st.tornado
    local cur_y = asr(p.y, 16)
    local objs = st.course_objects
    local n = #objs

    while st.course_cursor <= n do
        local o = objs[st.course_cursor]
        if o.id == nil or o.id < 0 then
            break
        end
        if o.y < cur_y then
            if o.kind == 7 then
                p.state = 14
                p.alt_y = t.alt_y
            elseif o.kind == 6 then
                p.state = 9
            end
            st.course_cursor = st.course_cursor + 1
        else
            break
        end
    end
end

local function update_and_render_objects(st, ss, vh, paused)
    if not st.objects_ready then
        st.objects_ready = true
        return
    end
    local p = st.player
    local t = st.tornado
    local sp = st.obj_sprites
    local floor_y = vh - 20

    if not paused then
        st.orbit_angle = u16(st.orbit_angle + 8)
        st.osc_angle = (st.osc_angle + 4) & 0x3FF

        sp.ring:update()
        sp.ring5:update()
        sp.iron_ball:update()
        sp.booster:update()
        sp.badnik:update()
        sp.proj:update()
        sp.explosion:update()
        sp.emerald:update()
        sp.ring_fx_0:update()
        sp.ring_fx_1:update()
        ss:apply_palette_anim(EMERALD_PAL_ANIMS[st.zone] or ANIMATION_EMERALD)

        update_object_collisions(st, ss)

        -- Advance scattered rings (`SpecialStageObjects_UpdateScatter`)
        for i = 1, 8 do
            local r = st.scattered_rings[i]
            if r.active then
                r.x = r.x + (r.vx << 8)
                r.y = r.y + (r.vy << 8)
                r.z = r.z + r.vz
                r.vz = r.vz + r.az
                r.age = r.age + 1
                if r.age > 0x1D then
                    r.active = false
                end
            end
        end

        st.scatter_parity = (st.scatter_parity + 1) & 1

        -- Render alternating 4 of 8 scattered rings on OAM affine slots 24..27 (`SpecialStageObjects_DrawScatterRing`)
        local scatter_hshift = get_horizon_shift_y(t.alt_y, vh) + (asr(t.alt_y, 10) - asr(t.alt_y, 8))
        local scatter_y_off = st.scatter_y_off
        for k = 0, 3 do
            local r = st.scattered_rings[st.scatter_parity + k * 2 + 1]
            if r and r.active then
                local sx, sy, zoff, pa, pb, pc, pd = ss:project_3d(
                    r.x, r.y, r.z * 16,
                    t.x, st.cam_y, st.angle10,
                    8, 8, 5, scatter_hshift
                )
                if sx ~= nil then
                    local slot = 24 + k
                    sp.ring:draw_affine(slot, sx, (sy - zoff) + scatter_y_off, pa, pb, pc, pd, 6, SF_SCATTER_3D | slot)
                end
            end
        end

        -- Render active explosions on OAM affine slot 20 (`SpecialStageObjects_DrawExplosion`)
        local horizon_shift_exp = get_horizon_shift_y(t.alt_y, vh)
        for i = 1, 4 do
            local ex = st.explosions[i]
            if ex.timer > 0 then
                ex.timer = ex.timer - 1
                local sx, sy, zoff, pa, pb, pc, pd = ss:project_3d(
                    ex.x, ex.y, ex.z,
                    t.x, st.cam_y, st.angle10,
                    8, 8, 5, horizon_shift_exp
                )
                if sx ~= nil then
                    sp.explosion:draw_affine(20, sx, sy - zoff, pa, pb, pc, pd, 3, SF_SCATTER_3D | 20)
                end
            end
        end
    end

    local horizon_shift = get_horizon_shift_y(t.alt_y, vh)

    -- Advance course cursor & checkpoints (`SpecialStageObjects_AdvanceWindow`)
    if not paused then
        advance_course_cursor(st)
    end

    -- Update & render badnik projectiles + up to 20 course objects on OAM affine slots 0..19
    local oam_slot = 0
    local proj_px = asr(st.cam_x, 16) + asr(120 - p.screen_x, 2)
    local proj_py = asr(p.y, 16)
    local proj_hshift = horizon_shift
    local proj_pz = (120 - asr(p.alt_y, 8)) + (30 - asr(t.alt_y, 10))

    for i = 1, 4 do
        local pr = st.projectiles[i]
        if pr.active then
            if not paused then
                pr.x = pr.x + pr.vx
                pr.y = pr.y + pr.vy
                pr.z = pr.z + pr.vz
                local rx = asr(pr.x, 16)
                local ry = asr(pr.y, 16)
                local rz = asr(pr.z, 12)
                if rx > proj_px - 10 and rx < proj_px + 10
                   and ry > proj_py - 10 and ry < proj_py + 8
                   and rz >= proj_pz - 17 and rz <= proj_pz + 20 then
                    hurt_player(st, ss, st.hit_ring_loss)
                end
            end
            local sx, sy, zoff, pa, pb, pc, pd = ss:project_3d(
                pr.x, pr.y, pr.z,
                t.x, st.cam_y, st.angle10,
                8, 8, 5, proj_hshift
            )
            if sx == nil then
                if not paused then
                    pr.active = false
                end
            elseif oam_slot < 20 then
                local ord = (sy < floor_y - 15) and 13 or 6
                sp.proj:draw_affine(oam_slot, sx, sy - zoff, pa, pb, pc, pd, ord, SF_AFFINE_3D | oam_slot)
                oam_slot = oam_slot + 1
            end
        end
    end

    local sin_osc = ss:sin(st.osc_angle)
    local cos_osc4 = asr(ss:cos(st.osc_angle), 4)
    local objs = st.course_objects
    local n = #objs
    local end_idx = math.min(n, st.course_cursor + 19)

    for idx = st.course_cursor, end_idx do
        if oam_slot >= 20 then
            break
        end
        local o = objs[idx]
        if o.id == nil or o.id < 0 then
            break
        end
        local ost = st.obj_state[o.id] or 0
        if ost ~= 0 and o.kind ~= 6 and o.kind ~= 7 then
            local half = (o.kind == 4) and 16 or 8
            local wx = (o.x << 16) + o.amp_x * sin_osc
            local wy = o.y << 16
            local wz = (o.z << 12) + o.amp_z * cos_osc4

            local sx, sy, zoff, pa, pb, pc, pd = ss:project_3d(
                wx, wy, wz,
                t.x, st.cam_y, st.angle10,
                half, half, 5, horizon_shift
            )
            if sx ~= nil then
                local slot = oam_slot
                local ord = (sy < floor_y - 15) and 13 or 6
                local fflags = SF_AFFINE_3D | slot

                if ost > 10 then
                    local fx_spr = (((ost - 11) >> 3) == 0) and sp.ring_fx_0 or sp.ring_fx_1
                    fx_spr:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, ord, fflags)
                    if not paused then
                        local nxt = ost + 1
                        st.obj_state[o.id] = (nxt > 26) and 0 or nxt
                    end
                elseif o.kind == 0 then
                    sp.ring:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, ord, fflags)
                elseif o.kind == 1 then
                    sp.ring5:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, ord, fflags)
                elseif o.kind == 2 then
                    sp.iron_ball:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, ord, fflags)
                elseif o.kind == 3 then
                    -- 6 orbiting booster orbs (`SpecialStageObjects_DrawBooster`)
                    for ring_i = 0, 1 do
                        for orb_i = 0, 2 do
                            local base_a = (ring_i ~= 0) and (-st.orbit_angle) or st.orbit_angle
                            local a = (base_a + orb_i * 0x154) & 0x3FF
                            local ox = wx + (ss:sin(a) << 5)
                            local oz = wz + (ss:cos(a) * 8)
                            local osx, osy, ozoff = ss:project_3d(
                                ox, wy, oz,
                                t.x, st.cam_y, st.angle10,
                                8, 8, 5, horizon_shift
                            )
                            if osx ~= nil then
                                sp.booster:draw_affine(slot, osx, osy - ozoff, pa, pb, pc, pd, ord, fflags)
                            end
                        end
                    end
                elseif o.kind == 4 or o.kind == 9 then
                    if not paused and o.kind == 4 and ((((idx - 1) << 6) + st.orbit_angle) & 0x1FF) == 0 then
                        spawn_badnik_projectile(st, wx, wy, wz)
                        ss:play_sound("se.special_stage.boost")
                    end
                    sp.badnik:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, ord, fflags)
                elseif o.kind == 8 then
                    -- Chaos Emerald (`SpecialStageObjects_DrawEmerald`, hidden on fail states 19/20)
                    if p.state ~= 19 and p.state ~= 20 then
                        sp.emerald:draw_affine(slot, sx, sy - zoff, pa, pb, pc, pd, 13, fflags)
                    end
                end
                oam_slot = oam_slot + 1
            end
        end
    end
end

-- ============================== HUD & Slide-In Banners ==============================

local function init_get_rings_banner(st, lap)
    local h = st.hud
    local target = get_ring_target(st, lap)
    local d1, d2, d3 = split_digits(target)
    local layout = (d1 ~= 0) and 1 or 2 -- 1 = 3 digits, 2 = 2 digits
    local codes = { 10, d1, d2, d3, 11 }
    for i = 1, 5 do
        local info = NOTIF_INFO[codes[i]]
        h.get_sprites[i]:set_anim(info.anim, info.variant, 16, 0, true)
        h.get_sprites[i]:update()
    end
    if h.get_state ~= 0 then
        h.get_t[1], h.get_t[2], h.get_t[3] = 0, 0, 0
    else
        h.get_t[1], h.get_t[2], h.get_t[3] = 0x7380, 0x6C80, 0x6580
    end
    h.get_state = h.get_state + layout
end

local function init_judge_banner(st, ss, is_bad)
    local h = st.hud
    local info = NOTIF_INFO[is_bad and 13 or 12]
    h.judge_spr:set_anim(info.anim, info.variant, 16, 0, true)
    h.judge_spr:update()
    h.judge_t = 0x7380
    h.judge_state = h.judge_state + 1
    ss:set_blend(0x2F40, 0x1010, 0)
end

local function update_and_render_hud(st, ss, vw, vh, cx, cy, paused)
    local h = st.hud
    local p = st.player
    local x_off = cx - 120
    local y_off = cdiv(vh - 160, 2)

    -- Ring counter digits (`SpecialStageHud_DisplayCounter` + `SpecialStageHud_UpdateRingCounter`)
    local ch, ct, co = split_digits(st.rings)
    local rh, rt, ro = split_digits(st.rings_required)
    local cur_vals = { ch, ct, co }
    local req_vals = { rh, rt, ro }

    if not paused then
        for i = 1, 3 do
            h.cur_digits[i]:set_anim(ANIMATION_ASCII, ASCII_ZERO_VARIANT + cur_vals[i], 16, SF_PRIO_1, false)
            h.cur_digits[i]:update()
            h.req_digits[i]:set_anim(ANIMATION_ASCII, ASCII_ZERO_VARIANT + req_vals[i], 16, SF_PRIO_1, false)
            h.req_digits[i]:update()
        end
        if not st.rings_met then
            if st.rings >= st.rings_required then
                st.rings_met = true
                h.backdrop:set_anim(ANIMATION_RING_BACKDROP, 1, 16, SF_PRIO_1, false)
                h.backdrop:update()
            end
        else
            if st.rings < st.rings_required then
                st.rings_met = false
                h.backdrop:set_anim(ANIMATION_RING_BACKDROP, 0, 16, SF_PRIO_1, false)
                h.backdrop:update()
            else
                h.backdrop:update()
            end
        end
    end

    if ch ~= 0 then
        h.cur_digits[1]:draw(0x64 + x_off, 0x10, 1)
    end
    if ch ~= 0 or ct ~= 0 then
        h.cur_digits[2]:draw(0x6C + x_off, 0x10, 1)
    end
    h.cur_digits[3]:draw(0x74 + x_off, 0x10, 1)
    h.backdrop:draw(120 + x_off, 0x0E, 2)
    if rh ~= 0 then
        h.req_digits[1]:draw(0x7C + x_off, 0x18, 1)
    end
    if rh ~= 0 or rt ~= 0 then
        h.req_digits[2]:draw(0x84 + x_off, 0x18, 1)
    end
    h.req_digits[3]:draw(0x8C + x_off, 0x18, 1)

    -- "START" banner (`SpecialStageHud_UpdateStartBanner`)
    if not h.start_active then
        if st.phase_state == 4 then
            h.start_active = true
            h.start_t = 0
            h.start_spr:set_anim(ANIMATION_START_BANNER, 0, 16, 0, true)
            h.start_spr:update()
        end
    else
        if not paused then
            h.start_t = u16(h.start_t + 0xC0)
        end
        local a = asr(ss:spline(BANNER_SPLINE, h.start_t), 1)
        local sx = BANNER_X[1][2] + a + x_off
        if sx > vw + 60 then
            h.start_active = false
            h.start_t = 0
        else
            if not paused then
                local t2 = h.start_t
                if u16(t2 - 30001) <= 0x0E0E or t2 > 0xABC0 then
                    h.start_spr:update()
                end
            end
            h.start_spr:draw(sx, cy, 1)
        end
    end

    -- "GOOD!" / "BAD!" banner (`SpecialStageHud_ShowResultBanner` / `SpecialStageHud_UpdateResultBanner`)
    if h.judge_state == 0 then
        if p.state == 10 then
            init_judge_banner(st, ss, false)
        elseif p.state == 12 then
            init_judge_banner(st, ss, true)
        end
    elseif h.judge_state == 2 then
        if p.state == 15 then
            init_judge_banner(st, ss, false)
        elseif p.state == 19 then
            init_judge_banner(st, ss, true)
        end
    elseif h.judge_state == 1 or h.judge_state == 3 then
        if not paused then
            h.judge_t = u16(h.judge_t + 0xC0)
        end
        local a = asr(ss:spline(BANNER_SPLINE, h.judge_t), 1)
        local sx = BANNER_X[1][2] + a + x_off
        if sx > vw + 60 then
            h.judge_state = h.judge_state + 1
            ss:set_blend(0xBF, 0, 0)
        else
            if not paused then
                if h.judge_t >= 0x7340 and u16(h.judge_t + 0x7F40) > 0x2340 then
                    h.judge_spr:update()
                end
            end
            h.judge_spr:draw(sx, cy, 1)
        end
    end

    -- "GET <N> RINGS" banner (`SpecialStageHud_ShowGoalBanner` / `SpecialStageHud_UpdateGoalBanner`)
    if st.phase_state == 4 and h.get_state == 0 then
        init_get_rings_banner(st, 1)
    elseif st.phase_state == 6 and h.get_state == 4 then
        init_get_rings_banner(st, 2)
    elseif h.get_state ~= 0 and h.get_state ~= 4 and h.get_state ~= 7 then
        local get_done = false
        if vw <= 240 then
            get_done = (h.get_t[3] > 0xA800) -- Q(168)
        elseif h.get_t[3] > 0xA800 then
            local layout_chk = (h.get_state <= 3) and h.get_state or (h.get_state - 4)
            local xrow_chk = BANNER_X[layout_chk] or BANNER_X[1]
            local sp_last = asr(ss:spline(BANNER_SPLINE, h.get_t[3]), 1)
            local sx_last = sp_last + xrow_chk[5] + x_off
            get_done = (sx_last > vw + 24) or (h.get_t[3] >= 0xFE00)
        end
        if get_done then
            h.get_state = (h.get_state < 4) and 4 or 7
            ss:set_blend(0xBF, 0, 0)
        else
            if not paused then
                h.get_t[1] = u16(h.get_t[1] + 0xC0)
                if h.get_t[1] > 0x700 then
                    h.get_t[2] = u16(h.get_t[2] + 0xC0)
                end
                if h.get_t[2] > 0x700 then
                    h.get_t[3] = u16(h.get_t[3] + 0xC0)
                end
            end
            local layout = (h.get_state <= 3) and h.get_state or (h.get_state - 4)
            local xrow = BANNER_X[layout] or BANNER_X[1]
            local sp00 = {
                asr(ss:spline(BANNER_SPLINE, h.get_t[1]), 1),
                asr(ss:spline(BANNER_SPLINE, h.get_t[2]), 1),
                asr(ss:spline(BANNER_SPLINE, h.get_t[3]), 1),
            }
            for i = 1, 5 do
                if layout ~= 2 or i ~= 2 then
                    local grp = (i == 1) and 1 or ((i == 5) and 3 or 2)
                    local sx = sp00[grp] + xrow[i] + x_off
                    local sy = BANNER_Y[i] + y_off
                    if not paused and h.get_t[grp] >= 0x7340 and u16(h.get_t[grp] + 0x7F40) > 0x2340 then
                        h.get_sprites[i]:update()
                    end
                    h.get_sprites[i]:draw(sx, sy, 1)
                end
            end
            ss:set_blend(0x2F40, 0x1010, 0)
        end
    end
end

-- ============================== Results Screen (Mode 0) ==============================

local function init_results_screen(st, ss)
    local vw, vh, cx, cy = ss:viewport()
    local res_x_off = cx - 120
    local res_y_off = cdiv(vh - 160, 2)

    ss:clear_floor_hblank()
    if (vw > 240 or vh > 160) and ss.set_win then
        ss:set_mode(DISPCNT_MODE0_RES | 0x2000) -- DISPCNT_WIN0_ON
        ss:set_win(0, res_x_off, res_x_off + 240, res_y_off, res_y_off + 160, 0x3F, 0x00)
    else
        ss:set_mode(DISPCNT_MODE0_RES)
    end
    ss:set_bgcnt(1, BGCNT_RESULTS)
    ss:clear_bg_screen(7, 0x800)
    ss:set_bg(1, 427, 0, 7, 30, 20, 1, nil, (-res_x_off) & 0x1FF, (-res_y_off) & 0x1FF)
    ss:set_bg_scroll(1, (-res_x_off) & 0x1FF, (-res_y_off) & 0x1FF)
    ss:set_blend(0, 0, 0)

    local won = (st.rings >= st.rings_required)
    st.won = won
    st.result_emeralds = st.collected_emeralds
    if won then
        st.result_emeralds = (st.result_emeralds | (1 << st.zone)) & 0x7F
    end

    local hud_data = ss:hud_data() or {}
    local res = {
        slide_steps = 16,
        wait_timer = 0,
        orbit_t = won and 0 or 0x8000,
        choice = 0, -- 0 = RETRY, 1 = EXIT (Special Stage Select fail)
        offsets_x = {},
        offsets_y = {},
        emeralds = {},
    }
    for i = 1, 12 do
        res.offsets_x[i] = (hud_data.offsets_x and hud_data.offsets_x[i]) or 0
        res.offsets_y[i] = (hud_data.offsets_y and hud_data.offsets_y[i]) or 0
    end

    -- 7 colored Chaos Emeralds + slot 8 uncollected placeholder (`special_stage/hud.lua`)
    local default_em_anims = { 1126, 1127, 1128, 1129, 1130, 1131, 1132, 1125 }
    for i = 1, 8 do
        local item = hud_data.items and hud_data.items[i]
        local anim = (item and item.anim) or default_em_anims[i]
        local var = (item and item.variant) or 0
        res.emeralds[i] = ss:sprite(anim, var, { frame_flags = 0, oam_order = 0 })
    end

    if not st.select_mode then
        if won then
            local rn = (st.char_info and st.char_info.results_name)
                or (hud_data.icons and hud_data.icons[st.character_index + 1])
                or (hud_data.icons and hud_data.icons[1])
            local name_anim = (rn and rn.anim) or 1134
            local name_var = (rn and rn.variant) or 0
            res.char_name_spr = ss:sprite(name_anim, name_var, { frame_flags = 0, oam_order = 0 })
            res.char_name_x = 0x104 + res_x_off
            res.char_name_y = 0x14 + res_y_off
            res.msg_spr = ss:sprite(ANIMATION_RESULT_MESSAGES, 1, { frame_flags = 0, oam_order = 0 })
            res.msg_x = 0x14A + res_x_off
            res.msg_y = 0x1C + res_y_off
            ss:play_music("mus.special_stage_result_got_emerald")
        else
            res.msg_spr = ss:sprite(ANIMATION_RESULT_MESSAGES, 0, { frame_flags = 0, oam_order = 0 })
            res.msg_x = 0x42 + res_x_off
            res.msg_y = 0x1C + res_y_off
            ss:play_music("mus.special_stage_result_no_emerald")
        end
    else
        local count = 0
        for i = 0, 6 do
            if ((st.result_emeralds >> i) & 1) ~= 0 then
                count = count + 1
            end
        end
        local plural = (count > 1) and 1 or 0
        local dy = won and 0 or -16
        res.sel_y = dy + 28 + res_y_off
        res.sel_got = ss:sprite(ANIMATION_DISCLAIMERS, 8, { frame_flags = 0, oam_order = 0 })
        res.sel_num = ss:sprite(ANIMATION_DISCLAIMERS, count, { frame_flags = 0, oam_order = 0 })
        res.sel_em  = ss:sprite(ANIMATION_DISCLAIMERS, 9, { frame_flags = 0, oam_order = 0 })
        res.sel_sfx = ss:sprite(ANIMATION_DISCLAIMERS, 10 + plural, { frame_flags = 0, oam_order = 0 })
        if won then
            ss:play_music("mus.special_stage_result_got_emerald")
        else
            res.btn_retry = ss:sprite(ANIMATION_DISCLAIMERS, 12, { frame_flags = 0, oam_order = 0 })
            res.btn_exit  = ss:sprite(ANIMATION_DISCLAIMERS, 14, { frame_flags = 0, oam_order = 0 })
            ss:play_music("mus.special_stage_result_no_emerald")
        end
    end

    st.results = res
    st.phase = "results_init"
    ss:set_status({ mode2_active = false, can_pause = false, in_results = true, stage_state = 6 })
end

local function render_results_screen(st, ss)
    local vw, vh, cx, cy = ss:viewport()
    local res_x_off = cx - 120
    local res_y_off = cdiv(vh - 160, 2)
    local res = st.results
    local y_offset = 0

    if not st.select_mode then
        if st.won then
            res.char_name_spr:draw(res.char_name_x, res.char_name_y, 0)
            res.msg_spr:draw(res.msg_x, res.msg_y, 0)
        else
            res.msg_spr:draw(res.msg_x, res.msg_y, 0)
        end
    else
        res.sel_got:draw(0x1C + res_x_off, res.sel_y, 0)
        res.sel_num:draw(0x40 + res_x_off, res.sel_y, 0)
        res.sel_em:draw(0x58 + res_x_off, res.sel_y, 0)
        res.sel_sfx:draw(0x8C + res_x_off, res.sel_y, 0)
        if not st.won then
            res.btn_retry:set_anim(ANIMATION_DISCLAIMERS, (res.choice & 1) + 12, 16, 0, false)
            res.btn_retry:update()
            res.btn_retry:draw(0x24 + res_x_off, 0x8C + res_y_off, 0)
            res.btn_exit:set_anim(ANIMATION_DISCLAIMERS, ((res.choice ~ 1) & 1) + 14, 16, 0, false)
            res.btn_exit:update()
            res.btn_exit:draw(0xAC + res_x_off, 0x8C + res_y_off, 0)
            y_offset = -16
        end
    end

    if not st.won then
        res.orbit_t = u16(res.orbit_t | 0x8000)
    end
    local signed_t = s16(res.orbit_t)
    local sp34 = (signed_t >= 0) and res.orbit_t or 0x8000
    local sp30 = (res.orbit_t * 10) // 84
    local rot_wobble = res.orbit_t // 32

    local sp00 = {}
    local sp18 = {}
    for k = 1, 12 do
        sp00[k] = res.offsets_x[k]
        sp18[k] = res.offsets_y[k]
    end

    for i = 0, 6 do
        local base_a = sp30 + 0x92 * i
        for j = 0, 6 do
            sp00[j + 1] = asr(ss:sin((base_a + j * 0x92) & 0x3FF) * (7 - j), 9)
            sp18[j + 1] = asr(ss:cos((base_a + j * 0x46) & 0x3FF) * (7 - j), 9)
        end
        local r1 = ss:spline(sp00, sp34)
        local r2 = ss:spline(sp18, sp34)
        local wob_a = (i * 0x91 + rot_wobble) & 0x3FF
        local x = r1 + 0x6C + asr(ss:sin(wob_a) * 5, 11) + res_x_off
        local y = r2 + 0x5D - asr(ss:cos(wob_a) * 5, 11) + y_offset + res_y_off
        local spr = (((st.result_emeralds >> i) & 1) ~= 0) and res.emeralds[i + 1] or res.emeralds[8]
        spr:draw(x, y, 0)
    end
end

local function finish_from_results(st, ss)
    if not st.select_mode then
        local action = "hub"
        if st.won then
            -- Award zone emerald via campaign-driven collectible API (`sa3.emeralds` / `sa3.save`)
            if sa3 and sa3.emeralds and sa3.emeralds.collect then
                sa3.emeralds.collect(st.zone)
            elseif sa3 and sa3.save and sa3.save.set_collectible then
                sa3.save.set_collectible("chaos_emeralds", "emerald_" .. tostring(st.zone), true)
            end

            local all_collected = false
            if sa3 and sa3.emeralds and sa3.emeralds.all then
                all_collected = (sa3.emeralds.all() == true)
            else
                all_collected = ((st.result_emeralds & 0x7F) == 0x7F)
            end

            local flags = (sa3 and sa3.save and tonumber(sa3.save.unlock_flags)) or 0
            if all_collected and ((flags & 4) == 0) then
                if sa3 and sa3.save then
                    sa3.save.unlock_flags = (flags | 4)
                end
                action = "extra_unlock"
            end

            if sa3 and sa3.save and sa3.save.save then
                sa3.save.save()
            end
        end

        ss:finish({
            action = action,
            zone = st.zone,
            character = st.character_index,
            collected_emeralds = st.result_emeralds,
        })
    else
        local return_to_title = (st.results.choice ~= 0) or st.won
        if return_to_title then
            ss:finish({ action = "title" })
        else
            ss:finish({
                action = "retry",
                zone = 0,
                character = 0,
                collected_emeralds = 0,
            })
        end
    end
end

-- ============================== Special Stage Definition ==============================

return {
    name = "TORNADO SPECIAL STAGE",
    music = "mus.special_stage",
    tunables = {
        ring_requirements = DEFAULT_RING_REQUIREMENTS,
        forward_speed = 0x1BF00,
        floor_scroll_speed = 0x55000,
        hit_ring_loss = 5,
        boost_duration = 0xC800,
        invuln_frames = 120,
        intro_splash_frames = 140,
        intro_flyin_frames = 0xDC,
    },

    -- Campaign entry predicate (unified sa3.save)
    can_enter = function(world_id)
        if not sa3 or not sa3.save or not sa3.save.get_collectible then
            return true
        end
        local keys = sa3.save.get_collectible("special_keys", world_id or "route_99")
        return (tonumber(keys) or 0) > 0
    end,

    on_enter = function(st, ss, params)
        params = params or {}
        local cfg = (ss and ss.config) or {}
        local tun = cfg.tunables or {}

        st.zone = clamp(math.floor(tonumber(params.zone) or 0), 0, 6)
        st.character_index = math.max(0, math.floor(tonumber(params.character_index) or 0))
        st.character_id = params.character_id or params.character or "sonic"
        st.world_id = params.world_id or WORLD_IDS[st.zone] or "route_99"
        st.collected_emeralds = math.floor(tonumber(params.collected_emeralds) or 0) & 0x7F
        st.select_mode = (params.select_mode == true)
        st.demo_mode = (params.demo_mode == true)

        st.ring_requirements = tun.ring_requirements or DEFAULT_RING_REQUIREMENTS
        st.forward_speed = math.floor(tonumber(tun.forward_speed) or 0x1BF00)
        st.floor_scroll_speed = math.floor(tonumber(tun.floor_scroll_speed) or 0x55000)
        st.hit_ring_loss = math.floor(tonumber(tun.hit_ring_loss) or 5)
        st.boost_duration = math.floor(tonumber(tun.boost_duration) or 0xC800)
        st.invuln_frames = math.floor(tonumber(tun.invuln_frames) or 120)
        st.intro_splash_frames = math.floor(tonumber(tun.intro_splash_frames) or 140)
        st.intro_flyin_frames = math.floor(tonumber(tun.intro_flyin_frames) or 0xDC)

        st.phase = "splash"
        st.phase_state = 1
        st.timer = 0
        st.won = false

        -- Initial Mode 2 register state + "SPECIAL STAGE" splash (`SpecialStage_InitDisplay` + `SpecialStage_TaskShowTitle`)
        ss:set_mode(DISPCNT_MODE2)
        ss:set_bgcnt(2, BGCNT_FLOOR)
        ss:set_bgcnt(3, BGCNT_TORNADO)
        ss:set_blend(0xAF, 0, 0x10)
        ss:set_bg_scroll(2, 0, 0)
        ss:set_bg_scroll(3, 0, 0)
        ss:set_bg_sprite_bounds(2, 0, 0, 0, -1, 0x80)
        ss:set_bg_sprite_bounds(3, 0, 0, 0, -1, 0x20)
        ss:set_status({ mode2_active = false, can_pause = false, in_results = false, stage_state = 3 })

        st.splash_spr = ss:sprite(ANIMATION_TXT_SP_STAGE, 0, { frame_flags = 0, oam_order = 0 })
        ss:play_music(cfg.music or "mus.special_stage")
    end,

    on_update = function(st, ss)
        local vw, vh, cx, cy = ss:viewport()
        local inp = ss:input()
        local paused = ss:is_paused()

        -- Phase 1: "SPECIAL STAGE" splash (`SpecialStage_TaskTitleCard`)
        if st.phase == "splash" then
            if (not st.select_mode) or (st.zone == 0) then
                st.splash_spr:draw(cx, cy, 0)
                ss:set_blend(0xAF, 0, 0x10)
                st.timer = st.timer + 1
                if st.timer < st.intro_splash_frames then
                    return
                end
            end
            ss:set_blend(0xBF, 0, 0x10)
            st.timer = 0
            st.phase = "setup_0"
            return
        end

        if st.phase == "setup_0" then
            init_gameplay_scene(st, ss)
            return
        end

        -- Phase 2..5: Active Mode 2 3D Special Stage (`setup_1`, `fade_in`, `intro`, `active`, `fade_out`)
        if st.phase == "setup_1" or st.phase == "fade_in" or st.phase == "intro"
           or st.phase == "active" or st.phase == "fade_out_init" or st.phase == "fade_out" then
            local floor_cam_x = (st.phase == "fade_in" or st.phase == "intro") and 0x02000000 or st.cam_x
            -- Main controller tick (priority 0x2000)
            if st.phase == "setup_1" then
                -- `SpecialStage_TaskSpawnChildren` case 1 -> `SpecialStage_TaskWaitFadeIn` on next frame
                st.phase = "fade_in"
            elseif st.phase == "fade_in" then
                if ss:update_fade() == "complete" then
                    st.timer = 0
                    st.phase = "intro"
                    st.phase_state = 4
                end
            elseif st.phase == "intro" then
                if not paused then
                    st.timer = st.timer + 1
                end
                if st.timer >= st.intro_flyin_frames then
                    st.timer = 0
                    st.phase = "active"
                    st.phase_state = 5
                    ss:set_status({ mode2_active = true, can_pause = true, in_results = false, stage_state = 3 })
                end
            elseif st.phase == "active" then
                local ps = st.player.state
                if ps <= 6 then
                    st.phase_state = 5
                    ss:set_stage_state(3)
                elseif ps == 10 or ps == 11 then
                    st.phase_state = 6
                    ss:set_stage_state(9)
                elseif ps == 8 or ps == 13 or ps == 18 or ps == 20 then
                    st.phase_state = 7
                    st.phase = "fade_out_init"
                    ss:set_status({ mode2_active = true, can_pause = false, in_results = false, stage_state = 6 })
                else
                    st.phase_state = 5
                    ss:set_stage_state(9)
                end

                if st.phase == "active" and inp.start_pressed and not st.demo_mode and not paused then
                    ss:open_pause()
                end
            elseif st.phase == "fade_out_init" then
                ss:start_fade(1, 1, 0, 0x40, 0xBF, 0) -- Q(0.25) fade to black (`SpecialStage_TaskBeginFadeOut`)
                ss:update_fade()
                ss:set_mode(DISPCNT_MODE2_OBJWIN)
                ss:set_winout(WINOUT_FADE)
                st.phase = "fade_out"
            elseif st.phase == "fade_out" then
                if ss:update_fade() == "running" then
                    ss:set_mode(DISPCNT_MODE2_OBJWIN)
                    ss:set_winout(WINOUT_FADE)
                else
                    ss:clear_floor_hblank()
                    local won = (st.rings >= st.rings_required)
                    if st.select_mode and won and st.zone < 6 then
                        local next_emeralds = (st.collected_emeralds | (1 << st.zone)) & 0x7F
                        ss:finish({
                            action = "next_zone",
                            zone = st.zone + 1,
                            character = 0,
                            collected_emeralds = next_emeralds,
                        })
                        return
                    end
                    init_results_screen(st, ss)
                    return
                end
            end

            -- Floor HBlank Mode-7 DMA (priority 0x8000, `SpecialStageGround_TaskUpdate`)
            if not paused then
                st.floor_scroll_z = st.floor_scroll_z + st.floor_scroll_speed
            end
            local floor_cam_x_used = floor_cam_x
            ss:pad_affine_tilemap_edges(16)
            ss:update_floor_hblank(floor_cam_x_used, st.floor_scroll_z, st.angle10, st.tornado.alt_y, 64)

            -- Player (priority 0x9000)
            update_player(st, ss, inp, cx, vh, paused)

            -- Tornado (priority 0xA000)
            update_tornado(st, ss, inp, cx, vh, paused)

            -- Course objects, projectiles, scattered rings & explosions (priority 0xB000)
            update_and_render_objects(st, ss, vh, paused)

            -- HUD & banners (priority 0xD000)
            update_and_render_hud(st, ss, vw, vh, cx, cy, paused)
            return
        end

        -- Phase 6..8: Mode 0 Results Screen (`SpecialStageResults_TaskInit` -> `SpecialStageResults_TaskSlideIn` -> `SpecialStageResults_TaskWaitInput` -> `SpecialStageResults_TaskFadeOut`)
        if st.phase == "results_init" then
            st.phase = "results_slide"
            return
        end

        if st.phase == "results_slide" then
            local res = st.results
            if not st.select_mode and res.slide_steps > 0 then
                res.slide_steps = res.slide_steps - 1
                if st.won then
                    res.char_name_x = res.char_name_x - 16
                    res.msg_x = res.msg_x - 16
                else
                    res.msg_x = res.msg_x - 16
                end
            end
            res.orbit_t = u16(res.orbit_t + 0x80)
            render_results_screen(st, ss)
            if s16(res.orbit_t) < 0 then
                st.phase = "results_wait"
            end
            return
        end

        if st.phase == "results_wait" then
            local res = st.results
            res.orbit_t = u16(res.orbit_t + 0x80)
            render_results_screen(st, ss)

            if (not st.select_mode) or ((st.result_emeralds & 0x7F) == 0x7F) then
                res.wait_timer = res.wait_timer + 1
                if res.wait_timer > 120 then
                    ss:start_fade(1, 1, 0, 0x40, 0xBF, 0)
                    st.phase = "results_fade"
                end
            else
                if inp.a_pressed then
                    ss:play_sound("se.select")
                    ss:start_fade(1, 1, 0, 0x100, 0xBF, 0)
                    st.phase = "results_fade"
                elseif inp.left_pressed or inp.right_pressed then
                    res.choice = res.choice ~ 1
                    ss:play_sound("se.dpad_select")
                end
            end
            return
        end

        if st.phase == "results_fade" then
            local res = st.results
            res.orbit_t = u16(res.orbit_t + 0x80)
            render_results_screen(st, ss)
            if ss:update_fade() == "complete" then
                finish_from_results(st, ss)
            end
            return
        end
    end,

    -- Headless regression hook (`Test_TriggerSpecialStageLap1Fail` in sdl2.c)
    on_test_trigger = function(st, ss, cmd)
        if cmd == "lap1_fail" and st.course_objects and st.player then
            local objs = st.course_objects
            for i = st.course_cursor or 1, #objs do
                local o = objs[i]
                if o.id == nil or o.id < 0 then
                    break
                end
                if o.kind == 6 then
                    st.rings = 0
                    st.player.y = (o.y + 1) << 16
                    st.cam_y = st.player.y
                    if st.tornado and not st.tornado.intro_done then
                        st.tornado.intro_done = true
                        st.tornado.scale = 0x10000
                    end
                    return true
                end
            end
        end
        return false
    end,

    on_exit = function(st, ss)
        st.active = false
    end,
}
