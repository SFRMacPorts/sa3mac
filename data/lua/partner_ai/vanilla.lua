-- Vanilla partner AI (`"vanilla"`).
-- Faithful Lua port of the original SA3 partner AI (`src/game/sa3/partner_ai.c`).
--
-- All character-specific branches use capabilities (`partner:has_capability`),
-- pair ability flags (`partner.ability_bits`), and bound moves (`partner:bound_move`)
-- instead of hardcoded character IDs. Every follow/combat/recovery threshold is a
-- named tunable in `tunables` so editing a number changes behavior without rebuilding.

local I = sa3.int

-- GBA D-pad / input bitmasks
local DPAD_RIGHT    = 0x0010
local DPAD_LEFT     = 0x0020
local DPAD_UP       = 0x0040
local DPAD_DOWN     = 0x0080
local DPAD_SIDEWAYS = 0x0030
local DPAD_VERTICAL = 0x00C0
local DPAD_ANY      = 0x00F0

-- Player moveState bitmasks
local MOVE_FLAG_FACING_LEFT          = 0x00000001
local MOVE_FLAG_IN_AIR               = 0x00000004
local MOVE_FLAG_UNDERWATER           = 0x00000080
local MOVE_FLAG_DEAD                 = 0x00000100
local MOVE_FLAG_GRINDING             = 0x00020000
local MOVE_FLAG_SPECIAL_LOCOMOTION   = 0x00040000
local MOVE_FLAG_TAG_SUMMONED         = 0x01000000
local MOVE_FLAG_OBJECT_CONTROLLED    = 0x10000000
local MOVE_FLAG_KEEP_CAMERA_ON_DEATH = 0x80000000

local HISTORY_SKIP_PARTNER_MASK = MOVE_FLAG_KEEP_CAMERA_ON_DEATH + MOVE_FLAG_OBJECT_CONTROLLED + MOVE_FLAG_SPECIAL_LOCOMOTION + MOVE_FLAG_GRINDING
local HISTORY_SKIP_LEADER_MASK  = HISTORY_SKIP_PARTNER_MASK + MOVE_FLAG_IN_AIR

-- Stage constants
local ZONE_INDEX_FINALE      = 7
local ACT_SLOT_BOSS          = 7
local ACT_SLOT_BONUS_ENEMIES = 9

-- PlayerAnimState values inspected by the partner AI
local ANIMATION_IDLE        = 0
local ANIMATION_LOOK_UP     = 1
local ANIMATION_CROUCH      = 2
local ANIMATION_SPINDASH    = 6
local ANIMATION_PUSH_WALL   = 33  -- 0x21
local ANIMATION_TAG_CHARGE  = 122
local ANIMATION_CLIMB_IDLE  = 238 -- 0xEE
local ANIMATION_CLIMB_MOVE  = 239 -- 0xEF

local HISTORY_LEN = 32

local function abs_i(v)
    if v < 0 then
        return -v
    end
    return v
end

-- Extract bits 8..23 of a 32-bit LCG_NEXT_U32() result, matching (u32)((u32)(r << 8) >> 16).
local function rand_prob(threshold)
    local r = I.rand32()
    return threshold > I.band(I.lsr(r, 8), 0xFFFF)
end

local function rand_action_timer(T)
    local r = I.rand32()
    return I.band(I.lsr(r, 8), T.action_rand_mask) + T.action_min_frames
end

-- Forward-declared action table (populated below, 0-indexed to match kPartnerAiActions[19]).
local ACTIONS

local function set_action(s, T, idx)
    s.action = idx
    s.func = ACTIONS[idx].fn
    s.action_timer = rand_action_timer(T)
end

local function try_set_action(s, T, idx)
    local cur = s.action
    if cur ~= idx and ACTIONS[cur].prio <= ACTIONS[idx].prio then
        set_action(s, T, idx)
    end
end

local function check_trigger(s, ai, partner, leader, idx)
    local trig = ACTIONS[idx].trigger
    if trig ~= nil then
        return trig(s, ai, partner, leader)
    end
    return true
end

local function try_action(s, ai, partner, leader, idx)
    if check_trigger(s, ai, partner, leader, idx) then
        try_set_action(s, ai.tunables, idx)
        return true
    end
    return false
end

-- ============================== Leader History Ring Buffer ==============================

local function history_clear(s, ai)
    local h = {}
    for i = 0, HISTORY_LEN - 1 do
        h[i] = {
            x_q = 0,
            y_q = 0,
            speed_x_q = 0,
            speed_y_q = 0,
            ground_speed_q = 0,
            angle = 0,
            layer = -1,
        }
    end
    s.history = h
    s.history_index = 0
    if ai ~= nil and ai.history_clear then
        ai:history_clear()
    end
end

local function history_has_nearby(s, T, leader)
    local h = s.history
    local idx = s.history_index
    local stop = (idx + 1) % HISTORY_LEN
    local lx = leader.x_q
    local ly = leader.y_q
    local llayer = leader.layer
    local dedup_x = T.history_dedup_dx_q
    local dedup_y = T.history_dedup_dy_q
    while idx ~= stop do
        local e = h[idx]
        if e.layer ~= -1 then
            if abs_i(lx - e.x_q) < dedup_x and abs_i(ly - e.y_q) < dedup_y and e.layer == llayer then
                return true
            end
        end
        idx = (idx - 1) % HISTORY_LEN
    end
    return false
end

local function history_record(s, ai, T, leader)
    if I.band(leader.move_state, HISTORY_SKIP_LEADER_MASK) == 0 and not history_has_nearby(s, T, leader) then
        local idx = s.history_index
        local e = s.history[idx]
        e.x_q = leader.x_q
        e.y_q = leader.y_q
        e.speed_x_q = leader.speed_x_q
        e.speed_y_q = leader.speed_y_q
        e.ground_speed_q = leader.ground_speed_q
        e.angle = leader.angle
        e.layer = leader.layer
        s.history_index = (idx + 1) % HISTORY_LEN
        if ai ~= nil and ai.history_push then
            ai:history_push(leader)
        end
    end
end

