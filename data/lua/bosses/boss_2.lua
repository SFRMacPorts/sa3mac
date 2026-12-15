-- Zone 2 Boss: Egg Wheeler / Egg Ball No. 2 (Sunset Hill) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_2.c.

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local WHEEL_RADIUS = 38.0
local BODY_HIT_HALF = 28 -- 0x1C in boss_2.c
local INVULN_FRAMES = 122 -- 0x7A in boss_2.c
local BUTTON_DURATION = 600 -- 10 * 60 frames (me.d.uData[0] = 10 in boss_2.c:476)

-- boss_2.c ROM tables 0x080D57C0 (bounce vy) and 0x080D57C5 (debris spawn delays)
local DEFEAT_BOUNCE_VYS = { 6, 4, 3, 2, 0 }
local DEFEAT_DEBRIS_DELAYS = { 20, 10, 30, 5 }
local DEBRIS_ANIMS = { "boss_debris_a", "boss_debris_b", "boss_debris_c" }

local function gba_sin(idx)
    if sa3 and sa3.int and sa3.int.sin then
        return sa3.int.sin(idx % 1024)
    end
    return math.floor(math.sin((idx % 1024) * (TWO_PI / 1024.0)) * 16384.0)
end

local function gba_cos(idx)
    if sa3 and sa3.int and sa3.int.cos then
        return sa3.int.cos(idx % 1024)
    end
    return math.floor(math.cos((idx % 1024) * (TWO_PI / 1024.0)) * 16384.0)
end

local function gba_sin24_8(idx)
    if sa3 and sa3.int and sa3.int.sin24_8 then
        return sa3.int.sin24_8(idx % 1024)
    end
    return math.floor(gba_sin(idx) / 64)
end

local function gba_cos24_8(idx)
    if sa3 and sa3.int and sa3.int.cos24_8 then
        return sa3.int.cos24_8(idx % 1024)
    end
    return math.floor(gba_cos(idx) / 64)
end

local function gba_rand32()
    if sa3 and sa3.int and sa3.int.rand32 then
        return sa3.int.rand32()
    end
    return math.random(0, 0x7FFFFFFF)
end

local function rshift(a, bits)
    return math.floor(a / (2 ^ bits))
end

-- Build 256-entry palette lists for the 8-bit unnamed.1212 wheel (row 4 = indices 64..79)
-- matching sub_8078DB0(ANIM_PALETTE_BOSS_2_A, 0, 0x7A, 1).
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

local function update_wheel_visuals(self)
    local angle1024 = math.floor(self.unk2C / 16) % 1024
    local deg = (angle1024 * 360.0) / 1024.0
    self.wheel_angle = deg
    local rad = deg * (math.pi / 180.0)

    self.x = self.q_x / 256.0
    self.y = self.q_y / 256.0

    local body = self:get_part("body")
    if body then
        body:set_rotation(deg)
    end

    local eggman = self:get_part("eggman")
    if eggman then
        eggman:set_rotation(deg)
        -- Rotate Eggman's hurtbox around wheel center (24px above center when deg=0)
        local cx = math.floor(math.sin(rad) * 24.0 + 0.5)
        local cy = math.floor(-math.cos(rad) * 24.0 + 0.5)
        if not self.defeated and self.state == "roll" then
            eggman:set_box("hurtbox", {
                x1 = cx - 22,
                y1 = cy - 22,
                x2 = cx + 22,
                y2 = cy + 22,
            })
        else
            eggman:set_box("hurtbox", nil)
        end
    end
end

local function update_walls(self)
    local mid_y = (self.arena_ceil_y + self.arena_floor_y) * 0.5
    local ent = self:get_part("entrance_wall")
    local ext = self:get_part("exit_wall")
    if ent then
        ent:set_pos(self.arena_min_x + 7, mid_y + self.wall_ent_oy)
    end
    if ext then
        ext:set_pos(self.arena_max_x - 8, mid_y + self.wall_ext_oy)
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
        end
    end
    update_walls(self)
end

