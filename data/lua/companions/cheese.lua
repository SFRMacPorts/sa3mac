-- Cheese companion state machine (id "cheese").
-- Ported from src/game/sa3/stage/player.c (Step 3D Phase 2).
-- Uses sa3.int for exact GBA/C fixed-point arithmetic so CHARMOVES stays byte-identical.

local int = sa3.int
local band = int.band
local bor = int.bor
local bnot = int.bnot
local asr = int.asr
local shl = int.shl
local div = int.div
local s16 = int.s16
local u16 = int.u16
local u32 = int.u32
local Q = int.q
local I = int.i
local qmul = int.qmul
local sin_raw = int.sin
local cos_raw = int.cos
local sin24_8 = int.sin24_8
local cos24_8 = int.cos24_8
local atan2_1024 = int.atan2_1024

-- Player MoveState flags (include/constants/move_states.h)
local MOVE_FLAG_FACING_LEFT     = 0x00000001
local MOVE_FLAG_IN_AIR          = 0x00000004
local MOVE_FLAG_DEAD            = 0x00000100
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000

-- Cheese MoveState flags (include/game/shared/stage/player.h)
local CHEESE_MOVE_MIRRORED = 0x0001
local CMS_ATTACKING        = 0x0002
local CMS_LENT             = 0x0004
local CHEESE_MOVE_HIDDEN   = 0x0008

-- Stage bonus acts (include/constants/zones.h)
local ACT_SLOT_BONUS_CAPSULE = 8
local ACT_SLOT_BONUS_ENEMIES = 9

-- Sentinel for "no homing target" (u32 -1U)
local NO_TARGET = 0xFFFFFFFF

-- Per-character lent Cheese outfits (kCheeseSpriteAnimPairs[13..32], 4 entries per character).
local DEFAULT_OUTFITS = {
    sonic = {
        base_idx = 13,
        idle = "unnamed.0834",
        attack = "unnamed.0833",
        hurt = "unnamed.0832",
        miss = "unnamed.0832",
    },
    cream = {
        base_idx = 17,
        idle = "sa3_cheese_idle",
        attack = "unnamed.0817",
        hurt = "unnamed.0820",
        miss = "unnamed.0818",
    },
    tails = {
        base_idx = 21,
        idle = "unnamed.0837",
        attack = "unnamed.0836",
        hurt = "unnamed.0835",
        miss = "unnamed.0835",
    },
    knuckles = {
        base_idx = 25,
        idle = "unnamed.0831",
        attack = "unnamed.0830",
        hurt = "unnamed.0829",
        miss = "unnamed.0829",
    },
    amy = {
        base_idx = 29,
        idle = "unnamed.0828",
        attack = "unnamed.0827",
        hurt = "unnamed.0826",
        miss = "unnamed.0826",
    },
}

local function iabs(v)
    return (v < 0) and -v or v
end

local function is_home(comp)
    return comp.lent_from == nil
end

local function get_outfit(comp, p, home)
    local outfits = comp.tunables.outfits or DEFAULT_OUTFITS
    local cid = p.char_id
    if outfits[cid] ~= nil then
        return outfits[cid]
    end
    if home then
        return outfits.cream or DEFAULT_OUTFITS.cream
    end
    return outfits.sonic or DEFAULT_OUTFITS.sonic
end

local function set_follow_target(comp, p, ox, oy)
    if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
        comp.target_x_q = p.x_q + Q(ox)
    else
        comp.target_x_q = p.x_q - Q(ox)
    end
    if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
        comp.target_y_q = p.y_q + Q(oy)
    else
        comp.target_y_q = p.y_q - Q(oy)
    end
end

local function face_owner_pos(comp, p)
    comp.facing_left = (p.x_q < comp.x_q)
end

local function sync_owner_facing(comp, p)
    comp.facing_left = (band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0)
end

local function play_attack_sound(comp, p)
    local cue = comp.tunables.attack_sound or "se.cream.cheese_attack"
    p:sound("cheese_attack", cue)
end

-- Forward declarations
local dispatch_command
local switch_owner

