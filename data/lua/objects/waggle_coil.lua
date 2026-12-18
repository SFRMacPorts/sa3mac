-- Waggle Coil (Interactable 093, Sunset Hill).
-- 1:1 port of src/game/sa3/interactables/waggle_coil.c.

local SFX_WAGGLE_COIL = 0x250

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
        self.dir_mode = (p.u4 or 0) & 0x3

        self.spr = self:add_sprite({
            anim = "waggle_coil",
            variant = 0,
            priority = 1,
            oam_order = 24,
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
            if p and not spr:is_player_standing(p) and col.is_player_interactive(p) then
                local hit = spr:collide_rect(p, 0, 0, 0, wx, wy)
                if hit ~= 0 then
                    objs.player_reset_move_fx(p)

                    local face_left
                    if self.dir_mode ~= 0 then
                        face_left = (self.dir_mode ~= 1)
                    elseif (hit & 0xC0000) ~= 0 then
                        face_left = (hit & 0x40000) ~= 0
                    else
                        local px = I.i(p.x_q)
                        if px ~= wx then
                            face_left = (px < wx)
                        else
                            face_left = (p.move_state & 0x1) ~= 0
                        end
                    end

                    if not face_left then
                        spr.flip_h = true
                        p.move_state = p.move_state & (~0x1)
                    else
                        spr.flip_h = false
                        p.move_state = p.move_state | 0x1
                    end

                    spr:attach_player(p)
                    p.x_q = wx * 256
                    p.y_q = wy * 256
                    spr.variant = 1

                    objs.play_se(SFX_WAGGLE_COIL)
                    p:set_state("waggle_coil")
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local ended = spr:update()
        if ended and spr.variant == 1 then
            spr.variant = 0
        end
        spr:display(wx, wy)
    end,
}
