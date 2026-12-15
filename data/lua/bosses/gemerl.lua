-- Gemerl Mini-Boss & Shared Gemerl Assist Library
-- 1:1 GBA port of src/game/sa3/bosses/gemerl_{states,attacks,states_data}.c.
--
-- Registers the standalone `"gemerl"` boss (`sa3.bosses.add("gemerl", ...)`) used in
-- Route 99 Boss (lvl=7), Sunset Hill / Toy Kingdom / Cyber Track mini-bosses, and
-- Altar Emerald (lvl=71), while also returning the helper table `M` for custom mod
-- bosses via `require("bosses/gemerl")`.

local M = {}

local I = sa3 and sa3.int

-- ---- Shared helper module API (`require("bosses/gemerl")`) ----

M.STATES = {
    IDLE = "idle",
    CHARGE = "charge",
    DASH = "dash",
    WARP = "warp",
    LASER = "laser",
    ATTACK = "attack",
    SHIELD = "shield",
    ROTATE_JUMP = "rotate_jump",
    BOOST = "boost",
    LAND = "land",
    DEFEATED = "defeated",
}

M.STATE_ANIMS = {
    [M.STATES.IDLE]        = { anim = "gemerl_idle",             variant = 0 },
    [M.STATES.CHARGE]      = { anim = "gemerl_dash_charge",      variant = 0 },
    [M.STATES.DASH]        = { anim = "gemerl_dash",             variant = 0 },
    [M.STATES.WARP]        = { anim = "gemerl_hover_away",       variant = 0 },
    [M.STATES.LASER]       = { anim = "gemerl_dash",             variant = 2 },
    [M.STATES.ATTACK]      = { anim = "gemerl_init_launch_jump", variant = 1 },
    [M.STATES.SHIELD]      = { anim = "gemerl_idle",             variant = 0 },
    [M.STATES.ROTATE_JUMP] = { anim = "gemerl_rotate_jump",      variant = 1 },
    [M.STATES.BOOST]       = { anim = "gemerl_boosting",         variant = 1 },
    [M.STATES.LAND]        = { anim = "gemerl_land_1st",         variant = 0 },
    [M.STATES.DEFEATED]    = { anim = "gemerl_defeated",         variant = 0 },
}

function M.init_state(boss, opts)
    opts = opts or {}
    boss.gemerl = {
        state = M.STATES.IDLE,
        timer = 0,
        cycle = 0,
        dash_speed = opts.dash_speed or 4.5,
        warp_cooldown = opts.warp_cooldown or 90,
        laser_speed = opts.laser_speed or 4.2,
        dir = opts.dir or -1,
        gx = opts.gx or (boss.x + (opts.ox or -36)),
        gy = opts.gy or (boss.y + (opts.oy or -8)),
        target_x = boss.x,
        target_y = boss.y,
        ox = opts.ox or -36,
        oy = opts.oy or -8,
        shield_active = false,
        part_name = opts.part_name or "gemerl",
        fx_part_name = opts.fx_part_name or "gemerl_fx",
        flash_timer = 0,
        flash_qdelay = 0,
        flash_phase = false,
        flash_colors = "palette_gemerl_hit",
        flash_applied = nil,
    }
    return boss.gemerl
end

-- Exact GBA sub_8078DB0(ANIM_PALETTE_GEMERL_HIT=1304, 0, 120, 0) hit flash:
-- UpdateSpriteAnimation at speed 10/16 (160/256) with time=2 frames per step (~3.2f half-cycle).
function M.start_hit_flash(boss, frames, flash_colors)
    local g = boss and boss.gemerl
    if not g then
        return
    end
    g.flash_timer = frames or 120
    g.flash_qdelay = 0
    g.flash_phase = false
    g.flash_colors = flash_colors or "palette_gemerl_hit"
end

function M.tick_hit_flash(boss, part_name)
    local g = boss and boss.gemerl
    if not g then
        return
    end
    local gm = boss:get_part(part_name or g.part_name)
    if not gm then
        return
    end
    local want = nil
    if (g.flash_timer or 0) > 0 then
        if (g.flash_qdelay or 0) > 0 then
            g.flash_qdelay = g.flash_qdelay - 160
        else
            g.flash_qdelay = (g.flash_qdelay or 0) + 512 - 160
            g.flash_phase = not g.flash_phase
        end
        g.flash_timer = g.flash_timer - 1
        if g.flash_phase then
            want = nil
        else
            want = g.flash_colors or "palette_gemerl_hit"
        end
    end
    if g.flash_applied ~= want then
        g.flash_applied = want
        gm:set_colors(want)
    end
end

function M.sync_part(boss, part_name)
    local g = boss.gemerl
    if not g then
        return
    end
    local gm = boss:get_part(part_name or g.part_name)
    if gm then
        local spec = M.STATE_ANIMS[g.state] or M.STATE_ANIMS[M.STATES.IDLE]
        gm:set_anim(spec.anim, spec.variant)
        gm:set_flip(g.dir > 0, false)
        gm:set_pos(g.gx, g.gy)
    end
    local fx = boss:get_part(g.fx_part_name)
    if fx then
        if g.state == M.STATES.DASH then
            fx:set_pos(g.gx - g.dir * 16, g.gy - 8)
            fx:set_anim("gemerl_dash_dust", 0)
            fx:set_visible(true)
            fx:set_flip(g.dir > 0, false)
        elseif g.state == M.STATES.SHIELD then
            fx:set_pos(g.gx, g.gy + 12)
            fx:set_anim("gemerl_shield", 0)
            fx:set_visible(true)
        elseif g.state == M.STATES.ROTATE_JUMP or g.state == M.STATES.ATTACK then
            fx:set_pos(g.gx + g.dir * 4, g.gy - 16)
            fx:set_anim("gemerl_launch_jump_cloud", 0)
            fx:set_visible(true)
        else
            fx:set_pos(g.gx, g.gy)
            fx:set_visible(false)
        end
    end
end

function M.fire_laser(boss, ox, oy, dir, speed)
    local vx = (dir or -1) * (speed or 4.2)
    local bx = (boss.gemerl and boss.gemerl.gx) or boss.x
    local by = (boss.gemerl and boss.gemerl.gy) or boss.y
    boss:play_sound("se.gemerl.laser")
    boss:spawn_projectile({
        x = bx + (ox or 0),
        y = by + (oy or 0),
        vx = vx,
        vy = 0,
        radius = 8,
        life = 110,
        anim = "gemerl_tiny_missile",
    })
end

function M.fire_spread(boss, ox, oy, dir, speed)
    local sp = speed or 3.6
    local d = dir or -1
    local bx = (boss.gemerl and boss.gemerl.gx) or boss.x
    local by = (boss.gemerl and boss.gemerl.gy) or boss.y
    boss:play_sound("se.gemerl.attack")
    for _, vy in ipairs({ -1.2, 0.0, 1.2 }) do
        boss:spawn_projectile({
            x = bx + (ox or 0),
            y = by + (oy or 0),
            vx = d * sp,
            vy = vy,
            radius = 8,
            life = 110,
            anim = "gemerl_tiny_missile",
        })
    end
end

function M.fire_missile_barrage(boss, ox, oy, dir, speed)
    local sp = speed or 3.2
    local d = dir or -1
    local bx = (boss.gemerl and boss.gemerl.gx) or boss.x
    local by = (boss.gemerl and boss.gemerl.gy) or boss.y
    boss:play_sound("se.gemerl.attack")
    for i = 1, 4 do
        local vy = -2.2 + (i - 1) * 1.1
        boss:spawn_projectile({
            x = bx + (ox or 0),
            y = by + (oy or 0),
            vx = d * (sp + (i % 2) * 0.6),
            vy = vy,
            gravity = 0.04,
            radius = 7,
            life = 120,
            anim = "gemerl_tiny_missile",
        })
    end
end

function M.stop_sounds(boss)
    if not boss then
        return
    end
    boss:stop_sound("se.gemerl.dash")
    boss:stop_sound("se.gemerl.warp")
end

function M.warp_to(boss, x, y)
    local bx = (boss.gemerl and boss.gemerl.gx) or boss.x
    local by = (boss.gemerl and boss.gemerl.gy) or boss.y
    boss:stop_sound("se.gemerl.dash")
    boss:stop_sound("se.gemerl.warp")
    boss:play_sound("se.gemerl.warp")
    boss:spawn_projectile({
        x = bx,
        y = by,
        vx = 0,
        vy = 0,
        radius = 0,
        life = 18,
        damage = false,
        anim = "gemerl_launch_jump_cloud",
    })
    if boss.gemerl then
        boss.gemerl.gx = x
        boss.gemerl.gy = y
        boss.gemerl.state = M.STATES.WARP
        boss.gemerl.timer = 0
        M.sync_part(boss)
    else
        boss.x = x
        boss.y = y
    end
end

function M.tick_assist(boss, min_x, max_x, pinch)
    if boss.defeated then
        M.stop_sounds(boss)
        return
    end
    local g = boss.gemerl
    if not g then
        g = M.init_state(boss)
    end
    M.tick_hit_flash(boss)
    if g.state == M.STATES.DEFEATED then
        M.stop_sounds(boss)
        return
    end
    g.timer = g.timer + 1
    local rate = pinch and 0.72 or 1.0

    if g.state == M.STATES.IDLE then
        g.shield_active = false
        if g.timer >= math.floor(55 * rate) then
            g.state = M.STATES.CHARGE
            g.timer = 0
            boss:play_sound("se.gemerl.charge")
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.CHARGE then
        if g.timer >= math.floor(24 * rate) then
            g.state = M.STATES.DASH
            g.timer = 0
            boss:stop_sound("se.gemerl.dash")
            boss:play_sound("se.gemerl.dash")
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.DASH then
        local sp = g.dash_speed * (pinch and 1.3 or 1.0)
        g.gx = g.gx + g.dir * sp
        if g.gx <= min_x + 28 then
            g.gx = min_x + 28
            g.dir = 1
            g.cycle = g.cycle + 1
            boss:stop_sound("se.gemerl.dash")
            if g.cycle % 2 == 0 then
                g.state = M.STATES.ROTATE_JUMP
                g.timer = 0
                M.fire_missile_barrage(boss, 16, -6, 1, g.laser_speed * 0.85)
            else
                g.state = M.STATES.LASER
                g.timer = 0
                M.fire_laser(boss, 16, 0, 1, g.laser_speed)
            end
            M.sync_part(boss)
        elseif g.gx >= max_x - 28 then
            g.gx = max_x - 28
            g.dir = -1
            g.cycle = g.cycle + 1
            boss:stop_sound("se.gemerl.dash")
            if g.cycle % 2 == 0 then
                g.state = M.STATES.BOOST
                g.timer = 0
                M.fire_spread(boss, -16, -4, -1, g.laser_speed * 0.9)
            else
                g.state = M.STATES.LASER
                g.timer = 0
                M.fire_laser(boss, -16, 0, -1, g.laser_speed)
            end
            M.sync_part(boss)
        else
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.LASER then
        if g.timer >= math.floor(35 * rate) then
            g.state = pinch and M.STATES.SHIELD or M.STATES.IDLE
            g.timer = 0
            g.shield_active = (g.state == M.STATES.SHIELD)
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.ROTATE_JUMP or g.state == M.STATES.BOOST then
        if g.timer >= math.floor(42 * rate) then
            g.state = M.STATES.LAND
            g.timer = 0
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.SHIELD then
        g.shield_active = true
        if g.timer >= math.floor(20 * rate) then
            g.shield_active = false
            g.state = M.STATES.IDLE
            g.timer = 0
            M.sync_part(boss)
        end
    elseif g.state == M.STATES.LAND or g.state == M.STATES.WARP then
        if g.timer >= math.floor(20 * rate) then
            if g.state == M.STATES.WARP then
                boss:stop_sound("se.gemerl.warp")
            end
            g.state = M.STATES.IDLE
            g.timer = 0
            M.sync_part(boss)
        end
    end
