-- Vanilla Sonic Advance 3 True Ending (`endings/vanilla_true.lua`, id "vanilla_true").
-- Triggered strictly after defeating Ultimate Gemerl in Nonaggression (level 72 / ending_kind == "true").
-- Priority is 5 (above vanilla_normal=1, below mod ending priorities 10/100).

return {
    priority = 5,
    screen = "ending_sequence",
    screen_mode = 0,
    cutscene = "ending_true",
    credits = "vanilla_credits",
    next_screen = "title",

    condition = function(save, ctx)
        if ctx and ctx.campaign_id and ctx.campaign_id ~= "" and ctx.campaign_id ~= "vanilla_sa3" then
            return false
        end
        return ctx ~= nil and ctx.ending_kind == "true"
    end,
}
