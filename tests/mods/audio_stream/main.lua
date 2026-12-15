-- Fixture of the AUDIOSTREAM check (AUDIO_PLAN.md R6'). The harness (RunHeadlessAudioStreamStep
-- in sdl2.c) plays a stage whose song is this mod's stage.ogg and tells this script what to do
-- next through the event "audiostream_step"; what the script saw goes back through storage. The
-- sound files are made by scripts/audio/gen_stream_test.py when the check runs, and the mod is
-- installed as a .zip.
local audio, music = sa3.audio, sa3.audio.music
local STAGE = "audiostream.stage"
local fails = {}
local function expect(ok, what)
    if not ok then
        fails[#fails + 1] = what
        print("[audiostream fixture] " .. what) -- in the check's log at once, should the report at the end not be reached
    end
end
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end
local function near(a, b, tolerance) return type(a) == "number" and math.abs(a - b) <= tolerance end

audio.add(STAGE, { file = "stage.ogg", stream = true, loop_start = 1.0, loop_end = 3.0 })
audio.add("audiostream.none", { file = "none.wav", stream = true, speed_up = "none" })
audio.add("audiostream.slow", { file = "slow.wav", stream = true, speed_up = { cue = "audiostream.fast" } })
audio.add("audiostream.fast", { file = "fast.wav", stream = true })
audio.add("audiostream.jingle", { file = "jingle.wav", stream = true, loop = false })
audio.add("audiostream.loopwav", { file = "loop.wav", stream = true, loop_start_samples = 4800, loop_end_samples = 19200 })
audio.add("audiostream.loopogg", { file = "loop.ogg", stream = true, loop_start = 0.1, loop_end = 0.4 })

local function sound(id) return audio.info(id).sound end
do
    local g = sound(STAGE)
    expect(g.kind == "stream" and g.stream == true and g.loop == true and g.rate == 44100 and g.channels == 2, "get(stage): kind, rate, channels")
    expect(g.loop_start_samples == 44100 and g.loop_end_samples == 132300 and near(g.loop_start, 1.0, 1e-6) and near(g.loop_end, 3.0, 1e-6),
           "get(stage): loop points")
    expect(g.speed_up == "tempo" and g.player == "bgm" and g.bus == "music" and g.file == "stage.ogg", "get(stage): speed_up, player, bus, file")
    g = sound("audiostream.slow")
    expect(type(g.speed_up) == "table" and g.speed_up.cue == "audiostream.fast" and g.frames == 96000 and g.loop_end_samples == 96000,
           "get(slow): speed_up cue, length")
    g = sound("audiostream.jingle")
    expect(g.loop == false and sound("audiostream.none").speed_up == "none", "get(jingle).loop, get(none).speed_up")
    g = sound("audiostream.loopwav")
    expect(g.loop_start_samples == 4800 and g.loop_end_samples == 19200 and g.frames == 24000 and g.rate == 48000, "get(loopwav)")
end

-- what cannot be a stream: each says why, and the cue is there and silent
do
    local function refused(id, def, ...)
        audio.add(id, def)
        local g = sound(id)
        local err = g and g.error
        local good = type(err) == "string" and g.silent == true
        for _, needle in ipairs({ ... }) do
            good = good and err:find(needle, 1, true) ~= nil
        end
        expect(good, id .. " should exist, silent, with its reason; got: " .. tostring(err))
    end
    refused("audiostream.bad_order", { file = "stage.ogg", stream = true, loop_start = 2.0, loop_end = 1.0 }, "bad loop points", "88200", "44100")
    refused("audiostream.bad_past", { file = "stage.ogg", stream = true, loop_end = 99.0 }, "bad loop points", "4365900")
    refused("audiostream.bad_empty", { file = "loop.wav", stream = true, loop_start_samples = 100, loop_end_samples = 100 }, "bad loop points", "24000")
    refused("audiostream.bad_aif", { file = "tone.aif", stream = true }, "unsupported format")
    refused("audiostream.bad_mp3", { file = "tone.mp3", stream = true }, "unsupported format")
    refused("audiostream.bad_missing", { file = "nope.ogg", stream = true }, "file not found")
    expect(raises(function() audio.add("audiostream.x", { file = "loop.wav", loop_start = 0.1, loop_end_samples = 100 }) end, "not both"),
           "loop points in two units should raise")
    expect(raises(function() audio.add("audiostream.x", { file = "loop.wav", speed_up = 3 }) end, "speed_up"), "speed_up = 3 should raise")
    expect(raises(function() audio.add("audiostream.x", { file = "loop.wav", stream = "yes" }) end, "stream"), "stream = \"yes\" should raise")
    expect(raises(function() music.tempo = 9 end, "0.25 to 4") and raises(function() music.volume = -1 end) and raises(function() music.speed = 2 end),
           "out-of-range or read-only writes to sa3.audio.music should raise")
    for _, id in ipairs({ "bad_order", "bad_past", "bad_empty", "bad_aif", "bad_mp3", "bad_missing" }) do
        audio.disable("audiostream." .. id) -- the Sound Test lists what is left
    end
end

-- added at start like every cue; the harness removes the unpacked copy before playing it
audio.add("audiostream.late", { file = "late.ogg", stream = true })

local loops, stopped, changes = {}, {}, {}
sa3.on("audio_loop", function(e) loops[e.cue] = (loops[e.cue] or 0) + 1 end)
sa3.on("audio_stop", function(e)
    local key = e.cue .. ":" .. e.reason
    stopped[key] = (stopped[key] or 0) + 1
end)
sa3.on("music_change", function(e) changes[#changes + 1] = (e.previous or "-") .. ">" .. (e.cue or "-") end)

-- the stage's song (Zone 1 Act 1) plays the .ogg in its place; until the harness says so (step 1)
-- the audio_play handler gives the stage its own song. From step 16 to 17 the handler makes the
-- 1-up start the stage clear jingle (a sequenced song of the game) instead.
local stage_song, one_up = "mus.route_99.act_1", "mus.1_up"
audio.overwrite(stage_song, { same_as = STAGE })
audio.overwrite(one_up, { file = "one_up.wav", stream = true, loop = false })
local stage_on, one_up_seq = false, false
sa3.on("audio_play", function(e)
    if e.requested == stage_song and not stage_on then return e.requested end
    if e.requested == one_up and one_up_seq then return "mus.stage_clear" end
end)

local saved
local function step(n, arg)
    if n == 1 then -- the stage's own song is the .ogg from here on
        stage_on = true
    elseif n == 2 then
        expect(music.current() == STAGE, "in the stage music.current() is " .. tostring(music.current()))
        expect(audio.is_playing(stage_song) and audio.is_playing(STAGE), "is_playing of the stage's song and of the stream")
        expect(music.position >= 0 and music.position < 3.0 and music.tempo == 1 and music.volume == 1 and music.speed == 1 and music.depth == 0
                   and music.paused == false,
               "music.position / tempo / volume / speed / depth / paused at rest")
        music.volume = 0.5
        expect(music.volume == 0.5, "music.volume after a write")
    elseif n == 3 then
        music.volume = 1
        music.tempo = 1.5
        expect(music.tempo == 1.5 and music.speed == 1.5, "music.tempo and speed after a write")
    elseif n == 4 then
        music.tempo = 1
        music.position = 2.0
        expect(near(music.position, 2.0, 0.01), "music.position after a write: " .. tostring(music.position))
    elseif n == 5 then
        music.pause()
        expect(music.paused == true and music.current() == STAGE and not audio.is_playing(STAGE), "music.pause()")
        saved = music.position
    elseif n == 6 then
        -- the sound goes down to silence over the frame after the pause, so it is one frame further on
        expect(music.paused == true and near(music.position, saved, 0.02), "still paused a second later, at the same place: " .. music.position .. ", was " .. saved)
        music.resume()
        expect(music.paused == false and audio.is_playing(STAGE), "music.resume()")
    elseif n == 7 then
        saved = music.position
        expect(music.push("audiostream.jingle") == true and music.depth == 1 and music.current() == "audiostream.jingle", "music.push(jingle)")
    elseif n == 8 then -- the jingle (0.6 s) has run out since
        local back = saved + arg / 60.0 -- arg: the frames the stage's song has played again
        if back >= 3.0 then back = back - 2.0 end
        expect(music.depth == 0 and music.current() == STAGE, "after the pushed jingle ended: depth " .. music.depth .. ", " .. tostring(music.current()))
        expect(near(music.position, back, 0.12), "the stage's song came back at " .. music.position .. ", expected about " .. back)
        saved = music.position
        expect(music.push("audiostream.none") == true and music.current() == "audiostream.none" and music.pop() == true, "push and pop")
        expect(music.current() == STAGE and near(music.position, saved, 0.01) and music.pop() == false and music.depth == 0, "after pop")
    elseif n == 9 then
        music.stop()
        expect(music.current() == nil and not audio.is_playing(STAGE), "music.stop()")
    elseif n == 10 then
        expect(music.current() == nil, "a second after music.stop() the stage had started its song again")
        expect(music.play(stage_song, { fade_in = 0.5 }) == true and music.current() == STAGE and near(music.position, 0, 0.001),
               "music.play of the stage's song")
    elseif n == 11 then
        expect(music.play("audiostream.none") == true and music.current() == "audiostream.none", "music.play(none)")
    elseif n == 12 then
        expect(music.play("audiostream.slow") == true and music.current() == "audiostream.slow", "music.play(slow)")
    elseif n == 13 then
        expect(music.play(stage_song) == true and music.current() == STAGE, "music.play back to the stage's song")
    elseif n == 14 then -- after start the verbs are refused
        local AFTER = "the verbs work only while content loads"
        expect(raises(function() audio.add("audiostream.later", { file = "late.ogg", stream = true }) end, AFTER), "add after start")
        expect(raises(function() audio.disable("audiostream.late") end, AFTER), "disable after start")
        expect(audio.get("audiostream.later") == nil and audio.info("audiostream.late").disabled_by == nil, "a refused add / disable changed the cues")
    elseif n == 16 then -- the 1-up jingle is a sequenced song of the game again (another one)
        one_up_seq = true
    elseif n == 17 then
        one_up_seq = false
    elseif n == 99 then
        sa3.storage.set("fails", table.concat(fails, "; "))
        sa3.storage.set("loops", loops)
        sa3.storage.set("stopped", stopped)
        sa3.storage.set("changes", changes)
        sa3.storage.save()
    end
end
sa3.on("audiostream_step", function(n, arg)
    local ok, err = pcall(step, n, arg) -- a mistake in a step is reported like any other failure
    if not ok then
        fails[#fails + 1] = "step " .. tostring(n) .. " raised: " .. tostring(err)
        print("[audiostream fixture] step " .. tostring(n) .. " raised: " .. tostring(err))
    end
end)
