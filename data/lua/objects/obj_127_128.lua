-- Interactables 127 and 128 (Twinkle Snow ice-slide start/end trigger zones).
-- 1:1 port of src/game/sa3/interactables/ice_slide_zone.c.

local SFX_PANDA_CART = 0x257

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
        self.s0 = p.s0 or 0
        self.s1 = p.s1 or 0
        self.u2 = p.u2 or 8
        self.u3 = p.u3 or 8
        self.is_exit = (p.kind == "128" or p.index == 128)
        self.slide_left = ((p.u4 or 0) & 0x1) ~= 0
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

        local objs = sa3.objects
        local col = sa3.collision
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        if not self.is_exit then
            -- Interactable 127: enter ice slide
            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_valid_role(p) and col.is_player_active(p) then
                    if not objs.player_is_state(p, "ice_slide_update") and (p.move_state & 0x4) == 0 then
                        local px = p.x_q
                        local py = p.y_q
                        if px > q_left and px < q_right and py > q_top and py < q_bottom then
                            if self.slide_left then
                                p:set_state("ice_slide_left")
                            else
                                p:set_state("ice_slide_right")
                            end
                        end
                    end
                end
            end
        else
            -- Interactable 128: exit ice slide
            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_active(p) then
                    if objs.player_is_state(p, "ice_slide_update") then
                        local px = p.x_q
                        local py = p.y_q
                        if px > q_left and px < q_right and py > q_top and py < q_bottom then
                            objs.player_reset_move_fx(p)
                            objs.player_stop_song(p, SFX_PANDA_CART)
                            objs.player_enter_action(p, "ice_slide_exit")
                        end
                    end
                end
            end
        end
    end,
}
