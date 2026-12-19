-- Shared player move states (40 states) ported from src/game/sa3/stage/player.c (Step 3C4 Wave 2).
-- Bundle file returning { [move_id] = def, ... }.
-- All integer/Q24.8 math uses sa3.int so CHARMOVES stays byte-identical to vanilla GBA/C.

local I = sa3.int

-- GBA key masks
local DPAD_RIGHT    = 0x0010
local DPAD_LEFT     = 0x0020
local DPAD_UP       = 0x0040
local DPAD_DOWN     = 0x0080
local DPAD_SIDEWAYS = 0x0030
local DPAD_ANY      = 0x00F0

-- Move state flags (constants/move_states.h)
local MS_FACING_LEFT      = 0x00000001
local MS_2                = 0x00000002
local MS_IN_AIR           = 0x00000004
local MS_JUMPING          = 0x00000006
local MS_8                = 0x00000008
local MS_10               = 0x00000010
local MS_COLLIDING_ENT    = 0x00000020
local MS_40               = 0x00000040
local MS_80               = 0x00000080
local MS_DEAD             = 0x00000100
local MS_200              = 0x00000200
local MS_400              = 0x00000400
local MS_800              = 0x00000800
local MS_1000             = 0x00001000
local MS_2000             = 0x00002000
local MS_4000             = 0x00004000
local MS_8000             = 0x00008000
local MS_GRAVITY_SWITCHED = 0x00010000
local MS_GRINDING         = 0x00020000
local MS_40000            = 0x00040000
local MS_80000            = 0x00080000
local MS_200000           = 0x00200000
local MS_TAG_CHARGING     = 0x00400000
local MS_TAG_CHARGED      = 0x00800000
local MS_1000000          = 0x01000000
local MS_2000000          = 0x02000000
local MS_IGNORE_INPUT     = 0x08000000
local MS_10000000         = 0x10000000
local MS_20000000         = 0x20000000

-- ~(20000000 | 2000000 | 1000000 | TAG_CHARGED | 200000 | 80000 | 40000 | GRINDING | 8000 | 4000 | 2000 | 1000 | 400 | 40 | 10 | 8 | JUMPING)
local MS_RESET_MASK = I.bnot(0x23AEF45E)

-- Timing constants
local TAG_ACTION_INPUT_WINDOW    = 30    -- DURATION_FRAMES(0, 0.5)
local TAG_ACTION_CHARGE_DURATION = 60    -- DURATION_FRAMES(0, 1.0)
local COURSE_TIME_LIMIT          = 36000 -- DURATION_FRAMES(10, 0)
local HOMING_NO_TARGET           = 0xFFFFFFFF

local function iabs(x)
    return x < 0 and -x or x
end

local function is_mp_single_pack()
    return sa3.stage.mode == "mp_single_pack"
end

local function is_multiplayer()
    local m = sa3.stage.mode
    return m == "mp_story_coop" or m == "mp_multi_pack" or m == "mp_single_pack"
end

-- PlayerSfx_StopIfOnWater(p, SFX_PLAYER_LOOP_STOP)
local function song_stop_check(p)
    if not is_mp_single_pack() and I.band(p.move_state, MS_1000) ~= 0 then
        p:stop_sound("water_run", "se.water_run")
    end
end

-- Common move-entry flag/field reset (inlined across ground/run/jump/crouch/etc.)
local function reset_move_entry(p)
    song_stop_check(p)
    p.move_state = I.band(p.move_state, MS_RESET_MASK)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- Apply event returned by p:collide_ground() / p:collide_air() (matches PlayerPhys_ApplyEvent)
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

-- PlayerTag_ExecuteTagAction: release the partner's tag action
local function release_tag_action(p)
    local partner = p.partner
    local in_air = I.band(p.move_state, MS_IN_AIR) ~= 0
    p:sound(in_air and "tag_air" or "tag_ground")
    partner.layer = p.layer
    partner.move_state = I.bor(
        I.band(partner.move_state, I.bnot(MS_GRAVITY_SWITCHED)),
        I.band(p.move_state, MS_GRAVITY_SWITCHED)
    )
    p:invoke_tag_action(in_air)
end

-- PlayerTag_CancelChargeBeforeAction: stop tag charging without dropping a completed charge
local function drop_tag_charging(p)
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if I.band(p.move_state, MS_TAG_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGING))
    end
end

-- PlayerTag_AbortCharge: drop both tag charging and an active tag charge
local function drop_tag_charge(p)
    local partner = p.partner
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if I.band(p.move_state, MS_TAG_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGING))
    end
    if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGED))
        partner.x_q = p.x_q
        partner.y_q = p.y_q
        partner.move_state = I.band(partner.move_state, I.bnot(MS_1000000))
    end
end

-- Player_TryStartAirTrick: air trick button dispatch
local function air_trick_check(p)
    if p:can_air_trick() and I.band(p.move_state, MS_IN_AIR) ~= 0 and I.band(p.ability_bits, 0x800000) ~= 0 then
        local mv = p:bound_move("trick")
        local keys = p.keys
        local trick_ev
        if I.band(keys, DPAD_UP) ~= 0 then
            trick_ev = "trick_up"
        elseif I.band(keys, DPAD_DOWN) ~= 0 then
            trick_ev = "trick_down"
        else
            trick_ev = "trick_neutral"
        end
        p:sound("voice.trick")
        p:sound(trick_ev)
        if mv ~= nil then
            p:set_state(mv)
        end
    end
end

-- PlayerTag_HandleChargeInput: tag-action charge / release / air-trick trigger
local function tag_charge_check(p)
    if is_mp_single_pack() then
        return false
    end
    local level = sa3.stage.level
    if level == 1 or level == 11 then
        return false
    end

    if p:button("trick") then
        if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            return true
        end

        if p.tag_delay < TAG_ACTION_INPUT_WINDOW then
            p.tag_delay = p.tag_delay + 1
        else
            if I.band(p.move_state, MS_TAG_CHARGING) == 0 then
                p:sound("tag_charging")
            end
            p.move_state = I.bor(p.move_state, MS_TAG_CHARGING)

            if p.tag_charge == TAG_ACTION_CHARGE_DURATION then
                p:set_boost(false)
                p:tag_effect_advance()

                if I.band(p.move_state, I.bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_IN_AIR then
                    p:set_state("tag.jump_hold")
                else
                    p:set_state("tag.hold_walk")
                end

                p:stop_sound("tag_charging")
                p:sound("tag_charged")
                p.move_state = I.bor(
                    I.band(p.move_state, I.bnot(I.bor(MS_TAG_CHARGING, MS_8, MS_2))),
                    MS_TAG_CHARGED
                )
                p.tag_charge = 0
                return true
            end
        end
    else
        if I.band(p.ability_bits, 0x800000) ~= 0 and p.launched_into_air and p.tag_delay ~= 0 and p.tag_delay < TAG_ACTION_INPUT_WINDOW then
            p.launched_into_air = false
            p.tag_delay = 0
            air_trick_check(p)
        else
            p.tag_delay = 0
            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                local partner = p.partner
                release_tag_action(p)
                local mask = I.bnot(I.bor(MS_TAG_CHARGED, MS_1000000))
                partner.move_state = I.band(partner.move_state, mask)
                p.move_state = I.band(p.move_state, mask)
                p:tag_effect_clear()
                p:stop_sound("tag_charging")
            else
                if p.tag_charge ~= 0 then
                    p:stop_sound("tag_charging")
                end
                p:tag_effect_advance()
                p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGING))
            end
            p.tag_charge = 0
        end
    end

    return false
end

