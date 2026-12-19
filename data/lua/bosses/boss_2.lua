-- Zone 2 Boss: Egg Wheeler / Egg Ball No. 2 (Sunset Hill) — 1:1 GBA C-to-Lua port
-- Ported from src/game/sa3/bosses/boss_2.c.

local escape = require("bosses/eggman_escape")

local I = sa3.int
local q = I.q
local to_i = I.i
local asr = I.asr
local shl = I.shl
local band = I.band
local bor = I.bor
local u16 = I.u16
local gsin = I.sin
local gcos = I.cos
local gsin24_8 = I.sin24_8
local gcos24_8 = I.cos24_8
local atan2_1024 = I.atan2_1024
local rand32 = I.rand32

local BODY_HIT_HALF = 28 -- 0x1C in boss_2.c
local INVULN_FRAMES = 122 -- 0x7A in boss_2.c
local BUTTON_DURATION = 600 -- 10 * 60 frames (me.d.uData[0] = 10 in boss_2.c:476)

-- Exact boss_2_eggman hurtboxes (hitboxSlots[0]) per variant + SpriteXform_Apply origin {17, 41}
local EGGMAN_ORIGIN_X = 17
local EGGMAN_ORIGIN_Y = 41
local EGGMAN_W = 32
local EGGMAN_H = 32
local EGGMAN_HURTBOX_BY_VAR = {
    [0] = { -28, -43, 27, -1 },
    [1] = { -18, -47, 18, -2 },
    [2] = { -18, -47, 18, -2 },
}

-- boss_2.c ROM tables 0x080D57C0 (bounce vy) and 0x080D57C5 (debris spawn delays)
local DEFEAT_BOUNCE_VYS = { 6, 4, 3, 2, 0 }
local DEFEAT_DEBRIS_DELAYS = { 20, 10, 30, 5 }
local DEBRIS_ANIMS = { "boss_debris_a", "boss_debris_b", "boss_debris_c" }

local function boxes_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax1 <= bx2 and ax2 >= bx1 and ay1 <= by2 and ay2 >= by1
end

local function get_players_list()
    if sa3 and sa3.players and sa3.players.list then
        return sa3.players.list(true) or {}
    end
    return {}
end

-- Build 256-entry palette lists for the 8-bit unnamed.1212 wheel (row 4 = indices 64..79)
-- matching BossPalAnim_Create(ANIMATION_PALETTE_BOSS_2_A, 0, 0x7A, 1).
local function ensure_boss2_flash_palettes()
    if not (sa3 and sa3.colors and sa3.colors.get and sa3.colors.set) then
        return false
    end
    if sa3.colors.get("boss_2.body_hit_a") ~= nil then
        return true
    end
    local base = sa3.colors.get("unnamed.1212")
    local hit_a = sa3.colors.get("palette_boss_2_a")
    local hit_b = sa3.colors.get("palette_boss_2_a_2")
    if not (base and hit_a and hit_b) then
        return false
    end
    local tbl_a, tbl_b = {}, {}
    for i = 0, 255 do
        tbl_a[i] = base[i] or "#000000"
        tbl_b[i] = base[i] or "#000000"
    end
    for i = 0, 15 do
        tbl_a[64 + i] = hit_a[i] or tbl_a[64 + i]
        tbl_b[64 + i] = hit_b[i] or tbl_b[64 + i]
    end
    sa3.colors.set("boss_2.body_hit_a", tbl_a)
    sa3.colors.set("boss_2.body_hit_b", tbl_b)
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

    local has_8bit = active and ensure_boss2_flash_palettes()
    local body = self:get_part("body")
    if body then
        if active and has_8bit then
            body:set_colors(show_a and "boss_2.body_hit_a" or "boss_2.body_hit_b")
        else
            body:set_colors(nil)
        end
    end
    local eggman = self:get_part("eggman")
    if eggman then
        eggman:set_colors(active and (show_a and "palette_boss_2_b" or "boss_3_eggman") or nil)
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
        life = life or 32,
    })
end

local function stop_wheel_sound(self)
    self:stop_sound("se.boss_2.attack")
end

local function play_wheel_sound(self)
    self:stop_sound("se.boss_2.attack")
    self:play_sound("se.boss_2.attack")
end

-- Exact GBA SpriteXform_Apply(sprEggman, tf) world anchor + Boss2_CheckPlayerAttack (+0x11, +0x29) shift
local function get_eggman_hit_origin(self)
    local rot = band(asr(self.q_spin_angle, 4), 0x3FF)
    local q_dir_x = gcos24_8(rot)
    local q_dir_y = gsin24_8(rot)
    local dx_off = EGGMAN_ORIGIN_X - math.floor(EGGMAN_W / 2) -- 17 - 16 = 1
    local dy_off = EGGMAN_ORIGIN_Y - math.floor(EGGMAN_H / 2) -- 41 - 16 = 25
    local q_off_x = q_dir_x * dx_off - q_dir_y * dy_off + q(math.floor(EGGMAN_W / 2))
    local q_off_y = q_dir_y * dx_off + q_dir_x * dy_off + q(math.floor(EGGMAN_H / 2))
    local sx = to_i(self.q_x) - to_i(q_off_x)
    local sy = to_i(self.q_y) - to_i(q_off_y)
    return sx + EGGMAN_ORIGIN_X, sy + EGGMAN_ORIGIN_Y
end

local function update_wheel_visuals(self)
    local angle1024 = band(asr(self.q_spin_angle, 4), 0x3FF)
    local deg = (angle1024 * 360.0) / 1024.0
    self.wheel_angle = deg

    self.x = self.q_x / 256.0
    self.y = self.q_y / 256.0

    local body = self:get_part("body")
    if body then
        body:set_rotation(deg)
    end

    local eggman = self:get_part("eggman")
    if eggman then
        eggman:set_rotation(deg)
    end
end

