-- Custom screen added by screens_test (Check 6D2'), reachable from main_menu.
return {
    title = "CUSTOM MOD SCREEN",

    init = function(ctx, params)
        ctx.state = {
            frame = 0,
            params = params or {},
        }
        sa3.storage.set("custom_screen_opened", true)
        sa3.storage.save()
    end,

    update = function(ctx)
        ctx.state.frame = ctx.state.frame + 1
        if sa3.input and sa3.input.action_pressed and sa3.input.action_pressed("cancel") then
            ctx:close()
            if sa3.screens and sa3.screens.open then
                sa3.screens.open("main_menu", { from = "screens_test.custom" })
            end
        end
    end,

    draw = function(ctx)
        if sa3.ui and sa3.ui.fill_rect then
            sa3.ui.fill_rect(0, 0, 240, 160, 0x20, 0x0C, 0x34, 0xFF)
        end
        if sa3.ui and sa3.ui.draw_text then
            sa3.ui.draw_text(ctx.config.title or "CUSTOM MOD SCREEN", 44, 68, { r = 255, g = 220, b = 100, a = 255 })
        end
    end,

    destroy = function(ctx)
        ctx.state = nil
    end,
}
