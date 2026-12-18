-- Kyacchaa (id "kyacchaa") — ceiling-mounted spider badnik with segmented web tether.
-- Ported from src/game/sa3/enemies/kyacchaa.c.

local function detect_target(self)
    local players = sa3.players.list(true)
    local qw_x = sa3.int.i(self.qx) * 256
    local qw_y = sa3.int.i(self.qy) * 256
    for i = 1, #players do
        local p = players[i]
        local pxq, pyq = p.x_q, p.y_q
        local dyq = pyq - qw_y
        if dyq >= 0 and dyq < 80 * 256 and math.abs(pxq - qw_x) < 40 * 256 then
            return pxq, pyq
        end
    end
    return nil, nil
end

local function draw_web(self)
    local fx = self.flip_x
    local ox = fx and -1 or 1
    self:sub_draw(1, self.qx, self.qy, {
        flip_x = fx,
        offset_x = ox,
        offset_y = -19,
    })

    local y_pos = self.qy + 7 * 256
    local top_y = self.qspawn_y
    while y_pos > top_y do
        self:sub_draw(1, self.qx, y_pos, {
            flip_x = fx,
            offset_x = ox,
            offset_y = -19,
        })
        y_pos = y_pos - 8 * 256
    end
end

return {
    anim = "kyacchaa",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,
    chase_speed = 2.0,
    retract_speed = 0.5,
    hold_frames = 60,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.flip_x = false
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.target_qx = self.qx
        self.target_qy = self.qy
        self.hold_timer = 0
        self.state = "patrol"
        self:sub_init(1, "kyacchaa_proj", 0, 19, 1)
    end,

    on_update = function(self)
        if self.state == "patrol" then
            self:update_sprite()
            draw_web(self)

            local tx, ty = detect_target(self)
            if tx ~= nil then
                self.target_qx = tx
                self.target_qy = ty
                self.state = "chase"
                return
            end

            if not self.stage_paused then
                local q_step = math.floor((self.def.speed or 1.0) * 256 + 0.5)
                if self.flip_x then
                    if self.qx <= self.q_right then
                        self.qx = self.qx + q_step
                        if self.qx > self.q_right then
                            self.qx = self.q_right
                            self.flip_x = false
                        end
                    end
                else
                    if self.qx >= self.q_left then
                        self.qx = self.qx - q_step
                        if self.qx < self.q_left then
                            self.qx = self.q_left
                            self.flip_x = true
                        end
                    end
                end
            end

        elseif self.state == "chase" then
            local arrived = false
            if not self.stage_paused then
                local q_step = math.floor((self.def.chase_speed or 2.0) * 256 + 0.5)
                if self.qx <= self.target_qx then
                    if self.qx ~= self.target_qx then
                        self.flip_x = true
                        self.qx = self.qx + q_step
                    end
                    if self.qx > self.target_qx then
                        self.qx = self.target_qx
                    elseif self.qx > self.q_right then
                        self.qx = self.q_right
                    end
                else
                    self.flip_x = false
                    self.qx = self.qx - q_step
                    if self.qx < self.target_qx then
                        self.qx = self.target_qx
                    elseif self.qx < self.q_left then
                        self.qx = self.q_left
                    end
                end

                if self.qx == self.target_qx or self.qx == self.q_right or self.qx == self.q_left then
                    if self.qy <= self.target_qy then
                        self.qy = self.qy + q_step
                        if self.qy > self.target_qy then
                            self.qy = self.target_qy
                            arrived = true
                        end
                    end
                end
            end

            self:update_sprite()
            draw_web(self)

            if arrived then
                self:set_anim("kyacchaa", 1, true)
                self.hold_timer = 0
                self.state = "hold"
            end

        elseif self.state == "hold" then
            local ended = self:update_sprite()
            draw_web(self)
            if not self.stage_paused and ended then
                self.hold_timer = self.hold_timer + 1
                if self.hold_timer > (self.def.hold_frames or 60) then
                    self:set_anim("kyacchaa", 2, true)
                    self.hold_timer = 0
                    self.state = "retract"
                end
            end

        elseif self.state == "retract" then
            local done = false
            if not self.stage_paused then
                if self.qy >= self.qspawn_y then
                    local q_step = math.floor((self.def.retract_speed or 0.5) * 256 + 0.5)
                    self.qy = self.qy - q_step
                    if self.qy < self.qspawn_y then
                        self.qy = self.qspawn_y
                        done = true
                    end
                end
            end

            self:update_sprite()
            draw_web(self)

            if done then
                self:set_anim("kyacchaa", 0, true)
                self.state = "patrol"
            end
        end
    end,
}
