-- Buzzer (id "buzzer") — flying wasp badnik that aims and fires a stinger projectile.
-- Ported from src/game/sa3/enemies/buzzer.c (Step 4B-2a).

local function detect_target(self)
    local range = self.def.detect_range or 100
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local dir = self:angle_to(p.x, p.y)
        local in_cone = false
        if self.flip_x then
            in_cone = ((dir - 1) & 0xFFFF) <= 254
        else
            in_cone = ((dir - 257) & 0xFFFF) <= 254
        end
        if in_cone and math.abs(sa3.int.i(self.qx) - sa3.int.i(p.x_q)) < range and math.abs(sa3.int.i(self.qy) - sa3.int.i(p.y_q)) < range then
            return dir
        end
    end
    return nil
end

return {
    anim = "buzzer",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,                  -- patrol px/frame
    detect_range = 100,           -- x/y detection box half-size in px
    aim_frames = 34,              -- frames before firing (++aimTimer > 33)
    projectile_anim = "buzzer_proj",
    projectile_speed = 2.0,       -- px/frame

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.has_fired = false
        self.aim_timer = 0
        self.aim_angle = 0
        self.state = "patrol"
    end,

    on_update = function(self)
        if self.state == "patrol" then
            self:update_sprite()

            if not self.stage_paused then
                local q_step = math.floor((self.def.speed or 1.0) * 256 + 0.5)
                if self.flip_x then
                    if self.qx < self.q_right then
                        local nx = self.qx + q_step
                        self.qx = (nx > self.q_right) and self.q_right or nx
                    end
                else
                    if self.qx >= self.q_left then
                        local nx = self.qx - q_step
                        self.qx = (nx < self.q_left) and self.q_left or nx
                    end
                end

                if not self.has_fired then
                    local dir = detect_target(self)
                    if dir ~= nil then
                        self.aim_angle = dir
                        self:set_anim("buzzer", 2, false)
                        self.state = "aim"
                        return
                    end
                end
            end

            if (self.qx <= self.q_left and not self.flip_x) or (self.qx >= self.q_right and self.flip_x) then
                self:set_anim("buzzer", 1, true)
                self.state = "turn"
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if not self.stage_paused and ended then
                self:set_anim("buzzer", 0, true)
                self.flip_x = not self.flip_x
                self.has_fired = false
                self.state = "patrol"
            end

        elseif self.state == "aim" then
            self:update_sprite()
            if not self.stage_paused then
                self.aim_timer = self.aim_timer + 1
                if self.aim_timer >= (self.def.aim_frames or 34) then
                    self:set_anim("buzzer", 0, false)
                    self.has_fired = true
                    local dx = self.flip_x and 10 or -10
                    sa3.projectiles.spawn({
                        anim = self.def.projectile_anim or "buzzer_proj",
                        qx = self.qx + dx * 256,
                        qy = self.qy + 14 * 256,
                        angle = self.aim_angle,
                        speed = self.def.projectile_speed or 2.0,
                        oam_order = 19,
                        priority = 1,
                        hurt_players = true,
                        destroy_on_hit = false,
                        destroy_offscreen = true,
                    })
                    self.aim_timer = 0
                    self.state = "patrol"
                end
            end
        end
    end,
}
