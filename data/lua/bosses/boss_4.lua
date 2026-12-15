-- Zone 4 Boss: Egg Cube / Jack-in-the-Box (Toy Kingdom) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_4.c.
-- Win condition: push the boss off the arena right cliff edge (`hp = nil`).
--
-- GBA C sprites (CreateEggCube / sub_806FA0C / sub_8070370):
--   - box / box_r:       boss_4_box (1225, var 0/1/2, normal + X_FLIP), OAM order 9
--   - lid / lid_r:       boss_4_lid (1226, var 0/1/2, normal + X_FLIP, oy=0), OAM order 9
--   - cockpit:           boss_4_cockpit (1227, var 0/1/2, ox=-24, oy=-28), OAM order 10
--   - clown_face/coup/neck: OAM order 11/12
--   - mace_node_1..3 / mace_head: OAM order 19/11
--   - target_arrow:      boss_4_arrow (1230, var 0), OAM order 4

local escape = require("bosses/eggman_escape")

local LEFT_CLAMP_OFF = 128.0  -- 1488 - 128 = 1360 (0x550 in boss_4.c)
local CLIFF_WIN_OFF = 168.0   -- 1488 + 168 = 1656 (0x678 in boss_4.c)
local PINCH_X_OFF = 72.0      -- 1488 + 72 = 1560 (0x618 in boss_4.c)
local PUSH_STEP_NORMAL = 16.0 -- 0x1000 / 256 in boss_4.c
local PUSH_STEP_EASY = 24.0   -- 0x1800 / 256 in boss_4.c (1.5x Easy scaling)
local PUSH_SLIDE_SPEED = 2.0
local SLOW_RETURN_SPEED = 0.25
local INVULN_FRAMES = 64      -- 0x40 in boss_4.c:2263
local GUARD_INIT_TIMER = 300  -- 0x12C in boss_4.c:211
local GUARD_REFILL_TIMERS = { 630, 540, 360, 225 } -- gUnknown_080D5880 in boss_4.c:154-159
local GUARD_GRAVITY_Q = 24    -- 0x18 in boss_4.c:1049
local GUARD_INIT_VY_Q = -1024 -- (s16)0xFC00 in boss_4.c:985
local GUARD_POOF_FRAMES = 24  -- 0x18 in boss_4.c:1002
local GUARD_MAX_ACTIVE = 9

local FLASH_PARTS = {
    "box", "box_r", "lid", "lid_r", "cockpit",
    "clown_face", "clown_coupling",
    "clown_neck_1", "clown_neck_2", "clown_neck_3", "clown_neck_4",
    "mace_node_1", "mace_node_2", "mace_node_3", "mace_head",
}

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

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
end

local function set_cockpit_hurtbox(self, enabled)
    self.cockpit_open = enabled
    local cp = self:get_part("cockpit")
    if cp then
        if enabled then
            cp:set_box("hurtbox", { x1 = -20, y1 = -20, x2 = 20, y2 = 20 })
        else
            cp:set_box("hurtbox", nil)
        end
    end
end

local function set_mace_visible(self, vis)
    for i = 1, 3 do
        local node = self:get_part("mace_node_" .. i)
        if node then node:set_visible(vis) end
    end
    local mace = self:get_part("mace_head")
    if mace then
        mace:set_visible(vis)
        if vis then
            mace:set_box("attack", { x1 = -16, y1 = -16, x2 = 16, y2 = 16 })
        else
            mace:set_box("attack", nil)
        end
    end
end

local function position_clown_spring(self, cy)
    -- Exact GBA boss_4.c:2220-2231:
    --   step = (ground_y - (clown_y + 60)) / 5
    --   segment 0: clown_coupling at clown_y + 24
    --   segments 1..4: 4 stacked clown_neck rings at clown_y + 24 + step * i
    local clown_y = self.y + cy
    local step = ((self.ground_y or self.y) - (clown_y + 60.0)) / 5.0
    local base_oy = cy + 24.0
    local coup = self:get_part("clown_coupling")
    if coup then
        coup:set_offset(0, base_oy)
    end
    for i = 1, 4 do
        local neck = self:get_part("clown_neck_" .. i)
        if neck then
            neck:set_offset(0, base_oy + step * i)
        end
    end
