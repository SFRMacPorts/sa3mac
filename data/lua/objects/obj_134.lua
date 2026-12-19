-- Interactable 134 (horizontal spinning barrel hang trigger).
-- 1:1 port of src/game/sa3/interactables/bar_slide.c.

local SFX_BAR_SLIDE = 0x25F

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
        self.dir = (p.u4 or 0) & 0x1
        self.side = { 0, 0 }
    end,

    on_update = function(self)
        local wx = self.wx
        local wy = self.wy
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local top = wy + self.s1 * 8
        local bottom = top + self.u3 * 8
        local left = wx + self.s0 * 8
        local right = left + self.u2 * 8
        local middle = top + self.u3 * 4 + 4

        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_valid_role(p) then
                if not col.is_player_active(p) then
                    objs.player_stop_song(p, SFX_BAR_SLIDE)
                elseif not objs.player_is_state(p, "mp_warp_item_wait")
                    and not objs.player_is_state(p, "mp_teleport_wait") then
                    local px = I.i(p.x_q)
                    local py = I.i(p.y_q)
                    if px > left and px < right and py > top and py < bottom then
                        if (middle - 4) <= py and (middle + 4) >= py then
                            if not objs.player_is_state(p, "barrel_hang_right_update")
                                and not objs.player_is_state(p, "barrel_hang_left_update") then
                                objs.player_reset_move_fx(p)
                                p.y_q = middle * 256
                                self.side[i] = 0
                                if self.dir == 0 then
                                    p.speed_x_q = -384 -- -Q(1.5)
                                    p:set_state("barrel_hang_left")
                                else
                                    p.speed_x_q = 384 -- +Q(1.5)
                                    p:set_state("barrel_hang_right")
                                end
                            end
                        else
                            local r0 = (middle > py) and 1 or 2
                            if self.side[i] ~= 0 and self.side[i] ~= r0 then
                                p.y_q = middle * 256
                                self.side[i] = 0
                                if self.dir ~= 0 then
                                    p.speed_x_q = 384
                                    p:set_state("barrel_hang_right")
                                else
                                    p.speed_x_q = -384
                                    p:set_state("barrel_hang_left")
                                end
                            else
                                self.side[i] = r0
                            end
                        end
                    else
                        self.side[i] = 0
                    end
                end
            end
        end
    end,
}
