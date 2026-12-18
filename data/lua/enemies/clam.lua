-- Clam (id "clam") — floor/ceiling turret clam that opens and fires 3 pearl projectiles.
-- Ported from src/game/sa3/enemies/clam.c.

local function player_in_range(self)
    local range = (self.def and self.def.detect_range) or 120
    local wx = sa3.int.i(self.qx)
    local players = sa3.players.list(true)
    for i = 1, #players do
        local p = players[i]
        local px = sa3.int.i(p.x_q)
        local dx = self.flip_x and (px - wx) or (wx - px)
        if dx > 0 and dx < range then
            return true
        end
    end
    return false
end

local function spawn_clam_projectile(self)
    local facing_right = self.flip_x
    local angle
    if facing_right then
        angle = self.on_ceiling and 0x120 or 0x60
    else
        angle = self.on_ceiling and 0xE0 or 0xA0
    end
    local idx = (angle & 0xFF) * 4
    local s_val = sa3.int.sin24_8(idx)
    local c_val = sa3.int.cos24_8(idx)
    local target_qx = s_val * 12
    local target_qy = c_val * 12
    if angle == 0x60 or angle == 0x120 then
        target_qx = target_qx + 0x200
    end

    local off_x = facing_right and 10 or -10
    local off_y = self.on_ceiling and 20 or -20
    local step_qx = sa3.int.asr(target_qx, 6) * 8
    local step_qy = sa3.int.asr(target_qy, 6) * 8

    sa3.projectiles.spawn({
        anim = self.def.projectile_anim or "clamp_proj",
        qx = self.qx + off_x * 256,
        qy = self.qy + off_y * 256,
        qvx = 0,
        qvy = 0,
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = true,
        pause_on_stage_pause = true,
        on_update = function(proj)
            if not proj.stage_paused then
                if proj.age == 1 then
                    proj.qvx = step_qx
                    proj.qvy = step_qy
                else
                    proj.total_dx = (proj.total_dx or 0) + step_qx
                    proj.total_dy = (proj.total_dy or 0) + step_qy
                    if math.abs(proj.total_dx) >= 140 * 256 and math.abs(proj.total_dy) >= 140 * 256 then
                        proj:destroy()
                    end
                end
            end
        end,
    })
end

return {
    anim = "clamp",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    cooldown_frames = 120, -- 0x78
    shots_per_volley = 3,
    projectile_anim = "clamp_proj",

    on_spawn = function(self, data)
        local flags = (data and data.flags) or 0
        self.on_ceiling = (flags & 0x10) ~= 0
        if self.on_ceiling then
            self.flip_y = true
        end
        self.cooldown = 0
        self.shot_count = 0
        self.state = "closed"
    end,

    on_update = function(self)
        if self.on_ceiling then
            self:snap_to_ceiling()
        else
            self:snap_to_floor()
        end

        local ended = self:update_sprite()
        if self.stage_paused then
            return
        end

        if self.state == "closed" then
            if self.cooldown == 0 and player_in_range(self) then
                self:set_anim("clamp", 1, true)
                self.shot_count = 0
                self.state = "fire"
            elseif self.cooldown > 0 then
                self.cooldown = self.cooldown - 1
            end

        elseif self.state == "fire" then
            if ended then
                local shots = self.def.shots_per_volley or 3
                if self.shot_count >= shots then
                    self:set_anim("clamp", 2, true)
                    self.state = "closing"
                else
                    self:set_anim("clamp", 3, true)
                    spawn_clam_projectile(self)
                    self.shot_count = self.shot_count + 1
                end
            end

        elseif self.state == "closing" then
            if ended then
                if self.shot_count >= (self.def.shots_per_volley or 3) + 1 then
                    self:set_anim("clamp", 0, true)
                    self.cooldown = self.def.cooldown_frames or 120
                    self.shot_count = 0
                    self.state = "closed"
                else
                    self:set_anim("clamp", 4, true)
                    self.shot_count = self.shot_count + 1
                end
            end
        end
    end,
}
