-- Zone 4 Boss: Egg Cube / Jack-in-the-Box (Toy Kingdom)
-- True 1:1 GBA C-to-Lua port of src/game/sa3/bosses/boss_4.c.
-- Win condition: push the boss off the arena right cliff edge (`hp = nil`).
--
-- GBA C sprites (Boss4_Create / Boss4_Draw / Boss4_DrawCockpit / Boss4Arm_InitSprites):
--   - box / box_r:          boss_4_box (1225, var 0/1/2, normal + X_FLIP), OAM order 9, prio 1
--   - lid / lid_r:          boss_4_lid (1226, var 0/1/2, normal + X_FLIP, oy=0), OAM order 9, prio 1
--   - cockpit:              boss_4_cockpit (1227, var 0/1/2, ox=-24, oy=-28), OAM order 10, prio 1
--   - clown_face/coup/neck: 1233/1234/1235, OAM order 11/12, prio 1
--   - mace_node_1..8:       boss_4_gemerl_mace_node (1232, var 0), OAM order 19, prio 1
--   - mace_head:            boss_4_gemerl_mace (1231, var 0), OAM order 11, prio 1
--   - missile_gemerl:       boss_4_gemerl_missile (1228, var 0/1) -> boss_4_gemerl_impact (1229, var 0), OAM order 11, prio 1
--   - missile_sub:          boss_4_arrow (1230, var 0, OAM order 4) -> gemerl_idle (1286) -> gemerl_dash (1291 var 2) -> gemerl_hover_away (1290), OAM order 11, prio 1

local escape = require("bosses/eggman_escape")

local I = sa3.int

local ARENA_LEFT_Q = 0x55000     -- Q(0x550) = Q(1360)
local ARENA_CENTER_Q = 0x5D000   -- Q(0x5D0) = Q(1488)
local ARENA_RIGHT_Q = 0x65000    -- Q(0x650) = Q(1616)
local PINCH_X = 0x618            -- 1560
local CLIFF_MAX_X = 0x677        -- I(qWorldX) > 0x677 -> >= 0x678 (1656) triggers fall defeat
local PLAYER_CLAMP_MIN_Q = 0x54100 -- Q(0x541) = Q(1345)
local PLAYER_CLAMP_MAX_Q = 0x65F00 -- Q(0x65F) = Q(1631)
local MACE_FLOOR_Y_Q = 0xAE00    -- Q(174)

local INVULN_FRAMES = 64         -- 0x40 in boss_4.c:2135
local GUARD_INIT_TIMER = 300     -- 0x12C in boss_4.c:212
local GUARD_REFILL_TIMERS = { 630, 540, 360, 225 } -- kBoss4GuardSpawnIntervals in boss_4.c:155-160
local GUARD_GRAVITY_Q = 24       -- 0x18 in boss_4.c:1051
local GUARD_INIT_VY_Q = -1024    -- (s16)0xFC00 in boss_4.c:987
local GUARD_POOF_FRAMES = 24     -- 0x18 in boss_4.c:1004

local MOVE_FLAG_IN_AIR          = 0x00000004
local MOVE_FLAG_ON_ENTITY       = 0x00000020
local MOVE_FLAG_PUSHING         = 0x00000040
local MOVE_FLAG_DEAD            = 0x00000100
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local MOVE_FLAG_IGNORE_INPUT    = 0x08000000

local DPAD_RIGHT = 0x10
local DPAD_LEFT  = 0x20

local COCKPIT_BOX      = { x1 = -20, y1 = -20, x2 = 20, y2 = 20 }
local CLOWN_ATTACK_BOX = { x1 = -24, y1 = -23, x2 = 26, y2 = 15 }
local MACE_ATTACK_BOX  = { x1 = -20, y1 = -19, x2 = 20, y2 = 20 }
local MISSILE_VAR0_BOX = { x1 = -14, y1 = -28, x2 = 14, y2 = 26 }
local MISSILE_VAR1_BOX = { x1 = -14, y1 = -18, x2 = 14, y2 = 36 }

-- Exact per-frame hurtboxes of boss_4_gemerl_impact (vanilla/sprites/boss_4_gemerl_impact.lua)
local IMPACT_FRAME_BOXES = {
    { until_f = 4,  box = { x1 = -24, y1 = -33, x2 = 24, y2 = 0 } },
    { until_f = 8,  box = { x1 = -24, y1 = -34, x2 = 24, y2 = 0 } },
    { until_f = 12, box = { x1 = -24, y1 = -53, x2 = 24, y2 = 0 } },
    { until_f = 17, box = { x1 = -24, y1 = -58, x2 = 24, y2 = 0 } },
    { until_f = 22, box = { x1 = -24, y1 = -61, x2 = 24, y2 = 0 } },
    { until_f = 28, box = { x1 = -24, y1 = -64, x2 = 24, y2 = -17 } },
    { until_f = 34, box = { x1 = -24, y1 = -64, x2 = 24, y2 = -38 } },
}

local FLASH_PARTS = {
    "box", "box_r", "lid", "lid_r", "cockpit",
    "clown_face", "clown_coupling",
    "clown_neck_1", "clown_neck_2", "clown_neck_3", "clown_neck_4",
    "mace_node_1", "mace_node_2", "mace_node_3", "mace_node_4",
    "mace_node_5", "mace_node_6", "mace_node_7", "mace_node_8",
    "mace_head",
}

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function get_floor_y()
    -- Match GBA boss_4.c:640,674,1048,1603: gCameraState.limitBottom is locked to the boss trigger's bottom (224),
    -- NOT kCameraMapLimits[ZONE_4_BOSS][1] (288).
    return (sa3 and sa3.camera and sa3.camera.max_y and sa3.camera.max_y > 0 and sa3.camera.max_y) or 224
end

local function get_players()
    local plist = (sa3 and sa3.players and sa3.players.list) and sa3.players.list(true) or {}
    return plist
end

local function sync_world_xy(self)
    self.x = self.qx / 256.0
    self.y = self.qy / 256.0
end

-- Exact BossPalAnim_Create(ANIMATION_PALETTE_BOSS_4_A, 0, 0x40, 0) hit flash (palette_boss_4_a.lua)
local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_flash_timer or 0) > 0
    local show_a = true
    if active and step_flash then
        if (self.flash_qdelay or 0) > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        show_a = self.flash_phase
    elseif active then
        show_a = self.flash_phase
    end

    local want_state = active and (show_a and "a" or "b") or "off"
    if self.flash_applied == want_state then
        return
    end
    self.flash_applied = want_state

    local col = active and (show_a and "palette_boss_1_hammer_hit" or "boss_1_hammer_head") or nil
    for i = 1, #FLASH_PARTS do
        local p = self:get_part(FLASH_PARTS[i])
        if p then
            p:set_colors(col)
        end
    end
    local mg = self:get_part("missile_gemerl")
    if mg then
        mg:set_colors((self.missile_is_impact) and nil or col)
    end
end

-- Boss4_SetPlatformVariant(boss, param1)
local function set_box_lid_variant(self, v)
    if self.platform_variant == v then
        return
    end
    self.platform_variant = v
    for _, name in ipairs({ "box", "box_r" }) do
        local p = self:get_part(name)
        if p then p:set_anim("boss_4_box", v) end
    end
    for _, name in ipairs({ "lid", "lid_r" }) do
        local p = self:get_part(name)
        if p then p:set_anim("boss_4_lid", v) end
    end
end

-- Boss4_SetCockpitAnim(boss, param1)
local function set_cockpit_variant(self, v)
    local cp = self:get_part("cockpit")
    if not cp then
        return
    end
    self.cockpit_var = v
    cp:set_anim("boss_4_cockpit", v)
    if v ~= 0 then
        cp:set_rotation(0)
    end
end

-- Boss4_SetMoveMode / Boss4_SetMoveModeInline
local function set_move_mode(self, new_mode)
    if self.move_mode ~= new_mode then
        self.move_mode = new_mode
        if new_mode == 0 then
            self.bounce_count = 0
            self.q_speed_x = 0
            self.q_move_progress = 0
        elseif new_mode == 1 then
            self.q_speed_x = -8
            self.q_move_progress = 0
        elseif new_mode == 2 then
            self.q_speed_x = 0x80
            self.q_move_progress = 0
            if I.asr(self.qx, 8) > 0x66F then
                self.move_mode = 3
            end
        elseif new_mode == 4 then
            self.bounce_count = 0
            self.q_speed_x = 0x800
            self.q_move_progress = 0
        end
    end
end

local function is_cockpit_hittable(self)
    return self.state == "active"
        and not self.defeated
        and self.is_intro == 0
        and self.is_attacking == 0
        and self.cockpit_state == 0
        and self.cockpit_rotation == 0
        and self.hit_cooldown == 0
end

