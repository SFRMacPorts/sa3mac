-- Buoyant underwater rising square platform (id "platform_square", vanilla id 107).
-- 1:1 GBA parity with platform_square.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local COL = sa3.collision

local MOVE_FLAG_PUSHING = 0x40
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20
local ACT_SLOT_BONUS_ENEMIES = 9

local function resolve_player(self, p, bit_idx)
    if p == nil or not COL.is_player_active(p) then
        return 0
    end

    local spr = self.spr
    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    local sb = 0

    if spr:is_player_standing(p) then
        p.y_q = p.y_q + self.q_vy
    end

    local res = spr:collide_solid(p, 1, wx, wy)
    if (res & 0x10000) ~= 0 then
        p.y_q = ((p.y_q + I.s16((res + 1) << 8)) & ~0xFF) - 1
        sb = sb | (1 << bit_idx)
    elseif (res & 0x20000) ~= 0 then
        p.y_q = p.y_q + 256 + I.s16(res << 8)
        p.speed_y_q = 0
    elseif (res & 0x40000) ~= 0 then
        p.x_q = p.x_q + I.s16(res & 0xFF00)
        if p.speed_x_q < 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if (p.keys & DPAD_LEFT) ~= 0 then
            p.x_q = p.x_q - 256
            p.move_state = p.move_state | MOVE_FLAG_PUSHING
        end
    elseif (res & 0x80000) ~= 0 then
        p.x_q = p.x_q + I.s16(res & 0xFF00)
        if p.speed_x_q > 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if (p.keys & DPAD_RIGHT) ~= 0 then
            p.x_q = p.x_q + 256
            p.move_state = p.move_state | MOVE_FLAG_PUSHING
        end
    end

    return sb
end

local function draw_sprite(self)
    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    self.x = wx
    self.y = wy
    self.spr.x = wx
    self.spr.y = wy
    self.spr:update()
    self.spr:display(wx, wy)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.q_vy = 0
        self.rider_bits = 0
        self.state = "idle"

        local act = sa3.stage.act or 0
        local anim = props.anim or ((act == ACT_SLOT_BONUS_ENEMIES) and "platform_bonus" or "platform_ts")
        self.spr = self:add_sprite({
            anim = anim,
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        if self.state == "idle" then
            local wx = I.i(self.q_x)
            local wy = I.i(self.q_y)
            local bits = resolve_player(self, p0, 0) | resolve_player(self, p1, 1)
            if bits ~= 0 then
                self.state = "rising"
            end

            if not COL.is_pt_or_screen_active(wx, wy, wx - sa3.camera.x, wy - sa3.camera.y) then
                self:despawn(true)
                return
            end
            self.rider_bits = bits
            draw_sprite(self)

        elseif self.state == "rising" then
            self.q_y = self.q_y - 384 -- Q(1.5)
            local wx = I.i(self.q_x)
            local wy = I.i(self.q_y)
            local bits = resolve_player(self, p0, 0) | resolve_player(self, p1, 1)

            if not COL.is_in_water(wx, wy - 16) then
                self.q_vy = -128 -- -Q(0.5)
                self.state = "bobbing"
            end

            if not COL.is_pt_or_screen_active(wx, wy, wx - sa3.camera.x, wy - sa3.camera.y) then
                self:despawn(true)
                return
            end
            self.rider_bits = bits
            draw_sprite(self)

        else
            local wx = I.i(self.q_x)
            local wy = I.i(self.q_y)
            if not COL.is_in_water(wx, wy - 16) then
                self.q_vy = I.s16(self.q_vy + 8)
            else
                self.q_vy = I.s16(self.q_vy - 8)
            end
            self.q_y = self.q_y + self.q_vy

            local bits = resolve_player(self, p0, 0) | resolve_player(self, p1, 1)
            if not COL.is_world_pt_active(wx, wy) then
                if p0 ~= nil then self.spr:detach_player(p0) end
                if p1 ~= nil then self.spr:detach_player(p1) end
                self:despawn(true)
                return
            end
            self.rider_bits = bits
            draw_sprite(self)
        end
    end,
}