-- Exact Boss2Entrance_Create / Boss2Exit_Create Y = gCameraState.maxY - 80 + I(qOffsetY) (boss_2.c:500, 622)
local function update_walls(self)
    local base_y = self.arena_floor_y - 80
    local ent = self:get_part("entrance_wall")
    local ext = self:get_part("exit_wall")
    if ent then
        ent:set_pos(self.arena_min_x + 7, base_y + self.wall_ent_oy)
    end
    if ext then
        ext:set_pos(self.arena_max_x - 8, base_y + self.wall_ext_oy)
    end
end

local function tick_walls(self)
    if self.wall_state == 1 then
        if self.wall_ent_oy < -25 then
            self.wall_ent_oy = self.wall_ent_oy + 1
            self.wall_ext_oy = self.wall_ext_oy + 1
            if self.wall_ent_oy >= -25 then
                self.wall_ent_oy = -25
                self.wall_ext_oy = -25
                self.wall_state = 2
            end
        else
            self.wall_state = 2
        end
    elseif self.wall_state == 3 then
        if self.wall_ext_oy > -70 then
            self.wall_ext_oy = self.wall_ext_oy - 1
        end
        if self.wall_ext_oy <= -70 then
            self.wall_ext_oy = -70
            self.wall_state = 4
            local ext = self:get_part("exit_wall")
            if ext then
                ext:set_box("solid", nil)
            end
        end
    end
    update_walls(self)
    self:check_player_hits()
end

-- Port of Boss2_PickRandomDirection
local function pick_roll_dir(self)
    local r = band(asr(rand32(), 8), 1)
    self.roll_dir = (r == 1) and 1 or -1
    self.q_drift_x = (self.hp == 1) and -0x700 or -0x100
end

-- Port of Boss2_SpinBackward / Boss2_SpinForward / Boss2_UpdateSpin (wheel spin integration)
local function step_wheel_spin(self, sign)
    local shift = 5
    local boost = 0
    if self.hit_spin_timer > 0 then
        shift = 7
        self.hit_spin_timer = self.hit_spin_timer - 1
    end
    local avx = math.abs(self.q_vel_x)
    local avy = math.abs(self.q_vel_y)
    if (avx >= 500 and avx < 800) or (avy >= 500 and avy < 800) then
        boost = 2
    elseif (avx >= 800 and avx < 1100) or (avy >= 800 and avy < 1100) then
        boost = 3
    elseif avx >= 1100 or avy >= 1100 then
        boost = 4
    end

    local mult
    local s = self.surface
    if sign < 0 then
        -- Boss2_SpinBackward
        if s == 0 then
            if self.q_vel_x > -0x80 then mult = boost + 1
            elseif self.q_vel_x >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 1 then
            if self.q_vel_x <= 0x7F then mult = boost + 1
            elseif self.q_vel_x <= 0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 2 then
            if self.q_vel_y > -0x80 then mult = boost + 1
            elseif self.q_vel_y > -0x100 and self.q_vel_x <= -0x80 then mult = boost + 2
            else mult = boost + 3 end
        else
            if self.q_vel_y < 0x80 then mult = boost + 1
            elseif self.q_vel_y <= 0xFF and self.q_vel_x > 0x7F then mult = boost + 2
            else mult = boost + 3 end
        end
        local next_c = u16(self.q_spin_angle - shl(mult, shift))
        if next_c > 0x3FF0 then
            next_c = 0x3FF0
        end
        self.q_spin_angle = next_c
    else
        -- Boss2_SpinForward
        if s == 0 then
            if self.q_vel_x < 0x80 then mult = boost + 1
            elseif self.q_vel_x < 0x100 then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 1 then
            if self.q_vel_x > -0x80 then mult = boost + 1
            elseif self.q_vel_x >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 2 then
            if self.q_vel_y < 0x80 then mult = boost + 1
            elseif self.q_vel_y < 0x100 then mult = boost + 2
            else mult = boost + 3 end
        else
            if self.q_vel_y > -0x80 then mult = boost + 1
            elseif self.q_vel_y >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        end
        local next_c = u16(self.q_spin_angle + shl(mult, shift))
        if next_c > 0x3FF0 then
            next_c = 0
        end
        self.q_spin_angle = next_c
    end
end

local function update_wheel_spin(self)
    local s = self.surface
    if s == 1 then
        step_wheel_spin(self, (self.q_vel_x > 0) and -1 or 1)
    elseif s == 0 then
        step_wheel_spin(self, (self.q_vel_x > 0) and 1 or -1)
    elseif s == 2 then
        step_wheel_spin(self, (self.q_vel_y > 0) and 1 or -1)
    elseif s == 3 then
        step_wheel_spin(self, (self.q_vel_y > 0) and -1 or 1)
    end
end

-- Exact Terrain_MeasureTileDistanceAngle single-tile probe emulation using sa3.terrain.probe (Terrain_ScanSurfaceDistance).
-- Terrain_ScanSurfaceDistance steps into tile 1 when tile 0 is empty and returns 7 - m (down/right) or m (up/left)
-- when tile 1 is full-solid, whereas single-tile Terrain_MeasureTileDistanceAngle returns 8 - m / m + 1 and keeps cur_angle.
local function probe_wall(a, b, dir_str, cur_angle)
    if not (sa3 and sa3.terrain and sa3.terrain.probe) then
        return 8, cur_angle
    end
    local dist, ang = sa3.terrain.probe(a, b, 0, dir_str)
    local m = band(a, 7)
    if dir_str == "right" or dir_str == "down" then
        local empty_d = 8 - m
        local full_d = -(m + 1)
        if dist >= empty_d then
            return empty_d, cur_angle
        elseif dist == empty_d - 1 and (m == 0 or sa3.terrain.probe(a - m, b, 0, dir_str) >= 7) then
            return empty_d, cur_angle
        elseif dist <= full_d then
            return full_d, band(ang, 0xFF)
        else
            return dist, band(ang, 0xFF)
        end
    else
        local empty_d = m + 1
        local full_d = -(8 - m)
        if dist >= empty_d then
            return empty_d, cur_angle
        elseif dist == empty_d - 1 and (m == 7 or sa3.terrain.probe(a - m + 7, b, 0, dir_str) >= 7) then
            return empty_d, cur_angle
        elseif dist <= full_d then
            return full_d, band(ang, 0xFF)
        else
            return dist, band(ang, 0xFF)
        end
    end