end

-- =========================================================================
-- Standalone GBA-Faithful Gemerl Boss (`sa3.bosses.add("gemerl", ...)`)
-- =========================================================================

local ZONE_1     = 0
local ZONE_2     = 1
local ZONE_4     = 3
local ZONE_6     = 5
local ZONE_FINAL = 7
local ACT_BOSS   = 7

local MS_IN_AIR        = 0x00000002
local MS_JUMPING       = 0x00000006
local MS_COLLIDING_ENT = 0x00000020
local MS_DEAD          = 0x00000100
local MS_200           = 0x00000200
local MS_FACING_LEFT   = 0x00000001
local MS_4000          = 0x00004000
local MS_1000000       = 0x01000000
local MS_10000000      = 0x10000000

-- Mask cleared by Player_8009850 when Gemerl grabs a player in State 29.
local GRAB_CLEAR_MASK = 0x232DF57E

-- gUnknown_080D56DC[0..4]: { dash_vx_q, dash_decel_q } indexed by (4 - hp)
local DASH_PARAMS = {
    [0] = { 1024, 17 },
    [1] = { 1024, 17 },
    [2] = { 1024, 17 },
    [3] = { 1024, 17 },
    [4] = { 1024, 17 },
}

-- gUnknown_080D56F0[0..4]: { jump_vy, neg_grav, dive_speed, unk3, rot_step } indexed by hp
local JUMP_PARAMS = {
    [0] = { -3072, -192, 2048, 128, 210 },
    [1] = { -3072, -192, 2048, 128, 210 },
    [2] = { -2816, -160, 1536,  96, 168 },
    [3] = { -2560, -128, 1280,  80, 138 },
    [4] = { -2048,  -80, 1024,  64, 108 },
}

-- Zone attack selection tables (gUnknown_080D5724/2C/3C/4C)
local ZONE_2_ATTACKS     = { [0] = 18, [1] = 49 }
local ZONE_4_ATTACKS     = { [0] = 18, [1] = 24, [2] = 1, [3] = 1 }
local ZONE_6_ATTACKS     = { [0] = 27, [1] = 32, [2] = 1, [3] = 1 }
local ZONE_FINAL_ATTACKS = { [0] = 27, [1] = 39, [2] = 1, [3] = 32 }

-- Missile attack tables (gemerl_attacks.c: gUnknown_080D5B00/B78/B88/BB0/BD8/BEC)
local ATTACK_COUNTS = {
    [0] = 3, [1] = 10, [2] = 5, [3] = 10, [4] = 6,
    [5] = 4, [6] = 7,  [7] = 7, [8] = 6,
}
local EXPL_OFFSETS_Q = { [0] = 0, [1] = -1024, [2] = 1024, [3] = 0 }
local RAIN_X_Q       = { [0] = 43008, [1] = 18432, [2] = 30720, [3] = 6144, [4] = 55296, [5] = 18432, [6] = 6144, [7] = 30720, [8] = 55296, [9] = 43008 }
local PAT1_OFF_X     = { [0] = 40, [1] = 35, [2] = 50, [3] = 45, [4] = 60, [5] = 55, [6] = 70, [7] = 75, [8] = 80, [9] = 85 }
local PAT3_SPEED_X   = { [0] = 400, [1] = 400, [2] = 430, [3] = 460, [4] = 490, [5] = 520, [6] = 550, [7] = 580, [8] = 610, [9] = 640 }
local PAT67_ACCEL    = {
    [0] = { [0] = 32, [1] = 40, [2] = 48, [3] = 56, [4] = 48, [5] = 40, [6] = 32 },
    [1] = { [0] = 56, [1] = 48, [2] = 40, [3] = 32, [4] = 40, [5] = 48, [6] = 56 },
}

-- gGemerlStates[0..54] (gemerl_states_data.c)
local STATE_DATA = {
    [0]  = { d = {  60,  80, 100, 120 }, fc = false, anim = "gemerl_idle",             var = 0 },
    [1]  = { d = {  60,  80, 100, 120 }, fc = true,  anim = "gemerl_idle",             var = 1 },
    [2]  = { d = {  60,  80, 100, 120 }, fc = true,  anim = "gemerl_sniff",            var = 0 },
    [3]  = { d = {  15,  20,  25,  30 }, fc = false, anim = "gemerl_dash_charge",      var = 0 },
    [4]  = { d = {  27,  36,  45,  57 }, fc = false, anim = "gemerl_defeated",         var = 0 },
    [5]  = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_dash",             var = 0 },
    [6]  = { d = {  40,  40,  40,  40 }, fc = false, anim = "gemerl_dash",             var = 1 },
    [7]  = { d = {  60,  75,  88, 110 }, fc = false, anim = "gemerl_dash",             var = 2 },
    [8]  = { d = { 120, 120, 120, 120 }, fc = false, anim = "gemerl_hover_away",       var = 0 },
    [9]  = { d = {  30,  30,  30,  30 }, fc = false, anim = "gemerl_get_up",           var = 0 },
    [10] = { d = { 120, 120, 120, 120 }, fc = false, anim = "gemerl_land_1st",         var = 0 },
    [11] = { d = {  69,  69,  69,  69 }, fc = false, anim = "gemerl_land_1st",         var = 1 },
    [12] = { d = { 120, 120, 120, 120 }, fc = false, anim = "gemerl_land_2nd",         var = 0 },
    [13] = { d = {  31,  31,  31,  31 }, fc = false, anim = "gemerl_land_2nd",         var = 1 },
    [14] = { d = { 120, 120, 120, 120 }, fc = false, anim = "gemerl_land_3rd",         var = 0 },
    [15] = { d = {  25,  25,  25,  25 }, fc = false, anim = "gemerl_land_3rd",         var = 1 },
    [16] = { d = {  30,  30,  30,  30 }, fc = false, anim = "gemerl_idle",             var = 1 },
    [17] = { d = {  30,  30,  30,  30 }, fc = false, anim = "gemerl_dash_charge",      var = 0 },
    [18] = { d = {   6,   6,   6,   6 }, fc = true,  anim = "gemerl_rotate_jump",      var = 0 },
    [19] = { d = {  60,  60,  60,  60 }, fc = false, anim = "gemerl_rotate_jump",      var = 1 },
    [20] = { d = {  10,  10,  10,  10 }, fc = false, anim = "gemerl_rotate_jump",      var = 2 },
    [21] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_rotate_jump",      var = 3 },
    [22] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_land_3rd",         var = 0 },
    [23] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_dash",             var = 0 },
    [24] = { d = {  37,  37,  37,  37 }, fc = true,  anim = "gemerl_init_launch_jump", var = 0 },
    [25] = { d = {  13,  18,  20,  23 }, fc = false, anim = "gemerl_init_launch_jump", var = 1 },
    [26] = { d = {   1,   1,   1,   1 }, fc = false, anim = "gemerl_idle",             var = 0 },
    [27] = { d = {  26,  32,  36,  40 }, fc = true,  anim = "gemerl_boosting",         var = 0 },
    [28] = { d = {  18,  20,  23,  28 }, fc = false, anim = "gemerl_boosting",         var = 1 },
    [29] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_boosting",         var = 1 },
    [30] = { d = {  20,  27,  34,  40 }, fc = false, anim = "gemerl_dash",             var = 1 },
    [31] = { d = {  21,  23,  27,  30 }, fc = false, anim = "gemerl_idle",             var = 1 },
    [32] = { d = {   6,   6,   6,   6 }, fc = true,  anim = "gemerl_rotate_jump",      var = 0 },
    [33] = { d = {  60,  60,  60,  60 }, fc = false, anim = "gemerl_rotate_jump",      var = 1 },
    [34] = { d = {  10,  10,  10,  10 }, fc = true,  anim = "gemerl_rotate_jump",      var = 2 },
    [35] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_rotate_jump",      var = 3 },
    [36] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_land_3rd",         var = 0 },
    [37] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_land_3rd",         var = 0 },
    [38] = { d = {  16,  19,  22,  25 }, fc = false, anim = "gemerl_land_3rd",         var = 1 },
    [39] = { d = {   6,   6,   6,   6 }, fc = true,  anim = "gemerl_rotate_jump",      var = 0 },
    [40] = { d = {  60,  60,  60,  60 }, fc = false, anim = "gemerl_rotate_jump",      var = 1 },
    [41] = { d = {  10,  10,  10,  10 }, fc = false, anim = "gemerl_rotate_jump",      var = 2 },
    [42] = { d = {   6,   8,  10,  12 }, fc = false, anim = "gemerl_boosting",         var = 2 },
    [43] = { d = {   7,  10,  13,  18 }, fc = false, anim = "gemerl_boosting",         var = 3 },
    [44] = { d = { 120, 120, 120, 120 }, fc = false, anim = "gemerl_rotate_jump",      var = 3 },
    [45] = { d = {   6,   8,  10,  12 }, fc = false, anim = "gemerl_boosting",         var = 2 },
    [46] = { d = {   7,  10,  13,  18 }, fc = false, anim = "gemerl_boosting",         var = 3 },
    [47] = { d = {   0,   0,   0,   0 }, fc = false, anim = "gemerl_land_3rd",         var = 0 },
    [48] = { d = {  16,  19,  22,  25 }, fc = false, anim = "gemerl_land_3rd",         var = 1 },
    [49] = { d = {  60,  70,  80,  90 }, fc = true,  anim = "gemerl_idle",             var = 0 },
    [50] = { d = {  10,  10,  10,  10 }, fc = true,  anim = "gemerl_idle",             var = 0 },
    [51] = { d = {   1,   1,   1,   1 }, fc = false, anim = "gemerl_defeated",         var = 0 },
    [52] = { d = { 210, 210, 210, 210 }, fc = true,  anim = "gemerl_sniff",            var = 0 },
    [53] = { d = {   1,   1,   1,   1 }, fc = false, anim = "gemerl_defeated",         var = 0 },
    [54] = { d = {   1,   1,   1,   1 }, fc = false, anim = "gemerl_defeated",         var = 0 },
}

