-- Boulder (Interactable 121, Chaos Angel).
-- 1:1 port of src/game/sa3/interactables/boulder.c.

local SFX_BOULDER = 0x246

local DEBRIS_INIT = {
    { -10, -8, -6, -6 },
    {  10, -2,  6, -4 },
    { -10,  0,  3, -8 },
    {  -2,  0, -2, -3 },
}

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function init_sprite(self)
    local s = self.spr
    s.anim = "boulder"
    s.variant = 0
    s.oam_order = 24
    s.priority = 1
    s.speed = 1.0
    s.flip_h = false
    s:reset()
    s:update()
end

local function init_debris_sprites(self)
    local s1 = self.spr
    s1.anim = "boulder"
    s1.variant = 1
    s1.oam_order = 8
    s1.priority = 0
    s1.speed = 1.0
    s1.flip_h = false
    s1:reset()
    s1:update()

    local s2 = self.spr2
    s2.anim = "boulder"
    s2.variant = 2
    s2.oam_order = 8
    s2.priority = 0
    s2.speed = 1.0
    s2.flip_h = false
    s2:reset()
    s2:update()

    self.debris_timer = 0
    self.debris = {}
    for i = 1, 4 do
        local src = DEBRIS_INIT[i]
        self.debris[i] = { src[1], src[2], src[3], src[4] }
    end
end

