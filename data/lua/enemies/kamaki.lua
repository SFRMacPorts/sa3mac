-- Kamaki (id "kamaki") — floor/ceiling mantis badnik that throws twin rotating sickles.
-- Ported from src/game/sa3/enemies/kamaki.c.

local function spawn_sickles(self)
    local off = self.flip_x and 6 or -6
    local dy = self.on_ceiling and 32 or -32
    local base_qx = self.qx + off * 256
    local base_qy = self.qy + dy * 256
    local on_ceil = self.on_ceiling

    for i = 1, 2 do
        local is_right = (i == 2)
        sa3.projectiles.spawn({
            anim = self.def.projectile_anim or "kamaki_proj",
            qx = base_qx + (is_right and 8 * 256 or -8 * 256),
            qy = base_qy,
            qvx = is_right and 128 or -128,
            qvy = on_ceil and 0x200 or -0x200,
            qgravity = on_ceil and -0x10 or 0x10,
            rotation = is_right and 0x100 or 0,
            rot_scale = true,
            rot_scale_slot = is_right and 11 or 10,
            rot_scale_double = true,
            oam_order = 19,
            priority = 1,
            hurt_players = true,
            destroy_on_hit = false,
            destroy_offscreen = false,
            pause_on_stage_pause = true,
            on_update = function(proj)
                if not proj.stage_paused then
                    proj.rotation = (proj.rotation + 64) & 0x3FF
                end
                local sx = sa3.int.i(proj.qx) - sa3.camera.x
                local sy = sa3.int.i(proj.qy) - sa3.camera.y
                if sx < 0 or sx > sa3.camera.view_width or sy > sa3.camera.view_height then
                    proj:destroy()
                end
            end,
        })
    end
end

return {
    anim = "kamaki",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    idle_frames = 120,
    fire_frame = 97, -- 0x61
    projectile_anim = "kamaki_proj",

    on_spawn = function(self, data)
        local flags = (data and data.flags) or 0
        self.on_ceiling = (flags & 0x10) ~= 0
        if self.on_ceiling then
            self.flip_y = true
            self.auto_collide = false
        end
        self.timer = 0
        self.state = "idle"
    end,

    on_update = function(self)
        if self.on_ceiling then
            self:snap_to_ceiling()
        else
            self:snap_to_floor()
        end

        local ended = self:update_sprite()
        if self.on_ceiling then
            local qy = self.qy
            self.qy = qy + 4096
            self:check_players()
            if self.alive and not self.defeated then
                self.qy = qy
            else
                return
            end
        end
        if self.stage_paused then
            return
        end

        if self.state == "idle" then
            if ended then
                self:set_anim("kamaki", 0, true)
            end
            self.timer = self.timer + 1
            if self.timer >= (self.def.idle_frames or 120) then
                self:set_anim("kamaki", 1, true)
                self.timer = 0
                self.state = "slash"
            end

        elseif self.state == "slash" then
            self.timer = self.timer + 1
            if self.timer == (self.def.fire_frame or 97) then
                spawn_sickles(self)
            end
            if ended then
                self:set_anim("kamaki", 2, true)
                self.timer = 0
                self.state = "recover"
            end

        elseif self.state == "recover" then
            if ended then
                self:set_anim("kamaki", 0, true)
                self.timer = 0
                self.state = "idle"
            end
        end
    end,
}