local function is_warp_ring_state(pl)
    if pl == nil then
        return false
    end
    return pl:in_state("factory_ring_fade_wait")
        or pl:in_state("warp_ring_fade_wait")
        or pl:in_state("stage_flow.act_ring_warp")
        or pl:in_state("stage_flow.factory_ring_warp")
        or pl:in_state("stage_flow.final_ring_warp")
        or pl:in_state("stage_flow.warp_ring_sparkle")
end

-- Cheese_UpdateSprite: update sprite animation, check fade-wait invisibility, and display sprite.
local function update_and_draw(comp)
    local p = comp.owner
    if p == nil or p.input_source == 5 then
        return
    end
    local partner = p.partner
    if is_warp_ring_state(p) or is_warp_ring_state(partner) then
        comp.invisible = true
    end
    comp:update_and_draw()
end

-- Cheese_MoveTowardTarget: steer Cheese toward (target_x_q, target_y_q) with speed multiplier `speed_mult`.
local function move_toward(comp, speed_mult)
    local stg = sa3.stage
    if stg.hud_hidden ~= 0 and stg.act ~= ACT_SLOT_BONUS_CAPSULE and stg.act ~= ACT_SLOT_BONUS_ENEMIES and stg.stage_state ~= 9 then
        return
    end

    local tx = comp.target_x_q
    local ty = comp.target_y_q
    local rotation = 0

    local dx = I(tx - comp.x_q)
    local dy = I(ty - comp.y_q)
    if dx ~= 0 or dy ~= 0 then
        rotation = u16(atan2_1024(dy, dx))
    end

    local v0 = (iabs(dx) > iabs(dy)) and dx or dy
    local spd = shl(iabs(v0), 5) * speed_mult
    if spd > 0x7FFF then
        spd = 0x7FFF
    else
        local min_spd = shl(speed_mult, 7)
        if min_spd > spd then
            spd = min_spd
        end
    end
    comp.speed_q = spd

    local step_x = s16(qmul(cos24_8(rotation), spd))
    local nx = comp.x_q + step_x
    if step_x < 0 then
        if tx > nx then nx = tx end
    else
        if tx < nx then nx = tx end
    end
    comp.x_q = nx

    local step_y = s16(qmul(sin24_8(rotation), spd))
    local ny = comp.y_q + step_y
    if step_y < 0 then
        if ty > ny then ny = ty end
    else
        if ty < ny then ny = ty end
    end
    comp.y_q = ny

    local p = comp.owner
    if band(p.move_state, MOVE_FLAG_DEAD) ~= 0 then
        local lf = comp.lent_from
        if lf ~= nil then
            dispatch_command(comp, 0, lf)
            return
        end
        dispatch_command(comp, 4, p)
    end
end

-- Helper: tick down lent timer while Cheese is lent to a partner. Returns true if returned home.
local function tick_lent_timer(comp, clear_mask)
    local p = comp.owner
    local lf = comp.lent_from
    if p.cheese_lent ~= 0 then
        p.cheese_lent = p.cheese_lent - 1
    end
    if lf ~= nil and lf.cheese_lent ~= 0 then
        lf.cheese_lent = lf.cheese_lent - 1
    end
    if p.cheese_lent == 0 then
        if lf ~= nil then
            lf.cheese_lent = 0
        end
        comp.move_state = band(comp.move_state, clear_mask)
        if lf ~= nil then
            switch_owner(comp, lf)
        end
        return true
    end
    return false
end

-- State handlers (1:1 with Task_* / sub_801* in src/game/sa3/stage/player.c)
local STATES = {}

-- Cheese_TaskSpawnFollow: initial spawn follow countdown
STATES.spawn_intro = function(comp)
    local p = comp.owner
    local ox = comp.tunables.follow_offset_x or 24
    local oy = comp.tunables.follow_offset_y or 24
    if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
        comp.target_x_q = p.x_q + Q(ox)
    else
        comp.target_x_q = p.x_q - Q(ox)
    end
    comp.target_y_q = p.y_q - Q(oy)
    move_toward(comp, 1)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        if band(p.ability_bits, 0x18) == 0x10 then
            comp.state.mode = "orbit_follow_enter"
        else
            comp.state.mode = "follow_enter"
        end
    end