local function sync_cockpit_boxes(self)
    local cp = self:get_part("cockpit")
    if not cp then
        return
    end
    if is_cockpit_hittable(self) then
        cp:set_box("hurtbox", COCKPIT_BOX)
        cp:set_box("attack", COCKPIT_BOX)
    else
        cp:set_box("hurtbox", nil)
        cp:set_box("attack", nil)
    end
end

local function set_mace_visible(self, vis)
    for i = 1, 8 do
        local node = self:get_part("mace_node_" .. i)
        if node then node:set_visible(vis) end
    end
    local mace = self:get_part("mace_head")
    if mace then
        mace:set_visible(vis)
        mace:set_box("attack", vis and MACE_ATTACK_BOX or nil)
    end
end

local function set_clown_visible(self, vis, can_attack)
    local face = self:get_part("clown_face")
    local coup = self:get_part("clown_coupling")
    if face then
        face:set_visible(vis)
        face:set_box("attack", (vis and can_attack) and CLOWN_ATTACK_BOX or nil)
    end
    if coup then coup:set_visible(vis) end
    for i = 1, 4 do
        local neck = self:get_part("clown_neck_" .. i)
        if neck then neck:set_visible(vis) end
    end
end

local function set_missile_visible(self, vis)
    local mg = self:get_part("missile_gemerl")
    if mg then
        mg:set_visible(vis)
        if not vis then
            mg:set_box("attack", nil)
        end
    end
    local ms = self:get_part("missile_sub")
    if ms then
        ms:set_visible(vis)
    end
end

-- Exact Boss4Confetti_Spawn + Boss4Confetti_TaskUpdate (24 confetti particles, 150f, flicker last 30f, grav 7 or 8)
local function clear_confetti(self)
    for i = 1, 24 do
        self:remove_part("confetti_" .. i)
    end
    self.confetti = nil
    self.confetti_timer = 0
end

local function spawn_confetti_burst(self)
    clear_confetti(self)
    self.confetti_timer = 0x96 -- 150
    local q_origin_x = self.qx + I.q(20)
    local q_origin_y = self.qy - I.q(40)
    local wx = I.asr(q_origin_x, 8)
    local wy = I.asr(q_origin_y, 8)
    local list = {}
    for i = 0, 23 do
        local vx = (i - 16) * 16
        if I.band(i, 1) ~= 0 then
            vx = vx - 16
        else
            vx = vx + 16
        end
        local vy = -512
        vy = vy - I.shl(I.band(i, 2), 5)
        vy = vy - I.shl(I.band(i, 1), 6)
        local grav = (i >= 8 and i < 16) and 8 or 7
        local idx = i % 8
        local var = (idx >= 6) and (idx - 6) or idx
        local slot = i + 1
        list[slot] = {
            x_q = q_origin_x,
            y_q = q_origin_y,
            vx_q = vx,
            vy_q = vy,
            grav_q = grav,
            var = var,
        }
        self:add_part("confetti_" .. slot, {
            anim = "boss_4_confetti",
            variant = var,
            x = wx,
            y = wy,
            oam_order = 0,
            priority = 1,
        })
    end
    self.confetti = list
end

local function update_confetti(self)
    local list = self.confetti
    if not list or (self.confetti_timer or 0) <= 0 then
        return
    end
    self.confetti_timer = self.confetti_timer - 1
    if self.confetti_timer == 0 then
        clear_confetti(self)
        return
    end
    if self.confetti_timer < 30 and I.band(self.confetti_timer, 2) ~= 0 then
        for i = 1, 24 do
            local cp = self:get_part("confetti_" .. i)
            if cp then cp:set_visible(false) end
        end
        return
    end
    for i = 1, 24 do
        local c = list[i]
        c.x_q = c.x_q + c.vx_q
        c.vy_q = c.vy_q + c.grav_q
        c.y_q = c.y_q + c.vy_q
        local cp = self:get_part("confetti_" .. i)
        if cp then
            cp:set_visible(true)
            cp:set_pos(I.asr(c.x_q, 8), I.asr(c.y_q, 8))
        end
    end
end

-- Forward declaration for mutual references
local start_attack

-- Boss4Arm_InitSprites + Boss4Arm_SpawnMace / Boss4Arm_SpawnClown / Boss4Arm_SpawnMissile
local function init_attack_state(self, index)
    local arm = {
        is_active = 1,
        state = 0,
        timer = 0,
        phase_angle = 0,
        q_offset_y = 0,
        sway_amplitude = 0,
        impact_frame = 0,
    }
    self.arm = arm
    set_mace_visible(self, false)
    set_clown_visible(self, false, false)
    set_missile_visible(self, false)

    if index == 0 then
        self.arm_rotation = 0
        self.q_arm_x = self.qx + I.q(8)
        self.q_arm_y = self.qy - I.q(32)
        local mace = self:get_part("mace_head")
        if mace then
            mace:set_anim("boss_4_gemerl_mace", 0)
            mace:set_oam_order(11)
            mace:set_priority(1)
            mace:set_rotation(0)
            mace:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
            mace:set_visible(true)
            mace:set_box("attack", MACE_ATTACK_BOX)
        end
        for i = 1, 8 do
            local node = self:get_part("mace_node_" .. i)
            if node then
                node:set_anim("boss_4_gemerl_mace_node", 0)
                node:set_oam_order(19)
                node:set_priority(1)
                node:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
                node:set_visible(false)
            end
        end
    elseif index == 1 then
        self.q_arm_x = self.qx
        self.q_arm_y = self.qy - I.q(32)
        local face = self:get_part("clown_face")
        if face then
            face:set_anim("boss_4_clown_face", 4)
            face:set_oam_order(11)
            face:set_priority(1)
            face:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
            face:set_visible(true)
            face:set_box("attack", (self.is_intro == 0) and CLOWN_ATTACK_BOX or nil)
        end
        local coup = self:get_part("clown_coupling")
        if coup then
            coup:set_anim("boss_4_clown_coupling", 0)
            coup:set_oam_order(12)
            coup:set_priority(1)
            coup:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
            coup:set_visible(true)
        end
        for i = 1, 4 do
            local neck = self:get_part("clown_neck_" .. i)
            if neck then
                neck:set_anim("boss_4_clown_neck", 0)
                neck:set_oam_order(12)
                neck:set_priority(1)
                neck:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
                neck:set_visible(true)
            end
        end
    elseif index == 2 then
        self.q_arm_x = I.q(500)
        self.q_arm_y = 0
        self.q_part_x = I.q(500)
        self.q_part_y = 0
        self.missile_is_impact = false
        local mg = self:get_part("missile_gemerl")
        if mg then
            mg:set_anim("boss_4_gemerl_missile", 0)
            mg:set_oam_order(11)
            mg:set_priority(1)
            mg:set_pos(500, 0)
            mg:set_visible(true)
            mg:set_box("attack", MISSILE_VAR0_BOX)
        end
        local ms = self:get_part("missile_sub")
        if ms then
            ms:set_anim("boss_4_arrow", 0)
            ms:set_oam_order(4)
            ms:set_priority(1)
            ms:set_flip(false, false)
            ms:set_pos(500, 0)
            ms:set_visible(true)
        end
    end
end

-- Boss4_ChooseAttack(boss)
start_attack = function(self)
    local qx = self.qx
    local band_idx
    if qx > 0x62FFF then
        band_idx = 3
    elseif qx > 0x611FF then
        band_idx = 2
    elseif qx > 0x5D5FF then
        band_idx = 1
    else
        band_idx = 0
    end

    local atk = 0
    local rnd = (I.rand32 and (I.rand32() % 100)) or math.random(0, 99)
    if band_idx == 0 then
        atk = 1
        if rnd < 0x1E then
            atk = 2
        end
    elseif band_idx == 1 then
        atk = 2
        if rnd > 0x27 then
            atk = 1
            if rnd < 0x46 then
                atk = 0
            end
        end
    elseif band_idx == 2 then
        atk = 2
        if rnd > 0x31 then
            atk = 1
            if rnd <= 0x59 then
                atk = 0
            end
        end
    elseif band_idx == 3 then
        if rnd <= 0x31 then
            atk = 2
        end
    end

    self.attack_kind = atk
    if self.is_intro ~= 0 then
        self.attack_kind = 1
    end

    init_attack_state(self, self.attack_kind)
    if self.attack_kind == 1 then
        spawn_confetti_burst(self)
    end
    self.is_attacking = 1
end

