-- Yadokk (id "yadokk") — hermit-crab badnik that launches its shell straight up when a player nears.
-- Ported from src/game/sa3/enemies/yadokk.c.

local SHELL_VEL_TABLE = { 1, 1, 1, 1, 2, 2, 3, 4, 5, 6, 7, 0 }

local function player_in_front(self)
    local range = self.def.detect_range or 40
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

local function spawn_shell(self)
    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "yadokka",
        variant = 2,
        qx = self.qx,
        qy = self.qy,
        vx = 0,
        vy = 0,
        anim_speed = 2.0,
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        on_update = function(proj)
            local step = proj.q_step or 0
            if step < (10 * 256) then
                step = step + 64 -- Q(0.25)
                proj.q_step = step
            end
            local idx = (step >> 8) + 1
            local dy = SHELL_VEL_TABLE[idx] or 0
            proj.qy = proj.qy - ((dy * 256) >> 1)
            if proj:check_cam_range() then
                proj:destroy()
            end
        end,
    })
end

return {
    anim = "yadokka",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 1.0,
    detect_range = 40,
    projectile_anim = "yadokka",

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.keep_palette = true
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.shell_launched = false
        self.state = "walk"
    end,

    on_update = function(self)
        self.keep_palette = true
        if self.state == "walk" then
            self:snap_to_floor()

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
                self:set_anim("yadokka", self.shell_launched and 4 or 1, false)
                self.state = "turn"
            elseif not self.shell_launched and player_in_front(self) then
                self.shell_launched = true
                spawn_shell(self)
                self:set_hitbox(1, nil)
                self:set_anim("yadokka", 3, false)
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if not self.stage_paused and ended then
                self.flip_x = not self.flip_x
                self:set_anim("yadokka", self.shell_launched and 3 or 0, false)
                self.state = "walk"
            end
        end
    end,
}
