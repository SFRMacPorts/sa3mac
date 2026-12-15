-- Fixture for check CHARS: a sixth character, a test input (not an example). Its id is its path:
-- characters/chartest/runner.lua is "chartest.runner".
-- A character file is a complete definition. This one starts from Sonic's file as the game loaded
-- it (sa3.characters.get gives every field, his animations by name included, so it shows his
-- poses) and changes what the check measures; `number` is the engine's slot of the game's five only.

local jumped_twice = {}

local d = sa3.characters.get("sonic")
d.number = nil
d.name = "RUNNER"
d.select_order = 5
if d.interactions ~= nil then
    for _, entry in pairs(d.interactions) do
        if type(entry) == "table" then
            entry.moves = nil
            if type(entry.as_leader) == "table" then
                entry.as_leader.moves = nil
            end
            if type(entry.as_partner) == "table" then
                entry.as_partner.moves = nil
            end
        end
    end
end

-- The check measures both: the top speed on the ground and the jump's first speed.
d.physics.max_speed = 6.5
d.physics.jump_force = 5.25

-- Jump pressed in mid-air: a second jump at exactly 6 px per frame, implemented as a Lua move.
sa3.moves.add("chartest.double_jump", {
    on_enter = function(player)
        if not jumped_twice[player.index] then
            jumped_twice[player.index] = true
            player.speed_y = -6
        end
        player:set_state("shared.spin_jump_rise")
    end,
    on_update = function(player)
        player:set_state("shared.spin_jump_rise")
    end,
})

d.abilities.jump_air = "chartest.double_jump"

d.on_update = function(player)
    if not player.in_air then
        jumped_twice[player.index] = false
    end
end

return d