-- Boss4Arm_UpdateMace: Attack 0 (Gemerl Mace)
local function tick_mace_logic(self, arm)
    local st = arm.state
    if st == 0 then
        arm.timer = 0x3C
        self.arm_rotation = 0
        arm.state = 10
    elseif st == 0xA then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            self.q_arm_vel_x = 0
            self.q_arm_vel_y = -0x400
            arm.state = 100
        end
    elseif st == 100 then
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        if self.q_arm_y <= (self.qy - I.q(80)) then
            self.q_arm_vel_x = -0x100
            self.q_arm_vel_y = -0x300
            arm.state = 0xC8
        end
    elseif st == 0xC8 then
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        self.q_arm_vel_y = self.q_arm_vel_y + 0x20
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        if self.q_arm_y > 0xADFF then
            self.q_arm_y = MACE_FLOOR_Y_Q
            self.q_arm_vel_x = -0x100
            self.q_arm_vel_y = -0x300
            self:play_sound("se.boss_4.slam") -- SFX_BOSS4_MACE_SWING
            self:screen_shake(0x800, 0x40, 0, -1, 0x91)
            arm.state = 0xD2
        end
        local rot = I.u16(self.arm_rotation)
        if rot == 0x380 then
            return
        end
        self.arm_rotation = I.band(rot - 2, 0x3FF)
    elseif st == 0xD2 then
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        self.q_arm_vel_y = self.q_arm_vel_y + 0x20
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        if self.q_arm_y <= 0xADFF then
            return
        end
        self.q_arm_y = MACE_FLOOR_Y_Q
        self.q_arm_vel_x = -0x100
        self.q_arm_vel_y = -0x200
        self:play_sound("se.boss_4.slam") -- SFX_BOSS4_MACE_SWING
        self:screen_shake(0x800, 0x40, 0, -1, 0x91)
        arm.state = 0xDC
    elseif st == 0xDC then
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        self.q_arm_vel_y = self.q_arm_vel_y + 0x20
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        if self.q_arm_y >= MACE_FLOOR_Y_Q then
            self.q_arm_y = MACE_FLOOR_Y_Q
            self.q_arm_vel_x = 0
            self.q_arm_vel_y = 0
            self:play_sound("se.boss_4.slam") -- SFX_BOSS4_MACE_SWING
            self:screen_shake(0x800, 0x80, 0, -1, 0x91)
            arm.timer = 0x3C
            arm.state = 0xE6
        end
    elseif st == 0xE6 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.phase_angle = 0
            self.swing_count = 0
            self.swing_stage = 0
            self.arm_rotation = 0x380
            if I.band(I.u16(self.countdown), 1) ~= 0 then
                arm.state = 0x12C
            else
                arm.state = 0x15E
            end
            self:play_sound("se.boss_4.laser") -- SFX_BOSS4_MACE_IMPACT
        end
    elseif st == 0x12C then
        self.q_arm_vel_x = I.div(I.sin(arm.phase_angle), 64)
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        if self.swing_stage == 0 then
            self.arm_rotation = I.band(self.arm_rotation - 4, 0x3FF)
            if self.arm_rotation == 0x300 then
                self.swing_stage = 1
            end
        elseif self.swing_stage == 1 then
            self.arm_rotation = I.band(I.u16(self.arm_rotation) + 4, 0x3FF)
            if self.arm_rotation == 0x380 then
                self.swing_stage = 2
            end
        end
        arm.phase_angle = arm.phase_angle + 8
        if arm.phase_angle > 0x01FF then
            arm.phase_angle = 0
            self.swing_stage = 0
            self.swing_count = self.swing_count + 1
            if self.swing_count > 1 then
                arm.timer = 0x3C
                arm.state = 0x190
            else
                self:play_sound("se.boss_4.laser") -- SFX_BOSS4_MACE_IMPACT
            end
        end
        if I.band(arm.phase_angle, 0x7F) == 0 then
            self:spawn_projectile({
                x = I.asr(self.q_arm_x, 8) - 16,
                y = I.asr(self.qy, 8) - 4,
                vx = 0,
                vy = 0,
                gravity = 0,
                radius = 0,
                life = 0x10,
                damage = false,
                anim = "small_dust_particle",
                variant = 0,
            })
        end
    elseif st == 0x15E then
        self.q_arm_vel_x = I.div(I.sin(arm.phase_angle), 64)
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        if self.swing_stage == 0 then
            self.arm_rotation = I.band(I.u16(self.arm_rotation) - 8, 0x3FF)
            if self.arm_rotation == 0x300 then
                self.swing_stage = 1
            end
        elseif self.swing_stage == 1 then
            self.arm_rotation = I.band(self.arm_rotation + 8, 0x3FF)
            if self.arm_rotation == 0x380 then
                self.swing_stage = 2
            end
        end
        arm.phase_angle = arm.phase_angle + 0x10
        if arm.phase_angle > 0x01FF then
            arm.phase_angle = 0
            self.swing_stage = 0
            self.swing_count = self.swing_count + 1
            if self.swing_count > 3 then
                arm.timer = 0x3C
                arm.state = 0x190
            else
                self:play_sound("se.boss_4.laser") -- SFX_BOSS4_MACE_IMPACT
            end
        end
        if I.band(arm.phase_angle, 0x7F) == 0 then
            self:spawn_projectile({
                x = I.asr(self.q_arm_x, 8) - 16,
                y = I.asr(self.qy, 8) - 4,
                vx = 0,
                vy = 0,
                gravity = 0,
                radius = 0,
                life = 0x10,
                damage = false,
                anim = "small_dust_particle",
                variant = 0,
            })
        end
    elseif st == 0x190 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.phase_angle = 0
            self.swing_stage = 0
            local r0 = self.q_arm_x - I.q(8)
            local r1 = self.qx
            self.q_arm_vel_x = I.div(r1 - r0, 64)
            self.q_part_y = self.q_arm_y
            arm.state = 0x19A
        end
    elseif st == 0x19A then
        self.q_arm_x = self.q_arm_x + self.q_arm_vel_x
        local arc_y = I.div(I.sin(arm.phase_angle) * 0x50, 0x40)
        self.q_arm_y = self.q_part_y - arc_y
        if self.swing_stage == 0 then
            self.arm_rotation = I.band(self.arm_rotation - 0x10, 0x3FF)
            if self.arm_rotation == 0x280 then
                self.swing_stage = 2
            end
        elseif self.swing_stage == 1 then
            if arm.phase_angle >= 0x100 then
                self.swing_stage = 2
            end
        elseif self.swing_stage == 2 then
            self.arm_rotation = I.band(I.u16(self.arm_rotation) + 0x10, 0x3FF)
            if self.arm_rotation == 0 then
                self.swing_stage = 10
            end
        end
        arm.phase_angle = arm.phase_angle + 8
        if arm.phase_angle > 0x01E0 then
            arm.state = 0x3E8
        end
    elseif st == 0x7D0 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.state = 0x3E8
            return
        end
    elseif st == 0x3E8 then
        arm.is_active = 0
        arm.state = 0x3F2
    end
end

-- Boss4Arm_UpdateClown: Attack 1 (Jack-in-the-Box Clown)
local function tick_clown_logic(self, arm)
    local q_sway_offset_y = 0
    local st = arm.state
    local face = self:get_part("clown_face")
    if st == 0 then
        arm.timer = 0
        arm.phase_angle = 0
        arm.q_offset_y = -0x2000
        arm.sway_amplitude = 0x18
        arm.state = 10
    elseif st == 10 then
        arm.q_offset_y = arm.q_offset_y - I.q(8)
        if arm.q_offset_y <= -I.q(100) then
            arm.q_offset_y = -I.q(100)
            arm.state = 100
        end
    elseif st == 100 then
        q_sway_offset_y = I.div(I.sin(arm.phase_angle) * arm.sway_amplitude, 64)
        arm.phase_angle = I.band(arm.phase_angle - 32, 0x3FF)
        if arm.phase_angle == 0 then
            arm.sway_amplitude = arm.sway_amplitude - 8
            if arm.sway_amplitude <= 0 then
                arm.state = 0xC8
            end
        end
        local fv = 4
        if arm.phase_angle >= 0xC0 and arm.phase_angle <= 0x140 then
            fv = 1
        elseif arm.phase_angle > 0x140 and arm.phase_angle < 0x2C0 then
            fv = 2
        elseif arm.phase_angle >= 0x2C0 and arm.phase_angle <= 0x340 then
            fv = 3
        end
        if face then face:set_anim("boss_4_clown_face", fv) end
    elseif st == 200 then
        if face then face:set_anim("boss_4_clown_face", 0) end
        arm.timer = 0x3C
        arm.state = 210
    elseif st == 210 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.state = 0x12C
        end
    elseif st == 300 then
        arm.q_offset_y = arm.q_offset_y + 0x400
        if arm.q_offset_y >= -I.q(32) then
            arm.q_offset_y = -0x2000
            arm.state = 0x3E8
        end
    elseif st == 1000 then
        arm.is_active = 0
        arm.state = 0x3F2
    end

    self.q_arm_x = self.qx
    self.q_arm_y = self.qy + arm.q_offset_y + q_sway_offset_y
end