end

-- Port of Boss2_ProbeSurface and Boss2_ResolveRightWallContact..Boss2_ResolveFloorContact (terrain-probed perimeter roll)
local function probe_perimeter_surface(self)
    local result = 0
    local idx = band(self.probe_angle * 4, 0x3FF)
    local sinVal = -gsin24_8(idx)
    local cosVal = gcos24_8(idx)
    local qwx = self.q_x + sinVal * 38
    local qwy = self.q_y + cosVal * 38
    local px = to_i(qwx)
    local py = to_i(qwy)

    if band(self.surface_angle + 0x60, 0xFF) <= 0x3F then
        -- Boss2_ResolveRightWallContact: right wall
        local d1, a1 = probe_wall(px, py, "right", self.surface_angle)
        local d0, a0 = probe_wall(px - 8, py, "right", a1)
        self.surface_angle = a0
        local d = (d0 > d1) and d1 or d0
        if self.surface_angle == 0x80 then self.surface_angle = 0 end
        if self.surface_angle == 0 then self.surface_angle = 0xA0 end
        if self.surface == 0 then
            self.roll_dir = 1
            self.q_drift_y = -self.q_drift_x
            self.q_vel_y = -self.q_vel_x
        elseif self.surface == 1 then
            self.roll_dir = -1
            self.q_drift_y = self.q_drift_x
            self.q_vel_y = self.q_vel_x
        end
        if self.hp ~= 1 then
            self.q_drift_y = self.q_drift_y + 2
        end
        self.roll_dir = (self.q_vel_y > 0) and -1 or 1
        self.q_vel_x = 0
        self.q_drift_x = 0
        self.surface = 3
        self.q_x = self.q_x + shl(d, 8)
    elseif band(self.surface_angle - 0x60, 0xFF) <= 0x3F then
        -- Boss2_ResolveCeilingContact: ceiling
        local d, a = probe_wall(py, px, "up", self.surface_angle)
        self.surface_angle = a
        if self.surface_angle == 0 then self.surface_angle = 160 end
        if self.surface == 2 then
            self.roll_dir = -1
            self.q_drift_x = -self.q_drift_y
            self.q_vel_x = -self.q_vel_y
        elseif self.surface == 3 then
            self.roll_dir = 1
            self.q_drift_x = self.q_drift_y
            self.q_vel_x = self.q_vel_y
        end
        if self.hp ~= 1 then
            if self.roll_dir < 0 then
                self.q_drift_x = self.q_drift_x - 2
            else
                self.q_drift_x = self.q_drift_x + 2
            end
        end
        self.q_drift_y = 0
        self.q_vel_y = 0
        self.surface = 1
        self.q_y = self.q_y - shl(d, 8)
    else
        local t = band(self.surface_angle - 32, 0xFF)
        if t < 64 then
            -- Boss2_ResolveLeftWallContact: left wall
            local d, a = probe_wall(px, py, "left", self.surface_angle)
            self.surface_angle = a
            if self.surface_angle == 0 then self.surface_angle = 0x40 end
            if self.surface == 0 then
                self.roll_dir = -1
                self.q_drift_y = self.q_drift_x
                self.q_vel_y = self.q_vel_x
            elseif self.surface == 1 then
                self.roll_dir = 1
                self.q_drift_y = -self.q_drift_x
                self.q_vel_y = -self.q_vel_x
            end
            if self.hp ~= 1 then
                self.q_drift_y = self.q_drift_y + 2
            end
            self.roll_dir = (self.q_vel_y > 0) and 1 or -1
            self.q_vel_x = 0
            self.q_drift_x = 0
            self.surface = 2
            self.q_x = self.q_x - shl(d, 8)
        elseif t >= 192 then
            -- Boss2_ResolveFloorContact: floor
            local d, a = probe_wall(py, px, "down", self.surface_angle)
            self.surface_angle = a
            if self.surface_angle == 0x80 then self.surface_angle = 0 end
            if self.surface == 2 then
                self.roll_dir = 1
                self.q_drift_x = self.q_drift_y
                self.q_vel_x = self.q_vel_y
            elseif self.surface == 3 then
                self.roll_dir = -1
                self.q_drift_x = -self.q_drift_y
                self.q_vel_x = -self.q_vel_y
            end
            if self.hp ~= 1 then
                if self.roll_dir < 0 then
                    self.q_drift_x = self.q_drift_x + 2
                else
                    self.q_drift_x = self.q_drift_x - 2
                end
            end
            if math.abs(self.q_drift_x) <= 0 then
                if self.hp ~= 1 then
                    if self.roll_dir < 0 then
                        self.q_drift_x = self.q_drift_x + 2
                    else
                        self.q_drift_x = self.q_drift_x - 2
                    end
                end
                result = 1
            end
            self.q_vel_y = 0
            self.q_drift_y = 0
            self.surface = 0
            self.q_y = self.q_y + shl(d, 8)
        end
    end
    return result
end

-- Exact Boss2_BouncePlayerOff(PlayerActor *p) radial bounce (boss_2.c:1145-1190)
local function bounce_boss2_gba(self, p)
    if not p or not p.in_air then
        return
    end
    local dx = to_i(p.x_q) - to_i(self.q_x)
    local dy = to_i(p.y_q) - to_i(self.q_y)
    local angle = atan2_1024(dy, dx)
    local cos_v = gcos(angle)
    local sin_v = gsin(angle)
    local gs = p.ground_speed_q or 0
    local ax = p.speed_x_q or 0
    if cos_v < 0 then
        if gs >= 0 then gs = -asr(gs, 1) end
        if ax >= 0 then ax = -asr(ax, 1) end
    else
        if gs < 0 then gs = -asr(gs, 1) end
        if ax < 0 then ax = -asr(ax, 1) end
    end
    if math.abs(gs) > 0x300 then
        gs = (gs >= 0) and 0x300 or -0x300
    end
    if math.abs(ax) > 0x300 then
        ax = (ax >= 0) and 0x300 or -0x300
    end
    p.ground_speed_q = gs
    p.speed_x_q = ax
    p.speed_y_q = (sin_v < 0) and -0x300 or 0x200
    p.move_state = bor(band(p.move_state or 0, 0xDDFFFFBF), 0x00000006)
    p:set_anim(math.abs(ax) < 320 and "spin_jump_a" or "spin_jump_b")
    p:set_state("shared.airborne_update")
