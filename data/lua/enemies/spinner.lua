-- Spinner (id "spinner") — stationary hovering badnik.
-- Ported from src/game/sa3/enemies/spinner.c (Step 4B-2a).

return {
    anim = "spinner",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 100,
    speed = 0.0, -- px/frame (0 in vanilla; mods may overwrite)

    on_spawn = function(self, data)
        -- Standard badnik collision & sprite drawing are handled automatically by Task_LuaEnemy.
        self.flip_x = false
    end,

    on_update = function(self)
        local spd = self.def.speed or 0.0
        if spd ~= 0.0 and not self.stage_paused then
            self.x = self.x + (self.flip_x and spd or -spd)
        end
    end,
}
