-- Check CHARLOOKS (CHARACTER_LUA_PLAN.md Step 3C3 item 11), the folder's script. Its definition
-- files have run before it: characters/charlooks/hero.lua, mono.lua, folk.lua (its animations in
-- sprites/charlooks/folk/), noglide.lua (refused), moves/charlooks/dance.lua and the poses under
-- sprites/. Here: the refusals of case b and d, the overwrite of case d, the copy of Sonic of case
-- g and the team-up of case h. Each result is a true / false, and each refusal's message, in the
-- folder's storage; the check (sdl2.c) reads them and compares the messages with the documented
-- ones.

local build = require("lib.build")
local R = {}

local function refused(fn, ...)
    local ok, err = pcall(fn, ...)
    return not ok, tostring(err)
end

local function same(a, b)
    if type(a) ~= "table" or type(b) ~= "table" then
        return a == b
    end
    for k, v in pairs(a) do
        if not same(v, b[k]) then
            return false
        end
    end
    for k in pairs(b) do
        if a[k] == nil then
            return false
        end
    end
    return true
end

-- a: the hero is complete, every slot of the game's five filled with its own poses
do
    local hero = sa3.characters.get("charlooks.hero")
    local all = hero ~= nil
    for _, slot in ipairs(build.names("animations")) do
        all = all and hero.animations[slot] == build.pose_for(slot)
    end
    R.hero_loaded = all and hero.abilities.jump_air == "knuckles.glide"
    -- get gives every slot as the file wrote it: an animation id or { id, variant }
    local idle = sa3.characters.get("sonic").animations.idle
    R.get_gives_slots = idle == "sonic.idle" or (type(idle) == "table" and idle[1] == "sonic.idle")
end

-- b: the file without the glide slots was refused (the console has the message); a misspelt slot
do
    R.noglide_refused = sa3.characters.info("charlooks.noglide") == nil
    -- the same definition through add: the whole message (the console keeps only its start)
    local no, err = refused(sa3.characters.add, "charlooks.noglide2", build.hero(build.glide_only))
    R.noglide_refused = R.noglide_refused and no and sa3.characters.info("charlooks.noglide2") == nil
    sa3.storage.set("err_noglide", err)
    local bad = build.hero()
    bad.animations.idel = "charlooks.idle"
    local no, err = refused(sa3.characters.add, "charlooks.misspelt", bad)
    R.misspelt_refused = no and sa3.characters.info("charlooks.misspelt") == nil
    sa3.storage.set("err_misspelt", err)
end

-- d: a definition that leaves fields out; template; replace with a part; overwrite
do
    local no, err = refused(sa3.characters.add, "charlooks.bare", { name = "BARE" })
    R.bare_refused = no and sa3.characters.info("charlooks.bare") == nil
    sa3.storage.set("err_bare", err)

    local t = build.copy("sonic")
    t.name = "TMPL"
    t.template = "sonic"
    no, err = refused(sa3.characters.add, "charlooks.tmpl", t)
    R.template_refused = no and sa3.characters.info("charlooks.tmpl") == nil
    sa3.storage.set("err_template", err)

    local before = sa3.characters.get("charlooks.hero")
    no, err = refused(sa3.characters.replace, "charlooks.hero", { name = "PART" })
    R.replace_part_refused = no and same(sa3.characters.get("charlooks.hero"), before)
    sa3.storage.set("err_replace_part", err)

    sa3.characters.overwrite("charlooks.hero", { physics = { max_speed = 9 } })
    local want = before
    want.physics.max_speed = 9
    R.overwrite_one = same(sa3.characters.get("charlooks.hero"), want)

    local no1, err1 = refused(sa3.characters.overwrite, "charlooks.hero", { physics = sa3.none })
    local no2, err2 = refused(sa3.characters.overwrite, "charlooks.hero", { animations = { idle = sa3.none } })
    R.overwrite_incomplete_refused = no1 and no2 and same(sa3.characters.get("charlooks.hero"), want)
    sa3.storage.set("err_overwrite_field", err1)
    sa3.storage.set("err_overwrite_slot", err2)
    -- back to its own top speed: the stage run of case a compares nothing of it, but keep it plain
    sa3.characters.overwrite("charlooks.hero", { physics = { max_speed = sa3.characters.get("sonic").physics.max_speed } })

    local mono = sa3.characters.get("charlooks.mono")
    local only = mono ~= nil
    for _, v in pairs(mono and mono.animations or {}) do
        only = only and v == "charlooks.mono"
    end
    R.mono_loaded = only
end

-- f: the folder's animations are content of their own, named after the character. Its animations
-- from pictures alone (charlooks.folk.spin) are made after this main.lua, which may still name a
-- folder of poses as an animation's pictures; the check sees spin in C (its 3 poses, 6 frames each).
do
    local folk = sa3.characters.get("charlooks.folk")
    R.folk_loaded = folk ~= nil and folk.animations.idle == "charlooks.folk.idle" and folk.animations.twirl == "charlooks.folk.spin"
        and sa3.animations.info("charlooks.folk.idle") ~= nil and sa3.animations.info("charlooks.folk.wave") ~= nil
end

-- g: Sonic's file under a new id (copied from what the file gave, the engine's slot left out)
do
    local twin = sa3.characters.get("sonic")
    twin.number = nil
    twin.name = "TWIN"
    sa3.characters.add("charlooks.twin", twin)
    local back = sa3.characters.get("charlooks.twin")
    back.name = "SONIC"
    local sonic = sa3.characters.get("sonic")
    sonic.number = nil
    R.twin_is_sonic = same(back, sonic)
end

-- h: team-ups are fields of the characters; this changes only Tails' sound as Sonic's partner
do
    local gone = true
    for _, name in ipairs({ "register_interaction", "get_interaction", "remove_interaction" }) do
        local ok, v = pcall(function() return sa3.characters[name] end)
        gone = gone and (not ok or v == nil)
    end
    R.no_register_interaction = gone
    sa3.characters.overwrite("tails", { interactions = { sonic = { as_partner = { sounds = { jump = "se.spring" } } } } })
    local tails = sa3.characters.get("tails")
    R.tails_pair_sound = tails.interactions.sonic.as_partner.sounds.jump == "se.spring" and tails.interactions.anyone ~= nil
end

for k, v in pairs(R) do
    sa3.storage.set(k, v)
end
sa3.storage.save()
