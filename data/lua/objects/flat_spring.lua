-- Flat Spring / One-Way Spring Bumper (SP 065).
-- 1:1 GBA parity port of src/game/sa3/interactables/flat_spring.c.

-- kFlatSpringSpriteFlags[4] from flat_spring.c: priority 1 + direction flip.
local FLIP_TABLE = {
    [0] = { false, false }, -- 0x1000
    [1] = { false, false }, -- 0x1000
    [2] = { true,  false }, -- 0x1400 (X_FLIP)
    [3] = { false, true  }, -- 0x1800 (Y_FLIP)
}

return {
    anim = "flat_spring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local kind = ((props and props.u4) or (props and props.kind) or 0) & 3
        local flips = FLIP_TABLE[kind] or FLIP_TABLE[0]

        self.kind = kind
        self.not_touching = 0

        self.sprite = self:add_sprite({
            anim = cfg.anim or "flat_spring",
            variant = ((kind & 1) == 0) and 0 or 4,
            flip_h = flips[1],
            flip_v = flips[2],
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local kind = self.kind
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        self.not_touching = 1

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p and sa3.collision.is_player_active(p) and spr:collide_player(p, 0, 0, wx, wy) then
                self.not_touching = 0
                if kind == 0 then
                    if p.ground_speed_q <= 0 or p.speed_x_q <= 0 then
                        p.ground_speed_q = 4 * 256
                        p.speed_x_q = 4 * 256
                        spr.variant = 3
                    elseif sa3.int.i(p.x_q) < wx then
                        spr.variant = 1
                    end
                elseif kind == 1 then
                    if p.speed_y_q >= 0 then
                        p.speed_y_q = -4 * 256
                        spr.variant = 7
                    elseif sa3.int.i(p.y_q) < wy then
                        spr.variant = 5
                    end
                elseif kind == 2 then
                    if p.ground_speed_q >= 0 or p.speed_x_q >= 0 then
                        p.ground_speed_q = -4 * 256
                        p.speed_x_q = -4 * 256
                        spr.variant = 3
                    elseif sa3.int.i(p.x_q) > wx then
                        spr.variant = 1
                    end
                elseif kind == 3 then
                    if p.speed_y_q <= 0 then
                        p.speed_y_q = 4 * 256
                        spr.variant = 7
                    elseif sa3.int.i(p.y_q) > wy then
                        spr.variant = 5
                    end
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local ended = spr:update()
        spr:display(wx, wy)

        if ended then
            local v = spr.variant
            if self.not_touching ~= 0 then
                if v == 1 then
                    spr.variant = 2
                    return
                elseif v == 5 then
                    spr.variant = 6
                    return
                end
            end
            if v == 2 or v == 3 then
                spr.variant = 0
            elseif v == 6 or v == 7 then
                spr.variant = 4
            end
        end
    end,
}
