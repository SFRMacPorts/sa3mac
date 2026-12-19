-- Chaos Angel cable gondola platform (id "gondola", vanilla id 120).
-- 1:1 GBA parity with gondola.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        local u4 = I.u8(props.u4 or 0)

        self.q_step_x = 512 -- Q(2)
        self.q_step_y = 128 -- Q(0.5)
        self.origin_x = ix
        self.origin_y = iy
        self.q_x = ix * 256
        self.q_y = iy * 256
        self.end_world_x = ix
        self.reserved46 = iy + 192 -- Q(0.75)
        self.reserved48 = 0
        self.moves_left = u4 & 1
        self.state = 0

        if self.moves_left ~= 0 then
            self.q_step_x = -self.q_step_x
            self.end_world_x = self.end_world_x - 768 -- Q(3)
        else
            self.end_world_x = self.end_world_x + 768
        end

        self.spr = self:add_sprite({
            anim = props.anim or "gondola",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q + self.q_step_x
                    -- Exact GBA parity: adds qStepX to Y as well (gondola.c:96).
                    p.y_q = p.y_q + 1024 + self.q_step_x
                end

                if COL.is_player_active(p) then
                    local mask = spr:collide_solid(p, 0, I.i(self.q_x), I.i(self.q_y))
                    if (mask & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16((mask & 0xFF) << 8)
                        p.speed_y_q = 0
                        if self.state == 0 then
                            self.state = 1
                        end
                    end
                end
            end
        end

        -- Gondola_UpdateMotion
        if self.state == 1 then
            self.q_x = self.q_x + self.q_step_x
            self.q_y = self.q_y + self.q_step_y
            OBJ.play_se_loop("se.gondola")

            local ix = I.i(self.q_x)
            if (self.moves_left == 0 and ix >= self.end_world_x) or (self.moves_left == 1 and ix <= self.end_world_x) then
                self.reserved48 = 120
                self.state = 2
                self.q_step_y = 0
                self.q_step_x = 0
                OBJ.stop_se("se.gondola")
            end
        elseif self.state == 3 then
            self.q_step_y = I.s16(self.q_step_y + 4)
            self.q_y = self.q_y + self.q_step_y
        end

        -- Gondola_UpdateDisplay
        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        if not COL.is_world_pt_active(wx, wy) then
            OBJ.stop_se("se.gondola")
            self:despawn(true)
            return
        end

        spr.variant = (self.state == 1) and 1 or 0
        spr.x = wx
        spr.y = wy
        spr:update()
        if COL.is_screen_pt_active_32(wx - sa3.camera.x, wy - sa3.camera.y) then
            spr:display(wx, wy)
        end
    end,
}