local function history_teleport(s, T, partner, leader, req_dx, req_dy)
    if I.band(partner.move_state, HISTORY_SKIP_PARTNER_MASK) ~= 0 then
        return false
    end
    local h = s.history
    local idx = s.history_index
    local stop = (idx + 1) % HISTORY_LEN
    local lx = leader.x_q
    local ly = leader.y_q
    local vw = (sa3.camera and sa3.camera.view_width) or 240
    local vh = (sa3.camera and sa3.camera.view_height) or 160
    local min_dx = math.max(T.history_min_dx_q or 0x1E000, I.shl(2 * vw, 8))
    local min_dy = math.max(T.history_min_dy_q or 0x14000, I.shl(2 * vh, 8))
    while idx ~= stop do
        local e = h[idx]
        if e.layer ~= -1 then
            local qdx = lx - e.x_q
            local qdy = ly - e.y_q
            if abs_i(qdx) >= min_dx or abs_i(qdy) >= min_dy then
                local ok_x = (req_dx == 0) or (I.band(I.bxor(qdx, req_dx), 0x80000000) == 0)
                local ok_y = (req_dy == 0) or (I.band(I.bxor(qdy, req_dy), 0x80000000) == 0)
                if ok_x and ok_y then
                    partner.x_q = e.x_q
                    partner.y_q = e.y_q
                    partner.speed_x_q = e.speed_x_q
                    partner.speed_y_q = e.speed_y_q
                    partner.ground_speed_q = e.ground_speed_q
                    partner.angle = e.angle
                    partner.layer = e.layer
                    return true
                end
            end
        end
        idx = (idx - 1) % HISTORY_LEN
    end
    return false
end

-- ============================== Action Continuation Functions ==============================

-- PartnerAi_InputRepeatUntilTimeout: hold current keys until sub_timer expires, then reset to action 0.
local function cont_hold_until_timer(s, ai, partner, leader)
    local keys = ai.keys
    local old = s.sub_timer
    s.sub_timer = old - 1
    if old <= 0 then
        set_action(s, ai.tunables, 0)
    end
    return keys
end

-- PartnerAi_InputJumpHold: steer sideways and hold jump while rising toward a higher goal.
local function cont_jump_rise(s, ai, partner, leader)
    local keys = ai.keys
    local old = s.sub_timer
    s.sub_timer = old - 1
    if old > 0 then
        return keys
    end
    local T = ai.tunables
    keys = I.band(keys, I.bnot(DPAD_SIDEWAYS))
    if s.dx_q > T.steer_deadzone_q then
        keys = I.bor(keys, DPAD_RIGHT)
    end
    if s.dx_q < -T.steer_deadzone_q then
        keys = I.bor(keys, DPAD_LEFT)
    end
    if s.goal_y_q < partner.y_q and I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 and partner.speed_y_q < 0 then
        return keys
    end
    keys = I.band(keys, I.bnot(sa3.stage.button_mask("jump")))
    set_action(s, T, 0)
    return keys
end

-- PartnerAi_InputJumpPress: clear non-sideways inputs then press jump and enter cont_jump_rise.
local function cont_jump_press(s, ai, partner, leader)
    local keys = ai.keys
    if I.band(keys, I.bnot(DPAD_SIDEWAYS)) == 0 then
        keys = I.bor(I.band(keys, DPAD_SIDEWAYS), sa3.stage.button_mask("jump"))
        s.func = cont_jump_rise
        s.sub_timer = 4
    else
        keys = I.band(keys, DPAD_SIDEWAYS)
    end
    return keys
end

