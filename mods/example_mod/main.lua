-- Example Mod: a tour of the sa3 Lua API.
--
-- A mod is a folder (or .zip) with a mod.json and an entry script. The script
-- runs once when the mod is loaded and registers hooks with sa3.on(event, fn).
-- Every mod gets its own global environment; `require "lib.name"` loads
-- lib/name.lua from inside the mod folder.

local C = sa3.constants

-- lib-style modules live next to main.lua; this one registers a custom character.
local characters = require("characters")

local frames = 0
local greeted = false

sa3.log("loaded (api " .. sa3.api_version .. ")")

-- Runs once per game frame, whatever screen the game is on.
sa3.on("frame_update", function()
    frames = frames + 1
end)

-- Runs whenever a stage starts. `level` is the level id (see sa3.stage.level_id).
sa3.on("stage_load", function(level)
    greeted = false

    -- sa3.storage is this mod's own persistent data (mod_data/<mod id>.json).
    local visits = sa3.storage.get("stages_loaded", 0) + 1
    sa3.storage.set("stages_loaded", visits)

    sa3.log(("stage %d loaded (zone %d, act %d), %d stage loads so far"):format(level, sa3.stage.zone + 1, sa3.stage.act, visits))
end)

-- Runs once per frame for every active player, before the engine moves them.
-- Positions are world pixels, speeds are pixels per frame.
sa3.on("player_update", function(player)
    if not player.is_controlled then
        return
    end

    if not greeted then
        greeted = true
        player:give_rings(1) -- a welcome ring
        sa3.log(("player %d (character %d) starts at %.0f, %.0f"):format(player.index, player.character, player.x, player.y))
    end

    -- Hold L and press R to bounce: reads input, writes player state.
    if sa3.input.held(C.BUTTON_L) and sa3.input.pressed(C.BUTTON_R) and not player.in_air then
        player:bounce(6)
    end
end)

-- Runs while the frame is composed. `hud` is only valid inside this hook and
-- draws in native HUD pixels (hud.width x hud.height).
local PANEL = sa3.rgb(16, 24, 64)
local BORDER = sa3.rgb(255, 208, 64)
local WHITE = sa3.rgb(255, 255, 255)
local BLACK = sa3.rgb(0, 0, 0)

sa3.on("hud_render", function(hud)
    if not sa3.stage.in_stage then
        return
    end

    local player = sa3.player()
    local text = ("EXAMPLE MOD  X %d  Y %d"):format(player.x // 1, player.y // 1)
    local w = hud:text_width(text) + 8
    local h = hud.font_height + 4
    local x = hud.width - w - 4
    local y = hud.height - h - 4

    hud:fill_rect(x, y, w, h, PANEL)
    hud:draw_rect(x, y, w, h, BORDER)
    hud:draw_text(x + 4, y + 2, text, WHITE, BLACK)
end)

-- Stage events. Some can be answered: returning false from "player_hurt" would cancel the
-- hit, returning a number from "ring_gain" would change how many rings a pickup is worth.
sa3.on("checkpoint", function(player, x, y)
    sa3.console.info(("checkpoint at %d, %d"):format(x, y))
    sa3.camera.shake(2, 12) -- a small nudge: 2 pixels, fading out over 12 frames
end)

sa3.on("stage_clear", function(level, time, rings)
    sa3.console.info(("level %d cleared in %.2f s with %d rings"):format(level, time / 60, rings))
end)

-- Timers and tasks: sa3.after / sa3.every call a function later; a task (sa3.spawn) can
-- pause itself with sa3.wait(frames).
sa3.on("stage_load", function()
    sa3.spawn(function()
        sa3.wait(180)
        if sa3.stage.in_stage then
            sa3.console.debug("three seconds into the stage (F3 opens the mod console)")
        end
    end)
end)

-- Other mods can use what this mod exports: local ex = sa3.import("sa3mac.example_mod")
sa3.export({
    frames = function() return frames end,
})

-- Runs when the save file is loaded at boot. Return true if you changed it so
-- the game writes it back. (This example leaves the save alone.)
sa3.on("boot_save", function(save)
    sa3.log(("save loaded: %d zone(s) unlocked, emeralds 0x%02X"):format(save.unlocked_zones, save.collected_emeralds))
    return false
end)

-- Runs when the mod is unloaded (mods menu reload or game exit).
sa3.on("shutdown", function()
    sa3.storage.set("last_session_frames", frames)
    sa3.storage.save()
end)
