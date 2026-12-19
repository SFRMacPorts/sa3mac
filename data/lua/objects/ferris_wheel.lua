-- Ferris Wheel (Interactable 112, Toy Kingdom).
-- 1:1 port of src/game/sa3/interactables/ferris_wheel.c.

local FERRIS_WHEEL_CAR_COUNT = 8
local SFX_JUMP = 0x74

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
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.dir = (p.u4 or 0) & 0x1 -- rotatesForward: 1 = CW (+6), 0 = CCW (-6)
        self.angle = 0 -- FerrisWheelEntity.angle
        self.grab_idx = { -1, -1 } -- hangingCarIndex[0..1] (0-based segment index, -1 = none)
        self.cooldown = { 0, 0 } -- regrabCooldown[0..1]
        self.cars = {}
        for i = 1, FERRIS_WHEEL_CAR_COUNT do
            self.cars[i] = { x0 = 0, y0 = 0, x1 = 0, y1 = 0, ang = 0 }
        end

        self.spr_spoke = self:add_sprite({
            anim = "ferris_wheel",
            variant = 1,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr_ball = self:add_sprite({
            anim = "ferris_wheel",
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local cam = sa3.camera
        local jump_mask = sa3.stage.jump_button

        if self.dir ~= 0 then
            self.angle = (self.angle + 6) & 1023
        else
            self.angle = (self.angle - 6) & 1023
        end

        local r6 = self.angle
        for i = 1, FERRIS_WHEEL_CAR_COUNT do
            local car = self.cars[i]
            local sin_x = I.asr(I.sin(r6), 8)
            local sin_y = I.asr(I.cos(r6), 8)
            car.x0 = I.asr(sin_x * 17, 4)
            car.y0 = I.asr(sin_y * 17, 4)
            car.x1 = I.asr(sin_x * 5, 2)
            car.y1 = I.asr(sin_y * 5, 2)
            r6 = (r6 + 0x80) & 1023
            car.ang = r6
        end

        local wx = self.wx
        local wy = self.wy
        local s2 = self.spr_ball
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_valid_role(p) then
                if self.cooldown[i] > 0 then
                    self.cooldown[i] = self.cooldown[i] - 1
                end
                local cd = self.cooldown[i]

                if (p.move_state & 0x01000000) ~= 0 or objs.player_is_state(p, "stage_clear_pose_wait") then
                    self.grab_idx[i] = -1
                    p.move_state = p.move_state & (~0x30000000)
                elseif col.is_player_active(p)
                    and not objs.player_is_state(p, "mp_warp_item_wait")
                    and not objs.player_is_state(p, "mp_teleport_wait") then
                    local jumped_off = false
                    if objs.player_is_state(p, "ferris_wheel_hang") and self.grab_idx[i] ~= -1 then
                        if (p.keys_pressed & jump_mask) ~= 0 then
                            self.cooldown[i] = 30
                            self.grab_idx[i] = -1
                            objs.play_se(SFX_JUMP)
                            objs.player_enter_action(p, "reset_anim_state")
                            p.move_state = p.move_state & (~0x10000000)
                            p.ground_speed_q = (self.dir > 0) and (8 * 256) or (-8 * 256)
                            p:ground_to_air_speed()
                            p.angle = 0
                            p:set_state("airborne_spin_ball")
                            jumped_off = true
                        else
                            local car = self.cars[self.grab_idx[i] + 1]
                            local r0 = (-(903 + car.ang)) & 1023
                            p:set_anim("hanging_2")
                            p.angle = I.u8(r0 >> 2)
                            p.x_q = (wx + car.x1) * 256
                            p.y_q = (wy + car.y1) * 256
                            p.speed_x_q = 0
                            p.speed_y_q = 0
                            p.ground_speed_q = 0
                        end
                    end

                    if not jumped_off then
                        for j = 1, FERRIS_WHEEL_CAR_COUNT do
                            local car = self.cars[j]
                            local bwx = wx + car.x1
                            local bwy = wy + car.y1
                            if not objs.player_is_state(p, "ferris_wheel_hang") and cd == 0 then
                                if s2:collide_player(p, 0, 0, bwx, bwy) then
                                    objs.player_enter_action(p, "ferris_grab")
                                    self.grab_idx[i] = j - 1
                                end
                            end
                        end
                    end
                end
            end
        end

        -- Render & cull (FerrisWheel_DisplayCars)
        local any_visible = false
        local s1 = self.spr_spoke
        for i = 1, FERRIS_WHEEL_CAR_COUNT do
            local car = self.cars[i]
            local sx = (wx + car.x1) - cam.x
            local sy = (wy + car.y1) - cam.y
            if col.is_screen_pt_active_128(sx, sy) then
                s2:display(wx + car.x1, wy + car.y1)
                s1:display(wx + car.x0, wy + car.y0)
                any_visible = true
            end
        end

        if self.grab_idx[1] == -1 and self.grab_idx[2] == -1 and not any_visible then
            self:despawn(true)
            return
        end
    end,
}