end

-- Exact Boss2_HandleDamage + Boss2_CheckPlayerAttack + Boss2_ResolvePlayerContacts (boss_2.c:892-1143)
local function check_combat_collision(self, players)
    local ex, ey = get_eggman_hit_origin(self)
    local eggman = self:get_part("eggman")
    local evar = (eggman and eggman.variant) or 0
    local hb = EGGMAN_HURTBOX_BY_VAR[evar] or EGGMAN_HURTBOX_BY_VAR[0]

    local hx1 = ex + hb[1]
    local hy1 = ey + hb[2]
    local hx2 = ex + hb[3]
    local hy2 = ey + hb[4]

    self:register_homing_target(ex, ey)

    local cam_x = (sa3.camera and sa3.camera.x) or self.arena_min_x
    local cam_y = (sa3.camera and sa3.camera.y) or self.arena_ceil_y
    local vw = (sa3.camera and sa3.camera.view_width) or 240
    local vh = (sa3.camera and sa3.camera.view_height) or 160
    local left_x = cam_x - 32
    local right_x = cam_x + vw
    local top_y = cam_y
    local bot_y = cam_y + vh
    if vw < 240 then
        left_x = math.min(left_x, self.arena_min_x - 32)
        right_x = math.max(right_x, self.arena_max_x)
    end
    if vh < 160 then
        top_y = math.min(top_y, self.arena_ceil_y)
        bot_y = math.max(bot_y, self.arena_floor_y)
    end
    local on_screen = (ex >= left_x) and (ex <= right_x)
        and (ey >= top_y) and (ey <= bot_y)
    if not on_screen then
        return false
    end

    local boss_hit = false
    local hit_player = nil
    local hit_side_x = 1
    local hit_side_y = 1

    if (self.hurt_timer or 0) == 0 and (self.hp or 0) > 0 then
        -- Cheese collision (Badnik_IsHitByCheese / BossCommon_IsCheeseColliding)
        local _, via_cheese = self:check_attack_overlap(hx1, hy1, hx2, hy2)
        if via_cheese then
            boss_hit = true
        end

        -- Player collision vs Eggman (Boss2_ResolvePlayerContacts)
        for pi = 1, #players do
            local p = players[pi]
            if p and p.interactive and not p.dead then
                local ax1, ay1, ax2, ay2 = p:box("attack")
                if ax1 ~= nil and boxes_overlap(ax1, ay1, ax2, ay2, hx1, hy1, hx2, hy2) then
                    hit_side_x = (to_i(p.x_q) < ex) and 1 or -1
                    hit_side_y = (to_i(p.y_q) < ey) and 1 or -1
                    bounce_boss2_gba(self, p)
                    boss_hit = true
                    hit_player = hit_player or p
                else
                    local bx1, by1, bx2, by2 = p:box("hurtbox")
                    if bx1 ~= nil and boxes_overlap(bx1, by1, bx2, by2, hx1, hy1, hx2, hy2) then
                        if not p.invincible then
                            self:hurt_player(p)
                        else
                            hit_side_x = (to_i(p.x_q) < ex) and 1 or -1
                            hit_side_y = (to_i(p.y_q) < ey) and 1 or -1
                            bounce_boss2_gba(self, p)
                            boss_hit = true
                            hit_player = hit_player or p
                        end
                    end
                end
            end
        end
    end

    if boss_hit then
        self.hit_side_x = hit_side_x
        self.hit_side_y = hit_side_y
        self:damage(1, hit_player, "eggman")
        return
    end

    -- Body 28x28 wheel hazard check (boss_2.c:965-1009)
    local boss_x = to_i(self.q_x)
    local boss_y = to_i(self.q_y)
    for pi = 1, #players do
        local p = players[pi]
        if p and p.interactive and not p.dead then
            local bx1, by1, bx2, by2 = p:box("hurtbox")
            if bx1 ~= nil then
                local hit_body = false
                if (math.abs(bx1 - boss_x) < BODY_HIT_HALF and math.abs(by1 - boss_y) < BODY_HIT_HALF)
                    or (math.abs(bx1 - boss_x) < BODY_HIT_HALF and math.abs(by2 - boss_y) < BODY_HIT_HALF)
                    or (math.abs(bx2 - boss_x) < BODY_HIT_HALF and math.abs(by1 - boss_y) < BODY_HIT_HALF)
                    or (math.abs(bx2 - boss_x) < BODY_HIT_HALF and math.abs(by2 - boss_y) < BODY_HIT_HALF) then
                    hit_body = true
                end
                if hit_body then
                    if self:hurt_player(p) then
                        if eggman then
                            eggman:set_anim("boss_2_eggman", 1)
                        end
                        self.eggman_anim_timer = 36
                    end
                end
            end
        end
    end
end

local function spawn_blue_button(self)
    if not (sa3 and sa3.objects and sa3.objects.spawn) then
        return
    end
    local bx = math.floor(to_i(self.q_x) / 8) * 8
    local by = math.floor((to_i(self.q_y) + 38) / 8) * 8
    self.btn_x = bx
    self.btn_y = by
    self.blue_button = sa3.objects.spawn("blue_red_button", bx, by, {
        channel = 0,
        duration = BUTTON_DURATION,
        orient = 0,
    })
end