end

-- Cheese_TaskEnterFollow -> Cheese_TaskFollow: normal follow
STATES.follow_enter = function(comp)
    comp.target_x_q = comp.x_q
    comp.target_y_q = comp.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.move_state = band(comp.move_state, 0xFFF9)
    comp.cmd = 0
    comp.anim_idx = 0
    comp.timer = 0
    comp:set_anim(comp.tunables.anim_idle or "sa3_cheese_idle", 0)
    comp.state.mode = "follow"
    STATES.follow(comp)
end

STATES.follow = function(comp)
    local p = comp.owner
    set_follow_target(comp, p, comp.tunables.follow_offset_x or 24, comp.tunables.follow_offset_y or 24)
    face_owner_pos(comp, p)
    move_toward(comp, 1)
    update_and_draw(comp)
end

-- Cheese_TaskEnterOrbit -> Cheese_TaskOrbit: orbiting attack follow (Cream + Amy / ability_bits & 0x18 == 0x10)
STATES.orbit_follow_enter = function(comp)
    comp.target_x_q = comp.x_q
    comp.target_y_q = comp.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.move_state = bor(band(comp.move_state, 0xFFFB), CMS_ATTACKING)
    comp.cmd = 1
    comp.anim_idx = 4
    comp.timer = 0
    comp:set_anim(comp.tunables.anim_orbit or "unnamed.0817", 1)
    comp.state.mode = "orbit_follow"
    STATES.orbit_follow(comp)
end

STATES.orbit_follow = function(comp)
    local p = comp.owner
    local period = comp.tunables.orbit_period or 64
    local ph = (comp.phase + 1) % period
    comp.phase = ph
    local theta = ph * 16
    comp.target_x_q = p.x_q + asr(cos_raw(theta), 1)
    comp.target_y_q = p.y_q + asr(sin_raw(theta), 1)
    sync_owner_facing(comp, p)
    move_toward(comp, 4)
    update_and_draw(comp)
end

-- Cheese_TaskEnterHandOver -> Cheese_TaskHandOver: lend / return warp transition
STATES.lend_transition_enter = function(comp)
    comp.target_x_q = comp.x_q
    comp.target_y_q = comp.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.move_state = bor(band(comp.move_state, 0xFFFD), CMS_LENT)
    comp.cmd = 15
    comp.anim_idx = 12
    comp.timer = comp.tunables.lend_transition_frames or 30
    comp:set_anim(comp.tunables.anim_lend_warp or "unnamed.0838", 0)
    comp.state.mode = "lend_transition"
end

STATES.lend_transition = function(comp)
    move_toward(comp, 0)
    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        local p = comp.owner
        if is_home(comp) then
            if band(p.ability_bits, 0x18) ~= 0x10 then
                comp.state.mode = "follow_enter"
            else
                comp.state.mode = "orbit_follow_enter"
            end
        else
            comp.state.mode = "lent_follow_enter"
        end
    end
    update_and_draw(comp)
end

-- Cheese_TaskEnterHolderHurt -> Cheese_TaskHolderHurt: owner hurt / dead reaction
STATES.hurt_enter = function(comp)
    local p = comp.owner
    local home = is_home(comp)
    local outfit = get_outfit(comp, p, home)
    comp.offset_x = 0
    comp.offset_y = 0
    comp.cmd = 4
    if not home then
        comp.anim_idx = outfit.base_idx + 2
    else
        comp.anim_idx = 6
    end
    comp.move_state = band(comp.move_state, 0xFFFD)
    comp.timer = comp.tunables.hurt_frames or 60
    comp.frame_flags = bor(band(comp.frame_flags, 0x400), 0x1000)
    comp:set_anim(outfit.hurt, 0)
    comp.state.mode = "hurt"
end

