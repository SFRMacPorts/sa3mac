-- Move charlooks.dance (check CHARLOOKS, case f): a Lua move with two slots of its own. It shows
-- the character's "wave", then its "twirl", and goes back to the ground state; the character
-- doing it fills both slots in its file. What it saw goes to the folder's storage.
local frames = 0
return {
    slots = { "wave", "twirl" },
    on_enter = function(player)
        frames = 0
        player:play("wave")
    end,
    on_update = function(player)
        frames = frames + 1
        if frames == 10 then
            sa3.storage.set("dance_first", player.animation)
        elseif frames == 30 then
            player:play("twirl")
        elseif frames == 40 then
            sa3.storage.set("dance_second", player.animation)
            sa3.storage.save()
        elseif frames >= 150 then
            player:set_state("ground")
        end
    end,
}