local function sync_stage_platform_timer(active, frames)
    if not (sa3 and sa3.objects and sa3.objects.set_stage_field and sa3.objects.get_stage_field) then
        return
    end
    local bits = sa3.objects.get_stage_field("platform_timer_bits") or 0
    if active then
        sa3.objects.set_stage_field("platform_timer_bits", bor(bits, 1))
        sa3.objects.set_stage_field("platform_timer", math.max(0, math.floor(frames or BUTTON_DURATION)), 0)
    else
        sa3.objects.set_stage_field("platform_timer_bits", band(bits, I.bnot(1)))
        sa3.objects.set_stage_field("platform_timer", 0, 0)
    end
end

local function trigger_blue_button(self)
    local btn = self.blue_button
    if not btn or btn.dead then
        return
    end
    if not btn.pressed then
        btn.pressed = true
        btn.timer = btn.duration or BUTTON_DURATION
        btn.anim_state = "press"
        btn.anim_timer = 9
        if btn.spr then
            btn.spr.variant = (btn.base_variant or 3) + 1
            btn.spr:reset()
        end
        self:play_sound("se.button_hit")
        sync_stage_platform_timer(true, btn.timer)
        local targets = sa3.objects.all("platform_enabled_by_button")
        for i = 1, #targets do
            local t = targets[i]
            if t.channel == (btn.channel or 0) then
                t.enabled = true
            end
        end
    end
end

local function destroy_blue_button(self)
    sync_stage_platform_timer(false, 0)
    if self.blue_button and not self.blue_button.dead and self.blue_button.destroy then
        self.blue_button:destroy()
    end
    self.blue_button = nil
end

-- Port of Boss2_StepExplosionSequence + Boss7Wreck_Create (flying debris rods + burst explosions during defeat bounce)
local function spawn_debris_burst(self)
    self:play_sound("se.boss_explosion")
    local bx = to_i(self.q_x)
    local by = to_i(self.q_y)
    for i = 1, 3 do
        local ox = (rand32() % 32) - 16
        local oy = (rand32() % 32) - 16
        spawn_explosion(self, bx + ox, by + oy, 24)
        local kind = DEBRIS_ANIMS[1 + (asr(rand32(), 8) % 3)]
        local vx = ((asr(rand32(), 8) % 6) * 16) / 256.0
        if band(asr(rand32(), 8), 1) == 1 then
            vx = -vx
        end
        local vy = -(((asr(rand32(), 8) % 8) + 5) * 0.5)
        self:spawn_projectile({
            x = bx + ox,
            y = by + oy,
            vx = vx,
            vy = vy,
            gravity = 0.25,
            anim = kind,
            variant = asr(rand32(), 8) % 2,
            damage = false,
            radius = 0,
            life = 90,
        })
    end
end