STATES.hurt = function(comp)
    local p = comp.owner
    set_follow_target(comp, p, comp.tunables.follow_offset_x or 24, comp.tunables.follow_offset_y or 24)
    move_toward(comp, 1)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        if not is_home(comp) then
            comp.state.mode = "lent_follow_enter"
        elseif band(p.move_state, MOVE_FLAG_DEAD) ~= 0 then
            comp.timer = comp.tunables.hurt_frames or 60
        elseif band(p.ability_bits, 0x18) == 0x10 then
            comp.state.mode = "orbit_follow_enter"
        else
            comp.state.mode = "follow_enter"
        end
    end
end

-- Cheese_TaskEnterAboveHolder -> Cheese_TaskApproachAboveHolder -> Cheese_TaskAboveHolder: fly exhausted perch
STATES.fly_exhausted_enter = function(comp)
    local p = comp.owner
    comp.target_x_q = p.x_q
    if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
        comp.target_y_q = p.y_q + Q(16)
    else
        comp.target_y_q = p.y_q - Q(16)
    end
    comp.timer = 0x18
    comp.offset_x = 0
    comp.offset_y = 0
    comp.cmd = 5
    comp.anim_idx = 7
    comp.move_state = band(comp.move_state, 0xFFF9)
    comp.frame_flags = (band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0) and 0x400 or 0
    comp:set_anim(comp.tunables.anim_idle or "sa3_cheese_idle", 0)
    comp.state.mode = "fly_exhausted_approach"
end

STATES.fly_exhausted_approach = function(comp)
    local p = comp.owner
    comp.target_x_q = p.x_q
    if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
        comp.target_y_q = p.y_q + Q(12)
    else
        comp.target_y_q = p.y_q - Q(12)
    end
    sync_owner_facing(comp, p)

    if comp.timer ~= 0 then
        comp.timer = comp.timer - 1
        move_toward(comp, 4)
    else
        move_toward(comp, 6)
    end
    update_and_draw(comp)

    if iabs(comp.target_x_q - comp.x_q) < (Q(4) - 1) and iabs(comp.target_y_q - comp.y_q) < (Q(5) - 1) then
        comp:set_anim(comp.tunables.anim_fly_exhausted or "unnamed.0821", 0)
        comp.state.mode = "fly_exhausted_hold"
    end

    if not p:anim_is("fly_exhausted") then
        if band(p.ability_bits, 0x18) == 0x10 then
            comp.state.mode = "orbit_follow_enter"
        else
            comp.state.mode = "follow_enter"
        end
    end
end

STATES.fly_exhausted_hold = function(comp)
    local p = comp.owner
    comp.x_q = p.x_q
    if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
        comp.y_q = p.y_q + Q(12)
    else
        comp.y_q = p.y_q - Q(12)
    end
    sync_owner_facing(comp, p)
    update_and_draw(comp)

    if not p:anim_is("fly_exhausted") then
        if band(p.ability_bits, 0x18) == 0x10 then
            comp.state.mode = "orbit_follow_enter"
        else
            comp.state.mode = "follow_enter"
        end
    end
end

-- Cheese_TaskEnterClearPose -> Cheese_TaskClearPose: act clear pose
STATES.act_clear_enter = function(comp)
    local p = comp.owner
    comp.target_x_q = p.x_q
    comp.target_y_q = p.y_q
    comp.x_q = p.x_q
    comp.y_q = p.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.cmd = 4
    comp.anim_idx = 9
    comp.move_state = band(comp.move_state, 0xFFF9)
    comp.frame_flags = 0x1000
    comp:set_anim(comp.tunables.anim_act_clear or "unnamed.0823", 0)
    comp.state.mode = "act_clear"
end

STATES.act_clear = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    comp.target_x_q = p.x_q
    comp.target_y_q = p.y_q
    comp.x_q = p.x_q
    comp.y_q = p.y_q
    update_and_draw(comp)
end

-- Cheese_TaskEnterBestClearPose -> Cheese_TaskBestClearPose: act clear gold pose
STATES.act_clear_gold_enter = function(comp)
    local p = comp.owner
    comp.target_x_q = p.x_q
    comp.target_y_q = p.y_q
    comp.x_q = p.x_q
    comp.y_q = p.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.cmd = 4
    comp.anim_idx = 0xA
    comp.move_state = band(comp.move_state, 0xFFF9)
    comp.frame_flags = 0x1000
    comp:set_anim(comp.tunables.anim_act_clear_gold or "unnamed.0824", 0)
    comp.state.mode = "act_clear_gold"