-- Port of sub_806D01C
local function pick_roll_dir(self)
    local r = math.floor(gba_rand32() / 256) % 2
    self.roll_dir = (r == 1) and 1 or -1
    self.unk40 = (self.hp == 1) and -0x700 or -0x100
end

-- Port of sub_806B484 / sub_806B5A8 / sub_806CEE8 (wheel spin integration)
local function step_wheel_spin(self, sign)
    local shift = 5
    local boost = 0
    if self.unk14 > 0 then
        shift = 7
        self.unk14 = self.unk14 - 1
    end
    local avx = math.abs(self.unk38)
    local avy = math.abs(self.unk3C)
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
        -- sub_806B484
        if s == 0 then
            if self.unk38 > -0x80 then mult = boost + 1
            elseif self.unk38 >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 1 then
            if self.unk38 <= 0x7F then mult = boost + 1
            elseif self.unk38 <= 0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 2 then
            if self.unk3C > -0x80 then mult = boost + 1
            elseif self.unk3C > -0x100 and self.unk38 <= -0x80 then mult = boost + 2
            else mult = boost + 3 end
        else
            if self.unk3C < 0x80 then mult = boost + 1
            elseif self.unk3C <= 0xFF and self.unk38 > 0x7F then mult = boost + 2
            else mult = boost + 3 end
        end
        local next_c = self.unk2C - mult * (2 ^ shift)
        if next_c < 0 or next_c > 0x3FF0 then
            next_c = 0x3FF0
        end
        self.unk2C = next_c
    else
        -- sub_806B5A8
        if s == 0 then
            if self.unk38 < 0x80 then mult = boost + 1
            elseif self.unk38 < 0x100 then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 1 then
            if self.unk38 > -0x80 then mult = boost + 1
            elseif self.unk38 >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        elseif s == 2 then
            if self.unk3C < 0x80 then mult = boost + 1
            elseif self.unk3C < 0x100 then mult = boost + 2
            else mult = boost + 3 end
        else
            if self.unk3C > -0x80 then mult = boost + 1
            elseif self.unk3C >= -0xFF then mult = boost + 2
            else mult = boost + 3 end
        end
        local next_c = self.unk2C + mult * (2 ^ shift)
        if next_c > 0x3FF0 then
            next_c = 0
        end
        self.unk2C = next_c
    end
end

local function update_wheel_spin(self)
    local s = self.surface
    if s == 1 then
        step_wheel_spin(self, (self.unk38 > 0) and -1 or 1)
    elseif s == 0 then
        step_wheel_spin(self, (self.unk38 > 0) and 1 or -1)
    elseif s == 2 then
        step_wheel_spin(self, (self.unk3C > 0) and 1 or -1)
    elseif s == 3 then
        step_wheel_spin(self, (self.unk3C > 0) and -1 or 1)
    end
end

-- Probe helper matching sub_801F07C single-tile return & conditional angle update
local function probe_wall(a, b, dir_str, cur_angle)
    if not (sa3 and sa3.terrain and sa3.terrain.probe) then
        return 8, cur_angle
    end
    local dist, ang = sa3.terrain.probe(a, b, 0, dir_str)
    if math.abs(dist) < 8 then
        return dist, (ang % 256)
    end
    return dist, cur_angle
end

