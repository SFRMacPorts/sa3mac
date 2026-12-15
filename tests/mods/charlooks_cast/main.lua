-- Check CHARLOOKS, case e: the game's five are disabled and two characters are added, copies of
-- Sonic's and Tails' files under new ids (their animations by name). A new game starts with them,
-- in select order: charlooks.one leads, charlooks.two follows.
for _, id in ipairs({ "sonic", "cream", "tails", "knuckles", "amy" }) do
    sa3.characters.disable(id)
end

local function copy(from, name, order)
    local d = sa3.characters.get(from)
    d.number = nil
    d.name = name
    d.select_order = order
    return d
end
-- added in the other order than they are chosen: the select order decides, not the order of adding
-- a copy of Tails' file under a new id fills the slots every character but Tails needs (piggy_back,
-- hanging: the engine shows them by Tails' engine slot, which a new character does not have)
local two = copy("tails", "TWO", 1)
local sonic = sa3.characters.get("sonic")
two.animations.piggy_back = sonic.animations.piggy_back
two.animations.hanging = sonic.animations.hanging
sa3.characters.add("charlooks.two", two)
sa3.characters.add("charlooks.one", copy("sonic", "ONE", 0))