-- Player_EnforceStageBounds: world edges and death pit check
local function bounds_check(p)
    if I.band(p.move_state, MS_DEAD) ~= 0 then
        return true
    end

    local qx = p.x_q
    local qy = p.y_q
    local died = false
    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = I.bor(p.move_state, MS_DEAD)
        if I.band(p.move_state, MS_80) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end

        if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            qy = I.shl(min_y, 8)
        else
            qy = I.shl(max_y, 8) - 1
        end
        p:set_state("shared.death")
        p:run_state()
        died = true
    end

    local prev_x = qx
    local prev_y = qy
    local min_x_q = I.shl(min_x + 12, 8)
    local max_x_q = I.shl(max_x, 8) - 0xB00 - 1
    local min_y_q = I.shl(min_y, 8)
    local max_y_q = I.shl(max_y, 8) - 1

    if qx < min_x_q then
        qx = min_x_q
    elseif qx > max_x_q then
        qx = max_x_q
    end
    if qy < min_y_q then
        qy = min_y_q
    elseif qy > max_y_q then
        qy = max_y_q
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

    return died
end

-- Player_AccelerateOnGround: ground acceleration (dir: 0 = right, 1 = left)
local function ground_accel(p, dir)
    local accel = p.accel_q
    if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        p:set_anim("tag_action_run")
    else
        p:set_anim("run")
    end

    local speed
    if dir == 0 then
        speed = p.ground_speed_q
    else
        speed = I.s16(-p.ground_speed_q)
    end

    local max_speed = p.max_speed_q
    if speed < max_speed then
        speed = I.s16(speed + accel)
        if speed > max_speed then
            speed = I.s16(max_speed)
        end
    else
        p.boost_counter = p.boost_counter + accel
    end

    if dir == 0 then
        p.ground_speed_q = speed
        p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
    else
        p.ground_speed_q = -speed
        p.move_state = I.bor(p.move_state, MS_FACING_LEFT)
    end
end

-- Player_BrakeOnGround: ground braking / skid
local function ground_brake(p)
    local result = nil
    local gs = p.ground_speed_q
    local speed = iabs(gs)
    local next_speed = I.s16(speed - p.decel_q)

    if p:anim_is("brake") then
        result = "brake"
    elseif p:anim_is("brake_sliding") then
        result = "brake_sliding"
    elseif p:anim_is("brake_tag_action") then
        result = "brake_tag_action"
    else
        if next_speed >= 512 then
            if p.state_step > 3 then
                result = "brake_sliding"
            elseif I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                result = "brake_tag_action"
            else
                result = "brake"
            end
            p:sound_continue("skid")
        end
    end

    if next_speed > 0 and next_speed < 512 then
        local facing_left = I.band(p.move_state, MS_FACING_LEFT) ~= 0
        if (gs < 0 and facing_left) or (gs > 0 and not facing_left) then
            if not is_mp_single_pack() and I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                p:set_state("tag.skid_turn_around")
            else
                p:set_state("shared.skid_turn_around")
            end
        end
    end

    if gs < 0 then
        next_speed = -next_speed
    end
    p.ground_speed_q = next_speed

    return result
end

-- Player_ApplyGroundFriction: ground friction when no sideways input is held
local function ground_friction(p)
    local gs = p.ground_speed_q
    local flat = I.band(p.angle + 0x20, 0xC0) == 0
    if gs == 0 and flat then
        return "idle"
    end

    local speed = I.s16(iabs(gs) - p.friction_q)
    if speed < 0 and flat then
        p.ground_speed_q = 0
        p.idle_frames = 360
        return "idle"
    end

    if gs < 0 then
        speed = -speed
    end
    p.ground_speed_q = speed
    return "run"
end

-- Player_StartMovingFromRest: starting movement from zero ground speed
local function ground_start_move(p)
    local accel = p.accel_q
    local facing_left = I.band(p.move_state, MS_FACING_LEFT)
    local right_bit = I.lsr(I.band(p.keys, DPAD_RIGHT), 4)
    if facing_left ~= right_bit then
        if facing_left ~= 0 then
            p.ground_speed_q = p.ground_speed_q - accel
        else
            p.ground_speed_q = p.ground_speed_q + accel
        end
        p:move_shape("standing", "feet")
    else
        if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            p:set_state("tag.skid_turn_around")
        else
            p:set_state("shared.skid_turn_around")
        end
    end
    return "run"
end

-- Player_HandleGroundRunInput: ground acceleration / braking / wall push / anim selection
local function ground_movement(p)
    local anim_slot = nil
    local keys = p.keys

    if p.wall_lock_frames == 0 and I.band(keys, DPAD_SIDEWAYS) ~= 0 then
        local gs = p.ground_speed_q
        if gs > 0 then
            if I.band(keys, DPAD_RIGHT) ~= 0 then
                ground_accel(p, 0)
            else
                anim_slot = ground_brake(p)
            end
        elseif gs < 0 then
            if I.band(keys, DPAD_LEFT) ~= 0 then
                ground_accel(p, 1)
            else
                anim_slot = ground_brake(p)
            end
        else
            anim_slot = ground_start_move(p)
        end
    else
        anim_slot = ground_friction(p)
    end

    if not is_mp_single_pack() then
        if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            if p.state_step > 3 then
                p.ground_speed_q = (I.band(p.move_state, MS_FACING_LEFT) ~= 0) and -0x700 or 0x700
                p.state_step = 3
            end
            if anim_slot == "brake" or anim_slot == "brake_sliding" then
                anim_slot = "brake_tag_action"
            elseif anim_slot == "idle" then
                anim_slot = "tag_action_hold"
            elseif anim_slot == "run" then
                anim_slot = "tag_action_run"
            end
        end

        if anim_slot ~= nil then
            p:set_anim(anim_slot)
        end
    end

    p:collide_walls()

    if not is_mp_single_pack() then
        if I.band(p.move_state, 0x44) == 0x40 and I.band(p.angle + 0x20, 0xC0) == 0 then
            local kp = p.keys_pressed
            local held_side = (I.band(keys, DPAD_RIGHT) ~= 0 and I.band(kp, DPAD_RIGHT) == 0)
                or (I.band(keys, DPAD_LEFT) ~= 0 and I.band(kp, DPAD_LEFT) == 0)
            if held_side then
                if I.band(p.move_state, MS_TAG_CHARGED) == 0 then
                    p:set_anim("push")
                end
            else
                p:set_anim("idle")
            end
        else
            if not p:anim_is("idle")
                and not p:anim_is("brake_sliding")
                and not p:anim_is("brake")
                and not p:anim_is("tag_action_hold")
                and not p:anim_is("ply_014")
                and p.anim_state ~= 15
                and not p:anim_is("brake_tag_action")
            then
                if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_anim("tag_action_run")
                else
                    p:set_anim("run")
                end
            end
        end

        if I.band(p.move_state2, MS_40) ~= 0 then
            p.move_state = I.band(p.move_state, I.bnot(MS_40))
        end
    end
end

-- Player_TryJump: jump button check on ground
local function jump_check(p)
    if p:pressed("jump") then
        local ramp = p:ramp_contact()
        if ramp ~= 2 then
            local ang = p.angle
            if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                ang = I.u8(I.u8(-I.u8(ang + 0x40)) - 0x40)
            end
            if p:clearance(I.u8(ang + 0x80)) > 3 then
                if not is_mp_single_pack() then
                    if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                        if ramp ~= 0 then
                            p.y_q = p.y_q - 0x200
                        end
                        p:set_state("tag.hold_jump")
                    else
                        local ab = p.ability_bits
                        if I.band(ab, 0x40) ~= 0 then
                            if ramp ~= 0 then
                                p.y_q = p.y_q - 0x200
                            end
                            p:set_state("shared.jump")
                        elseif I.band(ab, 6) == 4 and I.band(p.keys, DPAD_DOWN) ~= 0 then
                            p:set_state("amy.leap")
                        else
                            if ramp ~= 0 then
                                p.y_q = p.y_q - 0x200
                            end
                            p:set_state("shared.jump_no_spin")
                        end
                    end
                else
                    if ramp ~= 0 then
                        p.y_q = p.y_q - 0x200
                    end
                    p:set_state("shared.jump")
                end

                if I.band(p.move_state, MS_COLLIDING_ENT) ~= 0 then
                    p.move_state = I.band(p.move_state, I.bnot(MS_COLLIDING_ENT))
                    p:clear_colliding()
                end
                return true
            end
        end
    end
    return false
