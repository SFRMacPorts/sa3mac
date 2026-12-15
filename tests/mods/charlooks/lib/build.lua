-- Shared by this folder's character files and its main.lua (check CHARLOOKS): complete
-- definitions made from the game's own files, so that the fixture never falls behind the format.

local M = {}

local CAST = { "sonic", "cream", "tails", "knuckles", "amy" }

-- A copy of a game character's definition as its file gave it, for a new id: `number` is the
-- engine's slot of the game's five only, so a new character leaves it out.
function M.copy(id)
    local d = sa3.characters.get(id)
    d.number = nil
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
    return d
end

-- Every name the game's five fill in `field` ("animations" or "effects"), sorted.
function M.names(field)
    local seen, list = {}, {}
    for _, id in ipairs(CAST) do
        for name in pairs(sa3.characters.get(id)[field]) do
            if not seen[name] then
                seen[name] = true
                list[#list + 1] = name
            end
        end
    end
    table.sort(list)
    return list
end

-- The fixture's poses: one plain box of its own colour per kind of state (sprites/charlooks/).
function M.pose_for(slot)
    if slot:find("glide", 1, true) then
        return "charlooks.glide"
    elseif slot == "idle" or slot:find("^idle_") then
        return "charlooks.idle"
    elseif slot:find("^run") then
        return "charlooks.run"
    elseif slot == "corkscrew_run" then -- what a spring's launch shows
        return "charlooks.spring"
    elseif slot == "hit" or slot:find("^hit_") or slot:find("hurt", 1, true) then
        return "charlooks.hurt"
    elseif slot:find("spin", 1, true) or slot:find("jump", 1, true) then
        return "charlooks.spin"
    end
    return "charlooks.other"
end

-- Character charlooks.hero: a copy of Sonic's file with a pose of its own in every slot any of the
-- game's five fills (Knuckles' glide slots included) and in every effect slot, gliding on jump in
-- the air with Knuckles' move. `leave_out(slot)` true leaves that slot out (the refused file).
function M.hero(leave_out)
    local d = M.copy("sonic")
    d.name = "HERO"
    d.select_order = 50
    d.animations = {}
    for _, slot in ipairs(M.names("animations")) do
        if not (leave_out and leave_out(slot)) then
            d.animations[slot] = M.pose_for(slot)
        end
    end
    d.effects = {}
    for _, effect in ipairs(M.names("effects")) do
        d.effects[effect] = "charlooks.other"
    end
    d.abilities.jump_air = "knuckles.glide"
    d.abilities.can_glide = true
    d.abilities.can_climb = true
    for ev, cue in pairs(sa3.characters.get("knuckles").sounds) do
        if d.sounds[ev] == nil then
            d.sounds[ev] = cue
        end
    end
    -- the glide asks the character doing it for its own glide and climb shapes: Knuckles' sizes
    d.collision.glide = { 12, 12 }
    d.collision.climb = { 12, 20 }
    return d
end

-- The slots Knuckles' glide shows that Sonic's file does not fill.
function M.glide_only(slot)
    return slot:find("glide", 1, true) ~= nil and sa3.characters.get("sonic").animations[slot] == nil
end

-- Character charlooks.mono: one animation of its own in every slot and every effect slot.
function M.mono()
    local d = M.copy("sonic")
    d.name = "MONO"
    d.select_order = 51
    d.animations = {}
    for _, slot in ipairs(M.names("animations")) do
        d.animations[slot] = "charlooks.mono"
    end
    d.effects = {}
    for _, effect in ipairs(M.names("effects")) do
        d.effects[effect] = "charlooks.mono"
    end
    return d
end

return M
