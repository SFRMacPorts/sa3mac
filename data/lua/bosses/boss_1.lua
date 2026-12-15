-- Zone 1 Boss: Egg Hammer Tank III (Route 99) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_1.c.

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local ANGLE_UP = 0x300 -- 270 deg in GBA 1024-unit circle (straight up)
local ANGLE_MASK = 1023

local EXPANSION_MIN = 56.0
local EXPANSION_IDLE = 96.0
local EXPANSION_DEFAULT_REACH = 128.0

local JOINT_COUNT = 7
local INVULN_FRAMES = 122 -- 0x7A in boss_1.c

-- Build 256-entry palette lists for the 8-bit hammer_head sprite (row 8 = indices 128..143)
-- matching sub_8078DB0(ANIM_PALETTE_BOSS_1_HAMMER_HIT, 0, 0x7A, 1).
local function ensure_boss1_flash_palettes()
    if not (sa3 and sa3.colors and sa3.colors.get and sa3.colors.set) then
        return false
    end
    if sa3.colors.get("boss_1.hammer_hit_a") ~= nil then
        return true
    end
    local base = sa3.colors.get("boss_1_hammer_head_2")
    local hit_row = sa3.colors.get("palette_boss_1_hammer_hit")
    local norm_row = sa3.colors.get("boss_1_hammer_head")
    if not (base and hit_row and norm_row) then
        return false
    end
    local tbl_a, tbl_b = {}, {}
    for i = 0, 255 do
        tbl_a[i] = base[i] or "#000000"
        tbl_b[i] = base[i] or "#000000"
    end
    for i = 0, 15 do
        tbl_a[128 + i] = hit_row[i] or tbl_a[128 + i]
        tbl_b[128 + i] = norm_row[i] or tbl_b[128 + i]
    end
    sa3.colors.set("boss_1.hammer_hit_a", tbl_a)
    sa3.colors.set("boss_1.hammer_hit_b", tbl_b)
    return true
end

local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_timer or 0) > 0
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

    local has_8bit = active and ensure_boss1_flash_palettes()
    local hammer = self:get_part("hammer_head")
    if hammer then
        if active and has_8bit then
            hammer:set_colors(show_a and "boss_1.hammer_hit_a" or "boss_1.hammer_hit_b")
        else
            hammer:set_colors(nil)
        end
    end
    local plate = self:get_part("ground_plate")
    if plate then
        plate:set_colors(active and (show_a and "palette_boss_1_hammer_hit" or "boss_1_hammer_head") or nil)
    end
    local jcol = active and (show_a and "palette_boss_1_hammer_hit" or "boss_1_hammer_head") or nil
    for i = 1, JOINT_COUNT do
        local jp = self:get_part("joint_" .. i)
        if jp then
            jp:set_colors(jcol)
        end
    end
    local cockpit = self:get_part("cockpit")
    if cockpit then
        cockpit:set_colors(active and (show_a and "palette_boss_1_cockpit_hit" or "palette_boss_1_cockpit_hit_2") or nil)
    end
end

local function gba_angle_to_rad(a1024)
    return (a1024 % 1024) * (TWO_PI / 1024.0)
end

local function gba_angle_to_deg(a1024)
    return ((a1024 % 1024) * 360.0) / 1024.0
end

local function get_primary_player()
    if sa3 and sa3.players and sa3.players.list then
        local plist = sa3.players.list(true)
        if plist and #plist > 0 then
            return plist[1], plist
        end
    end
    return nil, {}