end

STATES.act_clear_gold = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    comp.target_x_q = p.x_q
    comp.target_y_q = p.y_q
    comp.x_q = p.x_q
    comp.y_q = p.y_q
    update_and_draw(comp)
end

-- Cheese_TaskEnterHomingAttack -> Cheese_TaskHomingAttack: homing attack on locked target
STATES.homing_attack_enter = function(comp)
    local p = comp.owner
    comp.target_x_q = p.homing_x_q
    comp.target_y_q = p.homing_y_q
    comp.attacking = true
    comp.cmd = 9
    comp.anim_idx = 2
    comp.timer = comp.tunables.attack_frames or 30
    comp:set_anim(comp.tunables.anim_attack or "unnamed.0817", 0)
    play_attack_sound(comp, p)
    comp.state.mode = "homing_attack"
end

STATES.homing_attack = function(comp)
    local p = comp.owner
    if u32(p.homing_dist) ~= NO_TARGET then
        comp.target_x_q = p.homing_x_q
        comp.target_y_q = p.homing_y_q
    end
    comp.facing_left = (comp.target_x_q < comp.x_q)
    move_toward(comp, 2)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.attacking = false
        if band(p.ability_bits, 0x18) == 0x10 then
            comp.state.mode = "orbit_follow_enter"
        else
            comp.state.mode = "follow_enter"
        end
    end
end

-- Cheese_TaskEnterNoTargetFollow -> Cheese_TaskNoTargetFollow: attack miss (no target, normal follow)
STATES.attack_miss_enter = function(comp)
    comp.attacking = false
    comp.cmd = 0xB
    comp.anim_idx = 3
    comp.timer = comp.tunables.miss_frames or 30
    comp:set_anim(comp.tunables.anim_miss or "unnamed.0818", 0)
    comp.state.mode = "attack_miss"
end

STATES.attack_miss = function(comp)
    local p = comp.owner
    set_follow_target(comp, p, comp.tunables.follow_offset_x or 24, comp.tunables.follow_offset_y or 24)
    face_owner_pos(comp, p)
    move_toward(comp, 1)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.state.mode = "follow_enter"
    end
end

-- Cheese_TaskEnterNoTargetOrbit -> Cheese_TaskNoTargetOrbit: attack miss (no target, orbit follow)
STATES.orbit_attack_miss_enter = function(comp)
    comp.attacking = false
    comp.cmd = 0xB
    comp.anim_idx = 3
    comp.timer = comp.tunables.miss_frames or 30
    comp:set_anim(comp.tunables.anim_miss or "unnamed.0818", 0)
    comp.state.mode = "orbit_attack_miss"
end

STATES.orbit_attack_miss = function(comp)
    local p = comp.owner
    local theta = comp.phase * 16
    comp.target_x_q = p.x_q + asr(cos_raw(theta), 1)
    comp.target_y_q = p.y_q + asr(sin_raw(theta), 1)
    sync_owner_facing(comp, p)
    move_toward(comp, 1)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.state.mode = "orbit_follow_enter"
    end
end

-- Cheese_TaskEnterStraightDash -> Cheese_TaskStraightDashAim -> Cheese_TaskStraightDash: air straight-dash attack (ability_bits & 0x18 == 8, in air)
STATES.air_dash_attack_enter = function(comp)
    local p = comp.owner
    local ox = comp.tunables.dash_windup_offset_x or 24
    if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
        comp.target_x_q = p.x_q - Q(ox)
    else
        comp.target_x_q = p.x_q + Q(ox)
    end
    comp.target_y_q = p.y_q
    comp.attacking = true
    comp.cmd = 9
    comp.anim_idx = 8
    comp.timer = comp.tunables.dash_windup_frames or 10
    comp:set_anim(comp.tunables.anim_dash_attack or "unnamed.0822", 0)
    play_attack_sound(comp, p)
    comp.state.mode = "air_dash_attack_windup"
end

