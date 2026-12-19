-- Sonic's moves (15 Sonic states + 4 Sonic/Amy shared air tricks) and their vanilla aliases.
-- Ported from src/game/sa3/stage/player.c for Step 3C4.
-- All arithmetic uses sa3.int so fixed-point Q24.8 behavior stays byte-identical to C.

local I = sa3.int.i
local Q = sa3.int.q
local s8 = sa3.int.s8
local u8 = sa3.int.u8
local s16 = sa3.int.s16
local band = sa3.int.band
local bor = sa3.int.bor
local bnot = sa3.int.bnot
local shl = sa3.int.shl

-- MoveState flags (include/constants/move_states.h)
local MS_FACING_LEFT  = 0x00000001
local MS_SPIN         = 0x00000002
local MS_IN_AIR       = 0x00000004
local MS_JUMPING      = 0x00000006
local MS_8            = 0x00000008
local MS_COLLIDING_ENT = 0x00000020
local MS_WATER        = 0x00000080
local MS_DEAD         = 0x00000100
local MS_1000         = 0x00001000
local MS_2000         = 0x00002000
local MS_ATTACK       = 0x00008000
local MS_GRAV_SWITCHED = 0x00010000
local MS_TAG_CHARGING = 0x00400000
local MS_TAG_CHARGED  = 0x00800000
local MS_1000000      = 0x01000000

-- Entry clear mask from Player_ClearTransientState / Player_StartUpTrickSonicAmy:
-- ~(20000000 | 2000000 | 1000000 | 800000 | 200000 | 80000 | 40000 | 20000
--   | 8000 | 4000 | 2000 | 1000 | 400 | 40 | 10 | 8 | 6) = 0xDC510BA1
local MS_ENTRY_KEEP = 0xDC510BA1

-- GBA D-pad bitmasks (include/gba/io_reg.h)
local DPAD_RIGHT = 0x0010
local DPAD_LEFT  = 0x0020
local DPAD_UP    = 0x0040
local DPAD_DOWN  = 0x0080

-- Tag action timing constants (include/game/parameters/player.h)
local TAG_ACTION_INPUT_WINDOW    = 30
local TAG_ACTION_CHARGE_DURATION = 60

-- Common move-entry reset (Player_ClearTransientState)
local function reset_entry(p)
    if sa3.stage.mode ~= "mp_single_pack" and band(p.move_state, MS_1000) ~= 0 then
        p:stop_sound("se_281", "se.water_run")
    end
    p.move_state = band(p.move_state, MS_ENTRY_KEEP)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- Apply physics kernel event returned by collide_air / collide_ground (PlayerPhys_ApplyEvent)
local function apply_phys_event(p, ev)
    if ev == nil then
        return
    elseif ev == "land" then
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

-- World edge clamping and death pit check (Player_EnforceStageBounds)
local function clamp_bounds_and_pit(p)
    local qx = p.x_q
    local qy = p.y_q
    local result = false

    if band(p.move_state, MS_DEAD) ~= 0 then
        return true
    end

    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = bor(p.move_state, MS_DEAD)
        if band(p.move_state, MS_WATER) ~= 0 then
            p.speed_y_q = -0x2A0
        else
            p.speed_y_q = -0x4E0
        end
        if band(p.move_state, MS_GRAV_SWITCHED) ~= 0 then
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
    local lo_x = shl(min_x + 12, 8)
    local hi_x = shl(max_x, 8) - 0xB00 - 1
    if qx < lo_x then
        qx = lo_x
    elseif qx > hi_x then
        qx = hi_x
    end

    local lo_y = shl(min_y, 8)
    local hi_y = shl(max_y, 8) - 1
    if qy < lo_y then
        qy = lo_y
    elseif qy > hi_y then
        qy = hi_y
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

