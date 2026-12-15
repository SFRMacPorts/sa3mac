-- Custom Lua enemy for Step 4B-2' fixture (id "enemies_4b2.test_drone" or "test_drone").

return {
    anim = "spinner",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 2,
    score = 200,
    speed = 1.25,
    fire_interval = 45,
    vulnerability = {
        top = true,
        bottom = true,
        left = true,
        right = true,
        cheese = true,
        invincible = true,
    },

    on_spawn = function(self, data)
        self.fire_timer = 0
        self.hits_taken = 0
        self.range = (data and data.range) or 48
    end,

    on_update = function(self)
        if self.stage_paused then
            return
        end

        local spd = self.def.speed or 1.25
        if self.flip_x then
            self.x = self.x + spd
            if self.x >= self.spawn_x + self.range then
                self.flip_x = false
            end
        else
            self.x = self.x - spd
            if self.x <= self.spawn_x - self.range then
                self.flip_x = true
            end
        end

        self.fire_timer = self.fire_timer + 1
        if self.fire_timer >= (self.def.fire_interval or 45) then
            local p, dist = sa3.players.nearest(self.x, self.y)
            if p and dist < 160 then
                local angle = self:angle_to(p.x, p.y)
                sa3.projectiles.spawn({
                    anim = "buzzer_proj",
                    x = self.x,
                    y = self.y,
                    angle = angle,
                    speed = 2.0,
                    oam_order = 19,
                    priority = 1,
                    hurt_players = true,
                    destroy_on_hit = true,
                    destroy_offscreen = true,
                })
            end
            self.fire_timer = 0
        end
    end,

    on_damage = function(self, source, amount)
        self.hits_taken = (self.hits_taken or 0) + (amount or 1)
        return true
    end,

    on_defeat = function(self, attacker)
        return true -- run default explosion + animal + enemy_defeated event
    end,
}
