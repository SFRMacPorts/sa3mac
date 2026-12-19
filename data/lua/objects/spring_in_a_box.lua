-- Spring-in-a-Box (SP 110).
-- 1:1 GBA parity port of src/game/sa3/interactables/spring_in_a_box.c.

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

-- Exact port of SpringInABox_CollidePlayer
local function collide_box(spr, wx, wy, p)
    local res = spr:collide_solid(p, 0, wx, wy)
    if (res & 0x10000) ~= 0 then
        p.y_q = p.y_q + q8_low(res + 1)
    elseif (res & 0x20000) ~= 0 then
        p.y_q = p.y_q + 256 + q8_low(res)
        p.speed_y_q = 0
    elseif (res & 0x40000) ~= 0 then
        p.x_q = p.x_q + q8_high(res)
        if p.speed_x_q < 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if (p.keys & 0x20) ~= 0 then
            p.x_q = p.x_q - 256
            p.move_state = p.move_state | 0x40
        end
    elseif (res & 0x80000) ~= 0 then
        p.x_q = p.x_q + q8_high(res)
        if p.speed_x_q > 0 then
            p.speed_x_q = 0
        end
        p.ground_speed_q = 0
        if (p.keys & 0x10) ~= 0 then
            p.x_q = p.x_q + 256
            p.move_state = p.move_state | 0x40
        end
    end
    return res
end

local function draw_box(self, wx, wy)
    local spr = self.sprite
    local ox, oy = 0, 0
    if self.shaking ~= 0 then
        local t = sa3.stage.timer
        ox = ((t & 2) ~= 0) and -1 or 1
        oy = ((t & 4) ~= 0) and -1 or 1
    end
    local dx = wx + ox
    local dy = wy + oy
    local sx = dx - sa3.camera.x
    local sy = dy - sa3.camera.y
    local vw = sa3.camera.view_width or 240
    local vh = sa3.camera.view_height or 160
    if sx < vw + 16 and sx > -16 and sy < vh + 30 and sy > 0 then
        spr:update()
        spr.flip_h = true
        spr:display(dx, dy)
        spr.flip_h = false
        spr:display(dx, dy)
    end
end

return {
    anim = "spring_in_a_box",
    sound = "se.spring_in_a_box",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        self.phase = 0 -- 0=closed/shaking (SpringInABox_TaskIdle), 1=popped (SpringInABox_TaskPop)
        self.shaking = 0
        self.timer = 0
        self.power_param = (props and props.u2) or 0

        self.sprite = self:add_sprite({
            anim = cfg.anim or "spring_in_a_box",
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
            local collided_bits = 0
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_active(p) then
                    local res = collide_box(spr, wx, wy, p)
                    if (res & 0x10000) ~= 0 then
                        collided_bits = 1 << i
                    end
                end
            end

            local stimer = sa3.stage.timer
            if self.shaking == 0 and (stimer % 64) == 0 then
                spr.variant = ((stimer & 0x40) ~= 0) and 2 or 0
                spr:reset()
            end

            if collided_bits ~= 0 and self.shaking == 0 then
                self.shaking = 1
                self.timer = 30
            end

            if self.shaking ~= 0 then
                self.timer = self.timer - 1
                if self.timer == 0 then
                    self.timer = 24
                    self.shaking = 0
                    spr.variant = (spr.variant == 0) and 1 or 3
                    spr:reset()
                    self.phase = 1
                    sa3.objects.play_se(cfg.sound or "se.spring_in_a_box")
                end
            end

            if not sa3.collision.is_pt_or_screen_active(wx, wy, wx - sa3.camera.x, wy - sa3.camera.y) then
                self:despawn(true)
                return
            end

            draw_box(self, wx, wy)
        else
            -- SpringInABox_TaskPop: active pop (variant 1 = spikes hurt, variant 3 = spring launch)
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.interactive then
                    local res = collide_box(spr, wx, wy, p)
                    if (res & 0x10000) ~= 0 then
                        if spr.variant == 1 then
                            p:hurt()
                        else
                            p.speed_y_q = -(6 * 256) - self.power_param * 32
                            p.launched_into_air = true
                            sa3.objects.player_enter_action(p, "spring_box_launch")
                        end
                    end
                end
            end

            self.timer = self.timer - 1
            if self.timer == 0 then
                local stimer = sa3.stage.timer
                spr.variant = ((stimer & 0x40) ~= 0) and 2 or 0
                spr:reset()
                self.phase = 0
            end

            if not sa3.collision.is_world_pt_active(wx, wy) then
                if p0 then spr:detach_player(p0) end
                if p1 then spr:detach_player(p1) end
                self:despawn(true)
                return
            end

            draw_box(self, wx, wy)
        end
    end,
}
