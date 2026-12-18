-- Propeller-driven button platform (id "platform_propelled", vanilla id 102).
-- 1:1 GBA parity with platform_propelled.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_IN_AIR = 0x00000004

local function is_attack_trigger_anim(p)
    local a = p.anim_state
    return a == 168 or a == 184 or a == 204 or (a == 213 and p.anim_step == 1)
        or a == 230 or a == 254 or a == 255
end

local function is_death_crush_anim(a)
    return a == 238 or a == 239 or a == 244 or a == 245
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.spawn_ix = ix
        self.spawn_iy = iy
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.q_vel_y = 0
        self.thrust = 0
        self.cooldown = 0

        self.spr = self:add_sprite({
            anim = props.anim or "propeller_button_platform",
            variant = props.variant or 0,
            speed = 6.0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local prev_x = self.q_x
        local prev_y = self.q_y

        -- PlatformPropelled_UpdateHeight: vertical propeller physics
        local q_origin_y = self.spawn_iy * 256
        local q_highest_y = q_origin_y - 192 * 256

        self.q_vel_y = self.q_vel_y - self.thrust
        if self.q_vel_y < -256 then
            self.q_vel_y = -256
        end
        if self.q_vel_y < 2048 then
            self.q_vel_y = self.q_vel_y + 16
        end

        self.q_y = self.q_y + self.q_vel_y
        if self.q_y < q_highest_y then
            self.q_y = q_highest_y
        end
        if self.q_y > q_origin_y then
            self.q_y = q_origin_y
            self.q_vel_y = 0
        end

        spr.variant = (self.q_vel_y < 0 or self.thrust ~= 0) and 1 or 0

        local q_dx = prev_x - self.q_x
        local q_dy = prev_y - self.q_y

        if self.cooldown ~= 0 then
            self.cooldown = self.cooldown - 1
        end
        if self.cooldown > 30 then
            self.thrust = 40
        elseif self.thrust ~= 0 then
            self.thrust = self.thrust - 1
        end

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - q_dx
                    p.y_q = p.y_q + 1024 - q_dy
                end

                if self.cooldown == 0 then
                    if (p.move_state & MOVE_FLAG_IN_AIR) ~= 0 and p.speed_y_q > 0 then
                        local bres = spr:collide_rect(p, 1, 0, 1, wx, wy)
                        if (bres & 0x10000) ~= 0 then
                            OBJ.play_se("se.propeller_button")
                            p.y_q = p.y_q + I.s16(bres << 8)
                            self.cooldown = 60
                            p.speed_y_q = -780 -- -Q(3.046875)
                            OBJ.player_reset_move_fx(p)
                            p:set_state("airborne_spin_ball")
                        end
                    end

                    if is_attack_trigger_anim(p) then
                        if spr:collide_rect(p, 1, 1, 1, wx, wy) ~= 0 then
                            OBJ.play_se("se.propeller_button")
                            self.cooldown = 60
                        end
                    end
                end

                local res = spr:collide_solid(p, 0, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                elseif (res & 0x20000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8) + 256
                    p.speed_y_q = 0
                    if COL.player_crush_down(p) < 0 then
                        if COL.is_player_interactive(p) then
                            p:kill()
                        end
                    elseif is_death_crush_anim(p.anim_state) then
                        COL.player_terrain_snap(p)
                        p:set_anim("fall")
                        p:set_state("shared.airborne_keep_anim")
                        p:run_state()
                    end
                end

                if (res & 0xC0000) ~= 0 then
                    p.x_q = p.x_q + I.s16(res & 0xFF00)
                    p.speed_x_q = 0
                    p.ground_speed_q = 0
                end
            end
        end

        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        if not COL.is_pt_or_screen_active(self.spawn_ix, self.spawn_iy, sx, sy) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        if COL.is_screen_pt_active_32(sx, sy) then
            spr.x = wx
            spr.y = wy
            spr:update()
            spr.flip_h = true
            spr:display(wx, wy)
            spr.flip_h = false
            spr:display(wx, wy)
        end
    end,
}
