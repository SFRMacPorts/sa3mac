-- Fixture of the AUDIOAPI check (AUDIO_PLAN.md R1 and R4). The first part runs while content
-- loads; the part that needs time passes runs from frame_update, driven by the harness; then it
-- reports through storage. The tone files are made by scripts/audio/gen_test_tones.py when the
-- check runs.
local fails = {}
local function expect(ok, what)
    if not ok then fails[#fails + 1] = what end
end
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end
local function has(list, id)
    for _, v in ipairs(list) do
        if v == id then return true end
    end
    return false
end

local audio = sa3.audio
local ME = "audiotest.main"

-- the game's songs are content of the vanilla folder, under ids
local all = audio.list()
local VANILLA_COUNT = #all
expect(VANILLA_COUNT >= 300, "#list() is " .. VANILLA_COUNT)
expect(has(all, "se.jump") and has(all, "mus.route_99.act_1") and has(all, "voice.sonic.whoa")
    and has(all, "unnamed.cue_612") and not has(all, "rom.159"),
    "list() has the game's songs by id")
expect(not has(all, "mus.extralife"), "a second name is not an id")

-- get: a copy of the definition (a song of the game's: its bus and player)
local jump = audio.get("se.jump")
expect(jump ~= nil and jump.bus == "sfx" and jump.player ~= nil and jump.player ~= "bgm", "get(se.jump)")
local act = audio.get("mus.route_99.act_1")
expect(act ~= nil and act.bus == "music" and act.player == "bgm", "get(mus.route_99.act_1)")
expect(audio.get("voice.sonic.whoa").bus == "voice" and audio.get("mus.1_up").bus == "jingle", "voice and jingle buses")
expect(audio.get("se.no_such_cue") == nil and audio.get("mus.extralife") == nil, "get of what is no id")
jump.bus = "music"
expect(audio.get("se.jump").bus == "sfx", "get returns a copy")
-- info: who added it, and what the mixer makes of it
local ji = audio.info("se.jump")
expect(ji ~= nil and ji.id == "se.jump" and ji.added_by == "vanilla" and ji.sound.kind == "sample" and ji.sound.bus == "sfx"
    and ji.sound.plays == nil and ji.sound.silent == false, "info(se.jump)")

-- play_song / stop_song take ids only
expect(pcall(audio.play_song, "se.select") and pcall(audio.stop_song, "se.select"), "play_song by id")
expect(raises(function() audio.play_song("se.no_such_cue") end, "there is no sound cue 'se.no_such_cue'"), "play_song of an unknown id")
expect(raises(function() audio.play_song(0x74) end, "a sound cue is named by its id"), "play_song of a number")
expect(raises(function() audio.play_song("mus.extralife") end, "there is no sound cue 'mus.extralife'"), "play_song of a second name")
expect(raises(function() audio.stop_song(nil) end, "a sound cue is named by its id"), "stop_song(nil)")
audio.stop_all()

-- same_as: a start of one cue starts another (what song_remaps did)
audio.overwrite("se.spring", { same_as = "se.dash_ring" })
audio.replace("se.ring_old_2", { same_as = "se.select" })
audio.replace("se.lost_rings", { same_as = "se.select" })
expect(audio.info("se.spring").sound.plays == "se.dash_ring" and audio.info("se.spring").changed.same_as == ME,
    "info after same_as")
expect(raises(function() audio.add("audiotest.copy", { same_as = "se.jump" }) end, "replace or overwrite a cue with it"),
    "add with same_as")
expect(raises(function() audio.overwrite("se.goal_ring", { same_as = "se.goal_ring" }) end, "cannot play itself"), "same_as itself")
expect(raises(function() audio.overwrite("se.goal_ring", { same_as = 0x74 }) end, "same_as is the id"), "same_as a number")
expect(raises(function() audio.overwrite("se.goal_ring", { same_as = "mus.extralife" }) end, "not a sound cue's id"),
    "same_as a second name")
expect(raises(function() audio.overwrite("se.no_such_cue", { same_as = "se.jump" }) end, "se.no_such_cue"), "overwrite of no cue")
expect(audio.info("se.goal_ring").sound.plays == nil, "a refused same_as changed something")

-- character sound fields: ids, false for silence. A character is a complete definition: these are
-- copies of Sonic's file (as loaded) with their own sounds; `number` is the game's five's only.
local function character(name, own)
    local d = sa3.characters.get("sonic")
    d.number = nil
    d.name = name
    for event, cue in pairs(own) do
        d.sounds[event] = cue
    end
    return d
end
sa3.characters.add("audiotest.named", character("NAMED", {
    ["voice.hurt"] = "voice.tails.uargh", ["voice.death"] = "voice.sonic.alright", ["voice.trick"] = "voice.knuckles.cool",
    ["voice.victory"] = "voice.tails.yeah", ["voice.victory_gold"] = "voice.sonic.yeah", ["voice.select"] = "se.select",
    ["voice.announcer_1"] = "se.jump", ["voice.announcer_2"] = false,
    fly = "se.spring", trick_down_followup = "se.dash_ring",
}))
sa3.characters.add("audiotest.silent", character("SILENT", { ["voice.hurt"] = false, ["voice.death"] = false, fly = false }))
-- an id that is no cue yet is reserved (a later content folder may add it); what can never be one is refused
expect(pcall(sa3.characters.add, "audiotest.bad", character("BAD", { ["voice.hurt"] = "voice.nobody" })),
    "a voice that names a cue nobody has added yet")
expect(audio.get("voice.nobody") == nil and not has(audio.list(), "voice.nobody"), "a reserved id is not a cue")
expect(raises(function()
    sa3.characters.add("audiotest.bad4", character("BAD", { ["voice.hurt"] = "has space" }))
end, "sounds.voice.hurt: 'has space' cannot be the id of a sound cue"), "a voice with an id that cannot be a cue")
expect(raises(function()
    sa3.characters.add("audiotest.bad2", character("BAD", { fly = 0x74 }))
end, "sounds.fly"), "a sound given as a number")
expect(raises(function()
    sa3.characters.add("audiotest.bad3", character("BAD", { ["voice.trick"] = true }))
end, "sounds.voice.trick"), "a voice that is true")
expect(raises(function()
    sa3.characters.add("audiotest.bad5", character("BAD", { ["voice.hurt"] = "mus.extralife" }))
end, "not a sound cue's id"), "a voice given by a second name")

-- animation step sounds (the sheet is in sprites/audiotest/step/)
local anims = 0
local function anim(frameSound, stepSound)
    anims = anims + 1
    sa3.animations.add("audiotest.step" .. anims, {
        pictures = "audiotest.step",
        sheet = "sheet_4bpp.png",
        frames = { { x = 0, y = 0, w = 32, h = 32, origin = { 16, 16 }, duration = 12, sound = frameSound } },
        variants = { { frames = { { frame = 0, duration = 12, sound = stepSound } }, loop_frame = 0 } },
    })
end
expect(pcall(anim, "se.jump", "se.spin_attack"), "animation sounds by id")
expect(pcall(anim, "audiotest.anim_late", nil), "animation frame sound that is added later")
expect(raises(function() anim(0x74, nil) end), "animation sound given as a number")
expect(raises(function() anim("has space", nil) end, "has space"), "animation frame sound that cannot be a cue")
expect(raises(function() anim(nil, "has space") end, "has space"), "animation step sound that cannot be a cue")


-- ===================== R4: sample cues, handles, buses =====================

-- sound fields set before the cue exists
sa3.characters.add("audiotest.late", character("LATE", {
    ["voice.hurt"] = "audiotest.u8", ["voice.trick"] = "audiotest.never", fly = "audiotest.s16",
    trick_down_followup = "audiotest.aif",
}))
expect(#audio.list() == VANILLA_COUNT, "reserved ids do not count as cues")

-- one cue per format
local add = audio.add
add("audiotest.u8", { file = "tone_u8.wav" })
add("audiotest.s16", { file = "tone_s16.wav", bus = "sfx" })
add("audiotest.s24", { file = "tone_s24.wav", volume = 0.5, bus = "voice" })
add("audiotest.r32k", { file = "tone_32k.wav" })
add("audiotest.aif", { file = "tone.aif", bus = "jingle" })
add("audiotest.ogg", { file = "tone.ogg", bus = "music" })
add("audiotest.two", { file = "tone_u8.wav", max_instances = 2 })
add("audiotest.many", { file = "tone_u8.wav", max_instances = 32, priority = 200 })
add("audiotest.low", { file = "tone_u8.wav", priority = 10 })
add("audiotest.vary", { file = "tone_u8.wav", pitch_variance = 0.1 })
add("audiotest.remap", { file = "tone_32k.wav" })
add("audiotest.anim_late", { file = "tone_32k.wav" })
audio.replace("se.hit_with_no_rings", { same_as = "audiotest.remap" })

local u8i = audio.info("audiotest.u8")
local u8 = u8i and u8i.sound
expect(u8i ~= nil and u8i.added_by == ME and u8.kind == "sample" and u8.bus == "sfx" and u8.file == "tone_u8.wav"
    and u8.channels == 1 and u8.rate == 22050 and u8.frames == 11025 and math.abs(u8.duration - 0.5) < 1e-9
    and u8.volume == 1 and u8.max_instances == 4 and u8.priority == 64 and u8.pitch_variance == 0 and u8.error == nil
    and u8.silent == false, "info(audiotest.u8)")
local function sound(id) return audio.info(id).sound end
local s16, s24, ogg = sound("audiotest.s16"), sound("audiotest.s24"), sound("audiotest.ogg")
expect(s16.channels == 2 and s16.rate == 44100 and s16.frames == 22050, "info(audiotest.s16)")
expect(s24.channels == 1 and s24.rate == 48000 and s24.frames == 19200 and s24.volume == 0.5 and s24.bus == "voice", "info(audiotest.s24)")
expect(sound("audiotest.aif").rate == 44100 and sound("audiotest.aif").frames == 22050 and sound("audiotest.aif").bus == "jingle",
    "info(audiotest.aif)")
expect(ogg.channels == 2 and ogg.rate == 44100 and math.abs(ogg.duration - 0.5) < 0.03 and ogg.bus == "music", "info(audiotest.ogg)")
local def = audio.get("audiotest.s24")
expect(def.file == "tone_s24.wav" and def.volume == 0.5 and def.bus == "voice" and def.rate == nil, "get gives the definition as written")
expect(#audio.list() == VANILLA_COUNT + 12, "list with mod cues: " .. #audio.list())
expect(sound("se.hit_with_no_rings").plays == "audiotest.remap", "same_as a cue added afterwards")

-- the verbs on a mod's own cue: replace, overwrite one field, disable
add("audiotest.again", { file = "tone_u8.wav" })
audio.replace("audiotest.again", { file = "tone_32k.wav" })
expect(sound("audiotest.again").rate == 32000, "replace gives the cue a new sound")
audio.overwrite("audiotest.again", { volume = 0.25 })
expect(sound("audiotest.again").volume == 0.25 and sound("audiotest.again").rate == 32000 and audio.get("audiotest.again").file == "tone_32k.wav",
    "overwrite changes only the field it names")
audio.disable("audiotest.again")
expect(not has(audio.list(), "audiotest.again") and audio.get("audiotest.again") ~= nil and audio.info("audiotest.again").disabled_by == ME,
    "disable: gone from list, still get")

-- what add refuses outright
expect(raises(function() add("se.jump", { file = "tone_u8.wav" }) end, "vanilla"), "add over a game cue names its folder")
expect(raises(function() add("audiotest.u8", { file = "tone_u8.wav" }) end, ME), "add over a taken id names its folder")
expect(raises(function() add("has space", { file = "tone_u8.wav" }) end), "add with a bad id")
expect(raises(function() add("audiotest.x", {}) end, "file is the path of a sound file"), "add without a file")
expect(raises(function() add("audiotest.x", { file = "tone_u8.wav", bus = "drums" }) end, "bus must be"), "add with a bad bus")
expect(raises(function() add("audiotest.x", { file = "tone_u8.wav", volume = -1 }) end, "volume must be between"), "add with a bad volume")
expect(raises(function() add("audiotest.x", { file = "tone_u8.wav", max_instances = 0 }) end, "max_instances"), "add with max_instances 0")
expect(raises(function() add("audiotest.x", { file = "tone_u8.wav", stream = "yes" }) end, "stream must be"), "add with a bad stream")
expect(audio.get("audiotest.x") == nil, "a refused add leaves no cue")

-- files that cannot be used: the cue exists, is silent, and info says why (the console has a warning)
local function refused(id, file, reason)
    add(id, { file = file })
    local s = sound(id)
    expect(s ~= nil and s.error ~= nil and s.error:find(reason, 1, true) ~= nil and s.frames == nil and s.silent == true,
        "refused file " .. file .. ": " .. tostring(s and s.error))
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
    add("audiotest.big" .. i, { file = "big.wav" })
    local s = sound("audiotest.big" .. i)
    if s.error == nil then bigOk = bigOk + 1 else bigErr = bigErr or s.error end
end
sa3.storage.set("big_ok", bigOk)
expect(bigOk == 15, "cues of 4 MiB that fit under the cap: " .. bigOk)
expect(bigErr ~= nil and bigErr:find("too large: 4194304 bytes decoded, ", 1, true) ~= nil
    and bigErr:find(" of the mod's 67108864 are left", 1, true) ~= nil, "the cap's message: " .. tostring(bigErr))
do -- sa3.audio.memory: what the cap counts, readable from Lua
    local mem, sum = audio.memory(), 0
    for _, id in ipairs(audio.list()) do
        local info = audio.info(id)
        if info.added_by == ME and info.sound.frames then sum = sum + info.sound.frames * info.sound.channels * 4 end
    end
    expect(mem ~= nil and mem.limit == 67108864 and mem.used == sum and mem.used + 4194304 > mem.limit,
        "sa3.audio.memory(): used " .. tostring(mem and mem.used) .. ", decoded samples " .. sum)
    expect(audio.memory(ME).used == mem.used and audio.memory("no.such.mod") == nil, "sa3.audio.memory(mod_id)")
end
-- the harness checks the mod's total when full; disabling (while content loads, like adding) frees it
sa3.storage.set("bytes_full", audio.memory().used)
for i = 1, 20 do audio.disable("audiotest.big" .. i) end
sa3.storage.set("bytes_after", audio.memory().used)

-- play: what it accepts
expect(raises(function() audio.play("audiotest.no_such") end, "there is no sound cue 'audiotest.no_such'"), "play of an unknown cue")
expect(raises(function() audio.play("audiotest.u8", { volume = 9 }) end, "volume must be between"), "play with a bad volume")
expect(raises(function() audio.play("audiotest.u8", { pan = 2 }) end, "pan must be between"), "play with a bad pan")
expect(raises(function() audio.play("audiotest.u8", { pitch = 0 }) end, "pitch must be between"), "play with a bad pitch")
expect(raises(function() audio.play("audiotest.u8", { bus = "drums" }) end, "bus must be"), "play with a bad bus")
expect(raises(function() audio.play("audiotest.u8", { position = 5 }) end, "position must be"), "play with a bad position")
expect(raises(function() audio.stop("audiotest.no_such") end, "no sound cue"), "stop of an unknown cue")
expect(raises(function() audio.is_playing({}) end, "a sound cue is named by its id"), "is_playing of a table")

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
        expect(raises(function() audio.add("audiotest.late_add", { file = "tone_u8.wav" }) end, "while content loads"),
            "a verb after start")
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
