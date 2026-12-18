-- Jousun (id "jousun") — hovering badnik that locks on and swoops when level with a player.
-- Ported from src/game/sa3/enemies/jousun.c.
-- Supports both jousun_right (default) and jousun_left (flip_x = true).

local function detect_target(self)
    local players = sa3.players.list(true)
    local wide = ((sa3.camera and sa3.camera.view_width) or 240) > 240
    for i = 1, #players do
        local p = players[i]
        local pqx, pqy = p.x_q, p.y_q
        if math.abs(pqy - self.qy) <= 512 and (not wide or math.abs(pqx - self.qx) <= (368 * 256)) then -- Q(2)
            if self.flip_x then
                if pqx <= self.qx then
                    return pqx, pqy
                end
            else
                if pqx >= self.qx then
                    return pqx, pqy
                end
            end
        end
    end
    return nil, nil
end

return {
    anim = "jousun",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    hover_amp = 32,
    swoop_dist = 60,
    swoop_speed_x = 4.0,
    swoop_speed_y = 4.0,
    return_speed = 1.0,

    on_spawn = function(self, data)
        if data and data.map_id == 10 then
            self.flip_x = false
        elseif data and (data.facing_left or data.map_id == 11) then
            self.flip_x = true
        end
        self.hover_phase = 0
        self.origin_qx = self.qx
        self.origin_qy = self.qy
        self.target_qx = self.qx
        self.target_qy = self.qy
        self.state = "hover"
    end,

    on_update = function(self)
        if self.state == "hover" then
            if not self.stage_paused then
                if self.hover_phase < 0x100 then
                    self.hover_phase = self.hover_phase + 1
                else
                    self.hover_phase = 0
                end
                local theta = (self.hover_phase & 0xFF) * 4
                self.qx = self.qspawn_x
                self.qy = self.qspawn_y + sa3.int.sin24_8(theta) * (self.def.hover_amp or 32)
            end
            self:update_sprite()

            local tx, ty = detect_target(self)
            if tx ~= nil then
                self.target_qx = tx
                self.target_qy = ty
                self.origin_qx = self.qx
                self.origin_qy = self.qy
                self:set_anim("jousun", 1, false)
                self.state = "lock"
            end

        elseif self.state == "lock" then
            local ended = self:update_sprite()
            if ended then
                self:set_anim("jousun", 2, false)
                self.state = "swoop"
            end

        elseif self.state == "swoop" then
            self:update_sprite()
            if not self.stage_paused then
                local done = 0
                local qsy = math.floor((self.def.swoop_speed_y or 4.0) * 256 + 0.5)
                if self.qspawn_y < self.target_qy then
                    self.qy = self.qy + qsy
                    if self.qy > self.target_qy then
                        self.qy = self.target_qy
                        done = done + 1
                    end
                else
                    self.qy = self.qy - qsy
                    if self.qy < self.target_qy then
                        self.qy = self.target_qy
                        done = done + 1
                    end
                end

                local qsx = math.floor((self.def.swoop_speed_x or 4.0) * 256 + 0.5)
                local qdist = (self.def.swoop_dist or 60) * 256
                if self.flip_x then
                    self.qx = self.qx - qsx
                    if self.qx <= self.origin_qx - qdist then
                        self.qx = self.origin_qx - qdist
                        done = done + 1
                    end
                else
                    self.qx = self.qx + qsx
                    if self.qx >= self.origin_qx + qdist then
                        self.qx = self.origin_qx + qdist
                        done = done + 1
                    end
                end

                if done == 2 then
                    self:set_anim("jousun", 3, false)
                    self:set_hitbox(1, nil)
                    self.state = "return"
                end
            end

        elseif self.state == "return" then
            if not self.stage_paused then
                local qrs = math.floor((self.def.return_speed or 1.0) * 256 + 0.5)
                local done = 0
                if self.origin_qx <= self.qx then
                    self.qx = math.max(self.qx - qrs, self.origin_qx)
                    if self.qx == self.origin_qx then done = done + 1 end
                else
                    self.qx = math.min(self.qx + qrs, self.origin_qx)
                    if self.qx == self.origin_qx then done = done + 1 end
                end

                if self.qy > self.origin_qy then
                    self.qy = self.qy - qrs
                else
                    self.qy = self.origin_qy
                    done = done + 1
                end

                if done == 2 then
                    self:set_anim("jousun", 0, false)
                    self.state = "hover"
                end
            end
            self:update_sprite()
        end
    end,
}
