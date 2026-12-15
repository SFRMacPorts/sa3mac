-- Check CHARLOOKS, case e (CHARACTER_LUA_PLAN.md Step 3C3 item 8): Sonic is disabled while this
-- folder is on. He is off the roster, but his definition, moves and animations stay readable by
-- name: charlooks.borrow is a copy of his file under a new id (his animations by name, his air dash
-- on jump in the air) and the check plays a stage with it. A new game takes the first two
-- characters in select order that are still on.
sa3.characters.disable("sonic")

local d = sa3.characters.get("sonic")
d.number = nil
d.name = "BORROW"
d.select_order = 60
if type(d.interactions) == "table" then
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
d.abilities.jump_air = "sonic.air_dash"
sa3.characters.add("charlooks.borrow", d)

local listed = false
for _, id in ipairs(sa3.characters.list()) do
    listed = listed or id == "sonic"
end
sa3.storage.set("sonic_off_roster", not listed and sa3.characters.get("sonic") ~= nil
    and sa3.characters.info("sonic").disabled_by == "charlooks.disable")
sa3.storage.save()
