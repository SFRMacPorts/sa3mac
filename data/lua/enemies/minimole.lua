-- Minimole (id "minimole") — burrowing mole badnik with dirt mound that leaps out when a player nears.
-- Ported from src/game/sa3/enemies/minimole.c.

local function player_in_range(self)
    local range = self.def.detect_range or 100
    local players = sa3.players.list(true)
    local ex = sa3.int.i(self.qx)
    for i = 1, #players do
        if math.abs(sa3.int.i(players[i].x_q) - ex) < range then
            return true
        end
    end
    return false
end

return {
    anim = "minimole",
    variant = 0,
    oam_order = 19,
    priority = 2,
    hp = 1,
    score = 100,
    jump_height = 64,
    detect_range = 100,
    cooldown_frames = 60,

    on_spawn = function(self, data)
        self.auto_collide = false
        self.flip_x = false
        self.sprite_offset_y = 20
        self.mound_qx = self.qx
        self.mound_qy = self.qy
        self.mound_fs = 0
        self.arc_phase = 0
        self.cooldown = 0
        self.state = "burrow"
        self:sub_init(1, "minimole", 2, 18, 1)
    end,

    on_update = function(self)
        local function check_mole_players()
            local qy = self.qy
            self.qy = qy + 20 * 256
            self:check_players()
            if self.alive and not self.defeated then
                self.qy = qy
                return false
            end
            return true
        end

        if self.state == "burrow" then
            local mx, my, mfs = self:snap_to_floor_at(self.mound_qx, self.mound_qy, self.mound_fs)
            self.mound_qx, self.mound_qy, self.mound_fs = mx, my, mfs
            self:snap_to_floor(true)

            self:update_sprite()
            self:sub_draw(1, self.mound_qx, self.mound_qy)
            if check_mole_players() then return end

            if not self.stage_paused and player_in_range(self) then
                if self.cooldown == 0 then
                    self:set_anim("minimole", 0, false)
                    self.arc_phase = 0
                    self.state = "leap"
                else
                    self.cooldown = self.cooldown - 1
                end
            end

        elseif self.state == "leap" then
            self:update_sprite()
            self:sub_draw(1, self.mound_qx, self.mound_qy)
            if check_mole_players() then return end

            if not self.stage_paused then
                if self.arc_phase < 128 then
                    if self.arc_phase >= 48 and self.arc_phase <= 80 then
                        self.arc_phase = self.arc_phase + 1
                    else
                        self.arc_phase = self.arc_phase + 2
                    end

                    if self.arc_phase > 64 then
                        self:set_anim("minimole", 1, false)
                    end

                    local theta = (self.arc_phase & 0xFF) * 4
                    self.qy = self.qspawn_y - sa3.int.sin24_8(theta) * (self.def.jump_height or 64)
                    self.qx = self.qspawn_x
                else
                    self.arc_phase = 0
                    self.qy = self.qspawn_y + 20 * 256
                    self.cooldown = self.def.cooldown_frames or 60
                    self.state = "burrow"
                end
            end
        end
    end,
}
