-- Cream's moves and Cream/Tails shared air tricks (21 states).
-- Ported from src/game/sa3/stage/player.c (Step 3C4).
-- Uses sa3.int for exact GBA/C fixed-point integer arithmetic so CHARMOVES stays byte-identical.

local int = sa3.int
local band = int.band
local bor = int.bor
local bnot = int.bnot
local asr = int.asr
local shl = int.shl
local mul = int.mul
local s8 = int.s8
local u8 = int.u8
local s16 = int.s16
local u16 = int.u16
local Q = int.q
local I = int.i

-- MoveState flags (include/constants/move_states.h)
local MOVE_FLAG_FACING_LEFT         = 0x00000001
local MOVE_FLAG_SPINNING            = 0x00000002
local MOVE_FLAG_IN_AIR              = 0x00000004
local MOVE_FLAG_NO_AIR_CONTROL      = 0x00000008
local MOVE_FLAG_ON_ENTITY           = 0x00000020
local MOVE_FLAG_PUSHING             = 0x00000040
local MOVE_FLAG_UNDERWATER          = 0x00000080
local MOVE_FLAG_DEAD                = 0x00000100
local MOVE_FLAG_ON_WATER_SURFACE    = 0x00001000
local MOVE_FLAG_AIR_TURN_LOCKED     = 0x00002000
local MOVE_FLAG_GRAVITY_FLIPPED     = 0x00010000
local MOVE_FLAG_SPECIAL_LOCOMOTION  = 0x00040000
local MOVE_FLAG_TAG_ACTION_CHARGING = 0x00400000
local MOVE_FLAG_TAG_ACTION_CHARGED  = 0x00800000
local MOVE_FLAG_TAG_SUMMONED        = 0x01000000

-- Mask cleared by Player_ClearTransientState
local RESET_FLAGS_MASK = 0x23AEF45E

-- GBA keypad bits
local DPAD_RIGHT = 0x0010
local DPAD_LEFT  = 0x0020
local DPAD_UP    = 0x0040
local DPAD_DOWN  = 0x0080

-- Player_ClearTransientState: clear transient action flags on move entry.
local function reset_move_flags(p)
    if sa3.stage.mode ~= "mp_single_pack" then
        if band(p.move_state, MOVE_FLAG_ON_WATER_SURFACE) ~= 0 then
            p:stop_sound("se_281", "se.water_run")
        end
    end
    p.move_state = band(p.move_state, bnot(RESET_FLAGS_MASK))
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- PlayerTag_AbortCharge: cancel any active tag-action charge.
local function drop_tag_charge(p)
    local partner = p.partner
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = band(p.move_state, bnot(MOVE_FLAG_TAG_ACTION_CHARGING))
    end
    if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
        p.move_state = band(p.move_state, bnot(MOVE_FLAG_TAG_ACTION_CHARGED))
        if partner ~= nil then
            partner.x_q = p.x_q
            partner.y_q = p.y_q
            partner.move_state = band(partner.move_state, bnot(MOVE_FLAG_TAG_SUMMONED))
        end
    end
end

-- Look up an optional animation slot from the character's abilities table.
local function ability_slot(p, field)
    local c = sa3.characters.get(p.char_id)
    if c ~= nil and c.abilities ~= nil then
        local slot = c.abilities[field]
        if type(slot) == "string" and slot ~= "" then
            return slot
        end
    end
    return nil
end

-- PlayerPhys_ApplyEvent: dispatch state transition returned by collide_air / collide_ground.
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

-- Player_EnforceStageBounds: world bounds clamp and bottom-of-stage death pit check.
local function check_bounds(p)
    local qx = p.x_q
    local qy = p.y_q
    local result = false

    if band(p.move_state, MOVE_FLAG_DEAD) ~= 0 then
        return true
    end

    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = bor(p.move_state, MOVE_FLAG_DEAD)
        if band(p.move_state, MOVE_FLAG_UNDERWATER) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end

        if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
            qy = shl(min_y, 8)
        else
            qy = shl(max_y, 8) - 1
        end
        p:set_state("shared.death")
        p:run_state()
        result = true
    end

    local prev_x = qx
    local prev_y = qy

    local min_qx = shl(min_x + 12, 8)
    local max_qx = shl(max_x, 8) - 2816 - 1
    if qx < min_qx then
        qx = min_qx
    elseif qx > max_qx then
        qx = max_qx
    end

    local min_qy = shl(min_y, 8)
    local max_qy = shl(max_y, 8) - 1
    if qy < min_qy then
        qy = min_qy
    elseif qy > max_qy then
        qy = max_qy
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

