-- Tag-action states and partner entry moves (Step 3D).
-- Ported from src/game/sa3/stage/player.c (33 tag-action states + 10 partner
-- ground/air entry moves + partner approach + cheese-lent attacks).
-- All arithmetic uses sa3.int so fixed-point Q24.8 behavior stays byte-identical to C.

local I = sa3.int
local Q = I.q
local S16 = I.s16
local U8 = I.u8
local S8 = I.s8
local band = I.band
local bor = I.bor
local bxor = I.bxor
local bnot = I.bnot
local shl = I.shl
local asr = I.asr
local lsr = I.lsr
local qmul = I.qmul

local function iabs(x)
    return (x < 0) and -x or x
end

-- MoveState flags (include/constants/move_states.h)
local MS_FACING_LEFT     = 0x00000001
local MS_2               = 0x00000002
local MS_IN_AIR          = 0x00000004
local MS_JUMPING         = 0x00000006
local MS_8               = 0x00000008
local MS_COLLIDING_ENT   = 0x00000020
local MS_40              = 0x00000040
local MS_80              = 0x00000080
local MS_DEAD            = 0x00000100
local MS_800             = 0x00000800
local MS_1000            = 0x00001000
local MS_2000            = 0x00002000
local MS_8000            = 0x00008000
local MS_GRAVITY_SWITCHED = 0x00010000
local MS_GRINDING        = 0x00020000
local MS_TAG_CHARGING    = 0x00400000
local MS_TAG_CHARGED     = 0x00800000
local MS_1000000         = 0x01000000
local MS_2000000         = 0x02000000
local MS_10000000        = 0x10000000
local MS_20000000        = 0x20000000
local MS_IGNORE_INPUT    = 0x08000000

-- Entry clear mask from Player_ClearTransientState
local MS_ENTRY_KEEP = 0xDC510BA1

-- GBA D-pad bitmasks (include/gba/io_reg.h)
local DPAD_RIGHT    = 0x0010
local DPAD_LEFT     = 0x0020
local DPAD_UP       = 0x0040
local DPAD_DOWN     = 0x0080
local DPAD_SIDEWAYS = 0x0030
local DPAD_ANY      = 0x00F0

local function view_dims()
    local w = (sa3.camera and sa3.camera.view_width) or 240
    local h = (sa3.camera and sa3.camera.view_height) or 160
    return w, h, asr(w, 1), asr(h, 1)
end

-- Tag action timing constants (include/game/parameters/player.h)
local TAG_ACTION_INPUT_WINDOW    = 30
local TAG_ACTION_CHARGE_DURATION = 60

local HOMING_NO_TARGET = 0xFFFFFFFF

-- Per-player start Y for partner hop-to-leader (replaces PlayerActor.qTagJoinStartY).
local hop_start_y = {}

local function is_mp_single_pack()
    return sa3.stage.mode == "mp_single_pack"
end

local function is_single_player()
    local m = sa3.stage.mode
    return m == "single_player" or m == "demo" or m == "credits_demo"
        or m == "time_attack" or m == "boss_time_attack"
end

local function reset_move_entry(p)
    if not is_mp_single_pack() and band(p.move_state, MS_1000) ~= 0 then
        p:stop_sound("water_run", "se.water_run")
    end
    p.move_state = band(p.move_state, MS_ENTRY_KEEP)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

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
    local in_air = band(p.move_state, MS_IN_AIR) ~= 0
    p:sound(in_air and "tag_air" or "tag_ground")
    partner.layer = p.layer
    partner.move_state = bor(
        band(partner.move_state, bnot(MS_GRAVITY_SWITCHED)),
        band(p.move_state, MS_GRAVITY_SWITCHED)
    )
    p:invoke_tag_action(in_air)
end

