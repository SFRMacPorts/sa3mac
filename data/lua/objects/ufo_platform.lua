-- Rideable Cyber Track UFO platform (id "ufo_platform", vanilla id 122).
-- 1:1 GBA parity with ufo_platform.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_PUSHING = 0x40
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        local s0 = I.s8(props.s0 or 0)
        local s1 = I.s8(props.s1 or 0)

        self.start_x = ix
        self.start_y = iy
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.dest_x = ix + s0 * 8
        self.dest_y = iy + s1 * 8
        self.reserved40 = 0
        self.spin_phase = 0
        self.sfx_playing = false

        self.spr = self:add_sprite({
            anim = props.anim or "ufo_platform",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local r7 = 0
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and not OBJ.player_is_state(p, "shared.hurt_knockback")
                and not OBJ.player_is_state(p, "shared.hurt_knockback_update") then
                if spr:is_player_standing(p) then
                    if not OBJ.player_is_state(p, "ufo_platform_ride_update") and p.ground_speed_q ~= 0 then
                        p:set_state("ufo_platform_ride")
                    end
                    p.x_q = self.q_x
                    p.y_q = self.q_y - (p.half_height + 12) * 256
                    r7 = r7 + I.i(p.ground_speed_q)
                elseif COL.is_player_active(p) then
                    local res = spr:collide_solid(p, 0, I.i(self.q_x), I.i(self.q_y))
                    if (res & 0x10000) ~= 0 then
                        OBJ.player_reset_move_fx(p)
                        p.y_q = p.y_q + I.s16(res << 8)
                        if COL.player_crush_up(p) < 0 then
                            p:set_state("shared.death")
                        elseif not OBJ.player_is_state(p, "ufo_platform_ride_update") then
                            p:set_state("ufo_platform_ride")
                            p:run_state()
                        end
                    elseif (res & 0x20000) ~= 0 then
                        p.y_q = p.y_q + 256 + I.s16(res << 8)
                        p.speed_y_q = 0
                        if COL.player_crush_down(p) < 0 then
                            p:set_state("shared.death")
                        end
                    end

                    if (res & 0xC0000) ~= 0 then
                        if (res & 0x80000) ~= 0 then
                            if (p.keys & DPAD_RIGHT) ~= 0 then
                                p.x_q = p.x_q + 256
                                p.move_state = p.move_state | MOVE_FLAG_PUSHING
                            end
                        else
                            if (p.keys & DPAD_LEFT) ~= 0 then
                                p.x_q = p.x_q - 256
                                p.move_state = p.move_state | MOVE_FLAG_PUSHING
                            end
                        end
                        p.ground_speed_q = 0
                        p.x_q = p.x_q + I.s16(res & 0xFF00)
                        p.speed_x_q = 0
                    end
                end
            end
        end

        if r7 ~= 0 then
            if r7 < 0 then
                r7 = r7 + 1
                if r7 > 0 then r7 = 0 end
            else
                r7 = r7 - 1
                if r7 < 0 then r7 = 0 end
            end
        end

        self.spin_phase = (self.spin_phase + r7) & 0xFFFF
        spr.variant = (I.asr(-self.spin_phase, 2)) & 7

        if r7 ~= 0 then
            if not self.sfx_playing then
                OBJ.play_se("se.ufo_platform")
                self.sfx_playing = true
            end
        else
            OBJ.stop_se("se.ufo_platform")
            self.sfx_playing = false
        end

        local step_q = I.div(r7 * 256, 4)
        if r7 > 0 then
            if I.i(self.q_x) < self.dest_x then
                self.q_x = self.q_x + step_q
                if I.i(self.q_x) > self.dest_x then self.q_x = self.dest_x * 256 end
            elseif I.i(self.q_x) < self.start_x then
                self.q_x = self.q_x + step_q
                if I.i(self.q_x) > self.start_x then self.q_x = self.start_x * 256 end
            end

            if I.i(self.q_y) > self.dest_y then
                self.q_y = self.q_y - step_q
                if I.i(self.q_y) < self.dest_y then self.q_y = self.dest_y * 256 end
            elseif I.i(self.q_y) > self.start_y then
                self.q_y = self.q_y - step_q
                if I.i(self.q_y) < self.start_y then self.q_y = self.start_y * 256 end
            end
        elseif r7 < 0 then
            if I.i(self.q_x) > self.dest_x then
                self.q_x = self.q_x + step_q
                if I.i(self.q_x) < self.dest_x then self.q_x = self.dest_x * 256 end
            elseif I.i(self.q_x) > self.start_x then
                self.q_x = self.q_x + step_q
                if I.i(self.q_x) < self.start_x then self.q_x = self.start_x * 256 end
            end

            if I.i(self.q_y) < self.dest_y then
                self.q_y = self.q_y - step_q
                if I.i(self.q_y) > self.dest_y then self.q_y = self.dest_y * 256 end
            elseif I.i(self.q_y) < self.start_y then
                self.q_y = self.q_y - step_q
                if I.i(self.q_y) > self.start_y then self.q_y = self.start_y * 256 end
            end
        end

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        if not COL.is_pt_or_screen_active(self.start_x, self.start_y, wx - sa3.camera.x, wy - sa3.camera.y) then
            self:despawn(true)
            return
        end

        spr.x = wx
        spr.y = wy
        spr:update()
        spr:display(wx, wy)
    end,
}