-- Port of sub_806B094 and sub_806B144..sub_806B3A4 (terrain-probed perimeter roll)
local function probe_perimeter_surface(self)
    local result = 0
    local idx = (self.unk1F * 4) % 1024
    local sinVal = -gba_sin24_8(idx)
    local cosVal = gba_cos24_8(idx)
    local qwx = self.q_x + sinVal * 38
    local qwy = self.q_y + cosVal * 38
    local px = math.floor(qwx / 256)
    local py = math.floor(qwy / 256)

    if ((self.unk1E + 0x60) % 256) <= 0x3F then
        -- sub_806B144: right wall
        local d1, a1 = probe_wall(px, py, "right", self.unk1E)
        local d0, a0 = probe_wall(px - 8, py, "right", a1)
        self.unk1E = a0
        local d = (d0 > d1) and d1 or d0
        if self.unk1E == 0x80 then self.unk1E = 0 end
        if self.unk1E == 0 then self.unk1E = 0xA0 end
        if self.surface == 0 then
            self.roll_dir = 1
            self.unk44 = -self.unk40
            self.unk3C = -self.unk38
        elseif self.surface == 1 then
            self.roll_dir = -1
            self.unk44 = self.unk40
            self.unk3C = self.unk38
        end
        if self.hp ~= 1 then
            self.unk44 = self.unk44 + 2
        end
        self.roll_dir = (self.unk3C > 0) and -1 or 1
        self.unk38 = 0
        self.unk40 = 0
        self.surface = 3
        self.q_x = self.q_x + d * 256
    elseif ((self.unk1E - 0x60) % 256) <= 0x3F then
        -- sub_806B23C: ceiling
        local d, a = probe_wall(py, px, "up", self.unk1E)
        self.unk1E = a
        if self.unk1E == 0 then self.unk1E = 160 end
        if self.surface == 2 then
            self.roll_dir = -1
            self.unk40 = -self.unk44
            self.unk38 = -self.unk3C
        elseif self.surface == 3 then
            self.roll_dir = 1
            self.unk40 = self.unk44
            self.unk38 = self.unk3C
        end
        if self.hp ~= 1 then
            if self.roll_dir < 0 then
                self.unk40 = self.unk40 - 2
            else
                self.unk40 = self.unk40 + 2
            end
        end
        self.unk44 = 0
        self.unk3C = 0
        self.surface = 1
        self.q_y = self.q_y - d * 256
    else
        local t = (self.unk1E - 32) % 256
        if t < 64 then
            -- sub_806B2F4: left wall
            local d, a = probe_wall(px, py, "left", self.unk1E)
            self.unk1E = a
            if self.unk1E == 0 then self.unk1E = 0x40 end
            if self.surface == 0 then
                self.roll_dir = -1
                self.unk44 = self.unk40
                self.unk3C = self.unk38
            elseif self.surface == 1 then
                self.roll_dir = 1
                self.unk44 = -self.unk40
                self.unk3C = -self.unk38
            end
            if self.hp ~= 1 then
                self.unk44 = self.unk44 + 2
            end
            self.roll_dir = (self.unk3C > 0) and 1 or -1
            self.unk38 = 0
            self.unk40 = 0
            self.surface = 2
            self.q_x = self.q_x - d * 256
        elseif t >= 192 then
            -- sub_806B3A4: floor
            local d, a = probe_wall(py, px, "down", self.unk1E)
            self.unk1E = a
            if self.unk1E == 0x80 then self.unk1E = 0 end
            if self.surface == 2 then
                self.roll_dir = 1
                self.unk40 = self.unk44
                self.unk38 = self.unk3C
            elseif self.surface == 3 then
                self.roll_dir = -1
                self.unk40 = -self.unk44
                self.unk38 = -self.unk3C
            end
            if self.hp ~= 1 then
                if self.roll_dir < 0 then
                    self.unk40 = self.unk40 + 2
                else
                    self.unk40 = self.unk40 - 2
                end
            end
            if math.abs(self.unk40) <= 0 then
                if self.hp ~= 1 then
                    if self.roll_dir < 0 then
                        self.unk40 = self.unk40 + 2
                    else
                        self.unk40 = self.unk40 - 2
                    end
                end
                result = 1
            end
            self.unk3C = 0
            self.unk44 = 0
            self.surface = 0
            self.q_y = self.q_y + d * 256
        end
    end
    return result
end

local function spawn_blue_button(self)
    if not (sa3 and sa3.objects and sa3.objects.spawn) then
        return
    end
    local bx = math.floor(self.q_x / 256 / 8) * 8
    local by = math.floor((math.floor(self.q_y / 256) + 38) / 8) * 8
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
        sa3.objects.set_stage_field("platform_timer_bits", bits | 1)
        sa3.objects.set_stage_field("platform_timer", math.max(0, math.floor(frames or BUTTON_DURATION)), 0)
    else
        sa3.objects.set_stage_field("platform_timer_bits", bits & ~1)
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

