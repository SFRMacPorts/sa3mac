-- Fixture for Check 4C' (plan/spec/game.md, Step 4C: Stage, object, enemy and boss audio).
-- Test tones are generated at check time by gen_tones.py (W11: no authored audio).
local audio = sa3.audio
local music = audio.music
local stage_audio = audio.stage

local STAGE_ID = "stage_audio_4c.stage1"
local BGM = "stage_audio_4c.stage_bgm"
local BOSS = "stage_audio_4c.boss_bgm"
local BOSS_PINCH = "stage_audio_4c.boss_pinch_bgm"
local ONE_UP = "stage_audio_4c.one_up"
local ACT_CLEAR = "stage_audio_4c.act_clear"
local AMBIENT = "stage_audio_4c.ambient"
local EMITTER = "stage_audio_4c.emitter_loop"
local REDIRECT = "stage_audio_4c.redirect_sfx"

local fails = {}
local function expect(ok, what)
    if not ok then
        fails[#fails + 1] = what
        print("[stage_audio_4c] FAIL: " .. what)
    end
end

local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end

-- Register streamed stage song, boss music, jingles, ambient and positional loops.
audio.add(BGM, { file = "stage_4c.wav", stream = true, bus = "music", loop_start = 0.1, loop_end = 0.4 })
audio.add(BOSS, { file = "boss_4c.wav", stream = true, bus = "music", loop = true })
audio.add(BOSS_PINCH, { file = "boss_pinch_4c.wav", stream = true, bus = "music", loop = true })
audio.add(ONE_UP, { file = "one_up_4c.wav", stream = true, bus = "jingle", loop = false })
audio.add(ACT_CLEAR, { file = "act_clear_4c.wav", stream = true, bus = "jingle", loop = false })
audio.add(AMBIENT, { file = "ambient_4c.wav", bus = "sfx", loop = true })
audio.add(EMITTER, { file = "emitter_4c.wav", bus = "sfx", loop = true })
audio.add(REDIRECT, { file = "redirect_4c.wav", bus = "sfx", loop = false })

-- Configure stage music, boss music, and jingle overrides on the cue registry.
stage_audio.set_cues(STAGE_ID, {
    music = BGM,
    boss_music = BOSS,
    boss_pinch_music = BOSS_PINCH,
    one_up = ONE_UP,
    act_clear = ACT_CLEAR,
})

do
    local cfg = stage_audio.get_cues(STAGE_ID)
    expect(cfg ~= nil and cfg.music == BGM and cfg.boss_music == BOSS and cfg.boss_pinch_music == BOSS_PINCH,
           "stage_audio.get_cues music/boss_music/boss_pinch_music")
    expect(cfg ~= nil and cfg.one_up == ONE_UP and cfg.act_clear == ACT_CLEAR,
           "stage_audio.get_cues jingle overrides")
end

-- Verify W12: bus volume & mute remain strictly read-only.
expect(raises(function() audio.bus("music").volume = 0.2 end, "player's settings"),
       "music bus volume write must raise (W12)")
expect(raises(function() audio.master.muted = true end, "player's settings"),
       "master bus mute write must raise (W12)")

local loops, stopped, changes = {}, {}, {}
local redirect_emitter = false

sa3.on("audio_play", function(e)
    if redirect_emitter and e.requested == EMITTER then
        return REDIRECT
    end
end)

sa3.on("audio_loop", function(e)
    loops[e.cue] = (loops[e.cue] or 0) + 1
end)

sa3.on("audio_stop", function(e)
    local key = e.cue .. ":" .. e.reason
    stopped[key] = (stopped[key] or 0) + 1
end)

sa3.on("music_change", function(e)
    changes[#changes + 1] = (e.previous or "-") .. ">" .. (e.cue or "-")
end)

local h_ambient, h_emitter

local function run_step(n)
    if n == 1 then
        -- Activate stage cues and start streamed stage song + ambient/positional loops.
        stage_audio.set_active(STAGE_ID)
        expect(stage_audio.active() == STAGE_ID, "stage_audio.active() == STAGE_ID")
        expect(stage_audio.music() == BGM, "stage_audio.music() == BGM")
        expect(stage_audio.boss_music(false) == BOSS, "stage_audio.boss_music(false)")
        expect(stage_audio.boss_music(true) == BOSS_PINCH, "stage_audio.boss_music(true)")
        expect(stage_audio.jingle("one_up") == ONE_UP, "stage_audio.jingle('one_up')")
        expect(stage_audio.jingle("act_clear") == ACT_CLEAR, "stage_audio.jingle('act_clear')")

        expect(music.play(BGM, { restart = true }) == true and music.current() == BGM, "start streamed stage song")

        h_ambient = audio.play_ambient(AMBIENT, { volume = 0.5 })
        h_emitter = audio.play_positional(EMITTER, 120, 80, {
            volume = 0.9,
            min_distance = 60,
            max_distance = 300,
        })
        expect(h_ambient.playing == true and h_emitter.playing == true, "ambient and positional loops started")
        expect(h_emitter.positional == true and h_emitter.x == 120 and h_emitter.y == 80, "positional handle coords")
        expect(audio.stage_loop_count() >= 2, "stage_loop_count >= 2")
    elseif n == 2 then
        -- Move positional object far to the right and check pan/gain update.
        local g_near = h_emitter.spatial_gain
        h_emitter:set_position(520, 80)
        local px, py = h_emitter:get_position()
        expect(px == 520 and py == 80, "handle:set_position / get_position")
        expect(h_emitter.spatial_pan > 0.5 and h_emitter.spatial_gain < g_near,
               "positional pan > 0.5 and gain attenuated when moved away")
        h_emitter:set_range(40, 200)
        expect(h_emitter.spatial_gain <= 0.01, "tighter range attenuates distant object to silence")
    elseif n == 3 then
        -- Pause & resume streamed stage song.
        music.pause()
        expect(music.paused == true and music.current() == BGM, "music.pause()")
    elseif n == 4 then
        music.resume()
        expect(music.paused == false and music.current() == BGM, "music.resume()")
    elseif n == 5 then
        -- Jingle interrupt (1-up) pushes over stage music and returns when done.
        expect(stage_audio.play_jingle("one_up") == true and music.current() == ONE_UP and music.depth == 1,
               "jingle interrupt pushed over stage song")
    elseif n == 6 then
        -- After jingle finishes, stage song should have resumed automatically.
        expect(music.depth == 0 and music.current() == BGM, "stage song resumed after jingle interrupt")
    elseif n == 7 then
        -- Boss music and boss pinch music routed via cue registry.
        expect(stage_audio.play_boss_music(false) == true and music.current() == BOSS, "play_boss_music(false)")
        expect(stage_audio.play_boss_music(true) == true and music.current() == BOSS_PINCH, "play_boss_music(true)")
    elseif n == 8 then
        -- Fade out, then fade in stage song, then act clear jingle.
        music.stop(0.2)
    elseif n == 9 then
        expect(music.play(BGM, { fade_in = 0.2, restart = true }) == true and music.current() == BGM, "fade_in stage song")
        expect(stage_audio.play_jingle("act_clear") == true, "act_clear jingle played")
    elseif n == 10 then
        -- Test audio_play interception on object cue and stop_stage_loops cleanup.
        redirect_emitter = true
        local h_redir = audio.play(EMITTER)
        redirect_emitter = false
        expect(h_redir.playing == true, "audio_play redirected object cue")
        h_redir:stop(0)

        audio.stop_stage_loops(0)
        expect(audio.stage_loop_count() == 0, "stop_stage_loops cleared all stage loops")
        stage_audio.set_active(nil)
        expect(stage_audio.active() == nil, "stage_audio.set_active(nil)")
    elseif n == 99 then
        expect((loops[BGM] or 0) >= 1, "streamed stage song looped at least once")
        expect((loops[EMITTER] or 0) >= 1, "positional object sound looped at least once")
        sa3.storage.set("fails", table.concat(fails, "; "))
        sa3.storage.set("loops", loops)
        sa3.storage.set("stopped", stopped)
        sa3.storage.set("changes", changes)
        sa3.storage.save()
    end
end

sa3.on("stage_audio_4c_step", function(n)
    local ok, err = pcall(run_step, n)
    if not ok then
        fails[#fails + 1] = "step " .. tostring(n) .. " raised: " .. tostring(err)
        print("[stage_audio_4c] step " .. tostring(n) .. " raised: " .. tostring(err))
    end
end)
