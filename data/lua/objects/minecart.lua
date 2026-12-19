-- Minecart (Interactable 114, Sunset Hill / Cyber Track).
-- 1:1 port of src/game/sa3/interactables/minecart.c.

local SFX_MINECART_DESTROYED = 0x258
local SFX_MINECART_ROLL = 0x25E

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function init_cart_sprite(self)
    local s = self.spr
    s.anim = "minecart"
    s.variant = 0
    s.oam_order = 12
    s.priority = 1
    s.speed = 1.0
    s.rotation_q = 0
    s:reset()
    s:update()
end

local function init_debris_sprites(self)
    local s = self.spr
    s.anim = "minecart"
    s.variant = 2
    s.oam_order = 8
    s.priority = 0
    s.speed = 1.0
    s.rotation = 0
    s:reset()
    s:update()

    local s2 = self.spr2
    s2.anim = "minecart"
    s2.variant = 3
    s2.oam_order = 8
    s2.priority = 0
    s2.speed = 1.0
    s2.rotation = 0
    s2:reset()
    s2:update()
end

local function check_front_wall(self)
    local I = sa3.int
    local col = sa3.collision
    local probe_angle = self.rotation
    if self.q_speed < 0 then
        probe_angle = I.u8(probe_angle + 64)
    else
        probe_angle = I.u8(probe_angle - 64)
    end

    local ang = (probe_angle * 4) & 1023
    local sin_x = I.asr(-(I.sin(ang) * 12), 6)
    local sin_y = I.asr(I.cos(ang) * 3, 4)

    probe_angle = I.u8(probe_angle + 32)
    local quad = probe_angle >> 6
    local res
    if quad == 0 then
        res = col.terrain_scan_v(I.i(self.qy + sin_y), I.i(self.qx + sin_x), 1, 8)
    elseif quad == 1 then
        res = col.terrain_scan_h(I.i(self.qx + sin_x), I.i(self.qy + sin_y), 1, -8)
    elseif quad == 2 then
        res = col.terrain_scan_v(I.i(self.qy + sin_y), I.i(self.qx + sin_x), 1, -8)
    elseif quad == 3 then
        res = col.terrain_scan_h(I.i(self.qx + sin_x), I.i(self.qy + sin_y), 1, 8)
    else
        return false
    end

    if res < 0 then
        local p = self.rider
        if p then
            p.speed_x_q = I.s16(self.q_vy)
            p.move_state = p.move_state & (~0x20) -- clear MOVE_FLAG_ON_ENTITY
            self.rider = nil
        end
        return true
    end
    return false
end

local function update_ground_terrain(self)
    local I = sa3.int
    local col = sa3.collision
    local surface_angle = self.rotation
    local ang = (surface_angle * 4) & 1023
    local sin_x = I.asr(-(I.sin(ang) * 24), 6)
    local sin_y = I.asr(I.cos(ang) * 3, 3)

    surface_angle = I.u8(surface_angle + 32)
    local quad = surface_angle >> 6
    local res, new_ang = 0, 0

    if quad == 0 then
        res, new_ang = col.terrain_scan_v(I.i(self.qy + sin_y), I.i(self.qx + sin_x), 1, 8)
        if res < 4 then
            self.qy = self.qy + res * 256
            if (new_ang & 1) == 0 then
                self.rotation = new_ang
            end
        end
    elseif quad == 1 then
        res, new_ang = col.terrain_scan_h(I.i(self.qx + sin_x), I.i(self.qy + sin_y), 1, -8)
        if res < 4 then
            self.qx = self.qx - res * 256
            if (new_ang & 1) == 0 then
                self.rotation = new_ang
            end
        end
    elseif quad == 2 then
        res, new_ang = col.terrain_scan_v(I.i(self.qy + sin_y), I.i(self.qx + sin_x), 1, -8)
        if res < 4 then
            self.qy = self.qy - res * 256
            if (new_ang & 1) == 0 then
                self.rotation = new_ang
            end
        end
    else
        res, new_ang = col.terrain_scan_h(I.i(self.qx + sin_x), I.i(self.qy + sin_y), 1, 8)
        if res < 4 then
            self.qx = self.qx + res * 256
            if (new_ang & 1) == 0 then
                self.rotation = new_ang
            end
        end
    end

    if self.state == 1 then
        if res > 8 then
            self.state = 2
        end
    elseif self.state == 2 then
        if res <= 0 then
            check_front_wall(self)
            self.state = 3
            self.debris_timer = 0
            self.debris_y1 = 0
            self.debris_y2 = 0
            self.debris_vy1 = -20
            self.debris_vy2 = -16
            init_debris_sprites(self)
        end
    end
end

