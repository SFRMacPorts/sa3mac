-- Check CHARBOXES (CHARACTER_LUA_PLAN.md Step 3C2 item 12), the folder's script. Its definition files
-- have run before it: the characters in characters/charboxes/ (noglide.lua refused, odd.lua loaded
-- with a warning), the moves in moves/charboxes/ and the animations under sprites/. Here: the
-- refusals of case j and h, each message in the folder's storage, and a count of the enemies the
-- players defeat (case f). The check (sdl2.c) reads them and compares the messages with the
-- documented ones.

local build = require("lib.build")

local function refused(fn, ...)
    local ok, err = pcall(fn, ...)
    return not ok, ok and "" or tostring(err)
end

local function store(key, no, err)
    sa3.storage.set(key .. "_refused", no)
    sa3.storage.set("err_" .. key, err)
end

-- h: Knuckles' glide on a character without a glide shape
store("noglide", refused(sa3.characters.add, "charboxes.noglide2", build.glider("NOGLIDE2", 69, false)))
sa3.storage.set("noglide_absent", sa3.characters.info("charboxes.noglide") == nil and sa3.characters.info("charboxes.noglide2") == nil)

-- j: a size past its limit, an unknown shape name, an odd size (loads, rounded up, warned)
do
    local d = build.sized("TOOTALL", 70, { 12, 1100 }, { 12, 18 })
    store("size", refused(sa3.characters.add, "charboxes.tootall", d))

    d = build.sized("NOSHAPE", 71, { 12, 28 }, { 12, 18 })
    d.collision.crouch_low = { 12, 10 }
    store("shape", refused(sa3.characters.add, "charboxes.noshape", d))

    local odd = sa3.characters.get("charboxes.odd")
    local w = odd and (odd.collision.standing[1] or odd.collision.standing.width)
    sa3.storage.set("odd_loaded", odd ~= nil)
    sa3.storage.set("odd_width", w or 0)
end

-- j: a box edge past its limit, a collision size past its limit, and the old name, in an animation
store("edge", refused(sa3.animations.add, "charboxes.badedge", {
    pictures = "charboxes.crawler.plain",
    frames = { { picture = "1.png", time = 8, hurtbox = { -1025, -10, 4, 10 } } },
}))
store("anim_size", refused(sa3.animations.add, "charboxes.badsize", {
    pictures = "charboxes.crawler.plain",
    frames = { { picture = "1.png", time = 8, collision = { 2000, 20 } } },
}))
store("oldname", refused(sa3.animations.add, "charboxes.oldname", {
    pictures = "charboxes.crawler.plain",
    frames = { { picture = "1.png", time = 8, hitbox = { -6, -14, 6, 14 } } },
}))

-- f: the enemies the players defeat
local defeated = 0
sa3.storage.set("enemies_defeated", 0)
sa3.on("enemy_defeated", function(player, enemy)
    defeated = defeated + 1
    sa3.storage.set("enemies_defeated", defeated)
    sa3.storage.save()
end)

sa3.storage.save()