local function update_terrain(self)
    local I = sa3.int
    local col = sa3.collision
    local objs = sa3.objects

    local saved_angle = self.angle
    local theta = (saved_angle * 4) & 1023
    local sin_val = I.asr(I.sin(theta) * 5, 4)
    local cos_val = I.asr(I.cos(theta) * 5, 4)

    local quad = I.u8(saved_angle + 0x20) >> 6
    local sl = (self.state == 1) and 4 or 8
    local res, ang = 0, 0

    if quad == 0 then
        res, ang = col.terrain_scan_v(I.i(self.qy + cos_val), I.i(self.qx), 1, 8)
        if res < sl then
            self.qy = self.qy + res * 256
            if (ang & 1) == 0 then
                self.angle = ang
            end
        end
    elseif quad == 1 then
        res, ang = col.terrain_scan_h(I.i(self.qx + sin_val), I.i(self.qy + cos_val), 1, -8)
        if res < 4 then
            self.qx = self.qx - res * 256
            if (ang & 1) == 0 then
                self.angle = ang
            end
        end
    elseif quad == 2 then
        res, ang = col.terrain_scan_v(I.i(self.qy + cos_val), I.i(self.qx + sin_val), 1, -8)
        if res < 4 then
            self.qy = self.qy - res * 256
            if (ang & 1) == 0 then
                self.angle = ang
            end
        end
    else
        res, ang = col.terrain_scan_h(I.i(self.qx + sin_val), I.i(self.qy + cos_val), 1, 8)
        if res < 4 then
            self.qx = self.qx + res * 256
            if (ang & 1) == 0 then
                self.angle = ang
            end
        end
    end

    local function play_boulder_se()
        local cam = sa3.camera
        local vw = (cam and cam.view_width) or 240
        local vh = (cam and cam.view_height) or 160
        if vw == 240 and vh == 160 then
            objs.play_se(SFX_BOULDER)
            return
        end
        local wx = I.i(self.qx)
        local wy = I.i(self.qy)
        local cx = (cam and cam.x or 0) + (vw // 2)
        local cy = (cam and cam.y or 0) + (vh // 2)
        if math.abs(wx - cx) <= 248 and math.abs(wy - cy) <= 208 then
            objs.play_se(SFX_BOULDER)
        end
    end

    if self.state == 2 then
        local res_n = col.terrain_scan_h(I.i(self.qx - cos_val), I.i(self.qy), 1, -8)
        local res_p = col.terrain_scan_h(I.i(self.qx + cos_val), I.i(self.qy), 1, 8)
        if res_n < 0 or res_p < 0 then
            self.state = 4
            self.q_speed = 0
            self.q_vx = 0
            self.q_vy = 0
            init_debris_sprites(self)
            play_boulder_se()
        end
        if res > 16 then
            self.state = 3
        end
    elseif self.state == 3 or self.state == 1 then
        if res <= 0 then
            if self.state == 1 then
                self.state = 2
                self.q_speed = 0
                self.q_vx = 0
                self.q_vy = 0
            else
                self.state = 4
                self.q_speed = 0
                self.q_vx = 0
                self.q_vy = 0
                init_debris_sprites(self)
                play_boulder_se()
            end
        end
    end

    if not col.is_world_pt_active(I.i(self.qx), I.i(self.qy)) then
        self.state = 5
        objs.stop_se(SFX_BOULDER)
    end
end

local function update_velocity(self)
    local I = sa3.int
    local objs = sa3.objects
    if self.state == 2 then
        local r2 = self.angle
        if r2 ~= 0 and r2 <= 64 then
            self.q_speed = self.q_speed + 4
        elseif r2 >= 192 then
            self.q_speed = self.q_speed - 4
        end

        if math.abs(self.q_speed) > 8 * 256 then
            self.q_speed = (self.q_speed < 0) and (-8 * 256) or (8 * 256)
        end

        local r4 = I.s16(self.q_speed)
        local ang = (r2 * 4) & 1023
        self.q_vx = I.qmul(objs.cos(ang), r4)
        self.q_vy = I.qmul(objs.sin(ang), r4)
    elseif self.state == 1 or self.state == 3 then
        self.q_vy = self.q_vy + 16
    end

    if self.q_speed < 0 then
        self.spr.flip_h = true
    elseif self.q_speed > 0 then
        self.spr.flip_h = false
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.wx = wx
        self.wy = wy
        self.qx = wx * 256
        self.qy = wy * 256
        self.q_speed = 0
        self.q_vx = 0
        self.q_vy = 0
        self.state = 0 -- BoulderEntity.state
        self.angle = 0 -- BoulderEntity.surfaceAngle
        self.debris_timer = 0 -- BoulderEntity.debrisFrame
        self.debris = {}

        self.spr = self:add_sprite({
            anim = "boulder",
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr2 = self:add_sprite({
            anim = "boulder",
            variant = 2,
            priority = 0,
            oam_order = 8,
            auto_update = false,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local spr = self.spr
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        local timer_mod = objs.get_stage_field("timer") % 64
        if timer_mod == 0 and self.state == 0 then
            self.q_speed = 0
            self.q_vx = 0
            self.q_vy = 0
            self.state = 1
            local ix = I.i(self.qx)
            local iy = I.i(self.qy)
            for i = 1, 2 do
                local p = targets[i]
                if p then
                    local res = spr:collide_rect(p, 0, 0, 0, ix, iy)
                    if res ~= 0 and (p.move_state & 0x01000000) == 0 then
                        p:kill()
                    end
                end
            end
        end

        if self.state == 1 or self.state == 2 or self.state == 3 then
            local ix = I.i(self.qx)
            local iy = I.i(self.qy)
            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_interactive(p) then
                    local res = spr:collide_rect(p, 0, 0, 0, ix, iy)
                    if res ~= 0 then
                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        else
                            p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                        end

                        local a0 = p.anim_state
                        if a0 == 238 or a0 == 239 or a0 == 244 or a0 == 245 then
                            col.player_terrain_snap(p)
                            p:set_anim("fall")
                            p:set_state("shared.airborne_keep_anim")
                            p:run_state()
                        end

                        local floor_res = col.terrain_scan_v(iy, ix, 1, 8)
                        if floor_res < 0 then
                            p.y_q = p.y_q + I.asr(I.s16(floor_res), 8) * 256
                        end

                        p:hurt()
                    end
                end
            end
        end

        -- State machine (Boulder_StepState)
        if self.state == 0 then
            objs.stop_se(SFX_BOULDER)
            init_sprite(self)
        elseif self.state == 1 or self.state == 2 or self.state == 3 then
            update_terrain(self)
            update_velocity(self)
        elseif self.state == 4 then
            self.q_speed = 0
            self.q_vx = 0
            self.q_vy = 0
            self.angle = 0
            if (self.debris_timer & 0x20) ~= 0 then
                self.state = 5
            end
        elseif self.state == 5 then
            self.qx = self.wx * 256
            self.qy = self.wy * 256
            self.q_speed = 0
            self.q_vx = 0
            self.q_vy = 0
            self.state = 0
            self.angle = 0
        end

        self.qx = self.qx + self.q_vx
        self.qy = self.qy + self.q_vy

        -- Render & cull (Boulder_DisplayOrDestroy)
        local cur_ix = I.i(self.qx)
        local cur_iy = I.i(self.qy)
        local on_screen = col.is_world_pt_active(self.wx, self.wy) or col.is_world_pt_active(cur_ix, cur_iy)
        if not on_screen then
            self:despawn(true)
            return
        end

        if self.state == 4 then
            self.debris_timer = (self.debris_timer + 1) & 0xFF
            local sl = (self.debris_timer & 0x2) >> 1
            for i = 0, 1 do
                local idx = sl + (i << 1) + 1
                local d = self.debris[idx]
                d[1] = I.s8(d[1] + d[3])
                d[2] = I.s8(d[2] + d[4])
                d[4] = I.s8(d[4] + 1)
            end

            local d1 = self.debris[sl + 1]
            spr.speed = 1.0
            spr:update()
            spr:display(cur_ix + I.asr(d1[1], 1), cur_iy + I.asr(d1[2], 1))

            local d2 = self.debris[sl + 3]
            local s2 = self.spr2
            s2.speed = 1.0
            s2:update()
            s2:display(cur_ix + I.asr(d2[1], 1), cur_iy + I.asr(d2[2], 1))
        elseif self.state ~= 5 then
            local q_spd = math.abs(I.asr(self.q_speed, 4))
            if q_spd > 64 then
                q_spd = 64
            end
            spr.speed = q_spd / 16.0
            spr:update()
            spr:display(cur_ix, cur_iy)
        end
    end,

    on_despawn = function(self)
        sa3.objects.stop_se(SFX_BOULDER)
    end,
}
