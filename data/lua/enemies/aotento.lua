-- Aotento (id "aotento") — patrolling blue ladybug that flies up when a player approaches.
-- Ported from src/game/sa3/enemies/aotento.c (Step 4B-2a).

local function detect_player(self)
    local q_range = (self.def.detect_range or 100) * 256
    local qx_int = sa3.int.i(self.qx) * 256
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local dir = self:angle_to(p.x, p.y)
        if self.flip_x then
            local d1 = (dir - 1) & 0xFFFF
            local d2 = (dir - 769) & 0xFFFF
            if (d1 <= 254 or d2 <= 254) and (p.x_q - qx_int) < q_range then
                return true
            end
        else
            local d = (dir - 257) & 0xFFFF
            if d <= 510 and (qx_int - p.x_q) < q_range then
                return true
            end
        end
    end
    return false
end

local function player_is_behind(self)
    local p = sa3.player()
    if not p then
        return false
    end
    if p.x_q > self.qx and not self.flip_x then
        return true
    end
    if p.x_q < self.qx and self.flip_x then
        return true
    end
    return false
end

return {
    anim = "aotento",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,              -- patrol px/frame
    jump_height = 64,         -- px above spawn_y
    hover_frames = 90,        -- frames spent hovering at peak
    ascent_speeds = { 6, 3, 2 }, -- px/frame (from kAotentoRiseSpeeds)
    descent_speed = 1.0,      -- px/frame
    detect_range = 100,       -- horizontal detection range in px

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.hover_timer = self.def.hover_frames or 90
        self.ascent_idx = 1
        self.ascent_tick = 0
        self.descending = false
        self.state = "walk"
    end,

    on_update = function(self)
        if self.state == "walk" then
            self:snap_to_floor(true)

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
                self:set_anim("aotento", 1, false)
                self.state = "turn"
            elseif detect_player(self) and self.ascent_idx == 1 and not self.descending then
                self:set_anim("aotento", 2, false)
                self.hover_timer = self.def.hover_frames or 90
                self.state = "ascend"
            end

        elseif self.state == "ascend" then
            self:update_sprite()

            if not self.stage_paused then
                if player_is_behind(self) then
                    self:set_anim("aotento", 3, false)
                    self.state = "turn"
                else
                    local speeds = self.def.ascent_speeds or { 6, 3, 2 }
                    local spd = speeds[self.ascent_idx] or speeds[#speeds] or 2
                    local q_peak = self.qspawn_y - math.floor((self.def.jump_height or 64) * 256 + 0.5)

                    local ny = self.qy - math.floor(spd * 256 + 0.5)
                    if ny < q_peak then
                        ny = q_peak
                    end
                    self.qy = ny

                    if self.qy == q_peak then
                        if self.hover_timer == 0 then
                            self.hover_timer = self.def.hover_frames or 90
                            self.descending = true
                            self.state = "descend"
                            return
                        else
                            self.hover_timer = self.hover_timer - 1
                        end
                    end

                    if self.ascent_tick < 6 then
                        self.ascent_tick = self.ascent_tick + 1
                    else
                        if self.ascent_idx < #speeds then
                            self.ascent_idx = self.ascent_idx + 1
                        end
                        self.ascent_tick = 0
                    end
                end
            end

        elseif self.state == "descend" then
            self:update_sprite()

            if not self.stage_paused then
                if player_is_behind(self) then
                    self:set_anim("aotento", 3, false)
                    self.state = "turn"
                else
                    local q_down = math.floor((self.def.descent_speed or 1.0) * 256 + 0.5)
                    local ny = self.qy + q_down
                    if ny >= self.qspawn_y then
                        self.qy = self.qspawn_y
                        self:set_anim("aotento", 0, false)
                        self.state = "walk"
                    else
                        self.qy = ny
                    end
                end
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()

            if not self.stage_paused and ended then
                self.flip_x = not self.flip_x
                if self.qy == self.qspawn_y then
                    self:set_anim("aotento", 0, false)
                    self.ascent_idx = 1
                    self.descending = false
                    self.state = "walk"
                else
                    self:set_anim("aotento", 2, false)
                    if self.descending then
                        self.state = "descend"
                    else
                        self.state = "ascend"
                    end
                end
            end
        end
    end,
}
