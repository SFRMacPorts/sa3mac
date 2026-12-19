-- Air Bubbles (Interactable 105, Ocean Base).
-- 1:1 port of src/game/sa3/interactables/air_bubbles.c (emitter + rising bubbles).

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
        self.is_bubble = (p.is_bubble == true)

        if self.is_bubble then
            self.qx = self.wx * 256
            self.qy = self.wy * 256
            self.grow_timer = 0
            self.spr = self:add_sprite({
                anim = "air_bubbles",
                variant = p.variant or 1,
                priority = 1,
                oam_order = 12,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        else
            self.spr = self:add_sprite({
                anim = "air_bubbles",
                variant = 1,
                priority = 1,
                oam_order = 12,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        end
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local cam = sa3.camera
        local timer = objs.get_stage_field("timer")

        if self.is_bubble then
            local spr = self.spr
            local wx = I.i(self.qx)
            local wy = I.i(self.qy)

            if spr.variant ~= 1 then
                if not col.is_in_water(wx, wy - 8) then
                    self:despawn(false)
                    return
                end

                local p = sa3.player()
                local collected = false
                if p and col.is_player_interactive(p) and (p.move_state & 0x4) ~= 0 then
                    if spr:collide_rect(p, 0, 0, 0, wx, wy) ~= 0 then
                        collected = true
                        objs.player_enter_action(p, "restore_air_bubble")
                    end
                end

                if collected then
                    self:despawn(false)
                    return
                end

                if self.grow_timer < 5 then
                    self.grow_timer = self.grow_timer + 1
                    if self.grow_timer == 5 then
                        spr.variant = 0
                    end
                end

                if objs.get_stage_field("stage_state") ~= 4 then
                    local time_val = I.s8(timer * 3)
                    self.qy = (self.qy - 176) - time_val -- Q(0.6875) = 176
                    self.qx = self.qx + objs.sin((timer * 27) & 1023)
                end
            else
                if not col.is_in_water(wx, wy) then
                    self:despawn(false)
                    return
                end

                if objs.get_stage_field("stage_state") ~= 4 then
                    local time_val = I.s8(timer * 7)
                    self.qy = (self.qy - 176) - time_val
                    self.qx = self.qx + objs.sin((timer * 57) & 1023)
                end
            end

            wx = I.i(self.qx)
            wy = I.i(self.qy)
            if not col.is_pt_or_screen_active(wx, wy, wx - cam.x, wy - cam.y) then
                self:despawn(false)
                return
            end

            spr:update()
            spr:display(wx, wy)
            return
        end

        -- Emitter task (AirBubbles_TaskEmit)
        local wx = self.wx
        local wy = self.wy
        if not col.is_pt_or_screen_active(wx, wy, wx - cam.x, wy - cam.y) then
            self:despawn(true)
            return
        end

        local near = false
        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p then
                local px = I.i(p.x_q)
                if (px - 40) < wx and (px + 40) > wx then
                    near = true
                end
            end
        end

        if (timer % 256) == 0 and near then
            objs.spawn("air_bubbles", wx, wy, { is_bubble = true, variant = 2 })
        elseif (timer % 128) == 0 then
            objs.spawn("air_bubbles", wx, wy, { is_bubble = true, variant = 1 })
        end

        -- Draw 8 oscillating base bubbles (AirBubbles_DrawBubbleStream)
        local timer7 = (timer * 7) & 1023
        local timer21 = (timer * 21) & 1023
        local spr = self.spr
        spr:update()
        local j = 0
        local k = 0
        for _ = 0, 7 do
            local dx = I.asr(I.sin((timer7 + j) & 1023), 11)
            local dy = I.s16(I.asr(I.cos((timer21 + k) & 1023) * 5, 14))
            spr:display(wx + dx, wy + dy)
            j = j + 0x80
            k = k + 0x138
        end
    end,
}