end

local function set_clown_visible(self, vis, can_attack)
    local face = self:get_part("clown_face")
    local coup = self:get_part("clown_coupling")
    if face then
        face:set_visible(vis)
        if vis and can_attack ~= false then
            face:set_box("attack", { x1 = -24, y1 = -16, x2 = 24, y2 = 16 })
        else
            face:set_box("attack", nil)
        end
    end
    if coup then coup:set_visible(vis) end
    for i = 1, 4 do
        local neck = self:get_part("clown_neck_" .. i)
        if neck then neck:set_visible(vis) end
    end
end

local function start_clown_pop(self, can_attack)
    self.clown_stage = "rise"
    self.clown_oy = -32.0
    self.clown_angle = 0
    self.clown_amp = 24
    self.clown_hold = 0
    self.clown_can_attack = (can_attack ~= false)
    set_clown_visible(self, true, self.clown_can_attack)
    local face = self:get_part("clown_face")
    if face then
        face:set_offset(0, self.clown_oy)
        face:set_anim("boss_4_clown_face", 4)
    end
    position_clown_spring(self, self.clown_oy)
end

local function update_clown_pop(self)
    if not self.clown_stage then
        return true
    end
    local bounce_dy = 0.0
    local fv = 4
    if self.clown_stage == "rise" then
        self.clown_oy = self.clown_oy - 8.0
        if self.clown_oy <= -100.0 then
            self.clown_oy = -100.0
            self.clown_stage = "bounce"
        end
    elseif self.clown_stage == "bounce" then
        bounce_dy = math.sin((self.clown_angle / 1024.0) * math.pi * 2.0) * self.clown_amp
        self.clown_angle = (self.clown_angle - 32) % 1024
        if self.clown_angle == 0 then
            self.clown_amp = self.clown_amp - 8
            if self.clown_amp <= 0 then
                self.clown_stage = "pause"
                self.clown_hold = 60
            end
        end
        if self.clown_angle >= 0xC0 and self.clown_angle <= 0x140 then
            fv = 1
        elseif self.clown_angle > 0x140 and self.clown_angle < 0x2C0 then
            fv = 2
        elseif self.clown_angle >= 0x2C0 and self.clown_angle <= 0x340 then
            fv = 3
        end
    elseif self.clown_stage == "pause" then
        fv = 0
        self.clown_hold = self.clown_hold - 1
        if self.clown_hold <= 0 then
            self.clown_stage = "retract"
        end
    elseif self.clown_stage == "retract" then
        self.clown_oy = self.clown_oy + 4.0
        if self.clown_oy >= -32.0 then
            self.clown_oy = -32.0
            self.clown_stage = nil
            set_clown_visible(self, false, false)
            return true
        end
    end

    local cy = self.clown_oy + bounce_dy
    local face = self:get_part("clown_face")
    if face then
        face:set_offset(0, cy)
        face:set_anim("boss_4_clown_face", fv)
    end
    position_clown_spring(self, cy)
    return false
end

local function set_box_lid_variant(self, v)
    if self.box_lid_var == v then
        return
    end
    self.box_lid_var = v
    for _, name in ipairs({ "box", "box_r" }) do
        local p = self:get_part(name)
        if p then p:set_anim("boss_4_box", v) end
    end
    for _, name in ipairs({ "lid", "lid_r" }) do
        local p = self:get_part(name)
        if p then p:set_anim("boss_4_lid", v) end
    end
end

local function spawn_confetti_burst(self)
    for i = 0, 23 do
        local vx_q = (i - 16) * 16 + (((i % 2) == 1) and -16 or 16)
        local vy_q = -512 - (((i % 4) >= 2) and 64 or 0) - (((i % 2) == 1) and 64 or 0)
        local grav = (i >= 8 and i < 16) and (8.0 / 256.0) or (7.0 / 256.0)
        self:spawn_projectile({
            x = self.x + 20.0,
            y = self.y - 40.0,
            vx = vx_q / 256.0,
            vy = vy_q / 256.0,
            gravity = grav,
            radius = 0,
            life = 150, -- 0x96 in boss_4.c:1258
            damage = false,
            anim = "boss_4_confetti",
            variant = i % 6,
        })
    end
