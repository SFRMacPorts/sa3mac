-- Interactable 116 (orbit wheel capture trigger).
-- 1:1 port of src/game/sa3/interactables/wheel_zone.c.

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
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
        self.left = wx + (p.s0 or 0) * 8
        self.right = self.left + (p.u2 or 0) * 8
        self.top = wy + (p.s1 or 0) * 8
        self.bottom = self.top + (p.u3 or 0) * 8
        self.ccw = ((p.u4 or 0) & 0x1) ~= 0
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_valid_role(p) and col.is_player_active(p)
                and not objs.player_is_state(p, "mp_warp_item_wait")
                and not objs.player_is_state(p, "mp_teleport_wait") then
                local px = I.i(p.x_q)
                local py = I.i(p.y_q)
                local hw = p.half_width
                local hh = p.half_height

                if self.left <= (px + hw) and self.right >= (px - hw)
                    and self.top <= (py + hh) and self.bottom >= (py - hh) then
                    local in_air = (p.move_state & 0x4) ~= 0
                    if in_air or (not objs.player_is_state(p, "orbit_wheel_ride_cw_update")
                        and not objs.player_is_state(p, "orbit_wheel_ride_ccw_update")) then
                        local collided = false
                        local res, ang

                        if p.speed_x_q <= 0 then
                            res, ang = col.player_sensor(0, p)
                            if res < 8 then
                                collided = true
                                p.x_q = p.x_q - res
                                p.angle = ang
                            end
                        end

                        if not collided and p.speed_x_q >= 0 then
                            res, ang = col.player_sensor(1, p)
                            if res < 8 then
                                collided = true
                                p.x_q = p.x_q + res
                                p.angle = ang
                            end
                        end

                        local q_vy = p.speed_y_q
                        if (p.move_state & 0x00010000) ~= 0 then -- MOVE_FLAG_GRAVITY_FLIPPED
                            q_vy = -q_vy
                        end

                        if not collided and q_vy <= 0 then
                            res, ang = col.player_sensor(2, p)
                            if res < 8 then
                                collided = true
                                p.y_q = p.y_q - res
                                p.angle = ang
                            end
                        end

                        if not collided and q_vy >= 0 then
                            res, ang = col.player_sensor(3, p)
                            if res < 8 then
                                collided = true
                                p.y_q = p.y_q + res
                                p.angle = ang
                            end
                        end

                        if collided then
                            p.move_state = p.move_state & (~0x4)
                            if (p.move_state & 0x00010000) ~= 0 then
                                p.angle = I.u8(I.band(-(p.angle + 0x80), I.bnot(1)))
                            end
                            objs.player_reset_move_fx(p)
                            p.anchor_x_q = self.wx * 256
                            p.anchor_y_q = self.wy * 256
                            if self.ccw then
                                p:set_state("orbit_wheel_ride_ccw")
                            else
                                p:set_state("orbit_wheel_ride_cw")
                            end
                        end
                    end
                end
            end
        end

        if not col.is_world_pt_active(self.wx, self.wy) then
            self:despawn(true)
            return
        end
    end,
}