STATES.air_dash_attack_windup = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    move_toward(comp, 2)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.timer = comp.tunables.dash_rush_frames or 15
        comp.state.mode = "air_dash_attack_rush"
    end
end

STATES.air_dash_attack_rush = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    move_toward(comp, 0)
    local t = comp.timer - 1
    comp.timer = t
    local rush_frames = comp.tunables.dash_rush_frames or 15
    local step = comp.tunables.dash_air_step_q or 0x600
    local delta = (rush_frames - t) * step
    if comp.owner_facing ~= 0 then
        comp.x_q = p.x_q - delta
    else
        comp.x_q = p.x_q + delta
    end
    update_and_draw(comp)
    if t == 0 then
        comp.state.mode = "follow_enter"
    end
end

-- Cheese_TaskEnterSlopeDash -> Cheese_TaskSlopeDashAim -> Cheese_TaskSlopeDash: ground angled-dash attack (ability_bits & 0x18 == 8, grounded)
STATES.ground_dash_attack_enter = function(comp)
    local p = comp.owner
    local ox = comp.tunables.dash_windup_offset_x or 24
    if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
        comp.target_x_q = p.x_q - Q(ox)
    else
        comp.target_x_q = p.x_q + Q(ox)
    end
    comp.target_y_q = p.y_q
    comp.attacking = true
    comp.cmd = 9
    comp.anim_idx = 8
    comp.timer = comp.tunables.dash_windup_frames or 10
    comp:set_anim(comp.tunables.anim_dash_attack or "unnamed.0822", 0)
    play_attack_sound(comp, p)
    comp.state.mode = "ground_dash_attack_windup"
end

STATES.ground_dash_attack_windup = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    move_toward(comp, 2)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        local ang = comp.owner_angle * 4
        local vx = asr(div(cos_raw(ang) * 2, 5), 2)
        local vy = asr(div(sin_raw(ang) * 2, 5), 2)
        if comp.owner_facing ~= 0 then
            vx = -vx
            vy = -vy
        end
        comp.target_x_q = vx
        comp.target_y_q = vy
        comp.timer = comp.tunables.dash_rush_frames or 15
        comp.state.mode = "ground_dash_attack_rush"
    end
end

STATES.ground_dash_attack_rush = function(comp)
    local p = comp.owner
    sync_owner_facing(comp, p)
    move_toward(comp, 0)
    local t = comp.timer - 1
    comp.timer = t
    local rush_frames = comp.tunables.dash_rush_frames or 15
    local step_n = rush_frames - t
    comp.x_q = p.x_q + comp.target_x_q * step_n
    comp.y_q = p.y_q + comp.target_y_q * step_n
    update_and_draw(comp)
    if t == 0 then
        comp.state.mode = "follow_enter"
    end
end