end

-- Player_ApplyJumpImpulse: apply jump impulse along ground normal
local function apply_jump_impulse(p, impulse)
    impulse = p:scale_jump_impulse(impulse)
    local ang = I.u8(p.angle - 0x40)
    local idx = ang * 4
    p.speed_x_q = p.speed_x_q + I.i(I.mul(impulse, I.cos24_8(idx)))
    p.speed_y_q = p.speed_y_q + I.i(I.mul(impulse, I.sin24_8(idx)))
    p.launched_into_air = false
    p:sound_continue("jump")
    p.anim_done = false
end

-- Player_TryCrouchOrRoll: crouch or spin roll on DPAD_DOWN
local function crouch_or_roll_check(p)
    if I.band(p.keys, DPAD_ANY) == DPAD_DOWN then
        local gs = p.ground_speed_q
        if gs == 0 and I.band(p.angle + 0x20, 0xC0) == 0 and I.band(p.move_state, I.bor(MS_GRINDING, MS_JUMPING)) == 0 then
            p:set_state("shared.crouch")
            return true
        end

        if gs <= -0x80 or gs >= 0x80 then
            if I.band(p.move_state, I.bor(MS_GRINDING, MS_JUMPING)) == 0
                and I.band(p.ability_bits, 6) == 2
                and I.band(p.move_state, MS_TAG_CHARGED) == 0
            then
                p:set_state("shared.spin_roll")
                p:sound("spin")
                return true
            end
        end
    end
    return false
end

-- Player_TryLookUp: look up on DPAD_UP
local function look_up_check(p)
    if I.band(p.keys, DPAD_ANY) == DPAD_UP then
        if p.ground_speed_q == 0 and I.band(p.angle + 0x20, 0xC0) == 0 and I.band(p.move_state, 0x20006) == 0 then
            p:set_state("shared.look_up")
            return true
        end
    end
    return false
end

-- Player_TryCrouchJumpMove: spin dash start from crouch
local function spindash_start_check(p)
    if not p:anim_is("look_down") or not p:pressed("jump") then
        return false
    end

    if not is_mp_single_pack() then
        local bits = I.band(p.ability_bits, 6)
        if bits == 2 then
            p:set_state("shared.spin_dash_charge")
        elseif bits == 4 then
            p:set_state("amy.leap")
        elseif bits == 6 then
            p:set_state("amy.spin_dash_charge")
        else
            return false
        end
    else
        p:set_state("shared.spin_dash_charge")
    end
    return true
end

-- Player_TryGroundAttack: ground attack button check
local function ground_attack_check(p)
    if is_mp_single_pack() then
        return false
    end
    if I.s8(p.angle + 0x40) <= 0 then
        return false
    end
    if not p:pressed("attack") then
        return false
    end

    local mv = p:bound_move("attack_ground")
    if mv == nil then
        return false
    end
    drop_tag_charging(p)
    p:set_state(mv)
    if mv == "shared.cheese_lent_ground" then
        p:command_companion("trick_attack")
    end
    return true
end

-- Player_TryAirAttack: air attack button check
local function air_attack_check(p)
    if p:pressed("attack") then
        local mv = p:bound_move("attack_air")
        if mv == nil then
            return false
        end
        drop_tag_charging(p)
        p:set_state(mv)
        if mv == "shared.cheese_lent_air" then
            p:command_companion("trick_attack")
        end
        return true
    end
    return false
end

-- Player_TryAirJumpAbility: air jump / homing attack button check
local function air_jump_check(p)
    if not p:pressed("jump") then
        return false
    end
    local mv = p:bound_move("jump_air")
    if mv == nil then
        if p:jump_air_cancels_tag() then
            drop_tag_charging(p)
        end
        return false
    end
    drop_tag_charging(p)
    -- Vanilla air_dash and tails.high_fly redirect to homing_attack when a target is locked,
    -- and those three moves execute immediately on the press frame (kVanillaMoves runImmediate).
    -- Note: sonic.air_dash runs immediately in its own on_enter, so do not double-run it.
    if (mv == "sonic.air_dash" or mv == "tails.high_fly") and p.homing_target ~= HOMING_NO_TARGET then
        mv = "shared.homing_attack"
    end
    p:set_state(mv)
    if mv == "tails.high_fly" then
        p:run_state()
    end
    return true
end

-- Player_TryAirAction: combined air attack + air jump dispatcher
local function air_action_check(p)
    if is_mp_single_pack() or I.band(p.move_state, MS_8000) ~= 0 or I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        return false
    end
    if air_attack_check(p) or air_jump_check(p) then
        return true
    end
    return false
end

-- PlayerAnim_TriggerIdleWait: idle waiting animation timer
local function idle_timer_check(p)
    if not is_mp_single_pack() then
        local block_mask = I.bor(MS_IGNORE_INPUT, MS_TAG_CHARGED, MS_GRINDING, MS_40, MS_JUMPING)
        if p.ground_speed_q == 0
            and I.band(p.angle + 0x20, 0xC0) == 0
            and not p:button("trick")
            and I.band(p.move_state, block_mask) == 0
        then
            if p.idle_frames > 0 then
                p.idle_frames = p.idle_frames - 1
            else
                if p.index == 0 then
                    p:set_anim("await_input_a")
                else
                    p:set_anim("await_input_b")
                end
                return true
            end
        else
            p.idle_frames = 360 -- DURATION_FRAMES(0, 6)
        end
    end
    return false
end

-- Player_CheckLedgeBalance: ledge edge-balance detection
local function is_ledge_angle(ang)
    return ang == 0xFF or ang == 1 or ang == 0x7F or ang == 0x81
end

local function edge_balance_check(p)
    if is_mp_single_pack() then
        return
    end
    if iabs(p.ground_speed_q) >= 0x80 then
        return
    end

    local wx = I.i(p.x_q)
    local wy = I.i(p.y_q)
    local layer = p.layer
    local hh = p.half_height
    local hw = p.half_width

    local center_dist = sa3.terrain.probe(wy + hh, wx, layer, 8)
    if center_dist < 9 then
        return
    end

    local dist_l, ang_l, dist_r, ang_r
    if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
        local y = wy - hh
        dist_l, ang_l = sa3.terrain.probe(y, wx - 2 - hw, layer, -8)
        dist_r, ang_r = sa3.terrain.probe(y, wx + 2 + hw, layer, -8)
    else
        local y = wy + hh
        dist_l, ang_l = sa3.terrain.probe(y, wx - 2 - hw, layer, 8)
        dist_r, ang_r = sa3.terrain.probe(y, wx + 2 + hw, layer, 8)
    end

    local facing_left = I.band(p.move_state, MS_FACING_LEFT) ~= 0
    if dist_l > 8 and dist_r == 0 and is_ledge_angle(ang_r) then
        if facing_left then
            p:set_state("shared.edge_balance_forward")
        else
            p:set_state("shared.edge_balance_backward")
        end
    elseif dist_l == 0 and dist_r > 8 and is_ledge_angle(ang_l) then
        if facing_left then
            p:set_state("shared.edge_balance_backward")
        else
            p:set_state("shared.edge_balance_forward")
        end
    end
end