-- ---- Fixed-point & GBA trig helpers ----

local function gba_sin(a)
    if I and I.sin then return I.sin(a % 1024) end
    return math.floor(math.sin((a % 1024) * (math.pi * 2 / 1024)) * 16384)
end

local function gba_cos(a)
    if I and I.cos then return I.cos(a % 1024) end
    return math.floor(math.cos((a % 1024) * (math.pi * 2 / 1024)) * 16384)
end

local function gba_atan2(dy, dx)
    if I and I.atan2_1024 then return I.atan2_1024(dy, dx) end
    local rad = math.atan(dy, dx)
    return math.floor((rad / (math.pi * 2)) * 1024) % 1024
end

local function gba_rand32()
    if I and I.rand32 then return I.rand32() end
    return math.random(0, 0x7FFFFFFF)
end

local function asr(v, s)
    if I and I.asr then return I.asr(v, s) end
    return math.floor(v / (2 ^ s))
end

local function q_to_i(q)
    return asr(q, 8)
end

local function i_to_q(i)
    return math.floor(i) * 256
end

local function s16(v)
    if I and I.s16 then return I.s16(v) end
    v = math.floor(v) % 65536
    return (v >= 32768) and (v - 65536) or v
end

local function rot1024_to_deg(rot)
    return ((rot % 1024) * 360.0) / 1024.0
end

local function is_between(v, lo, span)
    return v > lo and v < (lo + span)
end

local function floor_probe(wy, wx)
    if sa3 and sa3.terrain and sa3.terrain.probe then
        local d = sa3.terrain.probe(wy, wx, 1, "down")
        return d
    end
    return 16
end

-- ---- Player collision & bounce helpers (sub_802C080 / sub_8020CE0 / sub_8020E3C / sub_80044CC) ----

local function is_player_uncollidable(p)
    if not p then return true end
    local ms = p.move_state or 0
    if I.band(ms, MS_10000000 + MS_1000000 + MS_200 + MS_DEAD) ~= 0 then
        return true
    end
    local st = sa3.stage and sa3.stage.state or 3
    if st == 6 or st == 7 or st == 8 then
        return true
    end
    local role = p.role or 0
    if role ~= 1 and role ~= 2 and role ~= 4 then
        return true
    end
    if p.state == "shared.hurt" or p.state == "hurt" then
        return true
    end
    return false
end

local function boxes_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax1 <= bx2 and ax2 >= bx1 and ay1 <= by2 and ay2 >= by1
end

local function player_body_overlaps(p, x1, y1, x2, y2)
    if is_player_uncollidable(p) then
        return false
    end
    local px = q_to_i(p.x_q or i_to_q(p.x))
    local py = q_to_i(p.y_q or i_to_q(p.y))
    local hw = p.half_width or 8
    local hh = p.half_height or 16
    local anim_slot = p.animation
    if anim_slot == "hanging" or anim_slot == "hanging_turn" then
        if p.gravity_flipped then
            py = py - 32
        else
            py = py + 32
        end
    end
    return boxes_overlap(x1, y1, x2, y2, px - hw, py - hh, px + hw, py + hh)
end

local function hurt_player_on_box(boss, p, x1, y1, x2, y2)
    if not player_body_overlaps(p, x1, y1, x2, y2) then
        return false
    end
    boss:hurt_player(p)
    return true
end

-- Exact sub_80044CC(Player *p): bounce player after hitting Gemerl.
local function bounce_player_gba(p)
    if not p then return end
    local ms = I.bor(p.move_state or 0, MS_4000)
    p.move_state = ms
    local act = sa3.stage and sa3.stage.act or 0
    local zone = sa3.stage and sa3.stage.zone or 0
    if act == ACT_BOSS then
        if p.in_air then
            p.speed_x_q = 0
            p.speed_y_q = (zone == 2) and 0 or -768
            p.move_state = I.bor(I.band(p.move_state, 0xDDFFFFBF), MS_JUMPING)
            p:set_anim(math.abs(p.speed_x_q) < 320 and "spin_jump_a" or "spin_jump_b")
            p:set_state("shared.airborne_update")
        end
    else
        local jumping = I.band(ms, MS_JUMPING) == MS_JUMPING
        local anim = p.anim or 0
        if jumping or anim == 259 or anim == 260 then
            p.speed_x_q = asr(p.speed_x_q or 0, 1)
            if (p.speed_y_q or 0) >= 0 then
                p.speed_y_q = -768
            end
            p.move_state = I.bor(I.band(p.move_state, 0xDDFFFFBF), MS_JUMPING)
            p:set_anim(math.abs(p.speed_x_q) < 320 and "spin_jump_a" or "spin_jump_b")
            p:set_state("shared.airborne_update")
            p:set_boost(false)
        end
    end
end

-- Exact Player_8009850(p): freeze player in Gemerl's State 29 grab.
local function grab_player_gba(p, face_right)
    if not p then return end
    p:stop_sound("water_run", "se.water_run")
    local ms = I.band(p.move_state or 0, I.bnot(GRAB_CLEAR_MASK))
    if face_right then
        ms = I.band(ms, I.bnot(MS_FACING_LEFT))
    else
        ms = I.bor(ms, MS_FACING_LEFT)
    end
    ms = I.bor(ms, MS_COLLIDING_ENT)
    p.move_state = ms
    p.flag0 = 0
    p.flags_61 = 0
    p.b99 = 0
    p.b9a = 0
    p.cam_offset_y_q = 0
    p:set_anim("hit")
    p.speed_x_q = 0
    p.speed_y_q = 0
    p.ground_speed_q = 0
    p:set_state("held_by_rocket_or_gemerl")
end

local function sprite_box_at(spr, slot, wx, wy)
    if not spr or not spr.valid then return nil end
    local x1, y1, x2, y2 = spr:box(slot)
    if x1 == nil then return nil end
    -- Translate from sprite's current position to explicit (wx, wy)
    local dx = wx - spr.x
    local dy = wy - spr.y
    return x1 + dx, y1 + dy, x2 + dx, y2 + dy
end

-- ---- Gemerl sprite & particle helpers ----

local function safe_destroy_sprite(spr)
    if spr and spr.valid then
        spr:destroy()
    end
end

local function sync_main_sprite(self, draw_x, draw_y)
    local spr = self.spr_main
    if not spr or not spr.valid then return end
    if self.hidden then
        spr.visible = false
        return
    end
    spr.visible = true
    spr.x = draw_x
    spr.y = draw_y
    spr.speed = (self.hitstop > 0 and self.g_hp > 0) and 0.0 or 1.0
    if self.rot ~= 0 and self.g_hp > 0 then
        -- Match GBA affine transform: positive qScaleX, no X_FLIP negation (variant+1 handles direction)
        spr.flip_h = false
        spr.rotation = rot1024_to_deg(self.rot)
    else
        spr.rotation = 0.0
        spr.flip_h = self.facing_right
    end
    -- Exact 3f white strobe flash (sub_8078DB0(ANIM_PALETTE_GEMERL_HIT=1304, 0, 120, 0))
    local want_colors = nil
    if self.flash_timer > 0 then
        if self.flash_qdelay > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = self.flash_qdelay + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        self.flash_timer = self.flash_timer - 1
        if self.flash_phase then
            want_colors = nil
        else
            want_colors = "palette_gemerl_hit"
        end
    end
    if self.flash_applied ~= want_colors then
        self.flash_applied = want_colors
        spr.colors = want_colors
    end
end

local function face_arena_center(self)
    local mid_q = i_to_q(asr((sa3.camera.min_x or 0) + (sa3.camera.max_x or 240), 1))
    self.facing_right = (mid_q > self.qx)
end

local function set_vx(self, mag)
    self.vx = s16(self.facing_right and mag or -mag)
end

local function set_vy(self, val)
    self.vy = s16(val)
end

local function add_accel(self, ax, ay)
    if self.facing_right then
        self.vx = s16(self.vx - ax)
    else
        self.vx = s16(self.vx + ax)
    end
    self.vy = s16(self.vy - ay)
end

local function start_dust(self, variant)
    self.dust_var = variant
    self.dust_frames = (variant == 1) and 6 or -1 -- var 0 loops, var 1 ends after 6f
    local spr = self.spr_dust
    if spr and spr.valid then
        spr.variant = variant
        spr:reset()
    end
end

local function tick_dust(self)
    local spr = self.spr_dust
    if not spr or not spr.valid then return end
    if self.dust_frames == 0 then
        spr.visible = false
        return
    end
    if self.dust_frames > 0 then
        self.dust_frames = self.dust_frames - 1
    end
    spr.visible = true
    spr.flip_h = self.facing_right
    spr.x = q_to_i(self.qx) + (self.facing_right and -16 or 16)
    spr.y = q_to_i(self.qy) - 8
end

local function start_shield_fx(self)
    self.fx_kind = "shield"
    self.fx_timer = 20
    local spr = self.spr_fx
    if spr and spr.valid then
        spr.anim = "gemerl_shield"
        spr.variant = 0
        spr.oam_order = 18
        spr:reset()
    end
end

local function start_cloud_fx(self)
    self.fx_kind = "cloud"
    self.fx_timer = 18
    local spr = self.spr_fx
    if spr and spr.valid then
        spr.anim = "gemerl_launch_jump_cloud"
        spr.variant = 0
        spr.oam_order = 20
        spr:reset()
    end
end

local function tick_shield_fx(self)
    local spr = self.spr_fx
    if not spr or not spr.valid then return end
    if self.fx_timer > 0 and self.fx_kind == "shield" then
        self.fx_timer = self.fx_timer - 1
        spr.visible = true
        spr.x = q_to_i(self.qx)
        spr.y = q_to_i(self.qy) + 12
    else
        spr.visible = false
    end
end

local function tick_cloud_fx(self)
    local spr = self.spr_fx
    if not spr or not spr.valid then return end
    if self.fx_timer > 0 and self.fx_kind == "cloud" then
        self.fx_timer = self.fx_timer - 1
        spr.visible = true
        spr.x = q_to_i(self.qx) + (self.facing_right and -4 or 4)
        spr.y = q_to_i(self.qy) - 16
    else
        spr.visible = false
    end
