-- Accordion Spring (SP 091).
-- 1:1 GBA parity port of src/game/sa3/interactables/accordion_spring.c.

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

-- Exact port of AccordionSpring_CollidePlayer
local function collide_accordion(spr, wx, wy, p)
    local res = spr:collide_solid(p, 0, wx, wy)
    if (res & 0x10000) ~= 0 then
        p.y_q = p.y_q + q8_low(res)
        p.speed_y_q = 0
        return true
    elseif (res & 0xC0000) ~= 0 then
        p.x_q = p.x_q + q8_high(res)
        p.speed_x_q = 0
        p.ground_speed_q = 0
        if (res & 0x40000) ~= 0 and (p.keys & 0x20) ~= 0 then
            p.x_q = p.x_q - 256
            p.move_state = p.move_state | 0x40
        elseif (res & 0x80000) ~= 0 and (p.keys & 0x10) ~= 0 then
            p.x_q = p.x_q + 256
            p.move_state = p.move_state | 0x40
        end
    end
    return false
end

return {
    anim = "accordion_spring_2",
    anim_zone6 = "accordion_spring_6",
    sound = "se.accordion_spring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local zone = sa3.stage and sa3.stage.zone or 0
        local act = sa3.stage and sa3.stage.act or 0
        local anim_name = (zone == 5 and act ~= 9) and (cfg.anim_zone6 or "accordion_spring_6")
            or (cfg.anim or "accordion_spring_2")

        self.phase = 0 -- 0=idle, 1=compressing (AccordionSpring_TaskCompress), 2=rebounding (AccordionSpring_TaskRelease)
        self.timer = 0
        self.rider_bits = 0

        self.sprite = self:add_sprite({
            anim = anim_name,
            variant = 0,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        if self.phase == 0 then
            local r6 = 0
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_active(p) then
                    if collide_accordion(spr, wx, wy, p) then
                        r6 = r6 | (1 << i)
                    end
                end
            end
            if r6 ~= 0 then
                self.timer = 0
                self.rider_bits = r6
                spr.variant = 1
                spr:reset()
                self.phase = 1
            end
        elseif self.phase == 1 then
            local jump_btn = sa3.stage.jump_button
            local sl = 0
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p then
                    if not sa3.collision.is_player_active(p) then
                        self.rider_bits = self.rider_bits & ~(1 << i)
                    elseif (self.rider_bits & (1 << i)) ~= 0 then
                        if (p.keys_pressed & jump_btn) ~= 0 then
                            sl = sl | (1 << i)
                        else
                            p.y_q = p.y_q + 8 * 256
                            if not collide_accordion(spr, wx, wy, p) then
                                p.y_q = p.y_q - 8 * 256
                                spr:detach_player(p)
                            end
                        end
                    elseif collide_accordion(spr, wx, wy, p) then
                        self.rider_bits = self.rider_bits | (1 << i)
                    end
                end
            end

            self.timer = self.timer + 1
            if self.timer == 24 or sl ~= 0 then
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                        if collide_accordion(spr, wx, wy, p) then
                            if (self.rider_bits & (1 << i)) ~= 0 then
                                if sl ~= 0 then
                                    p.speed_y_q = -(4 * 256) - self.timer * 112
                                else
                                    p.speed_y_q = -(4 * 256)
                                end
                                sa3.objects.player_enter_action(p, "spring_box_launch")
                            else
                                p.speed_y_q = 0
                            end
                        else
                            self.rider_bits = self.rider_bits & ((i ~= 0) and 2 or 1)
                        end
                        sa3.objects.player_play_song(p, cfg.sound or "se.accordion_spring")
                    end
                end
                self.timer = 0
                spr.variant = 2
                spr:reset()
                self.phase = 2
            end
        else
            -- AccordionSpring_TaskRelease
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_valid_role(p)
                    and sa3.collision.is_player_active(p)
                    and collide_accordion(spr, wx, wy, p)
                then
                    p.speed_y_q = -(4 * 256)
                    sa3.objects.player_enter_action(p, "spring_box_launch")
                end
            end

            self.timer = self.timer + 1
            if self.timer == 20 then
                spr.variant = 0
                spr:reset()
                self.phase = 0
            end
        end

        -- AccordionSpring_UpdateSprite
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        spr:update()
        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        local vw = sa3.camera.view_width or 240
        local vh = sa3.camera.view_height or 160
        if sx >= -16 and sx < vw + 16 and sy >= 0 and sy < vh + 20 then
            spr:display(wx, wy)
        end
    end,
}
