-- Interactables 125 and 126 (unused no-op placeholder entities).
-- 1:1 port of src/game/sa3/interactables/blank_sprite_marker.c.

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
    end,

    on_update = function(self)
    end,
}
