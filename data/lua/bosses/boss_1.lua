-- Zone 1 Boss: Egg Hammer Tank III (Route 99) — 1:1 GBA C-to-Lua port
-- Ported from src/game/sa3/bosses/boss_1.c.

local escape = require("bosses/eggman_escape")

local I = sa3.int
local q = I.q
local to_i = I.i
local asr = I.asr
local shl = I.shl
local div = I.div
local band = I.band
local bor = I.bor
local bxor = I.bxor
local gsin = I.sin
local gcos = I.cos
local atan2_1024 = I.atan2_1024
local rand32 = I.rand32

local TWO_PI = math.pi * 2.0
local ANGLE_UP_Q = 0x30000 -- 0x300 << 8 (270 deg in 1024-unit circle)
local ANGLE_MASK_Q = 0x3FFFF

local EXPANSION_MIN_Q = q(56)
local EXPANSION_IDLE_Q = q(96)
local EXPANSION_DEFAULT_REACH_Q = q(128)

local JOINT_COUNT = 7
local INVULN_FRAMES = 122 -- 0x7A in boss_1.c

-- Exact sprPilotPod->hitboxSlots[0..4] & boss->hitboxCenters[0..4] (vanilla/sprites/boss_1_cockpit.lua + boss_1.c:190-194)
local COCKPIT_HB0 = { -20, -20, 19, 20 } -- bottom = 20 during Boss1_CollidePlayerWithCockpit player check, 0 for Cheese
local HAMMER_BOXES = {
    { -49, -9, -31, 8 },  -- hitbox 1
    { -50, 11, -32, 27 }, -- hitbox 2
    { 25, -10, 44, 7 },   -- hitbox 3
    { 28, 8, 48, 26 },    -- hitbox 4
}
local HAMMER_CENTERS = {
    { -40, 0 },  -- hitboxCenters[1]: -49 - ((-49 - -31) >> 1), -9 - ((-9 - 8) >> 1)
    { -41, 19 }, -- hitboxCenters[2]: -50 - ((-50 - -32) >> 1), 11 - ((11 - 27) >> 1)
    { 35, -1 },  -- hitboxCenters[3]:  25 - ((25 - 44) >> 1), -10 - ((-10 - 7) >> 1)
    { 38, 17 },  -- hitboxCenters[4]:  28 - ((28 - 48) >> 1),  8 - ((8 - 26) >> 1)
}

-- Build 256-entry palette lists for the 8-bit hammer_head sprite (row 8 = indices 128..143)
-- matching BossPalAnim_Create(ANIMATION_PALETTE_BOSS_1_HAMMER_HIT, 0, 0x7A, 1).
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

local function boxes_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax1 <= bx2 and ax2 >= bx1 and ay1 <= by2 and ay2 >= by1
end

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function get_players_list()
    if sa3 and sa3.players and sa3.players.list then
        return sa3.players.list(true) or {}
    end
    return {}
end

-- Exact Player_ReboundFromEnemyHit(PlayerActor *p) in boss act (Zone 1 != Zone 3 -> qSpeedAirY = -Q(3))
local function bounce_player_gba(p)
    if not p then
        return
    end
    p.move_state = bor(p.move_state or 0, 0x4000)
    if p.in_air then
        p.speed_x_q = 0
        p.speed_y_q = -768 -- -Q(3)
        p.move_state = bor(band(p.move_state, 0xDDFFFFBF), 0x00000006) -- clear 0x22000040, set JUMPING (IN_AIR|SPINNING)
        p:set_anim(math.abs(p.speed_x_q) < 320 and "spin_jump_a" or "spin_jump_b")
        p:set_state("shared.airborne_update")
    end
end

-- Exact Boss1_UpdateGroundPlate + Boss1_CollidePlayerWithGroundPlate(p) (boss_1.c:280-317, 470-502)
-- Called AFTER self:check_player_hits() so Pass 2 has already snapped the player onto top_y
-- and cleared MOVE_FLAG_IN_AIR.
local function is_player_on_ground_plate(self, p)
    if not p or p.dead then
        return false
    end
    if p.in_air and not p.standing_on_object then
        return false
    end
    local px = to_i(p.x_q)
    local py = to_i(p.y_q)
    local hw = p.half_width or (p.collision and p.collision.width) or 8
    local hh = p.half_height or (p.collision and p.collision.height) or 14
    local gx = self.origin_x
    local top_y = (self.origin_y + 8) - 20
    return (px + hw >= gx - 36) and (px - hw <= gx + 36)
        and (py + hh >= top_y - 2) and (py + hh <= top_y + 4)
