-- Amy's character-specific moves (26 named states + amy.leap_slide_recover for PlayerAmy_StateSlideAttackEnd).
-- Shared Sonic/Amy air tricks (amy.air_trick_up, amy.trick_neutral) live in moves/sonic.lua.

local I = sa3.int

-- MOVESTATE flags cleared on move entry (Player_ClearTransientState).
local RESET_FLAGS_MASK = I.bnot(0x23AEF45E)

-- Player_ClearTransientState: clear transient action/tag/grind flags and stop water-run sound if active.
local function reset_flags(p)
    if sa3.stage.mode ~= "mp_single_pack" then
        if I.band(p.move_state, 0x1000) ~= 0 then
            p:stop_sound("water_run", "se.water_run")
        end
    end
    p.move_state = I.band(p.move_state, RESET_FLAGS_MASK)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- PlayerPhys_ApplyEvent: map physics collision events to state transitions.
local function apply_phys_event(p, ev)
    if ev == nil then
        return
    end
    if ev == "land" then
        p:set_state("shared.ground")
    elseif ev == "land_tag_charged" then
        p:set_state("tag.hold_walk")
    elseif ev == "land_rolling" then
        p:set_state("shared.spin_roll")
    elseif ev == "left_ground" then
        p:set_state("shared.airborne_keep_anim")
    elseif ev == "water_float" then
        p:set_state("knuckles.water_float")
    elseif ev == "water_float_alt" then
        p:set_state("cream.water_float_enter")
    elseif ev == "glide_drop" then
        p:set_state("knuckles.glide_drop")
    end
end

-- Player_EnforceStageBounds: stage bounds clamping and bottomless-pit death check.
local function check_bounds(p)
    local qx = p.x_q
    local qy = p.y_q
    local result = false

    if I.band(p.move_state, 0x100) ~= 0 then
        return true
    end

    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = I.bor(p.move_state, 0x100)
        if I.band(p.move_state, 0x80) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end
        if I.band(p.move_state, 0x10000) ~= 0 then
            qy = I.shl(min_y, 8)
        else
            qy = I.shl(max_y, 8) - 1
        end
        p:set_state("shared.death")
        p:run_state()
        result = true
    end

    local prev_x = qx
    local prev_y = qy

    local x_lo = I.shl(min_x + 12, 8)
    local x_hi = I.shl(max_x, 8) - 0xB00 - 1
    if qx < x_lo then
        qx = x_lo
    elseif qx > x_hi then
        qx = x_hi
    end

    local y_lo = I.shl(min_y, 8)
    local y_hi = I.shl(max_y, 8) - 1
    if qy < y_lo then
        qy = y_lo
    elseif qy > y_hi then
        qy = y_hi
    end

    if qx ~= prev_x then
        p.speed_x_q = 0
        p.ground_speed_q = 0
    end
    if qy ~= prev_y then
        p.speed_y_q = 0
        p.ground_speed_q = 0
    end
    p.x_q = qx
    p.y_q = qy

    return result
end

-- Player_LevelAirRotation: relax airborne angle toward 0 by 2 units/frame.
local function relax_angle(p)
    local a = I.s8(p.angle)
    if a < 0 then
        a = a + 2
        if a > 0 then
            a = 0
        end
    elseif a > 0 then
        a = a - 2
        if a < 0 then
            a = 0
        end
    end
    p.angle = a
end

-- PlayerTag_AbortCharge: cancel any active tag-action charge.
local function drop_tag_charge(p)
    local partner = p.partner
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if I.band(p.move_state, 0x400000) ~= 0 then
        p.tag_charge = 0
        p.move_state = I.band(p.move_state, I.bnot(0x400000))
    end
    local ms = p.move_state
    if I.band(ms, 0x800000) ~= 0 then
        p.move_state = I.band(ms, I.bnot(0x800000))
        partner.x_q = p.x_q
        partner.y_q = p.y_q
        partner.move_state = I.band(partner.move_state, 0xFEFFFFFF)
    end
end

