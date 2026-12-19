-- GekoGekoBadnik (id "gekogeko") — hopping frog badnik with tongue attack.
-- Ported from src/game/sa3/enemies/gekogeko.c.

local function detect_player(self)
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local dir = self:angle_to(p.x, p.y)
        if self.flip_x then
            if (((dir - 1) & 0xFFFF) <= 254) or (((dir - 769) & 0xFFFF) <= 254) then
                return true
            end
        else
            if ((dir - 257) & 0xFFFF) <= 510 then
                return true
            end
        end
    end
    return false
end

return {
    anim = "frog",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,
    pause_frames = 60,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.pause_timer = 0
        self.attacked = false
        self.state = "hop"
    end,

    on_update = function(self)
        if self.state == "hop" then
            self:snap_to_floor()
            local ended = self:update_sprite()

            if not self.stage_paused then
                if ended then
                    self.pause_timer = self.pause_timer + 1
                    if self.pause_timer > (self.def.pause_frames or 60) then
                        self.pause_timer = 0
                        self.attacked = false
                        self:set_anim("frog", 0, true)
                    end

                    if (self.qx <= self.q_left and not self.flip_x) or (self.qx >= self.q_right and self.flip_x) then
                        self:set_anim("frog", 2, false)
                        self.state = "turn"
                    elseif not self.attacked and detect_player(self) then
                        self:set_anim("frog", 1, false)
                        self.state = "tongue"
                    end
                else
                    local q_step = math.floor((self.def.speed or 1.0) * 256 + 0.5)
                    self.qx = self.qx + (self.flip_x and q_step or -q_step)
                end
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if ended then
                self.flip_x = not self.flip_x
                self:set_anim("frog", 0, false)
                self.state = "hop"
            end

        elseif self.state == "tongue" then
            local ended = self:update_sprite()
            if ended then
                self.attacked = true
                self:set_hitbox(1, nil)
                self:set_anim("frog", 0, false)
                self.state = "hop"
            end
        end
    end,
}