local function update_cart_velocity(self)
    local I = sa3.int
    local objs = sa3.objects
    if self.state == 1 then
        local r5 = self.rotation
        if r5 ~= 0 and r5 <= 64 then
            self.q_speed = self.q_speed + 16
        elseif r5 >= 192 then
            self.q_speed = self.q_speed - 16
        end

        if math.abs(self.q_speed) > 12 * 256 then
            self.q_speed = (self.q_speed < 0) and (-12 * 256) or (12 * 256)
        end
        if math.abs(self.q_speed) < 5 * 256 then
            self.q_speed = (self.q_speed < 0) and (-5 * 256) or (5 * 256)
        end

        local spd = I.s16(self.q_speed)
        local ang = (r5 * 4) & 1023
        self.q_vx = I.qmul(spd, objs.cos(ang))
        self.q_vy = I.qmul(spd, objs.sin(ang)) + 2 * 256
    elseif self.state == 2 then
        self.q_vy = self.q_vy + 32 -- Q(0.125)
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.wx = wx
        self.wy = wy
        self.qx = wx * 256
        self.qy = wy * 256
        self.rotation = 0
        self.state = 0 -- MinecartEntity.phase: 0=idle, 1=rolling, 2=airborne, 3=destroyed, 4=done
        self.move_left = ((p.u4 or 0) & 0x1) ~= 0 -- MinecartEntity.movesLeft
        self.debris_timer = 0
        self.debris_y1 = 0
        self.debris_y2 = 0
        self.debris_vy1 = 0
        self.debris_vy2 = 0
        self.q_speed = 0
        self.q_vx = 0
        self.q_vy = 0
        self.rider = nil

        self.spr = self:add_sprite({
            anim = "minecart",
            variant = 0,
            priority = 1,
            oam_order = 12,
            rotation_q = 0,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr2 = self:add_sprite({
            anim = "minecart",
            variant = 3,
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

        local wx = I.i(self.qx)
        local wy = I.i(self.qy)
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_active(p)
                and not objs.player_is_state(p, "mp_warp_item_wait")
                and not objs.player_is_state(p, "mp_teleport_wait")
                and self.state == 0
                and spr:collide_player(p, 0, 0, wx, wy) then
                self.state = 1
                if not self.move_left then
                    self.q_speed = 5 * 256
                    p.move_state = p.move_state & (~0x1)
                else
                    self.q_speed = -5 * 256
                    p.move_state = p.move_state | 0x1
                end
                self.q_vx = 0
                self.q_vy = 0
                spr.anim = "minecart"
                spr.variant = 1
                if not self.rider then
                    self.rider = p
                    p:set_state("minecart_ride")
                    spr:attach_player(p)
                end
            end
        end

        -- State update (Minecart_UpdateState)
        local update_rider = true
        if self.state == 0 then
            update_rider = false
        elseif self.state == 1 then
            if check_front_wall(self) then
                self.state = 3
                self.debris_timer = 0
                self.debris_y1 = 0
                self.debris_y2 = 0
                self.debris_vy1 = -20
                self.debris_vy2 = -16
                init_debris_sprites(self)
                objs.play_se(SFX_MINECART_DESTROYED)
                update_rider = false
            else
                update_ground_terrain(self)
                update_cart_velocity(self)
                self.qx = self.qx + self.q_vx
                self.qy = self.qy + self.q_vy
            end
        elseif self.state == 2 then
            self.qx = self.qx + self.q_vx
            self.qy = self.qy + self.q_vy
            update_ground_terrain(self)
            self.q_vy = self.q_vy + 32
        elseif self.state == 3 then
            if self.debris_timer == 0 then
                objs.play_se(SFX_MINECART_DESTROYED)
            end
            self.debris_timer = self.debris_timer + 1
            if self.debris_timer > 30 then
                self.state = 4
            end
            update_rider = false
        elseif self.state == 4 then
            init_cart_sprite(self)
            update_rider = false
        end

        if update_rider and self.rider then
            local p = self.rider
            local stage_state = objs.get_stage_field("stage_state")
            local is_coop = (sa3.mp and sa3.mp.mode() == "coop")
            if objs.player_is_state(p, "mp_warp_item_wait") or objs.player_is_state(p, "mp_teleport_wait") then
                objs.player_stop_song(p, SFX_MINECART_ROLL)
                self.rider = nil
            elseif (stage_state == 5 or stage_state == 6) and is_coop then
                objs.player_stop_song(p, SFX_MINECART_ROLL)
                self.rider = nil
            elseif spr:is_player_standing(p) then
                p.x_q = self.qx
                p.y_q = self.qy
                p.angle = self.rotation
            else
                self.rider = nil
            end
        end

        -- Render & cull (Minecart_UpdateDisplay)
        if self.state == 4 then
            self:despawn(true)
            return
        end

        wx = I.i(self.qx)
        wy = I.i(self.qy)
        if not col.is_world_pt_active(wx, wy) then
            objs.stop_se(SFX_MINECART_ROLL)
            if self.rider then
                local p = self.rider
                p.move_state = p.move_state & (~0x20)
                p:clear_colliding()
                p.speed_x_q = 0
                p.speed_y_q = 0
                p.ground_speed_q = 0
                p:set_state("shared.ground")
                self.rider = nil
            end
            self:despawn(true)
            return
        end

        if self.state ~= 3 then
            spr.rotation_q = (self.rotation * 4) & 1023
            spr:update()
            spr:display(wx, wy)
        else
            local sl = self.debris_timer
            local sp0c = sl * 2
            local dx1 = ((sl & 0x2) ~= 0) and (-sp0c) or sl
            local dy1 = I.asr(self.debris_y1, 2)
            spr:update()
            spr:display(wx + dx1, wy + dy1)

            local dx2 = ((sl & 0x2) ~= 0) and I.asr(sp0c, 1) or I.asr(-sl, 1)
            local dy2 = I.asr(self.debris_y2, 2)
            local s2 = self.spr2
            s2:update()
            s2:display(wx + dx2, wy + dy2)

            self.debris_y1 = I.s16(self.debris_y1 + I.asr(self.debris_vy1, 1))
            self.debris_y2 = I.s16(self.debris_y2 + I.asr(self.debris_vy2, 1))
            self.debris_vy1 = I.s16(self.debris_vy1 + 1)
            self.debris_vy2 = I.s16(self.debris_vy2 + 1)
        end
    end,
}