end

local function spawn_particle(self, anim, variant, wx, wy, speed, angle, life, gravity)
    local vx = asr(gba_cos(angle % 1024) * speed, 14)
    local vy = asr(gba_sin(angle % 1024) * speed, 14)
    local spr = sa3.sprites.spawn({
        anim = anim,
        variant = variant,
        x = wx,
        y = wy,
        world_space = true,
        priority = 1,
        oam_order = 8,
        visible = true,
    })
    self.particles[#self.particles + 1] = {
        qx = i_to_q(wx),
        qy = i_to_q(wy),
        vx = s16(vx),
        vy = s16(vy),
        grav = s16(gravity or 0),
        life = life,
        spr = spr,
    }
end

local function tick_particles(self)
    local list = self.particles
    local n = #list
    for i = n, 1, -1 do
        local pt = list[i]
        if pt.life <= 0 then
            safe_destroy_sprite(pt.spr)
            table.remove(list, i)
        else
            pt.life = pt.life - 1
            pt.vy = s16(pt.vy + pt.grav)
            pt.qx = pt.qx + pt.vx
            pt.qy = pt.qy + pt.vy
            if pt.spr and pt.spr.valid then
                pt.spr.x = q_to_i(pt.qx)
                pt.spr.y = q_to_i(pt.qy)
            end
        end
    end
end

local function switch_state(self, state_id)
    local st = STATE_DATA[state_id]
    self.state_id = state_id
    if self.g_hp ~= 0 then
        self.state_timer = st.d[self.g_hp] or st.d[1]
    else
        self.state_timer = st.d[1]
    end
    self.hitboxes_cleared = true
    local spr = self.spr_main
    if spr and spr.valid then
        spr.anim = st.anim
        spr.variant = st.var
        spr:reset()
    end
    if st.fc then
        face_arena_center(self)
    end
end

local function switch_state_after_delay(self, next_id)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        switch_state(self, next_id)
        return true
    end
    return false
end

local function step_vy_floor(self, accel_y)
    self.vy = s16(self.vy + accel_y)
    local res = floor_probe(q_to_i(self.qy + 0xB00), q_to_i(self.qx))
    if res <= 0 then
        self.qy = I.band(self.qy + i_to_q(res + 1), I.bnot(0xFF)) - 1
        self.vy = 0
        return true
    end
    return false
end

local function apply_movement_and_floor(self)
    self.qx = self.qx + self.vx
    self.qy = self.qy + self.vy
    local res = floor_probe(q_to_i(self.qy + 0xB00), q_to_i(self.qx))
    if res <= 0 then
        self.qy = I.band(self.qy + i_to_q(res + 1), I.bnot(0xFF)) - 1
        self.vy = 0
    end
    if self.state_id ~= 8 then
        local min_q = i_to_q(sa3.camera.min_x)
        local max_q = i_to_q(sa3.camera.max_x)
        if self.qx < min_q then
            self.qx = min_q
        elseif self.qx > max_q then
            self.qx = max_q
        end
    end
end

local function clamp_x_to_camera(self)
    if self.state_id ~= 8 then
        local min_q = i_to_q(sa3.camera.min_x)
        local max_q = i_to_q(sa3.camera.max_x)
        if self.qx < min_q then
            self.qx = min_q
        elseif self.qx > max_q then
            self.qx = max_q
        end
    end
end

local function pick_next_attack(self)
    local zone = sa3.stage and sa3.stage.zone or self.zone
    local next_state = 1
    if zone == ZONE_1 then
        next_state = 49
    elseif zone == ZONE_2 then
        local idx = I.band(I.lsr(gba_rand32(), 16), 1)
        next_state = ZONE_2_ATTACKS[idx]
    elseif zone == ZONE_4 then
        local idx = I.band(I.lsr(gba_rand32(), 16), 3)
        next_state = ZONE_4_ATTACKS[idx]
    elseif zone == ZONE_6 then
        local idx = I.band(I.lsr(gba_rand32(), 16), 3)
        next_state = ZONE_6_ATTACKS[idx]
    elseif zone == ZONE_FINAL then
        local idx = I.band(I.lsr(gba_rand32(), 16), 3)
        next_state = ZONE_FINAL_ATTACKS[idx]
    else
        next_state = 1
    end
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        switch_state(self, next_state)
    end
end

-- ---- Missile attack system (1:1 port of gemerl_attacks.c) ----

local function missile_set_rot(m, angle)
    m.rot = I.band(angle - 256, 0x3FF)
end

local function missile_floor_check(self, m, do_shake)
    local res = floor_probe(q_to_i(m.qy + 0xA), q_to_i(m.qx))
    if res <= 0 then
        m.qy = I.band(m.qy + i_to_q(res + 1), I.bnot(0xFF)) - 1
        if do_shake then
            self:screen_shake(0x200, 0x40, 0, 0x91)
        end
        return true
    end
    return false
end

