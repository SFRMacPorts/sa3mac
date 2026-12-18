-- Takkon (id "takkon") — patrolling octopus badnik that drops ink bombs when a player is below.
-- Ported from src/game/sa3/enemies/takkon.c.

local function player_in_front(self)
    local range_x = self.def.detect_range_x or 100
    local players = sa3.players.list(true)
    local ex = sa3.int.i(self.qx)
    for i = 1, #players do
        local p = players[i]
        local px = sa3.int.i(p.x_q)
        local dx = self.flip_x and (px - ex) or (ex - px)
        if dx > 0 and dx < range_x then
            return true
        end
    end
    return false
end

local function spawn_takkon_proj(self)
    local proj_anim = self.def.projectile_anim or "takkon_proj"
    local p = sa3.projectiles.spawn({
        anim = proj_anim,
        qx = self.qx,
        qy = self.qy + 5 * 256,
        vx = 0,
        vy = self.def.projectile_speed_y or 3.0,
        oam_order = 19,
        priority = 2,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        pause_on_stage_pause = true,
        on_hit = function(proj, pl)
            proj.hit_player = true
            return false
        end,
        on_update = function(proj)
            if proj.exploding then
                proj:set_hitbox(1, -3, -4, 3, 4)
                if proj.anim_ended then
                    proj:destroy()
                end
                return
            end
            local res = proj:probe_floor(0, 0, 1)
            if proj.hit_player or res < 0 then
                proj:set_anim(proj_anim, 1, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.exploding = true
            end
        end,
    })
    if p then
        p:set_hitbox(1, -3, -4, 3, 4)
    end
end

return {
    anim = "takkon",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,
    detect_range_x = 100,
    projectile_anim = "takkon_proj",
    projectile_speed_y = 3.0,

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.dropped = false
        self.state = "patrol"
    end,

    on_update = function(self)
        if self.state == "patrol" then
            self:update_sprite()

            if not self.stage_paused then
                local q_step = math.floor((self.def.speed or 1.0) * 256 + 0.5)
                if self.flip_x then
                    if self.qx < self.q_right then
                        local nx = self.qx + q_step
                        self.qx = (nx > self.q_right) and self.q_right or nx
                    end
                else
                    if self.qx >= self.q_left then
                        local nx = self.qx - q_step
                        self.qx = (nx < self.q_left) and self.q_left or nx
                    end
                end

                if not self.dropped and player_in_front(self) then
                    self:set_anim("takkon", 1, false)
                    self.state = "shoot"
                    return
                end
            end

            if self.qx <= self.q_left or self.qx >= self.q_right then
                self.flip_x = not self.flip_x
                self.dropped = false
            end

        elseif self.state == "shoot" then
            local ended = self:update_sprite()
            if not self.stage_paused and ended then
                self:set_anim("takkon", 0, false)
                self.dropped = true
                spawn_takkon_proj(self)
                self.state = "patrol"
            end
        end
    end,
}
