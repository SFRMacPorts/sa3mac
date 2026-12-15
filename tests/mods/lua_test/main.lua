-- Fixture for check LUA: the core hooks, HUD drawing, player and stage state, timers and storage.
-- The check reads what this mod did from the engine and from mod_data/luatest.main.json.

local C = sa3.constants

local frames = 0
local greeted = false

sa3.log("loaded (api " .. sa3.api_version .. ")")

sa3.on("frame_update", function()
    frames = frames + 1
end)

sa3.on("stage_load", function(level)
    greeted = false
    local visits = sa3.storage.get("stages_loaded", 0) + 1
    sa3.storage.set("stages_loaded", visits)
    sa3.log(("stage %d loaded (zone %d, act %d), %d stage loads so far"):format(level, sa3.stage.zone + 1, sa3.stage.act, visits))
end)

sa3.on("player_update", function(player)
    if not player.is_controlled then
        return
    end
    if not greeted then
        greeted = true
        player:give_rings(1) -- written stage state: the check finds the ring
        sa3.log(("player %d (character %s) starts at %.0f, %.0f"):format(player.index, tostring(player.character), player.x, player.y))
    end
    if sa3.input.held(C.BUTTON_L) and sa3.input.pressed(C.BUTTON_R) and not player.in_air then
        player:bounce(6)
    end
end)

-- The check counts pixels of PANEL in the HUD image.
local PANEL = sa3.rgb(16, 24, 64)
local BORDER = sa3.rgb(255, 208, 64)
local WHITE = sa3.rgb(255, 255, 255)
local BLACK = sa3.rgb(0, 0, 0)

sa3.on("hud_render", function(hud)
    if not sa3.stage.in_stage then
        return
    end
    local player = sa3.player()
    local text = ("LUA TEST  X %d  Y %d"):format(player.x // 1, player.y // 1)
    local w = hud:text_width(text) + 8
    local h = hud.font_height + 4
    local x = hud.width - w - 4
    local y = hud.height - h - 4
    hud:fill_rect(x, y, w, h, PANEL)
    hud:draw_rect(x, y, w, h, BORDER)
    hud:draw_text(x + 4, y + 2, text, WHITE, BLACK)
end)

sa3.on("checkpoint", function(player, x, y)
    sa3.console.info(("checkpoint at %d, %d"):format(x, y))
    sa3.camera.shake(2, 12)
end)

sa3.on("stage_clear", function(level, time, rings)
    sa3.console.info(("level %d cleared in %.2f s with %d rings"):format(level, time / 60, rings))
end)

sa3.on("stage_load", function()
    sa3.spawn(function()
        sa3.wait(180)
        if sa3.stage.in_stage then
            sa3.console.debug("three seconds into the stage")
        end
    end)
end)

sa3.export({
    frames = function() return frames end,
})

sa3.on("boot_save", function(save)
    sa3.log(("save loaded: %d zone(s) unlocked, emeralds 0x%02X"):format(save.unlocked_zones, save.collected_emeralds))
    return false
end)

-- Runs at the reset that takes the mod away: the check reads the frame count it stored.
sa3.on("shutdown", function()
    sa3.storage.set("last_session_frames", frames)
    sa3.storage.save()
end)
