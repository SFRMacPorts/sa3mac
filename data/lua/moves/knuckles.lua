-- Knuckles's moves (33 states): glide, swim, wall attach / climb / climb over ledge / jump off /
-- wall spin dash, rising punch, knucklehead, punch combo, uppercut, drill claw, and water float.
--
-- Every position and speed uses Q24.8 integer units via `sa3.int` so gameplay is byte-identical
-- to the original GBA logic. Animation slots, collision shapes, and sound events are all named
-- so any character borrowing a move uses its own poses, boxes, sounds, and `tuning` values.

local I = sa3.int
local band, bor, bxor, bnot = I.band, I.bor, I.bxor, I.bnot
local asr, lsr, shl = I.asr, I.lsr, I.shl
local s8, u8, u16 = I.s8, I.u8, I.u16
local q, i, qmul = I.q, I.i, I.qmul
local cos24_8 = I.cos24_8

-- MoveState bit flags (include/constants/move_states.h)
local MS_FACING_LEFT         = 0x00000001
local MS_2                   = 0x00000002
local MS_IN_AIR              = 0x00000004
local MS_JUMPING             = 0x00000006
local MS_10                  = 0x00000010
local MS_COLLIDING_ENT       = 0x00000020
local MS_40                  = 0x00000040
local MS_UNDERWATER          = 0x00000080
local MS_DEAD                = 0x00000100
local MS_1000                = 0x00001000
local MS_8000                = 0x00008000
local MS_GRAVITY_SWITCHED    = 0x00010000
local MS_40000               = 0x00040000
local MS_TAG_ACTION_CHARGING = 0x00400000
local MS_TAG_ACTION_CHARGED  = 0x00800000
local MS_2000000             = 0x02000000
local MS_20000000            = 0x20000000

-- Bits cleared on move entry (Player_ClearTransientState)
local MS_RESET_KEEP = bnot(0x23AEF45E)

-- GBA D-Pad bit masks
local DPAD_RIGHT    = 0x0010
local DPAD_LEFT     = 0x0020
local DPAD_UP       = 0x0040
local DPAD_DOWN     = 0x0080
local DPAD_VERTICAL = 0x00C0

-- ============================== Shared Helpers ==============================

-- Maps physics kernel events to state transitions (PlayerPhys_ApplyEvent).
local function apply_phys_event(p, ev)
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

-- Standard move-entry flag reset (Player_ClearTransientState).
local function reset_move_flags(p)
    if sa3.stage.mode ~= "mp_single_pack" then
        if band(p.move_state, MS_1000) ~= 0 then
            p:stop_sound("grind_loop", "se.water_run")
        end
    end
    p.move_state = band(p.move_state, MS_RESET_KEEP)
    p.reserved_2b_bit5 = false
    p.air_action_phase = 0
    p.reserved_99 = 0
    p.reserved_9a = 0
    p.cam_offset_y_q = 0
end

-- Stage boundary clamp and bottomless pit death check (Player_EnforceStageBounds).
local function check_bounds(p)
    local qx = p.x_q
    local qy = p.y_q
    local result = false

    if band(p.move_state, MS_DEAD) ~= 0 then
        return true
    end

    local min_x, min_y, max_x, max_y = sa3.camera.player_bounds()

    if p:below_stage() then
        p.move_state = bor(p.move_state, MS_DEAD)
        if band(p.move_state, MS_UNDERWATER) ~= 0 then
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
        result = true
    end

    local prev_x, prev_y = qx, qy
    local lo_x = shl(min_x + 12, 8)
    local hi_x = shl(max_x, 8) - shl(11, 8) - 1
    local lo_y = shl(min_y, 8)
    local hi_y = shl(max_y, 8) - 1

    if qx < lo_x then qx = lo_x elseif qx > hi_x then qx = hi_x end
    if qy < lo_y then qy = lo_y elseif qy > hi_y then qy = hi_y end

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

-- Slip off steep walls/ceilings when ground speed falls below Q(1.875) (Player_SlipOnSteepSlope).
local function check_slip(p)
    if p.wall_lock_frames ~= 0 then
        p.wall_lock_frames = p.wall_lock_frames - 1
    elseif band(u8(p.angle + 0x20), 0xC0) ~= 0 then
        local spd = p.ground_speed_q
        if spd < 0 then spd = -spd end
        if spd < 0x1E0 then
            p:set_state("shared.airborne_keep_anim")
            p.wall_lock_frames = 30
        end
    end
end

-- Transition to ground when landing on a solid object from an air state (Player_LandOnObjectIfStanding).
local function check_object_land(p)
    if band(p.move_state, bor(MS_COLLIDING_ENT, MS_IN_AIR)) == MS_COLLIDING_ENT then
        p:land_event()
        if sa3.stage.mode ~= "mp_single_pack" and band(p.move_state, MS_TAG_ACTION_CHARGED) ~= 0 then
            p:set_state("tag.hold_walk")
        else
            p:set_state("shared.ground")
        end
        p.ground_speed_q = p.speed_x_q
        p.angle = 0
    end
end

-- Relax player rotation toward 0 in air (Player_LevelAirRotation).
local function relax_air_angle(p)
    local a = s8(p.angle)
    if a < 0 then
        a = a + 2
        if a > 0 then a = 0 end
    elseif a > 0 then
        a = a - 2
        if a < 0 then a = 0 end
    end
    p.angle = a
end

