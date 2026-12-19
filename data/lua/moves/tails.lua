-- Tails' character-specific moves (21 CHARMOVES states + tails.attack_fly_attack for PlayerTails_StateFlightTailAttack).
-- Faithful port of src/game/sa3/stage/player.c (PlayerTails_StartGlide .. PlayerTails_SwitchToSwimInWater).

local I = sa3.int
local band, bor, bnot = I.band, I.bor, I.bnot
local asr, s8, s16, u8 = I.asr, I.s8, I.s16, I.u8

local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20
local DPAD_SIDEWAYS = 0x30

-- Bitmask cleared by Player_ClearTransientState.
local CLEAR_ACTION_MASK = bnot(0x23AEF45E)

local function abs_int(v)
    return (v < 0) and -v or v
end

local function clamp32(v, lo, hi)
    if v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

local function is_single_player_mode()
    local m = sa3.stage.mode
    return m ~= "mp_story_coop" and m ~= "mp_multi_pack" and m ~= "mp_single_pack"
end

-- Player_ClearTransientState: reset transient action flags on move entry.
local function reset_action_flags(p)
    if sa3.stage.mode ~= "mp_single_pack" then
        if band(p.move_state, 0x1000) ~= 0 then
            p:stop_sound("water_run", "se.water_run")
        end
    end
    p.move_state = band(p.move_state, CLEAR_ACTION_MASK)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- Uncurl into standing shape (centred) if currently curled (MOVE_FLAG_SPINNING).
local function uncurl_centred(p)
    local ms = p.move_state
    if band(ms, 2) ~= 0 then
        p.move_state = band(ms, bnot(2))
        p:move_shape("standing", "centre")
    end
end

-- PlayerPhys_ApplyEvent: map physics kernel event strings to state transitions.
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

-- Player_EnforceStageBounds: stage bounds clamp and death-pit check. Returns true if player is dead.
local function check_bounds(p)
    local qx = p.x_q
    local qy = p.y_q
    local dead = false

    if band(p.move_state, 0x100) ~= 0 then
        return true
    end

    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = bor(p.move_state, 0x100)
        if band(p.move_state, 0x80) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end
        if band(p.move_state, 0x10000) ~= 0 then
            qy = min_y * 256
        else
            qy = max_y * 256 - 1
        end
        p:set_state("shared.death")
        p:run_state()
        dead = true
    end

    local prev_x = qx
    local prev_y = qy
    qx = clamp32(qx, (min_x + 12) * 256, max_x * 256 - 11 * 256 - 1)
    qy = clamp32(qy, min_y * 256, max_y * 256 - 1)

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

    return dead
end

-- Player_SlipOnSteepSlope: slip off steep walls/ceilings when ground speed is too low.
local function slip_off_steep_ground(p)
    if p.wall_lock_frames ~= 0 then
        p.wall_lock_frames = p.wall_lock_frames - 1
    elseif band(u8(p.angle + 0x20), 0xC0) ~= 0 then
        if abs_int(p.ground_speed_q) < 480 then -- Q(1.875)
            p:set_state("shared.airborne_keep_anim")
            p.wall_lock_frames = 30
        end
    end
end

-- Player_LevelAirRotation: relax air rotation angle toward 0 by 2 per frame.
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

-- Player_LandOnObjectIfStanding: landed on a solid object (MOVE_FLAG_ON_ENTITY without MOVE_FLAG_IN_AIR).
local function check_object_land(p)
    if band(p.move_state, 0x24) == 0x20 then
        p:land_event()
        if sa3.stage.mode ~= "mp_single_pack" and band(p.move_state, 0x800000) ~= 0 then
            p:set_state("tag.hold_walk")
        else
            p:set_state("shared.ground")
        end
        p.ground_speed_q = p.speed_x_q
        p.angle = 0
    end
end

