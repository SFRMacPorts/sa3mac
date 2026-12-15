-- Stage script for Check 4C' (tests/mods/stage_audio_4c/stage.lua).
-- Demonstrates stage-scoped ambient and positional object loops on sa3.audio.
local audio = sa3.audio

local M = {
    ambient = nil,
    emitter = nil,
    emitter_x = 240,
    emitter_y = 80,
}

function M.on_load()
    audio.stage.set_active("stage_audio_4c.stage1")
    M.ambient = audio.play_ambient("stage_audio_4c.ambient", { volume = 0.4 })
    M.emitter = audio.play_positional("stage_audio_4c.emitter_loop", M.emitter_x, M.emitter_y, {
        volume = 0.8,
        min_distance = 80,
        max_distance = 360,
    })
end

function M.on_update()
    if M.emitter and M.emitter.playing then
        M.emitter_x = M.emitter_x + 2
        M.emitter:set_position(M.emitter_x, M.emitter_y)
    end
end

function M.on_unload()
    audio.stop_stage_loops(0)
    M.ambient = nil
    M.emitter = nil
end

return M
