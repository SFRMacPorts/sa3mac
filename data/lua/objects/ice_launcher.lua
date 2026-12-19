-- Ice Launcher (Interactable 124, Twinkle Snow).
-- 1:1 port of src/game/sa3/interactables/ice_launcher.c.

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
        self.dir = (p.u4 or 0) & 0x3
        self.timer = 0

        self.spr = self:add_sprite({
            anim = "ice_launcher",
            variant = (self.dir == 0) and 0 or 2,
            flip_h = (self.dir == 1),
            priority = 1,
            oam_order = 12,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local spr = self.spr
        local wx = self.wx
        local wy = self.wy
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p then
                local handled = false
                if col.is_player_interactive(p) then
                    if objs.player_is_state(p, "ice_launcher_update")
                        or objs.player_is_state(p, "ice_launcher_flight") then
                        handled = true
                    elseif spr:collide_player(p, 1, 0, wx, wy) then
                        self.timer = 30
                        p.anchor_x_q = (wx * 256) | self.dir
                        p.anchor_y_q = wy * 256
                        p:set_state("ice_launcher")
                        objs.player_reset_move_fx(p)
                        handled = true
                    end
                end

                if not handled and col.is_player_valid_role(p) and col.is_player_active(p) then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if res ~= 0 and objs.player_is_state(p, "ice_launcher_frozen_fall") then
                        p.anchor_x_q = (wx * 256) | self.dir
                        p.anchor_y_q = wy * 256
                        p:set_state("ice_launcher")
                    else
                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        elseif (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                            if (p.move_state & 0x00010000) ~= 0 then
                                p.y_q = p.y_q - 256
                            else
                                p.y_q = p.y_q + 256
                            end
                            p.speed_y_q = 0
                            p.ground_speed_q = 0
                        end

                        if (res & 0xC0000) ~= 0 then
                            p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                            p.speed_x_q = 0
                            p.ground_speed_q = 0
                        end
                    end
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        if self.timer > 0 then
            self.timer = self.timer - 1
            spr.variant = (self.dir == 0) and 1 or 3
        else
            spr.variant = (self.dir ~= 0) and 2 or 0
        end

        if self.dir == 0 then
            spr.flip_h = true
            spr:display(wx, wy)
            spr.flip_h = false
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
