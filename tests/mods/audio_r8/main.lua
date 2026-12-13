-- Fixture of the R8 check (AUDIO_PLAN.md R8'). scripts/audio/gen_r8_test.py makes the tones
-- t00.wav .. t34.wav when the check runs: tone k is a sine of 400 + 50 k Hz. The harness
-- (RunHeadlessAudioR8Step in sdl2.c) starts the game's own sound paths for this character and for
-- vanilla Sonic and reads from the mixer's output which tone sounded.
local function tone(k) return string.format("r8.t%02d", k) end
for k = 0, 34 do
    assert(sa3.audio.register(tone(k), { file = string.format("t%02d.wav", k), bus = "sfx" }))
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

sa3.characters.register("r8.tone", {
    name = "TONE",
    template = "sonic",
    sounds = sounds,
    interactions = {
        -- the inline form: with Knuckles as partner the death sound is tone 28
        as_leader = { knuckles = { sounds = { death = tone(28) } } },
        -- this character as Sonic's partner: its own jump in that pair is tone 34
        as_partner = { sonic = { partner_sounds = { jump = tone(34) } } },
    },
})

-- the API form: with Tails as partner the jump is tone 27 and getting hurt is explicitly silent
sa3.characters.register_interaction("r8.tone", "tails", { sounds = { jump = tone(27), hurt = false } })
-- a wildcard: any partner, unless a more specific pair names the event
sa3.characters.register_interaction("r8.tone", "*", { sounds = { skid = tone(29) } })

-- explicit silence on the character itself: no jump sound, no death voice
sa3.characters.register("r8.quiet", {
    name = "QUIET",
    template = "sonic",
    voices = { death = false },
    sounds = { jump = false },
})

-- a Lua state's sounds: enter, loop, its own event, and an engine event while it is active
sa3.player_states.register("r8.state", {
    sounds = { enter = tone(30), loop = tone(31), jump = tone(32), r8_event = tone(33) },
    on_update = function(player) end,
})

-- sa3.characters.get gives the entries back as a mod writes them: cue names, false for silence
do
    local got = sa3.characters.get("r8.tone").sounds
    local ok = got.jump == tone(10) and got["voice.hurt"] == tone(0) and got.anim_step ~= nil and got.anim_step["se.jump"] == tone(26)
    local quiet = sa3.characters.get("r8.quiet").sounds
    ok = ok and quiet.jump == false and quiet["voice.death"] == false and quiet.skid == nil
    assert(ok, "[audior8 fixture] sa3.characters.get(...).sounds does not give cue names and false")
end

-- what the definitions do not accept
local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and tostring(err):find(needle, 1, true) ~= nil
end
local refused = {
    raises(function() sa3.characters.register("r8.bad", { name = "BAD", template = "sonic", sounds = { jmp = tone(0) } }) end,
        "'jmp' is not a player sound event"),
    raises(function() sa3.characters.register_interaction("r8.tone", "amy", { moves = {} }) end,
        "'moves' is not a field of an interaction"),
    raises(function() sa3.characters.register_interaction("r8.tone", "amy", { sounds = { jump = true } }) end,
        "false means no sound"),
    raises(function() sa3.characters.register_interaction("", "amy", { sounds = {} }) end, "a pair is two character ids"),
}
-- the harness sees the mod as not loaded when one of them did not raise its error
for i = 1, #refused do
    assert(refused[i], "[audior8 fixture] refusal " .. i .. " did not raise the documented error")
end
