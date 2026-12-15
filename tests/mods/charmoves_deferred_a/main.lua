-- Step 3C4 CHARMOVES case (g): binds a move not yet added until charmoves.deferred_b loads.
local d = sa3.characters.get("sonic")
d.number = nil
d.name = "DEFER"
d.abilities.attack_ground = "charmoves.later_move"
sa3.characters.add("charmoves.deferred_char", d)
