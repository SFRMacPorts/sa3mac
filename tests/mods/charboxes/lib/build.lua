-- Shared by this folder's character files and its main.lua (check CHARBOXES): complete definitions
-- made from the game's own files, so that the fixture never falls behind the format.

local M = {}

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

-- A copy of Sonic's file with its own name, place in the select screen and box sizes.
function M.sized(name, order, standing, curled)
    local d = M.copy("sonic")
    d.name = name
    d.select_order = order
    d.collision.standing = standing
    d.collision.curled = curled
    return d
end

-- Character charboxes.tall: Amy's animations (every slot her file fills), Sonic's moves and physics
-- (the slots of his moves that her file does not fill keep his), and a 12 x 36 box.
function M.tall(name, order)
    local d = M.copy("sonic")
    local amy = sa3.characters.get("amy")
    for slot, anim in pairs(amy.animations) do
        d.animations[slot] = anim
    end
    d.name = name
    d.select_order = order
    d.collision.standing = { 12, 36 }
    d.collision.curled = { 12, 24 }
    return d
end

-- Character charboxes.glider: Knuckles' glide on jump in the air, with a glide pose of its own in
-- every slot of Knuckles' that Sonic's file does not fill; its own glide and climb boxes.
-- `with_glide_box` false leaves the glide shape out (the refused file).
function M.glider(name, order, with_glide_box)
    local d = M.copy("sonic")
    for slot in pairs(sa3.characters.get("knuckles").animations) do
        if d.animations[slot] == nil then
            d.animations[slot] = "charboxes.glider.glide"
        end
    end
    d.name = name
    d.select_order = order
    d.abilities.jump_air = "knuckles.glide"
    d.abilities.can_glide = true
    d.abilities.can_climb = true
    for ev, cue in pairs(sa3.characters.get("knuckles").sounds) do
        if d.sounds[ev] == nil then
            d.sounds[ev] = cue
        end
    end
    if with_glide_box then
        d.collision.glide = { 20, 20 }
    end
    d.collision.climb = { 20, 32 }
    return d
end

return M