local function spawn_missile(self, pattern, slot, extra)
    local qx = self.facing_right and (self.qx - 1024) or (self.qx + 1024)
    local qy = self.qy - 2048
    local spr = sa3.sprites.spawn({
        anim = "gemerl_tiny_missile",
        variant = 0,
        x = q_to_i(qx),
        y = q_to_i(qy),
        world_space = true,
        priority = 1,
        oam_order = 18,
        visible = true,
    })
    local m = {
        pattern = pattern,
        phase = 1, -- 1 = callbackA, 2 = callbackB, 3 = exploding
        slot = slot,
        extra = extra,
        qx = qx,
        qy = qy,
        prev_qx = qx,
        prev_qy = qy,
        accel = ((4 - self.g_hp) * 32) + 32,
        vx = 0,
        vy = 0,
        timer = 0,
        rot = 0,
        face_right = self.facing_right,
        hp_snap = self.g_hp,
        spr = spr,
        expls = {},
    }
    self.missiles[#self.missiles + 1] = m
    if pattern ~= 8 then
        self:play_sound("se.special_stage.boost") -- SE_527
    end
end

local function destroy_missile(self, idx)
    local m = self.missiles[idx]
    if not m then return end
    self.missile_slots[m.slot] = 0
    safe_destroy_sprite(m.spr)
    for k = 0, 3 do
        if m.expls[k] then
            safe_destroy_sprite(m.expls[k].spr)
        end
    end
    table.remove(self.missiles, idx)
end

local function step_missile_ai(self, m)
    local cam = sa3.camera
    local pat = m.pattern

    if pat == 0 then
        if m.phase == 1 then -- sub_807AA04
            m.rot = 0
            m.vx = s16(m.vx + asr(gba_cos(0x300) * m.accel, 14))
            m.vy = s16(m.vy + asr(gba_sin(0x300) * m.accel, 14))
            m.qy = m.qy + m.vy
            if m.qy < i_to_q(cam.min_y) then
                m.vy = 0
                m.phase = 2
            end
        else -- sub_807AA80
            m.rot = 0x200
            local arena_w = math.max(240, cam.max_x - cam.min_x)
            local x_off = math.floor(((RAIN_X_Q[m.extra] or 0) * arena_w) / 240)
            m.qx = x_off + i_to_q(cam.min_x)
            m.vx = s16(m.vx + asr(gba_cos(0x100) * m.accel, 14))
            m.vy = s16(m.vy + asr(gba_sin(0x100) * m.accel, 14))
            m.qy = m.qy + m.vy
        end
        return false

    elseif pat == 1 then
        if m.phase == 1 then -- sub_807AB0C
            m.vy = s16(m.vy - 0x40)
            m.qy = m.qy + m.vy
            if m.qy < i_to_q(cam.min_y) then
                m.rot = 0x200
                local ox = i_to_q(PAT1_OFF_X[m.slot] or 40)
                if m.face_right then
                    m.qx = m.qx - ox
                    m.rot = m.rot - 0x50
                else
                    m.qx = m.qx + ox
                    m.rot = m.rot + 0x50
                end
                m.qy = 0
                m.vx = 0
                m.vy = 0
                m.phase = 2
            end
        else -- sub_807B52C
            local ang = I.band(m.rot - 256, 0x3FF)
            m.vx = s16(m.vx + asr(gba_cos(ang) * m.accel, 14))
            m.vy = s16(m.vy + asr(gba_sin(ang) * m.accel, 14))
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
        end
        return false

    elseif pat == 2 then
        if m.phase == 1 then -- sub_807B59C
            m.rot = 0
            m.vy = s16(m.vy - 0x20)
            m.qy = m.qy + m.vy
            if m.vy < -1024 then
                m.phase = 2
            end
        else -- sub_807ABB8
            local ax = asr(m.accel, 2) + (m.slot * 4)
            m.vx = s16(m.face_right and (m.vx + ax) or (m.vx - ax))
            m.vy = s16(m.vy + asr(m.accel, 1) + 32)
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            missile_set_rot(m, gba_atan2(q_to_i(m.prev_qy - m.qy), q_to_i(m.prev_qx - m.qx)))
        end
        return false

    elseif pat == 3 then
        if m.phase == 1 then -- sub_807AC48
            if m.vy > -768 then
                m.vy = s16(m.vy - 0x30)
            else
                m.vx = s16(m.face_right and (m.vx + 80) or (m.vx - 80))
            end
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            local crossed = m.face_right and (m.qx > i_to_q(cam.max_x + 20)) or (m.qx < i_to_q(cam.min_x - 20))
            if crossed then
                m.phase = 2
                m.vx = 0
                m.vy = 0
                local r2 = cam.max_y - 40
                m.qy = i_to_q(r2 - (70 * (m.slot % 2)))
                if m.hp_snap == 1 then
                    m.qy = m.qy + ((m.slot % 2 == 1) and i_to_q(m.slot) or -i_to_q(m.slot))
                end
                local pad = (50 - m.slot * 4) * 1024
                if m.face_right then
                    m.qx = i_to_q(cam.max_x + 20) + pad
                else
                    m.qx = i_to_q(cam.min_x - 20) - pad
                end
            end
            missile_set_rot(m, gba_atan2(q_to_i(m.prev_qy - m.qy), q_to_i(m.prev_qx - m.qx)))
            return false
        else -- sub_807AD88
            local sp = PAT3_SPEED_X[m.slot] or 400
            local done = false
            if m.face_right then
                if m.qx >= i_to_q(cam.min_x + 40) then
                    m.vx = -sp
                else
                    done = true
                end
            else
                if m.qx > i_to_q(cam.max_x - 40) then
                    done = true
                else
                    m.vx = sp
                end
            end
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            missile_set_rot(m, gba_atan2(q_to_i(m.prev_qy - m.qy), q_to_i(m.prev_qx - m.qx)))
            return done
        end

    elseif pat == 4 then
        if m.phase == 1 then -- sub_807AE3C
            local min_y = i_to_q(math.max(cam.min_y, cam.max_y - cam.view_height) + m.slot * 20)
            local at_top, spinning = false, false
            if m.qy <= min_y then
                m.timer = m.timer + 1
                if m.timer < 16 then spinning = true end
                at_top = true
            else
                if m.timer == 0 then
                    m.vx = m.face_right and 0xD0 or -0xD0
                    m.vy = -768 - ((6 - m.slot) * 0x6C)
                end
                m.timer = m.timer + 1
                m.vy = s16(m.vy + 0x20)
                m.qx = m.qx + m.vx
                m.qy = m.qy + m.vy
                if m.qy < min_y then m.timer = 0 end
            end
            if at_top then
                if not spinning then
                    m.phase = 2
                    m.timer = 0
                    local p1 = sa3.player(0)
                    local px = p1 and (p1.x_q or i_to_q(p1.x)) or m.qx
                    local py = p1 and (p1.y_q or i_to_q(p1.y)) or m.qy
                    m.rot = gba_atan2(q_to_i(m.qy - py), q_to_i(m.qx - px))
                else
                    m.rot = I.band(m.rot + (m.face_right and 0x40 or -0x40), 0x3FF)
                end
                m.vx = 0
                m.vy = 0
                m.qy = min_y
            else
                m.rot = gba_atan2(q_to_i(m.prev_qy - m.qy), q_to_i(m.prev_qx - m.qx))
            end
            missile_set_rot(m, m.rot)
            return false
        else -- sub_807AFBC
            m.timer = m.timer + 1
            local done = (m.timer == 120)
            if not done and m.timer >= (m.hp_snap * 20) then
                local ang = I.band(m.rot - 256, 0x3FF)
                m.vx = s16(m.vx + asr(gba_cos(ang) * (m.accel + 0x40), 16))
                m.vy = s16(m.vy + asr(gba_sin(ang) * (m.accel + 0x40), 16))
            end
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            return done
        end

    elseif pat == 5 then
        if m.phase == 1 then -- sub_807B064
            local top_y = i_to_q(math.max(cam.min_y + 10, cam.max_y - math.min(150, cam.view_height - 10)))
            if m.qy > top_y then
                m.vx = 0
                m.vy = -0x3E0
                m.qy = m.qy + m.vy
                m.rot = gba_atan2(q_to_i(m.prev_qy - m.qy), q_to_i(m.prev_qx - m.qx))
            else
                m.phase = 2
                m.timer = 0
                m.vx = 0
                m.vy = 0
                m.qy = top_y
                m.rot = m.face_right and 0x220 or 0x3E0
            end
            missile_set_rot(m, m.rot)
            return false
        else -- sub_807B10C
            local ang = I.band(m.rot - 256, 0x3FF)
            local sp = asr(m.accel, 1) + 0x40
            m.vx = s16(asr(gba_cos(ang) * sp, 10))
            m.vy = s16(asr(gba_sin(ang) * sp, 10))
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            local next_ang = m.rot + 256
            if m.vx < 0 and m.qx < i_to_q(cam.min_x) then
                m.qx = i_to_q(cam.min_x)
                next_ang = 0x220
            elseif m.vx > 0 and m.qx > i_to_q(cam.max_x) then
                m.qx = i_to_q(cam.max_x)
                next_ang = 0x3E0
            end
            missile_set_rot(m, next_ang)
            return false
        end

    elseif pat == 6 or pat == 7 then
        if m.phase == 1 then -- sub_807B1E4
            m.rot = I.band(m.rot + (m.face_right and 0xC0 or -0xC0), 0x3FF)
            if m.timer == 0 then
                m.qy = m.qy + 0x800
                m.timer = 1
            end
            if self.missile_release ~= 0 then
                m.phase = 2
                m.timer = 90
                local p1 = sa3.player(0)
                local px = p1 and (p1.x_q or i_to_q(p1.x)) or m.qx
                local py = p1 and (p1.y_q or i_to_q(p1.y)) or m.qy
                missile_set_rot(m, gba_atan2(q_to_i(m.qy - py), q_to_i(m.qx - px)))
            end
            return false
        else -- sub_807B280
            local ang = I.band(m.rot - 256, 0x3FF)
            local row = (pat ~= 6) and 1 or 0
            m.timer = m.timer - 1
            local done = (m.timer == 0)
            local base = (PAT67_ACCEL[row][m.slot] or 32) - ((m.hp_snap * 4) - 16)
            m.vx = s16(m.vx + asr(gba_cos(ang) * base, 14))
            m.vy = s16(m.vy + asr(gba_sin(ang) * base, 14))
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            return done
        end

    elseif pat == 8 then
        if m.phase == 1 then -- sub_807B368
            if m.timer < 16 then
                if m.timer == 0 then
                    m.accel = ((4 - m.hp_snap) * 4) + 32
                    m.qx = m.qx + (m.face_right and 0x400 or -0x400)
                    m.qy = m.qy + 0x800
                    m.rot = (170 * m.slot) % 1024
                    m.timer = 1
                end
                m.qx = m.qx + m.vx
                m.qy = m.qy + m.vy
            end
            m.rot = I.band(m.rot + (m.face_right and 16 or -16), 0x3FF)
            local ang = I.band(m.rot - 256, 0x3FF)
            m.vx = s16(asr(gba_cos(ang) * m.accel, 11))
            m.vy = s16(asr(gba_sin(ang) * m.accel, 11))
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            if self.missile_release ~= 0 then
                m.phase = 2
                m.timer = 45
            end
            return false
        else -- sub_807B498
            local ang = I.band(m.rot - 256, 0x3FF)
            m.timer = m.timer - 1
            local done = (m.timer == 0)
            m.rot = I.band(m.rot + (m.face_right and 8 or -8), 0x3FF)
            m.vx = s16(asr(gba_cos(ang) * m.accel, 9))
            m.vy = s16(asr(gba_sin(ang) * m.accel, 9))
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            return done
        end
    end
    return false
end

-- Exact sub_807A8B4: staggered 4-explosion chain along missile heading
local function tick_missile_explosion(self, m)
    local top_idx = math.min(3, I.lsr(m.timer, 2))
    local wx = q_to_i(m.qx)
    local wy = q_to_i(m.qy)

    if I.band(m.timer, 3) == 0 and m.timer < 13 then
        local off = EXPL_OFFSETS_Q[top_idx] or 0
        local ex = wx + asr(gba_sin(m.rot) * off, 22)
        local ey = wy + asr(gba_cos(m.rot) * off, 22)
        local espr = sa3.sprites.spawn({
            anim = "explosion_1273",
            variant = 1,
            x = ex,
            y = ey,
            world_space = true,
            priority = 1,
            oam_order = 10,
            visible = true,
        })
        m.expls[top_idx] = { x = ex, y = ey, spr = espr }
    end

    local start_idx = (m.timer < 21) and 0 or I.lsr(m.timer - 20, 2)
    for k = 0, 3 do
        local e = m.expls[k]
        if e and e.spr and e.spr.valid then
            if k >= start_idx and k <= top_idx then
                e.spr.visible = true
                local x1, y1, x2, y2 = sprite_box_at(e.spr, 0, e.x, e.y)
                if x1 then
                    for pi = 0, 1 do
                        hurt_player_on_box(self, sa3.player(pi), x1, y1, x2, y2)
                    end
                end
            else
                e.spr.visible = false
            end
        end
    end
end

local function tick_missiles(self)
    local list = self.missiles
    for i = #list, 1, -1 do
        local m = list[i]
        if self.g_hp <= 0 then
            destroy_missile(self, i)
        elseif m.phase == 3 then -- sub_807B5E4
            m.qx = m.qx + m.vx
            m.qy = m.qy + m.vy
            missile_floor_check(self, m, false)
            m.timer = m.timer + 1
            if m.timer == 32 then
                destroy_missile(self, i)
            else
                tick_missile_explosion(self, m)
            end
        else -- Task_10C_807A784
            local hit = step_missile_ai(self, m)
            local wx, wy = q_to_i(m.qx), q_to_i(m.qy)
            if m.spr and m.spr.valid then
                local x1, y1, x2, y2 = sprite_box_at(m.spr, 0, wx, wy)
                if x1 then
                    for pi = 0, 1 do
                        if hurt_player_on_box(self, sa3.player(pi), x1, y1, x2, y2) then
                            hit = true
                        end
                    end
                end
            end
            if missile_floor_check(self, m, true) then
                hit = true
            end
            if hit then
                m.timer = 0
                m.phase = 3
                if m.spr and m.spr.valid then
                    m.spr.visible = false
                end
                tick_missile_explosion(self, m)
                self:play_sound("se.capsule_destroy")
            else
                m.prev_qx = m.qx
                m.prev_qy = m.qy
                if m.spr and m.spr.valid then
                    m.spr.x = wx
                    m.spr.y = wy
                    m.spr.rotation = rot1024_to_deg(m.rot)
                end
            end
        end
    end
end

-- ---- Gemerl damage & collision checks (sub_8067B94, sub_8067D20, sub_8067590) ----

local function check_hit_body(self, vulnerable, attack_first)
    if self.hitboxes_cleared then
        return false
    end
    local spr = self.spr_main
    if not spr or not spr.valid then
        return false
    end
    local wx = q_to_i(self.qx)
    local wy = q_to_i(self.qy)
    local hx1, hy1, hx2, hy2 = sprite_box_at(spr, 0, wx, wy)
    local ax1, ay1, ax2, ay2 = sprite_box_at(spr, 1, wx, wy)

    if self.g_invuln > 0 then
        local hurt_during_invuln = attack_first or (self.g_invuln < 60)
        if hurt_during_invuln and ax1 then
            for pi = 0, 1 do
                hurt_player_on_box(self, sa3.player(pi), ax1, ay1, ax2, ay2)
            end
        end
        return false
    end

    if sa3.objects and sa3.objects.cheese_register_target then
        sa3.objects.cheese_register_target(wx, wy)
    end

    local was_hit = false
    if hx1 and self.check_attack_overlap then
        -- Check Cheese overlap on hurtbox 0 (matches IsCollidingWithCheese)
        local p_hit, by_cheese = self:check_attack_overlap(hx1, hy1, hx2, hy2)
        if by_cheese then
            was_hit = true
        end
    end

    for pi = 0, 1 do
        local p = sa3.player(pi)
        if p and not is_player_uncollidable(p) then
            local can_check_other = true
            if attack_first and ax1 then
                if hurt_player_on_box(self, p, ax1, ay1, ax2, ay2) then
                    can_check_other = false
                end
            end
            if hx1 and can_check_other then
                local p_atk = false
                if vulnerable and self.check_attack_overlap then
                    -- Check if THIS player's attack box overlaps hurtbox 0
                    local px1, py1, px2, py2 = p:box("attack")
                    if px1 and boxes_overlap(hx1, hy1, hx2, hy2, px1, py1, px2, py2) then
                        p_atk = true
                    end
                end
                if p_atk then
                    was_hit = true
                    can_check_other = false
                    bounce_player_gba(p)
                elseif hurt_player_on_box(self, p, hx1, hy1, hx2, hy2) then
                    can_check_other = false
                end
            end
            if not attack_first and ax1 and can_check_other then
                hurt_player_on_box(self, p, ax1, ay1, ax2, ay2)
            end
        end
    end
    return was_hit
end

local function take_damage(self)
    if self.g_invuln ~= 0 or self.g_hp <= 0 then
        return
    end
    self.g_hp = self.g_hp - 1
    self.hp = self.g_hp
    self.hitstop = 2
    self.g_invuln = 120
    self.flash_timer = 120
    self.flash_qdelay = 0
    self.flash_phase = false
    self:play_sound("se.gemerl.laser") -- SE_546

    if self.g_hp <= 0 then
        for pi = 0, 1 do
            if self.grabbed[pi] then
                local p = sa3.player(pi)
                self.grabbed[pi] = false
                if p and not p.dead then
                    p:clear_colliding()
                    p:set_state("shared.ground")
                end
            end
        end
        self.rot = 0
        if step_vy_floor(self, 0x100) then
            switch_state(self, 51)
        else
            switch_state(self, 53)
        end
    end
end

-- ---- All 55 GBA Gemerl state callbacks (gemerl_states.c) ----

local STATE_FN = {}

STATE_FN[0] = function(self)
    switch_state_after_delay(self, 1)
    return false
end

local function state_1_or_2(self)
    switch_state_after_delay(self, 3)
    local hit
    if self.zone == ZONE_6 then
        hit = check_hit_body(self, true, true)
    else
        hit = check_hit_body(self, true, false)
    end
    if hit then
        if self.zone == ZONE_6 then
            start_shield_fx(self)
        else
            take_damage(self)
        end
    end
    tick_shield_fx(self)
    return false
end
STATE_FN[1] = state_1_or_2
STATE_FN[2] = state_1_or_2

STATE_FN[3] = function(self)
    local sp = (DASH_PARAMS[4 - self.g_hp] or DASH_PARAMS[0])[1]
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self:play_sound("se.gemerl.warp") -- SE_547
        switch_state(self, 5)
        set_vx(self, sp)
        set_vy(self, 0)
        start_dust(self, 0)
    elseif check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[4] = function(self)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        switch_state(self, (self.g_hp ~= 0) and 9 or 8)
    end
    return false
end

STATE_FN[5] = function(self)
    local cam = sa3.camera
    if self.facing_right then
        if i_to_q(cam.max_x - 46) < self.qx then
            switch_state(self, 6)
            self:stop_sound("se.gemerl.warp")
            self.vx = asr(self.vx, 1)
            start_dust(self, 1)
        end
    else
        if i_to_q(cam.min_x + 46) > self.qx then
            switch_state(self, 6)
            self:stop_sound("se.gemerl.warp")
            self.vx = asr(self.vx, 1)
            start_dust(self, 1)
        end
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    tick_dust(self)
    return false
end

STATE_FN[6] = function(self)
    local decel = (DASH_PARAMS[4 - self.g_hp] or DASH_PARAMS[0])[2]
    add_accel(self, decel, 0)
    local stopped = self.facing_right and (self.vx < 0) or (not self.facing_right and self.vx > 0)
    if stopped then
        set_vx(self, 0)
        self.state_timer = 1
    end
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        if self.zone == ZONE_4 or self.zone == ZONE_6 or self.zone == ZONE_FINAL then
            switch_state(self, 50)
        else
            switch_state(self, 7)
        end
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    tick_dust(self)
    return false
end

STATE_FN[7] = function(self)
    if check_hit_body(self, true, false) then
        take_damage(self)
        self.facing_right = not self.facing_right
    else
        pick_next_attack(self)
    end
    return false
end

STATE_FN[8] = function(self)
    if self.qx > i_to_q(sa3.camera.max_x + 16) then
        self.hidden = true
        self.state_timer = self.state_timer - 1
        if self.state_timer == 0 then
            return true
        end
    else
        self.facing_right = true
        set_vx(self, 0x200)
        if ((sa3.stage.timer or 0) % 8) == 0 then
            local ang = I.band(gba_rand32(), 0x3FF)
            local rad = I.band(gba_rand32(), 0xF)
            local ox = asr(gba_cos(ang) * rad, 6)
            local oy = asr(gba_sin(ang) * rad, 6)
            spawn_particle(self, "small_dust_particle", 0, q_to_i(self.qx + ox), q_to_i(self.qy + oy), 0x10, ang, 16, 0)
        end
    end
    return false
end

STATE_FN[9] = function(self)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        if self.g_hp ~= 0 then
            self.state_timer = 1
            pick_next_attack(self)
        else
            local keep_dir = self.facing_right
            switch_state(self, 52)
            self.facing_right = keep_dir
        end
    end
    return false
end

local function state_10_12_14(self)
    local land_next = 11
    if self.zone == ZONE_4 then
        land_next = 13
    elseif self.zone == ZONE_6 or self.zone == ZONE_FINAL then
        land_next = 15
    end
    local prev_y = self.qy
    self.qy = prev_y + 0x200
    local res = floor_probe(q_to_i(prev_y + 0xD00), q_to_i(self.qx))
    if res <= 2 then
        self.qy = self.qy + i_to_q(res)
        switch_state(self, land_next)
    end
    return true
end
STATE_FN[10] = state_10_12_14
STATE_FN[12] = state_10_12_14
STATE_FN[14] = state_10_12_14

local function state_11_13_15(self)
    switch_state_after_delay(self, 16)
    return true
end
STATE_FN[11] = state_11_13_15
STATE_FN[13] = state_11_13_15
STATE_FN[15] = state_11_13_15

STATE_FN[16] = function(self)
    switch_state_after_delay(self, 17)
    return true
end

STATE_FN[17] = function(self)
    local stay_intro = (self.state_timer ~= 1)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.state_id = 5
        self.state_timer = 0
        self.vy = 0
        local spr = self.spr_main
        if spr and spr.valid then
            spr.anim = "gemerl_dash"
            spr.variant = 0
            spr:reset()
        end
        start_dust(self, 0)
        self.ground_qy = self.qy
        self:play_sound("se.gemerl.warp") -- SE_547
    end
    return stay_intro
end

STATE_FN[18] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.qy = self.qy - 2048
        set_vy(self, jp[1])
        switch_state(self, 19)
        self:play_sound("se.gemerl.charge") -- SE_537
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[19] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, jp[2])
    if self.vy > 0x200 then
        switch_state(self, 20)
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[20] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, -jp[2])
    if self.vy < -768 then
        local p1 = sa3.player(0)
        local px = p1 and (p1.x_q or i_to_q(p1.x)) or self.qx
        local py = p1 and (p1.y_q or i_to_q(p1.y)) or self.qy
        local ang = gba_atan2(q_to_i(py - self.qy), q_to_i(px - self.qx))
        if self.facing_right then
            if ang > 0x1FF then ang = 0
            elseif ang > 0xFF then ang = 0x100 end
        else
            if ang > 0x200 then ang = 0x200
            elseif ang < 0x100 then ang = 0x100 end
        end
        local spd = jp[3]
        local vx_mag = math.abs(asr(gba_cos(ang) * spd, 14))
        local vy_val = asr((gba_sin(ang) * spd) * 4, 16)
        set_vx(self, vx_mag)
        set_vy(self, vy_val)
        switch_state(self, 21)
        if self.facing_right and self.spr_main and self.spr_main.valid then
            self.spr_main.variant = 4
        end
        self:play_sound("se.gemerl.dash") -- SE_231
    end
    check_hit_body(self, false, false)
    return false
