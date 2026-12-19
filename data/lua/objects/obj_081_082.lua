-- Interactables 081 and 082 (curved dip / ramp-edge running triggers).
-- 1:1 port of src/game/sa3/interactables/corkscrew_zone.c.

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
        if p.kind == "82" or p.index == 82 or p.variant == 82 then
            self.ia_type = 1
        else
            self.ia_type = 0
        end
        self.s0 = p.s0 or 0
        self.s1 = p.s1 or 0
        self.u2 = p.u2 or 8
        self.u3 = p.u3 or 8
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.inside = { false, false }
    end,

    on_update = function(self)
        local wx = self.wx
        local wy = self.wy
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local q_top = (wy + self.s1 * 8) * 256
        local q_bottom = q_top + (self.u3 * 8) * 256
        local q_left = (wx + self.s0 * 8) * 256
        local q_right = q_left + (self.u2 * 8) * 256

        if self.ia_type == 0 then
            q_right = q_right - (6 * 256)
        else
            q_left = q_left + (6 * 256)
        end

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                local px = p.x_q
                local py = p.y_q
                if px > q_left and px < q_right and py > q_top and py < q_bottom then
                    if not self.inside[i] then
                        local ms = p.move_state
                        if (ms & 0x4) == 0 then -- not MOVE_FLAG_IN_AIR
                            if (ms & 0x00800000) ~= 0 then -- MOVE_FLAG_TAG_ACTION_CHARGED
                                p:set_state("tag.hold_walk")
                            elseif (ms & 0x2) == 0 then -- not MOVE_FLAG_SPINNING
                                p:set_state("shared.ground")
                            else
                                p:set_state("shared.spin_roll")
                            end
                        end
                        self.inside[i] = true
                    end
                else
                    if self.inside[i] then
                        if (p.move_state & 0x4) == 0 then
                            local triggered = false
                            if self.ia_type == 0 then
                                if px > q_right then
                                    p.anchor_x_q = q_right
                                    p.anchor_y_q = q_bottom
                                    triggered = true
                                end
                            else
                                if px < q_left then
                                    p.anchor_x_q = q_left
                                    p.anchor_y_q = q_bottom
                                    triggered = true
                                end
                            end
                            if triggered then
                                sa3.objects.player_reset_move_fx(p)
                                sa3.objects.player_enter_action(p, "curved_dip_enter")
                            end
                        end
                    end
                    self.inside[i] = false
                end
            end
        end
    end,
}
