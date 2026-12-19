-- Water Cannon (Interactable 089, Ocean Base).
-- 1:1 port of src/game/sa3/interactables/water_cannon.c.

local SFX_WATER_CANNON = 0x255
local CANNON_HEIGHT = 48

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
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.timer1 = -1
        self.timer2 = -1

        self.spr = self:add_sprite({
            anim = "water_cannon",
            variant = 0,
            priority = 1,
            oam_order = 12,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr_splash = self:add_sprite({
            anim = "water_cannon_splash",
            variant = 0,
            priority = 1,
            oam_order = 12,
            auto_update = false,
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
            if p and not objs.player_is_state(p, "water_cannon_update")
                and not objs.player_is_state(p, "spin_launch_rise")
                and not objs.player_is_state(p, "spin_launch_rise_update") then
                if col.is_player_interactive(p) and spr:collide_player(p, 2, 0, wx, wy) then
                    p.anchor_x_q = wx * 256
                    p.anchor_y_q = wy * 256
                    p:set_state("water_cannon")
                    objs.player_reset_move_fx(p)

                    if self.timer1 == -1 then
                        self.timer1 = 62
                    elseif self.timer2 == -1 then
                        self.timer2 = 62
                    end
                elseif col.is_player_valid_role(p) and col.is_player_active(p) then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if res ~= 0 then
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

        spr:update()
        spr.flip_h = false
        spr:display(wx, wy)
        spr.flip_h = true
        spr:display(wx, wy)

        if self.timer1 > 0 then
            self.timer1 = self.timer1 - 1
            if self.timer1 == 0 then
                objs.play_se(SFX_WATER_CANNON)
                self.spr_splash:reset()
            end
        end

        if self.timer2 >= 0 then
            self.timer2 = self.timer2 - 1
        end

        if self.timer1 == 0 then
            local s2 = self.spr_splash
            s2:update()
            s2:display(wx, wy - CANNON_HEIGHT)
            if s2.anim_over then
                if self.timer2 > 0 then
                    self.timer1 = self.timer2
                    self.timer2 = -1
                else
                    self.timer1 = -1
                end
            end
        end
    end,
}