end

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function update_ground_plate(self, players)
    local plate = self:get_part("ground_plate")
    if not plate then
        return false
    end

    -- Ground plate turns 0..8 following player X across [origin_x - 32, origin_x + 32]
    local p1 = players[1]
    if p1 then
        local min_x = self.origin_x - 32
        local max_x = self.origin_x + 32
        local idx
        if p1.x < min_x then
            idx = 0
        elseif p1.x >= max_x then
            idx = 8
        else
            idx = math.floor((p1.x - min_x) / 8)
            if idx < 0 then idx = 0 end
            if idx > 8 then idx = 8 end
        end
        if idx ~= self.plate_variant then
            self.plate_variant = idx
            plate:set_anim("boss_1_ground_plate", idx)
        end
    end

    -- Check if any player is standing on top of the ground plate (boss_1.c:311 MOVESTATE_COLLIDING_ENT)
    local on_plate = false
    local px1 = self.origin_x - 36
    local px2 = self.origin_x + 36
    local py1 = self.origin_y - 48
    local py2 = self.origin_y - 10
    for i = 1, #players do
        local p = players[i]
        if p and not p.dead then
            if p.x >= px1 and p.x <= px2 and p.y >= py1 and p.y <= py2 then
                on_plate = true
            end
        end
    end

    -- Vertical slam crushes players standing on ground plate when expansion <= 64
    if self.vertical_slam_active and self.expansion <= 64.0 and on_plate then
        plate:set_box("attack", { x1 = -36, y1 = -24, x2 = 36, y2 = 0 })
    else
        plate:set_box("attack", nil)
    end

    return on_plate
end

local function update_arm_and_head_parts(self)
    local cockpit = self:get_part("cockpit")
    local hammer = self:get_part("hammer_head")

    local rad = gba_angle_to_rad(self.arm_angle)
    if not self.defeat_free_head then
        self.head_x = self.origin_x + math.cos(rad) * self.expansion
        self.head_y = self.origin_y + math.sin(rad) * self.expansion
    end

    local rot_deg = gba_angle_to_deg((self.arm_angle + 0x100) % 1024)
    local hx = self.head_x - self.origin_x
    local hy = self.head_y - self.origin_y

    if cockpit then
        cockpit:set_offset(hx, hy)
        cockpit:set_rotation(rot_deg)
    end
    if hammer then
        -- GBA BG2 affine pivot (64,64) sits at (hx,hy) while BG2 sprite tilemap aligns (104-44=60 -> 56): +36px local Y
        local hit_a = gba_angle_to_rad((self.arm_angle + 0x100) % 1024)
        local h_ox = hx - math.sin(hit_a) * 36.0
        local h_oy = hy + math.cos(hit_a) * 36.0
        hammer:set_offset(h_ox, h_oy)
        hammer:set_rotation(rot_deg)
        -- Hammer spikes/sides are dangerous during active combat
        if self.state == "swing_slam" or self.state == "swing_windup" or self.state == "vertical_slam" then
            hammer:set_box("attack", { x1 = -44, y1 = -16, x2 = 44, y2 = 24 })
        else
            hammer:set_box("attack", nil)
        end
    end

    -- 7 articulated joints along the GBA curved spline from base to head
    if not self.joints_detached then
        local step_a = (self.arm_angle - ANGLE_UP) / 8.0
        local cur_a = (self.arm_angle + ANGLE_UP) * 0.5
        local seg_len = self.expansion / 8.0
        local jx = 0.0
        local jy = 0.0
        for i = 1, JOINT_COUNT do
            cur_a = (cur_a + step_a) % 1024.0
            local jr = gba_angle_to_rad(cur_a)
            jx = jx + math.cos(jr) * seg_len
            jy = jy + math.sin(jr) * seg_len
            local jp = self:get_part("joint_" .. i)
            if jp then
                jp:set_offset(jx, jy)
            end
        end
    else
        -- Detached joints flying outward with gravity during defeat
        for i = 1, JOINT_COUNT do
            local jt = self.joint_debris[i]
            if jt then
                jt.vy = jt.vy + 0.125
                jt.x = jt.x + jt.vx
                jt.y = jt.y + jt.vy
                local jp = self:get_part("joint_" .. i)
                if jp then
                    jp:set_offset(jt.x - self.origin_x, jt.y - self.origin_y)
                end
            end
        end
    end
end

local function detach_joints(self)
    self.joints_detached = true
    self.joint_debris = {}
    local step_a = (self.arm_angle - ANGLE_UP) / 8.0
    local cur_a = (self.arm_angle + ANGLE_UP) * 0.5
    local seg_len = self.expansion / 8.0
    local jx = self.origin_x
    local jy = self.origin_y
    for i = 1, JOINT_COUNT do
        cur_a = (cur_a + step_a) % 1024.0
        local jr = gba_angle_to_rad(cur_a)
        jx = jx + math.cos(jr) * seg_len
        jy = jy + math.sin(jr) * seg_len
        local vx = math.floor((i - 1) / 2) + 1.0
        if ((i - 1) % 2) == 1 then
            vx = -vx
        end
        self.joint_debris[i] = { x = jx, y = jy, vx = vx, vy = -4.0 }
    end
