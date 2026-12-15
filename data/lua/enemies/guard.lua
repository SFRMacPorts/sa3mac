-- Guard (id "guard") — patrolling robot formation (up to 3 guards) that lob explosive bombs.
-- Ported from src/game/sa3/enemies/guard.c.

local function spawn_guard_bomb(self)
    local dir = self.flip_x and 1 or -1
    local dx = (dir > 0) and ((dir + 4) << 7) or ((dir - 4) << 7)
    dx = dx + dir
    local qvx = sa3.int.asr(dx, 1)

    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "guard_proj",
        qx = self.qx + dir * 16 * 256,
        qy = self.qy - 27 * 256,
        qvx = qvx,
        qvy = -512,
        gravity = 0.0625, -- 16 / 256
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        pause_on_stage_pause = true,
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
            local res = proj:probe_floor(0, 0, 1)
            if res < 0 then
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
    anim = "guard",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 2.0,
    projectile_anim = "guard_proj",

    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 0
        local flags = (data and data.flags) or 0
        self.auto_despawn = false

        if not (data and data.is_sub) then
            local active = {}
            for idx = 0, 2 do
                if (flags & (1 << idx)) == 0 then
                    active[#active + 1] = idx
                end
            end
            if #active == 0 then
                self:destroy(false)
                return
            end
            local base_qx = self.qx
            local base_y = self.y
            self.qx = base_qx + active[1] * 16 * 256
            for i = 2, #active do
                sa3.enemies.spawn("guard", (base_qx / 256.0) + active[i] * 16, base_y, {
                    is_sub = true,
                    offset_x = ox,
                    width = w,
                    flags = flags,
                })
            end
        else
            self.flip_x = (flags & 0x8) ~= 0
        end

        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
        self.step_timer = 0
        self.fired = false
        self.state = "walk"
    end,

    on_update = function(self)
        self:snap_to_floor()
        local ended = self:update_sprite()

        self.step_timer = self.step_timer + 1
        if ended or self.step_timer > 29 then
            self.step_timer = 0
        end

        if self.stage_paused then
            return
        end

        if self.step_timer > 20 then
            local q_step = math.floor((self.def.speed or 2.0) * 256 + 0.5)
            if self.flip_x then
                local nx = self.qx + q_step
                self.qx = (nx > self.q_right) and self.q_right or nx
            else
                local nx = self.qx - q_step
                self.qx = (nx < self.q_left) and self.q_left or nx
            end
        end

        if self.state == "shoot" and self.step_timer == 29 and not self.fired then
            spawn_guard_bomb(self)
            self.fired = true
        end

        if self.flip_x then
            if self.qx >= self.q_right then
                self.flip_x = false
            end
        else
            if self.qx <= self.q_left then
                self.flip_x = true
            end
        end

        if ended then
            if self.state == "walk" then
                self:set_anim("guard", 1, true)
                self.step_timer = 0
                self.state = "shoot"
            else
                self:set_anim("guard", 0, true)
                self.fired = false
                self.state = "walk"
            end
        end
    end,
}
