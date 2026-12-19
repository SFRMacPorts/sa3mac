-- Vanilla Normal Ending cutscene (cutscenes/ending_normal.lua, id "ending_normal").
-- Played when triggered directly via `sa3.cutscenes.play("ending_normal")` or custom ending flows.
-- Authentic SA3 Altar Emerald sky (`TILEMAP_ALTAR_EMERALD_BG_COPY = 306`) & `mus.credits_epilogue`.

return {
    skippable = true,

    run = function(cs, opts)
        cs:skip_allowed(true)
        cs:set_bg(0, 306)
        if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.play then
            sa3.audio.music.play("mus.credits_epilogue", { restart = true })
            -- ROM track 78 has 23.5s of leading silence for the full pre-credits sequence;
            -- seek past the silent intro so this short cutscene plays the epilogue theme.
            sa3.audio.music.position = 23.5
        else
            cs:play_music("mus.credits_epilogue")
        end
        cs:fade_in(24, { 0, 0, 0 })

        cs:say("NARRATOR", nil, "The world is restored, though the Chaos Emeralds still call...", {
            position = "bottom",
            auto_advance = 120,
        })

        cs:wait(30)
        cs:fade_out(24, { 0, 0, 0 })
        if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.stop then
            sa3.audio.music.stop(8 / 60)
        end
        cs:fade_music(8)
    end,

    on_skip = function(cs, opts)
        if sa3 and sa3.audio and sa3.audio.music and sa3.audio.music.stop then
            sa3.audio.music.stop(8 / 60)
        end
        cs:fade_music(8)
    end,
}
