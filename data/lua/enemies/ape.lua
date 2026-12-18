-- Ape (id "ape") — vine-swinging monkey badnik that throws bouncing projectiles.
-- Ported from src/game/sa3/enemies/ape.c.
-- Supports both ape_0 (initial_angle = 0xC0) and ape_1 (initial_angle = 0x40).

local function detect_player(self)
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local dir = self:angle_to(p.x, p.y)
        if self.flip_x then
            if (((dir - 769) & 0xFFFF) < 255) or (((dir - 1) & 0xFFFF) < 255) then
                return true
            end
        else
            if ((dir - 257) & 0xFFFF) < 511 then
                return true
            end
        end
    end
    return false
end

local function draw_vine(self)
    local qx, qy = self.qx, self.qy
    local qsx, qsy = self.qspawn_x, self.qspawn_y
    local dx = sa3.int.asr(qsx - qx, 6)
    local dy = sa3.int.asr(qsy - qy, 6)
    for i = 0, 4 do
        local ix16 = i * 16
        self:sub_draw(1, qx + dx * ix16, qy + dy * ix16)
    end
end

local function spawn_ape_projectile(self)
    local dir = self.flip_x and 1 or -1
    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "unnamed.1172",
        qx = self.qx + dir * 5 * 256,
        qy = self.qy,
        qvx = dir * 128,
        qvy = -512,
        gravity = 0.125,
        oam_order = 18,
        priority = 0,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        pause_on_stage_pause = true,
        on_update = function(proj)
            if proj.exploding then
                if proj.anim_ended then
                    proj:destroy()
                end
                return
            end
            local res = proj:probe_floor(0, 0, 1)
            if res < 0 then
                proj.qy = proj.qy + res * 256
                proj.bounces = (proj.bounces or 0) + 1
                if proj.bounces >= 2 then
                    proj.bounces = 2
                    proj.qvx = 0
                    proj.qvy = 0
                    proj.qgravity = 0
                else
                    proj.qvy = -512
                end
            end
            if (proj.bounces or 0) ~= 0 and not proj.stage_paused then
                proj.bounce_age = (proj.bounce_age or 0) + 1
            end
            if (proj.bounces or 0) == 2 and (proj.bounce_age or 0) >= 60 then
                proj:set_anim("condor_proj_explosion", 0, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.qgravity = 0
                proj.exploding = true
            end
        end,
    })
end

return {
    anim = "ape",
    variant = 0,
    oam_order = 19,
    priority = 1,
    hp = 1,
    score = 100,
    swing_radius = 32,
    throw_cooldown = 120,
    projectile_anim = "unnamed.1172", -- ANIMATION_APE_PROJ

    on_spawn = function(self, data)
        local is_alt = data and (data.variant == 1 or data.map_id == 8)
        self.flip_x = false
        self.swing_angle = is_alt and 0x40 or 0xC0
        self.throw_delay = 22
        self.thrown = false
        self.last_throw_timer = 0
        self.state = "swing"
        self:sub_init(1, "ape", 2, 18, 1)
    end,

    on_update = function(self)
        if self.state == "swing" then
            if not self.stage_paused then
                local a = self.swing_angle
                if (a >= 45 and a < 84) or (a >= 173 and a < 212) then
                    a = a + 3
                else
                    a = a + 1
                end
                if a > 224 then
                    a = 32
                end
                if a >= 97 and a < 160 then
                    a = 160
                end
                self.swing_angle = a

                local d1 = (a - 1) & 0xFFFF
                local d2 = (a - 193) & 0xFFFF
                self.flip_x = (d1 <= 62) or (d2 <= 62)

                local theta = (a & 0xFF) * 4
                local r = self.def.swing_radius or 32
                self.qx = self.qspawn_x + sa3.int.cos24_8(theta) * r
                self.qy = self.qspawn_y + math.abs(sa3.int.sin24_8(theta) * r) - 10 * 256
            end

            self:update_sprite()
            draw_vine(self)

            local cd = self.def.throw_cooldown or 120
            if ((self.stage_timer - self.last_throw_timer) >= cd) and detect_player(self) then
                self:set_anim("ape", 1, false)
                self.throw_delay = 22
                self.thrown = false
                self.state = "throw"
            end

        elseif self.state == "throw" then
            local ended = self:update_sprite()
            draw_vine(self)
            if not self.stage_paused then
                if self.throw_delay < 0 and not self.thrown then
                    spawn_ape_projectile(self)
                    self.thrown = true
                else
                    self.throw_delay = self.throw_delay - 1
                end

                if ended then
                    self:set_anim("ape", 0, false)
                    self.last_throw_timer = self.stage_timer
                    self.throw_delay = 22
                    self.thrown = false
                    self.state = "swing"
                end
            end
        end
    end,
}
