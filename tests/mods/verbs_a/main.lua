-- Check VERBS, folder 1 of 2 (tests/mods/verbs_b loads after it): every verb on every kind of
-- content (docs/MODDING_LUA.md chapter 1), on this folder's own content and on the game's.
--
-- This folder's files: sprites/verbs/anim/1.png and 2.png (the pictures of animation verbs.anim),
-- colors/verbs/shared.lua (colour list verbs.shared), looks/verbs/glow.lua (look verbs.glow) and,
-- put there by the check, cues/verbs/beep.wav (sound cue verbs.beep, a generated tone).
-- Each result is a true/false the check reads from this folder's storage.

local R = {}

local function fails_with(text, fn, ...)
    local ok, err = pcall(fn, ...)
    return (not ok) and tostring(err):find(text, 1, true) ~= nil
end

local function listed(kind, id)
    for _, v in ipairs(kind.list()) do
        if v == id then
            return true
        end
    end
    return false
end

local function quiet() end

-- 1. add: new content of every kind
local sixteen = { [0] = "#000000" }
for i = 1, 15 do
    sixteen[i] = string.format("#%02x%02x%02x", i * 16, i * 8, 248 - i * 16)
end
sa3.colors.add("verbs.cols", sixteen)
sa3.looks.add("verbs.one", { flash = "#ffffff" })
sa3.animations.add("verbs.anim", {
    origin = { 16, 16 },
    frames = { { picture = "1.png", time = 6 }, { picture = "2.png", time = 6 } },
})
sa3.animations.add("verbs.painted", {
    pictures = "verbs.anim",
    colors = "verbs.cols",
    frames = { { picture = "1.png", origin = { 16, 16 } } },
})
sa3.moves.add("verbs.hover", { on_update = quiet, on_exit = quiet })
-- a character is a complete definition: a copy of Sonic's file (as loaded) with its changes
local runner = sa3.characters.get("sonic")
runner.number = nil
runner.name = "RUNNER"
runner.physics.max_speed = 6
sa3.characters.add("verbs.runner", runner)

R.add_new = listed(sa3.colors, "verbs.cols") and listed(sa3.looks, "verbs.one") and listed(sa3.animations, "verbs.anim")
    and listed(sa3.moves, "verbs.hover") and listed(sa3.characters, "verbs.runner") and listed(sa3.audio, "verbs.beep")
    and sa3.colors.info("verbs.shared").added_by == "verbs.a" and sa3.looks.info("verbs.glow").file ~= nil
    and sa3.audio.info("verbs.beep").added_by == "verbs.a"

-- 2. add on an id that is taken: an error naming the folder that holds it
R.add_taken = fails_with("'sonic' is taken: vanilla added it (replace or overwrite changes it)", sa3.characters.add, "sonic", runner)
    and fails_with("'se.jump' is taken: vanilla added it", sa3.audio.add, "se.jump", { file = "cues/verbs/beep.wav" })
    and fails_with("'ring' is taken: vanilla added it", sa3.animations.add, "ring", { same_as = "verbs.anim" })
    and fails_with("'sonic.normal' is taken: vanilla added it", sa3.colors.add, "sonic.normal", { [0] = "#000000" })
    and fails_with("'verbs.cols' is taken: verbs.a added it", sa3.colors.add, "verbs.cols", { [0] = "#000000" })
    and fails_with("'verbs.one' is taken: verbs.a added it", sa3.looks.add, "verbs.one", { flash = "#000000" })
    and fails_with("'verbs.hover' is taken: verbs.a added it", sa3.moves.add, "verbs.hover", { on_update = quiet })

-- 3. replace and overwrite of content nobody added
R.missing = fails_with("there is no look 'verbs.nope' to overwrite (add makes one)", sa3.looks.overwrite, "verbs.nope", { lighten = 0.1 })
    and fails_with("there is no move 'verbs.nope' to replace (add makes one)", sa3.moves.replace, "verbs.nope", { on_update = quiet })
    and fails_with("there is no sound cue 'verbs.nope'", sa3.audio.disable, "verbs.nope")

-- 4. overwrite changes one field only
sa3.characters.overwrite("sonic", { physics = { max_speed = 8 } })
local sonic = sa3.characters.get("sonic")
R.overwrite_one = sonic.physics.max_speed == 8 and sonic.physics.jump_force == 4.875 and sonic.name == "SONIC"
    and sonic.sounds["voice.hurt"] == "voice.sonic.whoa" and sa3.characters.info("sonic").changed["physics.max_speed"] == "verbs.a"
