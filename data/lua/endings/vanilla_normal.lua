-- Vanilla Sonic Advance 3 Normal Ending (`endings/vanilla_normal.lua`, id "vanilla_normal").
-- Triggered when clearing Altar Emerald without meeting the True Ending condition.
-- Priority is 1 (below standard mod ending priorities 10/100 so mod endings always override cleanly).

return {
    priority = 1,
    screen = "ending_pre_credits",
    screen_mode = 0,
    cutscene = "ending_normal",
    credits = "vanilla_credits",
    next_screen = "title",

    condition = function(save, ctx)
        if ctx and ctx.campaign_id and ctx.campaign_id ~= "" and ctx.campaign_id ~= "vanilla_sa3" then
            return false
        end
        if ctx and ctx.ending_kind == "true" then
            return false
        end
        return true
    end,
}
