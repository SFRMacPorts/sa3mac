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

expect(audio.register("audiosfx.tone", { file = "tone_s24.wav" }) == true, "register tone")
expect(audio.register("audiosfx.tone2", { file = "tone_32k.wav" }) == true, "register tone2")
expect(audio.register("audiosfx.tone3", { file = "tone_u8.wav" }) == true, "register tone3")
expect(audio.register("audiosfx.loop", { file = "tone_32k.wav" }) == true, "register loop")

local plays, sources, requested, stopped, loops, music = {}, {}, {}, {}, {}, {}
local stop_total, guard_calls, when_calls = 0, 0, 0
local cancel, substitute, want = false, nil, false
local event_ok = true
local loop_handle, rom_handle

sa3.on("audio_play", function(e)
    plays[e.cue] = (plays[e.cue] or 0) + 1
    sources[e.cue] = e.source
    if e.requested ~= e.cue then requested[e.requested] = e.cue end
    if audio.cues[e.cue] ~= e.id or audio.cues[e.requested] ~= e.requested_id or audio.get(e.cue).bus ~= e.bus
        or (e.source ~= "game" and e.source ~= "lua") or not raises(function() e.cue = "x" end) then
        event_ok = false
    end
    if e.requested == RING then
        if cancel then return false end
        if substitute then return substitute end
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
        expect(audio.get(RING).replaced_by == nil, "the ring cue is replaced before anything asked for it")
        expect(audio.replace(RING, "audiosfx.tone") == true, "replace returns true")
        local g = audio.get(RING)
        expect(g.replaced_by == "audiosfx.tone" and g.replaced_when == false and g.replaced_by_mod == "audiosfx.main", "get after replace")
        expect(audio.get("audiosfx.tone").replaced_by == nil, "the replacing cue is described as replaced")
        expect(raises(function() audio.replace(RING, RING) end, "cannot replace itself"), "a cue replacing itself")
        expect(raises(function() audio.replace(RING, "audiosfx.tone", { when = 5 }) end, "when must be a function"), "when = 5")
        expect(raises(function() audio.replace(RING, 5000) end, "not a sound cue"), "replace by a number that is no cue")
        expect(audio.get(RING).replaced_by == "audiosfx.tone", "a refused replace changed the replacement")
    elseif n == 2 then
        cancel = true
    elseif n == 3 then
        cancel = false
        want = false
        audio.replace(RING, "audiosfx.tone2", { when = function(ctx)
            when_calls = when_calls + 1
            if ctx.requested ~= RING or ctx.cue ~= "audiosfx.tone2" or ctx.source ~= "game" or ctx.bus ~= "sfx" then event_ok = false end
            return want
        end })
        local g = audio.get(RING)
        expect(g.replaced_by == "audiosfx.tone2" and g.replaced_when == true, "get after a conditional replace")
    elseif n == 4 then
        want = true
    elseif n == 5 then
        expect(audio.restore(RING) == true and audio.restore(RING) == false, "restore: true once, then false")
        expect(audio.get(RING).replaced_by == nil and audio.get(RING).replaced_when == nil, "get after restore")
        substitute = "audiosfx.tone3"
    elseif n == 6 then
        substitute = nil
    elseif n == 7 then
        sa3.storage.set("at7", { ring = plays[RING] or 0, tone = plays["audiosfx.tone"] or 0, tone2 = plays["audiosfx.tone2"] or 0,
            tone3 = plays["audiosfx.tone3"] or 0, when_calls = when_calls, requested = requested[RING] or "" })
        audio.replace(RING, "audiosfx.tone") -- stays until the mod is taken away
    elseif n == 8 then
        -- stop and is_playing of a replaced cue act on what its start began
        audio.replace("se.select", "audiosfx.loop")
        loop_handle = audio.play("se.select", { loop = true })
        expect(loop_handle.playing and audio.is_playing("se.select") and audio.is_playing("audiosfx.loop"), "is_playing of a replaced cue")
        expect(sources["audiosfx.loop"] == "lua" and requested["se.select"] == "audiosfx.loop", "audio_play for sa3.audio.play of a replaced cue")
    elseif n == 9 then
        expect((loops["audiosfx.loop"] or 0) >= 2, "audio_loop for a looping mod sound: " .. tostring(loops["audiosfx.loop"]))
        audio.stop("se.select")
        expect(not audio.is_playing("se.select") and not audio.is_playing("audiosfx.loop") and not loop_handle.playing,
            "stop of a replaced cue did not stop its replacement")
        expect(audio.restore("se.select") == true, "restore se.select")
        -- a `when` that tries to start a sound: it raises, and that replacement is removed
        audio.replace("se.select", "audiosfx.tone2", { when = function() audio.play("audiosfx.tone") return true end })
        expect(audio.get("se.select").replaced_when == true, "conditional replacement of se.select")
        local tones = plays["audiosfx.tone"] or 0
        audio.play_song("se.select")
        expect(audio.get("se.select").replaced_by == nil, "a `when` that raised was not removed")
        expect((plays["audiosfx.tone"] or 0) == tones and sources["se.select"] == "lua" and audio.is_playing("se.select"),
            "after a failing `when` the original did not play")
        audio.stop("se.select")
        -- the same for a `when` that starts or stops a player's sound: refused, replacement removed
        for _, call in ipairs({ "play_sound", "stop_sound" }) do
            local raised = false
            audio.replace("se.select", "audiosfx.tone2", { when = function()
                local ok, err = pcall(function() sa3.player()[call](sa3.player(), "jump") end)
                raised = (not ok) and tostring(err):find("`when` function", 1, true) ~= nil
                error(err)
            end })
            audio.play_song("se.select")
            expect(raised, "player:" .. call .. " was not refused in a `when` function")
            expect(audio.get("se.select").replaced_by == nil, "a `when` calling player:" .. call .. " was not removed")
            audio.stop("se.select")
        end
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