-- Boss4Arm_UpdateMissile: Attack 2 (Gemerl Missile Dive)
local function tick_missile_logic(self, arm, plist)
    local track_player = false
    local st = arm.state
    local mg = self:get_part("missile_gemerl")
    local ms = self:get_part("missile_sub")

    if st == 0x0 then
        arm.timer = 0x3C
        arm.state = 0xA
    elseif st == 0xA then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.phase_angle = 0
            self.q_arm_x = self.qx
            self.q_arm_y = self.qy - 0x1C00 -- + 0xFFFFE400
            self.q_arm_vel_x = 0
            self.q_arm_vel_y = -I.q(4)
            arm.state = 0x64
            self:play_sound("se.boss_4.attack_1") -- SFX_BOSS4_MISSILE_LAUNCH
        end
    elseif st == 0x64 then
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        if I.asr(self.q_arm_y, 8) < -0x28 then
            arm.timer = 0xB4
            arm.state = 0xC8
        end
    elseif st == 0xC8 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            arm.timer = 0xA
            arm.state = 0xD2
        else
            track_player = true
        end
    elseif st == 0xD2 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            if mg then
                mg:set_anim("boss_4_gemerl_missile", 1)
                mg:set_box("attack", MISSILE_VAR1_BOX)
            end
            self.q_arm_x = self.q_part_x
            self.q_arm_vel_y = 0x800
            self.q_part_y = 0x12C00
            arm.state = 0x12C
        end
    elseif st == 0x12C then
        self.q_arm_y = self.q_arm_y + self.q_arm_vel_y
        local dist = 16
        if sa3 and sa3.terrain and sa3.terrain.probe then
            dist = sa3.terrain.probe(I.asr(self.q_arm_y, 8), I.asr(self.q_arm_x, 8), 1, "down")
        end
        local floor_y = get_floor_y()
        if dist < 0 or I.asr(self.q_arm_y, 8) > floor_y then
            self.q_arm_y = self.q_arm_y + I.q(dist)
            self.missile_is_impact = true
            arm.impact_frame = 0
            if mg then
                mg:set_colors(nil)
                mg:set_anim("boss_4_gemerl_impact", 0)
                mg:set_box("attack", IMPACT_FRAME_BOXES[1].box)
            end
            self.q_part_x = self.q_arm_x
            self.q_part_y = self.q_arm_y - 0xA00 -- + 0xFFFFF600
            if ms then
                ms:set_anim("gemerl_idle", 0)
                ms:set_oam_order(11)
                ms:set_priority(1)
                ms:set_flip(true, false)
            end
            self:screen_shake(0x800, 0x40, 0, -1, 0x91)
            self:play_sound("se.boss_4.attack_2") -- SFX_BOSS4_MISSILE_FLY
            arm.timer = 0x22
            arm.state = 0x190
        end
    elseif st == 0x190 then
        if mg and self.missile_is_impact then
            arm.impact_frame = arm.impact_frame + 1
            for k = 1, #IMPACT_FRAME_BOXES do
                if arm.impact_frame < IMPACT_FRAME_BOXES[k].until_f then
                    mg:set_box("attack", IMPACT_FRAME_BOXES[k].box)
                    break
                end
            end
        end
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            self.q_arm_x = 0x1F400 -- Q(500)
            self.missile_is_impact = false
            if mg then
                mg:set_box("attack", nil)
            end
            arm.timer = 0x78
            arm.state = 0x19A
        end
    elseif st == 0x19A then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            if ms then
                ms:set_anim("gemerl_dash", 2) -- 0x50B var 2
            end
            arm.timer = 0x64
            arm.state = 0x1A4
        end
    elseif st == 0x1A4 then
        arm.timer = arm.timer - 1
        if arm.timer == 0 then
            if ms then
                ms:set_anim("gemerl_hover_away", 0) -- 0x50A var 0
            end
            self.q_arm_vel_x = I.div(self.qx - self.q_part_x, 64)
            self.q_arm_y = self.q_part_y
            arm.phase_angle = 0
            arm.state = 0x1F4
            self:play_sound("se.jump") -- SFX_JUMP
        end
    elseif st == 0x1F4 then
        local arc_y = I.div(I.sin(arm.phase_angle) * 0x60, 64)
        self.q_part_y = self.q_arm_y - arc_y
        self.q_part_x = self.q_part_x + self.q_arm_vel_x
        arm.phase_angle = arm.phase_angle + 8
        if arm.phase_angle > 0x0200 then
            arm.state = 0x3E8
        end
    elseif st == 0x3E8 then
        arm.is_active = 0
        arm.state = 0x3F2
    end

    if track_player then
        local p1 = plist[1]
        local p_qx = p1 and p1.x_q or ARENA_CENTER_Q
        local px_i = I.asr(p_qx, 8)
        if px_i <= 0x540 then
            self.q_part_x = 0x54000
        elseif px_i > 0x63F then
            self.q_part_x = 0x64000
        else
            self.q_part_x = p_qx
        end
        self.q_part_y = 0x9600
    end
end

-- Boss4Arm_Draw: sync active attack sprites
local function sync_attack_sprites(self)
    if not self.arm or self.arm.is_active == 0 or self.is_alive == 0 then
        return
    end
    if self.attack_kind == 0 then
        local mx = I.asr(self.q_arm_x, 8)
        local my = I.asr(self.q_arm_y, 8)
        local mace = self:get_part("mace_head")
        if mace then
            mace:set_pos(mx, my)
            mace:set_rotation((self.arm_rotation * 360.0) / 1024.0)
        end
        local show_chain = (self.q_arm_y ~= (self.qy - I.q(32)))
        if show_chain then
            local cx_q = self.qx
            local cy_q = self.qy - I.q(56)
            local dx_q = self.q_arm_x - cx_q
            local dy_q = self.q_arm_y - cy_q
            local ang = I.atan2_1024(I.asr(dy_q, 8), I.asr(dx_q, 8))
            local dist_sq = dx_q * dx_q + dy_q * dy_q
            local dist = math.floor(math.sqrt(dist_sq))
            local seg_len = I.div(dist, 8)
            local step_x = I.div(seg_len * I.cos(ang), 0x4000)
            local step_y = I.div(seg_len * I.sin(ang), 0x4000)
            for i = 1, 8 do
                local node = self:get_part("mace_node_" .. i)
                if node then
                    node:set_visible(true)
                    node:set_pos(I.asr(cx_q, 8), I.asr(cy_q, 8))
                end
                cx_q = cx_q + step_x
                cy_q = cy_q + step_y
            end
        else
            for i = 1, 8 do
                local node = self:get_part("mace_node_" .. i)
                if node then node:set_visible(false) end
            end
        end
    elseif self.attack_kind == 1 then
        local fx = I.asr(self.q_arm_x, 8)
        local fy = I.asr(self.q_arm_y, 8)
        local face = self:get_part("clown_face")
        if face then
            face:set_pos(fx, fy)
            face:set_box("attack", (self.is_intro == 0) and CLOWN_ATTACK_BOX or nil)
        end
        local step_q = I.div(-(self.q_arm_y + 0x3C00) + self.qy, 5)
        local seg_y_q = self.q_arm_y + 0x1800
        local coup = self:get_part("clown_coupling")
        if coup then
            coup:set_pos(fx, I.asr(seg_y_q, 8))
        end
        for i = 1, 4 do
            seg_y_q = seg_y_q + step_q
            local neck = self:get_part("clown_neck_" .. i)
            if neck then
                neck:set_pos(fx, I.asr(seg_y_q, 8))
            end
        end
    elseif self.attack_kind == 2 then
        local mg = self:get_part("missile_gemerl")
        if mg then
            mg:set_pos(I.asr(self.q_arm_x, 8), I.asr(self.q_arm_y, 8))
        end
        local ms = self:get_part("missile_sub")
        if ms then
            ms:set_pos(I.asr(self.q_part_x, 8), I.asr(self.q_part_y, 8))
        end
    end
end

-- Boss4Arm_TaskMace / Boss4Arm_TaskClown / Boss4Arm_TaskMissile + Boss4Arm_OnDestroy
local function tick_active_attack(self, plist)
    local arm = self.arm
    if not arm then
        return
    end
    if arm.is_active == 0 or self.is_alive == 0 then
        self.arm = nil
        set_mace_visible(self, false)
        set_clown_visible(self, false, false)
        set_missile_visible(self, false)
        -- Boss4Arm_OnDestroy (boss_4.c:2402-2413)
        if self.is_intro ~= 0 then
            self.cockpit_state = 0
        else
            self.cockpit_state = 0xC8
        end
        return
    end

    if self.attack_kind == 0 then
        tick_mace_logic(self, arm)
    elseif self.attack_kind == 1 then
        tick_clown_logic(self, arm)
    elseif self.attack_kind == 2 then
        tick_missile_logic(self, arm, plist)
    end

    if arm.is_active == 0 or self.is_alive == 0 then
        self.arm = nil
        set_mace_visible(self, false)
        set_clown_visible(self, false, false)
        set_missile_visible(self, false)
        if self.is_intro ~= 0 then
            self.cockpit_state = 0
        else
            self.cockpit_state = 0xC8
        end
        return
    end

    sync_attack_sprites(self)
end