end

STATE_FN[21] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    local dash_sp = (DASH_PARAMS[4 - self.g_hp] or DASH_PARAMS[0])[1]
    local landed = step_vy_floor(self, 0)
    local cam = sa3.camera
    if self.facing_right then
        self.rot = I.band(self.rot + jp[5], 0x3FF)
        if i_to_q(cam.max_x - 46) < self.qx then
            self.rot = 0
            self.vx = asr(self.vx, 1)
            switch_state(self, 22)
        elseif landed then
            self.rot = 0
            start_dust(self, 0)
            switch_state(self, 23)
            set_vx(self, dash_sp)
        end
    else
        self.rot = I.band(self.rot - jp[5], 0x3FF)
        if i_to_q(cam.min_x + 46) > self.qx then
            self.rot = 0
            self.vx = asr(self.vx, 1)
            switch_state(self, 22)
        elseif landed then
            self.rot = 0
            start_dust(self, 0)
            switch_state(self, 23)
            set_vx(self, dash_sp)
        end
    end
    check_hit_body(self, false, false)
    return false
end

STATE_FN[22] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    if step_vy_floor(self, -jp[2]) then
        switch_state(self, (self.zone == ZONE_4) and 50 or 7)
        set_vx(self, 0)
        set_vy(self, 0)
        self:stop_sound("se.gemerl.dash")
    end
    return false
end

STATE_FN[23] = function(self)
    local cam = sa3.camera
    local at_edge = self.facing_right and (i_to_q(cam.max_x - 46) < self.qx)
        or (not self.facing_right and (i_to_q(cam.min_x + 46) > self.qx))
    if at_edge then
        start_dust(self, 1)
        switch_state(self, 6)
        self.vx = asr(self.vx, 1)
        self:stop_sound("se.gemerl.dash")
    end
    check_hit_body(self, false, false)
    tick_dust(self)
    return false
end

STATE_FN[24] = function(self)
    if switch_state_after_delay(self, 25) then
        self.atk_pattern = (sa3.stage.zone == ZONE_4) and 2 or 0
        self.atk_slot = 0
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[25] = function(self)
    local count = ATTACK_COUNTS[self.atk_pattern] or 3
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.atk_slot = self.atk_slot + 1
        if self.atk_slot == count then
            switch_state(self, 26)
        else
            switch_state(self, 25)
        end
    elseif self.state_timer == 9 then
        self.missile_slots[self.atk_slot] = 1
        spawn_missile(self, self.atk_pattern, self.atk_slot, self.atk_extra)
        self.atk_extra = (self.atk_extra + 1) % 10
        start_cloud_fx(self)
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    tick_cloud_fx(self)
    return false