-- Player_ApplyAirSteering: standard air steering.
local function air_steer(p)
    local air_accel = p.air_accel_q
    local max_speed = p.max_speed_q
    if not p:anim_is("hit") then
        if band(p.move_state, 8) == 0 then
            local qspeed = p.speed_x_q
            local keys = p.keys
            if band(keys, DPAD_LEFT) ~= 0 then
                if band(p.move_state, 0x2000) == 0 then
                    p.move_state = bor(p.move_state, 1)
                end
                qspeed = s16(qspeed - air_accel)
                if qspeed < -max_speed then
                    qspeed = s16(qspeed + air_accel)
                    if qspeed > -max_speed then
                        qspeed = s16(-max_speed)
                    end
                end
            elseif band(keys, DPAD_RIGHT) ~= 0 then
                if band(p.move_state, 0x2000) == 0 then
                    p.move_state = band(p.move_state, bnot(1))
                end
                qspeed = s16(qspeed + air_accel)
                if qspeed > max_speed then
                    qspeed = s16(qspeed - air_accel)
                    if qspeed < max_speed then
                        qspeed = s16(max_speed)
                    end
                end
            end
            p.speed_x_q = qspeed
        end
    end
end

-- Player_ApplyFlightPhysics: half-acceleration air step used by fly / attack_fly / swim.
local function fly_air_step(p)
    p.accel_q = asr(p.accel_q, 1)
    air_steer(p)
    p:move()
    relax_air_angle(p)
    apply_phys_event(p, p:collide_air())
    check_object_land(p)
    check_bounds(p)
end

-- PlayerTails_ApplyDampedAirControl: half-acceleration air step with tight horizontal speed clamp (high_fly & hover_release_fall).
local function clamped_air_step(p, max_x)
    p.accel_q = asr(p.accel_q, 1)
    air_steer(p)
    local sx = p.speed_x_q
    if sx < -max_x then
        p.speed_x_q = -max_x
    elseif sx > max_x then
        p.speed_x_q = max_x
    end
    if not check_bounds(p) then
        p:move()
        relax_air_angle(p)
        apply_phys_event(p, p:collide_air())
        check_object_land(p)
    end
end

-- PlayerTails_UpdateFlyingAnim: flight animation & sound update for tails.fly_update.
local function update_fly_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted")
        p:stop_sound("fly")
        return
    end
    local keys = p.keys
    local facing_left = band(p.move_state, 1) ~= 0
    if (band(keys, DPAD_LEFT) ~= 0 and not facing_left) or (band(keys, DPAD_RIGHT) ~= 0 and facing_left) then
        p:set_anim("fly_turn")
    elseif not p:anim_is("fly_turn") or p.anim_done then
        p:set_anim("fly")
    end
    p:sound_continue("fly")
end

-- PlayerTails_UpdateVerticalFlightAnim: flight animation & sound update for tails.high_fly_update.
local function update_high_fly_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted")
        p.speed_y_q = p.speed_y_q + 16
        p:stop_sound("fly")
        return
    end
    local keys = p.keys
    local facing_left = band(p.move_state, 1) ~= 0
    if (band(keys, DPAD_LEFT) ~= 0 and not facing_left) or (band(keys, DPAD_RIGHT) ~= 0 and facing_left) then
        p:set_anim("unnamed_29_1")
    elseif not p:anim_is("fly_turn") or p.anim_done then
        p:set_anim("unnamed_29")
    end
    p:sound_continue("fly")
end

-- PlayerTails_UpdateGlideAnim: hover animation & sound update for tails.hover_update.
local function update_hover_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted")
        p:stop_sound("fly")
        return
    end
    local keys = p.keys
    local facing_left = band(p.move_state, 1) ~= 0
    if (band(keys, DPAD_LEFT) ~= 0 and not facing_left)
        or (band(keys, DPAD_RIGHT) ~= 0 and facing_left)
        or not p:anim_is("null_31")
    then
        p:set_anim("null_31")
    elseif p.anim_done then
        p:set_anim("null_31")
    end
    p:sound_continue("fly")
end

-- PlayerTails_UpdateAttackFlightAnim: attack-fly animation & sound update.
local function update_attack_fly_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted")
        p:stop_sound("fly")
        return
    end
    p:set_anim("null_32")
    p:sound_continue("fly")
end

-- PlayerTails_UpdateSwimmingAnim: swim animation & sound update for tails.swim_update.
local function update_swim_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted_2")
        p:stop_sound("swim")
        return
    end
    local keys = p.keys
    local facing_left = band(p.move_state, 1) ~= 0
    if (band(keys, DPAD_LEFT) ~= 0 and not facing_left) or (band(keys, DPAD_RIGHT) ~= 0 and facing_left) then
        p:set_anim("fly_change_dir")
        return
    end
    if not p:anim_is("fly_turn") then
        p:set_anim("swim")
        return
    end
    if p.anim_done then
        p:set_anim("swim")
        p:sound_continue("swim")
    end
