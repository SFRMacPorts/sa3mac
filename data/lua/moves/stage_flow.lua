-- Stage-Flow Player States (20 states, Phase 6C / Step 5C).
-- Bundle file returning { ["stage_flow.<name>"] = def, ... }.
-- Preserves GBA warp-ring sparkle movement for act_ring, factory_ring,
-- final_zone_ring, zone_warp, and special_spring.

local I = sa3.int

local MS_IGNORE_INPUT = 0x08000000
local MS_4000000      = 0x04000000
local MS_TAG_CHARGED  = 0x00800000
local MS_TAG_CHARGING = 0x00400000
local MS_1000         = 0x00001000
local MS_200          = 0x00000200
local MS_IN_AIR       = 0x00000004
local MS_2            = 0x00000002
local MS_TRANSIENT_CLEAR = 0x23AEF45E

-- Per-player frame timer (Player userdata has no flow_timer field).
local flow_timers = {}

-- GBA PlayerAnim_UpdateRunSpeedTier + PlayerAnim_ScaleRunAnimSpeed + PlayerAnim_UpdateBodyAnim(case 8/250): speed-scaled run variant & animSpeed.
local function play_speed_scaled_run(p, gs_q)
    local abs_gs = gs_q < 0 and -gs_q or gs_q
    local variant = 5
    if abs_gs <= 0x140 then
        variant = 0
    elseif abs_gs <= 0x280 then
        variant = 1
    elseif abs_gs <= 0x400 then
        variant = 2
    elseif abs_gs <= 0x700 then
        variant = 3
    elseif abs_gs <= 0x900 then
        variant = 4
    end
    -- Amy partnered with Sonic runs with amy.run_2 (5 variants 0..4, capped at 4 in PlayerAnim_UpdateBodyAnim).
    if variant > 4 and p.char_id == "amy" and p.role ~= 1 and p.partner and p.partner.char_id == "sonic" then
        variant = 4
    end
    if p.slot_variants then
        local max_v = p:slot_variants("run") - 1
        if max_v >= 0 and variant > max_v then
            variant = max_v
        end
    end
    local anim_spd = I.asr(gs_q, 5) + I.asr(gs_q, 6)
    if anim_spd < 0 then
        anim_spd = -anim_spd
    end
    if anim_spd < 8 then
        anim_spd = 8
    elseif anim_spd > 128 then
        anim_spd = 128
    end
    p:play("run", { variant = variant, speed = anim_spd / 16.0 })
end

-- Helper: GBA PlayerGimmick_EnterWarpRing warp-ring entry (hide immediately, lock camera, 12-sparkle burst, wait).
local function make_warp_ring_state(slot_name, duration)
    return {
        on_enter = function(p)
            if sa3.stage.mode ~= "mp_single_pack" and I.band(p.move_state, MS_1000) ~= 0 then
                p:stop_sound("water_run", "se.water_run")
            end
            p.move_state = I.bor(
                I.band(p.move_state, I.bnot(MS_TRANSIENT_CLEAR)),
                I.bor(MS_IGNORE_INPUT, I.bor(MS_4000000, I.bor(MS_200, MS_IN_AIR)))
            )
            p.reserved_2b_bit5 = false
            p.air_action_phase = 0
            p.reserved_99 = 0
            p.reserved_9a = 0
            p.cam_offset_y_q = 0
            p:tag_effect_advance()
            p:stop_sound("tag_charging")
            if I.band(p.move_state, MS_TAG_CHARGING) ~= 0 then
                p.tag_charge = 0
                p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGING))
            end
            if I.band(p.move_state, MS_TAG_CHARGED) ~= 0 then
                p.move_state = I.band(p.move_state, I.bnot(MS_TAG_CHARGED))
                local partner = p.partner
                if partner then
                    partner.x_q = p.x_q
                    partner.y_q = p.y_q
                    partner.move_state = I.band(partner.move_state, 0xFEFFFFFF)
                end
            end
            p:set_boost(false)
            if p.set_anim then
                p:set_anim(slot_name or "spin_dash")
            elseif p.play then
                p:play(slot_name or "spin_dash")
            end
            p.grind_rail_id = 0
            p.launched_into_air = false
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = 0
            local wait_frames = (duration or 64) + ((p.index ~= 0) and 30 or 0)
            p.idle_frames = wait_frames
            flow_timers[p.index] = wait_frames
            p:effect("warp_sparkle")
            local cam = sa3.camera
            local vw = (cam and cam.view_width) or 240
            local vh = (cam and cam.view_height) or 160
            local base_x = (cam.x or 0) - (cam.shake_x or 0) - (cam.shake2_x or 0)
            local base_y = (cam.y or 0) - (cam.shake_y or 0) - (cam.shake2_y or 0)
            if base_x < 0 or base_y < 0 then
                cam.lock_flags = I.bor(cam.lock_flags or 0, 3)
            end
            local clamp_x = math.max(0, base_x)
            local clamp_y = math.max(0, base_y)
            cam.min_x = clamp_x
            cam.max_x = clamp_x + vw
            cam.min_y = clamp_y
            cam.max_y = clamp_y + vh
            p:stop_sound("fly")
        end,
        on_update = function(p)
            local t = flow_timers[p.index] or 0
            if t > 0 then
                flow_timers[p.index] = t - 1
            end
        end,
    }