end

STATE_FN[26] = function(self)
    local count = ATTACK_COUNTS[self.atk_pattern] or 3
    local all_clear = true
    for k = 0, count - 1 do
        if (self.missile_slots[k] or 0) ~= 0 then
            all_clear = false
            break
        end
    end
    if all_clear then
        switch_state(self, 31)
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[27] = function(self)
    if switch_state_after_delay(self, 28) then
        local p1 = sa3.player(0)
        local px = p1 and (p1.x_q or i_to_q(p1.x)) or self.qx
        local cam = sa3.camera
        if self.facing_right then
            if i_to_q(cam.max_x - 46) >= px then
                self.qx = px + i_to_q(40)
                self.facing_right = false
            else
                self.qx = px - i_to_q(40)
                self.facing_right = true
            end
        else
            if i_to_q(cam.min_x + 46) > px then
                self.qx = px + i_to_q(40)
                self.facing_right = false
            else
                self.qx = px - i_to_q(40)
                self.facing_right = true
            end
        end
    end
    return false
end

STATE_FN[28] = function(self)
    local sp = (DASH_PARAMS[4 - self.g_hp] or DASH_PARAMS[0])[1]
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        set_vx(self, sp)
        set_vy(self, 0)
        -- Transition to state 29 without resetting gemerl_boosting var 1
        self.state_id = 29
        self.state_timer = 0
        start_dust(self, 0)
    end
    return false
end

STATE_FN[29] = function(self)
    local cam = sa3.camera
    local at_edge = self.facing_right and (i_to_q(cam.max_x - 12) < self.qx)
        or (not self.facing_right and (i_to_q(cam.min_x + 12) > self.qx))
    tick_dust(self)

    local wx, wy = q_to_i(self.qx), q_to_i(self.qy)
    local ax1, ay1, ax2, ay2 = sprite_box_at(self.spr_main, 1, wx, wy)

    for pi = 0, 1 do
        local p = sa3.player(pi)
        if p then
            if is_player_uncollidable(p) then
                if self.grabbed[pi] then
                    self.grabbed[pi] = false
                    p:clear_colliding()
                end
            elseif ax1 and not self.grabbed[pi] and player_body_overlaps(p, ax1, ay1, ax2, ay2) then
                self.grabbed[pi] = true
                grab_player_gba(p, self.facing_right)
            end
        end
    end

    for pi = 0, 1 do
        if self.grabbed[pi] then
            local p = sa3.player(pi)
            if p then
                p.x_q = self.qx + (self.facing_right and i_to_q(30) or -i_to_q(30))
                p.y_q = self.qy
                local pix = q_to_i(p.x_q)
                if pix >= cam.max_x - 1 then
                    p.x_q = i_to_q(cam.max_x - 1)
                    at_edge = true
                elseif pix <= cam.min_x + 1 then
                    p.x_q = i_to_q(cam.min_x + 1)
                    at_edge = true
                end
            end
        end
    end

    if at_edge then
        switch_state(self, 30)
        set_vx(self, 0)
        start_dust(self, 1)
        for pi = 0, 1 do
            if self.grabbed[pi] then
                self.grabbed[pi] = false
                local p = sa3.player(pi)
                if p then
                    p:clear_colliding()
                    p.invulnerable_frames = 0
                    p.invincible_frames = 0
                    p:hurt()
                end
            end
        end
    end
    return false
end

STATE_FN[30] = function(self)
    switch_state_after_delay(self, 50)
    tick_dust(self)
    return false
end

STATE_FN[31] = function(self)
    if check_hit_body(self, true, false) then
        take_damage(self)
    else
        pick_next_attack(self)
    end
    return false
end

STATE_FN[32] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.qy = self.qy - 2048
        set_vy(self, jp[1])
        switch_state(self, 33)
        self:play_sound("se.gemerl.charge") -- SE_537
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[33] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, jp[2])
    if self.vy > 0x200 then
        switch_state(self, 34)
        self.atk_slot = 0
        self.missile_release = 0
        self.atk_extra = 0
        for k = 0, 9 do self.missile_slots[k] = 0 end
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[34] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, -jp[2])
    if self.vy < -768 then
        local ang = self.facing_right and 0 or 0x200
        local spd = jp[3]
        local vx_mag = math.abs(asr(gba_cos(ang) * spd, 14))
        local vy_val = asr((gba_sin(ang) * spd) * 4, 16)
        set_vx(self, vx_mag)
        set_vy(self, vy_val)
        switch_state(self, 35)
        if self.facing_right and self.spr_main and self.spr_main.valid then
            self.spr_main.variant = 4
        end
    end
    check_hit_body(self, false, false)
    return false
end

STATE_FN[35] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    local cam = sa3.camera
    local pat = 6 + (self.atk_extra % 2)
    local count = ATTACK_COUNTS[pat] or 7
    local at_edge = false
    step_vy_floor(self, 0)

    if self.facing_right then
        self.rot = I.band(self.rot + jp[5], 0x3FF)
        if i_to_q(cam.max_x - 46) < self.qx then at_edge = true end
    else
        self.rot = I.band(self.rot - jp[5], 0x3FF)
        if i_to_q(cam.min_x + 46) > self.qx then at_edge = true end
    end

    local arena_w = math.max(240, cam.max_x - cam.min_x)
    local step = (arena_w == 240) and 28 or math.max(28, math.floor((arena_w - 80) / math.max(1, count)))
    local prev_qx = self.qx
    local should_spawn = false

    if self.atk_slot < count and self.atk_slot < 10 then
        if self.facing_right then
            local rel_x = q_to_i(self.qx) - cam.min_x - 40
            if rel_x > (step * self.atk_slot) then
                should_spawn = true
                self.qx = i_to_q(cam.min_x + 40 + step * self.atk_slot)
            end
        else
            local target_x = (cam.max_x - 40) - (step * self.atk_slot)
            if q_to_i(self.qx) < target_x then
                should_spawn = true
                self.qx = i_to_q(target_x)
            end
        end
    end

    if should_spawn then
        self.missile_slots[self.atk_slot] = 1
        spawn_missile(self, pat, self.atk_slot, self.atk_extra)
        self.atk_slot = self.atk_slot + 1
        self.qx = prev_qx
    end

    if self.atk_slot >= count and at_edge then
        self.vx = asr(self.vx, 1)
        self.missile_release = 1
        self.rot = 0
        switch_state(self, 36)
        set_vy(self, 0)
    end
    check_hit_body(self, false, false)
    return false
end

STATE_FN[36] = function(self)
    local pat = 6 + (self.atk_extra % 2)
    local count = ATTACK_COUNTS[pat] or 7
    local drift = asr(JUMP_PARAMS[4][2], 4)
    if self.atk_pattern ~= 7 then
        add_accel(self, 0, asr(drift, 3))
    else
        add_accel(self, 0, drift)
    end
    self.vx = asr(self.vx, 1)

    local all_clear = true
    for k = 0, count - 1 do
        if (self.missile_slots[k] or 0) ~= 0 then
            all_clear = false
            break
        end
    end
    if all_clear then
        if self.atk_extra == 1 then
            switch_state(self, 37)
        else
            self.atk_extra = 1
            self.atk_slot = 0
            self.missile_release = 0
            for k = 0, 9 do self.missile_slots[k] = 0 end
            set_vy(self, 0x250)
            switch_state(self, 34)
        end
    end
    return false
end

STATE_FN[37] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    if step_vy_floor(self, -jp[2]) then
        switch_state(self, 38)
        set_vx(self, 0)
        set_vy(self, 0)
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[38] = function(self)
    switch_state_after_delay(self, 50)
    return false
end

STATE_FN[39] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.atk_slot = 0
        self.missile_release = 0
        self.atk_extra = 0
        for k = 0, 9 do self.missile_slots[k] = 0 end
        self.qy = self.qy - 2048
        set_vy(self, jp[1])
        switch_state(self, 40)
        self:play_sound("se.gemerl.charge") -- SE_537
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[40] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, jp[2])
    if self.vy > 0x200 then
        switch_state(self, 41)
        self.atk_slot = 0
        self.missile_release = 0
        self.atk_extra = 0
        for k = 0, 9 do self.missile_slots[k] = 0 end
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[41] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    add_accel(self, 0, -jp[2])
    if self.vy < -640 then
        set_vx(self, 0)
        set_vy(self, 0)
        switch_state(self, 42)
        self.qy = self.qy + 2048
    end
    check_hit_body(self, false, false)
    return false
end

STATE_FN[42] = function(self)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        self.qx = i_to_q(asr(sa3.camera.min_x + sa3.camera.max_x, 1))
        switch_state(self, 43)
    end
    return false
end

STATE_FN[43] = function(self)
    if switch_state_after_delay(self, 44) then
        self.qy = self.qy - 2048
        if self.facing_right and self.spr_main and self.spr_main.valid then
            self.spr_main.variant = 4
        end
    end
    return false
end

STATE_FN[44] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    local count = ATTACK_COUNTS[8] or 6
    self.rot = I.band(self.rot + (self.facing_right and jp[5] or -jp[5]), 0x3FF)

    if self.state_timer == 90 then
        for _ = 1, count do
            self.missile_slots[self.atk_slot] = 1
            spawn_missile(self, 8, self.atk_slot, self.atk_extra)
            self.atk_slot = self.atk_slot + 1
        end
    elseif self.state_timer == 30 then
        self.missile_release = 1
    end

    if switch_state_after_delay(self, 45) then
        self.rot = 0
        self.qy = self.qy + 2048
    end
    return false
end

STATE_FN[45] = function(self)
    if switch_state_after_delay(self, 46) then
        local cam = sa3.camera
        self.qx = i_to_q(self.facing_right and (cam.max_x - 12) or (cam.min_x + 12))
    end
    return false
end

STATE_FN[46] = function(self)
    if switch_state_after_delay(self, 47) then
        self.qy = self.qy - 2048
    end
    return false
end

STATE_FN[47] = function(self)
    local jp = JUMP_PARAMS[self.g_hp] or JUMP_PARAMS[4]
    local count = ATTACK_COUNTS[8] or 6
    local all_clear = true
    for k = 0, count - 1 do
        if (self.missile_slots[k] or 0) ~= 0 then
            all_clear = false
            break
        end
    end
    if step_vy_floor(self, asr(-jp[2], 2)) and all_clear then
        switch_state(self, 48)
        set_vx(self, 0)
        set_vy(self, 0)
    end
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    return false
end

STATE_FN[48] = function(self)
    switch_state_after_delay(self, 50)
    return false
