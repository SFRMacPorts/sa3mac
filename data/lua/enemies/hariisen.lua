-- Hariisen (id "hariisen") — pufferfish badnik with 6 expanding/detachable spikes and palette flash.
-- Ported from src/game/sa3/enemies/hariisen.c + hariisen_proj.c.

local ANGLES_A = { 0, 128 }
local ANGLES_B = { 32, 96, 160, 224 }
local FLASH_INTERVALS = { 12, 12, 10, 10, 8, 8, 6, 4, 2, 0, 0, 0 }

local function detect_player(self)
    local half_w_q = ((self.def and self.def.detect_range) or 120) * 256
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        if math.abs(p.y_q - self.qy) <= half_w_q and math.abs(p.x_q - self.qx) <= half_w_q then
            return true
        end
    end
    return false
end

local function update_attached_spikes(self, charging)
    local done = 0
    local max_a = charging and 0x48 or 0x40
    local step_a = charging and (1 << 4) or (1 << 7)
    for i = 1, 2 do
        local theta = ANGLES_A[i]
        local idx = (theta & 0xFF) * 4
        local tx = sa3.int.sin24_8(idx) * 16 + (sa3.int.sin24_8(idx) << 1)
        local ty = sa3.int.cos24_8(idx) * 16 + (sa3.int.cos24_8(idx) << 1)
        if i == 2 then
            ty = ty + 0x100
        end
        local d = self.spike_a[i] >> 6
        self.ax[i] = sa3.int.asr(tx, 6) * d
        self.ay[i] = sa3.int.asr(ty, 6) * d
        if d < max_a then
            self.spike_a[i] = self.spike_a[i] + step_a
        else
            self.spike_a[i] = max_a << 6
            done = done + 1
        end
    end

    local max_b = charging and 0x54 or 0x40
    local step_b = charging and (1 << 4) or (1 << 7)
    for i = 1, 4 do
        local theta = ANGLES_B[i]
        local idx = (theta & 0xFF) * 4
        local tx = (sa3.int.sin24_8(idx) << 3) + (sa3.int.sin24_8(idx) << 2)
        local ty = (sa3.int.cos24_8(idx) << 3) + (sa3.int.cos24_8(idx) << 2)
        if i <= 2 then
            tx = tx + 0x200
        end
        if i == 1 or i == 4 then
            ty = ty + 0x200
        end
        local d = self.spike_b[i] >> 6
        self.bx[i] = sa3.int.asr(tx, 6) * d
        self.by[i] = sa3.int.asr(ty, 6) * d
        if d < max_b then
            self.spike_b[i] = self.spike_b[i] + step_b
        else
            self.spike_b[i] = max_b << 6
            done = done + 1
        end
    end
    return done == 6
end

local function draw_attached_spikes(self)
    for i = 1, 2 do
        local is_bottom = (i == 2)
        self:sub_draw(1, self.qx + self.ax[i], self.qy + self.ay[i], {
            flip_y = not is_bottom,
            offset_y = is_bottom and 2 or -2,
            check_players = "hurt",
        })
    end
    for i = 1, 4 do
        local fx = (i == 1 or i == 2)
        local fy = (i == 1 or i == 4)
        self:sub_draw(2, self.qx + self.bx[i], self.qy + self.by[i], {
            flip_x = fx,
            flip_y = fy,
            check_players = "hurt",
        })
    end
end