end

local function update_ground_plate(self, players)
    local plate = self:get_part("ground_plate")
    if not plate then
        return false
    end

    local p1 = players[1]
    local p2 = players[2]

    -- Ground plate turns 0..8 following player X across [1696, 1760] ([origin_x - 48, origin_x + 16])
    if p1 then
        local min_x = self.origin_x - 48
        local max_x = self.origin_x + 16
        local world_x = to_i(p1.x_q)
        local idx
        if world_x < min_x then
            idx = 0
        elseif world_x >= max_x then
            idx = 8
        else
            idx = math.floor((world_x - min_x) / 8)
            if idx < 0 then idx = 0 end
            if idx > 8 then idx = 8 end
        end
        if idx ~= self.plate_variant then
            self.plate_variant = idx
            plate:set_anim("boss_1_ground_plate", idx)
        end
    end

    -- Check standing/colliding on ground plate (boss->playerOnGroundPlate for P1, res for P2)
    local on_p1 = is_player_on_ground_plate(self, p1)
    local on_p2 = is_player_on_ground_plate(self, p2)

    if self.q_arm_reach <= q(64) and self.plate_crush_active ~= 0 then
        if on_p1 and p1 then
            self:hurt_player(p1)
        end
        if on_p2 and p2 then
            self:hurt_player(p2)
        end
    end

    return on_p1
end

local function update_arm_and_head_parts(self)
    local cockpit = self:get_part("cockpit")
    local hammer = self:get_part("hammer_head")

    local angle1024 = asr(self.q_arm_angle, 8)
    if not self.defeat_free_head then
        local cos_v = gcos(angle1024)
        local sin_v = gsin(angle1024)
        local dx_q = asr(self.q_arm_reach * cos_v, 14)
        local dy_q = asr(self.q_arm_reach * sin_v, 14)
        self.q_head_x = self.q_origin_x + dx_q
        self.q_head_y = self.q_origin_y + dy_q
    end

    local head_x = to_i(self.q_head_x)
    local head_y = to_i(self.q_head_y)
    local rot_a = band(angle1024 + 0x100, 0x3FF)
    local rot_deg = gba_angle_to_deg(rot_a)
    local hx = head_x - self.origin_x
    local hy = head_y - self.origin_y

    if cockpit then
        cockpit:set_offset(hx, hy)
        cockpit:set_rotation(rot_deg)
    end
    if hammer then
        -- GBA BG2 affine pivot (64,64) sits at (hx,hy) while BG2 sprite tilemap aligns +40px local Y (104 - 64)
        local hit_a = gba_angle_to_rad(rot_a)
        local h_ox = hx - math.sin(hit_a) * 40.0
        local h_oy = hy + math.cos(hit_a) * 40.0
        hammer:set_offset(h_ox, h_oy)
        hammer:set_rotation(rot_deg)
    end

    -- 7 articulated joints along the GBA curved spline from base to head (Boss1_RenderArm)
    if not self.joints_detached then
        local step_angle = div(self.q_arm_angle - ANGLE_UP_Q, 8)
        local accum_angle = div(self.q_arm_angle + ANGLE_UP_Q, 2)
        local seg_len_q = div(self.q_arm_reach, 8)
        local x_q = self.q_origin_x
        local y_q = self.q_origin_y
        for i = 1, JOINT_COUNT do
            accum_angle = band(accum_angle + step_angle, ANGLE_MASK_Q)
            local jr = asr(accum_angle, 8)
            x_q = x_q + asr(gcos(jr) * seg_len_q, 14)
            y_q = y_q + asr(gsin(jr) * seg_len_q, 14)
            local jp = self:get_part("joint_" .. i)
            if jp then
                jp:set_offset(to_i(x_q) - self.origin_x, to_i(y_q) - self.origin_y)
            end
        end
    else
        -- Detached joints flying outward with gravity during defeat (case 100 in Boss1_RenderArm)
        for i = 1, JOINT_COUNT do
            local jt = self.joint_debris[i]
            if jt then
                jt.vy_q = jt.vy_q + 32 -- Q(0.125)
                jt.x_q = jt.x_q + jt.vx_q
                jt.y_q = jt.y_q + jt.vy_q
                local jp = self:get_part("joint_" .. i)
                if jp then
                    jp:set_offset(to_i(jt.x_q) - self.origin_x, to_i(jt.y_q) - self.origin_y)
                end
            end
        end
    end