-- Air horizontal steering (Player_ApplyAirSteering)
local function air_steer(p)
    local accel = p.air_accel_q
    local max_spd = p.max_speed_q
    if not p:anim_is("hit") then
        if band(p.move_state, MS_8) == 0 then
            local qspeed = p.speed_x_q
            if band(p.keys, DPAD_LEFT) ~= 0 then
                if band(p.move_state, MS_2000) == 0 then
                    p.move_state = bor(p.move_state, MS_FACING_LEFT)
                end
                qspeed = s16(qspeed - accel)
                if qspeed < -max_spd then
                    qspeed = s16(qspeed + accel)
                    if qspeed > -max_spd then
                        qspeed = s16(-max_spd)
                    end
                end
            elseif band(p.keys, DPAD_RIGHT) ~= 0 then
                if band(p.move_state, MS_2000) == 0 then
                    p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
                end
                qspeed = s16(qspeed + accel)
                if qspeed > max_spd then
                    qspeed = s16(qspeed - accel)
                    if qspeed < max_spd then
                        qspeed = s16(max_spd)
                    end
                end
            end
            p.speed_x_q = qspeed
        end
    end
end

-- Relax angle toward 0 while airborne (Player_LevelAirRotation)
local function air_angle_relax(p)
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

-- Landed on an object while in an air state (Player_LandOnObjectIfStanding)
local function check_landed_on_object(p)
    if band(p.move_state, bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_COLLIDING_ENT then
        p:land_event()
        if sa3.stage.mode ~= "mp_single_pack" and band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            p:set_state("tag.hold_walk")
        else
            p:set_state("shared.ground")
        end
        p.ground_speed_q = p.speed_x_q
        p.angle = 0
    end
end

-- Slip off steep walls/ceilings when ground speed drops below Q(1.875) (Player_SlipOnSteepSlope)
local function check_steep_slip(p)
    if p.wall_lock_frames ~= 0 then
        p.wall_lock_frames = s16(p.wall_lock_frames - 1)
    elseif band(p.angle + 0x20, 0xC0) ~= 0 then
        local gs = p.ground_speed_q
        if gs < 0 then
            gs = -gs
        end
        if gs < 0x1E0 then
            p:set_state("shared.airborne_keep_anim")
            p.wall_lock_frames = 30
        end
    end
end

-- Air animation phase stepping (PlayerAnim_UpdateJumpPhase)
local function air_anim_step(p)
    local step = p.anim_step
    if p:anim_is("spin_jump_a") or p:anim_is("spin_jump_b") then
        if step == 0 and p.anim_done and (p:anim_index_is("spin_jump_a") or p:anim_index_is("spin_jump_b")) then
            p.anim_step = 1
            p.move_state = bor(p.move_state, MS_SPIN)
            p:move_shape("curled", "centre")
            return
        end
        if p.speed_y_q <= 0 or step ~= 1 then
            return
        end
        if p:anim_index_is("spin_jump_a") or p:anim_index_is("spin_jump_b") then
            local dist
            if band(p.move_state, MS_GRAV_SWITCHED) ~= 0 then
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
        if band(p.move_state, MS_GRAV_SWITCHED) ~= 0 then
            dist = sa3.terrain.probe_far(I(p.y_q) - p.half_height, I(p.x_q), p.layer, -8)
        else
            dist = sa3.terrain.probe_far(I(p.y_q) + p.half_height, I(p.x_q), p.layer, 8)
        end
        if p:anim_index_is("jump_tag_action") and step == 0 then
            p.anim_step = 1
            return
        end
        if step == 1 and p:anim_index_is("jump_tag_action") and p.anim_done then
            p.anim_step = 2
            return
        end
        if dist <= 32 and band(p.move_state, MS_TAG_CHARGED) == 0 then
            p:show_slot("landing_tag_action")
            p.anim_step = 0
        end
    end
end

-- Air trick dispatch on quick R tap (Player_TryStartAirTrick)
local function try_air_trick(p)
    if p:can_air_trick() and band(p.move_state, MS_IN_AIR) ~= 0 and band(p.ability_bits, 0x800000) ~= 0 then
        local mv = p:bound_move("trick")
        local ev
        if band(p.keys, DPAD_UP) ~= 0 then
            ev = "trick_up"
        elseif band(p.keys, DPAD_DOWN) ~= 0 then
            ev = "trick_down"
        else
            ev = "trick_neutral"
        end
        p:sound("voice.trick")
        p:sound(ev)
        if mv then
            p:set_state(mv)
        end
    end
end

-- Release partner's tag action (PlayerTag_ExecuteTagAction)
local function release_tag_action(p)
    local partner = p.partner
    local in_air = band(p.move_state, MS_IN_AIR) ~= 0
    p:sound(in_air and "tag_air" or "tag_ground")
    partner.layer = p.layer
    partner.move_state = bor(
        band(partner.move_state, bnot(MS_GRAV_SWITCHED)),
        band(p.move_state, MS_GRAV_SWITCHED)
    )
    p:invoke_tag_action(in_air)
end

-- Tag-action charge / release / air-trick button handler (PlayerTag_HandleChargeInput)
local function check_tag_charge_or_trick(p)
    if sa3.stage.mode == "mp_single_pack" then
        return false
    end
    local lvl = sa3.stage.level
    if lvl == 1 or lvl == 11 then
        return false
    end

    if p:button("trick") then
        if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
            return true
        end
        if p.tag_delay < TAG_ACTION_INPUT_WINDOW then
            p.tag_delay = s16(p.tag_delay + 1)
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
                p.move_state = band(p.move_state, bnot(bor(MS_TAG_CHARGING, MS_8, MS_SPIN)))
                p.move_state = bor(p.move_state, MS_TAG_CHARGED)
                p.tag_charge = 0
                return true
            end
        end
    else
        if band(p.ability_bits, 0x800000) ~= 0
            and p.launched_into_air
            and p.tag_delay ~= 0
            and p.tag_delay < TAG_ACTION_INPUT_WINDOW
        then
            p.launched_into_air = false
            p.tag_delay = 0
            try_air_trick(p)
        else
            p.tag_delay = 0
            if band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                local partner = p.partner
                release_tag_action(p)
                if partner then
                    partner.move_state = band(partner.move_state, bnot(bor(MS_TAG_CHARGED, MS_1000000)))
                end
                p.move_state = band(p.move_state, bnot(bor(MS_TAG_CHARGED, MS_1000000)))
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

-- ---------- Move definitions (19 Sonic states + 3 vanilla aliases) ----------

-- 1. sonic.air_dash (PlayerSonic_StartJumpDash): runs immediately on enter; redirects to homing attack if a target is locked.
local function air_dash_enter(p)
    if p.homing_target ~= 0xFFFFFFFF then
        p:set_state("shared.homing_attack")
        return
    end

    local boost_x = Q(p:tunable("boost_x"))
    local max_x = Q(p:tunable("max_x"))
    local speed_y = Q(p:tunable("speed_y"))
    local startup_frames = p:tunable("startup_frames")

    reset_entry(p)
    p.anim_done = false
    p.move_state = bor(p.move_state, MS_IN_AIR, MS_SPIN)
    p:move_shape("curled", "centre")
    p:set_anim("jump_dash")
    p.anim_step = 0
    p.angle = 0

    if band(p.move_state, MS_FACING_LEFT) ~= 0 then
        if p.speed_x_q > -boost_x then
            local vx = s16(p.speed_x_q - boost_x)
            if vx < -max_x then
                vx = s16(-max_x)
            elseif vx > -boost_x then
                vx = s16(-boost_x)
            end
            p.speed_x_q = vx
        end
    elseif p.speed_x_q < boost_x then
        local vx = s16(p.speed_x_q + boost_x)
        if vx > max_x then
            vx = s16(max_x)
        elseif vx < boost_x then
            vx = s16(boost_x)
        end
        p.speed_x_q = vx
    end

    p.speed_y_q = speed_y
    p.idle_frames = startup_frames
    p:sound("air_dash")
    p:set_state("sonic.air_dash_update")
    p:run_state()
end

local move_air_dash = {
    slots = { "jump_dash" },
    sound_events = { "air_dash" },
    tunables = {
        boost_x = 4.0,
        max_x = 6.0,
        speed_y = -1.5,
        startup_frames = 4,
    },
    on_enter = air_dash_enter,
    on_update = air_dash_enter,
}

-- 2. sonic.air_dash_update (PlayerSonic_StateJumpDash)
local move_air_dash_update = {
    tunables = {
        hold_frames = 20,
    },
    on_update = function(p)
        if p.anim_step ~= 0 then
            if p.anim_step == 1 then
                local c = s16(p.idle_frames - 1)
                p.idle_frames = c
                if c == 0 then
                    p.anim_step = p.anim_step + 1
                    p:move_shape("standing", "centre")
                    p.move_state = band(p.move_state, bnot(MS_SPIN))
                    p.anim_done = false
                    p:set_state("shared.airborne_keep_anim")
                    return
                end
            end
        else
            local c = s16(p.idle_frames - 1)
            p.idle_frames = c
            if c == 0 then
                p.anim_step = p.anim_step + 1
                p.idle_frames = p:tunable("hold_frames")
            end
        end

        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)
            if band(p.move_state, MS_IN_AIR) == 0 then
                p:set_state("shared.ground")
            end
        end
    end,
}