-- Cheese_TaskEnterLentFollow -> Cheese_TaskLentFollow: lent follow (wearing borrower's outfit)
STATES.lent_follow_enter = function(comp)
    local p = comp.owner
    local outfit = get_outfit(comp, p, false)
    comp.target_x_q = comp.x_q
    comp.target_y_q = comp.y_q
    comp.offset_x = 0
    comp.offset_y = 0
    comp.move_state = bor(band(comp.move_state, 0xFFFD), CMS_LENT)
    comp.cmd = 0
    comp.anim_idx = outfit.base_idx
    comp.timer = 0
    comp:set_anim(outfit.idle, 0)
    comp.state.mode = "lent_follow"
end

STATES.lent_follow = function(comp)
    local p = comp.owner
    set_follow_target(comp, p, comp.tunables.follow_offset_x or 24, comp.tunables.follow_offset_y or 24)
    face_owner_pos(comp, p)
    move_toward(comp, 1)
    update_and_draw(comp)
    tick_lent_timer(comp, 0xFFFB)
end

-- Cheese_TaskEnterLentAttack -> Cheese_TaskLentHomingAttack: lent homing attack
STATES.lent_attack_enter = function(comp)
    local p = comp.owner
    local outfit = get_outfit(comp, p, false)
    if u32(p.homing_dist) == NO_TARGET then
        comp.attacking = false
        comp.cmd = 0xB
        comp.anim_idx = outfit.base_idx + 3
        comp.timer = comp.tunables.miss_frames or 30
        comp:set_anim(outfit.miss, 0)
        comp.state.mode = "lent_attack_miss"
    else
        comp.target_x_q = p.homing_x_q
        comp.target_y_q = p.homing_y_q
        comp.attacking = true
        comp.cmd = 9
        comp.anim_idx = outfit.base_idx + 1
        comp.timer = comp.tunables.attack_frames or 30
        comp:set_anim(outfit.attack, 0)
        play_attack_sound(comp, p)
        comp.state.mode = "lent_attack"
    end
end

STATES.lent_attack = function(comp)
    local p = comp.owner
    if u32(p.homing_dist) ~= NO_TARGET then
        comp.target_x_q = p.homing_x_q
        comp.target_y_q = p.homing_y_q
    end
    comp.facing_left = (comp.target_x_q < comp.x_q)
    move_toward(comp, 2)
    update_and_draw(comp)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.attacking = false
        comp.state.mode = "lent_follow_enter"
        return
    end
    tick_lent_timer(comp, 0xFFF9)
end

-- Cheese_TaskEnterLentNoTarget -> Cheese_TaskLentNoTarget: lent attack miss (no target)
STATES.lent_attack_miss_enter = function(comp)
    local p = comp.owner
    local outfit = get_outfit(comp, p, false)
    comp.attacking = false
    comp.cmd = 11
    comp.anim_idx = outfit.base_idx + 3
    comp.timer = comp.tunables.miss_frames or 30
    comp:set_anim(outfit.miss, 0)
    comp.state.mode = "lent_attack_miss"
    STATES.lent_attack_miss(comp)
end

STATES.lent_attack_miss = function(comp)
    local p = comp.owner
    move_toward(comp, 1)
    update_and_draw(comp)

    set_follow_target(comp, p, comp.tunables.follow_offset_x or 24, comp.tunables.follow_offset_y or 24)
    face_owner_pos(comp, p)

    local t = comp.timer - 1
    comp.timer = t
    if t == 0 then
        comp.state.mode = "lent_follow_enter"
        return
    end
    tick_lent_timer(comp, 0xFFFB)
end

-- Cheese_TransferToPlayer: transfer Cheese between home owner and borrower
switch_owner = function(comp, p)
    local ref = comp.owner
    if p == nil or (ref ~= nil and ref.index == p.index) then
        return
    end

    local lf = comp.lent_from
    local returning_home = (lf ~= nil and p.index == lf.index) or (lf == nil and p.has_attack_companion)
    if returning_home then
        if lf ~= nil and ref ~= nil then
            ref.cheese_lent = 0
        end
        comp.lent_from = nil
        comp.owner = p
    else
        comp.lent_from = ref
        comp.owner = p
    end

    local new_lf = comp.lent_from
    if new_lf ~= nil and new_lf.input_source == 5 then
        local ox = comp.tunables.follow_offset_x or 24
        local oy = comp.tunables.follow_offset_y or 24
        if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
            comp.x_q = p.x_q + Q(ox)
        else
            comp.x_q = p.x_q - Q(ox)
        end
        if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
            comp.y_q = p.y_q + Q(oy)
        else
            comp.y_q = p.y_q - Q(oy)
        end
    end

    comp.cmd = 0xF
    comp.owner_facing = (band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0) and 1 or 0
    comp.owner_angle = p.angle
    if comp.send_mp_owner then
        comp:send_mp_owner(p)
    end
    comp.state.mode = "lend_transition_enter"
end

-- Cheese_StartIdle: command 0 / 1 / 12 (follow / return / tag_hold)
local function cmd_follow(comp, p)
    if is_home(comp) then
        if band(p.ability_bits, 0x18) ~= 0x10 then
            comp.state.mode = "follow_enter"
        else
            comp.state.mode = "orbit_follow_enter"
        end
    else
        comp.state.mode = "lent_follow_enter"
    end
end

-- Cheese_StartAttack: command 9 / 10 / 13 (attack / attack_air / trick_attack)
local function cmd_attack(comp, p)
    if is_home(comp) then
        if band(p.ability_bits, 0x18) ~= 8 then
            if u32(p.homing_dist) == NO_TARGET then
                if band(p.ability_bits, 0x18) ~= 0x10 then
                    comp.state.mode = "attack_miss_enter"
                else
                    comp.state.mode = "orbit_attack_miss_enter"
                end
            else
                comp.state.mode = "homing_attack_enter"
            end
        elseif band(p.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
            comp.state.mode = "air_dash_attack_enter"
        else
            comp.state.mode = "ground_dash_attack_enter"
        end
    elseif u32(p.homing_dist) == NO_TARGET then
        comp.state.mode = "lent_attack_miss_enter"
    else
        comp.state.mode = "lent_attack_enter"
    end
end

-- Cheese_RequestAction: command dispatcher
dispatch_command = function(comp, cmd, p)
    if p == nil then
        return
    end
    if cmd == 6 then
        comp.owner = p
        comp.lent_from = nil
        comp.state.mode = "act_clear_enter"
        return
    elseif cmd == 7 then
        comp.owner = p
        comp.lent_from = nil
        comp.state.mode = "act_clear_gold_enter"
        return
    end

    local owner = comp.owner
    if owner == nil or owner.index ~= p.index then
        switch_owner(comp, p)
        return
    end

    if comp.cmd ~= cmd and comp.cmd ~= 0xF then
        if cmd == 0 or cmd == 1 or cmd == 12 then
            cmd_follow(comp, p)
        elseif cmd == 9 or cmd == 10 or cmd == 13 then
            cmd_attack(comp, p)
        elseif cmd == 4 then
            comp.state.mode = "hurt_enter"
        elseif cmd == 5 then
            comp.state.mode = "fly_exhausted_enter"
        end
        comp.owner = p
        comp.cmd = cmd
        comp.owner_facing = (band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0) and 1 or 0
        comp.owner_angle = p.angle
    end
end

return {
    tunables = {
        follow_offset_x = 24,
        follow_offset_y = 24,
        spawn_intro_frames = 60,
        lend_transition_frames = 30,
        hurt_frames = 60,
        attack_frames = 30,
        miss_frames = 30,
        orbit_period = 64,
        dash_windup_offset_x = 24,
        dash_windup_frames = 10,
        dash_rush_frames = 15,
        dash_air_step_q = 0x600,
        attack_sound = "se.cream.cheese_attack",
        anim_idle = "sa3_cheese_idle",
        anim_attack = "unnamed.0817",
        anim_miss = "unnamed.0818",
        anim_orbit = "unnamed.0817",
        anim_fly_exhausted = "unnamed.0821",
        anim_dash_attack = "unnamed.0822",
        anim_act_clear = "unnamed.0823",
        anim_act_clear_gold = "unnamed.0824",
        anim_lend_warp = "unnamed.0838",
        outfits = DEFAULT_OUTFITS,
    },

    -- Cheese_TaskInitFollower
    init = function(comp, owner)
        local ox = comp.tunables.follow_offset_x or 24
        local oy = comp.tunables.follow_offset_y or 24
        comp.target_x_q = comp.x_q + Q(ox)
        comp.target_y_q = comp.y_q - Q(oy)
        comp.offset_x = 0
        comp.offset_y = 0
        comp.speed_q = 0x100
        comp.move_state = 0
        comp.timer = comp.tunables.spawn_intro_frames or 60
        comp.phase = 0
        comp.anim_idx = 0
        comp.frame_flags = 0x1000
        comp.oam_flags = 0x540
        comp.anim_speed = 0x10
        comp:set_anim(comp.tunables.anim_idle or "sa3_cheese_idle", 0)
        comp.state.mode = "spawn_intro"
    end,

    update = function(comp)
        if not comp.valid or comp.owner == nil then
            return
        end
        local fn = STATES[comp.state.mode or "spawn_intro"]
        if fn ~= nil then
            fn(comp)
        end
    end,

    command = function(comp, cmd, p, _cmd_name)
        if not comp.valid then
            return
        end
        dispatch_command(comp, cmd, p)
    end,
}