-- Boss4_UpdateCockpit(boss): Cockpit emergence / hurt / tuck-in state machine
local function update_cockpit_state(self)
    local st = self.cockpit_state
    if st == 100 then
        set_box_lid_variant(self, 1)
        -- fallthrough to 101
        set_cockpit_variant(self, 2)
        self.cockpit_timer = 30
        self.cockpit_state = 110
    elseif st == 101 then
        set_cockpit_variant(self, 2)
        self.cockpit_timer = 30
        self.cockpit_state = 110
    elseif st == 110 then
        self.cockpit_timer = self.cockpit_timer - 1
        if self.cockpit_timer == 0 then
            set_cockpit_variant(self, 0)
            self.cockpit_rotation = 0
            self.cockpit_state = 120
            escape.play_hit_voice(self, self.hit_count)
        end
    elseif st == 120 then
        self.cockpit_rotation = self.cockpit_rotation + 0x10
        if self.cockpit_rotation >= 0x100 then
            self.cockpit_state = 130
        end
    elseif st == 130 then
        if self.cockpit_rotation ~= 0x200 then
            self.cockpit_rotation = self.cockpit_rotation + 0x10
        end
        self.q_cockpit_offset_x = self.q_cockpit_offset_x + I.q(1)
        if self.q_cockpit_offset_x >= -I.q(8) then
            self.cockpit_state = 0
        end
    elseif st == 200 then
        self.cockpit_timer = 60
        self.cockpit_state = 210
        set_box_lid_variant(self, 2)
    elseif st == 210 then
        self.cockpit_timer = self.cockpit_timer - 1
        if self.cockpit_timer == 0 then
            self.cockpit_state = 220
        end
    elseif st == 220 then
        self.cockpit_rotation = self.cockpit_rotation - 0x10
        self.q_cockpit_offset_x = self.q_cockpit_offset_x - I.q(1)
        if self.q_cockpit_offset_x <= -I.q(24) then
            self.cockpit_state = 230
        end
    elseif st == 230 then
        self.cockpit_rotation = self.cockpit_rotation - 0x10
        if self.cockpit_rotation == 0 then
            set_box_lid_variant(self, 0)
            set_move_mode(self, 1)
            self.is_attacking = 0
            self.cockpit_state = 0
        end
    end

    self.q_cockpit_x = self.qx + self.q_cockpit_offset_x
    self.q_cockpit_y = self.qy + self.q_cockpit_offset_y
end

-- Boss4_DrawCockpit + Boss4_Draw: Sync cockpit transform & optional player arena clamp (confinePlayers)
local function sync_boss_visuals_and_clamp(self, plist)
    local cp = self:get_part("cockpit")
    if cp then
        cp:set_offset(I.asr(self.q_cockpit_offset_x, 8), I.asr(self.q_cockpit_offset_y, 8))
        if (self.cockpit_var or 0) == 0 then
            cp:set_rotation((self.cockpit_rotation * 360.0) / 1024.0)
        else
            cp:set_rotation(0)
        end
    end
    sync_cockpit_boxes(self)

    if self.confine_players ~= 0 then
        for i = 1, #plist do
            local p = plist[i]
            if p then
                local clamped = false
                if p.x_q >= PLAYER_CLAMP_MAX_Q then
                    p.x_q = PLAYER_CLAMP_MAX_Q
                    clamped = true
                elseif p.x_q <= PLAYER_CLAMP_MIN_Q then
                    p.x_q = PLAYER_CLAMP_MIN_Q
                    clamped = true
                end
                if clamped then
                    p.speed_x_q = 0
                    p.ground_speed_q = 0
                end
            end
        end
    end
end

-- Exact GBA Player_CollideSolidSprite / Player_CalcHitboxContact solid box resolver for sprStandPlatform (box) and sprCockpit (cockpit when isIntro != 0)
local function resolve_solid_box(self, stand_table, pi, p, b_left, b_top, b_right, b_bottom, wx, wy, param4)
    if not p or p.dead then
        return 0
    end
    local ms = p.move_state or 0
    local was_standing = (I.band(ms, MOVE_FLAG_ON_ENTITY) ~= 0) and (stand_table[pi] == true)
    if was_standing then
        ms = I.bor(I.band(ms, I.bnot(MOVE_FLAG_ON_ENTITY)), MOVE_FLAG_IN_AIR)
        p.move_state = ms
    end

    local anim_state = p.anim or 0
    if anim_state == 206 or anim_state == 207 or anim_state == 208 or anim_state == 188 or anim_state == 189 or anim_state == 190 then
        param4 = 1
    end

    local px = I.asr(p.x_q, 8)
    local py = I.asr(p.y_q, 8)
    local anim_slot = p.animation
    if anim_slot == "hanging" or anim_slot == "hanging_turn" then
        if p.gravity_flipped then
            py = py - 32
        else
            py = py + 32
        end
    end

    local hw = p.half_width or 8
    local hh = p.half_height or 16
    local p_left, p_top, p_right, p_bottom = -hw, -hh, hw, hh

    local sx1, sy1, sx2, sy2 = wx + b_left, wy + b_top, wx + b_right, wy + b_bottom
    local px1, py1, px2, py2 = px + p_left, py + p_top, px + p_right, py + p_bottom

    local res = 0
    if (sx1 <= px2 and sx2 >= px1) and (sy1 <= py2 and sy2 >= py1) then
        local mid_x = I.asr(b_left + b_right, 1) + wx
        local mid_y = wy + I.asr(b_top + b_bottom, 1)
        local dx, dy
        if mid_x <= px then
            dx = (wx + b_right) - (p_left + px)
            res = I.bor(res, 0x40000)
        else
            dx = (wx + b_left) - (p_right + px)
            res = I.bor(res, 0x80000)
        end

        local grav = (I.band(p.move_state or 0, MOVE_FLAG_GRAVITY_FLIPPED) ~= 0)
        if mid_y > py then
            mid_y = (wy + b_top) - (py + p_bottom)
            if grav then
                dy = math.min(mid_y - 2, 0)
                res = I.bor(res, 0x20000)
            else
                dy = math.min(mid_y + 5, 0)
                res = I.bor(res, 0x10000)
            end
        else
            mid_y = (wy + b_bottom) - (py + p_top)
            if grav then
                dy = math.max(mid_y - 5, 0)
                res = I.bor(res, 0x10000)
            else
                dy = math.max(mid_y + 2, 0)
                res = I.bor(res, 0x20000)
            end
        end

        if math.abs(dx) < math.abs(dy) then
            res = I.band(res, 0xC0000)
        else
            res = I.band(res, 0x30000)
            if I.band(res, 0x10000) ~= 0 then
                if (p.speed_y_q or 0) < 0 and param4 == 0 then
                    return 0
                end
                if (I.band(p.move_state or 0, MOVE_FLAG_IN_AIR) == 0) and (I.band((p.angle or 0) + 0x20, 0x40) ~= 0) then
                    p.ground_speed_q = 0
                end
            end
        end

        res = I.bor(res, I.band(I.shl(dx, 8), 0xFF00), I.band(mid_y, 0xFF))
        if I.band(res, 0xC0000) ~= 0 then
            if I.band(res, 0xFF00) == 0 then
                res = I.band(res, 0xFFF300FF)
            end
        else
            res = I.band(res, 0xFFFF00FF)
        end
        if I.band(res, 0x30000) == 0 then
            res = I.band(res, 0xFFFFFF00)
        end
    end

    if res ~= 0 then
        if I.band(res, 0x10000) ~= 0 then
            p.move_state = I.band(I.bor(p.move_state or 0, MOVE_FLAG_ON_ENTITY), I.bnot(MOVE_FLAG_IN_AIR))
            stand_table[pi] = true
        else
            stand_table[pi] = false
        end
    elseif was_standing then
        if I.band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) == 0 then
            p.move_state = I.bor(I.band(p.move_state or 0, I.bnot(MOVE_FLAG_PUSHING)), MOVE_FLAG_IN_AIR)
        end
        stand_table[pi] = false
    else
        stand_table[pi] = false
    end

    return res
end

local function apply_solid_push_response(res, p)
    if I.band(res, 0x40000) ~= 0 then
        p.x_q = p.x_q + I.s16(I.band(res, 0xFF00))
        if (p.speed_x_q or 0) < 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if I.band(p.keys or 0, DPAD_LEFT) ~= 0 then
            p.x_q = p.x_q - 256
            p.move_state = I.bor(p.move_state or 0, MOVE_FLAG_PUSHING)
        end
    end
    if I.band(res, 0x80000) ~= 0 then
        p.x_q = p.x_q + I.s16(I.band(res, 0xFF00))
        if (p.speed_x_q or 0) > 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if I.band(p.keys or 0, DPAD_RIGHT) ~= 0 then
            p.x_q = p.x_q + 256
            p.move_state = I.bor(p.move_state or 0, MOVE_FLAG_PUSHING)
        end
    end
end

