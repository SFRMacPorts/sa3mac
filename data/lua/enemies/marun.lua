-- Marun (id "marun") — armadillo/pillbug badnik that curls up and rolls toward a nearby player.
-- Ported from src/game/sa3/enemies/marun.c.

local function player_in_range(self)
    local players = sa3.players.list(true)
    local ex = sa3.int.i(self.qx)
    local ey = sa3.int.i(self.qy)
    local detect_r = (self.def and self.def.detect_range) or 80
    for i = 1, #players do
        local p = players[i]
        local px = sa3.int.i(p.x_q)
        local py = sa3.int.i(p.y_q)
        local dx = self.flip_x and (px - ex) or (ex - px)
        if dx > 0 and dx < detect_r and py < (ey + detect_r) and py > (ey - 16) then
            return true
        end
    end
    return false
end

local function check_marun_collision(self)
    local hb0 = self:get_hitbox(0)
    local hb1 = self:get_hitbox(1)

    if self.curled then
        self:set_hitbox(0, -4, -4, 4, 4)
    else
        if hb0 then
            self:set_hitbox(0, hb0.left - 16, hb0.top - 16, hb0.right - 16, hb0.bottom - 16)
        end
        if hb1 then
            self:set_hitbox(1, hb1.left - 16, hb1.top - 16, hb1.right - 16, hb1.bottom - 16)
        end
    end

    self:check_players()
    local despawned = self:check_despawn()

    if self.curled then
        if hb0 then
            self:set_hitbox(0, hb0.left, hb0.top, hb0.right, hb0.bottom)
        else
            self:clear_hitbox(0)
        end
    else
        if hb0 then
            self:set_hitbox(0, hb0.left, hb0.top, hb0.right, hb0.bottom)
        end
        if hb1 then
            self:set_hitbox(1, hb1.left, hb1.top, hb1.right, hb1.bottom)
        end
    end
    return despawned
end

return {
    anim = "marrun",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    roll_frames = 360, -- DURATION_FRAMES(0, 6)

    on_spawn = function(self, data)
        self.auto_collide = false
        self.auto_despawn = false
        self.sprite_offset_y = 6
        self.roll_qspeed = 512 -- Q(2)
        self.fall_qy = 0
        self.roll_timer = 0
        self.curled = false
        self.hit_wall = false
        self.done_roll = false
        self.state = "idle"
    end,

    on_update = function(self)
        if self.state == "idle" then
            self:snap_to_floor(true)
            if not self.stage_paused then
                if (not self.hit_wall) and (not self.done_roll) and player_in_range(self) then
                    self:set_anim("marrun", 1, true)
                    self:clear_hitbox(0)
                    self:clear_hitbox(1)
                    self.curled = true
                    self.visible = false
                    self:update_sprite()
                    self.visible = true
                    self.state = "curl"
                    return
                end
            end
            if check_marun_collision(self) then
                return
            end
            self:update_sprite()

        elseif self.state == "curl" then
            self:snap_to_floor(true)
            local ended = self:update_sprite()
            if not self.stage_paused and ended then
                self:set_anim("marrun", 2, true)
                self.rot_scale = true
                self.rot_scale_slot = 10
                self.rot_scale_double = true
                self.rotation = 0
                self.sprite_offset_y = -11
                self.qx = self.qx - 16 * 256
                self:clear_hitbox(0)
                self:clear_hitbox(1)
                self.visible = false
                self:update_sprite()
                self.visible = true
                self.state = "roll"
            elseif check_marun_collision(self) then
                return
            end

        elseif self.state == "roll" then
            if self.direction < 0 then
                self.qx = self.qx + 0x100 + self.roll_qspeed
                self.rotation = (self.rotation + 16) & 0x3FF
            else
                self.qx = self.qx - (0x100 + self.roll_qspeed)
                self.rotation = (self.rotation - 16) & 0x3FF
            end

            local floor_dist = self:probe_floor(0, 0, 1)
            if floor_dist > 0 then
                self.qy = self.qy + 256
                if self:probe_floor(0, 0, 1) > 0 then
                    self.qy = self.qy + self.fall_qy
                    self.fall_qy = self.fall_qy + 0x20
                end
            else
                self.fall_qy = 0
                self:snap_to_floor(true)
            end

            if self.roll_qspeed > 0 then
                self.roll_qspeed = self.roll_qspeed - 4
            else
                self.roll_qspeed = 0
            end

            local wall_res
            if self.direction > 0 then
                wall_res = self:probe_wall(0, -8, 1, -8)
                if wall_res < 0 then
                    self.qx = self.qx - wall_res * 256 + 8 * 256
                    self.hit_wall = true
                    self.roll_qspeed = 0
                end
            else
                wall_res = self:probe_wall(8, -8, 1, 8)
                if wall_res < 0 then
                    self.qx = self.qx + wall_res * 256 - 8 * 256
                    self.hit_wall = true
                    self.roll_qspeed = 0
                end
            end

            if not self.stage_paused then
                self.roll_timer = self.roll_timer + 1
                if self.roll_timer > (self.def.roll_frames or 360) or wall_res < 0 then
                    self:set_anim("marrun", 3, true)
                    self:clear_hitbox(0)
                    self:clear_hitbox(1)
                    self.rot_scale = false
                    self.rotation = 0
                    self.sprite_offset_y = 6
                    self.flip_x = (self.direction < 0)
                    if self.direction > 0 then
                        self.qx = self.qx + 19 * 256
                    else
                        self.qx = self.qx + 13 * 256
                    end
                    self.visible = false
                    self:update_sprite()
                    self.visible = true
                    self.roll_timer = 0
                    self.roll_qspeed = 512
                    self.fall_qy = 0
                    self.curled = false
                    self.done_roll = true
                    self.state = "uncurl"
                    return
                end
            end

            if check_marun_collision(self) then
                return
            end
            self:update_sprite()

        elseif self.state == "uncurl" then
            if not self.hit_wall then
                self:snap_to_floor(true)
            end
            local ended = self:update_sprite()
            if ended then
                self:set_anim("marrun", 0, true)
                self:clear_hitbox(0)
                self:clear_hitbox(1)
                self.visible = false
                self:update_sprite()
                self.visible = true
                self.rotation = 0
                self.roll_timer = 0
                self.roll_qspeed = 512
                self.fall_qy = 0
                self.state = "idle"
            elseif check_marun_collision(self) then
                return
            end
        end
    end,
}