-- Player_LevelAirRotation: relax ground angle toward 0 while airborne.
local function relax_air_angle(p)
    local a = s8(p.angle)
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
    p.angle = u8(a)
end

-- Player_LandOnObjectIfStanding: transition to ground when an object collision cleared MOVE_FLAG_IN_AIR.
local function check_land_object(p)
    if band(p.move_state, bor(MOVE_FLAG_ON_ENTITY, MOVE_FLAG_IN_AIR)) == MOVE_FLAG_ON_ENTITY then
        p:land_event()
        if sa3.stage.mode ~= "mp_single_pack" and band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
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
        if band(p.move_state, MOVE_FLAG_NO_AIR_CONTROL) == 0 then
            local spd = p.speed_x_q
            if band(p.keys, DPAD_LEFT) ~= 0 then
                if band(p.move_state, MOVE_FLAG_AIR_TURN_LOCKED) == 0 then
                    p.move_state = bor(p.move_state, MOVE_FLAG_FACING_LEFT)
                end
                spd = s16(spd - accel)
                if spd < -max_spd then
                    spd = s16(spd + accel)
                    if spd > -max_spd then
                        spd = s16(-max_spd)
                    end
                end
            elseif band(p.keys, DPAD_RIGHT) ~= 0 then
                if band(p.move_state, MOVE_FLAG_AIR_TURN_LOCKED) == 0 then
                    p.move_state = band(p.move_state, bnot(MOVE_FLAG_FACING_LEFT))
                end
                spd = s16(spd + accel)
                if spd > max_spd then
                    spd = s16(spd - accel)
                    if spd < max_spd then
                        spd = s16(max_spd)
                    end
                end
            end
            p.speed_x_q = spd
        end
    end
end

-- PlayerAnim_UpdateJumpPhase: air spin / tag-action jump animation phase progression.
local function air_anim_step(p)
    local step = p.anim_step
    if p:anim_is("spin_jump_a") or p:anim_is("spin_jump_b") then
        local is_spin = p:anim_index_is("spin_jump_a") or p:anim_index_is("spin_jump_b")
        if step == 0 and p.anim_done and is_spin then
            p.anim_step = 1
            p.move_state = bor(p.move_state, MOVE_FLAG_SPINNING)
            p:move_shape("curled", "centre")
            return
        end
        if p.speed_y_q <= 0 or step ~= 1 then
            return
        end
        if is_spin then
            local dist
            if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                dist = sa3.terrain.probe_far(I(p.y_q) - p.half_height, I(p.x_q), p.layer, -8)
            else
                dist = sa3.terrain.probe_far(I(p.y_q) + p.half_height, I(p.x_q), p.layer, 8)
            end
            if dist <= 32 then
                p.anim_step = 2
                return
            end
        end
    elseif p:anim_is("jump_tag_action") and p.speed_y_q > 0 then
        local dist
        if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
            dist = sa3.terrain.probe_far(I(p.y_q) - p.half_height, I(p.x_q), p.layer, -8)
        else
            dist = sa3.terrain.probe_far(I(p.y_q) + p.half_height, I(p.x_q), p.layer, 8)
        end
        local is_jta = p:anim_index_is("jump_tag_action")
        if is_jta and step == 0 then
            p.anim_step = 1
            return
        end
        if step == 1 and is_jta and p.anim_done then
            p.anim_step = 2
            return
        end
        if dist <= 32 then
            if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGED) == 0 then
                p:show_slot("landing_tag_action")
                p.anim_step = 0
            end
        end
    end
end

-- Player_ApplyFlightPhysics: flight per-frame air motion (halves accel_q before air control).
local function fly_air_step(p)
    p.accel_q = asr(p.accel_q, 1)
    air_control(p)
    p:move()
    relax_air_angle(p)
    apply_phys_event(p, p:collide_air())
    check_land_object(p)
    check_bounds(p)
end