sa3.audio.overwrite("verbs.beep", { volume = 0.5 })
local beep = sa3.audio.info("verbs.beep").sound
R.overwrite_sound = beep.volume == 0.5 and beep.file ~= nil and beep.file:find("beep.wav", 1, true) ~= nil and beep.error == nil
sa3.looks.add("verbs.two", { tint = { "#0000ff", 0.5 }, alpha = 0.5 })
sa3.looks.overwrite("verbs.two", { alpha = 0.25 })
R.overwrite_look = sa3.looks.get("verbs.two").alpha == 0.25 and sa3.looks.get("verbs.two").tint[1] == "#0000ff"
sa3.moves.overwrite("verbs.hover", { on_exit = function() end })
R.overwrite_move = sa3.moves.get("verbs.hover").on_update == quiet and sa3.moves.get("verbs.hover").on_exit ~= quiet

-- 5. a list is replaced whole: the animation shows one frame from now on, not one changed of two
sa3.animations.overwrite("verbs.anim", { frames = { { picture = "2.png", time = 30 } } })
R.list_whole = #sa3.animations.get("verbs.anim").frames == 1 and sa3.sprites.info("verbs.anim").frames == 1
    and sa3.animations.get("verbs.anim").origin[1] == 16

-- 6. one colour of a list, by its number
sa3.colors.overwrite("verbs.cols", { [3] = "#183058" })
local cols = sa3.colors.get("verbs.cols")
R.one_colour = cols[3] == "#183058" and cols[2] == sixteen[2] and cols[4] == sixteen[4] and cols[0] == "#000000" and #cols == 15

-- 7. sa3.none removes an optional field
sa3.animations.add("verbs.tinted", { pictures = "verbs.anim", colors = "verbs.cols", frames = { { picture = "1.png" } } })
sa3.animations.overwrite("verbs.tinted", { colors = sa3.none })
R.none_removes = sa3.animations.get("verbs.tinted").colors == nil and sa3.sprites.info("verbs.tinted").colors == nil

-- 8. an overwrite that would leave the content incomplete is refused, and the content stays as it was
R.incomplete = fails_with("an animation needs \"frames\" or \"variants\"", sa3.animations.overwrite, "verbs.anim", { frames = sa3.none })
    and fails_with("a move needs on_update", sa3.moves.overwrite, "verbs.hover", { on_update = sa3.none })
    and fails_with("a look needs at least one effect", sa3.looks.overwrite, "verbs.one", { flash = sa3.none })
    and fails_with("a colour list starts at colour [0]", sa3.colors.overwrite, "verbs.cols", { [0] = sa3.none })
    and sa3.sprites.info("verbs.anim").frames == 1 and sa3.moves.get("verbs.hover").on_update == quiet
    and sa3.looks.get("verbs.one").flash == "#ffffff"

-- 9. replace: a whole new definition under the same id
sa3.looks.replace("verbs.one", { darken = 0.75 })
R.replace = sa3.looks.get("verbs.one").darken == 0.75 and sa3.looks.get("verbs.one").flash == nil
    and sa3.looks.info("verbs.one").replaced_by == "verbs.a"

-- 10. get returns a copy: changing it changes nothing
local copy = sa3.characters.get("sonic")
copy.physics.max_speed = 99
copy.name = "COPY"
local colsCopy = sa3.colors.get("verbs.cols")
colsCopy[1] = "#ffffff"
R.get_copy = sa3.characters.get("sonic").physics.max_speed == 8 and sa3.characters.get("sonic").name == "SONIC"
    and sa3.colors.get("verbs.cols")[1] == sixteen[1]

-- 11. disable (of this folder's own and of the game's): gone from list() and from what the game
--     offers, get still reads it
sa3.moves.add("verbs.gone", { on_update = quiet })
sa3.moves.disable("verbs.gone")
sa3.audio.disable("se.ring_old")
R.disable = not listed(sa3.moves, "verbs.gone") and sa3.moves.get("verbs.gone") ~= nil
    and sa3.moves.info("verbs.gone").disabled_by == "verbs.a"
    and not listed(sa3.audio, "se.ring_old") and sa3.audio.get("se.ring_old") ~= nil

-- 12. two folders changing the same character: this folder's jump_force, verbs.b's name and a later jump_force
sa3.characters.overwrite("sonic", { physics = { jump_force = 5.0 } })

-- 13. digit-only animation id: no reserved numeric id space (Phase 3T Step T7)
sa3.animations.add("1234", {
    pictures = "verbs.anim",
    origin = { 16, 16 },
    frames = { { picture = "1.png", time = 6 } },
})
local dInfo = sa3.sprites.info("1234")
R.digit_anim_id = listed(sa3.animations, "1234")
    and sa3.animations.get("1234") ~= nil
    and dInfo ~= nil and dInfo.frames == 1
    and sa3.animations.info("1234").added_by == "verbs.a"

for k, v in pairs(R) do
    sa3.storage.set(k, v)
end
sa3.storage.save()
