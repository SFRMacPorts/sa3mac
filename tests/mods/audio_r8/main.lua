-- Fixture of the R8 check (AUDIO_PLAN.md R8'). scripts/audio/gen_r8_test.py makes the tones
-- t00.wav .. t34.wav when the check runs: tone k is a sine of 400 + 50 k Hz. The harness
-- (RunHeadlessAudioR8Step in sdl2.c) starts the game's own sound paths for this character and for
-- vanilla Sonic and reads from the mixer's output which tone sounded.
local function tone(k) return string.format("r8.t%02d", k) end
for k = 0, 34 do
    sa3.audio.add(tone(k), { file = string.format("t%02d.wav", k), bus = "sfx" })
end

-- tone k of the character's own entries is the event at index k of MOD_PLAYER_SOUND_EVENTS
-- (mod_audio.h), in that order; anim_step (26) replaces the jump cue when an animation step plays it.
local EVENTS = {
    "voice.hurt", "voice.death", "voice.trick", "voice.victory", "voice.victory_gold", "voice.select",
    "voice.announcer_1", "voice.announcer_2", "fly", "trick_down_followup", "jump", "spin",
    "spindash_charge", "spindash_release", "skid", "land", "hurt", "ring_loss", "death", "trick_up",
    "trick_down", "trick_neutral", "tag_ground", "tag_air", "tag_charging", "tag_charged",
}
local sounds = { anim_step = { ["se.jump"] = tone(26) } }
for k, name in ipairs(EVENTS) do
    sounds[name] = tone(k - 1)
end

-- A complete definition to start from: a copy of Sonic's file as loaded (a character file is
-- complete; `number` is the engine's slot of the game's five only, so a new character leaves it out).
local function copy_of_sonic(name)
    local d = sa3.characters.get("sonic")
    d.number = nil
    d.name = name
    return d
end

-- Team-ups are written in the character's own file, under `interactions`, from its own side:
--  - with Tails as partner the jump is tone 27 and getting hurt is explicitly silent;
--  - with Knuckles as partner the death sound is tone 28;
--  - as Sonic's partner its own jump is tone 34;
--  - `anyone` (every partner the file does not name, and what a named entry leaves out): skid is tone 29.
local tone_def = copy_of_sonic("TONE")
for name, cue in pairs(sounds) do -- every event this fixture plays is a tone; any other stays Sonic's
    tone_def.sounds[name] = cue
end
tone_def.interactions = {
    anyone = { as_leader = { sounds = { skid = tone(29) } } },
    tails = { as_leader = { sounds = { jump = tone(27), hurt = false } } },
    knuckles = { as_leader = { sounds = { death = tone(28) } } },
    sonic = { as_partner = { sounds = { jump = tone(34) } } },
}
sa3.characters.add("r8.tone", tone_def)

-- explicit silence on the character itself: no jump sound, no death voice (the rest is Sonic's file)
local quiet_def = copy_of_sonic("QUIET")
quiet_def.sounds.jump = false
quiet_def.sounds["voice.death"] = false
sa3.characters.add("r8.quiet", quiet_def)

-- a Lua state's sounds: enter, loop, its own event, and an engine event while it is active
sa3.moves.add("r8.state", {
    sounds = { enter = tone(30), loop = tone(31), jump = tone(32), r8_event = tone(33) },
    on_update = function(player) end,
})

-- sa3.characters.get gives a copy of the definition as written: cue names, false for silence
do
    local got = sa3.characters.get("r8.tone")
    local ok = got.sounds.jump == tone(10) and got.sounds["voice.hurt"] == tone(0) and got.sounds.anim_step ~= nil
        and got.sounds.anim_step["se.jump"] == tone(26)
        and got.interactions.tails.as_leader.sounds.jump == tone(27) and got.interactions.tails.as_leader.sounds.hurt == false
        and got.interactions.anyone.as_leader.sounds.skid == tone(29)
    local quiet = sa3.characters.get("r8.quiet")
    ok = ok and quiet.sounds.jump == false and quiet.sounds["voice.death"] == false
        and quiet.sounds.skid == sa3.characters.get("sonic").sounds.skid
    assert(ok, "[audior8 fixture] sa3.characters.get(...) does not give the sounds and interactions as written")
end

-- what the definitions do not accept
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and tostring(err):find(needle, 1, true) ~= nil
end
-- The other interaction refusals use the loader's texts (mod_lua_content.c).
local MSG_NOT_A_FIELD = "'flavour' is not a field of it"
local MSG_NO_ANYONE = "anyone"
local function with_interactions(name, interactions)
    local d = copy_of_sonic(name)
    d.interactions = interactions
    return d
end
local refused = {
    raises(function()
        local d = copy_of_sonic("BAD")
        d.sounds.jmp = tone(0)
        sa3.characters.add("r8.bad", d)
    end, "'jmp' is not a player sound event"),
    raises(function()
        sa3.characters.add("r8.bad", with_interactions("BAD", { anyone = {}, amy = { as_leader = { flavour = 1 } } }))
    end, MSG_NOT_A_FIELD),
    raises(function()
        sa3.characters.add("r8.bad", with_interactions("BAD", { anyone = {}, amy = { as_leader = { sounds = { jump = true } } } }))
    end, "false means no sound"),
    raises(function()
        sa3.characters.add("r8.bad", with_interactions("BAD", { amy = { as_leader = { sounds = {} } } }))
    end, MSG_NO_ANYONE),
    -- the pair functions are gone: team-ups are fields of the characters
    (function()
        local ok, v = pcall(function() return sa3.characters.register_interaction end)
        return not ok or v == nil
    end)(),
}
-- the harness sees the mod as not loaded when one of them did not raise its error
for i = 1, #refused do
    assert(refused[i], "[audior8 fixture] refusal " .. i .. " did not raise the documented error")
end