end

-- PlayerTails_UpdateDashSwimControl: steering and dash trigger for tails.swim_dash_update.
local function swim_dash_steer(p, dash_duration, dash_speed_x)
    local keys = p.keys
    if p:anim_is("swim_turn") then
        if p.anim_done then
            if band(p.move_state, 1) ~= 0 then
                p.move_state = band(p.move_state, bnot(1))
            else
                p.move_state = bor(p.move_state, 1)
            end
            p:set_anim("swim_dash")
        end
    else
        if band(keys, DPAD_LEFT) ~= 0 then
            if band(p.move_state, 1) == 0 then
                p:set_anim("swim_turn")
            end
            p.speed_x_q = p.speed_x_q - 0x20
        elseif band(keys, DPAD_RIGHT) ~= 0 then
            if band(p.move_state, 1) ~= 0 then
                p:set_anim("swim_turn")
            end
            p.speed_x_q = p.speed_x_q + 0x20
        end
    end

    local abs_sx = abs_int(p.speed_x_q)
    if abs_sx < 8 then
        p.speed_x_q = 0
    elseif abs_sx > dash_speed_x then
        if p.speed_x_q < 0 then
            p.speed_x_q = -dash_speed_x
        else
            p.speed_x_q = dash_speed_x
        end
    else
        if p.speed_x_q < 0 then
            p.speed_x_q = p.speed_x_q + 8
        else
            p.speed_x_q = p.speed_x_q - 8
        end
    end

    if p.move2_s16_1 ~= 0 and p:pressed("attack") then
        p.move_u8_4 = dash_duration
        p:set_anim("swim_dash")
        p:show_slot("swim_dash")
        p.anim_step = 1
        p:sound("swim")
        if band(p.move_state, 1) ~= 0 then
            p.speed_x_q = -dash_speed_x
        else
            p.speed_x_q = dash_speed_x
        end
    end

    if p.speed_y_q < 128 then -- Q(0.5)
        p.speed_y_q = p.speed_y_q + 24
    else
        p.speed_y_q = p.speed_y_q - 24
    end

    local look = sa3.camera.look_x_q
    if look > 0 then
        sa3.camera.look_x_q = look - 2
    elseif look < 0 then
        sa3.camera.look_x_q = look + 4
    end
end

-- PlayerTails_UpdateDashSwimAnim: animation & sound update for tails.swim_dash_update.
local function update_swim_dash_anim(p)
    if p.move2_s16_1 == 0 then
        p:set_anim("fly_exhausted_2")
        p:stop_sound("swim")
        local keys = p.keys
        if band(keys, DPAD_LEFT) ~= 0 then
            p.move_state = bor(p.move_state, 1)
        elseif band(keys, DPAD_RIGHT) ~= 0 then
            p.move_state = band(p.move_state, bnot(1))
        end
    else
        if p.move_u8_4 ~= 0 then
            p:set_anim("swim_dash")
            p:show_slot("swim_dash")
            p.anim_step = 1
            if p.speed_x_q < 0 then
                p.move_state = bor(p.move_state, 1)
                return
            else
                p.move_state = band(p.move_state, bnot(1))
            end
        else
            p:sound_continue("swim")
        end
    end
end

-- PlayerTails_UpdateDashSwimCollision: glide-style collision for tails.swim_dash_update.
local function swim_dash_collide(p)
    p:collide_glide()
    if band(p.move_u8_3, 4) == 0 then
        if p.speed_x_q <= 0 then
            p.move_state = bor(p.move_state, 1)
        else
            p.move_state = band(p.move_state, bnot(1))
        end
        if s8(p.move_u8_1 + 0x40) <= 0 then
            p.move_state = bor(p.move_state, 1)
        else
            p.move_state = band(p.move_state, bnot(1))
        end
        p.speed_y_q = 0
        p:set_state("shared.ground")
        p:stop_sound("swim")
    end
end