-- PlayerTag_CancelChargeBeforeAction: stop tag charging without dropping a completed charge
local function drop_tag_charging(p)
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if band(p.move_state, MS_TAG_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = band(p.move_state, bnot(MS_TAG_CHARGING))
    end
end

-- PlayerTag_AbortCharge: drop both tag charging and an active tag charge
local function drop_tag_charge(p)
    local partner = p.partner
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if band(p.move_state, MS_TAG_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = band(p.move_state, bnot(MS_TAG_CHARGING))
    end
    if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        p.move_state = band(p.move_state, bnot(MS_TAG_CHARGED))
        partner.x_q = p.x_q
        partner.y_q = p.y_q
        partner.move_state = band(partner.move_state, bnot(MS_1000000))
    end
end

-- Player_TryStartAirTrick: air trick button dispatch
local function air_trick_check(p)
    if p:can_air_trick() and band(p.move_state, MS_IN_AIR) ~= 0 and band(p.ability_bits, 0x800000) ~= 0 then
        local mv = p:bound_move("trick")
        local keys = p.keys
        local trick_ev
        if band(keys, DPAD_UP) ~= 0 then
            trick_ev = "trick_up"
        elseif band(keys, DPAD_DOWN) ~= 0 then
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
        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            return true
        end

        if p.tag_delay < TAG_ACTION_INPUT_WINDOW then
            p.tag_delay = p.tag_delay + 1
        else
            if band(p.move_state, MS_TAG_CHARGING) == 0 then
                p:sound("tag_charging")
            end
            p.move_state = bor(p.move_state, MS_TAG_CHARGING)

            if p.tag_charge == TAG_ACTION_CHARGE_DURATION then
                p:set_boost(false)
                p:tag_effect_advance()

                if band(p.move_state, bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_IN_AIR then
                    p:set_state("tag.jump_hold")
                else
                    p:set_state("tag.hold_walk")
                end

                p:stop_sound("tag_charging")
                p:sound("tag_charged")
                p.move_state = bor(
                    band(p.move_state, bnot(bor(MS_TAG_CHARGING, MS_8, MS_2))),
                    MS_TAG_CHARGED
                )
                p.tag_charge = 0
                return true
            end
        end
    else
        if band(p.ability_bits, 0x800000) ~= 0 and p.launched_into_air and p.tag_delay ~= 0 and p.tag_delay < TAG_ACTION_INPUT_WINDOW then
            p.launched_into_air = false
            p.tag_delay = 0
            air_trick_check(p)
        else
            p.tag_delay = 0
            if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                local partner = p.partner
                release_tag_action(p)
                local mask = bnot(bor(MS_TAG_CHARGED, MS_1000000))
                partner.move_state = band(partner.move_state, mask)
                p.move_state = band(p.move_state, mask)
                p:tag_effect_clear()
                p:stop_sound("tag_charging")
            else
                if p.tag_charge ~= 0 then
                    p:stop_sound("tag_charging")
                end
                p:tag_effect_advance()
                p.move_state = band(p.move_state, bnot(MS_TAG_CHARGING))
            end
            p.tag_charge = 0
        end
    end

    return false
end

-- PlayerTag_CancelChargeOnSlope: drop tag-action charge on steep ground slopes
local function steep_slope_tag_drop(p)
    if band(p.move_state, MS_TAG_CHARGED) ~= 0 and band(p.angle + 0x20, 0xC0) ~= 0 then
        if p:anim_is("run") or p:anim_is("tag_action_run") then
            p:set_anim("run")
            p:set_state("shared.ground")
        elseif p:anim_is("brake_tag_action") then
            p:set_anim("brake")
            p:set_state("shared.ground")
        elseif p:anim_is("idle") or p:anim_is("tag_action_hold") or p:anim_is("ply_014") then
            p:set_anim("idle")
            p:set_state("shared.ground")
        elseif p:anim_is("jump_tag_action") then
            if band(p.ability_bits, 0x40) ~= 0 then
                p:set_anim("spin_jump_b")
            else
                p:set_anim("jump")
            end
            p:set_state("shared.airborne_keep_anim")
        end
        local partner = p.partner
        local mask = bnot(bor(MS_TAG_CHARGED, MS_1000000))
        partner.move_state = band(partner.move_state, mask)
        p.move_state = band(p.move_state, mask)
    end
    return false
end

-- Player_EnforceStageBounds: world edges and death pit check
local function bounds_check(p)
    if band(p.move_state, MS_DEAD) ~= 0 then
        return true
    end

    local qx = p.x_q
    local qy = p.y_q
    local died = false
    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = bor(p.move_state, MS_DEAD)
        if band(p.move_state, MS_80) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end

        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            qy = shl(min_y, 8)
        else
            qy = shl(max_y, 8) - 1
        end
        p:set_state("shared.death")
        p:run_state()
        died = true
    end

    local prev_x = qx
    local prev_y = qy
    local min_x_q = shl(min_x + 12, 8)
    local max_x_q = shl(max_x, 8) - 0xB00 - 1
    local min_y_q = shl(min_y, 8)
    local max_y_q = shl(max_y, 8) - 1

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

-- Player_AccelerateOnGround: ground acceleration
local function ground_accel(p, dir)
    local accel = p.accel_q
    if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        p:set_anim("tag_action_run")
    else
        p:set_anim("run")
    end

    local speed
    if dir == 0 then
        speed = p.ground_speed_q
    else
        speed = S16(-p.ground_speed_q)
    end

    local max_speed = p.max_speed_q
    if speed < max_speed then
        speed = S16(speed + accel)
        if speed > max_speed then
            speed = S16(max_speed)
        end
    else
        p.boost_counter = p.boost_counter + accel
    end

    if dir == 0 then
        p.ground_speed_q = speed
        p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
    else
        p.ground_speed_q = -speed
        p.move_state = bor(p.move_state, MS_FACING_LEFT)
    end
end

-- Player_BrakeOnGround: ground braking / skid
local function ground_brake(p)
    local result = nil
    local gs = p.ground_speed_q
    local speed = iabs(gs)
    local next_speed = S16(speed - p.decel_q)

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
            elseif band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                result = "brake_tag_action"
            else
                result = "brake"
            end
            p:sound_continue("skid")
        end
    end

    if next_speed > 0 and next_speed < 512 then
        local facing_left = band(p.move_state, MS_FACING_LEFT) ~= 0
        if (gs < 0 and facing_left) or (gs > 0 and not facing_left) then
            if not is_mp_single_pack() and band(p.move_state, MS_TAG_CHARGED) ~= 0 then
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

-- Player_ApplyGroundFriction: ground friction
local function ground_friction(p)
    local gs = p.ground_speed_q
    local flat = band(p.angle + 0x20, 0xC0) == 0
    if gs == 0 and flat then
        return "idle"
    end

    local speed = S16(iabs(gs) - p.friction_q)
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
    local facing_left = band(p.move_state, MS_FACING_LEFT)
    local right_bit = lsr(band(p.keys, DPAD_RIGHT), 4)
    if facing_left ~= right_bit then
        if facing_left ~= 0 then
            p.ground_speed_q = p.ground_speed_q - accel
        else
            p.ground_speed_q = p.ground_speed_q + accel
        end
        p:move_shape("standing", "feet")
    else
        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            p:set_state("tag.skid_turn_around")
        else
            p:set_state("shared.skid_turn_around")
        end
    end
    return "run"
end

-- Player_HandleGroundRunInput: ground movement
local function ground_movement(p)
    local anim_slot = nil
    local keys = p.keys

    if p.wall_lock_frames == 0 and band(keys, DPAD_SIDEWAYS) ~= 0 then
        local gs = p.ground_speed_q
        if gs > 0 then
            if band(keys, DPAD_RIGHT) ~= 0 then
                ground_accel(p, 0)
            else
                anim_slot = ground_brake(p)
            end
        elseif gs < 0 then
            if band(keys, DPAD_LEFT) ~= 0 then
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
        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            if p.state_step > 3 then
                p.ground_speed_q = (band(p.move_state, MS_FACING_LEFT) ~= 0) and -0x700 or 0x700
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
        if band(p.move_state, 0x44) == 0x40 and band(p.angle + 0x20, 0xC0) == 0 then
            local kp = p.keys_pressed
            local held_side = (band(keys, DPAD_RIGHT) ~= 0 and band(kp, DPAD_RIGHT) == 0)
                or (band(keys, DPAD_LEFT) ~= 0 and band(kp, DPAD_LEFT) == 0)
            if held_side then
                if band(p.move_state, MS_TAG_CHARGED) == 0 then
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
                if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_anim("tag_action_run")
                else
                    p:set_anim("run")
                end
            end
        end

        if band(p.move_state2, MS_40) ~= 0 then
            p.move_state = band(p.move_state, bnot(MS_40))
        end
    end
end

-- Player_TryJump: jump button check on ground
local function jump_check(p)
    if p:pressed("jump") then
        local ramp = p:ramp_contact()
        if ramp ~= 2 then
            local ang = p.angle
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                ang = U8(U8(-U8(ang + 0x40)) - 0x40)
            end
            if p:clearance(U8(ang + 0x80)) > 3 then
                if not is_mp_single_pack() then
                    if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                        if ramp ~= 0 then
                            p.y_q = p.y_q - 0x200
                        end
                        p:set_state("tag.hold_jump")
                    else
                        local ab = p.ability_bits
                        if band(ab, 0x40) ~= 0 then
                            if ramp ~= 0 then
                                p.y_q = p.y_q - 0x200
                            end
                            p:set_state("shared.jump")
                        elseif band(ab, 6) == 4 and band(p.keys, DPAD_DOWN) ~= 0 then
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

                if band(p.move_state, MS_COLLIDING_ENT) ~= 0 then
                    p.move_state = band(p.move_state, bnot(MS_COLLIDING_ENT))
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
    local ang = U8(p.angle - 0x40)
    local idx = ang * 4
    p.speed_x_q = p.speed_x_q + I.i(I.mul(impulse, I.cos24_8(idx)))
    p.speed_y_q = p.speed_y_q + I.i(I.mul(impulse, I.sin24_8(idx)))
    p.launched_into_air = false
    p:sound_continue("jump")
    p.anim_done = false
end

-- Player_TryCrouchOrRoll: crouch or spin roll on DPAD_DOWN
local function crouch_or_roll_check(p)
    if band(p.keys, DPAD_ANY) == DPAD_DOWN then
        local gs = p.ground_speed_q
        if gs == 0 and band(p.angle + 0x20, 0xC0) == 0 and band(p.move_state, bor(MS_GRINDING, MS_JUMPING)) == 0 then
            p:set_state("shared.crouch")
            return true
        end

        if gs <= -0x80 or gs >= 0x80 then
            if band(p.move_state, bor(MS_GRINDING, MS_JUMPING)) == 0
                and band(p.ability_bits, 6) == 2
                and band(p.move_state, MS_TAG_CHARGED) == 0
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
    if band(p.keys, DPAD_ANY) == DPAD_UP then
        if p.ground_speed_q == 0 and band(p.angle + 0x20, 0xC0) == 0 and band(p.move_state, 0x20006) == 0 then
            p:set_state("shared.look_up")
            return true
        end
    end
    return false
end

-- Player_TryGroundAttack: ground attack button check
local function ground_attack_check(p)
    if is_mp_single_pack() then
        return false
    end
    if S8(p.angle + 0x40) <= 0 then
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
    if is_mp_single_pack() or band(p.move_state, MS_8000) ~= 0 or band(p.move_state, MS_TAG_CHARGED) ~= 0 then
        return false
    end
    if air_attack_check(p) or air_jump_check(p) then
        return true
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
    if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
        local y = wy - hh
        dist_l, ang_l = sa3.terrain.probe(y, wx - 2 - hw, layer, -8)
        dist_r, ang_r = sa3.terrain.probe(y, wx + 2 + hw, layer, -8)
    else
        local y = wy + hh
        dist_l, ang_l = sa3.terrain.probe(y, wx - 2 - hw, layer, 8)
        dist_r, ang_r = sa3.terrain.probe(y, wx + 2 + hw, layer, 8)
    end

    local facing_left = band(p.move_state, MS_FACING_LEFT) ~= 0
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
    elseif band(p.angle + 0x20, 0xC0) ~= 0 then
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
        if band(c, 3) == 3 then
            p:effect("skid_dust")
        end
    end
end

-- Player_ApplyAirSteering: horizontal steering in air
local function air_steer(p)
    local accel = p.air_accel_q
    local max_speed = p.max_speed_q

    if not p:anim_is("hit") and band(p.move_state, MS_8) == 0 then
        local speed = p.speed_x_q
        local keys = p.keys
        if band(keys, DPAD_LEFT) ~= 0 then
            if band(p.move_state, MS_2000) == 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            end
            speed = S16(speed - accel)
            if speed < -max_speed then
                speed = S16(speed + accel)
                if speed > -max_speed then
                    speed = S16(-max_speed)
                end
            end
        elseif band(keys, DPAD_RIGHT) ~= 0 then
            if band(p.move_state, MS_2000) == 0 then
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end
            speed = S16(speed + accel)
            if speed > max_speed then
                speed = S16(speed - accel)
                if speed < max_speed then
                    speed = S16(max_speed)
                end
            end
        end
        p.speed_x_q = speed
    end
end

-- Player_LevelAirRotation: relax ground angle toward 0 while airborne
local function air_angle_relax(p)
    local ang = S8(p.angle)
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
    if band(p.move_state, bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_COLLIDING_ENT then
        p:land_event()
        if not is_mp_single_pack() and band(p.move_state, MS_TAG_CHARGED) ~= 0 then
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
            p.move_state = bor(p.move_state, MS_2)
            p:move_shape("curled", "centre")
            return
        end
        if p.speed_y_q <= 0 or step ~= 1 then
            return
        end
        if is_spin2 then
            local dist
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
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
        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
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
        if dist <= 32 and band(p.move_state, MS_TAG_CHARGED) == 0 then
            p:show_slot("landing_tag_action")
            p.anim_step = 0
        end
    end
end

-- Standard airborne physics step used by tag-hold jump/fall states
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

-- Player_EnterSpinFall: enter curled airborne spin state
local function enter_curled_airborne(p)
    p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_JUMPING)
    if iabs(p.speed_x_q) < 0x140 then
        p:set_anim("spin_jump_a")
    else
        p:set_anim("spin_jump_b")
    end
    p:move_shape("curled", "centre")
    p:set_state("shared.airborne_update")
    p:run_state()
end

-- PlayerTag_EnterBoostWalk: Sonic tag-boost launch into shared.run_update
local function enter_sonic_tag_run(p, boost_frames)
    if band(p.move_state, MS_IN_AIR) ~= 0 then
        p.angle = 0
    end
    reset_move_entry(p)
    p:move_shape("standing", "feet")
    p.move_state = bor(p.move_state, bor(MS_20000000, MS_2000000))
    p:set_anim("run")
    p.dust_spawn_counter = 0
    p.idle_frames = boost_frames
    p.grind_rail_id = 0
    p:set_state("shared.run_update")
    p:run_state()
end

-- PlayerTag_EnterCreamLinkedGround: Cream ground tag-action entry for one player
local function enter_cream_lent_ground(p)
    p.move_state = band(bor(p.move_state, MS_2000000), bnot(MS_20000000))
    p:move_shape("standing", "feet")
    p.idle_frames = 360
    if p.ground_speed_q ~= 0 then
        p:set_state("tag.cream_cheese_lent_run")
        p:run_state()
    else
        p:set_anim("idle")
        p.idle_frames = 30
        p.grind_rail_id = 0
        p:set_boost(false)
        p:set_state("tag.cream_cheese_lent_idle")
        p:run_state()
    end
end

-- PlayerTag_StartTailsCarryFlight: start Tails flying (partner in Tails air tag action)
local function enter_tails_tag_fly(partner, fly_frames)
    if band(partner.move_state, MS_2) ~= 0 then
        partner.move_state = band(partner.move_state, bnot(MS_2))
        partner:move_shape("standing", "centre")
    end
    partner.move2_s16_1 = fly_frames
    partner.air_action_phase = 1
    partner.speed_y_q = 0
    partner:set_anim("fly")
    partner:set_boost(false)
    partner.move_state = band(bor(partner.move_state, 0x20040004), bnot(MS_8))
    partner:set_state("tails.fly_update")
end

-- Sonic tag action launch (PlayerTag_StartSonicBoostDash) — shared by tag.sonic_ground and tag.sonic_air
local function launch_sonic_tag(p)
    local partner = p.partner
    local spd = Q(p:tunable("boost_speed") or 12)
    local boost_frames = p:tunable("boost_frames") or 30
    p.reserved_99 = 0
    p:set_boost(true)
    if band(p.move_state, MS_FACING_LEFT) ~= 0 then
        partner.move_state = bor(partner.move_state, MS_FACING_LEFT)
        spd = -spd
    else
        partner.move_state = band(partner.move_state, bnot(MS_FACING_LEFT))
    end
    if band(p.move_state, MS_IN_AIR) ~= 0 then
        p.angle = 0
        partner.angle = 0
    end
    partner.move_state = bor(partner.move_state, band(p.move_state, MS_IN_AIR))
    partner.x_q = p.x_q
    partner.y_q = p.y_q
    partner:set_state("tag.sonic_partner_spin_release")
    partner:run_state()
    p.speed_x_q = spd
    p.speed_y_q = 0
    p.ground_speed_q = spd
    enter_sonic_tag_run(p, boost_frames)
    p:sound("speed_booster", "se.speed_booster")
end

-- Cream tag action launch (PlayerTag_StartCreamCheeseShare) — shared by tag.cream_ground and tag.cream_air
local function launch_cream_tag(p)
    local partner = p.partner
    local in_air = band(p.move_state, MS_IN_AIR) ~= 0
    local lend_frames = p:tunable("lend_frames") or 600
    reset_move_entry(p)
    p.move_state = bor(p.move_state, 0x22000000)
    if in_air then
        p.angle = 0
        partner.angle = 0
        if band(p.ability_bits, 0x40) ~= 0 then
            p:set_state("tag.cream_air_boost_spin")
            p:run_state()
        else
            p:set_state("tag.cream_air_boost_jump")
            p:run_state()
        end
        if band(partner.ability_bits, 0x40) ~= 0 then
            partner:set_state("tag.cream_air_boost_spin")
            partner:run_state()
        else
            partner:set_state("tag.cream_air_boost_jump")
            partner:run_state()
        end
        p:sound("jump")
    else
        enter_cream_lent_ground(p)
        enter_cream_lent_ground(partner)
    end
    p.cheese_lent = lend_frames
    partner.cheese_lent = lend_frames
    p:command_companion("tag_hold")
end

-- =========================================================================
-- Tag-Action Moves & Partner Entry Moves
-- =========================================================================

return {
    -- ---------------------------------------------------------------------
    -- 1. Leader Charge / Hold / Skid / Jump States (9 states)
    -- ---------------------------------------------------------------------

    -- Player_EnterTagChargedGround: ground entry while MOVE_FLAG_TAG_ACTION_CHARGED is set
    ["tag.hold_walk"] = {
        on_update = function(p)
            if band(p.move_state, 0x24) ~= 0 or band(p.move_state, MS_800) == 0 then
                reset_move_entry(p)
                p.move_state = bor(p.move_state, MS_TAG_CHARGED)
                p:move_shape("standing", "feet")
                p.dust_spawn_counter = 0

                if p.ground_speed_q ~= 0 then
                    p:set_anim("tag_action_run")
                elseif band(p.move_state, MS_40) ~= 0 then
                    p:set_anim("push")
                    return
                else
                    p:set_anim("tag_action_hold")
                end

                p.grind_rail_id = 0
                p:set_state("tag.hold_walk_update")
                p:run_state()
            end
        end,
    },

    -- PlayerState_TagChargedGround: per-frame ground update while tag action is charged
    ["tag.hold_walk_update"] = {
        on_update = function(p)
            if (band(p.move_state, 0x24) ~= 0 or band(p.move_state, MS_800) == 0)
                and tag_charge_check(p)
                and not steep_slope_tag_drop(p)
                and not crouch_or_roll_check(p)
                and not look_up_check(p)
            then
                ground_movement(p)
                p:apply_slope()
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                if not jump_check(p) then
                    apply_phys_event(p, p:collide_ground())
                    slip_off_check(p)
                    if not bounds_check(p) then
                        skid_dust_step(p)
                    end
                end
            end
        end,
    },

    -- Player_EnterTagChargedJump: jump entry while tag action is charged (replaces kVanillaMoves tag_action_hold_jump)
    ["tag.hold_jump"] = {
        tunables = {
            impulse_q = 0x4E0,
            underwater_impulse_q = 0x2A0,
        },
        on_update = function(p)
            reset_move_entry(p)
            p.move_state = bor(band(p.move_state, bnot(MS_20000000)), bor(MS_TAG_CHARGED, MS_IN_AIR))
            p:set_anim("jump_tag_action")
            local imp
            if band(p.move_state, MS_80) ~= 0 then
                imp = p:tunable("underwater_impulse_q") or 0x2A0
            else
                imp = p:tunable("impulse_q") or 0x4E0
            end
            p:move_shape("standing", "feet")
            apply_jump_impulse(p, imp)
            p:set_state("tag.hold_jump_rise")
            p:run_state()
        end,
    },

    -- PlayerState_TagChargedJumpRise: rising phase of tag.hold_jump
    ["tag.hold_jump_rise"] = {
        on_update = function(p)
            local cap = -p:jump_release_cap_q(band(p.move_state, MS_80) ~= 0)
            if not air_action_check(p) and tag_charge_check(p) then
                if p.speed_y_q < cap and not p:button("jump") then
                    p.speed_y_q = cap
                    p:set_state("tag.charged_jump_fall")
                elseif p.speed_y_q > 0 then
                    p:set_state("tag.charged_jump_fall")
                end
                air_anim_step(p)
                air_physics_step(p)
            end
        end,
    },

    -- PlayerState_TagChargedJumpAirborne: falling phase of tag.hold_jump
    ["tag.charged_jump_fall"] = {
        on_update = function(p)
            if not air_action_check(p) and tag_charge_check(p) then
                air_anim_step(p)
                air_physics_step(p)
            end
        end,
    },

    -- Player_EnterTagChargedTurnAround: skid turnaround while tag action is charged
    ["tag.skid_turn_around"] = {
        on_update = function(p)
            p.move_state = bor(band(p.move_state, 0xFDFFFFBF), MS_TAG_CHARGED)
            p:set_anim("ply_014")
            p.anim_done = false
            p.ground_speed_q = 0
            p.move_state = bxor(p.move_state, MS_FACING_LEFT)
            p:set_state("tag.skid_turn_around_update")
            p:run_state()
        end,
    },

    -- PlayerState_TagChargedTurnAround: per-frame update of tag.skid_turn_around
    ["tag.skid_turn_around_update"] = {
        on_update = function(p)
            if tag_charge_check(p) and not crouch_or_roll_check(p) and not look_up_check(p) then
                if p.anim_done then
                    p:set_state("tag.hold_walk")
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

    -- Player_EnterTagChargedAirborne: airborne entry when tag action finishes charging in mid-air
    ["tag.jump_hold"] = {
        on_update = function(p)
            p.move_state = bor(band(p.move_state, 0xFDFFFFFD), MS_TAG_CHARGED)
            p:set_anim("jump_tag_action")
            p:move_shape("standing", "feet")
            p.anim_done = false
            p:set_state("tag.jump_hold_update")
            p:run_state()
        end,
    },

    -- PlayerState_TagChargedAirborne: per-frame airborne hold while tag action is charged
    ["tag.jump_hold_update"] = {
        on_update = function(p)
            if tag_charge_check(p) then
                air_anim_step(p)
                air_physics_step(p)
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 2. Partner Approach / Hold / Release States (5 states)
    -- ---------------------------------------------------------------------

    -- Player_EnterLaunchUpUncurled: partner / leader release into launched air fall
    ["tag.partner_release_fall"] = {
        on_update = function(p)
            reset_move_entry(p)
            p.move_state = bor(
                band(p.move_state, bnot(bor(MS_10000000, MS_IGNORE_INPUT, MS_8, MS_2))),
                MS_IN_AIR
            )
            p.anim_done = false
            p:set_anim("jump")
            p:set_state("shared.launched_air_update")
            p:run_state()
        end,
    },

    -- PlayerTag_StartPartnerGather: partner summoned toward leader when tag charging begins
    ["tag.partner_approach"] = {
        on_update = function(p)
            local leader = p.partner
            p.move_state = band(p.move_state, 0xFDFFFEFF)
            if band(leader.move_state, MS_1000000) ~= 0 then
                p.move_state = band(p.move_state, bnot(MS_1000000))
                p:set_state("shared.ground")
                return
            end
            p.move_state = bor(band(p.move_state, bnot(MS_40)), MS_1000000)
            p:set_anim("spin_neutral")
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.tag_charge = 0
            p.tag_join_timer = 0
            p.cam_offset_y_q = 0
            p.layer = leader.layer
            p.move_state = bor(
                band(p.move_state, 0xFFFEFFFE),
                band(leader.move_state, 0x10001)
            )

            drop_tag_charge(p)

            local role = p.role
            local sx, sy
            if role == 2 or role == 5 or role == 4 then
                sx = I.i(p.x_q) - sa3.camera.x
                sy = I.i(p.y_q) - sa3.camera.y
            else
                sx = I.i(leader.x_q) - sa3.camera.x
                sy = I.i(leader.y_q) - sa3.camera.y
            end

            p.tag_join_x_q = leader.x_q
            p.tag_join_y_q = leader.y_q

            local vw, vh = view_dims()
            if sx >= -32 and sx <= vw + 32 and sy >= -32 and sy <= vh + 32 then
                hop_start_y[p.index] = p.y_q
                p:set_state("tag.partner_hop_to_leader")
                p:run_state()
            else
                p:set_state("tag.partner_fly_in")
                p:run_state()
            end

            local comp = sa3.stage.companion
            if comp ~= nil and comp.valid then
                local csx = I.i(comp.x_q) - sa3.camera.x
                local csy = I.i(comp.y_q) - sa3.camera.y
                if csx < -32 or csx > vw + 32 or csy < -32 or csy > vh + 32 then
                    local off_px = (vw > 240) and math.max(150, (vw // 2) + 30) or 150
                    comp.x_q = leader.x_q - Q(off_px)
                    comp.y_q = leader.y_q
                end
            end
        end,
    },

    -- PlayerTag_StatePartnerGatherArc: on-screen 30-frame sine-arc hop to leader
    ["tag.partner_hop_to_leader"] = {
        tunables = {
            duration = 30,
            arc_height = 32,
        },
        on_update = function(p)
            local leader = p.partner
            local dur = p:tunable("duration") or 30
            local arc = Q(p:tunable("arc_height") or 32)
            p.layer = leader.layer
            p.move_state = bor(
                band(p.move_state, 0xFFFEFFFE),
                band(leader.move_state, 0x10001)
            )
            if band(leader.move_state, MS_1000000) == 0 then
                p.tag_join_x_q = leader.x_q
                p.tag_join_y_q = leader.y_q
            end
            local tx = p.tag_join_x_q
            local ty = p.tag_join_y_q

            local t = p.tag_join_timer + 1
            p.tag_join_timer = t
            if t <= dur then
                local sy = hop_start_y[p.index] or p.y_q
                local apex = (sy < ty) and (sy - arc) or (ty - arc)
                local sv = I.sin(t * 16)
                local dy
                if t > 15 then
                    dy = asr(sv * (apex - ty), 14)
                    p.y_q = ty + dy
                else
                    dy = asr(sv * (apex - sy), 14)
                    p.y_q = sy + dy
                end
                p.x_q = p.x_q + leader.speed_x_q
                if t < dur then
                    p.x_q = p.x_q + I.div(tx - p.x_q, dur - t)
                end
            else
                p.x_q = leader.x_q
                p.y_q = leader.y_q
                if band(leader.move_state, MS_TAG_CHARGING) == 0 then
                    if band(leader.move_state, MS_TAG_CHARGED) == 0 then
                        p:set_state("shared.ground")
                    else
                        p:set_state("tag.partner_held")
                    end
                end
            end
        end,
    },

    -- PlayerTag_StatePartnerGatherOffscreen: off-screen 30-frame fly-in to leader
    ["tag.partner_fly_in"] = {
        tunables = {
            duration = 30,
            step_x = 5,
        },
        on_update = function(p)
            local leader = p.partner
            local dur = p:tunable("duration") or 30
            local vw, vh, vcx, vcy = view_dims()
            local base_step = p:tunable("step_x") or 5
            local step_x = (vw > 240 and dur > 0) and math.max(Q(base_step), I.div(Q((vw // 2) + 30), dur)) or Q(base_step)
            p.layer = leader.layer
            p.move_state = bor(
                band(p.move_state, bnot(bor(MS_GRAVITY_SWITCHED, MS_FACING_LEFT))),
                band(leader.move_state, bor(MS_GRAVITY_SWITCHED, MS_FACING_LEFT))
            )
            if band(leader.move_state, MS_1000000) == 0 then
                p.tag_join_x_q = leader.x_q
                p.tag_join_y_q = leader.y_q
            end

            local from_left = p.x_q < p.tag_join_x_q
            p.x_q = p.tag_join_x_q
            p.y_q = p.tag_join_y_q

            local t = p.tag_join_timer + 1
            p.tag_join_timer = t
            if t <= dur then
                p.y_q = p.y_q - asr(I.sin(t * 16), 1)
                if from_left then
                    p.x_q = p.x_q - ((dur - t) * step_x)
                else
                    p.x_q = p.x_q + ((dur - t) * step_x)
                end

                local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()
                local lo_x = (vw == 240 and vh == 160) and 0 or Q(min_x)
                local lo_y = (vw == 240 and vh == 160) and 0 or Q(min_y)
                local hi_x = Q(max_x) - 1
                local hi_y = Q(max_y) - 1

                if p.x_q < lo_x then
                    p.x_q = lo_x
                elseif p.x_q > hi_x then
                    p.x_q = hi_x
                end
                if p.y_q < lo_y then
                    p.y_q = lo_y
                elseif p.y_q > hi_y then
                    p.y_q = hi_y
                end
                if p.x_q < 0 then
                    p.x_q = 0
                end

                if p.role == 1 then
                    local cx = I.i(p.x_q) - vcx
                    local cy = I.i(p.y_q) - vcy
                    if vw == 240 and vh == 160 then
                        local cam_hi_x = max_x - (vw + 1)
                        local cam_hi_y = max_y - (vh + 1)
                        if cam_hi_x < 0 then cam_hi_x = 0 end
                        if cam_hi_y < 0 then cam_hi_y = 0 end
                        if cx < 0 then cx = 0 elseif cx > cam_hi_x then cx = cam_hi_x end
                        if cy < 0 then cy = 0 elseif cy > cam_hi_y then cy = cam_hi_y end
                    else
                        if (max_x - min_x) >= vw then
                            local cam_hi_x = math.max(min_x, max_x - (vw + 1))
                            if cx < min_x then cx = min_x elseif cx > cam_hi_x then cx = cam_hi_x end
                        else
                            cx = math.max(0, (min_x + max_x - vw) // 2)
                        end
                        if (max_y - min_y) >= vh then
                            local cam_hi_y = math.max(min_y, max_y - (vh + 1))
                            if cy < min_y then cy = min_y elseif cy > cam_hi_y then cy = cam_hi_y end
                        else
                            cy = math.max(0, max_y - vh)
                        end
                    end
                    sa3.camera.x = cx
                    sa3.camera.y = cy
                end
            else
                if band(leader.move_state, MS_TAG_CHARGING) == 0 then
                    if band(leader.move_state, MS_TAG_CHARGED) == 0 then
                        p:set_state("shared.ground")
                    else
                        p:set_state("tag.partner_held")
                    end
                end
            end
        end,
    },

    -- PlayerTag_StatePartnerReady: partner pinned 10px in front of leader while tag action is charged
    ["tag.partner_held"] = {
        tunables = {
            hold_offset_x = 10,
        },
        on_update = function(p)
            local leader = p.partner
            local off_x = Q(p:tunable("hold_offset_x") or 10)
            p.layer = leader.layer
            p.move_state = bor(
                band(p.move_state, 0xFFFEFFFE),
                band(leader.move_state, 0x10001)
            )
            if band(leader.move_state, MS_FACING_LEFT) ~= 0 then
                p.x_q = leader.x_q - off_x
            else
                p.x_q = leader.x_q + off_x
            end
            p.y_q = leader.y_q
            p.tag_join_timer = p.tag_join_timer + 1

            if band(leader.move_state, MS_2000000) ~= 0 then
                release_tag_action(leader)
                p.move_state = band(p.move_state, bnot(bor(MS_1000000, MS_TAG_CHARGED)))
                p:stop_sound("tag_charging")
                return
            end
            if band(leader.move_state, MS_TAG_CHARGED) == 0 then
                p.x_q = leader.x_q
                p.y_q = leader.y_q
                p:set_state("shared.ground")
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 3. Sonic Partner Tag Action (tag.sonic_ground, tag.sonic_air + 1 state)
    -- ---------------------------------------------------------------------

    ["tag.sonic_ground"] = {
        tunables = {
            boost_speed = 12,
            boost_frames = 30,
        },
        on_enter = launch_sonic_tag,
        on_update = function(p) end,
    },

    ["tag.sonic_air"] = {
        tunables = {
            boost_speed = 12,
            boost_frames = 30,
        },
        on_enter = launch_sonic_tag,
        on_update = function(p) end,
    },

    -- PlayerTag_EnterBoostPartnerSpinDash + PlayerTag_StateBoostPartnerSpinDash: Sonic partner spin-release after boosting leader
    ["tag.sonic_partner_spin_release"] = {
        tunables = {
            hold_frames = 10,
        },
        on_enter = function(p)
            p.move_state = bor(band(p.move_state, bnot(MS_40)), bor(MS_20000000, MS_2))
            p:move_shape("curled", "feet")
            p:set_anim("spin_dash")
            p.ground_speed_q = 0
            p.idle_frames = p:tunable("hold_frames") or 10
        end,
        on_update = function(p)
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 then
                p.move_state = band(p.move_state, bnot(MS_20000000))
                if band(p.move_state, MS_IN_AIR) ~= 0 then
                    enter_curled_airborne(p)
                else
                    p:set_state("shared.ground")
                end
            end
            if not bounds_check(p) then
                p:collide_walls()
                object_land_check(p)
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 4. Cream Partner Tag Action (tag.cream_ground, tag.cream_air + 7 states)
    -- ---------------------------------------------------------------------

    ["tag.cream_ground"] = {
        tunables = {
            lend_frames = 600,
        },
        on_enter = launch_cream_tag,
        on_update = function(p) end,
    },

    ["tag.cream_air"] = {
        tunables = {
            lend_frames = 600,
        },
        on_enter = launch_cream_tag,
        on_update = function(p) end,
    },

    -- PlayerTag_StateCreamTagIdle: Cheese-lent idle wait on ground
    ["tag.cream_cheese_lent_idle"] = {
        on_update = function(p)
            if not tag_charge_check(p)
                and not crouch_or_roll_check(p)
                and not look_up_check(p)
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

                        if p.ground_speed_q ~= 0 then
                            p:set_state("tag.cream_cheese_lent_run")
                            return
                        end

                        p.idle_frames = p.idle_frames - 1
                        if p.idle_frames == 0 then
                            p.move_state = band(p.move_state, 0xDDFFFFFF)
                            p:set_state("shared.ground")
                            p:run_state()
                        end
                    end
                end
            end
        end,
    },

    -- PlayerTag_EnterCreamLinkedRun: Cheese-lent run entry
    ["tag.cream_cheese_lent_run"] = {
        on_update = function(p)
            p.move_state = band(bor(p.move_state, MS_2000000), bnot(MS_20000000))
            p:move_shape("standing", "feet")
            p:set_anim("run")
            p.dust_spawn_counter = 0
            p.grind_rail_id = 0
            p:set_state("tag.cream_cheese_lent_run_update")
            p:run_state()
        end,
    },

    -- PlayerTag_StateCreamTagRun: Cheese-lent run update
    ["tag.cream_cheese_lent_run_update"] = {
        on_update = function(p)
            if not tag_charge_check(p)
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

                        p.idle_frames = p.idle_frames - 1
                        if p.idle_frames == 0 then
                            p.move_state = band(p.move_state, 0xDDFFFFFF)
                            p:set_state("shared.run")
                            p:run_state()
                        end
                    end
                end
            end
        end,
    },

    -- PlayerTag_StartCreamTagSpinJump + PlayerTag_StateCreamTagSpinJump: Cream air boost (spinning characters)
    ["tag.cream_air_boost_spin"] = {
        tunables = {
            impulse_q = 0x4E0,
            underwater_impulse_q = 0x2A0,
            duration = 30,
        },
        on_enter = function(p)
            p.move_state = band(bor(p.move_state, MS_JUMPING), bnot(MS_20000000))
            p:move_shape("curled", "centre")
            if iabs(p.speed_x_q) < 0x140 then
                p:set_anim("spin_jump_a")
            else
                p:set_anim("spin_jump_b")
            end

            local spd
            if band(p.move_state, MS_80) ~= 0 then
                spd = p:tunable("underwater_impulse_q") or 0x2A0
            else
                spd = p:tunable("impulse_q") or 0x4E0
            end
            p.anim_done = false
            p.angle = 0
            p.speed_x_q = p.speed_x_q + qmul(spd, I.cos24_8(0x300))
            p.speed_y_q = p.speed_y_q + qmul(spd, I.sin24_8(0x300))
            p.idle_frames = p:tunable("duration") or 30
        end,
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

                    p.idle_frames = p.idle_frames - 1
                    if p.idle_frames == 0 then
                        p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
                        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                            p:set_state("tag.jump_hold")
                            p:run_state()
                        else
                            p:set_state("shared.airborne_update")
                            p:run_state()
                        end
                    end
                end
            end
        end,
    },

    -- PlayerTag_StartCreamTagJump + PlayerTag_StateCreamTagJump: Cream air boost (non-spinning characters)
    ["tag.cream_air_boost_jump"] = {
        tunables = {
            impulse_q = 0x4E0,
            underwater_impulse_q = 0x2A0,
            duration = 30,
        },
        on_enter = function(p)
            p.move_state = bor(band(p.move_state, bnot(bor(MS_COLLIDING_ENT, MS_20000000))), MS_IN_AIR)
            p:move_shape("standing", "feet")
            p:set_anim("jump")
            local spd
            if band(p.move_state, MS_80) ~= 0 then
                spd = p:tunable("underwater_impulse_q") or 0x2A0
            else
                spd = p:tunable("impulse_q") or 0x4E0
            end
            local ang = U8(p.angle - 0x40)
            p.speed_x_q = p.speed_x_q + qmul(spd, I.cos24_8(ang * 4))
            p.speed_y_q = p.speed_y_q + qmul(spd, I.sin24_8(ang * 4))
            p.anim_done = false
            p.idle_frames = p:tunable("duration") or 30
        end,
        on_update = function(p)
            if not tag_charge_check(p) then
                if p.anim_step == 0 and p.speed_y_q >= 0 then
                    p.anim_step = 1
                elseif p.anim_step == 1 and p.anim_done then
                    p.anim_done = false
                    p.anim_step = 2
                end

                air_steer(p)
                if not bounds_check(p) then
                    p:apply_gravity()
                    p:move()
                    air_angle_relax(p)
                    apply_phys_event(p, p:collide_air())
                    object_land_check(p)

                    p.idle_frames = p.idle_frames - 1
                    if p.idle_frames == 0 then
                        p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
                        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                            p:set_state("tag.jump_hold")
                            p:run_state()
                        else
                            p:set_state("shared.airborne_update")
                            p:run_state()
                        end
                    end
                end
            end
        end,
    },

    -- PlayerTag_StartSharedCheeseAttack: Cheese-lent ground attack (replaces kVanillaMoves shared.cheese_lent_ground)
    ["shared.cheese_lent_ground"] = {
        on_update = function(p)
            reset_move_entry(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            if p.ground_speed_q == 0 then
                p:set_anim("command_cheese")
            else
                p:set_anim("command_cheese_air")
            end
            p:set_state("shared.standing_attack_update")
            p:run_state()
        end,
    },

    -- PlayerTag_StartSharedCheeseAirAttack: Cheese-lent air attack (replaces kVanillaMoves shared.cheese_lent_air)
    ["shared.cheese_lent_air"] = {
        on_update = function(p)
            reset_move_entry(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, MS_IN_AIR)
            p:set_anim("command_cheese_air_2")
            p:set_state("shared.airborne_keep_anim")
            p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
            if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                p:set_state("tag.jump_hold")
                p:run_state()
            else
                p:set_state("shared.airborne_update")
                p:run_state()
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 5. Tails Partner Tag Action (tag.tails_ground, tag.tails_air + 4 states)
    -- ---------------------------------------------------------------------

    -- PlayerTag_ReleaseWithTailsOnGround: Tails ground tag action (piggyback toss)
    ["tag.tails_ground"] = {
        on_enter = function(p)
            local partner = p.partner
            partner:stop_sound("fly", "se.tails.flying")
            partner:set_anim("null_85")
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                partner.move_state = bor(partner.move_state, MS_FACING_LEFT)
            else
                partner.move_state = band(partner.move_state, bnot(MS_FACING_LEFT))
            end
            partner:set_state("tag.tails_partner_toss_ground")
            partner:run_state()
            p:set_state("tag.tails_piggyback_launch")
            p:run_state()
            partner.x_q = p.x_q
            partner.y_q = p.y_q
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_StartTailsFlyCarry: Tails air tag action (hang under flying partner)
    ["tag.tails_air"] = {
        tunables = {
            hang_offset_y = 32,
            fly_frames = 390,
        },
        on_enter = function(p)
            local partner = p.partner
            local off_y = Q(p:tunable("hang_offset_y") or 32)
            local fly_frames = p:tunable("fly_frames") or 390
            local saved_y = p.y_q
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.y_q = p.y_q - off_y
            else
                p.y_q = p.y_q + off_y
            end
            p.angle = 0
            partner.angle = 0
            local sdir = (band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0) and 2 or 3
            local dist, _, _, ev = p:sensor(sdir)
            apply_phys_event(p, ev)
            p.y_q = saved_y

            if dist < 0 then
                drop_tag_charge(p)
                p:move_shape("standing", "centre")
                p:set_anim("fall")
                if p.speed_y_q < 0 then
                    p.speed_y_q = 0
                end
                p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
                if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_state("tag.jump_hold")
                    p:run_state()
                else
                    p:set_state("shared.airborne_update")
                    p:run_state()
                end

                partner.x_q = p.x_q
                partner.y_q = p.y_q
                drop_tag_charge(partner)
                partner:move_shape("standing", "centre")
                partner:set_anim("fall")
                if partner.speed_y_q < 0 then
                    partner.speed_y_q = 0
                end
                partner.move_state = bor(band(partner.move_state, 0xDDFFFFBF), MS_IN_AIR)
                if band(partner.move_state, MS_TAG_CHARGED) ~= 0 then
                    partner:set_state("tag.jump_hold")
                    partner:run_state()
                else
                    partner:set_state("shared.airborne_update")
                    partner:run_state()
                end
            else
                local ms = bor(partner.move_state, 0x22000004)
                if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    partner.move_state = bor(ms, MS_FACING_LEFT)
                else
                    partner.move_state = band(ms, bnot(MS_FACING_LEFT))
                end
                partner.x_q = p.x_q
                partner.y_q = p.y_q
                enter_tails_tag_fly(partner, fly_frames)
                p:set_state("tag.tails_hang_carried")
                p:run_state()
            end
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_EnterCarriedByTails + PlayerTag_StateCarriedByTails: leader hanging below flying Tails
    ["tag.tails_hang_carried"] = {
        tunables = {
            hang_offset_y = 32,
        },
        on_enter = function(p)
            p.move_state = bor(band(p.move_state, bnot(MS_40)), 0x22000004)
            p:set_anim("hanging")
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.angle = 0
            p:move_shape("standing", "centre")
            p.partner:sound("fly", "se.tails.flying")
        end,
        on_update = function(p)
            local partner = p.partner
            local off_y = Q(p:tunable("hang_offset_y") or 32)
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.y_q = p.y_q - off_y
            else
                p.y_q = p.y_q + off_y
            end

            if band(partner.move_state, MS_FACING_LEFT) ~= 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            else
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end

            p.move_state = bor(
                band(p.move_state, bnot(MS_GRAVITY_SWITCHED)),
                band(partner.move_state, MS_GRAVITY_SWITCHED)
            )
            if bounds_check(p) then
                return
            end

            if p.collide_air_all ~= nil then
                apply_phys_event(p, p:collide_air_all())
            else
                apply_phys_event(p, p:collide_air())
            end

            if not p:anim_is("hanging") or not p:in_state("tag.tails_hang_carried") then
                partner.move_state = band(partner.move_state, bnot(MS_2000000))
                p:run_state()
                return
            end
            object_land_check(p)
            if not p:anim_is("hanging") or not p:in_state("tag.tails_hang_carried") then
                partner.move_state = band(partner.move_state, bnot(MS_2000000))
                p:run_state()
                return
            end

            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.y_q = p.y_q + off_y
            else
                p.y_q = p.y_q - off_y
            end

            local still_flying = false
            if is_single_player() or p.role == 2 or partner.role == 2 then
                still_flying = partner:anim_is("fly")
                    or partner:anim_is("fly_turn")
                    or partner:anim_is("fly_exhausted")
            else
                still_flying = partner:anim_index_is("spin_neutral")
                    or partner:anim_index_is("fly")
                    or partner:anim_index_is("fly_turn")
                    or partner:anim_index_is("fly_exhausted")
            end

            if not still_flying then
                p.speed_x_q = 0
                partner.move_state = band(partner.move_state, bnot(MS_2000000))
                p:move_shape("standing", "centre")
                p:set_anim("fall")
                p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
                if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_state("tag.jump_hold")
                    p:run_state()
                    return
                end
                p:set_state("shared.airborne_update")
                p:run_state()
            end
        end,
    },

    -- PlayerTag_StartTailsPiggybackLaunch + PlayerTag_StateTailsPiggybackLaunch: leader waiting on Tails' shoulders then launched upward
    ["tag.tails_piggyback_launch"] = {
        tunables = {
            launch_speed_x = 2,
            launch_speed_y = -11,
            launch_offset = 5,
        },
        on_enter = function(p)
            reset_move_entry(p)
            p.move_state = bor(p.move_state, 0x22000000)
            p:set_anim("piggy_back")
            p.anim_done = false
            p.ground_speed_q = 0
        end,
        on_update = function(p)
            local partner = p.partner
            p.move_state = bor(
                band(p.move_state, bnot(MS_GRAVITY_SWITCHED)),
                band(partner.move_state, MS_GRAVITY_SWITCHED)
            )
            if p.anim_done then
                local vx = Q(p:tunable("launch_speed_x") or 2)
                local vy = Q(p:tunable("launch_speed_y") or -11)
                local off = Q(p:tunable("launch_offset") or 5)
                -- X_FLIP is set when facing right (MS_FACING_LEFT == 0)
                if band(p.move_state, MS_FACING_LEFT) == 0 then
                    p.speed_x_q = vx
                    p.x_q = p.x_q + off
                    p.speed_y_q = vy
                else
                    p.speed_x_q = -vx
                    p.x_q = p.x_q - off
                    p.speed_y_q = vy
                end

                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + off
                else
                    p.y_q = p.y_q - off
                end

                p.move_state = bor(p.move_state, MS_IN_AIR)
                p:set_state("tag.tails_toss_airborne")
                p.anim_step = p.anim_step + 1
                p:sound("jump")
            end
            p:collide_walls()
        end,
    },

    -- PlayerTag_StatePiggyBackLeap: airborne rise/fall after Tails ground piggyback toss
    ["tag.tails_toss_airborne"] = {
        on_update = function(p)
            if p.speed_y_q >= 0 and p.anim_step == 1 then
                p.anim_step = p.anim_step + 1
            end
            if p.anim_done and p.anim_step == 2 then
                p.anim_step = p.anim_step + 1
                p:set_state("shared.airborne_update")
            end
            air_anim_step(p)
            air_physics_step(p)
        end,
    },

    -- PlayerTag_StartTailsPiggybackLift + PlayerTag_StateTailsPiggyBackBase: Tails partner toss animation on ground
    ["tag.tails_partner_toss_ground"] = {
        on_enter = function(p)
            local leader = p.partner
            reset_move_entry(p)
            p.move_state = bor(band(bor(p.move_state, MS_20000000), bnot(MS_FACING_LEFT)), band(leader.move_state, MS_FACING_LEFT))
            p:set_anim("null_85")
            p.anim_done = false
            p.ground_speed_q = 0
        end,
        on_update = function(p)
            if p.anim_done then
                if p.anim_step == 1 then
                    p:set_state("shared.ground")
                else
                    p.anim_step = p.anim_step + 1
                end
            end
            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_check(p)
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 6. Knuckles Partner Tag Action (tag.knuckles_ground, tag.knuckles_air + 4 states)
    -- ---------------------------------------------------------------------

    -- PlayerTag_ReleaseWithKnucklesOnGround: Knuckles ground tag action (leader throws Knuckles)
    ["tag.knuckles_ground"] = {
        on_enter = function(p)
            local partner = p.partner
            partner.move_state = bor(partner.move_state, 0x22000000)
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                partner.move_state = bor(partner.move_state, MS_FACING_LEFT)
            else
                partner.move_state = band(partner.move_state, bnot(MS_FACING_LEFT))
            end
            partner:set_state("tag.knuckles_thrown_windup")
            partner:run_state()
            p:set_state("tag.knuckles_throw_partner")
            p:run_state()
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_StartKnucklesGlideCarry: Knuckles air tag action (leader rides gliding Knuckles)
    ["tag.knuckles_air"] = {
        tunables = {
            glide_start_vy = -2,
        },
        on_enter = function(p)
            local partner = p.partner
            local start_vy = Q(p:tunable("glide_start_vy") or -2)
            p.angle = 0
            partner.angle = 0
            p:set_state("tag.knuckles_ride_glide")
            partner.move_state = bor(partner.move_state, 0x22000000)
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                partner.move_state = bor(partner.move_state, MS_FACING_LEFT)
            else
                partner.move_state = band(partner.move_state, bnot(MS_FACING_LEFT))
            end
            partner.x_q = p.x_q
            partner.y_q = p.y_q
            partner.speed_y_q = start_vy
            partner:set_anim("glide")
            partner:set_state("knuckles.glide")
            partner:run_state()
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_StartKnucklesThrow + PlayerTag_StateKnucklesThrow: leader throwing Knuckles partner
    ["tag.knuckles_throw_partner"] = {
        tunables = {
            windup_frames = 20,
            throw_speed_x = 7,
            throw_speed_y = -2,
        },
        on_enter = function(p)
            reset_move_entry(p)
            p.move_state = bor(p.move_state, 0x22000000)
            if p:has_slot("throw") then
                p:set_anim("throw")
            end
            p.idle_frames = p:tunable("windup_frames") or 20
            p.ground_speed_q = 0
            p.anim_done = false
        end,
        on_update = function(p)
            local partner = p.partner
            if p.idle_frames > 0 then
                p.idle_frames = p.idle_frames - 1
                partner.x_q = p.x_q
                partner.y_q = p.y_q
            elseif p.idle_frames == 0 then
                p.idle_frames = -1
                local tx = Q(p:tunable("throw_speed_x") or 7)
                local ty = Q(p:tunable("throw_speed_y") or -2)
                if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    partner.speed_x_q = -tx
                else
                    partner.speed_x_q = tx
                end
                partner.speed_y_q = ty
                partner.idle_frames = 0
                p:sound("tag_throw", "se.tag_action_spin")
            end

            if p.anim_done then
                p.move_state = band(p.move_state, 0xDDFFFFFF)
                p:set_state("shared.ground")
            end

            p:apply_slope()
            if not bounds_check(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_check(p)
            end
        end,
    },

    -- PlayerTag_EnterCarriedByKnuckles + PlayerTag_StateCarriedByKnuckles: leader riding atop gliding Knuckles
    ["tag.knuckles_ride_glide"] = {
        on_enter = function(p)
            local carry_slot = p:ability_slot("partner_carry_1")
            p.move_state = bor(band(p.move_state, bnot(MS_40)), 0x22000000)
            if carry_slot ~= nil then
                p:set_anim(carry_slot)
            end
            p.ground_speed_q = 0
        end,
        on_update = function(p)
            local partner = p.partner
            if band(partner.move_state, MS_FACING_LEFT) ~= 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            else
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end

            p.move_state = bor(
                band(p.move_state, bnot(MS_GRAVITY_SWITCHED)),
                band(partner.move_state, MS_GRAVITY_SWITCHED)
            )

            local is_turning
            if is_single_player() then
                is_turning = partner:anim_is("glide_turn")
            else
                is_turning = partner:anim_index_is("glide_turn")
            end

            if is_turning then
                local hold_slot = p:ability_slot("tag_carry_hold")
                if hold_slot ~= nil then
                    p:set_anim(hold_slot)
                    p:show_slot(hold_slot)
                end
                p.anim_step = partner.anim_step
            else
                local start_slot = p:ability_slot("tag_carry_start")
                if start_slot ~= nil then
                    p:set_anim(start_slot)
                end
            end

            local ended = false
            if is_single_player() or p.role == 2 or partner.role == 2 then
                if not partner:anim_is("glide") and not partner:anim_is("glide_turn") then
                    ended = true
                end
            else
                if not partner:anim_index_is("glide") and not partner:anim_index_is("glide_turn") and not partner:anim_index_is("spin_neutral") then
                    ended = true
                end
            end

            if ended then
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + 0x900
                else
                    p.y_q = p.y_q - 0x900
                end
                p.speed_x_q = 0
                p.speed_y_q = 0
                partner.move_state = band(partner.move_state, bnot(MS_2000000))
                p:move_shape("standing", "centre")
                p:set_anim("fall")
                p.move_state = bor(band(p.move_state, 0xDDFFFFBF), MS_IN_AIR)
                if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                    p:set_state("tag.jump_hold")
                    p:run_state()
                    return
                end
                p:set_state("shared.airborne_update")
                p:run_state()
                return
            end

            local sdist = p:sensor_raw(3)
            if sdist < 0 then
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + 0x900
                else
                    p.y_q = p.y_q - 0x900
                end
                if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    p.x_q = p.x_q + 0x1000
                else
                    p.x_q = p.x_q - 0x1000
                end
            end
            apply_phys_event(p, p:collide_air())
            object_land_check(p)
            bounds_check(p)
        end,
    },

    -- PlayerTag_StartKnucklesSpinCharge + PlayerTag_StateKnucklesSpinCharge: Knuckles being wound up for tag throw (break_tier 3)
    ["tag.knuckles_thrown_windup"] = {
        break_tier = 3,
        tunables = {
            windup_frames = 20,
            throw_speed_x = 7,
            throw_speed_y = -2,
        },
        on_enter = function(p)
            reset_move_entry(p)
            p.anim_done = false
            p:move_shape("curled", "feet")
            p.move_state = bor(p.move_state, 0x20008004)
            p:set_anim("outlier_spin")
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.idle_frames = p:tunable("windup_frames") or 20
        end,
        on_update = function(p)
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 then
                local leader = p.partner
                local tx = Q(p:tunable("throw_speed_x") or 7)
                local ty = Q(p:tunable("throw_speed_y") or -2)
                if band(leader.move_state, MS_FACING_LEFT) ~= 0 then
                    p.speed_x_q = -tx
                else
                    p.speed_x_q = tx
                end
                p.speed_y_q = ty
                p.move_state = bor(p.move_state, MS_IN_AIR)
                p:set_anim("spin_jump_b")
                p:show_slot("spin_jump_a")
                p.anim_step = 1
                p:set_state("tag.knuckles_thrown_flight")
            end
        end,
    },

    -- PlayerTag_StateKnucklesLaunched: Knuckles flying as a heavy projectile after tag throw (break_tier 3)
    ["tag.knuckles_thrown_flight"] = {
        break_tier = 3,
        on_update = function(p)
            if not bounds_check(p) then
                p:apply_gravity()
                p:move()
                air_angle_relax(p)
                apply_phys_event(p, p:collide_air())
                object_land_check(p)
                if p.anim_step ~= 1 then
                    p.anim_step = 1
                end
                if band(p.move_state, MS_IN_AIR) == 0 or not p:in_state("tag.knuckles_thrown_flight") then
                    p.move_state = band(p.move_state, 0xDDFFFFFF)
                    p:set_state("shared.spin_roll")
                end
            end
        end,
    },

    -- ---------------------------------------------------------------------
    -- 7. Amy Partner Tag Action (tag.amy_ground, tag.amy_air + 6 states)
    -- ---------------------------------------------------------------------

    -- PlayerTag_ReleaseWithAmy (ground branch): Amy ground hammer launch
    ["tag.amy_ground"] = {
        on_enter = function(p)
            local partner = p.partner
            partner:set_anim("atk_piko_piko")
            p:set_state("tag.amy_hammer_launch_ground")
            p:run_state()
            partner:set_state("tag.amy_partner_hammer_ground")
            partner:run_state()
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_ReleaseWithAmy (air branch): Amy air hammer launch
    ["tag.amy_air"] = {
        on_enter = function(p)
            local partner = p.partner
            partner:set_anim("null_86")
            p.angle = 0
            partner.angle = 0
            p:set_state("tag.amy_hammer_launch_air")
            p:run_state()
            partner:set_state("tag.amy_partner_hammer_air")
            partner:run_state()
        end,
        on_update = function(p) end,
    },

    -- PlayerTag_EnterAmyHammerLaunchGround + PlayerTag_StateAmyHammerLaunchHold: leader waiting for Amy's ground hammer hit
    ["tag.amy_hammer_launch_ground"] = {
        tunables = {
            windup_frames = 10,
            low_ceiling_vy = -6,
        },
        on_enter = function(p)
            p.move_state = bor(p.move_state, 0x22000000)
            p:set_anim("spin_neutral")
            p.anim_done = false
            p.idle_frames = p:tunable("windup_frames") or 10
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
        end,
        on_update = function(p)
            local partner = p.partner
            p.move_state = bor(
                band(p.move_state, bnot(MS_GRAVITY_SWITCHED)),
                band(partner.move_state, MS_GRAVITY_SWITCHED)
            )
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 then
                p.move_state = bor(p.move_state, MS_IN_AIR)
                local blocked = false
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    local dist = sa3.terrain.probe_far(I.i(p.y_q), I.i(p.x_q), p.layer, 8)
                    if dist < 40 then
                        blocked = true
                    end
                else
                    local dist = sa3.terrain.probe_far(I.i(p.y_q), I.i(p.x_q), p.layer, -8)
                    if dist <= 39 then
                        blocked = true
                    end
                end

                if blocked then
                    p.speed_y_q = Q(p:tunable("low_ceiling_vy") or -6)
                    p:set_state("tag.partner_release_fall")
                else
                    p:set_anim("upper_spin")
                    p:move_shape("standing", "feet")
                    p:set_state("tag.amy_hammer_launch_ground_rise")
                end
                partner:sound("hammer_neutral", "se.amy.piko_piko_neutral")
            end
            if not bounds_check(p) then
                p:collide_walls()
                slip_off_check(p)
            end
        end,
    },

    -- PlayerTag_StateAmyHammerLaunchRise: leader rising after Amy's ground hammer launch
    ["tag.amy_hammer_launch_ground_rise"] = {
        tunables = {
            step_vy = -4,
            final_vy = -10,
        },
        on_update = function(p)
            local step_vy = Q(p:tunable("step_vy") or -4)
            local final_vy = Q(p:tunable("final_vy") or -10)
            local finish_spin = false
            if p.anim_done then
                if p.anim_step == 0 then
                    p.anim_step = 1
                    if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                        p.y_q = p.y_q + Q(1)
                    else
                        p.y_q = p.y_q - Q(1)
                    end
                    p.speed_y_q = step_vy
                else
                    finish_spin = true
                end
                p.anim_done = false
            end

            if finish_spin then
                p.idle_frames = -1
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + Q(1)
                else
                    p.y_q = p.y_q - Q(1)
                end
                p.speed_y_q = step_vy
                p:set_anim("spin_jump_a")
            else
                if p.idle_frames == -1 then
                    p.idle_frames = -2
                    p.speed_x_q = 0
                    p.speed_y_q = final_vy
                elseif p.idle_frames == -2 then
                    p:set_state("tag.partner_release_fall")
                    p.move_state = bor(p.move_state, MS_IN_AIR)
                end
            end

            if not bounds_check(p) then
                p:move()
                p:collide_walls()
                slip_off_check(p)
            end
        end,
    },

    -- PlayerTag_StartAmyHammerLaunchAir + PlayerTag_StateAmyHammerLaunchAirHold: leader waiting for Amy's air hammer hit
    ["tag.amy_hammer_launch_air"] = {
        tunables = {
            windup_frames = 15,
            low_ceiling_vy = -6,
        },
        on_enter = function(p)
            reset_move_entry(p)
            p.move_state = bor(p.move_state, 0x22000004)
            p:set_anim("spin_neutral")
            p.anim_done = false
            p.idle_frames = p:tunable("windup_frames") or 15
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
        end,
        on_update = function(p)
            local partner = p.partner
            p.move_state = bor(
                band(p.move_state, bnot(MS_GRAVITY_SWITCHED)),
                band(partner.move_state, MS_GRAVITY_SWITCHED)
            )
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 then
                p.move_state = bor(p.move_state, MS_IN_AIR)
                local blocked = false
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    local dist = sa3.terrain.probe_far(I.i(p.y_q), I.i(p.x_q), p.layer, 8)
                    if dist < 40 then
                        blocked = true
                    end
                else
                    local dist = sa3.terrain.probe_far(I.i(p.y_q), I.i(p.x_q), p.layer, -8)
                    if dist <= 39 then
                        blocked = true
                    end
                end

                if blocked then
                    p.speed_y_q = Q(p:tunable("low_ceiling_vy") or -6)
                    enter_curled_airborne(p)
                else
                    p:set_anim("upper_spin")
                    p:move_shape("standing", "feet")
                    p:set_state("tag.amy_hammer_launch_air_rise")
                end
                partner:sound("hammer_neutral", "se.amy.piko_piko_neutral")
            end

            if not bounds_check(p) then
                p:collide_walls()
                slip_off_check(p)
            end
        end,
    },

    -- PlayerTag_StateAmyHammerLaunchAirRise: leader rising after Amy's air hammer launch
    ["tag.amy_hammer_launch_air_rise"] = {
        tunables = {
            step_vy = -4,
            final_vy = -7,
        },
        on_update = function(p)
            local step_vy = Q(p:tunable("step_vy") or -4)
            local final_vy = Q(p:tunable("final_vy") or -7)
            local finish_spin = false
            if p.anim_done then
                if p.anim_step == 0 then
                    p.anim_step = 1
                    if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                        p.y_q = p.y_q + Q(1)
                    else
                        p.y_q = p.y_q - Q(1)
                    end
                    p.speed_y_q = step_vy
                else
                    finish_spin = true
                end
                p.anim_done = false
            end

            if finish_spin then
                p.idle_frames = -1
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + Q(1)
                else
                    p.y_q = p.y_q - Q(1)
                end
                p.speed_y_q = step_vy
                p:set_anim("spin_jump_a")
            else
                if p.idle_frames == -1 then
                    p.idle_frames = -2
                    p.speed_x_q = 0
                    p.speed_y_q = final_vy
                elseif p.idle_frames == -2 then
                    p.move_state = bor(p.move_state, MS_IN_AIR)
                    enter_curled_airborne(p)
                    return
                end
            end

            if not bounds_check(p) then
                p:move()
                p:collide_walls()
                slip_off_check(p)
            end
        end,
    },

    -- PlayerTag_StartAmyHammerSwing + PlayerTag_StateAmyPartnerHammerGround: Amy partner ground hammer swing
    ["tag.amy_partner_hammer_ground"] = {
        tunables = {
            hold_frames = 20,
        },
        on_enter = function(p)
            local leader = p.partner
            reset_move_entry(p)
            p.anim_done = false
            p.move_state = bor(p.move_state, MS_20000000)
            p.x_q = leader.x_q
            p.y_q = leader.y_q
            if band(leader.move_state, MS_FACING_LEFT) ~= 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            else
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end
            p.idle_frames = p:tunable("hold_frames") or 20
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p:effect("hearts_tag")
        end,
        on_update = function(p)
            if not bounds_check(p) then
                p:collide_walls()
                slip_off_check(p)
                p.idle_frames = p.idle_frames - 1
                if p.idle_frames == 0 then
                    p.move_state = band(p.move_state, bnot(MS_20000000))
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- PlayerTag_StartAmyHammerSwingAir + PlayerTag_StateAmyPartnerHammerAir: Amy partner air hammer swing
    ["tag.amy_partner_hammer_air"] = {
        tunables = {
            hold_frames = 30,
        },
        on_enter = function(p)
            local leader = p.partner
            reset_move_entry(p)
            p.anim_done = false
            p.move_state = bor(p.move_state, bor(MS_20000000, MS_IN_AIR))
            p.x_q = leader.x_q
            p.y_q = leader.y_q
            if band(leader.move_state, MS_FACING_LEFT) ~= 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            else
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end
            p.idle_frames = p:tunable("hold_frames") or 30
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p:effect("hearts_tag_air")
        end,
        on_update = function(p)
            if not bounds_check(p) then
                object_land_check(p)
                p.idle_frames = p.idle_frames - 1
                if p.idle_frames == 0 then
                    p.move_state = bor(p.move_state, MS_20000000)
                    p:set_state("shared.airborne_keep_anim")
                end
            end
        end,
    },
}