-- PlayerCream_UpdateFlyingAnim: Cream flight animation and sound update.
local function fly_anim_and_sound(p)
    if p.move_s16_1 == 0 then
        p:set_anim("fly_exhausted")
        p:stop_sound("fly")
        p:command_companion("attack_return")
        return
    end

    local facing_left = band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0
    if (band(p.keys, DPAD_LEFT) ~= 0 and not facing_left) or (band(p.keys, DPAD_RIGHT) ~= 0 and facing_left) then
        p:set_anim("fly_1")
    elseif not p:anim_is("fly_1") or p.anim_done then
        p:set_anim("fly")
    end
    p:sound_continue("fly")
end

-- Player_TryJump: jump button check (used by water float).
local function check_jump_button(p)
    local a = p.angle
    if p:pressed("jump") then
        local ramp = p:ramp_contact()
        if ramp ~= 2 then
            if band(p.move_state, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                a = u8(u8(-s8(a + 0x40)) - 0x40)
            end
            if p:clearance(u8(a + 0x80)) > 3 then
                if sa3.stage.mode ~= "mp_single_pack" then
                    if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
                        if ramp ~= 0 then
                            p.y_q = p.y_q - 512
                        end
                        p:set_state("tag.hold_jump")
                    else
                        local ab = p.ability_bits
                        if band(ab, 0x40) ~= 0 then
                            if ramp ~= 0 then
                                p.y_q = p.y_q - 512
                            end
                            p:set_state("shared.jump")
                        elseif band(ab, 6) == 4 and band(p.keys, DPAD_DOWN) ~= 0 then
                            p:set_state("amy.leap")
                        else
                            if ramp ~= 0 then
                                p.y_q = p.y_q - 512
                            end
                            p:set_state("shared.jump_no_spin")
                        end
                    end
                else
                    if ramp ~= 0 then
                        p.y_q = p.y_q - 512
                    end
                    p:set_state("shared.jump")
                end

                if band(p.move_state, MOVE_FLAG_ON_ENTITY) ~= 0 then
                    p.move_state = band(p.move_state, bnot(MOVE_FLAG_ON_ENTITY))
                    p:clear_colliding()
                end
                return true
            end
        end
    end
    return false
end

-- Player_UpdateSurfaceFloat: water-surface float buoyancy and steering.
local function water_float_control(p)
    local res = 0
    local _, surface_y = sa3.stage.water_at(I(p.x_q), I(p.y_q) + p.half_height)
    local surface_q = shl(surface_y, 8)
    if p.y_q > surface_q or p.speed_y_q > 0 then
        p.speed_y_q = s16(p.speed_y_q - 16)
    else
        p.y_q = surface_q
        p.speed_y_q = 0
    end

    if band(p.keys, DPAD_RIGHT) ~= 0 then
        if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
            p.move_state = band(p.move_state, bnot(MOVE_FLAG_FACING_LEFT))
            p.speed_x_q = 0
            res = 3
        elseif p.speed_x_q < 256 then
            p.speed_x_q = s16(p.speed_x_q + 8)
            res = 1
        else
            res = 1
        end
    elseif band(p.keys, DPAD_LEFT) ~= 0 then
        if band(p.move_state, MOVE_FLAG_FACING_LEFT) == 0 then
            p.move_state = bor(p.move_state, MOVE_FLAG_FACING_LEFT)
            p.speed_x_q = 0
            res = 3
        else
            if p.speed_x_q > -256 then
                p.speed_x_q = s16(p.speed_x_q - 8)
            end
            res = 1
        end
    elseif band(p.keys, DPAD_UP) ~= 0 then
        p.speed_x_q = s16(asr(p.speed_x_q, 1))
        if p.speed_y_q ~= 0 then
            p.speed_y_q = s16(p.speed_y_q - 32)
        end
        res = 2
    elseif band(p.keys, DPAD_DOWN) ~= 0 then
        res = 4
    else
        p.speed_x_q = s16(asr(p.speed_x_q, 1))
    end

    apply_phys_event(p, p:collide_air())
    p.move_state = band(p.move_state, bnot(MOVE_FLAG_PUSHING))
    return res
end

-- PlayerCream_StartWaterFloatLookUp: enter water float look-up state.
local function enter_water_float_look_up(p)
    p:set_anim("swim_float_look_up")
    p.ground_speed_q = 0
    p.cam_offset_y_q = 0
    p.idle_frames = 0x28
    p:set_state("cream.water_float_look_up")
    p:run_state()
end

-- PlayerCream_EnterGroundCheeseAttack: shared entry for Cream's grounded Cheese attacks.
local function cheese_attack_ground_enter(p, variant)
    reset_move_flags(p)
    p.anim_done = false
    p:move_shape("standing", "feet")

    if variant == 1 then
        if p.ground_speed_q == 0 then
            p:set_anim("null_40")
        else
            p:set_anim("null_41")
        end
    elseif p.ground_speed_q == 0 then
        p:set_anim("atk_neutral_a")
    else
        p:set_anim("atk_neutral_b")
    end

    p:set_state("shared.standing_attack_update")
    p:run_state()
end

-- PlayerCream_EnterAirCheeseAttack: shared entry for Cream's aerial Cheese attacks.
local function cheese_attack_air_enter(p, variant)
    reset_move_flags(p)
    p.anim_done = false
    p:move_shape("standing", "feet")
    p.move_state = bor(p.move_state, MOVE_FLAG_IN_AIR)

    if variant == 1 then
        p:set_anim("atk_air_2")
    else
        p:set_anim("atk_air")
    end

    p:set_state("shared.airborne_keep_anim")
    p:run_state()
end

return {
    -- ======================== Cream Flight & Umbrella Glide ========================

    -- PlayerCream_StartFlying (cream_fly)
    ["cream.fly"] = {
        tunables = {
            duration = 240, -- 0xF0 frames (4 seconds)
        },
        on_update = function(p)
            reset_move_flags(p)
            if band(p.move_state, MOVE_FLAG_SPINNING) ~= 0 then
                p.move_state = band(p.move_state, bnot(MOVE_FLAG_SPINNING))
                p:move_shape("standing", "feet")
            end
            p.move_s16_1 = p:tunable("duration")
            p.air_action_phase = 1
            drop_tag_charge(p)
            p:set_boost(false)
            p.move_state = bor(p.move_state, bor(MOVE_FLAG_SPECIAL_LOCOMOTION, MOVE_FLAG_IN_AIR))
            p:set_state("cream.fly_update")
            p:run_state()
        end,
    },

    -- PlayerCream_StateFlying (cream_fly_update)
    ["cream.fly_update"] = {
        tunables = {
            flap_accel = 24 / 256,
            max_rise_speed = 0.75, -- 0xC0 / 256
            fall_gravity = 8 / 256,
            max_flap_frames = 32, -- 0x20
            max_horiz_speed = 8.0,
        },
        on_update = function(p)
            if p.move_s16_1 ~= 0 then
                p.move_s16_1 = s16(p.move_s16_1 - 1)
                if p:button("attack") then
                    p:set_anim("fly_cancel")
                    p:set_state("shared.airborne_keep_anim")
                    p:stop_sound("fly")
                    return
                end
            end

            local max_rise = Q(p:tunable("max_rise_speed"))
            if p.air_action_phase ~= 1 then
                if p.speed_y_q >= -max_rise then
                    p.speed_y_q = s16(p.speed_y_q - Q(p:tunable("flap_accel")))
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == p:tunable("max_flap_frames") then
                        p.air_action_phase = 1
                    end
                else
                    p.air_action_phase = 1
                end
            else
                if p:pressed("jump") and p.speed_y_q >= -max_rise and p.move_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = s16(p.speed_y_q + Q(p:tunable("fall_gravity")))
            end

            fly_anim_and_sound(p)

            local max_h = Q(p:tunable("max_horiz_speed"))
            local sx = p.speed_x_q
            local abs_x = (sx < 0) and -sx or sx
            if abs_x > max_h then
                local dec = mul(p.accel_q, 2)
                if sx > 0 then
                    p.speed_x_q = s16(sx - dec)
                else
                    p.speed_x_q = s16(sx + dec)
                end
            end

            fly_air_step(p)
            if not check_bounds(p) and band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                p:stop_sound("fly")
                p:set_state("shared.ground")
            end
        end,
    },

    -- PlayerCream_StartUmbrellaGlide (cream_umbrella_glide)
    ["cream.umbrella_glide"] = {
        tunables = {
            initial_speed_y = -468 / 256, -- -0x1D4
        },
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            drop_tag_charge(p)
            p:move_shape("standing", "feet")
            p.speed_y_q = Q(p:tunable("initial_speed_y"))
            p:set_anim("umbrella_glide")
            p.air_action_phase = 1
            p:set_boost(false)
            p.move_state = bor(p.move_state, bor(MOVE_FLAG_SPECIAL_LOCOMOTION, MOVE_FLAG_IN_AIR))
            p:set_state("cream.hover_update")
            p:run_state()
        end,
    },

    -- PlayerCream_StateUmbrellaGlide (cream_hover_update)
    ["cream.hover_update"] = {
        tunables = {
            max_fall_speed = 0.5,
            fall_accel = 16 / 256,
        },
        on_update = function(p)
            if not p:button("jump") then
                p.anim_step = 2
                p.force_anim_restart = true
                p:set_state("cream.umbrella_glide_release")
                return
            end
            if p.anim_step == 0 and p.anim_done then
                p.anim_step = 1
                p.force_anim_restart = true
            end
            air_control(p)
            p.speed_x_q = s16(asr(mul(p.speed_x_q, 15), 4))
            if p.speed_y_q < Q(p:tunable("max_fall_speed")) then
                p.speed_y_q = s16(p.speed_y_q + Q(p:tunable("fall_accel")))
            end
            if not check_bounds(p) then
                p:move()
                apply_phys_event(p, p:collide_air())
                check_land_object(p)
            end
        end,
    },

    -- PlayerCream_StateUmbrellaGlideEnd (cream_umbrella_glide_release)
    ["cream.umbrella_glide_release"] = {
        on_update = function(p)
            air_control(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                check_land_object(p)
                if p.anim_done then
                    p:set_anim("fly_cancel")
                    p:set_state("shared.airborne_keep_anim")
                end
            end
        end,
    },

    -- ======================== Cream Water Surface Float ========================

    -- PlayerCream_StartWaterFloat (cream_water_float_enter)
    ["cream.water_float_enter"] = {
        on_update = function(p)
            p.move_state = band(p.move_state, bnot(MOVE_FLAG_SPINNING))
            p:move_shape("standing", "feet")
            drop_tag_charge(p)
            p.move_state = bor(band(p.move_state, bnot(MOVE_FLAG_IN_AIR)), MOVE_FLAG_SPECIAL_LOCOMOTION)
            local _, surface_y = sa3.stage.water_at(I(p.x_q), I(p.y_q))
            p:set_anim("swim_float")
            if p.speed_y_q < 256 then
                p.speed_y_q = 256
            end
            p.y_q = shl(surface_y, 8) + p.speed_y_q
            p.speed_y_q = s16(asr(p.speed_y_q, 2))
            p.ground_speed_q = 0
            p.angle = 0
            p.grind_rail_id = 0
            p:set_state("cream.water_float_update")
            p:run_state()
        end,
    },

    -- PlayerCream_StateWaterFloat (cream_water_float_update)
    ["cream.water_float_update"] = {
        on_update = function(p)
            if check_jump_button(p) then
                p.cam_offset_y_q = 0
                return
            end
            local res = water_float_control(p)
            p.x_q = p.x_q + p.speed_x_q
            p.y_q = p.y_q + p.speed_y_q
            if res == 0 then
                p:set_anim("swim_float")
                if not check_bounds(p) then
                    check_land_object(p)
                end
            elseif res == 1 then
                p:set_anim("swim_float_move")
                if not check_bounds(p) then
                    check_land_object(p)
                end
            elseif res == 2 then
                enter_water_float_look_up(p)
            elseif res == 3 then
                p:set_anim("swim_float_turn")
                if not check_bounds(p) then
                    check_land_object(p)
                end
            elseif res == 4 then
                p.move_state = band(bor(p.move_state, MOVE_FLAG_IN_AIR), bnot(MOVE_FLAG_SPECIAL_LOCOMOTION))
                p.ground_speed_q = 0
                p.speed_x_q = 0
                p.speed_y_q = 0
                p:set_anim("fall")
                p:set_state("shared.airborne_keep_anim")
                p:run_state()
            else
                if not check_bounds(p) then
                    check_land_object(p)
                end
            end
        end,
    },

    -- PlayerCream_StateWaterFloatLookUp (cream_water_float_look_up)
    ["cream.water_float_look_up"] = {
        on_update = function(p)
            if check_jump_button(p) then
                p.cam_offset_y_q = 0
                return
            end
            local res = water_float_control(p)
            p.x_q = p.x_q + p.speed_x_q
            p.y_q = p.y_q + p.speed_y_q
            if res ~= 2 then
                p:set_state("cream.water_float_update")
                p:run_state()
                p.cam_offset_y_q = 0
            else
                if p.idle_frames > 0 then
                    p.idle_frames = s16(p.idle_frames - 1)
                elseif p.cam_offset_y_q > -1104 then
                    p.cam_offset_y_q = s16(p.cam_offset_y_q - 32)
                end
                if p.anim_step == 0 and p.anim_done then
                    p.anim_step = u16(p.anim_step + 1)
                end
                if not check_bounds(p) then
                    check_land_object(p)
                end
            end
        end,
    },

    -- ======================== Cream Cheese Attacks ========================

    -- PlayerCream_StartCheeseAttack (cream_cheese_attack)
    ["cream.cheese_attack"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack")
            end
            cheese_attack_ground_enter(p, 0)
        end,
    },

    -- PlayerCream_StartCheeseAttackWithSonic (cream_cheese_attack_alt)
    ["cream.cheese_attack_alt"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack_air")
            end
            cheese_attack_ground_enter(p, 1)
        end,
    },

    -- PlayerCream_StartCheeseAttackWithKnuckles (cream_cheese_attack_variant_c)
    ["cream.cheese_attack_variant_c"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack")
            end
            cheese_attack_ground_enter(p, 2)
        end,
    },

    -- PlayerCream_StartAirCheeseAttackVariant0 (cream_cheese_attack_air)
    ["cream.cheese_attack_air"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack")
            end
            cheese_attack_air_enter(p, 0)
        end,
    },

    -- PlayerCream_StartAirCheeseAttackVariant1 (cream_cheese_attack_air_alt)
    ["cream.cheese_attack_air_alt"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack_air")
            end
            cheese_attack_air_enter(p, 1)
        end,
    },

    -- PlayerCream_StartAirCheeseAttackVariant2 (cream_cheese_attack_air_variant_c)
    ["cream.cheese_attack_air_variant_c"] = {
        on_update = function(p)
            if p.cheese_lent == 0 then
                p:command_companion("attack")
            end
            cheese_attack_air_enter(p, 2)
        end,
    },

    -- ======================== Cream / Tails Shared Air Tricks ========================

    -- Player_StartForwardTrickCreamTails (cream_tails_trick_forward)
    ["cream.trick_forward"] = {
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p:move_shape("standing", "centre")
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.move_state = bor(p.move_state, MOVE_FLAG_IN_AIR)
            local slot = ability_slot(p, "partner_fly_launch")
            if slot ~= nil then
                p:set_anim(slot)
            end
            -- The update holds the player still until the launch pose ends with anim_step 0; a step left over from
            -- the previous pose (the animation only resets it when the pose changes) would hold them there forever.
            p.anim_step = 0
            p:set_state("cream.trick_forward_update")
            p:run_state()
        end,
    },

    -- PlayerState_ForwardTrickCreamTails (cream_tails_trick_forward_update)
    ["cream.trick_forward_update"] = {
        tunables = {
            boost_x = 3.0,
            max_x = 5.0,
            boost_y = -3.0,
        },
        on_update = function(p)
            if p.anim_done and p.anim_step == 0 then
                p.anim_step = 1
                local boost_x = Q(p:tunable("boost_x"))
                local max_x = Q(p:tunable("max_x"))
                if band(p.move_state, MOVE_FLAG_FACING_LEFT) ~= 0 then
                    if p.speed_x_q > -boost_x then
                        p.speed_x_q = s16(p.speed_x_q - boost_x)
                        if p.speed_x_q < -max_x then
                            p.speed_x_q = s16(-max_x)
                        end
                    end
                elseif p.speed_x_q < boost_x then
                    p.speed_x_q = s16(p.speed_x_q + boost_x)
                    if p.speed_x_q > max_x then
                        p.speed_x_q = s16(max_x)
                    end
                end
                p.speed_y_q = s16(Q(p:tunable("boost_y")))
            end

            if p.anim_step ~= 0 then
                air_anim_step(p)
                air_control(p)
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    relax_air_angle(p)
                    apply_phys_event(p, p:collide_air())
                    check_land_object(p)
                end
            end
        end,
    },

    -- Player_StartTrickUpCreamTails (cream_tails_trick_up)
    ["cream.trick_up"] = {
        on_update = function(p)
            reset_move_flags(p)
            if band(p.move_state, MOVE_FLAG_SPINNING) ~= 0 then
                p.move_state = band(p.move_state, bnot(MOVE_FLAG_SPINNING))
                p:move_shape("standing", "feet")
            end
            drop_tag_charge(p)
            local slot = ability_slot(p, "trick_up_followup")
            if slot ~= nil then
                p:set_anim(slot)
            end
            p.anim_step = 0
            p.air_action_phase = 1
            p.speed_x_q = 0
            p.speed_y_q = 0
            p:set_boost(false)
            p.anim_done = false
            p.move_state = bor(p.move_state, bor(MOVE_FLAG_SPECIAL_LOCOMOTION, MOVE_FLAG_IN_AIR))
            p:set_state("cream.trick_up_update")
            p:run_state()
        end,
    },

    -- PlayerState_TrickUpCreamTails (cream_tails_trick_up_update)
    ["cream.trick_up_update"] = {
        tunables = {
            jump_force = 4.875, -- 0x4E0 / 256
            underwater_jump_force = 2.625, -- 0x2A0 / 256
        },
        on_update = function(p)
            local impulse
            if band(p.move_state, MOVE_FLAG_UNDERWATER) ~= 0 then
                impulse = Q(p:tunable("underwater_jump_force"))
            else
                impulse = Q(p:tunable("jump_force"))
            end

            if p.anim_step == 0 and p.anim_done then
                p.anim_step = 1
                p.speed_y_q = s16(asr(mul(-impulse, 5), 2))
            end

            if p.anim_step == 1 and p.speed_y_q >= 0 then
                p.anim_step = 2
                p:set_state("shared.airborne_update")
                return
            end

            if p.anim_step ~= 0 then
                air_control(p)
                if not check_bounds(p) then
                    p:apply_gravity()
                    p:move()
                    relax_air_angle(p)
                    apply_phys_event(p, p:collide_air())
                    check_land_object(p)
                end
            end
        end,
    },

    -- Player_StartTrickDownCreamTails (cream_tails_trick_down)
    ["cream.trick_down"] = {
        on_update = function(p)
            reset_move_flags(p)
            if band(p.move_state, MOVE_FLAG_SPINNING) ~= 0 then
                p.move_state = band(p.move_state, bnot(MOVE_FLAG_SPINNING))
                p:move_shape("standing", "feet")
            end
            drop_tag_charge(p)
            p.anim_done = false
            local slot = ability_slot(p, "trick_down_followup")
            if slot ~= nil then
                p:set_anim(slot)
                p:sound("trick_down_followup")
            end
            -- The windup holds the player still, with no gravity, until the pose ends with anim_step 0 (as trick_up).
            p.anim_step = 0
            p.air_action_phase = 1
            p.speed_x_q = 0
            p.speed_y_q = 0
            p:set_boost(false)
            p.move_state = bor(p.move_state, bor(MOVE_FLAG_SPECIAL_LOCOMOTION, MOVE_FLAG_IN_AIR))
            p:set_state("cream.down_attack_windup")
            p:run_state()
        end,
    },

    -- PlayerCream_StateGroundPoundWindup (down_attack_windup)
    ["cream.down_attack_windup"] = {
        tunables = {
            fall_speed = 1.0,
        },
        on_update = function(p)
            if not check_bounds(p) then
                apply_phys_event(p, p:collide_air())
                check_land_object(p)
                if p.anim_step == 0 and p.anim_done then
                    p.anim_step = u16(p.anim_step + 1)
                    p.speed_x_q = 0
                    p.speed_y_q = Q(p:tunable("fall_speed"))
                    p:set_state("cream.down_attack_fall")
                end
            end
        end,
    },

    -- PlayerCream_StateGroundPoundFall (down_attack_fall)
    ["cream.down_attack_fall"] = {
        tunables = {
            up_drag_threshold = -0.5,
            up_drag = 8 / 256,
        },
        on_update = function(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                relax_air_angle(p)
                apply_phys_event(p, p:collide_air())
                check_land_object(p)
                if p.speed_y_q < Q(p:tunable("cream.down_attack_fall.up_drag_threshold")) then
                    p.speed_y_q = s16(p.speed_y_q - Q(p:tunable("cream.down_attack_fall.up_drag")))
                end
                if band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                    p:set_state("shared.ground")
                end
            end
        end,
    },
}
