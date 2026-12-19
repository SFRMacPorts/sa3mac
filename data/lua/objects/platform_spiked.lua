-- Moving spiked platform (id "platform_spiked", vanilla id 109).
-- 1:1 GBA parity with platform_spiked.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_PUSHING = 0x00000040
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20

local function compute_initial_phase(kind, world_x, world_y, s0, s1, u2, u3)
    if u2 == 0 and u3 == 0 then
        return 0
    end
    local vertical, half_px, r1, r0
    if u3 < u2 then
        half_px = u2 * 4
        r1 = world_x
        r0 = world_x + s0 * 8
        vertical = false
    else
        half_px = u3 * 4
        r1 = world_y
        r0 = world_y + s1 * 8
        vertical = true
    end
    if half_px == 0 then
        return 0
    end
    local r2 = I.s16(I.div((r1 - (r0 + half_px)) * 16384, half_px))
    if r2 >= 0 then
        local i = 0
        while i < 256 and r2 > I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return 512 - i
        elseif kind == 1 then
            return vertical and i or (512 - i)
        elseif kind == 2 then
            return (not vertical) and i or (512 - i)
        else
            return i
        end
    else
        local i = 512
        while i < 768 and r2 < I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return i
        elseif kind == 1 then
            return (not vertical) and i or (1536 - i)
        elseif kind == 2 then
            return vertical and i or (1536 - i)
        elseif kind == 3 then
            return 1536 - i
        end
    end
    return 0
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        local s0 = I.s8(props.s0 or 0)
        local s1 = I.s8(props.s1 or 0)
        local u2 = I.u8(props.u2 or 0)
        local u3 = I.u8(props.u3 or 0)
        local u4 = I.u8(props.u4 or 0)

        self.origin_x = ix
        self.origin_y = iy
        self.q_top = (iy + s1 * 8) * 256
        self.q_half_h = (u3 * 4) * 256
        self.q_left = (ix + s0 * 8) * 256
        self.q_half_w = (u2 * 4) * 256
        self.q_mid_x = self.q_left + self.q_half_w
        self.q_mid_y = self.q_top + self.q_half_h

        self.phase = compute_initial_phase(0, ix, iy, s0, s1, u2, u3)
        self.theta = 0
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.speed_multiplier = OBJ.first_set_bit(u4, 6) + 1

        self.spr = self:add_sprite({
            anim = props.anim or "platform_spiked",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local q_x0 = self.q_x
        local q_y0 = self.q_y
        local timer = OBJ.get_stage_field("timer")

        if self.speed_multiplier > 0 then
            self.theta = (timer * self.speed_multiplier + self.phase) & 1023
        else
            self.theta = ((timer + (self.phase // 4)) & 0xFF) << 2
        end

        local prev_x = self.q_x
        local prev_y = self.q_y
        local sv = I.sin(self.theta)
        self.q_x = self.q_mid_x + I.asr(sv * self.q_half_w, 14)
        self.q_y = self.q_mid_y + I.asr(sv * self.q_half_h, 14)

        local dx = prev_x - self.q_x
        local dy = prev_y - self.q_y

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
                    p.x_q = p.x_q - dx
                    p.y_q = p.y_q + 512 - dy
                end

                local skip_hurt = (p.invincible_frames ~= 0) or (p.invulnerable_frames ~= 0)
                    or (not COL.is_player_interactive(p))
                    or (not spr:collide_hurt(p, 1, wx, wy) and not spr:collide_hurt(p, 2, wx, wy))

                if skip_hurt then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(res << 8)
                        local a = p.anim_state
                        if a == 92 or a == 93 then
                            if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                                p.y_q = p.y_q - 8192
                            else
                                p.y_q = p.y_q + 8192
                            end
                        end
                        if COL.player_crush_up(p) < 0 and COL.is_player_interactive(p) then
                            p:kill()
                        end
                    elseif (res & 0x20000) ~= 0 then
                        p.y_q = p.y_q + 256 + I.s16(res << 8)
                        p.speed_y_q = 0
                        if COL.player_crush_down(p) < 0 and COL.is_player_interactive(p) then
                            p:kill()
                        end
                    elseif (res & 0x40000) ~= 0 then
                        p.x_q = p.x_q + I.s16(res & 0xFF00)
                        if (p.keys & DPAD_LEFT) ~= 0 then
                            p.x_q = self.q_x + ((dx ~= 0) and 4608 or 4352) -- Q(18) / Q(17)
                            p.ground_speed_q = -dx
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        if COL.player_crush_left(p) < 0 and COL.is_player_interactive(p) then
                            p:kill()
                        end
                    elseif (res & 0x80000) ~= 0 then
                        p.x_q = p.x_q + I.s16(res & 0xFF00)
                        if (p.keys & DPAD_RIGHT) ~= 0 then
                            p.x_q = self.q_x - ((dx ~= 0) and 4608 or 4352) -- Q(18) / Q(17)
                            p.ground_speed_q = -dx
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        if COL.player_crush_right(p) < 0 and COL.is_player_interactive(p) then
                            p:kill()
                        end
                    end
                end
            end
        end

        local wx0 = I.i(q_x0)
        local wy0 = I.i(q_y0)
        if not COL.is_pt_or_screen_active(self.origin_x, self.origin_y, wx0 - sa3.camera.x, wy0 - sa3.camera.y) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr.x = wx
        spr.y = wy
        spr:update()
        spr.flip_h = true
        spr:display(wx, wy)
        spr.flip_h = false
        spr:display(wx, wy)
    end,
}