-- PlayerTails_SwitchToFlightOutOfWater: transition from swim / swim_dash to flight when exiting water.
local function check_exit_water_to_fly(p)
    if band(p.move_state, 0x80) == 0 and p.move2_s16_1 ~= 0 then
        local variant = band(p.ability_bits, 0x180)
        if variant == 0x0 then
            p:set_state("tails.fly_update")
        elseif variant == 0x80 then
            p:set_state("tails.hover_update")
        elseif variant == 0x100 then
            p:set_state("tails.high_fly_update")
        elseif variant == 0x180 then
            p:set_state("tails.attack_fly_update")
        end
        p:stop_sound("swim")
        p:sound_continue("fly")
    end
end

-- PlayerTails_SwitchToSwimInWater: transition from flight to swim / swim_dash when entering water.
local function check_enter_water_from_fly(p)
    if band(p.move_state, 0x80) ~= 0 and p.move2_s16_1 ~= 0 then
        local bits = p.ability_bits
        if band(bits, 0x200000) ~= 0 then
            p:set_state("tails.swim_update")
            p:set_anim("swim")
        elseif band(bits, 0x400000) ~= 0 then
            p:set_state("tails.swim_dash_update")
            p:set_anim("swim_dash")
        end
        p:stop_sound("fly")
    end
end

-- Shared deceleration helper for tail_spin_end / tail_spin_dizzy.
local function tail_spin_decel_and_move(p)
    local neg = p.ground_speed_q < 0
    local qspeed = abs_int(p.ground_speed_q)
    if qspeed < 1024 then -- Q(4)
        qspeed = qspeed - 32
    else
        qspeed = qspeed - 128
    end
    if qspeed < 0 then
        p.ground_speed_q = 0
    elseif neg then
        p.ground_speed_q = -qspeed
    else
        p.ground_speed_q = qspeed
    end
    if not check_bounds(p) then
        p:ground_to_air_speed()
        p:move()
        p:collide_walls()
        apply_phys_event(p, p:collide_ground())
        slip_off_steep_ground(p)
    end
end

