-- Fixture of the AUDIOSEQ check (AUDIO_PLAN.md R7'). The harness (RunHeadlessAudioSeqStep in
-- sdl2.c) plays what this mod registers and tells this script what to do next through the event
-- "audioseq_step"; what the script saw goes back through storage. The songs and the test sound
-- are made by scripts/audio/gen_seq_test.py when the check runs, and the mod is installed as a
-- .zip.
local audio, music = sa3.audio, sa3.audio.music
local fails = {}
local function expect(ok, what)
    if not ok then
        fails[#fails + 1] = what
        print("[audioseq fixture] " .. what) -- in the check's log at once, should the report at the end not be reached
    end
end
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end
local function near(a, b, tolerance) return type(a) == "number" and math.abs(a - b) <= tolerance end

-- the song's own instrument: tone.wav (440 Hz), sounding at its own rate on key 69
local function tone_song(key)
    return {
        voices = { { type = 0, key = 60, sample = "tone", adsr = { 255, 0, 255, 0 } } },
        samples = { { name = "tone", file = "tone.wav", loop = true, loop_start = 0, key = 69 } },
        tracks = { "t" },
        data = { ":t", "TEMPO 75", "VOICE 0", "VOL 127", "PAN 64", "N96 " .. key .. " 127", "W96", "FINE" },
    }
end

-- a song on the game's instruments: as a file and as the same content in a Lua table
expect(audio.register("audioseq.game", { sequence = "game_song.json" }) == true, "register game (file)")
expect(audio.register("audioseq.game_table", { sequence = require("game_song") }) == true, "register game_table (table)")
-- a song on its own instrument from a .wav, held at key 69, and one at each of four keys three octaves apart
expect(audio.register("audioseq.tone", { sequence = "tone.json" }) == true, "register tone")
for _, key in ipairs({ 57, 69, 81, 93 }) do
    expect(audio.register("audioseq.key" .. key, { sequence = tone_song(key) }) == true, "register key" .. key)
end
-- the stage's song: a beat of tone.wav, looping
expect(audio.register("audioseq.beat", { sequence = "beat.json" }) == true, "register beat")
-- an effect on the third player
expect(audio.register("audioseq.tone_se3", { sequence = "tone.json", bus = "sfx", player = "se3", volume = 0.5 }) == true, "register tone_se3")

do
    local g = audio.get("audioseq.game")
    expect(g.kind == "sequence" and g.player == "bgm" and g.bus == "music" and g.file == "game_song.json" and g.volume == 1 and g.error == nil,
           "get(game): kind, player, bus, file, volume")
    g = audio.get("audioseq.game_table")
    expect(g.kind == "sequence" and g.file == nil and g.error == nil, "get(game_table): a song from a table has no file")
    g = audio.get("audioseq.tone_se3")
    expect(g.player == "se3" and g.bus == "sfx" and g.volume == 0.5, "get(tone_se3): player, bus, volume")
end

-- what cannot be a song: each says why, and the cue is there and silent
do
    local function refused(id, def, ...)
        local ok, err = audio.register(id, def)
        local good = (ok == nil) and type(err) == "string" and err:find("audioseq.main", 1, true) and err:find(id, 1, true)
        for _, needle in ipairs({ ... }) do
            good = good and err:find(needle, 1, true) ~= nil
        end
        expect(good, "register " .. id .. " should fail with its reason, got: " .. tostring(err))
        local g = audio.get(id)
        expect(g ~= nil and g.kind == "sequence" and type(g.error) == "string", id .. " should exist with an error")
    end
    -- the documented error of a broken song file: the file, the line, what is wrong
    refused("audioseq.broken", { sequence = "broken.json" }, "broken.json, data[5] \"N7 300\": is not a command of the sequencer")
    refused("audioseq.midi", { sequence = "song.mid" }, "song.mid", "MIDI")
    refused("audioseq.missing", { sequence = "nope.json" }, "nope.json: file not found")
    refused("audioseq.nolabel", { sequence = { voices = 0, tracks = { "t" }, data = { ":t", "VOL 100", "GOTO nowhere" } } }, "the song's table",
            "data[2] \"GOTO nowhere\": jumps to a label the song does not have")
    refused("audioseq.badvoice", { sequence = { voices = 99999, tracks = { "t" }, data = { ":t", "FINE" } } }, "voices")
    expect(raises(function() audio.register("audioseq.x", { sequence = "tone.json", stream = true }) end, "stream"),
           "sequence with stream should raise")
    expect(raises(function() audio.register("audioseq.x", { sequence = 5 }) end, "sequence must be"), "sequence = 5 should raise")
    expect(raises(function() audio.register("audioseq.x", { sequence = { voices = 0, tracks = { "t" }, data = { ":t", print } } }) end),
           "a function inside a song table should raise")
    expect(raises(function() audio.register("audioseq.x", { sequence = "tone.json", player = "se9" }) end, "player must be"), "player = se9 should raise")
    expect(raises(function() audio.player("se9") end, "not a player"), "sa3.audio.player(\"se9\") should raise")
    expect(raises(function() audio.player("bgm").tempo = 9 end, "0.25 to 4") and raises(function() audio.player("bgm").volume = 2 end)
               and raises(function() audio.player("bgm").bpm = 2 end, "not one of them"),
           "out-of-range or read-only writes to sa3.audio.player should raise")
end

-- registered at start like every cue; the harness removes the unpacked copies before playing them
expect(audio.register("audioseq.late", { sequence = "tone.json" }) == true, "register a song file")
expect(audio.register("audioseq.late_table", { sequence = tone_song(81) }) == true, "register a table naming a .wav")

local stage_song
local function step(n, arg)
    local bgm, se1 = audio.player("bgm"), audio.player("se1")
    if n == 1 then -- the stage's own song (a number of the game) is the beat from here on
        stage_song = arg
        audio.replace(arg, "audioseq.beat")
    elseif n == 2 then
        expect(music.current() == "audioseq.beat", "in the stage music.current() is " .. tostring(music.current()))
        expect(audio.is_playing(stage_song) and audio.is_playing("audioseq.beat"), "is_playing of the stage's song and of the beat")
        expect(bgm.name == "bgm" and bgm.song == "audioseq.beat" and bgm.playing == true and bgm.paused == false and bgm.tempo == 1 and bgm.bpm == 150
                   and bgm.tracks == 1 and bgm.priority == 0 and bgm.volume == 1,
               "player(bgm) reads: " .. tostring(bgm.song) .. ", tempo " .. tostring(bgm.tempo) .. ", bpm " .. tostring(bgm.bpm) .. ", tracks "
                   .. tostring(bgm.tracks) .. ", volume " .. tostring(bgm.volume))
        expect(music.tempo == 1 and music.speed == 1, "music.tempo and speed at rest")
    elseif n == 3 then -- speed shoes are on
        expect(bgm.song == "audioseq.beat" and bgm.tempo == 2 and music.speed == 2 and music.tempo == 1,
               "with speed shoes: player tempo " .. tostring(bgm.tempo) .. ", music.speed " .. tostring(music.speed))
    elseif n == 4 then -- after start a mod can no longer register or unregister
        local AFTER = "only while the mods are applied at start"
        expect(raises(function() audio.register("audioseq.later", { sequence = "tone.json" }) end, AFTER), "register after start")
        expect(raises(function() audio.unregister("audioseq.late") end, AFTER), "unregister after start")
        expect(audio.get("audioseq.later") == nil and audio.get("audioseq.late") ~= nil, "a refused register / unregister changed the cues")
    elseif n == 5 then -- sa3.audio.player on se1, with the beat (a note every 0.4 s)
        expect(se1:play("audioseq.beat") == true and se1.song == "audioseq.beat" and se1.playing, "player(se1):play(beat)")
        se1.pitch = 12
        se1.volume = 0.5
        se1.pan = -1
        expect(near(se1.pitch, 12, 1e-6) and near(se1.volume, 0.5, 1e-6) and near(se1.pan, -1, 1e-6),
               "player(se1) after writes: pitch " .. tostring(se1.pitch) .. ", volume " .. tostring(se1.volume) .. ", pan " .. tostring(se1.pan))
    elseif n == 6 then
        se1.paused = true
        expect(se1.paused == true and se1.playing == false and se1.song == "audioseq.beat", "player(se1).paused = true")
    elseif n == 7 then
        se1:resume()
        expect(se1.paused == false and se1.playing == true, "player(se1):resume()")
        se1.tempo = 2
        expect(se1.tempo == 2, "player(se1).tempo = 2")
    elseif n == 8 then
        se1:stop()
        expect(se1.song == nil and se1.playing == false, "player(se1):stop()")
        se1:play("audioseq.beat")
        se1:fade_out(0.5)
    elseif n == 9 then
        expect(se1.song == nil, "half a second after fade_out(0.5) player(se1) still has " .. tostring(se1.song))
        se1:play(arg) -- a game's song on the player, by number
        expect(se1.song ~= nil and se1.playing and se1.volume == 1 and se1.pitch == 0 and se1.tempo == 1,
               "player(se1):play of a game's song: it starts with the controls at their defaults")
        se1:stop()
    elseif n == 10 then -- the stage's own song again
        audio.restore(stage_song)
    elseif n == 99 then
        sa3.storage.set("fails", table.concat(fails, "; "))
        sa3.storage.save()
    end
end
sa3.on("audioseq_step", function(n, arg)
    local ok, err = pcall(step, n, arg) -- a mistake in a step is reported like any other failure
    if not ok then
        fails[#fails + 1] = "step " .. tostring(n) .. " raised: " .. tostring(err)
        print("[audioseq fixture] step " .. tostring(n) .. " raised: " .. tostring(err))
    end
end)
