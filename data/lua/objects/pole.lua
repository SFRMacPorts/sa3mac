-- Pole (Interactable 094, Sunset Hill / Toy Kingdom).
-- 1:1 port of src/game/sa3/interactables/pole.c.

local CHAR_ANIM_POLE_SPIN = 133
local SFX_POLE_SLIDE = 0x122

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
        self.is_exit = (p.u4 or 0) > 0
        self.side = { 0, 0 }
    end,

    on_update = function(self)
        local wx = self.wx
        local wy = self.wy
        local top = wy + self.s1 * 8
        local bottom = top + self.u3 * 8
        local left = wx + self.s0 * 8
        local right = left + self.u2 * 8
        local middle = left + self.u2 * 4 + 4

        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision

        if not col.is_world_pt_active(wx, wy) then
            local p0 = sa3.player()
            if p0 and p0.anim_state ~= CHAR_ANIM_POLE_SPIN then
                objs.player_stop_song(p0, SFX_POLE_SLIDE)
            end
            self:despawn(true)
            return
        end

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_valid_role(p) then
                if not col.is_player_active(p) then
                    objs.player_stop_song(p, SFX_POLE_SLIDE)
                else
                    local px = I.i(p.x_q)
                    local py = I.i(p.y_q)
                    if px > left and px < right and py > top and py < bottom then
                        if self.is_exit then
                            if p.anim_state == CHAR_ANIM_POLE_SPIN then
                                objs.player_stop_song(p, SFX_POLE_SLIDE)
                                p:set_state("spin_launch_rise_update")
                                p:run_state()
                                p.x_q = middle * 256
                                self.side[i] = 0
                            end
                        elseif (middle - 4) <= px and (middle + 4) >= px then
                            if p.anim_state ~= CHAR_ANIM_POLE_SPIN then
                                objs.player_reset_move_fx(p)
                                p:set_state("pole_slide")
                                p.x_q = middle * 256
                                self.side[i] = 0
                            end
                        else
                            local r2 = (middle > px) and 1 or 2
                            if self.side[i] ~= 0 and self.side[i] ~= r2 then
                                objs.player_reset_move_fx(p)
                                p:set_state("pole_slide")
                                p.x_q = middle * 256
                                self.side[i] = 0
                            else
                                self.side[i] = r2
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