return {
    -- PlayerTails_StartFlying: Tails standard flight entry.
    ["tails.fly"] = {
        tunables = {
            duration = 240,
        },
        on_update = function(p)
            uncurl_centred(p)
            p.move2_s16_1 = p:tunable("duration") or 240
            p.air_action_phase = 1
            p.speed_y_q = 0
            p:set_anim("fly")
            p:set_boost(false)
            p.move_state = band(bor(p.move_state, 0x40004), bnot(8))
            p:set_state("tails.fly_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateFlying: Tails standard flight update.
    ["tails.fly_update"] = {
        tunables = {
            flap_cap_q = -192,  -- -Q(0.75)
            flap_accel_q = 24,  -- 0x18
            gravity_q = 8,
        },
        on_update = function(p)
            local flap_cap = p:tunable("flap_cap_q") or -192
            local flap_accel = p:tunable("flap_accel_q") or 24
            local grav = p:tunable("gravity_q") or 8

            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < flap_cap then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - flap_accel
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                if p:pressed("jump") and p.speed_y_q >= flap_cap and p.move2_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = p.speed_y_q + grav
            end

            if not check_bounds(p) then
                update_fly_anim(p)
                fly_air_step(p)
                local ms = p.move_state
                if band(ms, 0x100) == 0 then
                    if band(ms, 4) == 0 then
                        p:set_state("shared.ground")
                        p:stop_sound("fly")
                        return
                    end
                    if band(ms, 0x02000000) ~= 0 then
                        local partner = p.partner
                        local dropped = false
                        if is_single_player_mode() or p.role == 2 or partner.role == 2 then
                            if not partner:anim_is("hanging") and partner.anim_state ~= 93 then
                                dropped = true
                            end
                        else
                            if not partner:anim_index_is("hanging") and not partner:anim_index_is("hanging_turn") then
                                dropped = true
                            end
                        end
                        if dropped then
                            p.move_state = band(p.move_state, 0xDDFBFFFF)
                            p:move_shape("standing", "centre")
                            p:set_anim("fall")
                            p:set_state("shared.airborne_keep_anim")
                            p:run_state()
                        end
                    else
                        check_enter_water_from_fly(p)
                    end
                end
            end
        end,
    },

    -- PlayerTails_StartGlide: Tails hover entry.
    ["tails.hover"] = {
        tunables = {
            duration = 120,
            speed_x_q = 256,   -- Q(1)
            speed_y_q = -128,  -- -Q(0.5)
        },
        on_update = function(p)
            reset_action_flags(p)
            uncurl_centred(p)
            p.move2_s16_1 = p:tunable("duration") or 120
            p.air_action_phase = 1
            p:set_boost(false)

            local sx = p:tunable("speed_x_q") or 256
            if band(p.move_state, 1) ~= 0 then
                p.speed_x_q = -sx
            else
                p.speed_x_q = sx
            end
            p.speed_y_q = p:tunable("speed_y_q") or -128

            p.move_state = bor(p.move_state, 0x40004)
            p:set_state("tails.hover_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateGlide: Tails hover update.
    ["tails.hover_update"] = {
        tunables = {
            gravity_q = 8,
        },
        on_update = function(p)
            if not p:button("jump") then
                p:set_anim("null_30")
                p:set_state("tails.hover_release_fall")
                p:stop_sound("fly")
                return
            end

            p.speed_y_q = p.speed_y_q + (p:tunable("gravity_q") or 8)
            update_hover_anim(p)
            air_steer(p)

            if p.speed_x_q < 0 then
                p.move_state = bor(p.move_state, 1)
            elseif p.speed_x_q > 0 then
                p.move_state = band(p.move_state, bnot(1))
            end

            if not check_bounds(p) then
                p:move()
                relax_air_angle(p)
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if band(p.move_state, 4) == 0 then
                    p:set_state("shared.ground")
                    p:stop_sound("fly")
                    return
                end
                check_enter_water_from_fly(p)
            end
        end,
    },

    -- PlayerTails_StateGlideFall: Tails fall after releasing jump during hover.
    ["tails.hover_release_fall"] = {
        tunables = {
            gravity_q = 42,    -- 0x2A
            max_air_x_q = 128, -- 0x80
        },
        on_update = function(p)
            p.speed_y_q = p.speed_y_q + (p:tunable("gravity_q") or 42)
            if not check_bounds(p) then
                clamped_air_step(p, p:tunable("max_air_x_q") or 128)
                if band(p.move_state, 4) == 0 then
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- PlayerTails_StartVerticalFlight: Tails high-fly entry.
    ["tails.high_fly"] = {
        tunables = {
            duration = 120,          -- 0x78
            launch_speed_y_q = -512, -- -0x200
        },
        on_update = function(p)
            reset_action_flags(p)
            uncurl_centred(p)
            p.move2_s16_1 = p:tunable("duration") or 120
            p.air_action_phase = 1
            p.speed_y_q = p:tunable("launch_speed_y_q") or -512
            p.speed_x_q = 0
            p:set_boost(false)
            p.move_state = bor(p.move_state, 0x40004)
            p:set_state("tails.high_fly_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateVerticalFlight: Tails high-fly update.
    ["tails.high_fly_update"] = {
        tunables = {
            flap_cap_q = -384, -- -Q(1.5)
            flap_accel_q = 48, -- 0x30
            gravity_q = 8,
            max_air_x_q = 128, -- 0x80
        },
        on_update = function(p)
            local flap_cap = p:tunable("flap_cap_q") or -384
            local flap_accel = p:tunable("flap_accel_q") or 48
            local grav = p:tunable("gravity_q") or 8

            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < flap_cap then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - flap_accel
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                if p:pressed("jump") and p.speed_y_q >= flap_cap and p.move2_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = p.speed_y_q + grav
            end

            if not check_bounds(p) then
                update_high_fly_anim(p)
                clamped_air_step(p, p:tunable("max_air_x_q") or 128)
                if band(p.move_state, 4) == 0 then
                    p:set_state("shared.ground")
                    p:stop_sound("fly")
                    return
                end
                check_enter_water_from_fly(p)
            end
        end,
    },

    -- PlayerTails_StartAttackFlight: Tails attack-fly entry.
    ["tails.attack_fly"] = {
        no_itembox_bounce = true,
        tunables = {
            duration = 240, -- 0xF0
        },
        on_update = function(p)
            reset_action_flags(p)
            uncurl_centred(p)
            p.move2_s16_1 = p:tunable("duration") or 240
            p.air_action_phase = 1
            p:set_anim("null_32")
            p:set_boost(false)
            p.move_state = bor(p.move_state, 0x40004)
            p:set_state("tails.attack_fly_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateAttackFlight: Tails attack-fly update.
    ["tails.attack_fly_update"] = {
        no_itembox_bounce = true,
        tunables = {
            flap_cap_q = -384, -- -Q(1.5)
            flap_accel_q = 48, -- 0x30
            gravity_q = 8,
        },
        on_update = function(p)
            local flap_cap = p:tunable("flap_cap_q") or -384
            local flap_accel = p:tunable("flap_accel_q") or 48
            local grav = p:tunable("gravity_q") or 8

            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < flap_cap then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - flap_accel
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                if p:pressed("jump") and p.speed_y_q >= flap_cap and p.move2_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = p.speed_y_q + grav
            end

            if not p:anim_is("fly_exhausted") and p.move2_s16_1 <= 0xEE and p:pressed("attack") then
                p.anim_step = 1
                p.force_anim_restart = true
                p:set_state("tails.attack_fly_attack")
                return
            end

            if not check_bounds(p) then
                update_attack_fly_anim(p)
                fly_air_step(p)
                local ms = p.move_state
                if band(ms, 0x100) == 0 then
                    if band(ms, 4) == 0 then
                        p:stop_sound("fly")
                        p:set_state("shared.ground")
                        return
                    end
                    check_enter_water_from_fly(p)
                end
            end
        end,
    },

    -- PlayerTails_StateFlightTailAttack: Tails in-flight attack substate (anim0=0xD5, state1=1 -> break_tier = 2).
    ["tails.attack_fly_attack"] = {
        no_itembox_bounce = true,
        break_tier = 2,
        on_update = function(p)
            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < -384 then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - 48
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                p.speed_y_q = p.speed_y_q + 8
            end

            if p.anim_done then
                p.anim_step = 0
                p:set_state("tails.attack_fly_update")
                return
            end

            if not check_bounds(p) then
                fly_air_step(p)
                if band(p.move_state, 0x100) == 0 then
                    if band(p.move_state, 4) == 0 then
                        p:stop_sound("fly")
                        p:set_state("shared.ground")
                    end
                end
            end
        end,
    },

    -- PlayerTails_StartSwimming: Tails underwater swim entry.
    ["tails.swim"] = {
        sound_events = { "swim" },
        tunables = {
            duration = 240, -- 0xF0
        },
        on_update = function(p)
            reset_action_flags(p)
            uncurl_centred(p)
            p.move2_s16_1 = p:tunable("duration") or 240
            p.air_action_phase = 1
            p:set_anim("swim")
            p:set_boost(false)
            p.move_state = band(bor(p.move_state, 0x40004), bnot(8))
            p:set_state("tails.swim_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateSwimming: Tails underwater swim update.
    ["tails.swim_update"] = {
        sound_events = { "swim" },
        tunables = {
            flap_cap_q = -192, -- -Q(0.75)
            flap_accel_q = 24, -- 0x18
            gravity_q = 8,
        },
        on_update = function(p)
            local flap_cap = p:tunable("flap_cap_q") or -192
            local flap_accel = p:tunable("flap_accel_q") or 24
            local grav = p:tunable("gravity_q") or 8

            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < flap_cap then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - flap_accel
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                if p:pressed("jump") and p.speed_y_q >= flap_cap and p.move2_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = p.speed_y_q + grav
            end

            if not check_bounds(p) then
                update_swim_anim(p)
                fly_air_step(p)
                local ms = p.move_state
                if band(ms, 0x100) == 0 then
                    if band(ms, 4) == 0 then
                        p:set_state("shared.ground")
                        return
                    end
                    p:sound_continue("swim")
                    check_exit_water_to_fly(p)
                end
            end
        end,
    },

    -- PlayerTails_StartDashSwim: Tails underwater swim-dash entry.
    ["tails.swim_dash"] = {
        sound_events = { "swim" },
        tunables = {
            duration = 240,             -- 0xF0
            speed_x_q = 256,            -- Q(1)
            underwater_speed_x_q = 128, -- Q(0.5)
        },
        on_update = function(p)
            reset_action_flags(p)
            uncurl_centred(p)
            p.speed_y_q = p.speed_y_q + 384 -- Q(1.5)
            if p.speed_y_q < 0 then
                p.speed_y_q = 0
            end
            local gspeed = p:tunable("speed_x_q") or 256
            if band(p.move_state, 0x80) ~= 0 then
                gspeed = p:tunable("underwater_speed_x_q") or 128
            end
            p.ground_speed_q = gspeed
            if band(p.move_state, 1) ~= 0 then
                p.ground_speed_q = -p.ground_speed_q
                p.speed_x_q = p.ground_speed_q
                p.move_u8_1 = 0x80
            else
                p.speed_x_q = p.ground_speed_q
                p.move_u8_1 = 0
            end
            p.move2_s16_1 = p:tunable("duration") or 240
            p.air_action_phase = 1
            p:set_anim("swim_dash")
            p:set_boost(false)
            p.angle = 0
            p.move_u8_3 = 0
            p.move_u8_4 = 0
            p:set_boost(false)
            p.move_u8_3 = bor(p.move_u8_3, 4)
            p.move_state = band(bor(p.move_state, 0x40004), bnot(8))
            p:set_state("tails.swim_dash_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateDashSwim: Tails underwater swim-dash update.
    ["tails.swim_dash_update"] = {
        sound_events = { "swim" },
        tunables = {
            flap_cap_q = -256,   -- -Q(1)
            flap_accel_q = 32,   -- Q(32/256)
            gravity_q = 8,
            dash_duration = 60,  -- 0x3C
            dash_speed_x_q = 768, -- Q(3)
        },
        on_update = function(p)
            local flap_cap = p:tunable("flap_cap_q") or -256
            local flap_accel = p:tunable("flap_accel_q") or 32
            local grav = p:tunable("gravity_q") or 8
            local dash_duration = p:tunable("dash_duration") or 60
            local dash_speed_x = p:tunable("dash_speed_x_q") or 768

            if p.move_u8_4 == 0 then
                swim_dash_steer(p, dash_duration, dash_speed_x)
            else
                p.move_u8_4 = p.move_u8_4 - 1
                if p.move_u8_4 == 0 then
                    p.anim_step = 0
                end
            end

            if p.move2_s16_1 ~= 0 then
                p.move2_s16_1 = p.move2_s16_1 - 1
            end
            if p.air_action_phase ~= 1 then
                if p.speed_y_q < flap_cap then
                    p.air_action_phase = 1
                else
                    p.speed_y_q = p.speed_y_q - flap_accel
                    local next_f = u8(p.air_action_phase + 1)
                    p.air_action_phase = next_f
                    if next_f == 0x20 then
                        p.air_action_phase = 1
                    end
                end
            else
                if p:pressed("jump") and p.speed_y_q >= flap_cap and p.move2_s16_1 ~= 0 then
                    p.air_action_phase = 2
                end
                p.speed_y_q = p.speed_y_q + grav
            end

            update_swim_dash_anim(p)

            if not check_bounds(p) then
                p:move()
                swim_dash_collide(p)
                check_exit_water_to_fly(p)
            end
        end,
    },

    -- PlayerTails_StartTailAttack: Tails tail-swipe ground attack entry.
    ["tails.tail_swipe"] = {
        no_itembox_bounce = true,
        sound_events = { "tail_swipe" },
        on_update = function(p)
            reset_action_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, 0x8000)
            p:set_anim("atk_neutral_a")
            p:sound("tail_swipe")
            p:set_state("tails.tail_swipe_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateTailAttack: Tails tail-swipe ground attack update.
    ["tails.tail_swipe_update"] = {
        no_itembox_bounce = true,
        on_update = function(p)
            if p.anim_done then
                p:set_state("shared.ground")
            end

            local neg = p.ground_speed_q < 0
            local qspeed = abs_int(p.ground_speed_q) - 32
            if qspeed < 0 then
                p.ground_speed_q = 0
            elseif neg then
                p.ground_speed_q = -qspeed
            else
                p.ground_speed_q = qspeed
            end

            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_steep_ground(p)
                if band(p.move_state, 4) ~= 0 then
                    p:set_state("airborne_spin_ball")
                end
            end
        end,
    },

    -- PlayerTails_StartTailSpin: Tails tail-spin ground attack entry.
    ["tails.tail_spin"] = {
        sound_events = { "tail_spin" },
        tunables = {
            tap_window = 30,
        },
        on_update = function(p)
            reset_action_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, 0x8000)
            p:set_anim("atk_neutral_b")
            p.move2_s16_1 = 0
            p.move2_s16_2 = p:tunable("tap_window") or 30
            p:sound("tail_spin")
            p:set_state("tails.tail_spin_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateTailSpin: Tails tail-spin ground attack update.
    ["tails.tail_spin_update"] = {
        sound_events = { "tail_spin" },
        tunables = {
            max_frames = 179,   -- 0xB3
            tap_window = 30,    -- 0x1E
            dizzy_frames = 120,
        },
        on_update = function(p)
            p.move2_s16_2 = p.move2_s16_2 - 1
            p.move2_s16_1 = p.move2_s16_1 + 1

            if p.move2_s16_2 == 0 then
                p.anim_step = 2
                p.force_anim_restart = true
                p:set_state("tails.tail_spin_end")
                p.move2_s16_1 = 0
                p:stop_sound("tail_spin")
                return
            end
            if p.move2_s16_1 > (p:tunable("max_frames") or 179) then
                local dizzy = p:tunable("dizzy_frames") or 120
                p.anim_step = 1
                p.force_anim_restart = true
                p:stop_sound("tail_spin")
                p:set_state("tails.tail_spin_dizzy")
                p.move2_s16_2 = dizzy
                return
            end
            if p:pressed("attack") then
                p.move2_s16_2 = p:tunable("tap_window") or 30
            end

            local neg = p.ground_speed_q < 0
            local qspeed = abs_int(p.ground_speed_q)
            if qspeed < 1024 then -- Q(4)
                qspeed = qspeed - 16
            else
                qspeed = qspeed - 64
            end
            if qspeed < 0 then
                p.ground_speed_q = 0
            elseif neg then
                p.ground_speed_q = -qspeed
            else
                p.ground_speed_q = qspeed
            end

            local keys = p.keys
            if band(keys, DPAD_SIDEWAYS) ~= 0 then
                if band(keys, DPAD_LEFT) ~= 0 then
                    p.ground_speed_q = p.ground_speed_q - 16
                else
                    p.ground_speed_q = p.ground_speed_q + 16
                end
            end

            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                slip_off_steep_ground(p)
            end
        end,
    },

    -- PlayerTails_StateTailSpinEnd: Tails tail-spin recovery/end.
    ["tails.tail_spin_end"] = {
        on_update = function(p)
            if p.anim_done then
                p:set_state("shared.ground")
            end
            tail_spin_decel_and_move(p)
        end,
    },

    -- PlayerTails_StateTailSpinRecovery: Tails tail-spin dizzy recovery.
    ["tails.tail_spin_dizzy"] = {
        on_update = function(p)
            p.move2_s16_2 = p.move2_s16_2 - 1
            if p.move2_s16_2 == 0 then
                p.anim_step = 3
                p.force_anim_restart = true
                p:set_state("tails.tail_spin_end")
                return
            end
            tail_spin_decel_and_move(p)
        end,
    },

    -- PlayerTails_StartAirTailAttack: Tails air attack entry.
    ["tails.air_attack"] = {
        sound_events = { "air_attack" },
        on_update = function(p)
            reset_action_flags(p)
            p.move_state = bor(p.move_state, 0x8006)
            p:move_shape("curled", "feet")
            p:set_anim("atk_air")
            p.anim_done = false
            p:sound("air_attack")
            p:set_state("tails.air_attack_update")
            p:run_state()
        end,
    },

    -- PlayerTails_StateAirTailAttack: Tails air attack update.
    ["tails.air_attack_update"] = {
        on_update = function(p)
            air_steer(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                p:collide_walls()
                relax_air_angle(p)
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if p.anim_done then
                    p.anim_done = false
                    p:set_anim("spin_jump_b")
                    p:show_slot("spin_jump_a")
                    p.anim_step = 1
                    p:move_shape("curled", "feet")
                    p:set_state("shared.airborne_update_no_tag_charge")
                end
            end
        end,
    },
}
