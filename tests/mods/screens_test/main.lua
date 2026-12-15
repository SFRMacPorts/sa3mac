-- Check 6D2' (Step 6D2): overwrite title menu_entries, replace pause screen,
-- and add a custom screen entry to main_menu.

sa3.screens.overwrite("title", {
    menu_entries = {
        { id = "start",  label = "PLAY GAME",     screen = "main_menu",           params = { from = "title_mod" } },
        { id = "custom", label = "MOD SCREEN",    screen = "screens_test.custom", params = { from = "title_mod" } },
        { id = "opts",   label = "GAME OPTIONS",  screen = "options",             params = {} },
    },
})

sa3.screens.replace("pause", {
    header_text = "CUSTOM PAUSE",
    entries = {
        { id = "resume", label = "RESUME PLAY" },
        { id = "title",  label = "QUIT TO TITLE" },
    },
    init = function(ctx, params)
        ctx.state = { cursor = 1, params = params or {} }
        sa3.storage.set("replaced_pause_opened", true)
        sa3.storage.save()
    end,
    update = function(ctx)
        if sa3.input and sa3.input.action_pressed and sa3.input.action_pressed("cancel") then
            ctx:close()
        end
    end,
    draw = function(ctx)
        if sa3.ui and sa3.ui.fill_rect then
            sa3.ui.fill_rect(40, 40, 160, 80, 0x30, 0x10, 0x10, 0xDD)
        end
        if sa3.ui and sa3.ui.draw_text then
            sa3.ui.draw_text(ctx.config.header_text or "CUSTOM PAUSE", 68, 68, { r = 255, g = 255, b = 120, a = 255 })
        end
    end,
})

sa3.screens.overwrite("main_menu", {
    extra_entries = {
        { id = "screens_test_custom", label = "MOD SCREEN", screen = "screens_test.custom", params = { from = "main_menu" } },
    },
})

local title_def = sa3.screens.get("title")
local pause_def = sa3.screens.get("pause")
local menu_def  = sa3.screens.get("main_menu")
local custom_def = sa3.screens.get("screens_test.custom")

sa3.storage.set("title_entries_count", title_def and title_def.menu_entries and #title_def.menu_entries or 0)
sa3.storage.set("pause_replaced", pause_def ~= nil and pause_def.header_text == "CUSTOM PAUSE")
sa3.storage.set("menu_has_extra", menu_def ~= nil and menu_def.extra_entries ~= nil and #menu_def.extra_entries == 1)
sa3.storage.set("custom_registered", custom_def ~= nil)
sa3.storage.save()
