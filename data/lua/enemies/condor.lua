-- Condor (id "condor") — flying bird badnik that swoops down and drops a bomb.
-- Ported from src/game/sa3/enemies/condor.c.

local function detect_target(self)
    local range_x = self.def.detect_range_x or 100
    local range_y = self.def.detect_range_y or 100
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
        if in_cone then
            local wx, wy = sa3.int.i(self.qx), sa3.int.i(self.qy)
            local px, py = sa3.int.i(p.x_q), sa3.int.i(p.y_q)
            if math.abs(wx - px) < range_x and math.abs((wy + 26) - py) < range_y and wy < (py - 26) then
                return p.x_q, p.y_q - 26 * 256
            end
        end
    end
    return nil, nil
end

local function spawn_condor_bomb(self)
    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "condor_proj",
        qx = self.qx,
        qy = self.qy,
        vx = 0,
        vy = self.def.projectile_speed_y or 2.0,
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        on_hit = function(proj, p)
            if not proj.exploding then
                proj:set_anim("condor_proj_explosion", 0, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.exploding = true
            end
            return false
        end,
        on_update = function(proj)
            if proj.exploding then
                if proj.anim_ended then
                    proj:destroy()
                end
                return
            end
            local res = proj:probe_floor(0, 0, 1)
            if res < 0 then
                proj:set_anim("condor_proj_explosion", 0, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.exploding = true
            end
        end,
    })
end

return {
    anim = "condor",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,
    detect_range_x = 100,
    detect_range_y = 100,
    projectile_anim = "condor_proj",
    projectile_speed_y = 2.0,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.dropped = false
        self.swoop_step = 0
        self.origin_qx = self.qx
        self.origin_qy = self.qy
        self.target_qx = self.qx
        self.target_qy = self.qy
        self.state = "patrol"
    end,

    on_update = function(self)
        if self.state == "patrol" then
            if not self.stage_paused then
                local q_step = math.floor((self.def.speed or 1.0) * 256 + 0.5)
                if self.flip_x then
                    if self.qx <= self.q_right then
                        local nx = self.qx + q_step
                        self.qx = (nx > self.q_right) and self.q_right or nx
                    end
                else
                    if self.qx >= self.q_left then
                        local nx = self.qx - q_step
                        self.qx = (nx < self.q_left) and self.q_left or nx
                    end
                end
            end

            self:update_sprite()

            local tx, ty = detect_target(self)
            if tx ~= nil and not self.dropped then
                self:set_anim("condor", 2, false)
                self.origin_qx = self.qx
                self.origin_qy = self.qy
                self.target_qx = tx
                self.target_qy = ty
                self.swoop_step = 0
                self.state = "swoop"
            elseif self.qx <= self.q_left or self.qx >= self.q_right then
                self:set_anim("condor", 1, false)
                self.state = "turn"
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if ended then
                self:set_anim("condor", 0, false)
                self.flip_x = not self.flip_x
                self.dropped = false
                self.state = "patrol"
            end

        elseif self.state == "swoop" then
            self:update_sprite()
            if not self.stage_paused then
                local step_i = (self.swoop_step >> 6)
                self.qy = self.origin_qy + sa3.int.asr(self.target_qy - self.origin_qy, 6) * step_i
                self.qx = self.origin_qx + sa3.int.asr(self.target_qx - self.origin_qx, 6) * step_i
                self.swoop_step = self.swoop_step + 0x80
                if (self.swoop_step >> 6) >= 64 then
                    self:set_anim("condor", 3, false)
                    self.dropped = true
                    self.state = "drop"
                end
            end

        elseif self.state == "drop" then
            local ended = self:update_sprite()
            if ended then
                if self.qy > self.qspawn_y then
                    self:set_anim("condor", 4, false)
                    spawn_condor_bomb(self)
                    if self.qx < self.q_left then
                        self.origin_qx = self.q_left
                    elseif self.qx > self.q_right then
                        self.origin_qx = self.q_right
                    else
                        self.origin_qx = self.target_qx
                    end
                    self.state = "climb"
                else
                    self:set_anim("condor", 0, false)
                    self.state = "patrol"
                end
            end

        elseif self.state == "climb" then
            if not self.stage_paused then
                local step_i = (self.swoop_step >> 6)
                self.qy = self.origin_qy + sa3.int.asr(self.target_qy - self.origin_qy, 6) * step_i
                self.qx = self.origin_qx + sa3.int.asr(self.target_qx - self.origin_qx, 6) * step_i
                self.swoop_step = (self.swoop_step - 0x80) & 0xFFFF
                if (self.swoop_step >> 6) >= 64 then
                    self.swoop_step = 0
                    self:set_anim("condor", 5, false)
                    self:update_sprite()
                    self.state = "drop"
                    return
                end
            end
            self:update_sprite()
        end
    end,
}
