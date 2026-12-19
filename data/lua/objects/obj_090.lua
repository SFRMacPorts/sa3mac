-- Interactable 090 (viscous / resistance damping volume).
-- 1:1 port of src/game/sa3/interactables/drag_zone.c.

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
        local qx = wx * 256
        local qy = wy * 256
        self.q_left = qx + (p.s0 or 0) * 256 * 8
        self.q_right = self.q_left + (p.u2 or 8) * 256 * 8
        self.q_top = qy + (p.s1 or 0) * 256 * 8
        self.q_bottom = self.q_top + (p.u3 or 8) * 256 * 8
    end,

    on_update = function(self)
        local I = sa3.int
        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        local active_mask = 0

        for i = 1, 2 do
            local p = targets[i]
            if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                local px = p.x_q
                local py = p.y_q
                if self.q_left < px and self.q_right > px and self.q_top < py and self.q_bottom > py then
                    -- FIXED_24_8_SCALE_INT(val, 0.96875) -> (val * 248) >> 8
                    p.ground_speed_q = I.asr(p.ground_speed_q * 248, 8)
                    p.speed_x_q = I.asr(p.speed_x_q * 248, 8)
                    p.speed_y_q = I.asr(p.speed_y_q * 248, 8)
                    active_mask = active_mask | i
                end
            end
        end

        if active_mask == 0 then
            if not sa3.collision.is_world_pt_active(self.wx, self.wy) then
                self:despawn(true)
                return
            end
        end
    end,
}