-- Drop any active tag-action charge (PlayerTag_AbortCharge).
local function drop_tag_charge(p)
    local partner = p.partner
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if band(p.move_state, MS_TAG_ACTION_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = band(p.move_state, bnot(MS_TAG_ACTION_CHARGING))
    end
    if band(p.move_state, MS_TAG_ACTION_CHARGED) ~= 0 then
        p.move_state = band(p.move_state, bnot(MS_TAG_ACTION_CHARGED))
        partner.x_q = p.x_q
        partner.y_q = p.y_q
        partner.move_state = band(partner.move_state, 0xFEFFFFFF)
    end
end

-- Ground jump-button check (Player_TryJump).
local function check_jump_button(p)
    local ang = p.angle
    if p:pressed("jump") then
        local rc = p:ramp_contact()
        if rc ~= 2 then
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                ang = u8(u8(-s8(ang + 0x40)) - 0x40)
            end
            if p:clearance(u8(ang + 0x80)) > 3 then
                if sa3.stage.mode ~= "mp_single_pack" then
                    local next_state
                    if band(p.move_state, MS_TAG_ACTION_CHARGED) ~= 0 then
                        if rc ~= 0 then p.y_q = p.y_q - 0x200 end
                        next_state = "tag.hold_jump"
                    else
                        local ab = p.ability_bits
                        if band(ab, 0x40) ~= 0 then
                            if rc ~= 0 then p.y_q = p.y_q - 0x200 end
                            next_state = "shared.jump"
                        elseif band(ab, 6) == 4 and band(p.keys, DPAD_DOWN) ~= 0 then
                            next_state = "amy.leap"
                        else
                            if rc ~= 0 then p.y_q = p.y_q - 0x200 end
                            next_state = "shared.jump_no_spin"
                        end
                    end
                    p:set_state(next_state)
                else
                    if rc ~= 0 then p.y_q = p.y_q - 0x200 end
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

-- Water surface float steering (Player_UpdateSurfaceFloat).
local function water_float_steer(p)
    local res = 0
    local _, surface_y = sa3.stage.water_at(i(p.x_q), i(p.y_q) + p.half_height)
    local surface_q = shl(surface_y, 8)
    if p.y_q > surface_q or p.speed_y_q > 0 then
        p.speed_y_q = p.speed_y_q - 16
    else
        p.y_q = surface_q
        p.speed_y_q = 0
    end

    local keys = p.keys
    if band(keys, DPAD_RIGHT) ~= 0 then
        if band(p.move_state, MS_FACING_LEFT) ~= 0 then
            p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            p.speed_x_q = 0
            res = 3
        elseif p.speed_x_q < 0x100 then
            p.speed_x_q = p.speed_x_q + 8
            res = 1
        else
            res = 1
        end
    elseif band(keys, DPAD_LEFT) ~= 0 then
        if band(p.move_state, MS_FACING_LEFT) == 0 then
            p.move_state = bor(p.move_state, MS_FACING_LEFT)
            p.speed_x_q = 0
            res = 3
        else
            if p.speed_x_q > -0x100 then
                p.speed_x_q = p.speed_x_q - 8
            end
            res = 1
        end
    elseif band(keys, DPAD_UP) ~= 0 then
        p.speed_x_q = asr(p.speed_x_q, 1)
        if p.speed_y_q ~= 0 then
            p.speed_y_q = p.speed_y_q - 32
        end
        res = 2
    elseif band(keys, DPAD_DOWN) ~= 0 then
        res = 4
    else
        p.speed_x_q = asr(p.speed_x_q, 1)
    end

    apply_phys_event(p, p:collide_air())
    p.move_state = band(p.move_state, bnot(MS_40))
    return res
end

-- ============================== Knuckles Helpers ==============================

-- Immediate drop from glide/climb into glide_drop_fall (PlayerKnuckles_EnterDrop body).
local function enter_glide_drop_now(p)
    p:set_anim("glide_land")
    p:move_shape("standing", "centre")
    p.y_q = p.y_q - 0x500 -- -Q(5)
    p.move_state = band(bor(p.move_state, MS_IN_AIR), bnot(MS_20000000))
    p:set_state("knuckles.glide_drop_fall")
    p:run_state()
end

-- Shared glide / swim entry setup (PlayerKnuckles_InitGlideMotion).
local function glide_setup(p)
    p.move_state = band(p.move_state, bnot(MS_2))
    p:move_shape("glide", "centre")
    p.speed_y_q = p.speed_y_q + 0x180 -- Q(1.5)
    if p.speed_y_q < 0 then
        p.speed_y_q = 0
    end
    local spd = q(p:tunable("knuckles.glide.speed"))
    local ms = p.move_state
    if band(ms, MS_UNDERWATER) ~= 0 then
        spd = asr(spd, 1)
    end
    if band(ms, MS_FACING_LEFT) ~= 0 then
        spd = -spd
        p.ground_speed_q = spd
        p.speed_x_q = spd
        p.move_u8_1 = 0x80
    else
        p.ground_speed_q = spd
        p.speed_x_q = spd
        p.move_u8_1 = 0
    end
    p.angle = 0
    p.move_u8_3 = 0
    p:set_boost(false)
    p.move_u8_3 = bor(p.move_u8_3, 4)
    p.move_state = bor(p.move_state, 0x40004)
end

-- Per-frame glide/swim steering, speed ramp, and descent (PlayerKnuckles_UpdateGlideMotion).
local function glide_step(p)
    local spd = p.ground_speed_q
    if spd < 0 then spd = -spd end

    local dir_ang   = s8(p.move_u8_1)
    local base_spd  = q(p:tunable("knuckles.glide.speed"))
    local max_spd   = q(p:tunable("knuckles.glide.max_speed"))
    local turn_rate = p:tunable("knuckles.glide.turn_rate")
    local fall_spd  = q(p:tunable("knuckles.glide.fall_speed"))

    if spd < base_spd then
        spd = spd + 6
    elseif spd < max_spd and band(u8(dir_ang), 0x7F) == 0 then
        spd = spd + 3
    end

    if band(p.move_state, MS_UNDERWATER) ~= 0 then
        if spd > base_spd then
            spd = spd - 9
            if spd < base_spd then
                spd = base_spd
            end
        end
    end

    if s8(p.move_u8_1 + 0x40) <= 0 then
        p.ground_speed_q = -spd
    else
        p.ground_speed_q = spd
    end

    local keys = p.keys
    if band(keys, DPAD_LEFT) ~= 0 then
        if u8(dir_ang) ~= 0x80 then
            if dir_ang < 0 then
                dir_ang = s8(-dir_ang)
            end
            dir_ang = s8(dir_ang + turn_rate)
        end
    elseif band(keys, DPAD_RIGHT) ~= 0 then
        if dir_ang ~= 0 then
            if dir_ang > 0 then
                dir_ang = s8(-dir_ang)
            end
            dir_ang = s8(dir_ang + turn_rate)
        end
    else
        if band(u8(dir_ang), 0x7F) ~= 0 then
            dir_ang = s8(dir_ang + turn_rate)
        end
    end
    p.move_u8_1 = u8(dir_ang)

    local cos_v = cos24_8(band(u8(dir_ang) * 4, 1023))
    p.speed_x_q = qmul(cos_v, spd)

    if p.speed_y_q < fall_spd then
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

-- Glide terrain collision: ground slide, steep landing, or wall attach (PlayerKnuckles_UpdateGlideCollision).
local function glide_collide(p)
    p:collide_glide()
    if band(p.move_u8_3, 4) == 0 then
        if p.speed_x_q <= 0 then
            p.move_state = bor(p.move_state, MS_FACING_LEFT)
        else
            p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
        end
        if band(u8(p.angle + 0x20), 0xC0) ~= 0 then
            if s8(p.move_u8_1 + 0x40) <= 0 then
                p.move_state = bor(p.move_state, MS_FACING_LEFT)
            else
                p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
            end
            p.speed_y_q = 0
            p:land()
            p:set_state("shared.ground")
        else
            p:set_state("knuckles.glide_ground_slide")
            p:set_anim("glide_ground_slide")
            p.move_state = band(p.move_state, bnot(MS_IN_AIR))
            p:move_shape("glide", "feet")
            p:sound("glide_slide")
        end
        return true
    elseif band(p.move_u8_3, 0x40) ~= 0 then
        if s8(p.move_u8_2) >= 0 then
            apply_phys_event(p, p:glide_wall_check())
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            p:set_state("knuckles.wall_attach")
        end
        return true
    end
    return false
end

-- Update straight vs turning glide/swim/rising-punch animation (PlayerKnuckles_UpdateGlideAnim / PlayerKnuckles_UpdateSwimGlideAnim / PlayerKnuckles_UpdateAirPunchGlideAnim).
local function glide_anim_update(p, straight_slot, switch_to_glide_on_turn)
    local raw = p.move_u8_1
    p.move_state = band(p.move_state, bnot(0x41))
    local signed = s8(raw)
    if band(raw, 0x7F) == 0 then
        p:set_anim(straight_slot)
        if raw == 0x80 then
            p.move_state = bor(p.move_state, MS_FACING_LEFT)
        end
    else
        local v = raw
        if signed < 0 then
            v = u8(-signed)
        end
        p:set_anim("glide_turn")
        p:show_slot("glide_turn")
        p.anim_step = lsr(band(v, 0x7F), 5)
        if switch_to_glide_on_turn then
            p:set_state("knuckles.glide_update")
        end
    end
end

-- Jump-release drop check during glide / swim / rising-punch glide (PlayerKnuckles_HandleGlideInput / PlayerKnuckles_HandleSwimGlideInput / PlayerKnuckles_HandleAirPunchGlideInput).
local function glide_release_check(p, straight_slot, sync_partner, drop_underwater, switch_to_glide_on_turn)
    local drop = false
    if p:pressed("jump") and band(p.move_state, MS_2000000) ~= 0 then
        drop = true
    end
    if not p:button("jump") and band(p.move_state, MS_2000000) == 0 then
        drop = true
    end
    if drop_underwater and band(p.move_state, MS_UNDERWATER) ~= 0 then
        drop = true
    end
    if drop then
        if p.speed_x_q <= 0 then
            p.move_state = bor(p.move_state, MS_FACING_LEFT)
        else
            p.move_state = band(p.move_state, bnot(MS_FACING_LEFT))
        end
        p.speed_x_q = asr(p.speed_x_q, 2)
        p:set_state("knuckles.glide_drop")
        return
    end
    glide_anim_update(p, straight_slot, switch_to_glide_on_turn)
    if sync_partner and band(p.move_state, MS_2000000) ~= 0 then
        local partner = p.partner
        partner.x_q = p.x_q + p.speed_x_q
        partner.y_q = p.y_q + p.speed_y_q
    end
end

-- Wall contact probe while climbing (PlayerKnuckles_ProbeClimbWall).
local function wall_climb_test(p)
    local dist, rot
    if band(p.move_state, MS_FACING_LEFT) ~= 0 then
        local wx = i(p.x_q) - 2
        dist, rot = p:wall_test(wx - p.half_width, i(p.y_q), -8)
        if band(rot, 1) ~= 0 then
            p.angle = 0x40
        else
            p.angle = rot
        end
    else
        local wx = i(p.x_q) + 2
        dist, rot = p:wall_test(wx + p.half_width, i(p.y_q), 8)
        if band(rot, 1) == 0 then
            p.angle = rot
        else
            p.angle = 0xC0 -- (u8)(-0x40)
        end
    end
    return dist
end

-- Begin pulling up over a ledge from wall climb (PlayerKnuckles_StartClimbOverLedge).
local function enter_climb_over_ledge(p)
    p:set_anim("wall_climb_3")
    local ms = band(p.move_state, bnot(MS_20000000))
    p.move_state = ms
    if band(ms, MS_GRAVITY_SWITCHED) ~= 0 then
        p.y_q = p.y_q + shl(p.half_height, 8)
    else
        p.y_q = p.y_q - shl(p.half_height, 8)
    end
    p.anim_done = false
    p.move_u8_1 = 0
    p:set_state("knuckles.wall_climb_over_ledge")
    p:run_state()
end

-- Wall climb input, wall/floor/ceiling sensors, and jump-off/wall-spindash dispatch (PlayerKnuckles_UpdateWallClimb).
local function wall_climb_step(p)
    if s8(p.move_u8_2) < 0 then
        enter_glide_drop_now(p)
        return
    end
    if band(p.move_state, MS_COLLIDING_ENT) ~= 0 then
        enter_glide_drop_now(p)
        return
    end

    p.ground_speed_q = 0
    p.speed_x_q = 0
    p.speed_y_q = 0
    if not p:anim_is("wall_attach") then
        p:set_anim("wall_climb_2")
    end

    local keys = p.keys
    local is_climb_anim = p:anim_index_is("wall_climb_2") or p:anim_index_is("wall_climb_3")
    local dist

    if band(keys, DPAD_UP) ~= 0 and is_climb_anim then
        p.move_state = band(p.move_state, bnot(MS_20000000))
        p.sfx_timer = band(p.sfx_timer + 1, 0xF)
        local dy = shl(p.half_height, 8)
        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            dy = -dy
        end
        p.y_q = p.y_q - dy
        dist = wall_climb_test(p)
        p.y_q = p.y_q + dy

        if dist > 2 then
            enter_climb_over_ledge(p)
            return
        end
        if dist > 0 then
            p.angle = 0
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            enter_glide_drop_now(p)
            return
        end

        p:set_anim("wall_climb_2")
        p.anim_step = 0
        if p.sfx_timer == 1 then
            p:stop_sound("wall_climb")
            p:sound("wall_climb")
        end
        if dist < 0 then
            return
        end

        local cdist, _, _, cev
        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            p.y_q = p.y_q + 0x900
            cdist, _, _, cev = p:sensor(3)
            apply_phys_event(p, cev)
            p.y_q = p.y_q - 0x900
        else
            p.y_q = p.y_q - 0x900
            cdist, _, _, cev = p:sensor(2)
            apply_phys_event(p, cev)
            p.y_q = p.y_q + 0x900
        end

        if cdist < 0 then
            if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                p.y_q = p.y_q + shl(cdist + 1, 8)
            else
                p.y_q = p.y_q - shl(cdist + 1, 8)
            end
        else
            local spd
            if band(p.move_state, MS_UNDERWATER) ~= 0 then
                spd = q(p:tunable("knuckles.climb.underwater_speed"))
            else
                spd = q(p:tunable("knuckles.climb.speed"))
            end
            p.speed_y_q = -spd
        end
        dist = 0
    elseif band(keys, DPAD_DOWN) ~= 0 and is_climb_anim then
        p.move_state = band(p.move_state, bnot(MS_20000000))
        p.sfx_timer = band(p.sfx_timer + 1, 0xF)
        local dy = shl(p.half_height, 8)
        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            dy = -dy
        end
        p.y_q = p.y_q + dy
        dist = wall_climb_test(p)
        p.y_q = p.y_q - dy

        if dist > 0 then
            enter_glide_drop_now(p)
            return
        end

        local sdir = (band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0) and 2 or 3
        local fdist, fang, _, fev = p:sensor(sdir)
        apply_phys_event(p, fev)

        if fdist < 0 then
            if band(p.move_state, MS_GRAVITY_SWITCHED) == 0 then
                p.y_q = p.y_q + shl(fdist, 8)
            else
                p.y_q = p.y_q - shl(fdist, 8)
            end
            p.angle = fang
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            enter_glide_drop_now(p)
            return
        end

        p:set_anim("wall_climb_2")
        p.anim_step = 1
        local spd
        if band(p.move_state, MS_UNDERWATER) ~= 0 then
            spd = q(p:tunable("knuckles.climb.underwater_speed"))
        else
            spd = q(p:tunable("knuckles.climb.speed"))
        end
        p.speed_y_q = spd
        if p.sfx_timer == 1 then
            p:stop_sound("wall_climb")
            p:sound("wall_climb")
        end
        dist = 0
    else
        p.sfx_timer = 0
        dist = wall_climb_test(p)
    end

    if dist > 0 then
        enter_glide_drop_now(p)
        return
    end

    if band(keys, DPAD_VERTICAL) == 0 or p:anim_index_is("wall_attach") then
        local fdist, fang, _, fev = p:sensor(3)
        apply_phys_event(p, fev)
        if fdist < 0 then
            p.y_q = p.y_q + shl(fdist, 8)
            p.angle = fang
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            enter_glide_drop_now(p)
            return
        end
        if not p:anim_index_is("wall_attach") or p.anim_done then
            p:set_anim("wall_climb_2")
            p.anim_prev = -1
        end
    end

    if p:pressed("jump") then
        if band(p.ability_bits, 0x1800) == 0x1000 then
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                if band(keys, DPAD_LEFT) ~= 0 then
                    p:set_state("knuckles.wall_spin_dash")
                else
                    p:set_state("knuckles.wall_climb_jump_off")
                end
            elseif band(keys, DPAD_RIGHT) ~= 0 then
                p:set_state("knuckles.wall_spin_dash")
            else
                p:set_state("knuckles.wall_climb_jump_off")
            end
        else
            p:set_state("knuckles.wall_climb_jump_off")
        end
    end
end

-- Floor-follow check during glide ground slide (PlayerKnuckles_GlideSlideFollowFloor).
local function glide_slide_floor_check(p)
    p:collide_glide()
    local sdir = (band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0) and 2 or 3
    local dist, ang, _, ev = p:sensor(sdir)
    apply_phys_event(p, ev)
    if dist <= 0xB then
        if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
            dist = -dist
        end
        p.y_q = p.y_q + shl(dist, 8)
        p.angle = ang
        return
    end
    if band(p.move_state, MS_COLLIDING_ENT) == 0 then
        enter_glide_drop_now(p)
    end
end

-- Glide ground slide deceleration step (PlayerKnuckles_UpdateGlideSlide).
local function glide_slide_step(p)
    local decel = q(p:tunable("knuckles.glide_ground_slide.decel"))
    if p.speed_x_q <= 0 then
        p.speed_x_q = p.speed_x_q + decel
        if p.speed_x_q < 0 then
            glide_slide_floor_check(p)
            return
        end
    else
        p.speed_x_q = p.speed_x_q - decel
        if p.speed_x_q > 0 then
            glide_slide_floor_check(p)
            return
        end
    end

    if band(p.move_state, MS_IN_AIR) ~= 0 then
        p:set_state("knuckles.glide_drop")
    else
        p.ground_speed_q = 0
        p.speed_x_q = 0
        p.speed_y_q = 0
        p:land()
        p.wall_lock_frames = 0xF
        p:set_state("shared.ground")
        p:run_state()
        p:follow_ground()
        p:set_state("shared.ground")
    end
end

-- Enter water-float look-up state (PlayerKnuckles_StartWaterLookUp).
local function enter_water_float_look_up(p)
    p:set_anim("swim_float_look_up")
    p.ground_speed_q = 0
    p.cam_offset_y_q = 0
    p.idle_frames = 0x28
    p:set_state("knuckles.water_float_look_up")
    p:run_state()
end

-- ============================== Move Definitions (33 states) ==============================

return {
    -- 1. Glide entry (PlayerKnuckles_StartGlide)
    ["knuckles.glide"] = {
        shapes = { "glide", "climb" },
        slots = {
            "idle", "spin_jump_b", "fall", "jump",
            "glide", "glide_turn", "glide_land", "glide_ground_slide",
            "wall_attach", "wall_climb_2", "wall_spin_dash", "wall_climb_3",
        },
        sound_events = { "glide_slide", "wall_climb" },
        tunables = {
            speed = 3.0,      -- initial & underwater cruise speed (px/frame)
            max_speed = 15.0, -- top glide speed when flying straight (px/frame)
            fall_speed = 0.5, -- target downward glide speed (px/frame)
            turn_rate = 2,    -- turn angle step per frame (0..255 circle)
        },
        on_update = function(p)
            glide_setup(p)
            p:set_anim("glide")
            if p.speed_y_q > 0x300 then
                p.speed_y_q = 0x300
            elseif p.speed_y_q < -0x300 then
                p.speed_y_q = -0x300
            end
            p:set_state("knuckles.glide_update")
            p:run_state()
        end,
    },

    -- 2. Glide update (PlayerKnuckles_StateGlide)
    ["knuckles.glide_update"] = {
        on_update = function(p)
            glide_step(p)
            if not glide_collide(p) then
                glide_release_check(p, "glide", true, false, false)
            end

            if band(p.move_state, MS_2000000) ~= 0 then
                if not p:partner_is_carrying() then
                    p.move_state = band(p.move_state, 0xDDFBFFFF)
                    p:move_shape("standing", "centre")
                    p:set_anim("fall")
                    p:set_state("shared.airborne_keep_anim")
                    p:run_state()
                    return
                end
            elseif band(p.ability_bits, 0x400) ~= 0 and p.homing_target ~= 0xFFFFFFFF and p:button("attack") then
                p:set_state("shared.homing_attack")
                return
            end

            p:move()
            check_bounds(p)
        end,
    },

    -- 3. Glide drop entry (PlayerKnuckles_EnterDrop)
    ["knuckles.glide_drop"] = {
        on_update = function(p)
            enter_glide_drop_now(p)
        end,
    },

    -- 4. Glide drop fall (PlayerKnuckles_StateDropFall)
    ["knuckles.glide_drop_fall"] = {
        on_update = function(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                relax_air_angle(p)
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
            end
        end,
    },

    -- 5. Glide ground slide (PlayerKnuckles_StateGlideSlide)
    ["knuckles.glide_ground_slide"] = {
        tunables = {
            decel = 24 / 256, -- horizontal slide deceleration (px/frame^2)
        },
        on_update = function(p)
            glide_slide_step(p)
            if band(p.move_state, MS_IN_AIR) ~= 0 then
                p:apply_gravity()
            end
            if not check_bounds(p) then
                p:move()
                p:collide_walls()
                check_slip(p)
            end
        end,
    },

    -- 6. Wall attach entry (PlayerKnuckles_StartWallClimb)
    ["knuckles.wall_attach"] = {
        on_update = function(p)
            p.move_u8_1 = 3
            p:set_anim("wall_attach")
            p.anim_done = false
            p.move_state = bor(band(p.move_state, bnot(0xE)), MS_40000)
            p:move_shape("climb", "centre")
            p.grind_rail_id = 0
            p:set_state("knuckles.climb")
            p:run_state()
        end,
    },

    -- 7. Wall climb (PlayerKnuckles_StateWallClimb; recorded in state_names.txt as knuckles_wall_climb)
    ["knuckles.climb"] = {
        shapes = { "climb" },
        slots = {
            "idle", "spin_jump_b", "fall", "jump",
            "glide_land", "wall_attach", "wall_climb_2", "wall_spin_dash", "wall_climb_3",
        },
        sound_events = { "wall_climb" },
        tunables = {
            speed = 0.75,           -- vertical wall-climb speed (px/frame)
            underwater_speed = 0.5, -- vertical wall-climb speed underwater (px/frame)
        },
        on_update = function(p)
            wall_climb_step(p)
            if not check_bounds(p) then
                p:move()
                check_object_land(p)
            end
        end,
    },

    -- 8. Wall climb over ledge (PlayerKnuckles_StateClimbOverLedge)
    ["knuckles.wall_climb_over_ledge"] = {
        on_update = function(p)
            if p.anim_done then
                p.angle = 0
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + shl(p.half_height, 8)
                else
                    p.y_q = p.y_q - shl(p.half_height, 8)
                end
                if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    p.x_q = p.x_q - 0x1000 -- -Q(16)
                else
                    p.x_q = p.x_q + 0x1000 -- +Q(16)
                end
                p:set_state("shared.ground")
                p:run_state()
            elseif band(p.move_state, MS_COLLIDING_ENT) ~= 0 then
                enter_glide_drop_now(p)
            elseif not check_bounds(p) then
                p:move()
            end
        end,
    },

    -- 9. Wall climb jump off (PlayerKnuckles_StartClimbJumpOff)
    ["knuckles.wall_climb_jump_off"] = {
        tunables = {
            speed_x = 3.0,    -- horizontal push away from wall (px/frame)
            speed_y = -2.625, -- vertical hop speed (px/frame)
        },
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p.move_state = bxor(p.move_state, MS_FACING_LEFT)
            p.angle = 0
            p.speed_x_q = q(p:tunable("knuckles.wall_climb_jump_off.speed_x"))
            p.speed_y_q = q(p:tunable("knuckles.wall_climb_jump_off.speed_y"))
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                p.speed_x_q = -p.speed_x_q
            end
            if band(p.ability_bits, 0x40) ~= 0 then
                p.move_state = bor(p.move_state, MS_JUMPING)
                p:move_shape("curled", "centre")
                p:set_anim("spin_jump_b")
                p:set_state("shared.spin_jump_fall")
            else
                p.move_state = bor(p.move_state, MS_IN_AIR)
                p:move_shape("standing", "centre")
                p:set_anim("jump")
                p:set_state("shared.plain_jump_fall")
            end
        end,
    },

    -- 10. Wall spin dash entry (PlayerKnuckles_StartWallSpindash)
    ["knuckles.wall_spin_dash"] = {
        on_update = function(p)
            reset_move_flags(p)
            p.move_state = bor(p.move_state, 0x12)
            p:set_anim("wall_spin_dash")
            p:move_shape("curled", "feet")
            p.spindash_q = 0x200
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.ground_speed_q = 0
            p:sound("spindash_charge")
            p:set_state("knuckles.wall_spin_dash_charge")
            p:run_state()
        end,
    },

    -- 11. Wall spin dash charge update (PlayerKnuckles_StateWallSpinDash)
    ["knuckles.wall_spin_dash_charge"] = {
        on_update = function(p)
            if band(p.move_state, MS_COLLIDING_ENT) ~= 0 then
                enter_glide_drop_now(p)
                return
            end

            local holding = false
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                if band(p.keys, DPAD_LEFT) ~= 0 then holding = true end
            else
                if band(p.keys, DPAD_RIGHT) ~= 0 then holding = true end
            end

            if not holding then
                p.move_state = band(p.move_state, bnot(MS_10))
                local lvl = i(p.spindash_q)
                if lvl > 8 then lvl = 8 end
                local spd = p:spindash_release_q(lvl)
                if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                    spd = -spd
                end
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.move_state = bxor(p.move_state, MS_FACING_LEFT)
                end
                p.ground_speed_q = spd
                p:set_state("shared.spin_roll")
                p:run_state()
                p:sound("spindash_release")
                return
            end

            local v = p.spindash_q
            if v ~= 0 then
                v = v - asr(v, 5)
                if v <= 0 then v = 0 end
            end
            if p:pressed("jump") then
                v = v + 0x200
                -- Preserves original GBA comparison (< Q(8)) for byte-identical parity
                if v < 0x800 then
                    v = 0x800
                end
                p:sound("spindash_charge")
            end
            p.spindash_q = v

            if not check_bounds(p) then
                apply_phys_event(p, p:collide_ground())
                if band(p.move_state, bor(MS_DEAD, MS_IN_AIR)) == MS_IN_AIR then
                    p:move_shape("standing", "centre")
                    p:set_anim("fall")
                    p:set_state("shared.airborne_keep_anim")
                    p:run_state()
                end
            end
        end,
    },

    -- 12. Swim entry (PlayerKnuckles_StartSwimGlide)
    ["knuckles.swim"] = {
        shapes = { "glide", "climb" },
        slots = {
            "idle", "spin_jump_b", "fall", "jump",
            "glide_turn", "glide_land", "glide_ground_slide",
            "wall_attach", "wall_climb_2", "swim_move", "wall_spin_dash", "wall_climb_3",
        },
        sound_events = { "glide_slide", "wall_climb" },
        on_update = function(p)
            glide_setup(p)
            p:set_anim("swim_move")
            p:set_state("knuckles.swim_update")
            p:run_state()
        end,
    },

    -- 13. Swim update (PlayerKnuckles_StateSwimGlide)
    ["knuckles.swim_update"] = {
        on_update = function(p)
            glide_step(p)
            if not glide_collide(p) then
                glide_release_check(p, "swim_move", false, false, false)
            end
            p:move()
            check_bounds(p)
        end,
    },

    -- 14. Water float entry (PlayerKnuckles_StartWaterFloat)
    ["knuckles.water_float"] = {
        slots = { "swim_float", "swim_float_turn", "swim_float_look_up" },
        on_update = function(p)
            p.move_state = band(p.move_state, bnot(MS_2))
            p:move_shape("standing", "feet")
            p.move_state = bor(band(p.move_state, bnot(MS_IN_AIR)), MS_40000)
            local _, surface_y = sa3.stage.water_at(i(p.x_q), i(p.y_q))
            p:set_anim("swim_float")
            if p.speed_y_q <= 0xFF then
                p.speed_y_q = 0x100
            end
            p.y_q = shl(surface_y, 8) + p.speed_y_q
            p.speed_y_q = asr(p.speed_y_q, 2)
            p.ground_speed_q = 0
            p.angle = 0
            drop_tag_charge(p)
            p:effect("water_splash")
            p.grind_rail_id = 0
            p:set_state("knuckles.water_float_update")
            p:run_state()
        end,
    },

    -- 15. Water float update (PlayerKnuckles_StateWaterFloat)
    ["knuckles.water_float_update"] = {
        on_update = function(p)
            if check_jump_button(p) then
                p.cam_offset_y_q = 0
                return
            end
            local res = water_float_steer(p)
            p.x_q = p.x_q + p.speed_x_q
            p.y_q = p.y_q + p.speed_y_q
            if res == 0 or res == 1 then
                p:set_anim("swim_float")
            elseif res == 2 then
                enter_water_float_look_up(p)
                return
            elseif res == 3 then
                p:set_anim("swim_float_turn")
            elseif res == 4 then
                p.move_state = band(bor(p.move_state, MS_IN_AIR), bnot(MS_40000))
                p.ground_speed_q = 0
                p.speed_x_q = 0
                p.speed_y_q = 0
                p:set_anim("fall")
                p:set_state("shared.airborne_keep_anim")
                p:run_state()
                return
            end
            if not check_bounds(p) then
                check_object_land(p)
            end
        end,
    },

    -- 16. Water float look up (PlayerKnuckles_StateWaterFloatLookUp)
    ["knuckles.water_float_look_up"] = {
        on_update = function(p)
            if check_jump_button(p) then
                p.cam_offset_y_q = 0
                return
            end
            local res = water_float_steer(p)
            p.x_q = p.x_q + p.speed_x_q
            p.y_q = p.y_q + p.speed_y_q
            if res ~= 2 then
                p:set_state("knuckles.water_float_update")
                p:run_state()
                p.cam_offset_y_q = 0
                return
            end
            if p.idle_frames > 0 then
                p.idle_frames = p.idle_frames - 1
            else
                if p.cam_offset_y_q > -1104 then
                    p.cam_offset_y_q = p.cam_offset_y_q - 0x20
                end
            end
            if not check_bounds(p) then
                check_object_land(p)
            end
        end,
    },

    -- 17. Rising punch entry (PlayerKnuckles_StartAirPunch)
    ["knuckles.rising_punch"] = {
        shapes = { "glide", "climb" },
        slots = {
            "idle", "spin_jump_b", "fall", "jump",
            "glide", "glide_turn", "glide_land", "glide_ground_slide",
            "atk_air_punch_1", "atk_air_punch",
            "wall_attach", "wall_climb_2", "wall_spin_dash", "wall_climb_3",
        },
        sound_events = { "glide_slide", "wall_climb" },
        tunables = {
            rise_speed = -3.0, -- upward burst speed (px/frame)
            rise_frames = 15,  -- frames rising before hang
            hang_frames = 14,  -- frames hovering before glide
        },
        on_update = function(p)
            p.move_state = band(p.move_state, bnot(MS_2))
            p.speed_x_q = 0
            p.speed_y_q = q(p:tunable("knuckles.rising_punch.rise_speed"))
            p:set_anim("atk_air_punch_1")
            p.angle = 0
            p.move_u8_3 = 0
            p.idle_frames = p:tunable("knuckles.rising_punch.rise_frames")
            p:set_boost(false)
            p.move_u8_3 = bor(p.move_u8_3, 4)
            p.move_state = bor(p.move_state, bor(MS_40000, MS_IN_AIR))
            p:sound("jump")
            p:set_state("knuckles.rising_punch_rise")
            p:run_state()
        end,
    },

    -- 18. Rising punch rise (PlayerKnuckles_StateAirPunchRise)
    ["knuckles.rising_punch_rise"] = {
        on_update = function(p)
            if not check_bounds(p) then
                p:move()
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if band(p.move_state, MS_DEAD) == 0 then
                    p.idle_frames = p.idle_frames - 1
                    if p.idle_frames == 0 then
                        p.idle_frames = p:tunable("knuckles.rising_punch.hang_frames")
                        p.move_state = band(p.move_state, bnot(MS_2))
                        p:move_shape("glide", "centre")
                        p.speed_y_q = p.speed_y_q + 0x180
                        if p.speed_y_q < 0 then
                            p.speed_y_q = 0
                        end
                        local spd = q(p:tunable("knuckles.glide.speed"))
                        local ms = p.move_state
                        if band(ms, MS_UNDERWATER) ~= 0 then
                            spd = asr(spd, 1)
                        end
                        if band(ms, MS_FACING_LEFT) ~= 0 then
                            spd = -spd
                            p.ground_speed_q = spd
                            p.speed_x_q = spd
                            p.move_u8_1 = 0x80
                        else
                            p.ground_speed_q = spd
                            p.speed_x_q = spd
                            p.move_u8_1 = 0
                        end
                        p:set_anim("atk_air_punch")
                        p.angle = 0
                        p.move_u8_3 = 0
                        p:set_boost(false)
                        p.move_u8_3 = bor(p.move_u8_3, 4)
                        p.move_state = bor(p.move_state, 0x40004)
                        p:set_state("knuckles.rising_punch_hang")
                    end
                end
            end
        end,
    },

    -- 19. Rising punch hang (PlayerKnuckles_StateAirPunchHold)
    ["knuckles.rising_punch_hang"] = {
        on_update = function(p)
            p.idle_frames = p.idle_frames - 1
            if p.idle_frames == 0 then
                p:set_state("knuckles.rising_punch_glide")
            end
        end,
    },

    -- 20. Rising punch glide (PlayerKnuckles_StateAirPunchGlide)
    ["knuckles.rising_punch_glide"] = {
        on_update = function(p)
            glide_step(p)
            if not glide_collide(p) then
                glide_release_check(p, "atk_air_punch", false, true, true)
            end
            p:move()
            check_bounds(p)
        end,
    },

    -- 21. Knucklehead entry (PlayerKnuckles_StartKnuckleheadDash)
    ["knuckles.knucklehead"] = {
        slots = { "knucklehead" },
        sound_events = { "knucklehead" },
        tunables = {
            speed_x = 4.0,     -- horizontal impulse / min launch speed (px/frame)
            max_speed_x = 6.0, -- horizontal cap when boosting existing speed (px/frame)
            windup_frames = 16, -- air-hang windup duration (frames)
            hop_speed_y = -1.5, -- upward hop on launch (px/frame)
        },
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p.move_state = bor(p.move_state, MS_JUMPING)
            p:move_shape("curled", "centre")
            p:set_anim("knucklehead")
            p.anim_step = 0
            p.angle = 0

            local sx = q(p:tunable("knuckles.knucklehead.speed_x"))
            local mx = q(p:tunable("knuckles.knucklehead.max_speed_x"))
            if band(p.move_state, MS_FACING_LEFT) ~= 0 then
                if p.speed_x_q > -sx then
                    local nx = p.speed_x_q - sx
                    if nx < -mx then
                        nx = -mx
                    elseif nx > -sx then
                        nx = -sx
                    end
                    p.speed_x_q = nx
                end
            else
                if p.speed_x_q < sx then
                    local nx = p.speed_x_q + sx
                    if nx > mx then
                        nx = mx
                    elseif nx < sx then
                        nx = sx
                    end
                    p.speed_x_q = nx
                end
            end

            p.speed_y_q = 0
            p.idle_frames = p:tunable("knuckles.knucklehead.windup_frames")
            p:set_state("knuckles.knucklehead_update")
            p:run_state()
        end,
    },

    -- 22. Knucklehead airborne update (PlayerKnuckles_StateKnuckleheadDash)
    ["knuckles.knucklehead_update"] = {
        on_update = function(p)
            if p.idle_frames ~= 0 then
                p.idle_frames = p.idle_frames - 1
                if p.idle_frames == 0 then
                    p.speed_y_q = q(p:tunable("knuckles.knucklehead.hop_speed_y"))
                    p:sound("knucklehead")
                end
                check_object_land(p)
                if band(p.move_state, 0x24) ~= 4 then
                    p.move_state = bor(p.move_state, MS_2)
                    p:move_shape("curled", "feet")
                    p.anim_step = 1
                    p:set_state("knuckles.knucklehead_land")
                end
            elseif not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if band(p.move_state, MS_DEAD) == 0 and band(p.move_state, 0x24) ~= 4 then
                    p.move_state = bor(p.move_state, MS_2)
                    p:move_shape("curled", "feet")
                    p.anim_step = 1
                    p:set_state("knuckles.knucklehead_land")
                end
            end
        end,
    },

    -- 23. Knucklehead landing roll-out (PlayerKnuckles_StateKnuckleheadLandingRoll)
    ["knuckles.knucklehead_land"] = {
        on_update = function(p)
            if p.anim_done then
                p:set_state("shared.spin_roll")
                return
            end

            if p.ground_speed_q > 0 then
                p.ground_speed_q = p.ground_speed_q - 8
            elseif p.ground_speed_q < 0 then
                p.ground_speed_q = p.ground_speed_q + 8
            end
            if u16(p.ground_speed_q + 0x7F) <= 0xFE then
                p.ground_speed_q = 0
            end
            if p.ground_speed_q == 0 then
                p:set_state("shared.ground")
                p:run_state()
                p:follow_ground()
                return
            end

            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                if not check_jump_button(p) then
                    apply_phys_event(p, p:collide_ground())
                    check_slip(p)
                    if band(p.move_state, MS_IN_AIR) ~= 0 then
                        p:set_state("airborne_spin_ball")
                    end
                end
            end
        end,
    },

    -- 24. Ground punch entry (PlayerKnuckles_StartPunchCombo)
    ["knuckles.punch"] = {
        slots = { "atk_neutral_a" },
        sound_events = { "punch" },
        break_tier = 3,
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, MS_8000)
            p:set_anim("atk_neutral_a")
            p:sound("punch")
            p.ground_speed_q = 0
            p:set_state("knuckles.punch_first")
            p:run_state()
        end,
    },

    -- 25. Ground punch first swing (PlayerKnuckles_StatePunchComboFirst)
    ["knuckles.punch_first"] = {
        break_tier = 3,
        on_update = function(p)
            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                check_slip(p)
                if band(p.move_state, MS_DEAD) == 0 and p.anim_done then
                    p:sound("punch")
                    p.anim_step = p.anim_step + 1
                    p:set_state("knuckles.punch_second")
                end
            end
        end,
    },

    -- 26. Ground punch second swing (PlayerKnuckles_StatePunchComboSecond)
    ["knuckles.punch_second"] = {
        break_tier = 3,
        on_update = function(p)
            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                check_slip(p)
                if band(p.move_state, MS_DEAD) == 0 and p.anim_done then
                    p:set_state("shared.ground")
                end
            end
        end,
    },

    -- 27. Uppercut entry (PlayerKnuckles_StartUppercut)
    ["knuckles.uppercut"] = {
        slots = { "atk_neutral_b" },
        sound_events = { "uppercut" },
        no_itembox_bounce = true,
        break_tier = 3,
        tunables = {
            speed_y = -3.0, -- upward launch speed (px/frame)
        },
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, MS_8000)
            p:set_anim("atk_neutral_b")
            p:set_state("knuckles.uppercut_windup")
            p:run_state()
        end,
    },

    -- 28. Uppercut windup (PlayerKnuckles_StateUppercutWindup)
    ["knuckles.uppercut_windup"] = {
        no_itembox_bounce = true,
        break_tier = 3,
        on_update = function(p)
            if p.anim_done then
                if band(p.move_state, MS_GRAVITY_SWITCHED) ~= 0 then
                    p.y_q = p.y_q + 0x300
                else
                    p.y_q = p.y_q - 0x300
                end
                p.speed_y_q = q(p:tunable("knuckles.uppercut.speed_y"))
                p.anim_step = p.anim_step + 1
                p:sound("uppercut")
                p:clear_colliding()
                p.move_state = bor(band(p.move_state, bnot(MS_COLLIDING_ENT)), MS_IN_AIR)
                p:set_state("knuckles.uppercut_rise")
                return
            end
            if not check_bounds(p) then
                apply_phys_event(p, p:collide_ground())
                check_slip(p)
            end
        end,
    },

    -- 29. Uppercut rise (PlayerKnuckles_StateUppercutRise)
    ["knuckles.uppercut_rise"] = {
        no_itembox_bounce = true,
        break_tier = 3,
        on_update = function(p)
            if p.speed_y_q > 0 then
                p:set_state("shared.airborne_keep_anim")
                return
            end
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
            end
        end,
    },

    -- 30. Drill claw entry (PlayerKnuckles_StartDrillClaw)
    ["knuckles.drill_claw"] = {
        slots = { "drill_claw" },
        sound_events = { "drill_claw" },
        break_tier = 3,
        tunables = {
            dive_speed_y = 1.0, -- initial downward speed (px/frame)
        },
        on_update = function(p)
            reset_move_flags(p)
            p.anim_done = false
            p:move_shape("standing", "feet")
            p.move_state = bor(p.move_state, bor(MS_8000, MS_IN_AIR))
            p:set_anim("drill_claw")
            p.speed_x_q = 0
            p.speed_y_q = q(p:tunable("knuckles.drill_claw.dive_speed_y"))
            p:sound("drill_claw")
            p:set_state("knuckles.drill_claw_windup")
            p:run_state()
        end,
    },

    -- 31. Drill claw windup (PlayerKnuckles_StateDrillClawWindup)
    ["knuckles.drill_claw_windup"] = {
        break_tier = 3,
        on_update = function(p)
            if not check_bounds(p) then
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if band(p.move_state, MS_DEAD) == 0 and p.anim_done then
                    p.anim_step = p.anim_step + 1
                    p:set_state("knuckles.drill_claw_dive")
                end
            end
        end,
    },

    -- 32. Drill claw dive (PlayerKnuckles_StateDrillClawFall)
    ["knuckles.drill_claw_dive"] = {
        no_itembox_bounce = true,
        break_tier = 3,
        on_update = function(p)
            if not check_bounds(p) then
                p:apply_gravity()
                p:move()
                apply_phys_event(p, p:collide_air())
                check_object_land(p)
                if band(p.move_state, MS_DEAD) == 0 then
                    if p:in_state("shared.ground") or p:in_state("tag.hold_walk") then
                        p.anim_step = p.anim_step + 1
                        p:set_state("knuckles.drill_claw_land")
                    end
                end
            end
        end,
    },

    -- 33. Drill claw landing recovery (PlayerKnuckles_StateDrillClawLanding)
    ["knuckles.drill_claw_land"] = {
        break_tier = 3,
        on_update = function(p)
            p:apply_slope()
            if not check_bounds(p) then
                p:ground_to_air_speed()
                p:move()
                p:collide_walls()
                apply_phys_event(p, p:collide_ground())
                check_slip(p)
                if band(p.move_state, MS_DEAD) == 0 and p.anim_done then
                    p:set_state("shared.ground")
                end
            end
        end,
    },
}