-- Player_SlipOnSteepSlope: slip off steep walls/ceilings when too slow
local function slip_off_check(p)
    if p.wall_lock_frames ~= 0 then
        p.wall_lock_frames = p.wall_lock_frames - 1
    elseif I.band(p.angle + 0x20, 0xC0) ~= 0 then
        if iabs(p.ground_speed_q) < 0x1E0 then
            p:set_state("shared.airborne_keep_anim")
            p.wall_lock_frames = 30
        end
    end
end

-- PlayerFx_UpdateBrakeDust: skid dust particle timer
local function skid_dust_step(p)
    local role = p.role
    if not is_mp_single_pack()
        and (role == 1 or role == 2 or role == 4)
        and (p:anim_is("brake") or p:anim_is("brake_sliding") or p:anim_is("brake_tag_action"))
    then
        local c = I.mod(p.dust_spawn_counter + 1, 16)
        p.dust_spawn_counter = c
        if I.band(c, 3) == 3 then
            p:effect("skid_dust")
        end
    end
end

-- Player_ApplyAirSteering: horizontal steering in air
local function air_steer(p)
    local accel = p.air_accel_q
    local max_speed = p.max_speed_q

    if not p:anim_is("hit") and I.band(p.move_state, MS_8) == 0 then
        local speed = p.speed_x_q
        local keys = p.keys
        if I.band(keys, DPAD_LEFT) ~= 0 then
            if I.band(p.move_state, MS_2000) == 0 then
                p.move_state = I.bor(p.move_state, MS_FACING_LEFT)
            end
            speed = I.s16(speed - accel)
            if speed < -max_speed then
                speed = I.s16(speed + accel)
                if speed > -max_speed then
                    speed = I.s16(-max_speed)
                end
            end
        elseif I.band(keys, DPAD_RIGHT) ~= 0 then
            if I.band(p.move_state, MS_2000) == 0 then
                p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
            end
            speed = I.s16(speed + accel)
            if speed > max_speed then
                speed = I.s16(speed - accel)
                if speed < max_speed then
                    speed = I.s16(max_speed)
                end
            end
        end
        p.speed_x_q = speed
    end
end

-- Player_LevelAirRotation: relax ground angle toward 0 while airborne
local function air_angle_relax(p)
    local ang = I.s8(p.angle)
    if ang < 0 then
        ang = ang + 2
        if ang > 0 then
            ang = 0
        end
    elseif ang > 0 then
        ang = ang - 2
        if ang < 0 then
            ang = 0
        end
    end
    p.angle = ang
end

