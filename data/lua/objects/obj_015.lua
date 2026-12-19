-- Interactable 015 (aerial landing-behavior / trick-state trigger volume).
-- 1:1 port of src/game/sa3/interactables/no_wall_zone.c.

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
        self.u2 = p.u2 or 0
        self.u3 = p.u3 or 0
        local u4 = p.u4 or 0
        self.char_state_high_bit = (u4 & 0x10) >> 4
        self.char_state_other = u4 & 0x03
    end,

    on_update = function(self)
        local wx = self.wx
        local wy = self.wy
        local col = sa3.collision
        if not col.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local I = sa3.int
        local right = wx + self.u2 * 8
        local bottom = wy + self.u3 * 8
        local is_single_pak = (sa3.mp and sa3.mp.mode() == "single_pak")
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            if not is_single_pak or i == 1 then
                local p = targets[i]
                if p and col.is_player_valid_role(p) and col.is_player_active(p)
                    and (p.move_state & 0x4) ~= 0 then -- MOVE_FLAG_IN_AIR
                    local px = I.i(p.x_q)
                    local py = I.i(p.y_q)
                    if wx <= px and right >= px and wy <= py and bottom >= py then
                        p.move_state = p.move_state | 0x00080000 -- MOVE_FLAG_NO_WALL_COLLISION
                        p.state_extra_bit = self.char_state_high_bit & 0x1
                        p.state_mode = self.char_state_other & 0x3
                    end
                end
            end
        end
    end,
}