-- 3. sonic.somersault / sonic.skid_attack (PlayerSonic_StartSomersault)
local move_somersault = {
    slots = { "atk_neutral_a" },
    sound_events = { "ground_slide" },
    no_itembox_bounce = true,
    tunables = {
        speed = 3.0,
    },
    on_update = function(p)
        local spd = Q(p:tunable("speed"))
        reset_entry(p)
        p.anim_done = false
        p:move_shape("standing", "feet")
        p.move_state = bor(p.move_state, MS_ATTACK)
        p:set_anim("atk_neutral_a")
        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            p.ground_speed_q = s16(-spd)
        else
            p.ground_speed_q = s16(spd)
        end
        p.dust_spawn_counter = 0
        p:set_state("sonic.skid_attack_update")
        p:run_state()
    end,
}

-- 4. sonic.skid_attack_strong (PlayerSonic_StartFireSomersault)
local move_skid_attack_strong = {
    slots = { "atk_neutral_b" },
    sound_events = { "skid_attack_strong" },
    no_itembox_bounce = true,
    break_tier = 2,
    tunables = {
        speed = 5.0,
    },
    on_update = function(p)
        local spd = Q(p:tunable("speed"))
        reset_entry(p)
        p.anim_done = false
        p:move_shape("standing", "feet")
        p.move_state = bor(p.move_state, MS_ATTACK)
        p:set_anim("atk_neutral_b")
        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            p.ground_speed_q = s16(-spd)
        else
            p.ground_speed_q = s16(spd)
        end
        p.dust_spawn_counter = 0xFF
        p:set_state("sonic.skid_attack_update")
        p:run_state()
    end,
}

