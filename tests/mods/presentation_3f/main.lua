-- Step 3F PRESENTATION check fixture:
-- 1. Verifies "hud" and "results" screens are registered on sa3.screens.
-- 2. Overwrites HUD layout ring_pos via sa3.screens.overwrite("hud", ...).
-- 3. Adds a 6th character ("presentation_3f.prism") with underwater look and custom results_name width.

local hud_def = sa3.screens.get("hud")
assert(hud_def ~= nil, "presentation_3f: expected built-in 'hud' screen")
local results_def = sa3.screens.get("results")
assert(results_def ~= nil, "presentation_3f: expected built-in 'results' screen")

-- Overwrite HUD ring counter position (checked by 3F' frame inspection).
sa3.screens.overwrite("hud", {
    ring_pos = { x = 120, y = 40 },
})

local updated_hud = sa3.screens.get("hud")
assert(updated_hud ~= nil and updated_hud.ring_pos ~= nil, "presentation_3f: hud.ring_pos missing after overwrite")
assert(updated_hud.ring_pos.x == 120 and updated_hud.ring_pos.y == 40, "presentation_3f: hud.ring_pos overwrite did not stick")

-- Define a custom underwater look and a 6th character ("presentation_3f.prism") based on Sonic's definition.
sa3.looks.add("presentation_3f.underwater", {
    tint = { "#2878dc", 0.45 },
})

local sonic = sa3.characters.get("sonic")
if sonic ~= nil then
    sonic.number = nil
    sonic.name = "PRISM"
    sonic.select_order = 5
    sonic.unlocked = true
    if sonic.looks ~= nil then
        sonic.looks.underwater = "presentation_3f.underwater"
    end
    sa3.characters.add("presentation_3f.prism", sonic)
end