local function tick_defeat(self)
    self.defeat_timer = (self.defeat_timer or 0) + 1
    tick_walls(self)

    local players = get_players_list()
    for i = 1, #players do
        if players[i] then
            players[i].input_locked = true
        end
    end

    local body = self:get_part("body")
    local eggman = self:get_part("eggman")

    if self.defeat_stage == "rise" then
        -- Boss2_TaskDefeatedRiseUp / Boss2_StepRiseOffscreen: rise at -4px/f to cam_y - 120, then snap X to cam center
        local cam_y = (sa3.camera and sa3.camera.y) or self.arena_ceil_y
        local cam_x = (sa3.camera and sa3.camera.x) or self.arena_min_x
        local vw = (sa3.camera and sa3.camera.view_width) or 240
        local vh = (sa3.camera and sa3.camera.view_height) or 160
        local target_y = (vh == 160) and (cam_y - 120) or math.min(self.arena_ceil_y - 8, cam_y - math.min(120, math.max(40, vh - 40)))
        local snap_cx = (vw == 240) and (cam_x + 120) or math.floor((self.arena_min_x + self.arena_max_x) / 2)
        local cur_y = to_i(self.q_y)
        if cur_y <= target_y then
            self.q_y = q(target_y)
            self.q_x = q(snap_cx)
            self.q_drift_y = 0
            self.q_drift_x = 0
            self.q_vel_x = 0x200
            self.q_vel_y = 0
            self.roll_dir = 1
            self.bounce_count = 0
            self.debris_idx = 0
            self.defeat_sub = 0
            self.defeat_bursts = 0
            self.defeat_stage = "explode_burst"
            if eggman then
                eggman:set_anim("boss_2_eggman", 3)
            end
        else
            local next_y = cur_y - 4
            if next_y < target_y then
                self.q_y = q(target_y)
                self.q_x = q(snap_cx)
                self.q_drift_y = 0
                self.q_drift_x = 0
                self.q_vel_x = 0x200
                self.q_vel_y = 0
                self.roll_dir = 1
                self.bounce_count = 0
                self.debris_idx = 0
                self.defeat_sub = 0
                self.defeat_bursts = 0
                self.defeat_stage = "explode_burst"
                if eggman then
                    eggman:set_anim("boss_2_eggman", 3)
                end
            else
                self.q_y = q(next_y)
            end
        end
    elseif self.defeat_stage == "explode_burst" then
        -- Boss2_TaskDefeatedExplode: 6 bursts every 6f
        self.defeat_sub = self.defeat_sub + 1
        if self.defeat_sub > 5 then
            self.defeat_sub = 0
            self.defeat_bursts = self.defeat_bursts + 1
            local ox = (rand32() % 48) - 24
            local oy = (rand32() % 48) - 24
            spawn_explosion(self, to_i(self.q_x) + ox, to_i(self.q_y) + oy, 30)
            self:play_sound("se.boss_explosion")
            self:screen_shake(0x600, 0x18, 0, -1, 0x91)
        end
        if self.defeat_bursts > 5 then
            self.defeat_sub = 0
            self.defeat_stage = "fall_bounce"
        end
    elseif self.defeat_stage == "fall_bounce" then
        -- Boss2_TaskDefeatedBounce: spin wheel (u16 wrap + clamp 0x3FF0), bounce off walls, spawn flying rods, bounce on floor
        local next_c = u16(self.q_spin_angle - 0xE0)
        if next_c > 0x3FF0 then
            next_c = 0x3FF0
        end
        self.q_spin_angle = next_c

        self.defeat_sub = self.defeat_sub + 1
        local need = DEFEAT_DEBRIS_DELAYS[self.debris_idx + 1] or 5
        if self.defeat_sub > need then
            self.defeat_sub = 0
            self.debris_idx = self.debris_idx + 1
            if self.debris_idx < 4 then
                spawn_debris_burst(self)
            else
                self.debris_idx = 3
            end
        end

        local wx = to_i(self.q_x)
        local wy = to_i(self.q_y)
        -- Boss2_BounceOffScreenEdges: GBA bounced off gCameraState.x..gCameraState.x+240 (which equaled the 400px arena walls);
        -- clamp to arena_min_x..arena_max_x so widescreen/zoomed cameras cannot let him clip past the exit wall.
        if wy > 10 then
            if (wx - 30) < self.arena_min_x then
                self.q_vel_x = math.abs(self.q_vel_x)
                self:screen_shake(0x800, 0x20, 0, -1, 0x51)
            elseif (wx + 30) > self.arena_max_x then
                self.q_vel_x = -math.abs(self.q_vel_x)
                self:screen_shake(0x800, 0x20, 0, -1, 0x51)
            end
            self.q_vel_x = self.q_vel_x + self.q_drift_x
            self.q_x = self.q_x + self.q_vel_x
        end

        if self.sub_bounce_up then
            -- Boss2_TaskDefeatedFall / Boss2_StepFall
            if self.q_vel_y >= 0 then
                self.sub_bounce_up = false
            else
                self.q_drift_y = self.q_drift_y + self.roll_dir * 4
                self.q_vel_y = self.q_vel_y + self.q_drift_y
                self.q_y = self.q_y + self.q_vel_y
                if self.q_vel_y >= 0 then
                    self.sub_bounce_up = false
                end
            end
        else
            -- Boss2_StepBounceFall
            local cur_y = to_i(self.q_y)
            if (cur_y - self.arena_ceil_y) > 20 and (self.arena_floor_y - (cur_y + 48)) < -1 then
                local penetration = self.arena_floor_y - (cur_y + 48)
                self.q_y = self.q_y + q(penetration)
                self.roll_dir = 1
                local val = DEFEAT_BOUNCE_VYS[self.bounce_count + 1] or 0
                self.q_vel_y = -q(val)
                self.q_drift_y = 0
                if self.bounce_count < 4 then
                    self.bounce_count = self.bounce_count + 1
                end
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
                if self.q_vel_y ~= 0 then
                    self.sub_bounce_up = true
                else
                    local idx = band(self.probe_angle * 4, 0x3FF)
                    local sinVal = -gsin24_8(idx)
                    local cosVal = gcos24_8(idx)
                    local spx = to_i(self.q_x + sinVal * 38)
                    local spy = to_i(self.q_y + cosVal * 38)
                    local snap_d = probe_wall(spy, spx, "down", self.surface_angle)
                    self.q_y = self.q_y + q(snap_d)

                    self.defeat_stage = "final_expl"
                    self.defeat_sub = 0
                    self.defeat_bursts = 0
                    self.defeat_wait = 0
                    if body then body:set_visible(false) end
                    if eggman then eggman:set_visible(false) end
                    spawn_explosion(self, to_i(self.q_x), to_i(self.q_y), 30)
                    self:play_sound("se.boss_explosion")
                    self:screen_shake(0x800, 0x20, 0, -1, 0x51)
                end
            else
                self.q_drift_y = self.q_drift_y + self.roll_dir * 4
                self.q_vel_y = math.min(0x600, self.q_vel_y + self.q_drift_y)
                self.q_y = self.q_y + self.q_vel_y
            end
        end
    elseif self.defeat_stage == "final_expl" then
        self.defeat_sub = self.defeat_sub + 1
        self.defeat_wait = self.defeat_wait + 1
        if self.defeat_sub > 5 and self.defeat_bursts <= 1 then
            self.defeat_bursts = self.defeat_bursts + 1
            self.defeat_sub = 0
            local ox = (rand32() % 32) - 16
            local oy = (rand32() % 32) - 16
            spawn_explosion(self, to_i(self.q_x) + ox, to_i(self.q_y) + oy, 30)
            self:play_sound("se.boss_explosion")
        end
        if self.defeat_bursts >= 2 and self.defeat_wait >= 30 then
            self:play_sound("se.boss_explosion")
            self.wall_state = 3
            self.defeat_stage = "open_exit"
        end
    elseif self.defeat_stage == "open_exit" then
        if self.wall_state == 4 then
            -- Boss2_TaskReleasePlayers: restore player layers to 1 (PLAYER_PLANE_BACK) when exit wall opens
            for i = 1, #players do
                if players[i] and players[i].layer ~= nil then
                    players[i].layer = 1
                end
            end
            self.defeat_stage = "escape"
            local bx = to_i(self.q_x) + 10
            local by = self.arena_floor_y - 50
            self.x = bx
            self.y = by
                    escape.start_escape(self, {
                        zone = 2,
                        exact_c = true,
                        use_world_exit = true,
                        gemerl_ox = 0,
                        gemerl_oy = 23, -- floor - 27 vs floor - 50
                        unlock_add_x = 480,
                    })
                    -- Boss2Entrance_TaskFollowCamera: entrance block stays sealed on the left after exit wall opens & destroys
                    local ent = self:get_part("entrance_wall")
                    if ent then
                        ent:set_visible(true)
                        ent:set_box("solid", { x1 = -25, y1 = 0, x2 = 1, y2 = 48 })
                    end
                    local ext = self:get_part("exit_wall")
                    if ext then
                        ext:set_visible(false)
                        ext:set_box("solid", nil)
                    end
                    return
        end
    elseif self.defeat_stage == "escape" then
        self:check_player_hits()
        if escape.tick_escape(self) then
            self:destroy()
        end
        return
    end

    update_wheel_visuals(self)
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        -- Anchor to Sunset Hill arena [1144..1544] x [128..400] around trigger (1344, 376)
        self.origin_x = math.floor(self.x + 0.5)
        self.origin_y = math.floor(self.y + 0.5)
        self.arena_min_x = self.origin_x - 200
        self.arena_max_x = self.origin_x + 200
        self.arena_floor_y = self.origin_y + 24
        self.arena_ceil_y = self.arena_floor_y - 272

        local diff = (sa3 and sa3.stage and sa3.stage.difficulty) or 0
        self.pinch_hp = (diff ~= 0) and 3 or 4
        if diff ~= 0 and self.hp == 8 then
            self.hp = 6
        end

        -- Exact GBA Boss2_Create initial state (boss_2.c:220-260)
        self.q_x = q(self.origin_x + 154) -- 0x5DA00 = 1498
        self.q_y = q(self.origin_y - 156) -- 0xDC00  = 220
        self.x = self.q_x / 256.0
        self.y = self.q_y / 256.0
        self.q_spin_angle = 0x17C0
        self.surface = 3
        self.roll_dir = 1
        self.surface_angle = 0
        self.probe_angle = 0
        self.q_vel_x = 0
        self.q_vel_y = 0
        self.q_drift_x = -0x100
        self.q_drift_y = 0
        self.hit_spin_timer = 0
        self.boost_timer = 0
        self.hurt_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.eggman_anim_timer = 36
        self.hit_count = 0
        self.wall_state = 0
        self.wall_ent_oy = -50
        self.wall_ext_oy = -50
        self.walls_spawned = false

        self.state = "wait_trigger"
        self.timer = 0

        self:lock_arena(self.arena_min_x, self.arena_max_x, self.arena_ceil_y, self.arena_floor_y)

        -- 1. Giant rotating wheel body (BG2 priority 1 on GBA -> behind OBJ priority 1 eggman)
        self:add_part("body", {
            anim = "unnamed.1212",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 20,
            priority = 1,
        })

        -- 2. Eggman cockpit (OBJ priority 1 on GBA -> in front of BG2 body)
        self:add_part("eggman", {
            anim = "boss_2_eggman",
            variant = 1,
            ox = 0,
            oy = 0,
            oam_order = 19,
            priority = 1,
        })

        update_wheel_visuals(self)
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

        self.timer = self.timer + 1

        if self.hurt_timer > 0 then
            apply_hit_flash(self, true)
            self.hurt_timer = self.hurt_timer - 1
            if self.hurt_timer == 0 then
                apply_hit_flash(self, false)
            end
        end

        if (self.eggman_anim_timer or 0) > 0 then
            self.eggman_anim_timer = self.eggman_anim_timer - 1
            if self.eggman_anim_timer == 0 then
                local eggman = self:get_part("eggman")
                if self.state == "intro_taunt" then
                    if eggman then eggman:set_anim("boss_2_eggman", 1) end
                    self.eggman_anim_timer = 36
                else
                    if eggman then eggman:set_anim("boss_2_eggman", 0) end
                end
            end
        end

        if self.walls_spawned then
            tick_walls(self)
        end

        local plist = get_players_list()

        if self.state == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 and #plist > 0 then
                local all_in = true
                for i = 1, #plist do
                    local px = to_i(plist[i].x_q)
                    if px < (self.origin_x - 199) or px >= (self.origin_x + 201) then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    self:set_music("mus.vs.boss")
                    local base_y = self.arena_floor_y - 80
                    self.walls_spawned = true
                    self.wall_state = 1
                    self.wall_ent_oy = -50
                    self.wall_ext_oy = -50
                    self:add_part("entrance_wall", {
                        anim = "breakable_wall_2",
                        variant = 3,
                        x = self.arena_min_x + 7,
                        y = base_y + self.wall_ent_oy,
                        flip_h = true,
                        solid = { x1 = -25, y1 = 0, x2 = 1, y2 = 48 },
                        oam_order = 22,
                        priority = 1,
                    })
                    self:add_part("exit_wall", {
                        anim = "breakable_wall_2",
                        variant = 3,
                        x = self.arena_max_x - 8,
                        y = base_y + self.wall_ext_oy,
                        solid = { x1 = -1, y1 = 0, x2 = 25, y2 = 48 },
                        oam_order = 22,
                        priority = 1,
                    })
                    self.surface_angle = 0xC0
                    self.state = "intro_layer_swap"
                    self.timer = 0
                end
            end
            update_wheel_visuals(self)
            return

        elseif self.state == "intro_layer_swap" then
            -- Boss2_TaskSealArena: flip player layers and hand off to Boss2_TaskRollIntoPlace on next frame
            for i = 1, #plist do
                if plist[i].layer ~= nil then
                    plist[i].layer = (plist[i].layer == 0) and 1 or 0
                end
            end
            self.state = "intro_roll"
            self.timer = 0

        elseif self.state == "intro_roll" then
            -- Boss2_TaskRollIntoPlace: terrain-probed entry along ceiling/right-wall to center floor
            self.q_x = self.q_x + self.q_vel_x
            self.q_y = self.q_y + self.q_vel_y
            probe_perimeter_surface(self)
            update_wheel_spin(self)
            local a4 = band(self.surface_angle * 4, 0x3FF)
            self.q_vel_x = asr(gcos(a4), 9) + self.q_drift_x
            self.q_vel_y = asr(gsin(a4), 9) + self.q_drift_y
            self.probe_angle = self.surface_angle
            if math.abs(self.q_vel_x) < 2 and self.surface_angle < 2 then
                self.roll_dir = -1
                self.surface = 0
                self.q_drift_x = 0x80
                self.q_drift_y = 0
                self.q_vel_x = 0
                self.q_vel_y = 0
                self.q_spin_angle = 0
                self.timer = 0
                self.eggman_anim_timer = 36
                local eggman = self:get_part("eggman")
                if eggman then
                    eggman:set_anim("boss_2_eggman", 1)
                end
                self.state = "intro_taunt"
                stop_wheel_sound(self)
            end

        elseif self.state == "intro_taunt" then
            -- Boss2_TaskIntroPause: 61 frames (if ++phaseTimer > 0x3C)
            if self.timer > 60 then
                local eggman = self:get_part("eggman")
                if eggman then
                    eggman:set_anim("boss_2_eggman", 0)
                end
                self.eggman_anim_timer = 0
                spawn_blue_button(self)
                self.boost_timer = 0
                self.state = "roll"
                self.timer = 0
                play_wheel_sound(self)
            end

        elseif self.state == "roll" then
            -- Boss2_TaskFight: full GBA perimeter physics
            local trigger_zero = false
            if self.boost_timer == 0 then
                trigger_zero = true
            else
                self.boost_timer = u16(self.boost_timer - 1)
                if self.boost_timer == 0 then
                    trigger_zero = true
                end
            end
            if trigger_zero then
                self.q_vel_x = 0x1F4
                self.q_drift_x = asr(self.q_drift_x, 1)
                self.q_vel_y = 0x1F4
                self.q_drift_y = asr(self.q_drift_y, 1)
            end

            self.q_x = self.q_x + self.q_vel_x
            self.q_y = self.q_y + self.q_vel_y
            local res = probe_perimeter_surface(self)

            local a4 = band(self.surface_angle * 4, 0x3FF)
            if self.hp == 1 then
                self.q_vel_x = asr(gcos(a4), 7)
                self.q_vel_y = asr(gsin(a4), 7)
            else
                self.q_vel_x = asr(gcos(a4), 8)
                self.q_vel_y = asr(gsin(a4), 8)
            end
            self.q_vel_y = self.q_vel_y + self.q_drift_y
            self.q_vel_x = self.q_vel_x + self.q_drift_x

            if self.boost_timer ~= 0 then
                if self.q_drift_x < 0 then
                    self.q_vel_x = self.q_vel_x + 0x200
                elseif self.q_drift_x > 0 then
                    self.q_vel_x = self.q_vel_x - 0x200
                end
                if self.q_drift_y < 0 then
                    self.q_vel_y = self.q_vel_y + 0x200
                elseif self.q_drift_y > 0 then
                    self.q_vel_y = self.q_vel_y - 0x200
                end
            end

            if self.boost_timer == 0 then
                pick_roll_dir(self)
                self.boost_timer = 0xFFFF
            end

            update_wheel_spin(self)
            self.probe_angle = self.surface_angle

            if res ~= 0 then
                pick_roll_dir(self)
            end

            -- Press Blue Button when Egg Wheeler rolls over it (boss_2.c:575-580)
            if self.blue_button and not self.blue_button.dead then
                local btn = self.blue_button
                local was_pressed = btn.pressed
                if self.btn_x and self.btn_y then
                    local wx = to_i(self.q_x)
                    local wy_bot = to_i(self.q_y) + 38
                    if (self.btn_x - 16) < wx and wx < (self.btn_x + 16)
                        and (self.btn_y - 8) < wy_bot and wy_bot < (self.btn_y + 8) then
                        trigger_blue_button(self)
                    end
                end
                if btn.pressed then
                    if not was_pressed then
                        sync_stage_platform_timer(true, btn.timer or BUTTON_DURATION)
                    elseif sa3.objects and sa3.objects.set_stage_field then
                        sa3.objects.set_stage_field("platform_timer", math.max(0, math.floor(btn.timer or 0)), 0)
                    end
                elseif self.was_btn_pressed then
                    sync_stage_platform_timer(false, 0)
                end
                self.was_btn_pressed = btn.pressed
            end
        end

        update_wheel_visuals(self)
        if self.state == "roll" then
            check_combat_collision(self, plist)
        elseif self.state == "intro_roll" or self.state == "intro_taunt" then
            local ex, ey = get_eggman_hit_origin(self)
            self:register_homing_target(ex, ey)
        end
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        self.eggman_anim_timer = 24
        self.hit_spin_timer = 0x3C

        local boost = 0x480
        local s = self.surface
        local side_x = self.hit_side_x or ((player and to_i(player.x_q) < to_i(self.q_x)) and 1 or -1)
        local side_y = self.hit_side_y or ((player and to_i(player.y_q) < to_i(self.q_y)) and 1 or -1)
        self.q_vel_x = 0
        self.q_vel_y = 0
        self.q_drift_x = 0
        self.q_drift_y = 0
        if s == 0 then
            if side_x > 0 then
                self.roll_dir = 1; self.q_drift_x = boost
            else
                self.roll_dir = -1; self.q_drift_x = -boost
            end
        elseif s == 1 then
            if side_x < 0 then
                self.roll_dir = 1; self.q_drift_x = -boost
            else
                self.roll_dir = -1; self.q_drift_x = boost
            end
        elseif s == 3 or s == 2 then
            if side_y < 0 then
                self.roll_dir = 1; self.q_drift_y = -boost
            else
                self.roll_dir = -1; self.q_drift_y = boost
            end
        end

        self.boost_timer = (self.hp == 1) and 0xFFFF or 0x3C

        local eggman = self:get_part("eggman")
        if eggman then
            eggman:set_anim("boss_2_eggman", 2)
        end

        self:play_sound("se.boss_2.hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.boss_pinch")
    end,

    on_defeat = function(self)
        stop_wheel_sound(self)
        destroy_blue_button(self)
        self.defeat_stage = "rise"
        self.defeat_timer = 0
        self.sub_bounce_up = false
        local players = get_players_list()
        for i = 1, #players do
            if players[i] then
                players[i].input_locked = true
            end
        end
    end,

    on_despawn = function(self)
        stop_wheel_sound(self)
        destroy_blue_button(self)
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_2", def)
end

return def
