-- Yukigasen (id "yukigasen") — snowman badnik that throws arcing snowballs.
-- Ported from src/game/sa3/enemies/yukigasen.c.
-- Supports right/left and normal/high-cooldown variants via data.map_id / data.cooldown / data.facing_right.

local function spawn_snowball(self)
    local dir = self.flip_x and 1 or -1
    local proj_anim = self.def.projectile_anim or "snowman_proj"
    local sb = sa3.projectiles.spawn({
        anim = proj_anim,
        qx = self.qx,
        qy = self.qy - 24 * 256,
        qvx = 0,
        qvy = 0,
        gravity = 0,
        oam_order = 19,
        priority = 1,
        hurt_players = true,
        destroy_on_hit = false,
        destroy_offscreen = false,
        pause_on_stage_pause = true,
        on_hit = function(proj, p)
            proj.hit_player = true
            return false
        end,
        on_update = function(proj)
            if proj.exploding then
                if proj.anim_ended then
                    proj:destroy()
                end
                return
            end
            if proj.stage_paused then
                return
            end
            local d = proj.sb_dir
            local base_vx = (d > 0) and ((d + 4) << 7) or ((d - 4) << 7)
            proj.sb_grav = proj.sb_grav + 16
            if d > 0 then
                proj.sb_unka = proj.sb_unka + d
            end
            local dx = base_vx + proj.sb_unka
            proj.qx = proj.qx + sa3.int.asr(dx, 1)
            proj.qy = proj.qy + proj.sb_grav
            local res = proj:probe_floor(0, 0, 1)
            if proj.hit_player or res < 0 then
                proj:set_anim(proj_anim, 1, false)
                proj.priority = 0
                proj.qvx = 0
                proj.qvy = 0
                proj.qgravity = 0
                proj.exploding = true
            end
        end,
    })
    if sb then
        sb.sb_dir = dir
        sb.sb_unka = dir * 1280
        sb.sb_grav = 0
    end
end

return {
    anim = "snowman",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    cooldown = 60,      -- YUKIGASEN_INITIAL_DELAY_SHORT = DURATION_FRAMES(0, 1)
    high_cooldown = 120, -- YUKIGASEN_INITIAL_DELAY_LONG = DURATION_FRAMES(0, 2)
    projectile_anim = "snowman_proj",

    on_spawn = function(self, data)
        local map_id = data and data.map_id or nil
        -- 22: right, 23: left, 24: right high cooldown, 25: left high cooldown
        local face_right
        if map_id ~= nil then
            face_right = (map_id == 22 or map_id == 24)
        elseif data and data.facing_right ~= nil then
            face_right = data.facing_right
        else
            face_right = true
        end
        self.flip_x = face_right and true or false
        self.keep_palette = true
        if data and data.cooldown ~= nil then
            self.max_cooldown = data.cooldown
        elseif map_id == 24 or map_id == 25 then
            self.max_cooldown = self.def.high_cooldown or 120
        else
            self.max_cooldown = self.def.cooldown or 60
        end
        self.cooldown_count = 0
        self.state = "throw"
    end,

    on_update = function(self)
        self:snap_to_floor()
        local ended = self:update_sprite()
        if self.stage_paused then
            return
        end

        if self.state == "throw" then
            self.keep_palette = true
            if ended then
                self:set_anim("snowman", 1, false)
                spawn_snowball(self)
                self.cooldown_count = 0
                self.state = "cooldown"
            end

        elseif self.state == "cooldown" then
            if ended then
                self.cooldown_count = self.cooldown_count + 1
            end
            if self.cooldown_count >= self.max_cooldown then
                self:set_anim("snowman", 0, false)
                self.cooldown_count = 0
                self.state = "throw"
            end
        end
    end,
}