end

STATE_FN[49] = function(self)
    switch_state_after_delay(self, 3)
    if check_hit_body(self, true, false) then
        take_damage(self)
    end
    tick_shield_fx(self)
    return false
end

STATE_FN[50] = function(self)
    if check_hit_body(self, true, false) then
        take_damage(self)
    else
        pick_next_attack(self)
    end
    return false
end

STATE_FN[51] = function(self)
    if self.state_timer == 1 then
        local center_x = sa3.camera.x + math.floor((sa3.camera.view_width or 240) / 2)
        local dx = i_to_q(center_x) - self.qx
        if dx < 0 then dx = dx + 0x3F end
        self.vx = s16(asr(dx, 6))
        self.defeat_base_y = q_to_i(self.qy)
        self.vy = 0
        self.state_timer = 10
        self.defeat_angle = 0
    end

    if self.state_timer == 10 then
        local sv = gba_sin(self.defeat_angle % 1024)
        self.qy = i_to_q(self.defeat_base_y) - sv
        self.defeat_angle = self.defeat_angle + 8
        if self.defeat_angle > 0x200 then
            self.vx = 0
            self.state_timer = 100
            self.defeat_angle = 120
        end
        local t = sa3.stage.timer or 0
        if I.band(t, 3) == 0 then
            local ang = I.band(gba_rand32(), 0x3FF)
            local rad = I.band(gba_rand32(), 0xF)
            local ox = asr(gba_cos(ang) * rad, 6)
            local oy = asr(gba_sin(ang) * rad, 6)
            spawn_particle(self, "explosion_1273", 1, q_to_i(self.qx + ox), q_to_i(self.qy + oy), 0x100, ang, 30, 0)
        end
        if I.band(t, 0x3F) == 0 then
            self:play_sound("se.boss_hit") -- SE_545
        end
    elseif self.state_timer == 100 then
        self.defeat_angle = self.defeat_angle - 1
        if self.defeat_angle == 0 then
            self.state_timer = 0
            local keep_dir = self.facing_right
            switch_state(self, 9)
            self.facing_right = keep_dir
        end
    end
    return false
end

STATE_FN[52] = function(self)
    self.state_timer = self.state_timer - 1
    if self.state_timer == 0 then
        switch_state(self, 8)
        self.facing_right = true
    end
    if I.band(sa3.stage.timer or 0, 0x3F) == 0 then
        self:play_sound("se.gemerl.attack") -- SE_548
    end
    return false
end

STATE_FN[53] = function(self)
    if step_vy_floor(self, 0x200) then
        switch_state(self, 51)
    end
    return false
end

STATE_FN[54] = function(_)
    return false
end

-- ---- Trigger area check (Task_Gemerl_80663F0) ----

local function players_in_trigger_zone(zone)
    local vw = math.max(240, sa3.camera.view_width or 240)
    for pi = 0, 1 do
        local p = sa3.player(pi)
        if p then
            local px = q_to_i(p.x_q or i_to_q(p.x))
            local py = q_to_i(p.y_q or i_to_q(p.y))
            if zone == ZONE_1 then
                if not is_between(px, 1184, vw) then return false end
            elseif zone == ZONE_2 then
                if not (is_between(px, 6856, vw) and is_between(py, 1602, 139)) then return false end
            elseif zone == ZONE_4 then
                if not (is_between(px, 7528, vw) and is_between(py, 640, 131)) then return false end
            elseif zone == ZONE_6 then
                if not (is_between(px, 11944, vw) and is_between(py, 349, 152)) then return false end
            elseif zone == ZONE_FINAL then
                if not is_between(px, 1104, vw) then return false end
            end
        end
    end
    return true
end

-- ---- Registered standalone boss definition ----

local gemerl_def = {
    style = "arena",
    hp = 4,
    invuln_frames = 120,

    on_intro = function(self)
        local zone = sa3.stage and sa3.stage.zone or 0
        local act = sa3.stage and sa3.stage.act or 0
        local start_x = math.floor(self.x + 0.5)
        local start_y
        if zone == ZONE_FINAL or (zone == ZONE_1 and act == ACT_BOSS) then
            start_y = sa3.camera.min_y or 0
        else
            start_y = math.floor(self.y + 0.5) - 116
        end

        self.zone = zone
        self.qx = i_to_q(start_x)
        self.qy = i_to_q(start_y)
        self.ground_qy = self.qy
        self.vx = -0x400 -- 0xFC00
        self.vy = 0
        self.rot = 0
        self.facing_right = false
        self.hidden = false
        self.hitstop = 0
        self.g_invuln = 0
        self.flash_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.g_hp = ((sa3.stage and sa3.stage.difficulty or 0) == 0) and 4 or 2
        self.hp = self.g_hp
        self.max_hp = self.g_hp
        self.atk_pattern = 0
        self.atk_slot = 0
        self.atk_extra = 2
        self.missile_release = 0
        self.missile_slots = {}
        for k = 0, 9 do self.missile_slots[k] = 0 end
        self.missiles = {}
        self.particles = {}
        self.grabbed = { [0] = false, [1] = false }
        self.dust_var = 0
        self.dust_frames = 0
        self.fx_kind = nil
        self.fx_timer = 0
        self.defeat_base_y = start_y
        self.defeat_angle = 0
        self.phase_mode = "init" -- same-frame on_update -> 1f Task_Gemerl_8068860 -> intro -> combat
        self.hitboxes_cleared = false

        -- Clear player powerups on spawn (CreateGemerl lines 155-161)
        for pi = 0, 3 do
            local p = sa3.player(pi)
            if p then
                p.invincible_frames = 0
                p.items = I.band(p.items or 0, 0xBF)
                p.invulnerable_frames = 0
                p.speed_up_frames = 0
            end
        end

        self.spr_main = sa3.sprites.spawn({
            anim = "gemerl_idle",
            variant = 0,
            x = start_x,
            y = start_y,
            world_space = true,
            priority = 1,
            oam_order = 19,
            visible = true,
        })
        self.spr_dust = sa3.sprites.spawn({
            anim = "gemerl_dash_dust",
            variant = 0,
            x = start_x,
            y = start_y,
            world_space = true,
            priority = 1,
            oam_order = 19,
            visible = false,
        })
        self.spr_fx = sa3.sprites.spawn({
            anim = "gemerl_shield",
            variant = 0,
            x = start_x,
            y = start_y,
            world_space = true,
            priority = 1,
            oam_order = 18,
            visible = false,
        })

        local init_state = 10
        if zone == ZONE_4 then
            init_state = 12
        elseif zone == ZONE_6 or zone == ZONE_FINAL then
            init_state = 14
        end
        switch_state(self, init_state)
        self.x = start_x
        self.y = start_y
    end,

    on_update = function(self)
        -- Allow headless BOSS_TEST to jump straight into State 35 for widescreen/overflow checks.
        if self._test_jump_state35 then
            local cfg = self._test_jump_state35
            self._test_jump_state35 = nil
            self.qx = i_to_q(cfg.x)
            self.qy = i_to_q(cfg.y)
            self.vx = s16(cfg.vx_q)
            self.vy = 0
            self.atk_extra = 0
            self.atk_slot = 0
            self.missile_release = 0
            self.facing_right = cfg.facing_right and true or false
            for k = 0, 9 do self.missile_slots[k] = 0 end
            self.phase_mode = "combat"
            switch_state(self, 35)
        end

        -- Same-frame on_update after on_intro -> 1-frame Task_Gemerl_8068860 deferral
        if self.phase_mode == "init" then
            clamp_x_to_camera(self)
            sync_main_sprite(self, q_to_i(self.qx), q_to_i(self.qy))
            self.phase_mode = "defer"
            self.hitboxes_cleared = false
            self.x = q_to_i(self.qx)
            self.y = q_to_i(self.qy)
            return
        end
        if self.phase_mode == "defer" then
            clamp_x_to_camera(self)
            sync_main_sprite(self, q_to_i(self.qx), q_to_i(self.qy))
            self.phase_mode = "intro"
            self.hitboxes_cleared = false
            self.x = q_to_i(self.qx)
            self.y = q_to_i(self.qy)
            return
        end

        if self.phase_mode == "intro" then
            clamp_x_to_camera(self)
            local draw_x, draw_y = q_to_i(self.qx), q_to_i(self.qy)
            if self.g_invuln > 0 then self.g_invuln = self.g_invuln - 1 end
            sync_main_sprite(self, draw_x, draw_y)
            self.hitboxes_cleared = false

            for pi = 0, 1 do
                local p = sa3.player(pi)
                if p then
                    p.invincible_frames = 0
                    p.items = I.band(p.items or 0, 0xBF)
                end
            end

            if (self.trigger_phase or 2) == 2 and players_in_trigger_zone(sa3.stage and sa3.stage.zone or self.zone) then
                local fn = STATE_FN[self.state_id]
                if fn and not fn(self) then
                    self.phase_mode = "combat"
                end
            end

            tick_particles(self)
            self.x = q_to_i(self.qx)
            self.y = q_to_i(self.qy)
            return
        end

        -- Active combat loop (sub_8068908)
        if self.hitstop > 0 then
            self.hitstop = self.hitstop - 1
        else
            local fn = STATE_FN[self.state_id]
            if fn and fn(self) then
                self:defeat()
                self:destroy()
                return
            end
        end

        apply_movement_and_floor(self)
        if self.g_invuln > 0 then
            self.g_invuln = self.g_invuln - 1
        end
        sync_main_sprite(self, q_to_i(self.qx), q_to_i(self.qy))
        self.hitboxes_cleared = false

        tick_missiles(self)
        tick_particles(self)
        self.x = q_to_i(self.qx)
        self.y = q_to_i(self.qy)
    end,

    on_mp_sync = function(self, cmd, val)
        if cmd == 1 then
            self.g_hp = 0
            self.hp = 0
            self.qx = i_to_q(val)
            self.qy = self.ground_qy
            switch_state(self, 51)
        elseif (cmd == 3 or cmd == 4) and self.g_hp ~= I.band(val, 0xFF) then
            take_damage(self)
        end
    end,

    on_despawn = function(self)
        M.stop_sounds(self)
        for i = #self.missiles, 1, -1 do
            destroy_missile(self, i)
        end
        for i = #self.particles, 1, -1 do
            safe_destroy_sprite(self.particles[i].spr)
            table.remove(self.particles, i)
        end
        safe_destroy_sprite(self.spr_main)
        safe_destroy_sprite(self.spr_dust)
        safe_destroy_sprite(self.spr_fx)
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add and not (sa3.bosses.get and sa3.bosses.get("gemerl")) then
    sa3.bosses.add("gemerl", gemerl_def)
end

return M
