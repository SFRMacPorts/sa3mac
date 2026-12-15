-- Check 6A' fixture: Cutscene Coroutine Sequencer (`sa3.cutscenes`)
-- Exercises:
--   1. All 7 Rule 13 verbs on `sa3.cutscenes`: add, overwrite, replace, disable, get, list, info
--   2. Full-screen cutscene (`play_fullscreen`) covering every `cs:*` and `actor:*` API call
--   3. In-stage overlay cutscene (`play_in_stage`) with input lock, stage pause, and seamless restore
--   4. START skip cleanup (`on_skip` + `on_complete(true)`)
--   5. Audio event assertion for `cs:play_music` / `cs:play_sound` / `cs:fade_music`
--   6. Zoom overlay isolation (`cs:camera_zoom` never modifies user `sa3.camera.zoom`)

local results = {
    verbs_ok = false,
    fullscreen_done = false,
    fullscreen_skipped = false,
    in_stage_done = false,
    skip_cleanup_ran = false,
    skip_complete_ran = false,
    audio_events = 0,
    overlay_frames = 0,
    choice_index = 0,
    choice_label = "",
    zoom_user_unchanged = false,
}

-- 1. Register cutscenes via `sa3.cutscenes.add`
sa3.cutscenes.add("test.fullscreen_full", {
    skippable = true,
    custom_tag = "initial",
    run = function(cs, opts)
        local initial_user_zoom = sa3.video and sa3.video.zoom or 1.0

        -- Time & skip control
        cs:skip_allowed(false)
        assert(cs:is_skip_allowed() == false, "skip_allowed(false) failed")
        cs:wait(2)
        local ticks = 0
        cs:wait_until(function()
            ticks = ticks + 1
            return ticks >= 2
        end)
        cs:skip_allowed(true)

        -- Backgrounds & overlay
        cs:set_bg("bg_test.png", 0, 0, 0)
        cs:scroll_bg(0, 4, 2)
        cs:draw_overlay(function(hud, w, h)
            results.overlay_frames = results.overlay_frames + 1
            hud:fill_rect(0, 0, 8, 8, 0x001F, 128)
        end)

        -- Screen fade & camera (including overlay zoom isolation)
        cs:fade_in(4, "#000000")
        cs:camera_move(64, 32, 4)
        cs:camera_zoom(1.5, 4)
        assert(cs.zoom >= 1.49 and cs.zoom <= 1.51, "cs.zoom did not reach 1.5")
        if sa3.video and sa3.video.zoom ~= nil then
            results.zoom_user_unchanged = (sa3.video.zoom == initial_user_zoom)
        else
            results.zoom_user_unchanged = true
        end
        cs:camera_shake(3, 4)

        -- Actors: character actor (slot + fallback slot) & sprite actor
        local sonic = cs:spawn_actor("sonic", 40, 100)
        sonic:set_anim("run", "idle")
        sonic:set_anim("nonexistent_custom_slot", "idle")
        sonic:set_flip(true, false)
        sonic:move_to(120, 100, 4)
        local ax, ay = sonic:get_pos()
        assert(ax >= 119 and ay >= 99, "actor:move_to did not reach target")
        sonic:set_pos(128, 96)
        sonic:set_visible(false)
        sonic:set_visible(true)

        -- Sound & music cues
        cs:play_music("bgm_title")
        cs:play_sound("se_ring")
        cs:play_voice("se_ring")
        cs:fade_music(4)

        -- Dialogue (auto_advance so headless check runs cleanly without blocking)
        cs:say("Sonic", "portrait_test.png", "All cs:* cutscene primitives active!", {
            speed = 0,
            auto_advance = 2,
            position = "bottom",
            bg_color = "#101838",
            border_color = "#dce8ff",
        })
        cs:say("Sonic", "sonic", "Character portrait lookup works too.", {
            speed = 0,
            auto_advance = 2,
        })

        -- Campaign flags & unlock
        cs:set_flag("test.flag_str", "hello")
        cs:set_flag("test.flag_bool", true)
        cs:set_flag("test.flag_num", 42)
        assert(cs:get_flag("test.flag_str") == "hello", "flag_str mismatch")
        assert(cs:get_flag("test.flag_bool") == true, "flag_bool mismatch")
        assert(cs:get_flag("test.flag_num") == 42, "flag_num mismatch")
        cs:unlock_character("knuckles")

        -- Cleanup actor & fade out
        sonic:destroy()
        cs:draw_overlay(nil)
        cs:set_bg(nil, 0)
        cs:fade_out(4, "black")
    end,
    on_complete = function(skipped)
        results.fullscreen_done = true
        results.fullscreen_skipped = skipped
    end,
})

