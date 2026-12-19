-- Interactable 135 (vertical barrel-spin trigger).
-- 1:1 port of src/game/sa3/interactables/bar_spin.c.

local SFX_BAR_SPIN = 0x262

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
        self.u2 = p.u2 or 0
        self.u3 = p.u3 or 0
    end,

    on_update = function(self)
        local wx = self.wx
        local wy = self.wy
        if not sa3.collision.is_world_pt_active(wx, wy) then
            sa3.objects.stop_se(SFX_BAR_SPIN)
            self:despawn(true)
            return
        end

        local top = wy + self.s1 * 8
        local bottom = top + self.u3 * 8
        local left = wx + self.s0 * 8
        local right = left + self.u2 * 8
        local middle_y = top + self.u3 * 4

        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and not objs.player_is_state(p, "mp_warp_item_wait")
                and not objs.player_is_state(p, "mp_teleport_wait")
                and col.is_player_interactive(p) then
                local px = I.i(p.x_q)
                local py = I.i(p.y_q)
                if px > left and px < right and py > top and py < bottom then
                    local skip = false
                    if py < middle_y then
                        if p.speed_y_q < 0 then
                            skip = true
                        end
                    else
                        if p.speed_y_q > 0 then
                            skip = true
                        end
                    end

                    if not skip and not objs.player_is_state(p, "barrel_spin_vertical_update") then
                        p.anchor_y_q = middle_y * 256
                        p.angle = (py < middle_y) and 0x80 or 0x00
                        p.idle_frames = 0
                        p.y_q = middle_y * 256
                        objs.player_enter_action(p, "barrel_spin_enter")
                    end
                end
            end
        end
    end,
}