-- 5. sonic.skid_attack_update (PlayerSonic_StateSomersault)
local move_skid_attack_update = {
    no_itembox_bounce = true,
    tunables = {
        decel_q = 14,
        slide_frames = 32,
        strong_slide_frames = 64,
    },
    on_update = function(p)
        local decel = p:tunable("decel_q")
        local slide_frames = p:tunable("slide_frames")
        local strong_slide_frames = p:tunable("strong_slide_frames")

        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            local gs = s16(p.ground_speed_q + decel)
            if gs > 0 then
                gs = 0
            end
            p.ground_speed_q = gs
        else
            local gs = s16(p.ground_speed_q - decel)
            if gs < 0 then
                gs = 0
            end
            p.ground_speed_q = gs
        end

        if p.anim_done or p.ground_speed_q == 0 then
            p.anim_step = 1
            p.force_anim_restart = true
            p:set_state("sonic.skid_attack_slide")
            if s8(p.dust_spawn_counter) == -1 then
                p:sound("skid_attack_strong")
                p.idle_frames = strong_slide_frames
            else
                p:sound("ground_slide")
                p.idle_frames = slide_frames
            end
        end

        if not clamp_bounds_and_pit(p) then
            p:ground_to_air_speed()
            p:move()
            p:collide_walls()
            apply_phys_event(p, p:collide_ground())
            check_steep_slip(p)
            if band(p.move_state, MS_IN_AIR) ~= 0 then
                p:set_state("airborne_spin_ball")
                p:stop_sound("skid_attack_strong")
                p:stop_sound("ground_slide")
            end
        end
    end,
}

