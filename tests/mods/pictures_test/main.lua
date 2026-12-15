-- Check PICTURES: the renderer draws each sprite as one picture. Indexed and full-colour pictures
-- with a flip, a rotation and a scale, priority against another sprite, soft edges, a colour list,
-- every kind of look, and sprites across the water line (the check puts the line at row 142).
-- Everything is placed on the screen (world_space = false); the check reads the pixels.
-- The pictures are in sprites/picturestest/; the colour lists are files: colors/picturestest/list.pal
-- ("picturestest.list") and colors/picturestest/water.pal ("picturestest.water").

local results = { full_list_err = false, spawn_ok = false, map_answered = false }

local function load(name, extra)
    local def = { pictures = "picturestest", frames = { { picture = name .. ".png", origin = "center" } } }
    for k, v in pairs(extra or {}) do
        def[k] = v
    end
    local id = "picturestest." .. name .. (extra and extra.colors and "_listed" or "")
    sa3.animations.add(id, def)
    return id
end

local function spawn(anim, x, y, fields)
    local t = { anim = anim, x = x, y = y, world_space = false, speed = 0 }
    for k, v in pairs(fields or {}) do
        t[k] = v
    end
    return sa3.sprites.spawn(t)
end

-- a colour list on a full-colour picture is refused, and the message says what to do instead
local ok, err = pcall(sa3.animations.add, "picturestest.bad",
    { pictures = "picturestest", frames = { { picture = "orange.png" } }, colors = "picturestest.list" })
results.full_list_err = (not ok) and tostring(err):find("cannot be drawn with a colour list; give it a look instead", 1, true) ~= nil

local halves = load("halves", { colors = "picturestest.list" }) -- its own colours are white and grey; the list's red and green
local halvesFull = load("halves_full")
local red = load("red")
local grey = load("grey")
local orange = load("orange")
local soft = load("soft")
local water = "picturestest.water"

local lookDefs = {
    { replace = { ["#808080"] = "#00ff00" } },
    { tint = { "#0000ff", 1 } },
    { lighten = 0.5 },
    { darken = 0.5 },
    { flash = "#ff0000" },
    { alpha = 0.5 },
    {
        map = function(c)
            results.map_answered = true
            return c == "#808080" and "#ffff00" or c
        end,
    },
}
local looks = {}
for i, def in ipairs(lookDefs) do
    looks[i] = "picturestest.look" .. i
    sa3.looks.add(looks[i], def)
end

local sprites = {}
local function add(s)
    sprites[#sprites + 1] = s
end

sa3.on("stage_load", function()
    add(spawn(halves, 24, 30, { flip_h = true }))                       -- A: list, flipped
    add(spawn(halvesFull, 80, 30, { rotation = 90, scale = 2 }))         -- B: full colour, rotated, scaled
    add(spawn(red, 150, 30, { priority = 0, order = 31 }))               -- P: in front by priority...
    add(spawn(grey, 150, 30, { priority = 3, order = 0 }))               -- Q: ...though Q comes first
    add(spawn(soft, 200, 30))                                            -- S: half-clear pixels
    for i, look in ipairs(looks) do
        add(spawn(grey, 16 + (i - 1) * 34, 110, { look = look }))         -- one of each look, apart
    end
    add(spawn(halves, 50, 142, { underwater = water }))                  -- W: a list below the line
    add(spawn(orange, 86, 142, { underwater = { tint = { "#0000ff", 1 } } })) -- F: a look below the line
    add(spawn(red, 122, 142))                                            -- Z: the zone's water look
    local all = true
    for _, s in ipairs(sprites) do
        all = all and s.valid
    end
    results.spawn_ok = all and #sprites == 15
end)

sa3.on("frame_update", function()
    sa3.storage.set("results", results)
    sa3.storage.save()
end)
