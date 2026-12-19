-- GuruGuruBadnik (id "guruguru") — segmented figure-8 caterpillar badnik.
-- Ported from src/game/sa3/enemies/guruguru.c.

local function step_segment(self, seg_idx)
    local r5 = (self.direction < 0) and 3 or -3
    local p = self.phases
    if seg_idx == 1 then
        p[1] = (p[1] + r5 * 64) & 0xFFFF
    elseif seg_idx == 2 then
        p[2] = (p[1] - r5 * 512) & 0xFFFF
    elseif seg_idx == 4 then
        p[4] = (p[3] - (r5 << 9) - (r5 << 6)) & 0xFFFF
    else
        p[seg_idx] = (p[seg_idx - 1] - sa3.int.asr(r5 << 16, 7)) & 0xFFFF
    end

    if self.direction < 0 then
        if p[seg_idx] > 0xFF00 then
            p[seg_idx] = 0
        end
    else
        if p[seg_idx] > 0xFF00 then
            p[seg_idx] = 0xFF00
        end
    end

    local ph = p[seg_idx]
    local sx = sa3.int.sin24_8(((ph >> 8) % 256) * 4)
    local sy = sa3.int.sin24_8(((ph >> 7) % 256) * 4)
    local qx = self.qspawn_x + sx * 32
    local qy = self.qspawn_y + sy * 16
    return qx, qy
end

local function segment_flip_x(self, ph)
    local cond = ((ph - (64 * 256)) & 0xFFFF) > (132 * 256)
    if cond then
        return self.direction < 0
    else
        return self.direction >= 0
    end
end

return {
    anim = "guruguru",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,

    on_spawn = function(self, data)
        local flags = (data and data.flags) or 0
        self.on_ceiling = (flags & 0x10) ~= 0
        self.flip_x = false
        self.flip_y = self.on_ceiling
        self.phases = { 0, 0, 0, 0, 0 }
        self.seg_x = { self.qspawn_x, self.qspawn_x, self.qspawn_x, self.qspawn_x }
        self.seg_y = { self.qspawn_y, self.qspawn_y, self.qspawn_y, self.qspawn_y }
        self:sub_init(1, "guruguru", 1, 18, 1) -- body (s[2], kGuruGuruSprites[2])
        self:sub_init(2, "guruguru", 2, 18, 1) -- tail (s[1], kGuruGuruSprites[1])
    end,

    on_update = function(self)
        self.flip_x = segment_flip_x(self, self.phases[1])
        self.flip_y = self.on_ceiling
        self:update_sprite()

        for i = 1, 4 do
            local slot = (i <= 2) and 1 or 2
            self:sub_draw(slot, self.seg_x[i], self.seg_y[i], {
                flip_x = segment_flip_x(self, self.phases[i]),
                flip_y = self.on_ceiling,
                update_anim = false,
                hitbox1 = { -6, -6, 6, 6 },
                check_players = (i >= 2),
                bounce_only = true,
            })
        end

        if not self.stage_paused then
            self.qx, self.qy = step_segment(self, 1)
        end
        for i = 1, 4 do
            self.seg_x[i], self.seg_y[i] = step_segment(self, i + 1)
        end
    end,
}
