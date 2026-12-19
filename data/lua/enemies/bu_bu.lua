-- BuBuBadnik (id "bu_bu") — ground-patrolling pig badnik that inhales nearby scattered rings.
-- Ported from src/game/sa3/enemies/bu_bu.c.

return {
    anim = "bubu",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.state = "walk"
    end,

    on_update = function(self)
        if self.state == "walk" then
            self:snap_to_floor()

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

            if self.qx <= self.q_left or self.qx >= self.q_right then
                self:set_anim("bubu", 1, false)
                self.state = "turn"
            elseif self:has_rings() then
                self:set_anim("bubu", 2, false)
                self.state = "inhale"
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if ended then
                self.flip_x = not self.flip_x
                self:set_anim("bubu", 0, false)
                self.state = "walk"
            elseif self:has_rings() then
                self:set_anim("bubu", 2, false)
                self.state = "inhale"
            end

        elseif self.state == "inhale" then
            self:snap_to_floor()
            self:update_sprite()
            if self:inhale_rings() then
                self:set_anim("bubu", 3, false)
                self.state = "inhale_end"
            end

        elseif self.state == "inhale_end" then
            local ended = self:update_sprite()
            if ended then
                self:set_anim("bubu", 0, false)
                self.state = "walk"
            end
        end
    end,
}