-- 6. sonic.skid_attack_slide (PlayerSonic_StateSomersaultSlide)
local move_skid_attack_slide = {
    tunables = {
        decel_q = 14,
    },
    on_update = function(p)
        local decel = p:tunable("decel_q")
        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            local gs = s16(p.ground_speed_q + decel)
            if gs > 0 then
                gs = 0
            end
            p.ground_speed_q = gs
        else
            local gs = s16(p.ground_speed_q - decel)
            if gs < 0 then
                gs = 0
            end
            p.ground_speed_q = gs
        end

        local prev = p.idle_frames
        p.idle_frames = s16(prev - 1)
        if prev == 0 then
            p.anim_step = 2
            p.force_anim_restart = true
            p.ground_speed_q = 0
            p:set_state("sonic.skid_attack_recover")
        end

        if not clamp_bounds_and_pit(p) then
            p:ground_to_air_speed()
            p:move()
            p:collide_walls()
            apply_phys_event(p, p:collide_ground())
            check_steep_slip(p)
            if band(p.move_state, MS_IN_AIR) ~= 0 then
                p:set_state("airborne_spin_ball")
                p:stop_sound("skid_attack_strong")
                p:stop_sound("ground_slide")
            end
            if s8(p.dust_spawn_counter) ~= -1 and band(p.ability_bits, 0x18) == 0 then
                local b = band(p.dust_spawn_counter + 1, 0xF)
                p.dust_spawn_counter = b
                if band(b, 0x7) == 7 then
                    p:effect("run_dust")
                end
            end
        end
    end,
}

-- 7. sonic.skid_attack_recover (PlayerSonic_StateSomersaultRecover)
local move_skid_attack_recover = {
    on_update = function(p)
        if p.anim_done then
            p:set_state("shared.ground")
        end

        if not clamp_bounds_and_pit(p) then
            p:ground_to_air_speed()
            p:move()
            p:collide_walls()
            apply_phys_event(p, p:collide_ground())
            check_steep_slip(p)
        end
    end,
}

-- 8. sonic.air_attack (PlayerSonic_StartAirAttack)
local move_air_attack = {
    slots = { "atk_air" },
    sound_events = { "air_attack" },
    effects = { "air_attack" },
    tunables = {
        duration_frames = 16,
    },
    on_update = function(p)
        local duration = p:tunable("duration_frames")
        reset_entry(p)
        p.anim_done = false
        p:move_shape("curled", "feet")
        p.move_state = bor(p.move_state, MS_ATTACK, MS_JUMPING)
        p:set_anim("atk_air")
        p.idle_frames = duration
        p:sound("air_attack")
        p:effect("air_attack")
        p:set_state("sonic.air_attack_update")
        p:run_state()
    end,
}

-- 9. sonic.air_attack_update (PlayerSonic_StateAirAttack)
local move_air_attack_update = {
    on_update = function(p)
        air_anim_step(p)
        air_steer(p)

        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            air_angle_relax(p)
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)

            local c = s16(p.idle_frames - 1)
            p.idle_frames = c
            if c == 0 then
                p:set_state("shared.airborne_update")
            end
        end
    end,
}

-- 10. sonic.trick_up (PlayerSonic_EnterUpwardDash)
local move_trick_up = {
    slots = { "upper_dash" },
    sound_events = { "upper_dash" },
    tunables = {
        speed_y = -5.0,
    },
    on_update = function(p)
        local speed_y = Q(p:tunable("speed_y"))
        reset_entry(p)
        p.anim_done = false
        p:move_shape("curled", "feet")
        p.move_state = bor(p.move_state, MS_ATTACK, MS_JUMPING)
        p:set_anim("upper_dash")
        p.speed_x_q = 0
        p.speed_y_q = speed_y
        p:sound("upper_dash")
        p:set_state("sonic.trick_up_update")
        p:run_state()
    end,
}