-- Player_LandOnObjectIfStanding: landed on a colliding object from an air state
local function object_land_check(p)
    if I.band(p.move_state, I.bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_COLLIDING_ENT then
        p:land_event()
        if not is_mp_single_pack() and I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            p:set_state("tag.hold_walk")
        else
            p:set_state("shared.ground")
        end
        p.ground_speed_q = p.speed_x_q
        p.angle = 0
    end
end

-- PlayerAnim_UpdateJumpPhase: airborne spin-jump and tag-jump animation stepping
local function air_anim_step(p)
    local step = p.anim_step
    if p:anim_is("spin_jump_a") or p:anim_is("spin_jump_b") then
        local is_spin2 = p:anim_index_is("spin_jump_a") or p:anim_index_is("spin_jump_b")
        if step == 0 and p.anim_done and is_spin2 then
            p.anim_step = 1
            p.move_state = I.bor(p.move_state, MS_2)
            p:move_shape("curled", "centre")
            return
        end
        if p.speed_y_q <= 0 or step ~= 1 then
            return
        end
        if is_spin2 then
            local dist
            if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                dist = sa3.terrain.probe_far(I.i(p.y_q) - p.half_height, I.i(p.x_q), p.layer, -8)
            else
                dist = sa3.terrain.probe_far(I.i(p.y_q) + p.half_height, I.i(p.x_q), p.layer, 8)
            end
            if dist <= 32 then
                p.anim_step = 2
                return
            end
        end
    elseif p:anim_is("jump_tag_action") and p.speed_y_q > 0 then
        local dist
        if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            dist = sa3.terrain.probe_far(I.i(p.y_q) - p.half_height, I.i(p.x_q), p.layer, -8)
        else
            dist = sa3.terrain.probe_far(I.i(p.y_q) + p.half_height, I.i(p.x_q), p.layer, 8)
        end
        local is_tag2 = p:anim_index_is("jump_tag_action")
        if is_tag2 and step == 0 then
            p.anim_step = 1
            return
        end
        if step == 1 and is_tag2 and p.anim_done then
            p.anim_step = 2
            return
        end
        if dist <= 32 and I.band(p.move_state, MS_TAG_CHARGED) == 0 then
            p:show_slot("landing_tag_action")
            p.anim_step = 0
        end
    end
end

-- Player_UpdateAirMotion: standard airborne movement + collision tail
local function air_physics_step(p)
    air_steer(p)
    if not bounds_check(p) then
        p:apply_gravity()
        p:move()
        air_angle_relax(p)
        apply_phys_event(p, p:collide_air())
        object_land_check(p)
    end
end

-- Player_StartDeathWithLeader: partner death entry (called when leader dies in multiplayer)
local function enter_partner_death(partner)
    reset_move_entry(partner)
    drop_tag_charge(partner)
    partner.move_state = I.band(partner.move_state, 0xEDFFFFFF)
    partner.move_state = I.band(partner.move_state, I.bnot(I.bor(MS_COLLIDING_ENT, MS_FACING_LEFT)))
    partner.move_state = I.bor(partner.move_state, MS_DEAD)
    partner:set_anim("snap")
    partner.items = 0
    partner.items2 = 0
    partner.invincible_frames = 0
    partner.speed_x_q = 0
    partner.speed_y_q = 0

    if sa3.stage.level_timer == (COURSE_TIME_LIMIT - 1) and sa3.stage.disable_time_limit == 0 then
        partner.invulnerable_frames = 600 -- DURATION_FRAMES(0, 10)
    else
        partner.invulnerable_frames = 120 -- DURATION_FRAMES(0, 2)
    end

    partner:set_state("shared.partner_death_update")
    partner:run_state()
end

-- =========================================================================
-- 40 Shared Move States
-- =========================================================================

return {
    -- 1. Player_EnterIdle
    ["shared.ground"] = {
        on_update = function(p)
            reset_move_entry(p)
            p:move_shape("standing", "feet")
            local quad = I.band(p.angle + 0x20, 0xC0)
            if p.ground_speed_q ~= 0 or quad ~= 0 then
                p:set_state("shared.run")
                p:run_state()
                return
            end
            p.idle_frames = 360
            p:set_anim("idle")
            p.grind_rail_id = 0
            p:set_boost(false)
            p:set_state("shared.stand_idle")
            p:run_state()
        end,
    },

    -- 2. PlayerState_Idle
    ["shared.stand_idle"] = {
        on_update = function(p)
            local partner = p.partner
            if I.band(p.move_state, 0x224) ~= 0x200
                and not tag_charge_check(p)
                and not crouch_or_roll_check(p)
                and not look_up_check(p)
                and not ground_attack_check(p)
            then
                edge_balance_check(p)
                ground_movement(p)

                if not jump_check(p) then
                    p:apply_slope()
                    idle_timer_check(p)

                    if not bounds_check(p) then
                        p:ground_to_air_speed()
                        p:move()
                        apply_phys_event(p, p:collide_ground())
                        slip_off_check(p)

                        if not bounds_check(p) then
                            if p.ground_speed_q ~= 0 then
                                p:set_state("shared.run")
                                return
                            end
                        end
                    end
                end
            end
        end,
    },

    -- 3. Player_EnterWalk
    ["shared.run"] = {
        on_update = function(p)
            reset_move_entry(p)
            p:move_shape("standing", "feet")
            p:set_anim("run")
            p.dust_spawn_counter = 0
            p.idle_frames = 0
            p.grind_rail_id = 0
            p:set_state("shared.run_update")
            p:run_state()
        end,
    },

    -- 4. PlayerState_Walk
    ["shared.run_update"] = {
        on_update = function(p)
            local partner = p.partner
            if I.band(p.move_state, I.bor(MS_200, MS_COLLIDING_ENT, MS_IN_AIR)) ~= MS_200
                and not tag_charge_check(p)
                and not crouch_or_roll_check(p)
                and not ground_attack_check(p)
            then
                edge_balance_check(p)
                ground_movement(p)

                if not jump_check(p) then
                    p:apply_slope()

                    if not bounds_check(p) then
                        p:ground_to_air_speed()
                        p:move()
                        apply_phys_event(p, p:collide_ground())
                        slip_off_check(p)
                        skid_dust_step(p)

                        if p.ground_speed_q == 0 and I.band(p.angle + 0x20, 0xC0) == 0 then
                            if p.idle_frames < 10 then
                                p.idle_frames = p.idle_frames + 1
                            else
                                p:set_state("shared.ground")
                                return
                            end
                        else
                            p.idle_frames = 0
                        end
                    end
                end
            end
        end,
    },

    -- 5. Player_EnterSpinJump
    ["shared.jump"] = {
        tunables = {
            impulse_q = 0x4E0,
            underwater_impulse_q = 0x2A0,
        },
        on_update = function(p)
            local keep_roll_lock = (I.band(p.move_state, MS_2) ~= 0) and MS_8 or 0
            reset_move_entry(p)
            p.move_state = I.band(I.bor(p.move_state, MS_JUMPING, keep_roll_lock), I.bnot(MS_COLLIDING_ENT))
            p:move_shape("curled", "centre")

            if iabs(p.speed_x_q) < 0x140 then
                p:set_anim("spin_jump_a")
            else
                p:set_anim("spin_jump_b")
            end

            local imp
            if I.band(p.move_state, MS_80) ~= 0 then
                imp = p:tunable("underwater_impulse_q") or 0x2A0
            else
                imp = p:tunable("impulse_q") or 0x4E0
            end
            apply_jump_impulse(p, imp)
            p:set_state("shared.spin_jump_rise")
            p:run_state()
        end,
    },

    -- 6. Player_EnterUncurledJump
    ["shared.jump_no_spin"] = {
        tunables = {
            impulse_q = 0x4E0,
            underwater_impulse_q = 0x2A0,
        },
        on_update = function(p)
            local keep_roll_lock = (I.band(p.move_state, MS_2) ~= 0) and MS_8 or 0
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, MS_IN_AIR, keep_roll_lock)
            p:move_shape("standing", "feet")
            p:set_anim("jump")

            local imp
            if I.band(p.move_state, MS_80) ~= 0 then
                imp = p:tunable("underwater_impulse_q") or 0x2A0
            else
                imp = p:tunable("impulse_q") or 0x4E0
            end
            apply_jump_impulse(p, imp)
            p:set_state("shared.jump_no_spin_rise")
            p:run_state()
        end,
    },

    -- 7. PlayerState_UncurledJumpRise
    ["shared.jump_no_spin_rise"] = {
        on_update = function(p)
            local cap = -p:jump_release_cap_q(I.band(p.move_state, MS_80) ~= 0)
            if not air_action_check(p) and not tag_charge_check(p) then
                if p.speed_y_q < cap and not p:button("jump") then
                    p.speed_y_q = cap
                    p:set_state("shared.plain_jump_fall")
                elseif p.speed_y_q > 0 then
                    p:set_state("shared.plain_jump_fall")
                end

                if p.anim_step == 0 and p.speed_y_q >= 0 then
                    p.anim_step = 1
                elseif p.anim_step == 1 then
                    if p.anim_done then
                        p.anim_done = false
                        p.anim_step = 2
                    end
                end
                air_physics_step(p)
            end
        end,
    },

    -- 8. Player_StartAirCurl
    ["shared.air_spin"] = {
        sounds = {
            air_spin = "se.air_attack",
        },
        on_update = function(p)
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, MS_JUMPING)
            p:move_shape("curled", "feet")

            if iabs(p.speed_x_q) < 0x140 then
                p:set_anim("spin_jump_a")
            else
                p:set_anim("spin_jump_b")
            end

            p.anim_done = false
            p:sound("air_spin", "se.air_attack")
            p:set_state("shared.spin_jump_rise")
            p:run_state()
        end,
    },

    -- 9. PlayerState_SpinJumpRise
    ["shared.spin_jump_rise"] = {
        on_update = function(p)
            local cap = -p:jump_release_cap_q(I.band(p.move_state, MS_80) ~= 0)
            if not air_action_check(p) and not tag_charge_check(p) then
                if p.speed_y_q < cap and not p:button("jump") then
                    p.speed_y_q = cap
                    p:set_state("shared.spin_jump_fall")
                elseif p.speed_y_q > 0 then
                    p:set_state("shared.spin_jump_fall")
                end
                air_anim_step(p)
                air_physics_step(p)
            end
        end,
    },

    -- 10. PlayerState_SpinJumpAirborne
    ["shared.spin_jump_fall"] = {
        on_update = function(p)
            if not air_action_check(p) and not tag_charge_check(p) then
                air_anim_step(p)
                air_physics_step(p)
            end
        end,
    },

    -- 11. PlayerState_UncurledJumpAirborne
    ["shared.plain_jump_fall"] = {
        on_update = function(p)
            if not air_action_check(p) and not tag_charge_check(p) then
                if p.anim_step == 0 and p.speed_y_q >= 0 then
                    p.anim_step = 1
                elseif p.anim_step == 1 then
                    if p.anim_done then
                        p.anim_done = false
                        p.anim_step = 2
                    end
                end
                air_physics_step(p)
            end
        end,
    },

    -- 12. PlayerState_LaunchUpAirborne
    ["shared.launched_air_update"] = {
        on_update = function(p)
            if not tag_charge_check(p) then
                if p.anim_step == 0 and p.speed_y_q >= 0 then
                    p.anim_step = 1
                elseif p.anim_step == 1 then
                    if p.anim_done then
                        p.anim_done = false
                        p.anim_step = 2
                    end
                end
                air_steer(p)
                if not bounds_check(p) then
                    p:apply_gravity()
                    p:move()
                    air_angle_relax(p)
                    apply_phys_event(p, p:collide_air())
                    object_land_check(p)
                end
            end
        end,
    },

    -- 13. PlayerState_Airborne
    ["shared.airborne_update"] = {
        on_update = function(p)
            if not tag_charge_check(p) then
                air_anim_step(p)
                air_steer(p)
                if not bounds_check(p) then
                    p:apply_gravity()
                    p:move()
                    air_angle_relax(p)
                    apply_phys_event(p, p:collide_air())
                    object_land_check(p)
                end
            end
        end,
    },

    -- 14. PlayerState_AirborneNoTagCharge
    ["shared.airborne_update_no_tag_charge"] = {
        on_update = function(p)
            air_anim_step(p)
            air_steer(p)
            if not bounds_check(p) then
                p:apply_gravity()
                p:move()
                air_angle_relax(p)
                apply_phys_event(p, p:collide_air())
                object_land_check(p)
            end
        end,
    },

    -- 15. PlayerState_AirborneLaunched
    ["shared.launched_airborne_update"] = {
        on_update = function(p)
            if not tag_charge_check(p) then
                air_anim_step(p)
                air_steer(p)
                if not bounds_check(p) then
                    p:apply_gravity()
                    p:move()
                    air_angle_relax(p)
                    apply_phys_event(p, p:collide_air())
                    object_land_check(p)
                end
            end
        end,
    },

    -- 16. Player_EnterFall
    ["shared.airborne_keep_anim"] = {
        on_update = function(p)
            local ms = I.bor(I.band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
            p.move_state = ms
            if I.band(ms, MS_TAG_CHARGED) ~= 0 then
                p:set_state("tag.jump_hold")
                p:run_state()
                return
            end
            p:set_state("shared.airborne_update")
            p:run_state()
        end,
    },

    -- 17. Player_EnterCrouch
    ["shared.crouch"] = {
        tunables = {
            cam_delay_frames = 40,
        },
        on_update = function(p)
            local keep_tag = I.band(p.move_state, MS_TAG_CHARGED)
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, keep_tag)

            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                p:set_anim("tag_action_hold_look_down")
            else
                p:set_anim("look_down")
            end

            p.ground_speed_q = 0
            p.cam_offset_y_q = 0
            p.idle_frames = p:tunable("cam_delay_frames") or 40
            p:set_state("shared.crouch_update")
            p:run_state()
        end,
    },

    -- 18. PlayerState_Crouch
    ["shared.crouch_update"] = {
        on_update = function(p)
            local is_down = p:anim_index_is("look_down")
            local is_tag_down = (not is_down) and p:anim_index_is("tag_action_hold_look_down")

            if spindash_start_check(p) then
                p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGED))
                p.cam_offset_y_q = 0
                return
            end

            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                if not tag_charge_check(p) then
                    p.cam_offset_y_q = 0
                    return
                end
            else
                tag_charge_check(p)
            end

            if I.band(p.move_state, MS_TAG_CHARGED) == 0 then
                p:set_anim("look_down")
                if ground_attack_check(p) then
                    p.cam_offset_y_q = 0
                    return
                end
            else
                p:set_anim("tag_action_hold_look_down")
            end

            local dpad = I.band(p.keys, DPAD_ANY)
            if dpad == 0 then
                if (is_down or is_tag_down) and p.anim_step == 0 then
                    p.anim_step = 1
                    p.anim_done = false
                end
            elseif dpad ~= DPAD_DOWN then
                if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_state("tag.hold_walk")
                else
                    p:set_state("shared.ground")
                end
                p.cam_offset_y_q = 0
            end

            local skip_end_check = false
            if (is_down or is_tag_down) and p.anim_step == 0 then
                if p.idle_frames > 0 then
                    p.idle_frames = p.idle_frames - 1
                elseif I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    if p.cam_offset_y_q > -0x3C0 then
                        p.cam_offset_y_q = p.cam_offset_y_q - 0x20
                    end
                else
                    if p.cam_offset_y_q <= 0x3BF then
                        p.cam_offset_y_q = p.cam_offset_y_q + 0x20
                    end
                end
            elseif is_down or is_tag_down then
                if p.anim_step == 1 then
                    if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                        if p.cam_offset_y_q < 0 then
                            p.cam_offset_y_q = p.cam_offset_y_q + 0x20
                        end
                    else
                        if p.cam_offset_y_q > 0 then
                            p.cam_offset_y_q = p.cam_offset_y_q - 0x20
                        end
                    end
                else
                    skip_end_check = true
                end
            end

            if not skip_end_check and p.anim_step == 1 and p.anim_done then
                if is_down then
                    p:set_state("shared.ground")
                else
                    if not is_tag_down then
                        p:set_state("shared.ground")
                        return
                    end
                    p:set_state("tag.hold_walk")
                end
                p.cam_offset_y_q = 0
            end

            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()

                if jump_check(p) then
                    p.cam_offset_y_q = 0
                else
                    apply_phys_event(p, p:collide_ground())
                    slip_off_check(p)
                    if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                        p.cam_offset_y_q = 0
                    end
                end
            end
        end,
    },

    -- 19. Player_EnterLookUp
    ["shared.look_up"] = {
        tunables = {
            cam_delay_frames = 40,
        },
        on_update = function(p)
            local keep_tag = I.band(p.move_state, MS_TAG_CHARGED)
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, keep_tag)

            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                p:set_anim("tag_action_hold_look_up")
            else
                p:set_anim("look_up")
            end

            p.ground_speed_q = 0
            p.cam_offset_y_q = 0
            p.idle_frames = p:tunable("cam_delay_frames") or 40
            p:set_state("shared.look_up_update")
            p:run_state()
        end,
    },

    -- 20. PlayerState_LookUp
    ["shared.look_up_update"] = {
        on_update = function(p)
            local is_up = p:anim_index_is("look_up")
            local is_tag_up = (not is_up) and p:anim_index_is("tag_action_hold_look_up")

            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                if not tag_charge_check(p) then
                    p.cam_offset_y_q = 0
                    return
                end
            else
                tag_charge_check(p)
            end

            if I.band(p.move_state, MS_TAG_CHARGED) == 0 then
                p:set_anim("look_up")
                if ground_attack_check(p) then
                    p.cam_offset_y_q = 0
                    return
                end
            else
                p:set_anim("tag_action_hold_look_up")
            end

            local dpad = I.band(p.keys, DPAD_ANY)
            if dpad == 0 then
                if (is_up or is_tag_up) and p.anim_step == 0 then
                    p.anim_step = 1
                    p.anim_done = false
                end
            elseif dpad ~= DPAD_UP then
                if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_state("tag.hold_walk")
                else
                    p:set_state("shared.ground")
                end
                p.cam_offset_y_q = 0
            end

            local skip_end_check = false
            if (is_up or is_tag_up) and p.anim_step == 0 then
                if p.idle_frames > 0 then
                    p.idle_frames = p.idle_frames - 1
                elseif I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    if p.cam_offset_y_q < 0x450 then
                        p.cam_offset_y_q = p.cam_offset_y_q + 0x20
                    end
                else
                    if p.cam_offset_y_q > -0x450 then
                        p.cam_offset_y_q = p.cam_offset_y_q - 0x20
                    end
                end
            elseif is_up or is_tag_up then
                if p.anim_step == 1 then
                    if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                        if p.cam_offset_y_q > 0 then
                            p.cam_offset_y_q = p.cam_offset_y_q - 4
                        end
                    else
                        if p.cam_offset_y_q < 0 then
                            p.cam_offset_y_q = p.cam_offset_y_q + 4
                        end
                    end
                else
                    skip_end_check = true
                end
            end

            if not skip_end_check and p.anim_step == 1 and p.anim_done then
                if is_up then
                    p:set_state("shared.ground")
                else
                    if not is_tag_up then
                        p:set_state("shared.ground")
                        return
                    end
                    p:set_state("tag.hold_walk")
                end
                p.cam_offset_y_q = 0
            end

            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()

                if jump_check(p) then
                    p.cam_offset_y_q = 0
                else
                    apply_phys_event(p, p:collide_ground())
                    slip_off_check(p)
                    if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                        p.cam_offset_y_q = 0
                    end
                end
            end
        end,
    },

    -- 21. Player_EnterEdgeBalanceForward
    ["shared.edge_balance_forward"] = {
        on_update = function(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_2000000))
            p:set_anim("edge_forward")
            p.ground_speed_q = 0
            p.angle = 0
            p:set_state("shared.edge_balance_forward_update")
            p:run_state()
        end,
    },

    -- 22. PlayerState_EdgeBalanceForward
    ["shared.edge_balance_forward_update"] = {
        on_update = function(p)
            if not tag_charge_check(p) then
                local keys = p.keys
                local mode
                if I.band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    if I.band(keys, DPAD_SIDEWAYS) ~= 0 then
                        if I.band(keys, DPAD_RIGHT) ~= 0 then
                            p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
                        end
                        mode = 1
                    else
                        mode = 2
                    end
                else
                    if I.band(keys, DPAD_SIDEWAYS) ~= 0 then
                        if I.band(keys, DPAD_LEFT) ~= 0 then
                            p.move_state = I.bor(p.move_state, MS_FACING_LEFT)
                        end
                        mode = 1
                    else
                        mode = 2
                    end
                end

                ground_movement(p)
                if mode == 1 then
                    p:set_state("shared.ground")
                    edge_balance_check(p)
                    if not p:in_state("shared.edge_balance_forward") then
                        return
                    end
                    p:set_state("shared.edge_balance_forward_update")
                else
                    p:set_anim("edge_forward")
                end

                if p:button("trick") and p:anim_is("edge_forward") then
                    p:set_anim("idle")
                end
                p:apply_slope()
                if not bounds_check(p) then
                    p:ground_to_air_speed()
                    p:move()
                    p:collide_walls()
                    if not jump_check(p) then
                        apply_phys_event(p, p:collide_ground())
                        slip_off_check(p)
                    end
                end
            end
        end,
    },

    -- 23. Player_EnterEdgeBalanceBackward
    ["shared.edge_balance_backward"] = {
        on_update = function(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_2000000))
            p:set_anim("edge_backward")
            p.ground_speed_q = 0
            p.angle = 0
            p:set_state("shared.edge_balance_backward_update")
            p:run_state()
        end,
    },

    -- 24. PlayerState_EdgeBalanceBackward
    ["shared.edge_balance_backward_update"] = {
        on_update = function(p)
            if not tag_charge_check(p) then
                local keys = p.keys
                if I.band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    if I.band(keys, DPAD_RIGHT) ~= 0 then
                        p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
                        p:set_state("shared.edge_balance_forward")
                        return
                    end
                elseif I.band(keys, DPAD_LEFT) ~= 0 then
                    p.move_state = I.bor(p.move_state, MS_FACING_LEFT)
                    p:set_state("shared.edge_balance_forward")
                    return
                end

                ground_movement(p)
                p:set_state("shared.ground")
                edge_balance_check(p)

                if p:in_state("shared.edge_balance_backward") then
                    p:set_state("shared.edge_balance_backward_update")
                    if p.ground_speed_q == 0 then
                        p:set_anim("edge_backward")
                    end
                    if p:button("trick") and p:anim_is("edge_backward") then
                        p:set_anim("idle")
                    end
                    p:apply_slope()
                    if not bounds_check(p) then
                        p:ground_to_air_speed()
                        p:move()
                        p:collide_walls()
                        if not jump_check(p) then
                            apply_phys_event(p, p:collide_ground())
                            slip_off_check(p)
                        end
                    end
                end
            end
        end,
    },

    -- 25. Player_EnterSpindash
    ["shared.spin_dash_charge"] = {
        on_update = function(p)
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, MS_10, MS_2)
            p:set_anim("spin_dash")
            p:move_shape("curled", "feet")

            p.spindash_q = p.spindash_initial_q
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.ground_speed_q = 0

            drop_tag_charge(p)
            p:effect("spindash_dust")
            p:sound("spindash_charge")

            p:set_state("shared.spin_dash_charge_update")
            p:run_state()
        end,
    },

    -- 26. PlayerState_Spindash
    ["shared.spin_dash_charge_update"] = {
        on_update = function(p)
            local is_sd_anim = p:anim_index_is("spin_dash")
            if I.band(p.keys, DPAD_DOWN) == 0 then
                p.move_state = I.band(p.move_state, I.bnot(MS_10))
                local lvl = I.asr(p.spindash_q, 8)
                if lvl > 8 then
                    lvl = 8
                end
                local speed = p:spindash_release_q(lvl)
                if I.band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    speed = -speed
                end
                p.ground_speed_q = speed
                p:set_state("shared.spin_roll")
                p:sound("spindash_release")
                return
            end

            local vel = p.spindash_q
            if vel ~= 0 then
                vel = I.s16(vel - I.asr(vel, 5))
                if vel <= 0 then
                    vel = 0
                end
            end
            if p:pressed("jump") then
                vel = I.s16(vel + p.spindash_tap_boost_q)
                -- Matches vanilla GBA quirk: (vel < max) ? max : vel
                local max_q = p.spindash_max_q
                if vel < max_q then
                    vel = max_q
                end
                p.anim_step = 1
                p.force_anim_restart = true
                p:sound("spindash_charge")
            end
            p.spindash_q = vel

            if is_sd_anim and p.anim_step == 1 and p.anim_done then
                p.anim_step = 0
            end

            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_check(p)
                if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- 27. Player_EnterRoll
    ["shared.spin_roll"] = {
        on_update = function(p)
            local ms = p.move_state
            if I.band(ms, 0x24) ~= 0 or I.band(ms, MS_800) == 0 then
                reset_move_entry(p)
                p.move_state = I.bor(p.move_state, MS_2)
                p:move_shape("curled", "feet")
                drop_tag_charge(p)
                p:set_anim("spin_neutral")
                p.anim_done = false
                p.scratch8[1] = 0

                p:set_state("shared.spin_roll_update")
                p:run_state()
            end
        end,
    },

    -- 28. PlayerState_Roll
    ["shared.spin_roll_update"] = {
        on_update = function(p)
            local ms = p.move_state
            if (I.band(ms, I.bor(MS_COLLIDING_ENT, MS_IN_AIR)) ~= 0 or I.band(ms, MS_800) == 0)
                and not tag_charge_check(p)
            then
                local roll_fric = p.roll_friction_q
                local gs = p.ground_speed_q
                if gs > 0 then
                    gs = I.s16(gs - roll_fric)
                elseif gs < 0 then
                    gs = I.s16(gs + roll_fric)
                end
                if I.u16(gs + 0x80 - 1) < (0x100 - 1) then
                    gs = 0
                end
                p.ground_speed_q = gs

                if gs == 0 then
                    p:set_state("shared.ground")
                    p:run_state()
                else
                    p:apply_slope()
                    if not bounds_check(p) then
                        p:ground_to_air_speed()
                        if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                            p:apply_gravity()
                        end
                        p:move()
                        p:collide_walls()

                        if p.scratch8[1] ~= 0 then
                            p.scratch8[1] = p.scratch8[1] - 1
                        elseif jump_check(p) then
                            return
                        end

                        apply_phys_event(p, p:collide_ground())
                        slip_off_check(p)
                    end
                end
            end
        end,
    },

    -- 29. Player_EnterTurnAround
    ["shared.skid_turn_around"] = {
        on_update = function(p)
            p.move_state = I.band(p.move_state, 0xFDFFFFBF)
            if p:anim_is("brake") or p:anim_is("brake_sliding") then
                p:set_anim("ply_013")
            else
                p:set_anim("turn")
            end

            p.anim_done = false
            p.grind_rail_id = 0
            p:set_boost(false)
            p.ground_speed_q = 0
            p.move_state = I.bxor(p.move_state, MS_FACING_LEFT)
            p:set_state("shared.skid_turn_around_update")
            p:run_state()
        end,
    },

    -- 30. PlayerState_TurnAround
    ["shared.skid_turn_around_update"] = {
        on_update = function(p)
            if not crouch_or_roll_check(p) and not look_up_check(p) then
                if tag_charge_check(p) then
                    p:set_state("tag.hold_walk")
                    return
                end
                if not ground_attack_check(p) then
                    if p.anim_done then
                        p:set_state("shared.ground")
                        return
                    end
                    if not bounds_check(p) then
                        p:ground_to_air_speed()
                        p:move()
                        p:collide_walls()
                        if not jump_check(p) then
                            apply_phys_event(p, p:collide_ground())
                            slip_off_check(p)
                        end
                    end
                end
            end
        end,
    },

    -- 31. Player_StartHurtKnockback
    ["shared.hurt_knockback"] = {
        tunables = {
            invulnerable_frames = 120,
            knockback_x_q = 0x180,
            knockback_y_q = -0x300,
        },
        on_update = function(p)
            local kb_x = p:tunable("knockback_x_q") or 0x180
            local kb_y = p:tunable("knockback_y_q") or -0x300

            p.invulnerable_frames = p:tunable("invulnerable_frames") or 120
            drop_tag_charge(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_2000000))
            p:set_boost(false)
            p:stop_sound("fly")
            p:sound("hurt")

            local sx = p.speed_x_q
            if iabs(sx) <= 0x280 then
                if sx > 0xA0 then
                    p.speed_x_q = -kb_x
                elseif sx < -0xA0 then
                    p.speed_x_q = kb_x
                else
                    if I.band(p.move_state, MS_FACING_LEFT) ~= 0 then
                        p.speed_x_q = kb_x
                    else
                        p.speed_x_q = -kb_x
                    end
                end
            else
                if sx >= 0 then
                    p.speed_x_q = kb_x
                else
                    p.speed_x_q = -kb_x
                end
            end
            p:set_anim("hit")
            p.speed_y_q = kb_y

            if I.band(p.move_state, MS_80) ~= 0 then
                p.speed_y_q = I.asr(p.speed_y_q, 1)
                p.speed_x_q = I.asr(p.speed_x_q, 1)
            end

            reset_move_entry(p)

            if (p.has_attack_companion and p.cheese_lent == 0) or (not p.has_attack_companion and p.cheese_lent ~= 0) then
                p:command_companion("hurt")
            end

            p.move_state = I.bor(p.move_state, MS_IN_AIR)
            p.move_state = I.band(p.move_state, I.bnot(I.bor(MS_20000000, MS_IGNORE_INPUT, MS_COLLIDING_ENT, MS_2)))
            p:move_shape("standing", "feet")
            p:set_state("shared.hurt_knockback_update")
            p:run_state()
        end,
    },

    -- 32. PlayerState_HurtKnockback
    ["shared.hurt_knockback_update"] = {
        on_update = function(p)
            if not bounds_check(p) then
                p:apply_gravity()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_air())
                object_land_check(p)
            end
        end,
    },

    -- 33. PlayerDeath_ApplyDeathState
    ["shared.death"] = {
        on_update = function(p)
            if not p:death_event() then
                return
            end
            reset_move_entry(p)
            p.move_state = I.band(p.move_state, I.bnot(I.bor(MS_COLLIDING_ENT, MS_FACING_LEFT, MS_10000000)))
            p.move_state = I.bor(p.move_state, MS_DEAD)
            p:move_shape("standing", "centre")
            p:set_anim("died")
            p.items = 0
            p.items2 = 0
            p.invincible_frames = 0
            p.speed_x_q = 0
            p.speed_y_q = -p:death_impulse_q(I.band(p.move_state, MS_80) ~= 0)
            p.cam_offset_y_q = 0

            if sa3.stage.level_timer == (COURSE_TIME_LIMIT - 1) and sa3.stage.disable_time_limit == 0 then
                p.invulnerable_frames = 600 -- DURATION_FRAMES(0, 10)
            elseif I.band(p.move_state, MS_80) ~= 0 and sa3.stage.mode == "single_player" then
                p.invulnerable_frames = 180 -- DURATION_FRAMES(0, 3)
            else
                p.invulnerable_frames = 120 -- DURATION_FRAMES(0, 2)
            end

            drop_tag_charge(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_2000000))
            p:sound("death")
            p:sound("voice.hurt")

            if is_multiplayer() and p.role == 1 then
                local partner = p.partner
                if I.band(partner.move_state, MS_DEAD) == 0 then
                    enter_partner_death(partner)
                end
                sa3.stage.mp_death_sync()
            end

            p:set_state("shared.death_update")
            p:run_state()
        end,
    },

    -- 34. PlayerState_DeadAwaitRespawn
    ["shared.death_update"] = {
        on_update = function(p)
            p:apply_gravity()
            p:move()
            if p.screen_y > sa3.camera.view_height + 48 then
                p.speed_y_q = 0
            end
            if p.invulnerable_frames > 0 then
                return
            end
            sa3.stage.player_death_done(p)
        end,
    },

    -- 35. PlayerState_DeadWithLeader
    ["shared.partner_death_update"] = {
        on_update = function(p)
            if p.invulnerable_frames > 0 then
                return
            end
            sa3.stage.partner_death_done(p)
        end,
    },

    -- 36. Player_StartHomingAttack
    ["shared.homing_attack"] = (function()
        local function try_launch_homing(p)
            if p.homing_target == HOMING_NO_TARGET then
                return false
            end
            reset_move_entry(p)
            p.move_state = I.bor(p.move_state, 0x8006)
            p.anim_done = false
            p:set_anim("spin_jump_b")
            p:move_shape("curled", "feet")
            local theta = I.band(p.homing_angle, 1023)
            p.speed_x_q = I.asr(I.cos(theta), 4)
            p.speed_y_q = I.asr(I.sin(theta), 4)
            if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.speed_y_q = -p.speed_y_q
            end
            p.idle_frames = p:tunable("duration") or 30
            p:sound("homing_attack", "se.air_dash")
            p:set_boost(true)
            p:set_state("shared.homing_attack_update")
            p:run_state()
            return true
        end
        return {
            tunables = {
                duration = 30,
            },
            sounds = {
                homing_attack = "se.air_dash",
            },
            on_enter = function(p)
                try_launch_homing(p)
            end,
            on_update = function(p)
                if not try_launch_homing(p) then
                    p:set_state("shared.airborne_update")
                end
            end,
        }
    end)(),

    -- 37. PlayerState_HomingAttack
    ["shared.homing_attack_update"] = {
        on_update = function(p)
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 or p.homing_target == HOMING_NO_TARGET then
                p.move_state = I.band(p.move_state, I.bnot(MS_8000))
                p:set_state("airborne_spin_ball")
                p:set_boost(false)
                return
            end

            local theta = I.band(p.homing_angle, 1023)
            p.speed_x_q = I.asr(I.cos(theta), 3)
            p.speed_y_q = I.asr(I.sin(theta), 3)
            if I.band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.speed_y_q = -p.speed_y_q
            end

            air_anim_step(p)
            if not bounds_check(p) then
                p:apply_gravity()
                p:move()
                air_angle_relax(p)
                apply_phys_event(p, p:collide_air())
                object_land_check(p)
            end
        end,
    },

    -- 38. Player_StartHammerAttack (character-bound as "shared.tag_attack")
    ["shared.tag_attack"] = {
        break_tier = 2,
        tunables = {
            sound_delay = 10,
        },
        on_update = function(p)
            reset_move_entry(p)
            drop_tag_charge(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.ground_speed_q = 0
            p.move_state = I.bor(p.move_state, MS_8000)
            p:set_anim("atk_piko_piko")
            p.sfx_timer = p:tunable("sound_delay") or 10
            p:effect("hearts_tag")
            p:set_state("shared.tag_attack_update")
            p:run_state()
        end,
    },

    -- 39. PlayerState_PikoHammerAttack
    ["shared.tag_attack_update"] = {
        break_tier = 2,
        sounds = {
            tag_attack = "se.amy.piko_piko_neutral",
        },
        on_update = function(p)
            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_check(p)

                if p.sfx_timer ~= 0 then
                    p.sfx_timer = p.sfx_timer - 1
                    if p.sfx_timer == 0 then
                        p:sound("tag_attack", "se.amy.piko_piko_neutral")
                    end
                end
                if p.anim_done then
                    p:set_state("shared.ground")
                end
                if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                    p:set_state("airborne_spin_ball")
                end
            end
        end,
    },

    -- 40. PlayerState_CheeseCommandGround
    ["shared.standing_attack_update"] = {
        on_update = function(p)
            ground_friction(p)
            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_check(p)
                if p.anim_done then
                    p:set_state("shared.ground")
                end
                if I.band(p.move_state, MS_IN_AIR) ~= 0 then
                    p:set_state("airborne_spin_ball")
                end
            end
        end,
    },
}