-- Player_SlipOnSteepSlope: slip off steep walls/ceilings when ground speed is too low.
local function slip_steep_ground(p)
    if p.wall_lock_frames ~= 0 then
        p.wall_lock_frames = p.wall_lock_frames - 1
    elseif I.band(p.angle + 0x20, 0xC0) ~= 0 then
        local gs = p.ground_speed_q
        if gs < 0 then
            gs = -gs
        end
        if gs < 0x1E0 then -- Q(1.875)
            p:set_state("shared.airborne_keep_anim")
            p.wall_lock_frames = 30
        end
    end
end

-- Player_LandOnObjectIfStanding: transition to ground when landing on a solid object.
local function land_on_object(p)
    if I.band(p.move_state, 0x24) == 0x20 then
        p:land_event()
        if sa3.stage.mode ~= "mp_single_pack" and I.band(p.move_state, 0x800000) ~= 0 then
            p:set_state("tag.hold_walk")
        else
            p:set_state("shared.ground")
        end
        p.ground_speed_q = p.speed_x_q
        p.angle = 0
    end
end

-- Player_ApplyAirSteering: horizontal air steering.
local function air_control(p)
    local accel = p.air_accel_q
    local max_spd = p.max_speed_q
    if not p:anim_is("hit") then
        if I.band(p.move_state, 0x8) == 0 then
            local spd = p.speed_x_q
            if I.band(p.keys, 0x20) ~= 0 then -- DPAD_LEFT
                if I.band(p.move_state, 0x2000) == 0 then
                    p.move_state = I.bor(p.move_state, 0x1)
                end
                spd = spd - accel
                if spd < -max_spd then
                    spd = spd + accel
                    if spd > -max_spd then
                        spd = -max_spd
                    end
                end
            elseif I.band(p.keys, 0x10) ~= 0 then -- DPAD_RIGHT
                if I.band(p.move_state, 0x2000) == 0 then
                    p.move_state = I.band(p.move_state, I.bnot(0x1))
                end
                spd = spd + accel
                if spd > max_spd then
                    spd = spd - accel
                    if spd < max_spd then
                        spd = max_spd
                    end
                end
            end
            p.speed_x_q = spd
        end
    end
end

-- PlayerTag_HandleChargeInput + Player_TryStartAirTrick: tag-action charge button and short-tap air trick.
local function check_tag_and_trick(p)
    if sa3.stage.mode == "mp_single_pack" then
        return false
    end
    local lvl = sa3.stage.level
    if lvl == 1 or lvl == 11 then
        return false
    end

    if p:button("trick") then
        if I.band(p.move_state, 0x800000) ~= 0 then
            return true
        end
        if p.tag_delay < 30 then
            p.tag_delay = p.tag_delay + 1
        else
            if I.band(p.move_state, 0x400000) == 0 then
                p:sound("tag_charging")
            end
            p.move_state = I.bor(p.move_state, 0x400000)
            if p.tag_charge == 60 then
                p:set_boost(false)
                p:tag_effect_advance()
                if I.band(p.move_state, 0x24) == 0x4 then
                    p:set_state("tag.jump_hold")
                else
                    p:set_state("tag.hold_walk")
                end
                p:stop_sound("tag_charging")
                p:sound("tag_charged")
                p.move_state = I.bor(I.band(p.move_state, I.bnot(0x40000A)), 0x800000)
                p.tag_charge = 0
                return true
            end
        end
    else
        if I.band(p.ability_bits, 0x800000) ~= 0 and p.launched_into_air and p.tag_delay ~= 0 and p.tag_delay < 30 then
            p.launched_into_air = false
            p.tag_delay = 0
            if p:can_air_trick() and I.band(p.move_state, 0x4) ~= 0 and I.band(p.ability_bits, 0x800000) ~= 0 then
                local mv = p:bound_move("trick")
                local trick_ev = (I.band(p.keys, 0x40) ~= 0) and "trick_up"
                    or ((I.band(p.keys, 0x80) ~= 0) and "trick_down" or "trick_neutral")
                p:sound("voice.trick")
                p:sound(trick_ev)
                if mv ~= nil then
                    p:set_state(mv)
                end
            end
        else
            p.tag_delay = 0
            if I.band(p.move_state, 0x800000) ~= 0 then
                local partner = p.partner
                local in_air = I.band(p.move_state, 0x4) ~= 0
                p:sound(in_air and "tag_air" or "tag_ground")
                partner.layer = p.layer
                partner.move_state = I.bor(
                    I.band(partner.move_state, I.bnot(0x10000)),
                    I.band(p.move_state, 0x10000)
                )
                p:invoke_tag_action(in_air)
                partner.move_state = I.band(partner.move_state, I.bnot(0x1800000))
                p.move_state = I.band(p.move_state, I.bnot(0x1800000))
                p:tag_effect_clear()
                p:stop_sound("tag_charging")
            else
                if p.tag_charge ~= 0 then
                    p:stop_sound("tag_charging")
                end
                p:tag_effect_advance()
                p.move_state = I.band(p.move_state, I.bnot(0x400000))
            end
            p.tag_charge = 0
        end
    end
    return false