-- 11. sonic.trick_up_update (PlayerSonic_StateTrickUp)
local move_trick_up_update = {
    on_update = function(p)
        if p.anim_done then
            if p.anim_step == 0 then
                p.anim_step = p.anim_step + 1
            end
        end

        air_anim_step(p)

        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            air_angle_relax(p)
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)
            if p.speed_y_q > 0 then
                p.anim_step = 2
                p.move_state = band(p.move_state, bnot(bor(MS_ATTACK, MS_SPIN)))
                p:set_state("shared.airborne_keep_anim")
            end
        end
    end,
}

-- 12. sonic.bound_attack (PlayerSonic_EnterBoundAttack)
local move_bound_attack = {
    slots = { "trick_down" },
    sound_events = { "bound_bounce" },
    effects = { "bound_attack" },
    on_update = function(p)
        reset_entry(p)
        p.anim_done = false
        p:move_shape("curled", "feet")
        p.move_state = bor(p.move_state, MS_ATTACK, MS_IN_AIR)
        p:set_anim("trick_down")
        p.speed_x_q = 0
        p.speed_y_q = 0
        p:effect("bound_attack")
        p:set_state("sonic.bound_attack_update")
        p:run_state()
    end,
}

-- 13. sonic.bound_attack_update (PlayerSonic_StateBoundAttackWindup)
local move_bound_attack_update = {
    tunables = {
        fall_speed_y = 3.0,
    },
    on_update = function(p)
        if not clamp_bounds_and_pit(p) then
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)

            if p.anim_done then
                if p.anim_step == 0 then
                    local fall_vy = Q(p:tunable("fall_speed_y"))
                    p.anim_step = p.anim_step + 1
                    p.speed_x_q = 0
                    p.speed_y_q = fall_vy
                    p:set_state("sonic.bound_attack_fall")
                end
            end
        end
    end,
}

-- 14. sonic.bound_attack_fall (PlayerSonic_StateBoundAttackDive)
local move_bound_attack_fall = {
    tunables = {
        bounce_speed_y = -4.5,
    },
    on_update = function(p)
        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            air_angle_relax(p)
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)
            if band(p.move_state, MS_IN_AIR) == 0 then
                local bounce_vy = Q(p:tunable("sonic.bound_attack_fall.bounce_speed_y"))
                p.speed_x_q = 0
                p.speed_y_q = bounce_vy
                p:set_state("sonic.bound_attack_bounce")
                p:sound("bound_bounce")
            end
        end
    end,
}

-- 15. sonic.bound_attack_bounce (PlayerSonic_StateBoundAttackRebound)
local move_bound_attack_bounce = {
    on_update = function(p)
        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            air_angle_relax(p)
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)

            if p.speed_y_q > 0 then
                p.anim_step = 2
                p:move_shape("standing", "centre")
                p:set_state("shared.airborne_keep_anim")
            end
        end
    end,
}

-- 16. sonic.air_trick_up / amy.air_trick_up (Player_StartUpTrickSonicAmy — Sonic & Amy up air trick)
local move_air_trick_up = {
    slots = { "trick_up" },
    tunables = {
        speed_y = -4.875,
        underwater_speed_y = -2.625,
    },
    on_update = function(p)
        local vy
        if band(p.move_state, MS_WATER) ~= 0 then
            vy = Q(p:tunable("underwater_speed_y"))
        else
            vy = Q(p:tunable("speed_y"))
        end

        reset_entry(p)
        p.move_state = bor(band(p.move_state, bnot(MS_COLLIDING_ENT)), MS_IN_AIR)
        p:move_shape("standing", "feet")
        p:set_anim("trick_up")
        p.speed_x_q = 0
        p.speed_y_q = vy
        p.anim_done = false
        p:set_state("sonic.air_trick_up_update")
        p:run_state()
    end,
}

