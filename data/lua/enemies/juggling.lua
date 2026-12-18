-- Juggling (id "juggling") — patrolling clown badnik that juggles and tosses two pins.
-- Ported from src/game/sa3/enemies/juggling.c.

local function player_in_front(self)
    local range = self.def.detect_range or 80
    local players = sa3.players.list(true)
    local ex = sa3.int.i(self.qx)
    for i = 1, #players do
        local p = players[i]
        local px = sa3.int.i(p.x_q)
        local dx = self.flip_x and (px - ex) or (ex - px)
        if dx > 0 and dx < range then
            return true
        end
    end
    return false
end

local function spawn_juggling_pin(self, hand_idx)
    local x_off = (hand_idx == 1) and 8 * 256 or -8 * 256
    local proj_ref = sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "juggling_proj",
        qx = self.qx + x_off,
        qy = self.qy - 32 * 256,
        vx = 0,
        vy = 0,
        anim_speed = 2.0,
        flip_x = (hand_idx == 2),
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        on_hit = function(proj, p)
            proj.hit_player = true
            return false
        end,
        on_update = function(proj)
            if proj.exploding then
                if proj.anim_ended then
                    if self.alive then
                        self.thrown[hand_idx] = false
                    end
                    proj:destroy()
                end
                return
            end

            proj.phase = (proj.phase or 0) + 0x20
            if proj.phase > 0x800 then
                if self.alive then
                    self.thrown[hand_idx] = false
                end
                proj:destroy()
                return
            end

            if self.alive then
                local theta = ((proj.phase >> 4) & 0xFF) * 4
                local val = (sa3.int.sin24_8(theta) * 64) + 0x2000
                proj.qx = self.qx + x_off
                proj.qy = self.qy - val
            end

            if proj.hit_player then
                proj:set_anim("condor_proj_explosion", 0, false)
                proj.exploding = true
            end
        end,
        on_despawn = function(proj)
            if self.alive then
                self.thrown[hand_idx] = false
            end
        end,
    })
    self.active_projs[hand_idx] = proj_ref
end

return {
    anim = "juggling",
    variant = 0,
    oam_order = 19,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 0.5,
    detect_range = 80,
    projectile_anim = "juggling_proj",

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.pin_phase = { 0, 0x800 }
        self.pin_qx = { self.qx + 8 * 256, self.qx - 8 * 256 }
        self.pin_qy = { self.qy, self.qy }
        self.thrown = { false, false }
        self.active_projs = { nil, nil }
        self:sub_init(1, "juggling_proj", 0, 18, 1)
        self:sub_init(2, "juggling_proj", 0, 18, 1)
    end,

    on_update = function(self)
        self:snap_to_floor()

        if not self.stage_paused then
            local q_step = math.floor((self.def.speed or 0.5) * 256 + 0.5)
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

            for i = 1, 2 do
                if not self.thrown[i] then
                    self.pin_phase[i] = self.pin_phase[i] + 128
                    if self.pin_phase[i] > 16 * 256 then
                        self.pin_phase[i] = 0
                    end
                    local theta = ((self.pin_phase[i] >> 4) & 0xFF) * 4
                    local s_val = sa3.int.sin24_8(theta)
                    if self.pin_phase[i] > 8 * 256 then
                        self.pin_qy[i] = self.qy - (s_val * 4 + 0x1200)
                    else
                        self.pin_qy[i] = self.qy - (s_val * 16 + 0x2000)
                    end
                end
                self.pin_qx[i] = self.qx + ((i == 1) and (8 * 256) or (-8 * 256))
            end
        end

        if math.abs(self.pin_phase[1] - self.pin_phase[2]) < 0x800 then
            if not self.thrown[1] and not self.thrown[2] then
                self.pin_phase[1] = 0
                self.pin_phase[2] = 0x800
            end
        end

        if player_in_front(self) then
            if not self.thrown[1] and self.pin_phase[1] == 0 then
                self.thrown[1] = true
                self.pin_phase[1] = 0x800
                spawn_juggling_pin(self, 1)
            elseif not self.thrown[2] and self.pin_phase[2] == 0 then
                self.thrown[2] = true
                self.pin_phase[2] = 0x800
                spawn_juggling_pin(self, 2)
            end
        end

        self:update_sprite()
        for i = 1, 2 do
            if not self.thrown[i] then
                self:sub_draw(i, self.pin_qx[i], self.pin_qy[i], {
                    flip_x = (i == 2),
                })
            end
        end

        if self.qx <= self.q_left or self.qx >= self.q_right then
            self.flip_x = not self.flip_x
        end
    end,

    on_defeat = function(self, attacker)
        for i = 1, 2 do
            if self.thrown[i] and self.active_projs[i] and self.active_projs[i].alive then
                self.active_projs[i]:destroy()
            end
        end
        return true
    end,
}