-- Boss4_CollidePlayer(PlayerActor *p): Box & cockpit solid collision + Cheese target + open-lid top bounce/hurt
local function handle_player_box_collision(self, plist)
    local bx = I.asr(self.qx, 8)
    local by = I.asr(self.qy, 8)
    local cx = I.asr(self.q_cockpit_x, 8)
    local cy = I.asr(self.q_cockpit_y, 8)

    for pi = 1, #plist do
        local p = plist[pi]
        if p and p.interactive then
            if self.state == "active" and self.cockpit_rotation == 0 and self.hit_cooldown == 0 then
                self:register_homing_target(cx, cy)
            end

            -- sprStandPlatform solid box: {-30, -53, +30, 0} (boss_4.c:767-772)
            local was_standing = (I.band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) ~= 0) and (self.standing_box[pi] == true)
            local res = resolve_solid_box(self, self.standing_box, pi, p, -30, -53, 30, 0, bx, by, 0)
            if I.band(res, 0x10000) ~= 0 then
                if self.platform_variant == 1 and self.is_intro == 0 then
                    -- boss_4.c:775-781: open box top
                    if was_standing or (I.band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) ~= 0) then
                        self:hurt_player(p)
                        self.standing_box[pi] = false
                        p.standing_on_object = false
                    else
                        p:set_state("spin_launch_rise")
                        p.speed_y_q = (p.speed_y_q or 0) - 768
                        self.standing_box[pi] = false
                        p.standing_on_object = false
                    end
                else
                    local q_snap = I.s16(I.shl(I.band(res, 0xFF) + 1, 8))
                    p.y_q = I.band(p.y_q + q_snap, I.bnot(0xFF)) - 1
                    p.speed_y_q = 0
                    self:clear_player_attack_hitbox(p)
                end
            else
                apply_solid_push_response(res, p)
            end

            -- boss_4.c:812-845: when isIntro != 0, cockpit sprCockpit is also solid
            if (self.cockpit_state ~= 0 or self.is_intro ~= 0 or self.is_attacking ~= 0) and self.is_intro ~= 0 then
                local cp_res = resolve_solid_box(self, self.standing_cp, pi, p, -20, -20, 20, 20, cx, cy, 0)
                if I.band(cp_res, 0x10000) ~= 0 then
                    local q_snap = I.s16(I.shl(I.band(cp_res, 0xFF) + 1, 8))
                    p.y_q = I.band(p.y_q + q_snap, I.bnot(0xFF)) - 1
                    p.speed_y_q = 0
                    self:clear_player_attack_hitbox(p)
                else
                    apply_solid_push_response(cp_res, p)
                end
            end
        else
            self.standing_box[pi] = false
            self.standing_cp[pi] = false
        end
    end
end

-- Periodic bouncing Toy Guard enemies (boss_4.c:421-438, 976-1107; anim = 0x49F "guard")
local function poof_guard(self, g)
    if g.poofing then
        return
    end
    g.poofing = true
    g.poof_timer = GUARD_POOF_FRAMES
    self:play_sound("se.poof")
    local part = self:get_part(g.part_name)
    if part then
        part:set_visible(true)
        part:set_anim("item_box_cloud_effect", 0)
        part:set_box("attack", nil)
    end
end

local function spawn_guard_enemy(self, idx, p1)
    if not self.guards then
        self.guards = {}
    end

    local vx_q = -256 - idx * 192
    if p1 and p1.x_q > self.qx then
        vx_q = -vx_q
    end
    local vy_q = GUARD_INIT_VY_Q

    local x_q = self.qx
    if self.guard_spawn_parity == 1 then
        if vx_q >= 0 then
            x_q = self.qx - 4096 -- Q(16)
        else
            x_q = self.qx + 4096 -- Q(16)
        end
    end
    local y_q = self.qy - 2048 -- Q(8)

    local flip_h = (vx_q >= 0)
    local hb_x1 = flip_h and -8 or -3
    local hb_x2 = flip_h and 3 or 8
    local hb_y1 = -22
    local hb_y2 = -4

    self.guard_seq = (self.guard_seq or 0) + 1
    local part_name = "guard_" .. self.guard_seq
    local wx = I.asr(x_q, 8)
    local wy = I.asr(y_q, 8)

    self:add_part(part_name, {
        anim = "guard",
        variant = 0,
        x = wx,
        y = wy,
        flip_h = flip_h,
        attack = { x1 = hb_x1, y1 = hb_y1, x2 = hb_x2, y2 = hb_y2 },
        oam_order = 18,
        priority = 1,
    })

    self.guards[#self.guards + 1] = {
        part_name = part_name,
        x_q = x_q,
        y_q = y_q,
        vx_q = vx_q,
        vy_q = vy_q,
        hb_x1 = hb_x1,
        hb_y1 = hb_y1,
        hb_x2 = hb_x2,
        hb_y2 = hb_y2,
        bounced = false,
        poofing = false,
        poof_timer = GUARD_POOF_FRAMES,
    }
end

local function update_guards(self, boss_dead)
    if not self.guards or #self.guards == 0 then
        return
    end
    local floor_y = get_floor_y()
    for i = #self.guards, 1, -1 do
        local g = self.guards[i]
        if (boss_dead or self.is_alive == 0) and not g.poofing then
            poof_guard(self, g)
        end
        if g.poofing then
            g.poof_timer = g.poof_timer - 1
            if g.poof_timer <= 0 then
                self:remove_part(g.part_name)
                table.remove(self.guards, i)
            end
        else
            g.vy_q = g.vy_q + GUARD_GRAVITY_Q
            g.x_q = g.x_q + g.vx_q
            g.y_q = g.y_q + g.vy_q

            local gx = I.asr(g.x_q, 8)
            local gy = I.asr(g.y_q, 8)
            if gy > floor_y + 32 then
                self:remove_part(g.part_name)
                table.remove(self.guards, i)
            else
                if (not g.bounced) and sa3 and sa3.terrain and sa3.terrain.probe then
                    local dist = sa3.terrain.probe(gy, gx, 1, "down")
                    if dist <= 0 then
                        g.y_q = g.y_q + I.q(dist)
                        g.vy_q = I.asr(-(g.vy_q * 3), 3)
                        g.bounced = true
                    end
                end

                self:register_homing_target(gx, gy)

                local atk_p, via_cheese = self:check_attack_overlap(
                    gx + g.hb_x1, gy + g.hb_y1, gx + g.hb_x2, gy + g.hb_y2
                )
                if atk_p and (via_cheese or (I.band(atk_p.move_state or 0, 0x10) == 0)) then
                    if (not via_cheese) and atk_p.in_air and (atk_p.speed_y_q or 0) > 0 then
                        atk_p.speed_y_q = -I.div(atk_p.speed_y_q, 2)
                    end
                    poof_guard(self, g)
                end

                local part = self:get_part(g.part_name)
                if part then
                    part:set_pos(gx, gy)
                end
            end
        end
    end
end

-- Boss4_UpdateMovement(boss): Boss horizontal movement, dust, pinch music, left-wall dash, player carry
local function update_box_movement(self, plist)
    if (self.move_mode == 2 or self.move_mode == 3) and I.band(I.asr(self.q_move_progress, 8), 3) == 0 then
        self:spawn_projectile({
            x = I.asr(self.qx, 8) - 32,
            y = I.asr(self.qy, 8) - 4,
            vx = 0,
            vy = 0,
            gravity = 0,
            radius = 0,
            life = 0x10,
            damage = false,
            anim = "small_dust_particle",
            variant = 0,
        })
    end

    if self.move_mode ~= 4 then
        local ix = I.asr(self.qx, 8)
        if self.music_intense == 0 then
            if ix >= PINCH_X then
                self:set_phase(2)
                self:set_music("mus.vs.boss_pinch")
                self.music_intense = 1
            end
        elseif ix < PINCH_X then
            self:set_phase(1)
            self:set_music("mus.vs.boss")
            self.music_intense = 0
        end
    end

    local prev_qx = self.qx
    local m = self.move_mode
    if m == 1 then
        self.qx = self.qx + self.q_speed_x
        if I.asr(self.qx, 8) <= 0x550 then
            self.qx = ARENA_LEFT_Q
            if self.is_attacking == 0 then
                self.cockpit_state = 0x65
                self.is_attacking = 1
                set_move_mode(self, 4)
            end
        end
    elseif m == 2 then
        self.qx = self.qx + self.q_speed_x
        local limit = is_easy_mode() and 0x1800 or 0x1000
        self.q_move_progress = self.q_move_progress + self.q_speed_x
        if self.q_move_progress >= limit then
            set_move_mode(self, 0)
        end
    elseif m == 3 then
        self.qx = self.qx + self.q_speed_x
        self.q_move_progress = self.q_move_progress + self.q_speed_x
        if self.q_move_progress >= 0x2000 then
            set_move_mode(self, 0)
        end
    elseif m == 4 then
        self.qx = self.qx + self.q_speed_x
        if I.band(self.bounce_count, 1) ~= 0 then
            if I.asr(self.qx, 8) <= 0x550 then
                self.qx = ARENA_LEFT_Q
                self.q_speed_x = -self.q_speed_x
                self.bounce_count = self.bounce_count + 1
            end
        elseif I.asr(self.qx, 8) > 0x64F then
            self.qx = ARENA_RIGHT_Q
            self.q_speed_x = -self.q_speed_x
            self.bounce_count = self.bounce_count + 1
        end

        if I.s8(self.bounce_count) == 10 and I.asr(self.qx, 8) > 0x5CF then
            self.qx = ARENA_CENTER_Q
            set_move_mode(self, 0)
            self.is_intro = 1
            start_attack(self)
            self.is_intro = 0
            set_box_lid_variant(self, 1)
            self:play_sound("se.boss_4.push") -- SFX_BOSS4_ATTACK_B
        end
    end

    local dx_q = self.qx - prev_qx
    if dx_q ~= 0 then
        for pi = 1, #plist do
            local p = plist[pi]
            if p and self.standing_box[pi] and I.band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) ~= 0 then
                p.x_q = p.x_q + dx_q
            end
        end
    end
    sync_world_xy(self)
