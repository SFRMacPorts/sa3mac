-- Check VERBS, folder 2 of 2: loads after tests/mods/verbs_a and changes its content and the game's.
--
-- This folder's files colors/verbs/shared.lua and looks/verbs/glow.lua are at the same paths as
-- files of verbs_a: their definitions replace that folder's.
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

-- 1. verbs_a loaded first
R.order = sa3.colors.info("verbs.cols") ~= nil and sa3.colors.info("verbs.cols").added_by == "verbs.a"

-- 2. a definition file at the path of an earlier folder's file replaces that file's definition
local shared = sa3.colors.get("verbs.shared")
R.file_replaces = shared[1] == "#00ff00" and shared[3] == "#00ff00" and sa3.colors.info("verbs.shared").replaced_by == "verbs.b"
    and sa3.colors.info("verbs.shared").added_by == "verbs.a"
    and sa3.looks.get("verbs.glow").darken == 0.5 and sa3.looks.get("verbs.glow").tint == nil
    and sa3.looks.info("verbs.glow").replaced_by == "verbs.b"

-- 3. two folders change the same character: a field verbs_a left alone (both apply), and the field
--    verbs_a changed too (this folder loads later: its value is in force, and the Mods menu and the
--    console show the conflict)
sa3.characters.overwrite("sonic", { name = "VERBSONIC" })
sa3.characters.overwrite("sonic", { physics = { jump_force = 5.5 } })
local sonic = sa3.characters.get("sonic")
local changed = sa3.characters.info("sonic").changed
R.two_folders = sonic.name == "VERBSONIC" and sonic.physics.max_speed == 8 and sonic.physics.jump_force == 5.5
    and changed["physics.max_speed"] == "verbs.a" and changed["physics.jump_force"] == "verbs.b" and changed["name"] == "verbs.b"

-- 4. overwrite of a field of verbs_a's sound: its file stays verbs_a's
sa3.audio.overwrite("verbs.beep", { priority = 5 })
local beep = sa3.audio.info("verbs.beep").sound
R.overwrite_other_folder = beep.priority == 5 and beep.volume == 0.5 and beep.error == nil

-- 5. disable: a game character is no longer offered (get still reads it); a colour list verbs_a's
--    animation verbs.painted names (the console names both once everything has loaded)
sa3.characters.disable("amy")
sa3.colors.disable("verbs.cols")
R.disable = not listed(sa3.characters, "amy") and sa3.characters.get("amy") ~= nil and sa3.characters.get("amy").name == "AMY"
    and sa3.characters.info("amy").disabled_by == "verbs.b"
    and not listed(sa3.colors, "verbs.cols") and sa3.colors.get("verbs.cols")[0] == "#000000"

-- 6. once the game runs, the verbs refuse (run-time functions act on what is on screen)
local checked = false
sa3.on("frame_update", function()
    if checked then
        return
    end
    checked = true
    local needle = "the verbs work only while content loads"
    sa3.storage.set("after_start", fails_with(needle, sa3.colors.add, "verbs.late", { [0] = "#000000" })
        and fails_with(needle, sa3.characters.overwrite, "sonic", { name = "LATE" })
        and fails_with(needle, sa3.audio.disable, "se.jump")
        and fails_with(needle, sa3.animations.replace, "ring", { same_as = "verbs.anim" })
        and fails_with(needle, sa3.looks.add, "verbs.late", { darken = 0.5 })
        and fails_with(needle, sa3.moves.disable, "verbs.hover")
        and sa3.characters.get("sonic").name == "VERBSONIC")
    sa3.storage.save()
end)

for k, v in pairs(R) do
    sa3.storage.set(k, v)
end
sa3.storage.save()
