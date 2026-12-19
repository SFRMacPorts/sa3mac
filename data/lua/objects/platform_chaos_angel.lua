-- Chaos Angel shaking/falling stone platform (id "platform_chaos_angel", vanilla id 139).
-- 1:1 GBA parity with platform_chaos_angel.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local SHAKE_OFFSETS = {
    {  0,  0 },
    {  2,  1 },
    { -1,  2 },
    { -3, -2 },
    {  1,  1 },
    {  3,  0 },
    {  2, -3 },
    { -1, -1 },
}

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.world_x = ix
        self.world_y = iy
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.q_fall_speed = 0
        self.shake_step = 0
        self.shake_amplitude = 1

        self.spr = self:add_sprite({
            anim = props.anim or "fall_platform_ca",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local r9 = 0

        if OBJ.get_stage_field("stage_state") ~= 4 and (self.shake_step & 0x10) ~= 0 then
            local idx = self.shake_step & 7
            self.shake_step = ((self.shake_step + 1) & 0xF) | 0x10
            if (self.shake_step & 0xF) == 0 then
                self.shake_amplitude = (self.shake_amplitude + 6) & 0xFF
            end
            if self.shake_amplitude > 32 then
                self.shake_amplitude = 32
            end

            self.q_fall_speed = I.s16(self.q_fall_speed + (self.shake_amplitude // 4))

            local off = SHAKE_OFFSETS[idx + 1]
            local scale = self.shake_amplitude * 16
            local q_shake_x = I.s16(off[1] * scale)
            local q_shake_y = I.s16(off[2] * scale)

            r9 = I.s16(r9 + q_shake_y + self.q_fall_speed)
            self.q_x = self.world_x * 256 + q_shake_x
            self.q_y = self.q_y + r9
        end

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil
        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    local dist = COL.player_sensor(3, p)
                    if dist > 0 then
                        p.y_q = p.y_q + 1024 + r9
                    else
                        p.y_q = p.y_q + dist * 256
                    end
                end

                local res = spr:collide_solid(p, 0, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                    p.speed_y_q = 0
                    self.shake_step = self.shake_step | 0x10
                end
            end
        end

        self.x = wx
        self.y = wy

        if not COL.is_world_pt_active(wx, wy) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr.x = wx
        spr.y = wy
        spr:update()
        if COL.is_screen_pt_active_32(wx - sa3.camera.x, wy - sa3.camera.y) then
            spr:display(wx, wy)
        end
    end,
}