local function spawn_detached_spikes(self)
    local base_qx, base_qy = self.qx, self.qy
    for i = 1, 2 do
        local theta = ANGLES_A[i]
        local idx = (theta & 0xFF) * 4
        local tx = (sa3.int.sin24_8(idx) << 4) + (sa3.int.sin24_8(idx) << 1)
        local ty = (sa3.int.cos24_8(idx) << 4) + (sa3.int.cos24_8(idx) << 1)
        if i == 2 then
            ty = ty + 0x100
        end
        local dist = self.spike_a[i]
        local is_bottom = (i == 2)
        sa3.projectiles.spawn({
            anim = "puffer_proj",
            variant = 0,
            qx = base_qx,
            qy = base_qy,
            flip_y = not is_bottom,
            sprite_offset_y = is_bottom and 2 or -2,
            oam_order = 19,
            priority = 1,
            hurt_players = true,
            destroy_on_hit = false,
            destroy_offscreen = true,
            on_update = function(proj)
                local d = dist >> 6
                proj.qx = base_qx + sa3.int.asr(tx, 6) * d
                proj.qy = base_qy + sa3.int.asr(ty, 6) * d
                dist = dist + (3 << 8)
                if math.abs(proj.qy - base_qy) >= 200 * 256 then
                    proj:destroy()
                end
            end,
        })
    end
    for i = 1, 4 do
        local theta = ANGLES_B[i]
        local idx = (theta & 0xFF) * 4
        local tx = (sa3.int.sin24_8(idx) << 3) + (sa3.int.sin24_8(idx) << 2)
        local ty = (sa3.int.cos24_8(idx) << 3) + (sa3.int.cos24_8(idx) << 2)
        if i <= 2 then
            tx = tx + 0x200
        end
        if i == 1 or i == 4 then
            ty = ty + 0x200
        end
        local dist = self.spike_b[i]
        sa3.projectiles.spawn({
            anim = "puffer_proj",
            variant = 1,
            qx = base_qx,
            qy = base_qy,
            flip_x = (i == 1 or i == 2),
            flip_y = (i == 1 or i == 4),
            oam_order = 19,
            priority = 1,
            hurt_players = true,
            destroy_on_hit = false,
            destroy_offscreen = true,
            on_update = function(proj)
                local d = dist >> 6
                proj.qx = base_qx + sa3.int.asr(tx, 6) * d
                proj.qy = base_qy + sa3.int.asr(ty, 6) * d
                dist = dist + (3 << 8)
                if math.abs(proj.qx - base_qx) >= 140 * 256 and math.abs(proj.qy - base_qy) >= 140 * 256 then
                    proj:destroy()
                end
            end,
        })
    end
end

return {
    anim = "puffer",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,

    on_spawn = function(self, data)
        self.flip_x = false
        self.spike_a = { 0, 0 }
        self.spike_b = { 0, 0, 0, 0 }
        self.ax = { 0, 0 }
        self.ay = { 0, 0 }
        self.bx = { 0, 0, 0, 0 }
        self.by = { 0, 0, 0, 0 }
        self.timer = 0
        self.flash_tick = 0
        self.flash_idx = 1
        self.flash_alt = false
        self.state = "idle"
        self:sub_init(1, "puffer_proj", 0, 19, 1)
        self:sub_init(2, "puffer_proj", 1, 19, 1)
    end,

    on_update = function(self)
        if self.state == "idle" then
            local spikes_ready = update_attached_spikes(self, false)
            self:update_sprite()
            draw_attached_spikes(self)

            if not self.stage_paused and spikes_ready and detect_player(self) then
                self:set_anim("puffer", 1, false)
                self.flash_alt = false
                self.flash_tick = 0
                self.flash_idx = 1
                self:set_flash_palette(true, false)
                self.state = "charge"
            end

        elseif self.state == "charge" then
            local spikes_ready = update_attached_spikes(self, true)
            local ended = self:update_sprite()
            draw_attached_spikes(self)

            self.flash_tick = self.flash_tick + 1
            local threshold = FLASH_INTERVALS[self.flash_idx] or 0
            if self.flash_tick > threshold then
                self.flash_tick = 0
                self.flash_alt = not self.flash_alt
                self:set_flash_palette(true, self.flash_alt)
                if self.flash_alt and self.flash_idx < 9 then
                    self.flash_idx = self.flash_idx + 1
                end
            end

            if not self.stage_paused and ended and spikes_ready then
                self.timer = self.timer + 1
                if self.timer == 80 then
                    self:set_anim("puffer", 2, false)
                    self:set_flash_palette(false, false)
                    spawn_detached_spikes(self)
                    self.spike_a = { 0, 0 }
                    self.spike_b = { 0, 0, 0, 0 }
                    self.ax = { 0, 0 }
                    self.ay = { 0, 0 }
                    self.bx = { 0, 0, 0, 0 }
                    self.by = { 0, 0, 0, 0 }
                    self.timer = 0
                    self.flash_tick = 0
                    self.flash_idx = 1
                    self.state = "deflate"
                end
            end

        elseif self.state == "deflate" then
            local ended = self:update_sprite()
            if ended then
                self:set_anim("puffer", 0, false)
                self.state = "cooldown"
            end

        elseif self.state == "cooldown" then
            self:update_sprite()
            if not self.stage_paused then
                self.timer = self.timer + 1
                if self.timer >= 300 then
                    draw_attached_spikes(self)
                    if update_attached_spikes(self, false) then
                        self.timer = 0
                        self.state = "idle"
                    end
                end
            end
        end
    end,
}