-- Port of sub_806C9C4 + sub_80781C0 (flying debris rods + burst explosions during defeat bounce)
local function spawn_debris_burst(self)
    self:play_sound("se.boss_explosion")
    local bx = self.q_x / 256.0
    local by = self.q_y / 256.0
    for i = 1, 3 do
        local ox = (gba_rand32() % 32) - 16
        local oy = (gba_rand32() % 32) - 16
        spawn_explosion(self, bx + ox, by + oy, 24)
        local kind = DEBRIS_ANIMS[1 + ((math.floor(gba_rand32() / 256)) % 3)]
        local vx = ((math.floor(gba_rand32() / 256) % 6) * 16) / 256.0
        if (math.floor(gba_rand32() / 256) % 2) == 1 then
            vx = -vx
        end
        local vy = -(((math.floor(gba_rand32() / 256) % 8) + 5) * 0.5)
        self:spawn_projectile({
            x = bx + ox,
            y = by + oy,
            vx = vx,
            vy = vy,
            gravity = 0.25,
            anim = kind,
            variant = math.floor(gba_rand32() / 256) % 2,
            damage = false,
            radius = 0,
            life = 90,
        })
    end
end

local function tick_defeat(self)
    self.defeat_timer = (self.defeat_timer or 0) + 1
    tick_walls(self)

    local body = self:get_part("body")
    local eggman = self:get_part("eggman")

    if self.defeat_stage == "rise" then
        -- sub_806C1C8 / sub_806CFD4: rise at -4px/f to cam_y - 120, then snap X to cam center
        local cam_y = (sa3.camera and sa3.camera.y) or self.arena_ceil_y
        local cam_x = (sa3.camera and sa3.camera.x) or self.arena_min_x
        local rel_y = math.floor(self.q_y / 256) - cam_y
        if rel_y <= -120 then
            self.q_y = (cam_y - 120) * 256
            self.q_x = (cam_x + 120) * 256
            self.unk44 = 0
            self.unk40 = 0
            self.unk38 = 0x200
            self.unk3C = 0
            self.roll_dir = 1
            self.unk2A = 0
            self.debris_idx = 0
            self.defeat_sub = 0
            self.defeat_bursts = 0
            self.defeat_stage = "explode_burst"
            if eggman then
                eggman:set_anim("boss_2_eggman", 3)
            end
        else
            local next_y = rel_y - 4
            if next_y < -120 then
                self.q_y = (cam_y - 120) * 256
                self.q_x = (cam_x + 120) * 256
                self.unk44 = 0
                self.unk40 = 0
                self.unk38 = 0x200
                self.unk3C = 0
                self.roll_dir = 1
                self.unk2A = 0
                self.debris_idx = 0
                self.defeat_sub = 0
                self.defeat_bursts = 0
                self.defeat_stage = "explode_burst"
                if eggman then
                    eggman:set_anim("boss_2_eggman", 3)
                end
            else
                self.q_y = (cam_y + next_y) * 256
            end
        end
    elseif self.defeat_stage == "explode_burst" then
        -- sub_806C2F8: 6 bursts every 6f
        self.defeat_sub = self.defeat_sub + 1
        if self.defeat_sub > 5 then
            self.defeat_sub = 0
            self.defeat_bursts = self.defeat_bursts + 1
            local ox = (gba_rand32() % 48) - 24
            local oy = (gba_rand32() % 48) - 24
            spawn_explosion(self, self.q_x / 256.0 + ox, self.q_y / 256.0 + oy, 30)
            self:play_sound("se.boss_explosion")
            self:screen_shake(0x600, 0x18, 0x10)
        end
        if self.defeat_bursts > 5 then
            self.defeat_sub = 0
            self.defeat_stage = "fall_bounce"
        end
    elseif self.defeat_stage == "fall_bounce" then
        -- sub_806C370: spin wheel, bounce off walls, spawn flying rods, bounce on floor
        self.unk2C = (self.unk2C - 0xE0) % 0x4000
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

        local cam_x = (sa3.camera and sa3.camera.x) or self.arena_min_x
        local cam_y = (sa3.camera and sa3.camera.y) or self.arena_ceil_y
        local wx = math.floor(self.q_x / 256)
        local wy = math.floor(self.q_y / 256)
        if (wy - cam_y) > 10 then
            if (wx - 30) < cam_x then
                self.unk38 = math.abs(self.unk38)
                self:screen_shake(0x800, 0x20, 0x10)
            elseif (wx + 30) > (cam_x + 240) then
                self.unk38 = -math.abs(self.unk38)
                self:screen_shake(0x800, 0x20, 0x10)
            end
            self.unk38 = self.unk38 + self.unk40
            self.q_x = self.q_x + self.unk38
        end

        if self.sub_bounce_up then
            -- sub_806C4F8 / sub_806CF70
            if self.unk3C >= 0 then
                self.sub_bounce_up = false
            else
                self.unk44 = self.unk44 + self.roll_dir * 4
                self.unk3C = self.unk3C + self.unk44
                self.q_y = self.q_y + self.unk3C
                if self.unk3C >= 0 then
                    self.sub_bounce_up = false
                end
            end
        else
            -- sub_806C6FC
            local cur_y = math.floor(self.q_y / 256)
            if (cur_y - cam_y) > 20 and (cur_y + 48) > self.arena_floor_y then
                self.q_y = (self.arena_floor_y - 48) * 256
                self.roll_dir = 1
                local val = DEFEAT_BOUNCE_VYS[self.unk2A + 1] or 0
                self.unk3C = -val * 256
                self.unk44 = 0
                if self.unk2A < 4 then
                    self.unk2A = self.unk2A + 1
                end
                self:screen_shake(0x800, 0x20, 0x18)
                if self.unk3C ~= 0 then
                    self.sub_bounce_up = true
                else
                    self.defeat_stage = "final_expl"
                    self.defeat_sub = 0
                    self.defeat_bursts = 0
                    if body then body:set_visible(false) end
                    if eggman then eggman:set_visible(false) end
                    spawn_explosion(self, self.q_x / 256.0, self.q_y / 256.0, 30)
                    self:play_sound("se.boss_explosion")
                    self:screen_shake(0x800, 0x20, 0x10)
                end
            else
                self.unk44 = self.unk44 + self.roll_dir * 4
                self.unk3C = math.min(0x600, self.unk3C + self.unk44)
                self.q_y = self.q_y + self.unk3C
            end
        end
    elseif self.defeat_stage == "final_expl" then
        self.defeat_sub = self.defeat_sub + 1
        if self.defeat_sub > 5 and self.defeat_bursts <= 1 then
            self.defeat_bursts = self.defeat_bursts + 1
            self.defeat_sub = 0
            local ox = (gba_rand32() % 32) - 16
            local oy = (gba_rand32() % 32) - 16
            spawn_explosion(self, self.q_x / 256.0 + ox, self.q_y / 256.0 + oy, 30)
            self:play_sound("se.boss_explosion")
        end
        if self.defeat_timer > 40 and self.defeat_bursts >= 2 then
            self.wall_state = 3
            self.defeat_stage = "open_exit"
        end
    elseif self.defeat_stage == "open_exit" then
        if self.wall_state == 4 then
            self.defeat_stage = "escape"
            escape.start_escape(self, { zone = 2, explode_frames = 30, flee_frames = 90, unlock_add_x = 480 })
            return
        end
    elseif self.defeat_stage == "escape" then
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
        self.origin_x = self.x
        self.origin_y = self.y
        self.arena_min_x = self.origin_x - 200
        self.arena_max_x = self.origin_x + 200
        self.arena_floor_y = self.origin_y + 24
        self.arena_ceil_y = self.arena_floor_y - 272

        self.pinch_hp = ((sa3 and sa3.stage and sa3.stage.difficulty or 0) ~= 0) and 3 or 4
        if (sa3 and sa3.stage and sa3.stage.difficulty or 0) ~= 0 and self.hp == 8 then
            self.hp = 6
        end

        -- Exact GBA CreateEggWheeler initial state (boss_2.c:220-260)
        self.q_x = (self.origin_x + 154) * 256 -- 0x5DA00 = 1498
        self.q_y = (self.origin_y - 156) * 256 -- 0xDC00  = 220
        self.x = self.q_x / 256.0
        self.y = self.q_y / 256.0
        self.unk2C = 0x17C0
        self.surface = 3
        self.roll_dir = 1
        self.unk1E = 0
        self.unk1F = 0
        self.unk38 = 0
        self.unk3C = 0
        self.unk40 = -0x100
        self.unk44 = 0
        self.unk14 = 0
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

        local plist = (sa3 and sa3.players and sa3.players.list) and sa3.players.list(true) or {}

        if self.state == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 and #plist > 0 then
                local all_in = true
                for i = 1, #plist do
                    local px = math.floor(plist[i].x)
                    if px < 1145 or px >= 1545 then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    self:set_music("mus.vs.boss")
                    local mid_y = (self.arena_ceil_y + self.arena_floor_y) * 0.5
                    self.walls_spawned = true
                    self.wall_state = 1
                    self.wall_ent_oy = -50
                    self.wall_ext_oy = -50
                    self:add_part("entrance_wall", {
                        anim = "breakable_wall_2",
                        variant = 3,
                        x = self.arena_min_x + 7,
                        y = mid_y + self.wall_ent_oy,
                        flip_h = true,
                        oam_order = 22,
                        priority = 1,
                    })
                    self:add_part("exit_wall", {
                        anim = "breakable_wall_2",
                        variant = 3,
                        x = self.arena_max_x - 8,
                        y = mid_y + self.wall_ext_oy,
                        oam_order = 22,
                        priority = 1,
                    })
                    self.unk1E = 0xC0
                    self.state = "intro_layer_swap"
                    self.timer = 0
                end
            end
            update_wheel_visuals(self)
            return

        elseif self.state == "intro_layer_swap" then
            -- Task_806AC7C: flip player layers and hand off to Task_806AD04 on next frame
            for i = 1, #plist do
                if plist[i].layer ~= nil then
                    plist[i].layer = (plist[i].layer == 0) and 1 or 0
                end
            end
            self.state = "intro_roll"
            self.timer = 0

        elseif self.state == "intro_roll" then
            -- Task_806AD04: terrain-probed entry along ceiling/right-wall to center floor
            self.q_x = self.q_x + self.unk38
            self.q_y = self.q_y + self.unk3C
            probe_perimeter_surface(self)
            update_wheel_spin(self)
            local a4 = (self.unk1E * 4) % 1024
            self.unk38 = rshift(gba_cos(a4), 9) + self.unk40
            self.unk3C = rshift(gba_sin(a4), 9) + self.unk44
            self.unk1F = self.unk1E
            if math.abs(self.unk38) < 2 and self.unk1E < 2 then
                self.roll_dir = -1
                self.surface = 0
                self.unk40 = 0x80
                self.unk44 = 0
                self.unk38 = 0
                self.unk3C = 0
                self.unk2C = 0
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
            -- Task_806ADDC: 61 frames (if ++unk2E > 0x3C)
            if self.timer > 60 then
                local eggman = self:get_part("eggman")
                if eggman then
                    eggman:set_anim("boss_2_eggman", 0)
                end
                self.eggman_anim_timer = 0
                local body = self:get_part("body")
                if body then
                    body:set_box("attack", {
                        x1 = -BODY_HIT_HALF,
                        y1 = -BODY_HIT_HALF,
                        x2 = BODY_HIT_HALF,
                        y2 = BODY_HIT_HALF,
                    })
                end
                spawn_blue_button(self)
                self.boost_timer = 0
                self.state = "roll"
                self.timer = 0
                play_wheel_sound(self)
            end

        elseif self.state == "roll" then
            -- Task_806AEDC: full GBA perimeter physics
            if self.boost_timer == 0 then
                self.unk38 = 0x1F4
                self.unk40 = rshift(self.unk40, 1)
                self.unk3C = 0x1F4
                self.unk44 = rshift(self.unk44, 1)
            elseif self.boost_timer ~= 0xFFFF then
                self.boost_timer = self.boost_timer - 1
                if self.boost_timer == 0 then
                    self.unk38 = 0x1F4
                    self.unk40 = rshift(self.unk40, 1)
                    self.unk3C = 0x1F4
                    self.unk44 = rshift(self.unk44, 1)
                end
            end

            self.q_x = self.q_x + self.unk38
            self.q_y = self.q_y + self.unk3C
            local res = probe_perimeter_surface(self)

            local a4 = (self.unk1E * 4) % 1024
            if self.hp == 1 then
                self.unk38 = rshift(gba_cos(a4), 7)
                self.unk3C = rshift(gba_sin(a4), 7)
            else
                self.unk38 = rshift(gba_cos(a4), 8)
                self.unk3C = rshift(gba_sin(a4), 8)
            end
            self.unk3C = self.unk3C + self.unk44
            self.unk38 = self.unk38 + self.unk40

            if self.boost_timer ~= 0 then
                if self.unk40 < 0 then
                    self.unk38 = self.unk38 + 0x200
                elseif self.unk40 > 0 then
                    self.unk38 = self.unk38 - 0x200
                end
                if self.unk44 < 0 then
                    self.unk3C = self.unk3C + 0x200
                elseif self.unk44 > 0 then
                    self.unk3C = self.unk3C - 0x200
                end
            end

            if self.boost_timer == 0 then
                pick_roll_dir(self)
                self.boost_timer = 0xFFFF
            end

            update_wheel_spin(self)
            self.unk1F = self.unk1E

            if res ~= 0 then
                pick_roll_dir(self)
            end

            -- Press Blue Button when Egg Wheeler rolls over it (boss_2.c:575-580), and keep C ButtonPlatform timer synced
            if self.blue_button and not self.blue_button.dead then
                local btn = self.blue_button
                local was_pressed = btn.pressed
                if self.btn_x and self.btn_y then
                    local wx = math.floor(self.q_x / 256)
                    local wy_bot = math.floor(self.q_y / 256) + 38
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
        local pre_invuln = {}
        for i = 1, #plist do
            pre_invuln[i] = plist[i].invulnerable_frames or 0
        end
        local boss_hit = self:check_player_hits()
        if not boss_hit then
            local plist_after = (sa3 and sa3.players and sa3.players.list) and sa3.players.list(true) or {}
            for i = 1, #plist_after do
                if (pre_invuln[i] or 0) == 0 and (plist_after[i].invulnerable_frames or 0) > 0 then
                    local eggman = self:get_part("eggman")
                    if eggman then
                        eggman:set_anim("boss_2_eggman", 1)
                    end
                    self.eggman_anim_timer = 36
                    break
                end
            end
        end
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        self.eggman_anim_timer = 24
        self.unk14 = 0x3C

        local boost = 0x480
        local s = self.surface
        local dx = player and (player.x - (self.q_x / 256.0)) or 1
        local dy = player and (player.y - (self.q_y / 256.0)) or 1
        self.unk38 = 0
        self.unk3C = 0
        self.unk40 = 0
        self.unk44 = 0
        if s == 0 then
            if dx < 0 then
                self.roll_dir = 1; self.unk40 = boost
            else
                self.roll_dir = -1; self.unk40 = -boost
            end
        elseif s == 1 then
            if dx > 0 then
                self.roll_dir = 1; self.unk40 = -boost
            else
                self.roll_dir = -1; self.unk40 = boost
            end
        elseif s == 3 or s == 2 then
            if dy > 0 then
                self.roll_dir = 1; self.unk44 = -boost
            else
                self.roll_dir = -1; self.unk44 = boost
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
        local body = self:get_part("body")
        if body then body:set_box("attack", nil) end
        local eggman = self:get_part("eggman")
        if eggman then eggman:set_box("hurtbox", nil) end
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
