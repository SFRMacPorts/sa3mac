-- Fixture of the AUDIOAPI check (AUDIO_PLAN.md R1 and R4). The first part runs at load; the part
-- that needs time passes runs from frame_update, driven by the harness; then it reports through
-- storage. The tone files are made by scripts/audio/gen_test_tones.py when the check runs.
local SE_JUMP = 0x74
local fails = {}
local function expect(ok, what)
    if not ok then fails[#fails + 1] = what end
end
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end

local audio = sa3.audio
local cues = audio.cues

-- names and numbers
expect(#cues == 829, "#cues is " .. tostring(#cues))
expect(cues["se.jump"] == SE_JUMP and cues[SE_JUMP] == "se.jump", "se.jump <-> number")
expect(cues["mus.route_99.act_1"] == 0x14, "mus.route_99.act_1")
expect(cues["voice.sonic.whoa"] == 0x267, "voice.sonic.whoa")
expect(cues["rom.116"] == 116 and cues["rom.828"] == 828, "rom.<number>")
expect(cues["mus.extralife"] == cues["mus.1_up"], "second name of a cue")
expect(cues["se.no_such_cue"] == nil and cues[829] == nil and cues[-1] == nil and cues[1.5] == nil, "unknown cue is nil")
expect(raises(function() cues["mymod.x"] = 1 end, "read-only"), "cues is read-only")
local count, mismatches, last = 0, 0, -1
for name, number in pairs(cues) do
    count = count + 1
    if cues[name] ~= number or cues[number] ~= name or number <= last then mismatches = mismatches + 1 end
    last = number
end
expect(count == 829 and mismatches == 0, "pairs(cues): " .. count .. " cues, " .. mismatches .. " wrong")

-- get
local jump = audio.get("se.jump")
expect(jump ~= nil and jump.id == "se.jump" and jump.number == SE_JUMP and jump.kind == "rom" and jump.bus == "sfx"
    and jump.player ~= "bgm" and jump.mod == nil and jump.names[1] == "rom." .. SE_JUMP, "get(se.jump)")
local act = audio.get(0x14)
expect(act ~= nil and act.id == "mus.route_99.act_1" and act.bus == "music" and act.player == "bgm", "get(number)")
expect(audio.get("voice.sonic.whoa").bus == "voice" and audio.get("mus.1_up").bus == "jingle", "voice and jingle buses")
local oneUp = audio.get("mus.extralife")
expect(oneUp.id == "mus.1_up" and oneUp.names[2] == "mus.extralife", "get by a second name")
expect(audio.get("se.no_such_cue") == nil and audio.get(829) == nil and audio.get(-1) == nil, "get of an unknown cue")
expect(raises(function() audio.get({}) end, "name or a number"), "get of a table")
-- song_remaps of this mod are in force when the script runs
expect(audio.get("se.spring").replaced_by == "se.dash_ring", "replaced_by from song_remaps")
expect(audio.get("se.jump").replaced_by == nil, "replaced_by of an untouched cue")

-- list
local all, rom, music, sfx, voice, jingle = audio.list(), audio.list{ kind = "rom" }, audio.list{ bus = "music" },
    audio.list{ bus = "sfx" }, audio.list{ bus = "voice" }, audio.list{ bus = "jingle" }
expect(#all == 829 and #rom == 829 and all[1] == cues[0] and all[829] == cues[828], "list() has every cue in order")
expect(#music + #sfx + #voice + #jingle == 829 and #voice == 40 and #jingle > 10 and #music > 100 and #sfx > 100,
    "list by bus: " .. #music .. " " .. #sfx .. " " .. #voice .. " " .. #jingle)
expect(#audio.list{ kind = "sample" } == 0 and #audio.list{ kind = "stream" } == 0 and #audio.list{ kind = "sequence" } == 0,
    "no mod cues yet")
expect(#audio.list{ mod = "audiotest.main" } == 0 and #audio.list{ mod = false } == 829, "list by mod")
expect(#audio.list{ kind = "rom", bus = "voice" } == 40, "list with two filters")
expect(raises(function() audio.list{ kind = "wav" } end, "kind must be"), "list with a bad kind")
expect(raises(function() audio.list{ bus = "drums" } end, "bus must be"), "list with a bad bus")

-- play_song / stop_song take a name or a number
expect(pcall(audio.play_song, "se.select") and pcall(audio.stop_song, "se.select"), "play_song by name")
expect(pcall(audio.play_song, SE_JUMP) and pcall(audio.stop_song, SE_JUMP), "play_song by number")
expect(raises(function() audio.play_song("se.no_such_cue") end, "'se.no_such_cue' is not a sound cue"), "play_song of an unknown name")
expect(raises(function() audio.play_song(829) end, "not a sound cue"), "play_song of a number outside the table")
expect(raises(function() audio.stop_song(nil) end, "name or a number"), "stop_song(nil)")
audio.stop_all()

-- character sound fields
sa3.characters.register("audiotest.named", {
    name = "NAMED",
    template = "sonic",
    voices = {
        hurt = "voice.tails.uargh", death = "rom.616", trick = "voice.knuckles.cool", victory = 0x26A,
        victory_gold = "voice.sonic.yeah", select = "se.select", announcer_1 = "se.jump", announcer_2 = false,
    },
    abilities = { fly_sound = "se.spring", trick_down_followup_sound = "se.dash_ring" },
})
sa3.characters.register("audiotest.silent", {
    name = "SILENT",
    template = "sonic",
    voices = { hurt = false, death = 0 },
    abilities = { fly_sound = false },
})
-- a name that is no cue yet is reserved (the mod may register it later); a name that can never be one is refused
expect(pcall(sa3.characters.register, "audiotest.bad", { name = "BAD", template = "sonic", voices = { hurt = "voice.nobody" } }),
    "a voice that names a cue nobody has registered yet")
expect(cues["voice.nobody"] == nil and audio.get("voice.nobody") == nil, "a reserved name is not a cue")
expect(raises(function()
    sa3.characters.register("audiotest.bad4", { name = "BAD", template = "sonic", voices = { hurt = "rom.9999" } })
end, "voices.hurt: 'rom.9999' cannot be the name of a sound cue"), "a voice with a name that cannot be a cue")
expect(raises(function()
    sa3.characters.register("audiotest.bad2", { name = "BAD", template = "sonic", abilities = { fly_sound = 829 } })
end, "abilities.fly_sound"), "a sound number outside the table")
expect(raises(function()
    sa3.characters.register("audiotest.bad3", { name = "BAD", template = "sonic", voices = { trick = true } })
end, "voices.trick"), "a voice that is true")

-- animation step sounds
local function anim(frameSound, stepSound)
    return sa3.sprites.load({
        sheet = "sheet_4bpp.png",
        bpp = 4,
        frames = { { x = 0, y = 0, w = 32, h = 32, origin = { 16, 16 }, duration = 12, sound = frameSound } },
        variants = { { frames = { { frame = 0, duration = 12, sound = stepSound } }, loop_frame = 0 } },
    })
end
expect(pcall(anim, "se.jump", "rom.116"), "animation sounds by name")
expect(pcall(anim, SE_JUMP, nil), "animation sound by number")
expect(pcall(anim, "audiotest.anim_late", nil), "animation frame sound that is registered later")
expect(raises(function() anim("rom.9999", nil) end, "rom.9999"), "animation frame sound that cannot be a cue")
expect(raises(function() anim(nil, "rom.9999") end, "rom.9999"), "animation step sound that cannot be a cue")
expect(raises(function() anim(829, nil) end, "not a sound cue"), "animation sound number outside the table")


-- ===================== R4: sample cues, handles, buses =====================
local ME = "audiotest.main"

-- sound fields set before the cue exists
sa3.characters.register("audiotest.late", {
    name = "LATE",
    template = "sonic",
    voices = { hurt = "audiotest.u8", trick = "audiotest.never" },
    abilities = { fly_sound = "audiotest.s16", trick_down_followup_sound = "audiotest.aif" },
})
expect(#cues == 829 and #audio.list{ kind = "sample" } == 0, "reserved names do not count as cues")

-- one cue per format
local function reg(id, def) return audio.register(id, def) end
expect(reg("audiotest.u8", { file = "tone_u8.wav" }) == true, "register 8-bit mono wav")
expect(reg("audiotest.s16", { file = "tone_s16.wav", bus = "sfx" }) == true, "register 16-bit stereo wav")
expect(reg("audiotest.s24", { file = "tone_s24.wav", volume = 0.5, bus = "voice" }) == true, "register 24-bit wav")
expect(reg("audiotest.r32k", { file = "tone_32k.wav" }) == true, "register 32 kHz wav")
expect(reg("audiotest.aif", { file = "tone.aif", bus = "jingle" }) == true, "register aiff")
expect(reg("audiotest.ogg", { file = "tone.ogg", bus = "music" }) == true, "register ogg")
expect(reg("audiotest.two", { file = "tone_u8.wav", max_instances = 2 }) == true, "register with max_instances")
expect(reg("audiotest.many", { file = "tone_u8.wav", max_instances = 32, priority = 200 }) == true, "register with priority")
expect(reg("audiotest.low", { file = "tone_u8.wav", priority = 10 }) == true, "register low priority")
expect(reg("audiotest.vary", { file = "tone_u8.wav", pitch_variance = 0.1 }) == true, "register with pitch_variance")
expect(reg("audiotest.remap", { file = "tone_32k.wav" }) == true, "register the song_remaps target")
expect(reg("audiotest.anim_late", { file = "tone_32k.wav" }) == true, "register the animation sound")

local u8 = audio.get("audiotest.u8")
expect(u8 ~= nil and u8.kind == "sample" and u8.bus == "sfx" and u8.mod == ME and u8.number >= 829 and u8.file == "tone_u8.wav"
    and u8.channels == 1 and u8.rate == 22050 and u8.frames == 11025 and math.abs(u8.duration - 0.5) < 1e-9
    and u8.volume == 1 and u8.max_instances == 4 and u8.priority == 64 and u8.pitch_variance == 0 and u8.error == nil, "get(audiotest.u8)")
local s16, s24, ogg = audio.get("audiotest.s16"), audio.get("audiotest.s24"), audio.get("audiotest.ogg")
expect(s16.channels == 2 and s16.rate == 44100 and s16.frames == 22050, "get(audiotest.s16)")
expect(s24.channels == 1 and s24.rate == 48000 and s24.frames == 19200 and s24.volume == 0.5 and s24.bus == "voice", "get(audiotest.s24)")
expect(audio.get("audiotest.aif").rate == 44100 and audio.get("audiotest.aif").frames == 22050 and audio.get("audiotest.aif").bus == "jingle",
    "get(audiotest.aif)")
expect(ogg.channels == 2 and ogg.rate == 44100 and math.abs(ogg.duration - 0.5) < 0.03 and ogg.bus == "music", "get(audiotest.ogg)")
expect(cues["audiotest.u8"] == u8.number and cues[u8.number] == "audiotest.u8", "a mod cue in sa3.audio.cues")
expect(#audio.list{ kind = "sample" } == 12 and #audio.list{ mod = ME } == 12 and #audio.list{ mod = false } == 829 and #cues == 841,
    "list and count with mod cues: " .. #audio.list{ kind = "sample" } .. " " .. #cues)
expect(#audio.list{ kind = "sample", bus = "voice" } == 1, "list mod cues by bus")
expect(audio.get("rom.119").replaced_by == "audiotest.remap", "song_remaps to a cue registered afterwards")

-- registering again replaces the file; unregister frees the name's sound
expect(reg("audiotest.again", { file = "tone_u8.wav" }) == true and reg("audiotest.again", { file = "tone_32k.wav" }) == true
    and audio.get("audiotest.again").rate == 32000, "registering a cue again replaces it")
expect(audio.unregister("audiotest.again") == true and audio.get("audiotest.again") == nil and audio.unregister("audiotest.again") == false,
    "unregister")
expect(audio.unregister("se.jump") == false and audio.unregister("audiotest.no_such") == false, "unregister of a cue that is not this mod's")

-- what register refuses outright
expect(raises(function() reg("se.jump", { file = "tone_u8.wav" }) end, "mod 'audiotest.main', cue 'se.jump': that is a cue of the game"),
    "register over a game cue")
expect(raises(function() reg("rom.5", { file = "tone_u8.wav" }) end, "cue of the game"), "register over rom.<n>")
expect(raises(function() reg("has space", { file = "tone_u8.wav" }) end, "not a usable name"), "register with a bad name")
expect(raises(function() reg("audiotest.x", {}) end, "file must be"), "register without a file")
expect(raises(function() reg("audiotest.x", { file = "tone_u8.wav", bus = "drums" }) end, "bus must be"), "register with a bad bus")
expect(raises(function() reg("audiotest.x", { file = "tone_u8.wav", volume = -1 }) end, "volume must be between"), "register with a bad volume")
expect(raises(function() reg("audiotest.x", { file = "tone_u8.wav", max_instances = 0 }) end, "max_instances"), "register with max_instances 0")
expect(raises(function() reg("audiotest.x", { file = "tone_u8.wav", stream = "yes" }) end, "stream must be"), "register with a bad stream")
expect(audio.get("audiotest.x") == nil, "a refused register leaves no cue")

-- files that cannot be used: nil and the documented message; the cue exists and is silent
local function refused(id, file, reason)
    local ok, err = reg(id, { file = file })
    local info = audio.get(id)
    local good = ok == nil and type(err) == "string"
        and err:find("sa3.audio.register: mod 'audiotest.main', cue '" .. id .. "': " .. file .. ": " .. reason, 1, true) ~= nil
        and info ~= nil and info.error ~= nil and info.error:find(reason, 1, true) ~= nil and info.frames == nil
    expect(good, "refused file " .. file .. ": " .. tostring(err))
    local h = audio.play(id)
    expect(h.playing == false and h.time == 0 and audio.is_playing(id) == false, "a failed cue is silent: " .. id)
end
refused("audiotest.bad1", "bad_header.wav", "malformed WAV: no RIFF/WAVE header")
refused("audiotest.bad2", "bad_adpcm.wav", "unsupported WAV: format tag 2 (only PCM and 32-bit float)")
refused("audiotest.bad3", "bad_nodata.wav", "malformed WAV: no data chunk")
refused("audiotest.bad4", "bad.aif", "malformed AIFF: no COMM chunk")
refused("audiotest.bad5", "bad.ogg", "malformed Ogg Vorbis: decoder error")
refused("audiotest.bad6", "no_such_file.wav", "file not found")
refused("audiotest.bad7", "tone.mp3", "unsupported format (a sound file is .wav, .aif, .aiff or .ogg)")
refused("audiotest.bad8", "../outside.wav", "file not found")

-- the memory cap: 64 MiB of decoded sound per mod; big.wav is 4 MiB decoded
local bigOk, bigErr = 0, nil
for i = 1, 20 do
    local ok, err = reg("audiotest.big" .. i, { file = "big.wav" })
    if ok then bigOk = bigOk + 1 else bigErr = bigErr or err end
end
sa3.storage.set("big_ok", bigOk)
expect(bigOk == 15, "cues of 4 MiB that fit under the cap: " .. bigOk)
expect(bigErr ~= nil and bigErr:find("big.wav: too large: 4194304 bytes decoded, ", 1, true) ~= nil
    and bigErr:find(" of the mod's 67108864 are left", 1, true) ~= nil, "the cap's message: " .. tostring(bigErr))
do -- sa3.audio.memory: what the cap counts, readable from Lua
    local mem, sum = audio.memory(), 0
    for _, id in ipairs(audio.list{ mod = ME }) do
        local g = audio.get(id)
        if g.frames then sum = sum + g.frames * g.channels * 4 end
    end
    expect(mem ~= nil and mem.limit == 67108864 and mem.used == sum and mem.used + 4194304 > mem.limit,
        "sa3.audio.memory(): used " .. tostring(mem and mem.used) .. ", decoded samples " .. sum)
    expect(audio.memory(ME).used == mem.used and audio.memory("no.such.mod") == nil, "sa3.audio.memory(mod_id)")
end
-- the harness checks the mod's total when full; unregistering (at start, like registering) frees it
sa3.storage.set("bytes_full", audio.memory().used)
for i = 1, 20 do audio.unregister("audiotest.big" .. i) end
sa3.storage.set("bytes_after", audio.memory().used)

-- play: what it accepts
expect(raises(function() audio.play("audiotest.no_such") end, "'audiotest.no_such' is not a sound cue"), "play of an unknown cue")
expect(raises(function() audio.play("audiotest.u8", { volume = 9 }) end, "volume must be between"), "play with a bad volume")
expect(raises(function() audio.play("audiotest.u8", { pan = 2 }) end, "pan must be between"), "play with a bad pan")
expect(raises(function() audio.play("audiotest.u8", { pitch = 0 }) end, "pitch must be between"), "play with a bad pitch")
expect(raises(function() audio.play("audiotest.u8", { bus = "drums" }) end, "bus must be"), "play with a bad bus")
expect(raises(function() audio.play("audiotest.u8", { position = 5 }) end, "position must be"), "play with a bad position")
expect(raises(function() audio.stop("audiotest.no_such") end, "not a sound cue"), "stop of an unknown cue")
expect(raises(function() audio.is_playing({}) end, "name or a number"), "is_playing of a table")

-- buses
local sfx, master = audio.bus("sfx"), audio.master
expect(sfx.name == "sfx" and master.name == "master" and sfx.volume == 1 and sfx.muted == false and master.volume == 1, "buses at default")
-- a bus is the player's setting: mods read it and cannot change it
expect(raises(function() sfx.volume = 0.8 end, "mods can read them, not change them"), "a mod wrote a bus volume")
expect(raises(function() audio.bus("music").muted = true end, "mods can read them, not change them"), "a mod muted a bus")
expect(raises(function() master.volume = 0.5 end, "the player's settings"), "a mod wrote the master volume")
expect(raises(function() sfx.level = 1 end, "the player's settings"), "an unknown bus field")
expect(sfx.volume == 1 and audio.bus("music").muted == false and master.volume == 1, "a refused bus write changed the setting")
expect(raises(function() audio.bus("drums") end, "is not a bus"), "an unknown bus")

-- handles, over time (the harness runs 60 frames of frame_update and sound)
local tick = 0
local hV, hR, hD, hB, hS, hP
local function near(a, b, tol) return type(a) == "number" and math.abs(a - b) <= tol end
sa3.on("frame_update", function()
    tick = tick + 1
    if tick == 1 then
        hV = audio.play("audiotest.s16", { loop = true, volume = 0.5 })
        hR = audio.play("mus.1_up", { volume = 0.5 })
        hP = audio.play("audiotest.u8", { position = { 100000, 0 }, loop = true }) -- far away: plays, silently
        expect(hV.playing and hV.time == 0 and hV.volume == 0.5 and hV.pan == 0 and hV.pitch == 1 and hV.cue == "audiotest.s16",
            "a new handle on a mod cue")
        expect(hR.playing and hR.volume == 0.5 and hR.cue == "mus.1_up", "a new handle on a game cue")
        expect(audio.is_playing("audiotest.s16") and audio.is_playing("mus.1_up") and not audio.is_playing("audiotest.aif"), "is_playing")
    elseif tick == 31 then
        expect(near(hV.time, 0.5, 0.001), "time of a mod cue after 30 frames: " .. tostring(hV.time))
        expect(near(hR.time, 0.5, 0.02), "time of a game cue after 30 frames: " .. tostring(hR.time))
        hV.volume = 0.25
        hV.pan = -1
        hV.pitch = 2
        expect(hV.volume == 0.25 and hV.pan == -1 and hV.pitch == 2, "handle volume, pan, pitch read back")
        hV.volume = 99
        hV.pitch = 0
        expect(hV.volume == 4 and hV.pitch == 0.25, "handle values are clamped")
        expect(raises(function() hV.speed = 2 end, "volume, pan and pitch"), "an unknown handle field")
        hR.volume = 1
        hR.pan = 0.5
        expect(hR.volume == 1 and hR.pan == 0.5, "game cue handle volume and pan")
        hV:pause()
        hR:stop()
        expect(not hV.playing and not hR.playing and not audio.is_playing("audiotest.s16") and not audio.is_playing("mus.1_up"),
            "pause of a mod cue, stop of a game cue")
        expect(hP.playing, "a positional sound far away still plays")
        hP:stop(0.05)
    elseif tick == 32 then
        local t = hV.time
        expect(not hV.playing and near(t, 0.5, 0.02), "a paused handle keeps its time: " .. tostring(t))
        hV:resume()
        expect(hV.playing and audio.is_playing("audiotest.s16"), "resume")
    elseif tick == 33 then
        audio.stop("audiotest.s16")
        expect(not hV.playing and not audio.is_playing("audiotest.s16") and hV.time == 0 and hV.volume == 0, "stop of a cue ends its handles")
        hV:stop() hV:pause() hV:resume() hV.volume = 1 -- all without effect on a handle that is over
    elseif tick == 34 then
        hB = audio.play("audiotest.u8", { loop = true, bus = "voice" })
        hS = audio.play("audiotest.s24", { loop = true, bus = "sfx" })
        audio.stop("voice")
        expect(not hB.playing and hS.playing, "stop of a bus ends only what is on it")
        audio.stop("sfx", 0.1)
        expect(not hS.playing, "stop of a bus with a fade")
    elseif tick == 40 then
        hD = audio.play("audiotest.u8", { delay = 0.1, fade_in = 0.05 })
        expect(hD.playing and hD.time == 0, "a delayed sound counts as playing")
    elseif tick == 50 then
        expect(hD.playing and near(hD.time, 4 / 60, 0.001), "time of a delayed sound: " .. tostring(hD.time))
        local hG = audio.play("mus.1_up", { loop = true, delay = 0.05, bus = "sfx", pitch = 1.5 })
        expect(hG.playing, "a delayed game cue counts as playing")
    elseif tick == 58 then
        expect(audio.is_playing("mus.1_up"), "a delayed game cue started")
        audio.stop("master")
        expect(not audio.is_playing("mus.1_up") and not hD.playing, "stop of the master bus ends everything")
    elseif tick == 60 then
        audio.play("audiotest.s16", { loop = true })
        audio.stop_all()
        expect(not audio.is_playing("audiotest.s16"), "stop_all ends mod sounds")
        sa3.storage.set("fails", table.concat(fails, "; "))
        sa3.storage.set("ran", true)
        sa3.storage.save()
    end
end)

sa3.storage.set("loaded", true)
sa3.storage.save()