end

local function detach_joints(self)
    self.joints_detached = true
    self.joint_debris = {}
    local step_angle = div(self.q_arm_angle - ANGLE_UP_Q, 8)
    local accum_angle = div(self.q_arm_angle + ANGLE_UP_Q, 2)
    local seg_len_q = div(self.q_arm_reach, 8)
    local x_q = self.q_origin_x
    local y_q = self.q_origin_y
    for i = 0, JOINT_COUNT - 1 do
        accum_angle = band(accum_angle + step_angle, ANGLE_MASK_Q)
        local jr = asr(accum_angle, 8)
        x_q = x_q + asr(gcos(jr) * seg_len_q, 14)
        y_q = y_q + asr(gsin(jr) * seg_len_q, 14)
        local vx_q = q(asr(i, 1)) + q(1)
        if band(i, 1) ~= 0 then
            vx_q = -vx_q
        end
        self.joint_debris[i + 1] = { x_q = x_q, y_q = y_q, vx_q = vx_q, vy_q = -q(4) }
    end
end

-- Exact Boss1_CollidePlayerWithCockpit(PlayerActor *inPlayer) (boss_1.c:319-443)
local function check_combat_collision(self, players)
    local head_x = to_i(self.q_head_x)
    local head_y = to_i(self.q_head_y)

    self:register_homing_target(head_x, head_y)

    local hit = false
    local hit_player = nil

    -- Check Cheese against sprCockpit->hitboxSlots[0] ({ -20, -20, 19, 0 })
    local _, via_cheese = self:check_attack_overlap(head_x - 20, head_y - 20, head_x + 19, head_y)
    if via_cheese then
        hit = true
    end

    local arm_a = asr(self.q_arm_angle, 8)
    local rot_a = band(arm_a + 0x100, 0x3FF)
    local sin_r = gsin(rot_a)
    local cos_r = gcos(rot_a)

    for pi = 1, #players do
        local p = players[pi]
        if p and p.interactive then
            local px = to_i(p.x_q)
            local py = to_i(p.y_q)
            local hw = (p.collision and p.collision.width) or p.half_width or 8
            local p_hit = false
            local took_damage = false

            -- Player body rect {-spriteOffsetX, -9, +spriteOffsetX, +9} vs cockpit {-20, -20, 19, 20}
            if boxes_overlap(px - hw, py - 9, px + hw, py + 9,
                             head_x + COCKPIT_HB0[1], head_y + COCKPIT_HB0[2],
                             head_x + COCKPIT_HB0[3], head_y + COCKPIT_HB0[4]) then
                local delta_x = px - head_x
                local delta_y = py - head_y
                local ang_to_p = atan2_1024(delta_y, delta_x)
                local arm_angle = arm_a
                local in_front_arc = false
                local lo = arm_angle - 0x100
                if lo < 0 then
                    if arm_angle <= ang_to_p then
                        arm_angle = band(lo, 0x3FF)
                        if arm_angle < ang_to_p then
                            in_front_arc = true
                        end
                    else
                        in_front_arc = true
                    end
                else
                    if lo < ang_to_p and arm_angle > ang_to_p then
                        in_front_arc = true
                    end
                end
                local hi = arm_angle + 0x100
                if hi > 0x3FF then
                    if arm_angle >= ang_to_p then
                        if band(hi, 0x3FF) > ang_to_p then
                            in_front_arc = true
                        end
                    else
                        in_front_arc = true
                    end
                elseif hi > ang_to_p and arm_angle < ang_to_p then
                    in_front_arc = true
                end

                if in_front_arc then
                    if not p.dead then
                        local ax1 = p:box("attack")
                        if ax1 ~= nil then
                            if (self.hurt_timer or 0) == 0 then
                                bounce_player_gba(p)
                            end
                            p_hit = true
                            hit = true
                            hit_player = hit_player or p
                        else
                            self:hurt_player(p)
                            took_damage = true
                        end
                    end
                else
                    self:hurt_player(p)
                    took_damage = true
                end
            end

            -- Player attack hitbox (bodyDraw->s.hitboxSlots[1]) vs cockpit {-20, -20, 19, 20}
            if (not took_damage) and (not p_hit) and (not p.dead) then
                local ax1, ay1, ax2, ay2 = p:box("attack")
                if ax1 ~= nil and boxes_overlap(ax1, ay1, ax2, ay2,
                                                head_x + COCKPIT_HB0[1], head_y + COCKPIT_HB0[2],
                                                head_x + COCKPIT_HB0[3], head_y + COCKPIT_HB0[4]) then
                    if (self.hurt_timer or 0) == 0 then
                        bounce_player_gba(p)
                    end
                    hit = true
                    hit_player = hit_player or p
                end
            end

            -- 4 rotated hammer-head spike hitboxes (boss_1.c:423-440)
            for k = 1, 4 do
                local cx = HAMMER_CENTERS[k][1]
                local cy = HAMMER_CENTERS[k][2]
                local hb = HAMMER_BOXES[k]
                local r2 = asr(cos_r * cx - sin_r * cy, 14)
                local ip = asr(sin_r * cx + cos_r * cy, 14)
                local bx1 = head_x + (r2 - cx) + hb[1]
                local by1 = head_y + (ip - cy) + hb[2]
                local bx2 = head_x + (r2 - cx) + hb[3]
                local by2 = head_y + (ip - cy) + hb[4]
                if boxes_overlap(px - hw, py - 9, px + hw, py + 9, bx1, by1, bx2, by2) then
                    self:hurt_player(p)
                end
            end
        end
    end

    if hit and (self.hurt_timer or 0) == 0 and (self.hp or 0) > 0 then
        self:damage(1, hit_player, "cockpit")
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
    local plate = self:get_part("ground_plate")

    local players = get_players_list()
    for i = 1, #players do
        if players[i] then
            players[i].input_locked = true
        end
    end

    if self.defeat_stage == "wait" then
        if self.hurt_timer <= 0 then
            self.defeat_stage = "bounce"
            self.defeat_free_head = true
            self.defeat_bounces = 0
            self.defeat_vx_q = (self.q_head_x < self.q_origin_x) and q(1) or -q(1)
            self.defeat_vy_q = -q(6)
            self:screen_shake(0x800, 0x20, 0, -1, 0x91)
            detach_joints(self)
        end
    elseif self.defeat_stage == "bounce" then
        local prev_vy_q = self.defeat_vy_q
        self.defeat_vy_q = math.min(q(8), self.defeat_vy_q + 32) -- +0x20
        self.q_head_x = self.q_head_x + self.defeat_vx_q
        self.q_head_y = self.q_head_y + self.defeat_vy_q

        if self.defeat_vx_q < 0 and self.q_head_x <= self.q_origin_x then
            self.defeat_vx_q = 0
        elseif self.defeat_vx_q > 0 and self.q_head_x >= self.q_origin_x then
            self.defeat_vx_q = 0
        end

        -- Switch to defeated Eggman expression & priority 2 at apex of first launch (boss_1.c:334-349)
        if prev_vy_q < 0 and self.defeat_vy_q >= 0 and self.defeat_bounces == 0 then
            if cockpit then
                cockpit:set_anim("boss_1_cockpit", 3)
                cockpit:set_priority(2)
            end
            if plate then plate:set_priority(2) end
            for i = 1, JOINT_COUNT do
                local jp = self:get_part("joint_" .. i)
                if jp then jp:set_priority(2) end
            end
        end

        if (self.defeat_timer % 2) == 1 then
            local ang = rand32() % 1024
            local r = rand32() % 48
            local ox_q = asr(r * gcos(ang), 6)
            local oy_q = asr(r * gsin(ang), 6)
            escape.spawn_effect_particle(self, 6, to_i(self.q_head_x + ox_q), to_i(self.q_head_y + oy_q), 0x400, ang, 20, 0x80)
        end
        if (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end

        -- Floor Y = 0x9E00 (158 when origin_y = 184)
        local floor_q = self.q_origin_y - q(26)
        if self.q_head_y >= floor_q then
            self.q_head_y = floor_q
            self:screen_shake(0x800, 0x20, 0, -1, 0x91)
            self.defeat_bounces = self.defeat_bounces + 1
            local bounce_vels = { -q(4), -q(3), -q(2) }
            if self.defeat_bounces <= #bounce_vels then
                self.defeat_vy_q = bounce_vels[self.defeat_bounces]
            else
                self.defeat_stage = "explode"
                self.defeat_delay = 180 -- HTANK_WAIT_DEFEAT_FALL = 180 in boss_1.c
                self.debris_idx = 0
            end
        end
    elseif self.defeat_stage == "explode" then
        self.defeat_delay = self.defeat_delay - 1
        if (self.defeat_timer % 4) == 0 then
            local d_ang = rand32() % 1024
            if d_ang < 0x200 then
                d_ang = d_ang + 0x200
            end
            local d_r = rand32() % 32
            local dx_q = asr(d_r * gcos(d_ang), 6)
            local dy_q = asr(d_r * gsin(d_ang), 6)
            local d_idx = self.debris_idx or 0
            escape.spawn_effect_particle(self, d_idx * 2, to_i(self.q_head_x + dx_q), to_i(self.q_head_y + dy_q), 0x300, d_ang, 30, 0x20)
            self.debris_idx = (d_idx + 1) % 3

            local ang = rand32() % 1024
            local r = rand32() % 80
            local ox_q = asr(r * gcos(ang), 6)
            local oy = asr(r * gsin(ang), 14)
            local cam_y = (sa3.camera and sa3.camera.y) or 0
            local vh = (sa3.camera and sa3.camera.view_height) or 160
            local center_y = (vh == 160) and (cam_y + 80) or (((sa3.camera and sa3.camera.max_y) or 216) - 80)
            escape.spawn_effect_particle(self, 6, to_i(self.q_head_x + ox_q), center_y + oy, 0x200, ang, 30, 0)
        end
        if self.defeat_delay > 60 and (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end
        if self.defeat_delay <= 0 then
            self.defeat_stage = "blink"
            self.defeat_delay = 20 -- HTANK_WAIT_DEFEAT_PAUSE = 20 in boss_1.c
        end
    elseif self.defeat_stage == "blink" then
        self.defeat_delay = self.defeat_delay - 1
        local vis = ((self.defeat_delay % 2) == 0)
        if cockpit then cockpit:set_visible(vis) end
        if hammer then hammer:set_visible(vis) end
        if plate then plate:set_visible(vis) end
        for i = 1, JOINT_COUNT do
            local jp = self:get_part("joint_" .. i)
            if jp then jp:set_visible(vis) end
        end
        if self.defeat_delay <= 0 then
            local hx = to_i(self.q_head_x)
            local hy = to_i(self.q_head_y)
            for i = 0, 7 do
                escape.spawn_effect_particle(self, 6, hx, hy, 0x200, i * 128, 30, 0)
            end
            self:hide_all_parts()
            self:play_sound("se.boss_explosion")
            self.defeat_stage = "post_blink_1"
            self.defeat_delay = 10 -- HTANK_WAIT_DEFEAT_FLASH = 10 in boss_1.c
        end
    elseif self.defeat_stage == "post_blink_1" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            local hx = to_i(self.q_head_x)
            local hy = to_i(self.q_head_y)
            for i = 0, 7 do
                escape.spawn_effect_particle(self, 6, hx, hy, 0x200, i * 128, 30, 0)
            end
            self.defeat_stage = "post_blink_2"
            self.defeat_delay = 10 -- HTANK_WAIT_DEFEAT_END = 10 in boss_1.c
        end
    elseif self.defeat_stage == "post_blink_2" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            self.x = to_i(self.q_head_x)
            self.y = to_i(self.q_head_y)
            local gemerl_x = (self.origin_x - 48) + self.plate_variant * 8
            local gemerl_y = (self.origin_y + 8) - 12
            self.defeat_stage = "escape"
            escape.start_escape(self, {
                zone = 1,
                exact_c = true,
                use_world_exit = true,
                gemerl_ox = gemerl_x - self.x,
                gemerl_oy = gemerl_y - self.y,
            })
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
        self.origin_x = math.floor(self.x + 0.5)
        self.origin_y = math.floor(self.y + 0.5)
        self.q_origin_x = q(self.origin_x)
        self.q_origin_y = q(self.origin_y)

        -- Match zone_1_act_boss_fg/entities.tmj trigger bounds [1552, 1936] around (1744, 184)
        self.min_x = self.origin_x - 192
        self.max_x = self.origin_x + 192
        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        self.q_arm_angle = ANGLE_UP_Q
        self.q_arm_angular_speed = 0
        self.q_arm_reach = EXPANSION_MIN_Q
        self.q_target_exp = 0
        self.q_exp_vel = 0
        self.swing_direction = 0 -- 0 = swing left, 1 = swing right
        self.swing_phase = 0
        self.plate_crush_active = 0
        self.plate_variant = 0
        self.hurt_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.joints_detached = false
        self.joint_debris = {}
        self.defeat_free_head = false
        self.q_head_x = self.q_origin_x
        self.q_head_y = self.q_origin_y - EXPANSION_MIN_Q

        self.state = "wait_trigger"
        self.wait_frames = 0

        self:lock_arena(self.min_x, self.max_x)

        -- 1. Ground plate (solid base, 9 directional variants 0..8)
        self:add_part("ground_plate", {
            anim = "boss_1_ground_plate",
            variant = 0,
            ox = 0,
            oy = 8,
            oam_order = 20,
            priority = 1,
            solid = { x1 = -36, y1 = -20, x2 = 36, y2 = 0 },
        })

        -- 2. 7 articulated arm joints
        for i = 1, JOINT_COUNT do
            self:add_part("joint_" .. i, {
                anim = "boss_1_joint",
                variant = 0,
                ox = 0,
                oy = -i * 7,
                oam_order = 21,
                priority = 1,
            })
        end

        -- 3. Rotating hammer head
        self:add_part("hammer_head", {
            anim = "boss_1_hammer_head",
            variant = 0,
            ox = 0,
            oy = -56,
            oam_order = 18,
            priority = 1,
        })

        -- 4. Rotating Eggman cockpit
        self:add_part("cockpit", {
            anim = "boss_1_cockpit",
            variant = 0,
            ox = 0,
            oy = -56,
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

        local players = get_players_list()
        local p1 = players[1]
        -- Resolve solid ground_plate collision via C Pass 2 BEFORE Boss1_UpdateGroundPlate checks top contact
        self:check_player_hits()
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
        local in_combat = true

        -- === WAIT FOR TRIGGER PAN + PLAYERS IN [1553..1935] (HTANK_STEP_AWAIT_PLAYERS_IN_ARENA) ===
        if st == "wait_trigger" then
            in_combat = false
            if not self.did_partner_respawn then
                self.did_partner_respawn = true
                escape.respawn_partner_if_offscreen()
            end
            if (self.trigger_phase or 0) == 2 then
                escape.respawn_partner_if_offscreen()
                local all_in = (#players > 0)
                for i = 1, #players do
                    local px = to_i(players[i].x_q)
                    if px < (self.origin_x - 191) or px > (self.origin_x + 191) then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    self:set_music("mus.vs.boss")
                    self.wait_frames = 60
                    self.state = "intro_delay"
                end
            end

        -- === INTRO SEQUENCE (HTANK_STEP_MUSIC_BEAT .. HTANK_STEP_ENTER_FIGHT) ===
        elseif st == "intro_delay" then
            in_combat = false
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                local cockpit = self:get_part("cockpit")
                if cockpit then cockpit:set_anim("boss_1_cockpit", 1) end
                self.wait_frames = 60
                self.state = "intro_taunt"
            end
        elseif st == "intro_taunt" then
            in_combat = false
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                local cockpit = self:get_part("cockpit")
                if cockpit then cockpit:set_anim("boss_1_cockpit", 0) end
                self.wait_frames = 60
                self.state = "intro_pause"
            end
        elseif st == "intro_pause" then
            in_combat = false
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                self.state = "intro_extend"
            end
        elseif st == "intro_extend" then
            in_combat = false
            self.q_arm_reach = self.q_arm_reach + q(2)
            if self.q_arm_reach >= EXPANSION_IDLE_Q then
                self.q_arm_reach = EXPANSION_IDLE_Q
                self.wait_frames = 60
                self.state = "intro_ready"
            end
        elseif st == "intro_ready" then
            in_combat = false
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                self.swing_direction = 0
                self.swing_phase = 0
                self.wait_frames = 1 -- HTANK_WAIT_FIRST_ATTACK
                self.state = "decide"
            end

        -- === COMBAT DECISION (HTANK_STEP_PICK_ATTACK) ===
        elseif st == "decide" then
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                self.plate_crush_active = 0
                if on_plate then
                    -- Player 1 is on ground plate -> Vertical Slam (HTANK_STEP_PLATE_CRUSH_DROP)
                    self.plate_crush_active = 1
                    self.swing_phase = 0
                    self.q_exp_vel = q(4)
                    self.state = "vertical_slam"
                else
                    -- Arc Hammer Swing (HTANK_STEP_SWING_ARM)
                    self.swing_phase = 0
                    self.q_arm_angular_speed = 0
                    self.state = "swing_windup"
                end
            end

        -- === ARC HAMMER SWING (SWING_ARM -> HAMMER_DROP -> SLAM_IMPACT -> SLAM_RECOVER_WAIT -> ARM_RAISE_BACK -> ARM_RETRACT -> FLIP_SIDE) ===
        elseif st == "swing_windup" then
            self.q_arm_angular_speed = div(gsin(self.swing_phase), 0x40)
            if self.swing_direction == 0 then
                self.q_arm_angle = band(self.q_arm_angle + self.q_arm_angular_speed, ANGLE_MASK_Q)
            else
                self.q_arm_angle = band(self.q_arm_angle - self.q_arm_angular_speed, ANGLE_MASK_Q)
            end
            self.swing_phase = self.swing_phase + 4
            if self.swing_phase > 0x1FF then
                self.swing_phase = 0
                self.q_arm_angular_speed = 0
                self.q_exp_vel = 0
                self.state = "swing_slam"
            end
            if self.swing_phase == 0x100 then
                local aim_on_side = false
                if p1 then
                    if self.swing_direction == 0 and self.q_origin_x > p1.x_q then
                        aim_on_side = true
                    elseif self.swing_direction ~= 0 and self.q_origin_x < p1.x_q then
                        aim_on_side = true
                    end
                end
                if aim_on_side and p1 then
                    local dist_q = math.abs(self.q_origin_x - p1.x_q)
                    self.q_target_exp = (dist_q <= EXPANSION_IDLE_Q) and EXPANSION_IDLE_Q or dist_q
                else
                    self.q_target_exp = EXPANSION_DEFAULT_REACH_Q
                end
            end

        elseif st == "swing_slam" then
            if self.q_arm_reach ~= self.q_target_exp then
                self.q_exp_vel = self.q_exp_vel + 0x40 -- Q(0.25)
                self.q_arm_reach = self.q_arm_reach + self.q_exp_vel
                if self.q_arm_reach >= self.q_target_exp then
                    self.q_arm_reach = self.q_target_exp
                end
            end

            if self.swing_direction == 0 then
                self.q_arm_angular_speed = self.q_arm_angular_speed - 0x80
                if self.q_arm_angular_speed <= -0x1000 then
                    self.q_arm_angular_speed = -0x1000
                end
            else
                self.q_arm_angular_speed = self.q_arm_angular_speed + 0x80
                if self.q_arm_angular_speed >= 0x1000 then
                    self.q_arm_angular_speed = 0x1000
                end
            end
            self.q_arm_angle = band(self.q_arm_angle + self.q_arm_angular_speed, ANGLE_MASK_Q)

            -- Compute head pos & exact C hammer tip ground impact (boss_1.c:236-264)
            local a1024 = asr(self.q_arm_angle, 8)
            self.q_head_x = self.q_origin_x + asr(self.q_arm_reach * gcos(a1024), 14)
            self.q_head_y = self.q_origin_y + asr(self.q_arm_reach * gsin(a1024), 14)
            local rot_a = band(a1024 + 0x100, 0x3FF)
            local tip_hitbox = (self.swing_direction == 0) and 2 or 4
            local cx = HAMMER_CENTERS[tip_hitbox][1]
            local cy = HAMMER_CENTERS[tip_hitbox][2]
            local b = asr(gsin(rot_a) * cx + gcos(rot_a) * cy, 6)
            local y_hit = self.q_head_y + b - shl(cy, 8)
            if y_hit >= (self.q_origin_y - q(14)) then -- 0xAA00 at origin_y=184
                self.state = "swing_impact"
            end

        elseif st == "swing_impact" then
            -- HTANK_STEP_SLAM_IMPACT (1 frame)
            self.wait_frames = 120 -- HTANK_WAIT_SLAM_RECOVER
            self:screen_shake(0x800, 0x20, 0, -1, 0x91)
            self:play_sound("se.boss_1.hammer")
            self.state = "swing_rest"

        elseif st == "swing_rest" then
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                self.q_arm_angular_speed = 0
                self.q_exp_vel = 0
                self.state = "swing_lift"
            end

        elseif st == "swing_lift" then
            if self.swing_direction == 0 then
                self.q_arm_angular_speed = math.min(0x400, self.q_arm_angular_speed + 8)
                self.q_arm_angle = band(self.q_arm_angle + self.q_arm_angular_speed, ANGLE_MASK_Q)
                if self.q_arm_angle >= ANGLE_UP_Q then
                    self.q_arm_angle = ANGLE_UP_Q
                    self.state = "swing_retract"
                end
            else
                self.q_arm_angular_speed = math.max(-0x400, self.q_arm_angular_speed - 8)
                self.q_arm_angle = band(self.q_arm_angle + self.q_arm_angular_speed, ANGLE_MASK_Q)
                if self.q_arm_angle <= ANGLE_UP_Q then
                    self.q_arm_angle = ANGLE_UP_Q
                    self.state = "swing_retract"
                end
            end

        elseif st == "swing_retract" then
            self.q_arm_reach = self.q_arm_reach - q(2)
            if self.q_arm_reach <= EXPANSION_IDLE_Q then
                self.q_arm_reach = EXPANSION_IDLE_Q
                self.swing_direction = bxor(self.swing_direction, 1)
                self.swing_phase = 0
                self.wait_frames = 60
                self.state = "decide"
            end

        -- === VERTICAL SLAM (HTANK_STEP_PLATE_CRUSH_DROP -> PLATE_CRUSH_HOLD -> PLATE_CRUSH_RAISE) ===
        elseif st == "vertical_slam" then
            self.q_exp_vel = self.q_exp_vel - 32 -- Q(0.125)
            self.q_arm_reach = self.q_arm_reach + self.q_exp_vel
            if self.q_arm_reach <= EXPANSION_MIN_Q then
                self.q_arm_reach = EXPANSION_MIN_Q
                self.q_exp_vel = 0
                self.wait_frames = 120
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
                self:play_sound("se.boss_1.hammer")
                self.state = "vertical_rest"
            end

        elseif st == "vertical_rest" then
            self.wait_frames = self.wait_frames - 1
            if self.wait_frames <= 0 then
                self.state = "vertical_rise"
            end

        elseif st == "vertical_rise" then
            self.q_arm_reach = self.q_arm_reach + q(2)
            if self.q_arm_reach >= EXPANSION_IDLE_Q then
                self.q_arm_reach = EXPANSION_IDLE_Q
                self.plate_crush_active = 0
                self.swing_phase = 0
                self.wait_frames = 60
                self.state = "decide"
            end
        end

        update_arm_and_head_parts(self)
        -- Exact Boss1_CollidePlayerWithCockpit cockpit + Cheese + rotated hammer spike checks (only after intro)
        if in_combat then
            check_combat_collision(self, players)
        end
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

    on_defeat = function(self)
        self.defeat_stage = "wait"
        self.defeat_timer = 0
        self.plate_crush_active = 0
        local players = get_players_list()
        for i = 1, #players do
            if players[i] then
                players[i].input_locked = true
            end
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_1", def)
end

return def