end

-- Boss4_TakeHit(boss): Triggered when Eggman takes a hit
local function apply_boss_hit(self)
    if self.hit_cooldown ~= 0 then
        return
    end
    self.hit_count = (self.hit_count or 0) + 1
    self.hit_cooldown = INVULN_FRAMES
    self.invuln_frames = INVULN_FRAMES
    self.cockpit_state = 0x64
    self.hurt_flash_timer = INVULN_FRAMES
    self.flash_qdelay = 0
    self.flash_phase = false
    apply_hit_flash(self, true)

    start_attack(self)
    self:play_sound((self.attack_kind == 1) and "se.boss_4.push" or "se.boss_4.move")
    set_move_mode(self, 2)

    local push_q = is_easy_mode() and 0x1800 or 0x1000
    if (self.qx + push_q) > 0x677FF then
        self.confine_players = 1
    end
    sync_cockpit_boxes(self)
end

-- Boss4_BeginDefeat(boss): Freeze players and begin pit fall
local function start_cliff_fall(self, plist)
    self.is_alive = 0
    for i = 1, #plist do
        local p = plist[i]
        if p then
            p.move_state = I.band(I.bor(p.move_state or 0, MOVE_FLAG_IGNORE_INPUT), I.bnot(MOVE_FLAG_ON_ENTITY))
            p.ground_speed_q = 0
            p.speed_x_q = 0
        end
        self.standing_box[i] = false
        self.standing_cp[i] = false
    end
    self.state_timer = 0
    self.state = "fall_defeat"
    set_mace_visible(self, false)
    set_clown_visible(self, false, false)
    set_missile_visible(self, false)
    self.arm = nil
    sync_cockpit_boxes(self)
end