end

return {
    -- PlayerAmy_StartCrouchLeap: Amy crouch + jump forward leap (ability_bits & 6 == 4).
    ["amy.leap"] = {
        sound_events = { "amy_leap" },
        tunables = {
            speed_x = 4.0,
            jump_speed = 2.0,
        },
        on_update = function(p)
            reset_flags(p)
            p.move_state = I.bor(p.move_state, 0x4)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p:set_anim("leap")

            local sx = I.q(p:tunable("speed_x"))
            if p.facing_left then
                p.speed_x_q = -sx
            else
                p.speed_x_q = sx
            end

            p.speed_y_q = -I.q(p:tunable("jump_speed"))
            p:sound("amy_leap")
            drop_tag_charge(p)
            p:set_state("amy.leap_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateCrouchLeap: per-frame update for amy.leap.
    ["amy.leap_update"] = {
        on_update = function(p)
            if p:pressed("attack") then
                p:set_state("amy.leap_slide")
                return
            end
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                relax_angle(p)
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
            end
        end,
    },

    -- PlayerAmy_StartSlideAttack: Amy leap-to-slide dash (trip dash).
    ["amy.leap_slide"] = {
        no_itembox_bounce = true,
        sound_events = { "ground_slide" },
        tunables = {
            min_speed = 4.0,
        },
        on_update = function(p)
            p:move_shape("curled", "feet")

            local min_spd = I.q(p:tunable("min_speed"))
            if p.speed_x_q >= -min_spd and p.speed_x_q <= min_spd then
                if p.facing_left then
                    p.speed_x_q = -min_spd
                else
                    p.speed_x_q = min_spd
                end
            end

            p.speed_y_q = 0
            p.ground_speed_q = 0
            p.move_state = I.bor(p.move_state, 0x8000)
            p:set_anim("trip_dash")
            p:sound("ground_slide")
            drop_tag_charge(p)
            p:set_state("amy.leap_slide_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateSlideAttack: per-frame update for amy.leap_slide.
    ["amy.leap_slide_update"] = {
        no_itembox_bounce = true,
        tunables = {
            decel_q = 0x10,
        },
        on_update = function(p)
            local decel = p:tunable("decel_q")
            local sx = p.speed_x_q
            if sx < 0 then
                sx = sx + decel
                if sx > 0 then
                    sx = 0
                end
                p.speed_x_q = sx
            elseif sx > 0 then
                sx = sx - decel
                if sx < 0 then
                    sx = 0
                end
                p.speed_x_q = sx
            end

            if p.anim_step == 0 and p.anim_done then
                p.anim_done = false
                p.anim_step = 1
            end

            if p.speed_x_q == 0 and I.band(p.move_state, 0x4) == 0 then
                p.speed_y_q = 0
                p.speed_x_q = 0
                p.ground_speed_q = 0
                p.anim_done = false
                p.anim_step = 2
                p:set_state("amy.leap_slide_recover")
                return
            end

            if p.speed_x_q == 0 or I.band(p.move_state, 0x4) ~= 0 then
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    relax_angle(p)
                    apply_phys_event(p, p:collide_air())
                    land_on_object(p)
                    if I.band(p.move_state, 0x4) == 0 then
                        p:move_shape("curled", "centre")
                        p:set_anim("trip_dash")
                        p:set_state("amy.leap_slide_update")
                    end
                end
            elseif not check_bounds(p) then
                p:move()
                if I.s16(p:follow_ground()) ~= 0 then
                    p.move_state = I.bor(p.move_state, 0x4)
                else
                    p.move_state = I.band(p.move_state, I.bnot(0x4))
                end
                slip_steep_ground(p)
                p:collide_walls()
            end
        end,
    },

    -- PlayerAmy_StateSlideAttackEnd: get-up wait at the end of amy.leap_slide_update.
    ["amy.leap_slide_recover"] = {
        no_itembox_bounce = true,
        on_update = function(p)
            if p.anim_done then
                p:set_state("shared.ground")
            end
            p:collide_walls()
        end,
    },

    -- PlayerAmy_StartAirDash: Amy mid-air dash (jump_air variant 3).
    ["amy.air_dash"] = {
        sound_events = { "air_dash" },
        tunables = {
            speed = 3.0,
            duration = 20,
        },
        on_update = function(p)
            reset_flags(p)
            p.move_state = I.bor(p.move_state, 0x4)
            p:move_shape("standing", "feet")
            p:set_anim("air_dash")
            p.anim_done = false

            local spd = I.q(p:tunable("speed"))
            if p.facing_left then
                p.speed_x_q = -spd
            else
                p.speed_x_q = spd
            end

            p.speed_y_q = 0
            p.move_s16_1 = p:tunable("duration")
            p:sound("air_dash")
            p:set_state("amy.air_dash_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateAirDash: level horizontal dash phase of amy.air_dash.
    ["amy.air_dash_update"] = {
        on_update = function(p)
            p.move_s16_1 = I.s16(p.move_s16_1 - 1)
            if not check_bounds(p) then
                p:move()
                relax_angle(p)
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
                if p.move_s16_1 <= 0 then
                    p:set_state("amy.air_dash_fall")
                end
            end
        end,
    },

    -- PlayerAmy_StateAirDashFall: post-dash fall phase of amy.air_dash.
    ["amy.air_dash_fall"] = {
        on_update = function(p)
            air_control(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                relax_angle(p)
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
                if I.band(p.move_state, 0x4) == 0 then
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- PlayerAmy_StartSpindash: Amy spin-dash charge entry (ability_bits & 6 == 6).
    ["amy.spin_dash_charge"] = {
        sound_events = { "amy_spindash_charge" },
        on_update = function(p)
            p:move_shape("curled", "feet")
            p:set_anim("spin_dash_charge")
            drop_tag_charge(p)
            p:effect("spindash_dust")
            p:sound("amy_spindash_charge")
            p:set_state("amy.spin_dash_charge_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateSpindash: per-frame update for amy.spin_dash_charge.
    ["amy.spin_dash_charge_update"] = {
        sound_events = { "amy_spindash_charge" },
        on_update = function(p)
            if I.band(p.keys, 0x80) == 0 then -- DPAD_DOWN released
                local lvl = I.i(p.spindash_q)
                if lvl > 8 then
                    lvl = 8
                end
                local spd = p:spindash_release_q(lvl)
                if p.facing_left then
                    spd = -spd
                end
                p.ground_speed_q = spd
                p:set_state("shared.ground")
                p:sound("spindash_release")
            else
                local v = p.spindash_q
                if v ~= 0 then
                    v = v - I.asr(v, 5)
                    if v <= 0 then
                        v = 0
                    end
                end
                if p:pressed("jump") then
                    v = I.s16(v + p.spindash_tap_boost_q)
                    local cap = p.spindash_max_q
                    -- Matches C's MAX(qSpindashVelocity, Q(ModChar_SpindashMax(p))).
                    if v < cap then
                        v = cap
                    end
                    p.force_anim_restart = true
                    p:sound("amy_spindash_charge")
                end
                p.spindash_q = v
            end

            if I.band(p.move_state, 0x4) ~= 0 then
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    p:collide_walls()
                    relax_angle(p)
                    apply_phys_event(p, p:collide_air())
                    land_on_object(p)
                end
            else
                p:apply_slope()
                if not check_bounds(p) then
                    p:ground_to_air_speed()
                    p:move()
                    p:collide_walls()
                    apply_phys_event(p, p:collide_ground())
                    slip_steep_ground(p)
                end
            end
        end,
    },

    -- PlayerAmy_StartGroundSlam: Amy ground big-hammer attack (attack_ground variant 1).
    ["amy.hammer_attack"] = {
        break_tier = 3,
        sound_events = { "hammer_big" },
        tunables = {
            sound_delay = 30,
        },
        on_update = function(p)
            reset_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.sfx_timer = p:tunable("sound_delay")
            p.move_state = I.bor(p.move_state, 0x8000)
            p:set_anim("big_hammer_attack")
            p:set_state("amy.hammer_attack_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateGroundSlam: per-frame update for amy.hammer_attack.
    ["amy.hammer_attack_update"] = {
        break_tier = 3,
        sound_events = { "hammer_big" },
        on_update = function(p)
            if p.sfx_timer ~= 0 then
                local s = I.u8(p.sfx_timer - 1)
                p.sfx_timer = s
                if s == 0 then
                    p:sound("hammer_big")
                end
            end
            if not check_bounds(p) then
                p:apply_gravity()
                p:collide_walls()
                if p.anim_done then
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- PlayerAmy_StartAirHammer: Amy mid-air hammer swing (attack_air variant 2).
    ["amy.hammer_attack_air"] = {
        break_tier = 2,
        sound_events = { "hammer_air" },
        tunables = {
            duration = 16,
            sound_delay = 10,
        },
        on_update = function(p)
            reset_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = I.bor(p.move_state, 0x8004)
            p:set_anim("atk_air")
            p.move_s16_1 = p:tunable("duration")
            p.sfx_timer = p:tunable("sound_delay")
            p:effect("hearts_hammer_ground")
            p:set_state("amy.hammer_attack_air_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateAirHammer: per-frame update for amy.hammer_attack_air.
    ["amy.hammer_attack_air_update"] = {
        break_tier = 2,
        sound_events = { "hammer_air" },
        on_update = function(p)
            local t = I.s16(p.move_s16_1 - 1)
            p.move_s16_1 = t
            if t == 0 then
                p.move_state = I.band(p.move_state, I.bnot(0x8000))
                p:set_state("shared.airborne_keep_anim")
            end
            if p.sfx_timer ~= 0 then
                local s = I.u8(p.sfx_timer - 1)
                p.sfx_timer = s
                if s == 0 then
                    p:sound("hammer_air")
                end
            end
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
            end
        end,
    },

    -- PlayerAmy_StartAirHammerHop: Amy mid-air hammer spin (attack_air variant 3).
    ["amy.hammer_spin_air"] = {
        sound_events = { "hammer_air" },
        tunables = {
            duration = 16,
            sound_delay = 10,
        },
        on_update = function(p)
            reset_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = I.bor(p.move_state, 0x8004)
            p:set_anim("atk_piko_piko_air")
            p.move_s16_1 = p:tunable("duration")
            p.sfx_timer = p:tunable("sound_delay")
            p:effect("hearts_hammer_air")
            p:set_state("amy.hammer_spin_air_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateAirHammerHop: per-frame update for amy.hammer_spin_air.
    ["amy.hammer_spin_air_update"] = {
        sound_events = { "hammer_air" },
        tunables = {
            end_boost_y = 4.0,
        },
        on_update = function(p)
            local t = I.s16(p.move_s16_1 - 1)
            p.move_s16_1 = t
            if t == 0 then
                p.speed_y_q = -I.q(p:tunable("end_boost_y"))
                p.move_state = I.band(p.move_state, I.bnot(0x8000))
                p:set_state("shared.airborne_keep_anim")
            else
                if p.sfx_timer ~= 0 then
                    local s = I.u8(p.sfx_timer - 1)
                    p.sfx_timer = s
                    if s == 0 then
                        p:sound("hammer_air")
                    end
                end
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    apply_phys_event(p, p:collide_air())
                    land_on_object(p)
                end
            end
        end,
    },

    -- PlayerAmy_StartHammerDrop: Amy air down+B / down-trick hammer dive.
    ["amy.hammer_dive"] = {
        sound_events = { "hammer_bounce" },
        tunables = {
            initial_fall = 1.0,
            windup_frames = 10,
        },
        on_update = function(p)
            reset_flags(p)
            p.move_state = I.bor(p.move_state, 0x8004)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.speed_x_q = 0
            p.speed_y_q = I.q(p:tunable("initial_fall"))
            p.move_s16_1 = p:tunable("windup_frames")
            p.move_state = I.bor(p.move_state, 0x8000)
            p:set_anim("trick_down")
            p:effect("hearts_hammer_swirl")
            p:set_state("amy.hammer_dive_windup")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateHammerDrop: windup phase of amy.hammer_dive.
    ["amy.hammer_dive_windup"] = {
        on_update = function(p)
            p.move_s16_1 = I.s16(p.move_s16_1 - 1)
            if not check_bounds(p) then
                p:collide_walls()
                relax_angle(p)
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
                if p.anim_step == 0 and p.anim_done then
                    p.anim_step = 1
                    p:set_state("amy.hammer_dive_fall")
                end
            end
        end,
    },

    -- PlayerAmy_StateHammerDropFall: diving phase of amy.hammer_dive (bounces on landing).
    ["amy.hammer_dive_fall"] = {
        sound_events = { "hammer_bounce" },
        tunables = {
            bounce_speed = 4.0,
        },
        on_update = function(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
                if p.anim_step == 0 and p.anim_done then
                    p.anim_step = 1
                end
                if p:in_state("shared.ground") or p:in_state("tag.hold_walk")
                    or I.band(p.move_state, 0x4024) ~= 4 then
                    p.speed_y_q = -I.q(p:tunable("amy.hammer_dive_fall.bounce_speed"))
                    p:set_state("amy.hammer_dive_bounce")
                    if I.band(p.move_state, 0x4000) == 0 then
                        p:sound("hammer_bounce")
                    end
                end
            end
        end,
    },

    -- PlayerAmy_StateHammerDropBounce: upward bounce phase after amy.hammer_dive_fall hits ground.
    ["amy.hammer_dive_bounce"] = {
        on_update = function(p)
            if p.speed_y_q > 0 then
                p.anim_step = 2
                p.move_state = I.band(p.move_state, 0xFFFF7FFF)
                p:set_state("shared.airborne_keep_anim")
                return
            end
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
            end
        end,
    },

    -- PlayerAmy_StartAirPause: Amy air hang-jump (jump_air variant 2).
    ["amy.air_hang_jump"] = {
        tunables = {
            hang_frames = 20,
        },
        on_update = function(p)
            reset_flags(p)
            p:move_shape("standing", "feet")
            p.speed_y_q = 0
            p.speed_x_q = 0
            p.angle = 0
            p:set_anim("unnamed_29")
            p.air_action_phase = 1
            p:set_boost(false)
            p.move_s16_1 = p:tunable("hang_frames")
            p.move_state = I.bor(p.move_state, 0x4)
            p:set_state("amy.air_hang_jump_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateAirPause: mid-air hang countdown before upward launch.
    ["amy.air_hang_jump_update"] = {
        tunables = {
            jump_q = 936,
            underwater_jump_q = 504,
            max_x = 3.0,
        },
        on_update = function(p)
            local t = I.s16(p.move_s16_1 - 1)
            p.move_s16_1 = t
            if t == 0 then
                if I.band(p.move_state, 0x80) ~= 0 then
                    p.speed_y_q = -p:tunable("underwater_jump_q")
                else
                    p.speed_y_q = -p:tunable("jump_q")
                end

                local cap = I.q(p:tunable("max_x"))
                if p.speed_x_q < -cap then
                    p.speed_x_q = -cap
                elseif p.speed_x_q > cap then
                    p.speed_x_q = cap
                end

                p:set_state("amy.air_hang_jump_rise")
                return
            end
            apply_phys_event(p, p:collide_air())
            land_on_object(p)
        end,
    },

    -- PlayerAmy_StateAirPauseLeap: rising phase of amy.air_hang_jump.
    ["amy.air_hang_jump_rise"] = {
        on_update = function(p)
            if not check_tag_and_trick(p) then
                if p.anim_step == 0 and p.speed_y_q >= 0 then
                    p.anim_step = 1
                end
                air_control(p)
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    relax_angle(p)
                    apply_phys_event(p, p:collide_air())
                    land_on_object(p)
                end
            end
        end,
    },

    -- PlayerAmy_StartHammerJump: Amy ground down+B hammer jump.
    ["amy.hammer_jump"] = {
        sound_events = { "hammer_neutral" },
        tunables = {
            windup_frames = 4,
        },
        on_update = function(p)
            reset_flags(p)
            p.move_state = I.bor(p.move_state, 0x4)
            p:move_shape("standing", "feet")
            p.speed_y_q = 0
            p:set_anim("null_74")
            p.air_action_phase = 1
            p:set_boost(false)
            p.move_s16_1 = p:tunable("windup_frames")
            p:effect("hearts_hammer_spin")
            p:set_state("amy.hammer_jump_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateHammerJump: windup & launch for amy.hammer_jump.
    ["amy.hammer_jump_update"] = {
        sound_events = { "hammer_neutral" },
        tunables = {
            launch_y_q = 0x5B0,
            launch_x = 2.0,
        },
        on_update = function(p)
            local t = I.s16(p.move_s16_1 - 1)
            p.move_s16_1 = t
            if t == 1 then
                p:sound("hammer_neutral")
            end
            if t == 0 then
                p.speed_y_q = -p:tunable("launch_y_q")
                local sx = I.q(p:tunable("launch_x"))
                if p.facing_left then
                    p.speed_x_q = -sx
                else
                    p.speed_x_q = sx
                end
                p:set_state("shared.airborne_keep_anim")
            elseif not check_bounds(p) then
                p:apply_gravity()
                p:move()
            end
        end,
    },

    -- PlayerAmy_StartFloat: Amy slow-descent float fall (jump_air variant 4).
    ["amy.float_fall"] = {
        on_update = function(p)
            reset_flags(p)
            p:move_shape("standing", "feet")
            p.speed_y_q = 0
            p:set_anim("null_31")
            p.air_action_phase = 1
            p:set_boost(false)
            p.move_state = I.bor(p.move_state, 0x40004)
            p:set_state("amy.float_fall_update")
            p:run_state()
        end,
    },

    -- PlayerAmy_StateFloat: per-frame update for amy.float_fall.
    ["amy.float_fall_update"] = {
        tunables = {
            max_fall_q = 0x7F,
            fall_accel_q = 0x10,
        },
        on_update = function(p)
            if not p:button("jump") then
                p.anim_step = 1
                p.force_anim_restart = true
                p:set_state("shared.airborne_keep_anim")
                return
            end
            air_control(p)
            p.speed_x_q = I.asr(I.mul(p.speed_x_q, 15), 4)
            if p.speed_y_q <= p:tunable("max_fall_q") then
                p.speed_y_q = p.speed_y_q + p:tunable("fall_accel_q")
            end
            if not check_bounds(p) then
                p:move()
                apply_phys_event(p, p:collide_air())
                land_on_object(p)
            end
        end,
    },
}