-- PartnerAi_InputSpindashCharge: rev spindash by tapping jump every 16 frames until sub_timer expires.
local function cont_spindash_charge(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(keys, jump) ~= 0 then
        keys = I.band(keys, I.bnot(jump))
    else
        if I.band(s.sub_timer, 0xF) == 0xF then
            keys = I.bor(keys, jump)
        end
    end
    local old = s.sub_timer
    s.sub_timer = old - 1
    if old <= 0 then
        keys = I.band(keys, I.bnot(I.bor(jump, DPAD_DOWN)))
        set_action(s, ai.tunables, 0)
    end
    return keys
end

-- PartnerAi_InputCreamAirJump: umbrella glide — hold jump while falling toward a goal not far above.
local function cont_umbrella_glide(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        keys = I.band(keys, I.bnot(jump))
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
        keys = I.bor(keys, jump)
        if s.dy_q < -0x1000 then
            keys = I.band(keys, I.bnot(jump))
        end
    end
    return keys
end

-- PartnerAi_InputAmyAirBoost: release attack and air-steer until landing.
local function cont_air_attack_steer_release(s, ai, partner, leader)
    local keys = I.band(ai.keys, I.bnot(sa3.stage.button_mask("attack")))
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    end
    return keys
end

-- PartnerAi_InputKnucklesClimb: wall climb up/down toward goal Y.
local function cont_wall_climb(s, ai, partner, leader)
    local keys = ai.keys
    local anim = partner.anim_state
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 or (anim ~= ANIMATION_CLIMB_IDLE and anim ~= ANIMATION_CLIMB_MOVE) then
        keys = I.band(keys, 0xFF3F)
        set_action(s, ai.tunables, 0)
    else
        if s.dy_q < -0x0800 then
            keys = I.bor(I.band(keys, 0xFF7F), DPAD_UP)
        elseif s.dy_q > 0x0800 then
            keys = I.bor(I.band(keys, 0xFFBF), DPAD_DOWN)
        else
            keys = I.band(keys, 0xFF3F)
        end
    end
    return keys
end

-- PartnerAi_InputKnucklesGlide: glide in air, transitioning to wall climb on wall latch.
local function cont_glide(s, ai, partner, leader)
    local keys = ai.keys
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        local anim = partner.anim_state
        keys = I.band(keys, I.bnot(sa3.stage.button_mask("jump")))
        if anim == ANIMATION_CLIMB_IDLE or anim == ANIMATION_CLIMB_MOVE then
            s.func = cont_wall_climb
        else
            set_action(s, ai.tunables, 0)
        end
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    end
    return keys
end

-- PartnerAi_InputGroundAttackEnd: release attack after ground attack and reset to action 0.
local function cont_ground_attack_release(s, ai, partner, leader)
    local keys = I.band(ai.keys, I.bnot(sa3.stage.button_mask("attack")))
    set_action(s, ai.tunables, 0)
    return keys
end

-- PartnerAi_InputAirAttack / PartnerAi_InputDownAttack: air-steer until landing, then clear attack | DPAD_DOWN.
local function cont_air_attack_down_steer(s, ai, partner, leader)
    local keys = ai.keys
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        keys = I.band(keys, I.bnot(I.bor(sa3.stage.button_mask("attack"), DPAD_DOWN)))
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    end
    return keys
end

-- PartnerAi_InputSonicTrickUp: air-steer until landing, then clear attack | DPAD_UP.
local function cont_air_attack_up_steer(s, ai, partner, leader)
    local keys = ai.keys
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        keys = I.band(keys, I.bnot(I.bor(sa3.stage.button_mask("attack"), DPAD_UP)))
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    end
    return keys
end

-- PartnerAi_InputTailsFlyingAttackEnd: finish fly attack and return to fly action (action 9).
local function cont_fly_attack_finish(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        return I.band(keys, I.bnot(jump))
    end
    local T = ai.tunables
    keys = I.bxor(keys, jump)
    if s.dy_q > 0 then
        if I.band(leader.move_state, MOVE_FLAG_IN_AIR) == 0 or s.dy_q > 0x1000 then
            keys = I.band(keys, I.bnot(jump))
        end
    end
    keys = I.band(keys, 0xFFCF)
    if s.dx_q > T.steer_deadzone_q then
        keys = I.bor(keys, DPAD_RIGHT)
    end
    if s.dx_q < -T.steer_deadzone_q then
        keys = I.bor(keys, DPAD_LEFT)
    end
    set_action(s, T, 9)
    return keys
end

-- ============================== Action Entry Functions ==============================

-- 0: PartnerAi_InputRepeatLast
local function act_hold(s, ai, partner, leader)
    return ai.keys
end

-- 1: PartnerAi_InputStartPause
local function act_idle(s, ai, partner, leader)
    s.sub_timer = I.band(I.lsr(I.rand32(), 8), 0x1F) + 6
    s.func = cont_hold_until_timer
    return 0
end

-- 2: PartnerAi_InputStepTowardDestination
local function act_walk(s, ai, partner, leader)
    local keys = 0
    if s.goal_x_q > partner.x_q then
        keys = DPAD_RIGHT
    elseif s.goal_x_q < partner.x_q then
        keys = DPAD_LEFT
    end
    set_action(s, ai.tunables, 0)
    return keys
end

-- 3: PartnerAi_InputJumpWhenGrounded
local function act_jump(s, ai, partner, leader)
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
        return ai.keys
    end
    s.func = cont_jump_press
    return cont_jump_press(s, ai, partner, leader)
end

-- 4: PartnerAi_InputLookUp
local function act_look_up(s, ai, partner, leader)
    s.func = cont_hold_until_timer
    s.sub_timer = I.band(I.lsr(I.rand32(), 8), 0x3F) + 0x20
    return DPAD_UP
end

-- 5: PartnerAi_InputLookDown
local function act_crouch(s, ai, partner, leader)
    s.func = cont_hold_until_timer
    s.sub_timer = I.band(I.lsr(I.rand32(), 8), 0x3F) + 0x20
    return DPAD_DOWN
end

-- 6: PartnerAi_InputTapDown
local function act_crouch_tap(s, ai, partner, leader)
    set_action(s, ai.tunables, 0)
    return DPAD_DOWN
end

-- 7: PartnerAi_InputSpindashCrouch
local function act_spindash(s, ai, partner, leader)
    if partner.ground_speed_q == 0 then
        s.func = cont_spindash_charge
        s.sub_timer = I.band(I.rand32(), 0x3F) + 0x10
    end
    return DPAD_DOWN
end

-- 8: PartnerAi_InputSteerInAir
local function act_air_steer(s, ai, partner, leader)
    local keys = ai.keys
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    else
        set_action(s, ai.tunables, 0)
    end
    return keys
end

-- 9: PartnerAi_InputFly
local function act_fly(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        keys = I.band(keys, I.bnot(jump))
    else
        local T = ai.tunables
        keys = I.band(keys, 0xFFCF)
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
        keys = I.bxor(keys, jump)
        if s.dy_q > 0 then
            if I.band(leader.move_state, MOVE_FLAG_IN_AIR) == 0 or s.dy_q > 0x1000 then
                keys = I.band(keys, I.bnot(jump))
            end
        end
    end
    return keys
end

-- 10: PartnerAi_InputCreamAirJumpStart
local function act_umbrella_glide(s, ai, partner, leader)
    local keys = I.band(ai.keys, I.bnot(sa3.stage.button_mask("jump")))
    s.func = cont_umbrella_glide
    return keys
end

-- 11: PartnerAi_InputAmyAirBoostStart
local function act_air_hammer_boost(s, ai, partner, leader)
    local keys = ai.keys
    local atk = sa3.stage.button_mask("attack")
    if I.band(keys, atk) == 0 then
        keys = I.bor(keys, atk)
        s.func = cont_air_attack_steer_release
    else
        keys = I.band(keys, I.bnot(atk))
    end
    return keys
end

-- 12 & 17: PartnerAi_InputSonicTrickUpStart
local function act_air_attack_up(s, ai, partner, leader)
    local keys = ai.keys
    local atk = sa3.stage.button_mask("attack")
    local mask = I.bor(atk, I.band(DPAD_ANY, I.bnot(DPAD_UP)))
    if I.band(keys, mask) ~= 0 or I.band(keys, DPAD_UP) == 0 then
        keys = I.u16(I.bor(I.band(keys, I.bnot(mask)), DPAD_UP))
    else
        keys = I.bor(keys, atk)
        s.func = cont_air_attack_up_steer
    end
    return keys
end

-- 13: PartnerAi_InputKnucklesGlideStart
local function act_glide(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(keys, jump) ~= 0 then
        keys = I.band(keys, I.bnot(jump))
    else
        local T = ai.tunables
        keys = I.bor(keys, jump)
        s.func = cont_glide
        keys = I.band(keys, I.bnot(DPAD_SIDEWAYS))
        if s.dx_q > T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_RIGHT)
        end
        if s.dx_q < -T.steer_deadzone_q then
            keys = I.bor(keys, DPAD_LEFT)
        end
    end
    return keys
end

-- 14: PartnerAi_InputGroundAttackStart
local function act_ground_attack(s, ai, partner, leader)
    local keys = ai.keys
    local atk = sa3.stage.button_mask("attack")
    local mask = I.bor(atk, DPAD_DOWN)
    if I.band(keys, mask) ~= 0 then
        keys = I.band(keys, I.bnot(mask))
    else
        local facing_left = I.band(partner.move_state, MOVE_FLAG_FACING_LEFT) ~= 0
        if s.dx_q < 0 and not facing_left then
            keys = I.bor(I.band(keys, I.bnot(DPAD_RIGHT)), DPAD_LEFT)
        end
        if s.dx_q > 0 and facing_left then
            keys = I.bor(I.band(keys, I.bnot(DPAD_LEFT)), DPAD_RIGHT)
        end
        keys = I.bor(keys, atk)
        s.func = cont_ground_attack_release
    end
    return keys
end

-- 15: PartnerAi_InputAirAttackStart
local function act_air_attack(s, ai, partner, leader)
    local keys = ai.keys
    local atk = sa3.stage.button_mask("attack")
    if I.band(keys, atk) == 0 then
        keys = I.bor(keys, atk)
        s.func = cont_air_attack_down_steer
    else
        keys = I.band(keys, I.bnot(atk))
    end
    return keys
end

-- 16: PartnerAi_InputDownAttackStart
local function act_air_attack_down(s, ai, partner, leader)
    local keys = ai.keys
    local atk = sa3.stage.button_mask("attack")
    local mask = I.bor(atk, I.band(DPAD_ANY, I.bnot(DPAD_DOWN)))
    if I.band(keys, mask) ~= 0 or I.band(keys, DPAD_DOWN) == 0 then
        keys = I.u16(I.bor(I.band(keys, I.bnot(mask)), DPAD_DOWN))
    else
        keys = I.bor(keys, atk)
        s.func = cont_air_attack_down_steer
    end
    return keys
end

-- 18: PartnerAi_InputTailsFlyingAttack
local function act_fly_attack(s, ai, partner, leader)
    local keys = ai.keys
    local jump = sa3.stage.button_mask("jump")
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        set_action(s, ai.tunables, 0)
        keys = I.band(keys, I.bnot(jump))
    else
        keys = I.bxor(keys, jump)
        if s.dy_q > 0 then
            if I.band(leader.move_state, MOVE_FLAG_IN_AIR) == 0 or s.dy_q > 0x1000 then
                keys = I.band(keys, I.bnot(jump))
            end
        end
        local atk = sa3.stage.button_mask("attack")
        if I.band(keys, atk) ~= 0 then
            keys = I.band(keys, I.bnot(atk))
        else
            local facing_left = I.band(partner.move_state, MOVE_FLAG_FACING_LEFT) ~= 0
            if s.dx_q < 0 and not facing_left then
                keys = I.bor(I.band(keys, I.bnot(DPAD_RIGHT)), DPAD_LEFT)
            end
            if s.dx_q > 0 and facing_left then
                keys = I.bor(I.band(keys, I.bnot(DPAD_LEFT)), DPAD_RIGHT)
            end
            keys = I.bor(keys, atk)
            s.func = cont_fly_attack_finish
        end
    end
    return keys
end

-- ============================== Action Trigger Predicates ==============================

-- 1: PartnerAi_ShouldPause
local function trig_idle(s, ai, partner, leader)
    local anim = leader.anim_state
    local prob
    if anim == ANIMATION_IDLE or anim == ANIMATION_SPINDASH then
        prob = 0x0F00
    elseif anim == ANIMATION_LOOK_UP or anim == ANIMATION_CROUCH then
        prob = 0x0100
    else
        prob = 0x0020
    end
    return rand_prob(prob)
end

-- 2: PartnerAi_ShouldStepTowardDestination
local function trig_walk(s, ai, partner, leader)
    if s.action == 3 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
        return false
    end
    local prob = (abs_i(s.dx_q) > 0x1800) and 0x8000 or 0x0100
    return rand_prob(prob)
end

-- 3: PartnerAi_ShouldJump
local function trig_jump(s, ai, partner, leader)
    if s.action == 3 then
        return false
    end
    local pms = partner.move_state
    if I.band(pms, MOVE_FLAG_IN_AIR) ~= 0 then
        return false
    end
    local prob
    if I.band(leader.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
        if s.leader_y_q < (s.partner_y_q + 0x0800) then
            prob = 0x0F00
        else
            prob = 0x0100
        end
    elseif partner.anim_state == ANIMATION_TAG_CHARGE then
        if leader.anim_state ~= ANIMATION_TAG_CHARGE then
            prob = (s.dy_q < -0x0800) and 0x0300 or 0x0F00
        else
            prob = 0x0100
        end
    else
        if I.band(pms, MOVE_FLAG_TAG_SUMMONED) ~= 0 then
            return false
        end
        if partner.anim_state == ANIMATION_PUSH_WALL then
            if leader.anim_state ~= ANIMATION_PUSH_WALL then
                prob = 0x1000
            else
                prob = I.asr(abs_i(s.dx_q) + abs_i(s.dy_q), 8)
            end
        else
            local spd = partner.ground_speed_q
            if I.s32(I.bxor(s.dx_q, spd)) >= 0 then
                local scaled = I.s32(I.shl(spd, 6))
                if abs_i(s.dx_q) < abs_i(scaled) then
                    prob = (s.dy_q <= -0x0800) and 0x0400 or 0x0100
                else
                    prob = (s.dy_q <= -0x0800) and 0x0040 or 0x0020
                end
            else
                if s.dy_q > 0 then
                    prob = 0x0020
                elseif s.dy_q <= -0x1000 then
                    prob = 0x0200
                else
                    prob = 0x0080
                end
            end
        end
    end
    return rand_prob(prob)
end

-- 4: PartnerAi_ShouldLookUp
local function trig_look_up(s, ai, partner, leader)
    local anim = leader.anim_state
    local prob
    if anim == ANIMATION_LOOK_UP then
        prob = 0x1000
    elseif anim == ANIMATION_SPINDASH then
        prob = 0x0010
    else
        prob = 0x0020
    end
    return rand_prob(prob)
end

-- 5: PartnerAi_ShouldLookDown
local function trig_crouch(s, ai, partner, leader)
    local anim = leader.anim_state
    local prob
    if anim == ANIMATION_CROUCH then
        prob = 0x1000
    elseif anim == ANIMATION_SPINDASH then
        prob = 0x0010
    else
        prob = 0x0020
    end
    return rand_prob(prob)
end

-- 7: PartnerAi_ShouldSpindash
local function trig_spindash(s, ai, partner, leader)
    if s.action == 7 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 then
        return false
    end
    -- Pair ability bit 1 (`spin_dash`) must be set (teamAbilities & 6 == 2 or 6).
    if I.band(partner.ability_bits, 2) == 0 then
        return false
    end
    local T = ai.tunables
    local adx = abs_i(s.dx_q)
    local prob
    if adx > T.spindash_trigger_x_q then
        local extra = I.asr(adx - T.spindash_trigger_x_q, 11)
        if extra > 0x100 then
            extra = 0x100
        end
        prob = extra + 0x100
    elseif s.dy_q < -T.spindash_trigger_y_q then
        local extra = I.asr(abs_i(s.dy_q) - T.spindash_trigger_y_q, 11)
        if extra > 0x80 then
            extra = 0x80
        end
        prob = extra + 0x80
    else
        prob = 0x10
    end
    return rand_prob(prob)
end

-- 8: PartnerAi_ShouldSteerInAir
local function trig_air_steer(s, ai, partner, leader)
    return s.action ~= 8 and I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0
end

-- 9: PartnerAi_ShouldFly (flying recovery when goal is above partner)
local function trig_fly(s, ai, partner, leader)
    if s.action == 9 then
        return false
    end
    local pms = partner.move_state
    if I.band(pms, MOVE_FLAG_IN_AIR) == 0 or I.band(pms, MOVE_FLAG_UNDERWATER) ~= 0 then
        return false
    end
    if not partner:has_capability("can_fly") then
        return false
    end
    local ab_air = I.band(partner.ability_bits, 0x180)
    local can_fly_variant
    if partner:has_capability("has_attack_companion") then
        -- Companion-flier (Cream): fly variants are 0x100 and 0x180
        can_fly_variant = (ab_air == 0x100 or ab_air == 0x180)
    else
        -- Standard flier (Tails): fly variants are 0 and 0x180
        can_fly_variant = (ab_air == 0 or ab_air == 0x180)
    end
    if not can_fly_variant or s.dy_q >= -0x1000 then
        return false
    end
    local vy = partner.speed_y_q
    if vy > -0xA8 then
        local prob = (vy < 0xA8) and 0x2000 or 0x0200
        return rand_prob(prob)
    end
    return false
end

-- 10: PartnerAi_ShouldCreamAirJump (umbrella glide when goal is above partner)
local function trig_umbrella_glide(s, ai, partner, leader)
    if s.action == 10 then
        return false
    end
    local pms = partner.move_state
    if I.band(pms, MOVE_FLAG_IN_AIR) == 0 or I.band(pms, MOVE_FLAG_UNDERWATER) ~= 0 then
        return false
    end
    if not (partner:has_capability("has_attack_companion") and I.band(partner.ability_bits, 0x180) == 0x80) then
        return false
    end
    if s.dy_q >= -0x0800 then
        return false
    end
    local vy = partner.speed_y_q
    if vy > -0xA8 then
        local prob = (vy < 0xA8) and 0x2000 or 0x0200
        return rand_prob(prob)
    end
    return false
end

-- 11: PartnerAi_ShouldAmyAirBoost (air hammer boost when goal is above partner)
local function trig_air_hammer_boost(s, ai, partner, leader)
    if s.action == 11 then
        return false
    end
    local pms = partner.move_state
    if I.band(pms, MOVE_FLAG_IN_AIR) == 0 or I.band(pms, MOVE_FLAG_UNDERWATER) ~= 0 then
        return false
    end
    if not (partner:has_capability("can_hammer_bounce") and I.band(partner.ability_bits, 0xC000) == 0x4000) then
        return false
    end
    if s.dy_q >= -0x0800 then
        return false
    end
    local vy = partner.speed_y_q
    if vy > -0xA8 then
        local prob = (vy < 0xA8) and 0x2000 or 0x0200
        return rand_prob(prob)
    end
    return false
end

-- 12: PartnerAi_ShouldSonicTrickUp (vertical air attack up for recovery)
local function trig_air_attack_up_recover(s, ai, partner, leader)
    if s.action == 12 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        return false
    end
    local T = ai.tunables
    if partner:bound_move("attack_air_up") == nil
        or I.band(partner.ability_bits, 0x10000) == 0
        or I.u32(s.dist_sq) > T.air_target_max_dist_sq then
        return false
    end
    if abs_i(s.dx_q) <= 0x2000 and s.dy_q <= -0x1000 then
        local vy = partner.speed_y_q
        if vy > -0xA8 then
            local prob = (vy <= 0xA7) and 0x1000 or 0x0100
            return rand_prob(prob)
        end
    end
    return false
end

-- 13: PartnerAi_ShouldKnucklesGlide (glide toward distant goal)
local function trig_glide(s, ai, partner, leader)
    if s.action == 13 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 then
        return false
    end
    if not partner:has_capability("can_glide") then
        return false
    end
    local ab_air = I.band(partner.ability_bits, 0x180)
    if ab_air ~= 0x80 and ab_air ~= 0x100 and ab_air ~= 0x180 then
        return false
    end
    local T = ai.tunables
    if abs_i(s.dx_q) < T.glide_trigger_x_q then
        return false
    end
    local min_dy = (ab_air == 0x180) and -T.glide_high_y_q or 0
    if s.dy_q < min_dy then
        return false
    end
    local vy = partner.speed_y_q
    if vy > -0xA8 then
        local prob = (vy <= 0xA7) and 0x1000 or 0x0100
        return rand_prob(prob)
    end
    return false
end

-- 14: PartnerAi_ShouldGroundAttackEnemy (ground attack toward enemy target)
local function trig_ground_attack(s, ai, partner, leader)
    if s.action == 14 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) ~= 0 or ai.target_dist_sq == -1 then
        return false
    end
    local T = ai.tunables
    local ab_grd = I.band(partner.ability_bits, 0x18)
    local range_x
    if (partner:has_capability("can_air_dash") and (ab_grd == 0 or ab_grd == 8))
        or (partner:has_capability("has_attack_companion") and (ab_grd == 0 or ab_grd == 8 or ab_grd == 0x10)) then
        range_x = T.ground_attack_long_range_q
    else
        range_x = T.ground_attack_short_range_q
    end
    local max_y = T.attack_range_y_q
    if abs_i(s.dx_q) > range_x or abs_i(s.dy_q) > max_y then
        return false
    end
    return rand_prob(max_y)
end

-- 15: PartnerAi_ShouldAirAttackEnemy (air attack toward enemy target)
local function trig_air_attack(s, ai, partner, leader)
    if s.action == 15 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 or ai.target_dist_sq == -1 then
        return false
    end
    local T = ai.tunables
    local ab_atk = I.band(partner.ability_bits, 0xC000)
    local range_x = 0
    if partner:has_capability("has_attack_companion") and (ab_atk == 0x4000 or ab_atk == 0xC000) then
        range_x = T.air_attack_long_range_q
    elseif (partner:has_capability("can_air_dash")
            or (partner:has_capability("can_fly") and not partner:has_capability("has_attack_companion")))
        and (ab_atk == 0x4000 or ab_atk == 0x8000) then
        range_x = T.air_attack_short_range_q
    elseif (partner:has_capability("can_glide") or partner:has_capability("can_hammer_bounce"))
        and ab_atk == 0x4000 then
        range_x = T.air_attack_short_range_q
    elseif partner:bound_move("attack_air") ~= nil and ab_atk == 0x4000 then
        range_x = T.air_attack_short_range_q
    end
    local max_y = T.attack_range_y_q
    if abs_i(s.dx_q) > range_x or abs_i(s.dy_q) > max_y then
        return false
    end
    return rand_prob(max_y)
end

-- 16: PartnerAi_ShouldDownAttackEnemy (air attack down toward enemy target below)
local function trig_air_attack_down(s, ai, partner, leader)
    if s.action == 16 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 or ai.target_dist_sq == -1 then
        return false
    end
    local T = ai.tunables
    if I.u32(s.dist_sq) > T.air_target_max_dist_sq then
        return false
    end
    if abs_i(s.dx_q) <= T.air_attack_short_range_q and s.dy_q > 0x0FFF then
        if partner:bound_move("attack_air_down") ~= nil and I.band(partner.ability_bits, 0x20000) ~= 0 then
            return rand_prob(T.attack_range_y_q)
        end
    end
    return false
end

-- 17: PartnerAi_ShouldSonicTrickUpEnemy (air attack up toward enemy target above)
local function trig_air_attack_up(s, ai, partner, leader)
    if s.action == 17 or I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 or ai.target_dist_sq == -1 then
        return false
    end
    local T = ai.tunables
    if I.u32(s.dist_sq) > T.air_target_max_dist_sq then
        return false
    end
    local max_x = T.air_attack_short_range_q
    if abs_i(s.dx_q) <= max_x and s.dy_q <= -0x1000 then
        if partner:bound_move("attack_air_up") ~= nil and I.band(partner.ability_bits, 0x10000) ~= 0 then
            return rand_prob(max_x)
        end
    end
    return false
end

-- 18: PartnerAi_ShouldTailsFlyingAttack (fly attack while flying)
local function trig_fly_attack(s, ai, partner, leader)
    if s.action == 18 or s.action ~= 9 then
        return false
    end
    if I.band(partner.move_state, MOVE_FLAG_IN_AIR) == 0 or ai.target_dist_sq == -1 then
        return false
    end
    if partner:has_capability("can_fly")
        and not partner:has_capability("has_attack_companion")
        and I.band(partner.ability_bits, 0x180) == 0x180 then
        local max_r = ai.tunables.attack_range_y_q
        if abs_i(s.dx_q) <= max_r and abs_i(s.dy_q) <= max_r then
            return rand_prob(max_r)
        end
    end
    return false
end

ACTIONS = {
    [0]  = { fn = act_hold,             trigger = nil,                       prio = 0 },
    [1]  = { fn = act_idle,             trigger = trig_idle,                 prio = 1 },
    [2]  = { fn = act_walk,             trigger = trig_walk,                 prio = 2 },
    [3]  = { fn = act_jump,             trigger = trig_jump,                 prio = 3 },
    [4]  = { fn = act_look_up,          trigger = trig_look_up,              prio = 0 },
    [5]  = { fn = act_crouch,           trigger = trig_crouch,               prio = 0 },
    [6]  = { fn = act_crouch_tap,       trigger = nil,                       prio = 0 },
    [7]  = { fn = act_spindash,         trigger = trig_spindash,             prio = 4 },
    [8]  = { fn = act_air_steer,        trigger = trig_air_steer,            prio = 5 },
    [9]  = { fn = act_fly,              trigger = trig_fly,                  prio = 6 },
    [10] = { fn = act_umbrella_glide,   trigger = trig_umbrella_glide,       prio = 6 },
    [11] = { fn = act_air_hammer_boost, trigger = trig_air_hammer_boost,     prio = 6 },
    [12] = { fn = act_air_attack_up,    trigger = trig_air_attack_up_recover,prio = 6 },
    [13] = { fn = act_glide,            trigger = trig_glide,                prio = 6 },
    [14] = { fn = act_ground_attack,    trigger = trig_ground_attack,        prio = 4 },
    [15] = { fn = act_air_attack,       trigger = trig_air_attack,           prio = 6 },
    [16] = { fn = act_air_attack_down,  trigger = trig_air_attack_down,      prio = 6 },
    [17] = { fn = act_air_attack_up,    trigger = trig_air_attack_up,        prio = 6 },
    [18] = { fn = act_fly_attack,       trigger = trig_fly_attack,           prio = 6 },
}

-- ============================== Core Per-Frame Logic ==============================

-- PartnerAi_UpdateCatchUp: record leader safe-ground history and recover/respawn if partner falls too far behind.
local function check_stuck_and_history(s, ai, partner, leader)
    if I.band(partner.move_state, MOVE_FLAG_DEAD) ~= 0 then
        return
    end
    local T = ai.tunables
    history_record(s, ai, T, leader)
    local vw = (sa3.camera and sa3.camera.view_width) or 240
    local vh = (sa3.camera and sa3.camera.view_height) or 160
    local min_dx = math.max(T.history_min_dx_q or 0x1E000, I.shl(2 * vw, 8))
    local min_dy = math.max(T.history_min_dy_q or 0x14000, I.shl(2 * vh, 8))
    local stuck_x = math.max(T.stuck_range_x_q or 0x2D000, I.shl(3 * vw, 8))
    local min_stuck_x = math.floor(min_dx * 1.5)
    if stuck_x < min_stuck_x then
        stuck_x = min_stuck_x
    end
    local stuck_y = math.max(T.stuck_range_y_q or 0x1E000, I.shl(3 * vh, 8))
    local min_stuck_y = math.floor(min_dy * 1.5)
    if stuck_y < min_stuck_y then
        stuck_y = min_stuck_y
    end
    local qdx = leader.x_q - partner.x_q
    local qdy = leader.y_q - partner.y_q
    if abs_i(qdx) < stuck_x and abs_i(qdy) < stuck_y then
        ai.stuck_frames = 0
        return
    end
    local stuck = ai.stuck_frames + 1
    ai.stuck_frames = stuck
    if stuck >= T.stuck_respawn_frames then
        local req_dx = (abs_i(qdx) >= stuck_x) and qdx or 0
        local req_dy = (abs_i(qdy) >= stuck_y) and qdy or 0
        if history_teleport(s, T, partner, leader, req_dx, req_dy) then
            ai.stuck_frames = 0
            return
        end
        partner:set_state("shared.death")
        partner:run_state()
        ai.stuck_frames = 0
    end
end

-- PartnerAi_RandomizeFollowOffset: periodically randomize the partner's horizontal follow offset.
local function update_follow_offset(ai)
    local T = ai.tunables
    local mask = T.follow_offset_period_mask
    if I.band(ai.frame_count, mask) == mask then
        if I.band(I.rand32(), 0xF00) == 0 then
            local r = I.rand32()
            local off = I.band(I.lsr(r, 4), T.follow_offset_mask)
            ai.offset_x_q = off - T.follow_offset_bias_q
        end
    end
end

-- PartnerAi_UpdateDestinationDelta: compute vector and squared pixel distance from partner to current goal.
local function compute_goal_delta(s)
    local dx = s.goal_x_q - s.partner_x_q
    local dy = s.goal_y_q - s.partner_y_q
    local ix = I.asr(dx, 8)
    local iy = I.asr(dy, 8)
    s.dx_q = dx
    s.dy_q = dy
    s.dist_sq = I.s32(I.mul(ix, ix) + I.mul(iy, iy))
    s.angle_1024 = I.atan2_1024(dy, dx)
end

-- PartnerAi_ThinkFollowLeader: choose goal (enemy target cue or leader + offset) and evaluate action triggers.
local function decide_action(s, ai, partner, leader)
    local T = ai.tunables
    update_follow_offset(ai)

    s.partner_x_q = partner.x_q
    s.partner_y_q = partner.y_q
    s.leader_x_q  = leader.x_q
    s.leader_y_q  = leader.y_q

    local act = sa3.stage.act
    local zone = sa3.stage.zone
    local combat_disabled = (act == ACT_SLOT_BOSS) or (act == ACT_SLOT_BONUS_ENEMIES) or (zone == ZONE_INDEX_FINALE)

    if not combat_disabled and ai.target_dist_sq ~= -1 then
        s.goal_x_q = ai.target_x_q
        s.goal_y_q = ai.target_y_q
    else
        local behind = (I.band(leader.move_state, MOVE_FLAG_FACING_LEFT) ~= 0)
            and T.follow_behind_q or -T.follow_behind_q
        s.goal_x_q = leader.x_q + ai.offset_x_q + behind
        s.goal_y_q = leader.y_q + ai.offset_y_q

        local rel_x = s.goal_x_q - partner.x_q
        local rel_y = s.goal_y_q - partner.y_q
        if abs_i(rel_x) < T.follow_near_x_q and abs_i(rel_y) < T.follow_near_y_q then
            if try_action(s, ai, partner, leader, 4) then
                return
            end
            if try_action(s, ai, partner, leader, 5) then
                return
            end
            if not check_trigger(s, ai, partner, leader, 1) then
                return
            end
            set_action(s, T, 1)
            return
        end
    end

    compute_goal_delta(s)

    if not combat_disabled then
        if try_action(s, ai, partner, leader, 14) then return end
        if try_action(s, ai, partner, leader, 17) then return end
        if try_action(s, ai, partner, leader, 16) then return end
        if try_action(s, ai, partner, leader, 15) then return end
        if try_action(s, ai, partner, leader, 18) then return end
    end

    if try_action(s, ai, partner, leader, 9)  then return end
    if try_action(s, ai, partner, leader, 10) then return end
    if try_action(s, ai, partner, leader, 11) then return end
    if try_action(s, ai, partner, leader, 12) then return end
    if try_action(s, ai, partner, leader, 13) then return end
    if try_action(s, ai, partner, leader, 8)  then return end
    if try_action(s, ai, partner, leader, 7)  then return end
    if try_action(s, ai, partner, leader, 3)  then return end
    if try_action(s, ai, partner, leader, 2)  then return end
    try_action(s, ai, partner, leader, 1)
end

-- PartnerAi_UpdateEnemyTargeting: update activity timer and hurt cooldown -> enemy_cue_flag.
local function update_enemy_cue_flag(ai, partner, leader)
    local T = ai.tunables
    local flag = 0
    if partner.invulnerable_frames ~= 0 then
        ai.hurt_cooldown = I.band(I.lsr(I.rand32(), 4), 0xFF) + T.hurt_cooldown_base
    end
    local act_timer = ai.activity_timer
    if I.band(leader.keys_pressed, 0xFF3F) ~= 0 then
        act_timer = act_timer + T.activity_press_bonus
    elseif I.band(leader.keys, 0xFF3F) ~= 0 then
        act_timer = act_timer + T.activity_hold_bonus
    end
    local cap = I.band(I.lsr(I.rand32(), 4), 0xFF) + T.activity_cap_base
    if cap > act_timer then
        cap = act_timer
    end
    ai.activity_timer = cap

    if ai.activity_timer ~= 0 then
        flag = 1
        ai.activity_timer = ai.activity_timer - 1
    end
    if ai.hurt_cooldown ~= 0 then
        flag = 0
        ai.hurt_cooldown = ai.hurt_cooldown - 1
    end
    ai.enemy_cue_flag = flag
end

-- ============================== Solo / Team Size Check (Phase 5B) ==============================

local function resolve_team_size()
    if sa3.stage and sa3.stage.team_size ~= nil then
        local ts = tonumber(sa3.stage.team_size)
        if ts == 1 or ts == 2 then
            return ts
        end
    end
    if sa3.worlds and sa3.worlds.list and sa3.worlds.get and sa3.stage then
        local stage_id = sa3.stage.stage_id
        local level = sa3.stage.level
        local wids = sa3.worlds.list()
        for i = 1, #wids do
            local w = sa3.worlds.get(wids[i])
            if w then
                local function check_list(list)
                    if type(list) ~= "table" then return nil end
                    for j = 1, #list do
                        local a = list[j]
                        if (stage_id and a.stage_id == stage_id)
                            or (level and (a.level_id == level or a.level == level)) then
                            return a.team_size or w.team_size
                        end
                    end
                    return nil
                end
                local ts = check_list(w.acts) or check_list(w.boss_stages) or check_list(w.bonus_stages)
                if not ts and ((stage_id and w.hub_stage == stage_id)
                    or (level and (w.hub_level_id == level or w.hub_level == level))) then
                    ts = w.team_size
                end
                if ts == 1 or ts == 2 then
                    return ts
                end
            end
        end
    end
    if sa3.campaigns and sa3.campaigns.get_chapter then
        local ok, ch = pcall(sa3.campaigns.get_chapter)
        if ok and type(ch) == "table" and (ch.team_size == 1 or ch.team_size == 2) then
            return ch.team_size
        end
    end
    if sa3.characters and sa3.characters.list then
        local ok, ids = pcall(sa3.characters.list)
        if ok and type(ids) == "table" and #ids <= 1 then
            return 1
        end
    end
    return 2
end

local function sync_solo_state(s, partner, leader)
    local cur_level = sa3.stage and sa3.stage.level or nil
    local cur_stage_id = sa3.stage and sa3.stage.stage_id or nil
    if s.team_size == nil or s.solo_level ~= cur_level or s.solo_stage_id ~= cur_stage_id then
        s.solo_level = cur_level
        s.solo_stage_id = cur_stage_id
        s.team_size = resolve_team_size()
    end
    if partner == nil or leader == nil or partner.index == leader.index then
        s.solo = true
    else
        s.solo = (s.team_size == 1)
    end
end

-- ============================== Partner AI Definition ==============================

local function init(ai, partner, leader)
    ai:reset_struct()
    local s = ai.state
    sync_solo_state(s, partner, leader)
    s.action = 0
    s.func = act_hold
    s.action_timer = 0
    s.sub_timer = 0
    s.partner_x_q = 0
    s.partner_y_q = 0
    s.goal_x_q = 0
    s.goal_y_q = 0
    s.dx_q = 0
    s.dy_q = 0
    s.dist_sq = -1
    s.angle_1024 = 0
    s.leader_x_q = 0
    s.leader_y_q = 0
    set_action(s, ai.tunables, 0)
    history_clear(s, ai)
end

local function update(ai, partner, leader)
    local s = ai.state
    if s.func == nil then
        init(ai, partner, leader)
    else
        sync_solo_state(s, partner, leader)
    end
    if s.solo then
        ai.enemy_cue_flag = 0
        ai.target_dist_sq = -1
        ai:push_input(0)
        return 0
    end
    local mode = ai.mode
    check_stuck_and_history(s, ai, partner, leader)
    if mode == 1 then
        decide_action(s, ai, partner, leader)
    end
    local keys = s.func(s, ai, partner, leader)
    ai:push_input(keys)
    local old_timer = s.action_timer
    s.action_timer = old_timer - 1
    if old_timer < 0 then
        set_action(s, ai.tunables, 0)
    end
    ai.target_dist_sq = -1
    update_enemy_cue_flag(ai, partner, leader)
    ai.frame_count = ai.frame_count + 1
    return ai.keys
end

local function teardown(ai)
    -- No persistent native resources to release.
end

local function enemy_cue(ai)
    if ai.state and ai.state.solo then
        return false
    end
    return ai.enemy_cue_flag ~= 0
end

-- PartnerAi_RegisterEnemyTarget: record the closest enemy/target position reported this frame.
local function target_cue(ai, partner, x_q, y_q)
    if ai.state and ai.state.solo then
        return
    end
    local dx = I.asr(x_q - partner.x_q, 8)
    local dy = I.asr(y_q - partner.y_q, 8)
    local dist_sq = I.u32(I.mul(dx, dx) + I.mul(dy, dy))
    if I.u32(ai.target_dist_sq) >= dist_sq then
        ai.target_x_q = x_q
        ai.target_y_q = y_q
        ai.target_dist_sq = I.s32(dist_sq)
    end
end

return {
    init = init,
    update = update,
    teardown = teardown,
    enemy_cue = enemy_cue,
    target_cue = target_cue,
    tunables = {
        -- Follow positioning (Q24.8 fixed-point; 0x100 = 1 px)
        follow_behind_q           = 0x0C00, -- Q(12): base X offset behind leader
        follow_offset_mask        = 0x3FFF, -- random X offset range [0, Q(64))
        follow_offset_bias_q      = 0x2000, -- Q(32): center offset -> [-Q(32), +Q(32))
        follow_offset_period_mask = 0x3F,   -- re-roll check every 64 frames
        follow_near_x_q           = 0x1800, -- Q(24): near-leader idle/mimic X radius
        follow_near_y_q           = 0x1800, -- Q(24): near-leader idle/mimic Y radius

        -- Stuck detection & leader-history recovery
        stuck_range_x_q      = 0x2D000, -- Q(720)
        stuck_range_y_q      = 0x1E000, -- Q(480)
        stuck_respawn_frames = 240,
        history_min_dx_q     = 0x1E000, -- Q(2 * 240)
        history_min_dy_q     = 0x14000, -- Q(2 * 160)
        history_dedup_dx_q   = 0x3C00,  -- Q(60)
        history_dedup_dy_q   = 0x2800,  -- Q(40)

        -- Action timing & steering
        action_min_frames = 60,
        action_rand_mask  = 0x1F,
        steer_deadzone_q  = 0x0200, -- Q(2)

        -- Combat & ability triggers
        ground_attack_long_range_q  = 0x4800, -- Q(72)
        ground_attack_short_range_q = 0x3000, -- Q(48)
        attack_range_y_q            = 0x2000, -- Q(32)
        air_attack_long_range_q     = 0x4000, -- Q(64)
        air_attack_short_range_q    = 0x2000, -- Q(32)
        air_target_max_dist_sq      = 14400,  -- 120 * 120 px^2
        spindash_trigger_x_q        = 0x7800, -- Q(120)
        spindash_trigger_y_q        = 0x7800, -- Q(120)
        glide_trigger_x_q           = 0x5000, -- Q(80)
        glide_high_y_q              = 0x5000, -- Q(80)

        -- Enemy-cue activity & hurt cooldown
        hurt_cooldown_base   = 30,
        activity_press_bonus = 90,
        activity_hold_bonus  = 2,
        activity_cap_base    = 120,
    },
}
