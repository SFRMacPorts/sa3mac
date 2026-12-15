-- Vanilla True Ending cutscene (cutscenes/ending_true.lua, id "ending_true").
-- Played when triggered directly via `sa3.cutscenes.play("ending_true")` or custom ending flows.
-- Authentic SA3 True Ending CG backdrop (`TM 309`) & `mus.ending_a_copy`.

return {
    skippable = true,

    run = function(cs, opts)
        cs:skip_allowed(true)
        cs:set_bg(0, 309)
        cs:play_music("mus.ending_a_copy")
        cs:fade_in(24, { 0, 0, 0 })

        cs:say("NARRATOR", nil, "With the power of all seven Chaos Emeralds, peace returns to the world!", {
            position = "bottom",
            auto_advance = 120,
        })

        cs:wait(45)
        cs:fade_out(24, { 0, 0, 0 })
    end,

    on_skip = function(cs, opts)
        cs:fade_music(8)
    end,
}
