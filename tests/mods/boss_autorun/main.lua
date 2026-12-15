-- Step 4B-3e Autorunner Test Boss Fixture (20-wrap proof)
-- Exercises:
--   - Endless looping track region (`track = { loop_x0, loop_x1 }` / `set_loop_region`)
--   - Forced `"autorun"` move with forward/back limits, knockback/recovery, fall-behind hook
--   - Scroll-locked camera (`set_scroll`), screen-relative boss placement (`set_screen_pos`)
--   - Ring feed (`spawn_rings`) scrolling across wraps
--   - Pinch phase (faster scroll + pinch music) and defeat while running

local LOOP_X0 = 256
local LOOP_X1 = 1024
local SCROLL_P1 = 4.0
local SCROLL_P2 = 5.5

local metrics = {
    wraps_seen = 0,
    fall_behind_count = 0,
    hits_landed = 0,
    pinch_entered = false,
    defeated = false,
    position_glitch = false,
}

sa3.bosses.add("tests.autorun_boss", {
    style = "autorun",
    hp = 6,
    invuln_frames = 20,
    track = { loop_x0 = LOOP_X0, loop_x1 = LOOP_X1 },

    on_intro = function(self)
        self.timer = 0
        self.defeat_timer = 0
        self.last_wrap = 0

        sa3.bosses.set_loop_region(LOOP_X0, LOOP_X1)
        self:set_scroll(SCROLL_P1)
        self:set_autorun({
            scroll_speed = SCROLL_P1,
            min_screen_x = 24,
            max_screen_x = 180,
            fall_behind_x = -12,
            fly = false,
        })
        self:set_screen_pos(196, 84)
        self:set_music("mus.vs.boss")

        self:add_part("chassis", {
            ox = 0,
            oy = 0,
            hurtbox = { x1 = -18, y1 = -18, x2 = 18, y2 = 18 },
            attack = { x1 = -22, y1 = 12, x2 = 22, y2 = 22 },
            priority = 2,
        })
        self:add_part("thruster", {
            ox = 20,
            oy = 4,
            priority = 2,
        })

        self:spawn_rings({
            every = 75,
            pattern = "arc",
            count = 5,
            spacing = 22,
            y = 108,
            ahead = 24,
        })
    end,

    on_update = function(self)
        self.timer = self.timer + 1

        -- Verify wrap consistency across >= 20 wraps
        local region = sa3.bosses.get_loop_region()
        if region then
            if region.wrap_count > self.last_wrap then
                self.last_wrap = region.wrap_count
                metrics.wraps_seen = region.wrap_count
                -- Assert boss stayed locked to screen after wrap
                local rel_x = self.x - sa3.camera.x
                if math.abs(rel_x - self.screen_x) > 4.0 then
                    metrics.position_glitch = true
                end
            end
        end

        if self.defeated then
            -- Keep scrolling while boss explodes and drifts ahead
            self.defeat_timer = self.defeat_timer + 1
            self:set_screen_pos(self.screen_x + 1.2, self.screen_y - 0.3)
            if self.defeat_timer % 10 == 0 then
                self:play_sound("se.boss_explosion")
            end
            if self.defeat_timer >= 90 then
                self:destroy()
            end
            return
        end

        -- Approach and retreat oscillation in screen space
        local bob_x = 188 + math.sin(self.timer * 0.04) * 28
        local bob_y = 84 + math.cos(self.timer * 0.06) * 16
        self:set_screen_pos(bob_x, bob_y)

        -- Periodic screen-relative hazard shot
        local fire_interval = (self.phase >= 2) and 55 or 90
        if self.timer % fire_interval == 0 then
            self:spawn_projectile({
                screen_relative = true,
                x = bob_x - 16,
                y = bob_y + 4,
                vx = -3.0,
                vy = 0,
                radius = 8,
                life = 120,
            })
        end

        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        metrics.hits_landed = metrics.hits_landed + 1
        self:play_sound("se.boss_hit")
        if self.hp ~= nil and self.hp <= 3 and self.phase < 2 then
            self:set_phase(2)
        end
    end,

    on_phase_change = function(self, phase)
        if phase == 2 then
            metrics.pinch_entered = true
            self:set_scroll(SCROLL_P2, 0.05, SCROLL_P2)
            self:set_music("mus.vs.boss_pinch")
        end
    end,

    on_fall_behind = function(self, player)
        metrics.fall_behind_count = metrics.fall_behind_count + 1
        if player and player.set_state then
            player:set_state("autorun_hurt")
        end
    end,

    on_defeat = function(self)
        metrics.defeated = true
        self:play_sound("se.boss_explosion")
        self:set_music("mus.boss_clear")
    end,
})

sa3.export("get_metrics", function()
    return metrics
end)