end

local function update_cockpit_emergence(self)
    local cp = self:get_part("cockpit")
    if not cp then
        return
    end
    local st = self.cp_state
    if st == "hurt_wait" then
        self.cp_timer = self.cp_timer - 1
        if self.cp_timer <= 0 then
            cp:set_anim("boss_4_cockpit", 0)
            self.cp_rot = 0
            self.cp_state = "tuck_in"
        end
    elseif st == "tuck_in" then
        if self.cp_rot < 512 then
            self.cp_rot = self.cp_rot + 16
        end
        if self.cp_rot >= 256 then
            self.cp_ox = math.min(-8.0, self.cp_ox + 1.0)
            if self.cp_ox >= -8.0 then
                self.cp_state = "tucked"
            end
        end
    elseif st == "emerge_wait" then
        self.cp_timer = self.cp_timer - 1
        if self.cp_timer <= 0 then
            self.cp_state = "emerge_out"
        end
    elseif st == "emerge_out" then
        if self.cp_rot > 0 then
            self.cp_rot = self.cp_rot - 16
        end
        self.cp_ox = math.max(-24.0, self.cp_ox - 1.0)
        if self.cp_ox <= -24.0 and self.cp_rot <= 0 then
            self.cp_rot = 0
            self.cp_ox = -24.0
            self.cp_state = "exposed"
            set_cockpit_hurtbox(self, true)
        end
    end
    cp:set_offset(self.cp_ox, -28.0)
    cp:set_rotation((self.cp_rot * 360.0) / 1024.0)
end

