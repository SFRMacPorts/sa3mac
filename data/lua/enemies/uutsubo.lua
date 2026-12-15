-- Uutsubo (id "uutsubo") — segmented aquatic eel badnik that lunges out from walls/floors/ceilings.
-- Ported from src/game/sa3/enemies/uutsubo.c.
-- Supports all 4 orientations: uutsubo_0 (left, 12), uutsubo_1 (right, 13), uutsubo_2 (down, 14), uutsubo_3 (up, 15).

local function detect_target(self)
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local pqx, pqy = p.x_q, p.y_q
        if self.orient <= 1 then
            if math.abs(pqy - self.qy) <= 0x500 then
                if ((not self.flip_x) and pqx <= self.qx) or (self.flip_x and pqx >= self.qx) then
                    return pqx, pqy
                end
            end
        else
            if math.abs(pqx - self.qx) <= 0x500 then
                if (self.orient == 2 and pqy <= self.qy) or (self.orient == 3 and pqy >= self.qy) then
                    return pqx, pqy
                end
            end
        end
    end
    return nil, nil
end

local function draw_body(self)
    local rot_opt = self.rot_scale and self.rotation or nil
    local rot_slot = self.rot_scale_slot
    local fx = self.flip_x
    for i = 1, 4 do
        self:sub_draw(1, self.body_qx[i], self.body_qy[i], {
            flip_x = fx,
            rotation = rot_opt,
            rot_slot = rot_slot,
            update_anim = false,
            check_players = (i == 2 or i == 3),
        })
    end
    self:sub_draw(1, self.qspawn_x, self.qspawn_y, {
        flip_x = fx,
        rotation = rot_opt,
        rot_slot = rot_slot,
        update_anim = false,
    })
end

local function wave_update(self)
    if self.wave_phase < 0x100 then
        self.wave_phase = self.wave_phase + 2
    else
        self.wave_phase = 0
    end
    if not self.rot_scale then
        self.qx = self.qx - sa3.int.cos24_8(((self.wave_phase * 8) & 0xFF) * 4)
        self.qy = self.qy + sa3.int.sin24_8(((self.wave_phase * 4) & 0xFF) * 4)
    else
        self.qx = self.qx + sa3.int.sin24_8(((self.wave_phase * 4) & 0xFF) * 4)
        self.qy = self.qy - sa3.int.cos24_8(((self.wave_phase * 8) & 0xFF) * 4)
    end

    local prev_x = { self.qx, self.body_qx[1], self.body_qx[2], self.body_qx[3], self.body_qx[4] }
    local prev_y = { self.qy, self.body_qy[1], self.body_qy[2], self.body_qy[3], self.body_qy[4] }

    for i = 1, 4 do
        local min_gap = (i == 1) and (7 * 256) or (5 * 256)
        local dist = (not self.rot_scale)
            and math.abs(prev_x[i] - prev_x[i + 1])
            or math.abs(prev_y[i] - prev_y[i + 1])
        if dist >= min_gap then
            if self.seg_wave[i] < 0x100 then
                self.seg_wave[i] = self.seg_wave[i] + 2
            else
                self.seg_wave[i] = 0
            end
            local sw = self.seg_wave[i] - i * 2
            if not self.rot_scale then
                self.body_qx[i] = self.body_qx[i] - sa3.int.asr(sa3.int.cos24_8(((sw * 8) & 0xFF) * 4), i)
                self.body_qy[i] = self.body_qy[i] + sa3.int.asr(sa3.int.sin24_8(((sw * 4) & 0xFF) * 4), i)
            else
                self.body_qx[i] = self.body_qx[i] + sa3.int.asr(sa3.int.sin24_8(((sw * 4) & 0xFF) * 4), i)
                self.body_qy[i] = self.body_qy[i] - sa3.int.asr(sa3.int.cos24_8(((sw * 8) & 0xFF) * 4), i)
            end
        end
    end
end