sa3.cutscenes.add("test.in_stage_scene", {
    skippable = true,
    run = function(cs, opts)
        assert(cs.mode == "in_stage", "expected in_stage mode")
        cs:lock_input(true)
        cs:pause_stage(true)
        local actor = cs:spawn_actor("sonic", 100, 100, { world_space = true })
        cs:camera_zoom(1.25, 2)
        cs:say("Tails", "tails", "In-stage overlay cutscene!", {
            speed = 0,
            auto_advance = 2,
        })
        actor:move_to(140, 100, 2)
        cs:pause_stage(false)
        cs:lock_input(false)
    end,
    on_complete = function(skipped)
        results.in_stage_done = true
    end,
})

sa3.cutscenes.add("test.skippable_scene", {
    skippable = true,
    run = function(cs, opts)
        cs:spawn_actor("sonic", 80, 80)
        cs:camera_zoom(1.8, 1)
        local idx, lbl = cs:choice("Guide", "Pick a route:", { "Act 1", "Boss" }, { default = 1 })
        results.choice_index = idx
        results.choice_label = lbl
        cs:wait(600)
    end,
    on_skip = function(cs, opts)
        results.skip_cleanup_ran = true
        cs:set_flag("test.was_skipped", true)
    end,
    on_complete = function(skipped)
        results.skip_complete_ran = (skipped == true)
    end,
})

sa3.cutscenes.add("test.to_replace", {
    run = function(cs) cs:wait(1) end,
})

sa3.cutscenes.add("test.to_disable", {
    run = function(cs) cs:wait(1) end,
})

-- Exercise Rule 13 verbs: overwrite, replace, disable, get, list, info
sa3.cutscenes.overwrite("test.fullscreen_full", { custom_tag = "overwritten" })
sa3.cutscenes.replace("test.to_replace", {
    custom_tag = "replaced",
    run = function(cs) cs:wait(2) end,
})
sa3.cutscenes.disable("test.to_disable")

local got = sa3.cutscenes.get("test.fullscreen_full")
local info = sa3.cutscenes.info("test.fullscreen_full")
local list = sa3.cutscenes.list()
local disabled_found = false
for _, id in ipairs(list) do
    if id == "test.to_disable" then
        disabled_found = true
    end
end
assert(got and got.custom_tag == "overwritten", "sa3.cutscenes.overwrite failed")
assert(sa3.cutscenes.get("test.to_replace").custom_tag == "replaced", "sa3.cutscenes.replace failed")
assert(not disabled_found, "sa3.cutscenes.disable failed to hide id from list()")
assert(info ~= nil, "sa3.cutscenes.info returned nil")
results.verbs_ok = true

sa3.on("audio_play", function(ev)
    results.audio_events = results.audio_events + 1
end)

sa3.export({
    results = results,
    run_fullscreen = function(opts)
        return sa3.cutscenes.play_fullscreen("test.fullscreen_full", opts)
    end,
    run_in_stage = function(opts)
        return sa3.cutscenes.play_in_stage("test.in_stage_scene", opts)
    end,
    run_skippable = function(opts)
        return sa3.cutscenes.play_fullscreen("test.skippable_scene", opts)
    end,
    trigger_skip = function()
        sa3.cutscenes.stop(true)
    end,
})
