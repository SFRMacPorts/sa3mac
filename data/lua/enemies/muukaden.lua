-- Muukaden (id "muukaden") — segmented undulating centipede badnik (horizontal or vertical).
-- Ported from src/game/sa3/enemies/muukaden.c.
-- Supports both muukaden_0 (horizontal, map_id 32) and muukaden_1 (vertical, map_id 33).

local function step_pos(self, qx, qy, idx)
    local done = false
    local p = self.phases[idx]
    if self.vertical then
        qy = qy - self.move_dir * 256
        if qy < self.q_top then
            qy = self.q_top
            done = true
        elseif qy > self.q_bottom then
            qy = self.q_bottom
            done = true
        else
            local theta = ((p >> 8) & 0xFF) * 4
            qx = self.qspawn_x + sa3.int.sin24_8(theta) * 2
            self.phases[idx] = (p + 0x400) & 0xFFFF
        end
    else
        qx = qx - self.move_dir * 256
        if qx < self.q_left then
            qx = self.q_left
            done = true
        elseif qx > self.q_right then
            qx = self.q_right
            done = true
        else
            local theta = ((p >> 8) & 0xFF) * 4
            qy = self.qspawn_y + sa3.int.sin24_8(theta) * 2
            self.phases[idx] = (p + 0x400) & 0xFFFF
        end
    end
    return qx, qy, (done and idx == 5)
end

local function update_dust(self)
    self.dust_timer = self.dust_timer + 1
    if self.dust_timer < 60 then
        return
    end
    local segs = { 1, 4 }
    local ended1, ended2 = false, false
    for idx = 1, 2 do
        local seg = segs[idx]
        local upd = (idx == 1)
        local e1 = self:sub_draw(3, self.seg_qx[seg], self.seg_qy[seg], {
            update_anim = upd,
            check_players = (seg <= (self.seg_count - 1)),
            bounce_only = true,
        })
        local e2 = self:sub_draw(4, self.seg_qx[seg], self.seg_qy[seg], {
            flip_x = self.vertical,
            flip_y = not self.vertical,
            offset_x = self.vertical and 1 or 0,
            offset_y = (not self.vertical) and 1 or 0,
            update_anim = upd,
            check_players = (seg <= (self.seg_count - 1)),
            bounce_only = true,
        })
        if upd then
            ended1, ended2 = e1, e2
        end
    end
    local ended = ended1 and ended2
    if self.dust_phase == 1 and self.dust_timer > 0xB3 then
        ended = true
    end
    if ended then
        if self.dust_phase == 0 then
            self.dust_phase = 1
            self.dust_timer = 60
            local v = self.vertical and 0 or 1
            local a = self.vertical and "muugaden_proj" or "muugaden_part"
            self:sub_set_anim(3, a, v, true)
            self:sub_set_anim(4, a, v, true)
        elseif self.dust_phase == 1 then
            self.dust_phase = 2
            local v = self.vertical and 1 or 2
            local a = self.vertical and "muugaden_proj" or "muugaden_part"
            self:sub_set_anim(3, a, v, true)
            self:sub_set_anim(4, a, v, true)
        else
            self.dust_phase = 0
            self.dust_timer = 0
            local v = self.vertical and 2 or 3
            local a = self.vertical and "muugaden_proj" or "muugaden_part"
            self:sub_set_anim(3, a, v, true)
            self:sub_set_anim(4, a, v, true)
        end
    end
end

return {
    anim = "muugaden",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local oy = (data and data.offset_y) or 0
        local w = (data and data.width) or 0
        local h = (data and data.height) or 0
        self.vertical = data and (data.variant == 1 or data.map_id == 33) or false
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.q_top = self.qy + oy * 256
        self.q_bottom = self.q_top + h * 256
        self.move_dir = self.direction -- +1 (moves left/up) or -1 (moves right/down)
        self.init_dir = self.move_dir
        self.seg_count = 0
        self.seg_timer = 0
        self.dust_timer = 0
        self.dust_phase = 0
        self.phases = { 0, 0, 0, 0, 0 }
        self.seg_qx = { self.qspawn_x, self.qspawn_x, self.qspawn_x, self.qspawn_x }
        self.seg_qy = { self.qspawn_y, self.qspawn_y, self.qspawn_y, self.qspawn_y }

        self.rot_slot = (self.stage_timer & 7) + 10
        if self.vertical then
            self.flip_x = false
            self.rot_scale = true
            self.rot_scale_double = true
            self.rot_scale_slot = self.rot_slot
            self.rotation = (self.move_dir < 0) and 0x300 or 0x100
            self.despawn_offset_x = 10
            self.despawn_offset_y = 30
        else
            self.flip_x = (self.move_dir < 0)
        end

        self:sub_init(1, "muugaden", 1, 18, 1)
        self:sub_init(2, "muugaden_part", 0, 18, 1)
        local dust_anim = self.vertical and "muugaden_proj" or "muugaden_part"
        local dust_var = self.vertical and 2 or 3
        self:sub_init(3, dust_anim, dust_var, 18, 1)
        self:sub_init(4, dust_anim, dust_var, 18, 1)
    end,

    on_update = function(self)
        if self.vertical then
            self.rotation = (self.move_dir < 0) and 0x300 or 0x100
        else
            self.flip_x = (self.move_dir < 0)
        end
        self:update_sprite()

        local rot_opt = self.vertical and self.rotation or nil
        for i = 1, 4 do
            local slot = (i == 1 or i == 4) and 2 or 1
            local check = (i <= self.seg_count - 1)
            self:sub_draw(slot, self.seg_qx[i], self.seg_qy[i], {
                flip_x = (not self.vertical) and (self.move_dir < 0) or false,
                rotation = rot_opt,
                rot_slot = self.rot_slot,
                update_anim = (i == 1 or i == 2),
                check_players = check,
                bounce_only = true,
            })
        end

        update_dust(self)

        if not self.stage_paused then
            self.qx, self.qy = step_pos(self, self.qx, self.qy, 1)
            local tail_done = false
            local active = math.min(math.max(self.seg_count - 1, 0), 4)
            for i = 1, active do
                local sqx, sqy, d = step_pos(self, self.seg_qx[i], self.seg_qy[i], i + 1)
                self.seg_qx[i], self.seg_qy[i] = sqx, sqy
                if d then
                    tail_done = true
                end
            end

            if self.seg_count < 5 then
                local thresh = (self.seg_count == 0) and 5 or 10
                self.seg_timer = self.seg_timer + 1
                if self.seg_timer > thresh then
                    self.seg_timer = 0
                    self.seg_count = self.seg_count + 1
                end
            elseif tail_done then
                self.move_dir = -self.move_dir
                self.seg_count = 0
                self.seg_timer = 0
            end
        end
    end,
}