-- Periodic bouncing Toy Guard enemies (boss_4.c:420-437, 974-1102; anim = 0x49F "guard")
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
    if #self.guards >= GUARD_MAX_ACTIVE then
        local oldest = table.remove(self.guards, 1)
        if oldest and oldest.part_name then
            self:remove_part(oldest.part_name)
        end
    end

    -- boss_4.c:981-985: vx_q = -Q(1) - idx * 0xC0, mirrored if player 1 is right of boss
    local vx_q = -256 - idx * 192
    if p1 and p1.x > self.x then
        vx_q = -vx_q
    end
    local vy_q = GUARD_INIT_VY_Q

    local bx_q = math.floor(self.x * 256.0 + 0.5)
    local by_q = math.floor(self.y * 256.0 + 0.5)
    local x_q = bx_q
    if self.guard_flip_off == 1 then
        if vx_q >= 0 then
            x_q = bx_q - 4096 -- Q(16)
        else
            x_q = bx_q + 4096 -- Q(16)
        end
    end
    local y_q = by_q - 2048 -- Q(8)

    local flip_h = (vx_q >= 0)
    -- Match guard.lua variant 0 hitbox { -3, -22, 8, -4 } (mirrored when flip_h)
    local hb_x1 = flip_h and -8 or -3
    local hb_x2 = flip_h and 3 or 8
    local hb_y1 = -22
    local hb_y2 = -4

    self.guard_seq = (self.guard_seq or 0) + 1
    local part_name = "guard_" .. self.guard_seq
    local wx = math.floor(x_q / 256)
    local wy = math.floor(y_q / 256)

    self:add_part(part_name, {
        anim = "guard",
        variant = 0,
        x = wx,
        y = wy,
        flip_h = flip_h,
        attack = { x1 = hb_x1, y1 = hb_y1, x2 = hb_x2, y2 = hb_y2 },
        oam_order = 18, -- 0x480 >> 6 in boss_4.c:1007
        priority = 1,   -- 0x1000 in boss_4.c:1014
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
    local cam_max_y = (sa3 and sa3.camera and sa3.camera.max_y) or ((self.ground_y or self.y) + 64)
    for i = #self.guards, 1, -1 do
        local g = self.guards[i]
        if boss_dead and not g.poofing then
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

            local gx = math.floor(g.x_q / 256)
            local gy = math.floor(g.y_q / 256)
            if gy > cam_max_y + 32 then
                self:remove_part(g.part_name)
                table.remove(self.guards, i)
            else
                if (not g.bounced) and sa3 and sa3.terrain and sa3.terrain.probe then
                    local dist = sa3.terrain.probe(gy, gx, 1, "down")
                    if dist <= 0 then
                        g.y_q = g.y_q + dist * 256
                        g.vy_q = math.floor((-(g.vy_q * 3)) / 8)
                        g.bounced = true
                    end
                end

                local atk_p, via_cheese = self:check_attack_overlap(
                    gx + g.hb_x1, gy + g.hb_y1, gx + g.hb_x2, gy + g.hb_y2
                )
                if atk_p and (via_cheese or (((atk_p.move_state or 0) & 0x10) == 0)) then
                    if (not via_cheese) and atk_p.in_air and (atk_p.speed_y or 0) > 0 then
                        atk_p.speed_y = -(atk_p.speed_y * 0.5)
                    end
                    poof_guard(self, g)
                end

                local part = self:get_part(g.part_name)
                if part then
                    part:set_pos(math.floor(g.x_q / 256), math.floor(g.y_q / 256))
                end
            end
        end
    end
end

local def = {
    style = "arena",
    hp = nil, -- Push-off win condition (no HP bar)
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        -- CreateEggCube spawns at worldX = 1488 (trigger_boss_or_goal is at 1536, 192)
        self.center_x = self.x
        self.ground_y = self.y
        self.left_wall_x = self.center_x - LEFT_CLAMP_OFF
        self.cliff_x = self.center_x + CLIFF_WIN_OFF
        self.pinch_x = self.center_x + PINCH_X_OFF
        self.push_remaining = 0.0
        self.return_delay = 0
        self.hurt_flash_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.closing_lid = false
        self.cockpit_open = false
        self.cp_state = "exposed"
        self.cp_ox = -24.0
        self.cp_rot = 0
        self.cp_timer = 0
        self.box_lid_var = nil
        self.dir = -1
        self.timer = 0
        self.state_timer = 0
        self.hit_count = 0
        self.attack_idx = 1 -- boss_4.c:589-591 forces clown + confetti (unk18 = 1) first
        self.state = "wait_trigger"
        self.mace_angle = 0.0
        self.clown_ext = 0.0
        self.drop_x = self.center_x
        self.missile_impacted = false
        self.guard_timer = GUARD_INIT_TIMER
        self.guard_flip_off = 0
        self.guards = {}
        self.guard_seq = 0

        -- Match zone_4_act_boss_fg/entities.tmj trigger bounds [1296, 1712]
        self:lock_arena(self.center_x - 192, self.center_x + 224)

        -- Mirrored Egg Cube box halves (boss_4.c:233-250, 914-922: variant 1 red front, OAM order 9)
        self:add_part("box", {
            anim = "boss_4_box",
            variant = 1,
            ox = 0,
            oy = 0,
            flip_h = false,
            solid = { x1 = -26, y1 = -53, x2 = 26, y2 = 0 },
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
        -- Mirrored lid halves at oy = 0 (boss_4.c:249-258, 903-912)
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
        -- Cockpit emerging on the left (-24, -28) behind box (boss_4.c:1377-1386, OAM order 10)
        self:add_part("cockpit", {
            anim = "boss_4_cockpit",
            variant = 0,
            ox = -24,
            oy = -28,
            oam_order = 10,
            priority = 1,
        })
        -- Attack 1: Jack-in-the-Box Clown (1 coupling + 4 stacked spring neck rings, boss_4.c:1612-1643, 2215-2232)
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
        -- Attack 0: Swinging Gemerl Mace
        for i = 1, 3 do
            self:add_part("mace_node_" .. i, {
                anim = "boss_4_gemerl_mace_node",
                variant = 0,
                ox = -i * 14,
                oy = -24,
                visible = false,
                oam_order = 19,
                priority = 1,
            })
        end
        self:add_part("mace_head", {
            anim = "boss_4_gemerl_mace",
            variant = 0,
            ox = -52,
            oy = -24,
            visible = false,
            oam_order = 11,
            priority = 1,
        })
        -- Attack 2: Targeting Arrow for Gemerl Missile Dive
        self:add_part("target_arrow", {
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
        if self.defeated then
            if self.hurt_flash_timer > 0 then
                apply_hit_flash(self, true)
                self.hurt_flash_timer = self.hurt_flash_timer - 1
                if self.hurt_flash_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end
            update_guards(self, true)
            if escape.tick_escape(self) then
                self:destroy()
            end
            return
        end

        if self.hurt_flash_timer > 0 then
            apply_hit_flash(self, true)
            self.hurt_flash_timer = self.hurt_flash_timer - 1
            if self.hurt_flash_timer == 0 then
                apply_hit_flash(self, false)
            end
        end

        local plist = (sa3 and sa3.players and sa3.players.list) and sa3.players.list(true) or {}

        -- Wait for pan + both players inside [1296..1711] (boss_4.c:313-332)
        if self.state == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 and #plist > 0 then
                local all_in = true
                for i = 1, #plist do
                    local px = math.floor(plist[i].x)
                    if px < 1296 or px >= 1712 then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    if #plist >= 2 and math.floor(plist[1].x) < 1342 and plist[2].x > plist[1].x then
                        plist[1].x = 1342
                    end
                    self:set_music("mus.vs.boss")
                    self.state = "intro"
                    self.state_timer = 0
                end
            end
            self:check_player_hits()
            return
        end

        self.timer = self.timer + 1
        self.state_timer = self.state_timer + 1
        local pinch = (self.phase >= 2)

        -- Intro sequence (Task_EggCube_806EDE8, boss_4.c:335-376: 400 frames)
        if self.state == "intro" then
            if self.state_timer == 60 then
                local cp = self:get_part("cockpit")
                if cp then cp:set_anim("boss_4_cockpit", 1) end
                set_box_lid_variant(self, 1)
                self:play_sound("se.boss_4.attack_2")
                spawn_confetti_burst(self)
                start_clown_pop(self, true)
            elseif self.state_timer == 240 then
                local cp = self:get_part("cockpit")
                if cp then cp:set_anim("boss_4_cockpit", 0) end
            elseif self.state_timer == 300 then
                set_box_lid_variant(self, 2)
                set_clown_visible(self, false, false)
                self.clown_stage = nil
            elseif self.state_timer >= 400 then
                set_box_lid_variant(self, 0)
                set_clown_visible(self, false, false)
                self.clown_stage = nil
                set_cockpit_hurtbox(self, true)
                self.attack_idx = 1 -- force clown + confetti first
                self.state = "idle"
                self.state_timer = 0
            end
            update_clown_pop(self)
            self:check_player_hits()
            return
        end

        -- GBA step-push rightward + slow leftward creep only after return cooldown (boss_4.c:456-483)
        if self.push_remaining > 0.0 then
            local step = math.min(PUSH_SLIDE_SPEED, self.push_remaining)
            self.x = self.x + step
            self.push_remaining = self.push_remaining - step
        elseif self.return_delay > 0 then
            self.return_delay = self.return_delay - 1
        elseif self.state == "idle" and self.x > self.center_x then
            self.x = math.max(self.center_x, self.x - SLOW_RETURN_SPEED)
        end

        -- Clamp left side at entrance wall (1360) — never win on left wall!
        if self.x < self.left_wall_x then
            self.x = self.left_wall_x
        end

        -- Pinch phase triggers when Egg Cube approaches the right cliff (x >= 1560)
        if self.x >= self.pinch_x and (self.phase or 1) < 2 then
            self:set_phase(2)
            self:set_music("mus.vs.boss_pinch")
        end

        -- Right-cliff-only push-off win condition (x >= 1656 / 0x678 in boss_4.c:374)
        if self.x >= self.cliff_x then
            self:play_sound("se.boss_explosion")
            self:screen_shake(0x900, 0x10, 0x30)
            self:defeat()
            return
        end

        update_cockpit_emergence(self)

        -- Periodic 3 bouncing Toy Guard enemies (boss_4.c:420-437, 974-1102)
        self.guard_timer = (self.guard_timer or GUARD_INIT_TIMER) - 1
        if self.guard_timer <= 0 then
            local idx
            if self.x >= self.center_x + 96.0 then       -- >= 1584 (0x630)
                idx = 4
            elseif self.x >= self.center_x + 66.0 then   -- >= 1554 (0x612)
                idx = 3
            elseif self.x >= self.center_x + 6.0 then    -- >= 1494 (0x5D6)
                idx = 2
            else
                idx = 1
            end
            self.guard_timer = GUARD_REFILL_TIMERS[idx]
            self.guard_flip_off = (self.guard_flip_off == 0) and 1 or 0
            local p1 = plist[1]
            spawn_guard_enemy(self, 0, p1)
            spawn_guard_enemy(self, 1, p1)
            spawn_guard_enemy(self, 2, p1)
        end
        update_guards(self, false)

        local arrow = self:get_part("target_arrow")

        if self.state == "idle" then
            set_mace_visible(self, false)
            set_clown_visible(self, false)
            if arrow then arrow:set_visible(false) end

            local idle_dur = pinch and 44 or 64
            if self.state_timer < math.floor(idle_dur * 0.5) then
                if self.closing_lid and self.state_timer <= 8 then
                    set_box_lid_variant(self, 2)
                else
                    self.closing_lid = false
                    set_box_lid_variant(self, 0)
                end
            else
                self.closing_lid = false
                set_box_lid_variant(self, 1)
            end

            if self.state_timer >= idle_dur then
                self.state_timer = 0
                set_box_lid_variant(self, 1)
                if self.attack_idx == 1 then
                    self.state = "clown"
                    self.clown_ext = 0.0
                    self:play_sound("se.boss_4.attack_2")
                    spawn_confetti_burst(self)
                    start_clown_pop(self, true)
                elseif self.attack_idx == 2 then
                    self.state = "missile"
                    self.missile_impacted = false
                    self.drop_x = self.center_x
                    self:stop_sound("se.boss_4.laser")
                    self:play_sound("se.boss_4.laser")
                    self:spawn_projectile({
                        x = self.x,
                        y = self.y - 44,
                        vx = 0,
                        vy = -4.0,
                        radius = 10,
                        life = 45,
                        anim = "boss_4_gemerl_missile",
                    })
                else
                    self.state = "mace"
                    self.mace_angle = 0.0
                    set_mace_visible(self, true)
                    self:play_sound("se.boss_4.attack_1")
                end
                -- Cycle: 1 (clown) -> 2 (missile) -> 0 (mace)
                if self.attack_idx == 1 then
                    self.attack_idx = 2
                elseif self.attack_idx == 2 then
                    self.attack_idx = 0
                else
                    self.attack_idx = 1
                end
            end

        elseif self.state == "mace" then
            local mace_speed = pinch and 0.10 or 0.065
            self.mace_angle = self.mace_angle + mace_speed
            local mx = math.cos(self.mace_angle) * 56
            local my = -24 + math.sin(self.mace_angle) * 32
            for i = 1, 3 do
                local t = i / 4.0
                local node = self:get_part("mace_node_" .. i)
                if node then
                    node:set_offset(mx * t, -24 + (my + 24) * t)
                end
            end
            local mace = self:get_part("mace_head")
            if mace then
                mace:set_offset(mx, my)
                mace:set_rotation((self.state_timer * 8) % 360)
            end
            if self.state_timer >= (pinch and 100 or 130) then
                set_mace_visible(self, false)
                self.closing_lid = true
                self.state = "idle"
                self.state_timer = 0
            end

        elseif self.state == "clown" then
            if update_clown_pop(self) then
                self.closing_lid = true
                self.state = "idle"
                self.state_timer = 0
            end

        elseif self.state == "missile" then
            -- Target player on platform [1344..1600] (boss_4.c:1822-1833), NOT Egg Cube box
            if self.state_timer < 50 then
                local target_p = plist[1]
                local tx = target_p and target_p.x or self.center_x
                if tx < 1344 then tx = 1344 end
                if tx > 1600 then tx = 1600 end
                self.drop_x = tx
                if arrow then
                    arrow:set_visible(true)
                    arrow:set_offset(self.drop_x - self.x, 150.0 - self.y)
                end
            elseif self.state_timer < 60 then
                -- 10f target lock pause (case 0xD2 in boss_4.c)
                if arrow then
                    arrow:set_visible(true)
                    arrow:set_offset(self.drop_x - self.x, 150.0 - self.y)
                end
            elseif self.state_timer == 60 then
                if arrow then arrow:set_visible(false) end
                self:play_sound("se.boss_4.attack_1")
                local cam_y = (sa3.camera and sa3.camera.y) or (self.ground_y - 160)
                self:spawn_projectile({
                    x = self.drop_x,
                    y = cam_y - 16,
                    vx = 0,
                    vy = 8.0,
                    radius = 12,
                    life = 30,
                    anim = "boss_4_gemerl_missile",
                    variant = 1,
                })
                if pinch then
                    local opp_x = math.max(1344, math.min(1600, 2976 - self.drop_x))
                    self:spawn_projectile({
                        x = opp_x,
                        y = cam_y - 16,
                        vx = 0,
                        vy = 8.0,
                        radius = 12,
                        life = 30,
                        anim = "boss_4_gemerl_missile",
                        variant = 1,
                    })
                end
            elseif self.state_timer == 84 then
                -- Ground impact burst at target X (boss_4.c:1750-1774)
                self:play_sound("se.boss_4.slam")
                self:screen_shake(0x700, 0x10, 0x18)
                self:spawn_projectile({
                    x = self.drop_x - 16,
                    y = self.ground_y,
                    vx = -2.8,
                    vy = 0,
                    radius = 10,
                    life = 48,
                    anim = "boss_4_gemerl_impact",
                })
                self:spawn_projectile({
                    x = self.drop_x + 16,
                    y = self.ground_y,
                    vx = 2.8,
                    vy = 0,
                    radius = 10,
                    life = 48,
                    anim = "boss_4_gemerl_impact",
                })
            elseif self.state_timer >= 108 then
                self:stop_sound("se.boss_4.laser")
                self.closing_lid = true
                self.state = "idle"
                self.state_timer = 0
            end
        end

        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        local step = is_easy_mode() and PUSH_STEP_EASY or PUSH_STEP_NORMAL
        self.push_remaining = self.push_remaining + step
        self.return_delay = 90
        self:play_sound((self.attack_idx == 2) and "se.boss_4.push" or "se.boss_4.move")
        self:screen_shake(0x500, 0x10, 0x12)
        escape.play_hit_voice(self, self.hit_count)

        self.hurt_flash_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)

        local cp = self:get_part("cockpit")
        if cp then
            cp:set_anim("boss_4_cockpit", 2)
        end
        set_cockpit_hurtbox(self, false)
        self.cp_state = "hurt_wait"
        self.cp_timer = 30
        set_box_lid_variant(self, 1)

        if self.x >= self.pinch_x and (self.phase or 1) < 2 then
            self:set_phase(2)
            self:set_music("mus.vs.boss_pinch")
        end
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.boss_4.slam")
    end,

    on_defeat = function(self)
        self:stop_sound("se.boss_4.laser")
        set_cockpit_hurtbox(self, false)
        set_mace_visible(self, false)
        set_clown_visible(self, false)
        escape.start_escape(self, { zone = 4, explode_frames = 90, flee_frames = 120, unlock_add_x = 480 })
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
        self:stop_sound("se.boss_4.laser")
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_4", def)
end

return def
