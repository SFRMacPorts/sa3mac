-- Ginpe (id "ginpe") — patrolling penguin badnik that fires arcing ice projectiles every 90 frames.
-- Ported from src/game/sa3/enemies/ginpe.c.

local function spawn_ginpe_projectile(self)
    local moving_right = self.flip_x and 0 or 1
    local r5
    if moving_right > 0 then
        r5 = sa3.int.asr((moving_right + 4) * 256, 1)
    else
        r5 = sa3.int.asr((moving_right - 4) * 256, 1)
    end
    r5 = r5 + moving_right
    local qvx = sa3.int.asr(r5, 1)

    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "ginpe_proj",
        qx = self.qx,
        qy = self.qy - 22 * 256,
        qvx = qvx,
        qvy = -512,
        gravity = 0.0625, -- 0x10 / 256
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        on_hit = function(proj, p)
            if not proj.exploding then
                proj:set_anim("condor_proj_explosion", 0, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.qgravity = 0
                proj.exploding = true
            end
            return false
        end,
        on_update = function(proj)
            if proj.exploding then
                if proj.anim_ended then
                    proj:destroy()
                end
                return
            end
            if proj:check_cam_range() then
                proj:destroy()
            end
        end,
    })
end

return {
    anim = "ginpe",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 0.5,
    fire_interval = 90,
    projectile_anim = "ginpe_proj",

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        self.keep_palette = true
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.fire_timer = 0
        self.state = "walk"
    end,

    on_update = function(self)
        self.keep_palette = true
        if self.state == "walk" then
            self:snap_to_floor(true)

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
            end

            self:update_sprite()

            if self.qx <= self.q_left or self.qx >= self.q_right then
                self:set_anim("ginpe", 1, false)
                self.state = "turn"
            else
                self.fire_timer = self.fire_timer + 1
                if self.fire_timer >= (self.def.fire_interval or 90) then
                    spawn_ginpe_projectile(self)
                    self.fire_timer = 0
                end
            end

        elseif self.state == "turn" then
            local ended = self:update_sprite()
            if ended then
                self.flip_x = not self.flip_x
                self:set_anim("ginpe", 0, false)
                self.state = "walk"
            end
        end
    end,
}
