-- Fixture of the AUDIOSFX check (AUDIO_PLAN.md R5'). The harness (RunHeadlessAudioSfxStep in
-- sdl2.c) plays a stage and tells this script what to do next through the event "audiosfx_step";
-- what the script saw goes back through storage. The tone files are made by
-- scripts/audio/gen_test_tones.py when the check runs.
local audio = sa3.audio
local RING = "se.ring_old_2"
local fails = {}
local function expect(ok, what)
    if not ok then fails[#fails + 1] = what end
end
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end

audio.add("audiosfx.tone", { file = "tone_s24.wav" })
audio.add("audiosfx.tone2", { file = "tone_32k.wav" })
audio.add("audiosfx.tone3", { file = "tone_u8.wav" })
audio.add("audiosfx.loop", { file = "tone_32k.wav" })
-- the ring plays the tone wherever it is started; the goal ring the loop (for stop and is_playing)
audio.overwrite(RING, { same_as = "audiosfx.tone" })
audio.overwrite("se.goal_ring", { same_as = "audiosfx.loop" })
expect(audio.info(RING).sound.plays == "audiosfx.tone" and audio.info("audiosfx.tone").sound.plays == nil, "info after same_as")
expect(raises(function() audio.overwrite(RING, { same_as = RING }) end, "cannot play itself"), "a cue in its own place")

local plays, sources, requested, stopped, loops, music = {}, {}, {}, {}, {}, {}
local stop_total, guard_calls, when_calls = 0, 0, 0
-- what the audio_play handler does with a start of the ring:
--   "asked"   the cue that was asked for plays (in place of its same_as)
--   "same_as" nothing in the way: the tone plays
--   "cancel"  nothing plays
--   "choose"  a choice by the start: the second tone when `want`, else the cue asked for
--   "other"   the third tone
local mode, want = "asked", false
local event_ok = true
local loop_handle, rom_handle

sa3.on("audio_play", function(e)
    plays[e.cue] = (plays[e.cue] or 0) + 1
    sources[e.cue] = e.source
    if e.requested ~= e.cue then requested[e.requested] = e.cue end
    if audio.get(e.cue) == nil or audio.get(e.requested) == nil or e.id ~= nil or e.requested_id ~= nil
        or (e.source ~= "game" and e.source ~= "lua") or not raises(function() e.cue = "x" end) then
        event_ok = false
    end
    if e.requested == RING then
        if mode == "asked" then return e.requested end
        if mode == "cancel" then return false end
        if mode == "other" then return "audiosfx.tone3" end
        if mode == "choose" then
            when_calls = when_calls + 1
            if e.cue ~= "audiosfx.tone" or e.source ~= "game" or e.bus ~= "sfx" then event_ok = false end
            return want and "audiosfx.tone2" or e.requested
        end
    end
end)

sa3.on("audio_stop", function(e)
    stop_total = stop_total + 1
    local key = e.cue .. ":" .. e.reason
    stopped[key] = (stopped[key] or 0) + 1
end)

-- A handler that tries to change the game. The call must raise, the hook is then disabled, and
-- the handler above goes on working.
sa3.on("audio_stop", function(e)
    guard_calls = guard_calls + 1
    sa3.player():give_rings(50)
end)

sa3.on("audio_loop", function(e)
    loops[e.cue] = (loops[e.cue] or 0) + 1
end)

sa3.on("music_change", function(e)
    music[#music + 1] = (e.previous or "-") .. ">" .. (e.cue or "-")
end)

sa3.on("audiosfx_step", function(n)
    if n == 1 then
        expect(raises(function() audio.overwrite(RING, { same_as = "audiosfx.tone2" }) end, "while content loads"),
            "a verb while the game runs")
        expect(audio.info(RING).sound.plays == "audiosfx.tone", "a refused overwrite changed the cue")
        mode = "same_as"
    elseif n == 2 then
        mode = "cancel"
    elseif n == 3 then
        mode, want = "choose", false
    elseif n == 4 then
        want = true
    elseif n == 5 then
        mode = "other"
    elseif n == 6 then
        mode = "asked"
    elseif n == 7 then
        sa3.storage.set("at7", { ring = plays[RING] or 0, tone = plays["audiosfx.tone"] or 0, tone2 = plays["audiosfx.tone2"] or 0,
            tone3 = plays["audiosfx.tone3"] or 0, when_calls = when_calls, requested = requested[RING] or "" })
        mode = "same_as" -- stays until the mod is taken away
    elseif n == 8 then
        -- stop and is_playing of a cue that plays another act on what its start began
        loop_handle = audio.play("se.goal_ring", { loop = true })
        expect(loop_handle.playing and audio.is_playing("se.goal_ring") and audio.is_playing("audiosfx.loop"), "is_playing of a replaced cue")
        expect(sources["audiosfx.loop"] == "lua" and requested["se.goal_ring"] == "audiosfx.loop", "audio_play for sa3.audio.play of a replaced cue")
    elseif n == 9 then
        expect((loops["audiosfx.loop"] or 0) >= 2, "audio_loop for a looping mod sound: " .. tostring(loops["audiosfx.loop"]))
        audio.stop("se.goal_ring")
        expect(not audio.is_playing("se.goal_ring") and not audio.is_playing("audiosfx.loop") and not loop_handle.playing,
            "stop of a replaced cue did not stop its replacement")
        rom_handle = audio.play("se.select", { loop = true }) -- a looping handle on a cue of the game
    elseif n == 10 then
        expect((loops["se.select"] or 0) >= 1, "audio_loop for a looping handle on a game cue: " .. tostring(loops["se.select"]))
        rom_handle:stop()
    elseif n == 99 then
        expect(event_ok, "an event table had a wrong or writable field")
        sa3.storage.set("fails", table.concat(fails, "; "))
        sa3.storage.set("plays", plays)
        sa3.storage.set("sources", sources)
        sa3.storage.set("stopped", stopped)
        sa3.storage.set("music", music)
        sa3.storage.set("stop_total", stop_total)
        sa3.storage.set("guard_calls", guard_calls)
        sa3.storage.set("ran", true)
        sa3.storage.save()
    end
end)
