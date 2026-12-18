-- Slow Chaos Angel terrain-tracking lift (id "slow_chaos_lift", vanilla id 084).
-- 1:1 GBA parity with slow_chaos_lift.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local COL = sa3.collision

local MOVE_FLAG_EXITING_ACT = 0x200

local function update_anim_or_destroy(self)
    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    self.x = wx
    self.y = wy

    local sx = wx - sa3.camera.x
    local sy = wy - sa3.camera.y
    if not COL.is_screen_pt_active_128(sx, sy) then
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil
        if p0 ~= nil then
            self.spr:detach_player(p0)
            self.spr2:detach_player(p0)
        end
        if p1 ~= nil then
            self.spr:detach_player(p1)
            self.spr2:detach_player(p1)
        end
        self:despawn(true)
        return
    end

    self.spr.x = wx
    self.spr.y = wy
    self.spr:update()
    self.spr:display(wx, wy)

    self.spr2.x = wx
    self.spr2.y = wy
    self.spr2:update()
    self.spr2:display(wx, wy)
end

local function update_idle(self)
    local spr = self.spr
    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            local res = spr:collide_solid(p, 1, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
                self.state = "dropping"
            end
        end
    end

    update_anim_or_destroy(self)
end

local function update_dropping(self)
    local spr = self.spr
    local off_y, angle = COL.terrain_scan_v(I.i(self.q_y), I.i(self.q_x), 0, 8)
    if off_y <= 0 then
        self.q_y = self.q_y + off_y * 256
        self.unk64 = (angle * 4) & 0xFFFF
        self.q_unk66 = 320 -- Q(1.25)
        self.q_unk68 = I.s16(I.asr(I.cos(self.unk64 & 1023) * self.q_unk66, 14))
        self.q_unk6a = I.s16(I.asr(I.sin(self.unk64 & 1023) * self.q_unk66, 14))
        self.q_x = self.q_x + self.q_unk68
        self.q_y = self.q_y + self.q_unk6a
        self.state = "tracking"
    else
        self.q_unk6a = self.q_unk66
        self.q_y = self.q_y + self.q_unk6a
        self.q_unk66 = I.s16(self.q_unk66 + 48) -- Q(0.1875)
    end

    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 0, 1 do
        local cond = false
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            if spr:is_player_standing(p) then
                if self.unk64 < 512 then
                    p.y_q = p.y_q + 2048 -- Q(8)
                end
                p.x_q = p.x_q + self.q_unk68
                p.y_q = p.y_q + self.q_unk6a

                if (p.move_state & MOVE_FLAG_EXITING_ACT) == 0 and COL.player_crush_up(p) < 0 then
                    p:kill()
                else
                    cond = true
                end
            end

            local res = spr:collide_solid(p, 1, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
                if not cond then
                    p.ground_speed_q = I.asr(p.ground_speed_q, 2)
                    p.speed_x_q = I.asr(p.speed_x_q, 2)
                    p.speed_y_q = I.asr(p.speed_y_q, 2)
                end
            end
        end
    end

    update_anim_or_destroy(self)
end

local function update_tracking(self)
    local spr = self.spr
    local dir = ((self.unk64 + 128) & 1023) >> 8
    local dist, angle

    if dir == 0 then
        dist, angle = COL.terrain_scan_v(I.i(self.q_y), I.i(self.q_x), 0, 8)
        self.q_y = self.q_y + dist * 256
    elseif dir == 1 then
        dist, angle = COL.terrain_scan_h(I.i(self.q_x), I.i(self.q_y), 0, -8)
        self.q_x = self.q_x - dist * 256
    elseif dir == 2 then
        dist, angle = COL.terrain_scan_v(I.i(self.q_y), I.i(self.q_x), 0, -8)
        self.q_y = self.q_y - dist * 256
    else
        dist, angle = COL.terrain_scan_h(I.i(self.q_x), I.i(self.q_y), 0, 8)
        self.q_x = self.q_x + dist * 256
    end

    self.unk64 = (angle * 4) & 0xFFFF
    self.q_unk66 = 320 -- Q(1.25)
    self.q_unk68 = I.s16(I.asr(I.cos(self.unk64 & 1023) * self.q_unk66, 14))
    self.q_unk6a = I.s16(I.asr(I.sin(self.unk64 & 1023) * self.q_unk66, 14))
    self.q_x = self.q_x + self.q_unk68
    self.q_y = self.q_y + self.q_unk6a

    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 0, 1 do
        local cond = false
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            if spr:is_player_standing(p) then
                p.y_q = p.y_q + 512 -- Q(2)
                p.x_q = p.x_q + self.q_unk68
                p.y_q = p.y_q + self.q_unk6a

                if COL.player_crush_up(p) < 0 then
                    p:kill()
                else
                    cond = true
                end
            end

            local res = spr:collide_solid(p, 1, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
                if not cond then
                    p.ground_speed_q = I.asr(p.ground_speed_q, 2)
                    p.speed_x_q = I.asr(p.speed_x_q, 2)
                    p.speed_y_q = I.asr(p.speed_y_q, 2)
                end
            end
        end
    end

    update_anim_or_destroy(self)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.unk64 = 0
        self.q_unk66 = 0x30
        self.q_unk68 = 0
        self.q_unk6a = 0
        self.state = "idle"

        local anim = props.anim or "slow_lift_7"
        local variant = props.variant or 0
        self.spr = self:add_sprite({
            anim = anim,
            variant = variant,
            priority = 1,
            oam_order = 24,
            auto_update = false,
        })
        self.spr2 = self:add_sprite({
            anim = anim,
            variant = variant,
            flip_h = true,
            priority = 1,
            oam_order = 24,
            auto_update = false,
        })
    end,

    on_update = function(self)
        if self.state == "idle" then
            update_idle(self)
        elseif self.state == "dropping" then
            update_dropping(self)
        else
            update_tracking(self)
        end
    end,
}