-- 17. sonic.air_trick_up_update (PlayerState_UpTrickSonicAmy)
local move_air_trick_up_update = {
    on_update = function(p)
        if not check_tag_charge_or_trick(p) then
            if p.anim_step == 0 and p.anim_done then
                p.anim_step = 1
            elseif p.anim_step == 1 and p.speed_y_q >= 0 then
                p.anim_done = false
                p.anim_step = 2
            end
            air_steer(p)

            if not clamp_bounds_and_pit(p) then
                p:apply_gravity()
                p:move()
                air_angle_relax(p)
                apply_phys_event(p, p:collide_air())
                check_landed_on_object(p)
            end
        end
    end,
}

-- 18. sonic.trick_neutral / amy.trick_neutral (Player_StartTrickSideSonicAmy — Sonic & Amy neutral air trick)
local move_trick_neutral = {
    tunables = {
        boost_x = 3.0,
        max_x = 5.0,
        speed_y = -1.0,
    },
    on_update = function(p)
        local boost_x = Q(p:tunable("boost_x"))
        local max_x = Q(p:tunable("max_x"))
        local speed_y = Q(p:tunable("speed_y"))

        reset_entry(p)
        p.anim_done = false
        p:move_shape("standing", "centre")

        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            if p.speed_x_q > -boost_x then
                local vx = s16(p.speed_x_q - boost_x)
                if vx < -max_x then
                    vx = s16(-max_x)
                end
                p.speed_x_q = vx
            end
        else
            if p.speed_x_q < boost_x then
                local vx = s16(p.speed_x_q + boost_x)
                if vx > max_x then
                    vx = s16(max_x)
                end
                p.speed_x_q = vx
            end
        end

        p.speed_y_q = speed_y
        p.move_state = bor(p.move_state, MS_ATTACK, MS_IN_AIR)
        local trick_slot = p:ability_slot("trick_neutral")
        if trick_slot ~= nil then
            p:set_anim(trick_slot)
            p:effect("hearts_hammer_swirl")
        end
        p:set_state("sonic.trick_neutral_update")
        p:run_state()
    end,
}

-- 19. sonic.trick_neutral_update (PlayerState_TrickSideSonicAmy)
local move_trick_neutral_update = {
    on_update = function(p)
        if p.anim_done and p.anim_step == 0 then
            p.anim_step = 1
        end
        air_anim_step(p)
        air_steer(p)

        if not clamp_bounds_and_pit(p) then
            p:apply_gravity()
            p:move()
            air_angle_relax(p)
            apply_phys_event(p, p:collide_air())
            check_landed_on_object(p)
        end
    end,
}

return {
    ["sonic.air_dash"]            = move_air_dash,
    ["sonic.air_dash_update"]     = move_air_dash_update,
    ["sonic.somersault"]          = move_somersault,
    ["sonic.skid_attack"]         = move_somersault, -- vanilla alias for sonic.somersault
    ["sonic.skid_attack_strong"]  = move_skid_attack_strong,
    ["sonic.skid_attack_update"]  = move_skid_attack_update,
    ["sonic.skid_attack_slide"]   = move_skid_attack_slide,
    ["sonic.skid_attack_recover"] = move_skid_attack_recover,
    ["sonic.air_attack"]          = move_air_attack,
    ["sonic.air_attack_update"]   = move_air_attack_update,
    ["sonic.trick_up"]            = move_trick_up,
    ["sonic.trick_up_update"]     = move_trick_up_update,
    ["sonic.bound_attack"]        = move_bound_attack,
    ["sonic.bound_attack_update"] = move_bound_attack_update,
    ["sonic.bound_attack_fall"]   = move_bound_attack_fall,
    ["sonic.bound_attack_bounce"] = move_bound_attack_bounce,
    ["sonic.air_trick_up"]        = move_air_trick_up,
    ["amy.air_trick_up"]          = move_air_trick_up, -- shared Sonic/Amy up trick
    ["sonic.air_trick_up_update"] = move_air_trick_up_update,
    ["sonic.trick_neutral"]       = move_trick_neutral,
    ["amy.trick_neutral"]         = move_trick_neutral, -- shared Sonic/Amy neutral trick
    ["sonic.trick_neutral_update"] = move_trick_neutral_update,
}
