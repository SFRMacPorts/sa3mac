-- Check 6B' fixture (endings_test):
--   1. Custom character "endings_test.hero" (starts locked, unlocked by rescue scene).
--   2. Custom intro cutscene "endings_test.custom_intro".
--   3. Rescue scene "endings_test.rescue_hero" using cs:unlock_character("endings_test.hero").
--   4. Mid-game story scene "endings_test.midgame_scene" setting a story flag.
--   5. Branching endings:
--        - "endings_test.secret" (priority 100): triggers when flag "secret_unlocked" == "true"
--        - "endings_test.standard" (priority 10): fallback ending
--   6. Custom credits "endings_test.secret_credits".

local hero = sa3.characters.get("sonic")
hero.number = nil
hero.name = "HERO6B"
hero.unlocked = false
hero.select_order = 30
sa3.characters.add("endings_test.hero", hero)

sa3.cutscenes.add("endings_test.custom_intro", {
    skippable = true,
    run = function(cs, opts)
        sa3.log("ENDINGS_TEST_INTRO_START")
        cs:fade_in(4, { 0, 0, 0 })
        cs:wait(4)
        cs:fade_out(4, { 0, 0, 0 })
        sa3.log("ENDINGS_TEST_INTRO_DONE")
    end,
})

sa3.cutscenes.add("endings_test.rescue_hero", {
    skippable = true,
    run = function(cs, opts)
        sa3.log("ENDINGS_TEST_RESCUE_START")
        cs:unlock_character("endings_test.hero")
        cs:wait(4)
        sa3.log("ENDINGS_TEST_RESCUE_DONE")
    end,
    on_skip = function(cs, opts)
        cs:unlock_character("endings_test.hero")
    end,
})

sa3.cutscenes.add("endings_test.midgame_scene", {
    skippable = true,
    run = function(cs, opts)
        sa3.log("ENDINGS_TEST_MIDGAME_START")
        cs:set_flag("secret_unlocked", "true")
        cs:wait(4)
        sa3.log("ENDINGS_TEST_MIDGAME_DONE")
    end,
})

sa3.cutscenes.add("endings_test.secret_ending", {
    skippable = true,
    run = function(cs, opts)
        sa3.log("ENDINGS_TEST_SECRET_ENDING")
        cs:wait(4)
    end,
})

sa3.cutscenes.add("endings_test.standard_ending", {
    skippable = true,
    run = function(cs, opts)
        sa3.log("ENDINGS_TEST_STANDARD_ENDING")
        cs:wait(4)
    end,
})

sa3.credits.add("endings_test.secret_credits", {
    music = "mus.ending_b",
    scroll_speed = 1.0,
    show_characters = true,
    entries = {
        { heading = "SECRET ENDING" },
        { role = "MOD AUTHOR", names = { "CHECK 6B PRIME" } },
        { heading = "THE END" },
    },
    next_screen = "title",
})

sa3.endings.add("endings_test.secret", {
    priority = 100,
    condition = function(save, ctx)
        if ctx and ctx.force_secret then
            return true
        end
        return sa3.cutscenes.get_flag and sa3.cutscenes.get_flag("secret_unlocked") == "true"
    end,
    cutscene = "endings_test.secret_ending",
    credits = "endings_test.secret_credits",
})

sa3.endings.add("endings_test.standard", {
    priority = 10,
    condition = function(save, ctx)
        return true
    end,
    cutscene = "endings_test.standard_ending",
    credits = false,
})