end

-- Helper: Simple locked-input stage-flow state with fixed velocity/slot.
local function make_locked_state(slot_name, vx_q, vy_q, gravity_q)
    return {
        on_enter = function(p)
            p.move_state = I.bor(p.move_state, MS_IGNORE_INPUT)
            if vx_q ~= nil then
                p.speed_x_q = vx_q
                p.ground_speed_q = vx_q
            end
            if vy_q ~= nil then
                p.speed_y_q = vy_q
            end
            flow_timers[p.index] = 0
            if slot_name and p.play then
                if slot_name == "run" then
                    play_speed_scaled_run(p, p.ground_speed_q or 0)
                else
                    p:play(slot_name)
                end
            end
        end,
        on_update = function(p)
            local t = (flow_timers[p.index] or 0) + 1
            flow_timers[p.index] = t
            if gravity_q then
                p.speed_y_q = p.speed_y_q + gravity_q
            end
            p.x_q = p.x_q + (p.speed_x_q or 0)
            p.y_q = p.y_q + (p.speed_y_q or 0)
        end,
    }
end

return {
    -- 1. Stage intro idle wait (before GO!)
    ["stage_flow.intro_wait"] = make_locked_state("idle", 0, 0, nil),

    -- 2. Stage intro partner wait
    ["stage_flow.intro_partner_wait"] = make_locked_state("idle", 0, 0, nil),

    -- 3. Stage intro run-in from left
    ["stage_flow.intro_run_in"] = make_locked_state("run", 0x300, 0, nil),

    -- 4. Hub spawn launch out of ring
    ["stage_flow.hub_ring_exit"] = make_locked_state("spin_neutral", nil, -0x100, 0x38),

    -- 5. Act ring warp-ring sparkle burst (GBA PlayerGimmick_EnterWarpRing)
    ["stage_flow.act_ring_warp"] = make_warp_ring_state("spin_dash", 64),

    -- 6. Factory ring warp-ring sparkle burst (GBA PlayerGimmick_EnterFactoryRingWarp)
    ["stage_flow.factory_ring_warp"] = make_warp_ring_state("spin_dash", 64),

    -- 7. Final zone ring warp-ring sparkle burst
    ["stage_flow.final_ring_warp"] = make_warp_ring_state("spin_dash", 64),

    -- 8. Generic warp-ring sparkle burst (used by zone_warp & custom portals)
    ["stage_flow.warp_ring_sparkle"] = make_warp_ring_state("spin_dash", 64),

    -- 9. Special spring upward launch with sparkle burst (GBA PlayerGimmick_EnterSpecialSpringLaunch)
    ["stage_flow.special_spring_launch"] = {
        on_enter = function(p)
            p.move_state = I.bor(p.move_state, I.bor(MS_IGNORE_INPUT, MS_IN_AIR))
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = -0x800
            flow_timers[p.index] = 0
            if p.play then
                p:play("jump")
            end
        end,
        on_update = function(p)
            local t = (flow_timers[p.index] or 0) + 1
            flow_timers[p.index] = t
            p.y_q = p.y_q + p.speed_y_q
            if t >= 48 then
                p:set_flag(MS_4000000, true)
            end
        end,
    },

    -- 10. Sonic Factory / character-select warp pull-in
    ["stage_flow.warp_pull"] = make_locked_state("spin_neutral", 0, 0, nil),

    -- 11. Zone warp pull-in
    ["stage_flow.zone_warp_pull"] = make_locked_state("spin_neutral", 0, 0, nil),

    -- 12. Boss/Bonus UFO tractor beam abduction
    ["stage_flow.ufo_abduct"] = make_locked_state("idle", 0, -0x200, nil),

    -- 13. Goal ring touched — run-out deceleration
    ["stage_flow.goal_run_out"] = {
        on_enter = function(p)
            p.move_state = I.bor(p.move_state, MS_IGNORE_INPUT)
            flow_timers[p.index] = 0
            if p.play then
                play_speed_scaled_run(p, p.ground_speed_q or 0)
            end
        end,
        on_update = function(p)
            flow_timers[p.index] = (flow_timers[p.index] or 0) + 1
            if p.ground_speed_q > 0x100 then
                p.ground_speed_q = p.ground_speed_q - 0x20
                if p.play then
                    play_speed_scaled_run(p, p.ground_speed_q)
                end
            else
                p.ground_speed_q = 0
                if p.set_state then
                    p:set_state("stage_flow.goal_victory_pose")
                end
            end
            p.x_q = p.x_q + p.ground_speed_q
        end,
    },

    -- 14. Goal ring victory pose
    ["stage_flow.goal_victory_pose"] = make_locked_state("stage_clear_neutral", 0, 0, nil),

    -- 15. Boss clear celebration pose
    ["stage_flow.boss_clear_pose"] = make_locked_state("boss_clear", 0, 0, nil),

    -- 16. Seamless act transition run-through (Advance 1 / Advance 2 style)
    ["stage_flow.seamless_run"] = make_locked_state("run", 0x500, 0, nil),

    -- 17. Cutscene actor freeze (in-stage cutscene overlay lock)
    ["stage_flow.cutscene_lock"] = make_locked_state("idle", 0, 0, nil),

    -- 18. Drowning / time-over / fall-out death sequence
    ["stage_flow.death_fall"] = {
        on_enter = function(p)
            p.move_state = I.bor(p.move_state, MS_IGNORE_INPUT)
            p.ground_speed_q = 0
            p.speed_x_q = 0
            p.speed_y_q = -0x500
            if p.play then
                p:play("died")
            end
        end,
        on_update = function(p)
            local vh = (sa3.camera and sa3.camera.view_height) or 160
            if (p.screen_y or 0) <= vh + 48 then
                p.speed_y_q = p.speed_y_q + 0x38
                p.y_q = p.y_q + p.speed_y_q
            end
        end,
    },

    -- 19. Respawn drop-in at checkpoint / start
    ["stage_flow.respawn_drop"] = {
        on_enter = function(p)
            p.move_state = I.bor(p.move_state, I.bor(MS_IGNORE_INPUT, MS_IN_AIR))
            p.speed_x_q = 0
            p.speed_y_q = 0
            flow_timers[p.index] = 0
            if p.play then
                p:play("fall")
            end
        end,
        on_update = function(p)
            local t = (flow_timers[p.index] or 0) + 1
            flow_timers[p.index] = t
            p.speed_y_q = p.speed_y_q + 0x38
            p.y_q = p.y_q + p.speed_y_q
            if t >= 30 and p.set_state then
                p.move_state = I.band(p.move_state, I.bnot(MS_IGNORE_INPUT))
                p:set_state("shared.airborne_keep_anim")
            end
        end,
    },

    -- 20. Multiplayer goal wait / finish state
    ["stage_flow.mp_goal_wait"] = make_locked_state("stage_clear_neutral", 0, 0, nil),
}