return {
    anim = "uutsubo",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,

    on_spawn = function(self, data)
        local kind = 0
        if data then
            if data.variant ~= nil then
                kind = data.variant
            elseif data.map_id ~= nil and data.map_id >= 12 and data.map_id <= 15 then
                kind = data.map_id - 12
            end
        end
        self.orient = kind
        self.flip_x = (kind == 1)
        if kind == 2 then
            self.rot_scale = true
            self.rot_scale_slot = 10
            self.rot_scale_double = true
            self.rotation = 0x100
        elseif kind == 3 then
            self.rot_scale = true
            self.rot_scale_slot = 11
            self.rot_scale_double = true
            self.rotation = 0x300
        end
        self.target_qx = self.qspawn_x
        self.target_qy = self.qspawn_y
        self.lunge_steps = { 0, 0, 0, 0, 0 }
        self.body_qx = { self.qspawn_x, self.qspawn_x, self.qspawn_x, self.qspawn_x }
        self.body_qy = { self.qspawn_y, self.qspawn_y, self.qspawn_y, self.qspawn_y }
        self.wave_phase = 0
        self.seg_wave = { 0, 0, 0, 0 }
        self.timer = 0
        self.state = "wait"
        self:sub_init(1, "uutsubo", 1, 18, 1)
    end,

    on_update = function(self)
        local ended = self:update_sprite()
        draw_body(self)
        if self.stage_paused then
            return
        end

        if self.state == "wait" then
            local tx, ty = detect_target(self)
            if tx ~= nil then
                self.target_qx = tx
                self.target_qy = ty
                self.state = "lunge"
            end

        elseif self.state == "lunge" then
            local step_i = self.lunge_steps[1] >> 6
            self.qy = self.qspawn_y + sa3.int.asr(self.target_qy - self.qspawn_y, 6) * step_i
            self.qx = self.qspawn_x + sa3.int.asr(self.target_qx - self.qspawn_x, 6) * step_i
            self.lunge_steps[1] = self.lunge_steps[1] + 0x80

            local done = ((self.lunge_steps[1] >> 6) >= 0x40)
                or ((not self.rot_scale) and math.abs(self.qx - self.qspawn_x) > 0x39FF)
                or (self.rot_scale and math.abs(self.qy - self.qspawn_y) > 0x39FF)

            local px = { self.qx, self.body_qx[1], self.body_qx[2], self.body_qx[3], self.body_qx[4] }
            local py = { self.qy, self.body_qy[1], self.body_qy[2], self.body_qy[3], self.body_qy[4] }
            for i = 1, 4 do
                local gap = (i == 1) and (14 * 256) or (10 * 256)
                local d = (not self.rot_scale) and math.abs(px[i] - px[i + 1]) or math.abs(py[i] - py[i + 1])
                if d >= gap then
                    local si = self.lunge_steps[i + 1] >> 6
                    self.body_qy[i] = self.qspawn_y + sa3.int.asr(self.target_qy - self.qspawn_y, 6) * si
                    self.body_qx[i] = self.qspawn_x + sa3.int.asr(self.target_qx - self.qspawn_x, 6) * si
                    self.lunge_steps[i + 1] = self.lunge_steps[i + 1] + 0x80
                end
            end

            if done then
                self.timer = 0
                self.wave_phase = 0
                self.seg_wave = { 0, 0, 0, 0 }
                self.state = "idle"
            end

        elseif self.state == "idle" then
            wave_update(self)
            if ended then
                self:set_anim("uutsubo", 0, true)
            end
            if self.timer < 0x80 then
                self.timer = self.timer + 1
            else
                self.timer = 0
                self.wave_phase = 0
                self.seg_wave = { 0, 0, 0, 0 }
                self.state = "retract"
            end

        elseif self.state == "retract" then
            local finished = 0
            local s0 = self.lunge_steps[1] >> 6
            self.qy = self.qspawn_y + sa3.int.asr(self.target_qy - self.qspawn_y, 6) * s0
            self.qx = self.qspawn_x + sa3.int.asr(self.target_qx - self.qspawn_x, 6) * s0
            self.lunge_steps[1] = (self.lunge_steps[1] - 64) & 0xFFFF
            if (self.lunge_steps[1] >> 6) > 0x3F then
                self.lunge_steps[1] = 0
                finished = finished + 1
            end

            for i = 1, 4 do
                local si = self.lunge_steps[i + 1] >> 6
                self.body_qy[i] = self.qspawn_y + sa3.int.asr(self.target_qy - self.qspawn_y, 6) * si
                self.body_qx[i] = self.qspawn_x + sa3.int.asr(self.target_qx - self.qspawn_x, 6) * si
                self.lunge_steps[i + 1] = (self.lunge_steps[i + 1] - 64) & 0xFFFF
                if (self.lunge_steps[i + 1] >> 6) > 0x3F then
                    self.lunge_steps[i + 1] = 0
                    finished = finished + 1
                end
            end

            if finished == 5 then
                self.lunge_steps = { 0, 0, 0, 0, 0 }
                self.state = "wait"
            end
        end
    end,
}