local def = {
    style = "arena",
    hp = nil, -- Push-off win condition (no HP bar)
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        -- Boss4_Create (boss_4.c:192-268)
        self.qx = ARENA_CENTER_Q -- Q(1488)
        self.qy = I.q(math.floor(self.y + 0.5))
        sync_world_xy(self)

        self.state_timer = 0
        self.attack_kind = 0
        self.hit_cooldown = 0
        self.countdown = GUARD_INIT_TIMER
        self.bounce_count = 0
        self.reserved_2e = 0
        self.platform_variant = 0
        self.guard_spawn_parity = 0
        self.is_intro = 1
        self.is_attacking = 0
        self.is_alive = 1
        self.music_intense = 0
        self.reserved_1e = 0
        self.confine_players = 0
        self.move_mode = nil
        set_move_mode(self, 0)

        -- Cockpit init (Boss4_InitCockpit)
        self.cockpit_rotation = 0
        self.cockpit_state = 0
        self.cockpit_timer = 1
        self.q_cockpit_offset_x = -I.q(24)
        self.q_cockpit_offset_y = -I.q(28)
        self.q_cockpit_x = self.qx + self.q_cockpit_offset_x
        self.q_cockpit_y = self.qy + self.q_cockpit_offset_y
        self.cockpit_var = 0

        -- Attack working fields
        self.arm_rotation = 0
        self.swing_count = 0
        self.swing_stage = 0
        self.q_arm_x = self.qx
        self.q_arm_y = self.qy - I.q(32)
        self.q_arm_vel_x = 0
        self.q_arm_vel_y = 0
        self.q_part_x = self.qx
        self.q_part_y = self.qy
        self.arm = nil
        self.confetti = nil
        self.confetti_timer = 0
        self.missile_is_impact = false

        self.hurt_flash_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.guards = {}
        self.guard_seq = 0
        self.standing_box = {}
        self.standing_cp = {}
        self.pre_hit_snap = {}
        self.state = "wait_trigger"

        -- Match zone_4_act_boss_fg/entities.tmj trigger bounds [1296, 1712]
        self:lock_arena(1296, 1712)

        -- Mirrored Egg Cube box halves (boss_4.c:233-260, 903-924)
        self:add_part("box", {
            anim = "boss_4_box",
            variant = 1,
            ox = 0,
            oy = 0,
            flip_h = false,
            oam_order = 9,
            priority = 1,
        })
        self:add_part("box_r", {
            anim = "boss_4_box",
            variant = 1,
            ox = 0,
            oy = 0,
            flip_h = true,
            oam_order = 9,
            priority = 1,
        })
        self:add_part("lid", {
            anim = "boss_4_lid",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = false,
            oam_order = 9,
            priority = 1,
        })
        self:add_part("lid_r", {
            anim = "boss_4_lid",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = true,
            oam_order = 9,
            priority = 1,
        })
        -- Cockpit emerging on the left (-24, -28) behind box (OAM order 10, prio 1)
        self:add_part("cockpit", {
            anim = "boss_4_cockpit",
            variant = 0,
            ox = -24,
            oy = -28,
            oam_order = 10,
            priority = 1,
        })
        -- Attack 1: Jack-in-the-Box Clown
        self:add_part("clown_coupling", {
            anim = "boss_4_clown_coupling",
            variant = 0,
            ox = 0,
            oy = -28,
            visible = false,
            oam_order = 12,
            priority = 1,
        })
        for i = 1, 4 do
            self:add_part("clown_neck_" .. i, {
                anim = "boss_4_clown_neck",
                variant = 0,
                ox = 0,
                oy = -18,
                visible = false,
                oam_order = 12,
                priority = 1,
            })
        end
        self:add_part("clown_face", {
            anim = "boss_4_clown_face",
            variant = 4,
            ox = 0,
            oy = -44,
            visible = false,
            oam_order = 11,
            priority = 1,
        })
        -- Attack 0: Gemerl Mace + 8 chain links (boss_4.c:2077)
        for i = 1, 8 do
            self:add_part("mace_node_" .. i, {
                anim = "boss_4_gemerl_mace_node",
                variant = 0,
                ox = 0,
                oy = -32,
                visible = false,
                oam_order = 19,
                priority = 1,
            })
        end
        self:add_part("mace_head", {
            anim = "boss_4_gemerl_mace",
            variant = 0,
            ox = 8,
            oy = -32,
            visible = false,
            oam_order = 11,
            priority = 1,
        })
        -- Attack 2: Gemerl Missile Dive + Targeting Arrow / Embedded Gemerl
        self:add_part("missile_gemerl", {
            anim = "boss_4_gemerl_missile",
            variant = 0,
            ox = 0,
            oy = -28,
            visible = false,
            oam_order = 11,
            priority = 1,
        })
        self:add_part("missile_sub", {
            anim = "boss_4_arrow",
            variant = 0,
            ox = 0,
            oy = -42,
            visible = false,
            oam_order = 4,
            priority = 1,
        })
    end,

    on_update = function(self)
        local plist = get_players()

        if self.defeated then
            if self.hurt_flash_timer > 0 then
                apply_hit_flash(self, true)
                self.hurt_flash_timer = self.hurt_flash_timer - 1
                if self.hurt_flash_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end
            update_guards(self, true)
            update_confetti(self)
            if escape.tick_escape(self) then
                self:destroy()
            end
            return
        end

        -- Sync invuln counter (Task_LuaBoss decrements b->invulnFrames before on_update)
        if self.hit_cooldown > 0 then
            self.hit_cooldown = self.hit_cooldown - 1
        end
        self.invuln_frames = self.hit_cooldown

        if self.hurt_flash_timer > 0 then
            apply_hit_flash(self, true)
            self.hurt_flash_timer = self.hurt_flash_timer - 1
            if self.hurt_flash_timer == 0 then
                apply_hit_flash(self, false)
            end
        end

        -- Wait for pan + both players inside [1296..1711] (Boss4_TaskAwaitPlayers)
        if self.state == "wait_trigger" then
            handle_player_box_collision(self, plist)
            update_cockpit_state(self)
            sync_boss_visuals_and_clamp(self, plist)
            if (self.trigger_phase or 0) == 2 and #plist > 0 then
                local all_in = true
                for i = 1, #plist do
                    local px = I.asr(plist[i].x_q, 8)
                    if px < 1296 or px >= 1712 then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    if #plist >= 2 and I.asr(plist[1].x_q, 8) < 1342 and plist[2].x_q > plist[1].x_q then
                        plist[1].x_q = I.q(1342)
                    end
                    self:set_music("mus.vs.boss")
                    self.is_attacking = 1
                    self.state = "intro"
                    self.state_timer = 0
                end
            end
            return
        end

        -- Intro sequence (Boss4_TaskIntro: 400 frames)
        if self.state == "intro" then
            self.state_timer = self.state_timer + 1
            handle_player_box_collision(self, plist)

            if self.state_timer == 60 then
                set_cockpit_variant(self, 1)
                self:play_sound("se.boss_4.push") -- SFX_BOSS4_ATTACK_B
                set_box_lid_variant(self, 1)
                self.attack_kind = 1
                start_attack(self)
            elseif self.state_timer == 240 then
                set_cockpit_variant(self, 0)
            elseif self.state_timer == 300 then
                set_box_lid_variant(self, 2)
            elseif self.state_timer == 400 then
                self.state_timer = 0
                self.attack_kind = 1
                self.is_intro = 0
                self.is_attacking = 0
                set_box_lid_variant(self, 0)
                set_move_mode(self, 1)
                self.state = "active"
            end

            update_cockpit_state(self)
            tick_active_attack(self, plist)
            update_confetti(self)
            sync_boss_visuals_and_clamp(self, plist)
            return
        end

        -- Cliff fall + pit explosions + eggman_escape (Boss4_TaskDefeatedFall + Boss4_TaskDefeatedExit)
        if self.state == "fall_defeat" then
            local c = self.state_timer
            if c == 0 then
                self.q_speed_x = 0
                self.countdown = 1
                self.state_timer = 10
            elseif c == 10 then
                self.q_speed_x = math.min(self.q_speed_x + 0x20, 0x400)
                self.qy = self.qy + self.q_speed_x
                sync_world_xy(self)
                local floor_y = get_floor_y()
                if I.asr(self.qy, 8) > floor_y + 80 then
                    self.state_timer = 100
                end
            elseif c == 100 then
                self.is_alive = 0
                self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                self:screen_shake(0x800, 8, 0, -1, 0x91)
                self.countdown = 0xB4
                self.state_timer = 200
            elseif c == 200 then
                local timer = (sa3 and sa3.stage and sa3.stage.timer) or 0
                if I.band(timer, 1) ~= 0 then
                    local ex = I.asr(self.qx, 8)
                    if I.band(timer, 2) ~= 0 then
                        ex = (ex + 32) - I.band(timer, 0x1F) * 2
                    else
                        ex = (ex - 32) + I.band(timer, 0x1F) * 2
                    end
                    local floor_y = get_floor_y()
                    -- BossParticle_Create(6, ex, floorY+16, 0x500, 0x300, 0x14, -0xA)
                    self:spawn_projectile({
                        x = ex,
                        y = floor_y + 16,
                        vx = 0,
                        vy = -5.0,
                        gravity = -10.0 / 256.0,
                        radius = 0,
                        life = 0x14,
                        damage = false,
                        anim = "explosion_1273",
                        variant = 0,
                    })
                end
                if I.band(timer, 0x3F) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end
                self.countdown = self.countdown - 1
                if self.countdown == 0 then
                    self.countdown = 0x3C
                    self.state_timer = 1000
                end
            elseif c == 1000 then
                self.countdown = self.countdown - 1
                if self.countdown == 0 then
                    self.qy = self.qy - I.q(40)
                    sync_world_xy(self)
                    self:set_world_pos(self.x, self.y)
                    self:defeat()
                    return
                end
            end

            for i = 1, #plist do
                local p = plist[i]
                if p then
                    p.move_state = I.bor(p.move_state or 0, MOVE_FLAG_IGNORE_INPUT)
                end
            end
            update_cockpit_state(self)
            update_guards(self, true)
            update_confetti(self)
            sync_boss_visuals_and_clamp(self, plist)
            return
        end

        -- Active combat (Boss4_TaskFight)
        self.state_timer = self.state_timer + 1
        if I.asr(self.qx, 8) > CLIFF_MAX_X then
            start_cliff_fall(self, plist)
            sync_boss_visuals_and_clamp(self, plist)
            return
        end

        -- 1. Solid collision + Cheese target + open-box bounce/hurt
        handle_player_box_collision(self, plist)

        -- 2. Guards tick (attack overlap clears guard attack box before check_player_hits Pass 3)
        self.countdown = self.countdown - 1
        if self.countdown == 0 then
            local idx
            if self.qx >= 0x63000 then     -- Q(0x630)
                idx = 4
            elseif self.qx >= 0x61200 then -- Q(0x612)
                idx = 3
            elseif self.qx >= 0x5D600 then -- Q(0x5D6)
                idx = 2
            else
                idx = 1
            end
            self.countdown = GUARD_REFILL_TIMERS[idx]
            self.guard_spawn_parity = I.bxor(self.guard_spawn_parity, 1)
            local p1 = plist[1]
            spawn_guard_enemy(self, 0, p1)
            spawn_guard_enemy(self, 1, p1)
            spawn_guard_enemy(self, 2, p1)
        end
        update_guards(self, false)

        -- 3. Sync cockpit hurtbox/attack box + snapshot players for exact bounce in on_hit
        sync_cockpit_boxes(self)
        for i = 1, #plist do
            local p = plist[i]
            if p then
                self.pre_hit_snap[i] = {
                    player = p,
                    in_air = p.in_air,
                    vx = p.speed_x_q or 0,
                    vy = p.speed_y_q or 0,
                    gv = p.ground_speed_q or 0,
                    anim = p.anim or 0,
                }
            end
        end

        self:check_player_hits()

        -- 4. Box horizontal movement + cockpit state + active attack + confetti
        update_box_movement(self, plist)
        update_cockpit_state(self)
        tick_active_attack(self, plist)
        update_confetti(self)
        sync_boss_visuals_and_clamp(self, plist)
    end,

    on_hit = function(self, player, part)
        -- Restore exact GBA Boss4_CollidePlayer:851-885 bounce when hit directly by a player (not Cheese)
        if player and self.pre_hit_snap then
            for i = 1, #self.pre_hit_snap do
                local snap = self.pre_hit_snap[i]
                if snap and snap.player == player then
                    local touched_by_c = (player.speed_x_q ~= snap.vx) or (player.speed_y_q ~= snap.vy)
                    if touched_by_c then
                        if snap.in_air then
                            local q_vx = I.asr(I.s16(-snap.vx), 1)
                            local q_vy = I.asr(I.s16(-snap.vy), 1)
                            if math.abs(q_vx) < 384 then -- Q(1.5)
                                q_vx = (q_vx <= 0) and -384 or 384
                            end
                            if math.abs(q_vy) < 384 then -- Q(1.5)
                                q_vy = (q_vy <= 0) and -384 or 384
                            end
                            player.speed_x_q = q_vx
                            player.speed_y_q = q_vy
                            player.x_q = player.x_q + q_vx
                            player.y_q = player.y_q + q_vy
                        else
                            local gv = -snap.gv
                            gv = I.s16(I.div(gv, 2))
                            player.ground_speed_q = gv
                            player.speed_x_q = snap.vx
                            player.speed_y_q = snap.vy
                            player.x_q = player.x_q + gv
                        end
                        if snap.anim == 0xD4 then
                            player:set_state("airborne_spin_ball") -- Player_EnterSpinFall
                        end
                    end
                    break
                end
            end
        end

        apply_boss_hit(self)
    end,

    on_defeat = function(self)
        self.is_alive = 0
        self.arm = nil
        set_mace_visible(self, false)
        set_clown_visible(self, false, false)
        set_missile_visible(self, false)
        local cp = self:get_part("cockpit")
        if cp then
            cp:set_box("hurtbox", nil)
            cp:set_box("attack", nil)
        end
        escape.start_escape(self, {
            zone = 4,
            exact_c = true,
            explode_frames = 150,
            rise_frames = 140,
            flee_vx = 1.0,
            flee_vy = 0.0,
            use_world_exit = true,
            gemerl_ox = 0,
            gemerl_oy = 32,
            unlock_add_x = 480,
        })
        if self.guards then
            for i = 1, #self.guards do
                local g = self.guards[i]
                if g.poofing then
                    local part = self:get_part(g.part_name)
                    if part then part:set_visible(true) end
                else
                    poof_guard(self, g)
                end
            end
        end
    end,

    on_despawn = function(self)
        self.is_alive = 0
        local plist = get_players()
        for i = 1, #plist do
            local p = plist[i]
            if p and (self.standing_box and self.standing_box[i] or self.standing_cp and self.standing_cp[i]) then
                p.move_state = I.band(p.move_state or 0, I.bnot(MOVE_FLAG_ON_ENTITY))
            end
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_4", def)
end

return def