end

local function spawn_explosion(self, wx, wy, life)
    self:spawn_projectile({
        x = wx,
        y = wy,
        vx = 0,
        vy = 0,
        anim = "explosion_1273",
        damage = false,
        radius = 0,
        life = life or 30,
    })
end

local function tick_defeat(self)
    self.defeat_timer = (self.defeat_timer or 0) + 1
    local cockpit = self:get_part("cockpit")
    local hammer = self:get_part("hammer_head")

    if self.defeat_stage == "wait" then
        if self.hurt_timer > 0 then
            self.hurt_timer = self.hurt_timer - 1
        else
            self.defeat_stage = "bounce"
            self.defeat_free_head = true
            self.defeat_bounces = 0
            self.defeat_vx = (self.head_x < self.origin_x) and 1.0 or -1.0
            self.defeat_vy = -6.0
            self:screen_shake(0x800, 0x20, 0x20)
            self:play_sound("se.boss_explosion")
            detach_joints(self)
        end
    elseif self.defeat_stage == "bounce" then
        local prev_vy = self.defeat_vy
        self.defeat_vy = math.min(8.0, self.defeat_vy + 0.125)
        self.head_x = self.head_x + self.defeat_vx
        self.head_y = self.head_y + self.defeat_vy

        -- Stop horizontal drift once centered over base
        if self.defeat_vx < 0 and self.head_x <= self.origin_x then
            self.defeat_vx = 0
        elseif self.defeat_vx > 0 and self.head_x >= self.origin_x then
            self.defeat_vx = 0
        end

        -- Switch to defeated Eggman expression at apex of first launch
        if prev_vy < 0 and self.defeat_vy >= 0 and self.defeat_bounces == 0 then
            if cockpit then
                cockpit:set_anim("boss_1_cockpit", 3)
            end
        end

        if (self.defeat_timer % 2) == 1 then
            local a = math.random() * TWO_PI
            local r = math.random() * 48.0
            spawn_explosion(self, self.head_x + math.cos(a) * r, self.head_y + math.sin(a) * r, 20)
        end
        if (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end

        local floor_y = self.origin_y - 2.0
        if self.head_y >= floor_y then
            self.head_y = floor_y
            self:screen_shake(0x800, 0x20, 0x18)
            self:play_sound("se.boss_1.hammer")
            self.defeat_bounces = self.defeat_bounces + 1
            local bounce_vels = { -4.0, -3.0, -2.0 }
            if self.defeat_bounces <= #bounce_vels then
                self.defeat_vy = bounce_vels[self.defeat_bounces]
            else
                self.defeat_stage = "explode"
                self.defeat_delay = 180 -- DELAY_STATE_O = 180 in boss_1.c
            end
        end
    elseif self.defeat_stage == "explode" then
        self.defeat_delay = self.defeat_delay - 1
        if (self.defeat_timer % 4) == 0 then
            local a = math.random() * TWO_PI
            local r = math.random() * 48.0
            spawn_explosion(self, self.head_x + math.cos(a) * r, self.head_y + math.sin(a) * r, 30)
        end
        if self.defeat_delay > 60 and (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end
        if self.defeat_delay <= 0 then
            self.defeat_stage = "blink"
            self.defeat_delay = 20 -- DELAY_STATE_P = 20 in boss_1.c
        end
    elseif self.defeat_stage == "blink" then
        self.defeat_delay = self.defeat_delay - 1
        local vis = ((self.defeat_delay % 2) == 0)
        if cockpit then cockpit:set_visible(vis) end
        if hammer then hammer:set_visible(vis) end
        if self.defeat_delay <= 0 then
            for i = 0, 7 do
                local a = (i / 8.0) * TWO_PI
                spawn_explosion(self, self.head_x + math.cos(a) * 24.0, self.head_y + math.sin(a) * 24.0, 30)
            end
            if cockpit then cockpit:set_visible(false) end
            if hammer then hammer:set_visible(false) end
            self:play_sound("se.boss_explosion")
            self.defeat_stage = "post_blink_1"
            self.defeat_delay = 10 -- DELAY_STATE_Q_1 = 10 in boss_1.c
        end
    elseif self.defeat_stage == "post_blink_1" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            for i = 0, 7 do
                local a = (i / 8.0) * TWO_PI
                spawn_explosion(self, self.head_x + math.cos(a) * 24.0, self.head_y + math.sin(a) * 24.0, 30)
            end
            self.defeat_stage = "post_blink_2"
            self.defeat_delay = 10 -- DELAY_STATE_X = 10 in boss_1.c
        end
    elseif self.defeat_stage == "post_blink_2" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            self.x = self.head_x
            self.y = self.head_y
            self.defeat_stage = "escape"
            escape.start_escape(self, { zone = 1, explode_frames = 20, flee_frames = 90 })
            return
        end
    elseif self.defeat_stage == "escape" then
        if escape.tick_escape(self) then
            self:destroy()
        end
        return
    end

    update_arm_and_head_parts(self)
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        self.origin_x = self.x
        self.origin_y = self.y
        -- Match zone_1_act_boss_fg/entities.tmj trigger bounds [1552, 1936] around (1744, 184)
        self.min_x = self.origin_x - 192
        self.max_x = self.origin_x + 192
        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        self.arm_angle = ANGLE_UP
        self.arm_ang_vel = 0.0
        self.expansion = EXPANSION_MIN
        self.target_expansion = EXPANSION_IDLE
        self.ext_vel = 0.0
        self.swing_side = 0 -- 0 = swing left, 1 = swing right
        self.windup_phase = 0
        self.vertical_slam_active = false
        self.plate_variant = 0
        self.hurt_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.joints_detached = false
        self.joint_debris = {}
        self.defeat_free_head = false
        self.head_x = self.origin_x
        self.head_y = self.origin_y - EXPANSION_MIN

        self.state = "wait_trigger"
        self.delay = 60

        self:lock_arena(self.min_x, self.max_x)

        -- 1. Ground plate (solid base, 9 directional variants 0..8)
        self:add_part("ground_plate", {
            anim = "boss_1_ground_plate",
            variant = 0,
            ox = 0,
            oy = 8,
            oam_order = 20,
            priority = 1,
            solid = { x1 = -35, y1 = -20, x2 = 35, y2 = 0 },
        })

        -- 2. 7 articulated arm joints
        for i = 1, JOINT_COUNT do
            self:add_part("joint_" .. i, {
                anim = "boss_1_joint",
                variant = 0,
                ox = 0,
                oy = -i * (EXPANSION_MIN / 8.0),
                oam_order = 21,
                priority = 1,
            })
        end

        -- 3. Rotating hammer head (BG2 priority 0 on GBA: draws in front of cockpit/plate/joints, behind players)
        self:add_part("hammer_head", {
            anim = "boss_1_hammer_head",
            variant = 0,
            ox = 0,
            oy = -EXPANSION_MIN,
            oam_order = 18,
            priority = 1,
        })

        -- 4. Rotating Eggman cockpit (weak point; hurtbox enabled once combat starts)
        self:add_part("cockpit", {
            anim = "boss_1_cockpit",
            variant = 0,
            ox = 0,
            oy = -EXPANSION_MIN,
            oam_order = 19,
            priority = 1,
        })

        update_arm_and_head_parts(self)
    end,

    on_update = function(self)
        if self.defeated then
            if self.hurt_timer > 0 then
                apply_hit_flash(self, true)
                self.hurt_timer = self.hurt_timer - 1
                if self.hurt_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end
            tick_defeat(self)
            return
        end

        local p1, players = get_primary_player()
        local on_plate = update_ground_plate(self, players)

        -- Recover cockpit hurt face & palette flash after invuln timer (0x7A frames)
        if self.hurt_timer > 0 then
            apply_hit_flash(self, true)
            self.hurt_timer = self.hurt_timer - 1
            if self.hurt_timer == 0 then
                apply_hit_flash(self, false)
                local cockpit = self:get_part("cockpit")
                if cockpit then
                    cockpit:set_anim("boss_1_cockpit", 0)
                end
            end
        end

        local st = self.state

        -- === WAIT FOR TRIGGER PAN + BOTH PLAYERS IN [1553..1935] (UNK2C_STATE_D) ===
        if st == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 then
                local all_in = (#players > 0)
                for i = 1, #players do
                    local p = players[i]
                    local px = math.floor(p.x)
                    if px < (self.origin_x - 191) or px > (self.origin_x + 191) then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    self:set_music("mus.vs.boss")
                    self.delay = 60
                    self.state = "intro_delay"
                end
            end

        -- === INTRO SEQUENCE (STATES E..J) ===
        elseif st == "intro_delay" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                local cockpit = self:get_part("cockpit")
                if cockpit then cockpit:set_anim("boss_1_cockpit", 1) end
                self.delay = 60
                self.state = "intro_taunt"
            end
        elseif st == "intro_taunt" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                local cockpit = self:get_part("cockpit")
                if cockpit then cockpit:set_anim("boss_1_cockpit", 0) end
                self.delay = 60
                self.state = "intro_pause"
            end
        elseif st == "intro_pause" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.state = "intro_extend"
            end
        elseif st == "intro_extend" then
            self.expansion = self.expansion + 2.0
            if self.expansion >= EXPANSION_IDLE then
                self.expansion = EXPANSION_IDLE
                self.delay = 60
                self.state = "intro_ready"
            end
        elseif st == "intro_ready" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                local cockpit = self:get_part("cockpit")
                if cockpit then
                    cockpit:set_box("hurtbox", { x1 = -20, y1 = -20, x2 = 19, y2 = 20 })
                end
                self.swing_side = 0
                self.windup_phase = 0
                self.delay = 0
                self.state = "decide"
            end

        -- === COMBAT DECISION (STATE K) ===
        elseif st == "decide" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.vertical_slam_active = false
                if on_plate then
                    -- Player is on ground plate -> Vertical Slam (STATE U)
                    self.vertical_slam_active = true
                    self.ext_vel = 4.0
                    self.state = "vertical_slam"
                else
                    -- Arc Hammer Swing (STATE L)
                    self.windup_phase = 0
                    self.arm_ang_vel = 0.0
                    self.state = "swing_windup"
                end
            end

        -- === ARC HAMMER SWING (STATES L -> O -> P -> Q -> R -> T -> S) ===
        elseif st == "swing_windup" then
            -- GBA: unk38 = SIN(unk30) / 0x40 (in Q8 angle -> / 16384 in 1024-units = sin(rad) * 1.0)
            local wind_rad = gba_angle_to_rad(self.windup_phase)
            self.arm_ang_vel = math.sin(wind_rad) * 1.0
            if self.swing_side == 0 then
                self.arm_angle = (self.arm_angle + self.arm_ang_vel) % 1024.0
            else
                self.arm_angle = (self.arm_angle - self.arm_ang_vel) % 1024.0
            end
            self.windup_phase = self.windup_phase + 4

            -- At midpoint of windup, lock target arm reach onto player
            if self.windup_phase == 256 then
                local aim_on_side = false
                if p1 then
                    if self.swing_side == 0 and p1.x < self.origin_x then
                        aim_on_side = true
                    elseif self.swing_side == 1 and p1.x > self.origin_x then
                        aim_on_side = true
                    end
                end
                if aim_on_side and p1 then
                    local dist = math.abs(self.origin_x - p1.x)
                    self.target_expansion = (dist > EXPANSION_IDLE) and dist or EXPANSION_DEFAULT_REACH
                else
                    self.target_expansion = EXPANSION_DEFAULT_REACH
                end
            end

            if self.windup_phase > 511 then
                self.windup_phase = 0
                self.arm_ang_vel = 0.0
                self.ext_vel = 0.0
                self.state = "swing_slam"
            end

        elseif st == "swing_slam" then
            -- Extend arm toward locked reach
            if self.expansion < self.target_expansion then
                self.ext_vel = self.ext_vel + 0.25
                self.expansion = self.expansion + self.ext_vel
                if self.expansion >= self.target_expansion then
                    self.expansion = self.target_expansion
                end
            end

            -- Accelerate swing downward (boss_1.c:845-856: 0.5 deg-unit/f^2, max 16.0)
            local accel = 0.5
            local max_v = 16.0
            if self.swing_side == 0 then
                self.arm_ang_vel = math.max(-max_v, self.arm_ang_vel - accel)
            else
                self.arm_ang_vel = math.min(max_v, self.arm_ang_vel + accel)
            end
            self.arm_angle = (self.arm_angle + self.arm_ang_vel) % 1024.0

            -- Check ground impact using GBA hammer sprite center + hitbox corner (boss_1.c:953-971)
            local hit_a = gba_angle_to_rad((self.arm_angle + 0x100) % 1024)
            local cx = (self.swing_side == 0) and -41.0 or 38.0
            local cy = (self.swing_side == 0) and 19.0 or 17.0
            local head_y = self.origin_y + math.sin(gba_angle_to_rad(self.arm_angle)) * self.expansion
            local h_oy = head_y + math.cos(hit_a) * 36.0
            local tip_y = h_oy + (math.sin(hit_a) * cx + math.cos(hit_a) * cy)
            if tip_y >= (self.origin_y - 14.0) then
                self.arm_ang_vel = 0.0
                self:screen_shake(0x800, 0x20, 0x20)
                self:play_sound("se.boss_1.hammer")
                self.delay = 121 -- STATE_P (1f) + STATE_Q (120f)
                self.state = "swing_rest"
            end

        elseif st == "swing_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.arm_ang_vel = 0.0
                self.ext_vel = 0.0
                self.state = "swing_lift"
            end

        elseif st == "swing_lift" then
            -- Lift arm back to straight up (ANGLE_UP = 768)
            if self.swing_side == 0 then
                self.arm_ang_vel = math.min(4.0, self.arm_ang_vel + 0.03125)
                self.arm_angle = (self.arm_angle + self.arm_ang_vel) % 1024.0
                if self.arm_angle >= ANGLE_UP and self.arm_angle < 900 then
                    self.arm_angle = ANGLE_UP
                    self.state = "swing_retract"
                end
            else
                self.arm_ang_vel = math.max(-4.0, self.arm_ang_vel - 0.03125)
                self.arm_angle = (self.arm_angle + self.arm_ang_vel) % 1024.0
                if self.arm_angle <= ANGLE_UP and self.arm_angle > 512 then
                    self.arm_angle = ANGLE_UP
                    self.state = "swing_retract"
                end
            end

        elseif st == "swing_retract" then
            self.expansion = self.expansion - 2.0
            if self.expansion <= EXPANSION_IDLE then
                self.expansion = EXPANSION_IDLE
                self.swing_side = 1 - self.swing_side
                self.windup_phase = 0
                self.delay = 60
                self.state = "decide"
            end

        -- === VERTICAL SLAM (STATES U -> V -> W) ===
        elseif st == "vertical_slam" then
            self.ext_vel = self.ext_vel - 0.125
            self.expansion = self.expansion + self.ext_vel
            if self.expansion <= EXPANSION_MIN then
                self.expansion = EXPANSION_MIN
                self.ext_vel = 0.0
                self:screen_shake(0x800, 0x20, 0x20)
                self:play_sound("se.boss_1.hammer")
                self.delay = 120
                self.state = "vertical_rest"
            end

        elseif st == "vertical_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.state = "vertical_rise"
            end

        elseif st == "vertical_rise" then
            self.expansion = self.expansion + 2.0
            if self.expansion >= EXPANSION_IDLE then
                self.expansion = EXPANSION_IDLE
                self.vertical_slam_active = false
                self.delay = 60
                self.state = "decide"
            end
        end

        update_arm_and_head_parts(self)
        -- Always resolve solid ground_plate collision (sub_806A728 runs UpdateGroundPlate during intro too)
        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        local cockpit = self:get_part("cockpit")
        if cockpit then
            cockpit:set_anim("boss_1_cockpit", 2)
        end
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.boss_pinch")
    end,

    on_phase_change = function(self, phase)
        -- Pinch phase increases swing acceleration and shortens recovery delay
    end,

    on_defeat = function(self)
        self.defeat_stage = "wait"
        self.defeat_timer = 0
        self.vertical_slam_active = false
        local hammer = self:get_part("hammer_head")
        if hammer then hammer:set_box("attack", nil) end
        local plate = self:get_part("ground_plate")
        if plate then plate:set_box("attack", nil) end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_1", def)
end

return def
