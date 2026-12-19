-- Interactable 085 / 086 (forced slope-slide trigger volume).
-- 1:1 port of src/game/sa3/interactables/forced_slide_zone.c.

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
        local I = sa3.int
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        local u0 = p.u0 or 0
        local u1 = p.u1 or 0
        local u2 = p.u2 or 0
        local u3 = p.u3 or 0
        local u4 = p.u4 or 0
        -- forced_slide_zone.c stores left/top/right/bottom in s8 fields.
        self.left = I.s8(u0 * 8)
        self.top = I.s8(u1 * 8)
        self.right = I.s8((u2 + u0) * 8)
        self.bottom = I.s8((u3 + u1) * 8)
        self.face_right = (u4 & 0x1) ~= 0
        self.require_sliding = ((u4 >> 1) & 0x1) ~= 0
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local wx = self.wx
        local wy = self.wy
        local ia_l = wx + self.left
        local ia_t = wy + self.top
        local ia_r = wx + self.right
        local ia_b = wy + self.bottom

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_interactive(p) and (p.move_state & 0x4) == 0
                and not objs.player_is_state(p, "bungee_cord_update")
                and not objs.player_is_state(p, "mp_warp_item_wait")
                and not objs.player_is_state(p, "mp_teleport_wait") then
                local px = I.i(p.x_q)
                local py = I.i(p.y_q)
                local hw = p.half_width
                local hh = p.half_height
                local pl = px - hw
                local pt = py - hh
                local pr = px + hw
                local pb = py + hh

                local hit_x = (ia_l <= pl and ia_r >= pl) or (ia_l >= pl and pr >= ia_l)
                local hit_y = (ia_t <= pt and ia_b >= pt) or (ia_t >= pt and pb >= ia_t)
                if hit_x and hit_y then
                    local is_sliding = objs.player_is_state(p, "slope_slide_update")
                    if not self.require_sliding or is_sliding then
                        if self.face_right then
                            p.move_state = p.move_state & (~0x1) -- clear MOVE_FLAG_FACING_LEFT
                        else
                            p.move_state = p.move_state | 0x1 -- set MOVE_FLAG_FACING_LEFT
                        end
                        p.slide_zone_contact = 1
                        if not is_sliding then
                            p:set_state("slope_slide")
                        end
                    end
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end
    end,
}
