-- Toy Balloon (Interactables 129 & 130, Toy Kingdom).
-- 1:1 port of src/game/sa3/interactables/toy_balloon.c.

local SFX_MINECART_DESTROYED = 0x258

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
        local u4 = p.u4 or 0
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.color_variant = (u4 >> 6) & 0x3
        self.destruct_delay = 0
        self.popped = false

        self.spr = self:add_sprite({
            anim = "toy_balloon",
            variant = self.color_variant,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local objs = sa3.objects
        local col = sa3.collision
        local spr = self.spr
        local wx = self.wx
        local wy = self.wy
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_active(p) and not self.popped then
                if spr:collide_player(p, 0, 0, wx, wy) then
                    if p.speed_x_q > 640 then -- Q(2.5)
                        p:set_state("spring_launch_up")
                    else
                        p:set_state("spring_launch")
                    end
                    p.unk_a4 = 0
                    spr.anim = "toy_balloon_popped"
                    spr.variant = self.color_variant
                    self.popped = true
                    self.destruct_delay = -10
                    objs.play_se(SFX_MINECART_DESTROYED)
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        if self.destruct_delay < 0 then
            self.destruct_delay = self.destruct_delay + 1
            if self.destruct_delay == 0 then
                self:despawn(true)
                return
            end
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
